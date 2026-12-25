#pragma once
#include "CoreMinimal.h"

namespace Spring
{
// A harp, a small string and woodwind group, and high struck glass.
// All three parts share one clock. Never start a new note in the
// middle of a phrase just because the rider has changed altitude.
struct FirstPost
{
    static constexpr int Frames = 144 * 24000;
    TArray<uint8> data;
    int head = 0;
    bool enabled = true, prepared = false;
    double volume = 0, gain[3] = {}, target[3] = {};

    void prepare(double speed, double height, double sea);
    void next(double (&stereo)[2], double eventLevel);
};
} // namespace Spring
