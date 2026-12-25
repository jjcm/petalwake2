#include "Doorstep.h"
#include "Livery.h"
#include "Valley.h"

using namespace Spring;

double Doorstep::footHeight(const FValley &v, V point) const
{
    if (deck)
        return porch.base.Z;
    const auto &yard = v.homes.paving;
    double paving = yard.lift(point);
    const double floor = v.floorZ(point.X, point.Y) + (paving > 0. ? paving : yard.soil.height(point));
    const auto &snow = v.homes.snow;
    return snow.nearby(point) ? FMath::Max(floor, snow.surface(point)) : floor;
}

V Doorstep::footNormal(const FValley &v, double x, double y, double step) const
{
    if (!v.homes.snow.nearby(V(x, y, 0.)))
        return v.landNormal(x, y, step);
    auto at = [&](double dx, double dy) { return footHeight(v, V(x + dx, y + dy, 0.)); };
    return V(at(-step, .0) - at(step, .0), at(.0, -step) - at(.0, step), 2. * step).GetSafeNormal();
}

bool Doorstep::clear(const FValley &v, V a, double radius, bool balcony) const
{
    if (balcony)
    {
        if (!porch.space(a, radius))
            return false;
        return V::DistSquared2D(a, v.keeper.feet) > FMath::Square(.354 + radius);
    }
    if (a.X < -2079. || a.X > 2029. || fabs(a.Y) > 1819.)
        return false;
    V feet = v.groundAt(a.X, a.Y);
    if (feet.Z < v.water(a.X, a.Y) + .035 || v.landNormal(a.X, a.Y, .44).Z < .757)
        return false;
    if (V::DistSquared2D(a, porch.base) < 121.)
    {
        V d = porch.local(a);
        if (fabs(d.X) < Porch::HalfLength + radius && fabs(d.Y) < Porch::HalfWidth + radius)
            return false;
    }
    for (const auto &post : v.homes.posts)
        if (V::DistSquared2D(post.feet, a) < FMath::Square(.322 + radius))
            return false;
    return physicalSpace(v, a, radius, feet.Z + .138);
}

bool Doorstep::physicalSpace(const FValley &v, V a, double radius, double floor) const
{
    FIntPoint cell(FMath::FloorToInt(a.X / 32.), FMath::FloorToInt(a.Y / 32.));
    for (int j = -1; j <= 1; ++j)
        for (int k = -1; k <= 1; ++k)
            if (const auto *items = v.obstacles.Find(cell + FIntPoint(j, k)))
                for (const auto &o : *items)
                {
                    if (o.top < floor)
                        continue;
                    // Walk under branches. The much wider flight volumes
                    // allow for both wingtip clearance and forward motion.
                    double size = o.tree ? FMath::Clamp(o.radius * .121, .106, .537)
                                         : o.radius * (o.top - floor > 2.862 ? .87 : .68);
                    if (V::DistSquared2D(o.center, a) < FMath::Square(size + radius))
                        return false;
                }
    return true;
}

bool Doorstep::open(const FValley &v, V point, bool balcony) const
{
    if (!clear(v, point, .312, balcony))
        return false;
    if (balcony)
        return true;
    // Reserve a boot's length on all sides of a ledge, even when the
    // launch began on a flat patch immediately above the water.
    V p = v.groundAt(point.X, point.Y);
    if (v.landNormal(p.X, p.Y, .654).Z < .81 || v.avoid(p, .07, false) > p.Z + .531)
        return false;
    for (V d : {X, -X, Y, -Y})
    {
        V q = p + d * .46;
        if (fabs(v.height(q.X, q.Y) - p.Z) > .396 || v.height(q.X, q.Y) < v.water(q.X, q.Y))
            return false;
    }
    return true;
}

