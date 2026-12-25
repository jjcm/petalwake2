#include "Valley.h"
#include "Strata.h"

using namespace Spring;

namespace
{
FIntPoint obstacleCell(V a)
{
    return {FMath::FloorToInt(a.X / 32.), FMath::FloorToInt(a.Y / 32.)};
}
bool inTorrent(V a, double extent)
{
    if (!((a.Y > 269. && a.Y < 308.) || (a.Y > 434. && a.Y < 471.)))
        return false;
    return fabs(a.X - tributary(a.Y)) < (a.Y > 400 ? 9.12 : 6.47) + extent;
}
} // namespace

void FValley::obstacle(V a, double radius, double top, bool tree)
{
    obstacles.FindOrAdd(obstacleCell(a)).Add({a, radius, top, tree});
}

double FValley::avoid(V p, double reach, bool includeTrees) const
{
    double floor = floorZ(p.X, p.Y), safe = floor;
    FIntPoint cell = obstacleCell(p);
    for (int j = -1; j <= 1; ++j)
        for (int k = -1; k <= 1; ++k)
            if (auto *items = obstacles.Find(cell + FIntPoint(j, k)))
                for (auto &o : *items)
                {
                    if ((o.tree && !includeTrees) || o.top <= safe)
                        continue;
                    double r = o.radius + reach;
                    double ds = V::DistSquared2D(o.center, p);
                    if (ds > FMath::Square(r + 2.))
                        continue;
                    double d = sqrt(ds);
                    double top = o.tree ? FMath::Lerp(o.top, o.center.Z + .32 * (o.top - o.center.Z),
                                                      smooth(.14 * r, .99 * r, d))
                                        : o.top;
                    safe = FMath::Max(safe, FMath::Lerp(floor, top, smooth(r + 2, r * .86, d)));
                }
    return safe;
}

// Sweep the real footprints along a curved flight path. A narrow treetop
// can fall between two distant point samples. Projecting its centre onto
// the arc gives it a continuous weight as the broom approaches or banks.
double FValley::approachFloor(double ground, double travel, double room) const
{
    const double moving = smooth(.55, 4.8, travel);
    if (moving <= 0.)
        return ground;
    const double fast = smooth(9., 64., travel);
    const double width = .29 + .56 * fast;
    const double reach = 36. + 1.95 * travel;
    constexpr int sections = 6;
    int count = fabs(yawRate) < .05 ? 1 : sections;
    V points[sections + 1], chord[sections];
    double reciprocal[sections];
    V lo = pos, hi = pos;
    points[0] = pos;
    for (int i = 1; i <= count; ++i)
    {
        double along = reach * i / count;
        double t = FMath::Min(1.67, along / FMath::Max(4., travel));
        double bearing = course + yawRate * t * (.46 - .121 * t);
        V p = pos + forwardOf(bearing) * along;
        lo = lo.ComponentMin(p);
        hi = hi.ComponentMax(p);
        points[i] = p;
        V line = p - points[i - 1];
        chord[i - 1] = line;
        reciprocal[i - 1] = 1. / line.SizeSquared2D();
    }
    // Include the widest roof, the soft outer edge of avoid() and the
    // lateral margin. No allocations or queries outside the local cells.
    const auto first = obstacleCell(lo - V(12.)), last = obstacleCell(hi + V(12.));
    const double reference = pos.Z - room;
    double profile = ground;
    for (int x = first.X; x <= last.X; ++x)
        for (int y = first.Y; y <= last.Y; ++y)
        {
            const auto *items = obstacles.Find(FIntPoint(x, y));
            if (!items)
                continue;
            for (const auto &o : *items)
            {
                if (o.top <= ground || (profile >= reference && o.top <= profile))
                    continue;
                const double height = o.top - o.center.Z;
                if (height < .22)
                    continue;
                const double outside = o.radius + width + 2.22;
                double distance2 = FMath::Square(outside), along = -1.;
                for (int i = 0; i < count; ++i)
                {
                    const V delta = o.center - points[i];
                    double u = sat((delta | chord[i]) * reciprocal[i]);
                    double gap = (delta - u * chord[i]).SizeSquared2D();
                    if (gap < distance2)
                    {
                        distance2 = gap;
                        along = (i + u) * reach / count;
                    }
                }
                if (along < 0.)
                    continue;
                // Taper across the shoulder of a crown, preserve a flat
                // roof to its eaves. Don't raise the whole street beside it.
                double full = o.radius * (o.tree ? .30 : .88) + width;
                double side = smooth(outside, full, sqrt(distance2));
                double size = smooth(.24, 5., height);
                double shape = smooth(1., 25., height);
                // Arrive with a horizontal tangent just ahead of the
                // crown. Scale the lead in metres with forward velocity.
                double edge = o.radius * (o.tree ? .57 : .91) + .69 + .103 * travel;
                double lead = 2.9 + .61 * FMath::Min(height, 30.) +
                              travel * (.55 + .49 * size + .34 * shape + .21 * fast);
                double distance = FMath::Max(0., along - edge);
                double f = 1. - distance / lead;
                if (f <= 0.)
                    continue;
                double crown = FMath::Min(o.top - ground, height + .32 * along);
                double gap = ground + crown * side - reference;
                // Follow the remaining part of a cubic ascent. Express
                // its tangent as an equivalent target for the height
                // controller. A taller tree beyond the first can start
                // contributing lift before the first crest levels out.
                double seconds = distance / FMath::Max(4., travel);
                double slope = gap > 0. ? 6. * f / (1. + 2. * f) : 1.04;
                double climb = slope * gap / (seconds + 2. / Overflight::Response);
                double goal = reference + climb / Overflight::Response;
                double blend = smooth(0., .23, f) * smooth(.03, .58, side);
                profile = FMath::Max(profile, FMath::Lerp(ground, goal, blend));
            }
        }
    return FMath::Lerp(ground, profile, moving);
}

