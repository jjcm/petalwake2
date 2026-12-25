#include "Hem.h"
#include "Livery.h"
#include "Pleats.h"

using namespace Spring;

namespace
{
V limit(V vector, double cap)
{
    return vector * FMath::Min(1., cap * FMath::InvSqrt(FMath::Max(1.e-12, vector.SizeSquared())));
}

void stretchEdge(V &a, V &b, double length, double tension, bool pinned)
{
    V delta = b - a;
    // Allow small gathers across the bias. A taut seam resists elongation.
    double strain = 1. - length * FMath::InvSqrt(FMath::Max(.000001, delta.SizeSquared()));
    V force = delta * (tension * FMath::Max(-.43, strain) * (strain < 0 ? .57 : 1.));
    b -= force * (pinned ? 1. : .53);
    if (!pinned)
        a += force * .47;
}

void clearKnee(V &point, V hip, V knee, V outside, double padding)
{
    V segment = knee - hip;
    double t = sat(((point - hip) | segment) / FMath::Max(.001, segment.SizeSquared()));
    V axis = hip + segment * t;
    V radius = point - axis;
    double reach = .118 - .035 * t + padding * (1. - .57 * t);
    if (radius.SizeSquared() >= FMath::Square(reach + .021))
        return;
    // The front edges must pass over the outside of the thigh. Avoid
    // pinching in between the legs when the rider unfolds onto her feet.
    // Fade the directional part of the contact over the last two cm.
    // Switching it on at the hard radius can invert the adjacent tuck.
    const double nearLeg = smooth(reach + .021, reach - .012, radius.Size());
    radius += outside * (nearLeg * FMath::Max(0., .026 * smooth(0., .109, t) - (outside | radius)));
    point =
        axis + (radius.SizeSquared() < reach * reach ? reach * radius.GetSafeNormal(1.e-12, outside) : radius);
}

// When she brushes a fold on the way past it, press a shallow dent
// into the lining. The pads are the last five joints, including the
// terminal joints inherited from the animated fingers. Project along
// the side seam so a fast hand can't flip the cloth outside her arm.
struct GlovePress
{
    V pads[5], side;
    V cuff[3];
    double strength, fitted;
    void place(const PlayerRig &actor, int hand, const Posture &body, double free)
    {
        side = body.pelvis.RotateVector(hand ? Y : -Y);
        const V arm = actor.wristAt[hand] - body.seat;
        strength = free * smooth(.209, .276, arm | side) * smooth(.235, .119, arm | body.pelvis.RotateVector(Z));
        // The optical take carries the cuff much closer to the hip.
        // Let the hem yield under the glove instead of widening the
        // gait to suit a precomputed cone around the legs.
        fitted = body.side[hand].performance;
        if (fitted > .0)
        {
            V fore = actor.elbowAt[hand] - actor.wristAt[hand];
            cuff[0] = actor.wristAt[hand] + .369 * fore;
            cuff[1] = actor.wristAt[hand] + .171 * fore;
            cuff[2] = actor.wristAt[hand];
            strength = FMath::Max(strength, fitted * free);
            side = FMath::Lerp(side, hand ? Y : -Y, fitted).GetSafeNormal();
        }
        if (strength > 0.)
        {
            for (int j = 0; j < 5; ++j)
                pads[j] = actor.fingertip(hand, j);
            if (fitted > .0)
                cuff[2] = FMath::Lerp(cuff[2], pads[2], .312);
        }
    }
    void touch(V &p) const
    {
        if (strength <= .0 || V::DistSquared(pads[2], p) > .064 + .092 * fitted)
            return;
        double shift = .0;
        for (const V &tip : pads)
        {
            const V r = p - tip;
            double y = r | side;
            double spread = r.SizeSquared() - y * y;
            shift = FMath::Max(shift, .039 + y - 7.75 * spread);
        }
        if (fitted > .0)
        {
            double loaded = shift;
            for (int i = 0; i < 3; ++i)
            {
                V r = p - cuff[i];
                double y = r | side;
                double span = r.SizeSquared() - y * y;
                loaded = FMath::Max(loaded, (i == 2 ? .058 : .077) + y - 4.122 * span);
            }
            shift = FMath::Lerp(shift, loaded, fitted);
        }
        p -= side * (strength * FMath::Min(.043 + .016 * fitted, shift));
    }
};

void clearBoot(V &point, const Posture::Side &leg, V outside, V waist, double spill)
{
    // The cuff can ride all the way up to the back of the thigh as
    // a leg folds. A rounded, one-sided clearance over the heel lets
    // several neighbouring columns rise together before they touch
    // the ankle. It fades out when the belt is back above the knee.
    if (spill > .0 && V::DistSquared(point, leg.ankle) < .161)
    {
        V high = (waist - leg.ankle).GetSafeNormal(1.e-12, Z);
        V toHeel = point - leg.ankle;
        double rise = high | toHeel;
        double around = FMath::Max(.0, toHeel.SizeSquared() - rise * rise);
        double lift = .153 - 2.87 * around - rise;
        // When the knee crosses the hip on a rebound, the toes
        // can reach the lining before the shin or the heel does.
        // Cover the welt with a single smooth cap so neighbouring
        // pleats slide together instead of splitting around it.
        const V welt = leg.shoe.RotateVector(V(.144, .0, -.098));
        const double over = smooth(.029, .108, welt | high);
        if (over > .0)
        {
            const V toe = toHeel - welt;
            const double along = toe | high;
            const double span = FMath::Max(.0, toe.SizeSquared() - along * along);
            const double need = .102 - 4.24 * span - along;
            const double load = over * smooth(.0, .418, spill) * smooth(.281, .13, toe.Size());
            lift = FMath::Max(lift, need * load);
        }
        point += high * (smooth(.0, .392, spill) * smooth(.368, .189, toHeel.Size()) * FMath::Max(.0, lift));
    }
    V calf = leg.ankle - leg.knee;
    double along = sat(((point - leg.knee) | calf) / FMath::Max(.001, calf.SizeSquared()));
    V centre = leg.knee + calf * along;
    V radius = point - centre;
    // The turned-over top of the boot is thicker than the ankle.
    double size = .094 + .021 * smooth(.0, .256, along) * smooth(.842, .484, along) + spill * .015;
    // The heel projects well beyond the ankle capsule when she turns
    // the toe down to meet a steep slope. Round out the boot envelope
    // over its actual heel. Leave the rolled ankle to the lift above.
    if (along > .674 && radius.SizeSquared() < .048 && spill < .5)
    {
        const V heel = leg.shoe.RotateVector(V(-.042, .0, -.103));
        const double back = (radius | heel) / .1112;
        const double depth = smooth(.674, .959, along) * smooth(.015, .093, back) * smooth(.5, .0, spill);
        size += .071 * depth;
    }
    if (spill > 0. && along > .55 && radius.SizeSquared() < .053)
    {
        // In a roll a heel can come up under the loose edge. Let it
        // collect fabric towards the waist before it reaches the inside,
        // rather than choosing opposite sides of a fast moving boot.
        V rise = (waist - centre).GetSafeNormal(1.e-12, outside);
        double weight = spill * smooth(.55, .97, along) * smooth(.175, .094, radius.Size());
        radius += rise * (weight * FMath::Max(0., .066 - (radius | rise)));
        point = centre + radius;
    }
    if (radius.SizeSquared() < FMath::Square(size + .027))
    {
        // Contact with a swinging heel acts across the width of the
        // fold. Start lifting its neighbours before the heel reaches
        // the lining, or a single column can jump through the next.
        const double nearBoot = smooth(size + .027, size - .006, radius.Size());
        // On the rolled heel the up-slope clearance above has already
        // selected the side. A second lateral push in the opposite
        // direction would pin the hem against the advancing heel.
        double slope = 1. - smooth(.0, .613, spill) * smooth(.341, .799, along);
        radius += outside * (slope * nearBoot * FMath::Max(.0, .036 - (outside | radius)));
        point = centre + radius.GetSafeNormal(1.e-12, outside) * FMath::Max(radius.Size(), size);
    }
}
} // namespace

