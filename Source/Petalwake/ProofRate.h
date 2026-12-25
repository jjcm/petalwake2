#pragma once

#include "CoreMinimal.h"

namespace Spring
{
// Unreal's -FPS switch does not override the fixed tick interval in
// Shipping. A filmed study needs a matching world tick for motion blur,
// wind materials and skinned motion. An accelerated trial can advance
// many simulation steps in one engine tick, so leave that clock alone.
inline int filmRate(const TCHAR *cmd)
{
    int hz = 0;
    if (!FParse::Param(cmd, TEXT("Study")) || FParse::Param(cmd, TEXT("SimOnly")) ||
        !FParse::Value(cmd, TEXT("FilmHz="), hz))
        return 0;
    if (hz < 30 || hz > 120 || 48000 % hz)
        UE_LOG(LogTemp, Fatal, TEXT("FilmHz must divide 48000 and be in [30, 120]"));
    return hz;
}
} // namespace Spring
