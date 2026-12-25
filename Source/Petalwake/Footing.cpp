#include "Valley.h"
#include "Engine/Texture2D.h"
#include "RHI.h"

using namespace Spring;
namespace
{
// 12.5 cm samples, enough to give each fence post and pair of feet a
// separate contact. The atlas is built once from the actual geometry.
constexpr int TileSize = 512, AtlasW = 4 * TileSize, AtlasH = 2 * TileSize;
constexpr double Resolution = TileSize / 64.;
int origin(int index)
{
    return (index % 4) * TileSize + (index / 4) * TileSize * AtlasW;
}

void soften(const TArray64<uint8> &source, TArray64<uint8> &out, int radius, bool across)
{
    int stride = across ? 1 : AtlasW, step = across ? AtlasW : 1;
    int width = across ? AtlasW : AtlasH, height = across ? AtlasH : AtlasW;
    for (int j = 0; j < height; ++j)
    {
        int sum = 0, first = j * step;
        for (int i = 0; i < radius; i++)
            sum += source[first + i * stride];
        for (int i = 0; i < width; ++i)
        {
            if (i + radius < width)
                sum += source[first + (i + radius) * stride];
            if (i > radius)
                sum -= source[first + (i - radius - 1) * stride];
            out[first + i * stride] = sum / (2 * radius + 1);
        }
    }
}
} // namespace

void FValley::groundContacts(const Geo &mesh, V location, const FRotator &bearing, int siteIndex)
{
    if (!siteIndex)
        footings.SetNumZeroed(AtlasW * AtlasH);
    check(siteIndex >= 0 && siteIndex < 8);
    // The final tile is a tighter projection onto the raised wooden
    // floor. The underside supports should not shade the walking surface.
    const bool balcony = siteIndex == 7;
    double density = balcony ? Resolution * 4. : Resolution;
    TArray<V> local;
    local.Reserve(mesh.p.Num());
    FQuat rot = bearing.Quaternion();
    V originShift = balcony ? door.porch.floorCenter() - location : V::ZeroVector;
    for (auto &point : mesh.p)
    {
        V p = rot.RotateVector(point) * .01 - originShift;
        double dz = balcony ? p.Z : location.Z + p.Z - height(p.X + location.X, p.Y + location.Y);
        local.Emplace(p.X * density + TileSize * .5 - .5, p.Y * density + TileSize * .5 - .5, dz);
    }
    uint8 *image = footings.GetData() + origin(siteIndex);
    // Orthographic projection onto the ground. A higher surface occludes
    // less skylight, and hidden faces never accumulate repeated attenuation.
    for (int n = 0; n < mesh.i.Num(); n += 3)
    {
        V a = local[mesh.i[n]], b = local[mesh.i[n + 1]], c = local[mesh.i[n + 2]];
        if (balcony && (FMath::Max3(a.Z, b.Z, c.Z) < .028 || FMath::Min3(a.Z, b.Z, c.Z) < -.06))
            continue;
        if (FMath::Min3(a.Z, b.Z, c.Z) > 3.3 || FMath::Max3(a.Z, b.Z, c.Z) < -1.32)
            continue;
        V e = b - a, f = c - a;
        double area = e.X * f.Y - e.Y * f.X;
        if (fabs(area) < .0001)
            continue;
        int lx = FMath::Max(9, FMath::CeilToInt(FMath::Min3(a.X, b.X, c.X)));
        int ly = FMath::Max(9, FMath::CeilToInt(FMath::Min3(a.Y, b.Y, c.Y)));
        int rx = FMath::Min(TileSize - 10, FMath::FloorToInt(FMath::Max3(a.X, b.X, c.X)));
        int ry = FMath::Min(TileSize - 10, FMath::FloorToInt(FMath::Max3(a.Y, b.Y, c.Y)));
        for (int y = ly; y <= ry; ++y)
            for (int x = lx; x <= rx; ++x)
            {
                double u = ((x - a.X) * f.Y - (y - a.Y) * f.X) / area;
                double v = (e.X * (y - a.Y) - e.Y * (x - a.X)) / area;
                if (u < 0 || v < 0 || u + v > 1.)
                    continue;
                double h = FMath::Max(0., a.Z + u * e.Z + v * f.Z);
                uint8 &light = image[x + y * AtlasW];
                light = FMath::Max(light, uint8(254 * smooth(3.32, 0., h) / (1. + 1.13 * h)));
            }
    }
}