// A front-facing envelope keeps the cloth on the same side of
// each moving collider. A nearest-point projection alone can jump
// behind a paw when Pip drops into the brace. The parabolas enclose
// the ellipses and leave room for the spline between control nodes.
double RidingSkirt::Pillion::clearance(V p) const
{
    auto front = [&](V centre, double radius, double width, double height) {
        V d = p - centre;
        return centre.X + radius * (1. - .5 * (FMath::Square(d.Y / width) + FMath::Square(d.Z / height)));
    };
    V paw = pad + V(.151, 0., .067);
    double border = pad.X + .242 - 2.85 * FMath::Square(FMath::Max(0., fabs(p.Y - pad.Y) - .114)) -
                    3.17 * FMath::Square(p.Z - pad.Z);
    double reach = FMath::Max3(front(brow, .137, .114, .125), front(shoulder, .145, .128, .147),
                               front(paw, .102, .144, .133));
    return FMath::Min(-.415, FMath::Max(reach, border));
}

void RidingSkirt::step(const Posture &body, const PlayerRig &actor, const V (&hips)[2], const FQuat &orientation,
                       V air, V speed, double riding, double stride, double dt, double seconds, V ground,
                       V groundNormal, double rolling, const DrapeShell::Footing &floor, bool testing)
{
    static const bool reportCost = FParse::Param(FCommandLine::Get(), TEXT("SewReport"));
    static const bool simple = FParse::Param(FCommandLine::Get(), TEXT("PlainHem"));
    const bool inspect = reportCost && testing;
    const double start = inspect ? FPlatformTime::Seconds() : 0.;
    const float *weights = simple ? nullptr : NeDO::model();
    if (weights)
    {
        if (!pleats)
            pleats = MakeShared<PleatedSurface>();
        if (!sewn)
            pleats->memory = NeDO::Memory{};
        pleats->accepted = pleats->proposal = 0.;
        pleats->iterations = 0;
    }
    V down = orientation.UnrotateVector(-Z);
    V gust = orientation.UnrotateVector(air - speed);
    double flow = gust.Size();
    double draw = riding * smooth(3., 57., flow);
    V breeze = gust / sqrt(16. * 16. + gust.SizeSquared());
    V inertia = sewn ? limit(orientation.UnrotateVector((lastSpeed - speed) / dt), 57.) : V::ZeroVector;
    FQuat rotate = FQuat::Slerp(FQuat::Identity, orientation.Inverse() * basis, .62);
    lastSpeed = speed;
    basis = orientation;

    // Pin the small of the back to the spine and the sash to the hips.
    // Pleats are cut into the pattern at fixed positions. Nothing rotates
    // around the waist, even if the air changes direction abruptly.
    const V belt = body.seat + body.pelvis.RotateVector({-.011, .005, .087});
    const FQuat yoke = FQuat::Slerp(body.pelvis, body.trunk, .39);
    const double foldBack = (1. - riding) * smooth(.666, .342, (ground - body.seat) | down);
    V centre = belt + yoke.RotateVector({.01, 0., .033});
    const V upSkirt = yoke.RotateVector(Z);
    // During a forward roll the body can be momentarily vertical
    // with its feet well above the hillside or facing backwards.
    // Keep the open gores in the pelvis frame throughout the roll.
    // Blend back only once the courier is pushing off the ground.
    const double curled = smooth(.012, .221, rolling);
    double spill = FMath::Max(curled, (1. - riding) * smooth(.726, .126, upSkirt | groundNormal));
    // On rising the hem can be higher than the belt while the belt
    // itself already faces up the slope. Keep it in the thigh frame
    // until the knees unfold. Sitting or kneeling leaves the thighs
    // across the yoke and still opens the front in the normal way.
    const double legs = (hips[0] + hips[1] - body.side[0].knee - body.side[1].knee) | upSkirt;
    double lifted = smooth(.774, .489, (ground - body.seat) | down) * smooth(.916, .452, upSkirt | Z);
    spill = FMath::Max(spill, (1. - riding) * lifted * smooth(.201, .464, legs));
    // On a roll the skirt is draped over the back of the legs. Let the
    // two open edges slide around them onto the floor instead of trapping
    // fabric under the thighs. Follow the slope, including side impacts.
    // Open the yoke as the rider lowers onto a knee. Pull the cloth
    // back over the thigh while the kneecap is still approaching it.
    double kneel = smooth(.783, .442, (ground - body.seat) | down) * (1. - spill) * (1. - riding);
    GlovePress hand[2];
    const double free = smooth(.32, .0, riding) * smooth(.217, .0, spill) * smooth(.666, .205, kneel);
    for (int i = 0; i < 2; ++i)
        hand[i].place(actor, i, body, free);
    double prone = spill * smooth(.245, .816, -(yoke.RotateVector(X) | groundNormal));
    // When Lark is on her side the upper folds fall across the leg.
    // Compress only the upward part of the shape. In a tucked kneel
    // one leg can point straight across the other, so neither leg
    // alone can define the axis of the skirt.
    const double broadside = smooth(.46, .946, fabs(yoke.RotateVector(Y) | groundNormal));
    const double draped =
        spill * smooth(.476, .23, (body.seat - ground) | groundNormal) * FMath::Max(prone, broadside);
    V floorLocal = yoke.UnrotateVector(groundNormal);
    double rollout = FMath::Clamp(atan2(-floorLocal.Y, FMath::Max(.10, -floorLocal.X)), -.654, .654) * prone;
    // As she stands, the seam above the folded knee turns through
    // a much tighter arc than the waist. Transport the change of cut
    // along with the waistband. Preserve the free displacement and
    // velocity of each gather instead of throwing the hem at the heel.
    const double tuckLegs = FMath::Max(curled, (1. - riding) * smooth(.817, .482, (ground - body.seat) | down));
    V lastBelt = !sewn || !weights ? centre : pleats->priorBelt;
    FQuat shift = !sewn || !weights ? FQuat::Identity : yoke * pleats->priorFrame.Inverse();
    if (weights)
    {
        pleats->priorFrame = yoke;
        pleats->priorBelt = centre;
    }
    const FQuat drapeFrame = FQuat::Slerp(FQuat::Identity, yoke, spill);
    V hipSide = drapeFrame.RotateVector(Y);
    // At a run the lining rides up across both heels. Redirect the
    // length of the back panel into the air before the high step.
    // Taking up each fold separately as the heel strikes can squeeze
    // cloth through a neighbouring column on a fast stride.
    const double pace = (.692 * smooth(.958, 2.376, stride) + .308 * smooth(2.131, 4.229, stride)) *
                        (1. - riding) * (1. - spill) * (1. - kneel);
    // On a steep rise the high foot can pass through the open side
    // of the skirt just before it plants. Lift that side as a panel
    // with the knee, so the toe never has to drag one stitch through
    // its neighbours.
    double stepUp[2] = {};
    if (rolling > .0 && rolling < .393 && riding < .01)
        for (int i = 0; i < 2; ++i)
        {
            const auto &leg = body.side[i];
            const V limb = body.pelvis.UnrotateVector(leg.ankle - body.seat);
            const V knee = body.pelvis.UnrotateVector(leg.knee - body.seat);
            stepUp[i] = smooth(.0, .009, rolling) * smooth(.393, .145, rolling) *
                        smooth(.123, .208, fabs(limb.Y)) * smooth(-.443, -.325, limb.Z) *
                        smooth(.178, .279, knee.X);
        }
    V from[Across + 1];
    V outside[Across + 1];
    for (int j = 0; j <= Across; j++)
    {
        double u = double(j) / Across;
        double placket = .074 + kneel * .879 + riding * (.518 + .147 * draw) + .513 * spill + .408 * prone;
        double angle = placket + u * (UE_TWO_PI - 2. * placket);
        V root = belt + yoke.RotateVector(V(.01 + .083 * cos(angle), .119 * sin(angle), .033));
        double slit = .278 + .997 * kneel + .857 * riding + .599 * spill + .597 * prone;
        double endAngle = slit + u * (UE_TWO_PI - 2. * slit);
        double x = cos(endAngle), y = sin(endAngle);
        outside[j] = V(x, y, .0);
        double back = sat(-x);
        double flute = cos(u * UE_TWO_PI * 10.) + .38 * cos(u * UE_TWO_PI * 4.);
        // At speed the cut turns almost horizontal. Carry the gathers
        // through the thickness of the skirt rather than doubling back in
        // its plane near the two leading edges.
        double flatness = draw * (1. - smooth(.15, .9, back));
        double fluting = 1. - .916 * flatness;
        double radius = .298 + .025 * fluting * flute + .093 * riding;
        V edge = body.seat + V(x * radius - .037, y * radius, -.394 + .035 * x);
        edge += V(-.254 * back, y * .072, .176 * back) * foldBack;
        V saddle = body.seat + V(x * radius - .152 - .075 * back, y * radius * 1.08,
                                 -.328 + .27 * back * back + .019 * flute);
        edge = FMath::Lerp(edge, saddle, riding);
        if (spill > 0.)
            outside[j] = drapeFrame.RotateVector(outside[j]);
        V pattern = edge - root;
        // Unfurl free fabric into the stream without changing its length.
        V lengthwise = (pattern + draw * V(-.256, y * .029, .196 - .09 * back)).GetSafeNormal();
        if (pace > .0 && back > .0)
            lengthwise = FQuat(Y, .587 * pace * smooth(.017, .936, back)).RotateVector(lengthwise);
        double reach = FMath::Lerp(.487, .644, back);
        // Two narrow tapes, one either side of the centre back, take
        // up more cloth as Pip leans in. The side gores can still stream
        // either side of her. Release both tapes as the rider dismounts.
        double gather = passenger.gather * smooth(8.5, 1.1, fabs(j - .5 * Across));
        double tuck = gather * (.189 + .082 * passenger.pressure);
        for (int h = 0; h <= Down; h++)
        {
            auto &k = net[j][h];
            double w = double(h) / Down;
            double open = smooth(0., .52, w);
            // Below a standing hip, cut a straighter side seam
            // under the relaxed hand. Let the material bell out again
            // near the hem and as the knees lift into the saddle.
            double loose = (1. - riding) * (1. - spill) * (1. - kneel);
            double hipEase = .075 - loose * (.029 + .046 * smooth(.109, .468, w));
            V gusset = yoke.RotateVector(
                V((.055 - .009 * loose) * cos(angle) * (1. - .78 * spill), hipEase * sin(angle), -.017));
            V fold = gusset * (4. * w * (1. - w) * (1. - .748 * flatness)) +
                     V(.013 * x * fluting, (.019 - .009 * loose) * y * fluting, .009 * back + .007 * flatness) *
                         flute * open;
            // A split yoke opens above the two thighs as she sits. Leave
            // room for the convex profile of the hips before wind loads it.
            double outsideHip = 1. - smooth(.008, .431, FMath::Min(u, 1. - u));
            double ease =
                riding * (.232 + .768 * draw) * outsideHip * smooth(0., .222, w) * smooth(.678, .166, w);
            fold += ease * V(.046 * cos(angle), .051 * sin(angle), .042);
            // Allow for the upper thigh swinging the full width of
            // the hip as the other boot leaves the ground at a run.
            const double room = pace * smooth(.0, .124, w) * smooth(.416, .177, w);
            fold += yoke.RotateVector(V(.005 * cos(angle), .01 * sin(angle), .0)) * room;
            double front = FMath::Square(1. - sat(FMath::Min(u, 1. - u) / .257));
            double lapel = front * riding * (.119 + .881 * draw) * smooth(0., .279, w) * smooth(.979, .452, w);
            fold += lapel * V(.047, y > 0. ? .031 : -.031, -.018);
            const V previousCut = sewn ? k.drape : V::ZeroVector;
            k.drape = root + w * lengthwise * reach + fold;
            if (gather > 0.)
            {
                k.drape.X += w * (tuck + .013 * flute * gather);
                k.drape.Y += gather * w * .043 * sin((.5 - u) * 14.);
                k.drape.Z += gather * .041 * sin(UE_PI * w);
            }
            if (spill > 0.)
            {
                // The lining follows the rolling waist. The tucks and the
                // two sides of the slit stay in the same material frame.
                double a = FMath::Lerp(angle, endAngle + rollout, w);
                double flare = 1. - FMath::Square(1. - w);
                double r = .083 + flare * (.134 + .014 * flute);
                double b = .119 + flare * (.193 + .017 * flute);
                // Axial length taken up in the folds increases rapidly
                // while the lower leg is tucked under the body.
                double close =
                    smooth(.659, .412,
                           FMath::Min(V::Dist(body.side[0].ankle, centre), V::Dist(body.side[1].ankle, centre)));
                V local(r * cos(a), b * sin(a), -w * (.352 + .043 * back - .061 * close));
                V rolled = centre + yoke.RotateVector(local);
                if (draped > .0)
                {
                    const double high = (rolled - centre) | groundNormal;
                    const double pad = .099 + .016 * broadside;
                    double gatherDown = FMath::Max(.0, high - pad);
                    rolled -= groundNormal * (gatherDown * .836 * draped * smooth(.04, .959, w));
                }
                k.drape = FMath::Lerp(k.drape, rolled, spill);
            }
            const double turnUp = stepUp[j < Across / 2 ? 1 : 0] * smooth(27., 7., FMath::Min(j, Across - j));
            k.drape += turnUp * smooth(.0, .943, w) * (upSkirt * .157 - yoke.RotateVector(X) * .069);
            // At the back of the waist the highest part of the pleat
            // follows the seat, including when a stride or a roll pulls
            // the rest of the panel tight. The top still tucks under
            // the hem of the fitted jacket.
            double easing = smooth(.0, .123, w) * smooth(.517, .172, w) * smooth(.21, .926, back);
            k.drape -= yoke.RotateVector(X) * (easing * (.02 + .008 * spill) * (1. - .883 * riding));
            if (h < 4 && body.performance > .0 && j != Across / 2)
                hand[j < Across / 2 ? 1 : 0].touch(k.drape);
            if (h)
                k.warp = V::Dist(k.drape, net[j][h - 1].drape);
            if (j)
                k.weft = V::Dist(k.drape, net[j - 1][h].drape);
            if (!sewn)
            {
                k.point = k.drape;
                k.velocity = V::ZeroVector;
            }
            else
            {
                if (weights)
                {
                    double give = w * (.759 - .687 * spill);
                    FQuat change = FQuat::Slerp(shift, rotate, give);
                    V transported = k.drape + change.RotateVector(k.point - previousCut);
                    k.point =
                        centre + change.RotateVector(k.point - lastBelt) + (lastBelt - centre) * (.488 * give);
                    k.point = FMath::Lerp(k.point, transported, .926 * tuckLegs);
                    k.velocity = change.RotateVector(k.velocity);
                }
                else
                {
                    k.point = body.seat + rotate.RotateVector(k.point - body.seat);
                    k.velocity = rotate.RotateVector(k.velocity);
                }
            }
        }
        from[j] = net[j][0].point;
    }
    if (weights)
        pleats->measure(*this);
    sewn = true;

    const int steps = FMath::Max(1, FMath::CeilToInt(dt * 119.));
    const double sub = dt / steps;
    const double windward = breeze.SizeSquared();
    const double drag = exp(-sub * (7.21 + 4.81 * windward));
    V prior[Across + 1][Down + 1];
    for (int stepIndex = 1; stepIndex <= steps; ++stepIndex)
    {
        double at = seconds - dt + sub * stepIndex;
        wave += sub * (6.39 + 17.51 * windward);
        // Alternate pressure on the windward and sheltered sides as
        // air separates behind the saddle. Carry each pulse down the
        // cloth in material space. Gusts reach the hem after the waist.
        for (int j = 0; j <= Across; ++j)
        {
            double u = double(j) / Across;
            double side = sin(UE_TWO_PI * u), back = .5 - .5 * cos(UE_TWO_PI * u);
            const double exposed = smooth(.018, .206, FMath::Min(u, 1. - u));
            net[j][0].point = FMath::Lerp(from[j], net[j][0].drape, double(stepIndex) / steps);
            for (int h = 1; h <= Down; ++h)
            {
                double w = double(h) / Down;
                auto &k = net[j][h];
                prior[j][h] = k.point;
                V across = net[FMath::Min(j + 1, Across)][h].point - net[FMath::Max(j - 1, 0)][h].point;
                V length = net[j][FMath::Min(h + 1, Down)].point - net[j][h - 1].point;
                V normal = (length ^ across).GetSafeNormal(1.e-12, Z);
                double load = normal | breeze;
                V push = breeze * 10.7 + normal * (load * fabs(load) * 36.8);
                double pulse = wave - w * 6.73 + .467 * sin(at * 4.13 - w);
                double eddy = (sin(pulse) * (.344 + side) + .684 * sin(1.637 * pulse) * cos(12. * u) +
                               .443 * cos(.63 * pulse + 2.17 * back));
                V wake = V(-.212 * back, .64 * sin(pulse * .844 - 2.84) + .319 * side, eddy) *
                         (4.36 + (33.1 + 25.6 * exposed) * windward) * w;
                // Flutter concentrates in the last handspan. A fold with
                // its edge already facing downstream catches less of a
                // cross gust than a broad one.
                wake += normal * (smooth(.423, 1., w) * (2.1 + windward * 13.6 * exposed) *
                                  (.68 + .32 * fabs(load)) * sin(.79 * pulse + 1.27 * side));
                double spring = 104. + 282. * FMath::Square(1. - w);
                V force =
                    (k.drape - k.point) * spring + (inertia * .58 + down * 9.81 + push + wake) * (.31 + .69 * w);
                k.velocity = (k.velocity + sub * force) * drag;
                k.point += sub * k.velocity;
            }
        }
        // Resolve the large folds at about 60 Hz, then preserve
        // the small details with tighter collision and seam constraints.
        if (weights && (stepIndex % 2 == 0 || stepIndex == steps))
            pleats->step(weights, *this, (stepIndex % 2 == 0 ? 2. : 1.) * sub);
        for (int pass = 0; pass < 4; ++pass)
        {
            for (int n = 0; n <= Across; ++n)
            {
                int j = (pass & 1) ? Across - n : n;
                for (int m = 1; m <= Down; ++m)
                {
                    int h = pass == 1 ? Down + 1 - m : m;
                    auto &k = net[j][h];
                    if (j)
                        stretchEdge(net[j - 1][h].point, k.point, k.weft, .617, false);
                    stretchEdge(net[j][h - 1].point, k.point, k.warp, .94, h == 1);
                    if (weights)
                        pleats->untwist(*this, j, h);
                    if ((h >= 2 || body.performance > .0) && j != Across / 2)
                        hand[j < Across / 2 ? 1 : 0].touch(k.point);
                    if (j < Across * .42 || j > Across * .58)
                    {
                        int i = j < Across / 2 ? 1 : 0;
                        const V beforeKnee = k.point;
                        const double swing = (1. - spill) * smooth(.159, .31, V::Dist(hips[i], body.side[i].knee));
                        const double open = smooth(.735, 1.097, (ground - body.seat) | down);
                        // The top of the trouser leg broadens as the
                        // knee folds on an uphill stride.
                        const double high = smooth(-.239, -.09, body.side[i].knee.Z - hips[i].Z);
                        const double cloth = (.012 + .016 * high) * pace + .014 * open * (1. - riding);
                        clearKnee(k.point, hips[i], body.side[i].knee, i ? hipSide : -hipSide, cloth * swing);
                        if (h < 3 && spill > .0)
                        {
                            // Blend the capsule into the seat over
                            // several gathers as the two legs close.
                            const double middle = FMath::Abs(j - .5 * Across);
                            k.point = FMath::Lerp(beforeKnee, k.point, 1. - smooth(6.8, 3., middle) * spill);
                        }
                    }
                    if ((h <= 4 || curled > .0) && j > 10 && j < Across - 10)
                    {
                        // The raised centre back spans both hips. The
                        // separate thigh capsules leave this part open
                        // when the waist rolls over a tucked pelvis.
                        V local = body.pelvis.UnrotateVector(k.point - body.seat);
                        // The rolled upper seam stands a stitch proud of the
                        // hip. Its actual triangles descend past the belt
                        // between the fixed seam and the first free row.
                        const double lining = (.0114 * spill + .0063 * pace) * smooth(2.75, .964, h);
                        double rear = .144 + lining - 1.67 * local.Y * local.Y - 3.46 * local.Z * local.Z;
                        if (curled > .0)
                        {
                            // The upper thighs meet at the centre of
                            // the lining when she rolls face down.
                            const double folded =
                                .116 - 1.96 * local.Y * local.Y - 2.56 * FMath::Square(local.Z + .183);
                            rear = FMath::Max(rear, curled * folded);
                        }
                        if (local.X > -rear && rear > .0)
                        {
                            const double overlap =
                                smooth(10., 16., FMath::Min(j, Across - j)) * smooth(.02, .074, rear);
                            k.point -= body.pelvis.RotateVector(X) * ((local.X + rear) * overlap);
                        }
                    }
                    // An extended thigh can carry the rear pleats even
                    // at the centre back. Here a two-sided capsule
                    // would pull the lining between the legs. Use the
                    // tangent plane of the back half of each thigh.
                    if (curled > .0 && j >= 13 && j <= Across - 13)
                    {
                        V front = body.pelvis.RotateVector(X);
                        for (int i = 0; i < 2; ++i)
                        {
                            const V thigh = body.side[i].knee - hips[i];
                            double weight = curled * smooth(-.038, -.106, thigh | front);
                            if (weight <= .0)
                                continue;
                            const V delta = k.point - hips[i];
                            const double along = sat((thigh | delta) / FMath::Max(.001, thigh.SizeSquared()));
                            const V near = delta - along * thigh;
                            const double depth = near | front;
                            const double side = near.SizeSquared() - depth * depth;
                            const double need = .111 - .031 * along - 4.271 * side + depth;
                            const double mid = smooth(12., 17., FMath::Min(j, Across - j));
                            k.point -= front * (weight * mid * FMath::Clamp(need, .0, .04));
                        }
                    }
                    if (h >= 3)
                    {
                        clearBoot(k.point, body.side[0], outside[j], centre, spill);
                        clearBoot(k.point, body.side[1], outside[j], centre, spill);
                        if (pace > .0 && h >= Down - 2)
                        {
                            // A high backswing can bring the very tip
                            // of the boot to the piping between steps.
                            for (const auto &leg : body.side)
                            {
                                const V sole = leg.shoe.UnrotateVector(k.point - leg.ankle);
                                const V delta = sole - V(FMath::Clamp(sole.X, .084, .159), .0, -.099);
                                constexpr double width = .079;
                                if (delta.SizeSquared() < width * width)
                                    k.point += leg.shoe.RotateVector(delta.GetSafeNormal()) *
                                               (pace * (width - delta.Size()));
                            }
                        }
                    }
                    if (riding < .999)
                    {
                        if (floor.active)
                            k.point = floor.lift(k.point, .005);
                        else
                            k.point += groundNormal * FMath::Max(0., ((ground - k.point) | groundNormal) + .014);
                    }
                    if (riding > .001 && k.point.X < .264 && fabs(k.point.Y) < .154)
                    {
                        // Rounded saddle over a narrow shaft, including
                        // a little loft so the lining clears the wood.
                        double gap = .057 + .036 * smooth(.321, .155, fabs(k.point.X + .045));
                        double brim = smooth(.154, .045, fabs(k.point.Y));
                        k.point.Z += riding * brim * FMath::Max(0., gap - k.point.Z);
                    }
                    if (passenger.gather > .0 && h >= 3 && k.point.X < -.415)
                    {
                        double x = passenger.clearance(k.point);
                        k.point.X = FMath::Max(k.point.X, x - .42 * (1. - passenger.gather));
                    }
                }
            }
            // The last weft projection and the leg capsule can carry
            // the lining back through the flared cuff. Lay the upper
            // panels against the sleeve after all neighbours move.
            if (body.performance > .0 && pass == 3)
                for (int j = 0; j <= Across; ++j)
                    if (j != Across / 2)
                        for (int h = 1; h <= 5; ++h)
                            hand[j < Across / 2 ? 1 : 0].touch(net[j][h].point);
            if (weights && spill > .001)
                pleats->binding(*this, spill, ground, groundNormal);
        }
        const double bank = floor.active ? (1. - riding) * smooth(.89, .80, -(groundNormal | down)) : .0;
        if (weights && (spill > .014 || bank > .0) && stepIndex == steps)
        {
            // A collision at the end of the last solve can leave a
            // short, inverted fold under a moving heel. Distribute
            // the shear into the adjacent pleats in both directions.
            // Hold the waistband fixed and follow the real hillside.
            struct Plane
            {
                V normal;
                double limit;
            };
            // A frozen contact normal keeps a crease from jumping to
            // the opposite side of a leg as we relax it. Only the
            // tangential component is free under a tight contact.
            // A wrist can brush the split in the skirt during the
            // push up. The free edge can give way along the weft even
            // when it has no room to move towards the thigh. Spread
            // the pull over a few gathers on either side of contact.
            if (curled > .0)
                for (int i = 0; i < 2; ++i)
                {
                    const V wrist = actor.wristAt[i];
                    if (V::DistSquared(wrist, belt) > .421)
                        continue;
                    const int selvedge = i ? 0 : Across;
                    const int in = i ? 1 : -1;
                    V retreat[Down + 1];
                    retreat[0] = V::ZeroVector;
                    for (int h = 1; h <= Down; ++h)
                    {
                        const V p = net[selvedge][h].point;
                        retreat[h] = V::ZeroVector;
                        if (V::DistSquared(wrist, p) > .116)
                            continue;
                        const V tangent = (net[selvedge + 6 * in][h].point - p).GetSafeNormal();
                        double drawIn = .0;
                        auto give = [&](V end, double radius, double taper) {
                            const V line = end - wrist;
                            const double t = sat(((p - wrist) | line) / FMath::Max(.0001, line.SizeSquared()));
                            const V delta = p - (wrist + t * line);
                            const double r = FMath::Lerp(radius, taper, t);
                            const double ahead = delta | tangent;
                            const double overlap = r * r - delta.SizeSquared();
                            if (overlap > .0)
                            {
                                const double weight = smooth(.0, .43 * r * r, overlap);
                                const double travel = sqrt(ahead * ahead + overlap) - ahead;
                                drawIn = FMath::Max(drawIn, weight * FMath::Min(travel, .05));
                            }
                        };
                        give(actor.elbowAt[i], .078, .092);
                        for (int k = 0; k < 5; ++k)
                            give(actor.fingertip(i, k), .071, .045);
                        retreat[h] = tangent * (drawIn * curled);
                    }
                    for (int h = 1; h <= Down; ++h)
                    {
                        const V offset = retreat[h] * .62 + (retreat[h - 1] + retreat[FMath::Min(h + 1, Down)]) * .19;
                        for (int j = 0; j < 10; ++j)
                            net[selvedge + j * in][h].point += offset * smooth(10., .0, j);
                    }
                }
            Plane guard[Across + 1][Down + 1][4];
            int active[Across + 1][Down + 1] = {};
            for (int j = 0; j <= Across; ++j)
            {
                for (int h = 1; h <= Down; ++h)
                {
                    const V pressed = net[j][h].point;
                    auto protect = [&](V a, V b, double r, double end, double cuff) {
                        const V line = b - a;
                        const double t = sat(((pressed - a) | line) / FMath::Max(.001, line.SizeSquared()));
                        const V origin = a + line * t;
                        const V radial = pressed - origin;
                        // The rolled top of the boot is wider than the
                        // ankle. Preserve its clearance as the tips of
                        // the pleats compress under a lifted shin.
                        const double welt = cuff * smooth(.12, .29, t) * smooth(.718, .47, t);
                        const double radius = FMath::Lerp(r, end, t) + welt;
                        if (radial.SizeSquared() > FMath::Square(radius + .037))
                            return;
                        const V unit = radial.GetSafeNormal(1.e-10, outside[j]);
                        // Preserve the side of the crease. When the hem
                        // folds all the way back over her belt, allow for
                        // the curve of the hip above the thigh capsule.
                        double depth = FMath::Min(radius, radial.Size());
                        if (cuff == .0 && h >= 4)
                        {
                            const double rear = -(radial | body.pelvis.RotateVector(X));
                            const double back = smooth(.021, .046, rear) * curled;
                            const double seat = smooth(.19, .056, t) * smooth(.059, .094, rear);
                            // The piping can swing back up underneath
                            // a bent hip or over a nearly straight leg.
                            // Use the back of the thigh here too, past
                            // the softer panels at the centre seam.
                            const double loft = FMath::Lerp(radius + .005, .132, seat);
                            const double limit = FMath::Min(loft, radial.Size() + .061);
                            depth = FMath::Lerp(depth, FMath::Max(depth, limit), back);
                        }
                        // With the hand resting on a thigh, the two
                        // open edges have to slide between the glove
                        // and the leg. Keep a lining under the palm.
                        if (cuff == .0 && FMath::Min(j, Across - j) < 4)
                        {
                            const double side = j < Across / 2 ? 1. : -1.;
                            const V out = body.pelvis.RotateVector(side * Y);
                            const double support = smooth(.033, .066, radial | out) * curled * (h >= 2 ? 1. : .0) *
                                                   smooth(4., 1., FMath::Min(j, Across - j));
                            depth += support * FMath::Clamp(radius + .005 - depth, .0, .046);
                            // If a high knee folds to the outside, the
                            // upper edge rides over the top of the thigh.
                            const double lift = smooth(-.013, .38, unit | body.pelvis.RotateVector(Z)) *
                                                smooth(.25, .664, line.GetSafeNormal() | out) *
                                                smooth(.77, .53, t) * smooth(7., 3., h);
                            depth += curled * lift * smooth(5., 1., FMath::Min(j, Across - j)) *
                                     FMath::Clamp(radius + .012 - depth, .0, .044);
                        }
                        // If the boot is lying on the bank, a radial
                        // correction would send the split hem into the
                        // turf. Slide the open edge sideways along the
                        // bank to fit it around the rolled cuff.
                        if (cuff > .0 && curled > .0 && h >= 4 && FMath::Min(j, Across - j) < 6)
                        {
                            const double into = radial | groundNormal;
                            const V tangent = radial - groundNormal * into;
                            const double length = tangent.Size();
                            const double wall = smooth(.209, .134, (origin - ground) | groundNormal);
                            const double load = smooth(-.007, -.021, into) * smooth(.004, .016, length) *
                                                smooth(6., 3., FMath::Min(j, Across - j)) * curled * wall;
                            if (load > .0)
                            {
                                const double room = sqrt(FMath::Max(.0, radius * radius - .318 * into * into));
                                const double limit = FMath::Max(length, FMath::Min(room, length + .096));
                                const V along = tangent / length;
                                guard[j][h][active[j][h]++] = {along, (origin | along) +
                                                                      FMath::Lerp(length, limit, load)};
                                return;
                            }
                        }
                        guard[j][h][active[j][h]++] = {unit, (origin | unit) + depth};
                    };
                    for (int i = 0; i < 2; ++i)
                    {
                        const auto &leg = body.side[i];
                        protect(hips[i], leg.knee, .109, .071, .0);
                        protect(leg.knee, leg.ankle, .093, .097, .018);
                    }
                }
            }
            // When she lands on one side the downhill hand can trap the
            // split edge under its fingers. Indent the lining under the
            // glove, including the motion along each finger, before the
            // final leg and terrain contacts. The opposite panel is free.
            V tips[2][5], underarm[2];
            double loading[2];
            for (int i = 0; i < 2; ++i)
            {
                const V outward = body.pelvis.RotateVector(i ? Y : -Y);
                underarm[i] = outward;
                const V reach = actor.wristAt[i] - belt;
                loading[i] = smooth(.284, .565, -(outward | groundNormal)) * smooth(.142, .223, reach | outward) *
                             smooth(.215, .096, reach | upSkirt) * curled;
                if (loading[i] > .0)
                    for (int k = 0; k < 5; ++k)
                        tips[i][k] = actor.fingertip(i, k) - actor.wristAt[i];
            }
            auto foldUnder = [&](int j, V &point) {
                const int i = j < Across / 2 ? 1 : 0;
                if (loading[i] <= .0 || FMath::Min(j, Across - j) > 6)
                    return;
                const V reach = point - actor.wristAt[i];
                if (reach.SizeSquared() > .093)
                    return;
                const V axis = underarm[i];
                double indent = .0;
                for (V ray : tips[i])
                {
                    const V edge = ray - axis * (ray | axis);
                    const double t = sat((reach | edge) / FMath::Max(.0001, edge.SizeSquared()));
                    const V r = reach - ray * t;
                    const double normal = r | axis;
                    const double spread = FMath::Max(.0, r.SizeSquared() - normal * normal);
                    const double touch = (.071 - .024 * t + normal - 6.21 * spread) *
                                         smooth(.023, .008, spread) * smooth(.134, .068, normal);
                    indent = FMath::Max(indent, touch);
                }
                point -= axis * (FMath::Min(.016, .71 * indent) * loading[i]);
            };
            // A pinned heel can squeeze two neighbouring embroidered
            // folds into the same crease. Use the live warp as a ruler,
            // then comb only the stitches that have lost their separation.
            // The leg and ground constraints below still get the last word.
            auto comb = [&](int start, int h) {
                V &a = net[start][h].point, &b = net[start + 1][h].point;
                const int u = FMath::Max(0, start - 2), v = FMath::Min(Across, start + 3);
                V across = net[v][h].point - net[u][h].point;
                const int first = h - 1, last = FMath::Min(Down, h + 1);
                V warp = (net[start][last].point - net[start][first].point) +
                         (net[start + 1][last].point - net[start + 1][first].point);
                warp = warp.GetSafeNormal();
                V axis = (across - warp * (across | warp)).GetSafeNormal();
                double span = (b - a) | axis;
                const double spacing = (across | axis) / (v - u);
                // At the belt the panels fan out from a much shorter
                // seam. Enforce ordering without widening the waistband.
                double required = h < 4 ? FMath::Clamp(.56 * spacing, .0041, .010)
                                        : FMath::Clamp(.758 * spacing, .0085, .0188);
                if (span < required)
                {
                    V move = axis * FMath::Min(.0095, .462 * (required - span));
                    a -= move;
                    b += move;
                }
                // The hem should turn with the wider fold. A rapid
                // chord reversal here makes the interpolated piping
                // pass back through the previous row at a grazing angle.
                if (start == 0)
                    return;
                V width = b - a;
                V before = a - net[start - 1][h].point;
                V l = width - warp * (width | warp);
                V r = before - warp * (before | warp);
                double cosine = (l | r) / sqrt(FMath::Max(1.e-14, l.SizeSquared() * r.SizeSquared()));
                if (cosine < .46)
                    a += (width - before).GetClampedToMaxSize(.027) * (.389 * smooth(.46, -.48, cosine));
            };
            auto finish = [&](int j, int h) {
                V &point = net[j][h].point;
                for (int l = 0; l < active[j][h]; ++l)
                {
                    const auto &plane = guard[j][h][l];
                    point += plane.normal * FMath::Max(.0, plane.limit - (point | plane.normal));
                }
                if (floor.active)
                    point = floor.lift(point, .004);
                else
                    point += groundNormal * FMath::Max(.0, ((ground - point) | groundNormal) + .014);
            };
            for (int pass = 0; spill > .014 && pass < 8; ++pass)
            {
                for (int n = 0; n <= Across; ++n)
                {
                    const int j = (pass & 1) ? Across - n : n;
                    for (int m = 1; m <= Down; ++m)
                    {
                        const int h = (pass & 1) ? Down + 1 - m : m;
                        pleats->untwist(*this, j, h);
                    }
                }
                if (pass >= 2)
                    for (int n = 0; n < Across; ++n)
                        for (int h = FMath::Min(n, Across - 1 - n) < 6 ? 1 : 4; h <= Down; ++h)
                            comb((pass & 1) ? Across - n - 1 : n, h);
                // A folding boot can press a single weft against a
                // neighbour after the rest of the row has relaxed.
                // Ease the pinch along the long chord of the crease.
                if (pass >= 3)
                    for (int h = 5; h <= Down; ++h)
                        for (int k = 1; k < Across - 1; ++k)
                        {
                            const int j = (pass & 1) ? Across - k - 1 : k;
                            V &a = net[j][h].point, &b = net[j + 1][h].point;
                            if (V::DistSquared(a, b) > .015 * .015)
                                continue;
                            const V longEdge = net[j + 2][h].point - net[j - 1][h].point;
                            const V axis = longEdge.GetSafeNormal();
                            const double gap = FMath::Min(.014, longEdge.Size() * .30) - ((b - a) | axis);
                            if (gap > .0)
                            {
                                const V ease = axis * FMath::Min(.008, gap * .49);
                                a -= ease;
                                b += ease;
                            }
                        }
                for (int j = 0; j <= Across; ++j)
                    for (int h = 1; h <= Down; ++h)
                    {
                        foldUnder(j, net[j][h].point);
                        finish(j, h);
                    }
            }
            if (bank > .0 || curled > .0)
            {
                // The open sides can be folded nearly flat over a high
                // boot. Edge lengths alone don't stop two long, thin
                // triangles passing through each other. Preserve a small
                // signed area in the plane of the wider fold, distributing
                // the movement according to its area gradient.
                auto open = [&](V &a, V &b, V &c, V facing, double pressure, bool pin) {
                    const V edge = b - a, span = c - a;
                    const double shortage = .00020 - (facing | (edge ^ span));
                    if (shortage <= .0)
                        return;
                    const V db = span ^ facing, dc = facing ^ edge;
                    const V da = pin ? V::ZeroVector : -(db + dc);
                    const double norm = FMath::Max(1.e-10, da.SizeSquared() + db.SizeSquared() + dc.SizeSquared());
                    const double amount = pressure * FMath::Min(.92 * shortage / norm, .005 / sqrt(norm));
                    a += da * amount;
                    b += db * amount;
                    c += dc * amount;
                };
                for (int side : {0, Across - 10})
                {
                    // Only tension a panel if its free weft actually
                    // collapses. A full curl viewed edge-on still has
                    // its own area and must keep moving with the wind.
                    double area2 = FMath::Square(.00020);
                    for (int j = side; j < side + 10; ++j)
                        for (int h = 1; h <= Down; ++h)
                        {
                            const V width = net[j + 1][h].point - net[j][h].point;
                            for (int col : {j, j + 1})
                            {
                                const V line = net[col][h].point - net[col][h - 1].point;
                                area2 = FMath::Min(area2, (width ^ line).SizeSquared());
                            }
                        }
                    // On the inside of a shoulder roll the knee can
                    // pull a panel past the belt even on flat ground.
                    const int leg = side ? 0 : 1;
                    const V upper = body.pelvis.UnrotateVector(body.side[leg].knee - hips[leg]);
                    const double fold = curled * smooth(.079, .148, upper.Z) *
                                        smooth(.164, .286, side ? -upper.Y : upper.Y);
                    const double lowerPressure = bank * smooth(.00020, .00011, sqrt(area2));
                    const double pressure = FMath::Max(lowerPressure, fold);
                    if (pressure <= .0)
                        continue;
                    for (int pass = 0; pass < (fold > .0 ? 5 : 2); ++pass)
                    {
                        for (int j = side; j < side + 10; ++j)
                        {
                            int l = FMath::Max(0, j - 4), r = FMath::Min(Across, j + 5);
                            for (int h = 0; h < Down; ++h)
                            {
                                const int low = FMath::Max(0, h - 1), high = FMath::Min(Down, h + 2);
                                const V along = net[j][high].point - net[j][low].point +
                                                net[j + 1][high].point - net[j + 1][low].point;
                                const V across = net[r][h].point - net[l][h].point +
                                                 net[r][h + 1].point - net[l][h + 1].point;
                                const V facing = (along ^ across).GetSafeNormal(1.e-14);
                                V &a = net[j][h].point, &c = net[j + 1][h + 1].point;
                                const double press = h <= 2 ? pressure : pass < 2 ? lowerPressure : .0;
                                open(a, net[j][h + 1].point, c, facing, press, !h);
                                if (h)
                                    open(a, c, net[j + 1][h].point, facing, press, false);
                            }
                        }
                        for (int j = side; j <= side + 10; ++j)
                            for (int h = 1; h <= Down; ++h)
                                finish(j, h);
                    }
                }
            }
        }
        if (spill > .0 && stepIndex == steps)
        {
            // A shoulder roll can flatten the upper pleats against
            // the belt. Ease the first free row over the seat panel,
            // keeping its cut relative to the moving pelvis.
            const V waist = body.seat + body.pelvis.RotateVector(actor.rest(actor.centre) - actor.saddle);
            for (int j = 0; j <= Across; ++j)
            {
                V &point = net[j][1].point;
                const V seatLocal = body.pelvis.UnrotateVector(point - waist);
                const V across(seatLocal.X, seatLocal.Y, .0);
                const double radius = sqrt(FMath::Square(seatLocal.X / .129) + FMath::Square(seatLocal.Y / .166));
                const double lift = FMath::Clamp(1.032 - radius, .0, .061) * smooth(.112, .033, fabs(seatLocal.Z));
                point += body.pelvis.RotateVector(across) * (spill * lift);
            }
        }
        // The hard projection around a boot can take up a whole
        // gather at once. Before velocity integration, share excess
        // length with the next two stitches. Leave compression free,
        // so a fold remains a fold as her foot swings through.
        if (stepIndex == steps)
            for (int j = 0; j <= Across; ++j)
            {
                const double slack = .049 + .04 * smooth(.0, .146, spill);
                auto relax = [&](int h) {
                    auto &k = net[j][h];
                    V &a = net[j][h - 1].point;
                    const double maxLength = k.warp + slack;
                    if (V::DistSquared(a, k.point) > maxLength * maxLength)
                        stretchEdge(a, k.point, maxLength, .943, h == 1);
                };
                for (int h = Down; h > 0; --h)
                    relax(h);
                for (int h = 1; h <= Down; ++h)
                    relax(h);
            }
        if (stepIndex == steps && riding >= .995)
        {
            // In a steep bank the slipstream can press the piping
            // back along a pleat. Preserve a little width across that
            // crease, measured perpendicular to the local hem. This
            // keeps the last row from folding through the row above.
            V ease[Across + 1] = {};
            for (int j = 1; j < Across; ++j)
            {
                const auto &strip = net[j];
                const V span = strip[Down].point - strip[Down - 1].point;
                if (span.SizeSquared() >= .054 * .054)
                    continue;
                const V weft = (net[j + 1][Down].point - net[j - 1][Down].point).GetSafeNormal();
                const V warp = strip[Down - 1].point - strip[Down - 2].point;
                const V out = (warp - weft * (weft | warp)).GetSafeNormal();
                const double width = span | out;
                if (width < .009)
                    ease[j] = out * (FMath::Min(.014, .009 - width) * smooth(.054, .039, span.Size()));
            }
            for (int j = 1; j < Across; ++j)
                if (!ease[j].IsNearlyZero())
                {
                    V &edge = net[j][Down].point;
                    edge += ease[j];
                    if (passenger.gather > .0 && edge.X < -.415)
                        edge.X = FMath::Max(edge.X, passenger.clearance(edge) - .42 * (1. - passenger.gather));
                }
        }
        if (stepIndex == steps && riding < .995)
        {
            // A sideways roll can fold the corner of an open panel
            // back along the warp even when both lengths are correct.
            // Restore signed area from the inside of each pleat to
            // the free edge, in the plane of its neighbours.
            if (spill > .014)
                for (int n = 2; n >= 0; --n)
                    for (int end : {n, Across - n})
                    {
                        const int in = end < Across / 2 ? 1 : -1;
                        V &c = net[end][Down].point;
                        const V a = net[end][Down - 1].point;
                        const V b = net[end + in][Down].point;
                        const V warp = c - a, width = c - b;
                        if ((warp | width) >= -.64 * sqrt(warp.SizeSquared() * width.SizeSquared()))
                            continue;
                        const V chord = b - net[end + in][Down - 2].point;
                        const V normal = (chord ^ (c - net[end + 3 * in][Down].point)).GetSafeNormal(1.e-14);
                        const double corner = (warp ^ width) | normal;
                        const V derivative = (a - b) ^ normal;
                        const double push = FMath::Clamp((.000128 - corner) /
                                                           FMath::Max(1.e-9, derivative.SizeSquared()), .0, .23);
                        c += (derivative * push).GetClampedToMaxSize(.0082);
                    }
            // A rising knee can gather the first pleat down to a
            // single stitch. Use the sewn belt as a stable tangent
            // while there is too little area to infer one from the fold.
            for (int pass = 0; pass < 4; ++pass)
                for (int n = 0; n < Across; ++n)
                {
                    const int j = pass & 1 ? Across - n - 1 : n;
                    if (FMath::Min(j, Across - 1 - j) > 7)
                        continue;
                    V &a = net[j][1].point, &b = net[j + 1][1].point;
                    const V tangent = (net[j + 1][0].point - net[j][0].point).GetSafeNormal();
                    const double span = (b - a) | tangent;
                    const double pinch = smooth(.014, .006, V::Dist(a, b));
                    if (span < .006 && pinch > .0)
                    {
                        const V move = tangent * (.49 * pinch * FMath::Min(.006 - span, .008));
                        a -= move;
                        b += move;
                    }
                }
            // A lifted knee can close the diagonal of a pleat even
            // when both of its edges keep their original lengths.
            // Open the collapsed corner beneath the waistband using
            // the next row to choose which way the panel should run.
            for (int j = 0; j <= Across; ++j)
            {
                V &low = net[j][2].point;
                const V top = net[j][1].point;
                for (int k : {j - 1, j + 1})
                {
                    if (k < 0 || k > Across)
                        continue;
                    const V other = net[k][1].point;
                    const V diagonal = low - other;
                    if (diagonal.SizeSquared() >= .016 * .016)
                        continue;
                    const V warp = (low - top).GetSafeNormal(), weft = (other - top).GetSafeNormal();
                    const double pinch = smooth(.772, .954, warp | weft);
                    const V ahead = (net[j][3].point - other).GetSafeNormal();
                    const V away = (diagonal + .003 * ahead).GetSafeNormal(1.e-10, ahead);
                    low += away * (pinch * FMath::Min(.011, .016 - diagonal.Size()));
                }
            }
        }
        flutter = stretch = 0.;
        for (int j = 0; j <= Across; ++j)
        {
            for (int h = 1; h <= Down; ++h)
            {
                auto &k = net[j][h];
                k.velocity = limit((k.point - prior[j][h]) / sub, 5.8);
                stretch = FMath::Max(stretch, V::Dist(net[j][h - 1].point, k.point) - k.warp);
            }
            flutter += net[j][Down].velocity.Size() / (Across + 1);
        }
        breadth = V::Dist(net[Across / 5][Down].point, net[Across * 4 / 5][Down].point);
    }
    if (inspect)
    {
        const double elapsed = (FPlatformTime::Seconds() - start) * 1000.;
        if (report.IsEmpty())
            report = TEXT("time,load,ms,iterations,proposed_mm,accepted_mm,span_cm,extension_mm,flutter\n");
        int loops = weights ? pleats->iterations : 0;
        double k = loops ? 1. / (loops * (PleatedSurface::N - PleatedSurface::W)) : 0.;
        report.Appendf(TEXT("%.5f,%.4f,%.4f,%d,%.4f,%.4f,%.4f,%.4f,%.5f\n"), seconds, draw, elapsed, loops,
                       weights ? 1000. * sqrt(pleats->proposal * k) : 0.,
                       weights ? 1000. * sqrt(pleats->accepted * k) : 0., breadth * 100., stretch * 1000.,
                       flutter);
    }
}

