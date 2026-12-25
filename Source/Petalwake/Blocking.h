#pragma once

#include "Acting.h"
#include "Ensemble.h"

// Retarget in component space. The two camera takes supply the timing,
// weight shifts and bends. Gameplay owns absolute position, eye contact,
// and contacts with the ground, a parcel, the cat and the broom.
namespace Acting
{
using Spring::PlayerRig;
using Spring::Posture;
using Spring::sat;
using Spring::smooth;
using Spring::X;
using Spring::Y;
using Spring::Z;

inline V shoulder(const PlayerRig &actor, const Posture &p, int i)
{
    return actor.chest(p, actor.limb[i].arm) + p.side[i].collar;
}

inline V pole(V elbow, V wrist, double sign)
{
    const V axis = wrist.GetSafeNormal(1.e-12, -Z);
    V bend = elbow - (elbow | axis) * axis;
    // Straight arms provide almost no evidence about the elbow plane.
    // Ease back to a relaxed pole behind and outside the body.
    const V fallback = V(-.64, .518 * sign, -.367);
    const V guide = (fallback - axis * (fallback | axis)).GetSafeNormal(1.e-12, sign * Y);
    const double blend = smooth(.018, .117, bend.Size());
    return FMath::Lerp(guide, bend.GetSafeNormal(1.e-12, guide), blend).GetSafeNormal(1.e-12, guide);
}

inline void fingers(Posture::Side &side, const Performance &clip, int i, double weight)
{
    // Missing hand observations are zero, including during a crossfade.
    // Mix the premultiplied tracks in exactly the same phase as the arm.
    static_assert(int(Human::LeftFan) - int(Human::LeftThumbFold) == 5);
    for (int j = 0; j < 6; ++j)
    {
        auto k = Human(int(Human::LeftThumbFold) + j);
        side.captured[j] = FMath::Lerp(side.captured[j], clip.side(k, i), sat(weight));
    }
}

// All arm coordinates are fractions of this actor's upper arm + forearm.
// Limit reach before the IK pass instead of scaling the forearm bones.
inline void performArm(const PlayerRig &actor, Posture &p, const Performance &clip, int i, double weight,
                       FQuat facing = FQuat::Identity)
{
    using H = Human;
    auto &s = p.side[i];
    const double sign = i ? 1. : -1.;
    const auto &arm = actor.limb[i];
    const double span = arm.upper + arm.lower;
    const auto space = [&](H k) { return facing.RotateVector(clip.side(k, i)); };
    Acting::fingers(s, clip, i, weight);
    const V joint = shoulder(actor, p, i);
    V wrist = space(H::LeftWrist);
    V elbow = space(H::LeftElbow);
    const double folded = smooth(-.46, -.811, wrist.Z);
    double outside = FMath::Lerp(-.159, .222, folded);
    // Preserve the bent elbow's point of view while keeping hanging
    // wrists away from the hip, apron, travelling coat and satchel.
    wrist.Y = sign * FMath::Max(sign * wrist.Y, outside);
    elbow.Y = sign * FMath::Max(sign * elbow.Y, .076 * folded);
    V reach = wrist.GetClampedToMaxSize(.993);
    V shrug = (space(H::LeftShoulder) * span).GetClampedToMaxSize(.024);
    s.collar = FMath::Lerp(s.collar, shrug, weight);
    s.wrist = FMath::Lerp(s.wrist, joint + shrug + reach * span, weight);
    s.pole = FMath::Lerp(s.pole, pole(elbow, reach, sign), weight);
    V target = space(H::LeftFingers).GetSafeNormal(1.e-10, reach);
    V forearm = (reach - elbow).GetSafeNormal(1.e-10, target);
    // Optical tracking is least reliable at the fingertips. Restrict
    // flexion relative to the forearm without stiffening the whole arm.
    V fingers = FMath::Lerp(forearm, target, .28 + .568 * smooth(-.12, .671, forearm | target));
    s.fingers = FMath::Lerp(s.fingers, fingers.GetSafeNormal(1.e-10, forearm), weight);
}

inline Performance idle(double seconds)
{
    return sustain<Human>(Cue::LarkIdle, frameAt(Cue::LarkIdle, seconds), 22., 152., 31.);
}

} // namespace Acting
