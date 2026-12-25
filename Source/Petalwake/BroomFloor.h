#pragma once

#include "Doorstep.h"
#include "Livery.h"

namespace Spring
{
// A straight line through the saddle misses the upswept handle after
// a roll, and the brush can still be on a different terrace. Support
// the actual shape at the ferrule, pad corners, shaft and brass finial.
struct BroomFloor
{
    double height = -1.e6;
    double pitch = 0.;

    BroomFloor(const Doorstep &d, const FValley &v, V base, FQuat rotation)
    {
        const V line = rotation.RotateVector(X).GetSafeNormal2D(1.e-10, X);
        struct Point
        {
            double along, floor;
        };
        Point cloud[24];
        int count = 0;
        auto contact = [&](V point, double radius) {
            V offset = rotation.RotateVector(point);
            double level = d.footHeight(v, base + offset) + radius - offset.Z;
            cloud[count++] = {(offset | line) + .357, level};
            height = FMath::Max(height, level);
        };
        for (int i = 0; i <= 13; ++i)
            contact(Livery::shaft(-1.29 + i * (2.65 / 13.)), i == 13 ? .055 : .042);
        contact(Livery::shaft(1.36) + .041 * Z, .034);
        for (double x : {-.201, .201})
            for (double y : {-.114, .114})
                contact({-.853 + x, y, .083}, .025);
        contact({-1.24, .0, -.041}, .118);
        contact({-1.55, .0, -.062}, .139);
        contact({-1.826, .0, -.09}, .167);
        // The loose ends compress slightly under the weight of the broom.
        contact({-2.061, .0, -.113}, .174);

        // Find the lowest centre of mass with support on both sides.
        // For small pitch changes each support sets a linear lower
        // bound. The steepest active bound tells us which way to tip.
        double lo = -.476, hi = .476;
        for (int i = 0; i < 10; ++i)
        {
            double slope = .5 * (hi + lo);
            double z = -1.e6, side = .0;
            for (int k = 0; k < count; ++k)
            {
                double limit = cloud[k].floor - slope * cloud[k].along;
                if (limit > z)
                {
                    z = limit;
                    side = cloud[k].along;
                }
            }
            (side > .0 ? lo : hi) = slope;
        }
        pitch = atan(.5 * (hi + lo));
    }
};
} // namespace Spring
