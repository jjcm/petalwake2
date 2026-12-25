#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

// Fixed sun at 24 degrees altitude. Project onto the plane normal to
// the sun so the distance to an occluder is in metres, independent of
// the surface slope. See Tools/Shaders/sunlight.ush and Tools/SunTrial.cpp.
namespace Spring
{
struct SunRaster
{
    static constexpr int Width = 4096, Height = 2048;
    static constexpr double Pitch = 1.8125;
    struct Point
    {
        double u, v, depth;
    };
    static Point project(double x, double y, double z)
    {
        const double u = .802817475191115 * x + .596224874965616 * y;
        const double v = -.242506504161803 * x + .326535284861824 * y + .913545457642601 * z;
        const double along = .544678526258366 * x - .733410257776944 * y + .406736643075800 * z;
        // Work in texel-centre coordinates. 0 is an empty ray.
        return {(u + 3712.) / Pitch - .5, (v + 1536.) / Pitch - .5, (along + 4096.) * 8.};
    }

    static void cast(uint16_t *field, Point a, Point b, Point c)
    {
        const int x0 = std::max(0, int(std::ceil(std::min(a.u, std::min(b.u, c.u)))));
        const int x1 = std::min(Width - 1, int(std::floor(std::max(a.u, std::max(b.u, c.u)))));
        if (x0 > x1)
            return;
        const int y0 = std::max(0, int(std::ceil(std::min(a.v, std::min(b.v, c.v)))));
        const int y1 = std::min(Height - 1, int(std::floor(std::max(a.v, std::max(b.v, c.v)))));
        if (y0 > y1)
            return;
        double dx = b.u - a.u, dy = b.v - a.v, ex = c.u - a.u, ey = c.v - a.v;
        double area = dx * ey - dy * ex;
        if (std::abs(area) < 1.e-12)
            return;
        const double inv = 1. / area;
        const double du = ey * inv, dv = -dy * inv;
        for (int y = y0; y <= y1; ++y)
        {
            double p = x0 - a.u, q = y - a.v;
            double u = (ey * p - ex * q) * inv, v = (dx * q - dy * p) * inv;
            for (int x = x0; x <= x1; ++x, u += du, v += dv)
            {
                if (u < -1.e-8 || v < -1.e-8 || u + v > 1.00000001)
                    continue;
                double depth = a.depth + u * (b.depth - a.depth) + v * (c.depth - a.depth);
                uint16_t sample = uint16_t(std::clamp(depth + .5, 1., 65535.));
                uint16_t &cell = field[x + Width * y];
                cell = std::max(cell, sample);
            }
        }
    }
};
} // namespace Spring
