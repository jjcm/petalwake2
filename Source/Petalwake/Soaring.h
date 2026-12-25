#pragma once
#include "SpringGeometry.h"

namespace Soaring
{
using namespace Spring;
// The elbow leads, then the wrist and finally the long primaries.
// Close birds flex individual feathers and tuck on the recovery stroke.
inline void bird(Geo &g, V eye, V origin, V course, double span, double bank, double cycle, double effort,
                 bool alpine = false)
{
    const double distance = V::Distance(eye, origin);
    if (distance > 504. || distance < .46)
        return;
    const bool close = distance < 49., detail = distance < 16.;
    span *= smooth(.46, 1.76, distance) * smooth(504., 369., distance);
    const V line = course.GetSafeNormal();
    const V level = (Z ^ line).GetSafeNormal();
    const V right = level * cos(bank) - (line ^ level) * sin(bank);
    const V normal = (line ^ right).GetSafeNormal();
    V d = line * span, up = normal * span;
    C belly = dye(alpine ? 0x343044 : 0xfff8ec), back = dye(alpine ? 0x1a1923 : 0xb3bdcc);
    C primaries = dye(alpine ? 0x181726 : 0x242337), beak = dye(0xffaf23);
    const int res = detail ? 12 : close ? 8 : 6;
    const FRotator facing = line.Rotation();
    g.oval(origin, {.269 * span, .086 * span, .088 * span}, belly, res, facing);
    V head = origin + d * .227 + up * .058;
    g.oval(head, V(.084, .072, .081) * span, belly, res, facing);
    if (close)
        g.tube(head + d * .051 - up * .003, head + d * .179 - up * .019, .031 * span, .011 * span, beak, 7);
    if (detail)
    {
        g.oval(origin - d * .014 + up * .051, V(.251, .088, .058) * span, back, 10, facing);
        g.oval(head + d * .162 - up * .031, V(.019, .012, .01) * span, dye(0xb84c28), 8, facing);
    }
    // Fan the rectrices at the steepest part of a turn.
    const int fans = close ? 8 : 2;
    const double spread = .226 + .53 * fabs(bank) + .131 * effort;
    V tail = origin - d * .168 + up * .023;
    int pivot = g.add(tail, back, normal);
    for (int j = 0; j <= fans; j++)
    {
        double f = 2. * j / fans - 1., theta = f * spread;
        V tip = tail - d * (.29 * cos(theta)) + right * (span * .34 * sin(theta)) + up * (.019 + .054 * bank * f);
        int k = g.add(tip, tint(belly, .9 + .076 * (j & 1)), normal);
        if (j)
            g.tri(pivot, k, k - 1);
    }
    double elbow = .256 + effort * .674 * sin(cycle);
    double wrist = -.154 + effort * .937 * sin(cycle - .53);
    double distal = -.243 + effort * 1.07 * sin(cycle - .946);
    double fold = effort * smooth(-.62, .91, cos(cycle));
    for (double side : {-1., 1.})
    {
        const V lateral = right * (span * side);
        if (detail)
        {
            V pupil = head + lateral * .066 + up * .017 + d * .019;
            g.oval(pupil, V(.014 * span), beak, 8);
            g.oval(pupil + lateral * .008, V(.011 * span), primaries, 8);
            V leg = origin - d * .098 - up * .06 + lateral * .037;
            g.tube(leg, leg - d * .139 - up * .041, .013 * span, .009 * span, beak, 5);
        }
        V root = origin + up * .033 + lateral * .039;
        auto bone = [&](double tilt, double reach, double sweep) {
            return (lateral * cos(tilt) + up * sin(tilt)) * (reach * cos(sweep)) - d * (reach * sin(sweep));
        };
        V joint = root + bone(elbow, .329, .21 + .431 * fold);
        V knuckle = joint + bone(wrist, .289, -.261 - .166 * fold);
        V tip = knuckle + bone(distal, .419, .54 + .724 * fold);
        V stations[] = {root, joint, knuckle, FMath::Lerp(knuckle, tip, .506) + d * .033, tip};
        constexpr double front[] = {.129, .102, .073, .049, .007};
        constexpr double aft[] = {.181, .192, .144, .072, .003};
        // Cambered upper surface changes lighting as the bird rolls.
        for (int i = 0; i < 5; i++)
        {
            V axis = stations[FMath::Min(4, i + 1)] - stations[FMath::Max(0, i - 1)];
            V n = ((line ^ axis) * side).GetSafeNormal();
            C colour = i <= 2 ? back : primaries;
            int k = g.add(stations[i] + d * front[i], colour, (n + line * .223).GetSafeNormal());
            g.add(stations[i] + up * (front[i] * .247), colour, n);
            g.add(stations[i] - d * aft[i], i == 3 ? primaries : belly, (n - line * .228).GetSafeNormal());
            if (i)
            {
                for (int s = k; s < k + 2; s++)
                    if (side > 0)
                        g.quad(s - 3, s, s + 1, s - 2);
                    else
                        g.quad(s - 2, s + 1, s, s - 3);
            }
        }
        if (!close)
            continue;
        // Black flight feathers with pale mirrors. They fold into a
        // narrow bundle moving up, opening on the power stroke.
        for (int j = 0; j < 7; j++)
        {
            double k = j / 6.;
            V a = knuckle - d * (.093 * k);
            V b = a + bone(distal - .092 * k, .412 - .134 * k, .59 + .67 * fold + .651 * k * (1. - .481 * fold));
            V w = ((normal ^ (b - a)).GetSafeNormal()) * (span * .026);
            V m = FMath::Lerp(a, b, .84) + up * .007;
            g.face(a - w, a + w, m + w * .72, m - w * .72, primaries);
            g.face(m - w * .72, m + w * .72, b + w * .244, b - w * .244, j == 1 || j == 2 ? belly : primaries);
        }
    }
}
} // namespace Soaring
