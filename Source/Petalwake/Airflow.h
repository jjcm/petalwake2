#pragma once
#include "SpringGeometry.h"
namespace Spring
{
struct Airflow
{
    V v;
    double gust, wave;
    Airflow(V p, double seconds)
    {
        float wx = p.X, wy = p.Y, wt = seconds;
        auto saturate = [](float f) { return FMath::Clamp(f, 0.f, 1.f); };
#include "Breeze.inl"
        v = V(windX, windY, 0.);
        gust = squall;
        wave = pulse;
    }
};
} // namespace Spring