V RidingSkirt::sample(double u, double v) const
{
    auto cubic = [](V a, V b, V c, V d, double t) {
        V p = (c - a) * .5, q = (d - b) * .5;
        // A pleat squeezed between the ground and a bent knee can be
        // a few millimetres wide next to an open fold several centimetres
        // across. Keep the cubic between its two supporting planes and
        // prevent the larger neighbour turning the piping back on itself.
        V chord = c - b;
        double length2 = FMath::Max(chord.SizeSquared(), 1.e-16);
        auto bound = [&](V &slope) {
            const double towards = slope | chord;
            if (towards < .086 * length2)
                slope += chord * (.086 - towards / length2);
            if (slope.SizeSquared() > 1.89 * length2)
                slope *= sqrt(1.89 * length2 / slope.SizeSquared());
        };
        bound(p);
        bound(q);
        return b + t * (p + t * (3. * (c - b) - 2. * p - q + t * (2. * (b - c) + p + q)));
    };
    double x = u * Across, y = v * Down;
    int j = FMath::Clamp(FMath::FloorToInt(x), 0, Across - 1),
        h = FMath::Clamp(FMath::FloorToInt(y), 0, Down - 1);
    auto line = [&](int i) {
        const auto *k = net[FMath::Clamp(i, 0, Across)];
        return cubic(k[FMath::Max(0, h - 1)].point, k[h].point, k[h + 1].point, k[FMath::Min(Down, h + 2)].point,
                     y - h);
    };
    return cubic(line(j - 1), line(j), line(j + 1), line(j + 2), x - j);
}

