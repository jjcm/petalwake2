#pragma once

#include "Hem.h"
#include "NeDO/LearnedStep.h"

namespace Spring
{
// One learned solve for the large folds of the overskirt. The fine grid
// retains enough samples for the gathers, collision and embroidery. Each
// degree of freedom affects a 3x3 patch, sharing its edges with the next.
// Every column is a material line. It can bend, but never spin at the waist.
struct PleatedSurface
{
    static constexpr int Across = RidingSkirt::Across, Down = RidingSkirt::Down;
    static constexpr int W = Across / 2 + 1, H = Down / 2 + 1, N = W * H;
    static_assert(N <= NeDO::Capacity && !(Across % 2) && !(Down % 2));
    struct Seam
    {
        int i, j;
        double stiffness, rest;
    };
    struct Fold
    {
        int a, b, c;
        double stiffness;
    };
    NeDO::Mesh mesh;
    NeDO::Inference solver;
    NeDO::Memory memory;
    TArray<Seam> seams;
    TArray<Fold> folds;
    V predicted[N], cut[N], x[N], grad[N], trial[N];
    float gradient[3 * N];
    double proposal = 0., accepted = 0.;
    int iterations = 0;
    PleatedSurface()
    {
        mesh.init(N);
        for (int h = 0; h < H; ++h)
            for (int j = 0; j < W; ++j)
            {
                const int i = h * W + j;
                mesh.pinned[i] = h == 0;
                auto add = [&](int b, double k, bool edge = true) {
                    if (edge && !mesh.connect(i, b))
                        UE_LOG(LogTemp, Fatal, TEXT("Invalid pleat grid"));
                    seams.Add({i, b, k, 0.});
                };
                if (j)
                    add(i - 1, 4120.);
                if (h)
                    add(i - W, 7680.);
                // Include bias tension in both directions. The graph only
                // needs one diagonal per square, alternating across the skirt.
                if (j && h)
                    add(i - W - 1, 2780., (h + j) % 2 == 0);
                if (j + 1 < W && h)
                    add(i - W + 1, 2780., (h + j) % 2 == 0);
                if (j > 1)
                    folds.Add({i - 2, i - 1, i, 187.});
                if (h > 1)
                    folds.Add({i - 2 * W, i - W, i, 362.});
            }
    }
    V priorBelt = V::ZeroVector;
    FQuat priorFrame = FQuat::Identity;
    struct Stitch
    {
        V tangent, along;
        double crossMin, lengthMin;
    } stitch[Across + 1][Down + 1];

