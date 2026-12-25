#include "Loam.h"
#include "Woodland.h"
#include "Workshop.h"
#include "Wildflower.h"
#include "Strata.h"
#include "Misc/FileHelper.h"

namespace Workshop
{
using namespace Spring;
namespace
{
int cell(double x)
{
    return 2 * FMath::FloorToInt(x * .5);
}
FIntPoint plot(V p)
{
    return {FMath::FloorToInt(p.X / FValley::PlotExtent), FMath::FloorToInt(p.Y / FValley::PlotExtent)};
}

// Stamps are evaluated at the same world lattice point on both sides
// of every cell boundary. Never place a second plane over the meadow.
template <class Painter> void paint(Loam &yard, V center, double radius, Painter draw)
{
    for (int x = cell(center.X - radius); x <= cell(center.X + radius); x += 2)
        for (int y = cell(center.Y - radius); y <= cell(center.Y + radius); y += 2)
        {
            Loam::Cell *patch = nullptr;
            for (int i = 0; i <= Loam::Detail; ++i)
                for (int j = 0; j <= Loam::Detail; ++j)
                {
                    V p(x + Loam::Interval * i, y + Loam::Interval * j, 0.);
                    if (V::DistSquared2D(p, center) > radius * radius)
                        continue;
                    Loam::Mark mark;
                    draw(p, mark);
                    if (mark.bare + mark.dark + mark.packed + mark.lip + fabs(mark.z) < .0002)
                        continue;
                    if (!patch)
                        patch = &yard.cells.FindOrAdd(FIntPoint(x, y));
                    patch->at(i, j).press(mark.z, mark.bare, mark.packed, mark.dark, mark.lip);
                }
        }
}

// Backtrack the axle from the parked position. A single radius turn
// connects the shady grass strip to the worn stones by the letter box.
// The inside wheel describes the shorter curve. The two carts use
// opposite turns and different spaces to clear the fence gates.
struct Tracks
{
    V centre, axis, normal;
    double gauge, straight, radius, arc, end;
    Tracks(Site &site, V left, V right)
    {
        centre = (left + right) * .5;
        gauge = V::Dist2D(left, right) * .5;
        bool bakery = site.address == 4;
        normal = (left - right).GetSafeNormal2D();
        axis = normal ^ Z;
        if (!bakery)
            normal = -normal;
        straight = bakery ? 1.257 : 1.931;
        radius = bakery ? 2.397 : 3.153;
        arc = bakery ? 1.37 : 1.234;
        end = straight + radius * arc + (bakery ? 2.261 : 4.381);
    }
    V at(double s, double v) const
    {
        double turn = FMath::Clamp((s - straight) / radius, 0., arc);
        double last = s - straight - turn * radius;
        double x = -straight - (radius - v) * sin(turn) - last * cos(turn);
        double y = radius - (radius - v) * cos(turn) + last * sin(turn);
        return centre + axis * x + normal * y;
    }
    void local(V p, double &s, double &v) const
    {
        double x = ((centre - p) | axis) - straight;
        double y = radius - ((p - centre) | normal);
        if (x < .0)
        {
            s = x + straight;
            v = radius - y;
            return;
        }
        double turn = FMath::Min(atan2(x, y), arc);
        s = straight + turn * radius + x * cos(turn) - y * sin(turn);
        v = radius - x * sin(turn) - y * cos(turn);
    }

