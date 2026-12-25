#include "Doorstep.h"
#include "Valley.h"
#include "CapturePose.h"

using namespace Spring;

namespace
{
using H = Acting::Human;
using Cue = Acting::Cue;

Acting::Performance sampleRise(bool kneeling, bool mirror, double frame)
{
    auto clip = Acting::at<H>(kneeling ? Cue::LarkRecover : Cue::LarkRise, frame);
    if (mirror)
        Acting::SeatMotion::mirror(clip);
    return clip;
}

Posture readRise(const PlayerRig &actor, bool kneeling, bool mirror, double frame)
{
    return Acting::captured(actor, sampleRise(kneeling, mirror, frame));
}

double bootGap(const FValley &v, V ankle, FQuat orientation)
{
    double low = 1.e4;
    for (V edge : Sole)
    {
        V point = ankle + orientation.RotateVector(edge);
        low = FMath::Min(low, point.Z - v.door.footHeight(v, point));
    }
    return low;
}
} // namespace

void Spill::choose(FValley &v)
{
    // Extrapolate the end of the fall. Score a real entry pose against
    // both the snapshot and the expected contacts 110 ms from now. A
    // palm that has already caught the ground matters more than a hand
    // still in the air. Search the two takes and their reflected poses.
    constexpr double ahead = .110;
    const auto &actor = v.rider;
    const auto &door = v.door;
    V forecast[Count];
    for (int k = 0; k < Count; ++k)
    {
        const Ball &b = ball[k];
        V q = b.p + b.v.GetClampedToMaxSize(2.5) * ahead - Z * (7.31 * ahead * ahead);
        q.Z = FMath::Max(q.Z, door.footHeight(v, q) + b.radius);
        forecast[k] = FMath::Lerp(b.p, q, .73);
    }
    rise = GetUp();
    rise.score = 1.e9;
    const V destination = (door.broom - v.pos).GetSafeNormal2D(1.e-9, forwardOf(door.bodyYaw));
    for (bool knee : {false, true})
        for (bool reflected : {false, true})
            for (int frame = knee ? 50 : 58; frame <= (knee ? 66 : 82); frame += 8)
            {
                const Posture clip = readRise(actor, knee, reflected, frame);
                V expected[Count] = {};
                double support[Count] = {};
                auto use = [&](int k, const V &value, double strength) {
                    expected[k] = value - clip.seat;
                    support[k] = strength;
                };
                use(Neck, actor.chest(clip, actor.neck), 1.28);
                for (int i = 0; i < 2; ++i)
                {
                    V upper = Acting::shoulder(actor, clip, i);
                    use(ShoulderL + i, upper, .92);
                    use(KneeL + i, clip.side[i].knee, .87);
                    use(FootL + i, clip.side[i].ankle, .69);
                    V hand = forecast[HandL + i];
                    use(HandL + i, clip.side[i].wrist,
                        .429 + .548 * smooth(.329, .123, hand.Z - door.footHeight(v, hand)));
                }
                // Best yaw in the horizontal plane by weighted Procrustes
                // alignment. Keep a small preference for facing the broom.
                double a = .191 * destination.X, b = .191 * destination.Y;
                for (int k = 0; k < Count; ++k)
                {
                    if (support[k] == .0)
                        continue;
                    V x = expected[k], y = forecast[k] - forecast[Pelvis];
                    a += support[k] * (x.X * y.X + x.Y * y.Y);
                    b += support[k] * (x.X * y.Y - x.Y * y.X);
                }
                double heading = atan2(b, a);
                const FQuat yaw(Z, heading);
                double cost = .192 * (1. - (yaw.RotateVector(X) | destination));
                for (int k = 0; k < Count; ++k)
                {
                    if (support[k] == .0)
                        continue;
                    const V from = ball[k].p - ball[Pelvis].p;
                    const V next = forecast[k] - forecast[Pelvis];
                    const V aim = yaw.RotateVector(expected[k]);
                    cost += support[k] * (.28 * V::DistSquared(from, aim) + .72 * V::DistSquared(next, aim));
                }
                if (cost < rise.score)
                {
                    rise.score = cost;
                    rise.bearing = FMath::RadiansToDegrees(heading);
                    rise.kneeling = knee;
                    rise.otherSide = reflected;
                    rise.first = frame;
                }
            }
    // Roll off the satchel before pushing from the uphill palm. Leave
    // more time for the roll if she settled on her back.
    const double faceUp = smooth(-.46, .73, (side ^ up).Z);
    rise.match = .46 + .176 * faceUp + .048 * smooth(.19, 1.53, movement);
    rise.duration = rise.match + FMath::Clamp(((rise.kneeling ? 93. : 114.) - rise.first) / 29., 1.09, 1.74);
    const FQuat heading(Z, FMath::DegreesToRadians(rise.bearing));
    auto start = readRise(actor, rise.kneeling, rise.otherSide, rise.first);
    auto plant = readRise(actor, rise.kneeling, rise.otherSide, rise.kneeling ? 72. : 93.);
    for (int i = 0; i < 2; ++i)
    {
        // Each contact is expressed once in world space. The supporting
        // arm and the leg come from opposite sides of the movie.
        V point = v.pos + heading.RotateVector(start.side[i].wrist);
        V relative = heading.UnrotateVector(point - v.pos);
        relative.X = FMath::Clamp(relative.X, .197, .41);
        relative.Y = (i ? 1. : -1.) * FMath::Max(.248, fabs(relative.Y));
        point = v.pos + heading.RotateVector(relative);
        point.Z = door.footHeight(v, point) + .077;
        rise.palm[i] = point;
        V foot = v.pos + heading.RotateVector(plant.side[i].ankle);
        foot.Z = door.footHeight(v, foot) + .136;
        rise.boot[i] = foot;
    }
}

