#pragma once
#include "SpringGeometry.h"
#include "Loam.h"

namespace Workshop
{
// Ground clearance, planting and the render mesh share the same samples.
// Coordinates run down the path from the sill and across the paved strip.
struct Walk
{
    static constexpr int Middle = 59;
    int across = 2 * Middle + 1;
    static constexpr double Step = .036;
    Spring::V sill, along, side;
    int rows = 0;
    TArray<uint8> relief;
    double lift(Spring::V p) const
    {
        auto d = p - sill;
        double u = (d | along) / Step;
        double v = (d | side) / Step + Middle;
        if (u < 0. || v < 0. || u >= rows - 1 || v >= across - 1)
            return 0.;
        int i = int(u) * across + int(v);
        double a = u - int(u), b = v - int(v);
        double start = relief[i] * (1. - b) + relief[i + 1] * b;
        double end = relief[i + across] * (1. - b) + relief[i + across + 1] * b;
        return (start * (1. - a) + end * a) * .00025;
    }
};
struct Plant
{
    FTransform place;
    int kind;
};
struct Approach
{
    Loam soil;
    TArray<Walk> lanes;
    TMap<FIntPoint, TArray<Plant>> tufts;
    // Terrain and input lookahead keep their metre-scale surface. These
    // offsets only matter to the feet, plants and details close to it.
    double lift(Spring::V p) const
    {
        for (const Walk &walk : lanes)
            if (Spring::V::DistSquared2D(walk.sill, p) < 484.)
                if (double height = walk.lift(p); height > 0.)
                    return height;
        return 0.;
    }
};
} // namespace Workshop
