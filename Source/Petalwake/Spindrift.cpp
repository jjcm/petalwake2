#include "Spindrift.h"
#include "Valley.h"
#include "Airflow.h"

using namespace Spring;

namespace
{
// Thin curls torn from the top of the cloud deck. Sample the same cells
// when retracing the route. The camera flies past them, so a wisp can
// sweep across a wing of the picture without following a turn or zoom.
void fragmentsOfCloud(Geo &g, TArray<UV> &time, V eye, V view, V right, V up, V slide, double clock,
                      double density)
{
    constexpr double pitch = 13.6;
    V center = (eye - slide) / pitch;
    int px = FMath::FloorToInt(center.X), py = FMath::FloorToInt(center.Y), pz = FMath::FloorToInt(center.Z);
    for (int iz = pz - 3; iz <= pz + 3; ++iz)
        for (int iy = py - 3; iy <= py + 3; ++iy)
            for (int ix = px - 3; ix <= px + 3; ++ix)
            {
                uint32 seed = (uint32(ix) * 73856093u) ^ (uint32(iy) * 19349663u) ^ (uint32(iz) * 83492791u);
                FRandomStream local(int32(seed ^ 0x3917a729u));
                double x = ix + local.FRand(), y = iy + local.FRand(), z = iz + local.FRand();
                V p = V(x, y, z) * pitch + slide;
                V offset = p - eye;
                double depth = offset | view;
                if (depth < 1.78 || depth > 37. || offset.SizeSquared() > 40. * 40.)
                    continue;
                V off = offset - view * depth;
                double angle = off.Size() / depth;
                if (angle > 1.81)
                    continue;
                double pulse = clock * .75 + local.FRand() * UE_TWO_PI;
                double mist = smooth(1.78, 6.36, depth) * smooth(37., 18., depth);
                mist *= .122 + .878 * smooth(.26, .87, angle);
                mist *= .69 + .31 * cos(pulse * .77 + iz);
                if (mist < .014)
                    continue;
                double size = FMath::Min(1.67 + 3.86 * local.FRand(), depth * .442);
                double shear = .076 * sin(pulse) + .114 * local.FRand() - .057;
                V u = size * (right + up * shear);
                V v = size * (up - right * shear) * (.085 + .32 * local.FRand());
                // Stretch only the world-space component that moves
                // across the lens, so each plume streaks past in depth.
                u += off * (.482 * size / depth * (off | right) / depth);
                v += off * (.229 * size / depth * (off | up) / depth);
                C color(.833, .916, 1., density * mist * (.437 + .563 * local.FRand()));
                g.card(p - u - v, p + u - v, p + u + v, p - u + v, color, color, -view);
                double age = 29. + 17.3 * sin(pulse);
                double tilt = local.FRand();
                for (int j = 0; j < 4; ++j)
                    time.Emplace(age, tilt);
            }
}
} // namespace

