#include "Doorstep.h"
#include "Valley.h"

using namespace Spring;

namespace
{
const V RollPoint(.082, .001, -.125);
}

void Doorstep::WeightShift::sample(int i, V ankle, FQuat shoe, double dt)
{
    auto &b = boot[i];
    const V centre = ankle + shoe.RotateVector(RollPoint);
    b.rate = b.ready && dt > .0 && dt < .085
                 ? ((centre - b.last) / dt).GetClampedToMaxSize(12.3)
                 : V::ZeroVector;
    b.last = centre;
    b.ready = dt > .0;
}

// Match the last rendered contacts to the next movement. The film has
// an anticipation and a short first stride. Multiplying the full clip
// speed by elapsed time during that anticipation skates both boots.
void Doorstep::WeightShift::measure(const FValley &v, bool leaving, double step)
{
    interval = step;
    const Doorstep &d = v.door;
    const FTransform pose = d.frame(v);
    dash = leaving ? .0 : d.strideMix();
    starting = leaving;
    stopping = !leaving;
    time = resume = .0;
    yaw = d.bodyYaw;
    double supportScore[2] = {};
    for (int i = 0; i < 2; ++i)
    {
        const auto &leg = v.legs[i];
        if (leg.ankle.Z > -.38 + .375 * dash)
        {
            starting = stopping = false;
            return;
        }
        anchor[i] = pose.TransformPosition(100. * leg.ankle) * .01;
        tilt[i] = pose.GetRotation() * leg.shoe;
        // A low heel or toe can bear the weight. If both boots are
        // down, keep the one still bearing weight in the recording.
        double gap = 1.;
        for (V local : Sole)
        {
            const V at = anchor[i] + tilt[i].RotateVector(local);
            gap = FMath::Min(gap, at.Z - d.footHeight(v, at));
        }
        const double phase = FMath::Frac(d.gait / UE_TWO_PI + .5 * i);
        airborne[i] = dash * smooth(.007, .152, gap);
        boot[i].carry = boot[i].rate;
        boot[i].amount = smooth(.006, .083, gap) * smooth(1.46, 4.76, boot[i].rate.Size());
        supportScore[i] = smooth(.083, .003, gap) + .71 * smooth(.0, .117, phase) * smooth(.609, .391, phase);
    }
    first = supportScore[0] < supportScore[1] ? 0 : 1;
    // A longer last stride takes longer to gather. Pick the foot
    // that is already free first, then bring the other alongside.
    auto settle = [&](int i) {
        const double span = V::Dist2D(anchor[i], v.pos + d.momentum * .057);
        return .16 + .114 * smooth(.04, .46, span);
    };
    edge = settle(first);
    release = edge;
    finish = edge + settle(1 - first);
    if (dash > .0)
    {
        // A stop during flight has no stance foot. Bring down the
        // leading boot, then gather the other. A late toe-off can
        // overlap the catch if the rear leg is already near extension.
        const V rest = v.pos + .057 * d.momentum;
        const int ahead = ((anchor[1] - anchor[0]) | d.momentum) > .0 ? 1 : 0;
        const bool bothFree = FMath::Max(supportScore[0], supportScore[1]) < 1.;
        if (bothFree || V::Dist2D(anchor[1 - first], rest) > .486)
            first = ahead;
        const double span = V::Dist2D(anchor[first], rest);
        const double tail = V::Dist2D(anchor[1 - first], rest);
        const double catchTime = .096 + .114 * smooth(.107, .673, span);
        edge = FMath::Lerp(settle(first), catchTime, dash);
        release = edge * (1. - dash * smooth(.328, .569, tail));
        finish = FMath::Max(edge + .071, release + settle(1 - first));
    }
}

