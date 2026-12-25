#include "Workshop.h"
#include "Woodland.h"

namespace Workshop
{
void Site::chalet(V o, double hx, double hy, double wall, double pitch, C paint, C tiles, C plaster, bool upper,
                  bool snow, bool habitable)
{
    double first = upper ? 3.31 : wall, peak = hy * pitch;
    g.box(o - Z * .56, {hx + .164, hy + .164, habitable ? .928 : 1.035}, stone());
    if (!habitable)
        g.box(o + Z * ((first + .4) * .5), {hx, hy, (first - .4) * .5}, plaster);
    if (upper)
    {
        g.box(o + Z * ((wall + first) * .5), {hx + .062, hy + .062, (wall - first) * .5}, wood(0x8a4730));
        g.box(o + Z * first, {hx + .205, hy + .207, .188}, dark());
        g.box(o + Z * (first - .123), {hx + .219, hy + .222, .042}, wood(0xd69850));
    }
    for (double side : {-1., 1.})
    {
        V end = o + X * side * hx, ridge = end + Z * (wall + peak);
        // Gable boarding ends at the underside of the two roof slopes.
        g.face(end - Y * side * hy + Z * wall, end + Y * side * hy + Z * wall, ridge, ridge, wood(0x743925));
        V tie = end + Z * (wall - .047);
        hew(tie - Y * (hy + .227), tie + Y * (hy + .303), .201, .218, wood(0x724532), -.092);
        if (side < 0 && !snow && !habitable)
            climb(upper ? end + Z * 3.277 : tie, hy, upper);
        for (double sign : {-1., 1.})
        {
            V pin = tie + Y * sign * (hy - .241) + X * side * .189;
            g.tube(pin - X * side * .073, pin + X * side * .033, .038, .042, metal(0x45392b), 10);
        }
        for (double y : {-1., 1.})
        {
            V corner = end + Y * y * hy;
            hew(corner + Z * .177, corner + Z * (wall + .031), .152, .143, upright(0x855636));
            beam(corner - Z * .943 + Z * first, corner - Y * y * 1.29 + Z * first, .103, dark());
            beam(corner - Z * .943 + Z * first, corner - X * side * 1.29 + Z * first, .103, dark());
            beam(end + Z * wall + Y * y * 1.46, end + Z * (wall + .509 * peak) + Y * y * 1.46, .083, upright());
            for (int h = habitable ? 1 : 0; h < (upper ? 2 : 1); ++h)
            {
                V w = end + Z * (1.8 + h * 3.02) + Y * y * hy * .635 + X * side * h * .061;
                if (side < 0 && h == 0 && !habitable)
                    sash(w, paint, hy > 3.72 ? 1.018 : .897);
                else
                    window(w, X * side, Y, paint, hy > 3.44, h + (side < 0) + (y > 0));
                if (!snow && !h && side < 0)
                    flowerBox(w + X * side * .319 - Z * .802, side, .721);
            }
        }
        if (peak > 2.22)
        {
            window(end + Z * (wall + 1.024), X * side, Y, paint, false, 1);
            for (double y : {-1., 1.})
                beam(end + Z * (wall + .18) + Y * y * 1.47, end + Z * (wall + 1.04) + Y * y * 2.12, .09, dark());
        }
        else
        {
            V p = end + Z * (wall + .64);
            g.tube(p, p + X * side * .123, .385, .376, metal(), 18);
            g.tube(p + X * side * .12, p + X * side * .14, .284, .284, glass(), 18);
            g.box(p + X * side * .17, {.03, .303, .027}, wood());
            g.box(p + X * side * .17, {.03, .028, .303}, wood());
        }
        if (upper)
        {
            deck(end + Z * 3.357, hy * .91, side, paint, snow);
            window(end + X * side * .063 + Z * 4.82, X * side, Y, paint, false, 1);
        }
        if (side < 0)
        {
            if (!habitable)
                frontDoor(end + Z * .458, paint, upper || address != 1);
            V h = end + V(-.444, habitable ? 1.449 : 1.109, 2.52);
            sconce(h);
            warmth(h - Z * .349 - X * .217, snow ? 1.38 : .724, 3.21);
        }
        else if (!habitable)
            window(end + Z * 1.804, X, Y, paint, false, 0);
        // Eaveside sash windows with open shutters and downpipes.
        int count = FMath::Max(2, int(hx * .66));
        for (int j = 0; !habitable && j < count; ++j)
        {
            V a = o + Y * side * hy + X * hx * ((j + .5) * 2. / count - 1.);
            window(a + Z * 1.835, Y * side, X, paint, hx > 3.151, j);
            if (upper)
                window(a + Z * 4.749 + Y * .063 * side, Y * side, X, paint, hx > 3.151, j + 1);
        }
        V drain = o + X * (hx - .165) + Y * side * (hy + .181);
        V elbow = drain + Z * (wall - .923);
        g.tube(drain + Z * .13, elbow, .07, .07, metal(), 8);
        g.tube(elbow, elbow + Y * side * .921 + Z * (.928 - .922 * pitch), .067, .067, metal(), 8);
    }
    rafters(o + Z * wall, hx, hy, pitch, tiles, snow);
    V shaft = o + V(.51 * hx, -hy * .311, wall - .258);
    // The plastered hood meets the underside of this roof. Start the
    // masonry above the collar beam, keeping chimney cap height fixed.
    double collar = habitable ? .271 : .0;
    chimney(shaft + Z * collar, peak + 1.034 - collar);
    // Several volumes give smooth clearance across the ridge, the lower
    // eaves, then the narrow chimney instead of a square invisible wall.
    for (double j : {-1., 0., 1.})
    {
        clear(o + X * hx * .74 * j, 3.66, o.Z + wall + peak + (snow ? .695 : .23));
        for (double s : {-1., 1.})
            clear(o + V(hx * .74 * j, s * hy * .73, 0), 3.49, o.Z + wall + peak * .62 + .28);
    }
    clear(shaft, 1.12, shaft.Z + peak + 1.59);
}

void Site::rails(V a, V b, bool snow)
{
    int n = FMath::Max(1, FMath::RoundToInt(V::Dist(a, b) / 2.772));
    V previous = ground(a);
    for (int j = 0; j <= n; ++j)
    {
        V p = ground(FMath::Lerp(a, b, double(j) / n));
        if (!snow && address < 5)
            world.homes.paving.soil.stake(*this, p);
        V cap = p + V(.036 * cos(j * 2.38), .037 * sin(j * 3.83), 1.289 + .074 * cos(j * 5.113));
        hew(p - Z * .19, cap, .126, .126, upright(0x855339));
        if (snow)
            g.oval(cap + Z * .026, {.166, .168, .097}, detail(0xf2f5ff), 12);
        if (j)
        {
            // A single weathered rail sits above the dry stone on the
            // exposed sides of the coastal gardens. Mark exact lengths
            // here so the masonry meets these posts even on a slope.
            const bool dyke = (address == 3 || (address == 4 && b.Y > 0.)) &&
                              !FParse::Param(FCommandLine::Get(), TEXT("NoWoodland"));
            if (dyke)
                world.courses.Add(FValley::StoneCourse{at(previous), at(p), address});
            for (double h : {.46, 1.})
            {
                if (dyke && h < .9)
                    continue;
                V d = (p - previous).GetSafeNormal2D();
                V facing = Z ^ d;
                double bow = -.044 + .039 * cos(j * 8.413 + h);
                hew(previous + Z * h, p + Z * h, .066, .089, wood(0x9b683e), bow);
                for (double s : {-1., 1.})
                {
                    V pin = p + Z * (h + .013 * sin(j * 4.71)) + facing * s * .141;
                    g.tube(pin - facing * s * .066, pin + facing * s * .019, .019, .024, metal(0x45302a), 8);
                }
            }
            if (snow)
                beam(previous + Z * 1.125, p + Z * 1.125, .07, detail(0xe2edff));
        }
        previous = p;
        clear(p, 1.79, p.Z + 1.24);
    }
}

void Site::logs(V o, double len)
{
    V a = ground(o), b = a + X * len;
    const bool timber = stackTimber(*this, a, len);
    for (int j = 0; j < 5; ++j)
        for (int k = 0; k < 9 - j; ++k)
        {
            V shift(0, (k + .5 * j - 4) * .327, j * .294 + .172);
            V t = a + shift - X * vary(.07, .28);
            if (timber)
                continue; // Consume the same draw before furnishing the rest of the village.
            g.tube(t, b + shift, .171, .165, wood(k % 2 ? 0x603625 : 0x784636), 9);
            g.tube(t - X * .026, t, .135, .135, detail(0xd59856), 9);
            g.tube(t - X * .035, t - X * .026, .07, .072, detail(0xc88147), 9);
        }
    for (double x : {.34, len - .312})
        for (double s : {-1., 1.})
        {
            if (timber)
                continue;
            V post = a + V(x, s * 1.486, 0);
            g.tube(post - Z * .33, post + Z * 1.55, .098, .087, upright(), 8);
        }
    clear(a + X * len * .5, 1.61 + .5 * len, a.Z + 1.53);
}

void Site::shed(V a, double hx, double hy, C sides, C tiles)
{
    a = ground(a);
    g.box(a - Z * .449, {hx + .091, hy + .091, .711}, stone());
    g.box(a + Z * 1.9, {hx, hy, 1.779}, sides);
    for (double s : {-1., 1.})
    {
        V end = a + X * hx * s + Z * 3.62;
        g.face(end - Y * hy * s, end + Y * hy * s, end + Z * hy * .68, end + Z * hy * .68, sides);
        g.box(end, {.157, hy + .163, .182}, dark());
        for (double side : {-1., 1.})
        {
            V point = end + Y * hy * side;
            g.box(point - Z * 1.78, {.119, .122, 1.818}, upright());
            beam(point - Z * .939, point - Y * side * 1.08, .111, wood());
            window(a + Y * hy * s + Z * 1.92 + X * side * hx * .49, Y * s, X, wood(0x4c6155), false, 1);
        }
        V door = a - X * (hx + .1) + Y * s * .851 + Z * 1.696;
        g.box(door, {.086, .834, 1.519}, upright(0x7e3921));
        for (double side : {-1., 1.})
        {
            g.box(door + X * (-.092) + Z * side * 1.429, {.082, .831, .091}, wood(0xd5a569));
            g.box(door + X * (-.092) + Y * side * .741, {.082, .091, 1.415}, wood(0xd5a569));
        }
        beam(door - X * .118 - Y * s * .721 - Z * 1.372, door - X * .118 + Y * s * .721 + Z * 1.372, .071,
             wood(0xd5a569));
        g.oval(door - X * .204 - Y * s * .557, {.058, .052, .074}, brass(), 8);
    }
    rafters(a + Z * 3.62, hx, hy, .68, tiles, false);
    clear(a, FMath::Sqrt(hx * hx + hy * hy) + 1.12, a.Z + 3.91 + hy * .68);
}

} // namespace Workshop
