#pragma once
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Valley.h"

// Opt-in diagnostics of the actual dressing room poses. Record bone
// transforms in garment space. A scan of the imported bind mesh can
// then be replayed offline against the two strips, the coat and the hat.
namespace Livery
{
inline bool measureActor()
{
    static const bool measure = FParse::Param(FCommandLine::Get(), TEXT("FitProbe")) &&
                                FParse::Param(FCommandLine::Get(), TEXT("WeaveProbe"));
    return measure;
}

inline void recordPose(FValley &v, const Geo &geometry, int straps, const FTransform &shaft)
{
    using namespace Spring;
    const auto &actor = v.rider;
    auto buffer = [](const FString &path, const void *p, int64 bytes) {
        if (!FFileHelper::SaveArrayToFile(TArrayView<const uint8>(static_cast<const uint8 *>(p), bytes), *path))
            UE_LOG(LogTemp, Fatal, TEXT("Cannot record outfit topology"));
    };
    if (v.frame == 1)
    {
        FString bones = TEXT("id,name,x,y,z\n");
        for (const auto &entry : actor.index)
        {
            V r = actor.rest(entry.Value) - actor.saddle;
            bones.Appendf(TEXT("%d,%s,%.8f,%.8f,%.8f\n"), entry.Value, *entry.Key.ToString(), r.X, r.Y, r.Z);
        }
        FFileHelper::SaveStringToFile(bones, *(v.proof / TEXT("stature.csv")),
                                      FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
        auto *section = v.bonnet->GetProcMeshSection(0);
        if (!section)
            UE_LOG(LogTemp, Fatal, TEXT("No hat section"));
        TArray<FVector3f> shape;
        for (const auto &p : section->ProcVertexBuffer)
            shape.Emplace(p.Position);
        buffer(v.proof / TEXT("hat.bin"), shape.GetData(), shape.Num() * sizeof(FVector3f));
        buffer(v.proof / TEXT("hat_faces.bin"), section->ProcIndexBuffer.GetData(),
               section->ProcIndexBuffer.Num() * sizeof(uint32));
        buffer(v.proof / TEXT("cloth_faces.bin"), geometry.i.GetData(), geometry.i.Num() * sizeof(int32));
    }
    TUniquePtr<FArchive> file(IFileManager::Get().CreateFileWriter(*(v.proof / TEXT("outfit.bin")),
                                                                   v.frame == 1 ? 0 : FILEWRITE_Append));
    if (!file)
        UE_LOG(LogTemp, Fatal, TEXT("Cannot open outfit proof"));
    TArray<FVector3f, TInlineAllocator<720>> points;
    V first(double(v.frame), actor.joints.Num(), straps);
    points.Emplace(first);
    for (const auto &joint : actor.joints)
    {
        points.Emplace(joint.at);
        points.Emplace(joint.turn.RotateVector(X));
        points.Emplace(joint.turn.RotateVector(Y));
    }
    const auto &hat = v.hatShape;
    for (V shape : {hat.curl, hat.scallop, hat.wave, hat.tip, hat.crease})
        points.Emplace(shape);
    for (int j = 0; j < straps; ++j)
        points.Emplace(geometry.p[j] * .01);
    file->Serialize(points.GetData(), points.Num() * sizeof(FVector3f));
    if (!file->Close())
        UE_LOG(LogTemp, Fatal, TEXT("Cannot finish outfit proof"));

    // Sample the broom in the same space as every stitch, including
    // classic flight and studies where Pip is not present.
    file.Reset(IFileManager::Get().CreateFileWriter(*(v.proof / TEXT("shaft.bin")),
                                                    v.frame == 1 ? 0 : FILEWRITE_Append));
    if (!file)
        UE_LOG(LogTemp, Fatal, TEXT("Cannot open broom proof"));
    FVector3f broom[] = {FVector3f(shaft.GetLocation() * .01), FVector3f(shaft.GetRotation().RotateVector(X)),
                         FVector3f(shaft.GetRotation().RotateVector(Z))};
    file->Serialize(broom, sizeof(broom));
    if (!file->Close())
        UE_LOG(LogTemp, Fatal, TEXT("Cannot finish broom proof"));

    // The tangent under the pelvis can be a poor floor approximation
    // at the edge of a flagstone or over two differently pitched facets.
    // Record the real floor in a 10 cm grid around the body for the
    // offline check, including stones, wheel ruts and the porch deck.
    static const bool floorTest = FParse::Param(FCommandLine::Get(), TEXT("SoleProbe"));
    if (floorTest && (v.frame == 1 || !v.door.flying()))
    {
        file.Reset(IFileManager::Get().CreateFileWriter(*(v.proof / TEXT("footing.bin")),
                                                        v.frame == 1 ? 0 : FILEWRITE_Append));
        if (!file)
            UE_LOG(LogTemp, Fatal, TEXT("Cannot open footing proof"));
        if (!v.door.flying())
        {
            const FTransform root = v.door.frame(v);
            const V centre = root.GetLocation() * .01;
            // Keep submillimetre XY. The flight log rounds to mm,
            // enough to resemble a sliding sole at 120 or 240 Hz.
            FVector3f axes[] = {FVector3f(v.frame, float(centre.X), float(centre.Y)),
                                FVector3f(root.GetRotation().RotateVector(X)),
                                FVector3f(root.GetRotation().RotateVector(Y)),
                                FVector3f(root.GetRotation().RotateVector(Z))};
            file->Serialize(axes, sizeof(axes));
            float sample[33][33];
            for (int i = -16; i <= 16; ++i)
                for (int j = -16; j <= 16; ++j)
                    sample[i + 16][j + 16] =
                        float(v.door.footHeight(v, centre + V(.1 * i, .1 * j, 0.)) - centre.Z);
            file->Serialize(sample, sizeof(sample));
        }
        if (!file->Close())
            UE_LOG(LogTemp, Fatal, TEXT("Cannot finish footing proof"));
    }
}
} // namespace Livery