    void imprint(V spot, Loam::Mark &mark) const
    {
        double s, v;
        local(spot, s, v);
        if (s < -2.12 || s > end + 1.21 || fabs(v) > 2.35)
            return;
        // A small steer correction past the parking spot has mostly
        // grown back. One side breaks off earlier under a stand of yarrow.
        double side = v < 0. ? -1. : 1.;
        double bank = noise(s, v, .427), crumb = noise(s + .724, v, .097), coarse = noise(s, v, .913);
        double bend = (.067 * noise(s, 7., 1.13) + .028 * bank) * smooth(.15, 1.26, fabs(s));
        double lateral = fabs(v - bend) - gauge;
        double ripple = .016 * crumb + .013 * bank;
        double distance = fabs(lateral + ripple);
        double fade =
            smooth(-1.47 - .31 * side + .366 * bank, -.218, s) * smooth(end + .713 + .67 * bank, end - 1.12, s);
        double hollow = smooth(.437, .082, fabs(s) + .072 * bank);
        // Broken sod has knitted over a few lengths of the older marks.
        // The bend stays more visible on the scuffed outside wheel.
        auto thatch = [&](double centreS, double r) {
            return smooth(r, .0, fabs(s - centreS + .121 * bank + .074 * crumb));
        };
        double returnOfGrass = side > 0. ? .794 * thatch(1.451, .412) + .879 * thatch(3.519, .529) +
                                               .638 * thatch(4.189, .307) + .731 * thatch(5.26, .71)
                                         : .91 * thatch(1.196, .391) + .711 * thatch(2.636, .535) +
                                               .878 * thatch(4.757, .661) + .685 * thatch(6.17, .462);
        double use = fade * sat(1.014 - .283 * smooth(1.8, end, s) + .398 * bank + .387 * coarse - returnOfGrass);
        double width = .118 + .055 * bank + .023 * crumb + .034 * hollow;
        double tyre = smooth(width, .017, distance) * use;
        double crest = smooth(.113, .013, fabs(distance - width - .032 + .027 * bank)) *
                       (.762 + .311 * crumb + .192 * side) * use;
        double beaten = smooth(.357 + .163 * bank + .122 * crumb + .092 * coarse, .059, distance) * fade;
        double inner = smooth(.265, .069, distance + crumb * .054) * use;
        // Compacted soil, slightly darker centre and small displaced lips.
        double depth = (.027 + .023 * hollow + .006 * bank + .004 * crumb) * tyre;
        double loose = (.011 + .007 * crumb + .003 * bank) * crest;
        double rough = (.008 * crumb + .012 * bank) * beaten;
        double dirt = sat(beaten * (.535 + .349 * bank + .523 * crumb) * (1. - .671 * returnOfGrass) +
                          .413 * inner + .474 * tyre);
        mark.press(-depth + loose + rough, dirt, tyre, .196 * tyre + .265 * inner * hollow, crest);

        // The load is changed from this side. Broken turf fans out between
        // the shafts and the axle where feet have shuffled and turned.
        auto oval = [&](double x, double y, double length, double breadth) {
            return smooth(1. + .271 * bank + .163 * crumb, .167,
                          FMath::Square((s - x) / length) + FMath::Square((v - y) / breadth));
        };
        double step = .94 * oval(.777, 1.12, .756, .489) + .85 * oval(.162, 1.304, .841, .392) +
                      .657 * oval(-.419, 1.08, .443, .308) + .534 * oval(1.742, .724, .771, .485) +
                      .41 * oval(2.33, .199, .672, .471);
        double shadow = oval(-.136, 0., 1.697, 1.259);
        double belly = oval(-.13, .079, 1.243, .892);
        double scuff = sat(step + .515 * belly + .19 * shadow);
        mark.press(scuff * (.031 * crumb - .013 + .018 * coarse), scuff * sat(1.074 + .577 * bank + .652 * crumb),
                   .192 * step, .172 * shadow + .146 * belly + .073 * scuff);
    }
};

struct Garden
{
    Loam &soil;
    Site &place;
    FRandomStream random;
    Garden(Loam &ground, Site &site, V at)
        : soil(ground), place(site),
          random(273 + site.address * 773 + FMath::RoundToInt(at.X * 32.) + FMath::RoundToInt(at.Y * 397.))
    {
    }
    double range(double a = 0., double b = 1.) { return random.FRandRange(a, b); }
    void sow(V p, int kind, double span, double height, double lean = 0.)
    {
        soil.roots.Add({p, span, height, range(-180., 180.), lean, kind});
    }
    void tussock(V p, double size, int n, double daisies)
    {
        int species = range() < .46 ? 0 : 1;
        for (int i = 0; i < n; ++i)
        {
            V root = p + flat(i * 2.39996 + range(-.8, .8)) * (sqrt(range()) * .174 * size);
            double scale = size * range(.72, 1.18);
            if (i && range() < daisies)
            {
                int flower = range() < .533  ? Wildflower::Buttercup
                             : range() < .75 ? Wildflower::Daisy
                                             : Wildflower::Harebell;
                sow(root, 4 + flower, scale * range(.38, .54), scale * range(.31, .67), range(-16., 21.));
            }
            else
                sow(root, range() < .171 ? 2 : species, scale * range(.186, .418), scale * range(.34, .736),
                    range(-19., 24.));
        }
    }

