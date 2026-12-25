#include "Doorstep.h"
#include "BroomFloor.h"
#include "Valley.h"

using namespace Spring;

namespace
{
// Interpolate the optical axis and the reach of the camera arm, never
// the chord between two eyes on opposite sides of the subject.
V orbitPoint(V eyeA, V pivotA, V eyeB, V pivotB, V pivot, double mix, double dt = 0.)
{
    V a = pivotA - eyeA, b = pivotB - eyeB;
    FRotator angle = a.Rotation(), next = b.Rotation();
    auto step = [=](double from, double to, double rate) {
        double delta = mix * FMath::FindDeltaAngleDegrees(from, to);
        return from + (dt > 0. ? FMath::Clamp(delta, -rate * dt, rate * dt) : delta);
    };
    angle.Yaw = step(angle.Yaw, next.Yaw, 183.);
    angle.Pitch = step(angle.Pitch, next.Pitch, 104.);
    double radial = mix * (b.Size() - a.Size());
    double reach = a.Size() + (dt > 0. ? FMath::Clamp(radial, -8.61 * dt, 8.61 * dt) : radial);
    return pivot - angle.Vector() * reach;
}
} // namespace

double Doorstep::riding() const
{
    switch (mode)
    {
    case Travel::Flying:
        return 1.;
    case Travel::Leap:
        return smooth(FMath::Min(.301, airTime * .918), .0, age);
    case Travel::Tumble:
        // On a sharp rise the toe may hit the hill in the very
        // first frame of the vault. Keep the initial reach and
        // tuck while the broom drops, even on that short arc.
        return smooth(.133, .0, vaultTime + age);
    case Travel::Mount:
        return smooth(.199, .613, age);
    default:
        return 0.;
    }
}

FTransform Doorstep::frame(const FValley &v) const
{
    if (flying())
        return v.pilot->GetComponentTransform();
    FQuat yaw = FRotator(0., bodyYaw, 0.).Quaternion();
    FQuat rotation =
        (mode == Travel::Leap || mode == Travel::Tumble) ? onLaunch.Quaternion() : facing.Quaternion();
    V root = v.pos;
    if (mode == Travel::Mount)
    {
        // Transfer the rider's weight as the rising handle meets her
        // hands. Continuing to chase the shaft after it levels can
        // pull both closed palms down through the leather.
        root = FMath::Lerp(v.pos, broom, smooth(.433, .567, age));
    }
    if (mode == Travel::Leap)
    {
        double room = smooth(.012, .345, v.pos.Z - footHeight(v, v.pos) - HipHeight);
        double step = smooth(.0, .167, age) * smooth(airTime, airTime * .491, age);
        root += Z * (.048 * sin(2. * v.clock) * riding() + .211 * room * step * (1. - .87 * intensity));
    }
    if (mode == Travel::Mount)
        root += Z * (.206 * smooth(.121, .317, age) * smooth(.562, .385, age));
    return FTransform(FQuat::Slerp(yaw, rotation, riding()), root * 100.);
}

