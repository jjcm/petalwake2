#include "Doorstep.h"
#include "Valley.h"

using namespace Spring;

void Kitten::cast(FValley &valley)
{
    load(valley, TEXT("Pip"), false);
    if (!valley.simulationOnly)
    {
        visitor.wings = valley.make(TEXT("Tailor"), false);
        visitor.wings->SetVisibility(false);
    }
    hips = bone(TEXT("hips"));
    head = bone(TEXT("head"));
    neck = bone(TEXT("neck1"));
    chest = bone(TEXT("chest"));
    breast = bone(TEXT("neck_02"));
    nape = bone(TEXT("neck2"));
    back = bone(TEXT("spine_06"));
    vertebra[0] = bone(TEXT("root"));
    vertebra[1] = bone(TEXT("spine_03"));
    vertebra[2] = bone(TEXT("spine_04"));
    vertebra[3] = bone(TEXT("spine_05"));
    ear[0] = bone(TEXT("FlickA"));
    ear[1] = bone(TEXT("FlickB"));
    lid = bone(TEXT("SoftLid"));
    const TCHAR *names[] = {TEXT("tail_01"), TEXT("tail_02"), TEXT("tail1"),  TEXT("tail3"),
                            TEXT("tail4"),   TEXT("tail_06"), TEXT("tail_07")};
    for (int i = 0; i < 7; ++i)
        tail[i] = bone(names[i]);
    for (int i = 0; i < 4; ++i)
    {
        FString prefix = i < 2 ? TEXT("front") : TEXT("rear");
        FString suffix = (i & 1) ? TEXT("_R") : TEXT("_L");
        auto part = [&](const TCHAR *piece) { return bone(FName(*(prefix + piece + suffix))); };
        paw[i] = part(TEXT("Foot"));
        knee[i] = part(TEXT("Lwr"));
        ankle[i] = part(TEXT("Horselink"));
        upper[i] = i ? part(TEXT("Upr")) : bone(TEXT("clavicle_L"));
    }
    // The imported kitten is posed looking out of a three-quarter view.
    // Recover the long axis from its spine and centre over the four paws.
    V line = rest(chest) - rest(hips);
    FQuat aligned(Z, -atan2(line.Y, line.X));
    V centre = V::ZeroVector;
    for (int i : paw)
        centre += rest(i) * .25;
    centre.Z = 0.;
    for (auto &b : joints)
    {
        b.rest = aligned.RotateVector(b.rest - centre);
        b.frame = aligned * b.frame;
    }
    // The muzzle points to one side in the original pose. The bridge
    // of the nose is just inside that line, about seven degrees back.
    turnToFront = -(rest(bone(TEXT("head_04"))) - rest(head)).Rotation().Yaw * .91;
    show(false);
}

void Kitten::home(const Porch &porch)
{
    // Spawn in a comfortable position looking up at the courier.
    // Starting outside the follow radius sends Pip off in a trot and
    // straight into a sharp turn on the first displayed frames.
    pos = porch.at({-2.158, -.991, .006});
    speed = V::ZeroVector;
    yaw = (porch.at({-2.42, -.069, .0}) - pos).Rotation().Yaw;
    boarding = gait = scurry = gaze = look = pressure = sway = airTime = 0.;
    leanRate = middleBend = tipBend = .0;
    play = Pastime();
    visitor.aloft = false;
    if (visitor.wings)
        visitor.wings->SetVisibility(false);
    for (auto &plant : pawPlan)
        plant = PawStep();
    arrival = 1.;
    hop = 1.;
    petTime = 5.;
    invitation = pawGame = false;
    blocked = 0.;
    ready = true;
    aboard = false;
}