V Doorstep::slide(const FValley &v, V from, V drift, double radius) const
{
    // Preserve the vertical state of a ballistic body. Test the entire
    // planar segment, then slide along a tangent with reduced speed.
    drift.Z = 0.;
    if (drift.IsNearlyZero(.0000001))
        return from;
    int pieces = FMath::Clamp(FMath::CeilToInt(drift.Size2D() / .141), 1, 24);
    V step = drift / double(pieces);
    for (int i = 0; i < pieces; ++i)
    {
        V next = from + step;
        if (!clear(v, next, radius, deck))
        {
            bool moved = false;
            for (double angle : {29., -29., 58., -58., 77., -77.})
            {
                V test = from + step.RotateAngleAxis(angle, Z) * cos(FMath::DegreesToRadians(angle));
                if (!clear(v, test, radius, deck))
                    continue;
                next = test;
                moved = true;
                break;
            }
            if (!moved)
                return from;
        }
        from = next;
    }
    return from;
}

void Doorstep::airborne()
{
    mode = Travel::Flying;
    orders.dismiss();
    orders.talk = 0.;
    orders.exchange = 3.;
    orders.transfer = -1;
    pip.ready = pip.aboard = false;
    pip.petTime = 5.;
    pip.invitation = pip.pawGame = false;
    pip.blocked = 0.;
    deck = separate = wasHeld = mountReady = false;
    stable = true;
    sinceMount = 100.;
    gait = walk = sideStep = crouch = hat = tilt = 0.;
    startFrames = 1.e3;
    sprintLead = .0;
    collision = {};
    crashes = 0;
    lastStride = V::ZeroVector;
    arrival = Arrival::Step;
    boardingStyle = Boarding::Porch;
    balance = WeightShift{};
    for (auto &print : footprint)
        print.loaded = false;
    hold = age = intensity = danger = sink = incidence = load = brushing = 0.;
    repose = Rest{};
    entrySpeed = carry = bank = airTime = spin = wobble = settled = 0.;
    momentum = broomV = V::ZeroVector;
    rag.contact = rag.spin = rag.movement = 0.;
}

void Doorstep::start(FValley &v, bool restart)
{
    const V feet = porch.at({-2.42, -.069, 0.});
    v.warp(feet + Z * HipHeight, porch.heading, 0., v.zoom);
    if (restart)
    {
        orders.begin(true, 0);
        v.homes.arrivals = 0;
        v.target = v.audio.delivered = mounts = spills = dismounts = 0;
        v.audio.chime = 100.;
        maxGap = recovery = 0.;
    }
    v.pos = feet + Z * HipHeight;
    v.dist = V::Dist(v.pos, orders.objective(v));
    v.notice = v.hintTime = 0.;
    v.reading = v.legend = false;
    v.idleTime = 10.;
    v.guide = true;
    v.clearance = 2.2;
    mode = Travel::Walking;
    deck = true;
    facingYaw = cameraYaw = bodyYaw = porch.heading;
    cameraTilt = -8.7;
    facing = FRotator(4., porch.heading, 0.);
    broom = porch.dock();
    pip.home(porch);
    v.audio.foley.call(.89, 1.019);
    v.cam->GetCameraComponent()->NotifyCameraCut();
}

