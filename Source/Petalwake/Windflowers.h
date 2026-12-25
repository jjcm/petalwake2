#pragma once

#include "Wildflower.h"
#include "Watershed.h"

namespace Wildflower
{
// Irregular sweeps of anemones along a wind-scoured shoulder above Gull
// Point. The same populations drive individual blossoms, the distant view
// and the petals caught up in the broom's vortex.
inline double shoulder(double x, double y)
{
    if (x < 470. || x > 1110. || y < 84. || y > 570.)
        return 0.;
    double t = y - 288. - .288 * (x - 711.);
    double east = x - 710. + .13 * t;
    double out = (x - 929.) * .0063;
    double cape = (y - 360. - .163 * (x - 904.)) * .0114;
    double main = FMath::Square(east / 238.) + FMath::Square(t / 136.);
    double shelf = out * out + cape * cape;
    double edge = noise(x, y, 47.) + .37 * noise(x, y, 16.);
    double hill = smooth(1.189, .374, FMath::Min(main, shelf) + .334 * edge);
    return hill * smooth(15., 32., FMath::Sqrt(FMath::Square(x - 826.) + FMath::Square(y - 308.)));
}

inline double windflowers(double x, double y, double z, const Sample &site)
{
    double hill = shoulder(x, y);
    if (hill <= 0.)
        return 0.;
    return hill * smooth(75., 102., z) * smooth(156., 24., site.Stone) * smooth(228., 89., site.Path);
}

struct Colony
{
    double swath, shoulderBloom, spot;
    Colony(double x, double y, double headland)
        : swath(noise(x + 14, y, 18)), shoulderBloom(headland), spot(noise(x, y, 5) + .37 * noise(x, y, 19))
    {
    }
    int species(double variation, double brush) const
    {
        double f = swath + (variation - .5) * .42;
        if (shoulderBloom > .024 && variation * .789 < shoulderBloom)
        {
            double tinting = swath + .248 * spot + .287 * (variation - .5);
            if (tinting < -.297 || variation > .925)
                return Buttercup;
            if (tinting < -.14 || variation < .087)
                return Daisy;
            if (spot > .422 && variation < .416)
                return Poppy;
            return Anemone;
        }
        if (f < -.39 || (brush > .28 && spot < .017))
            return Harebell;
        if (spot < -.34)
            return Lupine;
        if (spot > .315)
            return Poppy;
        return f < -.23 ? Cornflower : f < .015 ? Daisy : f < .23 ? Buttercup : Anemone;
    }
};
} // namespace Wildflower

namespace Wildflower
{
// These patches span plot edges. The same calculation selects a pigment
// in the distant turf and the flowers lifted into the broom's wake.
struct AlpineColony
{
    double drift, nest, bloom, stage, water;
    AlpineColony(double x, double y, C bed)
    {
        drift = noise(x - 61., y + 18., 21.7) + .31 * noise(x, y + 71., 7.4);
        nest = noise(x + 19., y - 51., 4.86) + .52 * noise(x, y, 2.13);
        stage = bed.B;
        water = bed.G;
        double sun = smooth(.139, .792, stage + .23 * water);
        double pockets = smooth(-.351, .337, nest + .18 * drift + .136 * sun);
        double families = noise(x - 87., y, 36.2) + .516 * noise(x, y + 41., 11.7) + .166 * nest;
        double field = .176 + .947 * smooth(-.39, .162, families + .086 * sun);
        bloom = smooth(.137, .726, bed.R) * (.083 + .319 * sun + .737 * pockets) * field;
    }
    int species(double variation) const
    {
        double hue = drift + .194 * nest + .416 * (variation - .5);
        double season = stage - .82 * water + .286 * nest;
        if (variation < .104)
            return season < .34 ? Snowbell : Edelweiss;
        if (variation > .926)
            return Buttercup;
        if (season < -.094)
            return hue < -.104 ? Snowbell : Crocus;
        if (hue < -.277)
            return Gentian;
        if (hue < -.132)
            return season > .631 ? Buttercup : Snowbell;
        if (hue < .112)
            return Crocus;
        if (hue < .263)
            return nest > .069 ? Edelweiss : Gentian;
        if (hue > .42 && season > .247 && nest > -.112)
            return Alpenrose;
        return water > .41 ? Crocus : Buttercup;
    }
};
} // namespace Wildflower
