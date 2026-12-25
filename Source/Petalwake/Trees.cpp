#include "Valley.h"
#include "Windflowers.h"
#include "Strata.h"

using namespace Spring;
namespace
{
// The lower edge of an atlas cell is the base of the twig. Give foliage an
// outward-facing crown normal instead of the normal of a paper-thin card.
void leafFan(Geo &g, int slot, V root, V tip, V across, C base, C top, V normal)
{
    UV lo((slot % 4) * .25 + .003, (slot / 4) * .25 + .003);
    g.card(root - across, root + across, tip + across, tip - across, base, top, normal, lo, lo + UV(.244, .244));
}

struct Sapling
{
    int species;
    FRandomStream seed;
    double random(double a, double b)
    {
        return seed.FRandRange(a, b);
    }
    Sapling(int type, int variant) : species(type), seed(27581 + type * 5823 + variant * 163)
    {
    }

    // Ring vertices are split at the UV seam. Flutes at the base merge
    // into roots before the cylindrical bole narrows at the first fork.
    void bole(Geo &g, V a, V b, double wide, double narrow, C bark, int lod, bool foot = false)
    {
        int around = lod == 0 ? 14 : lod == 1 ? 8 : 5;
        int rings = foot && !lod ? 5 : 2;
        V up = (b - a).GetSafeNormal(), right = (Y ^ up).GetSafeNormal(), front = up ^ right;
        for (int h = 0; h < rings; h++)
        {
            const double fractions[] = {0., .198, .251, .398, 1.};
            double t = rings == 2 ? double(h) : fractions[h];
            V center = FMath::Lerp(a, b, t);
            double radius = FMath::Lerp(wide, narrow, t), root = (foot ? smooth(.454, .098, t) : 0.);
            for (int j = 0; j <= around; j++)
            {
                double f = double(j) / around, theta = UE_TWO_PI * f + .042 * sin(3. * t);
                V norm = right * cos(theta) + front * sin(theta);
                double grain = .46 + .35 * sin(theta * 5. + .68) + .19 * cos(theta * 3. - t);
                double width = radius * (.96 + grain * (.083 + .853 * root));
                V nrm = (norm + up * (.058 + grain * root * .37)).GetSafeNormal();
                V p = center + norm * width;
                UV uv(f * 2., -2. - p.Z * (species < 2 ? 9.61 : 6.85));
                int m = g.tex(p, tint(bark, .836 + .184 * grain - .25 * root, .033 * t), nrm, uv);
                if (j && h)
                    g.quad(m - around - 2, m - around - 1, m, m - 1);
            }
        }
        if (foot && !lod)
        {
            for (int j = 0; j < 7; ++j)
            {
                V dir = flat(j * 2.4);
                V toe = dir * wide * (2.18 + .632 * sin(j * 7.)) - Z * wide * .49;
                V head = dir * wide * .64 + Z * wide * .92;
                g.sweep([&](double h) { return FMath::Lerp(head, toe, h) - Z * (sin(UE_PI * h) * wide * .39); },
                        [=](double h) { return wide * (.647 - .508 * h); }, tint(bark, .774, 0), 3, 5, Z ^ dir);
            }
        }
    }
    void conifer(Geo &g, int lod)
    {
        const bool spring = species == 1;
        double skirt = random(.109, .242), span = random(.166, .218) * (spring ? 1.23 : 1.);
        C deep = spring ? C(.37, .48, .27) : C(.29, .358, .284);
        C sun = spring ? C(.69, .8, .46) : C(.64, .745, .593);
        if (lod == 3)
        {
            for (int j = 0; j < 3; ++j)
                leafFan(g, species + 6, V::ZeroVector, Z, flat(j * UE_PI / 3) * (span * 1.07), tint(deep, .69, 0),
                        tint(sun, .98, .86), (flat(j * UE_PI / 3 + .5 * UE_PI) + Z * .89).GetSafeNormal());
            return;
        }
        const C bark = tint(dye(0x664d35), .9, 0);
        V bend = flat(random(0, 6.28)) * random(.009, .032);
        bole(g, -Z * .076, Z * .52 + bend * .18, .016, .010, bark, lod, true);
        bole(g, Z * .52 + bend * .18, Z * .98 + bend, .010, .0019, bark, lod);
        if (!lod)
        {
            for (int j = 0; j < 11; ++j)
            {
                double f = (j + .56) / 11.;
                V dir = flat(j * 2.4 + .344);
                V a = Z * (skirt * (.361 + .56 * f)) + bend * (.04 * f);
                V b = a + dir * (.017 + .048 * f + .023 * cos(18. * f)) - Z * .019;
                g.tube(a, b, .0034, .0011, tint(bark, .81, 0), 6);
                if (j % 2)
                    g.tube(b, b + dir * .022 + Z * .009, .0012, .0002, tint(bark, 1.45, .01), 4);
            }
        }
        // Thin the same living whorls at distance. Regenerating the
        // trunk at a new spacing made every limb jump during a pass.
        constexpr int limbs = 122;
        const int retained = lod == 0 ? limbs : lod == 1 ? 76 : 37;
        for (int j = 0; j < limbs; ++j)
        {
            double f = (j + random(-.36, .39)) / limbs, theta = j * 2.4 + random(-.18, .18);
            double h = skirt + f * (.98 - skirt), length = span * pow(1. - f, .72) * random(.68, 1.13) + .008;
            V dir = flat(theta), side = Z ^ dir;
            V a = Z * h + bend * h * h;
            double hang = length * (random(.19, .52) - f * .41);
            V b = a + dir * (length * .57) - Z * (hang * .84 + length * .063);
            V tip = a + dir * length - Z * hang;
            V across = side * length * (lod == 0 ? .354 : lod == 1 ? .49 : .67);
            V normal = (dir * (1. - .45 * f) + Z * (.64 + .31 * f)).GetSafeNormal();
            C leaf = tint(blend(deep, sun, f * .78 + .17), random(.61, 1.14), .17 + .47 * f);
            C bright = tint(leaf, 1.27, .52 + .48 * f);
            if ((j * 37 + 13) % limbs >= retained)
                continue;
            if (!lod)
            {
                g.tube(a, b, .0031 * (1 - .75 * f), .001, tint(bark, 1, .12 * f), 4);
                if (j % 11 == 2 && f > .105 && f < .742)
                {
                    // Paired last-season cones hang from the lateral twig.
                    double d = length * .039;
                    V prong = b + (tip - b) * .68 + side * length * .138;
                    g.tube(b, prong, .0012, .00041, tint(bark, .8, .349), 4);
                    for (int q = 0; q < 2; q++)
                    {
                        V top = prong + side * ((q - .5) * d * 1.16);
                        V axis = (Z + dir * .263 + side * (q - .5) * .84).GetSafeNormal();
                        FRotator facing = FRotationMatrix::MakeFromZ(axis).Rotator();
                        C ochre = tint(dye(q ? 0x9d6236 : 0x71472e), .96, .389);
                        g.oval(top - axis * d, V(d * .413, d * .448, d * 1.12), ochre, 6, facing);
                        g.tube(top - axis * d * .654, top - axis * d * .911, d * .433, d * .491,
                               tint(ochre, .627, .39), 5);
                    }
                }
                for (double sign : {-1., 1.})
                {
                    V sprig = b + dir * length * .31 + across * sign * .84 - Z * length * .085;
                    leafFan(g, species, a + (b - a) * .47, sprig, (across + .12 * length * Z) * .58,
                            tint(leaf, .56, .12), bright, normal);
                }
            }
            // A hanging fan crosses the flatter sun-facing needles. Changing
            // the split angle toward the crown avoids horizontal shelves.
            leafFan(g, species, a, tip, across, tint(leaf, .48, .07), bright, normal);
            if (lod < 2 || !(j % 2))
                leafFan(g, species, a - Z * .007, tip + Z * length * .039,
                        (Z * length * (spring ? .24 : .29) + across * .28) * (lod == 2 ? 1.56 : 1.),
                        tint(leaf, .52, .07), bright, normal);
        }
        for (int j = 0; j < 3; ++j)
            leafFan(g, species, bend + Z * .82, bend + Z * 1.019, flat(j * 1.045) * .055, tint(sun, .71, .63),
                    tint(sun, 1., 1), (flat(j * 1.045) + Z).GetSafeNormal());
    }

