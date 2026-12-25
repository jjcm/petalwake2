#include "Doorstep.h"
#include "LandingShelf.h"

using namespace Spring;

void Spill::release(FValley &v, V velocity, double severity, double twist)
{
    // The longitudinal impulse comes from the ground taking the feet
    // out of translation. The head keeps travelling, so a faster runner
    // rolls farther. A bank also twists the axis of that roll.
    arrival = velocity;
    arrival.Z = .0;
    rise = GetUp();
    fitted[0] = fitted[1] = false;
    ribTurn = FQuat::Identity;
    const V forward = forwardOf(v.door.bodyYaw);
    side = Z ^ forward;
    up = Z;
    const double speed = velocity.Size2D();
    const bool tuck = v.door.arrival == Doorstep::Arrival::Roll;
    const bool impact = v.door.collision.hit;
    const V seat = v.pos - Z * (tuck ? .207 : .074);
    // A deliberate shoulder roll is diagonal. A somersault about the
    // pure side axis puts the crown directly between the hips and turf.
    const V rollAxis = (side * .712 - twist * (forward * .51 + Z * .553)).GetSafeNormal();
    V turn = side * (4.38 + .349 * speed + .31 * fabs(velocity.Z)) +
             twist * (forward * (2.327 + 2.43 * severity) - Z * 1.57);
    if (tuck)
        turn = rollAxis * (7.61 + .267 * speed);
    if (impact && v.door.collision.normal.Z < .64)
    {
        // A flat wall throws the upper body back. Skidding one
        // shoulder along it also spins the rider around the normal.
        const V n = v.door.collision.normal;
        turn = (Z ^ n) * (3.58 + .076 * v.door.collision.closing) + n * (twist * 2.41) +
               Z * FMath::Clamp((v.door.collision.incoming | side) * .25 + 3.76 * (n | side), -5., 5.);
    }
    const bool falling = impact && v.pos.Z > v.door.footHeight(v, v.pos) + Doorstep::HipHeight + .22;
    if (!falling)
        velocity.Z = FMath::Clamp(-velocity.Z * .164, .271, 1.17);
    V centre = velocity * .739;
    if (tuck)
        centre.Z = -.824;
    auto add = [&](int i, V location, double mass, double radius) {
        V offset = forward * location.X + side * location.Y + Z * location.Z;
        if (tuck)
            offset = FQuat(rollAxis, .647).RotateVector(offset);
        ball[i] = {seat + offset, centre + (turn ^ offset), 1. / mass, radius};
    };
    add(Pelvis, V::ZeroVector, 4.68, .182);
    add(Rib, {.067, .0, .302}, 3.76, .186);
    add(Neck, {.119, .0, .443}, 1.6, .143);
    // Use the centre of the curls, not the head bone at the jaw.
    add(Head, {.162, .0, .639}, 2.38, .193);
    rods.Reset();
    auto rod = [&](int a, int b, double stiffness = 1., double length = -1.) {
        rods.Add({a, b, length < 0. ? V::Dist(ball[a].p, ball[b].p) : length, stiffness});
    };
    rod(Pelvis, Rib);
    rod(Rib, Neck);
    rod(Neck, Head);
    // Preserve the spine links. A compliant chord lets the upper
    // body curl around a shoulder instead of forming a solid plank.
    rod(Pelvis, Neck, .119);
    rod(Rib, Head, .094);
    rod(Pelvis, Head, .028);
    for (int i = 0; i < 2; ++i)
    {
        double s = i ? 1. : -1.;
        int hip = HipL + i, knee = KneeL + i, foot = FootL + i;
        int shoulder = ShoulderL + i, elbow = ElbowL + i, hand = HandL + i;
        const auto &leg = v.rider.limb[i];
        add(hip, {0., .086 * s, .0}, 1.48, .143);
        add(knee, tuck ? V(.312 - s * .029, .141 * s, -.174) : V(.172 - s * .072, .157 * s, -.295),
            1.69, .137);
        add(foot, tuck ? V(.148 - s * .082, .181 * s, -.499) : V(-.011 - s * .12, .18 * s, -.661),
            1.76, .127);
        const double leading = s * twist;
        ball[foot].v *= .48 + .147 * leading;
        ball[foot].v += (Z * .83 - forward * .58) * (1. - leading) * severity;
        ball[knee].v += .721 * (forward * leading + s * side) * severity;
        add(shoulder, {.097, s * .124, .39}, 1.596, .134);
        add(elbow, tuck ? V(.247, s * .231, .223) : V(.088, s * .282, .244), 1.23, .089);
        add(hand, tuck ? V(.449, s * .202, .081) : V(.274, s * .33, .177), .92, .072);
        rod(Pelvis, hip);
        rod(Rib, hip);
        rod(hip, knee, 1., V::Dist(v.rider.rest(leg.hip), v.rider.rest(leg.knee)));
        rod(knee, foot, 1., V::Dist(v.rider.rest(leg.knee), v.rider.rest(leg.ankle)));
        // Distance across a joint is a very weak tendon, never a
        // substitute for the knee or elbow. A tiny fraction of the
        // flexion is restored on each of nine solver iterations.
        rod(hip, foot, .00043, .552);
        rod(Neck, shoulder);
        rod(Head, shoulder, .132);
        rod(Rib, shoulder);
        rod(Pelvis, shoulder, .164);
        rod(shoulder, elbow, 1., leg.upper);
        rod(elbow, hand, 1., leg.lower);
        rod(shoulder, hand, .00066, .329);
        rod(hip, shoulder, .167);
        ball[hand].v += forward * (1.39 + .84 * leading) + side * (s * .647) - Z * (.758 - leading * .58);
        ball[elbow].v += side * (.69 * s + .53 * twist);
    }
    // The leather bag takes part of the courier's weight on a
    // backwards roll. Attach the padded centre to both sides of the
    // ribcage. Its contact with the hill keeps the shoulder blades and
    // the loose silk clear as the body rolls over the parcels.
    add(Satchel, {-.123, .0, .298}, 1.87, .184);
    for (int link : {Pelvis, Rib, Neck, ShoulderL, ShoulderR, HipL, HipR})
        rod(link, Satchel, link == HipL || link == HipR ? .046 : .616);
    rod(ShoulderL, ShoulderR);
    rod(HipL, HipR);
    rod(ShoulderL, HipR, .056);
    rod(ShoulderR, HipL, .056);
    if (tuck)
    {
        side = FQuat(rollAxis, .647).RotateVector(side);
        up = FQuat(rollAxis, .647).RotateVector(up);
    }
    contact = spin = quietTime = armSupport = sliding = 0.;
    movement = centre.Size();
}

