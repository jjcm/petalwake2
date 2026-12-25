// Petalwake, adapted from zhojyu/nedo, nedo/nn/network.py (Apache-2.0).
// Changes include row-major inference, inference-only state, fixed-size work
// buffers, vectorized activations and a small Apple Accelerate backend.
#include "LearnedStep.h"
#include <cmath>

#ifdef __APPLE__
#ifndef ACCELERATE_NEW_LAPACK
#define ACCELERATE_NEW_LAPACK
#endif
#include <Accelerate/Accelerate.h>
#endif

namespace NeDO
{
namespace
{
struct Forward
{
    const float *weights;
    int count;
    void linear(const float *in, float *out, int a, int b, bool residual = false)
    {
        const float *w = weights;
        const float *bias = w + a * b;
        weights = bias + b;
#ifdef __APPLE__
        cblas_sgemm(CblasRowMajor, CblasNoTrans, CblasTrans, count, b, a, 1.f, in, a, w, a, residual ? 1.f : 0.f,
                    out, b);
#else
        for (int j = 0; j < count; ++j)
            for (int k = 0; k < b; ++k)
            {
                float sum = residual ? out[b * j + k] : 0.f;
                for (int l = 0; l < a; ++l)
                    sum += in[a * j + l] * w[a * k + l];
                out[b * j + k] = sum;
            }
#endif
        for (int j = 0; j < count; ++j)
            for (int k = 0; k < b; ++k)
                out[b * j + k] += bias[k];
    }

    void normalize(const float *in, float *out)
    {
        const float *gain = weights, *bias = weights + Width;
        weights += 2 * Width;
        for (int j = 0; j < count; ++j, in += Width, out += Width)
        {
            float sum = 0.f, sq = 0.f;
            for (int k = 0; k < Width; ++k)
                sum += in[k];
            const float mean = sum / Width;
            for (int k = 0; k < Width; ++k)
            {
                float d = in[k] - mean;
                sq += d * d;
            }
            const float scale = 1.f / std::sqrt(sq / Width + .00001f);
            for (int k = 0; k < Width; ++k)
                out[k] = gain[k] * ((in[k] - mean) * scale) + bias[k];
        }
    }

    void silu(float *v, float *buffer) const
    {
        const int n = count * Width;
#ifdef __APPLE__
        for (int i = 0; i < n; ++i)
            buffer[i] = -v[i];
        vvexpf(buffer, buffer, &n);
#else
        for (int i = 0; i < n; ++i)
            buffer[i] = std::exp(-v[i]);
#endif
        for (int i = 0; i < n; ++i)
            v[i] /= (1.f + buffer[i]);
    }
};

void gelu(float *values, int n)
{
    // erf via Abramowitz & Stegun 7.1.28. Vectorizes without a scalar
    // transcendental call for each of the 384 hidden channels.
    for (int i = 0; i < n; ++i)
    {
        const float v = values[i];
        const float t = std::fabs(v) * .7071067812f;
        float p =
            1.f + t * (.0705230784f +
                       t * (.0422820123f +
                            t * (.0092705272f + t * (.0001520143f + t * (.0002765672f + t * .0000430638f)))));
        p *= p;
        p *= p;
        p *= p;
        p *= p;
        const float tail = .5f / p;
        values[i] = v * (v >= 0.f ? 1.f - tail : tail);
    }
}

inline float clipFeature(float value)
{
    return 10.f * std::tanh(value * .1f);
}
} // namespace

void Inference::step(const float *parameters, const Mesh &mesh, const float *gradient, Memory &memory)
{
    const int n = mesh.vertices;
    int freeNodes = 0;
    double sum2 = 0.;
    for (int i = 0; i < n; ++i)
        if (!mesh.pinned[i])
        {
            ++freeNodes;
            for (int k = 3 * i; k < 3 * i + 3; ++k)
                sum2 += double(gradient[k]) * gradient[k];
        }
    const float rms = float(std::sqrt(sum2 / (freeNodes ? 3 * freeNodes : 1)));
    const float denom = rms < 1.17549435e-38f ? 1.17549435e-38f : rms;
    float scale[3];
    for (int k = 0; k < 3; ++k)
        scale[k] = std::exp(memory.logScale[k]);
    for (int i = 0; i < n; ++i)
        for (int k = 0; k < 3; ++k)
        {
            int j = i * 3 + k, d = i * 9 + k;
            float raw = mesh.pinned[i] ? 0.f : gradient[j];
            scratch[d] = clipFeature(raw / denom);
            scratch[d + 3] = mesh.pinned[i] ? 0.f : clipFeature(memory.gradient[j] / denom);
            scratch[d + 6] = mesh.pinned[i] ? 0.f : clipFeature(memory.delta[j] / scale[k]);
            memory.gradient[j] = raw;
        }

    Forward network{parameters, n};
    network.linear(scratch, y, 9, Width);
    network.silu(y, scratch);
    network.linear(y, x, Width, Width);
    network.normalize(x, y);
    for (int i = 0; i < n; ++i)
    {
        float *dest = scratch + i * Width;
        for (int k = 0; k < Width; ++k)
            dest[k] = 0.f;
        for (int j = 0; j < mesh.count[i]; ++j)
        {
            const float *other = y + mesh.adjacency[i][j] * Width;
            for (int k = 0; k < Width; ++k)
                dest[k] += other[k];
        }
        const float inv = 1.f / mesh.count[i];
        for (int k = 0; k < Width; ++k)
            dest[k] *= inv;
    }
    network.linear(scratch, x, Width, Width, true);
    network.normalize(x, y);
    network.linear(y, wide, Width, Width * 4);
    gelu(wide, n * Width * 4);
    network.linear(wide, x, Width * 4, Width, true);
    network.normalize(x, y);
    network.linear(y, x, Width, Width);
    network.silu(x, scratch);
    network.linear(x, memory.delta, Width, 3);
    float pooled[Width] = {}, control[3];
    for (int j = 0; j < n; ++j)
        for (int k = 0; k < Width; ++k)
            pooled[k] += y[j * Width + k];
    for (float &v : pooled)
        v /= n;
    network.count = 1;
    network.linear(pooled, x, Width, Width);
    network.silu(x, scratch);
    network.linear(x, control, Width, 3);
    for (int k = 0; k < 3; ++k)
    {
        const float next = memory.logScale[k] + (2.f * std::tanh(.5f * control[k]) - 1.f);
        memory.logScale[k] = next < -20.f ? -20.f : next;
        scale[k] = std::exp(memory.logScale[k]);
    }
    for (int j = 0; j < 3 * n; ++j)
        memory.delta[j] = scale[j % 3] * std::tanh(memory.delta[j]);
}
} // namespace NeDO
