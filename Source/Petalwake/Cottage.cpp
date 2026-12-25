#include "Cottage.h"

using namespace Spring;
using namespace Workshop;

namespace Home
{
// Window frames, bare timber and the sgraffito pattern on the plaster are
// two-sided features of a single wall. No window cards on this floor.
C cloth(int pigment)
{
    return finish(pigment, .884);
}

void daisy(Geo &g, V centre, V facing, V right, double radius, C petals)
{
    V up = facing ^ right;
    bool sewn = petals.A > .842 && petals.A < .929;
    for (int i = 0; i < 7; i++)
    {
        double a = i * UE_TWO_PI / 7.;
        V u = right * cos(a) + up * sin(a);
        V v = (facing ^ u) * radius * .216;
        V leaf = centre + facing * ((sewn ? .009 : .037) * radius);
        V tip = leaf + u * radius;
        g.face(leaf, tip * .39 + leaf * .61 - v * .838, tip * .808 + leaf * .192 - v, tip, petals);
        g.face(tip, tip * .808 + leaf * .192 + v, tip * .39 + leaf * .61 + v * .838, leaf, petals);
    }
    g.tube(centre, centre + facing * ((sewn ? .023 : .124) * radius), radius * .319, radius * .249,
           sewn ? cloth(0xffac31) : detail(0xffac31), 12);
}

void sash(Site &s, V p, V normal, double w, double h)
{
    Geo &g = s.g;
    V span = Z ^ normal;
    FRotator rot = normal.Rotation();
    auto section = [&](double along, double above, double depth, double half, double rise, double thickness,
                       C surface) {
        g.box(p + span * along + Z * above + normal * depth, {thickness, half, rise}, surface, rot);
    };
    C maple = wood(0xb46a36), spruce = upright(0x19736a), honey = wood(0xf3b969);
    for (double side : {-1., 1.})
    {
        section(side * (w - .036), 0., 0., .054, h + .052, .179, spruce);
        section(0., side * (h - .013), 0., w + .077, .037, .181, maple);
        section(0., side * (h + .036), 0., w + .116, .043, .237, dark());
        section(0., side * (h + .074), 0., w + .136, .017, .251, honey);
        section(side * w, 0., -.168, .071, h, .038, maple);
        section(side * (w - .041), 0., -.207, .014, h, .017, honey);
        // Shutters fold against the facade. A star pin sits above each hinge.
        double a = side * (w + .339);
        for (int i = -1; i <= 1; i++)
            section(a + i * .177, .0, .177, .086, h + .012, .03, spruce);
        for (double z : {-1., 1.})
        {
            section(a, (h - .161) * z, .214, .269, .042, .015, wood(0x145853));
            section(a - side * .101, (h - .161) * z, .236, .165, .018, .014, metal());
            g.oval(p + span * (a - .044 * side) + Z * ((h - .16) * z) + normal * .253, V(.019), brass(), 8);
        }
        daisy(g, p + span * a + normal * .209, normal, span, .106, detail(0xffebb6));
    }
    section(.0, .0, -.016, .031, h, .059, wood(0xf9d194));
    section(.0, h * .451, -.016, w, .025, .061, wood(0xf2ce94));
    section(.0, -h * .298, -.016, w, .017, .054, wood(0xeeb97f));
    section(.0, -h + .004, -.134, w + .065, .021, .208, maple);
    section(.0, -h + .018, -.342, w + .068, .013, .007, honey);
    // A curtain of undyed linen, pleated at the rod, drawn aside and
    // cinched with a red cord. Each fold has its own continuous hem.
    V rail = p - normal * .321 + Z * (h + .148);
    g.tube(rail - span * (w + .229), rail + span * (w + .229), .021, .021, metal(), 10);
    for (double side : {-1., 1.})
    {
        g.oval(rail + span * (w + .235) * side, V(.05), brass(), 10);
        auto curtain = [&](double t, double u) {
            double drop = (2. * h + .111) * t;
            double waist = exp(-47. * FMath::Square(t - .674));
            double width = .296 - .13 * sin(t * UE_PI) - .093 * waist;
            double wave = cos(UE_TWO_PI * 3. * u);
            return rail + span * side * (w + .132 - width * u - .036 * cos(UE_PI * t) + .064 * waist) -
                   normal * (.036 * wave * (1. - .681 * waist) + .043 * sin(t * UE_PI)) -
                   Z * (drop + .052 * sin(UE_PI * t * u) + .012 * t * wave);
        };
        for (int u = 0; u < 12; u++)
        {
            double i = u / 12., j = (u + 1) / 12.;
            for (int k = 0; k < 17; k++)
            {
                double a = k / 17., b = (k + 1) / 17.;
                C linen = k == 11 ? cloth(0xbf482d) : k == 15 || u == 11 ? cloth(0xe99a55) : cloth(0xffedd0);
                V q = curtain(a, i), r = curtain(a, j), v = curtain(b, j), t = curtain(b, i);
                g.face(q, r, v, t, linen);
                g.face(q, t, v, r, linen);
            }
        }
        for (int i = 0; i <= 3; i++)
        {
            V k = curtain(.0, i / 3.);
            g.cord([&](double u) { return k + .04 * (Z * cos(UE_TWO_PI * u) + normal * sin(UE_TWO_PI * u)); },
                   .007, brass(), 12, 5, span);
        }
    }
}

// Insert a run of infill around real apertures. Widths are in the
// horizontal basis of each wall, measured from its centre line.
struct Opening
{
    double middle, width, sill, lintel;
};
void infill(Site &s, V centre, V outside, double half, std::initializer_list<Opening> openings)
{
    V horizontal = Z ^ outside;
    FRotator r = outside.Rotation();
    auto fill = [&](double a, double b, double lo, double hi) {
        if (hi <= lo || b <= a)
            return;
        s.g.box(centre + horizontal * ((a + b) * .5) + Z * ((hi + lo) * .5), {.115, (b - a) * .5, (hi - lo) * .5},
                lime(0xffe3b2), r);
        double top = FMath::Min(hi, .781);
        if (top <= lo)
            return;
        V inside = centre - outside * .144;
        s.g.box(inside + horizontal * ((a + b) * .5) + Z * ((lo + top) * .5),
                {.038, (b - a) * .5, (top - lo) * .5}, upright(0x93512b), r);
        for (double h : {.093, .767})
            s.g.box(inside - outside * .047 + horizontal * ((a + b) * .5) + Z * h, {.043, (b - a) * .5, .04},
                    wood(0x733522), r);
        int n = FMath::Max(1, FMath::CeilToInt((b - a) / .428));
        for (int i = 1; i < n; ++i)
            s.g.box(inside - outside * .05 + horizontal * (a + (b - a) * i / n) + Z * .434, {.016, .021, .31},
                    upright(0xaa653d), r);
    };
    double last = -half;
    for (auto w : openings)
    {
        double a = w.middle - w.width, b = w.middle + w.width;
        fill(last, a, 0., 3.19);
        fill(a, b, 0., w.sill);
        fill(a, b, w.lintel, 3.19);
        last = b;
        if (w.sill > .0)
            sash(s, centre + horizontal * w.middle + Z * ((w.lintel + w.sill) * .5), outside, w.width,
                 (w.lintel - w.sill) * .5);
    }
    fill(last, half, .0, 3.19);
}

void portal(Site &s)
{
    auto &g = s.g;
    double y = Porch::Threshold, gap = Porch::Passage;
    for (double side : {-1., 1.})
    {
        V jamb((gap + .091) * side, y, 0.);
        g.box(jamb + Z * 1.322, {.093, .234, 1.322}, upright(0x783723));
        g.box(jamb + Z * 1.318 - Y * .234, {.067, .018, 1.318}, upright(0xb87237));
        g.box(jamb + Z * .212, {.12, .252, .192}, wood());
        g.box(jamb + Z * 2.501, {.12, .256, .131}, wood());
        for (double d : {.079, .403, 2.346, 2.632})
            g.box(jamb + Z * d, {.136, .266, .022}, wood(0xf6ae52));
        // Double leaves folded into the room. Each has a round brass
        // escutcheon, three panels and a painted spray of daisies.
        V leaf((gap + .557) * side, y + .275, 1.293);
        C paint = upright(0x12615a);
        g.box(leaf, {.516, .049, 1.278}, paint);
        for (double offset : {-.928, -.085, .741})
        {
            double h = offset < -.2 ? .212 : offset > .5 ? .398 : .478;
            V centre = leaf + Y * .051 + Z * offset;
            g.box(centre, {.428, .016, h}, upright(0x208379));
            for (double sign : {-1., 1.})
            {
                g.box(centre + X * (.405 * sign), {.019, .022, h}, wood(0x77ad86));
                g.box(centre + Z * ((h - .018) * sign), {.419, .023, .017}, wood(0x8bb07e));
            }
            if (offset > .5)
            {
                daisy(g, centre + Y * .021, Y, -X, .181, detail(0xffeab1));
                for (double sign : {-1., 1.})
                    daisy(g, centre + Y * .021 + (X + Z) * (.211 * sign), Y, -X, .087, detail(0xffb85a));
            }
        }
        V knob = leaf + V(.338 * side, .079, -.17);
        g.tube(knob, knob + Y * .043, .08, .069, metal(0xaa6b28), 12);
        g.oval(knob + Y * .078, V(.054), brass(), 14);
        for (double z : {.224, 2.227})
            g.tube(jamb + V(0., .267, z), jamb + V(0., .267, z + .21), .028, .028, metal(), 8);
    }
    g.box({.0, y, 2.724}, {1.377, .235, .119}, wood(0x824027));
    g.box({.0, y, 2.843}, {1.421, .251, .031}, wood(0xdc8c3b));
    for (int i = -4; i <= 4; i++)
        daisy(g, {i * .272, y - .236, 2.721}, -Y, X, i % 2 ? .052 : .089, detail(i % 2 ? 0xffba54 : 0xffefcb));
    g.box({0., y, .001}, {gap, .118, .005}, wood(0xa8582b));
}

void timber(Site &s)
{
    auto &g = s.g;
    infill(s, {.0, 2.69, .0}, -Y, 5.34,
           {{-3.478, .733, 1.15, 2.487}, {.0, 1.231, .0, 2.72}, {3.478, .733, 1.15, 2.487}});
    infill(s, {.0, 9.39, .0}, Y, 5.34, {{-3.877, .685, 1.091, 2.487}, {3.877, .685, 1.091, 2.487}});
    for (double side : {-1., 1.})
    {
        infill(s, {5.34 * side, 6.04, .0}, X * side, 3.35, {{-.18 * side, 1.246, 1.056, 2.497}});
        for (double x : {-2.641, .0, 2.641})
        {
            V post(x, 6.04 + side * 3.153, 0.);
            if (fabs(x) > .0)
                g.box(post + Z * 1.578, {.124, .095, 1.578}, upright(0x703321));
        }
    }
    portal(s);
    for (int i = 0; i < 28; i++)
    {
        double y = 2.69 + (i + .5) * (6.7 / 28.);
        int colours[] = {0x974f29, 0xb66336, 0xbc723f, 0xaa552d, 0x985737};
        double x = -5.34;
        while (x < 5.34)
        {
            double end = x + s.vary(2.134, 3.912);
            if (end > 4.314)
                end = 5.34;
            g.box({.5 * (end + x), y, -.058}, {(end - x) * .5 - .003, 6.7 / 56. - .003, .058},
                  wood(colours[s.seed.RandRange(0, 4)]));
            x = end;
        }
    }
    g.box({.0, 6.04, 3.172}, {5.348, 3.362, .076}, wood(0xb57343));
    for (double y : {2.924, 4.422, 6.064, 7.694, 9.16})
    {
        g.box({.0, y, 3.014}, {5.241, .097, .126}, wood(0x6f3926));
        g.box({.0, y, 2.89}, {5.239, .086, .018}, wood(0xba7336));
    }
    for (double side : {-1., 1.})
        g.box({4.994 * side, 6.04, 2.917}, {.129, 3.14, .138}, wood(0x723f2d));
}
} // namespace Home

void Porch::furnish(FValley &v)
{
    Site room(v, base, heading, 13);
    Home::timber(room);
    room.build();
    v.groundContacts(room.g, base, room.orientation, 7);
    Site fittings(v, base, heading, 46);
    Home::interior(fittings);
    Home::hearth(fittings, *this);
    Home::gifts(fittings, *this);
    auto *draw = fittings.build();
    draw->SetCullDistance(15200.f);
    v.groundContacts(fittings.g, base, fittings.orientation, 7);
}