void Spill::advance(FValley &v, double dt)
{
    // Position-based dynamics. Constraint corrections move light ends
    // farther than the torso. Integrate velocity back from the corrected
    // positions to feed contact friction and the following rolling step.
    constexpr int Iterations = 9;
    V before[Count], normal[Count];
    V footprint[Count];
    auto &door = v.door;
    for (int i = 0; i < Count; ++i)
    {
        auto &b = ball[i];
        before[i] = b.p;
        b.v.Z -= 14.62 * dt;
        b.p += b.v * dt;
        normal[i] = door.deck ? Z : v.door.footNormal(v, b.p.X, b.p.Y, .242);
        footprint[i] = V(b.p.X, b.p.Y, door.footHeight(v, b.p));
    }
    // Predict the head's next contact. The downhill arm goes out
    // early to absorb it. Release the guard when the shoulder rolls
    // over, leaving each hand free to follow its own momentum.
    const Ball &head = ball[Head];
    const double heightNow = (head.p - footprint[Head]) | normal[Head];
    const double approach = -(head.v | normal[Head]);
    const double strike = heightNow - .172 * approach - .216;
    const double guard = smooth(.52, .084, strike) * smooth(.25, 2.09, approach);
    if (guard > .0)
    {
        const V look = side ^ up;
        for (int i = 0; i < 2; ++i)
        {
            const double sign = i ? 1. : -1.;
            Ball &hand = ball[HandL + i];
            V desired = ball[ShoulderL + i].p + look * .219 + side * (.181 * sign) + up * .084;
            double early = .83 - sign * .17 * door.rollSide;
            hand.p += (desired - hand.p).GetClampedToMaxSize(.31) * (dt * dt * 119. * guard * early);
        }
    }
    // A flung arm has momentum through the first impact. As the
    // shoulders lose speed the raised forearm can come down to brace
    // and the knees fold in. The two legs respond separately. Apply
    // paired impulses so the recovery has no source of translation.
    const double tuck = door.arrival == Doorstep::Arrival::Roll
                            ? smooth(.813, .495, door.age) * smooth(5.214, 3.78, spin)
                            : .0;
    if (tuck > .0)
    {
        // A recoverable stride rolls over one shoulder. Fold the chin
        // and knees while the hips overtake the shoulders. Once through
        // the roll, let the feet extend and catch the available ground.
        const double gather = tuck * (.67 + .33 * smooth(.0, .093, door.age));
        const V front = (side ^ up).GetSafeNormal();
        auto draw = [&](int i, int j, V offset, double springRate) {
            const V delta = (ball[j].p + offset - ball[i].p).GetClampedToMaxSize(.36);
            const V impulse = delta * (springRate * dt * dt * gather);
            ball[i].p += impulse;
            ball[j].p -= impulse * (ball[j].weight / ball[i].weight);
        };
        draw(Head, Rib, front * .161 + up * .153 - side * (.092 * door.rollSide), 338.);
        for (int i = 0; i < 2; ++i)
        {
            const double s = i ? 1. : -1.;
            const double brace = smooth(.35, .16, door.age);
            const double press = .5 + .5 * s * door.rollSide;
            draw(KneeL + i, Pelvis, front * .329 + side * (.164 * s) - up * .097, 264.);
            draw(FootL + i, Pelvis, side * (.155 * s) - up * .331 - front * .019, 187.);
            const V cover = front * .26 + up * (.124 * s * door.rollSide);
            const V plant = front * .292 - Z * (.387 + .12 * press) + side * (.099 * s);
            draw(HandL + i, ShoulderL + i, FMath::Lerp(cover, plant, brace), 224.);
            draw(ElbowL + i, ShoulderL + i, front * .11 + side * (.131 * s) - Z * .183, 128. * brace);
        }
    }
    const double settle = smooth(.295, .867, door.age) * smooth(.012, .106, contact);
    if (settle > .0)
    {
        const V front = (side ^ up).GetSafeNormal();
        // The upper arm falling across a side-lying torso pulls the
        // shoulder girdle forward. Its moment about the spine is
        // damped by clothing and vanishes once both arms are down.
        const V slope = normal[Rib];
        const double loadSide = side | slope;
        const double pitch = front | slope;
        const double couple = settle * smooth(.05, .69, fabs(loadSide)) * smooth(.88, .371, pitch);
        if (couple > .0)
        {
            auto followArm = [&](int left, int right, double inertia) {
                const V axis = (ball[right].p - ball[left].p) * .5;
                const V tangent = up ^ axis;
                const double speed =
                    ((ball[right].v - ball[left].v) | tangent) / FMath::Max(.006, 2. * tangent.SizeSquared());
                const double angular = FMath::Clamp(-loadSide * (pitch + .552) * 54., -31., 31.) - 7.64 * speed;
                const V correction = tangent * (angular * couple * inertia * dt * dt);
                ball[right].p += correction;
                ball[left].p -= correction;
            };
            followArm(ShoulderL, ShoulderR, 1.);
            followArm(HipL, HipR, .47);
        }
        auto curl = [&](int proximal, int distal, V offset, double gain) {
            auto &anchor = ball[proximal];
            auto &tip = ball[distal];
            const V error = (anchor.p + offset - tip.p).GetClampedToMaxSize(.39);
            const V damping = (anchor.v - tip.v).GetClampedToMaxSize(2.4);
            const V force = error * gain + 1.16 * sqrt(gain) * damping;
            const V impulse = force * (settle * dt * dt / (tip.weight + anchor.weight));
            tip.p += impulse * tip.weight;
            anchor.p -= impulse * anchor.weight;
        };
        for (int i = 0; i < 2; ++i)
        {
            const V outside = i ? side : -side;
            const int shoulder = ShoulderL + i;
            const double raised =
                smooth(.11, .54, (ball[HandL + i].p - footprint[HandL + i]) | normal[HandL + i]);
            // Once the shoulder is supported, let the weight of the
            // upper arm roll it in front of the chest. The wrist can
            // drop much farther than the elbow on the high side.
            const double over = smooth(.06, .75, outside | normal[shoulder]);
            const V fall = -normal[HandL + i] * (.184 * raised + .401 * over);
            curl(shoulder, HandL + i, .335 * front + .061 * outside - .041 * up + fall, 34. + 52. * raised);
            curl(shoulder, ElbowL + i, .172 * front + .087 * outside - .082 * up + .412 * fall, 30. + 49. * over);
            const double lead = .5 + (i ? .5 : -.5) * door.rollSide;
            const int foot = FootL + i, knee = KneeL + i;
            const V ground = normal[foot];
            const double prone = smooth(.172, .909, -(front | ground));
            const V shin = -front * (.167 + .093 * lead) + outside * .043 - up * .244;
            const V laid = shin - ground * ((shin | ground) + .036);
            const V thigh = front * (.212 - .092 * lead) + outside * .074 - up * .264;
            curl(HipL + i, knee, thigh - ground * (.128 * smooth(.04, .85, ground | outside)), 43.);
            curl(knee, foot, FMath::Lerp(shin, laid.GetSafeNormal() * .386, prone), 34.);
        }
    }
    for (int iteration = 0; iteration < Iterations; ++iteration)
    {
        for (const Rod &rod : rods)
        {
            Ball &a = ball[rod.a], &b = ball[rod.b];
            V span = b.p - a.p;
            double distance = FMath::Max(.00001, span.Size());
            // The weak tendon across a joint acts as muscle tone
            // while airborne. Relax it after impact so gravity can
            // open a folded knee all the way to the hillside.
            double tension =
                rod.stiffness < .001 ? (1. - .992 * settle) * FMath::Min(1., 14400. * dt * dt) : 1.;
            // The free head can turn into the chest during a tuck.
            // Keep its length to the neck, soften the longer chords.
            if (tuck > .0 && (rod.a == Head || rod.b == Head) && rod.a != Neck)
                tension *= 1. - .993 * tuck;
            V fix = span *
                    (((distance - rod.distance) * rod.stiffness * tension) / (distance * (a.weight + b.weight)));
            a.p += fix * a.weight;
            b.p -= fix * b.weight;
        }
        // The distance rods alone allow an entire thigh to pass sideways
        // through its opposite hip. Limit the swing in the moving pelvis
        // frame. Both ends take part in the correction, preserving the
        // body's momentum and its freedom to roll in any direction.
        const V vertical = (ball[Neck].p - ball[Pelvis].p).GetSafeNormal(1.e-10, up);
        const V hipLine = ball[HipR].p - ball[HipL].p + ball[ShoulderR].p - ball[ShoulderL].p;
        const V lateral = (hipLine - vertical * (hipLine | vertical)).GetSafeNormal(1.e-10, side);
        const V forward = lateral ^ vertical;
        auto cone = [&](int a, int b, V axis, double lo, double high, double stiffness) {
            auto &anchor = ball[a];
            auto &freeEnd = ball[b];
            double amount = (freeEnd.p - anchor.p) | axis;
            double fix = (FMath::Clamp(amount, lo, high) - amount) * stiffness;
            V correction = axis * (fix / (freeEnd.weight + anchor.weight));
            freeEnd.p += freeEnd.weight * correction;
            anchor.p -= anchor.weight * correction;
        };
        // Keep the neck free to turn but prevent it buckling
        // while a shoulder is supporting the falling head.
        // Prevent the two ends of the spine twisting past each
        // other when one hip catches on a ridge. Keep the remaining
        // rotation free in both the waist and the shoulders.
        cone(HipL, HipR, lateral, .163, .192, .68);
        cone(ShoulderL, ShoulderR, lateral, .239, .269, .66);
        cone(Neck, Head, vertical, .171 - .057 * tuck, .226, .66);
        cone(Neck, Head, forward, -.062, .068 + .074 * tuck, .475);
        cone(Neck, Head, lateral, -.066 - .042 * tuck, .066 + .042 * tuck, .493);
        for (int i = 0; i < 2; ++i)
        {
            int hip = HipL + i, knee = KneeL + i, foot = FootL + i;
            V out = lateral * (i ? 1. : -1.);
            const double highSide = smooth(.073, .678, out | normal[hip]) * settle;
            cone(hip, knee, out, -.033 - .157 * highSide, .168, .409);
            cone(hip, knee, vertical, -.42, -.063, .299);
            cone(hip, knee, forward, -.1 + .077 * settle, .416, .331);
            cone(knee, foot, out, -.141, .213, .211);
            cone(hip, foot, out, -.005 - .299 * highSide, .248, .267);
            // A shin folds behind a flexed knee. Avoid hyperextending
            // through the front when the toe catches rough ground.
            double flex = (ball[knee].p - ball[hip].p) | forward;
            const double onFront = smooth(.03, .68, -(forward | normal[knee]));
            cone(knee, foot, forward, -.43,
                 FMath::Clamp(flex + .061, .043, .263) - .097 * settle * (1. - onFront), .255);
            cone(hip, foot, forward, -.457, .397 - .143 * settle, .201);
            // A trailing heel can fold very close to the satchel.
            // Once the knee is supported, allow the lower leg to
            // swing through its vertical dead centre and down.
            const double supported = smooth(.271, .162, (ball[knee].p - footprint[knee]) | normal[knee]);
            const double unload = settle * onFront * supported;
            if (unload > .001)
                cone(knee, foot, vertical, -.414, .389 - .728 * unload, .022 * unload);
        }
        // A courier breaking a fall protects her head and ribs.
        // Shoulder sockets follow the roll, so the limits must follow
        // them too. Let a planted palm lift the ribs rather than
        // letting a forearm fold through the chest or behind the ear.
        for (int i = 0; i < 2; ++i)
        {
            const V out = i ? lateral : -lateral;
            const int shoulder = ShoulderL + i, elbow = ElbowL + i, hand = HandL + i;
            // A sideways roll needs adduction. A fixed minimum
            // abduction would hold the upper hand in the air. Once
            // the arm swings in front of the ribs, let it fold across.
            const double highSide = smooth(.031, .697, out | normal[shoulder]);
            const double swing = smooth(-.037, .136, (ball[elbow].p - ball[shoulder].p) | forward);
            const double cross = highSide * swing * smooth(.0, .43, settle);
            cone(shoulder, elbow, out, .039 - .223 * cross, .262, .389);
            cone(shoulder, elbow, forward, -.138 + .272 * settle * highSide, .23, .326);
            cone(shoulder, elbow, vertical, -.248, .121, .347);
            cone(shoulder, hand, out, .042 - .49 * cross, .413, .324);
            cone(shoulder, hand, forward, -.081 + .264 * cross, .451, .298);
            cone(shoulder, hand, vertical, -.403, .32, .271);
            // Keep a finite bend at both joints when a trailing foot
            // whips through. Prevent the wrist folding into its socket.
            const V footAxis = (ball[FootL + i].p - ball[HipL + i].p).GetSafeNormal(1.e-9, -vertical);
            const V handAxis = (ball[hand].p - ball[shoulder].p).GetSafeNormal(1.e-9, out);
            const auto &arm = v.rider.limb[i];
            const double length = V::Dist(v.rider.rest(arm.knee), v.rider.rest(arm.hip)) +
                                  V::Dist(v.rider.rest(arm.ankle), v.rider.rest(arm.knee));
            cone(HipL + i, FootL + i, footAxis, .344, FMath::Lerp(.725, length - .001, settle), .469);
            cone(shoulder, hand, handAxis, .16, arm.upper + arm.lower - .011, .537);
        }
        // Prevent free limbs crossing the chest during the fold.
        for (int i : {KneeL, FootL, ElbowL, HandL})
        {
            Ball &a = ball[i], &b = ball[i + 1];
            const V r = b.p - a.p;
            const double lower = (a.radius + b.radius) * .887;
            if (r.SizeSquared() < lower * lower)
            {
                const V delta = r.GetSafeNormal(1.e-12, lateral) * (.403 * (lower - r.Size()));
                a.p -= delta;
                b.p += delta;
            }
        }
        for (int i : {KneeL, KneeR, HandL, HandR, FootL, FootR})
        {
            for (int j : {Head, Rib, Pelvis})
            {
                V r = ball[i].p - ball[j].p;
                double size = ball[i].radius + ball[j].radius;
                if (r.SizeSquared() < size * size)
                    ball[i].p += r.GetSafeNormal(1.e-12, Z) * ((size - r.Size()) * .653);
            }
        }
        for (int i = 0; i < Count; ++i)
        {
            // Resolve in the local contact normal. A vertical
            // correction alone embeds the downhill half of each
            // sphere on a slope and adds an artificial uphill force.
            Ball &b = ball[i];
            double height = (b.p - footprint[i]) | normal[i];
            b.p += normal[i] * FMath::Max(.0, b.radius - height);
        }
    }
    V drift = ball[Pelvis].p - v.pos;
    drift.Z = 0.;
    V safe = door.slide(v, v.pos, drift, .286);
    if (door.collision.hit)
    {
        // A narrow lip can catch a hip while the shoulders and boots
        // remain unsupported. Keep sliding to the shelf until the
        // torso has room. Never pull the rider back up a missed ledge.
        const V delta = door.collision.rest - v.pos;
        const V across(delta.X, delta.Y, .0);
        const bool blocked = !door.clear(v, v.pos, .286, false);
        const double height = ball[Pelvis].p.Z - door.footHeight(v, v.pos);
        const double lip = blocked ? 1. : smooth(.12, 1.63, shelfPenalty(v, v.pos)) *
                                           smooth(.063, .447, across.Size()) * smooth(.51, .063, delta.Z);
        if (lip > .0 || height > 1.05)
        {
            const V lateral = (across * 4.).GetClampedToMaxSize(13.);
            const double guide = lip * (blocked ? .927 : .367);
            safe = v.pos + FMath::Lerp(drift, lateral * dt, guide);
        }
    }
    V fix = safe - (v.pos + drift);
    double energy = 0.;
    int touching = 0;
    double impact = .0, scrape = .0;
    // After sustained sliding, the boot welts and jacket take a firmer
    // hold. Increase tangential friction only where skin touches ground.
    // A roll already at rest needs no extra friction. Remember the
    // speed as the first long slide starts, so braking carries through
    // the short breaks in contact over a lip in the slope.
    if (door.age >= 1.06 && door.age < 1.167)
        sliding = FMath::Max(sliding, smooth(.81, 1.104, movement));
    const double grip = FMath::Lerp(smooth(1.441, 1.802, door.age), smooth(1.06, 1.59, door.age), sliding);
    const double purchase = grip * smooth(.093, .198, contact);
    const double slideLoss = exp(-(10.74 + 41.3 * purchase) * dt);
    const double gapBelow = v.pos.Z - door.footHeight(v, v.pos);
    // Long drops need enough terminal velocity to clear the face.
    // Blend back to the contact solver before the first impact.
    const double airborne = door.collision.hit ? smooth(1.46, 4.17, gapBelow) : .0;
    const double limit = 17.2 + 19.3 * airborne, drag = exp(-dt * (1.08 - .847 * airborne));
    int loudest = -1;
    for (int i = 0; i < Count; ++i)
    {
        Ball &b = ball[i];
        b.p += fix;
        double floor = door.footHeight(v, b.p) + b.radius / FMath::Max(.532, normal[i].Z);
        b.p.Z = FMath::Max(b.p.Z, floor);
        const double incoming = -(b.v | normal[i]);
        b.v = ((b.p - before[i]) / dt).GetClampedToMaxSize(limit) * drag;
        if (b.p.Z < floor + .0076)
        {
            double vn = b.v | normal[i];
            b.v = (b.v - normal[i] * vn) * slideLoss + FMath::Max(0., vn) * normal[i];
            // A glove makes less sound than a full landing on the
            // satchel. Incoming normal speed drives the transient,
            // remaining tangential motion drives the brush of grass.
            const bool middle = i <= HipR || i == Satchel;
            const bool palm = i == HandL || i == HandR;
            const double weight = middle ? 1. : (palm ? .437 : .641);
            const double level = weight * smooth(.72, 6.9, incoming);
            if (level > impact)
            {
                impact = level;
                loudest = i;
            }
            scrape = FMath::Max(scrape, weight * smooth(.19, 4.34, b.v.Size()));
            ++touching;
        }
        energy += b.v.SizeSquared();
    }
    auto &sound = v.audio.foley;
    sound.grit = scrape;
    if (loudest >= 0 && impact > .034 && door.age > .058)
    {
        const double extent = FMath::Clamp((ball[loudest].radius - .035) / .143, .0, 1.);
        const double pan = (ball[loudest].p - v.pos) | v.cam->GetActorRightVector();
        sound.strike(door.age, sqrt(impact), 116. - 65. * extent, FMath::Clamp(.31 * pan, -.249, .249));
    }
    V nextUp = (ball[Neck].p - ball[Pelvis].p).GetSafeNormal(1.e-12, up);
    V nextSide =
        (ball[ShoulderR].p - ball[ShoulderL].p + ball[HipR].p - ball[HipL].p).GetSafeNormal(1.e-12, side);
    spin += acos(FMath::Clamp(up | nextUp, -1., 1.));
    side = nextSide;
    up = nextUp;
    contact += dt * double(touching) / Count;
    movement = sqrt(energy / Count);
    if (door.collision.hit)
    {
        // A single stone can reverse the surface normal underneath
        // one shoulder. Limit the roll of the ribcage relative to
        // the hips, leaving the rotation of the whole fall intact.
        // Do this on the dynamics clock, including between frames.
        FQuat hip, thorax;
        const V grade = door.deck ? Z : door.footNormal(v, ball[Rib].p.X, ball[Rib].p.Y, .17);
        torso(FQuat::Identity, grade, hip, thorax);
        // If the lower shoulder is pinned to a bank, the elbow has
        // no space to come around the front of the jacket. Yield to
        // its support by rolling the ribcage back onto the satchel.
        const V surface = thorax.UnrotateVector(grade);
        const int lower = surface.Y > .0 ? ShoulderL : ShoulderR;
        const double room = (ball[lower].p - footprint[lower]) | normal[lower];
        const double corner = smooth(.273, .132, room) * smooth(.345, .667, fabs(surface.Y)) *
                              smooth(.019, .093, contact) * smooth(.996, .943, grade.Z);
        const double banked = smooth(.031, -.237, surface.X) * corner;
        if (banked > .0)
        {
            const double lean = FMath::Clamp(atan2(-surface.X, fabs(surface.Y)) + .092, .0, .845);
            thorax = thorax * FQuat(Z, copysign(lean * banked, surface.Y));
        }
        FQuat target = (hip.Inverse() * thorax).GetNormalized();
        auto easeAngle = [](FQuat from, FQuat to, double freeAngle, double soft) {
            const double angle = from.AngularDistance(to);
            if (angle <= freeAngle)
                return to;
            const double angleUsed = freeAngle + soft * (1. - exp((freeAngle - angle) / soft));
            return FQuat::Slerp(from, to, angleUsed / angle);
        };
        target = easeAngle(FQuat::Identity, target, .811, .208);
        ribTurn = easeAngle(ribTurn, target, 9.65 * dt, 5.27 * dt);
    }
    // On a steep approach the torso can stop in a single impact, while
    // an outstretched arm is still following its arc. Give the extremities
    // time to catch up. Measure in physics substeps, independent of drawing.
    quietTime = touching && movement < 1.84 ? quietTime + dt : .0;
    // The trunk can stop during the last half of a side roll with a
    // raised arm still falling. Wait for the forearm or the glove on
    // both sides. Accumulate time here at the dynamics rate, before
    // choosing a recovery, so an extra display tick cannot skip the catch.
    auto gap = [&](int i) { return (ball[i].p - footprint[i]) | normal[i]; };
    const bool left = gap(HandL) < .164 || gap(ElbowL) < .192;
    const bool right = gap(HandR) < .164 || gap(ElbowR) < .192;
    armSupport = left && right ? armSupport + dt : .0;
    v.pos = safe;
    v.pos.Z = door.footHeight(v, safe) + Doorstep::HipHeight;
    if (door.collision.hit)
        v.pos.Z = FMath::Max(v.pos.Z, ball[Pelvis].p.Z + .074);
}

