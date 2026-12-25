#pragma once
#include "Blocking.h"

namespace Acting
{
// In the filmed riding takes Lark starts astride a stationary guide.
// Subtract that first pose before transferring her movement onto the
// live broom. The flight model already supplies tilt and acceleration.
struct SeatMotion
{
    using H = Human;
    Performance track;
    Performance greeting;
    V weight, back, hips, look;
    double salute;

    static void mirror(Performance &p)
    {
        // Reflection across the sagittal plane. Angular displacement
        // is axial, so its X and Z components change sign.
        auto reflect = [](V &v, bool angular) { v *= angular ? V(-1., 1., -1.) : V(1., -1., 1.); };
        reflect(p[H::Shift], false);
        reflect(p[H::Lean], false);
        for (H k : {H::Pelvis, H::Abdomen, H::Trunk, H::Look, H::Neck})
            reflect(p[k], true);
        for (int k = int(H::LeftShoulder); k < int(H::RightShoulder); ++k)
        {
            constexpr int step = int(H::RightShoulder) - int(H::LeftShoulder);
            Swap(p.data[k], p.data[k + step]);
            // The digit curves are scalar joint angles and confidences.
            if (k >= int(H::LeftThumbFold))
                continue;
            const bool angular = k == int(H::LeftFoot) || k >= int(H::LeftArmTurn);
            reflect(p.data[k], angular);
            reflect(p.data[k + step], angular);
        }
    }

