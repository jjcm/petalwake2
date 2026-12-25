#pragma once
#include "CoreMinimal.h"
#include "ProceduralMeshComponent.h"

namespace Spring
{
using V = FVector;
using C = FLinearColor;
using M = UProceduralMeshComponent;
inline const V Z(0, 0, 1), X(1, 0, 0), Y(0, 1, 0);
inline double sat(double a)
{
    return FMath::Clamp(a, 0., 1.);
}
inline double smooth(double a, double b, double x)
{
    double f = sat((x - a) / (b - a));
    return f * f * (3 - 2 * f);
}
inline double noise(double x, double y, double l)
{
    return FMath::PerlinNoise2D(FVector2D(x / l + 7.81, y / l + 3.7));
}
inline C dye(int hex)
{
    return C::FromSRGBColor(FColor(hex >> 16, (hex >> 8) & 255, hex & 255));
}
using UV = FVector2D;
inline C tint(C color, double scale, float alpha = 1)
{
    return C(color.R * scale, color.G * scale, color.B * scale, alpha);
}
// Exact update for a damped spring. Stable during long frames.
inline void spring(double &value, double &rate, double goal, double omega, double dt)
{
    double x = value - goal, v = rate + omega * x, e = exp(-omega * dt);
    value = goal + (x + dt * v) * e;
    rate = (rate - omega * v * dt) * e;
}
inline double follow(double rate, double dt)
{
    return 1. - exp(-rate * dt);
}
inline V flat(double radians)
{
    return V(cos(radians), sin(radians), 0);
}
inline V forwardOf(double yaw)
{
    return flat(FMath::DegreesToRadians(yaw));
}
inline C blend(C a, C b, double t)
{
    return FMath::Lerp(a, b, float(sat(t)));
}

// Geometry is modelled in metres. Only the upload boundary uses Unreal centimetres.
struct Geo
{
    TArray<V> p, n;
    TArray<C> c;
    TArray<int32> i;
    TArray<UV> uv;
    void reserve(int vertices, int indices)
    {
        p.Reserve(vertices);
        n.Reserve(vertices);
        c.Reserve(vertices);
        i.Reserve(indices);
    }
    int tex(V a, C b, V norm, UV coord)
    {
        if (uv.Num() != p.Num())
            uv.SetNumZeroed(p.Num());
        uv.Add(coord);
        return add(a, b, norm);
    }
    void card(V a, V b, V d, V e, C ca, C cb, V normal, UV lo = UV(0, 0), UV hi = UV(1, 1))
    {
        int m = tex(a, ca, normal, UV(lo.X, hi.Y));
        tex(b, ca, normal, hi);
        tex(d, cb, normal, UV(hi.X, lo.Y));
        tex(e, cb, normal, lo);
        quad(m, m + 1, m + 2, m + 3);
    }
    int add(V a, C b, V norm = Z)
    {
        n.Add(norm);
        c.Add(b);
        return p.Add(a * 100);
    }
    void tri(int a, int b, int d)
    {
        i.Append({a, d, b});
    }
    void quad(int a, int b, int d, int e)
    {
        tri(a, b, d);
        tri(a, d, e);
    }
    void face(V a, V b, V d, V e, C col)
    {
        V norm = ((b - a) ^ (d - a)).GetSafeNormal(1.e-20, Z);
        int k = add(a, col, norm);
        add(b, col, norm);
        add(d, col, norm);
        add(e, col, norm);
        quad(k, k + 1, k + 2, k + 3);
    }
    void box(V a, V h, C col, FRotator rot = FRotator::ZeroRotator)
    {
        V axes[] = {rot.RotateVector(X * h.X), rot.RotateVector(Y * h.Y), rot.RotateVector(Z * h.Z)};
        for (int j = 0; j < 3; j++)
            for (double sign : {1., -1.})
            {
                V o = a + sign * axes[j], u = axes[(j + 1) % 3] * sign, v = axes[(j + 2) % 3];
                face(o - u - v, o + u - v, o + u + v, o - u + v, col);
            }
    }
    void tube(V a, V b, double r, double t, C col, int sides = 9, double jag = 0)
    {
        V axis = (b - a).GetSafeNormal(), u, v;
        axis.FindBestAxisVectors(u, v);
        v = axis ^ u;
        int k = p.Num();
        for (int j = 0; j < sides; j++)
        {
            double f = UE_TWO_PI * j / sides;
            V d = u * cos(f) + v * sin(f),
              norm = (d + axis * ((r - t) / FMath::Max(.001, V::Dist(a, b)))).GetSafeNormal();
            add(a + d * r * (1 + jag * sin(17 * j)) + axis * (jag * r * cos(7 * j)), col, norm);
            add(b + d * t, col, norm);
            int m = k + 2 * j, l = k + 2 * ((j + 1) % sides);
            quad(m, l, l + 1, m + 1);
            if (j > 0 && j < sides - 1)
            {
                tri(k, l, m);
                tri(k + 1, m + 1, l + 1);
            }
        }
    }
    void oval(V a, V size, C col, int s = 16, FRotator rot = FRotator::ZeroRotator)
    {
        int k = p.Num();
        for (int h = 0; h <= s / 2; h++)
            for (int j = 0; j < s; j++)
            {
                double t = UE_TWO_PI * j / s, b = UE_TWO_PI * h / s - UE_HALF_PI;
                V d(cos(t) * cos(b), sin(t) * cos(b), sin(b));
                add(a + rot.RotateVector(d * size), col, rot.RotateVector((d / size).GetSafeNormal()));
                int m = k + h * s + j, l = k + h * s + (j + 1) % s;
                if (h)
                    quad(m - s, l - s, l, m);
            }
    }
    // Carry a frame along the centre line. Recomputing an arbitrary axis at
    // each joint introduces twists in bent ribbons and animation popping.
    template <typename Path, typename Radius>
    void sweep(Path line, Radius width, C color, int spans, int sides = 8, V u = Y, double thickness = 1,
               double strandCoverage = 0.)
    {
        int start = p.Num();
        // A texture that follows the strand needs both sides of the UV
        // seam. A shared seam would stretch an entire lock across one face.
        int ring = sides + (strandCoverage > 0.);
        V previous = line(0.), a = previous;
        for (int j = 0; j <= spans; ++j)
        {
            double f = double(j) / spans;
            V next = line(FMath::Min(1., double(j + 1) / spans));
            V axis = (next - previous).GetSafeNormal();
            u = (u - axis * (u | axis)).GetSafeNormal();
            V v;
            if (u.IsNearlyZero())
                axis.FindBestAxisVectors(u, v);
            v = axis ^ u;
            double r = width(f);
            for (int k = 0; k < ring; k++)
            {
                double theta = UE_TWO_PI * k / sides, s = sin(theta), c0 = cos(theta);
                V nrm = (u * c0 + v * s / thickness).GetSafeNormal();
                V point = a + (u * c0 + v * (s * thickness)) * r;
                int m = strandCoverage > 0. ? tex(point, color, nrm, UV(strandCoverage * k / sides, 3. + f))
                                            : add(point, color, nrm);
                int l = start + j * ring + (k + 1) % ring;
                if (j && k < sides)
                    quad(m - ring, l - ring, l, m);
                if (k > 0 && k < sides - 1)
                {
                    if (!j)
                        tri(start, l, m);
                    if (j == spans)
                        tri(start + j * ring, m, l);
                }
            }
            previous = a;
            a = next;
        }
    }
    template <typename Path> void cord(Path line, double width, C color, int spans = 12, int sides = 6, V u = Y)
    {
        sweep(line, [=](double) { return width; }, color, spans, sides, u);
    }
    void rounded(V center, V ext, double radius, C color, FRotator rot = FRotator::ZeroRotator)
    {
        const double r = FMath::Min(radius, ext.GetMin() * .98);
        V core = ext - V(r);
        for (int k = 0; k < 3; k++)
            for (double sign : {-1., 1.})
            {
                int h = (k + 1) % 3, w = (k + 2) % 3;
                int base = p.Num();
                for (int j = 0; j < 6; j++)
                    for (int x = 0; x < 6; x++)
                    {
                        auto dist = [&](int a, double reach) {
                            return (a >= 3 ? 1. : -1.) * (reach + r * (.5 * FMath::Abs(a - 2.5) - .25));
                        };
                        V local;
                        local[k] = ext[k] * sign;
                        local[h] = dist(x, core[h]) * sign;
                        local[w] = dist(j, core[w]);
                        V inner = local.BoundToBox(-core, core);
                        V normal = (local - inner).GetSafeNormal();
                        add(center + rot.RotateVector(inner + normal * r), color, rot.RotateVector(normal));
                        if (x && j)
                        {
                            int m = base + j * 6 + x;
                            quad(m - 7, m - 6, m, m - 1);
                        }
                    }
            }
    }
    void upload(M *mesh)
    {
        if (i.IsEmpty())
        {
            mesh->ClearAllMeshSections();
            return;
        }
        if (uv.Num())
            uv.SetNumZeroed(p.Num());
        mesh->CreateMeshSection_LinearColor(0, p, i, n, uv, c, {}, false, false);
    }
    // Use only when the index order and number of vertices are constant.
    void update(M *mesh)
    {
        if (!mesh->GetProcMeshSection(0))
        {
            upload(mesh);
            return;
        }
        mesh->UpdateMeshSection_LinearColor(0, p, n, uv, c, {}, false);
    }
};
} // namespace Spring