bool Kitten::canPet(const FValley &v) const
{
    if (!ready || aboard || !v.door.ready() || hop < 1. || petTime < 2.581 || v.door.walk > .287)
        return false;
    V feet = v.pos - Z * Doorstep::HipHeight;
    double distance = V::Dist2D(feet, pos);
    if (fabs(feet.Z - pos.Z) > .248 || distance > 1.81 || distance < .277)
        return false;
    V delta = (pos - feet).GetSafeNormal2D();
    V spot = feet + delta * (offersPaw() ? .761 : .557);
    if (v.door.deck && !v.door.porch.path(feet, pos, .107))
        return false;
    return v.door.clear(v, spot, .126, v.door.deck) && fabs(v.door.footHeight(v, spot) - feet.Z) < .166;
}

void Kitten::strokeStart(FValley &v)
{
    // Face a little to Pip's left so the right hand is free.
    pawGame = offersPaw();
    invitation = !pawGame;
    gameClock = .0;
    petYaw = FRotator::NormalizeAxis((pos - v.pos).Rotation().Yaw - (pawGame ? 21.8 : 11.8));
    petTime = 0.;
    v.hintTime = 0.;
    v.legend = false;
    v.audio.foley.call(.235, .961);
    v.audio.foley.purr = -.576;
}

void Kitten::leapOff(const FValley &v, V goal, bool crossing)
{
    // Record a landing point at launch. A kitten can spring clear of a
    // fall but shouldn't be pulled sideways by a tumbling rider.
    const auto &door = v.door;
    V start = crossing ? pos : door.releaseAt;
    V travel = goal - start;
    travel.Z = .0;
    V end = start + travel.GetClampedToMaxSize(crossing ? 2.417 : 3.079);
    if (!door.clear(v, end, .127, door.deck))
    {
        end = door.slide(v, start, end - start, .122);
        if (crossing && !door.deck)
        {
            // A chip of steep rock can occupy the intended landing.
            // Sliding to its foot and jumping in place won't clear it.
            // Look for a paw-sized shelf beyond it or to either side.
            const V out = travel.GetSafeNormal2D(1.e-9, X);
            double best = V::Dist2D(goal, end);
            for (double angle : {.0, 18., -18., 36., -36., 59., -59.})
            {
                const V heading = out.RotateAngleAxis(angle, Z);
                for (double step : {2.54, 2.97, 3.44, 1.92, 1.32, .87})
                {
                    V shelf = start + heading * step;
                    double cost = V::Dist2D(goal, shelf) + .087 * step;
                    if (cost >= best || !door.clear(v, shelf, .159, false) ||
                        V::DistSquared2D(shelf, v.pos) < .73 * .73)
                        continue;
                    const double rise = door.footHeight(v, shelf) - start.Z;
                    if (rise > .76 || rise < -2.1)
                        continue;
                    best = cost;
                    end = shelf;
                }
            }
        }
    }
    const bool cliff = door.collision.hit && !crossing;
    if (cliff)
    {
        // The only walkable spot on a narrow ledge is sometimes
        // directly underneath Lark. Search around the *path* of her
        // fall as well as her final position. Favour a short spring
        // to the shoulder nearest the pad and a level run back.
        const V rest = door.collision.rest;
        const V out = (goal - start).GetSafeNormal2D(1.e-9, X);
        const V toward = (pos - start).GetSafeNormal2D(1.e-9, out);
        const double rock = door.footHeight(v, rest);
        V target = rest;
        double best = 1.e6;
        auto consider = [&](V p) {
            const double distance = V::Dist2D(p, rest);
            if (distance > 4.843 || !door.clear(v, p, .164, false))
                return;
            const double grade = fabs(door.footHeight(v, p) - rock);
            const double space = FMath::Max(.0, 1.67 - distance);
            const V flight = (p - rest).GetSafeNormal2D(1.e-8, toward);
            double cost = 19.4 * space * space + .89 * grade + .26 * fabs(distance - 1.81)
                        + .167 * V::Dist2D(p, end) + .37 * (1. - (toward | flight))
                        + 2.4 * FMath::Max(.0, grade - .9);
            for (double t : {.263, .531, .823})
            {
                const V jump = FMath::Lerp(pos, p, t);
                const V rider = FMath::Lerp(start, rest, t);
                cost += 3.17 * smooth(.91, .314, V::Dist2D(jump, rider));
            }
            if (cost < best)
            {
                target = p;
                best = cost;
            }
        };
        consider(end);
        for (double radius : {1.82, 2.197, 1.393, 2.87, 3.66, 1.046})
            for (int j = 0; j < 24; ++j)
                consider(rest + out.RotateAngleAxis(15. * j, Z) * radius);
        end = target;
    }
    landing = end;
    landing.Z = door.footHeight(v, end) + .006;
    origin = pos;
    hop = blocked = 0.;
    speed = V::ZeroVector;
    constexpr double gravity = 13.81;
    double velocity = crossing ? 4.24 : 1.791 + 2.692 * door.intensity;
    double drop = origin.Z - landing.Z;
    duration = FMath::Clamp(
        (velocity + sqrt(FMath::Max(.0, velocity * velocity + 2. * gravity * drop))) / gravity, .359, .924);
    if (cliff)
    {
        const double down = sqrt(FMath::Max(.0, 2. * drop / gravity));
        const double across = V::Dist2D(origin, landing) / 13.;
        duration = FMath::Max3(duration, down + .233, across);
    }
    dodge = V::ZeroVector;
    if (cliff)
    {
        // Jump beside the fall line rather than through the rider's
        // roll. Crosswind carries the lateral impulse back towards
        // the chosen foothold as the kitten comes down.
        const V path = door.collision.rest - start;
        const V tangent = (Z ^ path).GetSafeNormal2D(1.e-7, Y);
        const double a = (origin - start) | tangent;
        const double b = (landing - door.collision.rest) | tangent;
        const double side = a + .48 * b >= .0 ? 1. : -1.;
        const double cross = smooth(1.466, .18, fabs(.47 * a + .53 * b));
        const double scale = smooth(3.21, 8.54, path.Size2D());
        dodge = tangent * (side * scale * (.61 + cross) * FMath::Min(1.48, duration * 1.04));
    }
    arch = FMath::Min(.5 * gravity * duration * duration, FMath::Max(6.31, drop + 4.91 * duration));
    // When a sloping bank flips the handle up, jump clear before
    // tucking the rear paws. Keep both takeoff and landing fixed.
    if (cliff)
    {
        // On a drop to the next ledge the pad can rise through the
        // jump as the loose brush springs back off the rock. Add an
        // upward impulse at takeoff even for a near-vertical wall.
        const double rebound = 2.23 * smooth(.91, .58, door.collision.normal.Z);
        arch += (rebound + 1.54 * duration) * smooth(2.07, 3.92, drop) +
                (.81 + 1.17 * smooth(3.7, 1.43, drop)) * duration;
    }
}

