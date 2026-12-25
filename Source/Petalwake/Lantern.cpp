#include "Workshop.h"

namespace Workshop
{
// The same village smith made the hooks on the fronts and the lights
// over the post. The scrolls lie in the bracket's vertical plane.
void Site::sconce(V bracket)
{
    C iron = metal(0x43352a);
    V fix = bracket + X * .419 - Z * .043;
    g.rounded(fix, {.029, .068, .179}, .024, iron);
    for (double end : {-1., 1.})
    {
        V stud = fix + Z * (.142 * end);
        g.oval(stud - X * .028, V(.017), metal(0xbf8b47), 8);
    }
    auto scroll = [&](double t) {
        double a = t * 5.116, radius = .123 - .084 * t;
        return bracket + X * (.241 + radius * cos(a)) + Z * (-.011 + radius * sin(a));
    };
    auto arch = [&](double t) {
        return bracket + X * (.411 - .46 * t) + Z * (.063 + .073 * sin(t * UE_PI) - .062 * t * t);
    };
    g.cord(scroll, .012, iron, 19, 6);
    g.cord(arch, .015, iron, 19, 6);
    g.oval(arch(1.), V(.028), metal(0xa86a31), 8);
    g.oval(scroll(1.), V(.021), metal(0xb57f3c), 8);
    g.tube(bracket - X * .004 - Z * .069, bracket + Z * .051, .011, .012, iron, 7);
    lantern(bracket - Z * .382);
}

void Site::lantern(V p)
{
    C iron = metal(0x352b2b), copper = metal(0xa86534), lip = metal(0xe3aa60);
    auto collar = [&](double start, double end, double lower, double upper, C color, int sides = 12) {
        g.tube(p + Z * start, p + Z * end, lower, upper, color, sides);
    };
    // Tapered, divided panes. Put each origin at the corner of its
    // own glass so the warm centre can show through the framework.
    constexpr int panels = 6;
    constexpr double low = .124, high = .155;
    for (int i = 0; i < panels; ++i)
    {
        double angle = (i - .5) * UE_TWO_PI / panels;
        V a = flat(angle), b = flat(angle + UE_TWO_PI / panels), n = (a + b).GetSafeNormal();
        V foot = p - Z * .154, top = p + Z * .156;
        V lowerPin = foot + a * low, peak = top + a * high;
        C pane = finish(0xffb654, .212);
        g.card(lowerPin, foot + b * low, top + b * high, peak, pane, pane, (n - Z * .087).GetSafeNormal());
        g.tube(lowerPin - a * .002, peak + a * .001, .0108, .0132, iron, 7);
        g.oval(lowerPin + a * .004, V(.014), copper, 8);
        g.oval(peak + a * .003, V(.016), lip, 8);
        auto ribbon = [&](double t) {
            V ray = FMath::Lerp(a, b, t);
            return FMath::Lerp(top, foot, .224 * (1. - 4. * t * (1. - t)) + .04) +
                   ray * (high + .003 - .007 * fabs(t - .5));
        };
        g.cord(ribbon, .0057, copper, 8, 5, n);
        g.oval(ribbon(.5), V(.011, .011, .017), lip, 7);
        if (i % 2 == 1)
        {
            V centre = foot + n * (low * .911) + Z * .012;
            g.tube(centre, centre + Z * .039, .006, .003, iron, 5);
            for (double k : {-1., 1.})
                g.oval(centre + (Z ^ n) * (.011 * k) + Z * .025, {.011, .011, .019}, iron, 6);
        }
    }
    collar(-.198, -.149, .106, .143, iron);
    collar(-.175, -.16, .143, .141, copper);
    collar(-.21, -.193, .048, .102, copper);
    collar(-.224, -.204, .037, .044, iron);
    g.oval(p - Z * .236, {.026, .026, .038}, lip, 9);
    collar(.143, .171, .155, .159, iron);
    collar(.166, .181, .177, .186, copper);
    collar(.179, .192, .192, .18, lip);
    collar(.191, .223, .18, .117, iron);
    collar(.221, .261, .117, .071, metal(0x624634));
    collar(.259, .283, .068, .046, iron);
    collar(.281, .29, .053, .052, copper);
    collar(.287, .314, .028, .021, iron);
    g.cord(
        [&](double t) {
            double a = t * UE_TWO_PI;
            return p + Z * .352 + (Y * cos(a) + Z * sin(a)) * .048;
        },
        .01, iron, 22, 7, X);
}
} // namespace Workshop