void Doorstep::controls(FValley &v, FlightInput &k, double dt)
{
    if (v.reading)
    {
        if ((stranded() || mode == Travel::Mount || mode == Travel::Leap) && (k.home || k.launch))
        {
            k.launch = 0;
            k.home = false;
            k.chart = true;
            v.hint = stranded() ? TEXT("Find your broom first") : TEXT("Finish your landing first");
            v.hintTime = 1.9;
        }
        return;
    }
    if (orders.chatting())
    {
        if (k.quit)
        {
            orders.dismiss();
            v.audio.foldAge = 0.;
        }
        else if (k.pressed)
            orders.speak(v);
        k = FlightInput{};
        return;
    }
    if (stranded() && (k.home || k.again))
    {
        v.hint = TEXT("Walk back to your broom");
        v.hintTime = 1.87;
        k.home = k.again = false;
    }
    if (k.home || (k.again && v.target == v.route.Num()) || k.chart)
        return;
    if (flying())
    {
        if (!k.interact)
            wasHeld = false;
        if (wasHeld || k.lift > 0. || sinceMount < .451)
            k.interact = false;
        if (k.interact)
            k.switchCruise = v.cruise = false;
        return;
    }
    k.switchCruise = false;
    if (!ready())
        return;
    if (k.pet && pip.canPet(v))
        pip.strokeStart(v);
    // A movement or interaction always releases the pose. There is no
    // cutscene or mandatory wait before the courier can walk on.
    if ((k.forward || k.brake || k.mount || k.pressed || k.steer || k.walkTurn || k.glance || k.drag) &&
        pip.petTime < 1.938)
    {
        pip.invitation = false;
        pip.petTime = 2.581 - .643 * sat((pip.petTime - .176) / .572);
    }
    if (k.drag)
    {
        cameraYaw = FRotator::NormalizeAxis(cameraYaw + k.mouseX * .257);
        cameraTilt = FMath::Clamp(cameraTilt + k.mouseY * .213, -56., 16.);
    }
    double pan = FMath::Clamp(k.walkTurn + k.glance, -1., 1.);
    cameraYaw = FRotator::NormalizeAxis(cameraYaw + dt * pan * 103.);
    if (k.pressed && orders.closest(v, Reach) >= 0)
    {
        orders.speak(v);
        return;
    }
    if (k.pressed || k.mount)
    {
        if (V::Dist(v.pos, broom) < Reach)
            ride(v);
        else
        {
            v.hintTime = 1.74;
            v.hint = separate ? TEXT("Find your broom in the grass") : TEXT("Walk closer to your broom");
        }
    }
}

