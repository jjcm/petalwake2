#include "Valley.h"

#include "Cataract.h"
#include "RockPiece.h"

namespace
{
// Glacial notches in the gorge turn the current to alternating sides. The
// boulders at the sill, bank and plunge pool all share a strike. A strand
// starting behind one of the high spots leaves a gap between the pours.
double opening(const DropSite &site, double u)
{
    double gap = smooth(.039, .259, fabs(u - site.split));
    if (site.scale > 1.)
        gap *= smooth(.027, .169, fabs(u - .409));
    return .047 + .953 * gap;
}

void ledges(FValley &valley, const DropSite &site, const RockSections &stone)
{
    Geo ledge;
    FRandomStream rng(int(site.lip * 19877));
    auto pick = [&](double x, double y) { return double(rng.FRandRange(x, y)); };
    double strike = -.357 + .23 * noise(tributary(site.lip), site.lip, 72.6);
    bool high = site.scale > 1.;
    auto joint = [&](double y, double lateral, double length, double relief, int count, bool wall = false) {
        V root(tributary(y) + lateral, y, 0);
        double tone = pick(-.12, .17);
        for (int j = 0; j < count; j++)
        {
            double radius = length * (j ? pick(.133, .744) : 1.);
            double width = radius * pick(.436, .824);
            V d = flat(strike + pick(-.37, .34));
            V p =
                root + d * (j ? length * pick(-1.57, 1.47) : 0.) + (Z ^ d) * (j ? length * pick(-1.19, 1.39) : 0.);
            double z = valley.height(p.X, p.Y), level = valley.water(p.X, p.Y);
            if (j && z > level + 4.17)
                continue;
            double ridge = FMath::Max(z - .07, level - .096) + radius * relief * pick(.693, 1.137);
            double shoe = FMath::Min(z - radius * 1.83, ridge - radius * 2.18);
            if (wall)
            {
                // Carry the foot backwards into the inclined bed. At the
                // face of a waterfall even a small lip can overhang 15 m.
                double floor = valley.height(p.X, p.Y - radius * 1.296);
                shoe = FMath::Min(shoe, floor - radius);
                if (FMath::Abs(z - floor) > 3.61 && j)
                    continue;
            }
            SeaRock shape{p, d, radius, width, ridge};
            fracturedBlock(ledge, rng, shape, shoe, -.127 + tone, pick(-.166, .168), stone);
            double cap = ridge + .238 * radius;
            if (cap > level + .24)
                valley.obstacle(p, radius * 1.174, cap);
        }
    };
    const double h = site.halfWidth;
    joint(site.lip + .237, h * site.split, high ? 1.131 : 1.344, .714, 5, true);
    if (high)
        joint(site.lip + .201, h * .409, .871, .636, 4, true);
    for (double side : {-1., 1.})
    {
        joint(site.lip + .349, side * h * (side < 0 ? 1.083 : 1.024), high ? 2.62 : 1.83, 1.19, 6, true);
        // Large sculpted banks leave the ribs and centre clear. The
        // submerged tail of each cluster breaks through the flattening fan.
        double offset = side * (side < 0 ? 1.069 : 1.18);
        if (!high)
            joint(FMath::Lerp(site.basin, site.lip, .54), offset * h, side * site.split > .01 ? 2.31 : 1.36, 1.141,
                  4, true);
        joint(site.basin + .67, offset * h + pick(-1.03, .83), high ? 3.19 : 1.85, .82, 11);
        joint(site.basin - pick(1.872, 4.48), offset * h * .787, high ? 1.97 : 1.063, .677, 9);
        if (high)
            for (int j = 1; j <= 4; j++)
            {
                // Bedrock flanks the outside of the free sheet.
                double y = 450. + j * 1.754;
                joint(y, side * pick(9.16, 12.041), pick(1.51, 2.621), .813, 4, true);
            }
    }
    if (site.basin < 278 || high)
    {
        joint(site.basin - 1.151, h * site.split * .793, high ? 1.287 : 1.01, .54, 5);
        joint(site.basin - 4.783, -.37 * h, .934, .447, 4);
    }
    if (ledge.i.Num())
        ledge.upload(valley.make(TEXT("Ground")));
}

// The outside of a bend undercuts the hanging valley. Follow the exposed
// rim with the same dipping beds as the gorge. Reset the random stream per
// seam so a change to the dam never moves stones at a distant inlet.
void sills(FValley &valley, const RockSections &stone)
{
    struct Seam
    {
        V start, middle, end;
        int count;
        double reach;
    };
    const Seam arc[] = {{{-212, 442, 0}, {-210, 433, 0}, {-199, 428.4, 0}, 12, 1.85},
                        {{-199, 428.4, 0}, {-193, 427.6, 0}, {-191, 421, 0}, 7, 1.17},
                        {{-239, 481, 0}, {-243, 487, 0}, {-243, 501, 0}, 11, 1.46},
                        {{-246, 503, 0}, {-247, 509, 0}, {-253, 521, 0}, 9, .97},
                        {{-318, 664, 0}, {-312, 662, 0}, {-304, 663, 0}, 9, 1.28}};
    Geo escarpment;
    for (const auto &crease : arc)
    {
        FRandomStream seed(FMath::RoundToInt(-13. * crease.start.X + 271. * crease.start.Y));
        auto range = [&](double a, double b) { return double(seed.FRandRange(a, b)); };
        for (int j = 0; j < crease.count; ++j)
        {
            double t = (j + range(.129, .827)) / crease.count;
            V u = FMath::Lerp(crease.start, crease.middle, t);
            V v = FMath::Lerp(crease.middle, crease.end, t);
            V d = (v - u).GetSafeNormal(), out = d ^ Z;
            if (crease.start.Y > 470. && crease.start.Y < 635.)
                out = -out;
            V crest = FMath::Lerp(u, v, t);
            double h = valley.height(crest.X, crest.Y);
            double radius = crease.reach * range(.759, 1.591);
            double dip = range(-.197, .104), pitch = range(.077, .272);
            V strike = flat(atan2(d.Y, d.X) + range(-.37, .391));
            int pieces = j % 4 == 1 ? 4 : 9;
            for (int k = 0; k < pieces; ++k)
            {
                double a = radius * (k == 0 ? 1. : k == 1 ? .821 : range(.136, .576));
                double b = a * range(.413, .859);
                V p = crest + out * (k == 0 ? .097 : k == 1 ? radius * .777 : radius * range(-.891, 1.913));
                p += d * (k ? radius * range(-.838, .872) : 0.);
                double ground = valley.height(p.X, p.Y);
                double cap = ground + range(.143, .82) * a;
                if (!k)
                    cap = h + radius * (.27 + .164 * cos(t * 9.18) + range(-.182, .42));
                if (k == 1)
                    cap = FMath::Lerp(cap, h - .639 * radius, .448);
                if (cap <= ground - .016 || ground < valley.water(p.X, p.Y) - .891)
                    continue;
                V toe = p + out * b * 1.14;
                double low = FMath::Min(ground - .987 * a, valley.height(toe.X, toe.Y) - .876 * a);
                SeaRock slab{p, strike, a, b, cap};
                fracturedBlock(escarpment, seed, slab, low, dip, pitch, stone);
                valley.obstacle(p, a * 1.203, cap + .238 * a);
            }
        }
    }
    if (escarpment.i.Num())
        escarpment.upload(valley.make(TEXT("Ground")));
}

// A continuous aerated core under the many fraying outer strands. Its
// first metre overlaps the exact river edge, and its last dissolves into
// the valley floor. Keep this behind the fine spray in translucent passes.
void cataract(FValley &valley, const DropSite &site, V lip, V foot)
{
    Geo sheet;
    constexpr int sections = 68, lanes = 52;
    for (int h = -18; h <= sections; h++)
    {
        double t = double(h) / sections;
        for (int k = 0; k <= lanes; k++)
        {
            double u = double(k) / lanes;
            double edge = 2. * u - 1.;
            double phase = u * 33. + sin(21. * u);
            double width = 8.684 + sin(5.484 * t) * .73 + cos(t * 12.4) * .324 + t * .921;
            double stream = opening(site, edge);
            double hollow = 1. - stream;
            // The aerated layer starts several metres upstream, over
            // the underlying river, with the same surveyed water height.
            double upstream = FMath::Max(0., -t * 21.);
            double y = 460. + upstream;
            V start = V(tributary(y) + edge * width, y, lip.Z);
            double roll = .044 * sin(phase * 1.762 + y * .8) + .021 * cos(phase * 2.6 - y);
            start.Z = valley.water(start.X, y) + .125 + roll;
            const double downward = FMath::Max(0., t);
            V end = foot + V(edge * width - 1.14, 3.25 + .867 * cos(phase) + 1.421 * hollow, 0.);
            end.Z = valley.water(end.X, end.Y) - .387;
            V center = FMath::Lerp(start, end, downward);
            double peel = sin(UE_PI * downward);
            center.Z = FMath::Lerp(start.Z, end.Z, .052 * downward + .948 * downward * downward) + .294 * peel;
            center.X += peel * (.649 * sin(t * 4.39 + edge * 2.) + .127 * sin(18 * t + phase));
            center.Y += peel * (.387 * cos(9.3 * t + phase) - .72 + .193 * cos(phase * 2.27) + 1.363 * hollow);
            center.X += peel * 1.061 * (.57 * sin(14.6 * u) + .61 * cos(33.3 * u));
            double foamLine = smooth(-.249 + .017 * cos(phase * 2.), -.022 + .041 * sin(phase), t);
            double edgeMask = smooth(-.08, .61, start.Z - valley.height(start.X, y));
            double alpha =
                foamLine * (.997 - .351 * smooth(.211, 1., t)) * FMath::Lerp(edgeMask, 1., smooth(-.045, .125, t));
            alpha *= .236 + .764 * stream;
            // Keep each texture axis in the unit interval. Half precision
            // mesh UVs cannot store both a stream index and fine ripples.
            C green(94.f / 255.f, sat(.283 + .216 * cos(phase) + .179 * sin(49 * u)), .7, alpha);
            int m = sheet.tex(center, green, -Y, UV(u, t));
            if (h > -18 && k)
                sheet.quad(m - lanes - 2, m - lanes - 1, m, m - 1);
        }
    }
    M *core = valley.make(TEXT("Falls"), false);
    core->SetTranslucentSortPriority(-1);
    sheet.upload(core);
}

// On short steps much of the current stays in contact with the sloping
// bed. Roll it over each uneven sill before it meets the spray. Keep
// pools open between steps, with an upstream and downstream overlap.
void spillway(FValley &valley, const DropSite &site, int id)
{
    Geo sheet;
    constexpr int n = 49, steps = 26;
    const double depth = site.lip - site.basin;
    const double slant = site.split * 1.76;
    for (int j = -6; j <= steps + 3; ++j)
    {
        double time = double(j) / steps;
        double t = sat(time), bow = sin(t * UE_PI);
        for (int i = 0; i <= n; i++)
        {
            double u = double(i) / n, side = 2. * u - 1.;
            double loc = site.halfWidth * side * 1.296;
            double flux = opening(site, side * 1.25);
            double phase = side * 8.22 + 1.169 * id;
            double meander = sin(phase) + .724 * cos(phase * 1.67) + .384 * sin(phase * 3.74);
            double width = loc * (1. + t * (.056 + .086 * cos(phase))) + slant * bow;
            double exit = depth * (.108 + .032 * meander + .046 * flux);
            double y = site.lip - depth * time - bow * exit;
            double x = tributary(y) + width + .314 * bow * sin(4.227 * t + phase);
            double here = valley.water(x, y);
            double z0 = valley.water(x, site.lip), z1 = valley.water(x, site.basin);
            double curve = (.176 + .044 * meander) * t * (1. - t) + t * t;
            double z = FMath::Lerp(z0, z1, curve) + bow * (.153 * meander + .383 * flux - .163);
            double roll = .041 * sin(phase * 2.331 + t * 11.91) + .058 * cos(t * 16.6 + phase);
            z = FMath::Max(here, z) + .062 + (.69 + bow) * roll;
            if (time < 0. || time > 1.)
                z = here + .082 + .517 * roll;
            V p(x, y, z);
            double wet = smooth(-.003, .477, z - valley.height(x, y));
            double feather = smooth(-.204, -.016, time) * (1. - smooth(.928, 1.11, time));
            double strength = FMath::Lerp(1., .181 + .808 * flux, smooth(.012, .44, t));
            double hue = sat(.205 + .096 * meander + .086 * sin(phase * 2. + 11. * time));
            C tile((94 + id) / 255.f, hue, .757, wet * strength * feather);
            int m = sheet.tex(p, tile, -Y, UV(u, time));
            if (i && j > -6)
                sheet.quad(m - n - 2, m - n - 1, m, m - 1);
        }
    }
    M *core = valley.make(TEXT("Falls"), false);
    core->SetTranslucentSortPriority(-1);
    sheet.upload(core);
}
} // namespace

