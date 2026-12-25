#include "Cottage.h"

namespace Home
{
void books(Site &s, V left, double length, double height)
{
    C covers[] = {detail(0x17504e), detail(0x313d54), detail(0x912d29), detail(0x97522e),
                  detail(0x445539), detail(0xb45f3a), detail(0x6d3147), detail(0x286466)};
    double x = .0;
    while (x < length - .063)
    {
        double w = FMath::Min(s.vary(.046, .101), length - x);
        double rise = s.vary(.694, .993) * height;
        V a = left + X * (x + .5 * w) + Z * (.5 * rise) + Y * s.vary(-.019, .022);
        C cover = covers[s.seed.RandRange(0, 7)];
        s.g.box(a + Y * .018, {.49 * w, .109, .5 * rise}, cover);
        s.g.box(a + Y * .021, {.38 * w, .106, .5 * rise + .001}, detail(0xd6b481));
        s.g.rounded(a - Y * .101, {w * .491, .022, .5 * rise}, .009, cover);
        for (double k : {-.376, .231, .374})
            s.g.box(a - Y * .124 + Z * (k * rise), {.419 * w, .0018, .004}, metal(0xd48c32));
        s.g.box(a - Y * .126 + Z * (rise * .061), {w * .304, .002, rise * .068}, detail(0xe4b16a));
        x += w + .002;
    }
}

void honeyPot(Site &s, V root, double size, int rgb)
{
    Geo &g = s.g;
    C glaze = detail(rgb);
    double h = .244 * size, w = .107 * size;
    auto band = [&](double a, double b, double ra, double rb, C c) {
        g.tube(root + Z * (a * h), root + Z * (b * h), w * ra, w * rb, c, 16);
    };
    band(.0, .16, .7, .941, glaze);
    band(.16, .673, .941, 1., glaze);
    band(.673, .813, 1., .75, glaze);
    band(.813, .936, .75, .74, glaze);
    band(.133, .178, .956, .97, detail(0xffd795));
    band(.609, .663, 1.008, 1.025, detail(0xffd795));
    band(.851, .982, .88, .911, wood(0xb06a31));
    band(.954, 1., .928, .893, brass());
    g.oval(root + Z * (1.027 * h), V(w * .204), wood(), 9);
    for (int j = 0; j < 6; j++)
    {
        V n = flat(UE_TWO_PI * j / 6.);
        daisy(g, root + Z * (h * .396) + n * (w * .991), n, Z ^ n, w * .287, detail(0xfff0c4));
    }
}

namespace
{
void rug(Site &s)
{
    Geo &g = s.g;
    V centre(-.46, 5.682, .011);
    constexpr int count = 112;
    auto seam = [&](double t, double r) {
        double angle = t * UE_TWO_PI;
        return centre + V(2.834 * cos(angle), 1.52 * sin(angle), .0) * r;
    };
    // The warp and weft run in the same direction across all the rings.
    // Use adjoining pieces instead of laying one plane over another.
    struct Stripe
    {
        double edge;
        int dye;
    };
    Stripe bands[] = {{.256, 0x224653}, {.277, 0xf1a64a}, {.298, 0x72352e}, {.546, 0xa03e2c}, {.583, 0xb95436},
                      {.615, 0x7a2824}, {.632, 0xf4ad46}, {.662, 0xffddb2}, {.675, 0xba5f3e}, {.818, 0x22585c},
                      {.834, 0xb6502b}, {.862, 0xf1ba64}, {.894, 0x97372e}, {.945, 0xa63f2d}, {.957, 0x773928},
                      {.985, 0xe18137}, {1., 0x742637}};
    double inner = 0.;
    for (auto band : bands)
    {
        for (int i = 0; i < count; i++)
        {
            double a = double(i) / count, b = double(i + 1) / count;
            g.face(seam(a, inner), seam(a, band.edge), seam(b, band.edge), seam(b, inner), cloth(band.dye));
        }
        inner = band.edge;
    }
    daisy(g, centre + Z * .003, Z, X, .343, cloth(0xffdda3));
    for (int i = 0; i < 48; i++)
    {
        double a = double(i) / 48., half = .0097;
        V c = seam(a, .746) + Z * .003;
        if (i % 2)
            g.face(seam(a, .69) + Z * .003, seam(a + half, .745) + Z * .003, seam(a, .802) + Z * .003,
                   seam(a - half, .745) + Z * .003, cloth(0xe49149));
        else
            daisy(g, c, Z, X, .101, cloth(0xffe2a9));
    }
    for (int i = 0; i < 16; i++)
    {
        double a = i / 16.;
        V u = seam(a, .32) + Z * .003, v = seam(a - .024, .478) + Z * .003, w = seam(a, .591) + Z * .003,
          q = seam(a + .024, .478) + Z * .003;
        g.face(u, v, w, q, cloth(i % 2 ? 0xe59542 : 0xe7b767));
        g.face(u + Z * .002, (v + u) * .5 + Z * .002, (w + u) * .5 + Z * .002, (q + u) * .5 + Z * .002,
               cloth(0x722d2b));
    }
    for (int i = 0; i < count * 2; i++)
    {
        double a = double(i) / (count * 2);
        V p = seam(a, .997);
        V thread = (p - centre).GetSafeNormal2D();
        g.tube(p, p + thread * s.vary(.041, .086) + Z * (-.004) + (Z ^ thread) * s.vary(-.017, .017), .012, .018,
               cloth(i % 3 ? 0xe9bf84 : 0xd07946), 4);
    }
}

void bedside(Site &s)
{
    Geo &g = s.g;
    V centre(-4.132, 7.914, 0.);
    C pine = wood(0xa76132), cream = cloth(0xffe1ad), paint = upright(0x196468);
    for (double side : {-1., 1.})
    {
        V edge = centre + X * (.858 * side);
        g.box(edge + Z * .353, {.071, 1.176, .137}, pine);
        for (double end : {-1., 1.})
        {
            V post = edge + Y * (1.15 * end);
            double height = end < .0 ? .84 : 1.47;
            g.box(post + Z * (height * .5), {.077, .077, height * .5}, paint);
            for (double z : {.083, height - .081})
                g.box(post + Z * z, {.091, .091, .033}, wood(0xdf9e48));
            g.oval(post + Z * height, V(.088), pine, 12);
        }
        V end = centre + Y * (1.18 * side);
        g.box(end + Z * .364, {.867, .063, .139}, paint);
    }
    // The arched headboard is made from narrow boards with a brass edge.
    for (int i = -8; i <= 8; ++i)
    {
        double h = 1.284 + .298 * (1. - FMath::Square(i / 8.));
        V a = centre + V(i * .094, 1.166, .0);
        g.box(a + Z * (.5 * h), {.046, .056, h * .5}, paint);
        g.box(a + Z * h, {.048, .067, .024}, wood(0xe9a044));
        if (i % 2 == 0)
            daisy(g, a - Y * .059 + Z * (h - .182), -Y, X, i == 0 ? .138 : .071, detail(0xffebbd));
    }
    g.rounded(centre + Z * .493, {.862, 1.14, .148}, .082, cream);
    for (double side : {-1., 1.})
    {
        V pillow = centre + V(side * .396, .806, .748);
        g.rounded(pillow, {.397, .281, .147}, .12, side < .0 ? cloth(0xffe5af) : cloth(0xfbc394),
                  FRotator(.0, side * 7., -13.));
        g.cord(
            [&](double t) {
                return pillow + FRotator(.0, side * 7., -13.)
                                    .RotateVector(V(.412 * cos(t * UE_TWO_PI), .291 * sin(t * UE_TWO_PI), .029));
            },
            .009, cloth(0xc26738), 36, 5, Z);
    }
    // A patchwork throw folds down over both side rails and the foot.
    auto quilt = [&](double x, double y) {
        double d = FMath::Max(.0, fabs(x) - .86), e = FMath::Max(.0, -1.18 - y);
        double puff = sin(x * UE_PI / .224) * sin(y * UE_PI / .222);
        return centre + V(FMath::Clamp(x, -.86, .86) + FMath::Sign(x) * .091 * sin(1.51 * sat(d / .174)),
                          FMath::Max(-1.18, y) - .093 * sin(1.5 * sat(e / .171)),
                          .684 + .028 * puff * puff - .75 * sqrt(e * e + d * d));
    };
    constexpr int colours[] = {0xe5ad5a, 0x167078, 0xb5432f, 0x348b81, 0xe89048, 0x235564, 0xdd7251, 0xffdc95};
    for (int y = 0; y < 9; y++)
        for (int x = 0; x < 12; x++)
        {
            double u = (x - 6) * .224, v = (y - 7) * .222;
            C c = cloth(colours[(x + 3 * y + ((x / 3 + y / 3) % 2) * 2) % 8]);
            for (int i = 0; i < 3; i++)
                for (int j = 0; j < 3; j++)
                {
                    double a = u + .224 * i / 3., b = v + .222 * j / 3.;
                    g.face(quilt(a, b), quilt(a + .224 / 3., b), quilt(a + .224 / 3., b + .074),
                           quilt(a, b + .074), c);
                }
            if ((x + y) % 3 == 1 && x >= 3 && x < 9 && y >= 2)
                daisy(g, quilt(u + .112, v + .111) + Z * .002, Z, X, .079, cloth(0xffefb9));
        }
    g.sweep([&](double t) { return quilt((t - .5) * 2.58, .418) + Z * .028; },
            [](double t) { return .062 + .012 * sin(t * 9.); }, cloth(0xffd99e), 39, 9, Y, .758);
    V night(-2.789, 8.647, .0);
    g.box(night + Z * .319, {.301, .372, .319}, upright(0x723c26));
    for (double h : {.201, .475})
    {
        g.rounded(night + V(.0, -.384, h), {.263, .038, .115}, .019, pine);
        g.oval(night + V(.0, -.439, h), V(.027), brass(), 8);
    }
    g.box(night + Z * .667, {.338, .413, .048}, wood(0x633322));
    V lamp = night + Z * .717;
    g.oval(lamp + Z * .117, {.142, .142, .164}, detail(0x29786b));
    g.tube(lamp + Z * .164, lamp + Z * .481, .059, .042, brass(), 13);
    g.tube(lamp + Z * .341, lamp + Z * .624, .27, .165, glass(0xffad49), 24);
    g.tube(lamp + Z * .332, lamp + Z * .357, .274, .269, detail(0xa82c28), 24);
    g.tube(lamp + Z * .617, lamp + Z * .631, .174, .162, detail(0xb2382b), 24);
    s.warmth(lamp + Z * .449 - Y * .329, 1.869, 2.607);
}

void shelving(Site &s)
{
    V base(-1.095, 8.923, .0);
    Geo &g = s.g;
    C walnut = wood(0x874525);
    g.box(base + V(.0, .207, 1.172), {1.248, .061, 1.17}, upright(0x532d23));
    for (double sign : {-1., 1.})
    {
        g.box(base + V(sign * 1.271, .0, 1.192), {.064, .246, 1.191}, upright(0x865137));
        V corbel = base + V(sign * 1.175, -.337, 2.113);
        s.beam(corbel + Z * .211, corbel + Y * .139, .047, walnut);
    }
    for (double h : {.141, .619, 1.031, 1.501, 1.916, 2.348})
    {
        g.box(base + Z * h, {1.265, .261, .031}, walnut);
        g.box(base + Z * h - Y * .253, {1.31, .026, .022}, wood(0xcb7b34));
    }
    g.box(base + Z * 2.407, {1.399, .357, .046}, wood(0x633722));
    g.box(base + Z * 2.466, {1.357, .314, .022}, wood(0xcc8841));
    for (int i = 0; i < 3; i++)
    {
        V box = base + V((i - 1) * .791, -.042, .369);
        g.rounded(box, {.373, .181, .168}, .028, wood(i % 2 ? 0x9a683b : 0xb78847));
        g.box(box - Y * .191, {.115, .021, .055}, metal(0x986227));
        g.box(box - Y * .214, {.089, .004, .039}, detail(0xffdfa2));
        for (int j = 0; j < 5; j++)
            g.box(box + V(.0, .0, (j - 2) * .064), {.37, .189, .012}, wood(0xaf7133));
    }
    books(s, base + V(-1.199, -.104, .655), 1.537, .296);
    books(s, base + V(-.522, -.114, 1.063), 1.656, .336);
    books(s, base + V(-1.209, -.101, 1.533), .796, .341);
    books(s, base + V(.429, -.123, 1.533), .723, .345);
    // Leave the highest shelf for mementos from the six houses.
    for (double x : {.61, .917})
        honeyPot(s, base + V(x, -.057, .655), x > .7 ? .955 : 1.189, x > .7 ? 0x177169 : 0xba3d2a);
    V lamp = base + V(-.036, -.094, 1.54);
    g.tube(lamp, lamp + Z * .041, .127, .128, metal(), 11);
    g.tube(lamp + Z * .028, lamp + Z * .241, .113, .091, glass(), 9);
    g.tube(lamp + Z * .226, lamp + Z * .302, .137, .036, metal(), 11);
    g.oval(lamp + Z * .317, V(.031), brass(), 9);
    for (int j = 0; j < 5; j++)
    {
        V v = flat(j * UE_TWO_PI / 5.);
        g.tube(lamp + v * .121, lamp + v * .102 + Z * .229, .008, .008, metal(), 5);
    }
    for (int i = 0; i < 4; i++)
    {
        V p = base + V(-.883, -.051, 1.097 + i * .072);
        FRotator angle(.0, 7. - i * 4., .0);
        g.box(p, {.231, .142, .033}, i % 2 ? detail(0x163d49) : detail(0x843d24), angle);
        g.box(p, {.224, .144, .025}, detail(0xebca85), angle);
    }
    V cupboard(-4.828, 3.677, .0);
    g.box(cupboard + Z * 1.008, {.339, .463, 1.007}, upright(0x764526));
    for (double k : {.0, 1.})
    {
        g.box(cupboard + Z * (.114 + 1.919 * k), {.389, .496, .072}, wood(0x642d20));
        g.box(cupboard + Z * (.186 + 1.919 * k), {.401, .505, .022}, wood(0xc88a44));
    }
    for (double sign : {-1., 1.})
    {
        V door = cupboard + V(.376, sign * .213, 1.076);
        g.box(door, {.023, .208, .846}, upright(0x126563));
        g.box(door + X * .031, {.013, .163, .753}, upright(0x237c71));
        g.oval(door + X * .073 - Y * (sign * .128), V(.035), brass(), 9);
        for (int i = -1; i <= 1; i++)
            daisy(g, door + X * .045 + Z * (i * .453), X, Y, .108, detail(0xf8cc72));
    }
}

void breakfast(Site &s)
{
    auto &g = s.g;
    // Breakfast set by the east window: a split loaf, apple, cheese,
    // thick glazed dishes and a little bowl on the floor for Pip.
    V table(4.509, 5.787, .886);
    C blue = detail(0x22737c), crust = detail(0xc57130), cream = detail(0xffe5b1);
    g.rounded(table, {.628, 1.32, .062}, .032, wood(0xaf6937));
    g.box(table - Z * .085, {.603, 1.31, .03}, wood(0x713821));
    for (double i : {-1., 1.})
        for (double j : {-1., 1.})
        {
            V a = table + V(i * .48, j * 1.14, -.886);
            g.tube(a, a + Z * .799, .056, .083, upright(0x156258), 8);
            for (double z : {.077, .491, .689})
                g.tube(a + Z * z, a + Z * (z + .047), .084, .086, wood(0x924a24), 8);
            s.beam(a + Z * .389, a + Y * (-.329 * j) + Z * .753, .036, wood(0x187069));
        }
    V stool(3.533, 5.15, .0);
    for (int k = 0; k < 4; k++)
    {
        V out = flat((k + .5) * UE_HALF_PI);
        s.beam(stool + out * .305, stool + out * .203 + Z * .511, .044, upright(0x99452b));
    }
    g.tube(stool + Z * .476, stool + Z * .569, .288, .316, wood(0x96451e), 20);
    g.oval(stool + Z * .567, {.309, .309, .071}, cloth(0xb9412d), 24);
    for (int i = 0; i < 16; i++)
        g.oval(stool + flat(i * UE_PI / 8.) * .295 + Z * .604, V(.011), detail(0xffc974), 7);
    table.Z += .062;
    for (int j = 0; j < 9; j++)
        g.box(table + V(.0, (j - 4) * .086, .006), {.629, .043, .006}, cloth(j % 2 ? 0xf9af88 : 0xffedc6));
    V board = table + V(.105, .067, .032);
    g.rounded(board, {.296, .224, .018}, .015, wood(0xd7974b), FRotator(.0, 11., .0));
    V loaf = board + Z * .093 + X * .046;
    g.oval(loaf, {.227, .132, .102}, crust, 22);
    for (int i = -1; i <= 1; i++)
        g.cord(
            [&](double t) {
                double u = UE_PI * (.24 + .52 * t);
                return loaf + V(i * .083 + .031 * cos(u), .128 * cos(u), .103 * sin(u) - .006 * i * i);
            },
            .012, detail(0xe7af52), 11, 5, X);
    auto dish = [&](V a, double size) {
        g.tube(a, a + Z * .037, .133 * size, .209 * size, blue, 22);
        g.tube(a + Z * .037, a + Z * .051, .207 * size, .215 * size, cream, 22);
        g.tube(a + Z * .051, a + Z * .054, .188 * size, .189 * size, blue, 22);
    };
    V plate = table + V(-.264, -.635, .0);
    dish(plate, 1.);
    for (int i = 0; i < 2; i++)
    {
        V toast = plate + V(.063 * i - .04, .0, .071 + .033 * i);
        g.rounded(toast, {.106, .104, .016}, .013, crust, FRotator(.0, i * 16., .0));
        g.rounded(toast + Z * .013, {.092, .089, .006}, .005, detail(0xeab260), FRotator(.0, i * 16., .0));
    }
    g.box(plate + V(.053, -.031, .134), {.056, .048, .011}, detail(0xffcd4e), FRotator(.0, 17., .0));
    V cup = table + V(-.214, -1.035, .0);
    g.tube(cup, cup + Z * .164, .074, .089, cream, 20);
    g.tube(cup + Z * .127, cup + Z * .152, .087, .09, blue, 20);
    g.tube(cup + Z * .163, cup + Z * .167, .076, .081, detail(0x47241b), 20);
    g.cord(
        [&](double t) { return cup - Y * (.063 + .074 * sin(t * UE_PI)) + Z * (.088 + .047 * cos(t * UE_PI)); },
        .014, blue, 14);
    honeyPot(s, table + V(.277, -.915, .0), 1.156, 0xc24428);
    V pot = table + V(.32, .829, .0);
    g.tube(pot, pot + Z * .237, .077, .116, blue, 16);
    g.tube(pot + Z * .214, pot + Z * .249, .133, .128, brass(), 16);
    for (int i = 0; i < 13; i++)
    {
        V toward = flat(i * 2.4);
        V root = pot + Z * .22 + toward * .056;
        V tip = root + toward * s.vary(.016, .174) + Z * s.vary(.131, .34);
        g.tube(root, tip, .006, .004, detail(0x376932), 5);
        V normal = (toward + Z * .68).GetSafeNormal();
        daisy(g, tip, normal, (Z ^ normal).GetSafeNormal(), .059, detail(i % 2 ? 0xffdfa2 : 0xf3743f));
        g.oval(FMath::Lerp(root, tip, .413) + toward * .046, {.077, .029, .013}, detail(0x518747), 8,
               (tip - root).Rotation());
    }
    V bowl(2.043, 3.491, .007);
    g.tube(bowl, bowl + Z * .104, .225, .184, detail(0xc7432c), 24);
    g.tube(bowl + Z * .087, bowl + Z * .117, .192, .183, cream, 24);
    g.tube(bowl + Z * .108, bowl + Z * .118, .164, .161, blue, 24);
    g.tube(bowl + Z * .117, bowl + Z * .119, .148, .146, detail(0xfff5d8), 24);
    for (int i = 0; i < 7; i++)
    {
        V v = flat(i * UE_TWO_PI / 7.);
        g.oval(bowl + Z * .05 + v * .206, {.018, .018, .019}, cream, 8);
    }
    V cupboard(4.333, 8.771, .0);
    g.box(cupboard + Z * .431, {.793, .413, .431}, upright(0x714129));
    g.rounded(cupboard + Z * .873, {.831, .462, .057}, .031, wood(0xb96537));
    for (int i = 0; i < 3; i++)
    {
        V a = cupboard + V((i - 1) * .504, -.432, .411);
        g.rounded(a, {.238, .029, .354}, .017, upright(0x2f7667));
        g.box(a - Y * .03, {.168, .012, .258}, upright(0x436148));
        g.oval(a + V(.148, -.066, .279), V(.029), brass(), 8);
        daisy(g, a - Y * .044, -Y, X, .136, detail(0xfab45b));
    }
    for (int i = 0; i < 3; i++)
        honeyPot(s, cupboard + V(.01 + i * .253, -.047, .929), .957 - i * .14, i % 2 ? 0x347b61 : 0xe68337);
    V fruit = cupboard + V(-.429, -.036, .927);
    dish(fruit, 1.211);
    for (int j = 0; j < 6; j++)
    {
        V a = fruit + flat(j * 1.257) * (j == 5 ? .0 : .13) + Z * (j == 5 ? .228 : .133);
        g.oval(a, {.081, .081, .083}, detail(j % 3 ? 0xc63926 : 0xe8a53d), 12);
        g.tube(a + Z * .063, a + Z * .117 + X * .015, .006, .008, dark(), 6);
        g.oval(a + Z * .1 + X * .039, {.045, .018, .008}, detail(0x476435), 8, FRotator(17., j * 9., .0));
    }
}

void herbs(Site &s, V start)
{
    Geo &g = s.g;
    g.tube(start - Y * .654, start + Y * .643, .022, .022, metal(), 8);
    for (double i : {-1., 1.})
        s.beam(start + Y * (.628 * i), start + X * .376 + Y * (.628 * i), .024, metal());
    for (int i = 0; i < 5; i++)
    {
        V tie = start + Y * ((i - 2) * .256) - Z * (.173 + s.vary(.0, .127));
        g.cord(
            [&](double t) {
                return FMath::Lerp(start + Y * ((i - 2) * .256), tie, t) + X * (.017 * sin(t * UE_PI));
            },
            .008, wood(0xc98346), 6, 5, Y);
        for (int j = 0; j < 9; j++)
        {
            V out = flat(j * 2.4);
            V end = tie - Z * s.vary(.227, .413) + out * (.036 + .008 * j);
            C leaf = detail((i + j) % 3 ? 0x567c39 : 0x869142);
            g.tube(tie + out * .019 + Z * .066, end, .009, .006, leaf, 5);
            for (double t : {.239, .539, .759})
            {
                V u = FMath::Lerp(tie, end, t);
                FRotator turn(-61., (j + t) * 137., .0);
                g.oval(u + turn.Vector() * .044, {.084, .023, .009}, leaf, 7, turn);
            }
            if (i % 2)
                g.oval(end, {.014, .014, .086}, detail(j % 2 ? 0x8c6a9f : 0xb493c3), 8);
        }
        g.tube(tie, tie + Z * .034, .04, .041, cloth(0xc6452a), 10);
    }
}
} // namespace

void interior(Site &s)
{
    rug(s);
    bedside(s);
    shelving(s);
    breakfast(s);
    herbs(s, {4.832, 3.828, 2.477});
    herbs(s, {4.846, 7.937, 2.487});
}
} // namespace Home
