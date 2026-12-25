#include "Components/PointLightComponent.h"
#include "Cottage.h"
#include "Airflow.h"

using namespace Spring;
using namespace Workshop;

namespace Home
{
namespace
{
constexpr double Middle = 1.661, Face = 7.638;
void chimney(Site &s)
{
    auto &g = s.g;
    C terracotta = stone(0xbc5f3a);
    V base(Middle, Face, .0);
    g.rounded(base + V(0., .706, .094), {1.188, 1.096, .094}, .079, stone(0x876454));
    g.rounded(base + V(0., .748, .192), {1.207, 1.165, .048}, .035, stone(0xdb9a6a));
    g.box(base + V(.0, 1.244, .982), {1.111, .287, .936}, stone(0x4c3127));
    g.box(base + V(.0, .549, .245), {.795, .618, .029}, stone(0x613529));
    for (double side : {-1., 1.})
    {
        g.box(base + V(.898 * side, .674, 1.083), {.216, .711, .903}, terracotta);
        for (int j = 0; j < 7; j++)
        {
            C brick = stone(j % 3 == 1 ? 0xd88148 : j % 3 == 2 ? 0xb45732 : 0xc87040);
            g.rounded(base + V(side * .903, -.095, .345 + j * .213), {.217, .09, .103}, .02, brick);
        }
        g.box(base + V(.864 * side, -.091, .884), {.278, .116, .057}, stone(0xdd9a64));
    }
    // The firebox has an actual curved soffit. Radial seams between the
    // warm sandstone voussoirs follow the curve down to both springers.
    for (int j = 0; j < 17; j++)
    {
        double a = UE_PI * j / 17., b = UE_PI * (j + 1) / 17.;
        auto ring = [&](double t, double r, double y) { return base + V(r * cos(t), y, .897 + r * sin(t)); };
        C c = j == 8 ? stone(0xe3ae71) : stone(j % 2 ? 0xce7742 : 0xb55936);
        double outer = j == 8 ? .941 : .898;
        double y = j == 8 ? -.218 : -.19;
        g.face(ring(a, .682, y), ring(a, .682, 1.04), ring(b, .682, 1.04), ring(b, .682, y), stone(0x803c2b));
        g.face(ring(a, .682, y), ring(a, outer, y), ring(b, outer, y), ring(b, .682, y), c);
        g.face(ring(a, outer, y), ring(a, outer, 1.152), ring(b, outer, 1.152), ring(b, outer, y), terracotta);
        V p = ring(a, .716, .002), q = ring(b, .716, .002);
        g.face(p, {p.X, p.Y, 1.88}, {q.X, q.Y, 1.88}, q, terracotta);
        g.face(ring(a, .682, y), ring(a, outer, y), ring(a, outer, .018), ring(a, .682, .018), c);
    }
    g.box(base + V(.0, .726, 1.846), {1.15, .903, .084}, stone(0xa24928));
    g.box(base + V(.0, .691, 1.936), {1.216, .939, .079}, wood(0x6b3225));
    g.box(base + V(.0, .679, 1.962), {1.225, .952, .025}, wood(0xe7954b));
    // Plastered taper joins the visible chimney stack above the eaves.
    for (int side = 0; side < 4; side++)
    {
        auto corner = [&](int i, double t) {
            V extent = FMath::Lerp(V(1.072, .669, .0), V(.593, .456, .0), t);
            return base + V((i == 1 || i == 2) ? extent.X : -extent.X,
                            (i % 4 < 2 ? -extent.Y : extent.Y) + .648 - .033 * t, 2.008 + 1.136 * t);
        };
        g.face(corner(side, 0.), corner(side + 1, 0.), corner(side + 1, 1.), corner(side, 1.), lime(0xf2bc79));
    }
    // A kitchen clock and a star of painted tiles.
    V clock = base + V(0., -.004, 2.54);
    g.tube(clock + Y * .196, clock - Y * .064, .339, .329, wood(0x714526), 36);
    g.tube(clock - Y * .062, clock - Y * .089, .296, .279, brass(), 36);
    g.tube(clock - Y * .087, clock - Y * .098, .259, .255, detail(0xffedc1), 36);
    clock -= Y * .104;
    for (int k = 0; k < 12; k++)
    {
        V toward = V(sin(k * UE_PI / 6.), .0, cos(k * UE_PI / 6.));
        g.tube(clock + toward * .198, clock + toward * .229, .013, .011, metal(), 6);
    }
    g.tube(clock, clock + V(.144, .0, .118), .017, .009, metal(), 6);
    g.tube(clock, clock + V(-.108, .0, .063), .022, .014, metal(), 6);
    g.oval(clock, V(.029), brass(), 9);
    for (double sign : {-1., 1.})
        for (int k = 0; k < 4; k++)
        {
            V tile = base + V(sign * .894, -.198, 1.056 + .173 * k);
            g.box(tile, {.082, .012, .08}, detail(k % 2 ? 0x275f5b : 0x2a7f78));
            daisy(g, tile - Y * .014, -Y, X, .06, detail(0xffd787));
        }
    honeyPot(s, base + V(.746, -.066, 2.017), 1.116, 0xa9382c);
    honeyPot(s, base + V(.993, -.058, 2.017), .923, 0x174b56);
    V candle = base + V(-.892, -.06, 2.014);
    for (int k = 0; k < 3; k++)
    {
        V foot = candle + V(k * .143, .0, .0);
        double h = k == 1 ? .294 : .212;
        g.tube(foot, foot + Z * h, .051, .047, detail(0xffd690), 13);
        g.oval(foot + Z * (h + .057), {.022, .022, .047}, glass(0xffb74e), 10);
    }
    s.warmth(candle + V(.127, -.144, .29), .326, 1.278);
}

void fuel(Site &s)
{
    Geo &g = s.g;
    V centre(Middle, Face + .379, .0);
    for (int k = 0; k < 5; k++)
    {
        V a = centre + V(.0, (k - 2) * .156, .333 + (k % 2) * .086);
        V tangent = FRotator(s.vary(-7., 7.), s.vary(-14., 14.), .0).Vector();
        g.tube(a - tangent * .57, a + tangent * .56, .079, .083, wood(0x381d16), 12, .055);
        for (int i = 0; i < 3; ++i)
        {
            V hot = a + tangent * s.vary(-.42, .378) - Y * .057;
            g.tube(hot, hot + tangent * s.vary(.05, .178), .026, .015, glass(0xe73a0a), 7);
        }
    }
    V front = centre - Y * .463 + Z * .437;
    g.tube(front - X * .656, front + X * .656, .025, .024, metal(), 10);
    for (int i = -4; i <= 4; i++)
    {
        V a = front + X * (.139 * i);
        g.tube(a - Z * .177, a + Z * .096, .017, .011, metal(), 7);
        g.oval(a + Z * .102, V(.019), metal(), 8);
    }
    for (double k : {-1., 1.})
    {
        V post = front + X * (.634 * k);
        g.tube(post - Z * .201, post + Z * .249, .041, .023, metal(), 8);
        g.oval(post + Z * .253, V(.05), brass(), 12);
    }
    // Copper kettle slung over the right edge of the fire.
    C copper = metal(0xd87c39);
    V pot = centre + V(.242, -.166, .867);
    g.oval(pot, {.226, .197, .173}, copper, 22);
    g.tube(pot + Z * .063, pot + Z * .16, .199, .138, metal(0x714325), 24);
    g.tube(pot + Z * .139, pot + Z * .175, .162, .097, copper, 24);
    g.oval(pot + Z * .188, V(.034), metal(), 8);
    g.cord([&](double t) { return pot + Y * .035 + V(cos(t * UE_PI) * .192, .0, .054 + .264 * sin(t * UE_PI)); },
           .018, metal(), 19, 7, Y);
    g.sweep([&](double t) { return pot + V(-.127 - .236 * t, .0, -.033 + .195 * t - .084 * sin(t * UE_PI)); },
            [](double t) { return .086 - .057 * t; }, copper, 15, 9, Y);
    V spout = pot + V(-.363, .0, .162);
    g.tube(spout, spout + V(-.012, .0, .015), .034, .038, copper, 15);
    g.tube(spout + V(-.012, .0, .015), spout + V(-.014, .0, .019), .028, .027, detail(0x211418), 15);
    V hook = pot + Z * .333 + Y * .035;
    g.tube(hook, hook + Z * .368, .016, .014, metal(), 8);
}
} // namespace

void hearth(Site &s, Porch &porch)
{
    chimney(s);
    fuel(s);
    auto light = s.world.comp<UPointLightComponent>();
    light->SetMobility(EComponentMobility::Movable);
    light->SetWorldLocation(s.at({Middle, Face - .399, .733}) * 100.);
    light->SetIntensityUnits(ELightUnits::Candelas);
    light->SetIntensity(5.4);
    light->SetLightColor(C(1., .247, .042));
    light->SetAttenuationRadius(371.);
    light->SetSourceRadius(34.);
    light->SetCastShadows(false);
    porch.firelight = light;
    porch.fire = s.world.make(TEXT("Motes"), false);
    porch.kettle = s.world.make(TEXT("Mist"), false);
    for (M *layer : {porch.fire, porch.kettle})
    {
        layer->SetWorldLocationAndRotation(s.base * 100., s.orientation);
        layer->SetCullDistance(5500.f);
    }
}

// These miniatures appear one at a time on the top shelf. They follow
// the six delivered parcels, including when R brings the courier home.
void gifts(Site &room, Porch &porch)
{
    for (int i = 0; i < 6; i++)
    {
        Site s(room.world, room.base, room.orientation.Yaw, 21 + i);
        auto &g = s.g;
        V p(-2.082 + i * .394, 8.826, 1.948);
        g.tube(p, p + Z * .022, .149, .151, wood(0xe39b47), 16);
        p.Z += .023;
        switch (i)
        {
        case 0:
            g.tube(p, p + Z * .138, .063, .099, detail(0xa9432d), 13);
            for (int j = 0; j < 6; ++j)
            {
                V stem = p + Z * .119;
                V tip = stem + flat(j * 2.399) * .084 + Z * s.vary(.059, .166);
                g.tube(stem, tip, .006, .003, detail(0x448937), 5);
                daisy(g, tip, -Y, X, .051, detail(j % 2 ? 0xf9db58 : 0xfff8e3));
            }
            break;
        case 1:
            honeyPot(s, p, 1.06, 0xff981e);
            break;
        case 2:
            for (double sign : {-1., 1.})
            {
                V mitten = p + V(sign * .063, .0, .112);
                g.oval(mitten, {.059, .044, .124}, cloth(0xbb382c), 13);
                g.oval(mitten + X * (sign * .045), {.038, .042, .061}, cloth(0xbb382c), 10);
                g.tube(mitten + Z * .083, mitten + Z * .148, .061, .054, cloth(0xffebb3), 13);
                daisy(g, mitten - Y * .048, -Y, X, .039, detail(0xffcf63));
            }
            break;
        case 3:
            for (int k = 0; k < 4; k++)
                g.tube(p + Z * (k * .061), p + Z * ((k + 1) * .061), .094 - .009 * k, .085 - .009 * k,
                       detail(k % 2 ? 0xb6392c : 0xffe2a6), 13);
            g.tube(p + Z * .241, p + Z * .261, .091, .092, metal(), 14);
            g.tube(p + Z * .261, p + Z * .319, .047, .048, glass(), 10);
            g.tube(p + Z * .318, p + Z * .367, .071, .009, metal(), 11);
            break;
        case 4:
            g.oval(p + Z * .076, {.161, .081, .082}, detail(0xd47d32), 20);
            for (int j = -1; j <= 1; j++)
                g.oval(p + V(.063 * j, -.042, .116), {.011, .029, .032}, detail(0xffbf64), 8,
                       FRotator(22., .0, .0));
            break;
        default:
            p += Z * .118;
            g.box(p, {.153, .014, .102}, detail(0xffe8ae));
            for (double sign : {-1., 1.})
                g.tube(p + V(.148 * sign, -.016, .099), p - Y * .016, .004, .004, detail(0xb57543), 5);
            g.tube(p - Y * .018, p - Y * .031, .037, .035, detail(0xb52b1d), 12);
            break;
        }
        M *mesh = s.build();
        mesh->SetVisibility(false);
        mesh->SetCullDistance(2800.f);
        porch.keepsakes[i] = mesh;
    }
}
} // namespace Home

