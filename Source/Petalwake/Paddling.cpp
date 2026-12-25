#include "Valley.h"
#include "Components/StaticMeshComponent.h"

namespace
{
using namespace Spring;

const V Pool(138.14, 182.13, 38.85);

V loop(double a)
{
    return Pool + V(5.936 * sin(a), 3.286 * cos(a) + .389 * sin(2. * a), 0.);
}

// For this sheltered pool the sea displacement is zero. Evaluate the
// capillary term of swell.ush at the vertices, then interpolate over
// *the actual triangle* rather than through a two-metre ripple. A crest
// is only a few cm but still substantial compared to a duckling.
double surfaceAt(const Terrain &map, V place, double time)
{
    constexpr int spacing = Terrain::Grid;
    int a = spacing * FMath::FloorToInt(place.X / spacing), b = spacing * FMath::FloorToInt(place.Y / spacing);
    auto sample = [&](int x, int y) {
        const auto &pt = map.grid(x, y);
        double depth = (int(pt.Surface) - int(pt.Bed)) * .025 + 96.;
        double height = .029 * sin(.63 * x + .54 * y - time * 3.4) * smooth(.115, .57, (3. + depth) / 24.);
        return pt.Surface * .025 + height;
    };
    double x = (place.X - a) / spacing, y = (place.Y - b) / spacing;
    double low = sample(a, b), high = sample(a + spacing, b + spacing);
    return x > y ? low * (1. - x) + high * y + sample(a + spacing, b) * (x - y)
                 : low * (1. - y) + high * x + sample(a, b + spacing) * (y - x);
}

// Project the courier a short time ahead. Approaching at walking pace
// only gets a glance. A fast low pass sends the family towards shelter.
double passing(const FValley &valley, const Paddler &hen, V &retreat)
{
    if (!valley.pilot->IsVisible() || V::DistSquared(valley.pos, hen.at) > 41. * 41.)
        return .0;
    V relative = valley.velocity - hen.flow;
    V ahead = hen.at - valley.pos;
    double closing = FMath::Clamp((ahead | relative) / FMath::Max(.01, relative.SizeSquared()), .0, .55);
    V gap = ahead - relative * closing;
    double strength = smooth(7.24, 1.229, gap.Size()) * smooth(6.43, .819, fabs(gap.Z)) *
                      smooth(2.42, 12.32, valley.velocity.Size());
    if (strength > .037)
    {
        V path = relative.GetSafeNormal2D();
        V side = Z ^ path;
        if ((side | gap) < .0)
            side = -side;
        if (strength > .191 && (side | retreat) < -.43 && (side | gap) < .76)
            side = -side;
        retreat = (side + (Pool - hen.at) * .139 - path * .128).GetSafeNormal2D();
    }
    return strength;
}

void distanceMarks(Brood &brood, V lead)
{
    // Record travelled distance, not the number of displayed frames.
    // Stopping to feed doesn't cause the chicks to pile into the mother.
    if (V::DistSquared2D(lead, brood.course[0]) > .027 * .027)
    {
        brood.course.Insert(lead, 0);
        if (brood.course.Num() > 87)
            brood.course.Pop(EAllowShrinking::No);
    }
}

V trail(const Brood &brood, V head, double behind, V &forward)
{
    for (V point : brood.course)
    {
        double distance = V::Dist2D(head, point);
        if (distance > .00001)
        {
            forward = (head - point).GetSafeNormal2D();
            if (distance >= behind)
                return head - forward * behind;
            behind -= distance;
        }
        head = point;
    }
    return head - forward * behind;
}

double feed(double time, int i)
{
    double phase = FMath::Fmod(time + 3.98 * i, 7.327 + .389 * i);
    double bite = smooth(2.09, 2.542, phase) * smooth(3.062, 2.681, phase);
    double draw = smooth(3.38, 3.687, phase) * smooth(4.06, 3.733, phase);
    return bite + .63 * draw;
}

void school(Brood &brood, double dt)
{
    auto &hen = brood.family[0];
    brood.age += dt;
    double age = brood.age;
    double feeding = smooth(1.712, 2.326, FMath::Fmod(age, 7.327)) * smooth(4.4, 3.739, FMath::Fmod(age, 7.327));
    brood.lap += dt * (.136 + .026 * sin(1.13 * age) - .097 * feeding) * (1. - .44 * brood.alarm);
    V to = loop(brood.lap) - hen.at;
    V along = (loop(brood.lap + .016) - loop(brood.lap - .016)) * (.5 / .016);
    V ref = along * (.136 + .026 * sin(1.13 * age) - .097 * feeding) + to * 1.355;
    V seek = ref.GetClampedToMaxSize(1.137);
    seek = FMath::Lerp(seek, brood.away * 2.476, brood.alarm);
    distanceMarks(brood, hen.at);

    // Aim at the point on the wake that each chick can reach, with a
    // little exploration either side. An occupied spot is repulsive.
    // Evaluate all five in the same pose before integrating any of them.
    V desired[Brood::Count];
    desired[0] = seek;
    for (int i = 1; i < Brood::Count; i++)
    {
        const auto &bird = brood.family[i];
        double lag = .474 + .275 * (i - 1) + .034 * sin(age * 1.728 + i * 2.);
        V dir = flat(hen.yaw);
        V target = trail(brood, hen.at, lag, dir);
        V apart = Z ^ dir;
        double drift = ((i % 2 ? .067 : -.087) + .169 * sin(age * (1.221 + .087 * i) + 2.287 * i) +
                        .063 * sin(3.189 * age + i));
        target += apart * drift * (1. - brood.alarm * .751);
        V correct = (target - bird.at) * 4.871;
        correct.Z = 0.;
        V draft = dir * hen.flow.Size2D();
        double reach = V::Dist2D(hen.at, bird.at);
        V shelter = (hen.at - bird.at).GetSafeNormal2D() * 2.123;
        V want = FMath::Lerp(draft + correct, shelter, smooth(1.92, 2.74, reach));
        desired[i] = want.GetClampedToMaxSize(1.743 + 1.136 * brood.alarm);
        for (int j = 0; j < Brood::Count; j++)
        {
            if (j == i)
                continue;
            V delta = bird.at - brood.family[j].at;
            V closing = bird.flow - brood.family[j].flow;
            V pending = delta + closing * .121;
            double radius = j ? .234 : .447;
            V normal = pending.GetSafeNormal2D();
            desired[i] += normal * (1.5 * smooth(radius + .071, radius - .014, pending.Size2D()));
        }
    }
    for (int i = 0; i < Brood::Count; i++)
    {
        auto &bird = brood.family[i];
        V &spot = bird.at;
        V pump = desired[i];
        // Keep to the cove, well away from the keel and pilings.
        pump.Y -= smooth(185.926, 186.785, spot.Y) * 3.128;
        pump.Y += smooth(178.649, 177.376, spot.Y) * 2.874;
        pump.X -= smooth(144.964, 146.137, spot.X) * 2.926;
        pump.X += smooth(131.273, 129.178, spot.X) * 2.93;
        double desiredYaw = pump.SizeSquared2D() > .0018 ? atan2(pump.Y, pump.X) : bird.yaw;
        double rate = i ? 6.811 : 3.988;
        double yawStep = FMath::UnwindRadians(desiredYaw - bird.yaw) * follow(i ? 11.7 : 6.568, dt);
        bird.yaw = FMath::UnwindRadians(bird.yaw + FMath::Clamp(yawStep, -rate * dt, rate * dt));
        V front = flat(bird.yaw);
        V stroke = front * FMath::Max(.0, (pump | front));
        V accel = (stroke - bird.flow) * (i ? 9.87 : 5.292);
        bird.flow += accel.GetClampedToMaxSize(i ? 9.722 : 5.421) * dt;
        spot += bird.flow * dt;
        bird.stroke = FMath::Fmod(bird.stroke + (i ? 14.64 : 6.75) * dt * (.47 + bird.flow.Size2D()), UE_TWO_PI);
        // The ducklings look towards the mother on the inside of a bend.
        // The leading bird looks back over each shoulder between sips.
        double interest = .483 * sin(age * 1.572 + 2.47 * i) + .177 * sin(age * 4.223 + .876 * i);
        if (i)
            interest += .413 * ((hen.at - spot).GetSafeNormal2D() | (Z ^ front));
        else
            interest += .657 * smooth(.51, .958, cos(.767 * age + .547));
        double beak = feed(age, i) * (1. - .879 * brood.alarm);
        spring(bird.dip, bird.nod, beak, i ? 22.17 : 16.24, dt);
        spring(bird.gaze, bird.turn, interest * (1. - .82 * beak), i ? 14.541 : 8.782, dt);
    }
    // Enforce a small wet footprint after a sharp evasive turn, rather
    // than teleporting a trailing bird to a free slot in the line.
    for (int k = 0; k < 3; k++)
        for (int i = 1; i < Brood::Count; i++)
            for (int j = 0; j < i; j++)
            {
                auto &p = brood.family[i];
                auto &q = brood.family[j];
                V axis = (p.at - q.at).GetSafeNormal2D();
                double span = (j ? .087 * q.size : .286) + .088 * p.size;
                double overlap = span - V::Dist2D(p.at, q.at);
                if (overlap <= .0)
                    continue;
                double weight = j ? .5 : 1.;
                p.at += axis * (weight * overlap);
                q.at -= axis * ((1. - weight) * overlap);
                double inflow = FMath::Min(.0, (p.flow - q.flow) | axis);
                p.flow -= axis * (weight * inflow);
                q.flow += axis * ((1. - weight) * inflow);
            }
}

void parameter(Paddler &bird, FName label, FName previous, C &stored, C value, bool reset)
{
    bird.down->SetVectorParameterValue(previous, reset ? value : stored);
    bird.down->SetVectorParameterValue(label, value);
    stored = value;
}
} // namespace
void Brood::paddle(FValley &valley, double dt)
{
    static const FName route[] = {TEXT("Hen"), TEXT("Chick1"), TEXT("Chick2"), TEXT("Chick3"), TEXT("Chick4")};
    static const FName position[] = {TEXT("HenFlow"), TEXT("Young1"), TEXT("Young2"), TEXT("Young3"),
                                     TEXT("Young4")};
    static const bool measure = FParse::Param(FCommandLine::Get(), TEXT("BroodProbe"));
    const V camera = valley.cam->GetActorLocation() * .01;
    if (V::DistSquared(camera, Pool) > FMath::Square(near ? 151. : 138.))
    {
        if (near)
        {
            for (auto &bird : family)
                bird.mesh->SetVisibility(false);
            valley.tide->SetVectorParameterValue(route[0], C::Black);
        }
        near = false;
        return;
    }
    const bool begin = !near;
    if (begin)
    {
        near = true;
        age = alarm = lap = .0;
        away = -Y;
        V initial = loop(.0);
        V heading = (loop(.01) - loop(-.01)).GetSafeNormal2D();
        course.Reset(90);
        for (int k = 0; k < 81; k++)
            course.Add(initial - heading * (.035 * k));
        for (int i = 0; i < Count; i++)
        {
            auto &bird = family[i];
            bird.at = initial;
            if (i)
                bird.at += -heading * (.474 + .275 * (i - 1)) + (Z ^ heading) * (i % 2 ? .057 : -.097);
            bird.flow = heading * .791;
            bird.yaw = atan2(heading.Y, heading.X);
            bird.gaze = bird.dip = bird.turn = bird.nod = 0.;
            bird.stroke = 1.884 * i;
            bird.mesh->SetVisibility(true);
        }
    }
    // At this scale a duckling can be on the screen for a few
    // seconds before normal streaming chooses to resolve its eye.
    // All four chicks share their maps. Stop requesting them on exit.
    if (V::DistSquared(camera, Pool) < 38. * 38. && (begin || FMath::Fmod(age + .01, .721) < dt + .001))
        for (int i = 0; i < 2; i++)
            family[i].mesh->PrestreamTextures(1.67f, true);
    double alert = passing(valley, family[0], away);
    alarm = FMath::Lerp(alarm, alert, follow(alert > alarm ? 13.521 : 1.763, dt));
    int steps = FMath::Clamp(FMath::CeilToInt(dt * 120.), 1, 24);
    for (int k = 0; k < steps; ++k)
        school(*this, dt / steps);
    for (int i = 0; i < Count; i++)
    {
        auto &bird = family[i];
        V front = flat(bird.yaw);
        double speed = bird.flow.Size2D();
        double roll = .027 * sin(bird.stroke + .71) * (.32 + FMath::Min(speed, 1.448));
        double pitch = .026 * sin(bird.stroke * 2.) + .038 * (speed - .52) - bird.dip * (i ? .253 : .362);
        FRotator pose(FMath::RadiansToDegrees(pitch), FMath::RadiansToDegrees(bird.yaw),
                      FMath::RadiansToDegrees(roll));
        double nodding = .068 * sin(age * 2.726 + 2.33 * i) - bird.dip * (i ? .554 : .849) +
                         .031 * sin(bird.stroke * 2. + .63);
        double twitch = smooth(.572, .91, cos(age * 2.417 + i * 1.536));
        double flick = .041 * sin(bird.stroke) + twitch * .237 * sin(age * 19.56 + 2.778 * i);
        double level = surfaceAt(valley, bird.at, valley.clock);
        double immersion = (i ? .0387 : .0926) * bird.size;
        double heave = (i ? .0024 : .00472) * sin(bird.stroke * 2. + .638) + immersion * .223 * bird.dip;
        bird.at.Z = level;
        V sole = bird.at - pose.RotateVector(Z * immersion) + Z * heave;
        bird.mesh->SetWorldTransform(FTransform(pose.Quaternion(), sole * 100., V(bird.size)));
        parameter(bird, TEXT("Glide"), TEXT("OldGlide"), bird.glide, C(pitch, roll, 0.), begin);
        parameter(bird, TEXT("Look"), TEXT("OldLook"), bird.look, C(bird.gaze, nodding, flick), begin);
        parameter(bird, TEXT("Facing"), TEXT("OldFacing"), bird.facing,
                  C(bird.size * front.X, bird.size * front.Y, bird.size), begin);
        valley.tide->SetVectorParameterValue(route[i], C(bird.at.X, bird.at.Y, bird.size));
        valley.tide->SetVectorParameterValue(position[i], C(front.X, front.Y, speed));
        if (measure)
        {
            if (trace.IsEmpty())
                trace = TEXT(
                    "frame,take,bird,age,x,y,z,speed,yaw,pitch,roll,look,dip,alarm,scale,belly,level,depth\n");
            trace.Appendf(
                TEXT("%d,%d,%d,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f\n"),
                valley.frame, valley.take, i, age, bird.at.X, bird.at.Y, bird.at.Z, speed, bird.yaw, pitch, roll,
                bird.gaze, bird.dip, alarm, bird.size, sole.Z, level,
                level - valley.height(bird.at.X, bird.at.Y));
        }
    }
}
