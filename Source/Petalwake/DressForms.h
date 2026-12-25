#pragma once

#include "Ensemble.h"

namespace Spring::Tailoring
{
#include "DressForms.inl"

struct Palm
{
    struct Pad
    {
        V at;
        double radius;
    };
    Pad pads[31];
    int count = 0;

    Palm(const PlayerRig &rig, int i, int actor)
    {
        const auto &arm = rig.limb[i];
        const V start = rig.wristAt[i];
        const int middle = arm.digit[2][2];
        const double size =
            middle < 0 ? 1. : FMath::Clamp(V::Dist(rig.rest(arm.wrist), rig.rest(middle)) / .166, .86, 1.26);
        pads[count++] = {start, .033 * size};
        for (int d = 0; d < 5; ++d)
        {
            int parent = arm.wrist;
            V at = start;
            FQuat turn = rig.joints[parent].turn;
            for (int k = 0; k < 4; ++k)
            {
                int id = arm.digit[d][k];
                if (id < 0)
                    break;
                at += turn.RotateVector(rig.rest(id) - rig.rest(parent));
                if (k == 0)
                    pads[count++] = {FMath::Lerp(start, at, .55), .029 * size};
                pads[count++] = {at, (k == 0 ? .021 : k == 1 ? .017 : .014) * size};
                if (rig.joints[id].oriented)
                    turn = rig.joints[id].turn;
                if (k == 2)
                    pads[count++] = {at + turn.RotateVector(tipPad[actor][5 * i + d]),
                                     (d == 0 ? .017 : .014) * size};
                parent = id;
            }
        }
    }
};

// Find a free side of the outline at the height of this finger. The
// whole arm takes the correction, so the original finger articulation
// and the bend of the elbow can carry on through the moment of contact.
inline V away(const Palm &hand, const PlayerRig &rig, const Posture &p, int actor, int i)
{
    const V body = rig.rest(rig.centre) - rig.saddle;
    const V head = rig.rest(rig.skull) - rig.saddle;
    const V waist = rig.joints[rig.centre].at;
    V total = V::ZeroVector;
    double deepest = .0;
    for (int j = 0; j < hand.count; ++j)
    {
        const auto &sample = hand.pads[j];
        V point = body + p.trunk.UnrotateVector(sample.at - waist);
        double skull = smooth(head.Z - .123, head.Z, point.Z);
        double skirt = smooth(.21, -.03, point.Z);
        if (skull > .0)
            point = FMath::Lerp(point, head + p.head.UnrotateVector(sample.at - rig.headAt), skull);
        if (skirt > .0)
            point = FMath::Lerp(point, body + p.pelvis.UnrotateVector(sample.at - waist), skirt);
        double band = FMath::Clamp((point.Z - bottom) / bandStep, .0, bands - 1.);
        int lo = FMath::Min(bands - 2, int(band));
        const double r = sample.radius + .005 + (actor == 0 ? .041 : actor == 4 ? .027 : .018) * skirt;
        double gaps[bearings];
        double nearest = -1.;
        int k = 0;
        for (; k < bearings; ++k)
        {
            const double outline =
                FMath::Lerp(double(cut[actor][lo][k]), double(cut[actor][lo + 1][k]), band - lo);
            const double clearance = (outside[k] | point) - outline;
            if (clearance >= r)
                break;
            gaps[k] = clearance;
            nearest = FMath::Max(nearest, clearance);
        }
        if (k != bearings)
            continue;
        V normal = V::ZeroVector;
        const double depth = r - nearest;
        // Share the load across adjacent planes so a turning wrist
        // travels around a curved seam instead of changing facets.
        for (k = 0; k < bearings; ++k)
        {
            double w = FMath::Max(.0, 1. - (nearest - gaps[k]) / .032);
            normal += outside[k] * (w * w);
        }
        const double sign = i ? 1. : -1.;
        V fallback = V(1., sign * .46, .0).GetSafeNormal();
        V axis = normal.GetSafeNormal(1.e-9, fallback);
        // An occluded wrist may have been reconstructed on the far
        // side of the torso. Never pass a hand through the person.
        if (point.X > -.006 && axis.X < .0)
            axis.X = .0;
        if (sign * axis.Y < .0 && fabs(point.Y) < .126)
            axis.Y *= sat(fabs(point.Y) / .126);
        V n = p.trunk.RotateVector(axis.GetSafeNormal(1.e-9, fallback));
        total += n * (depth * depth);
        deepest = FMath::Max(deepest, depth);
    }
    return total.GetSafeNormal(1.e-20) * FMath::Min(.118, deepest * 1.039);
}

// If two fingers would occupy the same space, open the gesture across
// the palm plane. A tiny shift is shared by the two wrists. Leave
// crossed arms, hand-on-heart and applause to their own contact planes.
inline double clearance(const Palm &left, const Palm &right, V axis)
{
    if (V::DistSquared(left.pads[0].at, right.pads[0].at) > .66 * .66)
        return .0;
    double gap = 0.;
    for (int i = 0; i < left.count; ++i)
    {
        const auto &a = left.pads[i];
        for (int j = 0; j < right.count; ++j)
        {
            const auto &b = right.pads[j];
            V line = b.at - a.at;
            double span = line | axis;
            const double wanted = a.radius + b.radius + .006;
            if (span >= wanted || span < -.177)
                continue;
            const double d = FMath::Max(.0, line.SizeSquared() - span * span);
            double support = smooth(.043 * .043 + 3.24 * wanted * wanted, .54 * wanted * wanted, d);
            gap = FMath::Max(gap, (wanted - span) * support);
        }
    }
    return .507 * gap;
}

inline void fit(PlayerRig &rig, Posture &p, const FTransform &world, int actor, double pair)
{
    check(actor >= 0 && actor < int(UE_ARRAY_COUNT(cut)));
    for (int pass = 0; pass < 3; pass++)
    {
        rig.play(p, world, false);
        const Palm hands[2] = {{rig, 0, actor}, {rig, 1, actor}};
        const V span = p.trunk.GetAxisY();
        double gap = pair > 0. ? pair * clearance(hands[0], hands[1], span) : .0;
        bool changed = false;
        for (int i = 0; i < 2; ++i)
        {
            V shift = away(hands[i], rig, p, actor, i) + span * (i ? gap : -gap);
            if (shift.SizeSquared() > .0001 * .0001)
            {
                p.side[i].wrist += shift;
                changed = true;
            }
        }
        if (!changed)
            break;
    }
}
} // namespace Spring::Tailoring