// The centre of mass continues on the physical path, including drag,
// ground impacts and the distance the courier has to walk to recover it.
// Guide the saddle through the opening between the boots while the
// rider can still press it down. Once released the path is unconstrained.
FTransform Doorstep::swingBroom(const FValley &v) const
{
    const bool mounting = mode == Travel::Mount;
    const bool leaving = mode == Travel::Leap || mode == Travel::Tumble || mode == Travel::Runout;
    if (!mounting && !leaving)
        return FTransform(facing, broom * 100.);
    const double elapsed = age + (mode == Travel::Leap ? .0 : vaultTime);
    const double duration = swingTime();
    if ((mounting && age >= .622) || (!mounting && elapsed >= duration * 1.16))
        return FTransform(facing, broom * 100.);
    const FTransform body = frame(v);
    V grip = body.GetLocation() * .01;
    FQuat axis = body.GetRotation();
    const double t = elapsed / duration;
    double blend, across, sinkShaft;
    if (mounting)
    {
        // Draw the broom in from the outside. Let the near boot
        // cross the shaft while the rider is still rising.
        blend = smooth(.136, .306, age) * smooth(.622, .461, age);
        across = .894 * smooth(.457, .267, age);
        sinkShaft = .782 * smooth(.114, .298, age) * smooth(.577, .417, age);
    }
    else
    {
        // The trailing foot comes over last. During a spill the
        // saddle has only a fraction of a second to escape sideways.
        blend = smooth(1.16, .708, t);
        // If the uphill foot touches first, it can pin the heavy
        // end of the cane. Swing it past before the ankle folds.
        double early = mode == Travel::Tumble ? smooth(.126, .033, vaultTime) * smooth(.0, .058, age) : .0;
        across = (separate ? 1.22 : .924) * smooth(.277, .763, t * (1. + .347 * early));
        sinkShaft = seatDrop(t);
        // A steep grade tips the handle toward the toe as the heel
        // folds. Let the knee pass before swinging it all the way out.
        if (collision.hit)
        {
            sinkShaft += .113 * smooth(.133, .366, t) * smooth(.72, .489, t);
            if (arrival == Arrival::Bank)
            {
                // On an upslope the toe comes forward and the rising
                // handle crosses it. Keep the saddle under the heels
                // until the boot closest to the slope has swung up.
                sinkShaft += .186 * smooth(.0, .096, t) * smooth(.78, .486, t);
                // Let the hand pass over the binding before it
                // springs back as the trailing end comes free.
                sinkShaft += .238 * smooth(.488, .886, t) * smooth(1.16, .958, t);
                across *= .46 + .54 * smooth(.429, .724, t);
            }
        }
    }
    // First lower the seat between her knees in the banked
    // rider frame. World down would take it through the uphill boot.
    const V lower = mounting ? Z : axis.RotateVector(Z);
    V guided = grip - axis.RotateVector(Y * (rollSide * across)) - lower * sinkShaft;
    V at = FMath::Lerp(broom, guided, blend);
    // The seat slips aft as the rider's weight comes off it. Draw
    // the pommel through the inside leg seams before it tips down.
    if (!mounting && collision.hit)
    {
        const double recoil = arrival == Arrival::Wall ? .062 : arrival == Arrival::Bank ? .041 : .024;
        const double slip = arrival == Arrival::Bank ? smooth(.003, .056, t) : smooth(.009, .083, t);
        at -= axis.RotateVector(X) * (recoil * slip * smooth(.206, .134, t));
    }
    // Hold the pommel below the inside seam until the thighs are
    // astride it. Ease out as the cantle takes her weight.
    if (mounting)
        at.Z -= .017 * smooth(.444, .512, age) * smooth(.591, .539, age);
    // Let the heavy brush follow the faster end. A long broom
    // turning in place can sweep straight through the rider.
    double align = separate ? blend + .766 * blend * (1. - blend) : blend;
    if (separate && !mounting)
    {
        // On a steep off-axis exit the bristles have a longer arc
        // than the saddle. Delay their turn until the brush is past
        // the rider's legs. Preserve the release time and endpoints.
        const double bend = facing.Vector() | axis.RotateVector(X);
        const double turning = smooth(.841, .154, bend);
        align += .732 * turning * align * (1. - align);
        // A long, slow dive can put the brush back under the trailing
        // heel just as it leaves the guided part of its swing. Take
        // that turn on an arc outside the boot. Both the offset and its
        // derivative vanish at the handoff to the loose broom.
        const double arc = smooth(.52, .964, t) * smooth(1.16, .993, t);
        const double dive = smooth(4.15, 7.86, sink) * smooth(18.3, 7.2, entrySpeed);
        at -= axis.RotateVector(Y) * (rollSide * .319 * arc * dive * turning);
    }
    FQuat turn = FQuat::Slerp(facing.Quaternion(), axis, align);
    if (mounting && boardingStyle == Boarding::Gather && age < .306)
    {
        const double sample = FMath::Clamp(PickupIntervals * boardingClock / (.306 + unwind), .0,
                                           double(PickupIntervals));
        const int i = FMath::Min(PickupIntervals - 1, int(sample));
        const double u = sample - i;
        const V arc = FMath::Lerp(drawAt[i], drawAt[i + 1], u);
        const FQuat carryTurn = FQuat::Slerp(drawTurn[i], drawTurn[i + 1], u);
        turn = FQuat::Slerp(carryTurn, axis, smooth(.178, .306, age));
        at.X = FMath::Lerp(arc.X, at.X, smooth(.241, .306, age));
        at.Y = FMath::Lerp(arc.Y, at.Y, smooth(.241, .306, age));
        at.Z = FMath::Lerp(arc.Z, at.Z, smooth(.104, .306, age));
    }
    if (separate && !mounting)
    {
        // A wall can turn the free end back into a boot even while
        // the saddle travels outwards. Follow the end of the brush
        // through the turn, leaving room for straw and a bent knee.
        const V tip = axis.UnrotateVector(at - grip + turn.RotateVector({-2.082, .0, -.107}));
        const double near = smooth(.827, .315, fabs(tip.X)) * smooth(.06, -.246, tip.Z);
        const double side = -rollSide * tip.Y;
        const double turnOut = smooth(.594, .897, t) * smooth(1.16, 1.043, t);
        const double room = FMath::Clamp(.548 - side, .0, .267) * smooth(-.314, .0, side);
        at -= axis.RotateVector(Y) * (rollSide * turnOut * near * room);
        // As the brush bounces back off a bank, let the returning
        // handle pass around the trailing glove, not across its path.
        if (collision.hit && arrival == Arrival::Bank)
        {
            const double fold = smooth(.668, .898, t) * smooth(1.157, .973, t);
            const V offset = axis.UnrotateVector(at - grip);
            const double close = smooth(1.21, .744, fabs(offset.Y)) * smooth(.65, .239, fabs(offset.Z));
            at -= axis.RotateVector(Y) * (rollSide * .191 * fold * close);
            // When the pommel recoils behind her back, the curved
            // grip can graze the underside of the planted forearm.
            // Keep the grip down until it has cleared her flank.
            if (mode == Travel::Tumble)
            {
                const V trailing = axis.UnrotateVector(at - grip);
                const double behind = smooth(-.181, -.421, trailing.X);
                const double flank = smooth(.89, .482, fabs(trailing.Y)) * smooth(.354, .107, fabs(trailing.Z));
                at -= turn.RotateVector(Z) * (.043 * behind * flank * fold);
            }
        }
    }
    if (mounting && age < .336)
    {
        // Catch the handle from outside the glove. On a tight approach
        // the brush can pivot towards her wrist before her hand has
        // started to reach. Swing wide until the binding is underneath.
        const V handle = at + turn.RotateVector({.49, .011, .105});
        const V where = axis.UnrotateVector(handle - grip);
        const double near = smooth(.57, .379, fabs(where.Y)) * smooth(.232, .089, fabs(where.Z + .048));
        const double open = smooth(.063, .139, age) * smooth(.328, .193, age);
        const double reach = smooth(.681, .268, fabs(where.X)) * smooth(.0, .29, fabs(where.Y));
        at += axis.RotateVector(Y) * (FMath::Sign(where.Y) * open * near * reach * .071);
    }
    // Rolling terrain can run up under the brush even with the saddle
    // clear. Leave enough space for the binding and the end of the cane.
    V forward = turn.RotateVector(X);
    double low = footHeight(v, at) + .121;
    const bool strike = collision.hit && !mounting;
    if (strike || ((!separate || collision.hit) && sinkShaft > .17))
    {
        // Tip the handle up the grade before lifting the whole
        // shaft between the rider's boots.
        const double front = footHeight(v, at + 1.06 * forward) - .062;
        const double rear = footHeight(v, at - 1.29 * forward) + .183;
        const double need = FMath::Max(front - 1.06 * forward.Z, rear + 1.29 * forward.Z) - at.Z;
        const double change = FMath::Clamp(
            atan2(front - rear, 2.35 * forward.Size2D()) - asin(FMath::Clamp(forward.Z, -1., 1.)), -.45, .45);
        const V axisOfTurn = (forward ^ Z).GetSafeNormal(1.e-10, -Y);
        const double early = strike ? smooth(.432, .767, t) : 1.;
        turn = FQuat(axisOfTurn, change * blend * smooth(.0, .154, need) * early) * turn;
        forward = turn.RotateVector(X);
    }
    for (double x : {-1.29, 1.06})
    {
        V point = at + x * forward;
        low = FMath::Max(low, footHeight(v, point) - x * forward.Z + (x < .0 ? .183 : -.062));
    }
    if (collision.hit && !mounting && low > at.Z)
    {
        // A steep face can drive the saddle straight back up through
        // the rider. Let the missing drop slide down the face instead.
        const V downhill = collision.normal.GetSafeNormal2D();
        const double slope = smooth(.86, .467, collision.normal.Z);
        at += downhill * (slope * blend * FMath::Min(.98, low - at.Z) * smooth(.348, .817, sinkShaft));
        low = footHeight(v, at) + .121;
        for (double x : {-1.29, 1.06})
            low = FMath::Max(low, footHeight(v, at + x * forward) - x * forward.Z + (x < .0 ? .183 : -.062));
    }
    double lift = FMath::Max(.0, low - at.Z);
    if (strike && lift > .0)
    {
        // The tip can touch a rock before the rider is out of the
        // saddle. Let the cane flex into the stop instead of driving
        // the pommel up between her knees on that first frame.
        const double free = smooth(.529, .791, t);
        const double raised = FMath::Min(.32 + .63 * t, lift);
        // Once the rock lies several metres up a vertical face,
        // repeated height correction would fling the handle overhead.
        // Let the nose rebound off the face as the brush descends.
        const double wall = smooth(.613, .259, collision.normal.Z);
        lift = FMath::Lerp(FMath::Min(.016, lift), FMath::Lerp(lift, raised, wall), free);
    }
    at.Z += blend * lift;
    if (collision.hit && !mounting && arrival == Arrival::Bank && blend > .0 && blend < 1.)
    {
        // The brush can skid behind her to the far side of a bank.
        // A straight blend from the inside of her knees to that skid
        // sweeps the grip through the trailing arm. Swing the saddle
        // around her back, leaving room for the full length of the tip.
        // Both ends of the arc inherit the speed of the original path.
        const V skid = axis.UnrotateVector(broom - grip);
        const double behind = smooth(.70, 1.21, -skid.X);
        const double crossing = smooth(.04, .48, rollSide * skid.Y);
        const double near = smooth(3.50, 2.34, skid.Size());
        const double arc = 4. * blend * (1. - blend) * behind * crossing * near;
        at -= axis.RotateVector(V(1.12, .638 * rollSide, .0)) * arc;
    }
    return FTransform(turn, at * 100.);
}