    // A common skeleton for the three solid LODs. The same forks support
    // the silhouette at each distance. Only the skin and the outer twigs
    // lose subdivisions, so an orchard doesn't pop into different trees.
    struct Bough
    {
        V a, b, c, d;
        V at(double t) const
        {
            double s = 1. - t;
            return a * (s * s * s) + b * (3. * s * s * t) + c * (3. * s * t * t) + d * (t * t * t);
        }
        V tangent(double t) const
        {
            double s = 1. - t;
            return ((b - a) * (s * s) + (c - b) * (2. * s * t) + (d - c) * (t * t)).GetSafeNormal(1.e-16, Z);
        }
    };
    static double flex(V p)
    {
        return .032 + .39 * smooth(.26, .96, p.Z) + .21 * FMath::Min(.36, p.Size2D());
    }
    static void limb(Geo &g, const Bough &path, C bark, double radius, double thin, int spans, int sides)
    {
        V right, front, tangent = path.tangent(.0);
        tangent.FindBestAxisVectors(right, front);
        double along = 0.;
        V last = path.a;
        for (int k = 0; k <= spans; k++)
        {
            double t = double(k) / spans;
            V p = path.at(t);
            tangent = path.tangent(t);
            front = (tangent ^ right).GetSafeNormal(1.e-16, Y);
            right = front ^ tangent;
            double r = FMath::Lerp(radius, thin, t) * (.973 + .147 * exp(-t * 9.) + .077 * sin(8.94 * t));
            along += V::Dist(p, last);
            for (int j = 0; j <= sides; j++)
            {
                double s = double(j) / sides;
                V n = right * cos(s * UE_TWO_PI) + front * sin(s * UE_TWO_PI);
                double grain = .057 * cos(s * UE_TWO_PI * 3. + p.Z * 6.1);
                V q = p + n * (r * (1. + grain));
                int m = g.tex(q, tint(bark, .786 + .192 * n.Z + grain, flex(p)), n, UV(s, -2. - along * 8.13));
                if (j && k)
                    g.quad(m - sides - 2, m - sides - 1, m, m - 1);
            }
            last = p;
        }
    }
    // On exposed ridges the leading shoot often breaks under a heavy
    // snow pack. Side limbs take over, giving each crown several tips
    // at different heights. Give the trees one prevailing wind direction.
    void stonePine(Geo &g, int variant, int lod)
    {
        C bark = dye(variant % 2 ? 0x77584a : 0x655949);
        C old = dye(0x978677);
        C dark = variant < 2 ? C(.144, .219, .193) : C(.173, .214, .126);
        C tip = variant < 2 ? C(.516, .637, .379) : C(.591, .628, .322);
        double loss = .047 + .034 * variant;
        V lean = X * (.102 + loss);
        V stump = Z * (.183 + .016 * variant) + lean * .241;
        if (lod < 3)
        {
            bole(g, -Z * .11, stump, .032, .019, bark, lod, true);
            Bough snag{stump - Z * .037, stump + Z * .162, stump - X * .098 + Z * .357,
                       stump - X * .104 + Z * (variant == 1 ? .463 : .313)};
            limb(g, snag, old, .0165, .00524, lod == 2 ? 3 : 7, lod == 0 ? 7 : 4);
            for (int j = 0; j < 5; j++)
            {
                V a = snag.at(.47 + .073 * j);
                V d = flat(j * 2.4 - .138);
                V end = a + d * (.056 + .023 * variant) + Z * (.084 - .008 * j);
                g.tube(a, end, .0071, .0012, tint(old, .789, .11), 5);
                if (!lod)
                    g.tube(end - .46 * (end - a), end - d * .052 + Z * .088, .0022, .00083, tint(old, .863, .14),
                           4);
            }
        }
        int axes = variant & 1 ? 4 : 3;
        for (int k = 0; k < axes; ++k)
        {
            double azimuth = k * 2.39996 + variant * 1.345;
            V dir = flat(azimuth);
            double high = 1. - .146 * k - loss * (k ? .697 : .348) + .058 * sin(3.82 * k + variant);
            double offset = k ? .274 + .086 * cos(k * 4.1 + variant) : .059;
            V divergence = dir * offset;
            V head = Z * high + lean * (1. - .214 * k) + divergence;
            V elbowShift = (Z ^ dir) * (.09 + .16 * sin(variant * 7.23 + k * 8.11));
            V knee = stump + divergence * 1.31 + elbowShift - Z * (k ? .142 : .037);
            V shoulder = head - lean * .021 + divergence * .492 - Z * (.313 - .057 * k);
            Bough leader{stump - Z * (.014 + .011 * k), knee, shoulder, head};
            double radius = k ? .157 : .224;
            if (lod == 3)
            {
                V root = leader.at(.127);
                V crown = (leader.at(1.) - root).GetSafeNormal();
                for (int plane = 0; plane < 2; ++plane)
                {
                    V transverse = flat(plane * UE_HALF_PI + azimuth);
                    V across = (transverse - crown * (transverse | crown)).GetSafeNormal();
                    leafFan(g, variant % 2 + 6, root, head + Z * .031, across * radius * 1.12,
                            tint(dark, .79, .141), tint(tip, .93, .891), ((crown ^ across) + Z).GetSafeNormal());
                }
                continue;
            }
            limb(g, leader, bark, k ? .0132 : .0186, .0015, lod == 2 ? 4 : 9, lod == 0 ? 8 : 5);
            // Older leaders have gaps between distinct pads of needles.
            // Use the same levels at every distance, including the rows
            // thinned down to the outer silhouettes.
            int count = k ? 23 : 39;
            for (int j = 0; j < count; ++j)
            {
                double t = (j + random(.12, .84)) / count;
                int ring = j / (k ? 4 : 5);
                double fraction = (ring + random(.08, .37)) / (k ? 5.88 : 7.89);
                double level = .16 + .807 * FMath::Lerp(fraction, t, .247);
                V a = leader.at(level);
                V out = flat(azimuth + 2.421 * j + random(-.26, .26));
                V side = Z ^ out;
                // The long boughs carry snow lower. Short young shoots
                // turn back up into light along the top of each pad.
                double length = radius * (.248 + .81 * pow(1. - t, .68)) * random(.713, 1.163);
                V d = out + X * (.149 + .147 * variant);
                V end = a + length * (d + Z * (.176 + .542 * t + random(-.27, .073)));
                V elbow = a + length * (d * .631 - Z * (.374 - .369 * t));
                C foliage = tint(blend(dark, tip, .43 + .52 * t), random(.642, 1.031), flex(end));
                if (lod == 2 && (j * 17 + k) % 5 > 1)
                    continue;
                V normal = (out + Z * (.792 + .32 * t)).GetSafeNormal();
                V width = side * length * (lod == 2 ? .694 : lod == 1 ? .584 : .461);
                C bright = tint(foliage, 1.27, flex(end) + .114);
                if (lod == 0)
                {
                    Bough lateral{a, elbow, end - Z * length * .38, end};
                    limb(g, lateral, bark, .0039, .00078, 4, 4);
                    for (double s : {-1., 1.})
                    {
                        V mid = lateral.at(s < 0 ? .36 : .48);
                        V outer = lateral.at(.916) + width * (s * 1.106) + Z * (.137 * length);
                        leafFan(g, variant & 1, mid, outer, width * .497, tint(foliage, .65, flex(mid)), bright,
                                normal);
                        // A few short, new candles grow from the end of
                        // a real branch. They lean slightly into the sun.
                        if (s > 0 && (j + variant) % 4 == 2)
                        {
                            V tipAxis = Z + dir * .38;
                            V top = end + tipAxis * (.063 * length);
                            C fresh = tint(blend(foliage, dye(0x9fa45c), .526), 1., flex(end));
                            g.tube(end - Z * .004, top, .00174, .00073, fresh, 4);
                        }
                    }
                }
                leafFan(g, variant & 1, a - Z * (.06 * length), end, width, tint(foliage, .437, flex(a)), bright,
                        normal);
                if (lod < 2 || j % 3 == 0)
                    leafFan(g, variant & 1, a, end + Z * .019, Z * length * .408 + width * .31,
                            tint(foliage, .627, flex(a)), bright, normal);
            }
            for (int j = 0; j < 3; j++)
            {
                V from = leader.at(.816);
                V across = flat(j * 1.047 + azimuth) * (.046 - .005 * k);
                leafFan(g, variant & 1, from, head + Z * .037, across, tint(dark, .837, flex(from)),
                        tint(tip, .927, flex(head) + .12), ((Z ^ across) + Z * .038).GetSafeNormal());
            }
        }
    }