void Kitten::update(FValley &v, double dt)
{
    const Doorstep &d = v.door;
    bool visible = d.orders.active && v.pilot->IsVisible();
    if (!v.simulationOnly)
        show(visible);
    if (!v.simulationOnly && pad->IsVisible() != visible)
        pad->SetVisibility(visible);
    if (!visible)
    {
        if (visitor.aloft && visitor.wings)
        {
            visitor.wings->SetVisibility(false);
            visitor.aloft = false;
        }
        return;
    }
    const double t = v.clock;
    // Wait for the brush to turn before springing for the departing pad.
    bool climb = d.flying() || (d.mode == Travel::Mount && d.boardingClock >= d.unwind);
    bool leave = d.mode == Travel::Leap || d.mode == Travel::Tumble;
    V forward = forwardOf(d.flying() ? v.yaw : d.bodyYaw);
    V right = Z ^ forward;
    V spot = v.pos - right * .782 - forward * .46;
    if (d.deck)
    {
        V p = d.porch.local(v.pos);
        V trail = V(-.421, -.913, .0);
        if (p.Y > 1.09)
        {
            // Stay close to the courier's heels through the doors.
            // Once inside, choose the free side of a piece of furniture.
            trail = FMath::Lerp(trail, V(.0, -.926, .0), smooth(1.09, 2.34, p.Y));
            V behind = FRotator(0., d.bodyYaw - d.porch.heading, 0.).RotateVector({-.759, -.661, .0});
            trail = FMath::Lerp(trail, behind, smooth(3.042, 4.317, p.Y));
        }
        spot = v.pos;
        for (double angle : {.0, 46., -46., 89., -89., 137., -137., 180.})
        {
            V target = p + trail.RotateAngleAxis(angle, Z);
            target.X = FMath::Clamp(target.X, -4.797, 4.694);
            target.Y = FMath::Clamp(target.Y, -2.107, 8.82);
            V foot = d.porch.at(target);
            if (!d.clear(v, foot, .185, true) || !d.porch.path(v.pos, foot, .126))
                continue;
            spot = foot;
            break;
        }
        if (ready && !climb)
            spot = d.porch.companion(pos, spot);
    }
    const bool called = petTime < 1.938;
    if (aboard || (!called && V::Dist2D(pos, v.pos) > 1.81))
        invitation = false;
    if (called)
    {
        V toward = forwardOf(petYaw);
        spot = v.pos + toward * (pawGame ? .707 : .544) + (Z ^ toward) * (pawGame ? .283 : .114);
    }
    const FTransform &spar = v.pilot->GetComponentTransform();
    FQuat seat = spar.GetRotation();
    V ride = spar.TransformPosition(saddle() * 100.) * .01;
    if (!ready)
    {
        pos = climb ? ride : spot;
        pos.Z = climb ? ride.Z : d.footHeight(v, pos);
        yaw = v.yaw;
        aboard = climb || leave;
        boarding = aboard ? 1. : 0.;
        gait = scurry = gaze = look = sway = 0.;
        leanRate = middleBend = tipBend = .0;
        play = Pastime();
        visitor.aloft = false;
        if (visitor.wings)
            visitor.wings->SetVisibility(false);
        for (auto &plant : pawPlan)
            plant = PawStep();
        pressure = climb ? smooth(4., 39., v.speed) : 0.;
        airTime = climb ? 3. : .0;
        arrival = 1.;
        ready = true;
        hop = 1.;
        speed = V::ZeroVector;
    }
    double jumpStep = dt;
    if (climb != aboard)
    {
        aboard = climb;
        hop = 0.;
        speed = V::ZeroVector;
        origin = pos;
        if (climb)
        {
            // Decide which side to pass before Pip turns in the air. Her
            // head reaches the shaft first. When her paws straddle it,
            // jumping towards the rider can carry her face through it.
            const V lateral = Z ^ forwardOf(d.onLaunch.Yaw);
            const double feet = (origin - d.mountStart) | lateral;
            const double brow = feet + .171 * (forwardOf(yaw) | lateral);
            const double away = (origin - d.releaseAt) | lateral;
            const double side = fabs(feet) > .206 ? feet : fabs(brow) > .085 ? brow : away;
            launchArc = FMath::Sign(side) * .448 * smooth(.536, .101, fabs(feet));
        }
        else
        {
            // The last rendered pad can be more than a metre behind
            // the release point in a sprint. Launch at the instant
            // the rider lets go, including the final sub-frame of travel.
            pos = d.releaseAt + Z * (.048 * sin(v.clock * 2.)) + d.onLaunch.RotateVector(saddle());
            jumpStep = FMath::Clamp(d.age, .0, dt);
            // Lark kicks to one side even for a quiet step down.
            // Aim for the other side of her track and trail the saddle
            // so Pip doesn't dive through the descending skirt.
            V sideLeap = right * (-d.rollSide * (1.734 + .247 * d.intensity));
            V trail = v.pos - forward * .876 + d.momentum.GetClampedToMaxSize(7.) * .351;
            leapOff(v, trail + sideLeap, false);
        }
    }
    if (climb)
    {
        const double flightStep = d.mode == Travel::Mount ? FMath::Min(dt, d.boardingClock - d.unwind) : dt;
        hop = FMath::Min(1., hop + flightStep / .549);
        boarding = smooth(.0, 1., hop);
        // Clear the gathered skirt with the leading forepaws, with
        // more height when springing across a gap to the moving pad.
        double high = .602 + .059 * smooth(.21, 1.318, V::Dist2D(ride, origin));
        pos = FMath::Lerp(origin, ride, boarding) + Z * (high * sin(UE_PI * hop));
        if (hop < 1. && d.mode == Travel::Mount)
        {
            // On a return journey the pad can swing through half a
            // circle before the jump is over. Meet the *departing* seat
            // along a flanking arc in the courier's moving frame.
            V from = origin - d.releaseAt;
            double start = from.Rotation().Yaw;
            double turn = FMath::FindDeltaAngleDegrees(start, d.launchHeading + 180.);
            double reach = FMath::Lerp(from.Size2D(), -saddle().X, boarding);
            reach += .207 * smooth(.093, .401, hop) * smooth(.971, .735, hop);
            V arc = v.pos + forwardOf(start + turn * boarding) * reach;
            // A hovering broom can be directly overhead at the first
            // push. Launch off its outside shoulder before crossing
            // the shaft. Peak clearance occurs on the way up, at 1/4.
            V lateral = Z ^ forwardOf(d.onLaunch.Yaw);
            double around = 256. / 27. * hop * FMath::Cube(1. - hop);
            arc += lateral * (launchArc * around);
            // The pad dips while Lark draws the broom under her.
            // Launch for its height at touchdown. Chasing its current
            // height would drag the kitten back down in mid-jump.
            const double target = d.mountTarget.Z + .118 + saddle().Z;
            // Push a little higher off the rear paws when launching
            // from behind the brush. It swings by before the pad does.
            const double aft = (origin - d.mountStart) | forwardOf(d.onLaunch.Yaw);
            const double height = 3.162 + .249 * smooth(-.897, -1.81, aft);
            arc.Z = FMath::Lerp(origin.Z, target, hop) + height * hop * (1. - hop);
            pos = FMath::Lerp(arc, pos, smooth(.817, 1., hop));
        }
        yaw += FMath::FindDeltaAngleDegrees(yaw, d.facing.Yaw) * follow(16., dt);
        speed = V::ZeroVector;
        scurry *= exp(-10. * dt);
    }
    else if (hop < 1.)
    {
        double advanceHop = jumpStep / duration;
        const double drop = origin.Z - landing.Z;
        if (d.collision.hit && drop > .0)
        {
            // Let a little of the broom's lift catch Pip before the
            // paws land. Slow progress along the same arc so there
            // is no sideways skid. Integrate constant deceleration in
            // the last part of the path, splitting the entry step.
            const double window = FMath::Min(.242, .417 / duration);
            const double before = FMath::Clamp(1. - window - hop, .0, advanceHop);
            const double plunge = FMath::Max(.1, (drop + arch) / duration);
            const double finish = FMath::Clamp(3.37 / plunge, .063, 1.);
            // Even a short drop can be fast after pushing clear
            // of the bristles. Cushion it by the incoming speed.
            const double decel = (1. - finish * finish) * smooth(.0, .863, drop) / (2. * window);
            const double speedAt = sqrt(FMath::Max(.0, 1. - 2. * decel *
                                       FMath::Max(.0, hop + before - (1. - window))));
            const double after = advanceHop - before;
            advanceHop = before + after * FMath::Max(finish, speedAt - .5 * decel * after);
        }
        hop = FMath::Min(1., hop + advanceHop);
        // A long fall can take several seconds. Come off the pad
        // and level the spine as quickly as for a small jump.
        const double off = d.collision.hit ? FMath::Max(hop, hop * duration / .749) : hop;
        boarding = leave ? smooth(.43, .0, off) : 0.;
        pos = FMath::Lerp(origin, landing, hop) + Z * (arch * hop * (1. - hop));
        // In a dive the pad is nearly vertical. Push away from it
        // before the trailing paw tucks up behind the knee.
        if (d.collision.hit && d.arrival == Doorstep::Arrival::Dive && leave)
        {
            const double sincePush = hop * duration;
            const double arc = sincePush * exp(-17.2 * sincePush);
            pos += d.onLaunch.RotateVector(Z) * (2.78 * arc);
        }
        if (!dodge.IsNearlyZero())
        {
            const V out = dodge * (4. * hop * (1. - hop));
            const V step = pos + out;
            const double room = pos.Z - d.footHeight(v, step);
            pos += out * smooth(-.57, .05, room);
        }
        pos.Z = FMath::Max(pos.Z, d.footHeight(v, pos) + .006);
        yaw += FMath::FindDeltaAngleDegrees(yaw, d.bodyYaw) * follow(8., dt);
    }
    else
    {
        V delta = spot - pos;
        delta.Z = 0.;
        const double range = V::Dist2D(v.pos, pos);
        const double hemRoom = d.separate && !called
                                   ? (d.mode == Travel::Walking ? smooth(.98, .378, d.age) : 1.)
                                   : .0;
        double go = smooth(.956 + .213 * hemRoom, 1.38 + .213 * hemRoom, range);
        double retreat = smooth(.613, .156, range);
        if (leave)
            go = .0;
        V desired = delta.GetClampedToMaxSize(.953) * (go * 6.37 + retreat * 3.78);
        if (called)
        {
            // A lifted paw cannot push off. Let the swipe settle, then
            // take a short step into Lark's reach as her hand descends.
            // Preserve time for a longer approach from across the room.
            const double far = smooth(.779, 1.61, range);
            const double loading = FMath::Lerp(.124, .0, far);
            const double press = smooth(loading, loading + .194 - .088 * far, petTime);
            const double pace = FMath::Lerp(1.41, 3.36, far);
            desired = (delta * 12.16).GetClampedToMaxSize(pace) * press;
        }
        speed = FMath::Lerp(speed, desired, follow(called ? 23.14 : 7.64, dt));
        V before = pos;
        V stride = speed * dt;
        if (d.mode == Travel::Mount)
        {
            // Plant the hind paws while the handle lifts, before the
            // jump begins. Residual follow speed can chase the pad.
            speed *= exp(-33.36 * dt);
            stride = speed * dt;
        }
        if (!called && range < 1.148)
        {
            // Step back as the hand is released, before the courier
            // pivots. Preserve tangential movement around the hem.
            V away = (pos - v.pos).GetSafeNormal2D(1.e-10, -forward);
            double radius = pawGame ? .718 + .114 * smooth(1.996, 2.201, petTime)
                                    : .553 + .279 * smooth(1.938, 2.113, petTime);
            // Leave space for the trailing foot to come through on
            // a cross-slope. A lifted hem swings further downhill.
            radius += .253 * hemRoom;
            double outward = FMath::Clamp(radius - range - (stride | away), .0, 3.528 * dt);
            stride = (stride + away * outward).GetClampedToMaxSize(6.13 * dt);
        }
        if (d.separate && d.settled > .0 && !d.deck && V::DistSquared2D(pos, d.broom) < 11.)
        {
            // The courier can walk past the end and stop with the
            // fallen handle directly between her and a following paw.
            // Move tangentially along the cane instead of parking on
            // top of it. Include the tip of the brush and padded seat.
            const V axis = d.facing.Vector(), flat(axis.X, axis.Y, .0);
            const double along = FMath::Clamp(((pos - d.broom) | flat) / FMath::Max(.001, flat.SizeSquared()),
                                              -2.082, 1.36);
            const V near = d.broom + along * axis;
            const V normal = (pos - near).GetSafeNormal2D(1.e-10, Z ^ forwardOf(d.facing.Yaw));
            // Leave nose room for the edge of the pad while the broom
            // lifts. The first part of its arc passes her at head height.
            const double reach = .425 + .097 * smooth(-.176, -.613, along) +
                                 .082 * smooth(-.994, -1.538, along);
            const double height = smooth(-.365, -.143, near.Z - pos.Z) * smooth(.871, .586, near.Z - pos.Z);
            const double close = reach - V::Dist2D(pos, near) - (stride | normal);
            const double avoid = FMath::Clamp(close, .0, 3.27 * dt) * height * smooth(.0, .091, d.settled);
            stride += normal * avoid;
            if (avoid > .0 && range > 1.69)
            {
                V tangent = Z ^ normal;
                if ((tangent | delta) < .0)
                    tangent = -tangent;
                stride += tangent * (avoid * smooth(1.69, 2.54, range));
            }
            stride = stride.GetClampedToMaxSize(6.13 * dt);
        }
        pos = d.slide(v, pos, stride, .122);
        blocked = !leave && range > 3.1 && V::Dist2D(before, pos) < .23 * dt ? blocked + dt : 0.;
        if (blocked > .286 && !d.deck)
        {
            // Hop the low fence that the courier already cleared.
            leapOff(v, spot, true);
        }
        pos.Z = d.footHeight(v, pos) + .006;
        double pace = V::Dist2D(pos, before) / dt;
        scurry += follow(14.5, dt) * (smooth(.0, 1.789, pace) - scurry);
        gait += 2. * UE_PI * V::Dist2D(pos, before) / FMath::Lerp(.353, .781, smooth(.31, 4.9, pace));
        V face = pace > .367 && !called && petTime > 2.197 ? speed : v.pos - pos;
        yaw = FRotator::NormalizeAxis(yaw + follow(called        ? 9.86
                                                   : pace > .367 ? 10.6
                                                                 : 3.9,
                                                   dt) *
                                                FMath::FindDeltaAngleDegrees(yaw, face.Rotation().Yaw));
    }
    double scan = 13. * sin(t * 1.344) + 6. * sin(t * 3.14);
    V target = v.pos + Z * .637;
    if (d.orders.chatting())
        target = d.orders.person(v, d.orders.speaker) + Z * 1.328;
    double line = (target - pos).Rotation().Yaw;
    double glance = FMath::Clamp(FMath::FindDeltaAngleDegrees(yaw, line), -43., 43.);
    look += follow(5.26, dt) * (FMath::Lerp(glance, scan, boarding) - look);
    gaze += follow(4.17, dt) * (FMath::Lerp(18.1 * (1. - scurry), -3.71, boarding) + 3.8 * sin(t * 3.157) - gaze);
    FQuat stance = FRotator(0., yaw, 0.).Quaternion();
    if (!d.deck && boarding < .9999)
    {
        // Tilt the body onto the local slope, then plant each toe. On
        // the steeper banks using a level spine can put a downhill paw
        // a whole leg length below the shoulder. Level out mid-jump.
        const double contact = aboard ? smooth(.44, .0, hop) : smooth(.47, 1., hop);
        const V n = v.door.footNormal(v, pos.X, pos.Y, .173);
        stance = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(Z, n), contact) * stance;
    }
    FQuat angle = FQuat::Slerp(stance, seat, boarding);
    static const bool probes = FParse::Param(FCommandLine::Get(), TEXT("WeaveProbe")) ||
                               FParse::Param(FCommandLine::Get(), TEXT("CastProbe"));
    if (v.simulationOnly && !probes)
    {
        crown = pos + angle.RotateVector({.167, .0, .399});
        return;
    }
    curiosity(v, angle, dt);
    perform(v, angle, dt, leave);
}
