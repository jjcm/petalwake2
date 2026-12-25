#pragma once
#include "Watershed.h"

namespace Spring
{
// All along-channel distances are measured in the same downstream
// direction as Tools/watershed.py. The upper fall is one free plume while
// the small gorge below fans into three shelves.
struct DropSite
{
    double lip, basin, halfWidth, fan, scale, split;
    V foot(const Terrain &terrain) const
    {
        double x = tributary(basin);
        return {x, basin, terrain.water(x, basin)};
    }
};
inline constexpr DropSite torrents[] = {{460.32, 444.38, 6.99, 5.48, 1.46, -.41},
                                        {302., 294., 6.348, 1.94, .67, .317},
                                        {290., 284., 5.62, 2.71, .89, -.211},
                                        {282., 276., 5.601, 2.89, .751, .193}};

// Only replace the visible surface between two submerged cross sections.
// Keep a continuous flight floor for the broom through all four drops.
inline bool airborneCell(int x, int y)
{
    if (y >= 450 && y < 460 && x >= -238 && x < -176)
        return true;
    return x >= -102 && x < -50 && ((y >= 294 && y < 302) || (y >= 284 && y < 290) || (y >= 276 && y < 282));
}
} // namespace Spring
