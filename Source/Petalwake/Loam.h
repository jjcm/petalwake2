#pragma once
#include "SpringGeometry.h"

struct FValley;
namespace Workshop
{
struct Site;

// A sparse replacement for the two-metre ground triangles around a
// landing. Keep the rest of the valley and its long-range LOD unchanged.
struct Loam
{
    using V = Spring::V;
    struct Mark
    {
        float z = 0, bare = 0, packed = 0, dark = 0, lip = 0;
        void press(double relief, double dirt, double rut, double shade, double ridge = 0.)
        {
            z += relief;
            bare = FMath::Max(bare, float(Spring::sat(dirt)));
            packed = FMath::Max(packed, float(Spring::sat(rut)));
            dark = 1.f - (1.f - dark) * (1.f - Spring::sat(shade));
            lip = FMath::Max(lip, float(Spring::sat(ridge)));
        }
    };
    static constexpr int Detail = 64, Pitch = Detail + 1;
    static constexpr double Interval = 2. / Detail;
    struct Cell
    {
        TArray<Mark> grid;
        Mark &at(int x, int y) { return grid[x * Pitch + y]; }
        const Mark &at(int x, int y) const { return grid[x * Pitch + y]; }
        Cell() { grid.SetNum(Pitch * Pitch); }
    };
    struct Root
    {
        V point;
        double span, height, angle, lean;
        int kind;
    };
    TMap<FIntPoint, Cell> cells;
    TSet<FIntPoint> plots;
    TArray<Root> roots;
    void cart(Site &site, V nearWheel, V farWheel, V handle, V highGrip);
    void base(Site &site, V centre, double radius, bool post);
    void stake(Site &site, V centre);
    void settle(FValley &valley);
    void draw(FValley &valley) const;
    bool replaces(int x, int y) const { return cells.Contains(FIntPoint(x, y)); }
    Mark sample(double x, double y) const;
    double height(V p) const { return sample(p.X, p.Y).z; }
    bool grow(FTransform &plant, bool flower) const;
};
} // namespace Workshop