double Spill::torso(FQuat basis, V grade, FQuat &downHip, FQuat &downChest) const
{
    const V waist = (ball[Rib].p - ball[Pelvis].p).GetSafeNormal(1.e-10, up);
    const V chest = (ball[Neck].p - ball[Rib].p).GetSafeNormal(1.e-10, up);
    downHip =
        basis * FRotationMatrix::MakeFromZY(FMath::Lerp(up, waist, .64), ball[HipR].p - ball[HipL].p).ToQuat();
    downChest =
        basis *
        FRotationMatrix::MakeFromZY(FMath::Lerp(up, chest, .62), ball[ShoulderR].p - ball[ShoulderL].p).ToQuat();
    // The collar and upper back can roll over the satchel when the
    // upper forearm hooks across the ribs. Share its weight through
    // the shoulders while the heavier pelvis is still on the ground.
    const V localUp = downChest.UnrotateVector(basis.RotateVector(grade));
    const double reachDown = smooth(.021, .159, contact) * smooth(.18, .811, fabs(localUp.Y)) *
                             smooth(-.572, .288, localUp.X) * smooth(.941, .565, localUp.X);
    const double settleArm = smooth(.095, .244, contact) * smooth(.173, .603, localUp.X);
    downChest = downChest * FQuat(Z, -(.521 + .327 * settleArm) * localUp.Y * reachDown);
    return settleArm;
}

