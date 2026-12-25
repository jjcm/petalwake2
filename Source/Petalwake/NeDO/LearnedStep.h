// Petalwake adaptation of NeDO's pretrained graph optimizer, in C++.
// Upstream github.com/zhojyu/nedo, Apache-2.0. See Content/Credits/NeDO.txt.
// This small interface also compiles without Unreal for numerical checks.
#pragma once

namespace NeDO
{
constexpr int Width = 96;
constexpr int Capacity = 192;
constexpr int Parameters = 113574;
constexpr unsigned Checksum = 0xc93f0abeu;
// Loaded once from the project content archive. Null selects the
// independent numerical fallback if the archive cannot be verified.
const float *model();

struct Mesh
{
    static constexpr int MaxAdjacent = 12;
    int vertices = 0;
    int count[Capacity] = {};
    int adjacency[Capacity][MaxAdjacent] = {};
    unsigned char pinned[Capacity] = {};
    void init(int n)
    {
        vertices = n;
        for (int j = 0; j < n; ++j)
        {
            count[j] = 1;
            adjacency[j][0] = j;
            pinned[j] = 0;
        }
    }
    bool connect(int i, int j)
    {
        if (i < 0 || j < 0 || i >= vertices || j >= vertices || i == j || count[i] == MaxAdjacent ||
            count[j] == MaxAdjacent)
            return false;
        adjacency[i][count[i]++] = j;
        adjacency[j][count[j]++] = i;
        return true;
    }
};

struct Memory
{
    float gradient[Capacity * 3] = {};
    float delta[Capacity * 3] = {};
    float logScale[3] = {-9.21034037f, -9.21034037f, -9.21034037f};
};

// Persistent, private scratch space per simulated garment. No frame allocations.
struct alignas(64) Inference
{
    alignas(64) float x[Capacity * Width], y[Capacity * Width];
    alignas(64) float wide[Capacity * Width * 4], scratch[Capacity * Width];
    // Gradient is dE/dx in metres, XYZ consecutive for each vertex.
    // The caller overwrites memory.delta with accepted displacements after contact.
    void step(const float *parameters, const Mesh &mesh, const float *gradient, Memory &memory);
};
} // namespace NeDO
