#pragma once

#include "Watershed.h"
#include "Math/Float16Color.h"

class UTexture2D;
struct FValley;

namespace Spring
{
struct Bud
{
    FVector3f root, tip;
    uint8 kind;
    Bud(const FTransform &transform, int plant);
};

struct Slipstream
{
    struct Slice
    {
        V center, right, up;
        double energy, time;
    };
    TArray<Slice> track;
    void update(const FValley &valley, double dt);
    void draw(Geo &glints, Geo &vapor, const V &eye, const V &ahead, double time) const;
};

// A half-metre stamp is only written as the broom passes. Its world
// address, height and date survive plot recycling and camera changes.
// 1024 m spans more than a full sprint during the bare interval.
struct FlowerTrail
{
    static constexpr int Side = 2048;
    TArray<FFloat16Color> map;
    UTexture2D *texture = nullptr;
    TMap<FIntPoint, TArray<Bud>> ledges;
    FRandomStream random{1277};
    Slipstream columns;
    double epoch = -1., lastCut = -100.;
    int plucked = 0, lifted = 0, newCells = 0, rebloom = 0;
    int carried = 0, spinLeft = 0, spinRight = 0;
    double highest = 0.;
    void plant(FValley &valley);
    void sweep(FValley &valley, V from, double dt);
    void reset(double clock);
    void upload(int x, int y, int width, int height);
    void advance(Fleck &f, double dt, double time);
};
} // namespace Spring
