#pragma once
#include "SpringGeometry.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace Spring
{
struct Sample
{
    uint16 Bed, Surface;
    uint8 Stone, Forest, Meadow, Path;
};
static_assert(sizeof(Sample) == 8);
struct Terrain
{
    static constexpr int Limit = 2560, Grid = 2, Width = Limit + 1, Chunk = 128;
    static constexpr int PassX = -896, PassY = -1152, PassSpan = 512, PassSide = PassSpan + 1;
    TArray<uint8> data;
    TArray<uint8> cirque;

    void readTerrain()
    {
        const FString path = FPaths::ProjectContentDir() / TEXT("Valley/Spring.pwv");
        if (!FFileHelper::LoadFileToArray(data, *path) || data.Num() != sizeof(Sample) * Width * Width)
            UE_LOG(
                LogTemp, Fatal,
                TEXT(
                    "Missing or incomplete terrain at %s. See Tools/watershed.py and DirectoriesToAlwaysStageAsUFS."),
                *path);
        const FString plate = FPaths::ProjectContentDir() / TEXT("Valley/Cirque.pwv");
        if (!FFileHelper::LoadFileToArray(cirque, *plate) || cirque.Num() != sizeof(uint16) * PassSide * PassSide)
            UE_LOG(LogTemp, Fatal, TEXT("Incomplete pass survey at %s. Rebuild with Tools/Geology/cirque.py"),
                   *plate);
    }
    FORCEINLINE const Sample &grid(int x, int y) const
    {
        x = FMath::Clamp((x + Limit) / Grid, 0, Width - 1);
        y = FMath::Clamp((y + Limit) / Grid, 0, Width - 1);
        return reinterpret_cast<const Sample *>(data.GetData())[y * Width + x];
    }
    FORCEINLINE const Sample &biome(double x, double y) const
    {
        return grid(FMath::FloorToInt(x + 1.), FMath::FloorToInt(y + 1.));
    }
    static int tileStep(int tx, int ty)
    {
        // A fine grid spans the coast, all addresses and the river corridor.
        const int x = tx * Chunk + Chunk / 2, y = ty * Chunk + Chunk / 2;
        if (x >= PassX && x < PassX + PassSpan && y >= PassY && y < PassY + PassSpan)
            return 1;
        if (x >= -1024 && x < 1536 && abs(y) < 896)
            return 2;
        if (y >= -1280 && y < -896 && x >= -1152 && x < 512)
            return 2;
        if (y >= 896 && y < 1280 && x >= -384 && x < 768)
            return 2;
        if (x < -1024 && abs(y) < 384)
            return 2;
        if (x > 1664 || x < -2048 || abs(y) > 1792)
            return 8;
        return 4;
    }
    // Coarse and fine tiles meet at the same straight edge. Query that
    // edge in the flight floor and plant placement as well as the mesh.
    // A raw 2 m point can be many metres off the 8 m cliff silhouette.
    FORCEINLINE double bedAt(int x, int y) const
    {
        // The perimeter stays on the longer segments of the surrounding
        // terrain. All interior integer points come from the finer plate.
        if (x > PassX && x < PassX + PassSpan && y > PassY && y < PassY + PassSpan)
            return reinterpret_cast<const uint16 *>(cirque.GetData())[(y - PassY) * PassSide + (x - PassX)];
        if ((x % Chunk && y % Chunk) || (!(x % 8) && !(y % 8)))
            return grid(x, y).Bed;
        int tx = (x + Limit) / Chunk - Limit / Chunk, ty = (y + Limit) / Chunk - Limit / Chunk;
        bool across = y % Chunk == 0;
        int step = FMath::Max(tileStep(tx, ty), tileStep(tx - int(!across), ty - int(across)));
        int rem = ((across ? x : y) + Limit + Chunk) % step;
        if (!rem)
            return grid(x, y).Bed;
        int a = x - (across ? rem : 0), b = y - (across ? 0 : rem);
        double l = grid(a, b).Bed, r = grid(a + (across ? step : 0), b + (across ? 0 : step)).Bed;
        return FMath::Lerp(l, r, double(rem) / step);
    }
    // Above the waterways the steepest direction can cross several
    // height contours in a single sample. A fixed diagonal then cuts
    // a thin spur into separate pyramids. Keep the supported edge and
    // interpolate the floor in the same pair of triangles as land().
    FORCEINLINE bool opposite(int x, int y, int step, double a, double c) const
    {
        if (FMath::Max(a, c) < (421. + 96.) * 40.)
            return false;
        double b = bedAt(x + step, y), d = bedAt(x, y + step);
        if (fabs(a + c - b - d) < 4.)
            return false;
        if (FMath::Min(b, d) > FMath::Max(a, c) + 9.)
            return true;
        if (FMath::Min(a, c) > FMath::Max(b, d) + 9.)
            return false;
        return fabs(a - c) > fabs(b - d) + 6.;
    }
    FORCEINLINE bool opposite(int x, int y, int step) const
    {
        return opposite(x, y, step, bedAt(x, y), bedAt(x + step, y + step));
    }
    template <bool Wet> double surface(double x, double y) const
    {
        int step = Wet ? Grid : tileStep(FMath::FloorToInt(x / Chunk), FMath::FloorToInt(y / Chunk));
        int a = step * FMath::FloorToInt(x / step), b = step * FMath::FloorToInt(y / step);
        double u = (x - a) / step, v = (y - b) / step;
        auto value = [&](int ix, int iy) -> double { return Wet ? grid(ix, iy).Surface : bedAt(ix, iy); };
        double p = value(a, b), q = value(a + step, b + step);
        double raw;
        if (!Wet && opposite(a, b, step, p, q))
        {
            double r = value(a + step, b), s = value(a, b + step);
            raw = u + v <= 1. ? (1 - u - v) * p + u * r + v * s : (1 - v) * r + (1 - u) * s + (u + v - 1) * q;
        }
        else
            raw = u > v ? (1 - u) * p + (u - v) * value(a + step, b) + v * q
                        : (1 - v) * p + (v - u) * value(a, b + step) + u * q;
        return raw * .025 - (Wet ? 0 : 96);
    }
    FORCEINLINE double height(double x, double y) const
    {
        return surface<false>(x, y);
    }
    FORCEINLINE double water(double x, double y) const
    {
        return surface<true>(x, y);
    }
    FORCEINLINE double floorZ(double x, double y) const
    {
        return FMath::Max(height(x, y), water(x, y));
    }
    V landNormal(double x, double y, double r = 2) const
    {
        return V(height(x - r, y) - height(x + r, y), height(x, y - r) - height(x, y + r), r * 2).GetSafeNormal();
    }
    V groundAt(double x, double y) const
    {
        return {x, y, height(x, y)};
    }
};

inline double river(double x)
{
    return 98 * sin(x * .006) + 48 * sin(x * .0123 + .8) + .08 * x;
}
inline double tributary(double y)
{
    return -91. + 65. * sin(y * .0072) - .185 * y + 19. * sin(y * .024);
}
struct Stop
{
    const TCHAR *name;
    const TCHAR *parcel;
    V pos;
};
struct Obstacle
{
    V center;
    double radius, top;
    bool tree;
};
struct OrchardCrown
{
    V base;
    double h;
    bool flowering;
    static FIntPoint cell(V p)
    {
        return {FMath::FloorToInt(p.X / 32.), FMath::FloorToInt(p.Y / 32.)};
    }
};
enum class Spark
{
    Petal,
    Leaf,
    Drop,
    Haze,
    Firefly,
    Wind,
    Seed,
    Crystal,
    Vapour
};
struct Fleck
{
    V p, v;
    C color;
    double life, size;
    bool wet;
    Spark kind = Spark::Petal;
    double phase = 0, age = 0;
    V outward = V::ZeroVector;
    double swirl = 1.;
    int plant = 0;
    // Loose heads move in the roll shed on their side of the broom.
    // A later change of heading only affects newly entrained petals.
    V center = V::ZeroVector, drift = V::ZeroVector;
    double pressure = 0., radius = 0.;
};
} // namespace Spring
