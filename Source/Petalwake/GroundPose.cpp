#include "Doorstep.h"
#include "Valley.h"

#include "Blocking.h"
#include "Fur.h"

using namespace Spring;

namespace
{
using H = Acting::Human;
using Take = Acting::Cue;

// The collision spheres include spare clearance for the force of
// impact. As their velocity dies away, settle the much narrower shoe
// or glove onto its own support patch. Lift away on the first push.
double restingWeight(const Doorstep &door)
{
    const double load = smooth(.057, .228, door.rag.contact);
    if (door.mode == Travel::Tumble)
        return load * smooth(.541, 1.077, door.age);
    if (door.mode == Travel::Rise)
        return load * smooth(.513, .0, door.age / door.rag.rise.match);
    return 0.;
}

// At the edge of a shelf, the two feet can be above different slopes.
// The flexion limits protect the knee during impact but may hold the heel
// above a descending bank. Swing the shin down once the roll has slowed.
// Alternate between the local terrain plane and the hip's reach sphere.
// The normal welt, angular rate and knee solves below still run afterwards.
void settleOverhang(FValley &v, Posture &p, int i, const FTransform &frame, double weight)
{
    const auto &door = v.door;
    // Wait out the first rebound. At impact the ankle can be far from
    // the floor for a reason, even when the torso has already touched it.
    if (door.mode == Travel::Tumble)
        weight *= smooth(.746, 1.023, door.age);
    if (weight <= .0 || door.deck)
        return;
    auto &leg = p.side[i];
    const auto &rig = v.rider;
    const auto &bones = rig.limb[i];
    const V hip = p.seat + p.pelvis.RotateVector(rig.rest(bones.hip) - rig.saddle);
    const V ankle = frame.TransformPosition(leg.ankle * 100.) * .01;
    const double clearance = ankle.Z - door.footHeight(v, ankle);
    if (clearance < .18)
        return;
    const V base = frame.TransformPosition(hip * 100.) * .01;
    const double reach = V::Dist(rig.rest(bones.knee), rig.rest(bones.hip)) +
                         V::Dist(rig.rest(bones.knee), rig.rest(bones.ankle)) - .009;
    const V shin = leg.ankle - leg.knee;
    // On a large drop a free leg swings about the hip. Shortening the
    // hip-to-ankle span without moving the thigh can bend the knee the
    // wrong way as the sole meets the next shelf.
    const double open = smooth(.289, .563, clearance);
    const double span = FMath::Lerp(FMath::Min(reach, V::Dist(ankle, base)), reach, open);
    V goal = ankle;
    const FQuat boot = frame.GetRotation() * leg.shoe;
    for (int n = 0; n < 9; ++n)
    {
        const V normal = door.footNormal(v, goal.X, goal.Y, .126);
        double radius = .068;
        for (V point : Sole)
            radius = FMath::Max(radius, .005 - (normal | boot.RotateVector(point)));
        const double height = (goal.Z - door.footHeight(v, goal)) * normal.Z;
        double drop = height - radius;
        if (n && open > .0)
        {
            const auto swing = FQuat::FindBetweenNormals((ankle - base).GetSafeNormal(), (goal - base).GetSafeNormal());
            const auto at = FQuat::Slerp(FQuat::Identity, swing, .69) * boot;
            double welt = goal.Z - door.footHeight(v, goal) - .064;
            for (V corner : Sole)
            {
                const V q = goal + at.RotateVector(corner);
                welt = FMath::Min(welt, q.Z - door.footHeight(v, q) - .004);
            }
            drop = FMath::Lerp(drop, welt * normal.Z, open);
        }
        if (!n)
            weight *= smooth(.064, .165, drop) * smooth(3.42, 1.03, door.rag.movement);
        if (fabs(drop) <= .003 || (!n && drop < .0) || weight <= .0)
            break;
        // Gravity leads on shallow slopes. At a break in the hill,
        // let the toe find the nearer face before straightening the leg.
        const V pull = (normal + Z * .321).GetSafeNormal();
        goal -= pull * FMath::Min(.236, drop / FMath::Max(.54, pull | normal));
        V delta = (goal - base).GetClampedToMaxSize(reach);
        if (open > .0)
            delta = FMath::Lerp(delta, delta.GetSafeNormal(1.e-9, -Z) * span, open);
        goal = base + delta;
    }
    if (V::DistSquared(ankle, goal) < 1.e-7 || weight <= .0)
        return;
    V blend = FMath::Lerp(ankle, goal, weight) - base;
    if (open > .0)
    {
        const double radius = FMath::Lerp(V::Dist(ankle, base), V::Dist(goal, base), weight);
        blend = FMath::Lerp(blend, blend.GetSafeNormal(1.e-8, -Z) * radius, open);
        const V forward = p.pelvis.RotateVector({.86, i ? .5 : -.5, .0});
        const V aim = hip + frame.InverseTransformVectorNoScale(blend) * .47 + forward * .17;
        leg.knee = FMath::Lerp(leg.knee, aim, open * weight);
    }
    leg.ankle = frame.InverseTransformPosition(100. * (base + blend)) * .01;
    rig.plant(p, i);
    const FQuat travel = FQuat::FindBetweenNormals(shin.GetSafeNormal(), (leg.ankle - leg.knee).GetSafeNormal());
    leg.shoe = FQuat::Slerp(FQuat::Identity, travel, .69) * leg.shoe;
}

// A sideways bounce can place the lower leg on the wrong side of
// its hinge. A planted ankle alone does not disambiguate that fold.
// Keep the knee in its forward arc as the heel passes below the hip.
void guideFold(const FValley &v, Posture &pose, int index, const FTransform &frame)
{
    if (!v.door.collision.hit)
        return;
    const auto &rig = v.rider;
    const auto &leg = rig.limb[index];
    auto &side = pose.side[index];
    const V hip = pose.seat + pose.pelvis.RotateVector(rig.rest(leg.hip) - rig.saddle);
    V foot = pose.pelvis.UnrotateVector(side.ankle - hip);
    V bend = pose.pelvis.UnrotateVector(side.knee - hip);
    const double sign = index ? 1. : -1.;
    const double inverted = smooth(-.123, .094, foot.Z) * smooth(.491, .304, foot.X);
    const double reverse = smooth(-.168, -.292, bend.X) * smooth(-.26, .023, bend.Z);
    const double high = smooth(.144, .253, bend.Z) * smooth(.264, .047, bend.X);
    const double guide = FMath::Max3(inverted, reverse, high);
    if (guide <= .0)
        return;

    // Retain the kick out to the side, then let gravity open the
    // lower leg. Keep the ankle clear of the pelvis as it unfolds.
    const V before = side.ankle;
    V goal = foot;
    goal.Z = FMath::Min(foot.Z, -.254);
    goal.Y = sign * FMath::Max(.103, sign * foot.Y);
    goal.X = FMath::Clamp(goal.X, -.273, .227);
    goal = goal.GetSafeNormal() * FMath::Clamp(goal.Size(), .271, .734);
    side.ankle = FMath::Lerp(before, hip + pose.pelvis.RotateVector(goal), guide);
    const V pole(FMath::Max(.295, bend.X), sign * FMath::Max(.153, sign * bend.Y),
                 FMath::Min(bend.Z, -.036));
    side.knee = FMath::Lerp(side.knee, hip + pose.pelvis.RotateVector(pole), guide);

    for (int pass = 0; pass < 4; ++pass)
    {
        rig.plant(pose, index);
        const V at = frame.TransformPosition(side.ankle * 100.) * .01;
        const FQuat shoe = frame.GetRotation() * side.shoe;
        double press = v.door.footHeight(v, at) + .075 - at.Z;
        V low = at;
        for (V corner : Sole)
        {
            const V point = at + shoe.RotateVector(corner);
            const double depth = v.door.footHeight(v, point) + .006 - point.Z;
            if (depth > press)
            {
                low = point;
                press = depth;
            }
        }
        if (press < .0001 || pass == 3)
            break;
        const V grade = v.door.footNormal(v, low.X, low.Y, .082);
        side.ankle += frame.InverseTransformVectorNoScale(grade) * (press * grade.Z);
    }
}

// Carry the bend relative to both moving ends of the leg. A second
// bounce releases the planted-foot constraint, but a shortened leg
// can still flip between opposite solutions of the hinge in one tick.
// Keep both lengths, the boot contact and the changing slope intact.
void followKnee(const FValley &v, Posture::Side &leg, V hip, V offset, V upChest, const FTransform &frame, double dt)
{
    const V axis = (leg.ankle - hip).GetSafeNormal();
    const V middle = hip + axis * (axis | (leg.knee - hip));
    const V target = leg.knee - middle;
    const double radius = target.Size();
    V from = frame.InverseTransformVectorNoScale(offset);
    from -= axis * (from | axis);
    if (radius < .025 || !from.Normalize(1.e-5))
        return;

    const V tangent = axis ^ from;
    const double arc = atan2(target | tangent, target | from);
    // When the boot is tucked close to the hip the hinge is prone
    // to reversing. Bound the travel around that wide circle, then
    // release it as the leg opens so it can keep up with the trunk.
    const double reach = V::Dist(leg.ankle, hip) / FMath::Max(.001, V::Dist(hip, leg.knee));
    const double step = dt * FMath::Lerp(FMath::Min(60., 8.2 / radius), 60., smooth(.96, 1.125, reach));
    if (fabs(arc) <= step)
        return;
    const double limit = copysign(step, arc);
    // A compressed ankle can carry the bend circle past the ribs.
    // Intersect it with the plane at the end of hip flexion. Slide to
    // the nearer edge of that opening without pulling on the sole.
    const V along = upChest - (upChest | axis) * axis;
    const double length = along.Size();
    const V above = along.GetSafeNormal();
    const V across = axis ^ above;
    const double height = .562 * (leg.knee - hip).Size() - ((middle - hip) | upChest);
    const double cap = FMath::Clamp(height / FMath::Max(.0001, radius * length), -1., 1.);
    // Prefer the shortest turn. A ridge can cut that arc while the
    // ankle moves clear of it. Search towards the supported solution
    // and accept a faster turn only to keep the kneecap out of rock.
    for (int j = 0; j < 10; ++j)
    {
        const double angle = FMath::Lerp(limit, arc, .1 * j);
        V direction = cos(angle) * from + sin(angle) * tangent;
        if (length > .001 && (direction | above) > cap)
            direction = above * cap + across * copysign(sqrt(1. - cap * cap), direction | across);
        const V knee = middle + radius * direction;
        const V at = frame.TransformPosition(knee * 100.) * .01;
        const double gap = at.Z - v.door.footHeight(v, at);
        if (gap < .089 || (gap < .27 && gap * v.door.footNormal(v, at.X, at.Y, .096).Z < .089))
            continue;
        leg.knee = knee;
        break;
    }
}

// Folding the knee around a rock can put the side of the boot
// back into it. Resolve along the shin's arc, preserving its length
// and the planted knee. Include the rounded sides of the heel which
// only bear weight when the rider has fallen sideways.
void freeHeel(const FValley &v, Posture::Side &leg, const FTransform &frame, double load)
{
    if (load <= .0 || !v.door.collision.hit)
        return;
    const V knee = frame.TransformPosition(100. * leg.knee) * .01;
    V ankle = frame.TransformPosition(100. * leg.ankle) * .01;
    const FQuat shoe = frame.GetRotation() * leg.shoe;
    const double shin = V::Dist(ankle, knee);
    if (shin < .03)
        return;
    for (int it = 0; it < 3; ++it)
    {
        double press = .0;
        V low = ankle;
        for (double side : {-1., 1.})
            for (V point : {V(-.046, .039 * side, -.125), V(-.029, .045 * side, -.125)})
            {
                const V at = ankle + shoe.RotateVector(point);
                const double depth = v.door.footHeight(v, at) + .007 - at.Z;
                if (depth > press)
                {
                    low = at;
                    press = depth;
                }
            }
        if (press < .0003)
            break;
        const V grade = v.door.footNormal(v, low.X, low.Y, .075);
        const V axis = (ankle - knee) / shin;
        const V tangent = grade - (grade | axis) * axis;
        const double push = FMath::Min(.027, (grade.Z * press) / FMath::Max(.19, tangent.SizeSquared()));
        ankle = knee + (ankle + tangent * (load * push) - knee).GetSafeNormal() * shin;
        leg.ankle = frame.InverseTransformPosition(100. * ankle) * .01;
    }
}

// The first sole solve protects a moving kneecap. Once the knee has
// found its own place on the slope the heel may be able to swing a
// few centimetres lower without disturbing the upper leg. Keep the
// shin on its sphere and check the upper and welt against the hill.
void lowerHeel(const FValley &v, Posture::Side &leg, const FTransform &frame, double load)
{
    const auto &door = v.door;
    if (load <= .0 || door.deck)
        return;
    const V centre = frame.TransformPosition(100. * leg.knee) * .01;
    const V original = frame.TransformPosition(100. * leg.ankle) * .01;
    const FQuat shoe = frame.GetRotation() * leg.shoe;
    const double radius = V::Dist(centre, original);
    if (radius < .03)
        return;
    V goal = original;
    for (int pass = 0; pass < 4; ++pass)
    {
        const V normal = door.footNormal(v, goal.X, goal.Y, .092);
        double gap = goal.Z - door.footHeight(v, goal) - .066 / FMath::Max(normal.Z, .61);
        for (V corner : Sole)
        {
            const V point = goal + shoe.RotateVector(corner);
            gap = FMath::Min(gap, point.Z - door.footHeight(v, point) - .005);
        }
        if (!pass)
        {
            // The calf can already be resting on a lip with the sole
            // still hanging above its reverse slope. Let the heel drop
            // gently around that support before the full shin swing.
            const double lifted = smooth(.23, .61, ((original - centre) | normal) / radius);
            load *= smooth(.061 - .049 * lifted, .127 - .073 * lifted, gap);
        }
        if (load <= .0 || gap < .002)
            break;
        const V ray = (goal - centre) / radius;
        const double y = ray | normal;
        const double target = FMath::Max(-.992, y - FMath::Min(.131, gap * normal.Z / radius));
        if (target >= y)
            break;
        const V tangent = (ray - y * normal).GetSafeNormal();
        const V next = centre + radius * (target * normal + tangent * sqrt(1. - target * target));
        // Contact half way along the calf limits the swing. Find
        // the supported arc instead of rejecting the whole step.
        double travel = 1.;
        for (const double part : {.25, .51, .731})
        {
            const V end = FMath::Lerp(centre, next, part);
            const double after = end.Z - door.footHeight(v, end);
            if (after < .073)
            {
                const V start = FMath::Lerp(centre, goal, part);
                const double before = start.Z - door.footHeight(v, start);
                travel = FMath::Min(travel, sat((before - .073) / FMath::Max(.0001, before - after)));
            }
        }
        goal = centre + (FMath::Lerp(goal, next, travel) - centre).GetSafeNormal() * radius;
        if (travel < 1.)
            break;
    }
    if (V::DistSquared(goal, original) <= 1.e-8)
        return;
    const V shift = (goal - original).GetClampedToMaxSize(.129) * load;
    V next = centre + (original + shift - centre).GetSafeNormal() * radius;
    for (V corner : Sole)
    {
        const V q = next + shoe.RotateVector(corner);
        if (q.Z < door.footHeight(v, q) + .001)
            return;
    }
    leg.ankle = frame.InverseTransformPosition(100. * next) * .01;
}

// Ordinary first impacts still need a catch, even at speed. Loosen
// that catch only on a long slide or a renewed bounce over a ledge.
double reboundFreedom(const Doorstep &door)
{
    return smooth(.546, .797, door.age) * smooth(3.63, 5.91, door.rag.movement);
}

// Limit the sweep of a free ankle or palm before the final contact
// solve. As the shoulder passes over its support the tangent to the
// hillside can change far faster than a real arm can extend. Express
// the last target in world space, independent of the recovery camera.
V sweepEnd(const Doorstep &door, const FTransform &frame, V point, V &last, double dt, double speed)
{
    const bool falling = door.mode == Travel::Tumble;
    // A rebound or cliff edge can accelerate the whole body again.
    // Retain the inertia of the particles during the fast part. Limiting
    // the world speed of a free ankle or wrist below the speed of the
    // pelvis leaves it behind on the opposite side of the body.
    const double weight = falling ? smooth(.369, .892, door.age) * (1. - reboundFreedom(door))
                                  : smooth(.933, .758, door.age / door.rag.rise.duration);
    V next = frame.TransformPosition(point * 100.) * .01;
    if (weight > .0 && dt > .0)
    {
        const double rate = falling ? FMath::Lerp(11., speed, smooth(.64, 1.08, door.age)) : speed;
        const V delta = next - last;
        const double length = delta.Size();
        const double threshold = dt * rate;
        const double soft = .746 * threshold;
        if (length > soft)
        {
            const double margin = threshold - soft;
            const double limit = soft + margin * (1. - exp(-(length - soft) / margin));
            next = last + FMath::Lerp(1., limit / length, weight) * delta;
        }
    }
    last = next;
    return frame.InverseTransformPosition(next * 100.) * .01;
}

// Carry the bend plane through a change of support. On a deep fold
// many legal knee positions share the same ankle. A nearest-pole
// solution alone can choose the opposite half of the circle in the
// next frame. Sweep the reachable arc without moving either end.
V bendArc(const FValley &v, const FTransform &frame, V centre, V axis, V pole, double radius, double padding,
          V &previous, double weight, double dt)
{
    const auto &door = v.door;
    V from = frame.InverseTransformPosition(previous * 100.) * .01 - centre;
    from -= axis * (from | axis);
    if (radius > .001 && weight > .0 && dt > .0 && from.Normalize())
    {
        // Zero is the highest point on the arc. If the hillside
        // cuts the arc below, travel along the remaining open span.
        V pivot = frame.TransformPosition(centre * 100.) * .01;
        V normal = door.deck ? Z : v.door.footNormal(v, pivot.X, pivot.Y, .126);
        V up = frame.InverseTransformVectorNoScale(normal);
        V peak = up - axis * (axis | up);
        double lift = radius * peak.Size();
        if (!peak.Normalize())
            peak = from;
        V across = axis ^ peak;
        auto angle = [&](V p) { return atan2(p | across, p | peak); };
        double a = angle(from), b = angle(pole);
        const double level = (pivot.Z - door.footHeight(v, pivot)) * normal.Z;
        double span = b - a;
        if (level - lift > padding + .008)
            span = atan2(sin(span), cos(span));
        else
        {
            const double bound = acos(FMath::Clamp((padding - level) / FMath::Max(lift, .0001), -1., 1.));
            // If the old joint left this plane as its endpoints moved,
            // begin on the closest reachable edge of the new arc.
            a = FMath::Clamp(a, -bound, bound);
            span = FMath::Clamp(b, -bound, bound) - a;
        }
        const bool impact = door.mode == Travel::Tumble;
        const double maxStep = FMath::Min(62., (impact ? 8.2 : 3.47) / radius) * dt;
        const double lag = 1. - exp(-(impact ? 53. : 31.) * dt);
        // Angles on opposite sides of the branch cut can be nearly a
        // turn apart. Interpolating the raw span would swing halfway
        // across the body in one step during a partial hand-off.
        const double travel = maxStep / FMath::Max(.01, weight);
        const double next = a + FMath::Clamp(span * FMath::Lerp(1., lag, weight), -travel, travel);
        pole = peak * cos(next) + across * sin(next);
    }
    previous = frame.TransformPosition((centre + pole * radius) * 100.) * .01;
    return pole;
}

// When the ankle isn't planted yet, the knee can be the first support.
// Solve that contact first. Fixing the ankle while the body rolls can
// otherwise leave only an inward or backwards fold clear of the slope.
void foldOnBank(const FValley &v, const FTransform &frame, Posture &p, int index, V guide, double weight,
                double dt)
{
    if (weight <= .0)
        return;
    const auto &door = v.door;
    const auto &bones = v.rider.limb[index];
    auto &leg = p.side[index];
    const V hip = p.seat + p.pelvis.RotateVector(v.rider.rest(bones.hip) - v.rider.saddle);
    const double thigh = V::Dist(v.rider.rest(bones.hip), v.rider.rest(bones.knee));
    const double shin = V::Dist(v.rider.rest(bones.knee), v.rider.rest(bones.ankle));
    const V forward = p.pelvis.RotateVector(X);
    const V out = p.pelvis.RotateVector(index ? Y : -Y);
    auto fit = [&](V a, V b, double length, double room, bool boot = false) {
        V line = (b - a).GetSafeNormal(1.e-9, forward);
        for (int j = 0; j < 5; ++j)
        {
            V point = frame.TransformPosition(100. * (a + line * length)) * .01;
            V slope = door.deck ? Z : v.door.footNormal(v, point.X, point.Y, .104);
            double need = room - (point.Z - door.footHeight(v, point)) * slope.Z;
            if (boot)
            {
                for (V corner : Sole)
                {
                    V toe = point + frame.TransformVectorNoScale(leg.shoe.RotateVector(corner));
                    need = FMath::Max(need, (.0037 + door.footHeight(v, toe) - toe.Z) * slope.Z);
                }
            }
            if (need <= .00015)
                break;
            V normal = frame.InverseTransformVectorNoScale(slope);
            const double r = line | normal;
            const V flat = (line - normal * r).GetSafeNormal(1.e-8, out);
            const double level = FMath::Min(1., r + need / length);
            line = normal * level + flat * sqrt(FMath::Max(.0, 1. - level * level));
        }
        return a + line * length;
    };
    V aim = guide - hip;
    // Carry the bend around the outside of the raised hip. During
    // the transition from lying face down to a crouch, a direct
    // projection of the guide can point through the slope. Feed the
    // side of the thigh across it first so the knee can slide under.
    const V vertical = p.pelvis.RotateVector(Z);
    const V worldHip = frame.TransformPosition(100. * hip) * .01;
    const V slope = door.deck ? Z : v.door.footNormal(v, worldHip.X, worldHip.Y, .132);
    const V normal = frame.InverseTransformVectorNoScale(slope);
    const double level = (worldHip.Z - door.footHeight(v, worldHip)) * slope.Z;
    const double turning = smooth(-.22, -.79, forward | normal);
    const double reach = smooth(.14, .345, aim | forward);
    const double side = FMath::Lerp(.034, .24, turning * reach * smooth(.406, .247, level));
    aim += out * FMath::Max(.0, side - (aim | out));
    aim -= vertical * FMath::Max(.0, (aim | vertical) - .132);
    // Once neither foot nor knee is loaded, the shin can move around
    // freely. Never steer the raised leg through the other thigh.
    const double release = smooth(.08, .62, door.age / door.rag.rise.match);
    const V around = out - normal * (out | normal);
    const V axis = around.GetSafeNormal(1.e-8, forward);
    const double room = (.0 + .064 * release) * weight;
    auto guideKnee = [&](V desired) {
        V at = fit(hip, desired, thigh, .102);
        const double across = (at - hip) | out;
        if (across < room)
        {
            // Do not feed a knee into the hill to make room for its
            // partner. Pick up the hip-side seam in the free tangent.
            const double need = room - across;
            const double load = smooth(-.965, -.185, out | normal);
            const V steer = FMath::Lerp(out, axis, smooth(.0, -.657, out | normal));
            at = fit(hip, at + steer * FMath::Min(.263, 1.49 * need * load), thigh, .107);
        }
        return at;
    };
    const V previous = frame.InverseTransformPosition(door.rag.kneeContact[index] * 100.) * .01;
    const V target = guideKnee(hip + aim);
    V wish = FMath::Lerp(leg.knee, target, weight);
    if (dt > .0)
        wish = FMath::Lerp(wish, previous + (wish - previous).GetClampedToMaxSize(3.84 * dt), weight);
    V knee = fit(hip, wish, thigh, .098);
    // On a sharp ridge, projecting the shortened chord back to the
    // closest point of the hill can jump straight across the crest.
    // Intersect the thigh sphere with this tick's travel sphere. Test
    // both ways round that circle, starting on the predicted trajectory.
    const double stride = 4.53 * dt;
    const V carried = previous - hip;
    const double span = carried.Size();
    if (dt > .0 && weight > .0 && span > .001 && fabs(span - thigh) < stride &&
        V::DistSquared(knee, previous) > stride * stride)
    {
        const V along = carried / span;
        const double centre = (thigh * thigh + span * span - stride * stride) / (2. * span);
        const double radius = sqrt(FMath::Max(.0, thigh * thigh - centre * centre));
        const V mid = hip + along * centre;
        const V tangent = (knee - hip) - along * ((knee - hip) | along);
        const V radial = tangent.GetSafeNormal(1.e-9, (along ^ normal).GetSafeNormal());
        const V arc = along ^ radial;
        double best = -1.;
        // At a brief speed peak the knee can take up some of the
        // 98 mm clearance in the padded trouser leg. Prefer a full
        // cushion, and keep looking either way if the first fit is tight.
        for (int n = 0; n <= 26; ++n)
        {
            const double angle = (n % 2 ? -1. : 1.) * ((n + 1) / 2) * .123;
            V candidate = mid + radius * (cos(angle) * radial + sin(angle) * arc);
            V point = frame.TransformPosition(100. * candidate) * .01;
            const double cosine = door.deck ? 1. : v.door.footNormal(v, point.X, point.Y, .104).Z;
            const double clear = (point.Z - door.footHeight(v, point)) * cosine;
            const double merit = FMath::Min(.098, clear) - .008 * fabs(angle);
            if (clear < .069 || merit <= best)
                continue;
            best = merit;
            knee = weight > .999 ? candidate : fit(hip, FMath::Lerp(wish, candidate, weight), thigh, .089);
            if (clear >= .098)
                break;
        }
    }
    if (V::DistSquared(knee, leg.knee) < 1.e-9)
        return;
    // Preserve dorsiflexion, and let the ankle follow the new shin
    // along the ground. Use the whole sole to find its lowest point.
    const V foot = frame.TransformPosition(leg.ankle * 100.) * .01;
    const V grade = door.deck ? Z : v.door.footNormal(v, foot.X, foot.Y, .149);
    V up = frame.InverseTransformVectorNoScale(grade);
    double height = .084;
    for (V point : Sole)
        height = FMath::Max(height, .004 - (leg.shoe.RotateVector(point) | up));
    V end = leg.ankle - knee;
    const V down = p.pelvis.RotateVector(-Z);
    const double cross = (.017 - ((leg.ankle - hip) | out)) * weight;
    end += FMath::Max(.0, cross) * out;
    const double fold = (end | down);
    const double low = FMath::Max(.0, .126 - fold);
    end += low * down * weight;
    V toe = fit(knee, knee + end, shin, height, true);
    // The uphill knee can carry the hip right over the heel. A
    // second projection onto the shin sphere can undo the opening
    // at the hip. Roll the ankle beneath the calf before limiting
    // its speed. The turned boot and the thigh need room to pass.
    const double tuck = V::Dist(hip, toe);
    const double tight = smooth(.187, .139, tuck) * weight;
    if (tight > .0)
    {
        const V axisUp = (hip - knee) / thigh;
        const double space = FMath::Lerp(tuck, .193, tight);
        const double length = (shin * shin + thigh * thigh - space * space) / (2. * thigh);
        const V steer = (toe - knee) + tight * (.079 * down - .044 * forward);
        const V across = (steer - (steer | axisUp) * axisUp).GetSafeNormal(1.e-10, down);
        const V goal = knee + axisUp * length + across * sqrt(FMath::Max(.0, shin * shin - length * length));
        toe = fit(knee, goal, shin, height, true);
    }
    // Sliding a heel around a raised knee is still limited by the
    // shin. When the desired position passes almost through that
    // knee, normalizing a short vector can fling the boot across the
    // entire arc. Limit motion tangent to the shin and refit the sole.
    if (dt > .0)
    {
        const V last = frame.InverseTransformPosition(door.rag.bootContact[index] * 100.) * .01;
        const double distance = V::Dist(toe, last);
        const double speed = 4.16 * dt;
        if (distance > speed)
        {
            const V next = last + (toe - last) * (speed / distance);
            // Carry the velocity limit through the exchange of
            // support. Lowering the guide weight does not unpin the
            // ankle in a single tick on the far side of the ridge.
            const double carry = FMath::Max(weight, smooth(.152, .216, distance * (.033333 / dt)));
            toe = fit(knee, FMath::Lerp(toe, next, carry), shin, height, true);
        }
    }
    leg.ankle = toe;
    leg.knee = knee;
}

// Keep a supporting arm clear of the satchel tabs. Rotate the elbow
// around the shoulder-to-hand line, so the contact point on the bank
// does not move as a sleeve brushes the buckle.
void sleeve(const PlayerRig &actor, Posture &p, int i)
{
    const auto &arm = actor.limb[i];
    auto &s = p.side[i];
    const double sign = i ? 1. : -1.;
    const V outside = p.trunk.RotateVector(Y * sign);
    const V chest = actor.chest(p, actor.centre) - p.trunk.RotateVector(actor.rest(actor.centre) - actor.saddle);
    // Give a compressed sleeve somewhere to go. The shoulder blade
    // slides forward on the ribs as an arm reaches across the chest.
    // First move the socket clear of the harness, then turn the elbow
    // about the reach line. A planted wrist remains on its mark.
    const V socket = actor.chest(p, arm.arm) + s.collar;
    const V high = p.trunk.UnrotateVector(socket - chest);
    const V toward = p.trunk.UnrotateVector(s.wrist - socket);
    double inside = smooth(.15, .032, sign * toward.Y);
    double reachAcross = inside * smooth(.076, .287, toward.X);
    double tucked = smooth(.01, -.124, toward.Z) * inside;
    const double gathered = FMath::Clamp(.152 - sign * high.Y, .0, .039);
    // The lifted arm carries the collarbone outward along the jacket.
    const double raised = smooth(.009, .11, toward.Z) * smooth(.191, .136, sign * high.Y);
    s.collar += outside * (gathered * (.393 + .607 * FMath::Max(tucked, reachAcross)) + raised * .017);
    s.collar += p.trunk.RotateVector(X) * (.018 * reachAcross);
    // When the near arm straightens across the buckle, let the
    // shoulder blade glide around the ribs before the elbow locks.
    const double crossing = smooth(.205, .352, toward.X) * smooth(.062, .13, -sign * toward.Y) *
                            smooth(.184, .097, fabs(toward.Z));
    s.collar += p.trunk.RotateVector({.025, .021 * sign, .009}) * crossing;
    // An outstretched arm can sweep across the opposite shoulder in
    // the last turn of a tumble. Carry the shoulder blade forward
    // around the ribs so the sleeve stays in front of the strap.
    const double across = smooth(-.212, -.383, sign * toward.Y) * smooth(.271, .114, fabs(toward.Z)) *
                          smooth(.026, .149, toward.X);
    s.collar += p.trunk.RotateVector({.056, .026 * sign, .026}) * across;
    s.pole += p.trunk.RotateVector({.385, .088 * sign, .0}) * across;
    const V shoulder = actor.chest(p, arm.arm) + s.collar;
    const V delta = s.wrist - shoulder;
    const V axis = delta.GetSafeNormal(1.e-10, -Z);
    const double length =
        FMath::Clamp(delta.Size(), fabs(arm.upper - arm.lower) + .008, arm.upper + arm.lower - .001);
    const V joint = shoulder + axis * FMath::Clamp(delta.Size() - length, -.032, .075);
    const double along = (arm.upper * arm.upper - arm.lower * arm.lower + length * length) / (2. * length);
    const double radius = sqrt(FMath::Max(.0, arm.upper * arm.upper - along * along));
    const V pivot = joint + along * axis;
    const V original = (s.pole - axis * (axis | s.pole)).GetSafeNormal(1.e-12, outside);
    V direction = original;
    // Follow the line from the side of the bag to the front of the
    // jacket. A broad patch is stable as the elbow turns the corner.
    const V tab = chest + p.trunk.RotateVector(V(-.022, .127 * sign, .181));
    const V strap = chest + p.trunk.RotateVector(V(.078, .081 * sign, .322));
    for (int pass = 0; pass < 4; ++pass)
    {
        const V elbow = pivot + radius * direction;
        V push = V::ZeroVector;
        auto pushSleeve = [&](V end, V buckle, double size) {
            const V line = end - elbow;
            const double t =
                FMath::Min(.71, sat(((buckle - elbow) | line) / FMath::Max(.0001, line.SizeSquared())));
            const V radial = elbow + line * t - buckle;
            const double lack = size - radial.Size();
            if (lack > .0)
            {
                const V escape = (radial + .053 * outside).GetSafeNormal(1.e-12, outside);
                push += escape * FMath::Min(.131, lack / FMath::Max(.31, 1. - t));
            }
        };
        pushSleeve(joint, tab, .141);
        pushSleeve(joint + length * axis, tab, .138);
        pushSleeve(joint, strap, .096);
        pushSleeve(joint + length * axis, strap, .087);
        if (push.SizeSquared() < 1.e-10)
            break;
        direction = (direction * radius + push - axis * (push | axis)).GetSafeNormal(1.e-10, direction);
    }
    s.pole += (direction - original) * (s.pole - axis * (axis | s.pole)).Size();
}

// When the bank pushes straight against the direction of escape,
// stepping along its tangent can stall. On the shoulder sphere the
// outside of the bag cuts a circle. Choose the nearest point on
// that circle that still clears the bank, then let the palm follow.
static V clearSatchel(const V &chest, FQuat trunk, double sign, const V &socket, double upper, V joint,
                      TFunctionRef<double(V, V &)> support)
{
    const V outward = trunk.RotateVector(sign * Y);
    const V localElbow = trunk.UnrotateVector(joint - chest);
    const double tabHeight = smooth(.322, .239, localElbow.Z);
    const double low = tabHeight * smooth(.121, .043, localElbow.X);
    const double high = smooth(.494, .582, localElbow.Z) * smooth(.163, .089, fabs(localElbow.X));
    const double keepOut = FMath::Lerp(.245 * low, .207, high);
    if (keepOut > sign * localElbow.Y && keepOut > .013)
    {
        const double side = FMath::Clamp(keepOut - ((socket - chest) | outward), -.192, .192);
        const V centre = socket + side * outward;
        const double radius = sqrt(FMath::Max(.00001, upper * upper - side * side));
        V tangent = joint - centre;
        tangent = (tangent - outward * (outward | tangent)).GetSafeNormal(1.e-10, trunk.RotateVector(X));
        for (int attempt = 0; attempt < 3; ++attempt)
        {
            V grade;
            const double lack = .097 - support(centre + radius * tangent, grade);
            if (lack <= .0001)
                break;
            const V ascent = grade - outward * (outward | grade);
            const double scale = ascent.Size();
            if (scale < .001)
                break;
            const V hill = ascent / scale;
            const double tilt = FMath::Min(1., (hill | tangent) + lack / (radius * scale));
            const V above = (tangent - hill * (tangent | hill)).GetSafeNormal(1.e-10, hill ^ outward);
            tangent = hill * tilt + above * sqrt(FMath::Max(.0, 1. - tilt * tilt));
        }
        V grade;
        const V open = centre + radius * tangent;
        if (support(open, grade) > .094)
            joint = open;
    }
    return joint;
}

// A downhill arm can be squeezed between the ground and the lower
// buckle. If there is no room to swing out, slide the sleeve around
// the end of the tab. Both segment lengths stay fixed.
static bool unpinCuff(const V &chest, FQuat trunk, double sign, const V &socket, double upper, double lower,
                      V &elbow, V &palm, TFunctionRef<double(V, V &)> support)
{
    const V side = trunk.RotateVector(sign * Y);
    const V along = trunk.RotateVector(X);
    const V upright = trunk.RotateVector(Z);
    const double height = (palm - chest) | upright;
    const double folded = smooth(.041, .128, height);
    const V corner = chest + side * .138 + upright * .198;
    bool changed = false;
    for (int pass = 0; pass < 6; ++pass)
    {
        V away = V::ZeroVector;
        double deepest = 0.;
        for (double x : {-.111, -.081, -.032, .013})
        {
            // The punched end flexes away from a trailing cuff. A
            // bent wrist can catch on its edge as the arm folds up.
            const double contact = x < -.10 ? smooth(.09, .154, height) : 1.;
            const V tab = corner + along * x - upright * (.025 * smooth(-.078, -.111, x));
            const V point = FMath::ClosestPointOnSegment(tab, elbow, palm);
            const V delta = point - tab;
            const double press = .091 * contact - delta.Size();
            if (press > deepest)
            {
                deepest = press;
                away = delta;
            }
        }
        if (deepest < .0002)
            break;
        // Pass a bent sleeve over the top. A trailing hand on the
        // turf instead follows the back edge as the bag rolls past.
        V escape = away + upright * (.073 * folded) - along * (.082 - .062 * folded);
        V normal;
        const double room = support(elbow, normal);
        escape -= normal * FMath::Min(.0, (escape | normal) + FMath::Max(.0, room - .105));
        const V push = FMath::Min(.042, deepest * 1.61) * escape.GetSafeNormal(1.e-10, -along);
        const V goal = palm + push;
        elbow = socket + upper * (elbow + push - socket).GetSafeNormal(1.e-10, -along);
        palm = elbow + lower * (goal - elbow).GetSafeNormal(1.e-10, side);
        // Let the contact migrate on the shoulder sphere, including
        // when a crease in the bank changes its normal along the way.
        auto freeEnd = [&](V a, V &b, double r, double margin) {
            const double need = margin - support(b, normal);
            if (need <= .0)
                return;
            const V line = b - a;
            const double z = FMath::Min(r, (line | normal) + need);
            const V tangent = (line - (line | normal) * normal)
                                  .GetSafeNormal(1.e-10, (normal ^ side).GetSafeNormal(1.e-10, along));
            b = a + z * normal + sqrt(FMath::Max(.0, r * r - z * z)) * tangent;
        };
        freeEnd(socket, elbow, upper, .095);
        palm = elbow + lower * (palm - elbow).GetSafeNormal(1.e-10, side);
        freeEnd(elbow, palm, lower, .08);
        changed = true;
    }
    return changed;
}

// Support the inside of each hand as the courier catches herself.
// A wrist alone can be on the ground with the fingers well below it.
// Roll the fingers tangent to the grade. Move the elbow along its
// natural arc without dislodging the palm or stretching either bone.
void bracePalm(FValley &v, Posture &body, int i, const FTransform &frame, double continuity, double dt)
{
    auto &hand = body.side[i];
    const Doorstep &door = v.door;
    auto support = [&](V q, V &normal) {
        V world = frame.TransformPosition(q * 100.) * .01;
        V n = door.deck ? Z : v.door.footNormal(v, world.X, world.Y, .119);
        normal = frame.InverseTransformVectorNoScale(n);
        return (world.Z - door.footHeight(v, world)) * n.Z;
    };
    V up;
    double gap = support(hand.wrist, up);
    const double fall =
        door.mode == Travel::Tumble
            ? FMath::Clamp(-(door.rag.ball[Spill::HandL + i].v | frame.TransformVectorNoScale(up)), .0, 6.1)
            : .0;
    const double ahead = fall * .084;
    double bankSupport = .0;
    if (door.collision.hit && door.rag.contact > .09)
    {
        // When a bank takes all the weight on one shoulder, the
        // downhill forearm can get trapped between belt and hillside.
        // Offer the palm a support point in front, on the hillside,
        // before the speed and elbow limits. Keep the bend plane on
        // this side of the hip throughout the transfer of weight.
        const V shoulder = Acting::shoulder(v.rider, body, i);
        V normal;
        const double height = support(shoulder, normal);
        const V grade = frame.InverseTransformVectorNoScale(door.footNormal(v, v.pos.X, v.pos.Y, .414));
        const double low = -(body.pelvis.RotateVector(i ? Y : -Y) | grade);
        const double held = smooth(.68, .92, low) * smooth(.331, .216, height) *
                            smooth(.09, .211, door.rag.contact);
        bankSupport = held;
        if (held > .0)
        {
            const V front = body.pelvis.RotateVector(X);
            const V across = front - grade * (front | grade);
            const V down = body.pelvis.RotateVector(-Z);
            const V target = shoulder + across.GetSafeNormal() * .383 +
                             (down - grade * (down | grade)) * .123;
            const double room = support(target, normal);
            hand.wrist = FMath::Lerp(hand.wrist, target + normal * (.068 - room), held);
            hand.fingers = FMath::Lerp(hand.fingers, across, held);
            hand.pole = FMath::Lerp(hand.pole, across * .36 + down * .334, held);
            gap = support(hand.wrist, up);
        }
    }
    if (gap < .578 + ahead)
    {
        // Don't drive the heel of the hand through a fold that has
        // fallen on the ground first. The previous free sheet tells us
        // where it will be pinched, before the next contact projection.
        const double rest = restingWeight(door) * smooth(.434, .164, gap);
        double fold = 0.;
        if (v.scarf.panel && gap < .245)
        {
            V axis = hand.fingers.GetSafeNormal(1.e-10, -Z);
            V palm = hand.wrist + .103 * axis;
            const double press = rest * smooth(.49, .19, door.rag.movement);
            for (int sheet = 0; sheet < 2; ++sheet)
                for (int k = 2; k <= 20; ++k)
                {
                    V d = v.scarf.at(sheet, .05 * k, .0) - palm;
                    double height = d | up;
                    double distance = (d - up * height).Size();
                    double contact =
                        smooth(.243, .16, distance) * smooth(.158, .056, height) * smooth(-.42, -.241, height);
                    // During the roll the sleeve and silk can cross most of
                    // a hand span in a tick. Once her weight settles, only
                    // keep space for silk actually underneath the glove.
                    const double overlap = smooth(.176, .092, distance);
                    const double depth = FMath::Lerp(.052, .004 + .019 * overlap, press);
                    fold = FMath::Max(fold, depth * contact);
                }
            fold *= smooth(.245, .145, gap);
        }
        // On a steep bank the far edge of the palm can meet the slope
        // before the knuckles do. Keep space under the thumb when the
        // terrain rises across the hand, especially on a convex lip.
        const V acrossHand = (up ^ hand.fingers.GetSafeNormal(1.e-10, -Z)).GetSafeNormal();
        const double edge = smooth(.234, .664, fabs(frame.TransformVectorNoScale(acrossHand).Z));
        const double wristHeight = .075 - rest * (.024 - .014 * edge);
        hand.wrist += up * FMath::Max(.0, .073 + fold - gap);
        // On the downhill shoulder the ground blocks the normal
        // outward swing. Slide the planted hand towards the ribs
        // before its little finger can catch the edge of the skirt.
        const V relative = body.pelvis.UnrotateVector(hand.wrist - body.seat);
        const double side = i ? 1. : -1.;
        const double held = smooth(.54, .89, -side * body.pelvis.UnrotateVector(up).Y) *
                            smooth(.38, .242, side * relative.Y) * smooth(.297, .113, relative.Z) *
                            smooth(.326, .103, fabs(relative.X)) * smooth(.215, .084, gap);
        if (held > 0.)
        {
            V pull = body.pelvis.RotateVector(V(.21, 0., 1.));
            hand.wrist += (pull - up * (up | pull)) * (.104 * held);
            gap = support(hand.wrist, up);
            hand.wrist += up * FMath::Max(.0, .073 + fold - gap);
        }
        // On her side the downhill glove can become pinned under the
        // spreading skirt. Bend that arm up towards her ribs along the
        // tangent plane, allowing the hand to keep carrying her weight.
        const V upperBody = body.pelvis.RotateVector(Z);
        const V crossSlope = body.pelvis.UnrotateVector(up);
        const V where = body.pelvis.UnrotateVector(hand.wrist - body.seat);
        const double trapped = smooth(.357, .594, -side * crossSlope.Y) *
                               smooth(.475, .354, fabs(where.Y)) * smooth(.239, .137, fabs(where.X)) *
                               smooth(.276, .153, gap) * smooth(.027, .119, door.rag.contact) *
                               (door.mode == Travel::Rise ? smooth(.383, .126, door.age / door.rag.rise.duration) : 1.);
        if (trapped > .0)
        {
            const V pull = upperBody - up * (upperBody | up);
            const double length = FMath::Clamp((.267 - where.Z) / FMath::Max(.61, pull.SizeSquared()), .0, .276);
            hand.wrist += pull * (length * trapped);
            gap = support(hand.wrist, up);
            hand.wrist += up * FMath::Max(.0, .073 + fold - gap);
        }
        // The sloping bank can take away the entire outside half of
        // the elbow arc. Open the arm along the ground first, before
        // the palm takes her weight. This also leaves room for a cuff
        // as the shoulder rolls over the hand.
        const V outward = body.trunk.RotateVector(Y * side);
        const V front = body.trunk.RotateVector(X);
        const V startPoint = Acting::shoulder(v.rider, body, i);
        const V spanToHand = hand.wrist - startPoint;
        const double under = smooth(.376, .777, -(up | outward));
        const double face = smooth(-.164, .087, spanToHand | front);
        const double floor = smooth(.342, .145, gap);
        const double carry = smooth(.015, .217, door.rag.contact);
        const double unfold = under * face * floor * carry;
        if (unfold > .0)
        {
            const auto &bones = v.rider.limb[i];
            const double length = bones.lower + bones.upper - .001;
            const double drop = spanToHand | up;
            const double sideReach = sqrt(FMath::Max(.0, length * length - drop * drop));
            V steer = spanToHand + front * .148 + outward * .149;
            V glide = (steer - up * (steer | up)).GetSafeNormal(1.e-9, front);
            const V at = startPoint + up * drop + sideReach * glide;
            hand.wrist = FMath::Lerp(hand.wrist, at, unfold);
            gap = support(hand.wrist, up);
            hand.wrist += up * FMath::Max(.0, .075 + fold - gap);
        }
        // On a prone landing, the palm skims outwards along the
        // slope. A tucked hand would pin the elbow below her ribs.
        const V alongBody = body.trunk.RotateVector(Z);
        const double lowElbow =
            smooth(.168, .027, spanToHand | front) * smooth(.219, .054, spanToHand | alongBody);
        const double prone = smooth(.635, .913, -(up | front)) * carry * floor * lowElbow;
        if (prone > .0)
        {
            const V tangent = outward - up * (outward | up);
            const double current = (hand.wrist - startPoint) | outward;
            const double gain =
                FMath::Clamp((.385 - current) / FMath::Max(.588, tangent.SizeSquared()), .0, .243);
            hand.wrist += tangent * (prone * gain);
            hand.pole += outward * (.348 * prone);
        }
        if (rest > .0)
        {
            // At full extension the palm follows the intersection
            // of the shoulder's reach sphere and the tangent plane.
            gap = support(hand.wrist, up);
            hand.wrist -= up * (rest * FMath::Clamp(gap - wristHeight - fold, .0, .114));
            const auto &chain = v.rider.limb[i];
            const V ray = hand.wrist - startPoint;
            const double offset = ray | up;
            const double maxSide =
                sqrt(FMath::Max(.0004, FMath::Square(chain.upper + chain.lower + .019) - offset * offset));
            const V tangent = ray - up * offset;
            hand.wrist += (tangent.GetClampedToMaxSize(maxSide) - tangent) * rest;
        }
        // As she presses up, let her palm skirt the outside of the
        // pleats. The turn from fingers down to fingers forwards
        // sweeps the whole palm in a wider arc than the wrist.
        if (door.mode == Travel::Rise && door.collision.hit)
        {
            const V hip = body.pelvis.UnrotateVector(hand.wrist - body.seat);
            const double sweep = smooth(.542, .372, side * hip.Y) * smooth(.331, .13, fabs(hip.X)) *
                                 smooth(.265, .135, hip.Z) * smooth(.35, .16, gap) *
                                 smooth(.998, .957, frame.TransformVectorNoScale(up).Z);
            const V sideward = body.pelvis.RotateVector(side * Y);
            const V free = sideward - up * FMath::Min(.0, up | sideward);
            hand.wrist += free * (sweep * FMath::Clamp(.482 - side * hip.Y, .0, .188));
        }
        hand.wrist = sweepEnd(door, frame, hand.wrist, v.door.rag.wristContact[i], dt, 3.09);
        gap = support(hand.wrist, up);
        hand.wrist += up * FMath::Max(.0, wristHeight + fold - gap);
        V fingers = hand.fingers.GetSafeNormal(1.e-10, -Z);
        double along = fingers | up;
        // Let the palm open in anticipation, before the wrist arrives.
        // At a fast impact it can cover 25 cm in a single game tick.
        double bound = FMath::Max((.057 - .018 * rest + fold - FMath::Max(wristHeight + fold, gap)) / .189,
                                  -1. + .913 * smooth(.482, .12, gap));
        if (along < bound)
        {
            V tangent = (fingers - up * along).GetSafeNormal(1.e-9, body.pelvis.RotateVector(X));
            hand.fingers = tangent * sqrt(1. - bound * bound) + up * bound;
        }
        V endNormal;
        V reachTo = hand.fingers.GetSafeNormal(1.e-10, -Z);
        double tipGap = support(hand.wrist + .181 * reachTo, endNormal);
        double raise = FMath::Max(.0, .048 - rest * (.009 - .011 * edge) + fold - tipGap);
        hand.fingers = (reachTo + endNormal * (4.83 * raise)).GetSafeNormal(1.e-10, reachTo);
        hand.wrist += endNormal * (.223 * raise);
        hand.brace = smooth(.391, .123, FMath::Min(gap, tipGap) - fold - ahead);
        hand.curl *= 1. - .935 * hand.brace;
        hand.palmUp = (up + endNormal).GetSafeNormal(1.e-10, up);
    }
    else
        hand.wrist = sweepEnd(door, frame, hand.wrist, v.door.rag.wristContact[i], dt, 3.09);
    // A wrist carried along the bank can get caught inside the
    // turning rib cage. Slide it over the jacket before solving the
    // elbow, keeping any displacement tangent to a supporting slope.
    const V chest = v.rider.chest(body, v.rider.centre) -
                    body.trunk.RotateVector(v.rider.rest(v.rider.centre) - v.rider.saddle);
    const V local = body.trunk.UnrotateVector(hand.wrist - chest);
    const V ribs(-.012, .0, FMath::Clamp(local.Z, .19, .36));
    const V width(.212, .226, .139);
    const V radial = (local - ribs) / width;
    const double wrap = smooth(.043, .103, body.trunk.UnrotateVector(hand.collar).X);
    const double near = smooth(.25, .095, fabs(local.Y)) * smooth(.574, .404, local.Z);
    const double forward = near * wrap * smooth(-.102, .005, local.X);
    if (radial.SizeSquared() < 1. || (forward > .0 && local.X < .228))
    {
        V relief = V::ZeroVector;
        if (radial.SizeSquared() < 1.)
        {
            const double side = i ? 1. : -1.;
            const double toward = smooth(-.093, .071, radial.X);
            const V bias = X * (.43 * toward) + side * Y * .062;
            relief = (radial + bias).GetSafeNormal(1.e-10, X) * (1. - radial.Size());
        }
        V shift = width * relief;
        if (forward > .0 && local.X < .228)
            shift.X = FMath::Max(shift.X, (.228 - local.X) * forward);
        const V slide = body.trunk.RotateVector(shift);
        V normal;
        const double floor = support(hand.wrist, normal);
        const double blocked = FMath::Min(.0, (slide | normal) + FMath::Max(.0, floor - .086));
        hand.wrist += (slide - blocked * normal).GetClampedToMaxSize(.129);
    }
    if (door.collision.hit && door.mode == Travel::Tumble)
    {
        // In freefall the angular momentum of the trunk can sweep
        // the collar across the *previous* wrist before the next
        // sample. Keep the hand clear even after limiting its speed.
        const double sign = i ? 1. : -1.;
        const V q = body.trunk.UnrotateVector(hand.wrist - v.rider.chest(body, v.rider.spine[2]));
        const double folded = smooth(.26, .122, fabs(q.X)) * smooth(.32, .125, q.Z) *
                              smooth(-.117, .046, q.Z) * smooth(.0, .132, door.age);
        if (folded > .0)
        {
            const V out = body.trunk.RotateVector(sign * Y);
            const V away = out - up * FMath::Min(.0, out | up);
            // Once lying on one shoulder, the upper hand can still
            // swing from the pack to the chest. Carry it around the
            // seam on the way past. Dropping straight through the
            // shoulder gives the elbow two opposite bend solutions.
            const double upper = smooth(.51, .88, up | out) *
                                 smooth(.193, .077, q.X) * smooth(-.31, -.166, q.X);
            const double slack = smooth(.214, .162, door.rag.contact);
            const double air = folded * FMath::Clamp(.392 - q.Y * sign, .0, .183) * slack;
            const double swing = upper * folded * smooth(.27, .207, door.rag.contact);
            const double sweep = swing * FMath::Clamp(.325 - q.Y * sign, .0, .145);
            const double travel = FMath::Max(air, sweep);
            hand.wrist += away * travel;
            const double lead = smooth(-.143, .041, q.X);
            hand.wrist += body.trunk.RotateVector(X) * (swing * (.047 + .078 * lead));
            hand.fingers += away * (3.04 * travel);
        }
    }
    if (door.mode == Travel::Tumble)
    {
        // A sliding palm can tuck against the upper buckle before
        // taking weight. Let it follow the front contour of the coat.
        const V origin = v.rider.chest(body, v.rider.spine[2]);
        const V palm = body.trunk.UnrotateVector(hand.wrist - origin);
        const V tip = body.trunk.UnrotateVector(hand.fingers.GetSafeNormal());
        const V across = body.trunk.RotateVector(X);
        const V away = across - up * FMath::Min(.0, across | up);
        const double active = smooth(.0, .21, door.age) * smooth(.313, .195, door.rag.contact);
        double push = .0;
        for (double s : {.0, .067, .124})
        {
            const V point = palm + tip * s;
            const double nearTab = smooth(.234, .146, fabs(point.Y)) * smooth(.153, .049, fabs(point.Z + .034));
            push = FMath::Max(push, FMath::Clamp(.217 - point.X, .0, .085) * nearTab *
                                    smooth(.032, .105, point.X));
        }
        hand.wrist += away * (active * push);
    }
    const auto &arm = v.rider.limb[i];
    const V start = Acting::shoulder(v.rider, body, i);
    const V span = hand.wrist - start;
    const double reach =
        FMath::Clamp(span.Size(), fabs(arm.upper - arm.lower) + .008, arm.upper + arm.lower - .001);
    const V direction = span.GetSafeNormal(1.e-10, -Z);
    v.door.rag.wristContact[i] =
        frame.TransformPosition((start + direction * (reach + FMath::Clamp(span.Size() - reach, -.032, .075))) *
                                100.) *
        .01;
    double offset = (arm.upper * arm.upper - arm.lower * arm.lower + reach * reach) / (2. * reach);
    const double length = sqrt(FMath::Max(.0, arm.upper * arm.upper - offset * offset));
    const V middle = start + direction * (offset + FMath::Clamp(span.Size() - reach, -.032, .075));
    V pole = (hand.pole - direction * (hand.pole | direction)).GetSafeNormal(1.e-10, i ? Y : -Y);
    V &oldElbow = v.door.rag.elbowContact[i];
    hand.pole = pole = bendArc(v, frame, middle, direction, pole, length, .091, oldElbow, continuity, dt);
    gap = support(middle + length * pole, up);
    if (gap < .094)
    {
        const V projected = up - direction * (up | direction);
        const double available = projected.Size() * length;
        if (available >= .002)
        {
            V towards = projected.GetSafeNormal();
            double incl = pole | towards;
            double lift = FMath::Min(1., incl + (.094 - gap) / available);
            V other = (pole - incl * towards).GetSafeNormal(1.e-10, direction ^ towards);
            hand.pole = lift * towards + sqrt(FMath::Max(.0, 1. - lift * lift)) * other;
            oldElbow = frame.TransformPosition((middle + length * hand.pole) * 100.) * .01;
        }
    }
    // When one shoulder is on a bank, the sleeve can be trapped
    // directly between grass and satchel. Open the fold along the
    // surface instead. Let the palm slide a little as the elbow
    // clears the leather. Keep both segment lengths exact.
    const V socket = middle - offset * direction;
    V joint = middle + length * hand.pole;
    const V previous = joint;
    const V oldPalm = socket + reach * direction;
    const double sign = i ? 1. : -1.;
    for (int pass = 0; pass < 8; ++pass)
    {
        const V here = body.trunk.UnrotateVector(joint - chest);
        const double below = smooth(.326, .237, here.Z);
        double depth = (.212 - sign * here.Y - 2.15 * FMath::Square(here.X)) * below;
        V gradient = body.trunk.RotateVector(V(4.3 * here.X, sign, 0.));
        // As the arm passes the corner above the tab, follow the
        // nearest point of the upper sleeve over the brass adjuster.
        auto lapel = [&](V pin, double envelope) {
            const V tab = chest + body.trunk.RotateVector(pin);
            const V line = joint - socket;
            const double u = sat(((tab - socket) | line) / FMath::Max(.001, line.SizeSquared()));
            V ray = socket + line * u - tab;
            const double need = envelope - ray.Size();
            if (u > .239 && need > .0 && need / u > depth)
            {
                // At the front edge the sleeve can ride round the
                // buckle. It must never cross behind it.
                V axis = body.trunk.RotateVector({.027, .091 * sign, .0});
                gradient = (ray + axis).GetSafeNormal(1.e-12, axis.GetSafeNormal());
                depth = need / u;
            }
        };
        // Extend the sleeve solve around the lower tab, where the
        // forearm can be closer to the buckle than the elbow itself.
        const V buckle = chest + body.trunk.RotateVector(V(-.075, .134 * sign, .139));
        const V forearm = oldPalm - joint;
        const double fraction = sat(((buckle - joint) | forearm) / FMath::Max(.001, forearm.SizeSquared()));
        const V sleeveAt = joint + forearm * fraction - buckle;
        const double pressure = (.112 - sleeveAt.Size()) * smooth(.93, .63, fraction);
        if (pressure > depth && pressure > .0)
        {
            depth = pressure;
            gradient = body.trunk.RotateVector(V(-.76, sign, .21));
        }
        lapel(V(.078, .078 * sign, .383), .059);
        // The shoulder strap sits over the jacket at the front of
        // the sleeve. A crossed upper arm has to clear the outside
        // of both, including the piping nearest the neck.
        const V upper = body.trunk.UnrotateVector(joint - socket);
        const double crossing = smooth(.027, -.091, upper.Y * sign) * smooth(.075, .154, upper.X);
        if (crossing > .0)
        {
            const V pin = v.rider.chest(body, v.rider.spine[2]) +
                          body.trunk.RotateVector(V(.125, .054 * sign, -.038));
            lapel(body.trunk.UnrotateVector(pin - chest), .096 * crossing);
        }
        const double chestReach = smooth(.073, .165, here.X) * smooth(.155, .073, sign * here.Y);
        lapel(V(.093, .079 * sign, .351), .067 + .019 * chestReach);
        lapel(V(.089, .079 * sign, .309), .066 + .008 * chestReach);
        if (door.collision.hit)
        {
            const V tab = v.rider.chest(body, v.rider.spine[2]) +
                          body.trunk.RotateVector(V(.118, .061 * sign, -.077));
            const V edge = FMath::ClosestPointOnSegment(tab, joint, oldPalm) - tab;
            const double caught = .086 - edge.Size();
            if (caught > .0 && caught > depth)
            {
                gradient = body.trunk.RotateVector(V(.681, sign, .0));
                depth = caught;
            }
        }
        // Once the arm rises past the shoulder, the sleeve has to go
        // around the yoke of the satchel. Keep the elbow on its side of
        // the neckline. The ordinary palm solve can still find support.
        const V armAt = body.trunk.UnrotateVector(joint - socket);
        // The leading sleeve may cross the top of the shoulder strap
        // during a sideways roll. Route the elbow in front of the tab
        // before it reaches the opposite side of the chest.
        const double acrossChest =
            smooth(-.057, -.17, sign * armAt.Y) * smooth(.167, .082, fabs(armAt.Z)) *
            smooth(-.035, .035, armAt.X);
        const double frontEdge = (.248 - here.X) * acrossChest;
        if (frontEdge > depth)
        {
            depth = frontEdge;
            gradient = body.trunk.RotateVector(X);
        }
        const double over = smooth(.113, .196, armAt.Z) * smooth(.172, .076, fabs(armAt.X));
        // A high elbow can turn the thick back of the sleeve onto
        // the shoulder strap before the forearm crosses the head.
        const double tab = smooth(.164, .068, fabs(armAt.X)) * smooth(.12, .183, armAt.Z);
        // Guide a raised elbow around the back of the collar as
        // well. The tied end of the silk cannot escape on its own.
        const double behind = smooth(-.03, -.105, armAt.X) * smooth(.119, .178, armAt.Z);
        const double yoke = FMath::Max((.056 + .052 * tab - sign * armAt.Y) * over,
                                       (.147 - sign * armAt.Y) * behind);
        const double highReach = smooth(.129, .185, armAt.X) * smooth(.008, .036, armAt.Z);
        // A hand lifted past the crown turns the thicker edge of
        // the cuff toward the yoke. Fade out the extra clearance
        // when she reaches in front to plant her palm.
        const double raised = smooth(.412, .523, (oldPalm - chest) | body.trunk.RotateVector(Z));
        const double catchSeam = (.107 + .015 * raised - sign * here.Y) * highReach;
        if (catchSeam > depth)
        {
            depth = catchSeam;
            gradient = body.trunk.RotateVector(sign * Y);
        }
        // An elbow swept backwards has to pass the side of the
        // leather bag before it can tuck back under the shoulder.
        const double rear = smooth(-.018, -.089, armAt.X) * smooth(.137, .267, here.Z);
        const double bag = (.232 - sign * here.Y) * rear;
        if (FMath::Max(yoke, bag) > depth)
        {
            depth = FMath::Max(yoke, bag);
            gradient = body.trunk.RotateVector(V(.52 * rear, sign, -.29 * over));
        }
        if (depth < .00025)
            break;
        const V along = (joint - socket).GetSafeNormal();
        V escape = gradient - along * (gradient | along);
        V grade;
        const double floor = support(joint, grade);
        const double across = gradient | grade;
        if (across < 0. && floor + depth * across < .099)
        {
            V rail = (grade ^ along).GetSafeNormal();
            V inside = body.trunk.UnrotateVector(rail);
            double turn = rail | gradient;
            // A raised elbow can go around either end of a buckle.
            // Preserve the current side of the sweep if the bank
            // happens to block the radial escape direction.
            if (fabs(turn) < .217)
                turn += .32 * inside.X * FMath::Clamp(here.X / .061, -1., 1.);
            // Keep the portion of the radial release that the
            // surface allows. Project only its blocked remainder.
            const double clear = smooth(.095, .124, floor);
            escape = FMath::Lerp(rail * (turn < .0 ? -1. : 1.), escape, clear);
        }
        double gain = FMath::Max(.302, escape | gradient);
        joint = socket + (joint - socket + escape * FMath::Min(.039, depth / gain)).GetSafeNormal() * arm.upper;
        double liftJoint = FMath::Max(.0, .095 - support(joint, grade));
        if (liftJoint > .0)
        {
            V ray = joint - socket;
            V tangent = (ray - (ray | grade) * grade).GetSafeNormal();
            double height = FMath::Min(arm.upper, (ray | grade) + liftJoint);
            joint =
                socket + height * grade + tangent * sqrt(FMath::Max(.0, arm.upper * arm.upper - height * height));
        }
    }
    joint = clearSatchel(chest, body.trunk, sign, socket, arm.upper, joint, support);
    // A sharp lip can pass through the fabric between a supported elbow
    // and palm. Slide the sleeve around the shoulder on its own radius,
    // preserving both bone lengths and letting the cuff follow below.
    const double contactWeight = restingWeight(door);
    if (contactWeight > .0 && !door.deck)
    {
        for (int pass = 0; pass < 3; ++pass)
        {
            V correction = V::ZeroVector;
            for (double t : {.0, .25, .5, .73})
            {
                V normal;
                const double depth = .078 - .026 * t - support(FMath::Lerp(joint, oldPalm, t), normal);
                if (depth > .0 && depth > correction.Size() * (1. - t))
                    correction = normal * (depth / (1. - t));
            }
            if (correction.SizeSquared() < 1.e-7)
                break;
            const V delta = correction.GetClampedToMaxSize(.064) * contactWeight;
            joint = socket + (joint - socket + delta).GetSafeNormal(1.e-10, direction) * arm.upper;
        }
    }
    V palm = oldPalm;
    const bool moved = V::DistSquared(joint, previous) > 1.e-8;
    if (moved)
    {
        V slide = joint - previous;
        palm += slide * .17;
        V grade;
        for (int pass = 0; pass < 3; ++pass)
        {
            palm = joint + (palm - joint).GetSafeNormal(1.e-10, direction) * arm.lower;
            const double keep = FMath::Min(.096, support(oldPalm, grade));
            double liftHand = FMath::Max(.0, keep - support(palm, grade));
            if (liftHand < .0001)
                break;
            palm += grade * liftHand;
        }
    }
    const bool loose = unpinCuff(chest, body.trunk, sign, socket, arm.upper, arm.lower, joint, palm, support);
    // A hand above the elbow can swing back into a strap after
    // the forearm length projection. Let it roll over the leading
    // edge of the coat before the fingers turn toward the ground.
    const V origin = v.rider.chest(body, v.rider.spine[2]);
    const V wrist = body.trunk.UnrotateVector(palm - origin);
    const V finger = body.trunk.UnrotateVector(hand.fingers.GetSafeNormal());
    const double curled = smooth(.031, .079, wrist.X) * smooth(.258, .187, wrist.X) *
                          smooth(.239, .128, sign * wrist.Y) * smooth(.212, .114, wrist.Z) *
                          smooth(.016, .087, wrist.Z) * smooth(-.317, -.834, finger.Z);
    const double steer = door.mode == Travel::Tumble
                             ? curled * smooth(.31, .184, door.rag.contact) * smooth(.0, .19, door.age)
                             : .0;
    if (steer > .0)
    {
        const V advance = body.trunk.RotateVector(X);
        const V slide = advance - up * FMath::Min(.0, advance | up);
        const V goal = palm + slide * (steer * FMath::Clamp(.236 - wrist.X, .0, .131));
        palm = joint + arm.lower * (goal - joint).GetSafeNormal(1.e-10, direction);
        hand.fingers += advance * (.281 * steer);
    }
    // A hand swinging forwards from behind the hip can sweep into
    // the leather. Turn the palm around the coat and spend only the
    // free part of the motion in the plane of the bank.
    const V upperLocal = body.trunk.UnrotateVector(joint - socket);
    const double brush = smooth(-.061, -.161, upperLocal.X) * smooth(.42, .84, finger.X) *
                         smooth(.211, .13, sign * wrist.Y) * smooth(.07, -.019, wrist.Z) *
                         smooth(-.207, -.117, wrist.Z) * smooth(.109, .041, fabs(wrist.X));
    if (brush > .0)
    {
        const V away = body.trunk.RotateVector(sign * Y);
        const V slide = away - up * FMath::Min(.0, away | up);
        const V goal = palm + slide * (brush * .041);
        palm = joint + arm.lower * (goal - joint).GetSafeNormal(1.e-10, direction);
        hand.fingers += away * (.196 * brush);
    }
    // If there is only a handspan between the shoulder and the
    // bank the free elbow has two opposing bend solutions. Follow
    // the forward slide on the support plane for both segments.
    if (bankSupport > .0)
    {
        auto supportPoint = [&](V base, V target, V axis, double radius, double clearance) {
            V slope;
            const double altitude = support(base, slope);
            const double depth = FMath::Clamp(clearance - altitude, -.893 * radius, .893 * radius);
            const V tangent = (axis - slope * (axis | slope)).GetSafeNormal();
            V desired = tangent * sqrt(radius * radius - depth * depth) + slope * depth;
            const V lateral = (target - base).GetSafeNormal(1.e-9, tangent) * radius;
            V blended = FMath::Lerp(lateral, desired, bankSupport);
            return base + radius * blended.GetSafeNormal(1.e-9, tangent);
        };
        const V front = body.pelvis.RotateVector(X);
        const V upright = body.pelvis.RotateVector(Z);
        joint = supportPoint(socket, joint, front + .117 * upright, arm.upper, .085);
        palm = supportPoint(joint, palm, front - .449 * upright, arm.lower, .065);
    }
    if (moved || loose || steer > .0 || brush > .0 || bankSupport > .0)
    {
        hand.wrist = palm;
        hand.collar += socket - start;
        hand.pole = joint - socket;
        oldElbow = frame.TransformPosition(100. * joint) * .01;
        v.door.rag.wristContact[i] = frame.TransformPosition(100. * palm) * .01;
    }
}

// Play the signed positions and rotations from the solve. No animated
// bone is inferred from a phase oscillator here. During support the boot
// rolls on its sole at the world-space print stored by Doorstep::stroll.
// Swing uses the captured ankle, including the short drag before toe-off.
Acting::Performance recordedWalk(const Doorstep &d)
{
    double frame = (d.gait / UE_TWO_PI + 1.) * 27.;
    auto stride = Acting::sustain<H>(Take::LarkStroll, frame, 39., 100., 7.);
    if (d.startFrames < 21.)
    {
        const double weight = smooth(21., 10., d.startFrames);
        // The filmed ankle stays still for several frames while she
        // shifts her weight. Reach the first heel at 33.5 cm and
        // follow the recorded cadence from there.
        const double onset =
            d.startFrames + (Doorstep::FirstHeel - Doorstep::FirstTravel) * smooth(.0, 3.36, d.startFrames);
        stride.blend(Acting::at<H>(Take::LarkStroll, onset), weight);
    }
    const double running = d.strideMix();
    if (running > 0.)
    {
        // The first left stance begins near frame 48. Overlap the last
        // aerial swing with the one before that stance. Preserve all
        // three slightly different strides, including the arm swing.
        const double live = 4. + (d.gait / UE_TWO_PI) * Doorstep::RunCycle;
        auto filmed = [&](double shift) {
            auto sample = Acting::sustain<H>(Take::LarkGallop, live + shift, 43.85, 103., 4.);
            if (d.startFrames < 58.)
            {
                // Use the filmed weight shift, first push and the next
                // two strides before joining the continuous sample.
                const double f = d.startFrames;
                const double onset = 10.11 + (f - Doorstep::FirstTravel) * Doorstep::RunCycle / 27. -
                                     .85 * smooth(4.24, .0, f);
                sample.blend(Acting::at<H>(Take::LarkGallop, onset + shift), smooth(58., 44., f));
            }
            return sample;
        };
        auto dash = filmed(.0);
        // Spread the short peak of forward swing over neighbouring
        // capture frames. Leave the planted ankle, vertical arc, hips,
        // upper body and duration of each stride exactly on the film.
        for (int i = 0; i < 2; ++i)
        {
            const double swing = FMath::Frac(d.gait / UE_TWO_PI + i * .5);
            const double mix = smooth(.322, .538, swing) * smooth(.979, .792, swing);
            if (mix <= .0)
                continue;
            auto midway = filmed(-1.1);
            midway.blend(filmed(1.1), .5);
            auto edges = filmed(-2.18);
            edges.blend(filmed(2.18), .5);
            midway.blend(edges, .37);
            const auto ankle = i ? H::RightAnkle : H::LeftAnkle;
            const auto knee = i ? H::RightKnee : H::LeftKnee;
            dash[ankle].X += .793 * mix * (midway[ankle].X - dash[ankle].X);
            const double advance = smooth(.339, .604, swing) * smooth(.919, .644, swing);
            dash[ankle].X += .042 * advance;
            dash[knee].X += .29 * mix * (midway[knee].X - dash[knee].X);
        }
        stride.blend(dash, running);
    }
    return stride;
}

void playWalk(FValley &v, const FTransform &frame, Posture &p, double weight, double glance)
{
    const Doorstep &d = v.door;
    const auto &actor = v.rider;
    const auto take = recordedWalk(d);
    const double running = d.strideMix();
    Posture film;
    film.performance = 1.;
    film.seat = take[H::Shift] * actor.saddle.Z + actor.saddle - Doorstep::HipHeight * Z;
    film.seat.Y -= actor.rest(actor.centre).Y;
    film.pelvis = Acting::orient(take[H::Pelvis]);
    film.abdomen = Acting::orient(take[H::Abdomen]);
    film.trunk = Acting::orient(take[H::Trunk]);
    film.nape = Acting::orient(take[H::Neck]);
    film.head = FRotator(.0, glance, .0).Quaternion() * Acting::orient(take[H::Look]);
    const double groundZ = frame.GetLocation().Z * .01;
    double support[2], lift[2], stride[2], pass[2], yoke = .0, load = .0;
    V hips[2], roll[2] = {V::ZeroVector, V::ZeroVector};
    V carry = V::ZeroVector;
    for (int i = 0; i < 2; ++i)
    {
        auto &s = film.side[i];
        const auto &leg = actor.limb[i];
        auto sample = [&](H channel) { return take.side(channel, i); };
        hips[i] = film.pelvis.RotateVector(actor.rest(leg.hip) - actor.saddle);
        V hip = film.seat + hips[i];
        stride[i] = V::Dist(actor.rest(leg.knee), actor.rest(leg.hip)) +
                    V::Dist(actor.rest(leg.ankle), actor.rest(leg.knee));
        s.knee = hip + stride[i] * sample(H::LeftKnee);
        V recorded = hip + stride[i] * sample(H::LeftAnkle);
        // When the pace changes while a foot is in the air, moving
        // between the two stride lengths adds to the forward swing.
        // Start the reach earlier and give it back before heel strike.
        const double stepPhase = FMath::Frac(d.gait / UE_TWO_PI + i * .5);
        const double changing = smooth(.0, .116, running) * smooth(.941, .586, running);
        const double reach = smooth(.451, .62, stepPhase) * smooth(.842, .641, stepPhase);
        recorded.X += .043 * changing * reach;
        s.ankle = recorded;
        s.shoe = Acting::orient(sample(H::LeftFoot));
        double phase = stepPhase;
        // On a descent the leading heel can be much lower than the
        // toe that is lifting. Let the knee take up that difference.
        pass[i] = smooth(.548, .735, phase) * smooth(.989, .817, phase);
        if (phase > .81)
            phase -= 1.;
        const double contact = FMath::Lerp(smooth(-.066, .067, phase) * smooth(.655, .552, phase),
                                             smooth(-.044, .029, phase) * smooth(.248, .15, phase), running);
        support[i] = contact;
        const auto &stamp = d.footprint[i];
        const double stance = smooth(-.139, -.046, phase) * smooth(.332, .265, phase);
        if (stamp.loaded && (contact > .0 || (running > .0 && stance > .0)))
        {
            V flat = frame.InverseTransformPosition(stamp.position * 100.) * .01;
            double yaw = FMath::FindDeltaAngleDegrees(d.bodyYaw, stamp.yaw);
            double align = FMath::Lerp(contact, stance, running) *
                           smooth(49. + 27. * running, 12. + 18. * running, fabs(yaw)) *
                           smooth(.238 + .127 * running, .096 + .074 * running, V::Dist2D(recorded, flat));
            align *= smooth(.0, FMath::Lerp(10., 5.21, running), d.startFrames);
            // A positive pitch puts the heel down. As the sole rolls
            // through flat, transfer the pressure to the toe cap.
            const V toe = s.shoe.RotateVector(X);
            const double pitch = toe.Z;
            V pivot(FMath::Lerp(.157, -.052, smooth(-.092, .087, pitch)), 0., -.128);
            const FQuat opened(Z, (i ? .073 : -.073) * running);
            if (running > .0)
            {
                // Let the heel rise without twisting a loaded toe. The
                // original roll and turnout return during the free swing.
                FQuat rocker(Y, -atan2(toe.Z, toe.X));
                s.shoe = FQuat::Slerp(s.shoe, opened * rocker, .88 * align * running);
                pivot += V(.024, .0, .012) * (running * smooth(-.18, -.59, pitch));
            }
            FQuat steer(Z, FMath::DegreesToRadians(yaw) * align);
            const V arc = steer.RotateVector(opened.RotateVector(pivot) - s.shoe.RotateVector(pivot));
            V plant = flat + arc;
            plant.Z = recorded.Z;
            // Preserve the heel's approach, fully load the sole and
            // release it progressively as the toe rolls through.
            const double walkLock = smooth(.019, .102, phase) * smooth(.478, .366, phase);
            const double lock = align * FMath::Lerp(walkLock, 1., running);
            // A long walking step is close to full extension, so carry
            // the pelvis with it. At speed take the adjustment in the
            // bent leg and leave the upper body on the recorded path.
            const V move = lock * (plant - recorded);
            roll[i] = arc * (running * lock);
            carry += (1. - running) * move;
            s.ankle += running * move;
            s.knee += .42 * running * move;
            s.shoe = steer * s.shoe;
        }
    }
    for (int i = 0; i < 2; ++i)
    {
        auto &s = film.side[i];
        V point = frame.TransformPosition((s.ankle + carry) * 100.) * .01;
        V up = d.deck ? Z : frame.InverseTransformVectorNoScale(v.door.footNormal(v, point.X, point.Y, .143));
        const FQuat grade = FQuat::FindBetweenNormals(Z, up);
        const double landed = FMath::Frac(d.gait / UE_TWO_PI + i * .5);
        const double climb = running * smooth(.083, .323, -up.X) *
                             smooth(.33, .585, landed) * smooth(.981, .786, landed);
        s.shoe = FQuat::Slerp(grade, FQuat::Identity, climb) * s.shoe;
        if (running > .0 && !d.deck)
        {
            const V delta = grade.RotateVector(roll[i]) - roll[i];
            s.ankle += V(delta.X, delta.Y, .0);
            point = frame.TransformPosition((s.ankle + carry) * 100.) * .01;
        }
        double base = -1.;
        for (const V &at : Sole)
        {
            V pad = s.shoe.RotateVector(at);
            base = FMath::Max(base, .0016 - (pad | up) / FMath::Max(.37, up.Z));
        }
        double level = d.footHeight(v, point) - groundZ;
        // Carry the swing over the slope. A boot behind the pelvis
        // should leave the ground even when the hill drops away quickly.
        const double terrain = FMath::Clamp(level + Doorstep::HipHeight, -.038, .242);
        const double clearance = s.ankle.Z - level - base;
        const double groundFollow = smooth(.145, -.033, clearance);
        const double allowance = FMath::Lerp(smooth(.013, .089, terrain) * .96, .91, running);
        s.ankle.Z += terrain * allowance * groundFollow;
        const double over = smooth(.64, .767, landed) * smooth(.985, .862, landed);
        pass[i] *= .074 * (1. - running) * smooth(.11, .37, up.Size2D());
        pass[i] += .057 * over * running * smooth(.038, .27, -up.X);
        lift[i] = level + base - s.ankle.Z;
        yoke += support[i] * lift[i];
        load += support[i];
    }
    // Move the whole captured skeleton to the supporting boot first.
    // A few mm of floor error can otherwise make a straight knee buckle.
    // On flat terrain share the floor correction across the entire
    // actor. This retains the prediction's extension through toe-off.
    const double supportLift = yoke / FMath::Max(.001, load);
    double highest = FMath::Max(lift[0], lift[1]);
    const double even = smooth(.119, .028, highest - supportLift);
    // During a running flight phase neither foot bears weight. Never
    // drag the pelvis down to the closer boot in that interval.
    const double share = FMath::Lerp(1., smooth(.0, .83, load), running);
    const double adjust = FMath::Lerp(supportLift, highest, even);
    double bias = FMath::Clamp(FMath::Lerp(FMath::Max(.0, highest), adjust, share), -.154, .154);
    double uphill = .0;
    if (running > .0 && !d.deck)
    {
        // On a climb the loaded boot falls behind and below the
        // body. Allow earlier toe-off rather than pulling the entire
        // skeleton down the hill at the end of the push.
        const V slope = v.door.footNormal(v, v.pos.X, v.pos.Y, .39);
        const double grade = -frame.InverseTransformVectorNoScale(slope).X;
        uphill = running * smooth(.063, .293, grade);
        const double bend = FMath::Min(.064, .128 * FMath::Max(.0, grade));
        bias = FMath::Lerp(bias, .137 * bias - bend, uphill);
    }
    film.seat += carry;
    film.seat.Z += bias;
    double shorten = .0;
    for (int i = 0; i < 2; ++i)
    {
        auto &s = film.side[i];
        s.knee += carry;
        s.ankle += carry;
        const double correction = FMath::Lerp(FMath::Max(bias, lift[i]), lift[i], support[i] * (1. - even));
        s.ankle.Z += FMath::Max(correction, lift[i] + pass[i]);
        V hip = film.seat + hips[i];
        double dz = sqrt(FMath::Max(.0, FMath::Square(stride[i] - .00025) - V::DistSquared2D(hip, s.ankle)));
        shorten = FMath::Max(shorten, hip.Z - s.ankle.Z - dz);
    }
    film.seat.Z -= FMath::Lerp(FMath::Min(shorten, .153), FMath::Min(shorten, .013), uphill);
    // A step can begin halfway through a gesture. Crossfade the
    // captured bone frames too, otherwise the shoulders snap to walk
    // on its very first sample while the hands are still raised.
    const double combined = weight + (1. - weight) * p.performance;
    const double mix = weight / combined;
    auto joint = [&](FQuat prior, FQuat next) { return mix >= 1. ? next : FQuat::Slerp(prior, next, mix); };
    p.performance = combined;
    p.abdomen = joint(p.abdomen, film.abdomen);
    p.nape = joint(p.nape, film.nape);
    p.seat = FMath::Lerp(p.seat, film.seat, weight);
    p.pelvis = FQuat::Slerp(p.pelvis, film.pelvis, weight);
    p.trunk = FQuat::Slerp(p.trunk, film.trunk, weight);
    p.head = FQuat::Slerp(p.head, film.head, weight);
    for (int i = 0; i < 2; ++i)
    {
        auto &s = p.side[i];
        const auto &leg = actor.limb[i];
        auto sample = [&](H channel) { return take.side(channel, i); };
        auto &f = film.side[i];
        f.knee.Z += film.seat.Z - (take[H::Shift].Z * actor.saddle.Z + actor.saddle.Z - Doorstep::HipHeight);
        s.ankle = FMath::Lerp(s.ankle, f.ankle, weight);
        s.knee = FMath::Lerp(s.knee, f.knee, weight);
        s.shoe = FQuat::Slerp(s.shoe, f.shoe, weight);
        s.performance = combined;
        s.armTurn = joint(s.armTurn, Acting::orient(sample(H::LeftArmTurn)));
        s.elbowTurn = joint(s.elbowTurn, Acting::orient(sample(H::LeftElbowTurn)));
        s.handTurn = joint(s.handTurn, Acting::orient(sample(H::LeftHandTurn)));
        s.thighTurn = joint(s.thighTurn, Acting::orient(sample(H::LeftThighTurn)));
        s.shinTurn = joint(s.shinTurn, Acting::orient(sample(H::LeftShinTurn)));
        double reach = leg.upper + leg.lower;
        V elbow = sample(H::LeftElbow), wrist = sample(H::LeftWrist);
        V collar = sample(H::LeftShoulder) * reach;
        V aim = actor.chest(film, leg.arm) + collar + reach * wrist;
        V pole = elbow - wrist * ((elbow | wrist) / FMath::Max(.01, wrist.SizeSquared()));
        s.pole = FMath::Lerp(s.pole, pole.GetSafeNormal(1.e-9, s.pole), weight);
        s.collar = FMath::Lerp(s.collar, collar, weight);
        s.wrist = FMath::Lerp(s.wrist, aim, weight);
        s.fingers = FMath::Lerp(s.fingers, sample(H::LeftFingers), weight);
        // Relax the leading fingers a little ahead of the wrist on
        // the return swing, then softly cup them on the forward reach.
        const double beat = d.gait + (i ? .0 : UE_PI);
        s.stridePhase = beat + .423;
        Acting::fingers(s, take, i, weight);
        s.spread = FMath::Lerp(s.spread, (.32 + .18 * sin(beat - .62)) * (1. - .69 * running), weight);
        s.curl = FMath::Lerp(s.curl, .311 + .29 * running + .062 * cos(beat - .34), weight);
    }
}

// Play the two-view performance above the boots. Their targets stay
// planted independently on the hillside. Hand contacts are specific
// to the take, and the player is free to act throughout.
void standing(const FValley &v, Posture &p, Take cue, double weight, double time)
{
    const auto &actor = v.rider;
    const bool brushing = cue == Take::LarkDustoff;
    const bool winter = cue == Take::LarkWinter;
    const auto take = Acting::at<H>(cue, brushing ? 4. + time * 27. : time * 24.);
    p.performance = weight;
    p.abdomen = Acting::orient(take[H::Abdomen]);
    p.nape = Acting::orient(take[H::Neck]);
    p.pelvis = FQuat::Slerp(p.pelvis, Acting::orient(take[H::Pelvis]), weight);
    p.trunk = FQuat::Slerp(p.trunk, Acting::orient(take[H::Trunk]), weight);
    // A brim extends farther than the hair in the reference. Retain
    // the two side glances, but let her eyes finish the downward look.
    FQuat glance = Acting::orient(take[H::Look]);
    const double pitch = glance.GetAxisX().Rotation().Pitch;
    const double nod = smooth(-13., -63., pitch);
    glance = FQuat(-glance.GetAxisY(), FMath::DegreesToRadians(23.8 * nod)) * glance;
    p.head = FQuat::Slerp(p.head, glance, weight);
    p.seat += take[H::Shift] * V(.73, .62, .81) * (actor.saddle.Z * weight);
    for (int i = 0; i < 2; ++i)
    {
        const auto &leg = actor.limb[i];
        auto &hand = p.side[i];
        auto sample = [&](H key) { return take.side(key, i); };
        const double span = leg.upper + leg.lower;
        const V wrist = sample(H::LeftWrist);
        const V elbow = sample(H::LeftElbow);
        const V offset = sample(H::LeftShoulder) * span;
        V mark = actor.chest(p, leg.arm) + offset + wrist * span;
        // The source take was shot in trousers. Keep the measured
        // downstroke, but carry the palm along the widening skirt.
        const double skirt = brushing && i ? smooth(.326, .606, time) * smooth(1.846, 1.57, time) : .0;
        const double sleeve = brushing && i ? smooth(1.811, 2.038, time) * smooth(2.914, 2.692, time) : .0;
        if (skirt > .0)
        {
            const double drape = smooth(.061, .23, p.seat.Z - mark.Z);
            // More cloth gathers over the uphill knee. Keep the hand
            // outboard of that fold even as a step interrupts the stroke.
            const double uphill = smooth(-.428, -.307, hand.knee.Z - p.seat.Z);
            const double seam =
                .265 + .056 * drape + .053 * uphill - .027 * smooth(.149, .298, mark.X - p.seat.X);
            mark.Y += skirt * FMath::Max(.0, p.seat.Y + seam - mark.Y);
        }
        mark += sleeve * V(.023, -.038, .014);
        if (winter)
        {
            // Cup the gloves just below her mouth. The character has a
            // thick collar and buckles above the filmed waistline.
            double close = smooth(.46, 1.09, time) * smooth(4.29, 3.614, time);
            double huff = smooth(1.885, 2.473, time) * smooth(3.977, 3.491, time);
            mark.X += close * .046 + huff * .032;
            if (!i)
                mark += V(.031, -.023, .0) * close;
            mark.Y += close * .019;
            mark.Z -= .029 * huff;
        }
        if (cue == Take::LarkAgree && i)
        {
            // Room for the collar and the two brass clips across the chest.
            double heart = smooth(.446, .979, time) * smooth(4.623, 4.172, time);
            mark.X += heart * .083;
            // Lift the hand off the chest before bringing it down
            // past the pack buckle on an early acceptance.
            hand.wrist += V(.096, .036, .0) * (4. * heart * weight);
            mark.X += heart * (1. - weight) * .079;
        }
        if (i && brushing)
        {
            // The open cuff must pass outside both buckles on the
            // way from the skirt to the seam on the other shoulder.
            const V centre = actor.chest(p, actor.spine[1]);
            V at = p.trunk.UnrotateVector(mark - centre);
            const double over = smooth(-.132, -.026, at.Z) * smooth(.276, .163, at.Z);
            const double front = .222 - 1.38 * at.Y * at.Y;
            mark += p.trunk.RotateVector(X) * (over * FMath::Clamp(front - at.X, .0, .104));
        }
        V pole = elbow - wrist * ((elbow | wrist) / FMath::Max(.001, wrist.SizeSquared()));
        hand.wrist = FMath::Lerp(hand.wrist, mark, weight);
        hand.pole = FMath::Lerp(hand.pole, pole.GetSafeNormal(1.e-9, hand.pole), weight);
        if (winter && !i)
            hand.pole.Y -= .233 * weight * smooth(.46, 1.09, time) * smooth(4.29, 3.614, time);
        hand.collar = FMath::Lerp(hand.collar, offset, weight);
        hand.fingers = FMath::Lerp(hand.fingers, sample(H::LeftFingers), weight);
        hand.performance = weight;
        hand.armTurn = Acting::orient(sample(H::LeftArmTurn));
        hand.elbowTurn = Acting::orient(sample(H::LeftElbowTurn));
        hand.handTurn = Acting::orient(sample(H::LeftHandTurn));
        if (skirt > .0 && leg.digit[2][0] >= 0)
        {
            const V finger =
                hand.handTurn.RotateVector(actor.rest(leg.digit[2][0]) - actor.rest(leg.wrist)).GetSafeNormal();
            V tangent = finger;
            tangent.Y = .012;
            tangent.Z = FMath::Min(-.48, tangent.Z);
            const FQuat arc = FQuat::FindBetweenNormals(finger, tangent.GetSafeNormal());
            hand.handTurn = FQuat::Slerp(FQuat::Identity, arc, skirt) * hand.handTurn;
        }
        hand.thighTurn = Acting::orient(sample(H::LeftThighTurn));
        hand.shinTurn = Acting::orient(sample(H::LeftShinTurn));
        Acting::fingers(hand, take, i, weight);
        hand.spread = FMath::Lerp(hand.spread, .406, weight);
        const double curve = winter ? .24 + .257 * smooth(.31, 1.06, time) * smooth(4.43, 3.467, time)
                             : cue == Take::LarkMitt ? .316 + .089 * sin(6.71 * time + i)
                                                     : .158;
        hand.curl = FMath::Lerp(hand.curl, curve, weight);
    }
}

Acting::Performance footwork(const Doorstep &d, double seconds, double moving, double running, double pet,
                             double taking)
{
    auto result = Acting::idle(seconds * .877);
    const double cycle = d.gait / UE_TWO_PI;
    if (moving > .0001)
    {
        // The authored cuts begin on the same left heel strike. Use
        // distance phase for both to retain opposite arm swing while
        // changing stride length, including a stop between two steps.
        auto stride = Acting::sustain<H>(Take::LarkStroll, cycle * 27.12, 39.5, 73.42, 6.8);
        if (running > .0001)
            stride.blend(Acting::sustain<H>(Take::LarkDash, cycle * 23.07, 33.5, 62.97, 6.4), running);
        result.blend(stride, moving);
    }
    if (pet > .0001)
    {
        // Pip approaches at her own rate. Ease into the kneel and keep
        // the longer, quieter part of the take for the actual petting.
        double time = d.pip.petTime;
        double frame = 14. + 22. * smooth(.117, .747, time) + 52. * smooth(.642, 2.376, time);
        if (d.pip.pawGame)
            result.blend(Acting::at<H>(Take::LarkPaws, 8. + 92. * smooth(.0, 2.521, d.pip.pawTime())), pet);
        else
            result.blend(Acting::at<H>(Take::LarkBend, frame), pet);
    }
    if (taking > .0001)
    {
        // The sender lets go at .166 and the package reaches Lark
        // at .513. Follow the hands into the body before the tuck.
        double t = d.orders.exchange;
        const double f = t < .51 ? 10. + 33. * smooth(.0, .51, t) : 43. + 39. * smooth(.51, .991, t);
        auto receive = Acting::at<H>(Take::LarkReceive, f);
        receive.blend(Acting::at<H>(Take::LarkPass, 55. + t * 34.),
                      .239 * smooth(.0, .395, t) * smooth(.833, .56, t));
        result.blend(receive, taking);
    }

    // Carry the reach into the first instant of a failed catch too.
    // The ball constraints take over as the shoulders hit the ground.
    if (d.mode == Travel::Leap || d.mode == Travel::Runout || (d.mode == Travel::Tumble && d.age < .12))
    {
        // The jump unrolls over the actual time of flight. Carry the
        // catch through first contact and let momentum take over.
        const bool airborne = d.mode == Travel::Leap;
        const double arc = airborne ? sat(d.age / FMath::Max(.001, d.airTime)) : 1.;
        const double land = airborne ? .0 : d.age;
        const double extend = smooth(.0, .87, arc);
        const double weight = smooth(.0, .333, arc) * smooth(.469, .116, land);
        auto hop = Acting::at<H>(Take::LarkAlight, 17. + 17. * extend + 33. * smooth(.0, .456, land));
        auto reach = Acting::at<H>(Take::LarkCatch, 20. + 23. * extend + 33. * smooth(.0, .418, land));
        hop.blend(reach, sat(.19 + .627 * d.danger + .26 * smooth(.0, .158, land)));
        result.blend(hop, weight);
    }
    if (d.mode == Travel::Mount)
    {
        const double phase = smooth(.0, .529, d.age);
        result.blend(Acting::at<H>(Take::LarkAlight, 10. + 26. * phase), smooth(.0, .26, d.age) * .626);
    }
    return result;
}
} // namespace

