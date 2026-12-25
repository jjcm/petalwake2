#pragma once

#include "Ensemble.h"
#include "DrapeShell.h"

namespace Spring
{
struct PleatedSurface;
// A cut panel, open over the knees. Coordinates run from the right
// front edge to the left and from the waistband down to the hem.
struct RidingSkirt
{
    static constexpr int Across = 40, Down = 8, Count = (Across + 1) * (Down + 1);
    struct Thread
    {
        V point, velocity, drape;
        double warp, weft;
    };
    Thread net[Across + 1][Down + 1];
    TSharedPtr<PleatedSurface> pleats;
    FString report;
    // On the delivery round the rear draw tapes gather the centre
    // of the train clear of the passenger. Contact follows her pose.
    struct Pillion
    {
        double gather = 0., pressure = 0.;
        V brow = V::ZeroVector, shoulder = V::ZeroVector, pad = V::ZeroVector;
        double clearance(V node) const;
    } passenger;
    bool sewn = false;
    FQuat basis = FQuat::Identity;
    V lastSpeed = V::ZeroVector;
    double wave = 0., breadth = 0., stretch = 0., flutter = 0.;
    void step(const Posture &body, const PlayerRig &actor, const V (&hips)[2], const FQuat &orientation, V air,
              V speed, double riding, double stride, double dt, double seconds, V ground, V groundNormal,
              double rolling, const DrapeShell::Footing &floor, bool testing);
    V sample(double u, double v) const;
    TArray<FVector3f> surfaceProbe, patternProbe;
    void tailor(Geo &cloth, bool capture);
};
} // namespace Spring
