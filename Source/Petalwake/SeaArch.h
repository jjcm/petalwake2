#pragma once
#include "SpringGeometry.h"

namespace Spring
{
// This portion of the coast can have *two* open air columns at the same
// XY address. Only the flight planner uses the broad top/bottom profile.
// Exact contact and the camera boom query the distance to the closed rock.
struct SeaArch
{
    struct Header
    {
        char tag[4];
        int32 nx, ny, nz, points, tris;
        float lowZ, lowV, lowU, pitch, centerX, centerY, bearing;
    } info{};
    TArray<uint8> field, profile;
    V center = V::ZeroVector, along = X, across = Y;
    V local(V p) const
    {
        V d = p - center;
        return V(d | across, d | along, p.Z);
    }
    V world(double u, double v, double z) const
    {
        return center + u * across + v * along + z * Z;
    }
    bool nearby(V p, double margin = 0.) const
    {
        return fabs(p.X - center.X) < 109. + margin && fabs(p.Y - center.Y) < 109. + margin &&
               p.Z < 86. + margin && !field.IsEmpty();
    }
    static constexpr double Outside = 15.875;
    static constexpr double Room = 2.76;
    double distance(V p) const;
    V gradient(V p) const;
    double cap(V p, bool bottom = false) const;
    double viewDistance(V start, V end) const;
    bool useOpening(V p, V ahead, double speed) const;
    V corridor(V p, V ahead, double speed) const;
    void guide(V start, V &end, double minZ, double dt, double &lift) const;
    void load(Geo &g);
};
} // namespace Spring