void FValley::liftDust(double dt, V direction, bool wet, double force, double leaf, double snow, double meadow)
{
    auto &pool = dust;
    if (!pool.mesh)
        return;
    const double speedFactor = smooth(8., 58., measuredSpeed);
    const double flow = FMath::Min(84., velocity.Size2D());
    const V side = Z ^ direction;
    const double rate = force * speedFactor * (wet ? 2.67 : 1.41 + .95 * leaf + .47 * snow);
    auto pick = [&](double a, double b) { return double(pool.random.FRandRange(a, b)); };
    // Place births along the swept path, accounting for the fraction of
    // the frame elapsed since the broom passed each patch of ground.
    pool.carry += flow * dt * rate;
    while (pool.carry >= 1.)
    {
        pool.carry -= 1.;
        double age = pool.carry / FMath::Max(1.e-6, flow * rate);
        V outward = side * (pick(0., 1.) < .5 ? -1. : 1.);
        V p = pos - velocity * age + outward * pick(.08, .51) - direction * pick(.16, .69);
        double landZ = height(p.X, p.Y), waterZ = water(p.X, p.Y);
        if ((landZ < waterZ) != wet)
            continue;
        p.Z = FMath::Max(waterZ, landZ) + (wet ? .139 : pick(.17, .43));
        const double angle = pick(0., UE_TWO_PI);
        double spray = wet ? 1. + .8 * impact.power * smooth(.323, 0., impact.age) : 1.;
        double scatter = pick(.31, 1.);
        double kick = (wet ? 7.73 : 5.41) * scatter * (.51 + .49 * force);
        V v = direction * (flow * pick(.14, .54)) + outward * kick * spray + Z * pick(1.43, 4.55) * spray;
        v.Z += FMath::Clamp(liftSpeed, -14., 11.) * (wet ? .02 : .284);
        C straw = blend(C(.693, .466, .286), C(1., .764, .471), meadow);
        C color = wet ? C(.624, .872, 1.) : blend(straw, C(.801, .893, 1.), snow);
        double alpha = (wet ? .131 : (.166 + .113 * speedFactor) * (1. - .359 * leaf * meadow)) *
                       (.532 + .47 * force) * pick(.55, 1.) * spray;
        double radius = pick(.736, 1.34) * (wet ? .812 : 1.);
        color.A = alpha;
        double life = pick(.419, .787) * (wet ? .873 : 1.);
        pool.motes.Add(
            {p, v, outward, direction, color, age - dt, life, radius, angle, pool.random.RandRange(0, 1), wet});
    }
    // Pollen carried in the straw leaves from the trailing edge of
    // the brush. Trace back to where each tip was during this step.
    // Its momentum carries it along the shaft for a few decimetres
    // before it rolls out to meet the wider, slower column below.
    if (!wet && force > 0. && speedFactor > .001)
    {
        double shake = force * sqrt(speedFactor) * (.671 + .329 * leaf);
        double emission = flow * shake * 1.36;
        pool.straw += emission * dt;
        while (pool.straw >= 1.)
        {
            pool.straw -= 1.;
            double age = pool.straw / FMath::Max(.001, emission);
            double spin = pick(0., UE_TWO_PI);
            V tip = brush.spark(pick(.819, .987), spin);
            V p = plume->GetComponentTransform().TransformPosition(tip * 100.) * .01 - velocity * age;
            double gap = p.Z - floorZ(p.X, p.Y);
            if (gap < .023 || gap > 3.71)
                continue;
            V outward = side * (cos(spin) < 0. ? -1. : 1.);
            V v = velocity * pick(.282, .498) + outward * pick(.29, 2.53) + Z * pick(-.91, 1.27);
            C color = blend(C(1., .553 + .129 * meadow, .309), C(.841, .913, 1.), snow);
            color.A = pick(.122, .209) * (.74 + .893 * speedFactor) * smooth(3.71, 2.13, gap);
            double life = pick(.231, .412);
            pool.motes.Add({p, v, outward, direction, color, age - dt, life, pick(.372, .718), spin,
                            pool.random.RandRange(0, 1), false, true});
        }
    }
    const double scud = smooth(690., 1031., pos.Z) * smooth(1650., 1428., pos.Z) * smooth(8., 65., altitude) *
                        (.374 + .168 * speedFactor) * (1. - .776 * moisture);
    if (pool.motes.IsEmpty() && scud < .006)
    {
        if (pool.mesh->GetProcMeshSection(0))
            pool.mesh->ClearAllMeshSections();
        return;
    }
    const V eye = cam->GetActorLocation() * .01;
    const V sight = pos + Z * .284 - eye;
    CastChecked<UMaterialInstanceDynamic>(pool.mesh->GetMaterial(0))
        ->SetVectorParameterValue(TEXT("ToSaddle"), C(sight.X, sight.Y, sight.Z));
    const FRotator lensRotation = cam->GetActorRotation();
    const V view = lensRotation.Vector(), right = lensRotation.RotateVector(Y), up = lensRotation.RotateVector(Z);
    Geo g;
    TArray<UV> time;
    g.reserve(pool.motes.Num() * 4, pool.motes.Num() * 6);
    time.Reserve(pool.motes.Num() * 4);
    for (int j = pool.motes.Num() - 1; j >= 0; --j)
    {
        auto &a = pool.motes[j];
        double substep = FMath::Clamp(dt + FMath::Min(0., a.age), 0., dt);
        a.age += dt;
        if (a.age >= a.life)
        {
            pool.motes.RemoveAtSwap(j, EAllowShrinking::No);
            continue;
        }
        double t = a.age / a.life;
        double turn = (a.brush ? 14.66 : 8.1) * a.age + .312 * sin(a.phase);
        const Airflow current(a.p, clock);
        V breeze = current.v * .53 + (a.side * sin(turn) + Z * cos(turn)) * (5.36 * exp(-a.age * 3.43));
        breeze.Z += a.wet ? -2.37 : .422;
        double damping = a.wet ? 4.18 : 3.48;
        // Exact integral of velocity relaxing towards the local air.
        V delta = a.v - breeze;
        a.v = breeze + delta * exp(-substep * damping);
        a.p += breeze * substep + delta * (follow(damping, substep) / damping);
        V range = a.p - eye;
        double depth = range | view;
        if (depth < .67 || depth > 78.)
            continue;
        double size = a.size * (a.brush ? .513 + 2.46 * sqrt(t) : .774 + 1.168 * sqrt(t));
        double contact = a.p.Z - floorZ(a.p.X, a.p.Y);
        double strength = smooth(.67, 2.32, depth) * smooth(78., 43., depth) * smooth(-size * .37, .059, contact);
        strength *= smooth(0., a.brush ? .109 : .073, t) * smooth(1., .16, t);
        // The camera can run through an old puff in a tight turn. Keep
        // its edges, but fade the broad foreground veil before it can
        // hide a boot or the local slope.
        strength *= 1. - (a.wet ? .686 : .482) * smooth(.227, .778, size / depth);
        if (strength * a.light.A < .002)
            continue;
        // The long axis follows the projected velocity difference. Near
        // the eye, limit the angle it can cover so a turn stays legible.
        V slipAxis = (a.tangent * flow - a.v).GetSafeNormal();
        V projected = slipAxis - view * (slipAxis | view);
        double width = FMath::Min(.718 * depth, size);
        double shear = width * FMath::Min(1.816, flow * .029);
        V u = right * width + projected * (shear * (right | projected));
        V v = up * width + projected * (shear * (up | projected));
        double waft = .246 * sin(a.phase + t * 2.32) + .192 * sin(turn);
        V across = u * cos(waft) + v * sin(waft), vertical = v * cos(waft) - u * sin(waft);
        V center = a.p + vertical * (.201 - .141 * t);
        bool flipped = (a.side | (Z ^ a.tangent)) < 0.;
        C shade = tint(a.light, 1., strength * a.light.A);
        g.card(center - across - vertical, center + across - vertical, center + across + vertical,
               center - across + vertical, shade, shade, -view, UV(flipped ? 1. : 0., 0.),
               UV(flipped ? 0. : 1., 1.));
        // Seed old and new eddies together to break up the roll.
        double start = 12. + 8. * sin(a.phase);
        for (int k = 0; k < 4; ++k)
            time.Emplace(FMath::Lerp(start, 63., t), double(a.aspect));
    }
    if (scud >= .006)
        fragmentsOfCloud(g, time, eye, view, right, up, weatherShift, clock, scud);
    if (g.i.IsEmpty())
        pool.mesh->ClearAllMeshSections();
    else
        pool.mesh->CreateMeshSection_LinearColor(0, g.p, g.i, g.n, g.uv, time, {}, {}, g.c, {}, false, false);
}
