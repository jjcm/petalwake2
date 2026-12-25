#include "Waterline.h"
#include "Engine/Texture2D.h"
#include "Misc/Crc.h"
#include "Misc/FileHelper.h"
#include "Serialization/MemoryReader.h"

namespace Spring::Waterline
{
namespace
{
// Forty-six metres of water might contain only a single foot of
// exposed rock. Allocate samples only beside a measured intersection.
constexpr float Side = 4.f, Margin = .564f;
constexpr int Sheet = 4096, Top = 256, Origin = 512;
constexpr int Grid = Origin * 2;
static_assert(Grid * Grid == Sheet * Top);

struct Master
{
    TArray<V> points;
    TArray<int32> triangles;
};
bool read(TMap<FName, Master> &profiles)
{
    TArray<uint8> bytes;
    if (!FFileHelper::LoadFileToArray(bytes, *(FPaths::ProjectContentDir() / TEXT("Valley/Streams.pwv"))) ||
        bytes.Num() < 16)
        return false;
    FMemoryReader in(bytes);
    uint32 magic, count, size, crc;
    in << magic << count << size << crc;
    if (magic != 0x31544557 || count > 64 || int64(size) != bytes.Num() - 16 ||
        FCrc::MemCrc32(bytes.GetData() + 16, size) != crc)
        return false;
    for (uint32 i = 0; i < count; ++i)
    {
        ANSICHAR id[17] = {};
        uint32 n = 0, m = 0;
        in.Serialize(id, 16);
        in << n << m;
        if (!n || !m || n > 65535u || m % 3 || m > 65535 * 12 ||
            in.TotalSize() - in.Tell() < int64(12 * n + 2 * m))
            return false;
        FName name(ANSI_TO_TCHAR(id));
        auto &part = profiles.Add(name);
        part.points.SetNumUninitialized(n);
        part.triangles.SetNumUninitialized(m);
        for (auto &p : part.points)
        {
            float x, y, z;
            in << x << y << z;
            p = V(x, y, z);
            if (p.ContainsNaN())
                return false;
        }
        for (int32 &j : part.triangles)
        {
            uint16 index;
            in << index;
            if (index >= n)
                return false;
            j = index;
        }
    }
    return !in.IsError() && in.AtEnd();
}
} // namespace

Survey::Survey(FValley &world) : valley(world), began(FPlatformTime::Seconds())
{
    active = !FParse::Param(FCommandLine::Get(), TEXT("NoWaterline")) &&
             !FParse::Param(FCommandLine::Get(), TEXT("SimOnly"));
    if (active)
    {
        TMap<FName, Master> profiles;
        if (read(profiles))
        {
            for (const auto &entry : profiles)
            {
                if (const auto *group = valley.riverShoes.Find(entry.Key))
                {
                    intersect(entry.Value.points, entry.Value.triangles, *group);
                    ++carvings;
                }
            }
        }
        else
            UE_LOG(LogTemp, Warning, TEXT("Waterline could not read Streams.pwv"));
    }
    valley.riverShoes.Empty();
}

void Survey::pebbles(const Geo &g, const TArray<FTransform> &group)
{
    if (!active)
        return;
    TArray<V> points;
    points.Reserve(g.p.Num());
    for (const auto &p : g.p)
        points.Add(p * .01);
    int before = stones;
    intersect(points, g.i, group);
    pebblesAtWater += stones - before;
}

void Survey::intersect(const TArray<V> &points, const TArray<int32> &triangles, const TArray<FTransform> &group)
{
    TArray<V> corners;
    corners.SetNumUninitialized(points.Num());
    V box(.0);
    for (const V &p : points)
        box = box.ComponentMax(p.GetAbs());
    for (const auto &shape : group)
    {
        const V o = shape.GetLocation() * .01;
        const V extent = box * shape.GetScale3D();
        const double radius = extent.Size();
        if (radius < .118 || fabs(o.X) > 2044 || fabs(o.Y) > 2044)
            continue;
        const double water = valley.water(o.X, o.Y);
        if (fabs(o.Z - water) > radius * 1.35 + .18)
            continue;
        // The analytic swell moves on top of the mean plane. The bank
        // map records that plane. The wave shader moves the contact line.
        double lo = 1.e8, hi = -1.e8;
        for (int j = 0; j < points.Num(); ++j)
        {
            V p = o + shape.TransformVector(points[j]);
            p.Z -= valley.water(p.X, p.Y);
            corners[j] = p;
            lo = FMath::Min(lo, p.Z);
            hi = FMath::Max(hi, p.Z);
        }
        if (lo >= 0. || hi <= .006)
            continue;
        const int start = edges.Num();
        const float energy = float((.18 + .82 * smooth(.014, .31, hi)) * smooth(.107, .647, radius));
        if (energy < .019f)
            continue;
        auto cross = [](V a, V b) { return a + (b - a) * (a.Z / (a.Z - b.Z)); };
        for (int j = 0; j + 2 < triangles.Num(); j += 3)
        {
            V a = corners[triangles[j]], b = corners[triangles[j + 1]], c = corners[triangles[j + 2]];
            const bool ab = (a.Z < .0) != (b.Z < .0), ac = (a.Z < .0) != (c.Z < .0);
            if (!ab && !ac)
                continue;
            if (ab && ac)
                add(cross(a, b), cross(a, c), o, energy);
            else if (ab)
                add(cross(b, a), cross(b, c), o, energy);
            else
                add(cross(c, a), cross(c, b), o, energy);
        }
        if (edges.Num() > start)
            ++stones;
    }
}

void Survey::add(V p, V q, V origin, float energy)
{
    V axis = q - p;
    if (axis.SizeSquared2D() < 1.e-10)
        return;
    V n = (Z ^ axis).GetSafeNormal();
    if (((p - origin) | n) < 0.)
        n = -n;
    const int32 segment =
        edges.Add({{float(p.X), float(p.Y)}, {float(q.X), float(q.Y)}, {float(n.X), float(n.Y)}, energy});
    // Include an extra texel in every direction. The duplicate edge
    // texels of neighbouring tiles share precisely the same world grid.
    const double pad = Margin + .196;
    const V low = (p.ComponentMin(q) - V(pad)) / Side;
    const V high = (p.ComponentMax(q) + V(pad)) / Side;
    const int x1 = FMath::Min(Origin - 1, FMath::FloorToInt(high.X));
    const int y1 = FMath::Min(Origin - 1, FMath::FloorToInt(high.Y));
    for (int y = FMath::Max(-Origin, FMath::FloorToInt(low.Y)); y <= y1; ++y)
        for (int x = FMath::Max(-Origin, FMath::FloorToInt(low.X)); x <= x1; ++x)
        {
            FIntPoint key(x, y);
            int32 &serial = book.FindOrAdd(key);
            if (!serial)
                serial = 1 + tiles.Add(Tile{key, {}});
            tiles[serial - 1].parts.Add(segment);
        }
}

void Survey::publish()
{
    if (!active || tiles.IsEmpty())
        return;
    int stride = 64;
    auto across = [&]() { return Sheet / stride; };
    auto high = [&]() { return FMath::DivideAndRoundUp(tiles.Num(), across()); };
    while (stride > 24 && (high() > 250 || high() * stride > Sheet - Top))
        stride -= 2;
    if (high() > 255 || across() > 255 || high() * stride > 8192 - Top)
    {
        UE_LOG(LogTemp, Warning, TEXT("Too many waterline cells: %d"), tiles.Num());
        return;
    }
    const int height = Top + high() * stride;
    const int interior = stride - 2;
    TArray64<uint8> pixels;
    pixels.SetNumZeroed(int64(Sheet) * height * 4);
    FColor *output = reinterpret_cast<FColor *>(pixels.GetData());
    const float resolution = interior / Side;
    // Raster cells separately. There are no cross-page writes on
    // worker threads, even when two adjacent stones meet at a corner.
    ParallelFor(tiles.Num(), [&](int i) {
        const Tile &tile = tiles[i];
        int column = i % across(), row = i / across();
        int key = (tile.at.Y + Origin) * Grid + tile.at.X + Origin;
        output[key] = FColor(uint8(column), uint8(row), 255, 255);
        FColor *base = output + column * stride + Sheet * (Top + row * stride);
        const float x = tile.at.X * Side, y = tile.at.Y * Side;
        const float margin = Margin * resolution;
        const float inv = 1.f / (margin * margin);
        for (int index : tile.parts)
        {
            const auto &part = edges[index];
            const FVector2f a = (part.a - FVector2f(x, y)) * resolution + FVector2f(.5f, .5f);
            const FVector2f b = (part.b - FVector2f(x, y)) * resolution + FVector2f(.5f, .5f);
            const FVector2f axis = b - a;
            const float run = 1.f / FMath::Max(axis.SizeSquared(), 1.e-9f);
            const int u0 = FMath::Max(0, FMath::CeilToInt(FMath::Min(a.X, b.X) - margin));
            const int u1 = FMath::Min(stride - 1, FMath::FloorToInt(FMath::Max(a.X, b.X) + margin));
            const int v0 = FMath::Max(0, FMath::CeilToInt(FMath::Min(a.Y, b.Y) - margin));
            const int v1 = FMath::Min(stride - 1, FMath::FloorToInt(FMath::Max(a.Y, b.Y) + margin));
            const FColor detail(0, uint8(127.5f + 127.f * part.normal.X), uint8(127.5f + 127.f * part.normal.Y),
                                uint8(255.f * part.energy + .5f));
            for (int v = v0; v <= v1; ++v)
                for (int u = u0; u <= u1; ++u)
                {
                    FVector2f delta = FVector2f(float(u), float(v)) - a;
                    delta -= axis * FMath::Clamp((delta | axis) * run, .0f, 1.f);
                    float dist = delta.SizeSquared() * inv;
                    if (dist >= 1.f)
                        continue;
                    FColor &sink = base[v * Sheet + u];
                    const int coverage = FMath::RoundToInt(255.f * (1.f - FMath::Sqrt(dist)));
                    if (sink.R >= coverage)
                        continue;
                    sink = detail;
                    sink.R = uint8(coverage);
                }
        }
    });
    auto *map = UTexture2D::CreateTransient(Sheet, height, PF_B8G8R8A8, NAME_None, pixels);
    map->SRGB = false;
    map->AddressX = map->AddressY = TA_Clamp;
    map->Filter = TF_Bilinear;
    map->NeverStream = true;
    map->UpdateResource();
    valley.tide->SetTextureParameterValue(TEXT("Waterline"), map);
    valley.tide->SetVectorParameterValue(TEXT("Sections"),
                                         FLinearColor(1.f / Sheet, 1.f / height, float(interior), 1.f));
    double elapsed = (FPlatformTime::Seconds() - began) * 1000.;
    UE_LOG(LogTemp, Display,
           TEXT("Waterline %d stones (%d clasts), %d edges, %d tiles, %.2f cm/texel, %.1f MiB, %.1f ms"), stones,
           pebblesAtWater, edges.Num(), tiles.Num(), 100. / resolution, double(pixels.Num()) / 1048576., elapsed);
    FString dest;
    if (FParse::Param(FCommandLine::Get(), TEXT("WoodlandProbe")) &&
        FParse::Value(FCommandLine::Get(), TEXT("ProofDir="), dest) && !dest.IsEmpty())
    {
        FString log =
            FString::Printf(TEXT("stones,pebbles,meshes,edges,tiles,pitch_mm,width,height,cell,crc32\n%d,%d,%d,%"
                                 "d,%d,%.4f,%d,%d,%d,%u\n"),
                            stones, pebblesAtWater, carvings, edges.Num(), tiles.Num(), 1000. / resolution, Sheet,
                            height, interior, FCrc::MemCrc32(pixels.GetData(), pixels.Num()));
        FFileHelper::SaveStringToFile(log, *(dest / TEXT("river_edge.csv")),
                                      FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
        if (FParse::Param(FCommandLine::Get(), TEXT("SampleWaterline")))
            FFileHelper::SaveArrayToFile(pixels, *(dest / TEXT("waterline.bgra")));
    }
}
} // namespace Spring::Waterline
