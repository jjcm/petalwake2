#include "Valley.h"
#include "Windflowers.h"
#include "Airflow.h"

using namespace Spring;
namespace
{
void sprite(Geo &g, V center, V u, V v, C c, V normal)
{
    g.card(center - u - v, center + u - v, center + u + v, center - u + v, c, c, normal);
}

// A coherent, aerated surface rises off each pressure line and tears into
// the individual droplets above. Its path lives on the original curved
// track. Re-sample in metres so the rim stays even at different frame rates.
double movingSurface(const FValley &level, V p)
{
    // Match the metre-space displacement of swell.ush around each spray
    // root. The underlying heightfield is still the navigable water level.
    double z = level.water(p.X, p.Y);
    double depth = z - level.height(p.X, p.Y);
    if (z > 5.27 || depth < -.33)
        return z;
    double sea = 1. - sat(.19 * z), t = level.clock;
    double x = 8. * floor(p.X * .125), y = 8. * floor(p.Y * .125);
    double u = (p.X - x) * .125, v = (p.Y - y) * .125;
    auto displacement = [&](double a, double b) {
        return .171 * (sin(.19 * a + .123 * b - 1.48 * t) + .42 * cos(.137 * a - .261 * b + 1.93 * t)) +
               .0437 * sin(.35 * a + .175 * b - 2.43 * t);
    };
    double d0 = FMath::Lerp(displacement(x, y), displacement(x + 8., y), u);
    double d1 = FMath::Lerp(displacement(x, y + 8.), displacement(x + 8., y + 8.), u);
    double wave = level.rollers.displacement(p, t, FMath::Lerp(d0, d1, v));
    return z + wave * sea * smooth(.115, .57, (depth + 3.) / 24.);
}

void sheets(Geo &g, const FValley &level, V eye, V view)
{
    auto &impact = level.impact;
    auto &track = level.track;
    const C pearl(.679, .881, 1.);
    for (double sign : {-1., 1.})
    {
        int prev = -1;
        for (int j = 1; j < track.Num(); ++j)
        {
            auto &a = track[j - 1], &b = track[j];
            if (a.run != b.run || b.age > .53 || V::DistSquared2D(a.p, eye) > 25. * 25.)
            {
                prev = -1;
                continue;
            }
            double span = b.distance - a.distance;
            int count = FMath::Max(1, FMath::CeilToInt(span / .169));
            for (int k = prev < 0 ? 0 : 1; k <= count; ++k)
            {
                double f = double(k) / count;
                double distance = a.distance + f * span;
                double t = FMath::Lerp(a.age, b.age, f);
                double load = FMath::Lerp(a.load, b.load, f);
                double fast = smooth(8., 67., span / FMath::Max(.0001, a.age - b.age));
                double wave = (.71 + .234 * sin(distance * 1.11 + sign * 2.16 + 4.7 * t) +
                               .181 * sin(distance * 3.667 + sign) + .139 * cos(distance * 6.23 + sign * 4.7));
                double kick = impact.power * smooth(.41, .0, fabs(impact.age - t - .082));
                // The close spray must rise while the pressure front is
                // still ahead of the eye, even in a full speed skim.
                double rise = smooth(.0, .106 - .033 * fast, t);
                double lift = load * (.545 + fast * .309 + kick * 1.12) * rise * smooth(.407, .063, t);
                V side = FMath::Lerp(a.side, b.side, f) * sign;
                V root = FMath::Lerp(a.p, b.p, f) + side * (.091 + .116 * rise + 1.11 * t);
                root.Z = movingSurface(level, root) - .076;
                double fade = load * smooth(.43, .087, t) * smooth(1.68, 4.19, V::Dist(eye, root));
                int current = g.p.Num();
                for (int l = 0; l <= 4; l++)
                {
                    double h = l * .25;
                    V p = root + side * (lift * h * (.219 + .389 * h + .13 * wave)) +
                          Z * (lift * h * wave + .136 * h);
                    p += sign * (side ^ Z) * (-.385 * lift * h * h);
                    C c = tint(pearl, .769 + .271 * h, fade * (.577 + .106 * fast + .227 * kick));
                    int m = g.tex(p, c, -view, {2.14 + distance * .477 + sign * .28, 2. + h});
                    if (l && prev >= 0)
                        g.quad(prev + l - 1, m - 1, m, prev + l);
                }
                prev = current;
            }
        }
    }
    if (impact.age > .69)
        return;
    double scale = .4 + impact.power * .76;
    double life = impact.age / .69;
    double rise = sin(UE_PI * life) * scale;
    double reach = scale * (.19 + 1.75 * life);
    V center = impact.origin + impact.axis * (impact.glide * 1.73 * smooth(.0, .57, life));
    const V side = Z ^ impact.axis;
    for (int j = 0; j <= 137; ++j)
    {
        double t = double(j) / 137., angle = t * UE_TWO_PI;
        V d = impact.axis * cos(angle) + side * sin(angle);
        double lip = .91 + .232 * sin(angle * 7.) + .172 * sin(angle * 16. + .92) + .15 * cos(angle * 23.) +
                     .171 * cos(angle * 33.);
        double r = reach * (1. + .117 * cos(angle * 6.) + .089 * sin(angle * 9.) + .084 * cos(angle * 18.));
        V origin = center + d * r - Z * .159;
        double fade = impact.power * smooth(.0, .13, life) * smooth(1., .27, life);
        fade *= smooth(.59, 1.48, V::Dist(eye, origin));
        for (int i = 0; i <= 4; ++i)
        {
            double h = i * .25;
            V p = origin + d * (rise * (.154 * h + .67 * h * h)) + Z * (h * (.23 + rise * lip));
            int m = g.tex(p, tint(pearl, 1., .764 * fade), -view, {2.14 + t * 5.73, 2. + h});
            if (i && j)
                g.quad(m - 6, m - 1, m, m - 5);
        }
    }
}

// A tumbling petal keeps its own identity as the particle list compacts.
// Reconstruct both poses from its age, even if it was culled last frame.
struct Fold
{
    V u, v, bend, n;
    double flutter;
    Fold(const Fleck &f, double age, double r)
    {
        const double w = f.phase + age * 8.;
        const double spin = f.phase + (1. - exp(-age * 1.966)) * (6.5 + 2.7 * sin(f.phase * 2.));
        const double rollPhase = spin * 1.47 + sin(w);
        V a = flat(spin), b = Z ^ a;
        u = (a + Z * (.73 * sin(2.41 * spin))).GetSafeNormal();
        v = b * cos(rollPhase) + (u ^ b) * sin(rollPhase);
        n = (u ^ v).GetSafeNormal(1.e-22, Z);
        u *= r;
        v *= r * (f.kind == Spark::Leaf ? .51 : .76);
        bend = n * r;
        flutter = sin(w * 2.24);
    }
    void section(V *points, double t, double width, bool leaf) const
    {
        V spine = u * (t * 2. - 1.) + bend * (t * t * (.27 + .24 * flutter));
        V wing = (v + bend * ((t - .37) * flutter * .58)) * width;
        V curl = bend * (width * (leaf ? .153 : .216));
        if (!leaf && t == 1.)
            spine -= u * .091;
        points[0] = spine - wing + curl;
        points[1] = spine;
        points[2] = spine + wing + curl;
    }
};
void flake(Geo &g, TArray<UV> &oldXY, TArray<UV> &oldZ, const Fleck &f, V past, double elapsed, double r)
{
    bool leaf = f.kind == Spark::Leaf;
    Fold here(f, f.age, r), was(f, f.age - elapsed, r);
    const double light = .66 + .55 * fabs(here.n | V(.543, -.723, .408));
    static constexpr double widths[2][7] = {{.058, .421, .719, .933, 1., .807, .079},
                                            {.041, .67, .949, 1., .764, .418, .018}};
    const UV tile(f.plant % 4, 1 + f.plant / 4 + (leaf ? 3 : 0));
    for (int i = 0; i <= 6; ++i)
    {
        double t = i / 6., width = widths[leaf ? 1 : 0][i];
        V cur[3], prev[3];
        here.section(cur, t, width, leaf);
        was.section(prev, t, width, leaf);
        C vein = blend(f.color, dye(leaf ? 0xe9f665 : 0xffab5e), leaf ? .43 : .34 * (1. - t));
        int m = g.p.Num();
        for (int k = 0; k < 3; ++k)
        {
            C color = tint(k == 1 ? vein : f.color, light * (k == 0 ? .79 : k == 1 ? .79 + t * .33 : 1.19));
            V delta = ((past - f.p) + (prev[k] - cur[k])) * 100.;
            g.tex(f.p + cur[k], color, here.n, tile + UV(.5 + (k - 1) * .46 * width, .04 + .92 * t));
            oldXY.Emplace(delta.X, delta.Y);
            oldZ.Emplace(delta.Z, 0.);
        }
        if (i)
        {
            g.quad(m - 3, m, m + 1, m - 2);
            g.quad(m - 2, m + 1, m + 2, m - 1);
        }
    }
}
} // namespace

