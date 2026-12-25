#include "Valley.h"
#include "Wildflower.h"

using namespace Spring;

namespace
{
// The geraniums on the balcony have lobed leaves with a dark horseshoe
// band. The outside edge ripples around the ribs and droops over the box.
void roundLeaf(Geo &g, V base, V dir, double size, double tilt, int lod, int index)
{
    V normal = (Z + dir * tilt).GetSafeNormal();
    V u = (dir - Z * tilt).GetSafeNormal(), v = normal ^ u;
    C pigment = blend(dye(0x254916), dye(0x668339), .43 + .39 * cos(index * 4.179));
    int steps = lod == 0 ? 32 : lod == 1 ? 17 : lod == 2 ? 9 : 6;
    int rings = lod == 0 ? 5 : lod == 1 ? 3 : 1;
    // Map the veins in the plane of the lamina. The UV never crosses the
    // edge of the atlas cell, even on the longest central lobe.
    int center = g.tex(base, tint(pigment, .527), normal, UV(1.5, 4.24));
    for (int l = 1; l <= rings; l++)
    {
        double t = double(l) / rings;
        int first = g.p.Num();
        for (int k = 0; k < steps; ++k)
        {
            double a = UE_TWO_PI * k / steps, c = cos(a);
            V outward = u * c + v * sin(a);
            double rib = cos(a * 7. + .16 * sin(a * 13.));
            double reach = 1. - .081 * rib - .031 * cos(21. * a);
            reach *= 1. - .826 * pow(.5 - .5 * c, 12.);
            double curl = t * (.142 - .342 * t + .061 * rib + .11 * sin(3. * a - .7));
            V p = base + (outward * (reach * t) + normal * curl) * size;
            double shade = 1. - .31 * smooth(.25, .57, t) * smooth(.81, .62, t) + .184 * rib + .125 * t;
            V n = (normal + outward * (.52 * t - .21 * rib)).GetSafeNormal();
            UV leaf(1.5 + .432 * sin(a) * t, 4.24 + reach * t * c * (c > 0. ? .614 : .189));
            int m = g.tex(p, tint(pigment, shade), n, leaf);
            int next = first + (k + 1) % steps;
            if (l == 1)
                g.tri(center, m, next);
            else
                g.quad(m - steps, m, next, next - steps);
        }
    }
}

void umbel(Geo &g, V origin, V normal, C pigment, double scale, int lod)
{
    V x, y;
    normal.FindBestAxisVectors(x, y);
    y = normal ^ x;
    if (lod > 1)
    {
        // Keep the dark throat and pale petals on a lobed, shallow cup.
        int steps = lod == 2 ? 11 : 7;
        int h = g.add(origin + normal * .043 * scale, tint(pigment, 1.24), normal);
        for (int k = 0; k < steps; ++k)
        {
            double a = UE_TWO_PI * k / steps;
            V d = x * cos(a) + y * sin(a);
            g.add(origin + scale * (d * (.081 + .009 * cos(a * 5.)) + normal * .006),
                  tint(pigment, .77 + .3 * cos(k * 3.)), (normal + d * 1.62).GetSafeNormal());
            g.tri(h, h + 1 + k, h + 1 + (k + 1) % steps);
        }
        return;
    }
    // Each head is a dome of tiny, outward facing five-petalled flowers.
    for (int j = 0; j < 13; ++j)
    {
        double a = j * 2.399963, spread = sqrt(j / 12.);
        V ray = x * cos(a) + y * sin(a);
        V axis = (normal * (1. - .63 * spread) + ray * spread).GetSafeNormal();
        V head = origin + scale * (ray * (.057 * spread) + normal * (.046 - .051 * spread * spread));
        V along, across;
        axis.FindBestAxisVectors(along, across);
        across = axis ^ along;
        C rose = blend(pigment, dye(0xffefdf), .026 + .026 * sin(11.61 * j));
        C heart = blend(pigment, dye(0x57192f), .51);
        if (!lod)
            g.tube(origin - normal * .032 * scale, head, .0021, .0014, dye(0x677728), 4);
        double radius = scale * (.027 + .0029 * sin(4.72 * j));
        for (int k = 0; k < 5; ++k)
        {
            double phi = UE_TWO_PI * k / 5. + a;
            V d = along * cos(phi) + across * sin(phi), side = axis ^ d;
            // A flared, cupped petal. The top pair have darker streaks
            // leading the eye to the throat. Stagger the outside lips.
            const int segments = lod ? 4 : 8, rows = lod ? 1 : 2;
            const double curl = .121 + .158 * cos(j + k * 17.);
            const double size = radius * (.955 + .073 * cos(phi + 17.25 * j));
            int stem = g.tex(head, heart, axis, {1.5, 2.03});
            for (int row = 1; row <= rows; ++row)
            {
                const double f = double(row) / rows;
                for (int sideIndex = 0; sideIndex <= segments; ++sideIndex)
                {
                    double q = (2. * sideIndex / segments - 1.);
                    double u = sin(q * 1.689);
                    double t = f * (.625 + .407 * cos(q * 1.689) - .04 * exp(-58. * q * q));
                    double v = (.485 * f + .068) * u;
                    double lift =
                        t * (.396 * (1. - t) + curl + .189 * v * v) + .081 * q * f + .024 * sin(7. * q + phi) * f;
                    V n = (axis + d * (.792 * t - .396 - curl) - side * (.287 * v + .081)).GetSafeNormal();
                    C col = blend(heart, rose, smooth(.01, .483, t));
                    if (!lod && row == 1 && k < 2 && fabs(q) < .61)
                        col = blend(col, heart, .357);
                    if (row == rows)
                        col = blend(col, dye(0xffebbf), .081);
                    int m = g.tex(head + (d * t + side * v + axis * lift) * size, col, n,
                                  {1.5 + .45 * u, 2.051 + .883 * t});
                    if (sideIndex)
                    {
                        if (row == 1)
                            g.tri(stem, m - 1, m);
                        else
                            g.quad(m - segments - 2, m - 1, m, m - segments - 1);
                    }
                }
            }
        }
        if (!lod)
            for (int k = 0; k < 3; ++k)
            {
                V end = head + axis * .006 + (along * cos(k * 2.094) + across * sin(k * 2.094)) * .0028;
                g.tube(head, end, .00083, .001, dye(0xf09a72), 4);
                g.oval(end, V(.00131), dye(0xffc649), 4);
            }
    }
}

void planter(Geo &g, int variety, int lod)
{
    const bool cart = variety >= 3;
    constexpr int geraniums[] = {0xeb1f2d, 0xfe426b, 0xfff8da};
    constexpr int spring[] = {Wildflower::Buttercup, Wildflower::Anemone, Wildflower::Cornflower,
                              Wildflower::Daisy, Wildflower::Lupine};
    C green = dye(0x56772e);
    FRandomStream seed(75692 + variety * 597);
    auto pick = [&](double a, double b) { return double(seed.FRandRange(a, b)); };
    const bool spike = variety == 7;
    for (int j = 0; j < (spike ? 1 : cart ? 3 : 4); j++)
    {
        double angle = j * 2.4 + variety * .564;
        V facing = flat(angle);
        bool hanging = !cart && j == 3;
        if (hanging)
            facing = (X + Y * pick(-.39, .39)).GetSafeNormal();
        V root = facing * .027 - Z * .023;
        double reach = hanging ? .261 : pick(.073, .155);
        double tall = spike ? .779 : cart ? pick(.381, .527) : pick(.159, .341);
        double droop = hanging ? (variety == 1 ? .376 : variety == 2 ? .028 : .185) : 0.;
        auto trail = [&](double t) {
            double rise = hanging ? .648 * t * (1. - t) - droop * t * t + .093 * pow(t, 7.)
                                  : t * tall + .042 * sin(t * UE_PI);
            double width = reach * t * (hanging ? 1.93 - .912 * t : 1.);
            double turn = hanging ? (.084 - .092 * variety) * t * t + .028 * sin(11. * t) * t : 0.;
            return root + facing * width + Z * rise + Y * (.021 * sin(t * UE_PI * 1.77) + turn);
        };
        V axis =
            (facing * (hanging ? 1.2 : pick(.27, 1.18)) + Z * (hanging ? .41 : 1.) + X * .244).GetSafeNormal();
        if (lod < 3)
            g.cord(trail, hanging ? .0049 : .0053, green, lod ? 6 : 11, lod ? 4 : 6);
        for (int k = 0; k < (hanging ? 12 : 4); ++k)
        {
            double t = hanging ? .202 + .735 * sqrt((k + .11) / 11.5) : .138 + .684 * (k + .11) / 4.;
            V dir = flat(angle + 2.4 * k + pick(-.27, .27));
            V p = trail(t);
            double scale = pick(.739, 1.12);
            if (lod >= 2 && k % 2)
                continue;
            if (cart)
            {
                Wildflower::lance(g, p, dir, green, dye(0x98b344), spring[variety - 3], scale, .23, lod);
                continue;
            }
            V elbow = p + dir * .038 + Z * .017;
            if (lod == 0)
                g.tube(p, elbow, .0031, .0022, green, 4);
            roundLeaf(g, elbow, dir, scale * .079, (hanging ? .93 : .54) + .427 * cos(angle + k), lod,
                      k + variety * 5);
            if (hanging && k == 7 && variety == 1)
            {
                V bud = p + Y * .083 + X * .071 + Z * .036;
                if (lod < 2)
                    g.tube(p, bud, .004, .003, green, 4);
                umbel(g, bud, (X + Y + Z).GetSafeNormal(), dye(geraniums[0]), .62, lod);
            }
        }
        if (cart)
        {
            int kind = spring[variety - 3];
            if (spike)
            {
                int buds = lod > 1 ? 7 : 23;
                for (int i = 0; i < buds; i++)
                {
                    double t = double(i) / buds;
                    V p = trail(.595 + .405 * t), radial = flat(i * 2.39996);
                    if (lod < 2)
                        Wildflower::lupine(g, p, radial, t, false);
                    else
                        g.oval(p, V(.046 - .023 * t), dye(0xa47be9), 4);
                }
            }
            else if (lod < 2)
                Wildflower::corolla(g, trail(1.), axis, kind, .932, lod);
            else
                umbel(g, trail(1.), axis, dye(Wildflower::seed[kind].pigment), .974, lod);
        }
        else
            umbel(g, trail(1.), axis, dye(geraniums[variety]), hanging ? .836 : 1., lod);
    }
    // Weight all co-located vertices alike to keep stems joined in a gust.
    for (int i = 0; i < g.p.Num(); ++i)
        g.c[i].A = .31 * smooth(.01, .421, g.p[i].Size() * .01);
}

// There is no rectangular foliage cutout. Each leaflet folds along its
// centre rib and carries the same vein material as the meadow plants.
void creeper(Geo &g, int variety, int lod)
{
    C dark = dye(0x314512), light = dye(0x96a635);
    int count = variety == 1 ? 24 : 15;
    double reach = variety == 1 ? .997 : variety == 0 ? .424 : .356;
    auto runner = [&](double t) {
        return V(.147 * sin(3.11 * t) + .043 * sin(12. * t) * t,
                 (.061 + .028 * variety) * sin(8.52 * t + .743 * variety) * t, -reach * t + .162 * sin(t * 3.57));
    };
    if (lod <= 1)
        g.cord(runner, .005, tint(dark, .813, .038), 21, 5);
    for (int j = 0; j < count; j++)
    {
        double t = (j + .603) / count;
        double phi = j * 2.39996 + variety * 5.17;
        V p = runner(t), dir(.33 + .68 * cos(phi), sin(phi), .273 * cos(3.48 * phi) - .249 * t);
        V tip = p + dir * (.121 + .042 * cos(j * 6.62));
        V side = (Z ^ dir).GetSafeNormal(1.e-15, Y);
        if (lod <= 1)
            g.tube(p, tip, .0034, .0027, tint(dark, .824, .031), 4);
        if (lod == 2 && j % 2 == 1)
            continue;
        for (int i = -1; i <= 1; i++)
        {
            if (lod > 0 && i < 0)
                continue;
            double green = .517 + .271 * sin(3.14 * t) + .166 * cos(phi * 4.231 + i);
            V axis = (dir + side * (.976 * i) - Z * (.538 + .431 * t)).GetSafeNormal();
            V w = (Z ^ axis).GetSafeNormal(1.e-16, Y);
            V norm = (axis ^ w).GetSafeNormal();
            double size = (i ? .107 : .132) * (.94 + .29 * cos(phi - i * 3.43)) * (1. - .343 * t) *
                          (lod == 0   ? 1.
                           : lod == 1 ? 1.173
                                      : 1.477);
            int rows = lod ? 4 : 8;
            for (int v = 0; v <= rows; v++)
            {
                double x = double(v) / rows;
                // UE_PI is single precision. Its sine at the tip can
                // round just below zero, outside pow's fractional domain.
                double half = size * (.012 + .439 * pow(sat(sin(UE_PI * pow(x, .737))), .884));
                half *= 1. + .185 * cos(x * 24.1 + phi);
                for (int k = -1; k <= 1; k++)
                {
                    V q = tip + axis * (size * x) + w * (half * k) +
                          norm * (.221 * half * fabs(k) - .172 * size * x * x);
                    C col = blend(dark, light, sat(green * (.13 + .893 * x) + .09 * fabs(k)));
                    int b = g.tex(q, tint(col, .86 + .137 * x),
                                  (norm - w * (k * .548) + axis * (.37 * x)).GetSafeNormal(),
                                  UV(1.5 + k * .449, 4.025 + .94 * x));
                    if (k != -1 && v)
                        g.quad(b - 4, b - 1, b, b - 3);
                }
            }
        }
        if ((variety == 2 ? j % 3 == 1 : variety == 0 ? j == 5 : j == 6 || j == 15) && lod < 2)
        {
            V bud = tip + X * .092 + Z * .033;
            V axis = (X + Y * (.588 * sin(phi)) + Z * (.377 + .66 * cos(phi))).GetSafeNormal();
            g.tube(tip, bud, .004, .002, light, 4);
            Wildflower::corolla(g, bud, axis, variety == 0 ? Wildflower::Buttercup : Wildflower::Daisy,
                                .831 + .263 * sin(phi * 3.442), lod);
        }
    }
    for (int j = 0; j < g.p.Num(); j++)
    {
        double hanging = sat(-g.p[j].Z / (reach * 100.));
        g.c[j].A = .086 + .109 * hanging + .079 * hanging * hanging;
    }
}
} // namespace

void FValley::windowGardens()
{
    gardenWind = dynamic(TEXT("Potted"));
    for (int variant = 0; variant < int(UE_ARRAY_COUNT(homes.gardens)); ++variant)
    {
        auto &place = homes.gardens[variant];
        if (place.IsEmpty())
            continue;
        TArray<Geo> levels;
        levels.SetNum(4);
        for (int lod = 0; lod < 4; ++lod)
            planter(levels[lod], variant, lod);
        auto *mesh = prototype(levels, {1.f, .117f, .047f, .018f}, TEXT("Potted"));
        auto *batch = instances(mesh, true, 193);
        batch->AddInstances(place, false, true, false);
        place.Empty();
    }
    for (int kind = 0; kind < 3; kind++)
    {
        auto &places = homes.vines[kind];
        if (places.IsEmpty())
            continue;
        TArray<Geo> levels;
        levels.SetNum(3);
        for (int lod = 0; lod < 3; lod++)
            creeper(levels[lod], kind, lod);
        auto *batch = instances(prototype(levels, {1.f, .048f, .018f}, TEXT("Potted")), true, 152);
        batch->SetWorldPositionOffsetDisableDistance(6800);
        batch->AddInstances(places, false, true, false);
        places.Empty();
    }
}