// Compute the short free flight from the fallen handle to her side.
// Survey the whole turning arc once. A pointwise correction can flip the
// bristles down as soon as the finial comes off a rock. Distribute that
// correction over the approach and departure from each point of support.
void Doorstep::tracePickup(const FValley &v)
{
    constexpr int count = PickupIntervals;
    const V from = mountStart - releaseAt;
    const V line = forwardOf(onLaunch.Yaw);
    const double along = from | line;
    const double room = fabs(from | (Z ^ line));
    const double sweep = FMath::FindDeltaAngleDegrees(onLaunch.Yaw, launchHeading);
    const double length = .306 + unwind;
    const double lift = FMath::Max(mountStart.Z + .538, releaseAt.Z + .154);
    double tiltChange[count + 1], floor[count + 1];
    FRotator pose[count + 1];
    for (int i = 0; i <= count; ++i)
    {
        const double t = length * i / count;
        const double yawStep = smooth(.062, length, t);
        const double level = smooth(.0, .299 + unwind * .857, t);
        pose[i] = FRotator(FRotator::NormalizeAxis(onLaunch.Pitch) * (1. - level),
                           onLaunch.Yaw + sweep * yawStep, FRotator::NormalizeAxis(onLaunch.Roll) * (1. - level));
        const V heading = forwardOf(pose[i].Yaw);
        const double gap = FMath::Lerp(room, .894, smooth(.0, .211 + unwind * .661, t));
        auto &point = drawAt[i];
        point = releaseAt + heading * (along * (1. - yawStep)) - (Z ^ heading) * (rollSide * gap);
        point.Z = FMath::Lerp(mountStart.Z, lift, smooth(.0, .158, t));
        const BroomFloor support(*this, v, point, pose[i].Quaternion());
        // Begin tilting into the slope a little before contact.
        tiltChange[i] = support.pitch * smooth(-.11, .263, support.height - point.Z);
    }
    for (int i = 0; i <= count; ++i)
    {
        double correction = .0;
        for (int n = -4; n <= 4; ++n)
            correction += (5 - FMath::Abs(n)) * tiltChange[FMath::Clamp(i + n, 0, count)] / 25.;
        const double t = double(i) / count;
        const double window = smooth(.0, .147, t) * smooth(1., .617, t);
        pose[i].Pitch += FMath::RadiansToDegrees(correction) * window;
        drawTurn[i] = pose[i].Quaternion();
        const BroomFloor support(*this, v, drawAt[i], drawTurn[i]);
        floor[i] = FMath::Min(support.height + .047, drawAt[i].Z + .691);
    }
    for (int i = 1; i <= count; ++i)
    {
        double height = drawAt[i].Z;
        // An obstacle at a neighbouring point can require a lift now.
        // Use a bounded acceleration envelope with a soft shoulder.
        for (int n = 0; n <= count; ++n)
        {
            double dt = length * (n - i) / count;
            double rise = floor[n] - 47.1 * dt * dt - height;
            if (rise > -.011)
                height += .5 * (rise + sqrt(rise * rise + .00014));
        }
        drawAt[i].Z = FMath::Lerp(drawAt[i].Z, height, smooth(.0, .091, length * i / count));
    }
}