void FValley::rootShadow(V center, double radius)
{
    // All exposed rocks also leave a soft mark on the terrain mesh itself.
    // The spring snow and close-up garden get a sharper inner shadow.
    int ix = FMath::RoundToInt((center.X + Limit) / Grid), iy = FMath::RoundToInt((center.Y + Limit) / Grid);
    int cells = FMath::CeilToInt((radius + .96) / Grid);
    for (int y = iy - cells; y <= iy + cells; y++)
        for (int x = ix - cells; x <= ix + cells; x++)
        {
            if (x < 0 || y < 0 || x >= Width || y >= Width)
                continue;
            double d2 = FMath::Square(x * Grid - Limit - center.X) + FMath::Square(y * Grid - Limit - center.Y);
            double shadow = smooth(FMath::Square(radius + 1.42), .0, d2) * sat(radius * 1.04);
            uint8 &shade = treeShade[y * Width + x];
            shade = FMath::Max(shade, uint8(236 * shadow));
        }
    for (int site = 0; site < route.Num(); site++)
    {
        V d = center - route[site].pos;
        if (FMath::Max(fabs(d.X), fabs(d.Y)) > 29.)
            continue;
        double u = TileSize * .5 + d.X * Resolution - .5, v = TileSize * .5 + d.Y * Resolution - .5;
        double r = radius * Resolution;
        int sz = FMath::CeilToInt(r);
        uint8 *image = footings.GetData() + origin(site);
        for (int y = FMath::Max(12, int(v) - sz); y <= FMath::Min(TileSize - 13, int(v) + sz); ++y)
            for (int x = FMath::Max(12, int(u) - sz); x <= FMath::Min(TileSize - 13, int(u) + sz); ++x)
            {
                double weight = smooth(r * r, 0., FMath::Square(x - u) + FMath::Square(y - v));
                uint8 &light = image[x + y * AtlasW];
                light = FMath::Max(light, uint8(211 * weight));
            }
    }
}

void FValley::bakeContacts()
{
    TArray64<uint8> tmp, nearShade, farShade;
    for (auto *buffer : {&tmp, &nearShade, &farShade})
        buffer->SetNumUninitialized(footings.Num());
    soften(footings, tmp, 1, true);
    soften(tmp, nearShade, 1, false);
    soften(nearShade, tmp, 4, true);
    soften(tmp, farShade, 4, false);
    soften(farShade, tmp, 6, true);
    soften(tmp, farShade, 6, false);
    for (int i = 0; i < footings.Num(); ++i)
        footings[i] = uint8(.24 * footings[i] + .37 * nearShade[i] + .39 * farShade[i]);

    auto *map = UTexture2D::CreateTransient(AtlasW, AtlasH, PF_G8, NAME_None, footings);
    map->SRGB = false;
    map->AddressX = map->AddressY = TA_Clamp;
    map->Filter = TF_Bilinear;
    map->NeverStream = true;
    map->UpdateResource();
    for (auto name : {TEXT("Firn"), TEXT("Ground"), TEXT("Causeway"), TEXT("Foundry")})
    {
        auto *surface = CastChecked<UMaterialInstanceDynamic>(material(name));
        surface->SetTextureParameterValue(TEXT("Footing"), map);
        // The tight tile spans both halves of the timber floor. The
        // coarser terrain tile stays centred on the original supports.
        bool timber = FCString::Strcmp(name, TEXT("Foundry")) == 0;
        V porch = timber ? door.porch.floorCenter() : door.porch.base;
        surface->SetVectorParameterValue(TEXT("Balcony"), C(porch.X, porch.Y, porch.Z, 1));
        if (timber)
            continue;
        for (int i = 0; i < route.Num(); i++)
        {
            V p = route[i].pos;
            surface->SetVectorParameterValue(FName(*FString::Printf(TEXT("Home%d"), i)), C(p.X, p.Y, p.Z - 9., 1));
        }
    }
    footings.Empty();
}
