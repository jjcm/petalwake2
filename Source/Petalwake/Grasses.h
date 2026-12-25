#pragma once
#include "SpringGeometry.h"

namespace Pasture
{
using namespace Spring;

// Side-to-side texture coordinates keep pale edges and a rib on an
// individual moving blade. Positive V above .75 is reserved for distant
// bunches. Flex increases from the buried root to the tip of a stem.
inline void ribbon(Geo &g, V p, V bend, V along, V side, double width, double twist, C tinting, double tipLight,
                   double flex, int steps)
{
    V edge = Z ^ side;
    int last = -1;
    for (int j = 0; j <= steps; ++j)
    {
        double f = double(j) / steps;
        V o = p + along * f + bend * (f * f);
        V span = side * cos(f * twist) + edge * sin(f * twist);
        double w = width * (1. - .28 * f - .72 * f * f);
        V normal = (Z + (side * .36 - edge * .38) * f).GetSafeNormal();
        C pigment = tint(tinting, (.176 + .904 * smooth(.045, .928, f)) * tipLight, flex * f * (.62 + .38 * f));
        if (j == steps)
        {
            int i = g.tex(o, pigment, normal, {.5, -f});
            g.tri(last, last + 1, i);
        }
        else
        {
            int i = g.tex(o - span * w, pigment, (normal - span * .24).GetSafeNormal(), {0, -f});
            g.tex(o + span * w, pigment, (normal + span * .24).GetSafeNormal(), {1, -f});
            if (j)
                g.quad(last, last + 1, i + 1, i);
            last = i;
        }
    }
}

inline void grain(Geo &g, V root, V upright, V bend, V out, C grass, double flex, int quality)
{
    // The seeds share the bend of the last few centimetres of the stem.
    // Long fine awns catch the light at a grazing sun angle.
    V across = Z ^ out;
    C straw = dye(0xe2bf68);
    V slope = out * .036 + Z * .103;
    V tip = root + upright + bend;
    int last = -1;
    for (int j = 0; j < 5; ++j)
    {
        double t = FMath::Min(1., j / 3.);
        V o = j == 4 ? tip + slope : root + upright * t + bend * t * t;
        V side = across * (.00316 - .00043 * j);
        C c = tint(j > 2 ? straw : grass, .38 + .142 * j, j == 4 ? 1. : flex * t);
        int i = g.tex(o - side, c, Z, {0, -t});
        g.tex(o + side, c, Z, {1, -t});
        if (j)
            g.quad(last, last + 1, i + 1, i);
        last = i;
    }
    int seeds = quality ? 5 : 9;
    for (int k = 0; k < seeds; k++)
    {
        double t = (k + .2) / seeds;
        double angle = 2.39996 * k;
        V dir = across * cos(angle) + out * sin(angle);
        V side = (Z ^ dir) * (.0064 - .0031 * t);
        V o = tip + slope * t, d = dir * (.016 - .006 * t) + Z * (.031 - .009 * t);
        C c = tint(straw, .72 + .18 * t, flex + (1. - flex) * t);
        C lip = tint(straw, 1.24, flex + (1. - flex) * FMath::Min(1., t + .18));
        int i = g.add(o, c);
        g.add(o + d * .55 - side, c);
        g.add(o + d * .55 + side, c);
        g.add(o + d, lip);
        g.quad(i, i + 1, i + 3, i + 2);
        if (!quality)
        {
            g.add(o + d + dir * .011 + Z * .024, lip);
            g.tri(i + 1, i + 3, i + 4);
        }
    }
}

inline void clover(Geo &g, V o, V dir, double length, double size)
{
    const V mid = o + Z * length + dir * .047;
    const V width = (Z ^ dir) * .0021;
    const float f = length * 1.4;
    const C leaf = dye(0x6b982e), underside = dye(0x466426);
    int stem = g.add(o - width, tint(underside, .54, 0));
    g.add(o + width, tint(underside, .54, 0));
    g.add(mid + width, tint(leaf, .87, f));
    g.add(mid - width, tint(leaf, .87, f));
    g.quad(stem, stem + 1, stem + 2, stem + 3);
    for (int j = 0; j < 3; ++j)
    {
        double angle = 2.0944 * j;
        V along = dir * cos(angle) + (Z ^ dir) * sin(angle), side = Z ^ along;
        const V pivot = mid + along * .003;
        C edge = blend(leaf, dye(0xb4d45b), .21 + .098 * j);
        int center = g.add(pivot + size * (along * .55 + Z * .26), tint(edge, .786, f + .026));
        for (int b = 0; b < 10; ++b)
        {
            double t = UE_TWO_PI * b / 10.;
            double x = .5 - .5 * cos(t);
            double y = sin(t) * (.244 + .258 * x);
            if (b == 5)
                x -= .126;
            V n = (Z - side * (y * .96) - along * .196).GetSafeNormal();
            V q = pivot + size * (along * x + side * y + Z * (.314 * x + .153 * sin(t) * sin(t)));
            C color = blend(underside, edge, smooth(.03, .63, x));
            g.add(q, tint(color, 1. + .18 * x, f + .044 * x), n);
            g.tri(center, center + 1 + b, center + 1 + (b + 1) % 10);
        }
    }
}

inline void grass(Geo &g, int kind, int lod)
{
    FRandomStream r(477 + kind * 381);
    bool mat = kind == 3;
    double h = mat ? .262 : kind == 2 ? .624 : kind ? .382 : .493;
    C bright = dye(mat ? 0x8ba53e : kind == 2 ? 0xbbb549 : kind ? 0x80aa40 : 0xabbc44);
    C olive = dye(mat ? 0x617b2c : kind == 2 ? 0x889e34 : kind ? 0x618633 : 0x739038);
    if (lod < 2)
    {
        int total = lod ? (mat ? 16 : 19) : (mat ? 63 : 41);
        for (int j = 0; j < total; ++j)
        {
            double angle = j * 2.39996 + .372 * r.FRand();
            V radial = flat(angle), out = flat(angle + r.FRandRange(-1.074, 1.074));
            double fraction = sqrt(r.FRand());
            V o = radial * fraction * (mat ? .481 : .282);
            double tall = h * r.FRandRange(.49, 1.2) * (1.23 - .397 * fraction);
            double forward = tall * r.FRandRange(.163, .723);
            V along = Z * (tall + .214 * forward) + out * (forward * .117);
            V bend = out * forward - Z * (forward * (.243 + .377 * fraction));
            double width = r.FRandRange(.0039, .0104) * (mat ? 1.09 : 1.) * (1. + lod * .53);
            double twist = r.FRandRange(-1.16, 1.16);
            C c = blend(olive, bright, r.FRand());
            double level = r.FRandRange(.763, 1.3);
            double flex = sat(tall * 1.536);
            if (kind == 2 && j % 8 == 0)
                grain(g, o, along, bend * .56, out, c, sat(flex * .94), lod);
            else
                ribbon(g, o, bend, along, Z ^ out, width, twist, c, level, flex, lod ? 1 : (mat ? 2 : 3));
        }
    }
    if (mat && !lod)
    {
        for (int j = 0; j < 8; ++j)
        {
            V d = flat(2.4 * j);
            clover(g, d * r.FRandRange(.126, .396), flat(3.2 * j + .376), r.FRandRange(.109, .243),
                   r.FRandRange(.042, .072));
        }
    }
    if (lod > 0)
    {
        int slot = mat ? 1 : kind;
        UV lo(.25 * slot + .003, .753);
        int n = lod == 3 || mat || lod == 1 ? 2 : 3;
        for (int j = 0; j < n; j++)
        {
            V d = flat(j * UE_PI / n + .224) * (mat ? .46 : .386);
            V tip = Z * (h * (lod == 1 ? .773 : 1.108)) + V(.042, .019, 0);
            C base(.524, .573, .312, 0), sun(.926, 1., .717, sat(h * 1.463));
            if (mat)
            {
                base = C(.414, .436, .231, 0);
                sun = C(.87, .916, .637, .36);
            }
            g.card(-d, d, tip + d, tip - d, base, sun, Z, lo, lo + UV(.244, .244));
        }
    }
}
} // namespace Pasture
