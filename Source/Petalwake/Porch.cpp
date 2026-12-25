#include "Workshop.h"
#include "Livery.h"

using namespace Spring;

bool Porch::above(V point, double room) const
{
    V d = local(point);
    return fabs(d.X) <= HalfLength - room && fabs(d.Y) <= HalfWidth - room && d.Z > -1.09;
}

namespace
{
using namespace Workshop;

void porchRail(Site &s, V a, V b, int sections)
{
    V span = b - a;
    V along = span.GetSafeNormal(), face = Z ^ along;
    auto &g = s.g;
    auto angle = along.Rotation();
    C darkOak = wood(0x723421), amber = wood(0xa2562d);
    for (int i = 0; i <= sections; ++i)
    {
        V p = a + span * (double(i) / sections);
        g.box(p + Z * .42, {.07, .069, .56}, upright(0x7c4126));
        for (double level : {.08, .81, .943})
            g.box(p + Z * level, {.084, .084, .032}, level == .81 ? metal() : amber);
        g.box(p + Z * 1.01, {.102, .105, .046}, amber);
        g.tube(p + Z * 1.055, p + Z * 1.126, .115, .046, metal(0x3d7464), 8);
        g.oval(p + Z * 1.13, V(.042), brass(), 12);
        if (!i)
            continue;
        double width = span.Size() / sections;
        V center = p - along * (.5 * width);
        g.box(center + Z * .905, {.5 * width, .076, .061}, darkOak, angle);
        g.box(center + Z * .955, {.5 * width, .081, .023}, amber, angle);
        g.box(center + Z * .134, {.5 * width, .052, .048}, darkOak, angle);
        // Scalloped balusters cut from larch. Leave long views of the
        // meadow between the uprights when standing beside the rail.
        for (int k = 1; k < 7; ++k)
        {
            V stem = p - along * (width * k / 7.);
            double widthScale = width / 1.79;
            for (int j = 0; j < 16; ++j)
            {
                auto section = [&](int step) {
                    double t = step / 16.;
                    double curve =
                        .052 + .029 * cos(UE_TWO_PI * 2. * t) + .026 * smooth(.64, .95, fabs(t * 2. - 1.));
                    return V(curve * widthScale, .026, .169 + .69 * t);
                };
                V u = section(j), v = section(j + 1);
                for (double side : {-1., 1.})
                {
                    V c = stem + face * (side * .026);
                    V l = c + Z * u.Z, h = c + Z * v.Z;
                    g.face(l - along * (side * u.X), h - along * (side * v.X), h + along * (side * v.X),
                           l + along * (side * u.X), k % 3 == 0 ? darkOak : amber);
                    V root = stem + along * (u.X * side) + Z * u.Z;
                    V tip = stem + along * (v.X * side) + Z * v.Z;
                    g.face(root - face * (side * .026), root + face * (side * .026), tip + face * (side * .026),
                           tip - face * (side * .026), darkOak);
                }
            }
            for (double side : {-1., 1.})
                g.oval(stem + Z * .505 + face * (.026 * side), V(.019), brass(), 8);
        }
    }
}

// The steel bird, letter motif and loose leaves of stationery tie Tilda's
// sorting desk to the red letter boxes along the route.
void desk(Site &s)
{
    Geo &g = s.g;
    V centre(3.21, 1.943, .884);
    C paint = upright(0x155a5a);
    for (double i : {-1., 1.})
    {
        for (double k : {-1., 1.})
        {
            V foot = centre + V(i * 1.13, k * .361, -.884);
            g.box(foot + Z * .423, {.053, .053, .423}, paint);
            g.box(foot + Z * .064, {.061, .061, .063}, metal());
            s.beam(foot + Z * .38, foot + Z * .786 - X * i * .355, .037, paint);
        }
        g.box(centre + V(0., i * .358, -.124), {1.18, .053, .101}, paint);
    }
    g.box(centre, {1.289, .472, .044}, wood(0x934926));
    g.box(centre - Z * .042, {1.303, .484, .017}, wood(0xd78a45));
    for (int k = 0; k < 3; ++k)
    {
        V p = centre + V((k - 1) * .54, -.419, -.139);
        g.rounded(p, {.262, .015, .075}, .012, wood(0xb66437));
        g.oval(p - Y * .034, V(.031), brass(), 8);
    }
    V centreTray = centre + V(.783, .039, .045);
    for (int k = 0; k < 3; ++k)
        g.box(centreTray + Z * (.009 + .174 * k), {.406, .321, .009}, wood());
    for (int k = -1; k <= 1; ++k)
        g.box(centreTray + Z * .18 + X * (.397 * k), {.009, .321, .18}, upright());
    g.box(centreTray + Y * .314 + Z * .178, {.404, .012, .177}, dark());
    auto letter = [&](V location, double yaw, int n) {
        FRotator tilt(0., yaw, 0.);
        auto at = [&](V d) { return location + tilt.RotateVector(d); };
        C paper = detail(n % 3 == 0 ? 0xf8d498 : n % 3 == 1 ? 0xffedbe : 0xc1e4d6);
        g.box(location, {.14, .09, .005}, paper, tilt);
        for (double sign : {-1., 1.})
            g.tube(at({sign * .14, .089, .005}), at({0., -.012, .005}), .002, .002, wood(0xaa713c), 5);
        g.tube(at({0., -.011, .005}), at({0., -.011, .013}), .023, .02, detail(0xb52825), 12);
        g.oval(at({0., -.011, .014}), {.006, .006, .0015}, brass(), 8);
    };
    for (int k = 0; k < 4; ++k)
    {
        int count = s.seed.RandRange(3, 7);
        for (int j = 0; j < count; ++j)
            letter(centreTray + V(k & 1 ? .191 : -.198, s.vary(-.199, -.141), .024 + .017 * j + .174 * (k / 2)),
                   s.vary(-6., 6.), j);
    }
    for (int i = 0; i < 6; ++i)
        letter(centre + V(-.319 + .081 * i, s.vary(-.16, .026), .049 + .0157 * i), i * 11 - 25, i);
    // The teapot sits on an old beech trivet, its ribbon of brass
    // dulled under the foot. The cup's saucer barely clears the letters.
    const V table = centre + Z * .044;
    const V trivet = table + V(-.889, .154, .0);
    g.tube(trivet - Z * .002, trivet + Z * .012, .125, .123, wood(0x925229), 38);
    g.tube(trivet + Z * .005, trivet + Z * .007, .126, .126, metal(0xb16f34), 38);
    for (int k = 0; k < 11; k++)
    {
        const V pin = trivet + flat(k * UE_TWO_PI / 11.) * .109;
        g.tube(pin + Z * .011, pin + Z * .013, .0034, .0027, metal(0xc8954b), 7);
    }
    // Give these small UV islands time to stream before Lark walks
    // up to the desk. The normal streamer takes back over in flight.
    s.prop(TEXT("Redbreast"), trivet + Z * .0115, FRotator(0., -9., .0), V(1.), Site::Collection::Woodland)
        ->PrestreamTextures(9.f, false);

    const V saucer = table + V(-.679, -.171, .0);
    g.tube(saucer, saucer + Z * .008, .064, .072, detail(0xb9a36d), 40);
    g.tube(saucer + Z * .008, saucer + Z * .013, .072, .102, detail(0xdecca3), 48);
    g.tube(saucer + Z * .013, saucer + Z * .019, .102, .119, detail(0xfcdfb9), 48);
    g.cord([&](double u) { return saucer + Z * .019 + flat(UE_TWO_PI * u) * .118; }, .0029, detail(0x266257), 48,
           6, Z);
    g.cord([&](double u) { return saucer + Z * .019 + flat(UE_TWO_PI * u) * .105; }, .00135, metal(0xd39848), 48,
           5, Z);
    s.prop(TEXT("Edelweiss"), saucer + V(-.017, -.005, .0184), FRotator(0., 195., .0), V(1.),
           Site::Collection::Woodland)
        ->PrestreamTextures(9.f, false);
    const V spoon = saucer + V(-.176, .023, .009);
    const V axis = V(.166, -.986, .0);
    g.oval(spoon - .044 * axis, {.017, .027, .009}, metal(0xb38648), 16);
    g.sweep([&](double u) { return spoon + axis * (.117 * u - .025) - Z * (.004 * u); },
            [](double u) { return .0035 + .0024 * FMath::Square(u); }, metal(0xc99751), 14, 7, X);
    g.oval(spoon + .097 * axis - Z * .004, {.009, .015, .004}, metal(0xecba6d), 12);
}

void basket(Site &s)
{
    V seat(-3.565, 1.956, .491);
    Geo &g = s.g;
    g.rounded(seat, {1.159, .433, .082}, .042, wood(0xb26537));
    for (int i : {-1, 1})
        g.box(seat + V(i * .919, 0., -.245), {.087, .351, .245}, upright());
    seat += Z * .083;
    s.prop(TEXT("Nook"), seat - Z * .002, FRotator(.0, -1.76, .0), V(1.), Site::Collection::Woodland)
        ->PrestreamTextures(9.f, false);
    // A strip of canvas behind the wicker darkens the fine gaps.
    g.oval(seat + Z * .119, {.581, .309, .107}, detail(0x512e23), 38);
    // A hand-wound skein. Each group of strands turns in its own
    // plane, sitting progressively higher over the previous wrapping.
    V yarn = seat + V(-.868, -.147, .112);
    g.oval(yarn, {.116, .117, .111}, detail(0x194f4d), 24);
    for (int i = 0; i < 7; i++)
    {
        const auto turn = FRotator(-9. + 28. * i, 14. + 61. * i, 13. * i).Quaternion();
        for (int j = -4; j <= 4; j++)
        {
            const double offset = .075 * j + .035 * sin(i * 7.91 + .13 * j);
            const double radius = .117 + .00121 * i;
            g.cord(
                [&](double t) {
                    V ring = flat(UE_TWO_PI * t) * cos(offset) + Z * sin(offset);
                    V p = turn.RotateVector(ring * (radius + .0009 * sin(t * UE_TWO_PI * 6. + i)));
                    p.Z = FMath::Max(-.109, p.Z * .932);
                    return yarn + p;
                },
                .00495, detail(j % 3 ? 0x357e70 : 0x489380), 34, 6, Z);
        }
    }
    // A loose end under the ball drops over the lip of the bench.
    const V thread = seat + V(-.868, -.147, .005);
    g.cord([&](double t) { return thread + V(.092 * sin(4.3 * t) + .147 * t, -.287 * t, .0018 * cos(11. * t)); },
           .005, detail(0x479483), 28, 7, Z);
    const V end = thread + V(.092 * sin(4.3) + .147, -.287, .0);
    g.cord([&](double t) { return end + V(.04 * sin(6.9 * t) * t, -.009 - .019 * sin(5. * t) * t, -.305 * t); },
           .0052, detail(0x3c8274), 24, 7, X);
}

void awning(Site &s)
{
    // Hand-stitched striping runs continuously down the scalloped valance.
    auto &g = s.g;
    double left = 1.41, length = 3.58;
    for (int i = 0; i < 15; ++i)
    {
        C canvas = detail(i % 2 ? 0xffefbb : 0xbe4030);
        auto point = [&](double across, double out) {
            return V(left + length * (i + across) / 15., 2.68 - 2.23 * out,
                     3.36 - .627 * out - .122 * sin(UE_PI * out));
        };
        for (int k = 0; k < 10; ++k)
        {
            double a = k * .1, b = a + .1;
            g.face(point(0, a), point(0, b), point(1, b), point(1, a), canvas);
            g.face(point(0, a), point(1, a), point(1, b), point(0, b), tint(canvas, .79, canvas.A));
        }
        auto hem = [&](double t) { return point(t, 1.) - Z * (.073 + .128 * sin(UE_PI * t)); };
        for (int j = 0; j < 8; ++j)
        {
            double u = j / 8., v = (j + 1) / 8.;
            g.face(hem(u), hem(v), point(v, 1.), point(u, 1.), canvas);
            s.beam(hem(u), hem(v), .009, wood(0xf6b657));
        }
    }
    for (double x : {left + .055, left + length - .055})
    {
        V edge(x, .458, 2.717);
        s.beam({x, 2.65, 2.42}, edge, .037, metal());
        s.beam({x, 2.65, 3.49}, edge, .026, metal());
        g.oval(edge, V(.064), brass(), 12);
    }
    g.tube({left, .493, 2.714}, {left + length, .493, 2.714}, .041, .041, dark(), 12);
}
} // namespace

