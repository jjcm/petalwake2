#include "Workshop.h"

namespace Workshop
{
// The long grain and the axe marks follow the tree rather than a world
// projection. Every board keeps a consistent section through the bevels,
// even where it sags across a span or twists away from a split end.
void Site::hew(V a, V b, double span, double thickness, C col, double camber)
{
    double length = V::Dist(a, b);
    if (length < .005)
        return;
    V d = (b - a) / length;
    V side = (Z ^ d).GetSafeNormal(.0001, X), up = d ^ side;
    double radius = FMath::Min(span, thickness);
    double phase = (a | V(3.381, 1.295, 4.41)) + (b | V(.781, 1.549, 2.43)) + address * 16.86;
    int cuts = FMath::Clamp(FMath::CeilToInt(length / .154), 5, 59);
    double arc = sin(phase * 3.12), twist = cos(phase * 1.218);
    double flex = FMath::Min(length * .017, radius * .43);
    constexpr int corner = 6, ring = 4 * corner;
    double bark = FMath::Clamp(radius * .331, .011, .06);
    double s0 = phase * .13;
    double scale = 1. / (1.391 + .265 * cos(phase));
    double brightness = 1.12 + .164 * cos(phase * 1.637) + .12 * sin(phase * 5.236);
    C oak = blend(col, dye(0x9f7048), .26);
    int initial = g.p.Num();
    for (int i = -1; i <= cuts + 1; i++)
    {
        double t = i < 0      ? 0.
                   : i > cuts ? 1.
                              : FMath::Lerp(bark * .544 / length, 1. - bark * .544 / length, double(i) / cuts);
        double along = length * t, arch = 4. * t * (1. - t);
        double end = i < 0 || i > cuts ? 1. : 0.;
        double wind = arc * arch + .42 * sin(phase + along * 1.72) + .176 * sin(phase + along * 5.13);
        double angle = twist * (.094 * t - .038) + .041 * cos(1.94 * along + phase);
        V u = side * cos(angle) + up * sin(angle), v = up * cos(angle) - side * sin(angle);
        V origin =
            a + d * along + side * (flex * wind) +
            up * (camber * arch + flex * (.521 * sin(phase + 2.433 * along) - arch * (.243 + .677 * twist)));
        double x =
            span * (1. + .051 * sin(2.27 * along + phase) + .043 * noise(phase, along, .264)) - end * bark * .51;
        double y = thickness * (1. + .058 * cos(3.1 * along + phase)) - end * bark * .494;
        double heft = 0.;
        V prev(0.);
        for (int k = 0; k <= ring; k++)
        {
            int quadrant = (k % ring) / corner, j = k % corner;
            double s = quadrant == 0 || quadrant == 3 ? 1. : -1., h = quadrant < 2 ? 1. : -1.;
            double local = FMath::Min(j, 3) / 3.;
            double theta = UE_HALF_PI * (quadrant + local);
            double facing = cos(theta), rise = sin(theta);
            double bevel = bark * (.971 + .246 * sin(phase + quadrant * 7.628 + along * 4.728));
            double px = s * (x - bevel) + bevel * facing, py = h * (y - bevel) + bevel * rise;
            if (j > 3)
            {
                if (quadrant % 2)
                    py *= 1. - (j - 3) * 2. / 3.;
                else
                    px *= 1. - (j - 3) * 2. / 3.;
            }
            V normal = u * facing + v * rise;
            double grain = noise(phase + (k % ring) * .477, along, .195);
            double checks = noise(phase + along, .621 * (k % ring) + phase, .442);
            double scar = smooth(.298, .758, checks);
            V offset = u * px + v * py + normal * (radius * (.083 * grain - .123 * scar));
            if (k)
                heft += V::Dist(prev, offset);
            prev = offset;
            double rim = j == 1 || j == 2 ? 1. : j == 4 || j == 5 ? 0. : .327;
            double tone = brightness * (.941 + .157 * grain + .193 * rim - .31 * scar + .15 * rise - .135 * end);
            double dark = smooth(.264, .027, origin.Z) * .211;
            V n = (normal + u * (.073 * grain) + v * (.084 * checks) + d * (end * (i < 0 ? -.48 : .48)))
                      .GetSafeNormal();
            UV uv(along * scale + s0, heft * scale + .174 * phase);
            int l = g.tex(origin + offset, tint(oak, tone * (1. - dark), .70), n, uv);
            if (i >= 0 && k)
                g.quad(l - ring - 2, l - ring - 1, l, l - 1);
        }
    }
    // Slant the end normals separately from the long sides so the end
    // faces don't catch light like a continuation of the polished edge.
    for (int f = 0; f < 2; f++)
    {
        int start = initial + f * (cuts + 2) * (ring + 1);
        V n = d * (f ? 1. : -1.);
        int cap = g.p.Num();
        for (int j = 0; j < ring; j++)
        {
            V pt = g.p[start + j] * .01;
            g.tex(pt, tint(oak, .843 * brightness, .70), n, UV(pt | side, pt | up) * .73);
            if (j >= 2)
            {
                if (f)
                    g.tri(cap, cap + j - 1, cap + j);
                else
                    g.tri(cap, cap + j, cap + j - 1);
            }
        }
    }
}
} // namespace Workshop
