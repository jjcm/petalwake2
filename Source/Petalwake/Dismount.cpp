#include "Doorstep.h"
#include "BroomFloor.h"
#include "Valley.h"

using namespace Spring;

void Doorstep::approach(FValley &v, const FlightInput &k, double dt)
{
    const double entered = v.liftSpeed;
    const V start = v.pos;
    v.fly(k, dt);
    if (!flying())
        return;
    const V motion = (v.pos - start) / dt;
    double floor = v.floorZ(v.pos.X, v.pos.Y);
    bool balcony = porch.above(v.pos, .47);
    if (balcony)
        floor = porch.base.Z;
    double altitude = v.pos.Z - floor;
    stable = altitude < 16. && open(v, v.pos, balcony);
    V normal = balcony ? Z : v.door.footNormal(v, v.pos.X, v.pos.Y, .71);
    V along = forwardOf(v.course);
    // A descent matching the hillside is gentle. A level broom hitting a
    // rising hill isn't. Remember the incoming normal speed through the
    // broom's last automatic impulse so a late dive cannot erase the load.
    double closing = -(motion | normal) + FMath::Max(0., motion.Z - entered) * normal.Z;
    double grade = FMath::RadiansToDegrees(atan2(-(along | normal), normal.Z));
    sink = FMath::Max(sink * exp(-dt * 2.17), FMath::Max(0., closing));
    bank = FMath::Max(bank * exp(-dt * 3.2), fabs(v.roll));
    incidence = FMath::Max(incidence * exp(-dt * 3.2), fabs(v.pitch - grade));
    double slip = FMath::FindDeltaAngleDegrees(v.course, v.yaw);
    entrySpeed = motion.Size2D();
    // A sudden stop throws the rider forward. Bleed that error off more
    // slowly than the shaft decelerates under emergency braking.
    carry = FMath::Max(carry * exp(-dt * 4.12), entrySpeed);
    // Compare kinetic energy along each support axis to the impulse a
    // stride, knee and planted foot can absorb. The normal axis has a
    // little slack for stepping off a hovering saddle.
    danger = FMath::Square(carry / 9.4) + FMath::Square(FMath::Max(0., sink - 1.79) / 5.67) +
             FMath::Square(bank / 47.) + FMath::Square(incidence / 52.) + FMath::Square(slip / 15.);
    hold = k.interact ? FMath::Min(Hold, hold + dt) : 0.;
    if (hold < Hold || !stable || altitude > (balcony ? 2.65 : 2.06) || v.liftSpeed > 3.7)
        return;
    deck = balcony;
    momentum = motion;
    leap(v);
}

