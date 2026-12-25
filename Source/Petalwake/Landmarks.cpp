#include "Workshop.h"

namespace Workshop
{
// The upper gallery and lens rotate independently of the lighthouse shell.
void Site::tower(V a)
{
    C red = lime(0xd63528), white = lime(0xffefd3), iron = metal(0x354450), verdigris = metal(0x3a8379);
    auto band = [&](double z0, double z1, double r, double t, C c) {
        g.tube(a + Z * z0, a + Z * z1, r, t, c, 32);
    };
    band(-1.3, .625, 4.126, 4.015, stone());
    band(.622, 1.59, 3.826, 3.511, stone(0x8e8079));
    for (int j = 0; j < 5; ++j)
    {
        double z = 1.59 + 4.1 * j, r = 3.45 - j * .281;
        band(z, z + 4.1, r, r - .281, j % 2 == 1 ? red : white);
        band(z - .024, z + .092, r + .053, r + .028, j % 2 == 1 ? red : white);
        for (int i = 0; i < 3; ++i)
        {
            V facing = flat(UE_PI + i * UE_TWO_PI / 3 + j * .72);
            V p = a + Z * (z + 2.1) + facing * (r - .121);
            g.box(p, {.112, .409, .691}, iron, facing.Rotation());
            g.box(p + facing * .104, {.082, .324, .591}, glass(j % 3 ? 0x6fadaf : 0xfca855), facing.Rotation());
            g.box(p + facing * .214, {.052, .362, .042}, iron, facing.Rotation());
            g.box(p + facing * .2 - Z * .71, {.19, .504, .066}, white, facing.Rotation());
        }
    }
    for (int i = 0; i < 10; ++i)
        g.box(a - X * (3.5 + .284 * i) + Z * (1.531 - i * .158), {.31, 1.314, .111}, stone());
    frontDoor(a - X * 3.457 + Z * 1.62, upright(0x246079));
    band(21.63, 22.18, 2.128, 2.77, white);
    band(22.18, 22.54, 3.063, 3.13, iron);
    band(22.54, 23.13, 1.98, 1.84, red);
    band(23.1, 23.25, 1.975, 1.975, iron);
    band(23.21, 25.79, 1.707, 1.707, glass(0xffbc62));
    for (int i = 0; i < 24; i++)
    {
        V d = flat(i * UE_TWO_PI / 24.), e = flat((i + 1) * UE_TWO_PI / 24.);
        V foot = a + Z * 22.49 + d * 3.;
        g.tube(foot, foot + Z * 1.31, .056, .047, iron, 6);
        for (double h : {.44, .82, 1.276})
            g.tube(foot + Z * h, a + Z * (22.49 + h) + e * 3., .049, .048, iron, 6);
        if (i % 2 == 0)
        {
            V post = a + d * 1.824;
            g.tube(post + Z * 23.184, post + Z * 25.86, .105, .086, verdigris, 8);
            beam(a + d * 1.989 + Z * 20.872, a + d * 2.846 + Z * 22.198, .097, iron);
        }
    }
    band(25.68, 25.89, 2.15, 2.171, iron);
    band(25.87, 26.24, 2.21, 1.68, verdigris);
    band(26.23, 27.19, 1.681, .44, verdigris);
    band(27.18, 27.82, .426, .061, verdigris);
    g.oval(a + Z * 27.77, V(.174), brass(), 12);
    band(27.9, 29., .041, .027, brass());
    g.box(a + Z * 28.61, {.211, .034, .115}, metal(0xb55a34));
    clear(a, 4.21, a.Z + 27.96);
    clear(a - X * 5., 1.988, a.Z + 2.277);
    M *optic = world.homes.lens = world.make(TEXT("Motes"), false);
    Geo light;
    for (double s : {-1., 1.})
    {
        V o = X * 1.835 * s;
        C fire = tint(dye(0xffed9c), 1, .93), sun = tint(dye(0xffdc7a), 1, .32);
        for (double r : {.94, 2.02, 3.9})
            light.card(o - Y * r - Z * r, o + Y * r - Z * r, o + Y * r + Z * r, o - Y * r + Z * r,
                       r < 1 ? fire : sun, r < 1 ? fire : sun, X * s);
        // Beam fades in air over the first few metres out from the lantern.
        for (int j = 0; j < 8; j++)
        {
            V n = FRotator(0, 0, j * 22.5).RotateVector(Y), far = o + X * 35 * s;
            C tail = tint(sun, 1, 0), head = tint(sun, 1, .076);
            light.card(o - n * .71, o + n * .71, far + n * 4.5, far - n * 4.5, head, tail, n ^ X, UV(0, .52),
                       UV(1, .98));
        }
    }
    light.upload(optic);
    optic->SetWorldLocation(at(a + Z * 24.46) * 100);
}

void Site::windmill(V a)
{
    C baseStone = stone(0x9f8d74), chalk = lime(0xffe8bc), copper = metal(0x497674);
    auto ring = [&](double h, double r, double t, double high, C c) {
        g.tube(a + Z * h, a + Z * (h + high), r, t, c, 24);
    };
    ring(-1, 4.86, 4.37, 2.6, baseStone);
    ring(1.6, 4.299, 3.561, 4.6, chalk);
    ring(6.18, 3.64, 2.35, 8.23, upright(0x934524));
    ring(5.991, 4.99, 4.971, .34, dark());
    for (int i = 0; i < 24; i++)
    {
        V d = flat(i * UE_TWO_PI / 24.), e = flat((i + 1) * UE_TWO_PI / 24.);
        V low = a + d * 4.76 + Z * 6.31;
        beam(low, low + Z * 1.18, .059, upright());
        for (double h : {.34, 1.146})
            beam(low + Z * h, a + e * 4.76 + Z * (6.31 + h), .061, wood(0xffe1ae));
        if (!(i % 2))
            beam(a + d * 3.796 + Z * 4.66, a + d * 4.71 + Z * 6.056, .153, dark());
        if (i % 4 == 0)
        {
            V p = a + d * 3.991 + Z * 3.395;
            if (i != 12)
                window(p, d, Z ^ d, upright(0x416966), false, i);
            window(a + d * 3.11 + Z * 9.02, d, Z ^ d, upright(0x963322), false, i + 1);
        }
        beam(a + d * 3.579 + Z * 6.28, a + d * 2.394 + Z * 14.426, .085, wood(0xe1b773));
    }
    frontDoor(a - X * 4.343 + Z * .475, upright(0x1b605d));
    ring(14.29, 2.589, 2.793, .322, copper);
    ring(14.612, 2.781, 2.331, 1.265, copper);
    ring(15.87, 2.331, .395, 1.723, copper);
    ring(17.59, .395, .026, 1.172, brass());
    g.oval(a + Z * 18.466, V(.18), brass(), 12);
    V hub = a + V(-5.59, 0, 13.666);
    g.tube(hub, hub + X * 4., .39, .55, dark(), 12);
    Site frame(world, at(hub), orientation.Yaw, 9);
    auto &rotor = frame.g;
    for (int j = 0; j < 4; ++j)
    {
        V d = FRotator(0, 0, j * 90).RotateVector(Y), w = d ^ X;
        frame.beam(-d * .49, d * 8.63, .16, wood(0x6d391f));
        frame.beam(d * 2.526 + w * 1.047, d * 8.588 + w * 1.047, .065, dark());
        frame.beam(d * 2.603 + w * 1.994, d * 8.6 + w * 1.994, .077, dark());
        for (int k = 0; k < 12; k++)
        {
            double l = 2.55 + .55 * k;
            frame.beam(d * l - w * .18, d * l + w * 2.121, .062, wood(0xb2783d));
            if (!k)
                continue;
            for (int u = 0; u < 6; ++u)
            {
                auto sail = [&](double r, int col) {
                    double f = col / 6.;
                    return d * r + w * (.135 + f * 1.813) -
                           X * (.107 + .17 * sin(f * UE_PI) + .042 * cos(r * 2.74));
                };
                C cotton = k == 1 || k == 10 || k == 11 ? detail(0xc74529) : detail(0xffedbe);
                rotor.face(sail(l - .55, u), sail(l, u), sail(l, u + 1), sail(l - .55, u + 1), cotton);
            }
        }
    }
    rotor.tube(-X * .393, X * .397, .652, .68, copper, 16);
    rotor.tube(-X * .494, -X * .394, .302, .44, brass(), 16);
    world.homes.mill = orientation;
    world.homes.sails = frame.build();
    clear(a, 5.27, a.Z + 18.785);
    for (int j = -4; j <= 4; j++)
    {
        double edge = 2.116 * j;
        clear(a - X * 5.635 + Y * edge, 1.974, hub.Z + sqrt(86. - edge * edge));
    }
}
} // namespace Workshop
