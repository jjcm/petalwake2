#pragma once
#include "SpringGeometry.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace Spring
{
// R is the support for living turf, G meltwater, B spring growth, A broken
// stone. Keep the lookup in metres so seeds, pigment and debris agree on
// both sides of a plot boundary. See Tools/Botany/thaw.py.
struct Snowbed
{
    static constexpr int Side = 2048;
    TArray64<uint8> cells;
    void load()
    {
        FString path = FPaths::ProjectContentDir() / TEXT("Valley/Thaw.pwv");
        if (!FFileHelper::LoadFileToArray(cells, *path) || cells.Num() != 4 * Side * Side)
            UE_LOG(LogTemp, Fatal, TEXT("Missing snowbed field. See Tools/Botany/thaw.py"));
    }
    const FColor &pixel(int u, int v) const
    {
        return reinterpret_cast<const FColor *>(cells.GetData())[u + Side * v];
    }
    C sample(double x, double y) const
    {
        double u = (x + 2304.) * .5, v = (y + 2048.) * .5;
        if (u < 0. || v < 0. || u >= Side - 1 || v >= Side - 1 || cells.IsEmpty())
            return C(0, 0, 0, 0);
        int i = int(u), j = int(v);
        auto row = [&](int n) {
            return blend(pixel(i, n).ReinterpretAsLinear(), pixel(i + 1, n).ReinterpretAsLinear(), u - i);
        };
        return blend(row(j), row(j + 1), v - j);
    }
};
} // namespace Spring
