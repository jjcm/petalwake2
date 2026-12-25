#include "Valley.h"
#include "Strata.h"

using namespace Spring;
namespace
{
constexpr int Forms = 9;

// Project a sphere onto a set of intersecting fracture planes. Offset
// the two sides of the principal joint and weather the edges from two
// measured limestone sections. Every resolution samples the same solid.
void boulder(Geo &g, const RockSections &rock, int kind, int lod)
{
    FRandomStream variation(149127 + kind * 31);
    auto shift = [&](double scale) { return double(variation.FRandRange(-scale, scale)); };
    V planes[15];
    int count = 0;
    auto cut = [&](V normal, double depth) { planes[count++] = normal.GetSafeNormal() / depth; };
    for (double s : {-1., 1.})
    {
        cut(V(s, shift(.16), shift(.31)), .96 + shift(.041));
        cut(V(shift(.26), s, shift(.31)), .91 + shift(.076));
        cut(V(shift(.37), shift(.22), s), s < 0 ? .91 : .83 + shift(.098));
    }
    for (int j = 0; j < 9; ++j)
    {
        V d = flat(j * 2.39996 + shift(.44));
        cut(d + Z * (.73 + shift(.523)), 1.031 + shift(.137));
    }
    V strike = flat(shift(2.14));
    V split = strike + Z * shift(.634);
    double offset = shift(.47);
    double phase = shift(1.87);
    auto solid = [&](V ray, double &part) {
        double inverse = 0.;
        for (auto &n : planes)
            inverse = FMath::Max(inverse, n | ray);
        V p = ray / inverse;
        double h = p.Z + .31 * p.X - .139 * p.Y;
        double vein = rock.sample(.453 * p.X + .374 * p.Y + phase, h * .633, 1);
        double chips = rock.sample(.774 * p.Y - .236 * p.X + .113 * p.Z, h * 1.43 + phase, 0);
        double gap = (p | split) - offset + .146 * vein;
        part = smooth(.131, .006, fabs(gap));
        double carve = .113 * vein + .124 * chips - .139 * part;
        p += ray * carve;
        p.Z += .117 * smooth(-.082, .062, gap) - .089 * part;
        return p;
    };
    C stone = dye(kind % 3 == 0 ? 0x878884 : kind % 3 == 1 ? 0x838693 : 0x90847b);
    // Retain the facet normal along a broken chip. Average at the
    // scale of the bedding to keep the larger mass under changing LOD.
    int segments = lod == 0 ? 12 : lod == 1 ? 7 : lod == 2 ? 4 : 2;
    auto vertex = [&](V p) {
        double part;
        V ray = p.GetSafeNormal(), q = solid(ray, part);
        V a, b;
        ray.FindBestAxisVectors(a, b);
        b = ray ^ a;
        double dummy;
        double e = lod == 0 ? .043 : lod == 1 ? .079 : .154;
        V u = solid((ray + a * e).GetSafeNormal(), dummy) - solid((ray - a * e).GetSafeNormal(), dummy);
        V v = solid((ray + b * e).GetSafeNormal(), dummy) - solid((ray - b * e).GetSafeNormal(), dummy);
        V n = (u ^ v).GetSafeNormal(1.e-15, ray);
        if ((n | ray) < 0.)
            n = -n;
        n = FMath::Lerp(n, ray, .143).GetSafeNormal();
        double crown = sat(.543 + .468 * q.Z);
        C weathered = tint(stone, (.46 + .637 * crown) * (1. - .463 * part), crown);
        return g.tex(q, weathered, n, UV(4. + .34 * q.X + .413 * q.Y, .661 * q.Z - .352 * q.Y));
    };
    for (V out : {X, -X, Y, -Y, Z, -Z})
    {
        V right = FMath::Abs(out.Z) > .9 ? X : (Z ^ out);
        V up = out ^ right;
        for (int j = 0; j <= segments; ++j)
            for (int i = 0; i <= segments; ++i)
            {
                V v = out + right * (2. * i / segments - 1.) + up * (2. * j / segments - 1.);
                int q = vertex(v);
                if (i && j)
                    g.quad(q - segments - 2, q - segments - 1, q, q - 1);
            }
    }
}
} // namespace