// Only deciduous crowns shed broad leaves. Within a grove a light shower
// settles under gravity. A near pass peels a denser stream off the side
// nearest the broom. A separate stream keeps the ocean spray repeatable.
void FValley::stirCrowns(double dt, V across)
{
    branchAir *= exp(-dt * 4.7);
    if (pos.Z > 276. || flies.Num() > 1280)
        return;
    auto random = [&](double a = 0., double b = 1.) { return double(orchardWind.FRandRange(a, b)); };
    const V segment = velocity * dt;
    double inv = 1. / FMath::Max(1.e-6, segment.SizeSquared());
    double travel = segment.Size();
    double active = MeadowWind::lift(velocity.Size2D());
    FIntPoint key = OrchardCrown::cell(pos);
    for (int y = key.Y - 1; y <= key.Y + 1; y++)
        for (int x = key.X - 1; x <= key.X + 1; x++)
        {
            const auto *group = crowns.Find(FIntPoint(x, y));
            if (!group)
                continue;
            for (const auto &tree : *group)
            {
                V centre = tree.base + Z * (tree.h * .697);
                V r = pos - centre;
                if (r.SizeSquared() > 31. * 31.)
                    continue;
                double radius = tree.h * (tree.flowering ? .346 : .317);
                // Sweep the distance travelled this tick. The fastest pass
                // can cover most of a small tree in one frame.
                V near = r - segment * sat((r | segment) * inv);
                double proximity = smooth(5.56, .241, near.Size() - radius) * active;
                bool blossoms = tree.flowering;
                const double ambient = blossoms ? 2.381 : .267;
                const double drift = dt * ambient * smooth(31., 8., r.Size());
                const double count = drift + travel * proximity * (blossoms ? 5.473 : 2.741);
                branchAir = FMath::Max(branchAir, proximity);
                int n = FMath::Min(23, FMath::FloorToInt(count + random()));
                for (int j = 0; j < n; j++)
                {
                    bool swept = proximity > .0 && random() * count >= drift;
                    double phase = random(.0, UE_TWO_PI);
                    V normal = flat(phase);
                    V toRider = near.GetSafeNormal(1.e-10, Z);
                    V face = swept ? (toRider + normal * random(.093, .67)).GetSafeNormal()
                                   : (normal + Z * random(-.46, .626)).GetSafeNormal();
                    V p = centre + face * radius * random(.742, 1.083);
                    bool leaf = !blossoms || random() < .074;
                    C color = leaf ? blend(dye(0x5b8c27), dye(0xcdd652), random())
                                   : blend(dye(0xff7da3), dye(0xfff5e2), random(.11, 1.));
                    double size = leaf ? random(.047, .086) : random(.033, .059);
                    double wing = random() < .5 ? -1. : 1.;
                    V v, eddy = across * wing;
                    if (swept)
                    {
                        // A passing broom draws the outer leaves toward its
                        // slipstream before rolling them out on either side.
                        // Resolve the pull perpendicular to the course. A
                        // steep descent must not drive them into the canopy.
                        V distance = centre + near - p;
                        double inward = distance | across;
                        double pickup = smooth(.07, .64, proximity);
                        double impulse = (.603 + .397 * pickup) * random(4.09, 6.78);
                        double lift = FMath::Clamp(distance.Z, -.33, 4.89);
                        double action = random(.419, .782);
                        v = velocity * action;
                        v += across * (FMath::Clamp(inward, -4.48, 4.48) * impulse);
                        v += eddy * random(-2.38, 4.51);
                        v.Z = velocity.Z * (velocity.Z < 0 ? (.201 * action) : action) + lift * impulse +
                              random(1.426, 6.28);
                        size *= leaf ? 1.05 : 1.21;
                    }
                    else
                    {
                        v = Airflow(p, clock).v * .362 - Z * .324 + normal * random(.17, 1.24);
                        eddy = normal;
                    }
                    double swirl = swept ? random(.647, .994) : .029;
                    double life = swept ? random(1.38, 2.57) : random(3.23, 5.7);
                    flies.Add({p, v, color, life, size, false, leaf ? Spark::Leaf : Spark::Petal, phase, .0, eddy,
                               swirl, leaf ? Wildflower::Alpenrose : Wildflower::Anemone});
                }
            }
        }
}

