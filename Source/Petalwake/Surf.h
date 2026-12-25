#pragma once
#include "SpringGeometry.h"

namespace Spring
{
// Two standing and travelling wave fields in quadrature. The water mesh,
// spray sheet and detached droplets all use the same world positions and
// clock. The camera can reverse without resetting the incident waves.
struct CoastalWaves
{
    static constexpr int Width = 1024, Height = 2048;
    static constexpr double West = 608., South = -1024., Fast = 2.173, Slow = 1.532;
    TArray64<uint8> data;

    FVector4d coefficients(const V &p) const
    {
        double x = p.X - West - .5, y = p.Y - South - .5;
        if (data.IsEmpty() || x < 0. || y < 0. || x >= Width - 1. || y >= Height - 1.)
            return FVector4d(0., 0., 0., 0.);
        int i = int(x), j = int(y);
        auto at = [this](int address) {
            const uint8 *b = data.GetData() + address * 4;
            return FVector4d(b[0] - 128., b[1] - 128., b[2] - 128., b[3] - 128.) / 53.;
        };
        int cell = j * Width + i;
        auto row = [&](int head) { return FMath::Lerp(at(head), at(head + 1), x - i); };
        return FMath::Lerp(row(cell), row(cell + Width), y - j);
    }
    double displacement(const V &p, double time, double openSea) const
    {
        double x = p.X - West, y = p.Y - South;
        double weight = smooth(36., 93., FMath::Min(x, Width - x)) * smooth(36., 93., FMath::Min(y, Height - y));
        if (weight <= 0.)
            return openSea;
        FVector4d q = coefficients(p);
        double local = .137 * (cos(Fast * time) * q.X + sin(Fast * time) * q.Y) +
                       .106 * (cos(Slow * time) * q.Z + sin(Slow * time) * q.W);
        return FMath::Lerp(openSea, openSea * .346 + local / sqrt(1. + local * local * 7.9), weight);
    }
};
} // namespace Spring
