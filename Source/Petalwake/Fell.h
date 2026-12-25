#pragma once

#include "Wildflower.h"

namespace Wildflower
{
// Alpine plants are small enough that an individual floret can pass
// through three levels of detail in one second. Preserve the stalks,
// flower centres, inclination and outlines down to the last two levels.
inline void bulb(Geo &g, V pivot, V axis, int kind, double size, int quality)
{
    const Floret &s = seed[kind];
    const bool crocus = kind == Crocus, rose = kind == Alpenrose, hanging = kind == Snowbell;
    const double r = s.radius * size, h = s.fold * size;
    C base = dye(s.pigment), heartColor = dye(s.heart);
    V u, v;
    axis.FindBestAxisVectors(u, v);
    v = axis ^ u;
    if (quality >= 5)
    {
        distantHead(g, pivot, axis, s, size);
        return;
    }
    if (quality >= 3)
    {
        int corners = quality == 3 ? 10 : 5;
        int root = g.add(pivot, tint(base, .67), axis);
        for (int j = 0; j < corners; j++)
        {
            double a = UE_TWO_PI * j / corners;
            V d = u * cos(a) + v * sin(a);
            int tip = g.add(pivot + axis * h * (.86 + .08 * (j & 1)) + d * (r * .91), tint(base, 1.13),
                            (axis - d * .54).GetSafeNormal());
            g.tri(root, tip, root + 1 + (j + 1) % corners);
        }
        return;
    }
    const int steps = quality < 0 ? 9 : quality == 0 ? 6 : quality == 1 ? 4 : 2;
    const int across = quality < 0 ? (hanging ? 16 : 8) : quality == 0 ? (hanging ? 8 : 6) : quality == 1 ? 4 : 2;
    for (int k = 0; k < s.count; k++)
    {
        double phi = UE_TWO_PI * k / s.count;
        double arc = UE_PI / s.count;
        const bool outside = (k & 1) != 0;
        auto form = [&](double f, double a) -> V {
            double lip = smooth(.54, 1., f);
            double angle = phi + a * arc;
            double radius, high;
            if (crocus)
            {
                // Three outer tepals part first. The second whorl stands
                // higher with a pale, tightly pinched base.
                double curve = f * (1. - .74 * f);
                double breath = .067 * sin(k * 4.1) + .053 * a;
                double roundLip = 1. - sqrt(sat(1. - .978 * a * a));
                double neck = smooth(.483, 1., f);
                radius =
                    .084 + (outside ? .912 : .764) * f + (.386 - .137 * a * a) * curve - .123 * lip * roundLip;
                radius += .056 * sin(UE_PI * f) - .097 * neck;
                angle = phi + a * arc * (1.48 + .419 * sin(f * UE_PI) - .388 * lip);
                angle += .057 * sin(2.4 * k + 4.73 * f) * f;
                radius += breath * f;
                high =
                    f * (outside ? .887 : 1.104) - .208 * roundLip * lip + .058 * curve + .064 * f * cos(3.78 * k);
                high += .019 * sin(4.12 * k + 3.71 * a) * lip;
            }
            else if (hanging)
            {
                // The snowbell hangs from a shepherd's crook. Split the
                // end of the skirt into a fringe of narrow pointed lobes.
                double fibre = .5 + .5 * cos(a * 4. * UE_PI);
                double length = .272 + .072 * sin(phi * 3. + 1.86 * a) + .043 * cos(7. * a + phi);
                radius = .184 + .739 * f + .117 * sin(UE_PI * f) + .074 * lip * fibre;
                high = .918 * f + (length * fibre - .133) * lip + .076 * lip * sin(3. * angle);
            }
            else
            {
                // Shared tube, open pentagonal throat and five points.
                // The rhododendron has a shorter, rounder recurved lip.
                double peak = rose ? 1. - a * a : 1. - pow(fabs(a), 1.67);
                double fluting = .059 * sin(5. * angle + .34 * sin(4.621 * f));
                double join = cos(a * UE_PI) * (.076 + .023 * sin(6. * f));
                radius = (rose ? .142 : .231) + f * (rose ? .81 : .679) + join * f + .084 * sin(UE_PI * f);
                radius += .129 * peak * lip + .128 * sin(f * UE_PI * 2.) * (rose ? .32 : .697) + f * fluting;
                high = f + (rose ? .19 : .348) * (peak - .539) * lip + .054 * lip * cos(3. * angle);
            }
            V spoke = u * cos(angle) + v * sin(angle);
            return pivot + spoke * (r * radius) + axis * (h * high);
        };
        C tinting = blend(base, dye(rose ? 0xffc9b6 : 0xfcf7ff), .112 + .082 * cos(k * 1.34));
        C throat = crocus ? dye(0xffd762) : rose ? dye(0xad163b) : hanging ? dye(0x7e47b0) : dye(0x354f96);
        for (int j = 0; j <= steps; ++j)
            for (int i = 0; i <= across; ++i)
            {
                double f = double(j) / steps, a = 2. * i / across - 1.;
                V p = form(f, a);
                V along = form(f + .001, a) - form(f - .001, a);
                V left = form(f, a + .001) - form(f, a - .001);
                V n = (along ^ left).GetSafeNormal(1.e-23, axis);
                C col = blend(throat, base, smooth(.028, .639, f));
                col = blend(col, tinting, smooth(.531, 1., f));
                if (crocus)
                {
                    double streak = smooth(.76, .11, f) * smooth(.59, .17, fabs(a));
                    col = blend(col, dye(0x6c29bc), .589 * streak);
                    col = tint(col, outside ? .866 : 1.061);
                }
                if (kind == Gentian)
                {
                    double line = smooth(.62, .093, f) * smooth(.71, .247, fabs(a));
                    col = blend(col, heartColor, line);
                    col = blend(col, dye(0x47acff), smooth(.741, .912, fabs(a)) * smooth(.493, .821, f) * .412);
                }
                if (hanging)
                    col = blend(col, dye(0xfff7fe), smooth(.61, 1., f) * .381);
                int m = g.tex(p, col, n, {kind % 4 + .5 + .459 * a, 1.04 + kind / 4 + .92 * f});
                if (i && j)
                    g.quad(m - across - 2, m - 1, m, m - across - 1);
            }
    }
    if (quality > 1)
        return;
    // Fine anthers project just past the lip of an alpenrose and end
    // well inside the trumpet of a gentian.
    int anthers = crocus ? 3 : rose ? 8 : 5;
    C gold = dye(crocus ? 0xe98108 : rose ? 0xffc68b : 0xf1af19);
    V core = pivot + axis * (h * .13);
    if (quality <= 0)
    {
        calyx(g, pivot, axis, r, dye(0x648231));
        for (int k = 0; k < anthers; k++)
        {
            double a = UE_TWO_PI * k / anthers;
            V d = u * cos(a) + v * sin(a);
            double t = (rose ? 1.238 : hanging ? .907 : crocus ? .684 : .512) + .073 * cos(k * 2.54);
            V tip = pivot + axis * (h * t) + d * r * (rose ? .411 : crocus ? .247 : .186);
            V side = axis ^ d;
            g.tube(core, tip, r * .024, r * .017, dye(rose ? 0xffe7db : 0xffde64), quality < 0 ? 5 : 3);
            pollen(g, tip, axis, side, r * (crocus ? .057 : .041), r * (crocus ? .21 : .077), gold, quality < 0);
        }
    }
    V centre = pivot + axis * (h * (crocus ? .818 : rose ? 1.19 : .67));
    g.tube(core, centre, r * .067, r * .043, gold, quality < 0 ? 7 : 4);
    pollen(g, centre, axis, u, r * .09, r * .131, dye(crocus ? 0xff5722 : 0xffde6a), quality < 0);
}

// A silver strip runs down the middle of each crocus leaf. A cluster
// of gentians sits lower in a flat rosette. Snowbell leaves are broad
// and cordate with a hollow where the petiole meets the blade.
inline void basal(Geo &g, V root, V out, int kind, double size, int quality)
{
    bool narrow = kind == Crocus, round = kind == Snowbell;
    double length = size * (narrow ? .208 : round ? .113 : .139);
    double span = size * (narrow ? .008 : round ? .052 : .037);
    V side = Z ^ out;
    int rows = quality < 0 ? 8 : quality == 0 ? 5 : 3;
    int cols = quality <= 0 ? 4 : 2;
    C start = dye(round ? 0x184223 : 0x1e451f);
    C edge = dye(narrow ? 0xb0b748 : round ? 0x4d8c37 : 0x698635);
    for (int j = 0; j <= rows; ++j)
    {
        double f = double(j) / rows;
        double fraction = narrow  ? .13 + .869 * sin(UE_PI * pow(f, 2.36))
                          : round ? .11 + .937 * sin(UE_PI * pow(f, .756))
                                  : .06 + .94 * sin(UE_PI * f);
        for (int i = 0; i <= cols; ++i)
        {
            double a = 2. * i / cols - 1.;
            double along = f * (narrow ? .43 + .453 * f : 1.) - (round ? .217 * fabs(a) * (1. - f) : 0.);
            double rise = narrow ? .998 * f - .314 * f * f : .387 * f + .361 * f * (1. - f);
            V point = root + length * (out * along + Z * rise) +
                      span * fraction * (side * a + Z * (.241 * fabs(a) + .1 * f * a));
            V n = (Z - out * (narrow ? 1.1 : .153) - side * (.37 * a)).GetSafeNormal();
            C c = blend(start, edge, .093 + .858 * f);
            if (narrow && i * 2 == cols)
                c = blend(c, dye(0xd8ddaa), .84);
            int m = g.tex(point, c, n, {kind % 4 + .5 + .457 * a, 4.04 + kind / 4 + .92 * f});
            if (i && j)
                g.quad(m - cols - 2, m - 1, m, m - cols - 1);
        }
    }
}

inline void upland(Geo &g, int kind, int quality)
{
    const Floret &s = seed[kind];
    int start = g.p.Num();
    const bool rose = kind == Alpenrose, crocus = kind == Crocus, hanging = kind == Snowbell;
    C bud = dye(rose ? 0x835533 : hanging ? 0x925374 : 0x639236);
    const int plants = rose ? 3 : crocus ? 4 : 3;
    for (int j = 0; j < plants; ++j)
    {
        double angle = kind + .173 + 2.39996 * j;
        V dir = flat(angle);
        V root = dir * (j ? .093 : .023);
        V top = root + dir * (rose ? .103 : .054) + Z * (s.high * (1. - .13 * j));
        V joint = root + (top - root) * .54 + dir * .024;
        V axis = (Z + dir * (.537 + .262 * cos(j * 4.1))).GetSafeNormal();
        if (quality <= 2)
        {
            double radius = rose ? .0073 : crocus ? .0068 : .0041;
            if (quality <= 1)
            {
                g.tube(root, joint, radius, radius * .79, bud, quality < 0 ? 7 : 4);
                g.tube(joint, top, radius * .79, radius * .55, bud, quality < 0 ? 7 : 4);
            }
            else
            {
                V wide = (Z ^ dir) * (radius * 1.51);
                g.face(root - wide, root + wide, top + wide, top - wide, bud);
            }
            int leaves = rose ? 9 : kind == Gentian ? 6 : 4;
            for (int leaf = 0; leaf < leaves; ++leaf)
            {
                double phase = angle + leaf * 2.39996;
                V away = flat(phase);
                double scale = 1.21 - .47 * double(leaf) / leaves + .159 * sin(leaf + j);
                double f = .13 + .793 * leaf / leaves;
                V base = rose ? FMath::Lerp(joint, top, f) : root + Z * .024;
                if (quality <= 1)
                {
                    if (rose)
                        lance(g, base, away, dye(0x20351d), dye(0x526829), kind, scale, .33, quality);
                    else
                        basal(g, base, away, kind, scale, quality);
                }
                else if (!(leaf & 1))
                {
                    V side = (Z ^ away) * (crocus ? .009 : .039);
                    V tip = base + scale * (away * .121 + Z * (crocus ? .148 : .061));
                    g.face(base, (base + tip) * .5 - side, tip, (base + tip) * .5 + side,
                           dye(rose ? 0x38521d : 0x58822c));
                }
            }
        }
        if (hanging)
        {
            V bend = top + dir * .029 + Z * .066;
            V side = top + dir * .069 + Z * .056;
            V end = top + dir * .076 - Z * .009;
            if (quality <= 2)
            {
                V last = top;
                const int intervals = quality < 0 ? 12 : quality == 0 ? 9 : quality == 1 ? 6 : 3;
                for (int jx = 1; jx <= intervals; ++jx)
                {
                    double f = double(jx) / intervals, t = 1. - f;
                    V next = t * t * t * top + 3 * t * t * f * bend + 3 * t * f * f * side + f * f * f * end;
                    g.tube(last, next, .0031 - .0007 * f, .003 - .0007 * f, bud, quality <= 0 ? 6 : 4);
                    last = next;
                }
            }
            top = end;
            axis = (dir * (.277 + .233 * cos(4.76 * j)) - Z).GetSafeNormal();
        }
        if (!rose)
            bulb(g, top, axis, kind, 1. - .056 * j, quality);
        else
        {
            // A rounded cluster at the end of each woody branch.
            int count = quality <= 2 ? 6 : quality == 3 ? 4 : 1;
            for (int n = 0; n < count; ++n)
            {
                V d = flat(angle + UE_TWO_PI * n / 5);
                V heading = n ? (Z * .56 + dir * .22 + d).GetSafeNormal() : axis;
                V node = top + heading * .027;
                if (quality <= 1)
                    g.tube(top, node, .0031, .0023, bud, 4);
                bulb(g, quality <= 2 ? node : top, heading, kind, quality >= 4 ? 2.13 : n ? .836 : 1.053, quality);
            }
        }
    }
    // Continuous flexibility at every junction. The short plants lean
    // a shorter distance under the same gust than a meadow poppy.
    for (int k = start; k < g.p.Num(); ++k)
        g.c[k].A = sat((g.p[k].Z - 1.6) / 43.) * (rose ? .694 : .927);
}
} // namespace Wildflower