void Doorstep::leap(FValley &v)
{
    ++dismounts;
    age = 0.;
    mode = Travel::Leap;
    vaultTime = 0.;
    hold = 0.;
    v.audio.foley.spring(false);
    v.cruise = v.attached = false;
    load = danger;
    separate = load > 1.;
    arrival = separate ? (load < 3.41 && sink < 9.6 && bank < 36. ? Arrival::Roll : Arrival::Spill)
                       : carry > 5.1 ? Arrival::Stride
                       : sink > 3.42 || fabs(v.pitch) > 12. || carry > 2.54 ? Arrival::Hop
                                                                             : Arrival::Step;
    if (separate)
        ++spills;
    intensity = smooth(.76, 6.8, load);
    rollSide = fabs(v.roll) > 2. ? FMath::Sign(v.roll) : sin(v.yaw * .113) < 0. ? -1. : 1.;
    releaseAt = v.pos;
    recovery = brushing = 0.;
    bodyYaw = facingYaw = startYaw = v.yaw;
    // An immediate strike after a reset can precede the first flight
    // view. Start behind the new heading in that case. view() resolves
    // its own boom against the terrain before drawing the first frame.
    if (v.initializeCamera)
    {
        cameraYaw = v.yaw;
        cameraTilt = -9.;
        focus = v.pos;
        camera = focus - FRotator(cameraTilt, cameraYaw, .0).Vector() * 4.3;
    }
    else
    {
        cameraYaw = v.cam->GetActorRotation().Yaw;
        cameraTilt = FMath::Clamp(v.cam->GetActorRotation().Pitch, -68., 39.);
        camera = v.cam->GetActorLocation() * .01;
        focus = camera + v.cam->GetActorForwardVector() * V::Dist(camera, v.pos);
    }
    onLaunch = facing = FRotator(v.pitch, v.yaw, v.roll);
    V forward = forwardOf(v.course), side = rollSide * (Z ^ forward);
    double forwardSpeed = FMath::Min(13.4, entrySpeed * (.849 - intensity * .307));
    double lift = FMath::Clamp(2.169 - .173 * sink + .116 * momentum.Z - 1.71 * intensity, -4.54, 2.47);
    double across = FMath::Clamp((momentum | side) * .381 + 1.4 + .093 * forwardSpeed, .942, 3.41);
    momentum = forward * forwardSpeed + side * across + Z * lift;
    airTime =
        (lift + sqrt(lift * lift + 2. * 12.7 * FMath::Max(.029, v.pos.Z - footHeight(v, v.pos) - HipHeight))) /
        12.7;
    airTime = FMath::Clamp(airTime, .173, .79);

    broom = v.pos + Z * (.048 * sin(v.clock * 2.));
    broomV = forward * (separate ? FMath::Clamp(8.1 + .625 * entrySpeed, 11., 28.) : forwardSpeed) -
             side * (separate ? 5.9 + intensity * 3.2 : .41) +
             Z * (separate ? 2.4 - .24 * FMath::Min(sink, 14.) : .631);
    spin = separate ? -rollSide * (217. + 16.6 * forwardSpeed) : -rollSide * 36.;
    wobble = separate ? 166. + 128. * intensity : -11.;
    settled = gait = walk = sideStep = hat = crouch = 0.;
    v.boost = 0.;
    v.speed = v.yawRate = v.rollSpeed = v.acceleration = v.roll = v.liftSpeed = v.pitch = 0.;
    v.steerHold = v.liftHold = v.liftTrim = v.turnArc = v.shoulder = v.shoulderRate = 0.;
    v.levelOut = {};
    v.orbitView = LookAround{};
    v.touching = false;
    v.impact = WaterEntry{};
}

