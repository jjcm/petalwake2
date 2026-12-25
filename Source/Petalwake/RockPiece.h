#pragma once
#include "Valley.h"
#include "Strata.h"

namespace Spring
{
// Faults along the coast favour one direction. Grooves and overhanging
// ledges are shared by neighbours. Small slabs lean away from the main mass.
inline void fracturedBlock(Geo &g, FRandomStream &seed, const SeaRock &shape, double low, double dip, double tilt,
                           const RockSections &sections)
{
    auto vary = [&](double a, double b) { return double(seed.FRandRange(a, b)); };
    V u = shape.axis, v = Z ^ u;
    constexpr int Count = 12;
    const UV profile[] = {{-1., -.423}, {-.829, -.846}, {-.58, -1},   {.196, -.959}, {.731, -.943}, {1., -.636},
                          {.967, .114}, {.837, .821},   {.314, .941}, {-.524, 1.},   {-.832, .741}, {-.909, .431}};
    V section[5][Count];
    double span = shape.crest - low;
    double foot = vary(.316, .587);
    const double size[] = {1.24, 1.063, 1.081, .903, .784};
    const double course[] = {0., foot, foot + .062, .892, 1.};
    double dark = vary(.41, .75);
    double tintBlue = vary(.908, 1.144);
    for (int j = 0; j < Count; j++)
    {
        double a = profile[j].X * vary(.894, 1.104), b = profile[j].Y * vary(.836, 1.114);
        for (int k = 0; k < 5; k++)
        {
            double r = size[k] * vary(.902, 1.067);
            double along = (a * r - .139 * course[k]) * shape.halfLength;
            double across = (b * r + .101 * course[k]) * shape.halfWidth;
            double h = low + course[k] * span + course[k] * (dip * along + tilt * across);
            h += span * vary(-.033, .023);
            section[k][j] = shape.centre + V(0, 0, h) + u * along + v * across;
        }
    }
    // Preserve the large strike and dip of the fault. Subdivide each
    // exposed course into small, chipped planes. Sampling both cliff scans
    // in world space joins the grain across neighbouring broken pieces.
    const int slices = shape.halfLength > 2.4 ? 4 : shape.halfLength > .91 ? 2 : 1;
    const int sides = slices * Count;
    int first = g.p.Num(), start = g.i.Num(), previous = -1;
    double scale = FMath::Min(1.14, sqrt(shape.halfWidth * shape.halfLength) * .429);
    FRandomStream grain(35031 + FMath::FloorToInt(921 * shape.centre.X + 231 * shape.centre.Y));
    double turn = grain.FRandRange(-.517, .471);
    V joint = flat(atan2(u.Y, u.X) + turn);
    const double edge = grain.FRandRange(-.512, .515);
    const double veinAngle = grain.FRandRange(.11, .46);
    C stains[5][Count];
    for (int k = 0; k < 5; k++)
        for (int j = 0; j < Count; j++)
        {
            const double stain[] = {.391, .582, .738, .864, 1.012};
            double c = stain[k] * dark * vary(.886, 1.136);
            stains[k][j] = C(c, c * .963, c * tintBlue);
        }
    auto cap = shape.centre + Z * shape.crest;
    auto sample = [&](V p, V axis, C stone, double lid, double rim) {
        V local = p - cap;
        double distance = (local | joint) + p.Z * veinAngle - edge * shape.halfLength;
        distance += .157 * noise(p.X * 1.37 + p.Z, p.Y, 1.48);
        double part = 1. - smooth(.0, .262 * scale + .086, fabs(distance));
        double ledge = noise(p.X + .617 * p.Y, p.Z * 5.3 + p.Y * .16, 2.19);
        double cast =
            sections.sample(.238 * p.X + .172 * p.Y - .082 * p.Z, .124 * p.Y - .273 * p.Z + .037 * p.X, 1);
        double rough = sections.sample(.164 * p.Y - .085 * p.X + .093 * p.Z, .125 * p.X - .247 * p.Z, 0);
        double chips = .152 * cast + .164 * rough + .087 * ledge;
        double delta = scale * (chips - .163 * part);
        double step = scale * .153 * smooth(-.068, .088, distance);
        V at = p + axis * delta - Z * (step + .112 * scale * part);
        at.Z -= scale * lid * (.13 * rim + .043 * ledge);
        at.Z = FMath::Min(at.Z, shape.crest + shape.halfLength * .238);
        double ash = sat(stone.G * (.948 + .3 * cast - .42 * part));
        g.tex(at, C::White, Z, {.42 * part, -2. - ash});
    };
    auto coursePoint = [&](int k, int slice) {
        int j = slice / slices, next = (j + 1) % Count;
        return FMath::Lerp(section[k][j], section[k][next], double(slice % slices) / slices);
    };
    auto closeRow = [&](int begin) {
        if (previous >= 0)
            for (int j = 0; j < sides; ++j)
            {
                int next = (j + 1) % sides;
                g.quad(previous + j, previous + next, begin + next, begin + j);
            }
        previous = begin;
    };
    for (int k = 0; k < 4; ++k)
    {
        int rows = k < 2 ? 1 : k == 2 ? slices + 1 : slices;
        for (int r = 0; r < rows; ++r)
        {
            int begin = g.p.Num();
            double t = double(r) / rows;
            for (int j = 0; j < sides; ++j)
            {
                V p = FMath::Lerp(coursePoint(k, j), coursePoint(k + 1, j), t);
                V lateral = p - shape.centre;
                V axis =
                    (V(lateral.X, lateral.Y, 0).GetSafeNormal() + Z * (k == 3 ? .37 * t : 0.)).GetSafeNormal();
                C c = blend(stains[k][j / slices], stains[k + 1][j / slices], t);
                sample(p, axis, c, k == 3 ? t : 0., 1.);
            }
            closeRow(begin);
        }
    }
    int rings = 1 + slices;
    for (int k = 0; k < rings; ++k)
    {
        int begin = g.p.Num();
        double r = 1. - double(k) / rings;
        for (int j = 0; j < sides; ++j)
        {
            V p = FMath::Lerp(cap, coursePoint(4, j), r);
            V radial = p - cap;
            V axis = (Z + radial.GetSafeNormal() * (.589 * r * r)).GetSafeNormal();
            sample(p, axis, stains[4][j / slices], 1., r);
        }
        closeRow(begin);
    }
    int tip = g.p.Num();
    sample(cap, Z, stains[4][1], 1., 0.);
    for (int j = 0; j < sides; ++j)
        g.tri(tip, previous + j, previous + (j + 1) % sides);
    // Weight normals by surface area, with a soft cap so the long faces
    // below the tide line cannot dominate the broken facets at the lip.
    for (int j = first; j < g.p.Num(); ++j)
        g.n[j] = V::ZeroVector;
    for (int j = start; j < g.i.Num(); j += 3)
    {
        int a = g.i[j], b = g.i[j + 1], c = g.i[j + 2];
        V n = (g.p[c] - g.p[a]) ^ (g.p[b] - g.p[a]);
        n *= FMath::InvSqrt(19734. + n.SizeSquared());
        g.n[a] += n;
        g.n[b] += n;
        g.n[c] += n;
    }
    for (int j = first; j < g.p.Num(); ++j)
    {
        V n = g.n[j].GetSafeNormal(1.e-14, Z);
        g.n[j] = n;
        g.c[j] = C(.5 + .5 * n.X, .5 + .5 * n.Y, .5 + .5 * n.Z, 1.);
    }
}
} // namespace Spring
