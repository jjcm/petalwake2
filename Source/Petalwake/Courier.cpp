#include "Valley.h"
#include "Livery.h"
#include "Saddlery.h"
#include "Workshop.h"
#include "FeltCut.h"

namespace Livery
{
// The shaft follows the curve of a coppiced hazel shoot. The last third
// of the bristles is free to flex about the trailing copper ferrule.
void broom(Geo &g, Geo &tail)
{
    auto line = [](double t) { return shaft(-1.29 + t * 2.65); };
    g.sweep(
        line, [](double u) { return .039 - .012 * u + .009 * smooth(.89, 1, u); }, hideColor(0x673224), 36, 20);
    for (int j = 0; j < 13; ++j)
    {
        double a = j * 2.4;
        g.cord([&](double u) { return line(u) + V(0, sin(a + u * .85), cos(a + u * .85)) * (.039 - .012 * u); },
               .0019, hideColor(j % 2 ? 0x9b522b : 0x542524), 22, 4);
    }
    Saddle::stitch(g);
    Wrapping::wind(g);
    g.oval(line(1.), V(.053), brass(), 20);
    g.oval(line(1.) + Z * .041, V(.032), hideColor(0x61e8e8));
    FRandomStream seed(839);
    auto rand01 = [&]() { return double(seed.FRand()); };
    V root(-.78, 0, -.004);
    g.sweep([&](double u) { return root + V(-u * .58, 0, -.046 * u); },
            [](double u) { return .044 + smooth(0, .8, u) * .067; }, hideColor(0x6f3b24), 12, 24);
    V pivot(-1.246, 0, -.041);
    const C straw[] = {felt(0x884922), felt(0xa55d25), felt(0xc78232),
                       felt(0xdc9b4d), felt(0xe6b362), felt(0x9b5524)};
    tail.oval({-.167, 0, -.029}, {.301, .091, .081}, felt(0x774026), 20, FRotator(6, 0, 0));
    tail.uv.Init(UV(0, 0), tail.p.Num());
    for (int k = 0; k < 866; k++)
    {
        double a = k * 2.4 + .062 * rand01(), rad = pow(rand01(), .572);
        double cluster = .567 * cos(a * 8.392) + .395 * sin(a * 3.48);
        double len = .694 + .263 * rand01() + .059 * cluster - .061 * rad;
        V dir(0, cos(a), sin(a)), side(0, -sin(a), cos(a));
        double width = .0054 + .0053 * rand01(), lift = .027 * rand01(), twist = rand01() - .5;
        C color = straw[seed.RandRange(0, 5)];
        int start = tail.p.Num();
        tail.sweep(
            [&](double u) {
                double spread = smooth(.197, .796, u);
                double shell = rad * (.092 + .027 * spread + .089 * u * u + .015 * spread * cluster);
                return -X * (len * u - .059) + Z * (-.103 * u + .014 * u * u + lift * u) + dir * shell +
                       side * (twist * u * .072 + sin(u * 8. + a * 4) * .0064 + .021 * spread * sin(a * 7.));
            },
            [&](double u) { return width * (1. - .914 * smooth(.573, 1, u)); }, color, 8, 4, X);
        for (int j = start; j < tail.p.Num(); j++)
            tail.uv.Add(UV(((j - start) / 4) / 8., FMath::Fmod(a, UE_TWO_PI)));
    }
    for (int k = 0; k < 119; k++)
    {
        double a = UE_TWO_PI * k / 119;
        V d(0, cos(a), sin(a));
        g.cord(
            [&](double t) { return root + V(-t * .548, 0, -.042 * t) + d * (.048 + .063 * smooth(0, .84, t)); },
            .005, straw[seed.RandRange(0, 5)], 10, 5, X);
    }
    for (double offset : {-.948, -1.17, -1.264})
    {
        double radius = offset > -1 ? .077 : .12;
        V b(offset, 0, (offset + .78) * .092);
        g.tube(b - X * .036, b + X * .036, radius, radius - .003, hazel(), 36);
        for (int j : {-1, 1})
        {
            V c = b + X * (j * .034);
            g.tube(c - X * .006, c + X * .006, radius + .005, radius + .005, brass(), 36);
        }
        for (int k = 0; k < 12; ++k)
        {
            double a = UE_TWO_PI * k / 12;
            g.oval(b + V(0, cos(a), sin(a)) * radius, V(.009), brass(), 8);
        }
    }
}

// A miniature pillion for Pip. Two leather loops over the straw hold
// the wooden tray, with a padded top and a braided rush border.
void pillion(Geo &g)
{
    const V pad = Kitten::saddle();
    g.rounded(pad - Z * .048, {.221, .128, .022}, .018, conker());
    g.rounded(pad - Z * .026, {.217, .126, .026}, .023, felt(0x15606c));
    // Straight sections joined by quarter circles, sampled at uniform
    // arc length to keep the twist of the two cords evenly spaced.
    auto rim = [&](double f) {
        double length = .546 + UE_PI * .039;
        double s = FMath::Frac(f * 2.) * length;
        double flip = f >= .5 && f < 1. ? -1. : 1.;
        constexpr double a = UE_HALF_PI * .039;
        V p, n;
        if (s < .362)
        {
            p = {.181 - s, .131, 0.};
            n = Y;
        }
        else if (s < .362 + a)
        {
            n = flat(UE_HALF_PI + (s - .362) / .039);
            p = V(-.181, .092, 0.) + n * .039;
        }
        else if (s < .546 + a)
        {
            p = {-.22, .092 - (s - .362 - a), 0.};
            n = -X;
        }
        else
        {
            n = flat(UE_PI + (s - .546 - a) / .039);
            p = V(-.181, -.092, 0.) + n * .039;
        }
        return TPair<V, V>(pad + p * flip - Z * .014, n * flip);
    };
    for (double side : {-1., 1.})
    {
        g.cord(
            [&](double f) {
                auto r = rim(f);
                double a = UE_TWO_PI * f * 38.;
                return r.Key + (Z * cos(a) + r.Value * sin(a)) * (.0048 * side);
            },
            .0062, side > 0. ? felt(0xc48136) : piping(), 228, 6, Z);
        V p = pad + X * (side * .127) - Z * .048;
        double radius = side < 0. ? .086 : .046;
        for (double sd : {-1., 1.})
        {
            V q = p + sd * .129 * Y;
            g.rounded(q, {.021, .006, .029}, .005, hideColor(0x7b3217));
            g.oval(q + sd * Y * .006, V(.008), brass(), 8);
            g.tube(q - Z * .019, p + Y * (sd * .483 * radius) - Z * (.059 + radius * .87), .014, .012, conker(),
                   9);
        }
        g.tube(p - Y * (.517 * radius) - Z * (.059 + radius * .87),
               p + Y * (.517 * radius) - Z * (.059 + radius * .87), .012, .012, conker(), 9);
        // The brass fittings repeat the small daisies embroidered on the hem.
        V flower = pad + Y * (.129 * side) - Z * .038;
        for (int j = 0; j < 6; ++j)
        {
            double a = UE_TWO_PI * j / 6.;
            g.oval(flower + (X * cos(a) + Z * sin(a)) * .014, {.009, .004, .006}, flax(), 8,
                   FRotator(FMath::RadiansToDegrees(a), 0., 0.));
        }
        g.oval(flower, V(.009), brass(), 9);
    }
}

void hat(Geo &g)
{
    auto brim = Spring::FeltCut::at;
    const int edges = 96;
    C saffron = felt(0xf4a42b), marigold = felt(0xb14a22), ochre = felt(0xd97b1f), straw = felt(0xffcb53);
    for (int r = 0; r <= 14; ++r)
        for (int i = 0; i < edges; ++i)
        {
            double a = UE_TWO_PI * i / edges, f = r / 14., radius = .148 + .222 * f;
            V p = brim(radius, a), u = brim(radius + .0005, a) - p, v = brim(radius, a + .0005) - p;
            V n = (u ^ v).GetSafeNormal(1.e-22, Z);
            int m = g.add(p, blend(ochre, saffron, .32 + .73 * f + .1 * sin(a * 31)), n);
            g.add(p - n * .011, blend(marigold, ochre, f), -n);
            int l = i == edges - 1 ? m - 2 * (edges - 1) : m + 2;
            if (r)
            {
                g.quad(m - 2 * edges, m, l, l - 2 * edges);
                g.quad(l - 2 * edges + 1, l + 1, m + 1, m - 2 * edges + 1);
            }
            if (r == 14)
                g.quad(m, m + 1, l + 1, l);
        }
    for (double r : {.347, .372})
        g.cord([&](double f) { return brim(r, UE_TWO_PI * f) + Z * (r > .36 ? -.004 : .001); },
               r > .36 ? .007 : .0023, r > .36 ? ochre : piping(), edges, 7, X);
    for (int k = 0; k < 144; k++)
    {
        double a = UE_TWO_PI * k / 144.;
        g.tube(brim(.359, a) - Z * .01, brim(.359, a + .027) - Z * .01, .0014, .0014, piping(), 4);
    }
    // A turned-in edge follows the curls, hiding the raw edge inside.
    // Give the opening a lining so there is no visible hole from below.
    for (int i = 0; i < edges; i++)
    {
        double a = UE_TWO_PI * i / edges;
        V d = flat(a);
        int m = g.add(brim(.148, a) - Z * .009, marigold, (-d - Z).GetSafeNormal());
        g.add(brim(.128, a) - Z * .016, felt(0x8b3918), -Z);
        g.add(V(-.016, 0., .149) + d * .121, felt(0x612621), -d);
        int next = i + 1 == edges ? m - 3 * (edges - 1) : m + 3;
        g.quad(m, next, next + 1, m + 1);
        g.quad(m + 1, next + 1, next + 2, m + 2);
    }
    auto crown = [&](double h, double a) {
        double r = .207 * pow(1. - .985 * h, .84) + .008 * sin(h * 13);
        double theta = .3 * pow(h, 2.) + a;
        double droop = smooth(.48, 1, h);
        double turn = .87 * droop;
        double crease = .009 * (sin(6 * theta + 4 * h) + .38 * sin(13 * theta - 10 * h)) * sin(h * UE_PI);
        V axis(cos(turn), 0, sin(turn));
        V pivot(-.02 - .073 * h - .167 * droop, .019 * sin(h * 4.6) + .218 * droop,
                .096 + .58 * h - .145 * droop + .015 * sin(h * 4.) + .032 * smooth(.097, .0, h));
        V point = pivot + (axis * cos(theta) + Y * sin(theta)) * (r + crease);
        // Seat the crown inside the rolled brim all around the ripples.
        // A flat bottom leaves two tiny gaps above the curls at the back.
        if (h < .097)
        {
            double landing = brim(.219, a).Z - .0036;
            point.Z += smooth(.097, .0, h) * (landing - .128);
        }
        return point;
    };
    constexpr int sectors = 64;
    for (int j = 0; j <= 35; j++)
        for (int k = 0; k < sectors; k++)
        {
            double h = j / 35., a = k * UE_TWO_PI / sectors;
            V p = crown(h, a), u = crown(h, a + .001) - p, v = p - crown(h - .001, a);
            V n = (u ^ v).GetSafeNormal(1.e-22, Z);
            C color = blend(ochre, saffron, .4 + .46 * sin(UE_PI * h) + .1 * sin(6 * a + h * 5.));
            int m = g.add(p, color, n);
            int l = k == sectors - 1 ? m - sectors + 1 : m + 1;
            if (j)
                g.quad(m - sectors, l - sectors, l, m);
        }
    V tip = V::ZeroVector;
    int rim = g.p.Num() - sectors;
    for (int j = 0; j < sectors; ++j)
        tip += g.p[rim + j];
    int peak = g.add(tip * (.01 / sectors), saffron, V(-.72, .21, .66).GetSafeNormal());
    for (int j = 0; j < sectors; ++j)
        g.tri(peak, rim + j, rim + (j + 1) % sectors);
    for (int k = 0; k < 4; ++k)
    {
        double a = UE_HALF_PI * k + .7;
        g.cord([&](double f) { return crown(.071 + f * .899, a + .37 * f); }, .0025, ochre, 28);
    }
    for (int k = 0; k <= 8; k++)
        for (int j = 0; j < sectors; j++)
        {
            double a = j * UE_TWO_PI / sectors;
            double z = .066 + .014 * sin(a + .63) + k * .0175;
            V p = crown(z, a) + flat(a) * (.009 + .004 * sin(UE_PI * k / 8));
            int m = g.add(p,
                          k == 0 || k == 8   ? piping()
                          : k == 1 || k == 7 ? felt(0x782229)
                                             : poppy(),
                          (flat(a) + Z * .33).GetSafeNormal());
            int l = j == sectors - 1 ? m - sectors + 1 : m + 1;
            if (k)
                g.quad(m - sectors, l - sectors, l, m);
        }
    V pin(-.107, -.174, .202);
    g.oval(pin, {.047, .026, .043}, brass(), 24);
    auto plume = [&](double h) {
        return pin + V(-.196 * h, -.067 * h + .019 * sin(h * UE_PI), .294 * h - .098 * h * h);
    };
    for (int d : {-1, 1})
        for (int j = 0; j < 48; ++j)
        {
            double h = j / 48.;
            V a = plume(h);
            double width = .053 * pow(sat(sin(h * UE_PI)), .66) * (j % 9 ? .97 : .78);
            V b = a + V(-.065, h * .013, .078) * (1. - h) + V(.7, .26, .72) * d * width;
            g.tube(a, b, .005, .001, j % 7 ? d > 0 ? flax() : piping() : straw, 5);
        }
    g.cord(plume, .004, hazel(), 18, 6);
    for (int j = 0; j < 8; ++j)
    {
        double a = UE_TWO_PI * j / 8;
        V v(cos(a), 0, sin(a));
        g.oval(pin + v * .034 - Y * .023 - X * .011, {.027, .009, .013}, flax(), 12,
               FRotator(a * 180 / UE_PI, 0, 0));
    }
    g.oval(pin - Y * .029 - X * .017, V(.022), ochre, 16);
}
} // namespace Livery