    static void bud(Geo &g, V p, V normal, V sense, double seedPhase, bool pink)
    {
        // Cup individual flower petals around a pollen disk. The leaf
        // folds share the same midrib, with a darker back and lighter tip.
        V u = (normal ^ sense).GetSafeNormal(1.e-16, Y), v = normal ^ u;
        double amount = flex(p);
        int count = pink ? 5 : 3;
        double radius = (pink ? .0048 : .0082) * (1. + .262 * cos(seedPhase));
        for (int j = 0; j < count; j++)
        {
            double angle = j * UE_TWO_PI / count + seedPhase;
            V dir = u * cos(angle) + v * sin(angle), side = normal ^ dir;
            V span = dir * radius;
            V tip = p + span + normal * (radius * ((pink ? .337 : -.234) + .22 * cos(3.74 * angle)));
            V across = side * radius * (pink ? .366 : .281);
            V mid = p + span * (pink ? .681 : .49) + normal * (radius * .054);
            C col = pink ? blend(dye(0xffc0cf), dye(0xfff6ee), .53 + .48 * sin(angle))
                         : blend(dye(0x488428), dye(0xb0c84c), .45 + .49 * cos(angle));
            C root = tint(col, pink ? .79 : .44, amount);
            C edge = tint(col, 1.09, amount);
            if (pink)
            {
                int m = g.add(p, root, normal);
                g.add(mid - across, edge, (normal - side * .18).GetSafeNormal());
                g.add(tip - across * .54, edge, (normal - dir * .24).GetSafeNormal());
                g.add(tip + across * .54, edge, (normal - dir * .24).GetSafeNormal());
                g.add(mid + across, edge, (normal + side * .18).GetSafeNormal());
                g.tri(m, m + 1, m + 2);
                g.tri(m, m + 2, m + 3);
                g.tri(m, m + 3, m + 4);
            }
            else
            {
                int m = g.add(p, root, normal);
                g.add(mid - across, edge, (normal - side * .45).GetSafeNormal());
                g.add(mid + normal * (radius * .14), tint(col, .916, amount), normal);
                g.add(mid + across, edge, (normal + side * .45).GetSafeNormal());
                g.add(tip, edge, normal);
                g.tri(m, m + 1, m + 2);
                g.tri(m + 2, m + 1, m + 4);
                g.tri(m, m + 2, m + 3);
                g.tri(m + 3, m + 2, m + 4);
            }
        }
        if (pink)
        {
            p += normal * (radius * .136);
            C pollen = tint(dye(0xffb327), 1., amount);
            int m = g.add(p + u * (radius * .264), pollen, normal);
            g.add(p + v * (radius * .26), pollen, normal);
            g.add(p - u * (radius * .274), pollen, normal);
            g.add(p - v * (radius * .259), pollen, normal);
            g.quad(m, m + 1, m + 2, m + 3);
        }
    }
    // Warp short, leaf-bearing spurs about the midrib. They are small
    // enough to turn in groups without a whole branch going edge-on.
    static void leaflet(Geo &g, int slot, V root, V tip, V halfSpan, V normal, C base, C light, double phase)
    {
        const V axis = (tip - root).GetSafeNormal(1.e-19, Z);
        V side = (halfSpan - axis * (axis | halfSpan)).GetSafeNormal(1.e-19, Y);
        const V bow = axis ^ side;
        double wide = halfSpan.Size();
        const UV lo((slot % 4) * .25 + .003, (slot / 4) * .25 + .003);
        for (int j = 0; j < 3; j++)
        {
            const double t = j * .5;
            double twist = phase * (t - .38);
            V across = side * cos(twist) + bow * sin(twist);
            for (int i = 0; i < 3; i++)
            {
                double u = i - 1;
                V p = FMath::Lerp(root, tip, t) + across * (u * wide);
                p += bow * (wide * (.244 * (1. - u * u) - .247 + .371 * t) * 4. * t * (1. - t));
                p -= Z * (u * u * wide * (.189 + .17 * t));
                V n = (normal + across * (u * .343) + Z * (.401 * t - .22)).GetSafeNormal(1.e-15, Z);
                C c = blend(base, light, t);
                int m = g.tex(p, c, n, lo + UV(.122 * i, .244 * (1. - t)));
                if (i && j)
                    g.quad(m - 4, m - 3, m, m - 1);
            }
        }
    }
    static void sprays(Geo &g, const Bough &twig, V normal, C bark, C leaf, double phase, bool pink)
    {
        FRandomStream pattern(76049 + FMath::RoundToInt(phase * 1642.));
        auto vary = [&](double a, double b) { return double(pattern.FRandRange(a, b)); };
        for (int j = 0; j < 9; j++)
        {
            double t = (j + vary(.25, .875)) / 9.;
            V axis = twig.tangent(t), right, above;
            axis.FindBestAxisVectors(right, above);
            double clock = phase + j * 2.4 + vary(-.372, .39);
            V fan = right * sin(clock) + above * cos(clock);
            V origin = twig.at(t);
            V ray = (axis * .531 + fan * .79 + normal * .296 + Z * (.14 + .257 * t)).GetSafeNormal();
            V across = (fan ^ axis).GetSafeNormal();
            V end = origin + ray * vary(.051, .094);
            V crown = (normal + ray * .574 + Z * .19).GetSafeNormal(1.e-15, Z);
            V arm = FMath::Lerp(origin, end, .47) - Z * .007;
            double w = vary(.029, .043);
            C green = tint(leaf, vary(.536, .741), flex(origin));
            C sun = tint(leaf, vary(.913, 1.19) * (.88 + .164 * t), vary(.686, .964));
            int slot = pink ? 15 : 10;
            V lateral = (across + Z * vary(-.694, .753)).GetSafeNormal(1.e-19, right);
            leaflet(g, slot, origin, end, lateral * w, crown, green, sun, vary(-1.18, .86));
            if (j % 2 == 0)
            {
                V finish = arm + ray * .046 + lateral * vary(-.043, .039) + Z * vary(-.037, .053);
                V u = ((finish - arm) ^ lateral).GetSafeNormal(1.e-16, axis);
                leaflet(g, slot, arm, finish, u * w * .816, crown, tint(green, 1., flex(arm)), sun,
                        vary(.48, 1.16));
                g.tube(origin, arm, .00089, .00047, tint(bark, 1., flex(origin)), 3);
            }
            if (j % 3 == 2)
            {
                // Keep a few flowers in true relief above the surrounding
                // shoots. These still show their raised centre from the side.
                V tip = origin + ray * .077;
                g.tube(origin, tip, .00081, .00031, tint(bark, 1., flex(origin)), 3);
                bud(g, tip, crown, axis, clock, pink);
                if (pink)
                    bud(g, FMath::Lerp(origin, tip, .871), (crown + across * .56).GetSafeNormal(), ray,
                        clock + 2.304, true);
            }
        }
    }
    void broadleaf(Geo &g, int lod)
    {
        const bool pink = species == 3;
        C leaf = pink ? C(.994, .811, .787) : C(.766, .863, .631);
        C bark = tint(dye(pink ? 0x67483e : 0x716454), 1., 0.);
        double breadth = random(.902, 1.096) * (pink ? 1.083 : .981);
        V lean = flat(random(0., UE_TWO_PI));
        double twist = random(-.79, .849);
        V fork = lean * random(.014, .041) + Z * (pink ? .232 : .286);
        V head = lean * random(-.057, .113) + (Z ^ lean) * (.036 * twist) + Z * .739;
        if (lod == 3)
        {
            for (int j = 0; j < 3; ++j)
                leafFan(g, 6 + species, V::ZeroVector, Z + head * .046, flat(j * UE_PI / 3) * (.431 * breadth),
                        tint(leaf, .61, 0), tint(leaf, .863, .87),
                        (flat(j * UE_PI / 3 + 1.57) + Z).GetSafeNormal());
            return;
        }
        bole(g, -Z * .087, fork, pink ? .034 : .029, .021, bark, lod, true);
        Bough leader{fork - Z * .043 - lean * .016, fork + Z * .121 + lean * .066, fork + Z * .286 - lean * .092,
                     head};
        limb(g, leader, bark, .022, .006, lod == 0 ? 8 : 4, lod == 0 ? 11 : 6);
        constexpr int branches = 12;
        const double anchors[6] = {.979, .774, .687, .961, .471, .825};
        const double turns[6] = {.11, -1.17, .941, -.431, 1.31, 1.119};
        for (int j = 0; j < branches; j++)
        {
            const double f = j / double(branches - 1);
            const double theta = twist + 2.4 * j + random(-.32, .32);
            const V dir = flat(theta), side = Z ^ dir;
            V a = leader.at(f * .924);
            // The low forks spread almost horizontally. Higher growth curls
            // up into the lighter, less crowded air above the orchard.
            double radial = breadth * (.217 * (1. - .807 * pow(f, 1.8)) + .021);
            radial *= random(.853, 1.054);
            double high = (pink ? .493 : .542) + (.765 - (pink ? .493 : .542)) * f + random(-.066, .062);
            V tip = dir * radial + side * random(-.064, .064) + Z * high + V(head.X, head.Y, 0) * f;
            V b = a + (tip - a) * .39 + side * random(-.049, .048) + Z * (pink ? -.028 : .017);
            V c = a + (tip - a) * .727 + side * random(-.068, .065) - Z * random(.041, .089);
            Bough main{a, b, c, tip};
            if (lod < 2)
                limb(g, main, bark, .0127 - .0064 * f, .0021, lod == 0 ? 5 : 2, lod == 0 ? 6 : 4);
            else
                g.tube(a + (a - tip) * .058, tip, .014 - .006 * f, .003, tint(bark, .71, .106), 3);
            for (int k = 0; k < 6; k++)
            {
                double t = anchors[k] + random(-.036, .021);
                V node = main.at(t);
                V ray = flat(theta + turns[k] + random(-.393, .383));
                double rise = random(.082, .164) + .029 * f;
                if (k == 0 && j > 8)
                    rise += .027;
                if (k == 3 || k == 5)
                    rise -= pink ? .103 : .061;
                double stretch = random(.114, .184) * (pink ? 1.034 : .955);
                if (k == 4)
                    stretch *= .846;
                V outer = node + ray * stretch + Z * rise;
                V radialTip(outer.X, outer.Y, 0.);
                if (radialTip.SizeSquared() > .412 * .412)
                    outer += radialTip.GetSafeNormal() * (.412 - radialTip.Size());
                outer.Z = FMath::Min(outer.Z, 1.013);
                V normal = (ray * .463 + dir * .68 + Z * (.36 + .62 * f + .15 * cos(k * 4.))).GetSafeNormal();
                C sun = tint(leaf, random(.731, 1.103) * (.893 + .167 * f), random(.72, .972));
                C green = tint(leaf, .414 + .179 * f, flex(node));
                V chord = (outer - node).GetSafeNormal(), left = Z ^ ray;
                V cross = (left + Z * random(-.716, .593)).GetSafeNormal();
                double width = random(.069, .111);
                if ((lod == 1 && k == 5) || (lod == 2 && k >= 3))
                    continue;
                V elbow = node + (outer - node) * .41 + left * .014 - Z * .021;
                V shoulder = node + (outer - node) * .673 + Z * .037;
                if (lod == 0)
                {
                    Bough twig{node, elbow, shoulder, outer};
                    limb(g, twig, bark, .0036, .00061, 4, 4);
                    sprays(g, twig, normal, bark, sun, 4.86 * f + 2.642 * k + theta, pink);
                    continue;
                }
                V centre = lod == 2 ? FMath::Lerp(a, node, .79) : node;
                V end = lod == 2 ? outer + Z * .041 : outer;
                if (lod == 2)
                {
                    leafFan(g, species + 2, centre, end, cross * (width * 1.762), green, sun, normal);
                    continue;
                }
                leaflet(g, species + 2, centre, end, cross * width * 1.246, normal, green, sun,
                        .757 * cos(j * 2. + k));
                V up = (chord ^ cross).GetSafeNormal(1.e-14, Z);
                V split = outer + cross * width * .163 + up * width * .34;
                leaflet(g, species, node + (elbow - node) * .57, split, (up + cross * .27) * (width * 1.144),
                        (normal + up * .254).GetSafeNormal(), tint(leaf, .569, flex(node)), sun, .983);
            }
        }
    }
};

#include "Orchard.inl"
} // namespace

