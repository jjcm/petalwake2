#pragma once
#include "Valley.h"

namespace Spring::Waterline
{
// A reach of broken water is determined by the intersection of the
// current with the actual surfaces of the rocks. Each segment carries
// a horizontal outward normal, so the shader knows which way the river
// runs relative to this part of the bank.
struct Segment
{
    FVector2f a, b, normal;
    float energy;
};
struct Tile
{
    FIntPoint at;
    TArray<int32> parts;
};
struct Survey
{
    FValley &valley;
    TArray<Segment> edges;
    TArray<Tile> tiles;
    TMap<FIntPoint, int32> book;
    int stones = 0, pebblesAtWater = 0, carvings = 0;
    double began;
    bool active;
    explicit Survey(FValley &world);
    void pebbles(const Geo &g, const TArray<FTransform> &group);
    void intersect(const TArray<V> &points, const TArray<int32> &triangles, const TArray<FTransform> &group);
    void add(V a, V b, V origin, float energy);
    void publish();
};
} // namespace Spring::Waterline
