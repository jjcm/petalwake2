#include "Valley.h"
#include "CapturePose.h"

using namespace Spring;
namespace
{
using Cue = Acting::Cue;
using H = Acting::Human;
using Arrival = Doorstep::Arrival;

// Retain twist around the solved limb axes, even as contacts move
// the extremities. The following ground and shaft solves still own
// the exact ankle and wrist positions.
void layer(const PlayerRig &actor, Posture &p, const Acting::Performance &take, double waist,
           double trunk, double hands, double feet, double open, double rise)
{
    const Posture film = Acting::captured(actor, take);
    auto turn = [](FQuat &to, FQuat from, double w) { to = FQuat::Slerp(to, from, w); };
    const double mix = p.performance + trunk * (1. - p.performance);
    if (mix > .0)
    {
        turn(p.nape, film.nape, trunk / mix);
        turn(p.abdomen, film.abdomen, trunk / mix);
        p.performance = mix;
    }
    const V change = (film.seat - p.seat).GetClampedToMaxSize(.231);
    p.seat += change * V(waist * .68, waist * .79, waist * rise);
    turn(p.pelvis, film.pelvis, waist);
    turn(p.trunk, film.trunk, trunk);
    turn(p.head, film.head, trunk);
    for (int i = 0; i < 2; ++i)
    {
        auto &s = p.side[i];
        const auto &f = film.side[i];
        const double influence = FMath::Max(hands, feet);
        const double combined = s.performance + influence * (1. - s.performance);
        const double added = influence / FMath::Max(1.e-7, combined);
        s.performance = combined;
        turn(s.armTurn, f.armTurn, added);
        turn(s.elbowTurn, f.elbowTurn, added);
        turn(s.handTurn, f.handTurn, added);
        turn(s.thighTurn, f.thighTurn, added * feet);
        turn(s.shinTurn, f.shinTurn, added * feet);
        s.collar = FMath::Lerp(s.collar, f.collar, hands);
        s.wrist = FMath::Lerp(s.wrist, f.wrist + p.seat - film.seat, hands);
        s.pole = FMath::Lerp(s.pole, f.pole, hands);
        s.fingers = FMath::Lerp(s.fingers, f.fingers, hands);
        s.curl = FMath::Lerp(s.curl, .481 - .335 * open, hands);
        s.spread = FMath::Lerp(s.spread, .267 + .428 * open, hands);
        s.articulation = FMath::Lerp(s.articulation, .6 + .363 * open, hands);
        Acting::fingers(s, take, i, hands);
        // A filmed boot approaches the plane of the studio floor.
        // Express its swing relative to this hip and let the game
        // resolve the last few centimetres against the actual grade.
        s.knee = FMath::Lerp(s.knee, f.knee + p.seat - film.seat, feet);
        s.ankle = FMath::Lerp(s.ankle, f.ankle + p.seat - film.seat, feet);
        turn(s.shoe, f.shoe, feet);
    }
}

Acting::Performance reaction(Arrival action, double approach, double after, bool reflect)
{
    Acting::Performance take;
    switch (action)
    {
    case Arrival::Wall:
        // Arms extend, then fold towards the face on rebound.
        take = Acting::at<H>(Cue::LarkBracewall, 25. + 25. * approach + 22. * after);
        take.blend(Acting::at<H>(Cue::LarkHighside, 12. + 13. * approach + 53. * after),
                   .69 * approach * (1. - after));
        break;
    case Arrival::Shoulder:
        take = Acting::at<H>(Cue::LarkTurnaway, 9. + 15. * approach + 14. * after);
        break;
    case Arrival::Bank:
        take = Acting::at<H>(Cue::LarkWingover, 5. + 13. * approach + 9. * after);
        break;
    default:
        take = Acting::at<H>(Cue::LarkCheckfall, 48. + 13. * approach + 14. * after);
        break;
    }
    if (reflect)
        Acting::SeatMotion::mirror(take);
    return take;
}
} // namespace