void RidingSkirt::tailor(Geo &cloth, bool capture)
{
    using namespace Livery;
    constexpr int cols = Across * 2;
    constexpr double rows[] = {0.,  .066, .134, .199, .25,  .31,  .375, .44, .5,   .562, .625, .69,
                               .75, .813, .853, .872, .882, .896, .939, .96, .981, .99,  1.};
    // A leg whipping past the sash can shear the fabric nearly flat
    // along the seam. Restore width perpendicular to the long edge for
    // the render surface only, leaving the simulated velocity unchanged.
    V folded[Across + 1];
    for (int j = 0; j <= Across; ++j)
        folded[j] = net[j][1].point;
    for (int j = 0; j < Across; ++j)
    {
        V &a = net[j][1].point, &b = net[j + 1][1].point;
        const V warp = .5 * (a + b - net[j][0].point - net[j + 1][0].point);
        if (warp.SizeSquared() < .109 * .109 || V::DistSquared(a, b) > .014 * .014)
            continue;
        const V axis = warp.GetSafeNormal();
        const V width = b - a;
        const V across = width - axis * (width | axis);
        const double bind = smooth(.0052, .0016, across.Size()) * smooth(.109, .119, warp.Size());
        if (bind > .0)
        {
            const V top = net[j + 1][0].point - net[j][0].point;
            const V tangent = (top - axis * (top | axis)).GetSafeNormal();
            const V move = .5 * bind * (tangent * .0062 - across);
            a -= move;
            b += move;
        }
    }
    const C petrol = felt(0x05405a), lagoon = felt(0x0e8095);
    for (int h = 0; h < int(UE_ARRAY_COUNT(rows)); h++)
        for (int j = 0; j <= cols; j++)
        {
            double u = double(j) / cols, w = rows[h];
            V p = sample(u, w), along = sample(u, w + .004) - sample(u, w - .004);
            V transverse = sample(u + .002, w) - sample(u - .002, w);
            V normal = (along ^ transverse).GetSafeNormal(1.e-20, Z);
            C color = blend(petrol, lagoon, .234 + .539 * w + .089 * cos(u * UE_TWO_PI * 10.));
            if (h == 15 || h == 16 || h >= 21)
                color = piping();
            else if (h == 19 && j % 4 == 0)
                color = felt(0xd7a553);
            else if (h >= 14 || j == 0 || j == cols)
                color = ink();
            if (capture)
                surfaceProbe.Emplace(p);
            int id = cloth.tex(p, color, normal, UV(u * 8.84, 3. + w * 3.23));
            if (h && j)
                cloth.quad(id - cols - 2, id - cols - 1, id, id - 1);
        }
    for (int j = 0; j <= Across; ++j)
        net[j][1].point = folded[j];
    for (double side : {0., 1.})
        cloth.cord([&](double t) { return sample(side, t); }, .0034, piping(), 24, 6, Y);
    // Daisy embroidery echoes the collar. Sew the petals into the
    // moving panel, using the same continuous surface as the edging.
    for (int j = 1; j < 10; ++j)
    {
        double u = j * .1;
        auto point = [&](double x, double y) {
            double a = u + x * .0078, b = .809 + y * .038;
            V p = sample(a, b);
            V n = ((sample(a, b + .004) - p) ^ (sample(a + .003, b) - p)).GetSafeNormal(1.e-20, Z);
            return cloth.add(p + n * .0015, x * x + y * y < .08 ? brass() : flax(), n);
        };
        for (int k = 0; k < 6; ++k)
        {
            double a = UE_TWO_PI * k / 6., x = cos(a), y = sin(a);
            int first = point(x * .08, y * .08);
            point(.64 * x - .264 * y, .64 * y + .264 * x);
            point(x, y);
            point(.64 * x + .264 * y, .64 * y - .264 * x);
            cloth.quad(first, first + 1, first + 2, first + 3);
        }
    }
}
