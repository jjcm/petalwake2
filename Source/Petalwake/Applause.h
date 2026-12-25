#pragma once

// Palm contact markers in the two source films. Both retargeting and
// sound read them in the actor's own receipt clock, even after a flyby.
namespace Spring::Applause
{
inline constexpr double Bravo[] = {12., 18., 24., 30., 37., 43.};
inline constexpr double Snowsun[] = {34., 44., 53., 62.5, 72.};
inline constexpr double BravoRate = 24., SnowRate = 26.25, SnowStart = 6.;

inline double snowFrameAt(double receipt)
{
    return SnowStart + receipt * SnowRate;
}
}
