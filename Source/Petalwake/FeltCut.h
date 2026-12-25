#pragma once
#include "SpringGeometry.h"

namespace Spring
{
// The renderer and the contact surface use the same pattern. All
// lengths in this file are in metres except the material coefficients
// for brim.ush, which follow Unreal's local centimetre convention.
struct FeltCut
{
    static V scale() { return {.887, .896, .858}; }
    double edge, ripple, lift;

    explicit FeltCut(double a)
        : edge(.051 * cos(3. * a + .23) + .039 * sin(2. * a)),
          ripple(.035 * (sin(2. * a + .27) + .4 * cos(3. * a - .23))), lift(.041 * sin(a + .7))
    {
    }
    double radius(double f) const { return (.148 + .184 * f) * (1. + f * edge); }
    double height(double f) const { return .133 + ripple * f * f + lift * f - .018 * sin(f * UE_PI); }
    static V at(double r, double a)
    {
        const double f = (r - .148) / .222;
        FeltCut cut(a);
        double d = cut.radius(f);
        return V(-.016 + 1.027 * d * cos(a), d * sin(a), cut.height(f));
    }
    double fraction(double d) const
    {
        // Invert radius() on the brim. A single Newton correction
        // keeps the contact within a tenth of a millimetre.
        const double w = .184 + .148 * edge;
        const double q = .184 * edge;
        double t = (d - .148) / (.184 + .332 * edge);
        return sat(t - (radius(t) - d) / (w + 2. * q * t));
    }
};

struct FeltLining
{
    V centre;
    FQuat gaze;
    V curl, scallop, wave, tip, crease;
    // Signed distance below the underside along the crown axis.
    // The scarf also needs the gradient to slide around a turned edge.
    double gap(V point, double clearance, V *gradient = nullptr) const
    {
        V local = gaze.UnrotateVector(point - centre);
        if ((gradient && local.Z < -.019) || local.SizeSquared() > .273)
            return 1.e3;
        local /= FeltCut::scale();
        V q(local.X + .016, local.Y, .0);
        if (q.SizeSquared() > .256)
            return 1.e3;
        double x = q.X / 1.027;
        const double radius = sqrt(x * x + q.Y * q.Y);
        if (radius < .118)
            return 1.e3;
        const FeltCut pattern(atan2(q.Y, x));
        const double rim = pattern.radius(1.);
        const double outside = FMath::Max(.0, radius - rim - .011 - clearance);
        if (outside > .116)
            return 1.e3;
        const double f = pattern.fraction(radius);
        // Include binding, underside thickness and the edge of the seam.
        const double base = pattern.height(f) - .014 - .0037 * smooth(.899, 1., f);
        // Evaluate precisely the same circular modes as the shader.
        const double d = q.Size();
        const double c = q.X / d, s = q.Y / d;
        const double c2 = c * c - s * s, s2 = 2. * s * c;
        const double c3 = c * c2 - s * s2, s3 = s * c2 + c * s2;
        const double c4 = c2 * c2 - s2 * s2, s4 = 2. * c2 * s2;
        const double flex = curl.X + curl.Y * c + curl.Z * s + scallop.X * c2 + scallop.Y * s2 + scallop.Z * c3 +
                            wave.X * s3 + wave.Y * c4 + wave.Z * s4;
        const double brim = smooth(.198, .34, d) * (1. - smooth(.215, .322, base));
        const double y = smooth(.18, .514, base);
        const double z =
            base + .01 * (brim * FMath::Clamp(flex, -3.2, 3.4) + tip.Z * y + crease.Z * 4. * y * (1. - y));
        // Continue the lower surface round the lip. An upswept corner
        // can pass beyond the rim without jumping through it on return.
        if (gradient && outside > .0)
            *gradient += q * (54. * outside / d);
        return (z - local.Z) * FeltCut::scale().Z + 27. * outside * outside - clearance;
    }

    V below(V point, double clearance) const
    {
        V normal = V(.0, .0, -1.);
        const double room = gap(point, clearance, &normal);
        if (room >= .0)
            return point;
        return point + gaze.RotateVector(normal) * (-room / normal.SizeSquared());
    }
};
} // namespace Spring
