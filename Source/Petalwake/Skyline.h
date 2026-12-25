#pragma once
#include "Watershed.h"

namespace Spring
{
// Preserve all 16 m survey points. Resampling these on a widening polar
// grid produces a comb of tiny peaks whenever a narrow crest cuts the grid.
struct Skyline
{
    struct Point
    {
        uint16 z;
        uint8 r, g, b, a;
    };
    static_assert(sizeof(Point) == 6);
    static constexpr int Unit = 16, Half = 512, Width = 2 * Half + 1;
    static constexpr int Edge = Terrain::Limit / Unit;
    const Terrain &terrain;
    TArray<uint8> samples;
    explicit Skyline(const Terrain &survey) : terrain(survey)
    {
        if (!FFileHelper::LoadFileToArray(samples, *(FPaths::ProjectContentDir() / TEXT("Valley/Skyline.pwv"))) ||
            samples.Num() != Width * Width * sizeof(Point))
            UE_LOG(LogTemp, Fatal, TEXT("Incomplete skyline data. Rebuild with Tools/foothills.py"));
    }

    const Point &at(int x, int y) const
    {
        const int ix = Half + FMath::Clamp(x, -Half, Half), iy = Half + FMath::Clamp(y, -Half, Half);
        return reinterpret_cast<const Point *>(samples.GetData())[ix + Width * iy];
    }

    // Stereographic projection of the upper hemisphere. The fragment
    // shader can mix sub-cell rock faces with the survey normal without
    // having to derive a tangent frame on a 16 m triangle.
    static UV encode(V n)
    {
        return UV(n.X, n.Y) / (1. + n.Z);
    }

    // Stitch the inner edge to each vertex of the playable terrain, including
    // the 2 m wide headwater samples at the western edge.
    void seam(Geo &geo, int a, int b, int c, int d, int step) const
    {
        V start = geo.p[a] * .01, finish = geo.p[b] * .01;
        int tx = FMath::FloorToInt((start.X + finish.X) / double(2 * Terrain::Chunk));
        int ty = FMath::FloorToInt((start.Y + finish.Y) / double(2 * Terrain::Chunk));
        // At the edge of the mirror's terrain every tile is 16 m.
        const int cuts = step > 1 ? step : Unit / Terrain::tileStep(tx, ty);
        int k = a;
        for (int j = 1; j < cuts; j++)
        {
            double f = double(j) / cuts;
            V v = FMath::Lerp(start, finish, f);
            int x = FMath::RoundToInt(v.X), y = FMath::RoundToInt(v.Y);
            double z = terrain.grid(x, y).Bed * .025 - 96.;
            V n = FMath::Lerp(geo.n[a], geo.n[b], f).GetSafeNormal();
            int h = geo.tex(V(x, y, z), blend(geo.c[a], geo.c[b], f), n, encode(n));
            geo.tri(k, h, d);
            k = h;
        }
        geo.tri(k, b, d);
        geo.tri(b, c, d);
    }

    void block(Geo &geo, int x0, int y0, int x1, int y1, int step = 1) const
    {
        const int stride = (x1 - x0) / step + 1;
        const int count = stride * ((y1 - y0) / step + 1);
        geo.reserve(count + 96, count * 6);
        geo.uv.Reserve(count + 96);
        for (int y = y0; y <= y1; y += step)
            for (int x = x0; x <= x1; x += step)
            {
                const auto &pt = at(x, y);
                double z = FMath::Max(abs(x), abs(y)) == Edge ? terrain.grid(x * Unit, y * Unit).Bed * .025 - 96.
                                                              : pt.z * .0625 - 160.;
                V n = V(at(x - 1, y).z - at(x + 1, y).z, at(x, y - 1).z - at(x, y + 1).z, 2 * Unit * 16)
                          .GetSafeNormal();
                geo.tex(V(x * Unit, y * Unit, z), C::FromSRGBColor(FColor(pt.r, pt.g, pt.b, pt.a)), n, encode(n));
            }
        for (int y = y0; y < y1; y += step)
            for (int x = x0; x < x1; x += step)
            {
                int a = (y - y0) / step * stride + (x - x0) / step, b = a + 1, c = b + stride, d = a + stride;
                if (geo.p[a].Z < -900 && geo.p[b].Z < -900 && geo.p[c].Z < -900 && geo.p[d].Z < -900)
                    continue;
                if (y == Edge && x >= -Edge && x < Edge)
                    seam(geo, a, b, c, d, step);
                else if (y == -Edge - step && x >= -Edge && x < Edge)
                    seam(geo, c, d, a, b, step);
                else if (x == Edge && y >= -Edge && y < Edge)
                    seam(geo, d, a, b, c, step);
                else if (x == -Edge - step && y >= -Edge && y < Edge)
                    seam(geo, b, c, d, a, step);
                else if (fabs(geo.p[a].Z - geo.p[c].Z) < fabs(geo.p[b].Z - geo.p[d].Z))
                    geo.quad(a, b, c, d);
                else
                    geo.quad(b, c, d, a);
            }
    }
};
} // namespace Spring