void Spill::getUp(FValley &v, Posture &p, const FTransform &frame) const
{
    const auto &d = v.door;
    const auto &actor = v.rider;
    const double phase = sat((d.age - rise.match) / (rise.duration - rise.match));
    // Start moving as the shoulder finishes rolling onto support. Ease
    // into the first few frames without replaying the stationary hold.
    const double live =
        rise.first + ((rise.kneeling ? 93. : 114.) - rise.first) * (phase * .797 + smooth(.0, 1., phase) * .203);
    const double weight = smooth(1., .778, phase);
    if (weight <= .0)
        return;
    Posture film = readRise(actor, rise.kneeling, rise.otherSide, live);
    const double load = rise.kneeling ? smooth(76., 62., live) : smooth(102., 91., live);
    const double step = rise.kneeling ? smooth(42., 55., live) : smooth(79., 91., live);
    const FQuat orientation(Z, FMath::DegreesToRadians(rise.bearing));
    const FQuat local = frame.GetRotation().Inverse();
    auto ground = [&](V q) { return v.pos + orientation.RotateVector(q); };

    const V grade = d.deck ? Z : v.door.footNormal(v, v.pos.X, v.pos.Y, .34);
    const FQuat level = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(Z, grade), .748 * load);
    const FQuat turn = local * level * orientation;
    // The pelvis stays low until one shin and the opposite hand have
    // caught the weight. Align the low posture to the local grade.
    V seat = ground(film.seat);
    seat.Z += (d.footHeight(v, seat) - v.pos.Z + Doorstep::HipHeight) * load + .031 * load;
    // On an uphill step the forward boot can be level with the
    // seated pelvis. Transfer weight to that leg early enough to
    // clear her chest before lifting the downhill knee.
    const V supportAt = rise.boot[int(rise.otherSide)];
    const double uphill = d.footHeight(v, supportAt) - d.footHeight(v, seat);
    const double loadFoot = step * smooth(.943, .648, phase);
    const double climb = FMath::Clamp((uphill - .021) * .99, .0, .202);
    seat.Z += (climb + .043) * loadFoot;
    // The forward shin can be almost vertical against the rising
    // face of a gully. Press away from that surface with the palms
    // as the boot tucks in. Let the knee rotate under the belt
    // before transferring the full load to the leading foot.
    const V ahead = orientation.RotateVector(X);
    const double wall = smooth(.34, .651, -(grade | ahead)) * smooth(.881, .683, grade.Z);
    const double press = smooth(.191, .918, d.age / rise.match) * smooth(.518, .061, phase);
    seat += grade * (.184 * wall * press * load);
    V hip = frame.InverseTransformPosition(seat * 100.) * .01;
    const double catchBody = smooth(.21 * rise.match, rise.match, d.age);
    // The fitted jacket follows the ribs. The solve's individual
    // lumbar rotations come from an unencumbered actor. Share the
    // bend with the hips while the harness is taking the weight.
    p.performance = .081 * weight * catchBody;
    p.seat = FMath::Lerp(p.seat, hip, weight);
    p.pelvis = FQuat::Slerp(p.pelvis, turn * film.pelvis, weight);
    p.abdomen = turn * film.abdomen;
    p.nape = turn * film.nape;
    const double carryPack = smooth(.018, .148, climb) * loadFoot;
    const FQuat torso = FQuat::Slerp(film.trunk, film.pelvis, .291 + .397 * carryPack);
    p.trunk = FQuat::Slerp(p.trunk, turn * torso, weight);
    p.head = FQuat::Slerp(p.head, turn * film.head, weight);
    for (int i = 0; i < 2; ++i)
    {
        const auto &f = film.side[i];
        auto &s = p.side[i];
        const bool leading = (i == int(rise.otherSide));
        const double sign = i ? 1. : -1.;
        const double hold = leading ? step : .0;
        const auto relative = [&](V a) { return hip + turn.RotateVector(a - film.seat); };
        V foot = relative(f.ankle);
        const V fixed = frame.InverseTransformPosition(100. * rise.boot[i]) * .01;
        double locked = hold * smooth(1., .779, phase);
        foot = FMath::Lerp(foot, fixed, locked);
        FQuat boot = turn * f.shoe;
        FQuat planted = local * FQuat::FindBetweenNormals(Z, grade) * orientation;
        boot = FQuat::Slerp(boot, planted, locked);
        V at = frame.TransformPosition(foot * 100.) * .01;
        const double clearance = bootGap(v, at, frame.GetRotation() * boot);
        foot.Z += (.004 - clearance) * (clearance < .004 ? 1. : locked);
        s.ankle = FMath::Lerp(s.ankle, foot, weight);
        s.shoe = FQuat::Slerp(s.shoe, boot, weight);
        // Keep the boot clear of the back of the skirt on the deep
        // knee. Move the pole out before the supporting foot passes.
        V aim = relative(f.knee);
        aim += turn.RotateVector(Y) * (sign * load * (leading ? .064 : .049));
        s.knee = FMath::Lerp(s.knee, aim, weight);
        s.thighTurn = turn * f.thighTurn;
        s.shinTurn = turn * f.shinTurn;
        s.performance = .216 * weight * catchBody * (1. - .92 * load);
        V wrist = relative(f.wrist);
        V hand = orientation.UnrotateVector(frame.TransformVectorNoScale(wrist - hip));
        const double clear = smooth(.474, .176, hand.Z);
        hand.Y += sign * clear * FMath::Max(.0, .341 - sign * hand.Y);
        wrist = hip + local.RotateVector(orientation.RotateVector(hand));
        const double brace = !leading ? load : (rise.kneeling ? .0 : smooth(75., 64., live));
        const V palm = frame.InverseTransformPosition(rise.palm[i] * 100.) * .01;
        wrist = FMath::Lerp(wrist, palm, brace);
        // Keep the hand that is leaving the ground outside the leg
        // until the forward foot is planted. Its mate supports the chest.
        const V outside = turn.RotateVector(Y * sign);
        wrist += outside * (leading ? .081 * load * (1. - brace) : .0);
        s.wrist = FMath::Lerp(s.wrist, wrist, weight);
        // The rolling shoulder is still supporting the arm at the
        // hand-off. Transfer the clavicle on the same curve as the
        // ribs instead of jumping into the first captured offset.
        s.collar = FMath::Lerp(s.collar, turn.RotateVector(f.collar), weight * catchBody);
        s.pole = FMath::Lerp(s.pole, turn.RotateVector(f.pole) + outside * (.41 + .23 * load), weight);
        s.fingers = FMath::Lerp(
            s.fingers,
            FMath::Lerp(turn.RotateVector(f.fingers), planted.RotateVector(V(.98, sign * .198, .0)), brace),
            weight);
        s.armTurn = turn * f.armTurn;
        s.elbowTurn = turn * f.elbowTurn;
        s.handTurn = turn * f.handTurn;
        s.curl = FMath::Lerp(s.curl, .281 - .207 * brace, weight);
        s.spread = FMath::Lerp(s.spread, .35 + .48 * brace, weight);
        // While supporting her weight the palm must stay open and
        // follow the grade. Return control to the filmed fingers as
        // each arm unloads. This also follows a mirrored recovery.
        for (int j = 0; j < 6; ++j)
            s.captured[j] = FMath::Lerp(s.captured[j], f.captured[j] * (catchBody * (1. - brace)), weight);
    }
}