void Doorstep::unseat(FValley &v, double dt)
{
    if (mode == Travel::Leap)
    {
        if (collision.hit)
        {
            // The point of impact can be many metres above a walkable
            // shelf. Start the ragdoll in the air after the recoil.
            const double elapsed = FMath::Min(age, airTime);
            const double ground = footHeight(v, v.pos) + HipHeight;
            const bool inAir = v.pos.Z > ground + .22 || !clear(v, v.pos, .286, false);
            V next = inAir ? v.pos + momentum * dt : slide(v, v.pos, momentum * dt, .28);
            momentum.Z -= 14.62 * dt;
            const double arc = v.pos.Z + (momentum.Z + 7.31 * dt) * dt;
            if (inAir)
            {
                // Tangential recoil from one surface can carry her
                // into a second face. On a near-vertical wall a metre
                // of vertical clearance leaves only a handspan for
                // the shoulder. Measure the gap along its normal too.
                const V normal = footNormal(v, next.X, next.Y, .31);
                const double gap = arc - footHeight(v, next);
                const bool shoulder = normal.Z < .42 && gap * normal.Z < .542;
                if (normal.Z < .76 && (gap < HipHeight || shoulder))
                {
                    const V out = normal.GetSafeNormal2D();
                    const double into = FMath::Min(.0, momentum | out);
                    momentum -= out * (1.28 * into);
                    next = v.pos + momentum * dt;
                }
            }
            next.Z = FMath::Max(footHeight(v, next) + HipHeight, arc);
            v.pos = next;
            bodyYaw = FRotator::NormalizeAxis(startYaw + rollSide * 11. * smooth(.0, .182, elapsed));
            if (elapsed >= airTime || (age >= .081 && !inAir))
            {
                vaultTime = age;
                mode = Travel::Tumble;
                crouch = .99;
                age = .0;
                rag.release(v, momentum, intensity, rollSide);
                v.audio.foley.call(1.948, 1.087);
            }
            return;
        }
        momentum.Z -= 12.7 * dt;
        v.pos = slide(v, v.pos, momentum * dt, .259);
        v.pos.Z += (momentum.Z + 6.35 * dt) * dt;
        double ground = footHeight(v, v.pos) + HipHeight;
        double turn = FMath::Clamp(onLaunch.Roll * .29 - 14. * rollSide, -28., 28.);
        bodyYaw = FRotator::NormalizeAxis(startYaw + turn * smooth(0., airTime, age));
        double floorRise = ground - v.pos.Z;
        if ((floorRise >= 0. && (momentum.Z <= 0. || age > .086)) || (age > .881 && floorRise > -.11))
        {
            vaultTime = age;
            v.pos.Z = ground;
            // A falling foot and a descending hillside can travel at
            // nearly the same speed. Only the motion into the ground
            // should compress the legs or push the rider into a roll.
            V normal = deck ? Z : v.door.footNormal(v, v.pos.X, v.pos.Y, .47);
            double normalSpeed = FMath::Max(0., -(momentum | normal));
            crouch = FMath::Clamp(.154 + .119 * normalSpeed + .19 * load, .18, .996);
            age = 0.;
            // A jump can still meet a lower shelf than the foot of the
            // approach. Include that impact, not just the launch sample.
            constexpr double Catch = 6.49;
            if (!separate && normalSpeed > Catch)
            {
                load = FMath::Square(normalSpeed / Catch);
                separate = true;
                ++spills;
                arrival = normalSpeed < 9.6 ? Arrival::Roll : Arrival::Spill;
                intensity = smooth(5.6, 11., normalSpeed);
                broomV = forwardOf(startYaw) * 11. + Z * 1.186;
            }
            v.audio.foley.impact(crouch, separate);
            if (separate)
            {
                v.audio.foley.call(1.948, 1.087);
                mode = Travel::Tumble;
                rag.release(v, momentum, intensity, rollSide);
            }
            else
            {
                mode = Travel::Runout;
                momentum.Z = 0.;
                momentum *= .894;
                walk = momentum.Size2D();
                gait = .36;
            }
        }
        return;
    }
    if (mode == Travel::Tumble || mode == Travel::Rise)
    {
        if (mode == Travel::Tumble)
        {
            rag.advance(v, dt);
            // The brim catches the airstream at impact. Free it
            // before the shoulder brings the head down to the slope.
            hat = smooth(.0, .194, age);
            // Let the arms and boots unload before matching a push-off.
            // Keep the time cap in case the slope sustains a long slide.
            const bool supported = rag.movement < 1.28 && rag.quietTime >= .386 && rag.armSupport >= .061;
            const bool clearToRise = !collision.hit ||
                                     (v.pos.Z <= footHeight(v, v.pos) + HipHeight + .05 &&
                                      clear(v, v.pos, .259, false) && rag.contact > .032);
            // A long descent may spend the whole ordinary timeout in
            // freefall. Require sustained contact and loss of momentum
            // on the new ledge before considering the get-up.
            const double restSpeed = .512 + .66 * smooth(2.12, 2.78, age);
            // After a long drop the cap on tumble time may have
            // expired in midair. A raised forearm still has to fall
            // after the torso stops. Give it a short settling window,
            // unless both arms are supported or a long slide has ended.
            const bool limbsDown = rag.armSupport >= .061 || rag.quietTime >= .49 || rag.contact > .53;
            // A tall drop can use up the tumble clock before the first
            // touch. Let the upper arm swing down past the ribs while
            // the lower arm and boots take the weight on the new slope.
            const bool weightOnGround = (rag.contact >= .318 && rag.quietTime >= .292) ||
                                        (rag.quietTime >= .79 && rag.contact >= .183);
            const bool rested = !collision.hit ||
                                (rag.quietTime >= .138 && rag.movement < restSpeed &&
                                 ((weightOnGround && limbsDown) || age > 7.16));
            if (clearToRise && rested && (age > 2.36 || (age > .962 + .474 * intensity && supported)))
            {
                mode = Travel::Rise;
                age = 0.;
                momentum = V::ZeroVector;
                rag.choose(v);
                settleHandle(v);
                tilt = bodyYaw;
                // Leave most of a large turn to the first walking step.
                // Settle the boots first, with a glance toward the broom.
                const double destination = (broom - v.pos).Rotation().Yaw;
                facingYaw = FRotator::NormalizeAxis(
                    rag.rise.bearing +
                    FMath::Clamp(FMath::FindDeltaAngleDegrees(rag.rise.bearing, destination), -28., 28.));
                v.pos.Z = footHeight(v, v.pos) + HipHeight;
            }
        }
        else
        {
            const auto &rise = rag.rise;
            const double progress = age / rise.duration;
            crouch = smooth(.97, .494, progress);
            // Distinguish airborne, carried and seated. Once the hand
            // draws it from the grass the old contact is no longer at rest.
            hat = (1. - .528 * catchHat()) * (1. - wearHat());
            const double heading =
                tilt + FMath::FindDeltaAngleDegrees(tilt, rise.bearing) * smooth(.0, rise.match + .193, age);
            bodyYaw = FRotator::NormalizeAxis(heading + FMath::FindDeltaAngleDegrees(rise.bearing, facingYaw) *
                                                            smooth(.816, 1., progress));
            if (progress >= 1. && summonTime() >= FinishHat)
            {
                age = 0.;
                mode = Travel::Walking;
                brushing = 1.;
            }
        }
        return;
    }
    V before = v.pos;
    momentum *= exp(-dt * (3.6 + 2.14 * smooth(.1, .66, age)));
    v.pos = slide(v, before, momentum * dt, .263);
    v.pos.Z = footHeight(v, v.pos) + HipHeight;
    double stride = V::Dist2D(v.pos, before);
    walk += follow(16., dt) * (stride / dt - walk);
    double previousGait = gait;
    gait += stride * UE_PI / .83;
    if (FMath::FloorToInt(gait / UE_PI) > FMath::FloorToInt(previousGait / UE_PI))
        v.audio.foley.step(deck, walk, cos(gait), .0, v.homes.snow.cushion(v, v.pos));
    // When stepping off a hover most of the impulse is sideways.
    // Let her clear the saddle without spinning to follow that step.
    double desired = startYaw + smooth(1.1, 4.1, entrySpeed) * smooth(.38, 1.34, walk) *
                                    FMath::FindDeltaAngleDegrees(startYaw, momentum.Rotation().Yaw);
    bodyYaw = FRotator::NormalizeAxis(bodyYaw + follow(7.8, dt) * FMath::FindDeltaAngleDegrees(bodyYaw, desired));
    crouch *= exp(-dt * 5.16);
    const double settleAfter = arrival == Arrival::Step ? .576 : arrival == Arrival::Hop ? .54 : .377;
    if (age > settleAfter && walk < .736)
    {
        age = 0.;
        facingYaw = bodyYaw;
        mode = Travel::Walking;
    }
}

