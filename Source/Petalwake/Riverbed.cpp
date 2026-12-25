#include "Valley.h"
#include "Streamside.h"
#include "Strata.h"
#include "Waterline.h"
#include "Cataract.h"
#include "Engine/Texture2D.h"
#include "RHI.h"

using namespace Spring;

namespace
{
constexpr double West = -1664, South = -384;
constexpr int W = 4608, H = 2304;
constexpr int RockKinds = 5;

// Each channel is painted by physical features, in the same metre frame
// as the terrain. The downstream footprint extends several rock lengths.
struct RiverMap
{
    TArray64<uint8> bytes;
    RiverMap() { bytes.SetNumZeroed(int64(W) * H * 4); }
    void ellipse(V centre, V dir, double length, double width, int channel, double strength)
    {
        double a = 2. * (centre.X - West) - .5, b = 2. * (centre.Y - South) - .5;
        double r = FMath::Max(length, width) * 2. + 1.;
        int left = FMath::Max(1, int(a - r)), right = FMath::Min(W - 2, int(a + r));
        int top = FMath::Max(1, int(b - r)), bottom = FMath::Min(H - 2, int(b + r));
        double wx = .5 / length, wy = .5 / width;
        double opacity = 255. * sat(strength);
        for (int j = top; j <= bottom; j++)
            for (int i = left; i <= right; i++)
            {
                double dx = i - a, dy = j - b;
                double x = (dir.X * dx + dir.Y * dy) * wx, y = (dir.X * dy - dir.Y * dx) * wy;
                double fall = 1. - x * x - y * y;
                if (fall <= .0)
                    continue;
                auto &v = bytes[4 * (j * W + i) + channel];
                v = FMath::Max(v, uint8(opacity * fall * fall));
            }
    }
    void publish(FValley &valley)
    {
        auto *map = UTexture2D::CreateTransient(W, H, PF_B8G8R8A8, NAME_None, bytes);
        map->SRGB = false;
        map->AddressX = map->AddressY = TA_Clamp;
        map->Filter = TF_Bilinear;
        map->NeverStream = true;
        map->UpdateResource();
        auto *ground = CastChecked<UMaterialInstanceDynamic>(valley.material(TEXT("Ground")));
        ground->SetTextureParameterValue(TEXT("Riffles"), map);
        valley.tide->SetTextureParameterValue(TEXT("Riffles"), map);
    }
};

// A water-worn clast is rounder on one side, with two chipped planes
// and a shallow bedding line. The same broad cuts survive each LOD.
void clast(Geo &g, int kind, int lod)
{
    const int rows[] = {8, 5, 4, 3}, sides[] = {16, 11, 7, 5};
    double phase = 4.379 * kind;
    double shape = .721 + .156 * sin(phase);
    const int count = sides[lod], rings = rows[lod];
    V cut = flat(phase);
    C grey = tint(dye(kind % 2 ? 0x756956 : 0x727677), .868 + .147 * sin(phase));
    auto wave = [&](double u, double v) {
        auto arc = [&](double a) { return FMath::Sign(a) * pow(fabs(a), shape); };
        double t = v * UE_PI - UE_HALF_PI;
        double h = arc(sin(t)), r = arc(FMath::Max(.0, cos(t)));
        V d(arc(cos(u)) * r, arc(sin(u)) * r, h);
        double rib = .047 * sin(3. * u + phase + .12 * h) + .031 * cos(6. * u - 1.76 * phase + h * .31);
        d += V(d.X, d.Y, 0) * (rib - .179 * FMath::Max(0., h));
        d += cut * (h * .117);
        d -= cut * FMath::Max(.0, (d | cut) + h * .353 - .861);
        d.Z = FMath::Min(h, .847 + d.X * .179 + d.Y * .123);
        d.Z += .083 * d.X * cos(phase) + .076 * d.Y * sin(phase) + rib * r * .29;
        return d;
    };
    // Collapse to one pole at either end. Emit slightly distinct face
    // normals along broken edges instead of a perfect sphere highlight.
    auto point = [&](int i, int j) {
        return i == 0 ? -Z : i == rings ? wave(0, 1.) : wave(UE_TWO_PI * j / count, double(i) / rings);
    };
    for (int i = 0; i < rings; i++)
        for (int j = 0; j < count; j++)
        {
            V p[] = {point(i, j), point(i, j + 1), point(i + 1, j + 1), point(i + 1, j)};
            V face = ((p[2] - p[0]) ^ (p[3] - p[1])).GetSafeNormal(1.e-16, Z);
            int m = g.p.Num();
            for (V v : p)
            {
                double height = .5 + .49 * v.Z;
                V n = FMath::Lerp(v.GetSafeNormal(), face, .479).GetSafeNormal();
                g.tex(v, tint(grey, .37 + .77 * height, height), n,
                      {v.X * .35 + v.Y * .27, v.Z * .63 - v.Y * .38});
            }
            if (i > 0)
                g.tri(m, m + 1, m + 2);
            if (i + 1 < rings)
                g.tri(m, m + 2, m + 3);
        }
}

struct Reach
{
    FValley &world;
    FRandomStream seed{4126};
    RiverMap map;
    RockSections cuts;
    const bool seated = !FParse::Param(FCommandLine::Get(), TEXT("NoStrata"));
    TArray<FTransform> plants[Streamside::Species], rocks[RockKinds];
    int stones = 0, stems = 0;
    explicit Reach(FValley &valley) : world(valley) {}
    double pick(double a = 0., double b = 1.) { return double(seed.FRandRange(a, b)); }
    double above(V p) const { return world.height(p.X, p.Y) - world.water(p.X, p.Y); }
    bool safe(V p) const
    {
        if (world.biome(p.X, p.Y).Path > 65)
            return false;
        for (auto &home : world.route)
            if (V::DistSquared2D(home.pos, p) < 15. * 15.)
                return false;
        return true;
    }
    void plant(V p, int kind, double width, V tangent)
    {
        p.Z = world.height(p.X, p.Y);
        double h = p.Z - world.water(p.X, p.Y);
        if (h < (kind == Streamside::Rush   ? -.189
                 : kind == Streamside::Flag ? -.07
                                            : .057) ||
            h > 9.26 || world.landNormal(p.X, p.Y, .871).Z < .486 || !safe(p))
            return;
        double high = pick(.814, 1.217) * width;
        bool bush = kind == Streamside::Osier;
        if (bush && h < .59)
            return;
        if (seated && p.Y > 183. && p.X < 40.)
            p = Escarpment::anchor(world, cuts, p);
        // Root planes follow the soil. Reeds remain more upright than
        // basal rosettes or ferns even on a freshly eroded bank.
        bool reed = kind == Streamside::Rush || kind == Streamside::Flag;
        V up = world.landNormal(p.X, p.Y, .287 * width);
        V rootAxis = FMath::Lerp(Z, up, reed ? .403 : bush ? .209 : .72).GetSafeNormal();
        FQuat lean = FQuat::FindBetweenNormals(Z, rootAxis);
        plants[kind].Emplace(lean * FRotator(.0, pick(0., 360.), .0).Quaternion(), 100 * p,
                             V(width, width, high));
        double shade = bush ? 2.24 : kind == Streamside::Fern ? 1.18 : .747;
        map.ellipse(p, tangent, shade * width, shade * width, 2, bush ? .72 : .41);
        map.ellipse(p, tangent, width * 3.7, width * 2.86, 0, bush ? .84 : .59);
        ++stems;
    }
    void bar(V p, V tangent, V flow, double size)
    {
        p.Z = world.height(p.X, p.Y);
        double top = p.Z - world.water(p.X, p.Y);
        if (top > 5.71 || top < -.096 - size * .636 || !safe(p))
            return;
        V normal = world.landNormal(p.X, p.Y, FMath::Max(.41, size * .83));
        if (normal.Z < .521)
            return;
        V axis = FMath::Lerp(Z, normal, .82).GetSafeNormal();
        V dir = (tangent + pick(-.89, .89) * (Z ^ tangent)).GetSafeNormal();
        double width = size * pick(.467, .914), height = size * pick(.268, .698);
        if (seated && p.Y > 183. && p.X < 40.)
            p = Escarpment::anchor(world, cuts, p);
        V center = p - axis * (.173 * height);
        auto rotation = FRotationMatrix::MakeFromZX(axis, dir).ToQuat();
        rocks[seed.RandRange(0, RockKinds - 1)].Emplace(rotation, center * 100, V(size, width, height));
        if (height > .387)
        {
            double crest = center.Z + height + .24 * size * sqrt(1. - axis.Z * axis.Z);
            world.obstacle(center, size, crest);
        }
        ++stones;
        if (size < .136)
            return;
        // Dry contact, wet upstream pillow, and a turbulent tongue in
        // the lee. Boulders do not foam when the river cannot reach them.
        map.ellipse(center, dir, size * 1.711 + .13, width * 1.698 + .13, 2, .963);
        if (top > size * .921 || top + height < -.04)
            return;
        double wet = smooth(.912, -.16, top / size) * smooth(.151, .839, size);
        map.ellipse(center - flow * (.183 * size), dir, size * 2.084 + .32, width * 2.361 + .29, 1, wet * 1.37);
        map.ellipse(center + flow * (1.817 * size), flow, size * 4.763, width * 2.33 + .21, 3, wet);
    }
    void shore(V point)
    {
        double surface = world.water(point.X, point.Y);
        if (surface < 3.2 || surface > 358. || !safe(point))
            return;
        V land = V(above(point + X) - above(point - X), above(point + Y) - above(point - Y), 0.).GetSafeNormal();
        if (land.IsNearlyZero())
            return;
        V tangent = Z ^ land;
        const double x = point.X, y = point.Y;
        bool feeder = y > 12. && fabs(x - tributary(y)) < 59.;
        V flow = feeder ? V((tributary(y - 1.) - tributary(y + 1.)) * .5, -1., 0.)
                        : V(1., .5 * (river(x + 1.) - river(x - 1.)), 0.);
        flow = flow.GetSafeNormal();
        if (feeder && (fabs(y - 452.) < 12. || fabs(y - 289.) < 8.))
            return;
        double light = noise(x, y, 37.);
        double meadow = smooth(-.474, .461, light + .514 * noise(x, y, 10.7));
        double stony = smooth(-.42, .54, noise(x + 948., y, 31.) - .44 * light + .48 * noise(x, y, 8.74));
        if (pick() < .213 + .69 * stony)
        {
            int count = seed.RandRange(6, 14);
            double size = pick(.273, .931) * (1. + .553 * stony);
            V group = point + land * pick(-.29, 1.724);
            for (int j = 0; j < count; ++j)
            {
                V p = group + tangent * pick(-2.7, 2.74) + land * pick(-1.82, 1.754);
                double span = size * (j == 0 ? 1. : .104 + .657 * pow(pick(), 3.6));
                bar(p, tangent, flow, span);
            }
        }
        if (pick() > .16 + .864 * meadow)
            return;
        using namespace Streamside;
        int colony = seed.RandRange(4, 13);
        double flowers = smooth(.152, .637, noise(x + 71., y - 12., 17.)) * .784;
        double willow = smooth(.17, .66, noise(x + 14., y + 3., 43.));
        for (int i = 0; i < colony; ++i)
        {
            V p = point + tangent * pick(-2.82, 2.81) + land * pick(-.281, 1.19);
            int kind = pick() < flowers ? Flag : Rush;
            plant(p, kind, pick(.56, 1.141), tangent);
        }
        for (int j = 0; j < 6; j++)
        {
            V p = point + tangent * pick(-4.1, 4.91) + land * pick(.823, 6.47);
            int kind = pick() < willow ? Osier : pick() < .31 ? Butterbur : Fern;
            plant(p, kind, pick(.597, 1.37), tangent);
        }
    }
    void clearBoulders()
    {
        // A neighbouring segment can introduce a boulder after a clump
        // was planted. Test the final stone ellipses, including the half
        // width of each clump, when all the bars are in place.
        struct Foot
        {
            V centre, axis;
            double length, width, high;
        };
        TMap<FIntPoint, TArray<Foot>> rockMap;
        auto cell = [](V p) { return FIntPoint(FMath::FloorToInt(p.X * .5), FMath::FloorToInt(p.Y * .5)); };
        for (auto &batch : rocks)
            for (const auto &rock : batch)
            {
                V s = rock.GetScale3D();
                if (s.Z < .18)
                    continue;
                V p = rock.GetLocation() * .01;
                V u = rock.GetRotation().RotateVector(X);
                u.Z = 0.;
                u.Normalize();
                FIntPoint a = cell(p - V(s.X + .46)), b = cell(p + V(s.X + .46));
                for (int x = a.X; x <= b.X; ++x)
                    for (int y = a.Y; y <= b.Y; ++y)
                        rockMap.FindOrAdd(FIntPoint(x, y)).Add({p, u, s.X, s.Y, s.Z});
            }
        int kind = 0;
        for (auto &batch : plants)
        {
            int removed = batch.RemoveAllSwap([&](const FTransform &plant) {
                V p = plant.GetLocation() * .01;
                double pad = (kind == Streamside::Rush ? .376 : .283) * plant.GetScale3D().X;
                if (const auto *nearby = rockMap.Find(cell(p)))
                    for (const auto &foot : *nearby)
                    {
                        V d = p - foot.centre;
                        if (d.Z > foot.high + .064)
                            continue;
                        double u = (d | foot.axis) / (foot.length + pad);
                        double v = (d | (Z ^ foot.axis)) / (foot.width + pad);
                        if (u * u + v * v < 1.13)
                            return true;
                    }
                return world.avoid(p, .0, false) > world.floorZ(p.X, p.Y) + .477;
            });
            stems -= removed;
            ++kind;
        }
    }
    void build(const TArray<FTransform> &shingle)
    {
        // Interpolate the wet line on exactly the same 2 m edges as the
        // rendered river. A lake or an island can cross the same row twice.
        for (int y = South + 4; y < South + H / 2 - 4; y += 2)
            for (int x = West + 4; x < West + W / 2 - 4; x += 2)
            {
                V a(x, y, 0.);
                double here = above(a);
                if (fabs(here) > 60.)
                    continue;
                for (V d : {X * 2., Y * 2.})
                {
                    double there = above(a + d);
                    if ((here > 0) != (there > 0))
                        shore(a + d * (here / (here - there)));
                }
            }
        clearBoulders();
        // A recirculating pocket sits under each separated pour. Its
        // fine white film is part of the moving river surface and follows
        // the bend for several metres after all airborne spray has fallen.
        for (const DropSite &site : torrents)
        {
            V origin = site.foot(world);
            V down = V(tributary(origin.Y - 1.) - tributary(origin.Y + 1.), -2., 0.).GetSafeNormal();
            for (int j = 0; j < 14; j++)
            {
                double lane = (j + .441) / 7. - 1.;
                double flow = smooth(.021, .26, fabs(lane - site.split));
                double radius = site.scale * pick(1.26, 2.307);
                V p = origin + X * (site.halfWidth * lane) + down * (pick(-.473, 1.164) * site.scale);
                map.ellipse(p, down, 2.27 * radius, 1.37 * radius, 1, .8 * flow + .179);
                map.ellipse(p + down * radius, down, 3.77 * radius, .961 * radius, 3, .39 + .57 * flow);
            }
        }
        for (int j = 0; j < shingle.Num(); ++j)
            rocks[j % RockKinds].Add(shingle[j]);
        for (int k = 0; k < Streamside::Species; k++)
        {
            TArray<Geo> levels;
            levels.SetNum(4);
            for (int j = 0; j < 4; j++)
                Streamside::Clump(levels[j], k, j).model(k);
            auto *mesh = world.prototype(levels, {1, .107, .053, .018}, TEXT("Potted"));
            int far = k == Streamside::Osier ? 241 : 132;
            auto *batch = world.instances(mesh, k == Streamside::Osier, far);
            batch->AddInstances(plants[k], false, true, false);
        }
        Waterline::Survey bank(world);
        for (int k = 0; k < RockKinds; k++)
        {
            TArray<Geo> levels;
            levels.SetNum(4);
            for (int j = 0; j < 4; j++)
                clast(levels[j], k, j);
            bank.pebbles(levels[0], rocks[k]);
            auto *mesh = world.prototype(levels, {1, .11, .046, .016}, TEXT("Shale"));
            auto *batch = world.instances(mesh, true, 264);
            batch->AddInstances(rocks[k], false, true, false);
        }
        bank.publish();
        map.publish(world);
        UE_LOG(LogTemp, Display, TEXT("Riverbanks: %d cobbles and %d riparian groups"), stones, stems);
    }
};
} // namespace

void FValley::riverbanks(const TArray<FTransform> &shingle)
{
    Reach(*this).build(shingle);
}