void Doorstep::WeightShift::place(const FValley &v, Posture &p, const FTransform &frame) const
{
    const auto &d = v.door;
    if ((!starting && !stopping) || d.mode != Travel::Walking)
        return;
    const double pivotAngle = FMath::FindDeltaAngleDegrees(yaw, d.bodyYaw);
    const double angle = fabs(pivotAngle);
    const double turning = FMath::Lerp(smooth(57., 14., angle), 1., d.sprintLead);
    const double weight = turning * smooth(.318, .0, d.pip.stroke()) *
                          FMath::Max(smooth(2.84, 1.43, d.walk), starting ? d.sprintLead : dash) *
                          smooth(.217, .009, d.orders.talk);
    if (weight <= .0)
        return;
    double lower = .0;
    for (int i = 0; i < 2; ++i)
    {
        const V begin = frame.InverseTransformPosition(anchor[i] * 100.) * .01;
        const FQuat flat = frame.GetRotation().Inverse() * tilt[i];
        auto &leg = p.side[i];
        const auto &bones = v.rider.limb[i];
        if (starting)
        {
            const double f = d.startFrames;
            double contact = i ? smooth(10.6, 5.33, f) : smooth(2.69, .34, f);
            const double launch = d.sprintLead;
            contact = FMath::Lerp(contact, i ? smooth(3.91, 1.79, f) : smooth(3.79, .065, f), launch);
            if (contact <= .0)
                continue;
            // Step into a sudden change of direction one boot at a
            // time, keeping the other one down until it can follow.
            const bool outside = (pivotAngle > .0) == (i == 1);
            const double swing = outside ? smooth(12., 76., angle) : smooth(62., 137., angle);
            const double step = launch * swing;
            contact *= 1. - step;
            // The stance foot lifts about its toe while the other
            // crosses it. Rotate around the welt rather than the ankle.
            const double toe = i ? FMath::Lerp(smooth(4.13, 8.67, f), smooth(.29, 2.48, f), launch) : .0;
            const FQuat turn = FQuat::Slerp(flat, leg.shoe, toe);
            const V pivot = V(.147, .0, -.126);
            const V mark = begin + flat.RotateVector(pivot) - turn.RotateVector(pivot);
            leg.ankle = FMath::Lerp(leg.ankle, mark, weight * contact);
            if (launch > .0)
            {
                const double lift = i ? .032 * smooth(1.47, 2.53, f) * smooth(3.91, 2.53, f)
                                      : .062 * smooth(.23, 1.95, f) * smooth(3.79, 1.93, f);
                const double arc = .071 * 4. * step * (1. - step) * smooth(3.65, 1.41, f);
                leg.ankle.Z += (lift * launch + arc) * weight;
            }
            leg.shoe = FQuat::Slerp(leg.shoe, turn, weight * contact);
        }
        else
        {
            const double u = i == first ? sat(time / edge) : sat((time - release) / (finish - release));
            const double t = smooth(.0, 1., u);
            const V neutral(-.043 + (i ? .032 : -.032), i ? .123 : -.123, .0);
            V target = neutral;
            const V world = frame.TransformPosition(100. * target) * .01;
            V up = d.deck ? Z : frame.InverseTransformVectorNoScale(d.footNormal(v, world.X, world.Y, .147));
            FQuat end = FQuat::FindBetweenNormals(Z, up) * FQuat(Z, FMath::DegreesToRadians(i ? 8.4 : -8.4));
            double depth = .0;
            for (V pt : Sole)
                depth = FMath::Max(depth, .002 - (up | end.RotateVector(pt)) / FMath::Max(.41, up.Z));
            target.Z = d.footHeight(v, world) - frame.GetLocation().Z * .01 + depth;
            const double separation = V::Dist2D(begin, target);
            const double move = smooth(.022, .117, separation);
            const double lift = 4. * t * (1. - t) * move;
            V point = FMath::Lerp(begin, target, t);
            point += V(.0, i ? .023 : -.023, .026 + .069 * separation) * lift;
            // A boot already in the air has no patch of earth to hold.
            // Keep playing the recorded swing while transferring weight
            // onto the last footprint. Catch the moving boot as it lowers.
            const double catchBoot = 1. - airborne[i] * smooth(.174, .016, time);
            const double retention = weight * catchBoot * FMath::Max(dash, smooth(.569, .458, separation)) *
                                     smooth(finish + .038, finish - .062, time) * smooth(.147, .0, resume);
            leg.ankle = FMath::Lerp(leg.ankle, point, retention);
            leg.shoe = FQuat::Slerp(leg.shoe, FQuat::Slerp(flat, end, t), retention);
            // Stopping in mid-stride used to freeze the airborne foot
            // in world space for a tick. Keep its incoming velocity as
            // the first tangent, then hand back to the lowering leg.
            const auto &b = boot[i];
            const double elapsed = time + interval;
            const double ease = b.amount * smooth(.106, .008, elapsed) * weight;
            if (ease > .0)
            {
                const V coast = b.carry * (elapsed * exp(-8.4 * elapsed)) - Z * (4.905 * elapsed * elapsed);
                const V sole = begin + flat.RotateVector(RollPoint) + frame.InverseTransformVectorNoScale(coast);
                const V change = sole - leg.shoe.RotateVector(RollPoint) - leg.ankle;
                leg.ankle += change.GetClampedToMaxSize(.247) * ease;
            }
        }
        // Preserve the support point through the knee solve, including
        // the last half-step on a bank.
        V hip = p.seat + p.pelvis.RotateVector(v.rider.rest(bones.hip) - v.rider.saddle);
        double length = V::Dist(v.rider.rest(bones.knee), v.rider.rest(bones.hip)) +
                        V::Dist(v.rider.rest(bones.ankle), v.rider.rest(bones.knee)) - .00183;
        const double rise = sqrt(FMath::Max(.0, length * length - V::DistSquared2D(leg.ankle, hip)));
        lower = FMath::Max(lower, hip.Z - leg.ankle.Z - rise);
    }
    p.seat.Z -= FMath::Min(.116, lower);
}