void Doorstep::flinch(const FValley &v, Posture &p) const
{
    const double w = collision.weight;
    if (w < .001 || (!flying() && !collision.hit))
        return;
    const double lead = FMath::Max(collision.approach, w);
    const bool other = (collision.normal | (Z ^ forwardOf(v.course))) < .0;
    const auto film = reaction(collision.reaction, lead, .0, other);
    // Stay in the saddle. Move the spine first, then let each glove
    // leave the binding as the forearms come up.
    layer(v.rider, p, film, .0, w * .76, w * .962, .0, lead, .0);
    for (int i = 0; i < 2; ++i)
    {
        const double reach = i == int(other) ? .16 : .24;
        p.side[i].grip *= 1. - smooth(reach, .895, w);
    }
}

void Doorstep::transition(const FValley &v, Posture &p) const
{
    const bool mounting = mode == Travel::Mount;
    const bool jumping = mode == Travel::Leap;
    const bool tumble = mode == Travel::Tumble && age < .12;
    if (!mounting && !jumping && mode != Travel::Runout && !tumble)
        return;
    const double side = rollSide;
    const double cycle = sat(age / FMath::Max(.1, airTime));
    const double land = jumping ? .0 : age;
    const double flight = jumping ? cycle : 1.;
    const double contact = smooth(.0, .32, land);
    Acting::Performance clip;
    double weight = 1., hip = .76, hands = 1., feet = .837, spread = .793, vertical = .73;
    bool mirror = side < .0;
    if (mounting)
    {
        const double arc = smooth(.028, .598, age);
        weight = smooth(.0, .125, age) * smooth(.621, .443, age);
        if (boardingStyle == Boarding::Vault)
            clip = Acting::at<H>(Cue::LarkVaulting, 18. + 59. * arc);
        else if (boardingStyle == Boarding::RunningVault)
        {
            // The trailing knee folds up as the planted foot drives
            // her clear. Keep the end of the same two-handed vault.
            clip = Acting::at<H>(Cue::LarkLiftaway, 15. + 46. * arc);
            clip.blend(Acting::at<H>(Cue::LarkVaulting, 21. + 56. * arc), smooth(.056, .583, arc));
            weight *= smooth(.031, .173, age);
        }
        else if (boardingStyle == Boarding::Gather)
        {
            // Recover the fallen broom from below knee height.
            clip = Acting::at<H>(Cue::LarkLiftaway, 92. - 71. * arc);
            clip.blend(Acting::at<H>(Cue::LarkVaulting, 28. + 47. * arc), smooth(.28, .671, arc));
        }
        else
        {
            clip = Acting::at<H>(Cue::LarkStepoff, 77. - 67. * arc);
            mirror = !mirror;
        }
        feet = .71 * smooth(.117, .41, age);
        hands = .783;
        vertical = .512;
        spread = 1. - arc;
    }
    else if (collision.hit)
    {
        const double after = smooth(.0, .211, jumping ? age : vaultTime + age);
        clip = reaction(arrival, 1., after, (collision.normal | (Z ^ forwardOf(startYaw))) < .0);
        mirror = false;
        weight = .996;
        feet = .52;
        vertical = .3;
        spread = 1. - .59 * after;
    }
    else if (separate)
    {
        // A running stumble can still be tucked. A harder stop
        // extends the arms before the free limbs take over.
        const bool roll = arrival == Arrival::Roll;
        const double t = flight * .78 + smooth(.0, .119, land) * .22;
        clip = Acting::at<H>(Cue::LarkCheckfall, 51. + 23. * t);
        if (roll)
        {
            clip.blend(Acting::at<H>(Cue::LarkSoftstep, 18. + 12. * t), .65 * smooth(.83, .28, t));
            clip.blend(Acting::at<H>(Cue::LarkTurnaway, 12. + 17. * t), .47 * smooth(.34, .91, t));
        }
        feet = roll ? .627 : .31;
        spread = .37 + .62 * sin(UE_PI * t);
        vertical = .677;
    }
    else
    {
        // Retiming is keyed to the predicted ballistic flight and
        // re-anchored to the actual touchdown, independently of speed.
        if (arrival == Arrival::Step)
        {
            clip = Acting::at<H>(Cue::LarkStepoff, 11. + 40. * flight + 38. * sat(land / .562));
            weight = smooth(.576, .191, land);
            feet = .883;
        }
        else if (arrival == Arrival::Hop)
        {
            clip = Acting::at<H>(Cue::LarkJumpdown, 15. + 55. * flight + 40. * sat(land / .539));
            weight = smooth(.54, .18, land);
            feet = .828;
            spread = smooth(.43, .856, flight) * (1. - contact);
        }
        else
        {
            clip = Acting::at<H>(Cue::LarkLiftaway, 14. + 44. * flight + 31. * sat(land / .38));
            clip.blend(Acting::at<H>(Cue::LarkGallop, 44. + 4. * flight + 24. * land),
                       .834 * smooth(.68, 1., flight) * smooth(.29, .154, land));
            feet = .788;
            weight = smooth(.377, .123, land);
        }
        // Preserve the toe placement of a weight-bearing foot. The
        // torso can continue the captured compression after contact.
        feet *= jumping ? 1. - .83 * smooth(.792, 1., flight) : .17 * smooth(.199, .0, land);
        vertical = jumping ? .36 : .36 + .492 * smooth(.0, .127, land);
    }
    if (weight <= .0)
        return;
    if (mirror)
        Acting::SeatMotion::mirror(clip);
    layer(v.rider, p, clip, hip * weight, weight, hands * weight, feet * weight, spread, vertical);
    // The actor's knees were either side of a narrow rail. Stay wide
    // while the real saddle and Pip clear the near boot.
    const double sweep = mounting ? smooth(.097, .45, age) : smooth(.85, .19, flight);
    for (int i = 0; i < 2; ++i)
    {
        auto &leg = p.side[i];
        const double s = i ? 1. : -1.;
        leg.ankle.Y += s * sweep * FMath::Max(.0, .263 - s * leg.ankle.Y);
        leg.knee.Y += s * sweep * FMath::Max(.0, .218 - s * leg.knee.Y);
        if (!mounting && !separate)
        {
            // Let the hands open away from the skirt while its split
            // panels take up the boot's lateral motion. On landing let
            // the outer elbow trail the torso through compression.
            const double freedom = smooth(.07, .417, flight) * smooth(.316, .0, land);
            const double near = smooth(.28, .07, leg.wrist.Z - p.seat.Z);
            leg.wrist.Y += s * (.036 + .068 * near) * freedom;
            leg.wrist += V(.112, .015 * s, .194) * (freedom * near);
            leg.collar.Y += s * .025 * freedom * smooth(.95, .67, flight);
            leg.pole.Y += s * .274 * freedom;
        }
        if (mounting)
        {
            const double near = smooth(.263, .084, leg.wrist.Z - p.seat.Z);
            const double push = near * smooth(.035, .163, age) * smooth(.443, .328, age);
            leg.wrist += V(.049, .081 * s, .111) * push;
            leg.collar.Y += .019 * s * push;
            leg.pole.Y += .141 * s * push;
        }
        if (collision.hit && (arrival == Arrival::Wall || arrival == Arrival::Shoulder ||
                              arrival == Arrival::Bank))
        {
            const double high = smooth(.244, .542, leg.wrist.Z - p.seat.Z);
            const double brace = high * smooth(.0, .096, jumping ? age : vaultTime + age);
            leg.wrist.X += .151 * brace;
            leg.wrist.Y += s * .133 * brace;
            leg.pole.Y += s * .277 * brace;
        }
    }
}

