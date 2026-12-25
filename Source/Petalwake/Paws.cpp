#include "Doorstep.h"
#include "Acting.h"
#include "Valley.h"

using namespace Spring;

namespace
{
using K = Acting::Kitten;
using Take = Acting::Cue;

FQuat faceAxis(V before, V after)
{
    return FQuat::FindBetweenNormals(before.GetSafeNormal(1.e-12, X), after.GetSafeNormal(1.e-12, X));
}

// Remove the vertical root travel from the film of the leap. The arc
// over the rail, time in the air and actual landing height belong to the
// simulation. What remains is the bunch and extension of the body.
Acting::Pounce pounce(double f)
{
    auto jump = Acting::at<K>(Take::PipSpring, f);
    const double level = .227 * smooth(18., 33., f) * smooth(55., 39., f);
    for (int i = 0; i < int(K::Count); ++i)
        if (i < int(K::PelvisTurn) || i >= int(K::LeftShoulder))
            jump.data[i].Z -= level;
    return jump;
}

Acting::Pounce performance(const Spring::Kitten &cat, double t, double strain, double landing, double leap)
{
    auto foot = Acting::at<K>(Take::PipPerch, 0.);
    foot.blend(Acting::sustain<K>(Take::PipPerch, t * 15., 17., 121., 27.), .129);
    if (cat.play.mix > .0)
    {
        using Beats = Spring::Kitten::Pastime;
        const auto &p = cat.play;
        Take gesture = p.beat == Beats::Concerned  ? Take::PipAnxious
                       : p.beat == Beats::Curious  ? Take::PipChase
                       : p.beat == Beats::Waking   ? Take::PipBow
                       : p.beat == Beats::Washing  ? Take::PipGroom
                       : p.beat == Beats::Ruffling ? Take::PipRuffle
                                                   : Take::PipScent;
        foot.blend(Acting::at<K>(gesture, p.frame), p.mix);
    }
    if (cat.scurry > .001)
    {
        // A full diagonal trot from the centre of the solved clip lasts
        // 23.7 frames. Run it by ground distance so it survives a turn.
        const double stride = 23.7, phase = FMath::Frac(cat.gait / UE_TWO_PI);
        auto run = Acting::sustain<K>(Take::PipTrot, phase * stride, 39., 39. + stride + 7., 7.);
        foot.blend(run, cat.scurry);
    }
    if (cat.stroke() > .0001)
    {
        if (cat.pawGame)
            foot.blend(Acting::at<K>(Take::PipAppeal, 5. + 91. * smooth(.433, 2.149, cat.pawTime())),
                       cat.stroke());
        else
            foot.blend(Acting::at<K>(Take::PipNuzzle, 48. * (cat.petTime - .149)), cat.stroke());
    }
    if (cat.boarding > .001)
    {
        auto seated = Acting::sustain<K>(Take::PipPerch, t * 17., 48., 122., 23.);
        if (cat.airTime < 2.)
        {
            auto lift = Acting::at<K>(Take::PipPerch, 20. + cat.airTime * 28.);
            seated.blend(lift, smooth(2., 1., cat.airTime));
        }

        // The two takes of Pip bracing cover a deep crouch and a glance
        // into the wind. Let the lighter gusts play on the shoulders and
        // tail before she sets her whole weight down onto the pad.
        auto tuck = Acting::sustain<K>(Take::PipTuck, t * 23., 26., 121., 21.);
        auto brace = Acting::sustain<K>(Take::PipBrace, t * 24., 24., 119., 21.);
        auto low = Acting::sustain<K>(Take::PipLow, t * 19., 15., 117., 24.);
        tuck.blend(brace, .41 + .31 * strain);
        tuck.blend(low, .199 + .114 * sin(2.29 * t));
        seated.blend(tuck, cat.pressure);
        foot.blend(seated, cat.boarding);
    }
    if (leap > .0001)
        foot.blend(pounce(14.5 + 40.5 * cat.hop), leap);
    else if (landing > .0)
        foot.blend(pounce(55. + cat.arrival * 32.), landing);
    return foot;
}
} // namespace

