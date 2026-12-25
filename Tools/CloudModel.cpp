// Offline cumulus lighting baker. One invocation makes one tile. The three
// channels are sun visibility, skylight and thin-cloud forward transmittance.
// Build with Tools/clouds.py. Metres are normalized to the height of the tile.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <vector>

namespace
{
constexpr int N = 512, W = 2 * N, D = 176;
constexpr int area = D * W;
using Row = std::array<float, 3>;
float clamp(float a)
{
    return std::clamp(a, 0.f, 1.f);
}
float mix(float a, float b, float t)
{
    return a + (b - a) * t;
}
float smooth(float x)
{
    x = clamp(x);
    return x * x * (3 - 2 * x);
}
float sq(float x)
{
    return x * x;
}
float ramp(float a, float b, float x)
{
    return smooth((x - a) / (b - a));
}

std::mt19937 gen;
float unit()
{
    return float(gen()) * (1.f / 4294967296.f);
}
float random(float min, float max)
{
    return mix(min, max, unit());
}
constexpr int period = 128;
std::array<float, period * period * period> lattice;
inline float at(int x, int y, int z)
{
    return lattice[((z & 127) * period + (y & 127)) * period + (x & 127)];
}
inline float noise(float x, float y, float z)
{
    int i = std::floor(x), j = std::floor(y), k = std::floor(z);
    float a = smooth(x - i), b = smooth(y - j), c = smooth(z - k);
    auto slice = [&](int w) {
        return mix(mix(at(i, j, w), at(i + 1, j, w), a), mix(at(i, j + 1, w), at(i + 1, j + 1, w), a), b);
    };
    return mix(slice(k), slice(k + 1), c);
}
float billow(float x, float y, float z)
{
    float w = .064f, value = 0;
    for (int level = 0; level < 7; ++level)
    {
        float n = noise(x, y, z);
        value += w * (.38f - std::abs(n) + .28f * n);
        w *= .61f;
        float h = x * 1.41f - y * 1.49f;
        y = y * 1.41f + x * 1.49f;
        x = z * 2.07f;
        z = h;
    }
    return value;
}

struct Cell
{
    float x, y, z, r;
};
std::vector<float> mass(area *N, -.5f);
void lobe(Cell a, float stretch, float top)
{
    float rx = a.r * stretch, ry = a.r * 1.09f, rz = a.r * top;
    int left = std::max(0, int((a.x + 1.f - rx - .23f) * N));
    int right = std::min(W, int((a.x + 1.f + rx + .23f) * N));
    int z0 = std::max(0, int((a.z - rz - .23f) * N));
    int z1 = std::min(N, int((a.z + rz + .23f) * N));
    for (int z = z0; z < z1; z++)
        for (int y = 0; y < D; y++)
        {
            float sum = sq((z / float(N) - a.z) / rz) + sq(((y - D / 2) * .78f / D - a.y) / ry);
            if (sum > sq(1.f + .18f / a.r))
                continue;
            float *out = mass.data() + z * area + y * W;
            for (int x = left; x < right; ++x)
            {
                float d = (1.f - std::sqrt(sum + sq((float(x) / N - 1.f - a.x) / rx))) * a.r;
                out[x] = std::max(d, out[x]);
            }
        }
}

void tower(Cell p, int level)
{
    lobe(p, random(.85, 1.36), random(.87, 1.08));
    if (!level)
        return;
    int children = level == 2 ? 9 : 4;
    for (int h = 0; h < children; h++)
    {
        float a = random(-3.1416, 3.1416), b = random(-.51, 1.48);
        float u = p.r * random(.58f, 1.07f);
        Cell child = {p.x + u * std::cos(a) * std::cos(b), p.y + u * std::sin(a) * std::cos(b),
                      p.z + u * std::sin(b), p.r * random(.26, .57)};
        if (child.z + child.r < .933f && std::abs(child.x) + child.r < .93f)
            tower(child, level - 1);
    }
}

void model(int id)
{
    float tallest[] = {.59, .46, .52, .506, .32, .16, .38, .645};
    float centre[] = {.12, -.34, -.07, .32, -.27, .08, -.54, .215};
    float silhouette = tallest[id];
    lobe({0, 0, .157, .139}, 5.08, .72);
    for (int x = 0; x < 12; x++)
    {
        float mid = (x - 5.5f) * .129f;
        float scale = ramp(1.21f, .027f, std::abs(mid - centre[id])) * random(.21, 1.0);
        float z = .173 + (silhouette - .172) * scale;
        float r = random(.127, .214) * (.84f + scale * .28f);
        if (std::abs(mid) > .59)
            r *= .66;
        float y = random(-.112, .117);
        if (z > .31)
            lobe({mid, y, .5f * (z + .12f), r}, 1.11, (z - .11f) * .66f / r);
        tower({mid, y, z, r}, 2);
    }
    if (id != 5)
    {
        tower({centre[id], -.023f, silhouette, id == 7 ? .188f : .218f}, 2);
        tower({centre[id] - .092f, -.12f, silhouette * .622f, .182f}, 2);
    }
    for (int z = 0; z < N; z++)
        for (int y = 0; y < D; y++)
            for (int x = 0; x < W; x++)
            {
                float &s = mass[z * area + y * W + x];
                if (s < -.117f)
                {
                    s = 0;
                    continue;
                }
                float px = float(x) / N - 1.f, py = (y - D / 2) * .78f / D, pz = z / float(N);
                float fall = ramp(.986, .824, pz) * ramp(.994, .82, std::abs(px)) * ramp(.39, .343, std::abs(py));
                if (s < .165f)
                {
                    float a =
                        px * 7.8f + .8f * noise(px * 6, py * 6, pz * 6) + .276f * noise(px * 22, py * 22, pz * 22);
                    float b = py * 7.8f + .57f * noise(px * 5 + 3, py * 5, pz * 5);
                    float c = pz * 7.8f + .53f * noise(px * 6, py * 6 + 5, pz * 6);
                    s += billow(a, b, c) + .027f * noise(3.4f * px, 3.4f * py, 3.4f * pz);
                }
                float base =
                    .104f + .022f * noise(px * 6, py * 6, pz * 8) + .019f * noise(px * 16, py * 16, pz * 17);
                fall *= ramp(base - .067, base + .07, pz);
                s = ramp(-.017, .067, s) * fall;
            }
}

// Solve two light paths down through horizontal slices. A wider skylight
// field enters from the sides of a lobe, while the sun beam travels further.
float read(const std::vector<float> &grid, float x, float y)
{
    if (x < 0 || y < 0 || x >= W - 1 || y >= D - 1)
        return 1.f;
    int i = int(x), j = int(y);
    const float *r = grid.data() + j * W + i;
    return mix(mix(r[0], r[1], x - i), mix(r[W], r[W + 1], x - i), y - j);
}
void scatter(FILE *fp, bool volume)
{
    // For the fly-through cloud layer store lighting and density as a
    // stack of horizontal slices, from top to bottom. The inexpensive
    // sky-dome path below still integrates the entire depth into one view.
    constexpr int X = 256, Y = 128;
    std::vector<float> plane(X * Y * 4);
    std::vector<unsigned char> output(X * Y * 4);
    std::vector<float> sun(area, 1), sky(area, 1), l(area, 1), h(area, 1);
    std::vector<unsigned char> row(W * 4);
    for (int z = N - 1; z >= 0; --z)
    {
        for (int y = 0; y < D; y++)
            for (int x = 0; x < W; x++)
            {
                int i = y * W + x;
                float d = mass[z * area + i];
                float beam = read(sun, x - .81f, y - .226f);
                float ambient = sky[i];
                if (x > 3 && x < W - 4 && y > 1 && y < D - 2)
                    ambient =
                        .41f * ambient + .1475f * (sky[i - 4] + sky[i + 4] + sky[i - W * 2] + sky[i + W * 2]);
                l[i] = beam * std::exp(-d * 29.f / N);
                h[i] = ambient * std::exp(-d * 12.f / N);
            }
        if (volume)
        {
            for (int y = 0; y < Y; y++)
            {
                int k = int((y + .5f) * D / Y);
                for (int x = 0; x < X; x++)
                {
                    int idx = k * W + 4 * x;
                    int address = (x + y * X) * 4;
                    for (int j = 0; j < 4; j++)
                    {
                        float beam = l[idx + j], top = h[idx + j], d = mass[z * area + idx + j];
                        plane[address + 0] += beam;
                        plane[address + 1] += top;
                        plane[address + 2] += std::sqrt(beam) * (1.f - .52f * d);
                        plane[address + 3] += d;
                    }
                }
            }
            if (z % 4 == 0)
            {
                for (int j = 0; j < X * Y * 4; j++)
                {
                    output[j] = std::round(255.f * clamp(plane[j] * (1.f / 16.f)));
                    plane[j] = 0;
                }
                std::fwrite(output.data(), 1, output.size(), fp);
            }
            sun.swap(l);
            sky.swap(h);
            continue;
        }
        for (int x = 0; x < W; x++)
        {
            float trans = 1, s = 0, ambient = 0, rim = 0;
            for (int y = 0; y < D; y++)
            {
                int idx = y * W + x;
                float d = mass[z * area + idx];
                if (d <= .0001f)
                    continue;
                float a = 1 - std::exp(-d * (38 * .78f / D));
                s += l[idx] * a * trans;
                ambient += h[idx] * a * trans;
                rim += std::sqrt(l[idx]) * (1 - .53f * d) * a * trans;
                trans *= 1 - a;
                if (trans < .001)
                    break;
            }
            float sum = std::max(.0001f, 1 - trans);
            row[4 * x + 0] = std::round(255 * clamp(s / sum));
            row[4 * x + 1] = std::round(255 * clamp(ambient / sum));
            row[4 * x + 2] = std::round(255 * clamp(rim / sum));
            row[4 * x + 3] = std::round(255 * clamp(1 - trans));
        }
        std::fwrite(row.data(), 1, row.size(), fp);
        sun.swap(l);
        sky.swap(h);
    }
}
} // namespace

int main(int argc, char **argv)
{
    if (argc != 3 && argc != 4)
        return 1;
    int id = std::atoi(argv[1]);
    if (id < 0 || id > 7)
        return 1;
    gen.seed(6143 + id * 73589);
    for (auto &v : lattice)
        v = random(-1, 1);
    model(id);
    FILE *fp = std::fopen(argv[2], "wb");
    if (!fp)
        return 1;
    scatter(fp, argc == 4);
    return std::fclose(fp);
}