    SeatMotion(double t, double breeze, double fast, double push, double bank, double wave, double sinceDrop,
               int destination)
        : salute(wave)
    {
        const auto ref = at<H>(Cue::LarkFlight, 0.);
        auto delta = [&](Performance p, Cue cue) {
            const auto start = at<H>(cue, 0.);
            for (int j = 0; j < int(H::Count); ++j)
                p.data[j] -= start.data[j];
            return p;
        };
        auto scan = delta(sustain<H>(Cue::LarkCruise, t * 16.74, 4., 122., 21.), Cue::LarkCruise);
        auto bounce = delta(sustain<H>(Cue::LarkCanter, t * 24., 38., 122., 17.), Cue::LarkCanter);
        auto race = delta(sustain<H>(Cue::LarkFlight, t * 17.1, 21., 82., 17.), Cue::LarkFlight);
        // Take the first bow as the wind arrives, then let the elbows
        // and shoulders seek a balance point through sustained flight.
        auto enter = delta(at<H>(Cue::LarkFlight, 23. * breeze), Cue::LarkFlight);
        enter.blend(race, Spring::smooth(.07, .733, fast));
        track = scan;
        track.blend(bounce, .171 + .351 * breeze + .364 * push);
        track.blend(enter, .714 * breeze + .093 * fast);
        const double angle = Spring::sat(fabs(bank));
        if (angle > .0001)
        {
            auto banked =
                delta(at<H>(Cue::LarkBalance, 4. + 38. * angle + 4.9 * sin(t * 2.04) * angle), Cue::LarkBalance);
            if (bank < 0.)
                mirror(banked);
            track.blend(banked, .83 * Spring::smooth(.017, .817, angle));
        }
        weight = track[H::Shift] * V(.201, .31, .217);
        const V lean = track[H::Lean];
        const V turn = track[H::Trunk];
        // A small amount of counter-roll comes from her shoulders,
        // most of a corner comes from her weight on the shaft.
        back = V(.227 * turn.X - .153 * lean.Y, .194 * turn.Y + .138 * lean.X - .128 * breeze, .328 * turn.Z);
        hips = track[H::Pelvis] * V(.21, .094, .234);
        hips.Y -= .062 * breeze;
        look = track[H::Look] * V(.192, .264, .368 - .194 * breeze);
        look.Y -= .129 * breeze;
        if (salute > .0)
        {
            // One take reaches out to the person, the other glances
            // back and waves. Leave the catcher visible down the right.
            double frame = 9. + 55. * Spring::smooth(.05, 1.709, sinceDrop);
            greeting = at<H>(Cue::LarkWave, frame);
            greeting.blend(at<H>(Cue::LarkCheer, frame), destination % 3 == 2 ? .786 : .237);
            V chest = greeting[H::Trunk] - ref[H::Trunk];
            back += chest * V(.167, .18, .296) * salute;
            look += (greeting[H::Look] - ref[H::Look]) * V(.302, .231, .178) * salute;
        }
        // Restore absolute arm directions in the new pose.
        for (int k = int(H::LeftShoulder); k < int(H::Count); ++k)
            track.data[k] += ref.data[k];
    }
    void arm(const PlayerRig &actor, Posture &posture, int i) const
    {
        auto &side = posture.side[i];
        const double sign = i ? 1. : -1.;
        auto played = [&](const Performance &data) {
            return pole(data.side(H::LeftElbow, i), data.side(H::LeftWrist, i), sign);
        };
        V direction = played(track);
        direction.Y = sign * FMath::Max(.316, sign * direction.Y);
        side.pole = FMath::Lerp(side.pole, direction, .471);
        // A locked elbow forces the forearm through the harness at
        // the bottom of a bank. Let the clavicle lead the hand and
        // turn the elbow away, keeping a little bend in the joint.
        const auto &chain = actor.limb[i];
        V toGrip = side.wrist - shoulder(actor, posture, i);
        double length = toGrip.Size();
        double deficit = length - (chain.upper + chain.lower - .044);
        double urge = .5 * (deficit + sqrt(deficit * deficit + .000182));
        double hold = i ? (1. - salute) : 1.;
        V out = posture.trunk.RotateVector(Y * sign);
        side.collar = hold * (toGrip.GetSafeNormal() * FMath::Min(.072, urge) +
                              out * (.013 + .012 * smooth(.193, .407, length)));
        // When the inside glove reaches across the breastbone,
        // bring that shoulder forward. A purely lateral correction
        // locks the elbow before the wrist reaches the leather grip.
        const double cross = smooth(.114, .226, -(toGrip | out));
        side.collar += cross * hold * (posture.trunk.RotateVector(X) * .021 + out * .009);
        side.pole += hold * out * (.286 + .559 * smooth(.218, .431, length) + cross * .254);
        // When the other hand waves, this elbow carries the weight
        // while the sleeve slides over the top of the riding skirt.
        if (!i && salute > .0)
        {
            const double close = salute * smooth(.236, .147, side.wrist.Z);
            side.pole += out * (.143 * close);
            side.collar += out * (.009 * close);
        }
        if (!i || salute <= .0)
            return;
        Acting::fingers(side, greeting, i, salute);
        // The left hand remains fixed. Keep the waving glove outside
        // the brim for the raised part of the gesture, then resolve both
        // segments using the lengths of the actual imported arms.
        const auto &arm = actor.limb[i];
        V target = shoulder(actor, posture, i) +
                   greeting[H::RightWrist].GetClampedToMaxSize(.954) * (arm.upper + arm.lower);
        target.Y = FMath::Max(.403, target.Y);
        V elbow = played(greeting);
        V cue = greeting[H::RightFingers].GetSafeNormal(1.e-12, Z);
        side.wrist = FMath::Lerp(side.wrist, target, .796 * salute);
        side.pole = FMath::Lerp(side.pole, elbow, .641 * salute);
        side.fingers = FMath::Lerp(side.fingers, cue, .773 * salute);

        // A fixed height above the broom does not clear the hat when
        // the rider turns to look at the recipient. Carry the wave
        // out around the rolled edge in the moving head frame. Leave
        // the leading shoulder and wrist free to rise on the outside.
        const FQuat &head = posture.head;
        const FQuat neck = FQuat::Slerp(posture.trunk, head, .72);
        const V pivot = shoulder(actor, posture, i) - side.collar +
                        posture.trunk.RotateVector(actor.rest(actor.neck) - actor.rest(arm.arm)) +
                        neck.RotateVector(actor.rest(actor.skull) - actor.rest(actor.neck)) +
                        head.RotateVector(V(.018, .010, .034));
        V palm = head.UnrotateVector(side.wrist - pivot);
        const double opened = smooth(.151, .531, salute);
        const double high = opened * smooth(-.228, -.064, palm.Z);
        if (high <= .0)
            return;
        const V radial = V(palm.X, palm.Y, .0).GetSafeNormal(1.e-10, Y);
        auto soft = [](double v, double w) { return .5 * (v + sqrt(v * v + w * w)); };
        const double extent = palm | radial;
        palm += radial * (high * soft(.422 - extent, .019));
        palm.Z -= high * .84 * soft(palm.Z - .118, .031);
        side.wrist = pivot + head.RotateVector(palm);
        // Let the elbow lead the way out. Tip the fingers away only
        // when their sweep would return through the crown.
        const V outwards = head.RotateVector(radial);
        side.pole = FMath::Lerp(side.pole, outwards - head.RotateVector(Z) * .788, .826 * high);
        V fingers = side.fingers.GetSafeNormal(1.e-12, Z);
        const double inward = -(outwards | fingers);
        const double allowed = .092 + .28 * smooth(.014, .166, palm.Z);
        side.fingers = FMath::Lerp(side.fingers, fingers + outwards * soft(inward - allowed, .049), high);
    }
};
} // namespace Acting