// The motion clip tells us when a foot should swing. The floor tells
// us where it must stop. Keep the pivot and orientation in world space
// during support. A change of film, body yaw or petting weight must not
// drag a planted pad across the floor.
V Kitten::foothold(FValley &v, int i, V socket, V filmed, const FQuat &angle, double dt, FQuat &pawTurn)
{
    PawStep &s = pawPlan[i];
    const V bind = rest(paw[i]);
    const V shoulder = pos + angle.RotateVector(socket);
    const double reach = V::Dist(rest(upper[i]), rest(knee[i])) + V::Dist(rest(knee[i]), rest(ankle[i])) +
                         V::Dist(rest(ankle[i]), bind);
    // The pad is two millimetres above zero in the imported pose.
    // Project the contact point, not the centre of the ankle.
    const auto project = [&](V toe) {
        toe.Z = v.door.footHeight(v, toe) + .002;
        return toe;
    };
    const V restPoint = pos + angle.RotateVector(V(bind.X, bind.Y, .0));
    const V wiggle = angle.RotateVector(V(filmed.X - bind.X, filmed.Y - bind.Y, .0));
    // At the end of a bound, bring the hind paws forward to support the
    // pelvis. Retain the individual sideways placement in the take.
    const double settleFactor = smooth(.395, .0, arrival);
    const V restTarget = restPoint + wiggle.GetClampedToMaxSize(.061) * (.17 + .65 * settleFactor);
    const V toePivot = Z * bind.Z;
    // On the downhill edge use a shorter step. If even the patch under
    // the shoulder is out of reach the paw remains unloaded until the
    // chest comes down. Never label a hanging paw as grounded.
    const auto land = [&](V goal, V centre, const FQuat &turn) {
        const V top = centre - turn.RotateVector(toePivot);
        V point = project(goal);
        double r = FMath::Square(reach + .007);
        if (V::DistSquared(point, top) <= r)
            return point;
        V close = project(centre);
        if (V::DistSquared(close, top) > r)
            return close;
        double lo = .0, hi = 1.;
        for (int j = 0; j < 6; ++j)
        {
            double mid = .5 * (lo + hi);
            V test = project(FMath::Lerp(centre, goal, mid));
            if (V::DistSquared(test, top) < r)
            {
                close = test;
                lo = mid;
            }
            else
                hi = mid;
        }
        return close;
    };
    if (!s.set || dt <= .0 || dt > .12 || V::DistSquared(restPoint, s.previous) > .338 * .338)
    {
        s = PawStep();
        s.set = s.grounded = true;
        s.age = .32;
        s.anchor = s.aim = s.at = land(restTarget, shoulder, angle);
        s.orientation = s.lifted = angle;
        s.previous = restPoint;
    }
    const V step = (restPoint - s.previous) / FMath::Max(dt, .001);
    s.previous = restPoint;
    const V shift = step.GetClampedToMaxSize(6.6);
    const double pace = shift.Size2D();
    s.velocity += follow(26., dt) * (shift - s.velocity);
    const V velocity = FMath::Lerp(s.velocity, shift, .69);
    s.age += dt;
    // The source cadence is measured heel-to-heel in the same limb.
    // A toe that landed in front of its shoulder should be taking load,
    // not taking another step as soon as a radius is exceeded.
    const V axis = velocity.GetSafeNormal2D();
    const double driving = smooth(.21, .638, pace) * smooth(3.7, 1.96, pace);
    const double stride = FMath::Lerp(.353, .781, smooth(.31, 4.9, pace));
    const double period = stride / FMath::Max(.05, pace);
    if (s.grounded)
    {
        // In the solved trot the front-left and rear-right lift as
        // one diagonal, the rear feet leading by about three frames.
        static constexpr double liftoff[4] = {.485, .985, .854, .354};
        const double cycle = FMath::Frac(gait / UE_TWO_PI + 1.0 - liftoff[i]);
        // Steer the next landing toward the film's own diagonal.
        // Adjust time only in the air. Never pull a planted pad along
        // the surface to rejoin the cycle after a sharp turn.
        double correction = cycle > .405 ? cycle - 1. : cycle;
        double swingTime = (.526 - FMath::Clamp(correction, -.133, .196)) * period - .28 * dt;
        const double drift = V::Dist2D(s.at, restPoint);
        const double trailing = (shoulder - s.at) | axis;
        const double demand = FMath::Lerp(drift, trailing, driving);
        const V under = s.at + s.orientation.RotateVector(toePivot);
        const double margin = reach - V::Dist(under, shoulder);
        const double ahead =
            V::Dist(shoulder + shift * FMath::Lerp(FMath::Min(.062, .024 + dt), dt * .459, driving), under);
        // Protect the diagonal in support. A fast turn, a displaced
        // torso or a ledge can require an earlier step on one leg.
        const bool paired =
            pawPlan[i ^ 1].grounded || pawPlan[i ^ 1].age > (.84 - .4 * scurry) * pawPlan[i ^ 1].duration;
        // Keep a planted leg under each slow weight transfer. A
        // running cat has a true suspension phase. On a slow turn,
        // wait another beat for an opposite paw to take the load.
        const bool supported =
            scurry > .72 || pawPlan[i ^ 1].grounded || pawPlan[i ^ 2].grounded || pawPlan[i ^ 3].grounded;
        const bool beat = cycle < .196 && demand > .019 && pace > .193 && s.age > .042;
        const bool settle = (pace < .083 && drift > .036) || s.orientation.AngularDistance(angle) > .47;
        const bool timely = demand > .052 + .047 * driving ||
                            (ahead > reach + .006 + .004 * driving && demand > .021) || beat || settle;
        const bool push = demand > .075 + .039 * driving && pace > .31;
        if (margin < -.009 || (supported && (push || (timely && paired && s.age > .025))))
        {
            s.lifted = s.orientation;
            s.anchor = s.at;
            s.grounded = false;
            s.age = FMath::Min(.38 * dt, .008);
            s.duration = FMath::Clamp(FMath::Lerp(.213 / (1. + .956 * pace), swingTime, driving), .049, .231);
            s.clearance = .024 + .011 * smooth(.1, 1.34, pace) + .019 * smooth(1.71, 5.12, pace);
        }
    }
    if (!s.grounded)
    {
        // Forecast the shoulder position at touchdown, and let the pad
        // land a little ahead of it. Re-evaluate while the paw is in
        // flight so stops and reversals do not demand a second slide.
        const double u = sat(s.age / s.duration);
        // Transfer weight vertically before swinging the pad. At the end
        // of a step the pad comes down above a stationary footprint.
        const double ease = smooth(.116, .861, u);
        const double lift = smooth(.0, .376, u) * smooth(1., .61, u);
        const double lead = FMath::Lerp(i < 2 ? .055 : .067, i < 2 ? .101 : .104, driving);
        const V travel = velocity * FMath::Max(.0, s.duration - s.age);
        V offset = velocity * (.121 / (1. + .445 * pace));
        V goal = restTarget + travel + offset.GetClampedToMaxSize(lead);
        goal += driving * axis * ((shoulder - restTarget) | axis);
        const V estimate = land(goal, shoulder + travel, angle);
        // Commit to the footprint before touchdown. A sudden reversal
        // can invalidate it. In that case shorten the step just enough
        // to avoid stretching the arm.
        if (s.age <= 1.02 * dt || u < .58)
            s.aim = estimate;
        else
        {
            const double w = smooth(.765, .58, u);
            s.aim = land(FMath::Lerp(s.aim, estimate, w), shoulder + travel, angle);
        }
        s.at = FMath::Lerp(s.anchor, s.aim, ease);
        // Keep the floor between the end points under the lifted toes.
        s.at.Z = FMath::Max(s.at.Z, v.door.footHeight(v, s.at) + .002);
        s.at.Z += lift * (s.clearance + .29 * FMath::Clamp(filmed.Z - bind.Z, .0, .047));
        const double bend = lift * (.266 - .552 * u);
        s.orientation = FQuat::Slerp(s.lifted, angle, ease) * FQuat(Y, bend);
        if (u >= 1.)
        {
            s.grounded = true;
            s.anchor = s.at;
            s.age = .0;
        }
    }
    V at = s.at + s.orientation.RotateVector(toePivot);
    if (V::DistSquared(at, shoulder) > FMath::Square(reach + .012))
    {
        at = shoulder + (at - shoulder).GetClampedToMaxSize(reach + .012);
        s.at = at - s.orientation.RotateVector(toePivot);
        if (s.grounded)
        {
            s.grounded = false;
            s.anchor = s.at;
            s.lifted = s.orientation;
            s.age = .0;
            s.duration = .075;
        }
    }
    pawTurn = angle.Inverse() * s.orientation;
    return angle.UnrotateVector(at - pos);
}