// Where a slope flattens below a deposit, material settles into fans.
// Preserve the full slide direction along a fall line. Keep the fines
// small and send them farther downslope than the parent block.
void FValley::scree()
{
    double start = FPlatformTime::Seconds();
    RockSections casts;
    const bool seated = !FParse::Param(FCommandLine::Get(), TEXT("NoStrata"));
    TArray<FTransform> debris[Forms], crags[Forms];
    FRandomStream seeds(42841);
    int large = 0, fines = 0;
    int width = Snowbed::Side;
    for (int v = 1; v < width - 1; ++v)
        for (int u = 1; u < width - 1; ++u)
        {
            auto &site = snowbed.pixel(u, v);
            if (site.A < 14 && site.R < 72)
                continue;
            double chance = .0024 + .074 * smooth(12., 118., site.A) + .006 * smooth(167., 36., site.R);
            if (seeds.FRand() > chance)
                continue;
            double x = 2. * u - 2304, y = 2. * v - 2048;
            if (x > 1176. || x < -1800. || fabs(y) > 1691.)
                continue;
            V slope = landNormal(x, y, 4.3);
            if (slope.Z < .479 || (slope.Z > .989 && site.A < 21))
                continue;
            V down = V(slope.X, slope.Y, 0.).GetSafeNormal(1.e-9, X);
            V traverse = Z ^ down;
            double strong = site.A / 255.;
            FRandomStream stones(2715 + uint32(u + width * v) * 6113u);
            auto f = [&](double a, double b) { return double(stones.FRandRange(a, b)); };
            double extent = (.641 + f(.39, 1.78) * (.69 + strong)) * (.57 + .89 * strong);
            double direction = -.58 + .619 * noise(x, y, 112.) + f(-.373, .363);
            double shift = f(.84, 4.19) * strong;
            V source = V(x, y, 0) + down * shift + traverse * f(-1.41, 1.41);
            int clasts = stones.RandRange(4, 10);
            for (int j = 0; j < clasts; ++j)
            {
                double size = extent * (j ? .061 + .483 * pow(f(0., 1.), 2.43) : .901);
                double span = size * f(.557, .983);
                double rise = size * f(.32, .77);
                double along = extent * (.41 * j + f(-.8, 1.256));
                V a = source + down * along + traverse * extent * f(-1.12, 1.31) * (.88 + .097 * j);
                a.Z = height(a.X, a.Y);
                if (a.Z < 332. || a.Z > 736. || biome(a.X, a.Y).Path > 42)
                    continue;
                bool clear = FMath::Square(a.X + 186.) + FMath::Square(a.Y + 891.) < 104.;
                for (auto &stop : route)
                    clear |= V::DistSquared2D(stop.pos, a) < 38. * 38.;
                if (clear)
                    continue;
                auto bed = snowbed.sample(a.X, a.Y);
                if (bed.R + bed.A < .057 || bed.R > f(.63, .971))
                    continue;
                V normal = landNormal(a.X, a.Y, FMath::Max(.36, size * .57));
                if (normal.Z < (size > .62 ? .718 : .607))
                    continue;
                // The centre of a rolling clast enters the ground slightly.
                // Check the lower footprint too. A fan can cross a ledge.
                V anchor = seated && normal.Z < .853 ? Escarpment::anchor(*this, casts, a) : a;
                double strikeAngle = direction + f(-.53, .531);
                FQuat rotation = FQuat::FindBetweenNormals(Z, normal) * FQuat(Z, strikeAngle);
                V core = anchor - normal * (rise * .239 + .013);
                bool seatedWell = true;
                for (V dir : {X, -X, Y, -Y})
                {
                    V foot = core + rotation.RotateVector(dir * (dir.X ? size : span) * .79 - Z * (rise * .48));
                    if (foot.Z > height(foot.X, foot.Y) + size * .139)
                        seatedWell = false;
                }
                if (!seatedWell)
                    continue;
                int kind = stones.RandRange(0, Forms - 1);
                V dimensions(size, span, rise);
                auto &group = size > .415 ? crags[kind] : debris[kind];
                group.Emplace(rotation, core * 100., dimensions);
                if (size > .415)
                    ++large;
                else
                    ++fines;
                if (size > .311)
                    rootShadow(anchor, size * .87);
                if (size > .23)
                {
                    int left = FMath::FloorToInt((core.X - size) / PlotExtent);
                    int right = FMath::FloorToInt((core.X + size) / PlotExtent);
                    int top = FMath::FloorToInt((core.Y - size) / PlotExtent);
                    int bottom = FMath::FloorToInt((core.Y + size) / PlotExtent);
                    for (int ix = left; ix <= right; ++ix)
                        for (int iy = top; iy <= bottom; ++iy)
                            talus.FindOrAdd(FIntPoint(ix, iy))
                                .Add({core, 1. / FMath::Square(.826 * size), 1. / FMath::Square(.847 * span),
                                      flat(strikeAngle)});
                }
                if (rise > .39)
                {
                    double lift = (FMath::Sqrt(sat(1. - normal.Z * normal.Z)) * size + .99 * rise) * 1.22;
                    obstacle(core, size * 1.158, core.Z + lift);
                }
            }
        }
    // A falling block splits where the cliff meets a gentler terrace.
    // Leave the open beaches clear. Distribute chips farther down that
    // same slope, burying the downhill edge of each loose piece.
    FRandomStream coast(711873);
    int fans = 0, spalls = 0;
    auto sample = [&](double lo, double hi) { return double(coast.FRandRange(lo, hi)); };
    for (int j = -976; j < 976; j += 4)
        for (int i = 762; i < 1576; i += 4)
        {
            double x = i + sample(-2., 2.), y = j + sample(-2., 2.);
            double z = height(x, y);
            if (z < .67 || z > 18. || water(x, y) > .04)
                continue;
            V normal = landNormal(x, y, 3.21);
            if (normal.Z < .324 || normal.Z > .961)
                continue;
            V down = V(normal.X, normal.Y, 0.).GetSafeNormal(), along = Z ^ down;
            V centre = V(x, y, z);
            V head = centre - down * 15.;
            double slope = height(head.X, head.Y) - z;
            double foot = smooth(3., 18., slope) * smooth(18., 3., z);
            if (foot < .1 || sample(0., 1.) > .21 + .494 * foot)
                continue;
            double breadth = sample(.693, 2.18) * (.687 + .51 * foot);
            double strike = atan2(along.Y, along.X) + sample(-.741, .711);
            ++fans;
            int n = coast.RandRange(8, 22);
            for (int k = 0; k < n; ++k)
            {
                double r = k ? breadth * (.052 + .631 * pow(sample(0., 1.), 3.21)) : breadth;
                double fallLine = k ? sample(-.91, 1.23) + .178 * k : 0.;
                V p = centre + down * (fallLine * breadth) +
                      along * (sample(-1., 1.) * breadth * (.757 + .481 * fallLine));
                p.Z = height(p.X, p.Y);
                if (p.Z < .357 + .51 * r || p.Z > 17.9 || water(p.X, p.Y) > .02)
                    continue;
                V bed = landNormal(p.X, p.Y, FMath::Max(.61, r));
                if (bed.Z < .384 || bed.Z > .981)
                    continue;
                double span = r * sample(.39, .791), thick = r * sample(.293, .672);
                V point = seated ? Escarpment::anchor(*this, casts, p) : p;
                FQuat turn = FQuat::FindBetweenNormals(Z, bed) * FQuat(Z, strike + sample(-.74, .61));
                V core = point - bed * (thick * .329 + .014);
                V toe = core + down * (r * .719) - Z * (thick * .713);
                double gap = toe.Z - height(toe.X, toe.Y);
                if (gap > 1.021 * r)
                    continue;
                auto &group =
                    r > .374 ? crags[coast.RandRange(0, Forms - 1)] : debris[coast.RandRange(0, Forms - 1)];
                group.Emplace(turn, core * 100., V(r, span, thick));
                ++spalls;
                if (r > .323)
                    rootShadow(point, r * .89);
                if (r > .43)
                {
                    double rise = (sqrt(sat(1. - bed.Z * bed.Z)) * r + thick * bed.Z) * 1.14;
                    obstacle(core, r * 1.157, core.Z + rise);
                }
            }
        }
    UE_LOG(LogTemp, Display, TEXT("Coastal talus %d chips and boulders in %d fans"), spalls, fans);
    for (int k = 0; k < Forms; k++)
    {
        TArray<Geo> levels;
        levels.SetNum(4);
        for (int n = 0; n < 4; ++n)
            boulder(levels[n], casts, k, n);
        auto *mesh = prototype(levels, {1, .158, .069, .027}, TEXT("Shale"));
        auto *stones = instances(mesh, true, 386);
        stones->AddInstances(crags[k], false, true, false);
        auto *chips = instances(mesh, false, 79);
        chips->AddInstances(debris[k], false, true, false);
    }
    UE_LOG(LogTemp, Display, TEXT("Glacial talus %d blocks, %d chips on %d plots in %.2f s"), large, fines,
           talus.Num(), FPlatformTime::Seconds() - start);
}