void FValley::grove()
{
    orchard(*this);
    constexpr int types = 16;
    RockSections casts;
    const bool surveyGrove = FParse::Param(FCommandLine::Get(), TEXT("GroveSurvey"));
    int total = 0;
    TArray<FTransform> locations[types];
    // Keep the established woodland layout stable when editing a local
    // shore or slope. Each 16-column strip and the planted orchard have
    // independent random streams, sampled from the original grove layout.
    static constexpr int32 sowing[] = {
        3481517,     749448728,  -705700234,  -634153520,  -499229933,  42082598,    -1424660795,
        -869807271,  1610920791, -999093655,  84065648,    -456433000,  -473444827,  291573374,
        -159664839,  1348302654, 2086009601,  -1054065861, -1059814702, 532320150,   -668667866,
        47981275,    -206377508, -2024781405, -1383241741, 1705720867,  393719967,   1388186709,
        -350687033,  1108084865, 1104400626,  1570494466,  1630742321,  -1336844714, -1185299284,
        -1601340235, 201024988,  -1761812931, -1608781377, -1811928550, -380891293,  -119001443,
        1588814246,  -591853660, 660062767,   -360343989,  120108556,   -1068449070, 2143110386};
    static_assert(UE_ARRAY_COUNT(sowing) == (335 + 435 + 15) / 16);
    FRandomStream r(sowing[0]);
    auto range = [&](double a, double b) { return double(r.FRandRange(a, b)); };
    auto plant = [&](double x, double y, double h, int species) {
        int variant = species < 2 ? species * 2 + r.RandRange(0, 1) : 4 + (species - 2) * 4 + r.RandRange(0, 3);
        V base = groundAt(x, y) - Z * .12;
        FRotator angle(range(-1.63, 1.63), range(-180, 180), range(-1.61, 1.61));
        V scale(range(.76, 1.11), range(.84, 1.07), 1.);
        if (species == 4)
            angle.Yaw = 34. + noise(x, y, 67.) * 19. + range(-31., 31.);
        if (base.Z > 335. && landNormal(x, y, .49).Z < .638)
            return;
        if (base.Z > 307.)
            base = Escarpment::anchor(*this, casts, base);
        if (const auto *stones =
                talus.Find(FIntPoint(FMath::FloorToInt(x / PlotExtent), FMath::FloorToInt(y / PlotExtent))))
            for (const auto &stone : *stones)
                if (stone.inside(base))
                    return;
        // Strong onshore winds keep the spine of the cape open. Thin
        // after drawing the transform, preserving forests elsewhere.
        if (Wildflower::shoulder(x, y) > .441 + .28 * noise(x, y, 58.) && base.Z > 86)
            return;
        if (V::DistSquared2D(base, door.porch.base) < 15. * 15.)
            return;
        // Keep each approach open enough to see its address. Use the
        // house orientation, so a bend in the route preserves the woodland.
        for (int index = 0; index < route.Num(); ++index)
        {
            V delta = base - route[index].pos;
            if (delta.SizeSquared2D() > 84. * 84.)
                continue;
            V incoming = homes.posts[index].facing.UnrotateVector(delta);
            if (incoming.X < 0 && fabs(incoming.Y) < 10. + h * .25 + incoming.X * .062)
                return;
        }
        locations[variant].Emplace(angle, base * 100., scale * h);
        if (species == 2 || species == 3)
        {
            crowns.FindOrAdd(OrchardCrown::cell(base)).Add({base, h, species == 3});
            if (surveyGrove && (V::DistSquared2D(route[0].pos, base) < 88. * 88. ||
                                V::DistSquared2D(route[1].pos, base) < 73. * 73.))
                UE_LOG(LogTemp, Display, TEXT("GroveSurvey %d %.2f %.2f %.2f %.2f"), variant, x, y, base.Z, h);
        }
        if (h < 11.)
            rootShadow(base, h * .121);
        obstacle(base, h * (species < 2 ? .215 : .386), base.Z + 1.04 * h, true);
        // Beyond the shadow cascades keep a soft shadow aligned with the
        // sunlight. These values are sampled by the ground vertices only.
        const int ix = FMath::RoundToInt((x + Limit) / Grid), iy = FMath::RoundToInt((y + Limit) / Grid);
        const double radius = h * (species < 2 ? .256 : .42);
        const double rayLength = 2.64 * h;
        const int size = FMath::CeilToInt((radius + 2.) / Grid);
        int farX = ix - size - FMath::CeilToInt(rayLength * .597 / Grid);
        int farY = iy + size + FMath::CeilToInt(rayLength * .803 / Grid);
        for (int j = iy - size; j <= farY; j++)
            for (int k = farX; k <= ix + size; k++)
            {
                if (k < 0 || j < 0 || k >= Width || j >= Width)
                    continue;
                double dx = k * Grid - Limit - x, dy = j * Grid - Limit - y;
                double along = dy * .803 - dx * .597, across = dx * .803 + dy * .597;
                if (fabs(across) > radius + 1 || along > rayLength || along < -radius - 1.)
                    continue;
                double ground = grid(k * Grid - Limit, j * Grid - Limit).Bed * .025 - 96.;
                double top = (ground - base.Z + .44523 * along) / h;
                double width = radius * (species < 2 ? 1. - .65 * sat(top) : 1.) + 1.;
                double cast =
                    smooth(width, width * .44, fabs(across)) * smooth(.07, .37, top) * smooth(1.19, .76, top);
                double rootShade = smooth(FMath::Square(radius + .52), 0, dx * dx + dy * dy);
                uint8 &shade = treeShade[j * Width + k];
                shade = FMath::Max(shade, uint8(255 * FMath::Max(cast * .88, rootShade)));
            }
        ++total;
    };
    // Jittered cells reserve an opening down the starter slope. Local moisture
    // selects alder and blossom stands, with larch and fir at the tree line.
    for (int a = -435; a < 335; ++a)
    {
        if ((a + 435) % 16 == 0)
            r.Initialize(sowing[(a + 435) / 16]);
        for (int b = -373; b <= 373; ++b)
        {
            double x = (a + r.FRand()) * 4.85, y = (b + r.FRand()) * 4.85;
            auto &sample = biome(x, y);
            double z = height(x, y);
            if (z > 556 || z < water(x, y) + .54 || sample.Path > 45 || sample.Stone > 174)
                continue;
            double stand = sample.Forest / 255.;
            double margin = FMath::Abs(y + 280. - (x + 680) * .278);
            if (x >= -780 && x <= -292 && margin < 22)
                continue;
            double bank = smooth(16, .2, z - water(x, y));
            if (r.FRand() > .68 * stand + .026 + .083 * bank)
                continue;
            V base = groundAt(x, y);
            bool clear = fabs(x - 138.) < 4.1 && y > 203. && y < 234.;
            for (auto &stop : route)
                clear |= V::DistSquared2D(stop.pos, base) < 520.;
            if (clear || landNormal(x, y).Z < .69 || (z < 19 && x > 770))
                continue;
            double warmth = noise(x, y, 84) + range(-.31, .31);
            double blossom = noise(x + 460, y + 240, 51) + range(-.29, .23);
            int species = warmth > .36 ? 1 : 0;
            if (z < 235 && (warmth > .09 || bank > .41 || r.FRand() < .19))
                species = blossom > .276 && z < 181 ? 3 : 2;
            double h = (species < 2 ? range(9.6, 20.7) : range(6.5, 13.5)) * (.82 + .35 * stand);
            h *= 1. - .57 * smooth(354, 545, z);
            if (x > 825)
                h *= .7;
            plant(x, y, h, species);
        }
    }
    r.Initialize(1608210715);
    // A small orchard marks Bellflower, a windbreak opens onto the lake beyond.
    for (int i = 0; i < 30; ++i)
    {
        double x = -366 + range(-32, 28), y = -191 + (i % 2 ? 1. : -1.) * range(18, 45);
        if (landNormal(x, y).Z > .79 && biome(x, y).Path < 34)
            plant(x, y, range(5.8, 10.3), i % 4 ? 3 : 2);
    }
    // Low, weather-beaten firs survive in the sheltered saddle around the
    // chalet. Keep the corridor to the mailbox and the wood piles open.
    FRotator saddle = homes.posts[5].facing;
    for (V a : {V(-9, 10, 5.4), V(-6, 11.25, 3.72), V(5.8, -11.4, 7.78), V(9.3, -13.54, 5.76), V(11, 7.85, 6.7),
                V(4.1, -10., 3.261)})
    {
        V p = route[5].pos + saddle.RotateVector(a);
        plant(p.X, p.Y, a.Z, 0);
    }
    for (UV center : {UV(-9., 20.), UV(-31., 22.), UV(7., 25.), UV(22., 11.), UV(31., -8.), UV(3., -23.),
                      UV(18., -37.), UV(-26., -16.), UV(-52., 33.)})
    {
        for (int j = 0; j < 23; ++j)
        {
            V local = V(center.X, center.Y, 0) + flat(j * 2.4) * sqrt(j) * range(1.66, 3.29);
            if ((local.X < 13.5 && fabs(local.Y) < 16.) || (local.X > 0 && local.X < 17 && fabs(local.Y) < 9))
                continue;
            V p = route[5].pos + saddle.RotateVector(local);
            if (landNormal(p.X, p.Y).Z < .713 || biome(p.X, p.Y).Path > 26)
                continue;
            plant(p.X, p.Y, range(2.45, 9.87) * (1. - .016 * j), 0);
        }
    }
    // Broken groups of pines follow bands of newly thawed turf. A
    // sheltered patch can sustain a short grove well above the last
    // upright firs. Preserve the flight line into the high post.
    r.Initialize(5741239);
    int timberline = total;
    for (int a = -142; a < 65; ++a)
        for (int b = -145; b <= 145; ++b)
        {
            if (abs(b) < 34)
                continue;
            double cx = (a + r.FRand()) * 10.5, cy = (b + r.FRand()) * 10.5;
            const C thaw = snowbed.sample(cx, cy);
            if (thaw.R < .27)
                continue;
            double z = height(cx, cy);
            double belt = smooth(366., 445., z) * smooth(621., 489., z);
            double patch = smooth(-.27, .44, noise(cx - 96., cy + 239., 139.) + .36 * noise(cx, cy, 29.));
            double chance = belt * patch * (.277 + .371 * thaw.G + .214 * thaw.B) * thaw.R;
            if (r.FRand() > chance)
                continue;
            int n = r.RandRange(3, 10);
            double size = range(3.28, 6.58) * (.56 + .44 * belt);
            double radius = range(5.2, 13.);
            double heading = range(-3.14, 3.14);
            for (int j = 0; j < n; j++)
            {
                double f = sqrt((j + .08) / n);
                V p = V(cx, cy, 0) + flat(j * 2.4 + heading + range(-.43, .43)) * radius * f;
                C skin = snowbed.sample(p.X, p.Y);
                if (skin.R < .228 || landNormal(p.X, p.Y, .87).Z < .74 || biome(p.X, p.Y).Path > 20)
                    continue;
                if (V::DistSquared2D(route[5].pos, p) < 52. * 52. ||
                    V::DistSquared2D(V(-186., -891., 0), p) < 19. * 19.)
                    continue;
                double h = size * range(.816, 1.18) * (1.17 - .412 * f);
                plant(p.X, p.Y, h, 4);
            }
        }
    UE_LOG(LogTemp, Display, TEXT("Thawing slopes support %d wind-bent stone pines"), total - timberline);
    if (surveyGrove)
        for (int i = 12; i < types; i++)
            for (auto &tree : locations[i])
            {
                V rootPoint = tree.GetTranslation() * .01;
                UE_LOG(LogTemp, Display, TEXT("StonePine %d %.3f %.3f %.3f %.3f %.2f"), i, rootPoint.X,
                       rootPoint.Y, rootPoint.Z, tree.GetScale3D().Z, tree.Rotator().Yaw);
            }
    for (int i = 0; i < types; i++)
    {
        TArray<Geo> lods;
        lods.SetNum(4);
        for (int lod = 0; lod < 4; lod++)
        {
            Sapling s(i < 4 ? i / 2 : 2 + (i - 4) / 4, i < 4 ? i % 2 : i % 4);
            if (i < 4)
                s.conifer(lods[lod], lod);
            else if (i >= 12)
                s.stonePine(lods[lod], i - 12, lod);
            else
                s.broadleaf(lods[lod], lod);
        }
        UStaticMesh *mesh = prototype(lods, {1, .24f, .106f, .049f}, TEXT("Canopy"));
        auto *forest = instances(mesh, true, 2660);
        // Keep geometry all the way to the far silhouettes. Individual
        // twigs move less than a pixel once several ridges away.
        forest->SetWorldPositionOffsetDisableDistance(22500);
        forest->AddInstances(locations[i], false, true, false);
        // Repeat trunks only where they can silhouette a reflecting
        // bank. At glancing angles distant crowns occupy less than a
        // pixel and are already in the colour of the forest floor.
        if (mirror)
        {
            TArray<FTransform> reflectedTrees;
            for (const FTransform &tree : locations[i])
            {
                V p = tree.GetTranslation() * .01;
                if (V::DistSquared(p, V(-119., -1141., 524.25)) < 397. * 397. ||
                    V::DistSquared(p, V(-327., 700., 312.5)) < 268. * 268. ||
                    V::DistSquared(p, V(163., 102., 38.25)) < 437. * 437. ||
                    (p.X > 627. && p.Z < 294. && fabs(p.Y) < 1400.))
                    reflectedTrees.Add(tree);
            }
            if (!reflectedTrees.IsEmpty())
            {
                auto *other = instances(mesh, false, 559);
                other->SetHiddenInSceneCapture(false);
                other->SetVisibleInSceneCaptureOnly(true);
                other->SetWorldPositionOffsetDisableDistance(6780);
                other->AddInstances(reflectedTrees, false, true, false);
            }
        }
    }
    UE_LOG(LogTemp, Display, TEXT("Instanced %d trees with four silhouette LODs"), total);
}