void FValley::effects(double dt, bool wet, double alt)
{
    FRotator camera = cam->GetActorRotation();
    V eye = cam->GetActorLocation() * .01;
    V view = camera.Vector(), right = camera.RotateVector(Y), up = camera.RotateVector(Z);
    const V sight = pos + Z * .284 - eye;
    const double wide = smooth(6., 11.8, sight.Size());
    V dir = forwardOf(course), side = Z ^ dir;
    double fast = smooth(18, 67, speed);
    double drive = smooth(2., 21., speed);
    // Water still ripples at low speed. Dry debris and visible curls
    // need the same pressure that actually plucks a flower.
    const double dryLift = MeadowWind::lift(velocity.Size2D());
    double power = (wet ? drive : dryLift) * smooth(4.5, .88, alt);
    double surface = wet ? power : 0;
    auto random = [&](double a = 0, double b = 1) { return double(gusts.FRandRange(a, b)); };
    auto launch = [&](Spark kind, V p, V v, C col, double life, double size) {
        V outward = (v | side) > 0 ? side : -side;
        flies.Add({p, v, col, life, size, wet, kind, random(0, UE_TWO_PI), 0., outward});
    };
    // Retain a short history of descent. Ground avoidance has eased most
    // of that speed away by the time the downdraft reaches the water.
    impact.age += dt;
    impact.fall = FMath::Max(-velocity.Z, impact.fall * exp(-dt * 2.47));
    if (alt > 4.1)
        impact.armed = true;
    if (wet && alt < 1.76 && impact.armed && impact.fall > 4.4)
    {
        impact.armed = false;
        impact.origin = pos - dir * .13;
        impact.origin.Z = movingSurface(*this, impact.origin) + .056;
        impact.axis = dir;
        impact.glide = smooth(1.1, 49., speed);
        impact.age = 0.;
        impact.power = .28 + .72 * smooth(3.8, 28., impact.fall);
        audio.plungeAge = 0.;
        audio.plunge = impact.power;
        // Jets travel in lobes around a broken crown. The beads at the
        // tips travel farther than the sheets of mist trailing underneath.
        const double powerScale = .47 + .68 * impact.power;
        const int lobes = 13 + int(11. * impact.power);
        for (int i = 0; i < lobes; ++i)
        {
            double angle = UE_TWO_PI * (i + random(-.38, .38)) / lobes;
            double lift = random(3.2, 9.4) * powerScale * (1. - .27 * impact.glide * fabs(cos(angle)));
            double kick = random(2.1, 8.2) * powerScale;
            int beads = 5 + int(random(0, 9) * impact.power);
            for (int j = 0; j < beads; ++j)
            {
                double a = angle + random(-.147, .147);
                V spoke = dir * cos(a) + side * sin(a);
                V p = impact.origin + spoke * random(.19, .61);
                if (height(p.X, p.Y) > p.Z)
                    continue;
                V v = spoke * (kick * random(.73, 1.16)) + dir * (speed * random(.11, .53)) +
                      Z * (lift * random(.38, 1.12));
                if (j < 2)
                    launch(Spark::Haze, p, v * .77, C(.68, .854, 1., random(.091, .213)), random(.39, .94),
                           random(.13, .42));
                else
                    launch(Spark::Drop, p, v, C(.82, .963, 1., random(.51, .94)), random(.38, 1.38),
                           random(.005, .021));
            }
        }
    }
    double entry = impact.power * smooth(.416, 0., impact.age);
    double load = wet ? drive * smooth(3.16, 1.07, alt) : 0;
    churn(dt, load, dir);
    sprayLoad += follow(16, dt) * (surface - sprayLoad);
    double travel = FMath::Min(84., velocity.Size2D()) * dt;
    auto &site = biome(pos.X, pos.Y);
    C bed = snowbed.sample(pos.X, pos.Y);
    double turf = smooth(.056, .811, bed.R);
    double snow = smooth(558, 770, pos.Z) * (1. - turf);
    double meadow = FMath::Max(sat(site.Meadow / 202.), Wildflower::windflowers(pos.X, pos.Y, pos.Z, site));
    double leafy = FMath::Max(turf, sat(1. - site.Stone / 159.) * (1. - snow));
    if (turf > .01)
        meadow = FMath::Lerp(meadow, sat(Wildflower::AlpineColony(pos.X, pos.Y, bed).bloom), turf);
    double dry = leafy * (.55 + meadow * .45) + snow * .29;
    liftDust(dt, dir, wet, power, leafy, snow, meadow);
    // Accumulate emissions in metres rather than integer particles per frame.
    // Aerodynamic lift and a trace of forward speed carry petals up into view.
    double bloom = meadow * leafy * (1. - snow);
    double births = travel * power * (wet ? 46. + entry * 37. : (snow > .53 ? 9.3 : 4.21 - 2.54 * bloom) * dry);
    slip += births;
    while (slip >= 1.)
    {
        slip -= 1.;
        double wing = random() < .5 ? -1. : 1.;
        // slip is the residual number of births between this one and now.
        double fraction = slip / FMath::Max(1.e-7, births);
        V p = pos - dir * ((wet ? random(0., travel) : travel * fraction) + random(-.25, .56)) +
              side * (wing * random(.1, .51));
        double depth = water(p.X, p.Y) - height(p.X, p.Y);
        if ((depth > 0) != wet)
            continue;
        p.Z = floorZ(p.X, p.Y) + (wet ? .113 : random(.21, .69));
        if (wet)
        {
            double energy = power * (1. + fast * .41 + entry * .529);
            bool vapour = random() < .166 + entry * .061;
            bool spritz = random() < .264;
            double fan = random();
            V v = dir * (speed * random(.047, .306)) +
                  side * (wing * (1.23 + fan * (spritz ? 13. : 6.4)) * energy) +
                  Z * (random(1.54, spritz ? 10.61 : 5.59) * (.99 - .313 * fan) * energy);
            if (vapour)
                launch(Spark::Haze, p, v, C(.63, .837, 1, random(.052, .184)), random(.33, .94),
                       random(.094, .268));
            else
                launch(Spark::Drop, p, v, C(.77, .958, 1, random(.43, .93)), random(.26, .91),
                       random(.0042, .0171));
        }
        else
        {
            C soil = snowbed.sample(p.X, p.Y);
            if (snow < .53 && soil.R < .129 && biome(p.X, p.Y).Stone > 175)
                continue;
            V v = (dir * (speed * random(.31, .73)) + side * (wing * random(1.7, 8.3)) + Z * random(5.9, 11.2)) *
                  (.54 + .46 * power);
            v.Z += FMath::Clamp(liftSpeed, -18., 18.) * .51;
            if (random() < .23 - .143 * bloom)
            {
                launch(Spark::Haze, p, v * .76, snow > .53 ? C(.8, .91, 1, .16) : C(.89, .68, .33, .073),
                       random(.42, .94), random(.34, .86));
            }
            else if (snow > .53)
                launch(Spark::Crystal, p, v, C(.75, .88, 1, .8), random(.61, 1.21), random(.02, .056));
            else
            {
                // Green fragments can still brush off bare stalks.
                // The coloured petals themselves come from FlowerTrail.
                C c = blend(dye(0x699130), dye(0xe6e25c), random());
                launch(Spark::Leaf, p, v, c, random(.54, 1.27), random(.039, .086));
                flies.Last().age = dt * (fraction - 1.);
            }
        }
    }

    stirCrowns(dt, side);

    // Condensation around the bristles is carried into two opposing
    // curls. Detach each wisp in world space at the point of passage.
    fragments += dt * moisture * dryLift * (19. + measuredSpeed * 1.28);
    while (fragments >= 1.)
    {
        fragments -= 1.;
        auto windRoll = [&](double a, double b) { return double(cloudSeed.FRandRange(a, b)); };
        double s = cloudSeed.FRand() > .5 ? 1. : -1.;
        V outward = side * s;
        V nozzle = brush.spark(.93, s < 0 ? UE_PI : 0.);
        V rootPoint = plume->GetComponentTransform().TransformPosition(nozzle * 100) * .01;
        V p = rootPoint + outward * windRoll(.02, .34) + Z * windRoll(-.12, .083);
        V v = velocity * windRoll(.42, .61) + outward * windRoll(4.6, 9.9) - Z * windRoll(1.2, 4.6);
        C frost(.752, .864, 1., windRoll(.084, .186) * dryLift * (.46 + .54 * moisture));
        flies.Add({p, v, frost, windRoll(.261, .541), windRoll(.093, .292), false, Spark::Vapour,
                   windRoll(0., UE_TWO_PI), 0., outward});
    }

    // Loose broom sparks are born among the bristles, then left behind in
    // the slipstream. Sunlit pollen drifts independently over the flowers.
    double pollen = (!wet && alt < 6) ? (1. - drive) * meadow : 0.;
    streaks += (4. + speed * (1. + boost * .49) + pollen * 9.) * dt;
    while (streaks >= 1)
    {
        streaks -= 1;
        double a = random(0, UE_TWO_PI);
        if (random() < pollen * .8)
        {
            V p = pos + dir * random(-3, 11) + side * random(-8, 8);
            p.Z = floorZ(p.X, p.Y) + random(.46, 2.87);
            launch(Spark::Seed, p, Airflow(p, clock).v * .173 + Z * .21, C(1, .78, .33, .74), random(1., 2.82),
                   random(.009, .023));
        }
        else
        {
            V nozzle = brush.spark(random(.548, .981), a);
            V p = plume->GetComponentTransform().TransformPosition(nozzle * 100) * .01;
            V v = side * random(-1.41, 1.41) + Z * random(-.18, 1.66) + velocity * random(.31, .86) - dir * .72;
            C color = random() < .78 ? C(1, .46, .079, .81) : C(1, .92, .45, .88);
            launch(Spark::Firefly, p, v, color, random(.28, .62), random(.009, .032));
        }
    }
    if (boost > .48 && speed > 40.)
    {
        for (double f = dt * boost * 67.; f > 0.; f -= 1.)
        {
            if (random() > f)
                break;
            double a = random(0, UE_TWO_PI);
            V p = eye + view * random(9., 22.) + (right * cos(a) * 1.72 + up * sin(a)) * random(3.4, 7.4);
            launch(Spark::Wind, p, -view * 4., C(.66, .89, 1, .146 * boost), random(.14, .35), random(.009, .021));
        }
    }

    // When Lark calls her hat back, a few gold flecks slip off
    // the binding. Emit at fixed instants in gesture time so the
    // density is the same at a low or high display rate.
    const double recall = door.summonTime();
    if (hatShape.loose && recall > .0 && recall < 1.29)
    {
        constexpr double rate = 78.;
        const int end = FMath::FloorToInt(recall * rate);
        const int start = FMath::Max(0, FMath::FloorToInt((recall - dt) * rate));
        for (int j = start + 1; j <= end; ++j)
        {
            const double t = j / rate;
            const double strength = smooth(.0, .103, t) * smooth(.732, .483, t) +
                                    .43 * smooth(.713, .837, t) * smooth(1.24, .987, t);
            if (strength < .142)
                continue;
            const double a = j * 2.39996323 + t * 8.7;
            const V radial = hatShape.attitude.RotateVector(V(cos(a), sin(a), .0));
            const V origin = hatShape.prior + .238 * radial + Z * (.031 + .069 * cos(4.53 * j));
            const V drift = .41 * radial + .54 * (Z ^ radial) + Z * (.11 + .57 * sin(2.61 * j));
            const double size = (.017 + .007 * sin(7.19 * j)) * strength;
            const C amber(1., .587 + .22 * cos(a), .133, .91);
            flies.Add({origin, drift, amber, .216 + .057 * sin(1.72 * j), size, false,
                       Spark::Firefly, a, recall - t - dt, radial});
        }
    }

    Geo eddies, fog, glint;
    TArray<UV> oldXY, oldZ;
    for (int j = flies.Num() - 1; j >= 0; --j)
    {
        auto &f = flies[j];
        V past = f.p;
        double elapsed = dt + FMath::Min(f.age, 0.);
        f.age += dt;
        if (f.life <= f.age)
        {
            flies.RemoveAtSwap(j, EAllowShrinking::No);
            continue;
        }
        double t = f.age / f.life;
        double w = f.phase + f.age * 8.;
        if (f.kind == Spark::Drop || (f.wet && f.kind == Spark::Haze))
        {
            f.v.Z -= dt * (f.kind == Spark::Drop ? 10.7 : 2.4);
            if (f.kind == Spark::Haze)
                f.v *= exp(-dt * 2.4);
        }
        if (f.pressure > 0.)
            bloomWake.advance(f, elapsed, clock);
        else if (f.kind == Spark::Petal || f.kind == Spark::Leaf || f.kind == Spark::Crystal)
        {
            // The sign and orientation of the trailing vortex are fixed at
            // birth. Turning the broom cannot tow a falling petal sideways.
            bool branch = f.swirl >= .1 && f.swirl < 1.;
            double phase = (branch ? 10.52 : 8.78) * f.age + .38 * sin(f.phase);
            double vortex = f.swirl * exp(-f.age * 2.3) *
                            (f.kind == Spark::Crystal ? 2.2
                             : branch                 ? 10.842
                                                      : 7.46);
            V airFlow = (f.outward * sin(phase) + Z * cos(phase)) * vortex;
            const Airflow current(f.p, clock);
            airFlow += current.v * .472 + flat(1.14 * w) * 1.74 + Z * (.92 * sin(w) - 1.33 + .33 * current.wave);
            if (f.swirl < .1)
                airFlow = airFlow * .47 + current.v * .175 + Z * .041;
            double drag = f.kind == Spark::Leaf ? 2.99 : 3.68;
            if (branch)
                drag *= .739 + .768 * smooth(.139, .466, f.age);
            // Integrate the exponential velocity decay over the portion
            // of the step for which this particle has existed.
            V relative = f.v - airFlow;
            double factor = follow(drag, elapsed);
            f.p += airFlow * elapsed + relative * (factor / drag);
            f.v -= relative * factor;
        }
        if (f.kind == Spark::Seed)
        {
            Airflow current(f.p, clock);
            V drift = current.v * .216 + Z * (.14 + .37 * current.wave + .269 * sin(w));
            f.v += follow(4.1, dt) * (drift - f.v);
        }
        if (f.kind == Spark::Firefly)
            f.v *= exp(-1.78 * dt);
        if (f.kind == Spark::Haze && !f.wet)
        {
            V drifting = Airflow(f.p, clock).v * .46 + f.outward * (3.47 * sin(w)) + Z * (.21 + cos(w));
            f.v += follow(4.39, dt) * (drifting - f.v);
        }
        if (f.kind == Spark::Vapour)
        {
            double spin = .28 * sin(f.phase) + 14.386 * f.age;
            f.v += follow(5.87, dt) * (f.outward * (3.41 + 5.26 * cos(spin)) + Z * (2.61 + 6.67 * sin(spin)) +
                                       V(1.44, .893, .166) - f.v);
        }
        if (f.kind != Spark::Leaf && f.kind != Spark::Petal && f.kind != Spark::Crystal)
            f.p += f.v * dt;
        V offset = f.p - eye;
        double z = offset | view;
        if (z < .28 || z > 75)
            continue;
        if ((f.swirl < 1. || f.pressure > 0.) && f.p.Z < floorZ(f.p.X, f.p.Y) + .016)
            continue;
        if (f.kind == Spark::Drop && f.p.Z < water(f.p.X, f.p.Y) - .08)
            continue;
        double fade = smooth(1., .54, t) * smooth(.38, 1.39, z);
        if (wide > .0 && z < (sight | view))
        {
            // Leave a soft opening along the sightline in the far chase
            // camera. In a side view the wake is still at full strength.
            double separation = (sight ^ offset).Size() / FMath::Max(.01, offset.Size());
            double center = wide * smooth(1.83, .62, separation);
            if (f.kind == Spark::Haze || f.kind == Spark::Vapour)
                fade *= 1. - .869 * center;
            if (f.kind == Spark::Petal || f.kind == Spark::Leaf)
                fade *= 1. - .634 * center;
        }
        double r = f.size * fade;
        if (f.kind == Spark::Leaf || f.kind == Spark::Petal)
        {
            r = FMath::Min(r, (f.pressure > 0. ? .0231 : .0274) * z * fade);
            flake(eddies, oldXY, oldZ, f, past, elapsed, r);
        }
        else if (f.kind == Spark::Vapour)
        {
            double strength = smooth(.0, .135, t) * smooth(.967, .197, t) * smooth(.47, 1.68, z);
            double radius = f.size * (.571 + 3.87 * t);
            V along = (f.v - velocity).GetSafeNormal();
            V across = (along ^ offset).GetSafeNormal(1.e-12, up);
            V drift = (across ^ view).GetSafeNormal(1.e-12, right);
            sprite(fog, f.p, drift * radius * 2.18, across * radius, tint(f.color, 1., strength * f.color.A),
                   -view);
        }
        else if (f.kind == Spark::Haze)
        {
            double alpha = f.color.A * fade * (1. - t) * smooth(.73, 2.21, z);
            if (f.wet)
                alpha *= .636 + .369 * entry;
            double radius = f.size * (.67 + 1.64 * t);
            sprite(fog, f.p, right * radius * 1.36, up * radius, tint(f.color, 1, alpha), -view);
        }
        else if (f.kind == Spark::Drop || f.kind == Spark::Wind)
        {
            double length = f.kind == Spark::Wind ? 1.88 : (1. + .29 * sin(f.phase)) * (.026 + .063 * fast);
            if (f.kind == Spark::Drop)
                r = FMath::Min(r, z * .00418);
            V tangent = (f.v - velocity).GetSafeNormal();
            V u = tangent * length;
            V v = (tangent ^ offset).GetSafeNormal() * r;
            sprite(fog, f.p, u, v, tint(f.color, 1, f.color.A * fade), -view);
            if (f.kind == Spark::Drop && sin(f.phase * 7) > 0)
                sprite(glint, f.p, right * r * .86, up * r * .86, tint(f.color, 1, .59 * fade), -view);
        }
        else
        {
            double blink = .67 + .33 * cos(w * 2.1);
            double strength = fade * blink * smooth(.31, 2.85, z);
            r = FMath::Min(r, z * .00623);
            sprite(glint, f.p, right * r * 1.15, up * r * 1.15, tint(f.color, 1, f.color.A * strength), -view);
            sprite(glint, f.p, right * r * 4.25, up * r * 4.25, tint(f.color, 1, .102 * strength), -view);
            if (f.kind == Spark::Firefly && fast > .12)
            {
                // Short sun streak, foreshortened when viewed tail on.
                V glowTrail = (velocity - f.v) * .0037;
                glowTrail -= view * (glowTrail | view);
                V cross = (glowTrail ^ view).GetSafeNormal();
                double amount = fast * strength * smooth(.01, .089, glowTrail.Size());
                if (amount > .01)
                    sprite(glint, f.p - glowTrail * .66, glowTrail, cross * (.67 * r),
                           tint(f.color, 1, .679 * amount), -view);
            }
            if (blink > .89)
            {
                sprite(glint, f.p, right * r * 3.21, up * r * .31, tint(f.color, 1, .59 * strength), -view);
                sprite(glint, f.p, right * r * .29, up * r * 2.91, tint(f.color, 1, .57 * strength), -view);
            }
        }
    }
    Geo surfaceMist;
    sheets(surfaceMist, *this, eye, view);
    surfaceMist.upload(foam);
    if (eddies.i.IsEmpty())
        wake->ClearAllMeshSections();
    else
        wake->CreateMeshSection_LinearColor(0, eddies.p, eddies.i, eddies.n, eddies.uv, oldXY, oldZ, {}, eddies.c,
                                            {}, false, false);
    bloomWake.columns.draw(glint, fog, eye, view, clock);
    fog.upload(mist);
    glint.upload(stars);
}