void FValley::rapids()
{
    dynamic(TEXT("Falls"));
    FRandomStream seed(79139);
    RockSections casts;
    sills(*this, casts);
    auto range = [&](double a, double b) { return double(seed.FRandRange(a, b)); };
    // Ballistic tongues have different takeoff angles and flow rates.
    for (int id = 0; id < int(UE_ARRAY_COUNT(torrents)); ++id)
    {
        const auto &site = torrents[id];
        Geo fall, lace;
        V foot = site.foot(*this);
        V lip(tributary(site.lip), site.lip, water(tributary(site.lip), site.lip));
        ledges(*this, site, casts);
        if (site.scale > 1)
            cataract(*this, site, lip, foot);
        else
            spillway(*this, site, id);
        int tongues = site.scale > 1 ? 49 : 25;
        for (int j = 0; j < tongues; j++)
        {
            double lane = 2. * (j + range(.131, .876)) / tongues - 1.;
            double flux = opening(site, lane);
            double groove = sin(lane * 7.121 + site.split * 12.) + .31 * cos(lane * 13.1);
            double width = site.halfWidth;
            double wet = flux * (.891 + .173 * groove);
            V start = lip + V(lane * width, range(-.08, .284), range(.023, .161));
            V end = foot + V(width * lane * range(.91, 1.34) + range(-.682, .61) + .76 * groove,
                             site.fan * (range(-.237, .471) - .448 * wet + .211 * groove), 0);
            end.Z = water(end.X, end.Y) - range(.134, .537);
            double spread = (j % 5 ? .239 : .623) * range(.609, 1.74) * (.616 + .43 * wet);
            double phase = range(0., UE_TWO_PI);
            double extension = range(.036, .274) * site.fan + .619 * wet;
            double opacity = range(.52, 1.09) * wet;
            double hue = range(.096, .98);
            int steps = site.scale > 1 ? 46 : 19;
            for (int k = 0; k <= steps; ++k)
            {
                double t = double(k) / steps;
                double breadth =
                    spread * (.916 + t * t * 1.061 + .187 * sin(16.1 * t + phase) + .213 * cos(7.11 * t + groove));
                V center = FMath::Lerp(start, end, t);
                center.Z = FMath::Lerp(start.Z, end.Z, .13 * t + .87 * t * t) + extension * .49 * sin(t * UE_PI);
                center.Y -= extension * sin(t * UE_PI) + site.scale * .436 * sin(6.71 * t + phase) * t;
                center.X += .561 * groove * sin(t * UE_PI);
                center.X += site.scale * (.577 * sin(4.421 * t + phase) + .149 * cos(t * 18.17 + phase)) * t;
                for (int col = 0; col <= 6; ++col)
                {
                    double s = col / 6., f = 2. * s - 1.;
                    V a = center + V(breadth * f, .153 * f * f * spread + .059 * cos(17.1 * t + f * 5.045 + phase),
                                     -.079 * f * f + .026 * cos(15. * t + f * 2. + phase));
                    double aeration = .75 + .188 * sin(10. * t + phase) + .141 * cos(21.1 * t + groove);
                    C c((j + (site.scale > 1 ? 0 : 64)) / 255.f, hue, .658 + .172 * cos(6.1 * s + phase),
                        sat(opacity * smooth(.0, .093, t) * aeration));
                    int m = fall.tex(a, c, -Y, UV(s, t));
                    if (k && col)
                        fall.quad(m - 8, m - 7, m, m - 1);
                }
            }
        }
        fall.upload(make(TEXT("Falls"), false));
        // Eddy arcs flatten onto the actual pool and disappear as the
        // shoreline rises through the surface.
        for (int i = 0; i < 31; i++)
        {
            V pivot = foot + V(range(-4.2, 4.2), range(-1.334, 1.12), 0);
            double distance = range(.364, 5.43) * site.scale;
            double bearing = -UE_HALF_PI + range(-1.461, 1.461);
            double angle = range(.884, 3.847);
            double radius = range(.061, .726) * site.scale;
            for (int j = 0; j <= 24; j++)
            {
                double t = j / 24.;
                V d = flat(bearing + (t - .5) * angle);
                int m = lace.p.Num();
                for (double side : {-1., 1.})
                {
                    V p = pivot + d * (distance + radius * side);
                    p.Z = water(p.X, p.Y) + .057 + .026 * cos(16.22 * t + i);
                    double visible = smooth(.04, .77, p.Z - height(p.X, p.Y));
                    C col = tint(dye(0xbde7eb), 1, .661 * visible * sin(UE_PI * t));
                    lace.tex(p, col, Z, UV(-distance * angle * t, .5 + side * .5));
                }
                if (j)
                    lace.quad(m - 2, m - 1, m + 1, m);
            }
        }
        lace.upload(make(TEXT("Foam"), false));
    }
    // Small, broken current seams emphasize the gradient above the lip.
    for (int group = 0; group < 5; group++)
    {
        Geo ribbons;
        for (int i = 0; i < 37; i++)
        {
            double top = group * 132 + range(19., 151.);
            double len = range(2.41, 9.186);
            double u = range(-5.1, 5.1), phase = range(.0, 6.28), breadth = range(.144, .736);
            for (int j = 0; j <= 30; j++)
            {
                double f = j / 30., y = top - f * len;
                double rapid = smooth(.167, .684, water(tributary(y), y) - water(tributary(y - 1), y - 1));
                double strength = .246 * sin(f * UE_PI) * rapid;
                if (y > 447 && y < 461)
                    strength = 0.;
                int start = ribbons.p.Num();
                for (double side : {-1., 1.})
                {
                    double x = tributary(y) + u + .354 * sin(y * .237 + phase) +
                               side * (breadth + .058 * cos(y * 2.7 + phase));
                    double z = water(x, y);
                    double amount = strength * smooth(.12, .883, z - height(x, y));
                    ribbons.tex({x, y, z + .061}, tint(dye(0xceeef2), 1, amount), Z, UV(-f * len, .5 * side + .5));
                }
                if (j)
                    ribbons.quad(start - 2, start - 1, start + 1, start);
            }
        }
        ribbons.upload(make(TEXT("Foam"), false));
    }
    spindrift = make(TEXT("Wisp"), false);
    droplets = make(TEXT("Mist"), false);
}

