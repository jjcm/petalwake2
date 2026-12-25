#pragma once
#include "SpringGeometry.h"

namespace Livery
{
using namespace Spring;
// Tailor uses the fourth vertex channel as a surface finish. The darkest
// leathers have a smooth burnished edge, the coat and hat are brushed wool.
inline C felt(int rgb)
{
    return tint(dye(rgb), 1, .87);
}
inline C hideColor(int rgb)
{
    return tint(dye(rgb), 1, .46);
}
inline C metal(int rgb)
{
    return tint(dye(rgb), 1, .155);
}
inline C piping()
{
    return felt(0xffcd72);
}
inline C brass()
{
    return metal(0xf7b64b);
}
inline C teal()
{
    return felt(0x116379);
}
inline C ink()
{
    return felt(0x102e49);
}
inline C poppy()
{
    return felt(0xc22b23);
}
inline C hazel()
{
    return hideColor(0x45222b);
}
inline C conker()
{
    return hideColor(0x7b3324);
}
inline C flax()
{
    return felt(0xffe9bd);
}
inline V shaft(double x)
{
    return V(x, .012 * sin(x * 4),
             .011 * cos(6 * x) + .113 * smooth(.014, .34, x) + .079 * smooth(.76, 1.37, x) -
                 .034 * smooth(-.77, -1.15, x));
}

// Left and right gloves have different bind poses. Fit them separately
// and rotate the whole grasp with the leather as the hands slide.
struct Grasp
{
    V wrist;
    FQuat joint[16]; // wrist, three joints per digit starting at the thumb
};
#include "GloveFit.inl"

inline FQuat handleFrame(double side, double slide)
{
    double x = .347 + side * .052 - slide;
    return FRotationMatrix::MakeFromXZ(shaft(x + .029) - shaft(x - .029), Z).ToQuat();
}

inline V grip(double side, double slide)
{
    return shaft(.347 + side * .052 - slide) + handleFrame(side, slide).RotateVector(Gloves[side > 0].wrist);
}
} // namespace Livery
