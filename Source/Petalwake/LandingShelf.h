#pragma once

#include "Valley.h"

namespace Spring
{
// A valid point for walking can be the entire top of a narrow spur.
// Measure a body-length patch, including the change in grade across
// the triangles. A glancing impact can still run out on a regular bank.
inline double shelfPenalty(const FValley &v, V centre)
{
    const double floor = v.height(centre.X, centre.Y);
    const V normal = v.landNormal(centre.X, centre.Y, .61);
    double drop = .0, warp = .0;
    for (int i = 0; i < 8; ++i)
    {
        const double angle = UE_PI * .25 * i;
        const V step(1.24 * cos(angle), 1.24 * sin(angle), .0);
        const V edge = centre + step;
        const double ground = v.height(edge.X, edge.Y);
        const double rise = ground - floor;
        if (ground < v.water(edge.X, edge.Y))
            return 34.;
        drop = FMath::Max(drop, fabs(rise));
        warp = FMath::Max(warp, fabs((step + Z * rise) | normal));
    }
    return 13. * smooth(.025, .34, warp) + 12. * smooth(.58, 1.03, drop) +
           9. * smooth(.923, .787, normal.Z);
}
} // namespace Spring