namespace
{
enum class Scrub : int
{
    Fern,
    Willow,
    Heather,
    Reed
};

void frond(Geo &g, V center, int lod)
{
    FRandomStream r(3682);
    for (int i = 0; i < (lod > 1 ? 4 : 11); i++)
    {
        double angle = i * 2.399;
        V d = flat(angle), side = Z ^ d;
        double reach = r.FRandRange(.31, .64), rise = r.FRandRange(.31, .68);
        V tip = center + d * reach + Z * rise;
        C light = tint(dye(0xb6ca56), r.FRandRange(.64, 1.14), .95);
        C shade = tint(dye(0x43602b), .76, 0);
        if (lod > 0)
        {
            leafFan(g, 11, center, tip + Z * .134, side * (lod == 1 ? .26 : .38), C(.36, .52, .29, 0),
                    C(.85, .96, .59, 1), Z);
            continue;
        }
        auto axis = [&](double t) {
            return center + d * (reach * t * t) + Z * (rise * t + .226 * sin(UE_PI * t));
        };
        for (int k = 0; k < 14; k++)
        {
            double t = k / 14.;
            V a = axis(t), b = axis(t + 1. / 14);
            C c = blend(shade, light, t);
            V u = side * .008;
            int m = g.add(a - u, c);
            g.add(a + u, c);
            g.add(b + u, c);
            g.add(b - u, c);
            g.quad(m, m + 1, m + 2, m + 3);
            if (!k)
                continue;
            for (int sign : {1, -1})
            {
                double f = (.63 + .43 * sin(t * UE_PI)) * r.FRandRange(.11, .194) * (1. - .66 * t);
                V end = b + (side * sign + d * .41 + Z * .22) * f;
                C color = tint(c, r.FRandRange(.76, 1.13), t);
                V norm = (Z + side * sign * .3).GetSafeNormal();
                int n = g.add(a, c, norm);
                g.add(b, c, norm);
                g.add(end + d * .012, color, norm);
                g.add(end - d * .012, color, norm);
                g.quad(n, n + 1, n + 2, n + 3);
            }
        }
    }
}

void copse(Geo &g, Scrub kind, int lod)
{
    if (kind == Scrub::Fern)
    {
        frond(g, V::ZeroVector, lod);
        return;
    }
    FRandomStream r(int(kind) * 5236);
    bool reed = kind == Scrub::Reed, heath = kind == Scrub::Heather;
    int n = reed ? 33 : heath ? 28 : 16;
    for (int k = 0; k < (lod == 0 ? n : lod == 1 ? n / 2 : 4); k++)
    {
        double angle = k * 2.399;
        V d = flat(angle), side = Z ^ d;
        V root = d * r.FRandRange(0, .28) - Z * .062;
        double s = r.FRandRange(.55, .96);
        double w = (reed ? .15 : .32) * r.FRandRange(.81, 1.24) * (1 + lod * .3);
        V tip = root + Z * s + d * (reed ? .21 : .36);
        V nrm = (d + Z * .86).GetSafeNormal();
        C low = heath ? C(.41, .36, .37, 0) : C(.36, .42, .23, 0);
        C high = heath ? C(.86, .44, .79, .94) : reed ? C(.9, .83, .51, 1) : C(.78, .95, .69, .91);
        leafFan(g,
                reed      ? 14
                : heath   ? 3
                : lod > 1 ? 4
                          : 2,
                root, tip, (side + d * r.FRandRange(-.46, .46) + Z * .16) * w, low, high, nrm);
        if (lod == 0 && reed && k % 4 == 2)
        {
            V peak = tip + Z * .36 + X * .08;
            g.tube(root, peak, .006, .004, tint(dye(0xb1a652), .88, .49), 4);
            g.tube(peak - Z * .16 - X * .01, peak, .021, .009, tint(dye(0xa1622c), .95, .76), 6);
        }
        if (lod == 0 && !reed)
        {
            g.tube(root, tip - Z * .16, .012, .005, tint(dye(0x745138), .81, .23), 5);
            if (k % 3 == 0 && !heath)
                for (int j = 0; j < 7; ++j)
                {
                    V a = tip + (flat(j * 2.4) * .025 + Z * (j - 3) * .006);
                    g.oval(a, V(.019), tint(dye(0xd64b27), 1, .89), 6);
                }
        }
    }
}
} // namespace

