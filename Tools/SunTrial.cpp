// c++ -O3 -std=c++17 Tools/SunTrial.cpp -o Saved/SunTrial && Saved/SunTrial
#include "../Source/Petalwake/SunRaster.h"
#include <cstdio>
#include <vector>

using Raster = Spring::SunRaster;
using Point = Raster::Point;

int main()
{
    std::vector<uint16_t> field(Raster::Width * Raster::Height);
    constexpr double angle = 3.141592653589793 / 180.;
    double dx = -cos(126.6 * angle) * cos(24. * angle);
    double dy = -sin(126.6 * angle) * cos(24. * angle);
    double dz = sin(24. * angle);
    // Parallel rays must reach the same pixel independent of elevation.
    for (int i = 0; i < 8192; ++i)
    {
        double t = i * .41;
        double x = 2247. * cos(i), y = 1851. * sin(.383 * i), z = 615. + 526. * cos(3.579 * i);
        const Point a = Raster::project(x, y, z);
        const Point b = Raster::project(x + t * dx, y + t * dy, z + t * dz);
        if (std::hypot(a.u - b.u, a.v - b.v) > 1.e-8 || std::abs((b.depth - a.depth) / 8. - t) > 1.e-8)
            return 1;
    }
    // A slanted plane with no holes between alternating winding and
    // diagonal choices. Overdraw the same triangles on both sides.
    auto p = [](int x, int y, int k) {
        return Point{double(x), double(y), double(23167 + 2 * x + 5 * y + 83 * k)};
    };
    int lo = 181, hi = 1738;
    for (int j = lo; j < hi; j += 9)
        for (int i = lo; i < hi; i += 9)
            for (int k : {1, 3, -2})
            {
                Point a = p(i, j, k), b = p(i + 9, j, k), c = p(i + 9, j + 9, k), d = p(i, j + 9, k);
                if ((i + j) % 2)
                    std::swap(a, c);
                if (i % 2)
                {
                    Raster::cast(field.data(), a, b, d);
                    Raster::cast(field.data(), b, d, c);
                }
                else
                {
                    Raster::cast(field.data(), a, b, c);
                    Raster::cast(field.data(), a, d, c);
                }
            }
    long count = 0;
    for (int y = lo; y < hi; ++y)
        for (int x = lo; x < hi; ++x)
        {
            int real = field[y * Raster::Width + x];
            if (real != int(p(x, y, 3).depth))
            {
                std::fprintf(stderr, "Bad projected height at %d, %d, expected %.0f saw %d\n", x, y,
                             p(x, y, 3).depth, real);
                return 1;
            }
            ++count;
        }
    // Clipping and degenerate geometry never project beyond the grid.
    Raster::cast(field.data(), p(0, 0, 1), p(-89, -73, 3), p(-11, 327, -3));
    Raster::cast(field.data(), p(0, 0, 1), p(0, 0, 1), p(1, 1, 1));
    Raster::cast(field.data(), p(4095, 2047, 0), p(4107, 2047, 0), p(4095, 2179, 0));
    if (field.back() != int(p(4095, 2047, 0).depth))
        return 1;
    std::printf("8192 rays and %ld plane samples with alternating edges and triple depth passed\n", count);
    return 0;
}