void Kitten::stepPaw(int i, V shoulder, V elbow, V wrist, V toe, const FQuat &pawTurn)
{
    // Three links from shoulder to paw, or hip to hock and heel. The
    // filmed pole provides a bend direction even at full extension.
    const int chain[4] = {upper[i], knee[i], ankle[i], paw[i]};
    V p[4] = {shoulder, elbow, wrist, toe}, dir[3];
    double lengths[3];
    for (int k = 0; k < 3; ++k)
    {
        const V r = rest(chain[k + 1]) - rest(chain[k]);
        dir[k] = r.GetSafeNormal(1.e-10, -Z);
        lengths[k] = r.Size();
    }
    const V span = toe - shoulder;
    const double maximum = lengths[0] + lengths[1] + lengths[2] - .0007;
    if (span.SizeSquared() > maximum * maximum)
        shoulder = toe - span.GetSafeNormal() * maximum;
    for (int pass = 0; pass < 7; ++pass)
    {
        p[3] = toe;
        for (int k = 2; k >= 0; --k)
            p[k] = p[k + 1] - (p[k + 1] - p[k]).GetSafeNormal(1.e-12, dir[k]) * lengths[k];
        p[0] = shoulder;
        for (int k = 0; k < 3; ++k)
            p[k + 1] = p[k] + (p[k + 1] - p[k]).GetSafeNormal(1.e-12, dir[k]) * lengths[k];
        if (V::DistSquared(p[3], toe) < 1.e-9)
            break;
    }
    // Keep the target foot contact exact. The last mm of residual at
    // extension goes to the mobile shoulder blade rather than the toe.
    p[3] = toe;
    for (int k = 2; k >= 0; --k)
    {
        V axis = (p[k + 1] - p[k]).GetSafeNormal(1.e-12, dir[k]);
        p[k] = p[k + 1] - axis * lengths[k];
        set(chain[k], p[k], faceAxis(dir[k], axis));
    }
    set(paw[i], toe, pawTurn);
}

