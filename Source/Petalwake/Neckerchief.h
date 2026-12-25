#pragma once

#include "Livery.h"

namespace Livery
{
// The collar is tucked into the lapel on Lark's left. The pleat widens
// around the nape, gathers at the right shoulder and crosses under the
// brooch. Its folded end follows the pull of the two live silk panels.
inline void neckerchief(Geo &g, V hip, FQuat spine, FQuat head, V tie, V pull)
{
    auto chest = [&](V p) { return hip + spine.RotateVector(p); };
    V up = spine.RotateVector(Z);
    double duck = smooth(.069, .65, up | head.RotateVector(X));
    V knot = spine.UnrotateVector(tie - hip);
    V path[] = {{-.003, -.056, .494},
                {-.026, -.084, .502},
                {-.058, -.08, .498},
                {-.086 - .003 * duck, -.062, .487},
                {-.103 - .014 * duck, -.02, .482 - .007 * duck},
                {-.103 - .013 * duck, .025, .479 - .006 * duck},
                {-.088 - .003 * duck, .066, .486},
                FMath::Lerp(V(-.07, .08, .491), knot, .492),
                knot};
    auto curve = [&](double t) {
        constexpr int end = UE_ARRAY_COUNT(path) - 1;
        double f = t * end;
        int i = FMath::Clamp(FMath::FloorToInt(f), 0, end - 1);
        V a = .5 * (path[i + 1] - path[FMath::Max(0, i - 1)]);
        V b = .5 * (path[FMath::Min(end, i + 2)] - path[i]);
        return chest(FMath::CubicInterp(path[i], a, path[i + 1], b, f - i));
    };
    auto fold = [&](double t, double w) {
        V tangent = (curve(t + .003) - curve(t - .003)).GetSafeNormal(1.e-14, Y);
        V face = (up ^ tangent).GetSafeNormal(1.e-14, -X);
        double slope = .179 + .122 * sin(8. * t);
        V height = (tangent ^ face) - slope * face;
        double turn = sin(UE_PI * t);
        double span = .0092 + .0112 * turn + .0031 * sin(7. * t);
        double gather = .00168 * cos(7.29 * w + 3.2 * t) + .00081 * cos(13.1 * w - 5. * t);
        return curve(t) + height * (span * w) + face * (gather + .0028 * (1. - w * w));
    };
    const C red = felt(0xb91e1c), dark = felt(0x751521), glint = felt(0xe8592b);
    constexpr int length = 42, steps = 14;
    for (int i = 0; i <= length; ++i)
    {
        double t = double(i) / length;
        for (int j = 0; j <= steps; ++j)
        {
            double w = 2. * j / steps - 1.;
            V a = fold(t + .001, w) - fold(t - .001, w), b = fold(t, w + .009) - fold(t, w - .009);
            C dyeColor = blend(dark, red, .34 + .41 * cos(7.29 * w + 3.2 * t) + .41 * w);
            if (j == steps - 1)
                dyeColor = glint;
            int m = g.tex(fold(t, w), dyeColor, (b ^ a).GetSafeNormal(1.e-24, -X), UV(1.91 * t, 3.5 + .143 * w));
            if (i && j)
                g.quad(m - steps - 2, m - steps - 1, m, m - 1);
        }
    }
    g.cord([&](double t) { return fold(t, -.88); }, .00071, felt(0xec9951), length, 5, up);
    // Compress the silk under the crossing band. Its local frame follows
    // the direction in which the free ends leave the knot.
    V along = FMath::Lerp(spine.RotateVector(V(-.41, .907, .0)), pull, .346).GetSafeNormal(1.e-12, Y);
    V across = (up ^ along).GetSafeNormal(1.e-12, -X);
    V vertical = along ^ across;
    // The gathered inner fold fills the space between the two hems.
    // Pinch its centre and curl each end under the outer wrap.
    FRotator set = FRotationMatrix::MakeFromXZ(along, vertical).Rotator();
    g.oval(tie + .0005 * along, V(.0246, .0189, .0176), dark, 16, set);
    for (double side : {-1., 1.})
        g.oval(tie + .0089 * side * vertical + .0085 * along, V(.0189, .0163, .0096),
               side > 0. ? red : felt(0x952021), 16, set);
    auto wrap = [&](double f, double a, int layer) {
        double slope = layer ? .0093 : -.0061;
        double drape = cos(a + .68 * layer);
        double u = (layer ? .002 : -.005) + (layer ? .0118 : .021) * f + slope * drape;
        double radius = (layer ? .023 : .019) + .0027 * cos(a * 2. + f * .87) +
                        .0022 * sin(6.4 * f + .81 * drape) + .0026 * layer * cos(UE_HALF_PI * f);
        if (!layer)
            radius *= 1. - .493 * smooth(.796, 1., fabs(f));
        else
            radius -= .0084 * smooth(.786, 1., fabs(f));
        return tie + along * u + radius * (across * cos(a) * 1.055 + vertical * sin(a) * .919);
    };
    constexpr int rings = 24, rows = 12;
    for (int band = 0; band < 2; ++band)
        for (int j = 0; j <= rows; ++j)
            for (int i = 0; i <= rings; ++i)
            {
                double a = UE_TWO_PI * i / rings, f = 2. * j / rows - 1.;
                V arc = wrap(f, a + .01, band) - wrap(f, a - .01, band);
                V d = wrap(f + .01, a, band) - wrap(f - .01, a, band);
                C shade = band ? blend(red, glint, .172 + .194 * cos(7. * f))
                               : blend(dark, red, .46 + .42 * cos(4. * a - f));
                int m = g.tex(wrap(f, a, band), shade, (arc ^ d).GetSafeNormal(1.e-20, vertical),
                              UV(i * .037, 3.6 + f * .083));
                if (i && j)
                    g.quad(m - rings - 2, m - rings - 1, m, m - 1);
            }
    for (double f : {-.749, .771})
        g.cord([&](double t) { return wrap(f, t * UE_TWO_PI, 1); }, .00076, felt(0xffb75e), rings, 5, along);
    // A second, tiny version of the brass and cream flower on her hat.
    V base = tie - .0254 * across + .0094 * vertical;
    V normal = (vertical * .406 - across * .925).GetSafeNormal();
    V tangent = normal ^ along;
    for (int i = 0; i < 6; ++i)
    {
        double a = UE_TWO_PI * i / 6.;
        V axis = along * cos(a) + tangent * sin(a);
        g.oval(base + axis * .0058, V(.0054, .00243, .0016), felt(0xffdd97), 8,
               FRotationMatrix::MakeFromXZ(axis, normal).Rotator());
    }
    g.oval(base + normal * .0018, V(.00482), brass(), 10);
}
} // namespace Livery