void FValley::courier()
{
    rider.cast(*this, TEXT("Lark"));
    Geo broom, bristles;
    Livery::broom(broom, bristles);
    Geo hatShell;
    Livery::hat(hatShell);
    auto model = [&](Geo &g) {
        M *mesh = make(TEXT("Tailor"));
        g.upload(mesh);
        return mesh;
    };
    pilot = model(broom);
    Geo pad;
    Livery::pillion(pad);
    door.pip.pad = model(pad);
    door.pip.pad->AttachToComponent(pilot, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
    door.pip.pad->SetVisibility(false);
    rushWind = dynamic(TEXT("Thatch"));
    plume = make(TEXT("Thatch"));
    plume->SetBoundsScale(1.77f);
    bristles.upload(plume);
    pack = Workshop::Site(*this, V::ZeroVector, 0.).prop(TEXT("Satchel"), V::ZeroVector);
    feltWind = dynamic(TEXT("Millinery"));
    bonnet = make(TEXT("Millinery"));
    bonnet->SetBoundsScale(1.27f);
    hatShell.upload(bonnet);
    silk = make(TEXT("Drape"));
    wake = make(TEXT("Glow"), false);
    mist = make(TEXT("Mist"), false);
    if (!FParse::Param(FCommandLine::Get(), TEXT("NoPollen")))
    {
        dynamic(TEXT("Pollen"));
        dust.mesh = make(TEXT("Pollen"), false);
        dust.mesh->SetHiddenInSceneCapture(true);
        dust.mesh->SetTranslucentSortPriority(3);
    }
    stars = make(TEXT("Motes"), false);
    foam = make(TEXT("Wisp"), false);
    mist->SetTranslucentSortPriority(4);
    stars->SetTranslucentSortPriority(6);
    foam->SetTranslucentSortPriority(1);
}