namespace
{
// Keep the long ends of a deflected broom clear of the moving rider.
// Resolve at the same rate as the fall. A shaft that spins broadside
// can strike a boot even when its centre has receded several metres.
void partBrush(Doorstep &d, const FValley &v, double dt)
{
    const bool roll = d.mode == Travel::Tumble;
    // When one end hits a rock first, the rebound or pull towards
    // a safe shelf can put the centre of the broom on the far side
    // of the rider. Keep the same side of the release until the
    // hands let it turn. Otherwise the handle cuts through the neck
    // during the transition from the guided swing to the free body.
    if (d.collision.hit && (roll || d.mode == Travel::Leap) && d.recovery < .381)
    {
        const V delta = d.broom - v.pos;
        const V outward = -d.rollSide * (Z ^ forwardOf(d.startYaw));
        const double phase = d.recovery;
        const double range = smooth(3.4, 1.87, delta.Size());
        // If the pommel is already slipping behind the rider on a
        // bank it will clear her back before it swings free. Preserve
        // that skid instead of pushing it across the fall line.
        const double aft = -(delta | forwardOf(d.startYaw));
        const double rearGap = aft * .21 / FMath::Max(.034, phase + dt);
        const bool bank = d.arrival == Doorstep::Arrival::Bank;
        const double steer = bank ? smooth(1.41, 1.13, rearGap) : 1.;
        // On a bank the brush is already sliding along the slope.
        // Free it once the saddle has passed. A longer sideways push
        // can send it back across the passenger's landing site.
        const double release = bank ? smooth(.251, .174, phase) : smooth(.381, .233, phase);
        const double hold = smooth(.028, .102, phase) * release * range * steer;
        const double gap = (bank ? .878 : 1.231) * smooth(.021, .164, phase) - (delta | outward);
        if (gap > .0 && hold > .0)
        {
            V shift = outward * (hold * FMath::Min(14.2 * dt, gap));
            const V target = d.broom + shift;
            if (d.footHeight(v, target) > target.Z - .173)
            {
                const V hill = d.footNormal(v, target.X, target.Y, .189);
                shift -= hill * FMath::Min(.0, shift | hill);
            }
            d.broom += shift;
            const V along = shift.GetSafeNormal();
            d.broomV -= along * (FMath::Min(.0, d.broomV | along) * hold);
        }
    }
    if (!d.collision.hit || (!roll && d.mode != Travel::Rise) || V::DistSquared(v.pos, d.broom) > 25.)
        return;
    const double spread = roll ? smooth(.166, .298, d.recovery) : smooth(1.26, .68, d.age);
    if (spread <= .0)
        return;
    const V line = d.facing.Vector();
    const V away = (d.broom - v.pos).GetSafeNormal2D(1.e-7, -d.rollSide * (Z ^ forwardOf(d.startYaw)));
    const V hips = roll ? d.rag.ball[Spill::Pelvis].p : v.pos - .432 * Z;
    // Include the path of the loose hem, not just the rigid body.
    // Transfer only the velocity into the active contact plane.
    const double room = roll ? .993 : FMath::Lerp(.977, .487, smooth(.31, 1.14, d.age));
    V correction = V::ZeroVector;
    auto avoid = [&](V point, double radius, bool curved = false) {
        const V base = d.broom + correction;
        const double along = FMath::Clamp((point - base) | line, -2.09, 1.38);
        const V offset = curved && along > .0 ? d.facing.RotateVector(Livery::shaft(along)) : along * line;
        const V delta = base + offset - point;
        const double clearance = radius + .104 + .207 * smooth(-.594, -1.836, along);
        if (delta.SizeSquared() >= clearance * clearance)
            return;
        const V out = delta.GetSafeNormal(1.e-7, away);
        const double push = clearance - delta.Size();
        // Redirect a downward correction at the floor. On a steep
        // face the tangent to the bank still has room for a skid.
        const double floor = d.footHeight(v, base);
        V shift = out * push;
        if (base.Z + shift.Z < floor + .194)
        {
            const V normal = d.footNormal(v, base.X, base.Y, .314);
            shift -= normal * FMath::Min(.0, shift | normal);
            if (shift.SizeSquared() < .41 * push * push)
                shift += (away - normal * (away | normal)) * (.711 * push);
        }
        correction += shift;
    };
    // Pip can arrive at the same ledge before Lark. Let the loose
    // broom give way during the descent as well as when settling.
    // Use the same collision shapes in studies without the paw rig.
    if (d.pip.ready && !d.pip.aboard && d.pip.hop > .13 && V::DistSquared(d.pip.pos, d.broom) < 11.)
    {
        const V along = forwardOf(d.pip.yaw);
        avoid(d.pip.pos + .195 * Z, .456, true);
        avoid(d.pip.pos + .286 * along + .301 * Z, .384, true);
        avoid(d.pip.pos - .183 * along + .082 * Z, .274, true);
        // The tip curls up nearly 20 cm above the shaft. Keep that
        // swept arc clear of the forepaws as Pip steps down a bank.
        avoid(d.pip.pos + along * .199 + .045 * Z, .301, true);
    }
    avoid(hips, room);
    if (roll)
    {
        for (int i : {Spill::Head, Spill::Rib, Spill::Satchel, Spill::KneeL, Spill::KneeR,
                      Spill::FootL, Spill::FootR, Spill::HandL, Spill::HandR})
        {
            const auto &part = d.rag.ball[i];
            avoid(part.p, part.radius + (i == Spill::FootL || i == Spill::FootR ? .344 : .274));
        }
    }
    if (correction.IsNearlyZero(.00001))
        return;
    const V push = correction.GetClampedToMaxSize(12.6 * dt) * spread;
    d.broom += push;
    d.broom.Z = FMath::Max(d.broom.Z, d.footHeight(v, d.broom) + .157);
    const V axis = correction.GetSafeNormal();
    d.broomV -= axis * (FMath::Min(.0, d.broomV | axis) * spread);
    d.settled = .0;
}
} // namespace