void Porch::build(FValley &v)
{
    using namespace Workshop;
    base = {-730., -293., v.floorZ(-730., -293.) + 3.35};
    Site house(v, base, heading + 90., 6);
    C teal = upright(0x167773);
    V snug(6.04, 0., -.461);
    house.g.box({6.04, 0., -2.989}, {3.37, 5.332, 1.99}, stone(0xb7a186));
    house.chalet(snug, 3.35, 5.34, 3.64, .534, teal, roof(0xb94524), lime(0xffe3b2), false, false, true);
    house.frontDoor({2.67, .19, -3.406}, teal);
    for (double sign : {-1., 1.})
    {
        house.window({2.64, sign * 3.45, -1.97}, -X, Y, teal, false, 1);
        house.window({6.04, sign * 5.33, -1.97}, sign * Y, X, teal, false, 0);
        for (double t : {1.442, 4.926})
            house.g.box({2.639, t * sign, 1.58}, {.094, .108, 1.57}, upright(0x783321));
        V brace(2.481, sign * 1.454, 2.544);
        house.beam(brace, brace - Y * sign * .521 + Z * .518, .069, wood(0x904626));
        house.g.oval(brace - X * .081, V(.037), brass(), 10);
    }
    house.flowerBox({2.39, 0., 3.429}, -1., .763);
    for (double sign : {-1., 1.})
    {
        house.flowerBox({9.693, sign * 3.877, .924}, 1., .826);
        house.flowerBox({2.39, sign * 3.478, .978}, -1., .834);
    }
    // Geraniums on the outside of the meadow rail, below the sightline.
    for (int k = 0; k < 6; ++k)
        house.flowerBox({-2.883, (k - 2.5) * 1.751, .693}, -1., .676);
    house.build();
    v.groundContacts(house.g, base, house.orientation, 6);
    v.groundContacts(house.g, base, house.orientation, 7);

    Site s(v, base, heading, 6);
    Geo &g = s.g;
    g.box({0., 0., -.192}, {HalfLength, HalfWidth, .107}, dark());
    for (int j = 0; j < 24; ++j)
    {
        double y = HalfWidth * ((j + .5) / 12. - 1.);
        double start = -HalfLength;
        int timber[] = {0x99552e, 0xa56339, 0xc27d45, 0xbc7240, 0xac6231};
        while (start < HalfLength)
        {
            double end = start + s.vary(2.627, 4.127);
            if (end > HalfLength - 1.152)
                end = HalfLength;
            C finishBoard = wood(timber[s.seed.RandRange(0, 4)]);
            g.box({.5 * (start + end), y, -.052}, {.5 * (end - start) - .004, HalfWidth / 24. - .003, .052},
                  finishBoard);
            for (double a : {start + .073, end - .073})
                for (double sign : {-1., 1.})
                    g.tube({a, y + .051 * sign, -.005}, {a, y + .051 * sign, .001}, .009, .009, metal(), 6);
            start = end;
        }
    }
    for (double x : {-5.08, -1.851, 1.851, 5.08})
    {
        V foot(x, -2.324, 0.);
        V anchor = s.ground(foot) - Z * .437;
        g.box(anchor + Z * .466, {.321, .32, .555}, stone());
        g.box(anchor + Z * .991, {.362, .361, .091}, stone(0xb69f83));
        s.beam(anchor, foot - Z * .22, .194, upright());
        s.beam(foot - Z * 1.81, foot + Y * 1.733 - Z * .236, .121, dark());
        if (x < 5.)
            s.beam(foot - Z * 1.405, foot + X * 1.355 - Z * .195, .104, wood());
        if (x > -5.)
            s.beam(foot - Z * 1.405, foot - X * 1.355 - Z * .195, .104, wood());
        s.clear(foot, 1.689, 1.19);
    }
    g.box({0., -2.681, -.17}, {HalfLength + .046, .067, .177}, wood());
    g.box({0., -2.731, -.103}, {HalfLength + .057, .046, .046}, wood(0xe0a155));
    porchRail(s, {-5.253, -2.578, 0.}, {5.253, -2.578, 0.}, 6);
    porchRail(s, {-5.253, -2.578, 0.}, {-5.253, 2.578, 0.}, 3);
    porchRail(s, {5.253, .638, 0.}, {5.253, 2.578, 0.}, 1);
    s.clear({-5.05, .31, 0.}, 2.265, 1.19);
    s.clear({5.16, 1.783, 0.}, 1.074, 1.19);
    // Four recessed brass marks leave a clear launching lane.
    for (double x : {2.201, 4.676})
        for (double d : {-.446, .446})
        {
            V a(x, -.86 + d, 0.);
            g.tube(a - Z * .012, a + Z * .004, .092, .091, metal(), 24);
            g.tube(a + Z * .003, a + Z * .006, .067, .066, brass(), 24);
            g.tube(a + Z * .005, a + Z * .008, .043, .042, teal, 5);
        }
    awning(s);
    desk(s);
    basket(s);
    s.build();
    v.groundContacts(s.g, base, s.orientation, 6);
    v.groundContacts(s.g, base, s.orientation, 7);
    furnish(v);
    v.keeper.facing = FRotator(0., heading + 18., 0.);
    s.resident({2.735, .81, .002}, PostalRound::PostOffice, v.keeper);
}