void Doorstep::pose(FValley &v, Posture &body, const FTransform &world, double dt)
{
    // Momentum is already present on the first frame on land. The leg
    // swing and impact compression take time to develop. Resist snapping
    // the trailing ankle up to a running pose at first contact.
    const double catchStep = mode == Travel::Runout ? smooth(-.019, .141, age) : 1.;
    const double moving = smooth(.027, 1.44, walk) * catchStep;
    const double running = smooth(1.68, 4.71, walk) * catchStep;
    const double stride = FMath::Lerp(WalkStep, 1.04, running);
    const double swing = cos(gait) * moving;
    // On a failed landing the hands reach out to break the fall
    // instead of tossing wide for balance. Let the legs trail through
    // impact as the body rolls forward over the leading knee.
    const bool tumbling = mode == Travel::Tumble;
    const bool leaving = mode == Travel::Leap;
    const double failedCatch = (tumbling || leaving) && separate ? smooth(.86, 4.67, load) : .0;
    const double catchFall = failedCatch * (tumbling ? smooth(.119, .0, age) : 1.);
    const double jump = leaving ? smooth(.0, .129, age) * smooth(airTime, airTime * .63, age) : .0;
    const double hopping = FMath::Lerp(jump, .436 * smooth(.0, .113, leaving ? age : vaultTime + age), catchFall);
    const double mounting = mode == Travel::Mount ? sin(UE_PI * sat((age - .079) / .524)) : 0.;
    const double suspend = FMath::Max(hopping, mounting);
    const double on = riding();
    const double breathing = sin(2.41 * v.clock);
    const double progress = mode == Travel::Rise ? age / rag.rise.duration : 1.;
    const double brace = mode == Travel::Rise ? smooth(.889, .526, progress) : .0;
    const double pet = mode == Travel::Walking ? pip.stroke() : 0.;
    const double run = mode == Travel::Runout ? smooth(.334, 0., age) * smooth(-.016, .104, age) : 0.;
    const double exchange =
        orders.transfer >= 0 ? smooth(.0, .379, orders.exchange) * smooth(1., .66, orders.exchange) : 0.;
    const auto clip = footwork(*this, v.clock, moving, running, pet, exchange);
    const double grounded = 1. - FMath::Max(pet, brace);
    const double sway = sin(gait + .34) * moving;
    const bool touchingDown = mode == Travel::Runout || mode == Travel::Tumble;
    const double bendKnee = touchingDown ? crouch * smooth(-.014, .081, age) : crouch;
    const double loadShift = FMath::Max3(brace, bendKnee, pet);
    const V transfer = clip[H::Shift] * v.rider.saddle.Z;
    Posture p;
    // Preserve vertical clearance (in particular for the crouch) and
    // use the actor's displacement for weight over each planted foot.
    p.seat = {-.026 - .098 * loadShift + .014 * run, -.014 * sway,
              -.012 + .003 * breathing - .174 * loadShift - (.027 + .029 * cos(2. * gait)) * moving};
    p.seat += transfer * V(.283, .492, .452) * grounded;
    p.seat += V(.063, .022, -.287) * pet;
    double look =
        FMath::Clamp(FMath::FindDeltaAngleDegrees(bodyYaw, cameraYaw) * .162, -29., 29.) * (1. - orders.talk);
    const V pelvis = clip[H::Pelvis];
    const V bend = clip[H::Trunk];
    const V actual = clip[H::Lean];
    const V glance = clip[H::Look];
    // Hips turn towards the lead leg. Shoulders lead the opposite
    // hand. The head has less sway, leaving room for camera input.
    p.pelvis = FRotator(-6.16 * loadShift - 4.8 * pet, 1.71 * swing, 1.8 * sway).Quaternion() *
               Acting::orient(pelvis * V(.443, .317 - .178 * pet, .664 - .48 * pet));
    double tip = -.82 - 2.41 * moving - 2.7 * running - 13.6 * loadShift - 12.7 * brace - 9.6 * pet;
    tip -= 19.62 * catchFall;
    double shoulder = -2.13 * swing - 10.3 * mounting * rollSide + 8.87 * hopping * rollSide - 4.84 * pet;
    double angle = FMath::Clamp((.586 - .207 * pet) * bend.Y + .25 * actual.X, -.187, .613);
    p.trunk = FRotator(tip + .427 * breathing, shoulder + look * .159,
                       .76 * sway + sideStep * 1.9 - rollSide * 6.8 * suspend)
                  .Quaternion() *
              Acting::orient(V(.526 * bend.X - .196 * actual.Y, angle, (.737 - .514 * pet) * bend.Z));
    p.head = FRotator(.91 * breathing - 11.7 * pet + .116 * tip + orders.talk * sin(v.clock * 4.86) * 2.12,
                      look * (1. - pet) + 1.81 * sin(v.clock * .971) + .224 * shoulder + 8.3 * pet,
                      sideStep * .943 + 1.16 * sway + 5.7 * pet)
                 .Quaternion() *
             Acting::orient(glance * V(.493, .484, .489));
    // Legs alternate planted and swing phases by distance, with less time
    // on the ground at a run. Sample the contact plane beneath each ankle.
    double lower = .0;
    double ankleLift[2] = {.0, .0};
    for (int i = 0; i < 2; ++i)
    {
        auto &s = p.side[i];
        const auto &l = v.rider.limb[i];
        const double sign = i ? 1. : -1.;
        double phase = FMath::Frac(gait / UE_TWO_PI + i * .5);
        double plant = .474 - .14 * running;
        double swingTime = sat((phase - plant) / (1. - plant));
        double lift = sin(UE_PI * swingTime) * moving;
        double across = phase < plant ? 1. - 2. * phase / plant : -cos(UE_PI * swingTime);
        double leading = stride * plant * across * moving;
        double rise = lift * (.137 + .189 * running);
        double side = sign * (.123 + .032 * loadShift + .02 * lift);
        double swingOver = sign == rollSide ? .0 : suspend;
        V ankle(leading - .043 + sign * .032 * (1. - moving) - .213 * suspend,
                side + sign * (.14 * suspend + .163 * swingOver), 0.);
        ankle.X += (i ? -.281 : .131) * pet;
        V point = world.TransformPosition(ankle * 100.) * .01;
        V normal = deck ? Z : world.InverseTransformVectorNoScale(v.door.footNormal(v, point.X, point.Y, .174));
        double ground = footHeight(v, point);
        double level = ground - world.GetLocation().Z * .01;
        if (collision.hit && mode == Travel::Leap && level > -.61)
        {
            // A cliff is a wall, even when the height field under the
            // far boot reads higher than the saddle. Keep the knee
            // below the waist. Project the sole out of the rock below.
            const double wall = smooth(.8, .45, normal.Z);
            level = FMath::Lerp(level, -.61, wall);
            normal = FMath::Lerp(normal, Z, wall).GetSafeNormal(1.e-9, Z);
        }
        if (level < -HipHeight - .064 && (mode == Travel::Rise || mode == Travel::Walking))
        {
            // On a steep cross-slope, plant the low boot one toe-width
            // closer to the high one before transferring all the weight.
            // A level stance here overextends the downhill leg and
            // pulls the pelvis back down at the end of the rise.
            const double slope = smooth(.064, .176, -level - HipHeight);
            const double place = slope * smooth(.68, .943, progress) * (1. - moving) * (1. - pet);
            ankle -= normal.GetSafeNormal2D() * (.039 * place);
            point = world.TransformPosition(ankle * 100.) * .01;
            normal = world.InverseTransformVectorNoScale(v.door.footNormal(v, point.X, point.Y, .174));
            level = footHeight(v, point) - world.GetLocation().Z * .01;
        }
        double toe = -lift * (33. + 18.7 * running) * (1. - swingTime) - suspend * (21. + 19. * swingOver);
        const V recordedFoot = clip.side(H::LeftFoot, i);
        const V swingFoot = clip.side(H::LeftAnkle, i);
        // Heel strike, the heel lifting off the ground and the toe
        // flicking through all take their timing from the filmed walk.
        double freeFoot = moving * smooth(.0, .551, lift);
        double footRoll = FMath::Clamp(-FMath::RadiansToDegrees(recordedFoot.Y), -59., 21.);
        toe += moving * .716 * (footRoll - toe) * (1. - suspend);
        s.shoe = FQuat::FindBetweenNormals(Z, normal) *
                 FRotator(toe, sign * (8.4 - 4. * moving), 0.).Quaternion() *
                 Acting::orient(recordedFoot * V(.481, 0., .612), freeFoot);
        ankle.X += freeFoot * FMath::Clamp((.72 * swingFoot.X - leading) * .472, -.093, .093);
        ankle.Y += freeFoot * FMath::Clamp(.173 * swingFoot.Y, -.026, .026);
        rise += freeFoot * .413 * FMath::Clamp(.699 * (1. + swingFoot.Z) - rise, -.158, .103);
        // Lift the ankle slightly as it rolls off the toe. The last
        // pass below still plants the sole on the actual ground.
        rise += .086 * fabs(sin(FMath::DegreesToRadians(toe))) * moving;
        ankle.Z = FMath::Max(level, -HipHeight) + .132 + rise + .17 * suspend + .173 * swingOver;
        if (mode != Travel::Leap && mode != Travel::Mount)
        {
            // A trailing foot on a steep descent is already high above
            // the leading foot. Take up the difference at the knee. The
            // sole checks below retain priority over the free swing.
            const double ankleLimit = p.seat.Z - .468 + .082 * running;
            const double arc = FMath::Max(.0, ankleLimit - level - .132);
            ankleLift[i] = FMath::Min(rise, arc);
            ankle.Z = level + .132 + ankleLift[i];
        }
        if (brace > 0.)
        {
            ankle.X += (.247 * sign - .066) * brace;
            ankle.Z += i ? .0 : .081 * brace;
        }
        s.ankle = ankle;
        V hip = p.seat + p.pelvis.RotateVector(v.rider.rest(l.hip) - v.rider.saddle);
        double reach = V::Dist(v.rider.rest(l.knee), v.rider.rest(l.hip)) +
                       V::Dist(v.rider.rest(l.ankle), v.rider.rest(l.knee)) - .004;
        double dz = sqrt(FMath::Max(0., reach * reach - V::DistSquared2D(hip, ankle)));
        lower = FMath::Max(lower, hip.Z - ankle.Z - dz);
        const V guide = clip.side(H::LeftKnee, i);
        s.knee = {hip.X + .398 + .062 * across + moving * .073 * guide.X,
                  hip.Y + .046 * sign + sign * (.171 * swingOver) + moving * .189 * guide.Y,
                  -.271 + .169 * lift * (guide.Z + .42)};
    }
    p.seat.Z -= FMath::Min(lower, .187) * (1. - suspend);
    // The downhill foot can pull the hips lower AFTER the opposite
    // knee has begun its swing. Spend that difference out of the
    // unplanted foot's free lift before it folds into the waistband.
    if (upright())
        for (int i = 0; i < 2; ++i)
        {
            auto &s = p.side[i];
            const double spare = s.ankle.Z - (p.seat.Z - .468 + .082 * running);
            s.ankle.Z -= FMath::Clamp(spare, .0, ankleLift[i]);
        }
    for (int i = 0; i < 2; ++i)
    {
        const double sign = i ? 1. : -1.;
        auto &s = p.side[i];
        const V shoulderAt = Acting::shoulder(v.rider, p, i);
        const double counterweight = .226 * suspend + .107 * run;
        s.wrist =
            shoulderAt + V(.073 + .192 * sign * swing + .114 * running + .16 * loadShift,
                           sign * (.139 + .041 * loadShift + counterweight),
                           -.414 + .073 * sign * swing + .156 * running + .081 * loadShift + .251 * suspend);
        s.pole = V(-.81, sign * (.71 + counterweight), -.42);
        s.fingers = V(.163, sign * .076, -1.);
        s.articulation = 1.;
        s.fingerPhase = 3.061 * v.clock + i * 1.72;
        s.spread = .23 + .2 * exchange + .16 * pet;
        s.curl = .271 + .185 * running + .031 * sin(s.fingerPhase + .22);
        Acting::performArm(v.rider, p, clip, i, (.721 + .196 * moving + .218 * exchange) * (1. - .76 * brace));
        if (exchange > .0)
        {
            // Meet the parcel. Both hands support it at the catch,
            // then separate as the right arm passes it to the bag.
            const double keep = smooth(.192, .446, orders.exchange) * smooth(.917, .609, orders.exchange);
            const double present = smooth(.123, .425, orders.exchange) * smooth(.962, .659, orders.exchange);
            double gather = smooth(.521, .77, orders.exchange);
            V point = shoulderAt + V(.374 - gather * .124, sign * .068 - .019, -.146 - .063 * gather);
            s.wrist = FMath::Lerp(s.wrist, point, keep * (i ? .64 : .736));
            s.fingers = FMath::Lerp(s.fingers, V(1., i ? -.11 : .49, .047), present);
            s.offer = present;
            s.curl *= (1. - .477 * present);
        }
        if (pet > 0.)
        {
            // The right wrist follows the actual kitten head joint,
            // including its lean into the glove. Plant the other hand
            // only after the leg has been solved against the ground.
            if (i)
            {
                V touch = world.InverseTransformPosition(pip.crown * 100.) * .01;
                double stroke = sin((pip.petTime - .674) * 9.37);
                V hand = touch + V(-.065 + .047 * stroke, .004, .029 + .016 * fabs(stroke));
                // Pip keeps moving as soon as the player leaves. Once
                // the glove lets go, carry the last pat into the turn
                // instead of chasing her head behind Lark's back.
                V reach = hand - p.seat;
                double lost = FMath::Max(smooth(.342, .201, reach.X), smooth(.014, -.058, reach.Y));
                double release = FMath::Max(lost, smooth(1.942, 2.223, pip.petTime));
                hand = FMath::Lerp(hand, p.seat + V(.401, .117, .013), release);
                if (pip.pawGame)
                {
                    // A third of a second of contact follows the actual
                    // pad. Release from the last point on Lark's side of
                    // the exchange if a turn takes Pip out of reach.
                    const double contact =
                        smooth(.771, 1.121, pip.pawTime()) * smooth(1.774, 1.496, pip.pawTime());
                    const V pad = world.InverseTransformPosition(pip.raisedPad * 100.) * .01;
                    const V wait = p.seat + V(.343, .193, -.117);
                    const V meet = pad + V(-.03608, .012, .073);
                    hand = FMath::Lerp(wait, meet, contact);
                    if (pip.petTime < 1.938)
                        pip.lastPat = hand;
                    else
                    {
                        const double fade = pip.letGo();
                        hand = FMath::Lerp(pip.lastPat, wait, fade);
                        hand.X -= .048 * sin(UE_PI * fade);
                    }
                    s.palmUp = -X;
                    s.brace = pet * smooth(.192, .736, pip.pawTime()) * smooth(2.315, 1.908, pip.pawTime());
                    s.spread = FMath::Lerp(s.spread, .67, pet);
                }
                s.wrist = FMath::Lerp(s.wrist, hand, pet);
            }
            V reachAlong = (pip.pawGame && i) ? V(.016, -.082, -.99) : V(1., -.064, i ? -.278 : -.634);
            s.fingers = FMath::Lerp(s.fingers, reachAlong, pet);
            s.pole = FMath::Lerp(s.pole, V(-.518, .858 * sign, -.291), pet);
            s.curl += pet * (i ? -.084 : .174);
        }
    }
    if (mode == Travel::Walking)
    {
        double gesture = smooth(.0, .381, age) * smooth(3.41, 2.86, age) * smooth(.0, .999, brushing);
        gesture *= smooth(1.16, .063, walk) * (1. - pet) * (1. - exchange);
        const bool wave = orders.replying == PostalRound::PostOffice || orders.replying == 1;
        // She hears the first part of an assignment before nodding.
        // Keep the last phrase alive on dismissal, including mid-word.
        const double heard = orders.replyTime - (wave ? .041 : .467);
        const double listen = orders.replying < 0 ? .0
                                                  : smooth(.0, .47, heard) * smooth(4.927, 4.24, heard) *
                                                        smooth(.019, .913, orders.talk) *
                                                        smooth(.98, .047, walk) * (1. - pet) * (1. - exchange);
        if (gesture > .0001)
            standing(v, p, Take::LarkDustoff, gesture, age);
        else if (listen > .0001)
            standing(v, p, wave ? Take::LarkSalute : Take::LarkAgree, listen, heard);
        else if (repose.weight > .0001)
        {
            Take cue = repose.beat == Rest::Cold     ? Take::LarkWinter
                       : repose.beat == Rest::Gloves ? Take::LarkMitt
                                                     : Take::LarkCoast;
            const double fade = repose.weight * smooth(1., .03, walk) * (1. - pet) * (1. - exchange);
            if (fade > .0001)
                standing(v, p, cue, fade, repose.time);
        }
        const double fadeStep = FMath::Lerp(smooth(.028, 1.074, walk), smooth(.314, .032, balance.time),
                                            balance.braking());
        const double weight = fadeStep * (1. - pet) *
                              (1. - exchange) * smooth(.438, .0, crouch);
        if (weight > .0)
            playWalk(v, world, p, weight, look);
        balance.place(v, p, world);
        if (repose.release < 1. && repose.weight > .0)
        {
            // Open the elbows first to lower the hands around her
            // buckles. The hand starts and finishes on the filmed path.
            const double arc = smooth(.0, .51, repose.weight) * smooth(.999, .71, repose.release);
            for (int i = 0; i < 2; ++i)
            {
                const double sign = i ? 1. : -1.;
                auto &palm = p.side[i];
                palm.wrist += V(.077, sign * .061, .015) * arc;
                palm.pole.Y += sign * .144 * arc;
            }
        }
    }
    if (catchFall > .0)
    {
        // Keep the forearms ahead of the torso from release to impact.
        // The captured catch still supplies the separation and timing.
        for (int i = 0; i < 2; ++i)
        {
            const double sign = i ? 1. : -1.;
            auto &hand = p.side[i];
            const V shock = p.seat + V(.381, sign * .308, .23);
            hand.wrist = FMath::Lerp(hand.wrist, shock, .877 * catchFall);
            hand.pole = FMath::Lerp(hand.pole, V(-.319, sign * .86, -.97), .818 * catchFall);
            hand.fingers = FMath::Lerp(hand.fingers, V(.878, sign * .248, -.12), .92 * catchFall);
        }
    }
    if (mode == Travel::Mount && boardingStyle == Boarding::RunningVault && age < .213)
        playWalk(v, world, p, smooth(.213, .036, age), .0);
    transition(v, p);
    if (mode == Travel::Tumble || mode == Travel::Rise)
    {
        if (mode == Travel::Rise)
        {
            rag.getUp(v, p, world);
            // Only the first part of the recovery blends physics.
            // After the catch, the filmed weight transfer takes over.
            const double down = smooth(rag.rise.match, .0, age);
            if (down > .0)
                rag.stance(v, p, world, down);
        }
        else
            rag.stance(v, p, world, rolling());
    }
    p.seat = FMath::Lerp(p.seat, body.seat, on);
    p.pelvis = FQuat::Slerp(p.pelvis, body.pelvis, on);
    p.head = FQuat::Slerp(p.head, body.head, on);
    p.trunk = FQuat::Slerp(p.trunk, body.trunk, on);
    // The fitted axes carry the source twist. Fade them together with
    // the contacts, including at the first frame of a predicted brace.
    if (on > .0)
    {
        p.performance = FMath::Lerp(p.performance, body.performance, on);
        const double influence = on * body.performance / FMath::Max(1.e-7, p.performance);
        p.nape = FQuat::Slerp(p.nape, body.nape, influence);
        p.abdomen = FQuat::Slerp(p.abdomen, body.abdomen, influence);
    }
    for (int i = 0; i < 2; ++i)
    {
        auto &s = p.side[i];
        const auto &f = body.side[i];
        s.ankle = FMath::Lerp(s.ankle, f.ankle, on);
        s.knee = FMath::Lerp(s.knee, f.knee, on);
        s.shoe = FQuat::Slerp(s.shoe, f.shoe, on);
        double grip = smooth(i ? .21 : .0, i ? .919 : .777, on);
        if (leaving || tumbling)
            grip = on + (i ? -.317 : .38) * on * (1. - on) * (1. - catchFall);
        s.wrist = FMath::Lerp(s.wrist, f.wrist, grip);
        s.pole = FMath::Lerp(s.pole, f.pole, grip);
        s.fingers = FMath::Lerp(s.fingers, f.fingers, grip);
        s.grip = f.grip * grip;
        if (on > .0)
        {
            s.performance = FMath::Lerp(s.performance, f.performance, on);
            const double source = on * f.performance / FMath::Max(1.e-7, s.performance);
            s.armTurn = FQuat::Slerp(s.armTurn, f.armTurn, source);
            s.elbowTurn = FQuat::Slerp(s.elbowTurn, f.elbowTurn, source);
            s.handTurn = FQuat::Slerp(s.handTurn, f.handTurn, source);
            s.thighTurn = FQuat::Slerp(s.thighTurn, f.thighTurn, source);
            s.shinTurn = FQuat::Slerp(s.shinTurn, f.shinTurn, source);
        }
        // Guide the free fingertips around the outside of the skirt
        // while the broom separates, with no offset at either endpoint.
        if (mode == Travel::Leap)
            s.wrist.Y += (i ? .065 : -.069) * smooth(.964, .529, grip) * smooth(.0, .31, grip);
        s.gripFrame = f.gripFrame;
        s.offer = FMath::Lerp(s.offer, f.offer, grip);
        s.collar = FMath::Lerp(s.collar, f.collar, grip);
        s.curl = FMath::Lerp(s.curl, f.curl, grip);
        s.articulation = FMath::Lerp(s.articulation, f.articulation, grip);
        // As the glove closes on the leather, release the camera
        // constraints and let the fitted contact pose take over.
        for (int d = 0; d < 6; ++d)
            s.captured[d] = FMath::Lerp(s.captured[d] * (pip.pawGame && i ? 1. : 1. - pet), f.captured[d], grip);
        if (grip > .5)
            s.fingerPhase = f.fingerPhase;
        s.spread = FMath::Lerp(s.spread, f.spread, grip);
        const double sign = i ? 1. : -1.;
        // The filmed actor wears narrow sleeves. Keep the timing and
        // allow the wrists to skim out around Lark's much fuller cuffs
        // and skirt. Sample the glove down to its curled fingertips.
        const double support = (1. - grip) * (1. - pet) * (1. - brace) *
                               smooth(.447, .811, p.trunk.RotateVector(Z).Z) * (1. - rolling());
        if (support > .0)
        {
            const V wrist = s.wrist - p.seat;
            const double low = smooth(.192, .019, wrist.Z);
            const double fall = smooth(.027, -.69, s.fingers.Z);
            const double free = low * fall * support;
            const double fingerSide = sign * s.fingers.Y;
            s.fingers.Y += sign * free * FMath::Max(.0, .238 - fingerSide) * (1. - s.performance);
            s.pole.Y += .289 * sign * free * (1. - s.performance);
            V direction = s.fingers.GetSafeNormal(1.e-12, -Z);
            // The free hand passes a raised thigh once per stride.
            // Open the elbow only while the hand is beside the skirt.
            const double sprint = (mode == Travel::Walking || (mode == Travel::Mount && boardingStyle == Boarding::RunningVault))
                                      ? strideMix() * s.performance : .0;
            double delta = .0;
            for (double length : {.0, .073, .16, .192})
            {
                V at = wrist + length * direction;
                const double height = smooth(.14, -.328, at.Z);
                // Her last running step pulls the hem out briefly
                // as the foot plants. Let the hands float over it.
                double clearance = .286 + .121 * height;
                if (mode == Travel::Walking || mode == Travel::Runout)
                    clearance += .046 * smooth(.71, 2.12, walk) * smooth(4.8, 2.84, walk);
                clearance = FMath::Lerp(clearance, .221 + .048 * height + .041 * sprint, s.performance);
                clearance -= .868 * FMath::Square(at.X + .023);
                delta = FMath::Max(delta, smooth(.213, .063, at.Z) * (clearance - sign * at.Y));
            }
            if (s.performance > .0)
            {
                // The embroidered cuff is wider than the gloved hand.
                // Trace its passage across the hip, with room for both
                // the jacket and the gathered lining between them.
                const double gap = .286 + .028 * sprint - 2.91 * FMath::Square(wrist.X - .018) -
                                   2.4 * FMath::Square(wrist.Z + .021) - sign * wrist.Y;
                const double lift = FMath::Max(delta, FMath::Max(.0, gap) * smooth(.0, .842, s.performance));
                // Let the shoulder follow a fraction of the deflection.
                // This keeps the elbow from snapping to full extension.
                s.collar.Y += sign * lift * .208 * s.performance * support;
                delta = lift;
            }
            s.wrist.Y += sign * FMath::Min(.147, delta) * support;
            if (i && mode == Travel::Walking && brushing > .0)
            {
                // Walking can interrupt a brush mid-stroke. Both
                // endpoints are clear, but the shortest path between
                // them can run through the buckle on her chest.
                const V chest = v.rider.chest(p, v.rider.centre);
                V at = p.trunk.UnrotateVector(s.wrist - chest);
                double across = smooth(.282, .167, fabs(at.Y));
                double raised = smooth(.036, .193, at.Z) * smooth(.522, .415, at.Z);
                double lift = FMath::Clamp(.232 - at.X, .0, .132) * raised * across;
                s.wrist += p.trunk.RotateVector(X) * lift;

                // Round the flared skirt as she drops her arm.
                const double skirt = sign * .020 * smooth(.0, .683, brushing) * smooth(.119, -.026, wrist.Z) *
                                     smooth(.05, .214, wrist.X);
                s.wrist.Y += skirt;
                s.collar.Y += skirt * .23;
            }
            if (mode == Travel::Rise)
            {
                // On a cross-slope the uphill knee can still be
                // level with the belt after the torso is upright.
                // Carry the thumb around the raised fold.
                const double high = smooth(-.272, -.065, s.knee.Z - p.seat.Z);
                double over = high * smooth(.226, .093, wrist.Z) * smooth(.396, .284, sign * wrist.Y);
                over *= smooth(.42, .66, progress) * smooth(.939, .774, progress);
                s.wrist += V(.0, sign * .041, .018) * over;
                const double settleHand = smooth(.57, .807, progress) * smooth(.997, .89, progress);
                s.wrist += V(.0, sign * .074, .015) * settleHand * smooth(.279, .146, wrist.Z);
            }
        }
        if (mode == Travel::Leap && separate)
        {
            // Let the heel clear the flared cantle when it drops
            // quickly between the calves at the start of a spill.
            s.ankle.Y += sign * .012 * smooth(.005, .041, age) * smooth(.102, .057, age);
        }
        const V kneeGuide = s.knee;
        // Once weight moves off the floor hand, the leading boot is the
        // pivot. Give its world target priority over the filmed knee guide
        // before the back leg comes through, especially on a cross slope.
        const bool leading = i == int(rag.rise.otherSide);
        // A late entry starts with the leading foot already forward.
        // From the low, two-palmed catch there is still a full step to
        // make. Keep guiding that knee as it passes outside the jacket.
        double late = .0;
        if (leading && mode == Travel::Rise)
        {
            const V rear = rag.ball[Spill::FootL + 1 - i].p;
            const double overhang = rear.Z - footHeight(v, rear);
            // Even on an early catch, a heel dangling off a shelf cannot
            // carry the step. The other boot has to take the weight.
            late = FMath::Max(smooth(.0, 16., rag.rise.first - (rag.rise.kneeling ? 50. : 58.)),
                              smooth(.51, .725, overhang));
        }
        const double carried = smooth(.929, .741, progress);
        const double release = FMath::Lerp(carried, smooth(.693, .508, progress), late);
        const double folding =
            mode == Travel::Rise ? smooth(.019, .281, age / rag.rise.match) * release : .0;
        // A boot cannot pass through its own hip. When the heel tucks
        // under her on a bank, open the folded leg in the tangent plane
        // so the next ground projection cannot collapse the knee again.
        if (mode == Travel::Rise || mode == Travel::Tumble)
        {
            const auto &legBones = v.rider.limb[i];
            const V hipAt = p.seat + p.pelvis.RotateVector(v.rider.rest(legBones.hip) - v.rider.saddle);
            // The lower leg can cross the midline on a side roll, but
            // it cannot follow a rolling shoulder all the way over the
            // opposite thigh. Keep its swing inside the hip socket and
            // feed any excess into the tip of the arc, preserving reach.
            if (mode == Travel::Tumble && reboundFreedom(*this) > .0)
            {
                const double loose = reboundFreedom(*this);
                auto limitSwing = [&](V &point, double stop, double give) {
                    V bend = p.pelvis.UnrotateVector(point - hipAt);
                    const double delta = -sign * bend.Y - stop;
                    if (delta <= .0)
                        return;
                    const double side = stop + give * (1. - exp(-delta / give));
                    const double extra = bend.Y * bend.Y - side * side;
                    bend.Y = -sign * side;
                    if (bend.Z < .0)
                        bend.Z = FMath::Lerp(bend.Z, -sqrt(bend.Z * bend.Z + extra),
                                             smooth(.0, -.118, bend.Z));
                    point = FMath::Lerp(point, hipAt + p.pelvis.RotateVector(bend), loose);
                };
                limitSwing(s.ankle, .154, .098);
                limitSwing(s.knee, .089, .067);
            }
            const V anklePoint = world.TransformPosition(s.ankle * 100.) * .01;
            const V normal = world.InverseTransformVectorNoScale(
                deck ? Z : v.door.footNormal(v, anklePoint.X, anklePoint.Y, .162));
            const V inward = s.ankle - hipAt;
            const V outward = p.pelvis.RotateVector({-.433, sign * .692, -.791});
            const double opening = smooth(.344, .16, inward.Size());
            if (opening > .0)
            {
                const V aim = inward + outward * (.179 * opening);
                const V along = aim - normal * (normal | aim);
                const double distance = FMath::Max(.243, inward.Size());
                const double height = FMath::Clamp(normal | aim, -.91 * distance, .91 * distance);
                const double gap = (anklePoint.Z - footHeight(v, anklePoint)) * FMath::Max(.61, normal.Z);
                const double y = FMath::Clamp(FMath::Max(height, (inward | normal) + .079 - gap), -.97 * distance,
                                              .97 * distance);
                const V around =
                    along.GetSafeNormal(1.e-9, Y * sign) * sqrt(FMath::Max(0., distance * distance - y * y));
                s.ankle = hipAt + y * normal + around;
            }
        }
        v.rider.plant(p, i);
        // An abrupt uphill contact can fold a foot down before
        // the pommel has passed. Tuck this foot along its crossing
        // arc, releasing it again as the shaft leaves the boot.
        if ((tumbling || leaving) && separate && age + vaultTime < .181)
        {
            const V seat = world.InverseTransformPosition(v.pilot->GetComponentLocation()) * .01;
            // Measure the upturned grip in rider coordinates too.
            // A bank can lift its forward end above the seat itself.
            const V shaft = world.InverseTransformVectorNoScale(v.pilot->GetForwardVector());
            const double rise = collision.hit ? .372 * FMath::Max(.0, shaft.Z) : .0;
            double crossing = smooth(.012, .174, fabs(seat.Y)) * smooth(.247, .105, fabs(seat.Y - s.ankle.Y));
            if (leaving)
            {
                // On an uphill exit the ground can lift the whole
                // saddle back up before the rider touches down. Lead
                // the crossing with the near toe and hold the tuck
                // until the flared back of the saddle has passed.
                const double phase = age / swingTime();
                const double near = seat.Y * sign;
                const double timing = smooth(.164, .288, phase) * smooth(.839, .574, phase);
                const double raised = seat.Z + seatDrop(phase) + rise;
                crossing = timing * smooth(.0, .064, near) * smooth(.407, .163, fabs(near - sign * s.ankle.Y)) *
                           smooth(.001, .108, raised);
            }
            if (crossing > .0)
            {
                double low = s.ankle.Z;
                for (V sample : Sole)
                    low = FMath::Min(low, s.ankle.Z + s.shoe.RotateVector(sample).Z);
                const double limit = .207 + .059 * smooth(.232, .43, shaft.Z);
                double lift = FMath::Clamp(seat.Z + rise + .122 - low, .0, limit);
                s.ankle.Z += crossing * lift;
                v.rider.plant(p, i);
            }
        }
        // A turned-out toe can hit an up-slope even when the ankle
        // cleared it. Re-solve against the sole and the welt. Share any
        // remaining correction with the boot's pitch during a tumble.
        V up = world.InverseTransformVectorNoScale(Z);
        const double resting = restingWeight(*this);
        // Bound the angular motion as well as the ankle centre. A
        // sudden twist about a nearly vertical shin changes the low
        // corner of the welt by the length of the whole boot.
        const bool spill = mode == Travel::Tumble || mode == Travel::Rise;
        if (spill)
            settleOverhang(v, p, i, world, resting);
        if (spill && rag.fitted[i] && dt > .0)
        {
            const FQuat last = world.GetRotation().Inverse() * rag.bootTurn[i];
            const double sweep = last.AngularDistance(s.shoe);
            const double limit = dt * (mode == Travel::Rise ? 11.68 : FMath::Lerp(21.7, 11.1, resting));
            if (sweep > limit)
                s.shoe = FQuat::Slerp(last, s.shoe, limit / sweep);
        }
        if (resting > .0)
        {
            const V anchor = world.TransformPosition(100. * s.ankle) * .01;
            const V slope = deck ? Z : v.door.footNormal(v, anchor.X, anchor.Y, .141);
            const V normal = world.InverseTransformVectorNoScale(slope);
            const double height = (anchor.Z - footHeight(v, anchor)) * slope.Z;
            double radius = .061;
            for (V pt : Sole)
                radius = FMath::Max(radius, .004 - (normal | s.shoe.RotateVector(pt)));
            const double drop = FMath::Clamp(height - radius, .0, .131) * smooth(.376, .202, height);
            if (drop > .0)
            {
                s.ankle -= normal * (drop * resting);
                v.rider.plant(p, i);
            }
        }
        for (int iteration = 0; iteration < 6; ++iteration)
        {
            double raise = 0.;
            V contactPoint = V::ZeroVector;
            for (V at : Sole)
            {
                V point = world.TransformPosition(100. * (s.ankle + s.shoe.RotateVector(at))) * .01;
                const double overlap = footHeight(v, point) - point.Z + .0016;
                if (overlap > raise)
                {
                    raise = overlap;
                    contactPoint = point;
                }
            }
            if ((mode == Travel::Tumble || mode == Travel::Rise) && iteration < 4)
            {
                // When a boot turns over, the buckle or the rolled cuff
                // can be lower than the sole.
                const V ankleWorld = world.TransformPosition(s.ankle * 100.) * .01;
                const double ankleGap = ankleWorld.Z - footHeight(v, ankleWorld);
                if (ankleGap < .179)
                {
                    const V slope = deck ? Z : v.door.footNormal(v, ankleWorld.X, ankleWorld.Y, .082);
                    raise = FMath::Max(raise, (.082 - .022 * resting) / FMath::Max(.63, slope.Z) - ankleGap);
                }
                for (double fraction : {.236, .414, .543})
                {
                    const V point = world.TransformPosition(FMath::Lerp(s.knee, s.ankle, fraction) * 100.) * .01;
                    double low = point.Z - footHeight(v, point);
                    if (low < .134)
                    {
                        const V slope = deck ? Z : v.door.footNormal(v, point.X, point.Y, .126);
                        const double clearance = .097 / FMath::Max(.612, slope.Z);
                        raise = FMath::Max(raise, FMath::Min(.032, 1.18 * (clearance - low)));
                    }
                }
            }
            // Preserve room for the shin as the heel lifts, even
            // when the bank is rising almost along the leg.
            const V before = s.ankle;
            if (collision.hit && mode == Travel::Leap && raise > .0)
            {
                const V n = footNormal(v, contactPoint.X, contactPoint.Y, .112);
                const V push = world.InverseTransformVectorNoScale(n) * FMath::Min(.26, raise * n.Z);
                s.ankle += FMath::Lerp(push, up * FMath::Min(.184, raise), smooth(.53, .816, n.Z));
            }
            else
                s.ankle += up * FMath::Max(.0, raise);
            if (mode == Travel::Rise && iteration < 4)
            {
                const auto &bones = v.rider.limb[i];
                const V hipAt = p.seat + p.pelvis.RotateVector(v.rider.rest(bones.hip) - v.rider.saddle);
                const V deltaFoot = s.ankle - hipAt;
                const double clearance = .231 - deltaFoot.Size();
                if (clearance > .0)
                {
                    const V slide = p.pelvis.RotateVector(V(-.49, sign * .518, -.42));
                    const V towards = (deltaFoot + slide * .124).GetSafeNormal(1.e-9, -up);
                    V out = towards - up * (up | towards);
                    s.ankle += out.GetSafeNormal(1.e-9, Y * sign) * clearance;
                }
            }
            if (V::DistSquared(before, s.ankle) < 1.6e-9)
                break;
            v.rider.plant(p, i);
        }
        // Preserve the last actual contact while trying a foot-first
        // plant. The knee has priority during the weight transfer.
        V lastKnee = rag.kneeContact[i], lastAnkle = rag.bootContact[i];
        if (mode == Travel::Rise || mode == Travel::Tumble)
        {
            const V old = s.ankle;
            s.ankle = sweepEnd(*this, world, s.ankle, rag.bootContact[i], dt, 3.52);
            // Folding the knee can move a toe onto the next terrain
            // triangle even when no velocity limiting was necessary.
            // Re-test its actual corners after both operations.
            for (int attempt = 0; attempt < 4; ++attempt)
            {
                const V point = world.TransformPosition(100. * s.ankle) * .01;
                double raise = .0;
                for (V corner : Sole)
                {
                    const V at = point + world.TransformVectorNoScale(s.shoe.RotateVector(corner));
                    raise = FMath::Max(raise, footHeight(v, at) + .0016 - at.Z);
                }
                if (raise < .00004 && (attempt || V::DistSquared(old, s.ankle) <= 1.e-9))
                    break;
                s.ankle += raise * up;
                v.rider.plant(p, i);
            }
            rag.bootContact[i] = world.TransformPosition(100. * s.ankle) * .01;
        }
        if (pet > .0 && !i)
        {
            // Rest the open hand on the knee rather than sinking
            // curled fingertips into the boot below it.
            V braceAt = s.knee + V(-.043, -.031, .126);
            s.brace = pet;
            s.palmUp = V(.35, -.16, .922).GetSafeNormal();
            s.fingers = FMath::Lerp(s.fingers, V(.922, -.096, -.358), pet);
            s.curl = FMath::Lerp(s.curl, .172, pet);
            s.wrist = FMath::Lerp(s.wrist, braceAt, pet);
        }
        if (pet > .0)
        {
            // Clear the edge of the skirt with the forearm before
            // turning the palm down on the folded knee. Reverse the
            // same arc on an interrupted stroke, even mid-stride.
            double around = smooth(.002, .278, pet) * smooth(.831, .401, pet);
            s.wrist += around * (i ? V(.067, .097, .068) : V(.095, -.078, .128));
            s.fingers.X += .38 * around;
            s.pole.Y += sign * .342 * around;
        }
        if (mode == Travel::Walking && walk > 1.65 && s.performance > .0)
        {
            // On a steep climb the raised knee can pass the centre
            // seam. Keep the captured bend but rotate its plane around
            // the planted hip-to-ankle line to stay on the same side.
            const V hip = p.seat + p.pelvis.RotateVector(v.rider.rest(v.rider.limb[i].hip) - v.rider.saddle);
            const double high = smooth(-.227, -.128, s.knee.Z - hip.Z);
            const double reach = (.046 - sign * (s.knee.Y - p.seat.Y)) * high * strideMix();
            if (reach > .0)
            {
                const V axis = (s.ankle - hip).GetSafeNormal(1.e-9, -Z);
                const V centre = hip + axis * ((s.knee - hip) | axis);
                const V radial = s.knee - centre;
                const V tangent = (Y - axis * axis.Y) * sign;
                s.knee = centre + (radial + tangent * reach).GetSafeNormal(1.e-12, X) * radial.Size();
            }
        }
        if (mode == Travel::Tumble || mode == Travel::Rise)
        {
            const double continuity = tumbling ? smooth(.157, .41, age) * (1. - reboundFreedom(*this))
                                               : smooth(.959, .827, progress);
            sleeve(v.rider, p, i);
            bracePalm(v, p, i, world, continuity, dt);
            // Guide a bent knee around a ledge while getting up.
            // Revolving about the hip/ankle line preserves length
            // and does not disturb the planted foot.
            const V hipAt = p.seat + p.pelvis.RotateVector(v.rider.rest(v.rider.limb[i].hip) - v.rider.saddle);
            const V axis = (s.ankle - hipAt).GetSafeNormal(1.e-9, -Z);
            const V centre = hipAt + axis * ((s.knee - hipAt) | axis);
            if (mode == Travel::Rise)
            {
                // A knee lowered onto a bank can turn through the
                // opposite strap as the foot plants. Rotate the knee
                // away from the ribs around the fixed hip/boot axis.
                const auto &rig = v.rider;
                const V lowerRib = rig.chest(p, rig.spine[1]);
                const V chest = rig.chest(p, rig.spine[2]);
                const V outward = p.trunk.RotateVector(sign * Y);
                for (int k = 0; k < 3; ++k)
                {
                    const double t = sat(((s.knee - lowerRib) | (chest - lowerRib)) /
                                         FMath::Max(.0001, (chest - lowerRib).SizeSquared()));
                    const V spineAt = FMath::Lerp(lowerRib, chest, t);
                    const V offset = s.knee - spineAt;
                    const double deficit = .278 - offset.Size();
                    if (deficit <= .0)
                        break;
                    const V steer = (offset + outward * .163).GetSafeNormal(1.e-9, outward);
                    V direction = s.knee - centre;
                    V projected = steer - axis * (steer | axis);
                    const V pointAway = direction + projected * FMath::Min(.129, deficit * 1.73);
                    s.knee =
                        centre + pointAway.GetSafeNormal(1.e-9, direction.GetSafeNormal()) * direction.Size();
                }
            }
            // When a hanging leg folds over a lip the knee guide must
            // stay on the front of the thigh even as the old bend plane
            // passes through vertical. Carry the pole around the outside.
            if (tumbling && reboundFreedom(*this) > .0)
            {
                const V ahead = p.pelvis.RotateVector(X);
                const V outer = p.pelvis.RotateVector(sign * Y);
                const V aim = s.knee - centre;
                const double back = smooth(-.102, -.189, (s.knee - hipAt) | ahead);
                const double inner = smooth(-.116, -.219, (s.knee - hipAt) | outer);
                const double turn = FMath::Max(back, inner);
                if (turn > .0)
                {
                    const V bias = ahead * (.681 * back + .262 * inner) + outer * (.354 * back + .487 * inner);
                    // Only steer tangentially. Adding the entire bias can
                    // invert the bend plane if the thigh faces downhill.
                    const V from = aim.GetSafeNormal();
                    const V tangent = axis ^ from;
                    const double steer = .298 * tanh((bias | tangent) * 4.18) * reboundFreedom(*this);
                    s.knee = centre + aim * cos(steer) + tangent * (aim.Size() * sin(steer));
                }
            }
            const double radius = V::Dist(s.knee, centre);
            V pole = (s.knee - centre).GetSafeNormal(1.e-10, X);
            s.knee = centre + radius * bendArc(v, world, centre, axis, pole, radius, .092, rag.kneeContact[i],
                                               continuity, dt);
            for (int turn = 0; turn < 3; ++turn)
            {
                V point = world.TransformPosition(s.knee * 100.) * .01;
                V normal = deck ? Z : v.door.footNormal(v, point.X, point.Y, .096);
                double gap = (point.Z - footHeight(v, point)) * normal.Z;
                if (gap >= .092)
                    break;
                V local = world.InverseTransformVectorNoScale(normal);
                V aim = local - axis * (axis | local);
                double reach = aim.Size() * V::Dist(s.knee, centre);
                if (reach < .001)
                    break;
                V towards = aim.GetSafeNormal();
                V from = (s.knee - centre).GetSafeNormal();
                double dot = from | towards;
                double cosine = FMath::Clamp(dot + (.092 - gap) / reach, -1., 1.);
                V other = (from - dot * towards).GetSafeNormal(1.e-10, axis ^ towards);
                s.knee =
                    centre + V::Dist(centre, s.knee) * (towards * cosine + other * sqrt(1. - cosine * cosine));
            }
            if (folding > .0)
            {
                rag.kneeContact[i] = lastKnee;
                rag.bootContact[i] = lastAnkle;
                foldOnBank(v, world, p, i, kneeGuide, folding, dt);
                rag.bootContact[i] = world.TransformPosition(100. * s.ankle) * .01;
            }
            const double relaxed = resting * smooth(2.16, .78, rag.movement);
            guideFold(v, p, i, world);
            if (tumbling && collision.hit && age > .314 && rag.fitted[i] && dt > .0)
            {
                const auto &rig = v.rider;
                const V spine = (rig.rest(rig.spine[2]) - rig.rest(rig.centre)).GetSafeNormal(1.e-9, Z);
                followKnee(v, s, hipAt, rag.kneeOffset[i], p.trunk.RotateVector(spine), world, dt);
            }
            lowerHeel(v, s, world, relaxed);
            freeHeel(v, s, world, relaxed);
            // After the ankle clears an overhang, ease the last
            // correction into the plant instead of snapping to a
            // different point on the knee arc in a single frame.
            if (collision.hit && mode == Travel::Rise && dt > .0)
            {
                const V at = world.TransformPosition(s.ankle * 100.) * .01;
                if (V::DistSquared(at, lastAnkle) > FMath::Square(4.17 * dt))
                {
                    s.ankle = sweepEnd(*this, world, s.ankle, lastAnkle, dt, 5.54);
                    const V turn = world.GetRotation().UnrotateVector(Z);
                    double raise = .0;
                    for (V point : Sole)
                    {
                        const V toe = lastAnkle + world.GetRotation().RotateVector(s.shoe.RotateVector(point));
                        raise = FMath::Max(raise, footHeight(v, toe) + .004 - toe.Z);
                    }
                    s.ankle += turn * raise;
                    v.rider.plant(p, i);
                }
            }
            rag.bootContact[i] = world.TransformPosition(100. * s.ankle) * .01;
            rag.kneeContact[i] = world.TransformPosition(s.knee * 100.) * .01;
            rag.kneeOffset[i] = world.TransformVectorNoScale(s.knee - .5 * (hipAt + s.ankle));
        }
        auto &leg = v.legs[i];
        leg.hip = p.seat + p.pelvis.RotateVector(v.rider.rest(v.rider.limb[i].hip) - v.rider.saddle);
        leg.knee = s.knee;
        leg.ankle = s.ankle;
        leg.shoe = s.shoe;
        if (mode == Travel::Walking)
            balance.sample(i, world.TransformPosition(100. * s.ankle) * .01, world.GetRotation() * s.shoe, dt);
        else
            balance.boot[i].ready = false;
        if (spill)
        {
            rag.bootTurn[i] = world.GetRotation() * s.shoe;
            rag.fitted[i] = true;
        }
    }
    if (pet > .0)
        Fur::stroke(v.rider, pip, p, world, pet);
    if (mode == Travel::Rise)
        recall(v, p);
    body = p;
}