void Doorstep::step(FValley &v, const FlightInput &keys, double dt)
{
    age += dt;
    sinceMount += dt;
    pip.petTime += dt;
    if (pip.pawGame)
        pip.gameClock = FMath::Min(2.581, pip.gameClock + dt);
    if (flying())
    {
        approach(v, keys, dt);
        return;
    }
    v.speed = v.acceleration = v.pitch = v.roll = v.rollSpeed = v.yawRate = v.liftSpeed = 0.;
    v.boost *= exp(-7.2 * dt);
    v.cruise = false;
    if (mode != Travel::Walking)
    {
        balance = WeightShift{};
        // A running mount still has a final stride to finish. Other
        // transitions start a new performance when she lands.
        if (mode != Travel::Mount || boardingStyle != Boarding::RunningVault || age >= .213)
        {
            sprintLead = .0;
            startFrames = 1.e3;
            for (auto &print : footprint)
                print.loaded = false;
        }
        repose = Rest{};
    }
    if (mode == Travel::Mount)
        saddleUp(v, dt);
    else
    {
        if (mode == Travel::Walking)
            stroll(v, keys, dt);
        else
            unseat(v, dt);
        skate(v, dt);
        partBrush(*this, v, dt);
        if (separate)
        {
            recovery += dt;
            maxGap = FMath::Max(maxGap, V::Dist(v.pos, broom));
        }
        mountReady = ready() && V::Dist(v.pos, broom) < Reach;
    }
    if (!flying())
        v.yaw = v.course = bodyYaw;
}

void Doorstep::Rest::advance(bool quiet, bool outdoors, bool winter, double dt)
{
    if (beat == Still)
    {
        waiting = quiet ? waiting + dt : .0;
        const double pause = count == 0 ? (winter ? 2.07 : 7.79) : 15.39 + 3.12 * sin(1.893 * count);
        if (waiting < pause)
            return;
        beat = winter && count % 2 == 0 ? Cold : !outdoors || count % 2 == 1 ? Gloves : Breathe;
        ++count;
        release = 1.;
        time = weight = waiting = .0;
    }
    // The actor enters and leaves the same pose in both cameras.
    // A step or interaction can cut short any part of the take.
    time += dt;
    if (!quiet || release < 1.)
        release = FMath::Max(.0, release - 3.89 * dt);
    weight = smooth(.0, .48, time) * smooth(5.083, 4.338, time) * smooth(.0, 1., release);
    if (release <= .0 || time >= 5.083)
    {
        beat = Still;
        weight = .0;
    }
}

