#pragma once

#include "Doorstep.h"

namespace Spring::Fur
{
// Downsampled points on the two skins. The first weight is implicit.
struct Point
{
    int16 x, y, z;
    uint8 a, b, c, second, third;
};

#include "FurLine.inl"

template <int Count, int Sites>
void sample(const Figure &rig, V root, const FName (&bones)[Count], const Point (&points)[Sites], V (&out)[Sites])
{
    struct Joint
    {
        V offset;
        FQuat angle;
    };
    Joint blend[Count];
    for (int k = 0; k < Count; ++k)
    {
        const int id = rig.bone(bones[k]);
        const auto &joint = rig.joints[id];
        blend[k] = {joint.at - joint.turn.RotateVector(joint.rest - root), joint.turn};
    }
    for (int i = 0; i < Sites; ++i)
    {
        const auto &p = points[i];
        const V at = V(p.x, p.y, p.z) * .0001;
        auto skin = [&](int k) { return blend[k].offset + blend[k].angle.RotateVector(at); };
        const V main = skin(p.a);
        out[i] = main;
        if (p.second)
            out[i] += (skin(p.b) - main) * (p.second / 255.);
        if (p.third)
            out[i] += (skin(p.c) - main) * (p.third / 255.);
    }
}

// The motion take supplies the reaching arc. The fingertips and palm
// follow Pip's moving ears, even while the kitten leans into a stroke.
// Compare nearby points in the vertical direction only. A soft rounded
// footprint lets an ear pass from one finger to the next without a pop.
inline void stroke(PlayerRig &rig, const Kitten &pip, Posture &p, const FTransform &frame, double pet)
{
    if (pet < .43 || pip.pawGame || !pip.ready)
        return;
    V curls[UE_ARRAY_COUNT(Curls)];
    sample(pip, V::ZeroVector, CurlsJoints, Curls, curls);
    const V centre = frame.InverseTransformPosition(100. * pip.pos) * .01;
    const FQuat relative = frame.GetRotation().Inverse() * pip.placement;
    for (V &spot : curls)
        spot = centre + relative.RotateVector(spot);
    // Restrict each search to a few 3 cm columns on the head.
    constexpr int Slots = 16;
    int16 first[Slots], next[UE_ARRAY_COUNT(Curls)];
    for (auto &item : first)
        item = -1;
    const double origin = frame.InverseTransformPosition(pip.crown * 100.).X * .01;
    auto slot = [&](double x) { return FMath::Clamp(8 + FMath::FloorToInt((x - origin) / .03), 0, Slots - 1); };
    for (int i = 0; i < int(UE_ARRAY_COUNT(Curls)); ++i)
    {
        const int id = slot(curls[i].X);
        next[i] = first[id];
        first[id] = int16(i);
    }
    const double stroke = smooth(.626, .81, pip.petTime) * smooth(2.027, 1.884, pip.petTime);
    for (int iteration = 0; iteration < 2; ++iteration)
    {
        rig.play(p, frame, false);
        rig.inherit();
        V palm[UE_ARRAY_COUNT(Glove)];
        sample(rig, rig.saddle, GloveJoints, Glove, palm);
        double press = -.039;
        for (const V &pad : palm)
        {
            const int id = slot(pad.X);
            for (int k = FMath::Max(0, id - 1); k <= FMath::Min(Slots - 1, id + 1); ++k)
            {
                for (int j = first[k]; j >= 0; j = next[j])
                {
                    const V delta = curls[j] - pad;
                    if (delta.Z + .00452 < press)
                        continue;
                    double distance = delta.SizeSquared2D();
                    if (distance < .03 * .03)
                        press = FMath::Max(press, delta.Z + .00452 - 58. * distance);
                }
            }
        }
        double shift = FMath::Max(press, -.028 * stroke) * smooth(.43, .68, pet);
        if (fabs(shift) < .00046)
            break;
        p.side[1].wrist.Z += FMath::Min(.097, shift);
    }
}
} // namespace Spring::Fur
