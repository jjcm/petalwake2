#pragma once
#include "SpringGeometry.h"

class UTexture2D;
struct FValley;

namespace Workshop
{
// The courtyard sheet has the same knots and triangle diagonal as
// its drawable mesh. All heights here are absolute, in metres.
struct Snowfield
{
    using V = Spring::V;
    static constexpr int Centre = 132, Width = Centre * 2 + 1;
    static constexpr double Spacing = .155;
    static constexpr int Size = 4096;
    static constexpr double Span = 32., Density = Size / Span, Path = -11.;
    V base = V::ZeroVector, along = V::ZeroVector, across = V::ZeroVector;
    TArray<float> levels;
    TArray64<uint8> pressure;
    UTexture2D *texture = nullptr;
    struct Plant
    {
        V last = V::ZeroVector;
        bool planted = false, marked = false;
    } steps[6];
    struct Exhalation
    {
        V at = V::ZeroVector, jet = V::ZeroVector;
        double born = -10., amount = 0.;
    } mist[36];
    int nextCloud = 0;
    double lastCloud[2] = {-10., -10.};
    void condense(FValley &level, Spring::Geo &cards);
    FString report;
    static double coordinate(int i);
    bool nearby(V p) const { return !levels.IsEmpty() && V::DistSquared2D(p, base) < 49. * 49.; }
    V local(V p) const
    {
        V d = p - base;
        return V(d | along, d | across, d.Z);
    }
    double surface(V p) const;
    double cushion(const FValley &level, V p) const;
    static double runnerLine(double x);
    void shape(V origin, FRotator rotation);
    void fit(FValley &level);
    void follow(FValley &level);
    void imprint(V foot, V forward, double scale, bool paw, double weight);
    void transmit(int u, int v, int width);
};
} // namespace Workshop
