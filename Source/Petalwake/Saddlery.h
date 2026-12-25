#pragma once

#include "Livery.h"

namespace Livery
{
// One strip of calfskin wound around the grip. The skived edge
// disappears under the next turn. Keep seams and ferrules within the
// 37 mm surface used to fit both hands, including on the tight bend.
struct Wrapping
{
    static void wind(Geo &g)
    {
        constexpr double start = .197, end = .548;
        constexpr int turns = 14, samples = 32;
        constexpr double pitch = (end - start) / turns;
        constexpr double across[] = {.0, .047, .107, .213, .473, .798, .913, .972, 1.};
        constexpr double radius[] = {.0353, .03647, .03683, .03697, .03693, .03682, .03661, .03612, .0353};
        constexpr double grade[] = {.0, .71, .157, .036, -.012, -.037, -.125, -.512, .0};
        constexpr double burnish[] = {.40, .82, 1.19, 1.14, 1., .931, .953, .761, .40};
        constexpr int count = UE_ARRAY_COUNT(across);
        V tangent, normal;
        auto section = [&](double x, double a) {
            tangent = (shaft(x + .001) - shaft(x - .001)).GetSafeNormal();
            V side = (Z ^ tangent).GetSafeNormal();
            normal = side * cos(a) + (tangent ^ side) * sin(a);
        };
        auto station = [&](double t, double f) {
            // The strip wanders slightly with each pull of the leather.
            const double ripples = .00053 * sin(2.71 * t) + .00035 * sin(11.1 * t);
            return FMath::Clamp(start + (t + f) * pitch + ripples, start, end);
        };
        const C russet = hideColor(0x713322), rubbed = hideColor(0xa6592b);
        for (int j = -samples - 2; j <= samples * turns + 2; ++j)
        {
            const double t = double(j) / samples;
            const double a = UE_TWO_PI * t;
            const double weather = .057 * sin(t * 2.54) + .041 * cos(a + .74 * t);
            for (int k = 0; k < count; ++k)
            {
                const double x = station(t, across[k]);
                section(x, a);
                // Palms polish the upper surface most of all.
                const double hands = smooth(.204, .291, x) * smooth(.523, .416, x);
                const double shine = hands * (.316 + .57 * smooth(-.671, .63, sin(a)));
                V slide = tangent - .109 * (tangent ^ normal);
                const V n = (normal - grade[k] * slide).GetSafeNormal();
                const V point = shaft(x) + normal * (radius[k] - .00029 * shine);
                C c = FMath::Lerp(russet, rubbed, float(sat(shine + weather)));
                c = tint(c, burnish[k] * (1. + weather), .46);
                const int v = g.add(point, c, n);
                if (k && j > -samples - 2)
                {
                    if (x > start && station(t, across[k - 1]) < end)
                        g.tri(v - count - 1, v - 1, v);
                    double prior = t - 1. / samples;
                    if (station(prior, across[k]) > start && station(prior, across[k - 1]) < end)
                        g.tri(v - count - 1, v, v - count);
                }
            }
        }
        // Recessed dark channels frame the two rounded brass keepers.
        const C warm = metal(0xcc812b), shade = metal(0x693a20);
        for (int side : {-1, 1})
        {
            const double base = side < 0 ? start : end;
            const double cut[] = {0., .0007, .0019, .0034, .004, .0049, .0058, .0064, .0089, .0103, .0115};
            const double r[] = {.0349, .03642, .03698, .03698, .0363, .0358, .0358, .0367, .03696, .03612, .033};
            for (int j = 0; j < int(UE_ARRAY_COUNT(cut)); ++j)
            {
                double x = base + side * (cut[j] - .0013);
                int prev = FMath::Max(j - 1, 0);
                int next = FMath::Min(j + 1, int(UE_ARRAY_COUNT(cut)) - 1);
                double slope = side * (r[next] - r[prev]) / (cut[next] - cut[prev]);
                for (int k = 0; k < samples; ++k)
                {
                    double a = UE_TWO_PI * k / samples;
                    section(x, a);
                    C colour = j == 5 || j == 6 ? shade : (j == 2 || j == 8 ? brass() : warm);
                    const int v =
                        g.add(shaft(x) + normal * r[j], colour, (normal - tangent * slope).GetSafeNormal());
                    int n = v + (k + 1) % samples - k;
                    if (j && side > 0)
                        g.quad(v - samples, n - samples, n, v);
                    if (j && side < 0)
                        g.quad(v, n, n - samples, v - samples);
                }
            }
        }
    }
};

// Two panels of russet calfskin, with a round welt separating the
// padded top from the darker skirt. All three share this pattern.
// The narrow front lets her tuck her calves and swing a boot over.
// Match the fitted solid in Tools/Cloth/spar.py when changing the cut.
struct Saddle
{
    static V profile(double u, double angle)
    {
        const double ease = sqrt(FMath::Max(0., 1. - FMath::Square(u * u)));
        const double width = (.073 - .033 * tanh(1.66 * u)) * ease;
        const double z = .036 + (u < .0 ? .021 : .018) * u * u;
        return {-.048 + .202 * u, width * cos(angle), z + .034 * ease * sin(angle)};
    }
    static void stitch(Geo &g)
    {
        constexpr int along = 40, around = 32;
        const C maple = hideColor(0x632918), top = hideColor(0x973d1e);
        for (int j = 0; j <= along; ++j)
        {
            const double u = -cos(UE_PI * j / along);
            for (int k = 0; k < around; ++k)
            {
                const double a = UE_TWO_PI * k / around;
                const V point = profile(u, a);
                const V across = profile(u, a + .001) - profile(u, a - .001);
                const V length = profile(u + .0001, a) - profile(u - .0001, a);
                const V normal = (across ^ length).GetSafeNormal(1.e-18, u > .0 ? X : -X);
                const double wear = smooth(.987, .26, fabs(u + .06)) * smooth(-.23, .76, sin(a));
                C color = FMath::Lerp(maple, top, float(smooth(-.179, .29, sin(a))));
                color = FMath::Lerp(color, hideColor(0xb45426), float(.63 * wear));
                const int m = g.add(point, color, normal);
                int next = m + (k + 1) % around - k;
                if (j)
                {
                    if (j > 1)
                        g.tri(m - around, next - around, next);
                    if (j < along)
                        g.tri(m - around, next, m);
                }
            }
        }
        // The two ends curve more sharply than the sides. Extend
        // the piping around each on one continuous path.
        auto welt = [](double t) {
            double a = UE_TWO_PI * t;
            return profile(-cos(a), t < .5 ? .0 : UE_PI);
        };
        g.cord(welt, .0031, hideColor(0x431f1b), 104, 9, Z);
        for (int side = 0; side < 2; ++side)
        {
            auto sidePoint = [&](double u, double a) { return profile(u, side ? UE_PI - a : a); };
            for (int j = 0; j < 33; ++j)
            {
                double u = -.933 + .057 * j;
                V a = sidePoint(u - .018, .246), b = sidePoint(u + .016, .26);
                g.tube(a, b, .00118, .00108, felt(0xe4aa57), 5);
            }
            // Brass tacks are inset just below the rolled edge.
            for (double u : {-.79, -.54, .67, .804})
            {
                V q = sidePoint(u, -.391);
                g.oval(q, V(.0051), metal(0xb76a22), 10);
            }
        }
    }
};
} // namespace Livery