void Spill::stance(FValley &v, Posture &p, const FTransform &frame, double influence) const
{
    FQuat basis = frame.GetRotation().Inverse();
    auto local = [&](int i) { return frame.InverseTransformPosition(ball[i].p * 100.) * .01; };
    auto mix = [&](FQuat a, FQuat b) { return FQuat::Slerp(a, b, influence); };
    const V grade = v.door.deck ? Z : v.door.footNormal(v, ball[Rib].p.X, ball[Rib].p.Y, .17);
    FQuat downHip, downChest;
    const double settleArm = torso(basis, grade, downHip, downChest);
    if (v.door.collision.hit)
        downChest = downHip * ribTurn;
    const V n = (ball[Head].p - ball[Neck].p).GetSafeNormal(1.e-12, up);
    const FQuat face = basis * FRotationMatrix::MakeFromZY(FMath::Lerp(up, n, .637).GetSafeNormal(),
                                                           ball[ShoulderR].p - ball[ShoulderL].p)
                                   .ToQuat();
    const FQuat standingFrame = p.pelvis;
    const V standingSeat = p.seat;
    const auto &door = v.door;
    const bool rising = door.mode == Travel::Rise;
    // Blend the chest into the chosen kneel, never directly to standing.
    // Carry hips, boots and curls relative to this common rotation to
    // keep a continuous path even when the courier finishes face-down.
    const FQuat oldChest = p.trunk;
    p.trunk = mix(oldChest, downChest);
    auto carried = [&](FQuat ready, FQuat down) {
        return p.trunk * mix(oldChest.Inverse() * ready, downChest.Inverse() * down);
    };
    p.pelvis = carried(standingFrame, downHip);
    p.head = carried(p.head, face);
    p.abdomen = carried(p.abdomen, FQuat::Slerp(downHip, downChest, .51));
    p.nape = carried(p.nape, FQuat::Slerp(downChest, face, .61));
    p.performance *= 1. - influence;
    // Hips stay heavy until the hands come under the shoulders.
    double support = rising ? smooth(rise.match, rise.match * .23, door.age) : influence;
    p.seat = FMath::Lerp(p.seat, local(Pelvis), support);
    // Let her push back onto her heels before she draws the knees in.
    // Rolling the hip under the ribs opens space for the folded thigh.
    const V groundUp = basis.RotateVector(grade);
    const double t = rising ? sat(door.age / rise.match) : .0;
    const double transfer = smooth(.04, .65, t) * smooth(1., .66, t);
    if (transfer > .0)
    {
        const V axis = p.pelvis.RotateVector(Z);
        const double lifted = transfer * smooth(-.21, .31, axis | groundUp) * smooth(.98, .543, axis | groundUp);
        const FQuat tilt = FQuat::FindBetweenNormals(axis, groundUp);
        p.pelvis = FQuat::Slerp(FQuat::Identity, tilt, lifted * .415) * p.pelvis;
        p.seat += groundUp * (.072 * lifted);
    }
    // The hip spheres are centred on the joints. On the back
    // edge of a roll the heavy wool extends well behind the joint.
    // Take the weight on the outside of that fold, especially when
    // one hip is still tucked up against a convex bank.
    if (!door.deck && !rising && contact > .0 && contact < .204)
    {
        const auto &rig = v.rider;
        V high = V::ZeroVector;
        for (const auto &limb : rig.limb)
        {
            const V q = p.seat + p.pelvis.RotateVector(rig.rest(limb.hip) - rig.saddle);
            const V at = frame.TransformPosition(100. * q) * .01;
            const V normal = door.footNormal(v, at.X, at.Y, .087);
            const V surface = basis.RotateVector(normal);
            const double back = smooth(.562, .766, p.pelvis.UnrotateVector(surface).X);
            const double height = (at.Z - door.footHeight(v, at)) * normal.Z;
            const double load = smooth(.946, .799, normal.Z) * back;
            const V push = surface * (FMath::Clamp(.158 - height, .0, .055) * load);
            if (push.SizeSquared() > high.SizeSquared())
                high = push;
        }
        p.seat += high * (influence * smooth(.0, .044, contact) * smooth(.204, .121, contact));
    }
    // On a rock face the padded centre of the satchel rolls clear
    // first. The lower buckle can still be taking the weight. Carry
    // that load through the hips until the shoulder has come around.
    if (door.collision.hit && !rising && grade.Z < .69)
    {
        const V spine = v.rider.chest(p, v.rider.spine[2]);
        const double bankSide = p.trunk.UnrotateVector(groundUp).Y < .0 ? 1. : -1.;
        const V buckle = spine + p.trunk.RotateVector(V(-.104, .161 * bankSide, -.237));
        const V at = frame.TransformPosition(100. * buckle) * .01;
        const V normal = door.footNormal(v, at.X, at.Y, .103);
        const double room = (at.Z - door.footHeight(v, at)) * normal.Z;
        const double press = smooth(.69, .526, grade.Z) * smooth(.05, .14, door.age) * influence;
        p.seat += basis.RotateVector(normal) * (FMath::Clamp(.014 - room, .0, .041) * press);
    }
    // Tuck the chin or turn the head slightly on a sharp ridge.
    // The rigid body's sphere covers the cranium. The brow and curls
    // of the imported head project beyond it at oblique angles.
    const auto &actor = v.rider;
    const V neckAt = p.seat + p.pelvis.RotateVector(actor.rest(actor.centre) - actor.saddle) +
                     p.trunk.RotateVector(actor.rest(actor.neck) - actor.rest(actor.centre));
    const V pivot = actor.rest(actor.skull) - actor.rest(actor.neck);
    static const V edge[] = {
        {-.145, -.024, .128}, {-.121, .095, .076},  {-.093, -.111, .123}, {-.092, .001, .218},
        {-.062, -.081, .21},  {-.054, .105, .207},  {-.018, .152, .033},  {-.017, .177, .110},
        {-.012, -.154, .108}, {-.012, -.148, .056}, {.010, -.090, .217},  {.018, .110, .220},
        {.038, -.014, .265},  {.063, -.124, .138},  {.102, -.071, .192},  {.120, .103, .194},
        {.132, .002, .223},   {.136, .003, .059},   {.158, .026, .171}};
    for (int iteration = 0; iteration < 2; ++iteration)
    {
        const V joint = FQuat::Slerp(p.trunk, p.head, .72).RotateVector(pivot);
        double low = .006;
        V lever = V::ZeroVector, contactPoint = V::ZeroVector;
        for (V sample : edge)
        {
            V hair = p.head.RotateVector(sample);
            V point = frame.TransformPosition((neckAt + joint + hair) * 100.) * .01;
            double height = point.Z - door.footHeight(v, point);
            if (height < low)
            {
                low = height;
                lever = hair + .72 * joint;
                contactPoint = point;
            }
        }
        if (low >= .006)
            break;
        V normal = door.deck ? Z : v.door.footNormal(v, contactPoint.X, contactPoint.Y, .071);
        V steer = lever ^ basis.RotateVector(normal);
        double delta = FMath::Min(.083, (.006 - low) * normal.Z / FMath::Max(.056, steer.Size()));
        if (steer.Normalize())
            p.head = FQuat(steer, delta) * p.head;
    }
    for (int i = 0; i < 2; ++i)
    {
        auto &s = p.side[i];
        V shin = (local(KneeL + i) - local(FootL + i)).GetSafeNormal(1.e-10, Z);
        FQuat boot = FRotationMatrix::MakeFromZY(shin, basis.RotateVector(side)).ToQuat();
        V hand = local(HandL + i);
        // Interpolating the ankles in world space cuts a chord through
        // the hips when a prone courier gets up. Move them in the rotating
        // pelvis frame, and carry the knee pole through the same arc.
        const V hipRest = v.rider.rest(v.rider.limb[i].hip) - v.rider.saddle;
        V upright = standingSeat + standingFrame.RotateVector(hipRest);
        V down = local(Pelvis) + downHip.RotateVector(hipRest);
        V here = p.seat + p.pelvis.RotateVector(hipRest);
        auto swing = [&](V target, V folded) {
            V a = standingFrame.UnrotateVector(target - upright);
            V b = downHip.UnrotateVector(folded - down);
            return here + p.pelvis.RotateVector(FMath::Lerp(a, b, influence));
        };
        const V ankle = s.ankle;
        s.ankle = swing(ankle, local(FootL + i));
        s.knee = swing(s.knee, local(KneeL + i));
        FQuat lifted = carried(s.shoe, boot);
        // A recovering leg can point almost exactly opposite the
        // airborne shin. Near a half turn either path is plausible.
        // Preserve the arc chosen by the last planted toe.
        if (rising && fitted[i] && influence > .0 && influence < 1.)
        {
            const FQuat a = oldChest.Inverse() * s.shoe;
            FQuat b = downChest.Inverse() * boot;
            const double cosine = a | b;
            if (fabs(cosine) < .611)
            {
                if (cosine > .0)
                    b = b * -1.;
                const FQuat alternate = p.trunk * FQuat::SlerpFullPath(a, b, influence);
                const FQuat last = basis * bootTurn[i];
                if (fabs(alternate | last) > fabs(lifted | last) + .00025)
                    lifted = alternate;
            }
        }
        s.shoe = lifted;
        s.performance *= 1. - influence;
        if (rising)
        {
            // Unfold one knee across the floor. Lead with the hand,
            // then transfer weight to the shin. A rotating leg alone
            // describes an arc high above the floor on a back roll.
            const bool leading = i == int(rise.otherSide);
            const double step = smooth(leading ? .13 : .02, leading ? .95 : .78, door.age / rise.match);
            const V slide = FMath::Lerp(local(FootL + i), ankle, step);
            const double low = FMath::Max(ankle.Z, slide.Z) + .057 * sin(UE_PI * step);
            s.ankle.Z = FMath::Min(s.ankle.Z, low);
            const V out = p.pelvis.RotateVector(i ? Y : -Y);
            s.ankle += out * (.064 * sin(UE_PI * step));
            const double sign = i ? 1. : -1.;
            V aim = p.pelvis.UnrotateVector(s.knee - here);
            aim.Y += sign * transfer * FMath::Max(.0, .091 - sign * aim.Y);
            aim.X += transfer * FMath::Max(.0, .262 - aim.X);
            aim.Z += transfer * .079;
            s.knee = here + p.pelvis.RotateVector(aim);
            const double gap = (s.ankle - here) | out;
            s.ankle += out * (transfer * FMath::Max(.0, .086 - gap));
        }
        // As the shoulder rolls up, carry the back of the hand around
        // the waist in the same frame as the legs. Sliding on the local
        // ground plane keeps the palm planted during the push-off.
        auto turn = [&](V from, V to) {
            return p.pelvis.RotateVector(
                FMath::Lerp(standingFrame.UnrotateVector(from), downHip.UnrotateVector(to), influence));
        };
        V planted = s.wrist;
        s.wrist = swing(planted, hand);
        double handWeight = influence;
        if (rising)
        {
            const double supportHand = i != int(rise.otherSide) ? 1. : .61;
            const double reachHand = smooth(.014, .618, door.age / rise.match);
            s.wrist = FMath::Lerp(s.wrist, planted, reachHand * supportHand);
            handWeight *= 1. - reachHand * supportHand;
        }
        s.pole = turn(s.pole, local(ElbowL + i) - local(ShoulderL + i));
        const V point = s.fingers;
        s.fingers = turn(s.fingers, (hand - local(ElbowL + i)).GetSafeNormal()).GetSafeNormal(1.e-12, -Z);
        s.fingers = FMath::Lerp(s.fingers, point, influence - handWeight);
        const V relative = p.pelvis.UnrotateVector(s.wrist - p.seat);
        double along = smooth(.287, .117, relative.Z) * smooth(.342, .119, fabs(relative.X));
        const V out = p.pelvis.RotateVector(i ? Y : -Y);
        V normal = basis.RotateVector(v.door.footNormal(v, v.pos.X, v.pos.Y, .19));
        V move = out - normal * FMath::Min(.0, normal | out);
        // If gravity has carried an arm over the ribs, do not
        // reapply the lateral jacket clearance to that hand.
        const double across = smooth(.053, .531, normal | out) * smooth(.002, .19, contact);
        if (across > .0)
        {
            // The high arm can hang across the trunk. Slide the hand
            // on the ground to clear the chest, preserving its height.
            const V forward = p.trunk.RotateVector(X);
            const V tangent = (forward - normal * (forward | normal)).GetSafeNormal();
            const double gap = .323 + .042 * settleArm - ((s.wrist - p.seat) | forward);
            const double load = handWeight * across;
            s.wrist += tangent * (load * FMath::Clamp(gap, .0, .165));
            // Let the collarbone turn forward as the lifted shoulder
            // rolls over. Carry the elbow around the front of the
            // jacket, keeping the low hand on its own contact.
            s.collar += load * (.063 * forward + .028 * out);
            s.pole =
                FMath::Lerp(s.pole, .253 * forward + .098 * out - .036 * p.trunk.RotateVector(Z), .875 * load);
        }
        double reach = (s.wrist - p.seat) | out;
        double turnOut = FMath::Max(.0, .284 - (s.fingers | out));
        const double press = along * smooth(.0, .18, handWeight) * (1. - across);
        s.wrist += move * (press * FMath::Clamp((.447 - reach) / FMath::Max(.367, out | move), .0, .249));
        s.wrist += p.pelvis.RotateVector(Z) * (.064 * press * smooth(.37, -.14, normal | out));
        s.fingers += move * (press * (turnOut + .206 * smooth(.172, .039, relative.Z)));
        // On a headlong roll the elbow can fold on either side of the
        // shoulder line. Steer the pole out around the padded lapel
        // while leaving the hand at its physical point of support.
        const double shield = handWeight * smooth(.241, .423, relative.Z) * (1. - across);
        s.pole += out * (.103 * shield);
        s.wrist += out * (shield * smooth(-.017, .174, relative.X) * FMath::Max(.0, .103 - reach));
        s.pole += move * (.247 * press);
        // The lower sleeve passes across the leather loop as she
        // props herself up. Keep her elbow outside the ribcage when
        // the elbow and wrist would otherwise be directly in line.
        const double guard = handWeight * smooth(.392, .218, reach) * (1. - across);
        s.pole += out * (.348 * guard);
        s.wrist += out * (guard * FMath::Max(.0, .304 - reach));
        // The arm on the low side is under the body as it rolls.
        // Reach along the turf before taking weight, keeping the elbow
        // on the outside of the cuff and away from the sternum.
        const double handed = i ? 1. : -1.;
        const V gradeLocal = p.trunk.UnrotateVector(groundUp);
        const V coat =
            actor.chest(p, actor.centre) - p.trunk.RotateVector(actor.rest(actor.centre) - actor.saddle);
        const V palm = p.trunk.UnrotateVector(s.wrist - coat);
        const double crossChest = smooth(.18, .754, handed * gradeLocal.Y) * smooth(.23, .035, handed * palm.Y) *
                                  smooth(.0, .14, contact) * smooth(.0, .26, handWeight);
        s.collar += p.trunk.RotateVector(V(.026, handed * (.014 - .021 * settleArm), .008)) * crossChest;
        const double cradle = smooth(.541, .201, handed * palm.Y) * smooth(.122, .351, palm.X) *
                              smooth(.526, .224, palm.Z) * smooth(.0, .183, handWeight) *
                              smooth(.0, .091, contact);
        s.collar += p.trunk.RotateVector(V(.024, .037 * handed, .0)) * cradle;
        s.pole += p.trunk.RotateVector(V(.116, .114 * handed, .037)) * cradle;
        const double low = smooth(.283, .776, -handed * gradeLocal.Y);
        const double catchElbow = smooth(.0, .189, t) * smooth(.884, .479, t);
        const double under = smooth(.793, .472, palm.Z) * smooth(.152, .337, palm.Z);
        const double overHead = smooth(.458, .645, palm.Z);
        const double extend = FMath::Max(under * catchElbow, overHead * .84 * smooth(.037, .179, contact));
        const double reachOut = low * extend;
        if (reachOut > .0)
        {
            const V aim(FMath::Max(.0, .395 - palm.X), handed * FMath::Max(0., .284 - handed * palm.Y),
                        -.059 * overHead);
            const V steer = aim - gradeLocal * (gradeLocal | aim);
            s.wrist += p.trunk.RotateVector(steer.GetClampedToMaxSize(.284)) * reachOut;
            s.pole += p.trunk.RotateVector(V(.11, handed * .477, -.18)) * reachOut;
            s.collar += p.trunk.RotateVector(V(.031, .021 * handed, -.019)) * reachOut;
        }
        // Allow the weight of the forearm to pull the elbow back
        // below the ear once that shoulder is sliding on the turf.
        const double drape = low * smooth(.407, .692, palm.Z) * smooth(.0, .21, contact) * .291;
        if (drape > .0)
        {
            const V lower = p.trunk.RotateVector(V(.119, .105 * handed, -.227));
            s.wrist += drape * (lower - groundUp * (lower | groundUp));
            s.pole += drape * p.trunk.RotateVector(V(.123, .269 * handed, -.186));
        }
        if (door.collision.hit && handWeight > .0)
        {
            // A wall can fold a forearm behind the shoulder before
            // the hand takes weight. Guide it around the strap rather
            // than through the collar. Keep sliding palms on the turf.
            const V shoulderSide = p.trunk.RotateVector(Y * handed);
            const V away = shoulderSide - groundUp * FMath::Min(.0, shoulderSide | groundUp);
            const V end = p.trunk.UnrotateVector(s.wrist - actor.chest(p, actor.spine[2]));
            const double fold = smooth(.292, .134, fabs(end.X)) * smooth(.284, .12, end.Z) *
                                smooth(-.136, .043, end.Z) * smooth(.413, .293, end.Y * handed);
            const double followHand = handWeight * smooth(.278, .167, contact);
            s.wrist += away * (followHand * fold * FMath::Clamp(.413 - handed * end.Y, .0, .238));
            s.pole += away * (.126 * fold * followHand);
            s.fingers += away * (.636 * followHand * fold);
            // On a bank the downhill sleeve can graze the side of a
            // pleat. Give the elbow room to slide past the hip.
            const double sideLoad = smooth(-.19, -.323, end.Z) * smooth(.29, .098, fabs(end.X)) *
                                    smooth(.518, .367, end.Y * handed) * followHand;
            s.collar += away * (.035 * sideLoad);
            s.wrist += away * (.112 * sideLoad);
            s.pole += away * (.126 * sideLoad);
        }
        s.curl = FMath::Lerp(s.curl, .336 + .097 * smooth(.2, 6., ball[HandL + i].v.Size()), handWeight);
        for (V &data : s.captured)
            data *= 1. - influence;
    }
}