void Doorstep::ride(FValley &v)
{
    if (!ready() || V::Dist(v.pos, broom) > Reach)
        return;
    boardingStyle = deck ? Boarding::Porch : separate ? Boarding::Gather : Boarding::Vault;
    mode = Travel::Mount;
    separate = mountReady = false;
    sinceMount = age = 0.;
    v.audio.foley.spring(true);
    v.hintTime = 0.;
    releaseAt = v.pos;
    const V running = momentum;
    momentum = V::ZeroVector;
    lastStride = V::ZeroVector;
    onLaunch = facing;
    mountStart = broom;
    mountTarget = deck ? porch.dock() : v.pos;
    startYaw = bodyYaw;
    facingYaw = cameraYaw;
    V forward = forwardOf(cameraYaw);
    if (deck)
        forward = forwardOf(porch.heading);
    else if (v.route.IsValidIndex(v.target) && orders.hasMail(v.target))
    {
        // When leaving the sender, point down the next leg. Remounting
        // elsewhere restores the heading chosen with the walking camera.
        V from = orders.person(v, orders.sender(v.target));
        if (V::Dist2D(from, v.pos) < 18.)
            forward = (orders.objective(v) - v.pos).GetSafeNormal2D();
    }
    // Carry the last running step into the jump if the path remains
    // open and the departure heading agrees with that step. A turn
    // back to collect a downed broom still starts with a plant.
    if (boardingStyle == Boarding::Vault && walk > 2.47 && (running | forward) > .76 * walk)
    {
        V step = slide(v, v.pos, running * .222, .268);
        const double rise = footHeight(v, step) - footHeight(v, v.pos);
        if (V::Dist2D(v.pos, step) > walk * .194 && rise > -.539 && rise < .337 &&
            clear(v, step + forward * .889, .326, false))
        {
            boardingStyle = Boarding::RunningVault;
            lastStride = step - v.pos + Z * rise;
        }
    }
    launchHeading = forward.Rotation().Yaw;
    boardingClock = unwind = .0;
    if (boardingStyle == Boarding::Gather)
    {
        // Allow time for a long turn before either rider pushes off.
        const double sweep = fabs(FMath::FindDeltaAngleDegrees(onLaunch.Yaw, launchHeading));
        unwind = .342 * smooth(42., 179., sweep);
    }
    // Cross the side the broom is on before turning. On a return
    // journey the departure heading can be almost opposite to it.
    rollSide = ((v.pos - broom) | (Z ^ forwardOf(onLaunch.Yaw))) > 0. ? 1. : -1.;
    V boarding = deck ? porch.at({6.261, -.86, 2.54}) : v.pos + lastStride + forward * .81;
    if (!deck)
    {
        // Past the first half second the broom takes the rider back
        // above the same sweep volume used by the airborne solver.
        boarding.Z = footHeight(v, boarding) + 1.95;
    }
    boarding.Z = FMath::Max(boarding.Z, v.hullFloor(boarding) + .953);
    if (v.arch.nearby(boarding))
        boarding.Z = FMath::Max(boarding.Z, v.arch.cap(boarding) + 3.1);
    if (boardingStyle == Boarding::Gather)
        tracePickup(v);
    takeOff = boarding;
    broomV = V::ZeroVector;
    v.orbitView = LookAround{};
}

