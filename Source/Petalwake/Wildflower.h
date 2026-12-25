#pragma once
#include "SpringGeometry.h"

// Close botanical meshes. Each flower uses the same axes and colours in
// all seven LODs, so individual heads stay in place as the camera passes.
namespace Wildflower
{
using namespace Spring;
enum Kind
{
    Daisy,
    Poppy,
    Buttercup,
    Cornflower,
    Lupine,
    Anemone,
    Harebell,
    Edelweiss,
    Crocus,
    Gentian,
    Alpenrose,
    Snowbell,
    Count
};
struct Floret
{
    int pigment, heart, count;
    double high, radius, fold;
};
constexpr Floret seed[] = {{0xfff5db, 0xffae11, 15, .47, .071, .006}, {0xff4331, 0x321828, 5, .61, .079, .048},
                           {0xffc51b, 0xee7d08, 5, .41, .054, .031},  {0x746cff, 0x352260, 11, .58, .064, .034},
                           {0xa984ff, 0xffdc82, 5, .862, .037, .022}, {0xff85b2, 0xffc545, 7, .51, .084, .029},
                           {0x9684ff, 0xffecab, 5, .623, .047, .066}, {0xfffbe4, 0xe4ad45, 9, .259, .068, .013},
                           {0xbc92ff, 0xff9a0b, 6, .181, .064, .096}, {0x345fff, 0xb3dd68, 5, .137, .058, .097},
                           {0xff4e90, 0xffce7a, 5, .371, .047, .051}, {0xf2c3ff, 0xf9dc7b, 5, .31, .054, .056}};
static_assert(UE_ARRAY_COUNT(seed) == Count);

// At a few pixels across, keep the same axis, centre and projected
// area as the previous six-sided cup with just two folded triangles.
inline void distantHead(Geo &g, V o, V axis, const Floret &s, double fraction)
{
    V u, v;
    axis.FindBestAxisVectors(u, v);
    v = axis ^ u;
    double radius = s.radius * fraction;
    V lift = axis * (s.fold * fraction);
    V across = u * (1.16 * radius), along = v * (1.12 * radius);
    C petal = dye(s.pigment);
    C centre = blend(petal, dye(s.heart), .27);
    int m = g.add(o - across + .76 * lift, tint(petal, 1.09), axis);
    g.add(o - along + .46 * lift, centre, axis);
    g.add(o + across + .91 * lift, tint(petal, 1.14), axis);
    g.add(o + along + .33 * lift, centre, axis);
    g.quad(m, m + 1, m + 2, m + 3);
}

// A small, rounded grain can be described with six normal directions.
// Keep the bright side independent of the direction of its filament.
inline void pollen(Geo &g, V o, V axis, V side, double width, double height, C pigment, bool round)
{
    V out = axis ^ side;
    int top = g.add(o + axis * height, tint(pigment, 1.19), axis);
    g.add(o - axis * height, tint(pigment, .617), -axis);
    int whole = round ? 6 : 4;
    for (int i = 0; i < whole; i++)
    {
        V n = side * cos(UE_TWO_PI * i / whole) + out * sin(UE_TWO_PI * i / whole);
        int k = g.add(o + n * width, pigment, n);
        int l = top + 2 + (i + 1) % whole;
        g.tri(top, k, l);
        g.tri(top + 1, l, k);
    }
}

inline void heart(Geo &g, V o, V axis, V u, V v, int kind, C color, double rad, int quality)
{
    bool close = quality <= 0, macro = quality < 0;
    bool poppy = kind == Poppy, daisy = kind == Daisy;
    bool bell = kind == Harebell, cup = kind == Buttercup, star = kind == Edelweiss;
    double outer = poppy ? .34 : daisy ? .273 : star ? .372 : bell ? .152 : cup ? .254 : .217;
    double crown = poppy ? .098 : daisy ? .148 : star ? .104 : cup ? .162 : .139;
    C shade = blend(color, dye(poppy ? 0x181625 : 0x873514), .436);
    C light = blend(color, dye(poppy ? 0x72576b : 0xffda35), .471);
    if (cup)
        light = dye(0xe7c132);
    if (kind == Anemone)
        light = dye(0xeaa637);
    if (star)
        light = dye(0x986720);
    int steps = macro ? 22 : close ? 14 : 9, rings = macro ? 4 : close ? 2 : 1;
    int m = g.add(o + axis * (rad * crown), light, axis);
    for (int ring = 1; ring <= rings; ring++)
    {
        double t = double(ring) / rings;
        for (int j = 0; j < steps; j++)
        {
            double phi = UE_TWO_PI * j / steps;
            V dir = u * cos(phi) + v * sin(phi);
            double h = crown * (1. - t * t) + .019 * t;
            C disc = blend(light, shade, t * t);
            int k = g.add(o + rad * (dir * (outer * t) + axis * h), disc,
                          (axis + dir * (1.96 * t * crown / outer)).GetSafeNormal());
            int l = m + 1 + (ring - 1) * steps + (j + 1) % steps;
            if (ring == 1)
                g.tri(m, k, l);
            else
                g.quad(k - steps, k, l, l - steps);
        }
    }
    if (!close)
        return;
    // Disk florets pack in spirals. A ring of stalked anthers surrounds
    // the pistil in poppies, buttercups and anemones instead.
    const int count = bell ? 5 : star ? 7 : macro ? (daisy ? 52 : 28) : daisy ? 18 : 14;
    for (int j = 0; j < count; j++)
    {
        double phi = 2.39996323 * j;
        V d = u * cos(phi) + v * sin(phi), right = axis ^ d;
        double spread = daisy || star ? sqrt((j + .5) / count) * .921 : .679 + .176 * cos(4.71 * j);
        double width = bell ? .023 : star ? .098 : daisy ? .032 : .029;
        width *= .916 + .208 * sin(1.87 * j);
        double z = crown * (1. - spread * spread) + .016 * spread;
        V base = o + rad * (d * (outer * spread) + axis * z);
        double rise = daisy ? .021 : star ? .049 : bell ? .246 : .071 + .026 * cos(j * 2.364);
        double flare = daisy || star ? .012 : .046 + .045 * sin(j * 1.35);
        V tip = base + rad * (axis * rise + d * flare);
        C pollenColor = poppy ? blend(dye(0x43283a), dye(0x81809b), .51 + .463 * sin(4.17 * j))
                              : blend(dye(0xffaa14), dye(0xffeb81), .46 + .411 * sin(j * 1.303));
        if (star)
            pollenColor = dye(0xe7af29);
        if (!daisy && !star)
        {
            V stem = right * (rad * (macro ? .008 : .012));
            C tinting = poppy ? dye(0x5d4055) : dye(0xfaca44);
            int e = g.add(base - stem, tinting, d);
            g.add(base + stem, tinting, d);
            g.add(tip + stem * .76, pollenColor, d);
            g.add(tip - stem * .76, pollenColor, d);
            g.quad(e, e + 1, e + 2, e + 3);
        }
        pollen(g, tip, axis, right, rad * width,
               rad * width *
                   (star    ? .82
                    : daisy ? 1.
                            : 1.24),
               pollenColor, macro);
    }
    if (poppy)
    {
        V hub = o + axis * (.131 * rad);
        C pod = dye(0x79955b);
        g.oval(hub, V(.136 * rad), pod, macro ? 12 : 8);
        for (int j = 0; j < 10; j++)
        {
            V d = u * cos(j * UE_TWO_PI / 10.) + v * sin(j * UE_TWO_PI / 10.);
            V edge = (axis ^ d) * (.012 * rad), a = hub + axis * (rad * .137);
            V b = hub + rad * (axis * .082 + d * .111);
            g.face(a - edge, b - edge, b + edge, a + edge, dye(0xbec784));
        }
    }
    else if (!star && !daisy && !bell)
    {
        C middle = dye(cup ? 0x9fb634 : 0xc3ae39);
        pollen(g, o + axis * (crown * rad), axis, u, rad * .096, rad * .081, middle, true);
        if (macro)
            for (int j = 0; j < 9; j++)
            {
                V d = u * cos(2.39996 * j) + v * sin(2.39996 * j);
                V a = o + rad * (axis * (crown + .049) + d * .062);
                pollen(g, a, axis, d, rad * .031, rad * .034, blend(middle, dye(0xffdc62), .52), false);
            }
    }
}

inline void corolla(Geo &g, V o, V axis, int kind, double scale, int quality)
{
    const auto &s = seed[kind];
    V u, v;
    axis.FindBestAxisVectors(u, v);
    v = axis ^ u;
    const double rad = s.radius * scale;
    const C pigment = dye(s.pigment), center = dye(s.heart);
    const bool near = quality <= 0, macro = quality < 0;
    const bool bell = kind == Harebell;
    int rows = macro ? 8 : near ? 4 : 3, columns = macro ? 8 : near ? 4 : 2;
    for (int j = 0; j < s.count; j++)
    {
        double phi = UE_TWO_PI * j / s.count + (bell ? 0. : .049 * cos(j * 13.));
        V d = u * cos(phi) + v * sin(phi), across = axis ^ d;
        double span = rad * FMath::Min(.847, (kind == Edelweiss    ? 1.64
                                              : kind == Cornflower ? 2.41
                                                                   : 3.27) /
                                                 s.count);
        double cup = s.fold * (1. + .19 * sin(2.63 * j)) * scale;
        double reach = rad * (1. + .075 * cos(j * 2.41));
        double curl = kind == Poppy ? .154 : kind == Daisy ? .036 : .084;
        double bow = kind == Daisy ? .101 : kind == Edelweiss ? .173 : kind == Poppy ? -.081 : .007;
        auto surface = [&](double t, double a) {
            // Enclose a little bell in five joined lobes. The other plants
            // have separate, tapering leaves with rippled or notched edges.
            if (bell)
            {
                double r = rad * (.171 + .651 * t + .083 * sin(t * UE_TWO_PI));
                double angle = phi + UE_PI * (a * 1.015) / s.count;
                double lip = rad * .232 * pow(sat(t), 4.) * cos(UE_PI * a);
                return o + (u * cos(angle) + v * sin(angle)) * r + axis * (t * s.fold * scale + lip);
            }
            double arch = sin(UE_PI * t);
            double breadth = pow(sat(sin(UE_PI * (.036 + .932 * t))), kind == Edelweiss ? .821 : .491);
            if (kind == Cornflower)
                breadth = .12 + .29 * t + .62 * t * t;
            double wave = sin(j * 3.17 + 5.11 * t + 3.87 * a);
            bool rounded = kind != Cornflower && kind != Edelweiss;
            if (rounded)
            {
                double profile = sin(.5 * UE_PI * pow(sat(t), kind == Daisy ? .76 : .91));
                breadth = .071 + .842 * profile + .117 * arch;
                if (kind == Daisy)
                    breadth *= 1. - .17 * t;
                if (kind == Poppy)
                    breadth *= 1.036 + .137 * arch;
            }
            double tuft = kind == Cornflower ? cos(a * UE_TWO_PI) * .16 : -.145 * a * a;
            if (rounded)
            {
                double roundness = 1. - sqrt(sat(1. - .984 * a * a));
                tuft = -roundness * (kind == Daisy ? .111 : kind == Poppy ? .243 : .313);
                tuft += .017 * sin(8.47 * a + j * 4.78) + .021 * cos(a * 4.723 + j * 3.);
            }
            double split = kind == Daisy || kind == Anemone ? -.047 * exp(-16. * a * a) : 0.;
            double r = reach * (.044 + .956 * t + (tuft + split) * pow(sat(t), 3.));
            double side = span * breadth * a + .071 * rad * arch * sin(phi * 8.31);
            double lift =
                cup * (.4 * t + .6 * t * t) + rad * (bow * arch + curl * (.56 * a * a + .687 * wave) * t);
            double lip = .016 * sin(7.1 * a + 2.11 * j + 4. * t) * t * t + .024 * a * sin(j * 3.739);
            if (kind == Poppy)
                lip += .027 * sin(12.7 * a + 6.3 * t + j) * t;
            lift += rad * (lip * t + .031 * cos(3.089 * j) * arch);
            return o + d * r + across * side + axis * lift;
        };
        C shade = blend(pigment, center, kind == Poppy ? .82 : kind == Anemone ? .34 : .411);
        C rim = blend(pigment, dye(0xfffbe9), kind == Poppy ? .051 : kind == Edelweiss ? .411 : .143);
        for (int h = 0; h <= rows; h++)
            for (int k = 0; k <= columns; k++)
            {
                double t = double(h) / rows, a = 2. * k / columns - 1.;
                V p = surface(t, a);
                V along = surface(t + .003, a) - surface(t - .003, a);
                V left = surface(t, a + .003) - surface(t, a - .003);
                V n = (along ^ left).GetSafeNormal(1.e-18, axis);
                if ((n | axis) < 0)
                    n = -n;
                C col = blend(shade, pigment, smooth(.046, .49, t));
                col = blend(col, rim, smooth(.66, 1., t));
                col = tint(col, .967 + .09 * sin(j * 5.41) + .073 * a * a);
                // Keep an atlas gutter around every specimen. Even petals
                // alternate their vein patterns across the midrib.
                double x = .5 + .456 * a * ((j & 1) ? -1. : 1.);
                int m = g.tex(p, col, n, {(kind % 4) + x, 1.04 + kind / 4 + .92 * t});
                if (k && h)
                    g.quad(m - columns - 2, m - 1, m, m - columns - 1);
            }
    }
    if (kind != Lupine)
        heart(g, o + axis * (bell ? s.fold * scale * .667 : 0.), axis, u, v, kind, center, rad, quality);
}

// The pea-shaped flowers on a lupine have an upright banner above two
// wings and a pale keel. Each successive whorl is a little less open.
inline void lupine(Geo &g, V o, V out, double stage, bool macro)
{
    V right = Z ^ out;
    double size = .031 * (1. - .47 * stage);
    C mauve = dye(0xa47be9), purple = dye(0x6744b9), cream = dye(0xffe6af);
    int rows = macro ? 6 : 3, columns = macro ? 6 : 4;
    double spread = 1. - .474 * stage;
    auto hood = [&](double f, double x) {
        double width = .14 + sin(f * UE_PI * .837) * .674;
        double arch = .34 + .32 * f - .34 * f * f + .216 * x * x * f + .279 * stage * f;
        return o + size * (out * (arch - .27) + right * (x * width * spread) +
                           Z * (1.16 * f - .179 * x * x * f - .093 * f * exp(-19. * x * x)));
    };
    for (int k = 0; k <= rows; k++)
        for (int j = 0; j <= columns; j++)
        {
            double f = double(k) / rows, x = 2. * j / columns - 1.;
            V u = hood(f + .003, x) - hood(f - .003, x);
            V v = hood(f, x + .003) - hood(f, x - .003);
            C c = blend(purple, mauve, f);
            c = blend(c, cream, smooth(.496, .214, fabs(x)) * smooth(.81, .46, f));
            int n = g.tex(hood(f, x), c, (v ^ u).GetSafeNormal(1.e-18, out), {.5 + .453 * x, 2.04 + .92 * f});
            if (k && j)
                g.quad(n - columns - 2, n - 1, n, n - columns - 1);
        }
    for (double s : {-1., 1.})
    {
        V a = o - right * (.017 * size * s);
        V b = o + size * (out * .36 + right * (s * .463 * spread) + Z * .248);
        V c = o + size * (out * .99 + right * (s * .116) + Z * (.166 + .376 * stage));
        V d = o + size * (out * .548 + right * (s * .213 * spread) - Z * .087);
        g.face(a, b, c, d, blend(mauve, purple, .41 + .287 * s));
    }
    V tip = o + size * (out * .88 + Z * (.171 + .388 * stage));
    g.tube(o, tip, .21 * size, .096 * size, dye(0xd8c2f7), macro ? 7 : 4);
    if (macro)
        pollen(g, tip, out, right, .087 * size, .076 * size, cream, true);
}

// Leaves grow from a single node. The outside vertices sit above the rib,
// and their wind weights increase towards the tip.
inline void lance(Geo &g, V root, V dir, C base, C edge, int kind, double size, double weight, int quality)
{
    const bool star = kind == Edelweiss;
    const bool many = kind == Lupine;
    const int rows = quality < 0 ? 9 : quality ? 3 : 5, segments = quality > 0 ? 2 : 4;
    const double length = (many ? .099 : star ? .092 : .144) * size;
    V across = Z ^ dir;
    for (int j = 0; j <= rows; j++)
    {
        double t = double(j) / rows;
        double width = length *
                       (star            ? .195
                        : many          ? .118
                        : kind == Poppy ? .263
                                        : .158) *
                       (.036 + sin(UE_PI * pow(t, 1.23)));
        if (kind == Poppy && (j % 2))
            width *= .63;
        double curl = .1 + .372 * sin(size * 16.);
        V point = root + length * (dir * t + Z * (.314 * t + .351 * t * (1. - t) * 4. + curl * t * t) +
                                   across * (.075 * sin(t * UE_PI)));
        V along = (dir + Z * (1.718 + t * (2 * curl - 2.808))).GetSafeNormal();
        V up = (along ^ across).GetSafeNormal();
        for (int k = 0; k <= segments; k++)
        {
            double a = 2. * k / segments - 1.;
            V p = point + width * (a * across + Z * (fabs(a) * .347 + .12 * a * sin(t * 7.)));
            C color = blend(base, edge, .13 + .8 * t);
            if (star)
                color = blend(color, dye(0xccddbe), .39);
            color = tint(color, .844 + .17 * t + .176 * a * a, float(weight + t * .297));
            int m = g.tex(p, color, (up - across * (.54 * a)).GetSafeNormal(),
                          {(kind % 4) + .5 + .454 * a, 4.04 + kind / 4 + .92 * t});
            if (k && j)
                g.quad(m - segments - 2, m - 1, m, m - segments - 1);
        }
    }
}

inline void calyx(Geo &g, V o, V axis, double r, C green)
{
    V u, v;
    axis.FindBestAxisVectors(u, v);
    v = axis ^ u;
    for (int j = 0; j < 5; j++)
    {
        double a = UE_TWO_PI * j / 5;
        V d = u * cos(a) + v * sin(a), across = axis ^ d;
        int k = g.add(o - axis * (r * .239), tint(green, .514), d);
        g.add(o + r * (d * .139 - across * .109 - axis * .07), green, d);
        g.add(o + r * (d * .139 + across * .109 - axis * .07), green, d);
        g.add(o + r * (d * .39 + axis * .038), tint(green, 1.29), -axis);
        g.quad(k, k + 1, k + 3, k + 2);
    }
}
} // namespace Wildflower