void FValley::understory()
{
    TArray<FTransform> clusters[4];
    FRandomStream r(923977);
    auto range = [&](double a, double b) { return double(r.FRandRange(a, b)); };
    for (int k = 0; k < 180000; k++)
    {
        double x = range(-1840, 1520), y = range(-1120, 1176);
        const Sample &patch = biome(x, y);
        double h = height(x, y), bank = h - water(x, y);
        if (bank < -.19 || patch.Stone > 129 || patch.Path > 56 || h > 598)
            continue;
        Scrub type;
        if (bank < 1.47 && h > 3.8)
        {
            type = Scrub::Reed;
        }
        else if (h > 318 || x > 801)
        {
            if (noise(x, y, 49) + range(-.29, .21) < .39)
                continue;
            type = Scrub::Heather;
        }
        else if (patch.Forest > 73 && range(.12, 1.7) < patch.Forest / 255.)
            type = r.FRand() < .57 ? Scrub::Fern : Scrub::Willow;
        else if (bank < 5.3 && r.FRand() < .22)
            type = Scrub::Willow;
        else
            continue;
        int group = static_cast<int>(type);
        int count = r.RandRange(2, type == Scrub::Reed ? 12 : 5);
        double factor = type == Scrub::Willow ? 1.38 : type == Scrub::Heather ? .67 : 1.;
        for (int i = 0; i < count; i++)
        {
            double px = x + range(-2, 2), py = y + range(-2, 2);
            V a = groundAt(px, py);
            if (a.Z < water(px, py) - (type == Scrub::Reed ? .27 : -.06) || landNormal(px, py).Z < .68)
                continue;
            bool clear = true;
            for (auto &stop : route)
                if (V::DistSquared2D(stop.pos, a) < 170)
                    clear = false;
            if (!clear)
                continue;
            double size = range(.64, 1.27) * factor;
            clusters[group].Emplace(FRotator(0, range(0, 360), 0), 100 * (a - Z * .034),
                                    V(size, size, size * range(.69, 1.17)));
        }
    }
    int total = 0;
    for (int k = 0; k < 4; k++)
    {
        TArray<Geo> levels;
        levels.SetNum(3);
        for (int j = 0; j < 3; j++)
            copse(levels[j], Scrub(k), j);
        auto *model = prototype(levels, {1, .067, .026}, TEXT("Canopy"));
        auto *patch = instances(model, k != 3, k == 1 ? 208 : 139);
        patch->SetWorldPositionOffsetDisableDistance(13600);
        patch->AddInstances(clusters[k], false, true, false);
        total += clusters[k].Num();
    }
    UE_LOG(LogTemp, Display, TEXT("Instanced %d fern, heather, willow and reed clumps"), total);
}