void Doorstep::saddleUp(FValley &v, double dt)
{
    constexpr double duration = 1.055;
    boardingClock += dt;
    const bool retrieving = boardingStyle == Boarding::Gather;
    if (retrieving)
    {
        // Stretch just the reach, never the ballistic part of the
        // jump. Match elapsed time and its derivative at the catch.
        const double catchAt = .306;
        const double t = sat(boardingClock / (catchAt + unwind));
        age = boardingClock - unwind * t * (1.5 - .5 * t * t);
    }
    double gather = smooth(0., .461, age);
    double takeoff = smooth(.51, duration + .045, age);
    double vault = sin(sat((age - .135) / .517) * UE_PI);
    double readyAt = retrieving ? smooth(.018, .352 + unwind, boardingClock) : smooth(.05, .609, age);
    bodyYaw = FRotator::NormalizeAxis(startYaw + FMath::FindDeltaAngleDegrees(startYaw, launchHeading) * readyAt);
    cameraYaw = FRotator::NormalizeAxis(facingYaw + FMath::FindDeltaAngleDegrees(facingYaw, launchHeading) *
                                                        smooth(.149, duration, age));
    const bool running = boardingStyle == Boarding::RunningVault;
    auto step = [](double time) { return 1. - FMath::Square(1. - sat(time / .444)); };
    V carryStep = lastStride * step(age);
    if (running)
    {
        // Integral of linearly falling stance speed until toe-off.
        const double distance = lastStride.Size2D() * (step(age) - step(age - dt));
        advanceStride(distance, RunStep);
        const double t = sat((age - .51) / (duration - .51));
        // Match the forward derivative to the next airborne frame.
        takeoff = t * t * (1.54 - .54 * t);
    }
    V middle = mountTarget + carryStep + Z * (.118 * gather);
    V shaft = FMath::Lerp(mountStart, middle, gather);
    V previous = broom;
    broom = FMath::Lerp(shaft, takeOff, takeoff) + Z * (.125 * sin(UE_PI * gather));
    broomV = (broom - previous) / dt;
    FQuat goal = FRotator(11.14 * sin(UE_PI * takeoff), launchHeading, -rollSide * 8.14 * vault).Quaternion();
    if (retrieving)
    {
        // Keep a consistent side of the 180 degree branch cut for
        // the whole turn, including the final handover to the rider.
        const double draw = smooth(.0, .306 + unwind, boardingClock);
        const double level = smooth(.0, .299 + unwind * .857, boardingClock);
        const double yaw = onLaunch.Yaw + FMath::FindDeltaAngleDegrees(onLaunch.Yaw, launchHeading) * draw;
        const double roll = FRotator::NormalizeAxis(onLaunch.Roll) * (1. - level);
        facing = FRotator(FRotator::NormalizeAxis(onLaunch.Pitch) * (1. - level), yaw,
                          roll - rollSide * 8.14 * vault * level);
        if (age >= .306)
            facing = goal.Rotator();
    }
    else
        facing = FQuat::Slerp(onLaunch.Quaternion(), goal, gather).Rotator();
    v.pos = FMath::Lerp(releaseAt + carryStep, middle, smooth(.056, .551, age)) + Z * (.304 * vault);
    v.pos = FMath::Lerp(v.pos, broom, smooth(.388, .637, age));
    if (!running || age > .17)
        walk *= exp(-13.7 * dt);
    crouch = .587 * sin(UE_PI * sat(age / .287));
    if (age < duration)
        return;
    ++mounts;
    mode = Travel::Flying;
    age = sinceMount = sink = bank = carry = incidence = danger = hold = 0.;
    separate = deck = false;
    wasHeld = true;
    v.yaw = v.course = launchHeading;
    v.clearance = 2.25;
    v.attached = v.guide;
    v.pos = takeOff;
    broomV = V::ZeroVector;
    takeOffCamera = camera;
    takeOffFocus = focus;
    v.speed = running ? .81 * 1.46 / (duration - .51) : 0.;
    v.freeSpeed = 150.;
    v.liftSpeed = v.liftHold = v.liftTrim = v.roll = v.pitch = 0.;
    v.levelOut = {};
    collision = {};
    bank = sink = carry = incidence = load = danger = hold = .0;
    v.headwall = v.canopy = v.boundary = 0.;
    v.overflight = {};
    v.coverHeight = -10000.;
    v.skyView = v.fieldView = v.crestAngle = v.crestView = 0.;
    v.initializeCamera = true;
    v.windTrail = v.pos;
    v.oldVelocity = V::ZeroVector;
    v.downwash.clear();
    v.audio.rushAge = 3.;
    v.returnDir = 0;
    v.hintTime = 0.;
}

