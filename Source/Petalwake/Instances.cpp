#include "Valley.h"
#include "Engine/StaticMesh.h"
#include "MeshDescription.h"
#include "StaticMeshAttributes.h"
#include "StaticMeshResources.h"
#include "MeshUVChannelInfo.h"

using namespace Spring;

namespace
{
// Runtime meshes never pass through the editor's UV density build.
// Measure their first channel while the CPU triangles still exist. Each
// instance's world scale will be applied by the texture streamer.
FMeshUVChannelInfo channelInfo(const TArray<Geo> &lods)
{
    double density = 0., weight = 0.;
    for (const Geo &mesh : lods)
        for (int j = 0; j < mesh.i.Num(); j += 3)
        {
            int a = mesh.i[j], b = mesh.i[j + 1], c = mesh.i[j + 2];
            if (!mesh.uv.IsValidIndex(FMath::Max3(a, b, c)))
                continue;
            UV e = mesh.uv[b] - mesh.uv[a], f = mesh.uv[c] - mesh.uv[a];
            double texels = fabs(e.X * f.Y - e.Y * f.X);
            if (texels < 1.e-9)
                continue;
            double surface = ((mesh.p[b] - mesh.p[a]) ^ (mesh.p[c] - mesh.p[a])).Size();
            density += surface * sqrt(surface / texels);
            weight += surface;
        }
    FMeshUVChannelInfo info(0.f);
    info.LocalUVDensities[0] = float(weight > 1.e-6 ? density / weight : 100.);
    info.bOverrideDensities = true;
    return info;
}

void describeMesh(FMeshDescription &desc, const Geo &geo, bool botanical)
{
    FStaticMeshAttributes attr(desc);
    attr.Register();
    desc.ReserveNewVertices(geo.p.Num());
    desc.ReserveNewVertexInstances(geo.p.Num());
    desc.ReserveNewTriangles(geo.i.Num() / 3);
    auto positions = attr.GetVertexPositions();
    auto normals = attr.GetVertexInstanceNormals();
    auto tangents = attr.GetVertexInstanceTangents();
    auto signs = attr.GetVertexInstanceBinormalSigns();
    auto colors = attr.GetVertexInstanceColors();
    auto coords = attr.GetVertexInstanceUVs();
    coords.SetNumChannels(1);
    FPolygonGroupID group = desc.CreatePolygonGroup();
    attr.GetPolygonGroupMaterialSlotNames()[group] = TEXT("Leaves");
    // A fast runtime mesh is uploaded exactly as supplied. There is no
    // offline index weld. Reuse vertex instances so the shadow, velocity
    // and colour passes can each cache the result of bending a blade.
    // A split normal, mirrored leaf or seam already has distinct Geo indices.
    TArray<V> warp, weft;
    if (botanical)
    {
        warp.SetNumZeroed(geo.p.Num());
        weft.SetNumZeroed(geo.p.Num());
        // Share a tangent frame across a curved petal. A narrow sliver
        // beside the pollen disk should have little say in its direction.
        for (int i = 0; i < geo.i.Num(); i += 3)
        {
            int a = geo.i[i], b = geo.i[i + 1], c = geo.i[i + 2];
            if (!geo.uv.IsValidIndex(FMath::Max3(a, b, c)) || geo.uv[a].Y <= 1.)
                continue;
            UV r = geo.uv[b] - geo.uv[a], s = geo.uv[c] - geo.uv[a];
            double determinant = r.X * s.Y - r.Y * s.X;
            if (fabs(determinant) <= 1.e-8)
                continue;
            V u = geo.p[b] - geo.p[a], v = geo.p[c] - geo.p[a];
            double weight = (u ^ v).Size() / determinant;
            V along = (u * s.Y - v * r.Y) * weight, across = (v * r.X - u * s.X) * weight;
            for (int idx : {a, b, c})
            {
                warp[idx] += along;
                weft[idx] += across;
            }
        }
    }
    TArray<FVertexInstanceID> ids;
    ids.Reserve(geo.p.Num());
    for (int idx = 0; idx < geo.p.Num(); idx++)
    {
        FVertexID vertex = desc.CreateVertex();
        positions[vertex] = FVector3f(geo.p[idx]);
        FVertexInstanceID corner = desc.CreateVertexInstance(vertex);
        ids.Add(corner);
        V n = geo.n[idx], tangent = FMath::Abs(n.Z) < .94 ? (Z ^ n) : (Y ^ n);
        float sign = 1.f;
        if (botanical)
        {
            V t = warp[idx] - n * (n | warp[idx]);
            if (!t.IsNearlyZero(1.e-10))
                tangent = t.GetSafeNormal(1.e-21);
            if (((n ^ tangent) | weft[idx]) < 0.)
                sign = -1.f;
        }
        normals[corner] = FVector3f(n);
        tangents[corner] = FVector3f(tangent.GetSafeNormal());
        signs[corner] = sign;
        // BuildFromMeshDescription packs linear colour into sRGB bytes. Undo
        // the transform here to agree with the procedural mesh vertex streams.
        C color = C::FromSRGBColor(geo.c[idx].ToFColor(false));
        colors[corner] = FVector4f(color.R, color.G, color.B, color.A);
        coords.Set(corner, 0, geo.uv.IsValidIndex(idx) ? FVector2f(geo.uv[idx]) : FVector2f(.001, .001));
    }
    for (int i = 0; i < geo.i.Num(); i += 3)
    {
        FVertexInstanceID corners[3] = {ids[geo.i[i]], ids[geo.i[i + 1]], ids[geo.i[i + 2]]};
        desc.CreateTriangle(group, MakeArrayView(corners));
    }
}
} // namespace