    // Prevent a gather from turning back through its neighbours. Let the
    // fabric travel normally, limiting only the signed span in the material
    // directions of a smooth, uncreased swatch around the edge.
    void measure(const RidingSkirt &skirt)
    {
        for (int j = 0; j <= Across; ++j)
        {
            int a = FMath::Max(0, j - 2), b = FMath::Min(Across, j + 2);
            for (int h = 1; h <= Down; ++h)
            {
                auto &s = stitch[j][h];
                const auto &k = skirt.net[j][h];
                V length = k.drape - skirt.net[j][h - 1].drape;
                V across = (skirt.net[b][h].drape - skirt.net[a][h].drape) / double(b - a);
                V normal = (length ^ across).GetSafeNormal(1.e-14, Z);
                s.along = (across ^ normal).GetSafeNormal(1.e-14, -Z);
                s.tangent = (normal ^ length).GetSafeNormal(1.e-14, Y);
                s.crossMin = FMath::Max(.0045, (s.tangent | across) * .51);
                s.lengthMin = FMath::Max(.009, (s.along | length) * .57);
            }
        }
    }
    // Keep a diagonal crease from collapsing the other diagonal.
    // The two signed length tests above miss the limiting case where
    // warp and weft have become almost collinear. Project the local
    // area constraint in its mass-weighted gradient direction.
    static void shear(RidingSkirt::Thread &a, RidingSkirt::Thread &b, RidingSkirt::Thread &c, bool pinB,
                      bool pinC)
    {
        V reference = (b.drape - a.drape) ^ (c.drape - a.drape);
        V ab = b.point - a.point, ac = c.point - a.point;
        double deficit = .344 * reference.SizeSquared() - (reference | (ab ^ ac));
        if (deficit <= .0)
            return;
        V gb = ac ^ reference, gc = reference ^ ab, ga = -gb - gc;
        if (pinB)
            gb = V::ZeroVector;
        if (pinC)
            gc = V::ZeroVector;
        double step = .826 * deficit / FMath::Max(1.e-14, ga.SizeSquared() + gb.SizeSquared() + gc.SizeSquared());
        a.point += (step * ga).GetClampedToMaxSize(.007);
        b.point += (step * gb).GetClampedToMaxSize(.007);
        c.point += (step * gc).GetClampedToMaxSize(.007);
    }
    void untwist(RidingSkirt &skirt, int j, int h) const
    {
        const auto &s = stitch[j][h];
        auto limit = [](V &p, V &q, V dir, double bound, bool pin) {
            double adjust = bound - ((q - p) | dir);
            if (adjust <= 0.)
                return;
            V correction = dir * adjust;
            q += correction * (pin ? 1. : .5);
            if (!pin)
                p -= .5 * correction;
        };
        using Thread = RidingSkirt::Thread;
        auto bias = [](Thread &a, Thread &b, bool pin, double strength) {
            V cut = b.drape - a.drape;
            V d = b.point - a.point - cut;
            double cap = cut.SizeSquared() * strength * strength;
            if (d.SizeSquared() <= cap)
                return;
            V change = d * (1. - sqrt(cap / d.SizeSquared()));
            b.point -= change * (pin ? .686 : .343);
            if (!pin)
                a.point += change * .343;
        };
        // The hem is loose, but the bound openings remain stiffer.
        const double back = Spring::smooth(1., 7., FMath::Min(j, Across - j));
        auto &thread = skirt.net[j][h];
        bias(skirt.net[j][h - 1], thread, h == 1, .305 + back * (.064 + .063 * Spring::smooth(3., 8., h)));
        if (j)
            bias(skirt.net[j - 1][h], thread, false, .245 + back * (.058 + .035 * Spring::smooth(4., 8., h)));
        V &point = thread.point;
        if (j)
        {
            const auto &prev = stitch[j - 1][h];
            limit(skirt.net[j - 1][h].point, point, .5 * (s.tangent + prev.tangent),
                  .5 * (s.crossMin + prev.crossMin), false);
        }
        limit(skirt.net[j][h - 1].point, point, s.along, s.lengthMin, h == 1);
        if (j)
        {
            auto &left = skirt.net[j - 1][h];
            auto &top = skirt.net[j][h - 1];
            auto &corner = skirt.net[j - 1][h - 1];
            shear(thread, left, top, false, h == 1);
            shear(thread, corner, top, h == 1, h == 1);
            shear(thread, left, corner, false, h == 1);
            shear(left, top, corner, h == 1, h == 1);
        }
    }
    // During a roll the boot can flatten the loose edge of the skirt
    // along the weft. Follow the live, already folded cloth one row up
    // to find the direction of its bound edge. Spread excess shear back
    // into the lining so the embroidery cannot roll through the panel.
    static void binding(RidingSkirt &skirt, double spill, V ground, V normal)
    {
        double strength = smooth(.0, .394, spill);
        for (int h = Down; h >= Down - 2; --h)
        {
            V corrections[Across + 1];
            for (int j = 0; j <= Across; ++j)
            {
                const auto &col = skirt.net[j];
                const V here = col[h - 1].point;
                const V weft = (skirt.net[FMath::Min(j + 1, Across)][h - 1].point -
                                skirt.net[FMath::Max(j - 1, 0)][h - 1].point)
                                   .GetSafeNormal();
                const V above = here - col[h - 2].point;
                const V forward = (above - weft * (weft | above)).GetSafeNormal();
                const V span = col[h].point - here;
                const double length = col[h].warp;
                const double slip = weft | span, bound = .425 * length;
                V adjust = weft * (FMath::Clamp(slip, -bound, bound) - slip) +
                           forward * FMath::Max(.0, .466 * length - (forward | span));
                corrections[j] = adjust.GetClampedToMaxSize(.009) * (strength * smooth(Down - 3., Down, h));
            }
            auto move = [&](V &p, V delta) {
                p += delta;
                p += normal * FMath::Max(.0, ((ground - p) | normal) + .014);
            };
            for (int j = 0; j <= Across; ++j)
            {
                move(skirt.net[j][h - 1].point, -.57 * corrections[j]);
                move(skirt.net[j][h].point, .43 * corrections[j]);
            }
        }
    }
    void step(const float *weights, RidingSkirt &skirt, double dt)
    {
        for (int h = 0; h < H; ++h)
            for (int j = 0; j < W; ++j)
            {
                const int i = h * W + j;
                const auto &k = skirt.net[2 * j][2 * h];
                x[i] = predicted[i] = k.point;
                cut[i] = k.drape;
            }
        for (Seam &e : seams)
            e.rest = V::Dist(cut[e.i], cut[e.j]);
        const double mass = 1. / (dt * dt);
        const int passes = dt < .009 ? 2 : 4;
        for (int pass = 0; pass < passes; ++pass)
        {
            for (int i = 0; i < N; ++i)
                grad[i] = mass * (x[i] - predicted[i]);
            for (const Seam &e : seams)
            {
                V span = x[e.i] - x[e.j];
                double strain = 1. - e.rest / FMath::Max(1.e-6, span.Size());
                V g = span * (e.stiffness * strain);
                grad[e.i] += g;
                grad[e.j] -= g;
            }
            for (const Fold &f : folds)
            {
                V bend = (x[f.a] - cut[f.a]) + (x[f.c] - cut[f.c]) - 2. * (x[f.b] - cut[f.b]);
                V stress = bend * f.stiffness;
                grad[f.a] += stress;
                grad[f.b] -= 2. * stress;
                grad[f.c] += stress;
            }
            for (int i = 0; i < N; ++i)
            {
                gradient[3 * i] = float(.0018 * grad[i].X);
                gradient[3 * i + 1] = float(.0018 * grad[i].Y);
                gradient[3 * i + 2] = float(.0018 * grad[i].Z);
            }
            solver.step(weights, mesh, gradient, memory);
            ++iterations;
            double slope = 0., curvature = 0.;
            for (int i = 0; i < N; ++i)
            {
                const float *v = memory.delta + 3 * i;
                trial[i] = mesh.pinned[i] ? V::ZeroVector : V(v[0], v[1], v[2]).GetClampedToMaxSize(.0078);
                proposal += trial[i].SizeSquared();
                slope += trial[i] | grad[i];
                curvature += mass * trial[i].SizeSquared();
            }
            for (const Seam &e : seams)
            {
                V d = x[e.i] - x[e.j], step = trial[e.i] - trial[e.j];
                double r2 = FMath::Max(1.e-10, d.SizeSquared());
                double along = FMath::Square(d | step) / r2;
                double taut = FMath::Max(0., 1. - e.rest / sqrt(r2));
                curvature += e.stiffness * (along + taut * (step.SizeSquared() - along));
            }
            for (const Fold &f : folds)
                curvature += f.stiffness * (trial[f.a] + trial[f.c] - 2. * trial[f.b]).SizeSquared();
            const double alpha = FMath::Clamp(-1.08 * slope / FMath::Max(1.e-15, curvature), 0., 1.);
            for (float &s : memory.logScale)
                s = FMath::Clamp(s + float(.22 * log(FMath::Max(.1, alpha))), -20.f, -4.885f);
            for (int i = 0; i < N; ++i)
            {
                V change = alpha * trial[i];
                accepted += change.SizeSquared();
                x[i] += change;
                float *v = memory.delta + 3 * i;
                v[0] = float(change.X);
                v[1] = float(change.Y);
                v[2] = float(change.Z);
            }
        }
        // Prolongate the coarse displacement. Never interpolate absolute
        // positions here, which would wash out all the small sewn pleats.
        auto motion = [&](int i) { return x[i] - predicted[i]; };
        for (int j = 0; j <= Across; ++j)
            for (int h = 1; h <= Down; ++h)
            {
                const int i = (h / 2) * W + j / 2, right = i + (j % 2), up = (h % 2) * W;
                skirt.net[j][h].point += .25 * (motion(i) + motion(right) + motion(i + up) + motion(right + up));
            }
    }
};
} // namespace Spring