void Doorstep::view(FValley &v, double dt)
{
    // Keep the lens on the courier throughout a separation. The flying
    // chase arm only regains control once her hands have taken the shaft.
    if (flying() && sinceMount > .557)
        return;
    const bool resetLens = v.initializeCamera;
    const bool wide = v.zoom > 1.5;
    const bool fall = mode == Travel::Tumble || mode == Travel::Rise;
    double lift = fall ? -.136 : .168;
    double extent = wide ? 5.28 : 3.77;
    // Preserve the airborne pitch, especially after braking in a dive.
    // As the boots touch down, let the shot settle toward walking height.
    if (mode == Travel::Leap || fall || mode == Travel::Runout)
        cameraTilt += follow(4.63, dt) * (-11.3 - cameraTilt);
    double elevation = cameraTilt;
    if (mode == Travel::Leap || fall)
        extent += .594 + .73 * intensity;
    if (fall)
    {
        double overhead = mode == Travel::Tumble ? smooth(.0, .366, age) : smooth(.763, .0, age);
        elevation -= 7.3 + 26.58 * overhead;
        extent -= .926 * overhead;
        V line = broom - v.pos;
        if (line.Size2D() > 1.11)
        {
            double step = follow(2.9, dt) * FMath::FindDeltaAngleDegrees(cameraYaw, line.Rotation().Yaw);
            if (collision.hit)
            {
                // If following the scattered broom would swing behind
                // the cliff, leave the camera on the open side. Look
                // ahead far enough to coast to a stop before the rock.
                const double velocity = FMath::Clamp(step / FMath::Max(dt, .001), -122., 122.);
                const V back = -forwardOf(cameraYaw + velocity * .16);
                double room = 1.;
                for (double reach = .8; reach < extent + .43; reach += .47)
                {
                    const V point = v.pos + back * reach;
                    const double headroom = point.Z + .67 * reach - v.floorZ(point.X, point.Y);
                    room = FMath::Min(room, smooth(.29, 1.28, headroom));
                }
                step = velocity * room * dt;
            }
            cameraYaw += step;
        }
    }
    bool onFoot = mode == Travel::Walking;
    double cuddle = onFoot ? pip.stroke() : 0.;
    double shoulder = .0;
    if (!deck && onFoot && orders.needs(v))
    {
        V to = orders.objective(v) - v.pos;
        double front = forwardOf(cameraYaw) | to.GetSafeNormal2D();
        shoulder = smooth(16., 5.6, to.Size2D()) * smooth(.638, .937, front);
    }
    // Orbit around the pair instead of interpolating a straight camera
    // chord through the rider if she turns back toward the kitten.
    double angle = FMath::FindDeltaAngleDegrees(cameraYaw, pip.petYaw);
    double framePip = angle - (angle > 0. ? 123. : -123.);
    extent = FMath::Lerp(extent, 2.316, cuddle);
    V origin = v.pos + Z * lift + cuddle * (forwardOf(pip.petYaw) * .272 - Z * .464);
    elevation = FMath::Clamp(elevation, -69.7, 32.);
    V forward = FRotator(FMath::Lerp(elevation, -3.07, cuddle), cameraYaw + framePip * cuddle, 0.).Vector();
    V shift = (Z ^ forward) * ((deck ? .288 : .173 + .836 * shoulder) * (1. - cuddle));
    if (onFoot && deck)
        shift *= smooth(.576, 1.64, fabs(porch.local(v.pos).Y - Porch::Threshold));
    V desired = origin + shift - forward * extent;
    V subject = origin + shift;
    double fov = wide ? 81. : 72.;
    double portrait = 0.;
    V speakerEyes = V::ZeroVector;
    if (orders.chatting() || orders.transfer >= 0)
    {
        int sender = orders.chatting() ? orders.speaker : orders.sender(orders.transfer);
        const PostBox &post = sender == PostalRound::PostOffice ? v.keeper : v.homes.posts[sender];
        V line = (post.feet - v.pos).GetSafeNormal2D();
        if (line.IsNearlyZero())
            line = post.facing.Vector();
        V profile = Z ^ line;
        double talk =
            orders.chatting() ? smooth(.0, .554, orders.sinceLine) : smooth(.986, .624, orders.exchange);
        double gap = V::Dist2D(post.feet, v.pos);
        V aim = post.neck - Z * (deck ? .047 : .093) - line * ((deck ? .39 : .381) * gap);
        V offset = profile * ((deck ? 1.356 : 1.503) + .181 * gap);
        V centre = aim - line * (deck ? 1.643 : 2.031) + Z * (deck ? .239 : .158);
        if (!deck && sender == 4)
            centre -= Z * .183;
        V eye = centre - offset;
        if (!deck && sender != PostalRound::PostOffice)
        {
            // Pick the shoulder whose sight line clears the letterbox.
            // If both are open, favour a short approach from the
            // current side. The longer arc can cross the box itself.
            auto score = [&](V point) {
                V delta = aim - point;
                V letter = post.box + post.facing.Vector() * .383;
                V nearest = point + delta * sat(((letter - point) | delta) / delta.SizeSquared());
                double room = V::Dist2D(nearest, letter);
                double turn = fabs(FMath::FindDeltaAngleDegrees(cameraYaw, delta.Rotation().Yaw));
                return smooth(.35, .894, room) - .146 * smooth(.0, 3.8, V::Dist2D(point, letter)) -
                       .267 * smooth(65., 151., turn);
            };
            if (score(centre + offset) > score(eye))
                eye = centre + offset;
        }
        V both = FMath::Lerp(subject, aim, talk);
        desired = orbitPoint(desired, subject, eye, aim, both, talk);
        subject = both;
        fov = FMath::Lerp(fov, deck ? 54. : 53.7, talk);
        portrait = smooth(.31, 1., talk);
        speakerEyes = post.neck + Z * .132;
    }
    if (mode == Travel::Mount)
    {
        double t = smooth(.484, 1.181, age);
        subject += forwardOf(cameraYaw) * (t * .646);
        desired -= forwardOf(cameraYaw) * t;
    }
    if (flying())
    {
        V aim = v.cam->GetActorLocation() * .01;
        double range = V::Dist(aim, v.pos);
        double blend = smooth(.0, .557, sinceMount);
        camera = FMath::Lerp(takeOffCamera, aim, blend);
        focus = FMath::Lerp(takeOffFocus, aim + v.cam->GetActorForwardVector() * range, blend);
        fov = FMath::Lerp(fov, v.camFov, blend);
    }
    else
    {
        // Pull the boom in before it crosses the wall. A small overlap
        // with the edge of the wooden deck is harmless above the rail.
        if (deck)
        {
            V from = porch.local(subject), to = porch.local(desired);
            if (onFoot)
                porch.frame(v.pos, subject, desired, fov, cuddle);
            else
            {
                if (to.Y > 2.15 && to.Y > from.Y)
                    desired = FMath::Lerp(subject, desired, sat((2.15 - from.Y) / (to.Y - from.Y)));
                desired.Z = FMath::Max(desired.Z, porch.base.Z + 1.383);
            }
        }
        else
        {
            double range = V::Dist(subject, desired);
            for (double d = .517; d < range; d += .178)
            {
                V point = FMath::Lerp(subject, desired, d / range);
                if (v.floorZ(point.X, point.Y) > point.Z - .246)
                    desired.Z = FMath::Max(
                        desired.Z, subject.Z + (v.floorZ(point.X, point.Y) + .333 - subject.Z) * range / d);
                // A conversation takes place inside the flight apron
                // around a mailbox. Test the actual posts and walls.
                const bool close = orders.chatting() || orders.transfer >= 0 || cuddle > .0;
                if ((mode != Travel::Mount || age < .493) && d > 1.32 &&
                    (close ? !physicalSpace(v, point, .114, point.Z - .141)
                           : v.avoid(point, -.245) > point.Z + .55))
                {
                    desired = point;
                    break;
                }
            }
            desired.Z = FMath::Max(desired.Z, v.floorZ(desired.X, desired.Y) + 1.34);
        }
        if (mode == Travel::Mount)
        {
            // During the turn towards the next address a mailbox or
            // rail can sweep behind the rider. Reserve room for the
            // flying camera before releasing it to the chase arm.
            // The house's flight envelope extends out over the open
            // balcony. Follow the launch lane under its eaves instead
            // of craning up above the roof and back down in one beat.
            double reserve = deck ? porch.base.Z + 3.86 : v.avoid(desired, .174) + .76;
            double rise = smooth(.348, .897, age);
            desired.Z += rise * FMath::Max(.0, reserve - desired.Z);
        }
        double track = v.initializeCamera ? 1. : follow(orders.chatting() ? 15.2 : 10.54, dt);
        if (fall && collision.hit && !v.initializeCamera)
        {
            // A short boom on the rock side can suddenly have several
            // metres of room as the shoulder slides clear. Let the
            // pivot fall freely, but swing and extend about that pivot.
            V next = FMath::Lerp(focus, subject, follow(16.37, dt));
            camera = orbitPoint(camera, focus, desired, subject, next, track, dt);
            focus = next;
        }
        else if (onFoot && !v.initializeCamera)
        {
            V next = focus + ((subject - focus) * follow(16.37, dt)).GetClampedToMaxSize(4.73 * dt);
            camera = orbitPoint(camera, focus, desired, subject, next, track, dt);
            focus = next;
            if (deck)
                porch.guard(v.pos, camera, focus);
            fov = v.camFov + (fov - v.camFov) * follow(14.4, dt);
        }
        else
        {
            camera = FMath::Lerp(camera, desired, track);
            focus = FMath::Lerp(focus, subject, v.initializeCamera ? 1. : follow(16.37, dt));
        }
        v.initializeCamera = false;
    }
    if (flying())
        camera.Z = FMath::Max(camera.Z, v.avoid(camera, .027) + .349);
    else if (!deck)
    {
        // The desired boom is clear, but a smoothed orbit follows an
        // arc between two such booms. Retract along the *actual* ray
        // at a ridge. This keeps the angle continuous through recovery.
        const V ray = camera - focus;
        const double span = ray.Size();
        if (span > .8)
        {
            const int count = FMath::CeilToInt(span / .24);
            for (int i = FMath::Max(1, int(.61 * count / span)); i <= count; ++i)
            {
                const V at = focus + ray * (double(i) / count);
                if (at.Z < v.floorZ(at.X, at.Y) + .375)
                {
                    camera = focus + ray * (double(FMath::Max(1, i - 1)) / count);
                    break;
                }
            }
        }
        camera.Z = FMath::Max(camera.Z, v.floorZ(camera.X, camera.Y) + .337);
    }
    FRotator view = (focus - camera).Rotation();
    // A bank can still be visible when the rider lets go of the shaft.
    // Unwind the roll gradually, and restore it with the chase camera.
    if (flying())
        view.Roll = v.cam->GetActorRotation().Roll * smooth(.0, .557, sinceMount);
    else if (mode != Travel::Walking && !resetLens)
        view.Roll = v.cam->GetActorRotation().Roll * exp(-6.218 * dt);
    auto *lens = v.cam->GetCameraComponent();
    lens->SetFieldOfView(fov);
    lens->PostProcessSettings.MotionBlurAmount = .129;
    // Rack focus to the speaker at the end of the shoulder move. Close the
    // aperture again as the hands meet so the parcel stays in focus. No
    // depth blur during walking or flight, even if dialogue is cancelled.
    auto &optics = lens->PostProcessSettings;
    optics.bOverride_DepthOfFieldFstop = true;
    optics.bOverride_DepthOfFieldFocalDistance = true;
    if (portrait > .01)
    {
        optics.DepthOfFieldFstop = FMath::Min(32., 2.76 / portrait);
        optics.DepthOfFieldFocalDistance = FMath::Max(81., 100. * ((speakerEyes - camera) | view.Vector()));
    }
    else
    {
        optics.DepthOfFieldFstop = 32.f;
        optics.DepthOfFieldFocalDistance = 0.f;
    }
    v.cam->SetActorLocationAndRotation(camera * 100., view);
    v.sky->SetWorldLocation(camera * 100.);
    v.pc->SetControlRotation(view);
    if (!flying())
    {
        v.camPitch = v.aimPitch = view.Pitch;
        v.camYaw = view.Yaw;
        v.camRoll = view.Roll;
        v.camFov = fov;
        v.camDist = V::Dist(v.pos, camera);
    }
}