UStaticMesh *FValley::prototype(const TArray<Geo> &lods, const TArray<float> &sizes, const TCHAR *name)
{
    check(!lods.IsEmpty() && lods.Num() == sizes.Num());
#if DO_CHECK
    // Fail at the source of a bad surface before the renderer builds
    // instance bounds, with the material, LOD and vertex available.
    for (int level = 0; level < lods.Num(); ++level)
    {
        const auto &geometry = lods[level];
        for (int j = 0; j < geometry.p.Num(); ++j)
            checkf(!geometry.p[j].ContainsNaN() && !geometry.n[j].ContainsNaN(),
                   TEXT("Invalid %s LOD %d vertex %d"), name, level, j);
    }
#endif
    auto *mesh = NewObject<UStaticMesh>(root);
    FStaticMaterial foliage(material(name), TEXT("Leaves"));
    foliage.UVChannelData = channelInfo(lods);
    mesh->GetStaticMaterials().Add(foliage);
    TArray<FMeshDescription> geometry;
    TArray<const FMeshDescription *> descriptions;
    geometry.SetNum(lods.Num());
    for (int k = 0; k < lods.Num(); k++)
    {
        describeMesh(geometry[k], lods[k],
                     FCString::Strcmp(name, TEXT("Breeze")) == 0 || FCString::Strcmp(name, TEXT("Potted")) == 0);
        descriptions.Add(&geometry[k]);
    }
    UStaticMesh::FBuildMeshDescriptionsParams params;
    params.bFastBuild = true;
    params.bCommitMeshDescription = false;
    params.bMarkPackageDirty = false;
    const bool built = mesh->BuildFromMeshDescriptions(descriptions, params);
    if (!built)
        UE_LOG(LogTemp, Fatal, TEXT("Failed to construct foliage mesh %s"), name);
    for (int k = 0; k < lods.Num(); k++)
    {
        mesh->GetRenderData()->ScreenSize[k].Default = sizes[k];
        const auto &render = mesh->GetRenderData()->LODResources[k];
        if (render.GetNumVertices() != lods[k].p.Num() || render.GetNumTriangles() * 3 != lods[k].i.Num())
            UE_LOG(LogTemp, Fatal, TEXT("Unexpected topology in indexed %s LOD %d"), name, k);
    }
    return mesh;
}

UInstancedStaticMeshComponent *FValley::instances(UStaticMesh *mesh, bool shadows, int endDistance)
{
    auto *batch = NewObject<UInstancedStaticMeshComponent>(root);
    root->AddInstanceComponent(batch);
    batch->SetCanEverAffectNavigation(false);
    batch->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    batch->SetGenerateOverlapEvents(false);
    batch->SetCastShadow(shadows);
    batch->SetStaticMesh(mesh);
    batch->SetMobility(EComponentMobility::Movable);
    batch->SetCullDistances(endDistance * 82, endDistance * 100);
    // Small plants and pebbles are subpixel in the reflected view.
    // The reflection uses a separate stand of shoreline trees.
    batch->SetHiddenInSceneCapture(true);
    batch->RegisterComponent();
    return batch;
}
