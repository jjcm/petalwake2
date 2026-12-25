#pragma once

#include "Wildflower.h"

namespace Streamside
{
using namespace Spring;
enum Plant
{
    Rush,
    Fern,
    Butterbur,
    Flag,
    Osier,
    Species
};

struct Clump
{
    Geo &g;
    int lod;
    FRandomStream dice;
    Clump(Geo &out, int kind, int quality) : g(out), lod(quality), dice(74812 + kind * 937) {}
    double pick(double a, double b) { return double(dice.FRandRange(a, b)); }
    bool thin(int index) const { return lod == 3 ? index % 4 != 0 : lod == 2 ? index % 2 != 0 : false; }

    // Long, folding blades leaning out over the channel. All LODs keep
    // the same roots, tips and wind weights.
    void blade(V root, V dir, double high, double bow, double width, C pigment)
    {
        V side = Z ^ dir;
        int steps = lod == 0 ? 9 : lod == 1 ? 5 : 3;
        int across = lod == 0 ? 4 : lod == 1 ? 2 : 1;
        const double curl = .77 * sin(6.76 * dir.X + .472 * dir.Y);
        const double fade = smooth(.277, .561, bow) * smooth(.23, .45, high);
        for (int j = 0; j <= steps; ++j)
        {
            double t = double(j) / steps;
            V p = root + dir * (bow * t * t) + Z * (high * (1.49 - .49 * t) * t - .46 * bow * t * t * t);
            V spine = dir * (2. * bow * t) + Z * (high * (1.49 - .98 * t) - 1.38 * bow * t * t);
            V along = spine.GetSafeNormal();
            V right = FQuat(along, curl * (1.71 * t - .512 * sin(4.12 * t))).RotateVector(side);
            V n = (spine ^ right).GetSafeNormal();
            for (int k = 0; k <= across; k++)
            {
                double a = 2. * k / across - 1.;
                double breadth =
                    width * (.713 + .313 * sin(4.52 * t)) * (1. - .987 * pow(t, 3.)) * (1. + .29 * lod);
                double flute = (.462 - .258 * t) * fabs(a);
                V at = p + right * (breadth * a) + n * ((flute + (k * 2 == across ? .076 : .0)) * breadth);
                double ridge = k * 2 == across ? .238 : .0;
                C tissue = blend(pigment, dye(0xd5ad57), fade * .843 * smooth(.776, .994, t));
                C col = tint(tissue, .18 + .81 * smooth(.049, .811, t) + (.177 * a * a + ridge) * t);
                // Rows below four contain petals, use the longitudinal leaf veins.
                int m = g.tex(at, col, (n - right * a * .467).GetSafeNormal(), {2.5 + .47 * a, 5.02 + .948 * t});
                if (j && k)
                    g.quad(m - across - 2, m - 1, m, m - across - 1);
            }
        }
    }
    // The dark, densely packed seeds wrap a pale central stem. Loft
    // the shoulders separately and use the same mature length even
    // when the distant mesh drops the ragged tufts and pollen stalk.
    void catkin(int which, V tip, V axis)
    {
        const int rings = lod == 0 ? 14 : lod == 1 ? 7 : 4;
        const int sides = lod == 0 ? 10 : lod == 1 ? 6 : 4;
        const double reach = .143 + .031 * sin(.773 + which * 2.971);
        const double size = .0149 + .002 * cos(which * 3.544);
        V u, v;
        axis.FindBestAxisVectors(u, v);
        v = axis ^ u;
        int base = g.p.Num();
        for (int row = 0; row <= rings; ++row)
        {
            double q = double(row) / rings;
            double t = .5 * (1. - cos(UE_PI * q));
            double lip = sat((4. * t * (1. - t)) * 3.37);
            double radius = size * (1. + .077 * (1. - t) + .187 * lod) * (.193 + .807 * sqrt(lip));
            V centre = tip + axis * ((t - .623) * reach);
            C chestnut = blend(dye(0x3b201f), dye(0x9b582b), .071 + .614 * t + .092 * which);
            for (int j = 0; j < sides; ++j)
            {
                double a = UE_TWO_PI * j / sides;
                double rough = sin(29.86 * j + 8.41 * row + which * 1.87);
                V out = u * cos(a) + v * sin(a);
                V n = (out + axis * ((t < .5 ? -1. : 1.) * (1. - lip) * 1.763)).GetSafeNormal();
                C fuzz = tint(chestnut, .983 + .52 * rough);
                if (which == 1 && t > .628 && t < .959 && rough > .36)
                    fuzz = blend(fuzz, dye(0xe6cb92), .443);
                g.tex(centre + out * radius * (1. + .072 * rough), fuzz, n,
                      {.07 + .859 * j / sides, 6.024 + .936 * t});
                if (row)
                {
                    int m = base + sides * (row - 1);
                    int r = m + (j + 1) % sides;
                    g.quad(m + j, r, r + sides, m + j + sides);
                }
            }
        }
        if (lod < 2)
            g.tube(tip + axis * (.331 * reach), tip + axis * (.638 * reach), .0039, .00138, dye(0xcc9f53),
                   lod ? 3 : 5);
        if (which == 1 && lod == 0)
            for (int j = 0; j < 19; ++j)
            {
                V dir = u * cos(j * 2.391) + v * sin(j * 2.391);
                V at = tip + axis * (reach * (.196 + .104 * sin(j * 2.786))) + dir * (size * .914);
                V edge = (dir ^ axis) * .0027;
                int m = g.add(at - edge, dye(0x925733), dir);
                g.add(at + edge, dye(0xbc7f39), dir);
                g.add(at + dir * (.003 + .007 * sat(sin(j * 2.11))) + axis * .009, dye(0xe9ce98),
                      (dir + axis).GetSafeNormal());
                g.tri(m, m + 1, m + 2);
            }
    }
    void rush(bool iris)
    {
        for (int i = 0; i < (iris ? 19 : 33); i++)
        {
            V dir = flat(i * 2.399963);
            double reach = pick(.027, .29), h = pick(.317, .711), bow = pick(.083, .511);
            double scale = pick(.66, 1.21);
            if (thin(i))
                continue;
            // The lower, folded leaves start inside a common submerged
            // sheath. Separate flat-cut roots on the downhill side of
            // a steep bank would otherwise end in the air.
            double bury = .033 + .655 * reach;
            V root = dir * (.746 * reach) - Z * (.083 + bury);
            C c = blend(dye(0x214a2d), dye(0x96b938), .33 + .18 * scale + .269 * cos(2.61 * i));
            if (!iris && i % 7 == 3)
                c = dye(0xb3864b);
            blade(root, dir, h * (iris ? 1.07 : 1.) + bury, bow + .254 * reach, scale * (iris ? .039 : .019), c);
        }
        for (int i = 0; i < (iris ? 4 : 3); i++)
        {
            V dir = flat(2.36 * i + .72);
            V root = dir * pick(.064, .211) - Z * .071;
            V tip = root + dir * pick(.024, .138) + Z * pick(.493, .831);
            if (lod > 1 && i % 2)
                continue;
            C green = dye(0x76803a);
            g.tube(root - Z * .125, tip, .009, .005, green, lod < 1 ? 5 : 3);
            if (!iris)
            {
                catkin(i, tip, (tip - root).GetSafeNormal());
                continue;
            }
            // Yellow flag iris with raised standards and pendant falls.
            for (int k = 0; k < 3; k++)
            {
                V arm = flat(UE_TWO_PI * (k + .143 * i) / 3.), side = Z ^ arm;
                for (int petal = 0; petal < (lod < 2 ? 2 : 1); ++petal)
                {
                    int steps = lod ? 3 : 5;
                    for (int j = 0; j <= steps; ++j)
                    {
                        double t = double(j) / steps;
                        double reach = petal ? .041 * t : .083 * t;
                        double rise = petal ? .061 * t : .043 * sin(UE_PI * t) - .036 * t * t;
                        double width = .036 * (.041 + pow(sat(sin(UE_PI * t)), .43));
                        V mid = tip + arm * reach + Z * rise;
                        V n = (Z + arm * (1.43 * t - .57)).GetSafeNormal();
                        C col = blend(dye(0xd07105), dye(0xffec59), t);
                        int m = g.tex(mid - side * width, col, n, {.023, 1.02 + .96 * t});
                        g.tex(mid + side * width, tint(col, 1.21), n, {.974, 1.02 + .96 * t});
                        if (j)
                            g.quad(m - 2, m, m + 1, m - 1);
                    }
                }
            }
        }
    }
    // Osmunda-like fronds, each with a bowed central rachis and a pair
    // of lanced pinnae at every node. The tips uncurl above the rocks.
    void fern()
    {
        for (int i = 0; i < 13; i++)
        {
            V d = flat(i * 2.4), side = Z ^ d;
            double high = pick(.23, .576), reach = pick(.387, .831), curl = pick(.827, 1.38);
            double width = pick(.103, .177);
            if (thin(i))
                continue;
            V root = d * .043 - Z * .026;
            C green = blend(dye(0x234d1c), dye(0x86aa32), .46 + .34 * cos(i * 1.842));
            auto mid = [&](double t) {
                return root + d * (reach * t * (.4 + t * .6)) + Z * (high * t * (1.914 - curl * t));
            };
            if (lod < 2)
                g.cord(mid, .005, tint(green, .89), lod ? 5 : 10, 3);
            int pairs = lod == 0 ? 13 : lod == 1 ? 8 : 6;
            for (int k = 0; k <= pairs; k++)
            {
                double t = .146 + .837 * k / pairs;
                double w = width * pow(sat(sin(UE_PI * (t - .085))), .668) * (1. - t * .47);
                V a = mid(t), b = mid(t + .137) - a, n = (b ^ side).GetSafeNormal();
                C paint = tint(green, .657 + .527 * t);
                if (lod > 1)
                {
                    int m = g.add(a - side * w, paint, n);
                    g.add(a + side * w, paint, n);
                    if (k)
                        g.quad(m - 2, m, m + 1, m - 1);
                    continue;
                }
                for (double s : {-1., 1.})
                {
                    V left = side * (w * s), tip = a + left + b * .64 + Z * (w * .164);
                    int m = g.add(a - b * .113, tint(paint, .641), n);
                    g.add(a + b * (lod ? .58 : .337) + left * .636, paint, (n + d * .19).GetSafeNormal());
                    g.add(tip, tint(paint, 1.21), n);
                    g.add(a + b * (lod ? .622 : .411), paint, (n - d * .24).GetSafeNormal());
                    g.quad(m, m + 1, m + 2, m + 3);
                }
            }
        }
    }
    void butterbur()
    {
        for (int i = 0; i < 11; i++)
        {
            V d = flat(i * 2.39), side = Z ^ d;
            double reach = pick(.129, .465), high = pick(.245, .587), size = pick(.144, .251);
            double bow = pick(.51, .98);
            if (thin(i))
                continue;
            V root = d * .061 - Z * .063;
            V mid = root + d * reach + Z * high;
            V axis = (Z + d * bow).GetSafeNormal(), across = side ^ axis;
            C green = blend(dye(0x396723), dye(0x8da93d), .53 + .422 * sin(2.7 * i));
            if (lod < 3)
                g.tube(root, mid, .011, .007, tint(green, .87), lod ? 3 : 6);
            int sides = lod == 0 ? 31 : lod == 1 ? 18 : 9, rows = lod == 0 ? 4 : lod == 1 ? 2 : 1;
            int h = g.add(mid, tint(green, .573), axis);
            for (int l = 1; l <= rows; ++l)
            {
                double t = double(l) / rows;
                int start = g.p.Num();
                for (int j = 0; j < sides; j++)
                {
                    double a = UE_TWO_PI * j / sides;
                    V along = across * cos(a) + side * sin(a);
                    double rib = cos(9. * a);
                    double w = 1. - .836 * pow(.5 - .5 * cos(a), 10.) - .078 * rib;
                    V p =
                        mid + size * t * (along * w + axis * (.28 - .404 * t + .087 * rib + .058 * sin(3. * a)));
                    V n = (axis + along * (.62 * t - .26)).GetSafeNormal();
                    int m = g.add(p, tint(green, .694 + .415 * t + .183 * rib), n);
                    int next = start + (j + 1) % sides;
                    if (l == 1)
                        g.tri(h, m, next);
                    else
                        g.quad(m - sides, m, next, next - sides);
                }
            }
        }
    }
    void willow()
    {
        for (int i = 0; i < 11; i++)
        {
            V d = flat(i * 2.39), side = Z ^ d;
            double high = pick(.68, 1.66), reach = pick(.295, .86);
            if (thin(i))
                continue;
            V a = d * .127 - Z * .057;
            C twig = dye(0x945435);
            auto bough = [&](double t) { return a + d * (reach * t * t) + Z * (high * t * (1.37 - .37 * t)); };
            g.sweep(bough, [](double t) { return .017 - .014 * t; }, twig, lod ? 4 : 7, 4);
            for (int k = 0; k < 7; k++)
            {
                if (lod > 1 && !(k % 2))
                    continue;
                double t = .249 + .682 * k / 7.;
                V branch = (d * .42 + side * (k % 2 ? -.81 : .81) + Z * (1.05 - .41 * t)).GetSafeNormal();
                V off = bough(t), tip = off + branch * (.313 + .116 * sin(k * 7.1));
                if (lod == 0)
                    g.tube(off, tip, .006, .002, twig, 4);
                int leaves = lod == 0 ? 10 : lod == 1 ? 6 : 3;
                for (int h = 0; h < leaves; ++h)
                {
                    V p = FMath::Lerp(off, tip, double(h) / leaves);
                    V lateral = flat(2.399 * h + i * .78);
                    V stem = (branch * .421 + lateral + Z * .193).GetSafeNormal();
                    V start = p + stem * .087 + Z * .069;
                    V u = (Z ^ stem) * (.031 * (1. + .71 * lod));
                    C leaf = blend(dye(0x517c2a), dye(0xc9cf58), .39 + .318 * sin(k * 2.7 + h * 5.2));
                    V n = (Z - stem * .16).GetSafeNormal();
                    int m = g.add(p, tint(leaf, .54), n);
                    g.add(start - u, leaf, n);
                    g.add(p + stem * .211 + Z * .045, tint(leaf, 1.15), n);
                    g.add(start + u, leaf, n);
                    g.quad(m, m + 1, m + 2, m + 3);
                }
            }
        }
    }
    void model(int kind)
    {
        if (kind == Rush || kind == Flag)
            rush(kind == Flag);
        else if (kind == Osier)
            willow();
        else if (kind == Fern)
            fern();
        else
            butterbur();
        double full = kind == Osier ? 1.5 : .728;
        for (int i = 0; i < g.p.Num(); i++)
            g.c[i].A = .918 * smooth(-.009, full, g.p[i].Z * .01);
    }
};
} // namespace Streamside