    // Low, asymmetric chips half embedded in the path. Keep them part
    // of the site's mesh so there is no draw call per pebble.
    void gravel(V worldPos, double r)
    {
        V p = place.orientation.UnrotateVector(worldPos - place.base);
        p = place.ground(p) + Z * (soil.height(worldPos) - r * .133);
        V a = flat(range(0., UE_TWO_PI)), b = Z ^ a;
        double h = range(.354, .827) * r;
        double ratio = range(.49, .93);
        C color = range() < .377 ? detail(0x796449) : range() < .54 ? stone(0xb69d7b) : stone(0x826c56);
        int last = place.g.add(p + Z * h + a * (.193 * r), color, Z);
        for (int i = 0; i < 6; ++i)
        {
            double t = i * UE_PI / 3. + range(-.187, .187);
            V d = a * cos(t) + ratio * b * sin(t);
            place.g.add(p + d * (range(.837, 1.16) * r) + Z * (range(.03, .43) * h), color,
                        (d + Z * .48).GetSafeNormal());
            place.g.add(p + d * (.729 * r) - Z * h, tint(color, .44, color.A), (d - Z * .46).GetSafeNormal());
        }
        for (int i = 0; i < 6; ++i)
        {
            int m = last + 1 + 2 * i, n = last + 1 + 2 * ((i + 1) % 6);
            place.g.tri(last, m, n);
            place.g.quad(m, m + 1, n + 1, n);
        }
    }
};
} // namespace

// Local soil around the surveyed pieces is part of the playable ground.
// A dry bank of old bark forms a low lip. A damp hollow stays close
// against the stone, with clumps of fine plants in its sheltered lee.
void weather(Site &site, V foot, V axis, double along, double across, bool bark)
{
    auto &yard = site.world.homes.paving.soil;
    V side = Z ^ axis;
    Garden patch(yard, site, foot);
    const double size = FMath::Max(along, across);
    const double radius = size + .71;
    bool soil = true;
    for (double dx : {-radius, radius})
        for (double dy : {-radius, radius})
            soil &= Terrain::tileStep(FMath::FloorToInt((foot.X + dx) / Terrain::Chunk),
                                      FMath::FloorToInt((foot.Y + dy) / Terrain::Chunk)) == 2;
    if (soil)
        paint(yard, foot, radius, [&](V p, Loam::Mark &m) {
            V v = p - foot;
            double x = v | axis, y = v | side;
            const double grain = noise(p.X, p.Y, .143);
            const double clump = noise(p.X, p.Y, .443);
            double radial = sqrt(FMath::Square(x / along) + FMath::Square(y / across));
            double r = (radial - 1.) * FMath::Min(along, across);
            // A few cracked, uneven ridges survive beyond the shaded edge.
            double rough = grain * .045 + clump * .114;
            double inside = smooth(.097, -.126, r + rough * .67);
            double scar = smooth(.461, -.038, r + rough * 1.18);
            double rim = smooth(.17, .034, fabs(r - .073 + rough));
            double dirt = scar * (.436 + grain * .24 + clump * .29) + .26 * inside;
            double level = -.023 * inside + .009 * rim + .01 * scar * grain;
            double shade = inside * .419 + scar * .229 + rim * (bark ? .096 : .051);
            m.press(level, dirt, .0, shade, .442 * rim);
        });
    const double turns = (along + across) * UE_PI;
    int bunches = FMath::Clamp(FMath::RoundToInt(turns * 4.), 6, 36);
    for (int i = 0; i < bunches; ++i)
    {
        double theta = 2.3999632 * i + patch.range(-.24, .24);
        double c = cos(theta), s = sin(theta);
        V outer = axis * c + side * s;
        V p = foot + (along * c) * axis + (across * s) * side;
        V grass = p + outer * patch.range(.036, .321);
        if (site.world.homes.paving.lift(grass) > .002)
            continue;
        double lush = smooth(-.49, .61, noise(grass.X, grass.Y, .611) + .374 * c - .27 * s);
        double height = FMath::Clamp(across * 2.1, .5, 1.08) * patch.range(.563, .864) * (.72 + .653 * lush);
        if (site.address != 5 && patch.range() < .42 + .56 * lush)
            patch.tussock(grass, height, 3 + int(lush * 4.), .051 + .118 * lush);
        if (patch.range() < .594)
        {
            int n = patch.random.RandRange(2, 6);
            for (int j = 0; j < n; ++j)
                patch.gravel(p + outer * patch.range(.0, .314) + (outer ^ Z) * patch.range(-.089, .085),
                             patch.range(.009, .044));
        }
    }
}

void woodlot(Site &site, V start, double span, double width)
{
    auto &yard = site.world.homes.paving.soil;
    const V centre = site.at(start + X * (span * .5));
    const V axis = site.orientation.RotateVector(X);
    const V across = Z ^ axis;
    Garden patch(yard, site, centre);
    // The workers carry the logs in from the open end. Two grooves,
    // a half-buried berm of sawdust and occasional islands of turf
    // survive in the trampled dirt. These change the actual soil.
    paint(yard, centre - axis * .71, span * .5 + 2.273, [&](V p, Loam::Mark &m) {
        V point = p - centre;
        double x = (point | axis) + span * .5;
        double y = point | across;
        const double n = noise(p.X, p.Y, .183), mottle = noise(p.X, p.Y, .637);
        const double side = fabs(y) - width * .5 + .079 * n;
        const double end = FMath::Max(-x, x - span);
        const double box = FMath::Max(side, end);
        const double print = smooth(.245, -.036, box);
        const double rub = smooth(.447, -.163, side + .145 * mottle) * smooth(-2.61, -.127, x + .34 * n) *
                           smooth(span + .38, span - .09, x);
        const double course = fabs(fabs(y + .076 * x + .119 * mottle) - .78);
        double track = smooth(.158, .012, course + .05 * n) * rub * smooth(.84, -.084, x);
        const double lip = smooth(.114, .024, fabs(course - .119)) * rub * smooth(.97, -.413, x);
        m.press(-.019 * print - .029 * track + .014 * lip + .023 * rub * n,
                rub * (.576 + .411 * mottle + .213 * n), .387 * track + .223 * print,
                .421 * print + .098 * rub + .157 * track, .479 * lip);
    });
    for (double sign : {-1., 1.})
    {
        for (int i = 0; i < 30; ++i)
        {
            double x = patch.range(-.26, span + .27), y = sign * patch.range(.01, .351);
            V at = centre + axis * (x - span * .5) + across * (y + sign * width * .5);
            if (site.world.homes.paving.lift(at) > .001)
                continue;
            const double growth = .57 + .36 * noise(at.X, at.Y, .618) + patch.range(-.19, .21);
            patch.tussock(at, growth, patch.random.RandRange(4, 9), .064);
            if ((i % 4) == 1)
                patch.gravel(at, patch.range(.013, .045));
        }
    }
    // Splinters run with the grain. Long, narrow slivers of fresh pine
    // mix with older curls of dark bark. They rest on the amended surface.
    for (int n = 0; n < 16; ++n)
    {
        double y = patch.range(-1.74, 1.62), x = patch.range(-1.11, .069);
        if (n > 7)
        {
            x = patch.range(.04, span - .04);
            y = (n % 2 ? 1. : -1.) * (.5 * width + patch.range(-.017, .39));
        }
        V at = start + V(x, y, .0);
        double heading = patch.range(-1.3, 1.21);
        const int chips = patch.random.RandRange(5, 17);
        for (int j = 0; j < chips; ++j)
        {
            V chip = at + flat(patch.range(.0, UE_TWO_PI)) * patch.range(.0, .287);
            if (site.world.homes.paving.lift(site.at(chip)) > .001)
                continue;
            double size = patch.range(.029, .133);
            V edge = flat(heading + patch.range(-.688, .691));
            V u = edge * size * .5, v = (Z ^ edge) * size * patch.range(.069, .204);
            auto floor = [&](V xy, double lift) {
                return site.ground(xy) + Z * (yard.height(site.at(xy)) + lift);
            };
            V a = floor(chip - u, .001), b = floor(chip - v - u * .568, .006);
            V c = floor(chip + u, .0024), d = floor(chip + v, .003);
            V spine = floor(chip, .007 + .066 * size);
            C colour = detail(patch.range() < .327 ? 0x764426 : patch.range() < .5 ? 0xba8346 : 0xe3b975);
            V p[4] = {a, b, c, d};
            for (int i = 0; i < 4; ++i)
            {
                V s = p[i], e = p[(i + 1) % 4];
                V normal = ((e - s) ^ (spine - s)).GetSafeNormal(1.e-16, Z);
                int k = site.g.add(s, colour, normal);
                site.g.add(e, colour, normal);
                site.g.add(spine, colour, normal);
                site.g.tri(k, k + 1, k + 2);
            }
        }
    }
}

void Loam::cart(Site &site, V nearWheel, V farWheel, V handle, V highGrip)
{
    const V a = site.at(nearWheel), b = site.at(farWheel);
    const Tracks path(site, a, b);
    Garden garden(*this, site, a);
    auto rnd = [&](double x = 0., double y = 1.) { return garden.range(x, y); };
    paint(*this, path.at(path.end * .44, 0.), path.end * .717 + 1.814, [&](V p, Mark &m) { path.imprint(p, m); });
    auto stamp = [&](V item, double length, double width, double strength) {
        paint(*this, item, length + width, [&](V p, Mark &m) {
            V d = p - item;
            double x = (d | path.axis) / length, y = (d | path.normal) / width;
            double f = sqrt(x * x + y * y);
            double fleck = noise(p.X, p.Y, .112);
            double cushion = smooth(1.51, .224, f + fleck * .16);
            double contact = smooth(.93, .16, f);
            double score = smooth(1.43, .716, f + .294 * fleck);
            double dip = length < .24 ? .026 : .006;
            m.press(strength * cushion * (.006 * fleck - dip), score * strength, contact * strength,
                    (.362 * cushion + .349 * contact) * strength);
        });
    };
    for (V wheel : {a, b})
        stamp(wheel, .413, .164, 1.);
    stamp(site.at(handle), .206, .114, 1.);
    stamp(site.at(highGrip), .189, .108, .32);

    // Older stems tuck into the protected spaces on either side of the
    // spokes. Low clover has returned between the two compacted strips.
    for (double side : {1., -1.})
    {
        for (auto plant : {V(-.332, .172, .878), V(-.524, -.174, .911), V(.297, -.186, 1.134),
                           V(.492, .152, .751), V(.073, .136, .518), V(-.137, -.114, .715)})
        {
            V p = path.at(plant.X + rnd(-.035, .032), side * (path.gauge + plant.Y));
            garden.tussock(p, plant.Z, 5, plant.X < -.20 ? .146 : .064);
        }
        for (int i = 0; i < 50; ++i)
        {
            double s = rnd(-.932, path.end + .201);
            V p = path.at(s, side * (path.gauge + (rnd() < .5 ? -1. : 1.) * rnd(.16, .409)));
            if (rnd() < .44)
                garden.tussock(p, rnd(.236, .765), 3, .104);
            else
                garden.sow(p, 3, rnd(.256, .454), rnd(.212, .514));
        }
        for (int i = 0; i < 135; ++i)
        {
            double s = rnd(-.86, path.end);
            V p = path.at(s, side * (path.gauge + (rnd() < .41 ? -1. : 1.) * rnd(.084, .271)));
            if (site.world.homes.paving.lift(p) < .002)
                garden.gravel(p, .006 + .035 * pow(rnd(), 2.27));
        }
    }
    for (V grip : {site.at(handle), site.at(highGrip)})
    {
        garden.tussock(grip + path.axis * .21 + path.normal * .084, .78, 5, .127);
        garden.tussock(grip - path.axis * .166 - path.normal * .085, .47, 4, .086);
    }
    garden.tussock(path.at(-.83, 1.071), .86, 6, .27);
    // Sheltered fan of high blades, pushing up against the actual rim.
    for (auto &wheel : {a, b})
        for (auto clump : {V(.249, .139, 1.05), V(.171, .174, .88), V(-.279, .127, 1.36), V(-.349, .169, 1.19),
                           V(-.073, .131, .537)})
        {
            V edge = (wheel - path.centre).GetSafeNormal2D();
            V stem = wheel + path.axis * clump.X + edge * clump.Y;
            for (int r = 0; r < 6; ++r)
                garden.sow(stem + flat(r * 2.39) * rnd(.0, .042), r == 2 ? 2 : 1, rnd(.087, .257),
                           rnd(.447, .853) * clump.Z, rnd(-14., 18.));
        }
    for (auto knot : {V(1.453, .784, .378), V(3.479, .703, .495), V(1.209, -.8, .383), V(4.811, -.761, .477)})
        garden.tussock(path.at(knot.X, knot.Y), knot.Z, 5, .157);
    garden.tussock(path.at(1.38, .397), .739, 6, .325);
    garden.tussock(path.at(1.34, 1.672), .768, 5, .297);
    for (int i = 0; i < 65; ++i)
    {
        double s = rnd(-.47, 3.08), v = rnd(-.417, 1.697);
        V p = path.at(s, v);
        if (rnd() < .61)
            garden.gravel(p, rnd(.009, .024));
        else if (sample(p.X, p.Y).bare < .68)
            garden.sow(p, 3, rnd(.178, .326), rnd(.172, .276));
    }

    // What fell out of today's delivery. A curled corolla and scattered
    // individual petals, weighted to the loading side of the cart.
    for (int j = 0; j < 87; ++j)
    {
        V spot = j < 48   ? path.at(rnd(-.855, 1.91), rnd(.524, 1.513))
                 : j < 64 ? path.at(rnd(.357, .638), rnd(1.171, 1.296))
                          : path.at(rnd(-.512, -.193), rnd(.87, 1.21));
        if (site.world.homes.paving.lift(spot) > .001)
            continue;
        V p = site.ground(site.orientation.UnrotateVector(spot - site.base)) + Z * (height(spot) + .007);
        C c = detail(j % 7 == 0 ? 0xd53819 : j % 5 == 0 ? 0x7181c6 : j % 3 == 0 ? 0xfacf64 : 0xffefd4);
        V tangent = flat(rnd(0., UE_TWO_PI)), across = Z ^ tangent;
        double length = rnd(.012, .031), w = length * rnd(.271, .518);
        V tip = p + tangent * length + Z * rnd(.001, .009);
        int m = site.g.add(p - tangent * (length * .484), tint(c, .61, c.A), Z);
        site.g.add(p + across * w + Z * .004, c, (Z + .46 * across).GetSafeNormal());
        site.g.add(tip, c, Z);
        site.g.add(p - across * w + Z * .003, c, (Z - .41 * across).GetSafeNormal());
        site.g.quad(m, m + 3, m + 2, m + 1);
    }
}

void Loam::base(Site &site, V centre, double radius, bool post)
{
    V origin = site.at(centre);
    V aim = site.orientation.Vector();
    V side = Z ^ aim;
    paint(*this, origin, radius + 1.34, [&](V p, Mark &m) {
        V d = p - origin;
        double x = d | aim, y = d | side;
        double grit = noise(p.X, p.Y, .17), uneven = noise(p.X, p.Y, .487);
        double r = post ? FMath::Max(fabs(x), fabs(y)) * 1.139 : sqrt(x * x + y * y);
        double fade = smooth(radius + .453 + .158 * uneven + .116 * grit, radius * .65, r);
        double shade = smooth(radius + .236, radius * .6, r + .05 * grit);
        double scratch =
            smooth(.786 + uneven * .149 + .109 * grit, .116,
                   FMath::Square((x + .552) / .823) + FMath::Square((y + (post ? .34 : .047)) / .485));
        m.press(fade * (-.013 + .011 * grit) + scratch * (.018 * grit - .009),
                fade * (.822 + .52 * grit) + scratch * (.682 + .53 * uneven), .217 * scratch,
                .478 * shade + .126 * fade);
    });
    Garden garden(*this, site, origin);
    for (int i = 0; i < 13; ++i)
    {
        double t = i * 2.39996;
        V dir = aim * cos(t) + side * sin(t);
        if (cos(t) > -.507)
            garden.tussock(origin + dir * (radius + garden.range(.043, .278)), garden.range(.414, .885), 3, .092);
        else
            garden.sow(origin + dir * (radius + garden.range(.04, .143)), 1, .29, .283);
    }
    for (int i = 0; i < 23; ++i)
    {
        V p = origin + flat(garden.range(0., UE_TWO_PI)) * (radius + garden.range(.024, .326));
        if (site.world.homes.paving.lift(p) < .001)
            garden.gravel(p, garden.range(.011, .032));
    }
}

void Loam::stake(Site &site, V centre)
{
    V p = site.at(centre);
    Garden garden(*this, site, p);
    for (int i = 0; i < 4; ++i)
        garden.tussock(p + flat(i * 2.39996 + garden.range(-.46, .46)) * garden.range(.176, .266),
                       garden.range(.451, 1.049), 3, .092);
}

Loam::Mark Loam::sample(double x, double y) const
{
    FIntPoint tile(cell(x), cell(y));
    const Cell *patch = cells.Find(tile);
    if (!patch)
        return {};
    double u = (x - tile.X) / Interval, v = (y - tile.Y) / Interval;
    int ix = FMath::Clamp(int(u), 0, Detail - 1), iy = FMath::Clamp(int(v), 0, Detail - 1);
    u -= ix;
    v -= iy;
    Mark result;
    auto add = [&](const Mark &m, double w) {
        result.z += m.z * w;
        result.bare += m.bare * w;
        result.packed += m.packed * w;
        result.dark += m.dark * w;
        result.lip += m.lip * w;
    };
    add(patch->at(ix, iy), 1. - FMath::Max(u, v));
    add(patch->at(ix + 1, iy + 1), FMath::Min(u, v));
    add(patch->at(ix + (u > v), iy + (u <= v)), fabs(u - v));
    return result;
}

bool Loam::grow(FTransform &plant, bool flower) const
{
    V p = plant.GetLocation() * .01;
    Mark m = sample(p.X, p.Y);
    if (m.bare + m.dark + m.packed < .0001f)
        return true;
    double wear = sat(m.bare + .717 * m.packed + .173 * m.dark);
    // Reject a broad grass card if either of its ends would blanket a
    // rut. Stems and flowers have a far narrower base.
    if (!flower)
    {
        double r = .159 * plant.GetScale3D().X;
        for (V axis : {X, -X, Y, -Y})
        {
            V q = p + axis * r;
            auto edge = sample(q.X, q.Y);
            wear = FMath::Max(wear, .756 * edge.packed + .318 * edge.bare);
        }
    }
    double gap = .086 * noise(p.X, p.Y, .131) + .132 * noise(p.X, p.Y, .411);
    if (wear > (flower ? .174 : .476) + gap)
        return false;
    V s = plant.GetScale3D();
    double f = smooth(0., .695, wear);
    plant.SetScale3D(s * V(1. - .576 * f, 1. - .576 * f, 1. - .714 * f));
    plant.AddToTranslation(Z * (100. * (m.z - .014 * f)));
    return true;
}

void Loam::settle(FValley &valley)
{
    TArray<uint8> relief;
    if (!FFileHelper::LoadFileToArray(relief, *(FPaths::ProjectContentDir() / TEXT("Valley/Loam.pwv"))) ||
        relief.Num() != 65536)
        UE_LOG(LogTemp, Fatal, TEXT("Missing soil survey"));
    int planted = 0;
    const auto &lane = valley.homes.paving;
    for (auto &pair : cells)
    {
        const FIntPoint key = pair.Key;
        if (Terrain::tileStep(FMath::FloorToInt(double(key.X) / Terrain::Chunk),
                              FMath::FloorToInt(double(key.Y) / Terrain::Chunk)) != 2)
            UE_LOG(LogTemp, Fatal, TEXT("Ground sample spacing changed at a cottage"));
        plots.Add(plot({double(key.X), double(key.Y), 0.}));
        for (int i = 0; i <= Detail; ++i)
            for (int j = 0; j <= Detail; ++j)
            {
                Mark &m = pair.Value.at(i, j);
                if (m.bare + m.dark == 0.)
                    continue;
                V p(key.X + i * Interval, key.Y + j * Interval, .0);
                int x = FMath::FloorToInt(p.X * 256. / 2.1) & 255, y = FMath::FloorToInt(p.Y * 256. / 2.1) & 255;
                double rough = (relief[x + y * 256] - 92) * .000153;
                double edge = 1.;
                for (V d : {X, -X, Y, -Y})
                    edge = FMath::Min(edge, smooth(.016, .0, lane.lift(p + d * .047)));
                if (lane.lift(p) > .0001)
                    edge = 0.;
                m.z = FMath::Clamp((m.z + rough * m.bare * (1. - .63 * m.packed)) * edge, -.064, .027);
            }
    }
    for (const Root &r : roots)
    {
        V p = r.point;
        const auto soil = sample(p.X, p.Y);
        if (lane.lift(p) > .003 || soil.packed > .516 || soil.dark > .623 || (r.kind >= 4 && soil.bare > .659))
            continue;
        p.Z = valley.height(p.X, p.Y) + soil.z - .016 * r.height;
        auto &plant = valley.homes.paving.tufts.FindOrAdd(plot(p)).AddDefaulted_GetRef();
        plant.kind = r.kind;
        plant.place = FTransform(FRotator(r.lean, r.angle, r.lean * .424), p * 100., V(r.span, r.span, r.height));
        ++planted;
    }
    roots.Empty();
    UE_LOG(LogTemp, Display, TEXT("Ground wear: %d reworked cells, %d volunteer tufts"), cells.Num(), planted);
}

void Loam::draw(FValley &valley) const
{
    TMap<FIntPoint, TArray<FIntPoint>> sectors;
    for (const auto &pair : cells)
    {
        FIntPoint origin(FMath::FloorToInt(pair.Key.X / 32.), FMath::FloorToInt(pair.Key.Y / 32.));
        sectors.FindOrAdd(origin).Add(pair.Key);
    }
    int triangles = 0;
    double low = .0, worst = .0;
    for (const auto &sector : sectors)
    {
        Geo earth;
        TArray<UV> wear, pressure;
        int total = sector.Value.Num() * Pitch * Pitch;
        earth.reserve(total, total * 6);
        earth.uv.Reserve(total);
        wear.Reserve(total);
        pressure.Reserve(total);
        for (const FIntPoint key : sector.Value)
        {
            const Cell &patch = cells.FindChecked(key);
            V corner[4];
            double shade[4];
            for (int k = 0; k < 4; ++k)
            {
                int x = key.X + 2 * (k / 2), y = key.Y + 2 * (k % 2);
                double z = valley.bedAt(x, y) * .025 - 96.;
                int id = ((y + Terrain::Limit) / 2) * Terrain::Width + (x + Terrain::Limit) / 2;
                shade[k] = valley.treeShade[id] / 255.;
                corner[k] = Escarpment::surveyNormal(valley, x, y, z, 2);
            }
            auto depth = [&](int i, int j) {
                return i >= 0 && i <= Detail && j >= 0 && j <= Detail
                           ? patch.at(i, j).z
                           : sample(key.X + i * Interval, key.Y + j * Interval).z;
            };
            int indices[Pitch][Pitch] = {};
            auto vertex = [&](int i, int j) {
                if (indices[i][j])
                    return indices[i][j] - 1;
                double u = double(i) / Detail, v = double(j) / Detail;
                V p(key.X + i * Interval, key.Y + j * Interval, 0.);
                const Mark &m = patch.at(i, j);
                p.Z = valley.height(p.X, p.Y) + m.z;
                V norm =
                    FMath::Lerp(FMath::Lerp(corner[0], corner[1], v), FMath::Lerp(corner[2], corner[3], v), u);
                norm.X -= (depth(i + 1, j) - depth(i - 1, j)) / (2. * Interval);
                norm.Y -= (depth(i, j + 1) - depth(i, j - 1)) / (2. * Interval);
                norm.Normalize();
                double occlusion =
                    FMath::Lerp(FMath::Lerp(shade[0], shade[1], v), FMath::Lerp(shade[2], shade[3], v), u);
                C encoded((norm.X + 1.) * .5, (norm.Y + 1.) * .5, (norm.Z + 1.) * .5, 0.);
                int a = earth.tex(p, encoded, norm, UV(occlusion, norm.Z));
                wear.Emplace(m.bare, m.packed);
                pressure.Emplace(m.dark, m.lip);
                indices[i][j] = a + 1;
                low = FMath::Min(low, double(m.z));
                if (!valley.proof.IsEmpty() && (i == 0 || j == 0 || i == Detail || j == Detail))
                    worst = FMath::Max(worst, fabs(height(p) - m.z));
                return a;
            };
            // A quarter metre of undisturbed grass does not need 128
            // triangles. Retain all perimeter samples when it meets a
            // detailed patch, and keep the original hill's diagonal.
            constexpr int span = 8;
            static_assert(Detail % span == 0);
            for (int i = 0; i < Detail; i += span)
                for (int j = 0; j < Detail; j += span)
                {
                    bool active = false;
                    for (int x = i; !active && x <= i + span; ++x)
                        for (int y = j; y <= j + span; ++y)
                        {
                            auto &m = patch.at(x, y);
                            if (m.bare + m.dark + m.packed + fabs(m.z) > .00001)
                            {
                                active = true;
                                break;
                            }
                        }
                    if (active)
                    {
                        for (int x = i; x < i + span; ++x)
                            for (int y = j; y < j + span; ++y)
                                earth.quad(vertex(x, y), vertex(x + 1, y), vertex(x + 1, y + 1),
                                           vertex(x, y + 1));
                    }
                    else
                    {
                        int c = vertex(i + span / 2, j + span / 2);
                        for (int k = 0; k < span; ++k)
                        {
                            earth.tri(c, vertex(i + k, j), vertex(i + k + 1, j));
                            earth.tri(c, vertex(i + span, j + k), vertex(i + span, j + k + 1));
                            earth.tri(c, vertex(i + k + 1, j + span), vertex(i + k, j + span));
                            earth.tri(c, vertex(i, j + k + 1), vertex(i, j + k));
                        }
                    }
                }
        }
        M *mesh = valley.make(TEXT("Ground"));
        mesh->CreateMeshSection_LinearColor(0, earth.p, earth.i, earth.n, earth.uv, wear, pressure, {}, earth.c,
                                            {}, false, false);
        if (valley.mirror)
            mesh->SetHiddenInSceneCapture(true);
        triangles += earth.i.Num() / 3;
    }
    UE_LOG(LogTemp, Display, TEXT("Soil: %d triangles, %.2f cm deepest furrow, max seam %.5f mm"), triangles,
           -100. * low, 1000. * worst);
    if (worst > .0002)
        UE_LOG(LogTemp, Error, TEXT("Discontinuous ground in a yard"));
}
} // namespace Workshop