void Doorstep::skate(FValley &v, double dt)
{
    if (!separate && deck && mode == Travel::Walking)
    {
        double f = follow(4.6, dt);
        broom = FMath::Lerp(broom, porch.dock() + Z * (.066 * sin(v.clock * 1.95)), f);
        facing.Yaw += f * FMath::FindDeltaAngleDegrees(facing.Yaw, porch.heading);
        // The bristles pass right across the path to the counter.
        // Lift the tail of the floating broom when Pip approaches it.
        V cat = porch.local(pip.pos) - porch.local(broom);
        double duck = pip.ready ? smooth(-.368, -1.274, cat.X) * smooth(.963, .447, fabs(cat.Y)) : 0.;
        double dockPitch = FMath::Lerp(4. + 2.71 * sin(v.clock * 1.518), -3.49, duck);
        facing.Pitch += follow(4.6 + 6.3 * duck, dt) * (dockPitch - facing.Pitch);
        facing.Roll += f * (2.8 * sin(v.clock * .938) - facing.Roll);
        return;
    }
    if (!separate)
    {
        V right = (Z ^ forwardOf(bodyYaw)) * rollSide;
        // Give the hands and the parcel room. Ease back to Lark's hip
        // while she talks, then lift the handle again before mounting.
        double wait = FMath::Max(orders.talk, orders.transfer >= 0 ? smooth(.98, .63, orders.exchange) : .0);
        V dest = v.pos - right * (.971 - .227 * wait) - forwardOf(bodyYaw) * (.145 + .727 * wait);
        dest.Z += .06 * sin(2.15 * v.clock) - .084 - .245 * wait;
        // Keep its forward momentum through the vault, then catch up
        // with the walking courier like a loosely held rein.
        double drag = mode == Travel::Leap ? 2.05 : 8.34;
        V prev = broom;
        V acceleration = (dest - broom) * drag * drag - 2. * drag * broomV;
        if (mode == Travel::Leap)
        {
            // As the boots sweep over, send the handle to the outside
            // of the *landing* hip. A slow spring tracking the jumping
            // hip alone leaves a hovering staff at eye level downhill.
            const double left = FMath::Clamp(airTime - age, .0, .218);
            const double descent = FMath::Min(.0, momentum.Z - 6.35 * left);
            const V forecast = dest + momentum.GetSafeNormal2D() * (momentum.Size2D() * left);
            const double grade = footHeight(v, forecast);
            const double target = FMath::Max(grade + .577, dest.Z + descent * left - .173);
            const double settle = smooth(.3, .059, left) * smooth(.041, .27, age);
            const double down = FMath::Lerp(6.7, 9.5, settle);
            acceleration.Z = FMath::Clamp((target - broom.Z) * down * down - 2. * down * broomV.Z,
                                         -39., 42.);
        }
        broomV += acceleration * dt;
        broom = slide(v, broom, broomV * dt, .139);
        // On a hard runout the broom's trailing end is still
        // dropping after Pip has landed. Arrest the fall above her.
        double above = footHeight(v, broom) + .346;
        if (pip.ready && !pip.aboard)
        {
            // The end of the broom can be a whole step uphill of
            // its pivot. Measure clearance at Pip's feet, using the
            // predicted landing point while the jump is in progress.
            V feet = pip.hop < 1. ? pip.landing : pip.pos;
            V cat = facing.UnrotateVector(feet - broom);
            double near = smooth(1.361, .483, fabs(cat.Y)) * smooth(3.177, 2.139, fabs(cat.X));
            double height = feet.Z + .57 + .309 * smooth(-.436, -1.68, cat.X);
            above = FMath::Lerp(above, FMath::Max(above, height), near);
        }
        broom.Z = FMath::Max(above, prev.Z + broomV.Z * dt);
        if (mode == Travel::Walking && V::Dist(v.pos, broom) > 1.77)
        {
            // Slip above a low rail if the two paths have forked.
            double rise = FMath::Clamp(v.avoid(broom, .052, false) + .628, v.pos.Z, v.pos.Z + 1.11);
            broom = FMath::Lerp(broom, V(v.pos.X, v.pos.Y, rise), follow(3.1, dt));
        }
        spin *= exp(-4.71 * dt);
        double f = follow(mode == Travel::Leap ? 3.1 : 6.5, dt);
        facing.Yaw += spin * dt + f * FMath::FindDeltaAngleDegrees(facing.Yaw, bodyYaw);
        facing.Pitch += f * (3.21 + 2.8 * sin(2.17 * v.clock) - 11.74 * wait - facing.Pitch);
        facing.Roll += f * (7.6 * sin(v.clock * 1.17) - facing.Roll);
        if (mode == Travel::Runout || mode == Travel::Walking)
        {
            // A braking step can overtake the floating broom while
            // its tail is still turning into the wind. Keep the rein
            // taut across the last handspan. Remove only the closing
            // component of its velocity, leaving the swing intact.
            V normal = (Z ^ forwardOf(facing.Yaw)) * rollSide;
            V offset = v.pos - broom;
            double behind = smooth(-.176, -.846, offset | forwardOf(facing.Yaw));
            double keep = .548 + .176 * behind;
            double pinch = keep - (offset | normal);
            if (pinch > .0)
            {
                V at = slide(v, broom, -normal * pinch, .139);
                broom.X = at.X;
                broom.Y = at.Y;
                broomV -= normal * FMath::Max(.0, (broomV - momentum) | normal);
            }
        }
        return;
    }
    // A wall impact may leave the falling shaft above a cliff face.
    // The broom seeks the same shelf as Lark, while preserving an
    // actual walk back to the resting handle.
    const bool scattered = mode == Travel::Leap || mode == Travel::Tumble;
    if (collision.guideHandle ||
        (collision.hit && scattered && (!clear(v, broom, .269, false) || V::Dist2D(broom, v.pos) > 14.1)))
    {
        const bool glide = collision.guideHandle;
        V safe = glide ? collision.perch : collision.rest;
        if (!glide)
        {
            // Do not return along the same line as the falling rider.
            // Let the brush drift to one side while both fall toward
            // the same ledge. Preserve its sense of lateral motion.
            const V outward = (broom - v.pos).GetSafeNormal2D(1.e-8, -rollSide * (Z ^ forwardOf(startYaw)));
            const double cross = smooth(.116, .388, recovery) * smooth(4.31, 1.72, V::Dist2D(v.pos, broom));
            safe += outward * (3.63 * cross);
        }
        // A narrow ledge sometimes has only one walkable resting
        // spot, across the rider. Guide the shaft around her while
        // the perch is on the far side, then ease onto the final line.
        V aiming = safe;
        if (glide && collision.hit)
        {
            const V offset = broom - v.pos;
            const V end = safe - v.pos;
            const double distance = offset.Size2D();
            const V radial = offset.GetSafeNormal2D(1.e-8, -forwardOf(bodyYaw));
            const V destination = end.GetSafeNormal2D(1.e-8, radial);
            const double behind = smooth(.62, -.032, radial | destination);
            const double close = smooth(4.22, 2.41, distance) * smooth(2.78, 1.61, end.Size2D());
            if (behind * close > .0)
            {
                const V side = Z ^ radial;
                const double sense = (side | destination) < .0 ? -1. : 1.;
                const V waypoint = v.pos + 1.43 * radial + (1.32 * sense) * side;
                aiming = FMath::Lerp(safe, waypoint, behind * close);
            }
        }
        const V toward = V(aiming.X - broom.X, aiming.Y - broom.Y, .0);
        V wanted = (toward * 4.36).GetClampedToMaxSize(19.1);
        if (glide)
        {
            const V ahead = broom + toward.GetClampedToMaxSize(2.82);
            const double drift = smooth(.0, 2.16, toward.Size2D());
            double fly = FMath::Max(safe.Z, footHeight(v, ahead) + .83 * drift);
            if (V::DistSquared2D(ahead, v.pos) < 4.)
                fly += 1.34 * drift;
            wanted.Z = FMath::Clamp(5.47 * (fly - broom.Z), -39., 31.);
        }
        else
            wanted.Z = broomV.Z;
        broomV = FMath::Lerp(broomV, wanted, follow(glide ? 16.1 : 8., dt));
        if (!glide)
            broomV.Z = FMath::Max(-25., broomV.Z - 13.54 * dt);
        broom += broomV * dt;
        broom.Z = FMath::Max(footHeight(v, broom) + .187, broom.Z);
        if (glide && V::Dist(broom, safe) < .051 && broomV.Size() < .29)
        {
            // End the guided descent before applying the shaft's own
            // two-point ground test. Preserve the chosen walking line
            // even on the last few centimetres of a ledge.
            broom.X = safe.X;
            broom.Y = safe.Y;
            broomV = V::ZeroVector;
            collision.guideHandle = false;
        }
        facing.Yaw += dt * spin;
        if (glide && collision.hit)
        {
            // A short shelf may hold two boots and the shaft but not
            // the full length of the brush across it. Turn the broom
            // broadside on the way in so neither end sweeps her feet.
            const V across = safe - v.pos;
            const double near = smooth(3.32, 2.21, across.Size2D());
            const double tiltTo = (Z ^ across).Rotation().Yaw;
            const double change = FMath::FindDeltaAngleDegrees(facing.Yaw, tiltTo);
            const double arc = change > 90. ? change - 180. : change < -90. ? change + 180. : change;
            facing.Yaw += near * FMath::Clamp(arc * follow(10.4, dt), -211. * dt, 211. * dt);
        }
        facing.Pitch *= exp(-dt * 4.);
        spin *= exp(-dt * 2.);
        settled = .0;
        return;
    }
    if (settled > .45)
        return;
    // The handle can still skid a few centimetres after choosing a
    // reachable shelf. While she rises, check any remaining lateral
    // drift before it can carry the grip behind a rock or over a lip.
    if (collision.hit && mode == Travel::Rise && !pathToHandle(v, broom))
    {
        settleHandle(v);
        if (collision.guideHandle)
            return;
    }
    if (settled > .053)
    {
        // As spin and skid die away, ease the broom onto both ends.
        // Sample again after tipping so the contact remains accurate
        // even across two differently pitched facets.
        const double roll = follow(17.86, dt);
        const BroomFloor patch(*this, v, broom, facing.Quaternion());
        const double cant = FRotator::NormalizeAxis(facing.Pitch) + roll * FMath::RadiansToDegrees(patch.pitch);
        facing.Pitch = FMath::Clamp(cant, -59., 59.);
        const BroomFloor rest(*this, v, broom, facing.Quaternion());
        const double floor = footHeight(v, broom);
        const double level = FMath::Clamp(rest.height, floor + .052, floor + .723);
        broom.Z += roll * (level - broom.Z);
        settled += dt;
        spin = wobble = .0;
        broomV = V::ZeroVector;
        return;
    }
    // A face can reflect the shaft back across the rolling boots. Let
    // the binding skid sideways along the wall before that crossing.
    if (collision.hit && mode == Travel::Tumble && age < 1.81)
    {
        const V offset = broom - v.pos;
        const V away = offset.GetSafeNormal2D(1.e-8, -forwardOf(bodyYaw));
        const double room = smooth(3.54, 1.617, offset.Size());
        const V velocity = rag.ball[Spill::Pelvis].v;
        const double close = (velocity - broomV) | away;
        V tangent = Z ^ away;
        if ((tangent | velocity) > .0)
            tangent = -tangent;
        const double miss = FMath::Clamp(close + 1.82, .0, 9.63);
        const double force = room * smooth(.04, .21, age) * follow(15., dt);
        broomV += (away * miss + tangent * FMath::Min(miss, 4.11)) * force;
    }
    V before = broom;
    broomV.Z -= 13.54 * dt;
    broomV.X *= exp(-dt * .836);
    broomV.Y *= exp(-dt * .836);
    V next = slide(v, before, broomV * dt, .269);
    V blocked = broomV - (next - before) / dt;
    blocked.Z = 0.;
    if (blocked.Size2D() > .028)
    {
        V normal = blocked.GetSafeNormal();
        broomV -= normal * (1.56 * (broomV | normal));
        // A wall can return the handle through the rider's landing
        // path even when the wall itself is out of reach. Sweep the
        // reflected motion relative to the courier through touchdown.
        // Divert a close return along the wall, retaining impact loss.
        if (mode == Travel::Leap)
        {
            V offset = next - v.pos;
            V approach = momentum - broomV;
            offset.Z = approach.Z = .0;
            const V away = offset.GetSafeNormal();
            const double closing = approach | away;
            const double horizon = FMath::Clamp(airTime - age + .21, .18, .54);
            const double nearest = FMath::Clamp((approach | offset) / FMath::Max(.001, approach.SizeSquared()),
                                                 .0, horizon);
            if (closing > .0 && (offset - approach * nearest).SizeSquared() < 4.)
            {
                V tangent = Z ^ normal;
                if ((tangent | away) < .0)
                    tangent = -tangent;
                const double speed = broomV.Size2D();
                const double recover = smooth(.0, 6.1, closing);
                V glide = tangent * (.968 * speed) - normal * (.251 * speed);
                broomV = FMath::Lerp(broomV, glide + Z * broomV.Z, recover);
            }
        }
        spin *= -.687;
    }
    next.Z += broomV.Z * dt;
    facing.Yaw = FRotator::NormalizeAxis(facing.Yaw + spin * dt);
    facing.Pitch += wobble * dt;
    facing.Roll += dt * spin * .713;
    if (mode == Travel::Leap && separate && age > .091)
    {
        // A reflected handle can still come back bristles first.
        // Swing the brush out around its centre of mass as the
        // extended boot sweeps across the end of the shaft.
        const V end = next + facing.RotateVector(V(-1.915, .0, -.082));
        const V tip = FRotator(.0, bodyYaw, .0).UnrotateVector(end - v.pos);
        const double lateral = -rollSide * tip.Y;
        const double toe = smooth(.896, .294, fabs(tip.X)) * smooth(-.106, -.421, tip.Z) *
                           smooth(-1.334, -.84, tip.Z) * smooth(-.42, -.14, lateral);
        const double spinAway = toe * smooth(.091, .214, age) * FMath::Clamp(.598 - lateral, .0, .72);
        facing.Yaw = FRotator::NormalizeAxis(
            facing.Yaw + rollSide * spinAway * follow(33., dt) * 33.7);
    }
    double floor = footHeight(v, next);
    V shaft = forwardOf(facing.Yaw);
    double back = footHeight(v, next - shaft * 1.48), nose = footHeight(v, next + shaft * .839);
    double grade = FMath::RadiansToDegrees(atan2(nose - back, 2.319));
    double tiltError = FRotator::NormalizeAxis(facing.Pitch - grade);
    double rest = FMath::Max(floor + .151, (back * .36 + nose * .64) + .126);
    double height = rest + .784 * fabs(sin(FMath::DegreesToRadians(tiltError)));
    if (next.Z < height)
    {
        next.Z = height;
        if (broomV.Z < -.61)
            broomV.Z *= -.314;
        else
            broomV.Z = 0.;
        double friction = exp(-dt * 6.84);
        broomV.X *= friction;
        broomV.Y *= friction;
        spin *= friction;
        wobble *= exp(-dt * 8.8);
        facing.Pitch -= follow(9.4, dt) * tiltError;
    }
    if (broomV.SizeSquared() < .022 && fabs(tiltError) < 2.)
        settled += dt;
    else
        settled = 0.;
    broom = next;
}
