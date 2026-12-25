#pragma once
#include "SpringGeometry.h"

namespace Spring
{
// Small columns of lifted dust, ice or spray. Each stores the direction
// of its own wake, even through a reversal or a look back at the trail.
struct Spindrift
{
    struct Puff
    {
        V p, v, side, tangent;
        C light;
        double age, life, size, phase;
        int aspect;
        bool wet;
        bool brush = false;
    };
    FRandomStream random{5971};
    TArray<Puff> motes;
    M *mesh = nullptr;
    double carry = 0., straw = 0.;
    void reset()
    {
        motes.Reset();
        carry = straw = 0.;
        random.Reset();
        if (mesh)
            mesh->ClearAllMeshSections();
    }
};
} // namespace Spring