void Kitten::perform(FValley &v, const FQuat &angle, double dt, bool leaving)
{
    const double t = v.clock;
    placement = angle;
    const double lean = stroke();
    const bool rising = aboard && hop < 1.;
    const double braking = smooth(6., 43., -v.acceleration);
    const double steep = smooth(13., 52., fabs(v.yawRate));
    const double strain = sat(.33 * braking + .683 * steep + .341 * v.boost);
    const double target = smooth(4., 39., v.speed) * boarding;
    pressure += follow(target > pressure ? 7.17 : 4.116, dt) * (target - pressure);
    // Layer weight transfer over the recorded pose. Signed lateral
    // acceleration sets the load. A swivel at rest should have none.
    // The eyes lead the rib cage; the tail responds from root to tip.
    const double seated = boarding * smooth(.57, 1., hop);
    const double load =
        tanh(v.speed * FMath::DegreesToRadians(v.yawRate) / 33.) * smooth(0., 8., v.speed) * seated;
    const double previous = sway, centre = middleBend;
    spring(sway, leanRate, load, 14.6, dt);
    middleBend += follow(10.9, dt) * (.5 * (sway + previous) - middleBend);
    tipBend += follow(8.3, dt) * (.5 * (centre + middleBend) - tipBend);
    const double bank = sway * seated;
    const double lead = FMath::Clamp(sway + .061 * leanRate, -1., 1.) * seated;
    airTime = aboard && hop >= 1. ? airTime + dt : .0;
    arrival = hop < 1. ? 0. : arrival + dt;
    double leap = hop < 1. ? smooth(0., .171, hop) : .0;
    double landingWeight = hop >= 1. ? smooth(.439, .0, arrival) : 0.;
    const auto clip = performance(*this, t, strain, landingWeight, leap);
    static const auto neutral = Acting::at<K>(Take::PipPerch, 0.);
    const double wind = pressure * boarding;
    const double onFoot = (1. - boarding) * (1. - leap);
    const double extension = sin(UE_PI * hop) * leap;
    const double settle = landingWeight * (1. - leap);
    // The quoted joint positions are in metres at Pip's real size.
    // A flexible spine permits fore and hind quarters to settle at
    // different times. A bank transfers weight to the outside feet.
    const V pelvisShift = (clip[K::Pelvis] - neutral[K::Pelvis]) * V(.84, .88, .91);
    const V foreShift = (clip[K::Chest] - neutral[K::Chest]) * V(.81, .93, .883);
    const double shift = boarding * (.012 * braking - .009 * wind);
    const double swat = play.beat == Pastime::Curious ? play.mix * onFoot : .0;
    const double grooming = play.beat == Pastime::Washing ? play.mix * onFoot : .0;
    const double shake = play.beat == Pastime::Ruffling ? play.mix * onFoot : .0;
    const double sniff = play.mix * onFoot - swat;
    const double tap = reachPaw() * onFoot;
    const double wash = grooming * smooth(9., 22., play.frame) * smooth(98., 86., play.frame);
    play.pawLift = .0;
    const double bob = .0023 * sin(t * 4.1) + .0017 * wind * sin(t * 11.3) - .006 * settle;
    const double crouch = onFoot * scurry * smooth(.18, .58, arrival);
    const V base =
        rest(hips) + pelvisShift - Z * (.009 * crouch) +
        V(shift, .008 * bank, bob - .002 * bank * bank - .018 * sniff * smooth(.001, .04, pelvisShift.Z));
    V front = rest(breast) + foreShift - Z * (.028 * crouch) +
              V(shift, .032 * bank,
                bob - .012 * strain * wind - .003 * bank * bank - .032 * swat * smooth(.006, .039, foreShift.Z));
    // Share the load between the planted front pads. During a swipe
    // only the left carries weight. At the end of the stretch, settle
    // both shoulders before the animated chest runs out of leg length.
    for (int i = 0; i < 2; ++i)
    {
        const auto &sole = pawPlan[i];
        const double support = sniff + (i ? -wash : swat + tap);
        if (support <= .0 || !sole.set || !sole.grounded)
            continue;
        const V heel = angle.UnrotateVector(sole.at + sole.orientation.RotateVector(Z * rest(paw[i]).Z) - pos);
        const V shoulder = front + rest(upper[i]) - rest(breast);
        const double reach = V::Dist(rest(upper[i]), rest(knee[i])) + V::Dist(rest(knee[i]), rest(ankle[i])) +
                             V::Dist(rest(ankle[i]), rest(paw[i]));
        V onto = heel - shoulder;
        front += support * onto.GetSafeNormal() * FMath::Clamp(onto.Size() - reach + .010, .0, .029);
    }
    const V rod = rest(breast) - rest(hips);
    const FQuat spine = faceAxis(rod, front - base);
    const FQuat lumbar = FQuat(X, .68 * clip[K::PelvisTurn].X - .094 * bank) * spine;
    const FQuat shoulders = FQuat(X, .62 * clip[K::SpineTurn].X - .207 * bank) * spine;
    begin();
    set(hips, base, lumbar);
    for (int joint : {vertebra[0], vertebra[1], vertebra[2], vertebra[3], back, chest, breast})
    {
        const double u = sat(((rest(joint) - rest(hips)) | rod) / rod.SizeSquared());
        const FQuat orient = FQuat::Slerp(lumbar, shoulders, u);
        const V local = rest(joint) - rest(hips) - rod * u;
        V archBack = clip[K::Back] - neutral[K::Back] - .54 * pelvisShift - .46 * foreShift;
        V vertebraAt = FMath::Lerp(base, front, u) + orient.RotateVector(local) +
                       archBack.GetClampedToMaxSize(.026) * (.574 * 4. * u * (1. - u));
        set(joint, vertebraAt, orient);
    }

    // A cat can dip her shoulders without burying the face in the pad.
    // Apply the filmed nod and sideways glance *after* unwinding the
    // three-quarter bind pose. The head can still follow the courier.
    V neckOffset = (clip[K::Neck] - clip[K::Chest]) - (neutral[K::Neck] - neutral[K::Chest]);
    V upperNeck = front + rest(nape) - rest(breast) + neckOffset * V(.831, .871, .691);
    V headPath = (clip[K::Head] - clip[K::Neck]) - (neutral[K::Head] - neutral[K::Neck]);
    V cranium = upperNeck + V(.054, -.016, .052) + headPath * V(.868, .796, .529);
    upperNeck.Y = FMath::Lerp(upperNeck.Y, front.Y, swat * .24);
    cranium.Y = FMath::Lerp(cranium.Y, upperNeck.Y, swat * .36);
    // Make room for the returning wrist under the chin. The neck
    // starts to retract just before the paw lifts. Keep some of the
    // clearance while Pip lowers the paw to be petted.
    const double recoil = smooth(39., 52., play.frame) * smooth(73., 61., play.frame) * smooth(.0, .64, swat);
    upperNeck += V(-.007, -.006, .006) * recoil;
    cranium += V(-.022, -.012, .014) * recoil;
    cranium += V(-.007, .013, -.036) * wash;
    const double freeLook = onFoot * (1. - lean);
    cranium.Z = FMath::Max(cranium.Z, .128 + .026 * (1. - leap) - .026 * sniff);
    cranium.Y += .012 * bank + .014 * lead + .031 * sin(FMath::DegreesToRadians(look)) * freeLook;
    V nod = clip[K::SkullTurn];
    V nose = (clip[K::Nose] - clip[K::Head]).GetSafeNormal(1.e-10, X);
    double yawDelta = FMath::Clamp(look * (.746 * freeLook + .127 + .165 * wind) +
                                       FMath::RadiansToDegrees(atan2(nose.Y, nose.X)) * (.59 + .147 * lean) +
                                       4.35 * sin(t * 1.89) * (1. - wind) + 9.3 * lead,
                                   -41., 42.);
    double pitch = FMath::Clamp(gaze * (1. - .876 * wind - .917 * sniff) -
                                    FMath::RadiansToDegrees(nod.Y) * (.53 - .257 * wind + .172 * sniff) +
                                    wind * (5.46 + 2.4 * sin(6.34 * t)),
                                -31., 33.);
    if (swat > .0 && visitor.aloft)
    {
        const FRotator sight = (angle.UnrotateVector(visitor.path - pos) - cranium).Rotation();
        yawDelta = FMath::Lerp(yawDelta, FMath::Clamp(sight.Yaw, -56., 56.), .739 * swat);
        pitch = FMath::Lerp(pitch, FMath::Clamp(sight.Pitch, -38., 39.), .623 * swat);
    }
    yawDelta = FMath::Lerp(yawDelta,
                           FMath::Clamp(FMath::RadiansToDegrees(atan2(nose.Y, nose.X)) * .821, -32., 32.), wash);
    pitch = FMath::Lerp(pitch, FMath::Clamp(-FMath::RadiansToDegrees(nod.Y) * .923, -49., -16.), wash);
    const double roll = FMath::Clamp(
        (29. + 22.4 * shake + 13. * wash) * nod.X + 3.41 * sin(2.38 * t) + 6.37 * lean - 10.7 * bank, -26., 25.);
    FQuat glance = FRotator(pitch, yawDelta, roll).Quaternion() * FQuat(Z, FMath::DegreesToRadians(turnToFront));
    FQuat turnNeck = faceAxis(rest(nape) - rest(breast), upperNeck - front);
    V lowerNeck = front + turnNeck.RotateVector(rest(neck) - rest(breast));
    set(neck, lowerNeck, turnNeck);
    set(nape, upperNeck, faceAxis(rest(head) - rest(nape), cranium - upperNeck));
    set(head, cranium, glance);
    Expression face;
    const double pleased = pawGame ? .0 : smooth(.617, .887, petTime) * smooth(2.376, 1.741, petTime);
    face.blink = FMath::Max(Expression::eyelids(t * .826 + 1.17), pleased);
    face.blink =
        FMath::Max(face.blink, .849 * wash + shake * smooth(16., 32., play.frame) * smooth(96., 81., play.frame));
    if (!v.simulationOnly)
        react(face);
    V lidLift = forwardOf(-turnToFront) * (.0093 * smooth(.28, .991, face.blink));
    set(lid, cranium + glance.RotateVector(rest(lid) - rest(head) + lidLift), glance);
    for (int i = 0; i < 2; ++i)
    {
        const double sign = i ? -1. : 1.;
        const double cycle = FMath::Fmod(t + i * 1.313, 3.762);
        const double flick = smooth(.48, .568, cycle) * smooth(.786, .599, cycle);
        const double lay = 3.7 * sin(t * 2.93 + i) + 12.4 * flick + 11.4 * lean +
                           wind * (19.6 + 3.91 * sin(16.7 * t + i) + 3.11 * strain);
        spin(ear[i], FRotator(-.89 * lay, .0, sign * .676 * lay).Quaternion() * glance);
    }
    // The tip uses the filmed sweep. Lengths come from the character's
    // actual tail, which contains an extra short link next to the rump.
    const V tailBase = base + lumbar.RotateVector(rest(tail[0]) - rest(hips));
    V tip = tailBase;
    for (int i = 0; i < 7; ++i)
    {
        int segment = FMath::Clamp(i - 1, 0, 4);
        int k = int(K::T0) + segment;
        const double u = double(i) / 6.;
        V direction = (clip.data[k + 1] - clip.data[k]).GetSafeNormal(1.e-10, -X);
        V curved = .367 * direction +
                   .316 * (clip.data[FMath::Min(k + 2, int(K::T5))] - clip.data[FMath::Max(k - 1, int(K::T0))])
                              .GetSafeNormal(1.e-10, direction);
        V trail = V(-.94, .16 * sin(t * 5.71 - u * 3.84), .19 * sin(9.4 * t - 4.36 * u));
        V flutter = V(.0, .148 * sin(t * 2.47 - u * 3.12), .085 * cos(3.43 * t - 4.22 * u));
        V aim = FMath::Lerp(curved.GetSafeNormal(1.e-10, -X) + flutter, trail, (.19 + .273 * u) * wind);
        // Counterbalance to the outside. Rotate the sampled tangents
        // in the pad plane, preserving their filmed elevation, sweep
        // and individual link lengths. The tip is last to change sides.
        const double progress = FMath::Min(1., (i + .5) / 6.);
        const double delay = progress < .5 ? FMath::Lerp(sway, middleBend, progress * 2.)
                                           : FMath::Lerp(middleBend, tipBend, progress * 2. - 1.);
        const double bend = seated * (.068 * sway + .42 * smooth(.0, 1., progress) * delay);
        aim = FQuat(Z, bend).RotateVector(aim);
        aim.Z += .254 * onFoot * settle;
        aim = aim.GetSafeNormal(1.e-10, -X);
        const int link = FMath::Min(i, 5);
        const V tangent = rest(tail[link + 1]) - rest(tail[link]);
        if (!leaving && hop >= 1. && tip.Z < .078)
            aim.Z = FMath::Max(aim.Z, (.039 - tip.Z) / FMath::Max(.001, tangent.Size()));
        aim = aim.GetSafeNormal(1.e-10, -X);
        set(tail[i], tip, faceAxis(tangent, aim));
        if (i < 6)
            tip += tangent.Size() * aim;
    }
    double contact = 0., stretch = 0.;
    for (int i = 0; i < 4; ++i)
    {
        const bool fore = i < 2;
        const int side = i & 1;
        auto shiftLimb = [&](K foreleg, K hindleg) {
            K key = fore ? foreleg : hindleg;
            return clip.side(key, side) - neutral.side(key, side);
        };
        V attach = fore ? front : base;
        const FQuat orient = fore ? shoulders : lumbar;
        V socket = attach + orient.RotateVector(rest(upper[i]) - rest(fore ? breast : hips));
        V a = rest(knee[i]) + shiftLimb(K::LeftElbow, K::LeftKnee);
        V b = rest(ankle[i]) + shiftLimb(K::LeftWrist, K::LeftHock);
        V step = shiftLimb(K::LeftFpaw, K::LeftHpaw);
        V pawAt = rest(paw[i]) + step * V(.912, .729, .94) * (1. - boarding + extension * boarding);
        // Keep the captured elbow and wrist poles. Move each toe in the
        // frame of its support, the world on foot and the saddle in flight.
        FQuat foot = FQuat::Identity;
        if (hop >= 1. && boarding < .001)
        {
            pawAt = foothold(v, i, socket, pawAt, angle, dt, foot);
            if (tap > .0 && i == 1)
            {
                // Pip offers the pad. Lark follows its solved position
                // later in this tick. The hidden anchor is kept through
                // the exchange so the paw can land on its original mark.
                const V path = clip[K::RightFpaw] - neutral[K::RightFpaw];
                const V aim = pawAt + V(.133, .012, .233) + (path - V(.117, .0, .211)) * V(.47, .67, .45);
                V targetPaw = FMath::Lerp(pawAt, aim, tap);
                const double reach = V::Dist(rest(upper[i]), rest(knee[i])) +
                                     V::Dist(rest(knee[i]), rest(ankle[i])) +
                                     V::Dist(rest(ankle[i]), rest(paw[i]));
                targetPaw = socket + (targetPaw - socket).GetClampedToMaxSize(reach - .003);
                play.pawLift = FMath::Max(.0, targetPaw.Z - pawAt.Z);
                pawAt = targetPaw;
                foot *= FQuat(Y, -1.379 * tap);
            }
            if (grooming > .0 && i == 1 && play.frame > 8. && play.frame < 100.)
            {
                // The same pad returns to exactly its old anchor. Use the
                // recorded head and paw paths, with the pad cupped just
                // below the muzzle while the head dips towards it.
                const auto sample = Acting::at<K>(Take::PipGroom, play.frame);
                const auto still = Acting::at<K>(Take::PipGroom, .0);
                const V arc = sample[K::RightFpaw] - still[K::RightFpaw];
                const double weight = smooth(8., 15., play.frame) * smooth(100., 92., play.frame) * grooming;
                V washed = pawAt + arc * V(.956, .77, 1.);
                // Follow the actual wipe in the take. The muzzle extends
                // past the fitted nose joint, especially on a deep nod.
                const V forward = forwardOf(-turnToFront);
                const V cheek = cranium + glance.RotateVector(.103 * forward - .057 * Z);
                const V faceAt = cranium + glance.RotateVector(.017 * forward);
                const double bend = wash * smooth(.031, .128, arc.Z);
                washed += .789 * bend * (cheek - washed).GetClampedToMaxSize(.078);
                const V offset = washed - faceAt;
                washed += offset.GetSafeNormal(1.e-8, -Z) * FMath::Max(.0, .1004 - offset.Size());
                const double reach = V::Dist(rest(upper[i]), rest(knee[i])) +
                                     V::Dist(rest(knee[i]), rest(ankle[i])) +
                                     V::Dist(rest(ankle[i]), rest(paw[i]));
                washed = socket + (washed - socket).GetClampedToMaxSize(reach + .002);
                washed.Z = FMath::Max(pawAt.Z, washed.Z);
                play.pawLift = (washed.Z - pawAt.Z) * weight;
                pawAt = FMath::Lerp(pawAt, washed, weight);
                foot = foot * FQuat(Y, -1.04 * smooth(.018, .134, play.pawLift)) * FQuat(X, .27 * bend);
            }
            if (swat > .0 && i == 1 && play.frame > 38. && play.frame < 79.)
            {
                // Lift the right pad from its real planted position.
                // Preserve its take-off and landing target through the
                // swat. Neither the opposite paw nor the hind legs slide.
                const auto start = Acting::at<K>(Take::PipChase, 38.);
                const auto end = Acting::at<K>(Take::PipChase, 79.);
                const auto now = Acting::at<K>(Take::PipChase, play.frame);
                const double u = smooth(38., 79., play.frame);
                const V restPath = FMath::Lerp(start[K::RightFpaw], end[K::RightFpaw], u);
                V path = (now[K::RightFpaw] - restPath) * V(1.046, .886, .981);
                path.Z = FMath::Max(.0, path.Z);
                const double weight = smooth(38., 44., play.frame) * smooth(79., 73., play.frame) * swat;
                play.pawLift = path.Z * weight;
                pawAt += path * weight;
                // On interruption, do not take a straight chord through
                // the whiskers on the way back to the planted target.
                V chin = cranium + glance.RotateVector(.031 * forwardOf(-turnToFront) - .008 * Z);
                V away = pawAt - chin;
                double ease = smooth(.196, .113, away.Size()) * smooth(.0, .039, play.pawLift);
                pawAt += ease * V(.032, .029, -.014);
                b += ease * V(.017, .026, -.019);
                const double reach = V::Dist(rest(upper[i]), rest(knee[i])) +
                                     V::Dist(rest(knee[i]), rest(ankle[i])) +
                                     V::Dist(rest(ankle[i]), rest(paw[i]));
                pawAt = socket + (pawAt - socket).GetClampedToMaxSize(reach + .011);
                foot = foot * FQuat(Y, -.96 * smooth(.014, .217, play.pawLift)) *
                       FQuat(X, .41 * weight * sin(UE_PI * u));
            }
        }
        else
        {
            auto &plant = pawPlan[i];
            if (hop >= 1.)
                pawAt = rest(paw[i]);
            else
            {
                double high = fore ? (rising ? .518 : .427) : .655;
                double tuck = smooth(.0, high, hop) * smooth(1., high, hop);
                pawAt.Z += .057 * tuck;
                pawAt.X += (fore ? .043 : -.052) * extension;
                // Preserve the weight-bearing pose at toe-off. The front
                // paws tuck first and reach again before the back pair.
                if (plant.set)
                {
                    V from = plant.at + plant.orientation.RotateVector(rest(paw[i]).Z * Z);
                    V start = angle.UnrotateVector(from - origin);
                    double fold = smooth(.0, fore ? .139 : .209, hop);
                    pawAt = FMath::Lerp(start, pawAt, fold);
                }
                V goal = rest(paw[i]);
                if (!rising)
                {
                    V toward = pos + angle.RotateVector(V(goal.X, goal.Y, .0));
                    const double floor = v.door.footHeight(v, toward);
                    goal.Z += FMath::Clamp(floor - v.door.footHeight(v, pos), -.021, .038);
                }
                pawAt = FMath::Lerp(pawAt, goal, smooth(fore ? .71 : .81, 1., hop));
                // Preserve the shoulder limit while she changes direction
                // in the air. No fixed contact until the pad is below her.
                const double reach = V::Dist(rest(upper[i]), rest(knee[i])) +
                                     V::Dist(rest(knee[i]), rest(ankle[i])) +
                                     V::Dist(rest(ankle[i]), rest(paw[i]));
                pawAt = socket + (pawAt - socket).GetClampedToMaxSize(reach + .010);
                const double flex = FMath::Min(.46, 5.1 * FMath::Max(.0, pawAt.Z - rest(paw[i]).Z));
                foot = FQuat(Y, flex);
            }
            plant.grounded = false;
            if (hop > .209)
                plant.set = false;
        }
        stepPaw(i, socket, a, b, pawAt, foot);
        if (hop >= 1. && boarding > .999)
            contact = FMath::Max(contact, V::Dist(joints[paw[i]].at, rest(paw[i])));
        stretch = FMath::Max(stretch, V::Dist(socket, joints[upper[i]].at));
    }
    // A replay needs the inherited positions of the ear and toe
    // joints, too. Those are normally solved with the skin refresh.
    static const bool fullSkin = FParse::Param(FCommandLine::Get(), TEXT("FriendProbe"));
    if (!v.simulationOnly)
        pose(FTransform(angle, 100. * pos));
    else if ((fullSkin && !v.proof.IsEmpty()) || lean > .0)
        inherit();
    V top = cranium + glance.RotateVector({.012, .0, .056});
    crown = pos + angle.RotateVector(top);
    // The meeting point is on the underside of the soft pad.
    raisedPad = pos + angle.RotateVector(joints[paw[1]].at +
                                         joints[paw[1]].turn.RotateVector(V(.009, .0, -rest(paw[1]).Z)));
    // These contact landmarks are also used to inspect the costume.
    const V brow = cranium + glance.RotateVector(forwardOf(-turnToFront) * .017);
    earsAt = pos + angle.RotateVector(brow);
    chestAt = pos + angle.RotateVector(front);
    rumpAt = pos + angle.RotateVector(base);
    for (int i = 0; i < 4; ++i)
        pawsAt[i] = pos + angle.RotateVector(joints[paw[i]].at);
    static const bool inspect = FParse::Param(FCommandLine::Get(), TEXT("CastProbe"));
    if (inspect && !v.proof.IsEmpty())
    {
        if (poses.IsEmpty())
            poses =
                TEXT("tick,time,boarding,pressure,sway,scurry,hop,skull_x,skull_y,skull_z,chest_x,chest_y,chest_"
                     "z,rump_x,rump_y,rump_z,tail_x,tail_y,tail_z,yaw,pitch,roll,pad_drift,shoulder_slide,"
                     "brow_x,brow_y,brow_z,nose_x,nose_y,nose_z,back_x,back_y,back_z,hip_x,hip_y,hip_z,"
                     "frontL_x,frontL_y,frontL_z,frontR_x,frontR_y,frontR_z,"
                     "hindL_x,hindL_y,hindL_z,hindR_x,hindR_y,hindR_z,"
                     "pad_x,pad_y,pad_z,dir_x,dir_y,dir_z,up_x,up_y,up_z,"
                     "bank,turn_load,lead,tail_base_y,middle_y,tail_delay,paw_gait,paw_yaw,"
                     "lf_x,lf_y,lf_z,lf_height,lf_stance,rf_x,rf_y,rf_z,rf_height,rf_stance,"
                     "lh_x,lh_y,lh_z,lh_height,lh_stance,rh_x,rh_y,rh_z,rh_height,rh_stance,beat,beat_frame,beat_"
                     "weight,swat,blue_x,blue_y,blue_z,blue,"
                     "rf_elbow_x,rf_elbow_y,rf_elbow_z,rf_wrist_x,rf_wrist_y,rf_wrist_z,"
                     "pet_time,high_five,offer,pat,tap_x,tap_y,tap_z\n");
        poses.Appendf(TEXT("%d,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f,%."
                           "5f,%.5f,%.5f,%.5f,%.5f,%.6f,%.6f"),
                      v.frame, t, boarding, pressure, sway, scurry, hop, brow.X, brow.Y, brow.Z, front.X, front.Y,
                      front.Z, base.X, base.Y, base.Z, tip.X, tip.Y, tip.Z, yawDelta, pitch, roll, contact,
                      stretch);
        const FTransform cloth = v.door.frame(v);
        auto append = [&](V landmark) {
            V w = cloth.InverseTransformPosition(100. * (pos + angle.RotateVector(landmark))) * .01;
            poses.Appendf(TEXT(",%.6f,%.6f,%.6f"), w.X, w.Y, w.Z);
        };
        append(brow);
        append(cranium + glance.RotateVector(.086 * forwardOf(-turnToFront) - .028 * Z));
        append(front);
        append(base);
        for (int i : paw)
            append(joints[i].at);
        auto padPoint = [&](V p) {
            V u = cloth.InverseTransformPosition(
                      v.pilot->GetComponentTransform().TransformPosition(100. * (saddle() + p))) *
                  .01;
            poses.Appendf(TEXT(",%.6f,%.6f,%.6f"), u.X, u.Y, u.Z);
        };
        padPoint(V::ZeroVector);
        padPoint(X);
        padPoint(Z);
        poses.Appendf(TEXT(",%.7f,%.7f,%.7f,%.7f,%.7f,%.7f,%.7f,%.7f"), bank, load, lead, tailBase.Y,
                      joints[tail[4]].at.Y, tipBend, gait, yaw);
        for (int i = 0; i < 4; ++i)
        {
            V world = pos + angle.RotateVector(joints[paw[i]].at);
            V toe = world - angle.RotateVector(joints[paw[i]].turn.RotateVector(rest(paw[i]).Z * Z));
            double height = toe.Z - v.door.footHeight(v, toe);
            poses.Appendf(TEXT(",%.7f,%.7f,%.7f,%.7f,%d"), world.X, world.Y, world.Z, height,
                          int(pawPlan[i].grounded && (i != 1 || play.pawLift <= .000001)));
        }
        poses.Appendf(TEXT(",%d,%.6f,%.5f,%.7f,%.7f,%.7f,%.7f,%d"), int(play.beat), play.frame, play.mix,
                      play.pawLift, visitor.path.X, visitor.path.Y, visitor.path.Z, int(visitor.aloft));
        append(joints[knee[1]].at);
        append(joints[ankle[1]].at);
        poses.Appendf(TEXT(",%.6f,%d,%.6f,%.6f"), petTime, int(pawGame), tap, lean);
        append(angle.UnrotateVector(raisedPad - pos));
        poses += TEXT("\n");
    }
}
