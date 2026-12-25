#pragma once
#include "Valley.h"

namespace Workshop
{
using namespace Spring;

inline C finish(int rgb, double type)
{
    return tint(dye(rgb), 1, type);
}
inline C wood(int rgb = 0x864831)
{
    return finish(rgb, .65);
}
inline C upright(int rgb = 0x6b3728)
{
    return finish(rgb, .77);
}
inline C metal(int rgb = 0x493a3a)
{
    return finish(rgb, .066);
}
inline C glass(int rgb = 0xffbd63)
{
    return finish(rgb, .184);
}
inline C stone(int rgb = 0xaf9175)
{
    return finish(rgb, .29);
}
inline C roof(int rgb = 0x88513e)
{
    return finish(rgb, .412);
}
inline C lime(int rgb = 0xf3dbb4)
{
    return finish(rgb, .54);
}
inline C detail(int rgb)
{
    return finish(rgb, .97);
}
inline C dark()
{
    return wood(0x552b23);
}
inline C brass()
{
    return metal(0xf8bd57);
}

struct Site
{
    FValley &world;
    V base;
    FRotator orientation;
    Geo g;
    FRandomStream seed;
    const int address;
    Site(FValley &level, V start, double heading, int style = 0)
        : world(level), base(start), orientation(0, heading, 0), seed(512 + style * 924), address(style)
    {
    }
    double vary(double a = 0., double b = 1.) { return seed.FRandRange(a, b); }
    V at(V local) const { return base + orientation.RotateVector(local); }
    V ground(V local) const
    {
        V p = at(local);
        return local + Z * (world.height(p.X, p.Y) - p.Z);
    }
    void clear(V center, double radius, double high) { world.obstacle(at(center), radius, base.Z + high); }
    // Give each object a common scale of timber, shingles or masonry, using
    // local coordinates so that rotating a house keeps the boards aligned.
    M *build(bool shadows = true)
    {
        auto paneUV = MoveTemp(g.uv);
        g.uv.Reserve(g.p.Num());
        for (int i = 0; i < g.p.Num(); i++)
        {
            V p = g.p[i] * .01, n = g.n[i].GetAbs();
            float kind = g.c[i].A;
            if (((kind > .127 && kind < .157) || (kind > .678 && kind < .722)) && paneUV.IsValidIndex(i))
            {
                g.uv.Add(paneUV[i]);
                continue;
            }
            bool top = n.Z > FMath::Max(n.X, n.Y);
            double across = n.X > n.Y ? p.Y : p.X;
            UV uv(across, -p.Z);
            if (top)
                uv = {p.X, p.Y};
            if (kind > .37 && kind < .49)
            {
                uv = UV(p.X, fabs(p.Y) * 1.164) / 6.51;
            }
            else if (kind > .728 && kind < .81 && !top)
                uv = UV(p.Z, across) / 2.;
            else if (kind < .37 && kind > .23)
                uv /= 2.42;
            else
                uv /= 1.97;
            g.uv.Add(uv);
        }
        auto *m = world.make(TEXT("Foundry"), shadows);
        g.upload(m);
        m->SetWorldLocationAndRotation(base * 100, orientation);
        return m;
    }
    void hew(V a, V b, double span, double thickness, C col, double camber = 0.);
    void beam(V a, V b, double radius, C c)
    {
        if (c.A > .59 && c.A < .81 && radius > .054 && address < 7)
            hew(a, b, radius, radius, c);
        else
            g.box((a + b) * .5, {.5 * V::Dist(a, b), radius, radius}, c, (b - a).Rotation());
    }
    void flowerBox(V center, double face, double width)
    {
        hew(center - Y * width, center + Y * width, .205, .115, wood(0x65391c), -.012);
        for (double rail : {-1., 1.})
        {
            V lip = center + Z * (.112 * rail);
            hew(lip - Y * (width + .03), lip + Y * (width + .03), .228, .025, wood(0xa66338), -.016);
            g.box(center + Y * width * rail - Z * .158, {.21, .043, .119}, metal());
        }
        g.box(center + Z * .143, {.189, width - .022, .009}, detail(0x41261c));
        for (double end : {-1., 1.})
        {
            V brace = center + Y * ((width - .099) * end) + X * (.227 * face);
            g.box(brace, {.015, .028, .138}, metal());
            g.tube(brace, brace + X * (.021 * face), .019, .017, brass(), 8);
        }
        int start = seed.RandRange(0, 3);
        for (int j = 0; j < 8; j++)
        {
            V root = center + V(face * vary(.051, .136), width * ((j + .5) / 4. - 1.) + vary(-.031, .031), .144);
            int kind = (j + start) % 5 == 1 ? 2 : (j + start) % 3 == 0 ? 1 : 0;
            FRotator facing(0, orientation.Yaw + (face < 0 ? 180. : 0.) + vary(-24., 24.), 0);
            double scale = vary(.72, 1.111);
            world.homes.gardens[kind].Emplace(facing, at(root) * 100, V(scale, scale, scale * vary(.767, 1.192)));
        }
    }
    void window(V p, V normal, V along, C paint, bool shutters, int variation)
    {
        // Normal and along follow the two walls in plan. The glass is recessed
        // behind the sash and header and a pair of slatted hinged shutters.
        auto slab = [&](V a, double depth, double width, double half, C c) {
            g.box(a, {depth, width, half}, c, normal.Rotation());
        };
        double width = shutters ? .493 : .48, height = .655;
        slab(p + normal * .041, .088, width + .112, height + .123, dark());
        V pane = p + normal * .152, u = (Z ^ normal) * width, v = Z * height;
        C glassTone = finish(variation % 3 ? 0xcf7838 : 0x60919e, .141);
        g.card(pane - u - v, pane + u - v, pane + u + v, pane - u + v, glassTone, glassTone, normal);
        for (double s : {-1., 1.})
        {
            slab(p + normal * .186 + Z * (height + .045) * s, .112, width + .165, .061, wood(0x532824));
            slab(p + normal * .174 + along * (width + .037) * s, .066, .051, height + .033, wood(0xd89c55));
            if (!shutters)
                continue;
            V a = p + along * s * (width + .373) + normal * .147;
            for (int k = -1; k <= 1; k++)
                slab(a + along * .164 * k, .046, .079, height + .014, paint);
            for (double z : {-1., 1.})
            {
                slab(a + Z * (.492 * z) + normal * .05, .028, .251, .054, dark());
                slab(a + Z * (.492 * z) + normal * .081 - along * .112 * s, .02, .14, .021, metal());
            }
            slab(a + normal * .048 + Z * .22, .015, .05, .05, dark());
        }
        for (double z : {-.332, 0., .332})
            slab(p + normal * .161 + Z * z, .033, width, .021, wood(0xf3c987));
        slab(p + normal * .161, .031, .026, height, wood(0xffdea3));
    }
    enum class Collection
    {
        Joinery,
        Woodland
    };
    UStaticMeshComponent *prop(const TCHAR *name, V foot, FRotator angle = FRotator::ZeroRotator, V scale = V(1.),
                               Collection family = Collection::Joinery);
    void frontDoor(V groundLevel, C paint, bool primary = false);
    void sash(V center, C paint, double width);
    void entrance(V sill, bool primary);
    void climb(V tie, double span, bool upper);
    void lantern(V p);
    void sconce(V bracket);
    void deck(V front, double half, double face, C paint, bool snow)
    {
        double thick = .118;
        g.box(front + X * (face * .569), {.68, half, thick}, dark());
        g.box(front + X * (face * 1.13) + Z * 1.087, {.096, half + .04, .075}, paint);
        g.box(front + X * (face * 1.13) + Z * .229, {.082, half, .057}, wood());
        int posts = FMath::FloorToInt(half / .137);
        for (int j = 0; j <= posts; j++)
        {
            double y = half * (2. * j / posts - 1.);
            V p = front + V(1.134 * face, y, .22);
            g.box(p + Z * .424, {.064, .076, .422}, upright(0xa7633b));
            for (int k : {0, 1})
                g.box(p + Z * (.184 + .485 * k), {.065, .105, .11}, wood(0x73351f));
            if (!(j % 6))
                g.oval(p + X * face * .069 + Z * .423, V(.051), detail(0xffdf8b), 8);
        }
        for (double s : {-1., 1.})
        {
            V a = front + Y * half * s;
            g.box(a + V(face * .585, 0, 1.086), {.578, .067, .075}, paint);
            for (int j = 1; j <= 3; j++)
                g.box(a + V(face * (.273 * j), 0, .536), {.058, .061, .51}, upright());
        }
        for (int j = -2; j <= 2; j++)
        {
            if (!j && face < 0. && address < 6)
                continue;
            V b = front + Y * (j * half * .46);
            beam(b - Z * .931, b + X * (face * .99) - Z * .124, .098, dark());
        }
        if (snow)
            g.sweep(
                [&](double t) { return front + V(face * 1.13, half * (2 * t - 1), 1.16 + .011 * sin(48 * t)); },
                [&](double t) { return .117 + .018 * sin(t * 31.) + .015 * sin(t * 8.); }, detail(0xe7f2ff), 43,
                8, X, .627);
        else
            for (int i = -1; i <= 1; i++)
                flowerBox(front + V(face * 1.27, i * half * .653, .88), face, .802);
    }
    void rafters(V o, double halfX, double halfY, double slope, C tiles, bool snow)
    {
        const double length = halfX + .95, width = halfY + .922;
        double theta = FMath::RadiansToDegrees(atan(slope));
        V peak = o + Z * (halfY * slope);
        for (double side : {-1., 1.})
        {
            FRotator tilt(0, 0, side * theta);
            V u = tilt.RotateVector(Z);
            V down(0, side, -slope);
            V center = peak + down * width * .5;
            double hyp = width * sqrt(1. + slope * slope);
            g.box(center - Z * .136, {length, hyp * .5, .147}, dark(), tilt);
            // Course edges follow the pitch; each plank overhangs the next.
            int courses = FMath::CeilToInt(hyp / .296);
            for (int row = 0; row < courses; row++)
            {
                double f = (row + .5) / courses;
                V p = peak + down * (width * f) + u * .049;
                g.box(p, {length + .043, .54 * hyp / courses, .049}, tint(tiles, vary(.83, 1.11), tiles.A),
                      FRotator(0, 0, side * (theta - 4.1)));
            }
            V eave = peak + down * width;
            g.box(eave - Z * .115, {length + .026, .126, .166}, dark());
            g.tube(eave - X * length + Y * side * .162, eave + X * length + Y * side * .162, .098, .098, metal(),
                   8);
            for (double end : {-1., 1.})
            {
                V v = center + X * end * (length + .08);
                V reach = tilt.RotateVector(Y) * (.511 * hyp);
                hew(v - reach, v + reach, .121, .158, wood(0x714026), -.069);
                V strip = v + X * (end * .117);
                hew(strip - reach, strip + reach, .023, .042, wood(0xb57a43), -.069);
                for (int k = 0; k < 6; k++)
                {
                    V brace = peak + down * ((k + .46) * width / 6) + X * end * (length - .47) - Z * .31;
                    hew(brace - X * .596, brace + X * .596, .123, .127, wood(0x582e1b));
                    g.oval(brace + X * end * .603, {.023, .043, .041}, metal(0x745135), 9);
                }
            }
        }
        g.tube(peak - X * (length + .163) + Z * .093, peak + X * (length + .163) + Z * .093, .19, .19, tiles, 12);
        if (snow)
            snowRoof(peak, length, width, slope);
    }
    void chimney(V p, double capHeight)
    {
        auto top = p + Z * capHeight;
        g.box(p + Z * (capHeight * .5), {.445, .435, capHeight * .5}, stone(0x96735a));
        g.box(top, {.54, .517, .126}, stone(0xb9a17d));
        g.tube(top + Z * .09, top + Z * .501, .266, .218, metal(), 12);
        g.tube(top + Z * .432, top + Z * .493, .273, .269, metal(0xac7159), 12);
        world.homes.smokestacks.Add(at(top + Z * .51));
    }
    void chalet(V origin, double hx, double hy, double wall, double slope, C paint, C tiles, C plaster,
                bool upper, bool snow, bool habitable = false);
    void rails(V a, V b, bool snow = false);
    void logs(V o, double len);
    void lampPost(V a, int index);
    void letterbox(V origin, bool snow);
    void resident(V feet, int index, PostBox &post);
    void windmill(V a);
    void tower(V a);
    void shed(V a, double hx, double hy, C sides, C tiles);
    void cart(V center);
    void snowRoof(V peak, double length, double width, double slope);
    void winterGarden();
    void warmth(V p, double strength, double reach);
};
} // namespace Workshop