void Doorstep::footprints(FValley &v, double dt)
{
    // Model space heel and toe samples follow the actual ankle solution.
    // Their 3D separation from each surface controls the contact shadow
    // so it softens and vanishes as a foot lifts or the broom takes off.
    const FTransform pose = frame(v);
    const V empty(0., 0., -2400.);
    auto shoe = [&](int i) -> V {
        if (!v.pilot->IsVisible())
            return empty;
        const auto &leg = v.legs[i];
        return pose.TransformPosition(100. * (leg.ankle + leg.shoe.RotateVector({.029, 0., -.111}))) * .01;
    };
    int npc = orders.closest(v, 22.);
    V shoeL = empty, shoeR = empty;
    if (npc >= 0)
    {
        const auto &post = npc == PostalRound::PostOffice ? v.keeper : v.homes.posts[npc];
        FQuat rotation = post.facing.Quaternion() * FQuat(Z, UE_PI);
        auto guest = [&](int i) {
            V at = post.person.rest(post.person.limb[i].ankle) + X * .031;
            at.Z = .025;
            return post.feet + rotation.RotateVector(at);
        };
        shoeL = guest(0);
        shoeR = guest(1);
    }
    auto color = [](V at) { return C(at.X, at.Y, at.Z, 1.f); };
    V left = shoe(0), right = shoe(1);
    for (auto name : {TEXT("Foundry"), TEXT("Ground"), TEXT("Causeway"), TEXT("Firn")})
    {
        auto *material = CastChecked<UMaterialInstanceDynamic>(v.material(name));
        material->SetVectorParameterValue(TEXT("BootL"), color(left));
        material->SetVectorParameterValue(TEXT("BootR"), color(right));
        material->SetVectorParameterValue(TEXT("Paws"), color(orders.active ? pip.pos : empty));
        material->SetVectorParameterValue(TEXT("HostL"), color(shoeL));
        material->SetVectorParameterValue(TEXT("HostR"), color(shoeR));
    }

    // Part the meadow around a landing without harvesting it. A loose
    // broom presses down a second patch until the rider picks it up.
    V pivot(v.pos.X, v.pos.Y, footHeight(v, v.pos));
    double fallen = mode == Travel::Tumble ? 1.
                    : mode == Travel::Rise ? smooth(.92, .15, age / rag.rise.duration)
                                           : 0.;
    double strength = deck || flying() ? 0. : mode == Travel::Leap ? smooth(1.7, .91, v.altitude) : 1. - riding();
    V goal(strength * (.976 + .732 * fallen), 0., 0.);
    V handle = broom - facing.Vector() * .338;
    if (!deck && !flying())
        goal.Y = smooth(1.31, .221, handle.Z - footHeight(v, handle));
    goal.Z = !flying() && !deck ? .573 * (1. - pip.boarding) : 0.;
    V prior = pressure;
    pressure = FMath::Lerp(pressure, goal, follow(goal.X > pressure.X ? 18.41 : 7.6, dt));
    if (pressure.SizeSquared() < .000004)
        pressure = V::ZeroVector;
    if (prior.IsZero() && pressure.IsZero())
        return;
    for (auto *grass : {v.flowerWind, v.grassWind})
    {
        grass->SetVectorParameterValue(TEXT("OldUnderfoot"), color(prior));
        grass->SetVectorParameterValue(TEXT("Underfoot"), color(pressure));
        grass->SetVectorParameterValue(TEXT("OldWalker"), color(lastPivot));
        grass->SetVectorParameterValue(TEXT("Walker"), color(pivot));
        grass->SetVectorParameterValue(TEXT("OldHandle"), color(lastHandle));
        grass->SetVectorParameterValue(TEXT("Handle"), color(handle));
        grass->SetVectorParameterValue(TEXT("OldKitten"), grass->K2_GetVectorParameterValue(TEXT("Kitten")));
        grass->SetVectorParameterValue(TEXT("Kitten"), color(pip.pos));
    }
    lastPivot = pivot;
    lastHandle = handle;
}