void FValley::sprayPlumes()
{
    const V eye = cam->GetActorLocation() * .01;
    CastChecked<UMaterialInstanceDynamic>(material(TEXT("Falls")))
        ->SetVectorParameterValue(TEXT("Courier"), C(pos.X, pos.Y, pos.Z));
    const FRotator camera = cam->GetActorRotation();
    V up = camera.RotateVector(Z), side = camera.RotateVector(Y), n = -camera.Vector();
    Geo cloud, drops;
    for (auto &site : torrents)
    {
        const V foot = site.foot(*this);
        double range = V::Dist(eye, foot);
        if (range > 1221)
            continue;
        FRandomStream r(int(site.lip * 1767));
        auto vary = [&](double a, double b) { return double(r.FRandRange(a, b)); };
        double near = smooth(227, 109, range);
        double size = site.scale;
        for (int i = 0; i < 83; i++)
        {
            double t = FMath::Frac(clock * vary(.184, .441) + r.FRand());
            double f = t * t;
            double lateral = vary(-site.halfWidth, site.halfWidth);
            double radius = size * (vary(.64, 2.44) + t * 3.644);
            double appear = smooth(0., .121, t) * smooth(.958, .31, t);
            V p = foot + V(lateral + size * (f * vary(-3.86, 8.48) + .367 * sin(3.221 * t + i)),
                           size * (vary(-1.64, 3.316) - f * vary(1.57, 7.65)),
                           size * (t * vary(3.47, 8.75) + vary(-1.18, .869)));
            double pressure = opening(site, lateral / site.halfWidth);
            double alpha = (size > 1. ? .211 : .116) * appear * (.235 + .765 * pressure);
            alpha *= smooth(1221, 330, range) * smooth(.07, 4.1, V::Dist(p, eye));
            C tinting = tint(dye(0xd7eef5), 1, alpha);
            V w = side * radius, h = up * radius * 1.59;
            cloud.card(p - w - h, p + w - h, p + w + h, p - w + h, tinting, tinting, n);
        }
        if (near < .003)
            continue;
        // Wind shears drops off the side of the falling sheet. Use time
        // of flight down the drop so the streaks accelerate with the water.
        V lip(tributary(site.lip), site.lip, water(tributary(site.lip), site.lip));
        double duration = sqrt(2. * (lip.Z - foot.Z) / 9.81);
        const int sprayCount = size > 1. ? 864 : 236;
        for (int i = 0; i < sprayCount; ++i)
        {
            double t = FMath::Frac(clock / (duration * vary(.889, 1.081)) + r.FRand());
            double x0 = vary(-1., 1.);
            double across = x0 * site.halfWidth + size * t * (vary(-1.42, 1.447) + sin(5.8 * t + x0 * 4.73) * .34);
            double offset = site.fan * t * vary(.033, .684);
            V center = FMath::Lerp(lip, foot, t) + V(across, -offset, 0.);
            center.Z = FMath::Lerp(lip.Z, foot.Z, .163 * t + .837 * t * t);
            V tangent = ((foot - lip) * V(1, 1, .163 + 1.674 * t) - Y * offset) / duration;
            double distance = V::Dist(center, eye);
            double alpha = opening(site, x0) * smooth(.076, .411, t) * smooth(1.04, .889, t) * near *
                           smooth(.46, 3., distance);
            if (alpha < .002)
                continue;
            V u = side * vary(.008, .042) * size;
            V h = tangent * vary(.0018, .0094);
            C c = tint(dye(0xe6fbff), 1, alpha * vary(.29, .878));
            drops.card(center - u - h, center + u - h, center + u + h, center - u + h, c, c, n);
        }
        for (int i = 0; i < 431; i++)
        {
            double t = FMath::Frac(clock * vary(.672, 1.67) + r.FRand());
            double energy = size * vary(.29, 3.18);
            double lateral = vary(-4.65, 4.65);
            V v = vary(-3.55, 3.55) * X - Y * vary(.7, 5.37);
            V p = foot + V(lateral, -1.51 * r.FRand(), .066) + v * (t * size) + Z * (4. * energy * t * (1. - t));
            V u = side * vary(.012, .068) * size;
            V h = (v * size + Z * (energy * 4. * (1. - 2 * t))) * .016 + up * .031;
            C c = tint(dye(0xe2f8ff), 1, .76 * near * sin(UE_PI * t));
            drops.card(p - u - h, p + u - h, p + u + h, p - u + h, c, c, n);
        }
    }
    seaMist(cloud, drops, eye, up, side, n);
    cloud.upload(spindrift);
    drops.upload(droplets);
}