// Model a joint-bounded stone as a hewn prism with mismatched bevels.
// Its footing extends back into the parent bed.
void FValley::stone()
{
    FRandomStream r(206100);
    RockSections cuts;
    const bool sculpt = !FParse::Param(FCommandLine::Get(), TEXT("NoWoodland")) &&
                        !FParse::Param(FCommandLine::Get(), TEXT("NoWaterworn"));
    const bool seated = !FParse::Param(FCommandLine::Get(), TEXT("NoStrata"));
    auto range = [&](double a, double b) { return double(r.FRandRange(a, b)); };
    int pieces = 0;
    for (int ix = -8; ix < 7; ix++)
        for (int iy = -7; iy < 7; iy++)
        {
            Geo g;
            auto shard = [&](V a, V u, double hx, double hy, double high, double base, double grey, bool walk,
                             bool lip = false) {
                if (!lip && inTorrent(a, FMath::Max(hx, hy)))
                    return;
                // A detached piece lies on the bank. Extruding the base
                // straight down a steep beach exposes a little vertical peg
                // on the downslope side. Fit the shoe to the local tangent
                // and turn the buried courses back into the substrate.
                V axis = Z;
                if (!lip &&
                    ((a.X > 581 && a.Z < 11.7) || (a.Z < 373. && a.Z - water(a.X, a.Y) < 14.) || a.Z > 524.))
                {
                    V normal = landNormal(a.X, a.Y, FMath::Max(.409, hx * .714));
                    axis = FMath::Lerp(Z, normal, .821).GetSafeNormal();
                    a -= axis * (high * .191 + .038);
                    u = (u - axis * (u | axis)).GetSafeNormal();
                }
                if (!lip && seated)
                    a = Escarpment::anchor(*this, cuts, a);
                V v = axis ^ u;
                V rim[3][7];
                double dx = range(-.17, .23), dy = range(-.2, .17);
                const UV plan[7] = {{-.82, -1}, {.56, -.94}, {1, -.32}, {.93, .77},
                                    {.26, 1},   {-.86, .96}, {-1, -.41}};
                for (int i = 0; i < 7; ++i)
                {
                    double x = plan[i].X * range(.86, 1.11), y = plan[i].Y * range(.89, 1.08);
                    double h = high * (1 + x * dx + y * dy);
                    V off = u * (x * hx) + v * (y * hy);
                    rim[0][i] = a + off * range(.88, 1.22) - axis * base;
                    rim[1][i] = a + off + axis * h * range(.40, .87);
                    rim[2][i] = a + off * range(.62, .95) + axis * h;
                }
                if (a.Z > 535.)
                {
                    // Require a buried footprint, not just a supported
                    // centre. A loose slab cannot perch on a knife edge.
                    for (int j = 0; j < 7; ++j)
                    {
                        const V foot = rim[0][j];
                        if (height(foot.X, foot.Y) - foot.Z < .03 + .24 * high)
                            return;
                    }
                }
                // Keep the old rim as the collision hull, including its exact height
                // and windward face. A sculpt can replace its opaque surface when
                // it has a complete footprint. Leave ledges and tiny chips intact.
                const bool loose = sculpt && !lip && hx > .127 && high > .059 && axis.Z > .68;
                if (loose)
                {
                    waterworn.Emplace(FRotationMatrix::MakeFromZX(axis, u).ToQuat(), a, V(hx, hy, high));
                }
                C col = tint(C(.61, .62, .63), grey);
                for (int j = 0; j < 7; ++j)
                {
                    if (loose)
                    {
                        // Advance the original stream to keep every following
                        // group of stones and its gameplay volume at the same spot.
                        range(.47, .9);
                        range(.8, 1.15);
                        continue;
                    }
                    int k = (j + 1) % 7;
                    g.face(rim[0][j], rim[0][k], rim[1][k], rim[1][j], tint(col, range(.47, .9)));
                    g.face(rim[1][j], rim[1][k], rim[2][k], rim[2][j], tint(col, range(.8, 1.15)));
                    if (j > 0 && j < 6)
                    {
                        V n = ((rim[2][j] - rim[2][0]) ^ (rim[2][k] - rim[2][0])).GetSafeNormal();
                        int q = g.add(rim[2][0], col, n);
                        g.add(rim[2][j], col, n);
                        g.add(rim[2][k], col, n);
                        g.tri(q, q + 1, q + 2);
                    }
                }
                if (walk && high > .45)
                {
                    double top = a.Z + high * 1.12;
                    for (auto p : rim[2])
                        top = FMath::Max(top, p.Z);
                    obstacle(a, sqrt(hx * hx + hy * hy), top);
                }
                if (high > .32)
                    rootShadow(a, (hx + hy) * .78);
                ++pieces;
            };
            for (int test = 0; test < 230; ++test)
            {
                double x = ix * 240 + range(0, 240), y = iy * 240 + range(0, 240);
                V a = groundAt(x, y), norm = landNormal(x, y);
                double dry = a.Z - water(x, y);
                if (dry < -4 || a.Z > 687 || biome(x, y).Path > 32)
                    continue;
                bool clear = false;
                for (auto &stop : route)
                    clear |= V::DistSquared2D(stop.pos, a) < 28 * 28;
                if (clear)
                    continue;
                // Scree settles on ledges and gravel beds. The continuous
                // stratified cliffs are part of the terrain mesh itself.
                V strike = flat(-.53 + noise(x, y, 269) * .74);
                if ((dry < 3.5 && dry > -2.3 && norm.Z > .528) ||
                    (norm.Z > .54 && norm.Z < .85 && noise(x, y, 87) > .18 && test < 96))
                {
                    double scale = dry < 1. ? range(.38, 2.1) : range(.22, 1.29);
                    for (int j = 0; j < 7; ++j)
                    {
                        V b = a + flat(j * 2.4) * scale * range(.42, 3.86);
                        b.Z = height(b.X, b.Y);
                        if (landNormal(b.X, b.Y).Z < .48 || biome(b.X, b.Y).Path > 67)
                            continue;
                        double sz = scale * (j ? range(.06, .54) : 1.);
                        if (b.Z + sz < water(b.X, b.Y) - .25)
                            continue;
                        shard(b, strike, sz, sz * range(.52, .99), sz * range(.26, .82), sz * 1.26,
                              range(.65, 1.02), true);
                    }
                }
            }
            if (ix >= 3 && ix < 7 && iy >= -4 && iy < 4)
            {
                FRandomStream previous = r;
                r.Initialize(137 + 12681 * ix + iy * 57103);
                // Little fans of scree gather in the lee of the shelves,
                // with fine, flat stones thinning towards the strand.
                for (int k = 0; k < 1122; k++)
                {
                    double x = ix * 240. + range(.0, 240.), y = iy * 240. + range(.0, 240.);
                    V p = groundAt(x, y);
                    if (p.Z < -.134 || p.Z > 6.4 || water(x, y) > .145)
                        continue;
                    V slope = landNormal(x, y);
                    if (slope.Z < .49 || noise(x, y, 19.) < -.168)
                        continue;
                    double extent = range(.29, 1.08);
                    V line = flat(-.561 + noise(x, y, 81.) * .66);
                    for (int j = 0; j < 13; j++)
                    {
                        V b = p + line * range(-3.91, 3.74) * extent + (Z ^ line) * range(-1.74, 1.74) * extent;
                        b.Z = height(b.X, b.Y);
                        if (b.Z < -.08 || b.Z > 7.12 || landNormal(b.X, b.Y, .81).Z < .437)
                            continue;
                        double span = (j ? .117 + .508 * pow(range(.0, 1.), 3.7) : .846) * extent;
                        shard(b, flat(range(-1.172, .241)), span, span * range(.36, .97), span * range(.387, .72),
                              span * 2.13, range(.561, 1.196), true);
                    }
                }
                r = previous;
            }
            // Strata in the glacial cleft protrude from the banks. The
            // largest blocks sit at the lips with smaller talus downstream.
            if (ix >= -2 && ix <= 0 && iy >= -1 && iy <= 3)
            {
                FRandomStream previous = r;
                for (int k = 0; k < 704; k++)
                {
                    r.Initialize(947281 + 31441 * k);
                    double y = range(-81., 696.);
                    double rapid = FMath::Max3(smooth(51., 13., fabs(y - 288.)), smooth(67., 16., fabs(y - 452.)),
                                               smooth(99., 46., fabs(y - 596.)) * .63);
                    double side = range(0., 1.) < .5 ? -1. : 1.;
                    double across = side * range(4.43, 16.86);
                    double x = tributary(y) + across;
                    if (FMath::FloorToInt(x / 240.) != ix || FMath::FloorToInt(y / 240.) != iy)
                        continue;
                    V center = groundAt(x, y);
                    double dry = center.Z - water(x, y);
                    if (dry < -1.32 || dry > 12. + 8. * rapid)
                        continue;
                    if (range(.0, 1.) > .35 + rapid * .648)
                        continue;
                    double scale = range(.25, 1.41) * (.74 + .89 * rapid);
                    V strike = flat(-.51 + .331 * noise(x, y, 35.) + range(-.181, .144));
                    for (int j = 0; j < 7; j++)
                    {
                        double b = scale * (j == 0 ? 1. : range(.12, .693));
                        V v = strike * range(-1., 1.) * scale * 1.79 + (Z ^ strike) * range(-1., 1.) * scale;
                        V a = groundAt(x + v.X, y + v.Y);
                        if (a.Z + b < water(a.X, a.Y) - .1 || fabs(a.X - tributary(a.Y)) < 2.161)
                            continue;
                        double slope = landNormal(a.X, a.Y, 1.5).Z;
                        if (slope < .308)
                            continue;
                        V inward = -landNormal(a.X, a.Y, 1.5);
                        a += V(inward.X, inward.Y, 0) * (.567 * b);
                        double fall = 1. + (1. - slope) * 1.312;
                        shard(a, strike, b, b * range(.4, .916), b * range(.274, .827), b * fall * 1.452,
                              range(.51, .88), true);
                    }
                }
                r = previous;
            }
            if (ix == -1 && iy == 1)
            {
                // Buttresses straddle the two banks of the upper fall.
                // Each is anchored to the bed above the drop.
                auto previous = r;
                r.Initialize(423274);
                for (double bank : {-1., 1.})
                    for (int j = 0; j < 17; ++j)
                    {
                        double y = 460.18 + range(.08, 5.72);
                        double x = tributary(y) + bank * range(6.91, 9.58);
                        double level = water(x, y);
                        double ledge = range(.53, 1.49);
                        if (j == 0)
                        {
                            y = 460.31;
                            x = tributary(y) + bank * (bank < 0 ? 8.11 : 7.91);
                            level = water(x, y);
                            ledge = 1.733;
                        }
                        double rise = range(.427, 1.041) * ledge;
                        V p(x, y, level - .332);
                        double base = FMath::Max(1.98, p.Z - height(x, y) + .87);
                        shard(p, flat(range(-.54, .21)), ledge, ledge * .736, rise, base, range(.55, .814), true,
                              true);
                    }
                r = previous;
            }
            if (ix >= -4 && ix <= -3 && iy >= -5 && iy <= -4)
            {
                FRandomStream previous = r;
                // Coarse talus, then small spalls on its downslope side.
                // Distribute in local groups to keep the level pass clear.
                for (int k = 0; k < 224; k++)
                {
                    r.Initialize(790214 + 31871 * k);
                    V local(range(-92., 109.), range(-76., 117.), 0.);
                    if (local.X < 17 && fabs(local.Y) < 17)
                        continue;
                    V center = route[5].pos + homes.posts[5].facing.RotateVector(local);
                    if (FMath::FloorToInt(center.X / 240.) != ix || FMath::FloorToInt(center.Y / 240.) != iy)
                        continue;
                    if (biome(center.X, center.Y).Path > 48)
                        continue;
                    V n = landNormal(center.X, center.Y, 4.1);
                    if (n.Z < .483)
                        continue;
                    V tip = flat(range(-1.029, -.12)), down = V(n.X, n.Y, 0).GetSafeNormal();
                    double scale = range(.413, 2.77) * (.58 + .94 * (1. - n.Z));
                    for (int j = 0; j < 9; j++)
                    {
                        double t = range(-.76, .91) * scale * (.89 + j * .13);
                        V p = center + tip * t + (Z ^ tip) * range(-.65, .65) * scale +
                              down * scale * (j * .389 - .72);
                        V a = groundAt(p.X, p.Y);
                        double size = j ? scale * range(.054, .533) : scale * .872;
                        V axis = flat(range(-1.23, .285));
                        double rise = size * range(.412, .819);
                        // A spray of scree that begins on a shallow shelf may
                        // cross the rim. Reject the loose ends of those fans.
                        if (landNormal(a.X, a.Y, FMath::Max(.38, size * .72)).Z < .582)
                            continue;
                        shard(a, axis, size, size * range(.42, .79), rise, size * 1.16, range(.81, 1.37), true);
                    }
                }
                r = previous;
            }
            if (g.i.Num())
            {
                auto *rocks = make(TEXT("Ground"));
                rocks->SetHiddenInSceneCapture(true);
                g.upload(rocks);
            }
        }
    UE_LOG(LogTemp, Display, TEXT("Fractured outcrops and shingle: %d pieces"), pieces);
}