void Doorstep::recall(const FValley &v, Posture &p) const
{
    const double t = summonTime();
    if (t < .0 || t > FinishHat)
        return;
    // Catch the spinning brim on a cupped palm. In the reference the
    // headwear is narrow. Open the elbow for the wider felt silhouette.
    const double reach = smooth(.0, .51, t), raise = smooth(.677, 1.012, t);
    const double tip = smooth(1.046, 1.263, t);
    const double letGo = smooth(1.302, FinishHat, t);
    const double w = reach * (1. - letGo);
    auto take = Acting::at<H>(Cue::LarkFlutter, 10. + 15. * reach + 35. * smooth(.55, .781, t) +
                                                  13. * raise + 21. * tip + 19. * letGo);
    take.blend(Acting::at<H>(Cue::LarkSethat, 21. + 22. * reach + 29. * raise + 26. * tip + 18. * letGo),
               .694 * smooth(.526, .824, t));
    take.blend(Acting::at<H>(Cue::LarkCollect, 6. + 21. * reach), .538 * smooth(.837, .59, t));
    // The lower spine has just borne her weight on a slope. Keep
    // that base, pass the larger reach to the shoulders and let the
    // free arm swing outside the bag strap and the gathered skirt.
    const auto restArm = p.side[0];
    layer(v.rider, p, take, .0, .28 * w, w, .0, .647 - .39 * raise, .0);
    auto &freeHand = p.side[0];
    freeHand.wrist = FMath::Lerp(freeHand.wrist, restArm.wrist, .501 * w);
    freeHand.wrist.Y = FMath::Lerp(freeHand.wrist.Y, FMath::Min(freeHand.wrist.Y, -.333), reach * (1. - letGo));
    freeHand.wrist.X += .093 * w;
    freeHand.pole += V(-.047, -.373, .0) * w;
    freeHand.collar = FMath::Lerp(freeHand.collar, restArm.collar, .614 * w);
    auto &hand = p.side[1];
    const double turn = smooth(.63, .979, t);
    V palm = FMath::Lerp(V(.347, .423, .338), V(.123, .349, .787), raise);
    // Lead the brim up and over the curls. Moving slightly towards
    // the shoulder leaves the elbow bent at the top of the lift.
    const double sweep = smooth(.816, .916, t) * smooth(.992, .927, t);
    palm.Z += .011 * sin(UE_PI * raise) - .151 * tip + .034 * sweep;
    palm.Y -= .023 * sweep;
    hand.collar.Z += .014 * sweep;
    palm.X += .104 * sin(UE_PI * turn);
    palm.Y += .082 * sin(UE_PI * raise) + .032 * tip;
    // The brim reaches past the far edge of her hand. When she rises
    // facing uphill, catch higher and closer to the downhill shoulder
    // so the rim clears the bank before her arm starts to lift.
    if (!deck && raise < 1.)
    {
        const V normal = frame(v).GetRotation().UnrotateVector(footNormal(v, v.pos.X, v.pos.Y, .476));
        const double slope = (.312 * normal.Size2D() - .55 * normal.X - .62 * normal.Y) /
                             FMath::Max(.4, normal.Z);
        const double hill = smooth(.302, .603, slope) * smooth(.923, .161, raise);
        palm += (V(normal.X, normal.Y, .0).GetSafeNormal() * .089 + Z * .177) * hill;
    }
    const double grasp = smooth(.211, .55, t) * (1. - letGo);
    hand.wrist = FMath::Lerp(hand.wrist, p.seat + palm, grasp);
    // Clear the flared hem as the fingers release the brim. The
    // forearm opens out before the wrist turns down, then comes to
    // rest beside the coat instead of cutting straight across the hip.
    const double recoil = smooth(.19, .727, letGo) * smooth(1., .889, letGo);
    hand.wrist.Y += .1 * recoil;
    hand.wrist.Z -= .031 * smooth(.088, .245, letGo) * smooth(.614, .418, letGo);
    hand.offer = grasp;
    hand.pole += V(-.38, .431, .0) * grasp;
    const V fingers = FMath::Lerp(V(.847, .147, .147), V(-.087, -.917, .057), turn);
    const auto &chain = v.rider.limb[1];
    const int mid = chain.digit[2][0];
    const V bind = mid < 0 ? X : v.rider.rest(mid) - v.rider.rest(chain.wrist);
    const V from = hand.handTurn.RotateVector(bind).GetSafeNormal(1.e-8, X);
    hand.fingers = (FMath::Lerp(hand.fingers, fingers, grasp) + Y * (.409 * recoil))
                       .GetSafeNormal(1.e-8, X);
    hand.handTurn = FQuat::FindBetweenNormals(from, hand.fingers) * hand.handTurn;
    hand.curl = FMath::Lerp(hand.curl, .138 + .117 * smooth(.439, .675, t) - .21 * tip, w);
    hand.spread = FMath::Lerp(hand.spread, .375 - .12 * raise, w);
    p.head = FRotator((-12.4 * (1. - raise) - 6.1 * tip) * w, 23. * (1. - raise) * w, 3.4 * tip * w)
                 .Quaternion() * p.head;
}