void Porch::warmth(FValley &v)
{
    if (!fire || V::DistSquared(v.pos, base) > FMath::Square(63.))
        return;
    for (int i = 0; i < 6; i++)
    {
        bool show = v.door.orders.active && i < v.target;
        if (keepsakes[i]->IsVisible() != show)
            keepsakes[i]->SetVisibility(show);
    }
    const double t = v.clock;
    double flicker = sin(t * 12.8) * .39 + .216 * sin(23. * t) + .367 * sin(t * 8.69) + .115 * sin(t * 16.43);
    firelight->SetIntensity(4.73 + .89 * flicker);
    V eye = local(v.cam->GetActorLocation() * .01);
    V centre(Home::Middle, Home::Face + .379, .0);
    V outward = (eye - centre).GetSafeNormal2D(1.e-7, -Y);
    V horizontal = Z ^ outward;
    Geo flame, steam;
    auto wisp = [&](Geo &geo, V p, V up, double width, C colour) {
        V along = horizontal * width;
        geo.card(p - along - up, p + along - up, p + along + up, p - along + up, colour, colour, outward);
    };
    for (int i = 0; i < 18; i++)
    {
        double atX = .049 * (i - 8.5);
        double phase = t * (5.32 + .078 * i) + i * 4.945;
        double swaying = sin(phase * .834) + .537 * sin(phase * 1.749);
        double length = .163 + .076 * cos(phase) + .034 * sin(t * 29. - i * .52) + .024 * flicker;
        length *= .726 + .417 * smooth(.351, -.156, atX);
        V root = centre + V(atX, -.039 + .122 * sin(i * .76), .386);
        // Narrow tongues break away from a shared bed of embers.
        // The flow reaches each successive row a little later, so the
        // tips curl back on themselves instead of scaling in lockstep.
        for (int j = 0; j <= 9; j++)
        {
            double u = j / 9., convection = phase * 1.731 - 5.19 * u;
            double weave = .081 * swaying + .045 * sin(convection);
            V p = root + X * (u * weave) + Z * (2.17 * length * u - .018);
            double radius =
                (.151 + .021 * sin(convection * 1.31)) * (1. - u * u) * (.571 + .491 * sin(.91 + 4. * u)) + .014;
            V width = horizontal * radius;
            double edge = .61 - .58 * u;
            C shade = tint(dye(u < .17 ? 0xffb443 : u < .51 ? 0xff781d : 0xff400a), 1., .65 - .29 * u);
            int a = flame.tex(p - width, shade, outward, {.0, edge});
            flame.tex(p + width, shade, outward, {1., edge});
            if (j)
                flame.quad(a - 2, a - 1, a + 1, a);
        }
        V spark = root + V(.061 * swaying, .0, .093);
        double age = FMath::Frac(.161 * phase);
        spark += V(.051 * sin(t * 5. + i), -.039, .625 * age);
        wisp(flame, spark, Z * .019, .009, tint(dye(0xffb03b), 1., sin(age * UE_PI) * .939));
    }
    wisp(flame, centre + V(.0, -.187, .514), Z * .64, .776, tint(dye(0xe14100), 1., .118 + .028 * flicker));
    for (int k = 0; k < 23; k++)
    {
        double age = FMath::Frac(k / 23. + t * 1.023);
        V a = centre + V(-.135, -.166, 1.047);
        a += V(-.12 * age - .044 * sin(age * 7. + t) * age, .033 * sin(t * 4. + 3.7 * age), .447 * age);
        double d = .014 + .048 * age;
        wisp(steam, a, Z * (d * 1.731), d,
             tint(dye(0xfff1d1), 1., .246 * smooth(.0, .16, age) * smooth(1., .133, age)));
    }
    // A much finer ribbon over the tea at Tilda's desk. Keep the
    // base attached to the cup while the breeze takes the older wisps.
    const V cup(2.531, 1.773, 1.031);
    const V direction = (eye - cup).GetSafeNormal(1.e-10, -Y);
    const V sideways = (Z ^ direction).GetSafeNormal(1.e-10, X);
    const V rise = direction ^ sideways;
    const V flow = FRotator(.0, heading, .0).UnrotateVector(Airflow(at(cup), t).v).GetClampedToMaxSize(2.);
    const double visible = smooth(8., 3., V::Dist(eye, cup));
    for (int i = 0; i < 18; ++i)
    {
        double age = FMath::Frac((i + .5) / 18. + t * .753);
        double phase = t * 4.15 - 5.72 * age;
        V point = cup + Z * (.012 + .234 * age) + flow * (.083 * age * age) +
                  V(.012 * sin(phase), .009 * cos(phase * 1.32), .0) * (.2 + age);
        double radius = .0076 + .035 * age;
        V h = rise * (radius * 1.61), w = sideways * radius;
        C fine = tint(dye(0xffefd7), 1., .103 * visible * smooth(.0, .162, age) * smooth(1., .142, age));
        steam.card(point - w - h, point + w - h, point + w + h, point - w + h, fine, fine, direction);
    }
    flame.update(fire);
    steam.update(kettle);
}
