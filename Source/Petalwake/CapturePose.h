#pragma once

#include "Doorstep.h"
#include "SeatMotion.h"

namespace Acting
{
using Spring::Doorstep;
// Build a complete pose from the solved bone angles. Positions in the
// two cameras are relative to the actor's own hip height. Keep the
// crouch and the timing of the filmed weight transfer. Adjust the
// support points on the actual terrain in the second pass.
inline Posture captured(const PlayerRig &actor, const Performance &clip)
{
    using H = Acting::Human;
    Posture p;
    p.performance = 1.;
    p.seat = clip[H::Shift] * actor.saddle.Z + actor.saddle - Doorstep::HipHeight * Z;
    p.seat.Y -= actor.rest(actor.centre).Y;
    p.pelvis = Acting::orient(clip[H::Pelvis]);
    p.abdomen = Acting::orient(clip[H::Abdomen]);
    p.trunk = Acting::orient(clip[H::Trunk]);
    p.nape = Acting::orient(clip[H::Neck]);
    p.head = Acting::orient(clip[H::Look]);
    for (int i = 0; i < 2; ++i)
    {
        const auto &l = actor.limb[i];
        auto &s = p.side[i];
        auto point = [&](H k) { return clip.side(k, i); };
        V hip = p.seat + p.pelvis.RotateVector(actor.rest(l.hip) - actor.saddle);
        const double length =
            V::Dist(actor.rest(l.hip), actor.rest(l.knee)) + V::Dist(actor.rest(l.knee), actor.rest(l.ankle));
        s.ankle = hip + length * point(H::LeftAnkle);
        s.knee = hip + length * point(H::LeftKnee);
        s.shoe = Acting::orient(point(H::LeftFoot));
        const double arm = l.lower + l.upper;
        s.collar = (arm * point(H::LeftShoulder)).GetClampedToMaxSize(.041);
        s.wrist = Acting::shoulder(actor, p, i) + arm * point(H::LeftWrist);
        s.pole = Acting::pole(point(H::LeftElbow), point(H::LeftWrist), i ? 1. : -1.);
        s.fingers = point(H::LeftFingers);
        s.armTurn = Acting::orient(point(H::LeftArmTurn));
        s.elbowTurn = Acting::orient(point(H::LeftElbowTurn));
        s.handTurn = Acting::orient(point(H::LeftHandTurn));
        Acting::fingers(s, clip, i, 1.);
        s.thighTurn = Acting::orient(point(H::LeftThighTurn));
        s.shinTurn = Acting::orient(point(H::LeftShinTurn));
    }
    return p;
}
} // namespace Acting