void Doorstep::stroll(FValley &v, const FlightInput &k, double dt)
{
    bool moving = ready();
    double pace = k.rush ? 4.79 : WalkRate;
    V ahead = forwardOf(cameraYaw), right = Z ^ ahead;
    V wish = (ahead * double(int(k.forward) - int(k.brake)) + right * k.steer).GetSafeNormal();
    if (!moving)
        wish = V::ZeroVector;
    if (separate && !deck && !wish.IsNearlyZero() && settled > .0 && V::DistSquared2D(v.pos, broom) < 15.)
    {
        // On foot, leave a stride of room for the fallen shaft. The
        // floating broom has its own following behaviour. A drive
        // along the last metre of bristles would stop short of the
        // saddle, so glance round that end and into mounting reach.
        const V axis = facing.Vector();
        const V flat(axis.X, axis.Y, .0);
        const double along = FMath::Clamp(((v.pos - broom) | flat) / FMath::Max(.001, flat.SizeSquared()),
                                          -2.082, 1.36);
        const V at = broom + along * axis;
        const double rise = at.Z - v.pos.Z + HipHeight;
        const double present = smooth(-.268, -.069, rise) * smooth(1.867, 1.478, rise) *
                               smooth(.0, .149, settled);
        const V normal = (v.pos - at).GetSafeNormal2D(1.e-12, Z ^ forwardOf(facing.Yaw));
        const double closing = -(wish | normal);
        if (closing > .0 && present > .0)
        {
            const double end = smooth(-.799, -1.49, along);
            const double room = V::Dist2D(v.pos, at) - (.597 + .184 * end);
            const double slow = smooth(.216 + pace * .142, .0, room);
            const double deflect = slow * present * closing;
            wish += normal * deflect;
            const double steer = smooth(1.579, 2.135, V::Dist(v.pos, broom));
            if (steer > .0)
            {
                V arc = Z ^ normal;
                if ((arc | wish) < -.001 || (fabs(arc | wish) <= .001 && (arc | flat) * along > .0))
                    arc = -arc;
                wish += arc * (steer * deflect * smooth(.874, .217, wish.Size()));
            }
            wish = wish.SizeSquared() < .00016 ? V::ZeroVector : wish.GetClampedToMaxSize(1.);
        }
    }
    // No input lock after a fall. A step, conversation or stroke of
    // the kitten releases the gesture and it cannot restart mid-take.
    if (brushing > .0 &&
        (brushing < 1. || age > 3.41 || !moving || !wish.IsNearlyZero() || pip.stroke() > .0 || mountReady))
        brushing = FMath::Max(.0, brushing - 4.61 * dt);
    const bool quiet = moving && !separate && brushing <= .0 && wish.IsNearlyZero() && walk < .031 &&
                       pip.petTime > 2.816 && orders.talk < .001 && orders.transfer < 0;
    repose.advance(quiet, !deck || porch.local(v.pos).Y < .42, !deck && v.homes.snow.nearby(v.pos), dt);
    const V before = v.pos;
    balance.time += dt;
    // An immediate restart should pick up the step in progress. Ease
    // off its targets over a little under half a swing instead of
    // dropping both locks on the frame that movement resumes.
    if (balance.stopping && !wish.IsNearlyZero())
        balance.resume += dt;
    if (balance.stopping && (balance.time > balance.finish + .042 || balance.resume >= .147))
        balance.stopping = false;
    if (balance.starting && (startFrames >= 10.6 || wish.IsNearlyZero()))
        balance.starting = false;
    if (balance.pushed && wish.IsNearlyZero() && moving && walk > .184 && pip.stroke() <= .0)
        balance.measure(v, false, dt);
    balance.pushed = !wish.IsNearlyZero();
    if (!k.rush || wish.IsNearlyZero() || startFrames > 16.)
        sprintLead = FMath::Max(.0, sprintLead - 4.98 * dt);
    if (!balance.starting && walk < .016 && !wish.IsNearlyZero() && momentum.Size2D() < .05)
    {
        startFrames = .0;
        sprintLead = k.rush ? 1. : .0;
        balance.measure(v, true, dt);
        gait = UE_TWO_PI * (1. - FirstTravel / 27.);
        for (auto &print : footprint)
            print.loaded = false;
    }
    // A sprint from rest into a hard reversal needs a pivot before
    // the push. Keep the direction live and let the turn bring the
    // hips around instead of running backwards through a planted heel.
    if (sprintLead > .0 && startFrames < 4. && !wish.IsNearlyZero())
    {
        const double turn = fabs(FMath::FindDeltaAngleDegrees(bodyYaw, wish.Rotation().Yaw));
        pace *= 1. - .94 * sprintLead * smooth(32., 146., turn) * smooth(4., 1.74, startFrames);
    }
    momentum = FMath::Lerp(momentum, pace * wish, follow(wish.IsNearlyZero() ? 16. : 11.9, dt));
    momentum.Z = 0.;
    v.pos = slide(v, before, momentum * dt, .262);
    v.pos.Z = footHeight(v, v.pos) + HipHeight;
    double speed = V::Dist2D(v.pos, before) / dt;
    if (speed < .04)
        momentum *= exp(-11. * dt);
    walk += (speed - walk) * follow(13.8, dt);
    double last = gait;
    const double running = strideMix();
    advanceStride(speed * dt, FMath::Lerp(WalkStep, RunStep, running));
    if (FMath::FloorToInt(gait / UE_PI) > FMath::FloorToInt(last / UE_PI))
    {
        V p = porch.local(v.pos);
        double woven =
            deck ? smooth(1.09, .847, FMath::Square((p.X + .46) / 2.834) + FMath::Square((p.Y - 5.682) / 1.52))
                 : .0;
        v.audio.foley.step(deck, speed, cos(gait), woven, v.homes.snow.cushion(v, v.pos));
    }
    if (orders.chatting() || orders.transfer >= 0)
    {
        int contact = orders.chatting() ? orders.speaker : orders.sender(orders.transfer);
        facingYaw = (orders.person(v, contact) - v.pos).Rotation().Yaw;
    }
    else if (pip.petTime < 1.956)
        facingYaw = pip.petYaw;
    else if (!wish.IsNearlyZero())
        facingYaw = wish.Rotation().Yaw;
    else if (fabs(k.walkTurn) > .1)
        facingYaw = cameraYaw;
    double delta = FMath::FindDeltaAngleDegrees(bodyYaw, facingYaw);
    // Keep translating as soon as the player moves, but let the arm
    // release Pip before following a sharp change of direction.
    const double turnWeight = pip.stroke() > .0 && pip.petTime > 1.938 ? .094 + .906 * pip.letGo() : 1.;
    bodyYaw = FRotator::NormalizeAxis(bodyYaw +
                                      turnWeight * FMath::Clamp(delta * follow(15., dt), -528. * dt, 528. * dt));
    // A stance is fixed to the floor even as the camera turns. The
    // leading and trailing ankle rotate around that print in the pose.
    V forward = forwardOf(bodyYaw);
    for (int i = 0; i < 2; ++i)
    {
        auto &print = footprint[i];
        double phase = FMath::Frac(gait / UE_TWO_PI + i * .5);
        if (phase > .81)
            phase -= 1.;
        if (phase > FMath::Lerp(.651, .355, running) || phase < FMath::Lerp(-.054, -.144, running) || walk < .03)
            print.loaded = false;
        else if (!print.loaded)
        {
            print.loaded = true;
            // Gallop takes two opening strides before the repeating
            // three-stride sequence. Measure each footprint in the
            // film's own cadence, including the longer second reach.
            // Tools/Motion/gallop.py fits these distances in metres.
            constexpr double Opening[] = {.146, .183, .224, .231};
            constexpr double Cycle[] = {.164, .091, .155, .077, .113, .177};
            const int mark = FMath::RoundToInt(2. * (gait / UE_TWO_PI - phase));
            const double filmed = startFrames < 58. && mark >= 2 && mark < 6 ? Opening[mark - 2] : Cycle[mark % 6];
            // Leave room for the sole to rock over the toe while the
            // knee is still carrying the weight of the trailing leg.
            const double reach = FMath::Lerp(i ? .099 : .136, filmed, .673);
            const double heel = FMath::Lerp(i ? .37 : .387, reach, running);
            const double step = FMath::Lerp(WalkStep, RunStep, running);
            const double track = FMath::Lerp(i ? .041 : -.043, i ? .022 : -.026, running);
            // During a cut the hips can still face the previous line
            // of travel. Forecast the strike along the moving centre.
            const V path = FMath::Lerp(forward, momentum.GetSafeNormal2D(), .69 * running)
                               .GetSafeNormal(1.e-9, forward);
            print.position = v.pos + path * (heel - 2. * step * phase) + (Z ^ path) * track;
            print.yaw = bodyYaw;
        }
    }
    double lean = (Z ^ forward) | momentum;
    sideStep += follow(10., dt) * (lean - sideStep);
    crouch *= exp(-11.6 * dt);
    hat *= exp(-8.3 * dt);
}
