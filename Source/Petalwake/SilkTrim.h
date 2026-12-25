#pragma once

#include "Valley.h"

namespace Spring::SilkTrim
{
constexpr int Rows = 44, Columns = 6;

inline double notch(double t, double a)
{
    return t * (1. - .041 * smooth(.87, 1., t) * (1. - fabs(a)));
}

using Surface = V[Rows + 1][Columns + 1];
void separate(Surface (&tails)[2], const ScarfFit &fit);
void relaxFolds(Surface &cloth, const ScarfFit &fit, bool whole);
void steadyBinding(SilkSurface &s, Surface (&tails)[2], bool thrown);
bool unfold(Surface (&tails)[2], const ScarfFit &fit);
void facing(int sheet, Surface &weave, const ScarfFit &fit);
} // namespace Spring::SilkTrim
