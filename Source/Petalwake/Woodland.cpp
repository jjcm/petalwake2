#include "Woodland.h"
#include "Valley.h"
#include "Workshop.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Algo/Sort.h"
#include "Components/InstancedStaticMeshComponent.h"

namespace Spring::Woodland
{
struct Pin
{
    float x, y, base, top;
};
struct Profile
{
    const TCHAR *name;
    double span, depth, height;
    const Pin *pins;
    int count;
};
#include "Roots.inl"
static_assert(Count <= 64);
FIntPoint forestCell(V point)
{
    return {FMath::FloorToInt(point.X / 26.), FMath::FloorToInt(point.Y / 26.)};
}

struct Forest
{
    FValley &valley;
    TArray<FTransform> stands[Count];
    TUniquePtr<Workshop::Site> litter[7];
    FString evidence;
    int address = -1;
    bool inspect = false;

    explicit Forest(FValley &world) : valley(world)
    {
        inspect = FParse::Param(FCommandLine::Get(), TEXT("WoodlandProbe"));
        if (inspect)
            evidence = TEXT("kind,site,x,y,z,qx,qy,qz,qw,sx,sy,sz,contact,high,low,water,solid\n");
    }

    bool clearing(V p, double radius) const
    {
        if (V::DistSquared2D(p, valley.door.porch.base) < FMath::Square(17. + radius))
            return false;
        for (const auto &place : valley.route)
            if (V::DistSquared2D(p, place.pos) < FMath::Square(23. + radius))
                return false;
        return true;
    }

    bool freeSpace(V p, double radius) const { return valley.door.physicalSpace(valley, p, radius, p.Z + .19); }

    // One projection shadow and an oval of suppressed meadow roots follow
    // each cross-section. Grass is still free to reach under the overhang.
    void underside(V centre, V axis, double x, double y)
    {
        if (x < .04 || y < .04)
            return;
        auto cell = [](double q) { return FMath::FloorToInt(q / FValley::PlotExtent); };
        double r = FMath::Max(x, y);
        for (int i = cell(centre.X - r); i <= cell(centre.X + r); ++i)
            for (int j = cell(centre.Y - r); j <= cell(centre.Y + r); ++j)
                valley.talus.FindOrAdd(FIntPoint(i, j)).Add({centre, 1. / (x * x), 1. / (y * y), axis});
    }

    bool set(Kind k, V p, double turn, V scale, double depth, bool check = true)
    {
        const auto &shape = specimens[k];
        const double length = shape.span * scale.X, width = shape.depth * scale.Y, ht = shape.height * scale.Z;
        const bool timber =
            k == NursePine || k == Birch || k == Bolts || k == Driftwood || k == Hollow || k == SnowBreak;
        const bool stalk = k == Snag || k == Spire || k == StonePine;
        const bool masonry = k == Stacked || k == Coping || k == Fieldwall;
        const bool waterside =
            k == Butterbur || k == Flag || k == Caltha || k == Willowherb || k == Saxifrage || k == WinterRose;
        // A rootball in the chalet garden sits against the crust. The
        // same plants on the open slope have the terrain for support.
        const auto &drift = valley.homes.snow;
        const bool frost = (k == WinterRose || k == SnowBreak || k == StonePine) && drift.nearby(p);
        auto supportZ = [&](V point) {
            double h = valley.height(point.X, point.Y);
            return frost ? FMath::Max(h, drift.surface(point)) : h;
        };
        const bool sheet = k == BrookBed || k == Schist || k == Gravel || k == Moraine;
        p.Z = supportZ(p);
        const double level = valley.water(p.X, p.Y);
        if (p.Z < level - ht * (k == BrookBed || k == FellMoss || k == Torrent || k == Skerry || k == Wash ||
                                        k == Gravel
                                    ? .57
                                : k == Flag      ? .119
                                : k == Driftwood ? .17
                                                 : .086))
            return false;
        if (check &&
            (!clearing(p, length * .5) || valley.biome(p.X, p.Y).Path > 55 || !freeSpace(p, width * .43)))
            return false;

        V normal = valley.landNormal(p.X, p.Y, FMath::Clamp(.36 * length, .14, 2.15));
        if (normal.Z < (timber ? .796 : stalk ? .838 : .675))
            return false;
        if (stalk)
            normal = FMath::Lerp(Z, normal, k == Spire ? .157 : .376).GetSafeNormal();
        if (waterside)
            normal = FMath::Lerp(Z, normal, k == Flag || k == Willowherb ? .204 : .697).GetSafeNormal();
        const FQuat rotation = FQuat::FindBetweenNormals(Z, normal) * FQuat(Z, turn);
        const V axis = rotation.GetAxisX().GetSafeNormal2D();
        // Shoulder-sized pieces also have to fit the gap at both ends.
        if (check && length > 1.25 * width)
            for (double end : {-1., 1.})
                if (!freeSpace(p + axis * (end * length * .347), width * .363))
                    return false;

        // Find the support plane from many vertical sections through the actual
        // mesh. A single low root should not be able to suspend the whole log.
        // The cobbles and shale have open backs below their level cut.
        double support[45], left = -1.e8, right = -1.e8, crown = -1.e8;
        checkSlow(shape.count <= 45);
        int count = 0;
        for (int i = 0; i < shape.count; ++i)
        {
            const auto &pin = shape.pins[i];
            const bool open = fabs(pin.top - pin.base) < .00012;
            if (open && !sheet)
                continue;
            V low = rotation.RotateVector(V(pin.x, pin.y, open ? .0 : pin.base) * scale);
            double foot = supportZ(p + low) - low.Z;
            support[count++] = foot;
            if (pin.x < -.165 * shape.span)
                left = FMath::Max(left, foot);
            if (pin.x > .165 * shape.span)
                right = FMath::Max(right, foot);
            V top = rotation.RotateVector(V(pin.x, pin.y, pin.top) * scale);
            crown = FMath::Max(crown, top.Z);
        }
        if (count < 4)
            return false;
        const double stem = support[0];
        Algo::Sort(MakeArrayView(support, count));
        double base = support[count - 1 - count / 5] - depth * ht;
        // The first pin in these surveys is the root. Bury the lowest
        // whorl in deep snow, with a few fruiting stems still visible.
        if (k == WinterRose || k == StonePine)
            base = stem - (depth + (k == WinterRose ? (frost ? .206 : .129) : .05)) * ht;
        // A broken trunk can bridge a shallow hollow, never hang from one end.
        if (timber || masonry)
            base = FMath::Min(base, FMath::Min(left, right) - ht * .018);
        const double contact = support[count - 1] - base;
        const double exposed = base + crown - FMath::Max(p.Z, level);
        if (contact < .0 || contact > ht * .712 || exposed < ht * .245 || base > p.Z + ht * .134)
            return false;

        V ground = V(p.X, p.Y, base);
        stands[k].Emplace(rotation, ground * 100., scale);
        const bool solid = exposed > .295 && k != BrookBed && k != Cushion && k != Bonnets && k != Fern &&
                           k != Cyclamen && !waterside && k != Gravel && k != BogMoss;
        const int sections = masonry ? 7 : timber ? 5 : length > width * 1.58 ? 3 : 1;
        // The arch of a root plate is much wider than the remaining wood.
        // Grass can come up between its toes and through the outer leaves.
        const double radius = width * (k == Windthrow || k == Rootbank           ? .261
                                       : k == Fern || k == Cyclamen || waterside ? .232
                                       : stalk                                   ? .339
                                       : timber                                  ? .405
                                                                                 : .459);
        for (int i = 0; i < sections; ++i)
        {
            double along = (double(i) - (sections - 1) * .5) * (length / sections);
            V centre = ground + rotation.GetAxisX() * along;
            valley.rootShadow(centre, radius * 1.183);
            if (solid)
            {
                double top = 0.;
                for (int j = 0; j < shape.count; ++j)
                {
                    const auto &pin = shape.pins[j];
                    if (fabs(pin.x * scale.X - along) < .677 * length / sections)
                        top = FMath::Max(top, rotation.RotateVector(V(pin.x, pin.y, pin.top) * scale).Z);
                }
                // One local flight and walking volume per piece of the trunk.
                if (top > 0.)
                {
                    const double r = FMath::Max(radius * 1.14, length * .463 / sections);
                    if (k == Spire)
                    {
                        valley.obstacle(centre, r, base + .291 * scale.Z);
                        valley.obstacle(centre + normal * (top * .45), .391 * scale.X, base + top + .018);
                    }
                    else
                        valley.obstacle(centre, r, base + top + .018);
                }
            }
        }
        const double along = length * (k == Windthrow           ? .312
                                       : k == Fern || waterside ? .234
                                       : timber                 ? .519
                                                                : .441);
        const double across = radius * (timber ? 1.21 : .968);
        underside(ground, axis, along, across);
        if (address >= 0 && k != Pinecone && k != Bonnets)
            Workshop::weather(*litter[address], p, axis, along, across, timber || stalk || k == Windthrow);
        if (inspect)
            evidence += FString::Printf(
                TEXT("%s,%d,%.5f,%.5f,%.5f,%.8f,%.8f,%.8f,%.8f,%.4f,%.4f,%.4f,%.5f,%.5f,%.5f,%.5f,%d\n"),
                shape.name, address, p.X, p.Y, base, rotation.X, rotation.Y, rotation.Z, rotation.W, scale.X,
                scale.Y, scale.Z, contact, exposed, p.Z, level, int(solid));
        return true;
    }

    // Keep the entrances clear. The places nearest the six couriers use
    // landmarks in the yard's own axes, including the two old fence lines.
    void gardens()
    {
        auto plant = [&](int site, Kind kind, double x, double y, double yaw, double scale, double sink) {
            address = site;
            bool home = site == 6;
            FRotator bearing =
                home ? FRotator(0., valley.door.porch.heading, .0) : valley.homes.posts[site].facing;
            V centre = home ? valley.door.porch.base : valley.route[site].pos;
            if (!litter[site])
                litter[site] = MakeUnique<Workshop::Site>(valley, centre, bearing.Yaw, site);
            V at = centre + bearing.RotateVector(V(x, y, 0.));
            if (!set(kind, at, FMath::DegreesToRadians(bearing.Yaw + yaw), V(scale), sink, false) && inspect)
                UE_LOG(LogTemp, Display, TEXT("Skipped woodland at %d %s %.2f %.2f"), site, specimens[kind].name,
                       x, y);
        };
        // Bellflower's windfall runs along the garden fence beyond the wheel tracks.
        plant(0, Snag, -11.76, 12.58, -39., .913, .041);
        plant(0, Hollow, -9.876, 12.842, 13., 1.194, .068);
        plant(0, Fern, -10.613, 11.948, -57., 1.089, .031);
        plant(0, Fern, -10.336, 11.824, 14., .628, .046);
        plant(0, Fern, -8.726, 12.681, -5., .811, .054);
        plant(0, Cushion, -11.215, 12.184, -15., 1.21, .152);
        plant(0, Cushion, -10.771, 12.412, 67., .89, .229);
        plant(0, Cushion, -8.74, 12.548, 14., 1.353, .131);
        plant(0, FellMoss, -13.329, 5.109, 112., .66, .174);
        plant(0, BrookBed, -13.693, 4.432, -65., .511, .269);
        // River rock on the apron of the boathouse.
        plant(1, FellMoss, -5.692, 10.98, 18., 1.06, .149);
        plant(1, BrookBed, -6.52, 10.722, -67., .88, .186);
        plant(1, Cushion, -5.861, 10.386, 4., 1.14, .215);
        plant(1, Gneiss, -10.62, 14.14, 6., 1.358, .184);
        plant(1, Schist, -13.521, 14.3, -168., .822, .168);
        // Fir Hollow has a sheltered corner between the log pile and the fence.
        plant(2, Snag, -10.954, 12.604, 158., 1.11, .048);
        plant(2, Cushion, -11.304, 13.211, 21., 1.238, .174);
        plant(2, Cushion, -10.885, 11.91, 114., .75, .105);
        plant(2, NursePine, -7.322, 15.504, -186., 1.164, .052);
        plant(2, FellMoss, -5.018, 15.705, 34., .771, .106);
        // Bare rock persists in the two gardens exposed to sea spray.
        plant(3, Schist, -9.753, -14.512, 113., .859, .294);
        plant(3, Skerry, -8.372, -15.212, -9., 1.153, .141);
        plant(3, BrookBed, -10.091, -12.723, 102., .996, .128);
        plant(4, Gneiss, -3.158, -13.488, -14., .733, .216);
        plant(4, FellMoss, -4.32, -13.615, -38., .604, .158);
        plant(4, Cushion, -3.59, -12.991, 29., 1.142, .129);
        plant(4, BrookBed, -2.49, -12.836, 168., .819, .153);
        plant(4, BrookBed, -11.812, 6.373, -57., .734, .215);
        // A low flake of bedrock shows through the snow at Snowcap.
        // Low evergreen branches shelter the berries just outside
        // the line of the runners. Leave room to retrieve the sledge.
        plant(5, SnowBreak, -16.784, 7.43, 53., .81, .093);
        plant(5, StonePine, -9.872, 7.767, 42., 1.119, .078);
        plant(5, StonePine, -17.653, 9.482, -21., .855, .101);
        plant(5, StonePine, -14.798, -10.224, -92., 1.177, .11);
        plant(5, WinterRose, -6.58, 4.55, -37., .921, .058);
        plant(5, WinterRose, -6.609, 4.127, 17., .625, .08);
        plant(5, WinterRose, -6.304, 4.838, -131., .761, .071);
        plant(5, WinterRose, -8.951, 5.652, 21., .838, .063);
        plant(5, WinterRose, -9.389, 5.777, -121., .736, .084);
        plant(5, WinterRose, -11.732, 2.913, 174., .941, .061);
        plant(5, WinterRose, -12.113, 2.786, -1., .63, .13);
        plant(5, WinterRose, -11.996, -3.962, -67., .873, .129);
        plant(5, WinterRose, -12.217, -4.385, 52., 1.036, .093);
        plant(5, WinterRose, -15.631, 6.776, 14., .926, .078);
        plant(5, WinterRose, -16.12, 6.222, 143., .759, .066);
        plant(5, Icecap, -8.056, 10.839, 161., .608, .386);
        plant(5, Gneiss, -9.987, 11.824, -22., .733, .129);
        plant(5, Snag, -8.455, -9.337, 37., .988, .061);
        // The lee of the cottage, visible when leaving the balcony.
        plant(6, NursePine, 10.231, -7.431, -22., 1.283, .046);
        plant(6, Snag, 7.551, -6.34, -68., 1.188, .058);
        plant(6, Cushion, 8.32, -6.172, 93., 1.47, .147);
        plant(6, FellMoss, 10.82, -7.041, 178., .955, .161);
        plant(6, Torrent, 15.63, 10.76, 58., 1.481, .217);
        plant(6, Gneiss, 13.88, 8.535, -27., 1.18, .153);
        plant(6, Cushion, 13.114, 7.629, 15., 1.317, .206);
        // Small clusters on the shaded seats of stumps, away from foot traffic.
        plant(0, Bonnets, -11.565, 11.981, -56., 1.146, .133);
        plant(0, Pinecone, -10.859, 12.147, 87., .926, .078);
        plant(0, Pinecone, -9.13, 12.485, -16., 1.046, .117);
        plant(0, Bonnets, -8.73, 12.475, 109., .88, .151);
        plant(0, Birch, -13.81, 7.186, 83., .915, .083);
        plant(1, Riven, -10.21, 12.682, 9., .78, .219);
        plant(1, Bonnets, -5.492, 10.434, -22., .703, .095);
        plant(1, Birch, -7.776, 11.454, 9., .87, .073);
        plant(1, Fern, -6.179, 11.411, 144., .821, .054);
        plant(1, Fern, -5.518, 11.686, 34., .981, .037);
        plant(1, Windthrow, -7.577, 13.993, -142., .82, .118);
        plant(2, Fern, -10.473, 12.164, -47., .882, .072);
        plant(2, Fern, -11.746, 12.701, -126., .97, .048);
        plant(2, Bonnets, -11.474, 12.272, -91., 1.097, .147);
        plant(2, Bonnets, -11.352, 12.041, 118., .641, .101);
        plant(2, Pinecone, -11.785, 13.131, 42., 1.016, .137);
        plant(2, Pinecone, -10.487, 12.066, 6., 1.194, .071);
        plant(2, Splitwood, -10.093, 8.76, 84., 1.367, .053);
        plant(2, Bolts, -11.847, -11.118, 13., .983, .055);
        plant(2, Spire, -14.569, 17.695, -15., .867, .06);
        plant(3, Riven, -8.641, -13.944, -9., 1.109, .148);
        plant(3, Bolts, -5.556, -10.534, -15., 1.076, .04);
        plant(3, Fern, -5.312, -11.064, -42., .857, .068);
        plant(3, Splitwood, -7.997, -8.123, 102., 1.146, .051);
        plant(4, Driftwood, -5.789, -15.404, 3., .99, .084);
        plant(5, Riven, -7.87, 10.072, -20., 1.186, .231);
        plant(5, Icecap, -17.32, 20.371, 151., 1.324, .284);
        plant(6, Bonnets, 8.189, -6.001, 39., 1.087, .123);
        plant(6, Pinecone, 8.561, -5.959, 58., 1.203, .139);
        plant(6, Riven, 13.903, 7.278, 155., .963, .195);
        plant(6, Windthrow, 11.489, 9.897, -38., 1.092, .146);
        plant(6, Fern, 8.315, -5.947, 51., 1.037, .058);
        plant(6, Fern, 8.741, -6.297, 7., .663, .041);
        plant(6, Fern, 11.692, 9.282, -44., .958, .052);
        // Loose scree at the ends of the wall. Small alpine violets
        // settle into pockets of damp soil where the stones meet.
        plant(1, Marble, -6.061, 10.152, -19., .384, .275);
        plant(0, Marble, -13.065, 4.714, 73., .331, .207);
        plant(0, Cyclamen, -10.893, 11.712, 109., 1.21, .198);
        plant(0, Cyclamen, -10.998, 11.909, -8., .764, .197);
        plant(0, Cyclamen, -9.519, 12.064, -51., 1.08, .147);
        plant(1, Cyclamen, -5.323, 10.191, 135., .912, .151);
        plant(2, Cyclamen, -10.61, 11.798, -147., 1.034, .209);
        plant(2, Cyclamen, -10.197, 11.93, 68., 1.193, .157);
        plant(3, Wash, -10.674, -7.274, 29., .817, .348);
        plant(3, Wash, -7.016, -15.26, -15., .749, .283);
        plant(3, BrookBed, -10.274, -6.777, 19., .662, .219);
        plant(4, Wash, -4.294, -15.572, 41., .836, .148);
        plant(4, Wash, -12.244, 6.367, -63., 1.242, .237);
        plant(6, Cyclamen, 8.019, -5.733, -19., 1.253, .19);
        plant(6, Cyclamen, 8.419, -5.592, -100., .914, .145);
        FRandomStream mortar(112347);
        FRandomStream quarry(943172);
        constexpr Kind work[] = {Stacked, Coping, Fieldwall};
        int last = -1;
        for (const auto &bay : valley.courses)
        {
            address = bay.address;
            const V run = bay.right - bay.left;
            const V mid = (bay.left + bay.right) * .5;
            const V side = (Z ^ run).GetSafeNormal();
            const double angle = atan2(run.Y, run.X);
            // Match the span of the course to the incline. Alternate
            // the rough rubble, smooth cobbles and upright coping.
            last = (last + quarry.RandRange(1, 2)) % 3;
            const Kind bayStone = work[last];
            const double length = (run.Size() + .072) / specimens[bayStone].span;
            V proportions(length, mortar.FRandRange(1., 1.147),
                          mortar.FRandRange(1.044, 1.231) * (.764 / specimens[bayStone].height));
            const bool laid = set(bayStone, mid, angle + (mortar.FRand() > .5 ? UE_PI : .0), proportions,
                                  mortar.FRandRange(.104, .167), false);
            if (!laid && inspect)
                UE_LOG(LogTemp, Display, TEXT("Missing wall at %d"), address);
            if (mortar.FRand() > .626f)
                continue;
            V edge = mid + run * mortar.FRandRange(-.369, .369) + side * (mortar.FRand() < .5 ? .295 : -.295);
            if (mortar.FRand() < .38f)
                set(Riven, edge, angle + mortar.FRandRange(-.31, .31), V(mortar.FRandRange(.312, .586)), .302,
                    false);
            else
                set(Cushion, edge, angle + mortar.FRandRange(-.57, .57), V(mortar.FRandRange(.646, 1.136)), .169,
                    false);
            if (mortar.FRand() < .591f)
                set(Cyclamen, edge + run * .138, angle + 1.27, V(mortar.FRandRange(.784, 1.29)), .139, false);
        }
        valley.courses.Empty();
        for (auto &garden : litter)
            if (garden && !garden->g.i.IsEmpty())
                garden->build();
        address = -1;
    }

    void treeline()
    {
        // Independent streams protect the existing forests and flight route.
        // Favour the margins of the woods, where sun reaches the deadwood.
        FRandomStream dice(6417503);
        auto f = [&](double a, double b) { return double(dice.FRandRange(a, b)); };
        for (int i = 0; i < 16700; ++i)
        {
            double x = f(-1610., 1339.), y = f(-1050., 1200.);
            const auto &sample = valley.biome(x, y);
            double strength = sample.Forest / 255.;
            if (sample.Path > 45 || strength < .177 || sample.Stone > 129 || strength < f(.037, .946))
                continue;
            V p = valley.groundAt(x, y);
            if (p.Z > 427. || p.Z < valley.water(x, y) + .226 || !clearing(p, 2.5))
                continue;
            double angle = noise(x, y, 102.) * 2.9 + f(-.867, .87);
            if (dice.FRand() < .5f)
                angle += UE_PI;
            const double size = f(.53, 1.19);
            double toss = dice.FRand();
            Kind k = toss < .328 ? NursePine : toss < .601 ? Snag : toss < .875 ? FellMoss : Gneiss;
            FRandomStream shade(5221 + i * 17);
            if (k == NursePine && shade.FRand() < .326f)
                k = Hollow;
            if (k == Snag && shade.FRand() < .227f)
                k = Windthrow;
            V scale(f(.91, 1.091), f(.867, 1.125), f(.83, 1.18));
            scale *= size;
            if (!set(k, p, angle, scale,
                     k == NursePine || k == Snag || k == Hollow ? f(.025, .087) : f(.083, .271)))
                continue;
            V run = flat(angle);
            V side = Z ^ run;
            const double length = specimens[k].span * scale.X, width = specimens[k].depth * scale.Y;
            FRandomStream carpet(5154161 + i * 97);
            double bank = carpet.FRand() > .5 ? 1. : -1.;
            if (k == NursePine && carpet.FRand() < .416)
                set(Snag, p - run * (length * .5 + size * .701) + side * carpet.FRandRange(-.16, .53), angle + 1.,
                    V(.925 * size), .057);
            // Ferns gather on the cool side of the log. A daughter
            // rosette beside a large plant breaks the repeated silhouette.
            if (p.Z < 293. && strength + shade.FRand() > .776)
            {
                V edge = p - side * (bank * width * .528) + run * length * shade.FRandRange(-.362, .343);
                double reach = shade.FRandRange(.626, 1.226);
                if (set(Fern, edge, angle + shade.FRandRange(-2.42, 2.37), V(reach), .052, false) &&
                    shade.FRand() < .544f)
                    set(Fern, edge + run * (.407 * reach) - side * (.157 * bank), angle + 2.21, V(.621 * reach),
                        .047, false);
            }
            if (p.Z < 239. && cos(i * 5.813) > .679)
            {
                const V root = p + side * (bank * width * .584) - run * (length * .158);
                if (set(Cyclamen, root, angle + 1.81, V(1.127), .134, false) && sin(i * 2.852) > .236)
                    set(Cyclamen, root + run * .293 + side * .141, angle - .43, V(.728), .117, false);
            }
            int count = carpet.RandRange(0, 3);
            for (int j = 0; j < count; ++j)
            {
                double along = carpet.FRandRange(-.51, .49);
                V pad = p + run * (along * length) + side * (bank * width * carpet.FRandRange(.383, .588));
                set(Cushion, pad, angle + carpet.FRandRange(-1.4, 1.4), V(carpet.FRandRange(.626, 1.389)),
                    carpet.FRandRange(.105, .247), false);
            }
        }
    }

    void ledges()
    {
        FRandomStream rock(709723);
        auto f = [&](double a, double b) { return double(rock.FRandRange(a, b)); };
        for (int i = 0; i < 9200; ++i)
        {
            double x = f(-1533., 1534.), y = f(-1235., 1209.);
            const auto &colour = valley.biome(x, y);
            if (colour.Path > 41 || colour.Forest > 185)
                continue;
            V p = valley.groundAt(x, y);
            if (p.Z < 33. || p.Z > 527. || (colour.Stone < 59 && p.Z < 267. && f(.0, 1.) < .899))
                continue;
            if (noise(x, y, 84.) + f(-.267, .213) < -.209)
                continue;
            double band = .712 + .714 * noise(x, y, 261.) + f(-.351, .36);
            Kind kind = rock.FRand() > .492 ? Schist : Gneiss;
            double size = f(.58, 1.734);
            V scale(size * f(.916, 1.18), size * f(.77, 1.274), size * f(.687, 1.183));
            if (!set(kind, p, band, scale, f(.139, .329)))
                continue;
            // The foot of a weathered outcrop breaks down into smaller pieces.
            FRandomStream chips(15443 + 483 * i);
            const double side = chips.FRand() > .5 ? 1. : -1.;
            V end = p + flat(band) * (side * scale.X * specimens[kind].span * .553);
            if (chips.FRand() < .633f)
                set(Gneiss, end, band + chips.FRandRange(.437, 1.39), V(size * chips.FRandRange(.284, .553)),
                    chips.FRandRange(.136, .314));
        }
    }

    // The same wind breaks trees along a whole slope. A few bleached
    // birches interrupt the heavier conifers. Their damp sides shelter
    // little families of mushrooms and cones trapped against the roots.
    void breaks()
    {
        FRandomStream chance(915163);
        auto r = [&](double low, double high) { return double(chance.FRandRange(low, high)); };
        for (int i = 0; i < 11173; ++i)
        {
            double x = r(-1530., 1442.), y = r(-1132., 1157.);
            const auto &land = valley.biome(x, y);
            if (land.Path > 28 || land.Forest < 57 || land.Stone > 121 || land.Forest < r(45., 246.))
                continue;
            V p = valley.groundAt(x, y);
            if (!clearing(p, 3.) || p.Z < valley.water(x, y) + .481 || p.Z > 452.)
                continue;
            double yaw = noise(x, y, 184.) * 2.68 + r(-.71, .71);
            bool upright = p.Z > 249. ? chance.FRand() < .71f : chance.FRand() < .117f;
            Kind k = upright ? Spire : Birch;
            double size = r(.59, 1.196);
            V scale(size * r(.832, 1.173), size * r(.86, 1.127), size * r(.827, 1.284));
            if (!set(k, p, yaw, scale, upright ? r(.024, .066) : r(.049, .137)))
                continue;
            V axis = flat(yaw);
            V side = (Z ^ axis) * (chance.FRand() > .5f ? 1. : -1.);
            V edge = p + side * scale.Y * (upright ? .695 : .231);
            if (chance.FRand() < .67f)
                set(Cushion, edge + axis * r(-.32, .32), yaw + r(-.91, 1.27), V(r(.741, 1.484)), .132, false);
            if (p.Z < 254. && chance.FRand() < .42f)
                set(Bonnets, edge + side * r(.038, .224) + axis * r(-.14, .517), r(-UE_PI, UE_PI),
                    V(r(.631, 1.175)), .097, false);
            if (chance.FRand() < .477f)
                set(Pinecone, edge + side * r(.077, .471) + axis * r(-.65, .131), r(-UE_PI, UE_PI),
                    V(r(.768, 1.281)), .079, false);
        }
    }
    // Follow a family of tilted beds along the shoulders of the mountains.
    // The highest rock exposes its face. Chips and plates run downhill.
    void scarps()
    {
        FRandomStream weathering(947381);
        auto f = [&](double lo, double hi) { return double(weathering.FRandRange(lo, hi)); };
        for (int i = 0; i < 2217; ++i)
        {
            double x = f(-1525., 1554.), y = f(-1100., 1266.);
            const auto &stone = valley.biome(x, y);
            if (stone.Path > 28 || stone.Forest > 142 || stone.Stone < 63)
                continue;
            V p = valley.groundAt(x, y);
            if (p.Z < 111. || p.Z > 664. || !clearing(p, 9.))
                continue;
            V down = valley.landNormal(x, y, 2.86).GetSafeNormal2D();
            double turn = .719 + .662 * noise(x, y, 275.) + f(-.26, .284);
            double size = f(.594, 1.426);
            V axis = flat(turn);
            V scale(size * f(.912, 1.353), size * f(.78, 1.21), size * f(.65, 1.344));
            if (!set(p.Z > 535. ? Icecap : Strata, p, turn, scale, f(.248, .427)))
                continue;
            V toe = p + down * (2.17 * size) + axis * f(-.47, 1.13);
            set(Schist, toe, turn + f(-.33, .41), V(size * f(.79, 1.266)), f(.24, .391));
            int n = weathering.RandRange(2, 6);
            for (int j = 0; j < n; ++j)
            {
                V piece = toe + axis * f(-3.26, 2.771) * size + down * f(.73, 3.37);
                set(Riven, piece, turn + f(-.78, .86), V(size * f(.491, 1.37)), f(.149, .314));
            }
        }
    }

    // Stone beds exposed by the cut up to Anja's house. Everything is
    // outside the treads. The old alder and its understory sit where the
    // slope is still damp, with taller plants in the two pockets of sun.
    void pierBeds()
    {
        FRandomStream seed(137819);
        auto f = [&](double a, double b) { return double(seed.FRandRange(a, b)); };
        auto ground = [&](Kind k, double x, double y, double angle, V scale, double sink) {
            const auto &s = specimens[k];
            double reach = .5 * (fabs(cos(angle)) * s.span * scale.X + fabs(sin(angle)) * s.depth * scale.Y);
            V base = valley.groundAt(138. + x, 206. + y);
            if (fabs(x) < 1.323 + reach ||
                V::DistSquared2D(base, valley.route[1].pos) < FMath::Square(16.2 + reach))
                return false;
            return set(k, base, angle, scale, sink, false);
        };
        ground(Rootbank, 4.404, 2.34, -.328, V(1.225, 1.307, 1.111), .162);
        ground(FellMoss, 3.332, 2.702, .541, V(1.414, 1.297, 1.178), .291);
        ground(Riven, 5.237, 1.982, -.16, V(.661), .248);
        ground(Quartzite, -4.553, .833, .326, V(.843, .695, .629), .346);
        ground(Moraine, -3.326, .47, .287, V(1.246, 1.12, 1.083), .232);
        ground(Birch, -6.048, 5.481, -.083, V(1.263, 1.084, 1.15), .18);
        ground(Snag, 8.803, 10.115, -.062, V(1.413, 1.39, 1.278), .202);
        // Vary the spacing and depth of the broken strata on each
        // side. Small stones and looser shingle gather at the toe.
        for (double side : {-1., 1.})
        {
            for (int cluster = 0; cluster < 8; ++cluster)
            {
                double x = side * f(3.207, 9.41);
                double y = f(1.87, 3.829) + cluster * 2.992 + .225 * x;
                double size = f(.621, 1.252);
                double yaw = f(-.273, .377) + .418;
                Kind piece = cluster % 3 == 1 ? Quartzite : cluster % 3 == 0 ? Schist : Gneiss;
                if (fabs(x) > 5.35 && cluster % 3 != 1 && cluster < 4)
                    piece = Fluting;
                V scale(size * f(1.004, 1.409), size * f(.646, 1.126), size * f(.531, .972));
                if (!ground(piece, x, y, yaw, scale, piece == Fluting ? .49 : .37))
                    ground(FellMoss, x, y, yaw, scale, .298);
                for (int j = 0; j < 7; j++)
                {
                    double local = f(.329, 1.012);
                    double offset = f(-1.791, 1.852);
                    double dx = x + cos(yaw) * offset;
                    double dy = y + sin(yaw) * offset - f(.34, 1.674);
                    ground(j % 3 == 0 ? Moraine : Riven, dx, dy, yaw + f(-.377, .342),
                           V(local, local * f(.757, 1.11), local * f(.535, 1.2)), f(.151, .394));
                    ground(j % 2 ? BogMoss : Fern, dx + f(-.49, .42), dy + f(-.41, .16), f(-UE_PI, UE_PI),
                           V(f(.57, 1.267)), f(.083, .212));
                }
            }
            // Moss follows each stringer out of the spray. Break up
            // the green with pink spires and little alpine rosettes.
            for (int j = 0; j < 47; j++)
            {
                double y = f(.423, 26.1) + (side > 0 ? 1.064 : .0);
                double x = side * (f(1.581, 2.587) + smooth(.51, 1., cos(y * .86)) * .77);
                double turn = f(-UE_PI, UE_PI);
                ground(j % 4 == 0 ? Moraine : BogMoss, x, y, turn, V(f(.317, .819)), .213);
                int count = seed.RandRange(1, 5);
                Kind flower = y < 5.1 || (side < 0 && y > 13.6 && y < 18.9) ? Willowherb : Saxifrage;
                for (int i = 0; i < count; i++)
                {
                    double size = f(.541, 1.241);
                    Kind k = i == 1 && j % 2 == 0 ? Fern : flower;
                    ground(k, x + side * f(-.23, .799), y + f(-.707, .593), f(-UE_PI, UE_PI), V(size),
                           k == Willowherb  ? .083
                           : k == Saxifrage ? .27
                                            : .143);
                }
            }
        }
    }

    void crevices()
    {
        // The ridges run roughly parallel to the sedimentary layers
        // farther down the valley. Scatter the light chalk faces in
        // little groups. Give each group a separate fan of rubble.
        FRandomStream limestone(561329);
        auto f = [&](double a, double b) { return double(limestone.FRandRange(a, b)); };
        for (int i = 0; i < 3637; i++)
        {
            double x = f(-1418., 1276.), y = f(-1088., 1178.);
            auto p = valley.groundAt(x, y);
            const auto &sample = valley.biome(x, y);
            if (sample.Stone < 71 || sample.Path > 26 || sample.Forest > 107 || p.Z < 131. || p.Z > 547. ||
                !clearing(p, 10.))
                continue;
            double seam = .627 + .73 * noise(x, y, 216.) + f(-.22, .114);
            double size = f(.74, 1.96);
            V along = flat(seam);
            V face = valley.landNormal(x, y, 2.68).GetSafeNormal2D();
            double turn = (face | (Z ^ along)) > .0 ? seam : seam + UE_PI;
            if (!set(Fluting, p, turn, V(size * f(.922, 1.341), size * f(.612, 1.24), size * f(.735, 1.372)),
                     f(.327, .518)))
                continue;
            int n = limestone.RandRange(3, 7);
            for (int j = 0; j < n; j++)
            {
                V piece = p + face * f(1.36, 4.815) * size + along * f(-2.39, 2.6) * size;
                double fragment = size * f(.324, .913);
                if (!set(Moraine, piece, seam + f(-.57, .47), V(fragment, fragment, fragment * f(.72, 1.09)),
                         f(.12, .336)))
                    continue;
                if (piece.Z < 439. && j % 3 == 1)
                    for (int k = 0; k < 4; k++)
                        set(Saxifrage, piece + face * f(.31, .761) * fragment + along * f(-.617, .472),
                            f(-UE_PI, UE_PI), V(f(.69, 1.266)), f(.091, .203));
            }
        }
        // Shelter low plants beneath the washed-out root plates. Place
        // them in gaps in the existing woodland, away from open paths.
        for (int i = 0; i < 4451; i++)
        {
            V p = valley.groundAt(f(-1279., 1361.), f(-831., 954.));
            const auto &sample = valley.biome(p.X, p.Y);
            if (sample.Forest < 64 || sample.Path > 33 || sample.Stone > 105 || p.Z > 396. || !clearing(p, 5.))
                continue;
            double turn = f(-UE_PI, UE_PI);
            double size = f(.733, 1.531);
            if (!set(Rootbank, p, turn, V(size * f(.864, 1.19), size * f(.861, 1.16), size), f(.101, .224)))
                continue;
            for (int j = 0; j < 4; j++)
            {
                V off = flat(turn + j * 1.59 + f(-.352, .283)) * size * f(.491, 1.17);
                set(BogMoss, p + off, turn + f(-1.57, 1.57), V(f(.52, 1.326)), f(.083, .271));
                if (sample.Forest < 116 && j == 1)
                    set(Willowherb, p + off * 1.234, turn, V(f(.713, 1.097)), .089);
            }
        }
    }

    void brooks()
    {
        FRandomStream flow(5021251);
        FRandomStream flood(17215);
        auto f = [&](double a, double b) { return double(flow.FRandRange(a, b)); };
        // March across each bank rather than choosing a constant offset
        // from the centreline. The bed widens and splits around islands.
        for (int feeder = 0; feeder < 2; ++feeder)
            for (double s = feeder ? 27. : -1520.; s < (feeder ? 753. : 980.); s += f(1.86, 6.73))
            {
                V axis = feeder ? Y : X;
                V across = Z ^ axis;
                V stem = feeder ? V(tributary(s), s, 0.) : V(s, river(s), 0.);
                if (valley.water(stem.X, stem.Y) < 3.)
                    continue;
                for (double side : {-1., 1.})
                {
                    if (flow.FRand() < .221f)
                        continue;
                    V centre = stem;
                    bool bank = false;
                    double lip = f(.014, .318);
                    for (int j = 1; j < 123; ++j)
                    {
                        centre = stem + across * (side * j * .516);
                        if (valley.height(centre.X, centre.Y) - valley.water(centre.X, centre.Y) > lip)
                        {
                            bank = j >= 4;
                            break;
                        }
                    }
                    if (!bank || !clearing(centre, 2.))
                        continue;
                    if (flood.FRand() < .196f)
                    {
                        double arc = (feeder ? UE_HALF_PI : .0) + flood.FRandRange(-.772, .772) +
                                     (flood.FRand() < .5f ? UE_PI : .0);
                        set(Driftwood, centre + across * side * flood.FRandRange(.13, .98), arc,
                            V(flood.FRandRange(.636, 1.161)), .078);
                    }
                    int count = flow.RandRange(2, 6);
                    double turn = (feeder ? UE_HALF_PI : .0) + f(-.96, .96);
                    for (int j = 0; j < count; ++j)
                    {
                        V p = centre + axis * f(-1.7, 1.69) + across * (side * f(-1.231, .543));
                        double size = f(.571, 1.376);
                        Kind k = j == 0 && flow.FRand() < .691f ? FellMoss : BrookBed;
                        if (k == FellMoss && flood.FRand() < .413f)
                            k = Torrent;
                        else if (k == BrookBed && flood.FRand() < .216f)
                        {
                            k = Skerry;
                            size *= .731;
                        }
                        set(k, p, turn + f(-.756, .772), V(size * f(.814, 1.241), size, size * f(.765, 1.204)),
                            f(.12, .244));
                    }
                }
            }
    }

    // Use the same grounded rim that the flight solver sees in Stone.cpp.
    // The ray sections through the baked meshes give us a repeatable depth
    // even if a glacial chip balances on a fairly sharp edge of the terrain.
    void banks()
    {
        FRandomStream cuts(382713);
        FString report;
        if (inspect)
            report = TEXT("kind,x,y,z,radius,width,rise,ground,level,burial,seat,crown,slope\n");
        for (const auto &block : valley.waterworn)
        {
            const V a = block.GetLocation();
            const V extent = block.GetScale3D();
            const double hx = extent.X, hy = extent.Y, h = extent.Z;
            const double level = valley.water(a.X, a.Y);
            const double floor = valley.height(a.X, a.Y);
            const double luck = cuts.FRand();
            const bool coastal = level < .9 && a.Z < 12.;
            const bool stream = !coastal && a.Z < level + 6.3;
            // Little islands of related mineral settle together. Mix in
            // occasional dark wet stone on the landward side of the strand.
            const double bed = noise(a.X, a.Y, 13.3) * .226;
            Kind k = Quartzite;
            if (a.Z > 536. + 17. * bed)
                k = (hx > .389 && luck < .86 + bed) ? Icecap : Gneiss;
            else if (coastal)
                k = a.Z < .876 && luck < .137 && h < .793 * hx ? Wash
                    : luck < .576 + bed                        ? Skerry
                    : luck < .813 + bed                        ? Torrent
                                                               : Quartzite;
            else if (stream && luck > .346 && luck < .517 && h < .814 * hx)
                k = Marble;
            else if (stream)
                k = luck < .47 + bed                   ? Torrent
                    : luck < .698 + bed                ? Skerry
                    : a.Z > level + .08 && luck > .843 ? FellMoss
                                                       : Quartzite;
            else if (luck < .275 + bed)
                k = Gneiss;
            else if (luck > .824 + bed && hy < .678 * hx)
                k = Riven;
            const auto &shape = specimens[k];
            FQuat rotation = block.GetRotation();
            if (cuts.FRand() < .5f)
                rotation = rotation * FQuat(Z, UE_PI);
            const V normal = rotation.GetAxisZ();
            const V scale(hx * 1.985 / shape.span, hy * 1.969 / shape.depth, h * 1.216 / shape.height);
            // The rim's anchor follows the recessed cliff surface, which
            // can differ from the height field. Do not raise an embedded
            // block above its flight proxy to meet the unrecessed terrain.
            const V foot = a - normal * (.221 * h);
            double plane[45], crown = -1.e8;
            int count = 0;
            for (int i = 0; i < shape.count; ++i)
            {
                const Pin &pin = shape.pins[i];
                V low = foot + rotation.RotateVector(V(pin.x, pin.y, pin.base) * scale);
                plane[count++] = valley.height(low.X, low.Y) - low.Z;
                V top = rotation.RotateVector(V(pin.x, pin.y, pin.top) * scale);
                crown = FMath::Max(crown, top.Z);
            }
            Algo::Sort(MakeArrayView(plane, count));
            const double contact = plane[count - 1 - count / 6];
            const double seat = FMath::Max(0., .054 * h - contact);
            V ground = foot - Z * seat;
            stands[k].Emplace(rotation, ground * 100., scale);
            if (h > .154 && ground.Z + crown > FMath::Max(floor, level))
                underside(ground, rotation.GetAxisX().GetSafeNormal2D(), hx * .872, hy * .913);
            if (inspect)
                report += FString::Printf(
                    TEXT("%s,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.5f,%.4f,%.4f,%.4f\n"), shape.name, a.X,
                    a.Y, ground.Z, hx, hy, h, floor, level, contact + seat, seat, crown, normal.Z);
        }
        FString dest;
        if (inspect && FParse::Value(FCommandLine::Get(), TEXT("ProofDir="), dest) && !dest.IsEmpty())
            FFileHelper::SaveStringToFile(report, *(dest / TEXT("waterworn.csv")),
                                          FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
        valley.waterworn.Empty();
    }

    // Drift from spring high water is caught lengthwise in the contour
    // just above the wet sand. The stranded log traps finer pieces of shale.
    void tideline()
    {
        FRandomStream tide(179033);
        auto f = [&](double a, double b) { return double(tide.FRandRange(a, b)); };
        for (int i = 0; i < 24498; ++i)
        {
            const double x = f(664., 1526.), y = f(-968., 985.);
            const V p = valley.groundAt(x, y);
            if (p.Z < .155 || p.Z > 1.672 || valley.water(x, y) > .001 || valley.biome(x, y).Path > 34)
                continue;
            V crest = Z ^ valley.landNormal(x, y, 2.174);
            if (crest.SizeSquared() < .005)
                continue;
            double turn = atan2(crest.Y, crest.X) + f(-.48, .48) + (tide.FRand() < .5f ? UE_PI : .0);
            const double size = f(.548, 1.327);
            if (!set(Driftwood, p, turn, V(size * f(.8, 1.22), size, size), f(.064, .172)))
                continue;
            V axis = flat(turn), side = Z ^ axis;
            if (tide.FRand() < .641f)
                set(p.Z < 1.15 && (i % 5) < 3 ? Wash : Skerry,
                    p + axis * size * f(-.972, .97) + side * size * f(.339, .609), turn + f(-.67, .73),
                    V(size * f(.164, .491)), f(.24, .392), false);
        }
    }

    // Silt collects in slow inside bends. Follow the actual shoreline
    // even at braided islands and along the reservoir, where an offset
    // from the middle of the channel can miss either margin entirely.
    void waterGarden()
    {
        FRandomStream stream(3021757);
        auto f = [&](double a, double b) { return double(stream.FRandRange(a, b)); };
        auto level = [&](V point) { return valley.height(point.X, point.Y) - valley.water(point.X, point.Y); };
        auto cluster = [&](V p, V inward) {
            const double water = valley.water(p.X, p.Y);
            if (water < 3. || water > 480. || !clearing(p, 2.))
                return;
            V perpendicular(-inward.Y, inward.X, 0.);
            double yaw = atan2(perpendicular.Y, perpendicular.X);
            const double drop = level(p + inward * .769) - level(p - inward * .769);
            if (drop < .022 || drop > 1.64)
                return;
            double pocket = sin(.071 * p.X - .039 * p.Y) + .61 * sin(.125 * p.Y + .26 * p.X);
            const double size = f(.815, 1.179);
            int bars = stream.RandRange(1, 3);
            for (int i = 0; i < bars; ++i)
            {
                V at = p + perpendicular * (i == 0 ? .0 : f(-1.13, 1.13)) + inward * f(.016, .454);
                double scale = size * f(.549, 1.182);
                if (fabs(level(at)) > .567)
                    continue;
                set(Gravel, at, yaw + f(-.718, .718) + (i % 2 ? UE_PI : .0),
                    V(scale * f(.769, 1.22), scale * f(.626, .944), scale * f(.939, 1.451)), f(.17, .378));
            }
            // Leave some bars open. The tallest blooms keep their
            // feet at the waterline, broad leaves sit a step inland.
            if (pocket < -.638 || drop > 1.162)
                return;
            Kind group = pocket > .735 ? Flag : pocket > .131 ? Caltha : Butterbur;
            double dense = group == Butterbur ? .712 : .384;
            double radius = dense * f(.789, 1.199);
            int roots = (group == Butterbur ? stream.RandRange(2, 4) : stream.RandRange(3, 7));
            double phase = f(-UE_PI, UE_PI);
            for (int j = 0; j < roots; ++j)
            {
                const double angle = phase + 2.399963 * j;
                const double r = radius * sqrt(double(j));
                const Kind kind = j && group != Caltha && f(.0, 1.) < .284 ? Caltha : group;
                const double toBank = kind == Butterbur ? .811 : kind == Caltha ? .417 : .238;
                const V at = p + perpendicular * (r * sin(angle)) + inward * (toBank + r * cos(angle) * .564);
                const double height = level(at);
                if (height < (kind == Flag ? -.077 : -.012) || height > (kind == Flag ? .298 : .886))
                    continue;
                const double a = size * f(.659, 1.169);
                set(kind, at, f(-UE_PI, UE_PI), V(a, a * f(.811, 1.137), a * f(.91, 1.179)), f(.07, .125));
            }
        };

        // Cross a single terrain triangle edge at a time. One march
        // along X and one along Y catch the tightest tributary bends.
        for (bool feeder : {false, true})
        {
            const V across = feeder ? X : Y;
            const double first = feeder ? 47. : -1540.;
            const double last = feeder ? 864. : 1056.;
            for (double s = first; s < last; s += f(1.137, 3.393))
            {
                V stem = feeder ? V(tributary(s), s, .0) : V(s, river(s), .0);
                const double reach = feeder ? 121. : 91.;
                V a = stem - across * reach;
                double lo = level(a);
                for (double t = -reach + 2.; t <= reach; t += 2.)
                {
                    V b = stem + across * t;
                    double hi = level(b);
                    if ((lo > .0) != (hi > .0))
                    {
                        V p = FMath::Lerp(a, b, lo / (lo - hi));
                        V normal(level(p + X * .396) - level(p - X * .396),
                                 level(p + Y * .396) - level(p - Y * .396), .0);
                        normal = normal.GetSafeNormal(1.e-12, hi > lo ? across : -across);
                        if (fabs(normal | across) > .283)
                            cluster(p, normal);
                    }
                    a = b;
                    lo = hi;
                }
            }
        }
    }

    void winterBanks()
    {
        // Timberline. The crowns follow the prevailing wind. Smaller
        // plants survive in the lee, each thicket with a separate gap.
        address = -1;
        FRandomStream alpine(1109361);
        auto f = [&](double a, double b) { return double(alpine.FRandRange(a, b)); };
        V summit = valley.route[5].pos;
        for (int i = 0; i < 1479; ++i)
        {
            V at = summit + flat(f(.0, UE_TWO_PI)) * f(26., 361.);
            if (at.Y < -1115. || !clearing(at, 7.))
                continue;
            V p = valley.groundAt(at.X, at.Y);
            if (p.Z < 608. || valley.biome(at.X, at.Y).Path > 24)
                continue;
            double turn = .454 + .883 * noise(at.X, at.Y, 97.) + f(-.45, .45);
            double size = f(.497, 1.238) * FMath::Lerp(1., .66, smooth(665., 770., p.Z));
            const bool fallen = alpine.RandRange(0, 10) == 0;
            if (!set(fallen ? SnowBreak : StonePine, p, turn + (fallen ? 1.61 : .0),
                     V(size * f(.791, 1.183), size, size * f(.804, 1.077)), f(.074, .148)))
                continue;
            V lee = p + flat(turn) * (size * (fallen ? 1.021 : 1.354));
            if (alpine.FRand() < .454)
            {
                int n = alpine.RandRange(1, 4);
                for (int j = 0; j < n; ++j)
                    set(WinterRose, lee + flat(turn + 1.51) * (.465 * (j - 1) + f(-.11, .11)), f(-UE_PI, UE_PI),
                        V(f(.505, 1.113)), .074);
            }
            else if (!fallen && size > .818)
                set(StonePine, lee + flat(turn + f(-1.01, 1.01)) * f(.86, 1.768), turn - .291,
                    V(size * f(.423, .781)), .126);
        }
    }

    void furnish(UTexture2D *heights)
    {
        stands[Sawcut] = MoveTemp(valley.cordwood);
        const int range[] = {343, 421, 237, 148, 152, 79,  113, 171, 61,  364, 615, 127, 52,  284, 164,
                             167, 312, 340, 234, 193, 648, 179, 223, 98,  142, 67,  291, 291, 291, 138,
                             91,  67,  127, 112, 223, 583, 62,  87,  109, 231, 322, 102, 214};
        static_assert(UE_ARRAY_COUNT(range) == Count);
        const bool refresh = !FParse::Param(FCommandLine::Get(), TEXT("NoGlade")) &&
                             !FParse::Param(FCommandLine::Get(), TEXT("SimOnly"));
        valley.inspectMaps = inspect && FParse::Param(FCommandLine::Get(), TEXT("MipReport"));
        valley.forestMaps.SetNum(Count);
        FString inventory;
        if (inspect)
            inventory = TEXT("kind,count,x,y,z,maps\n");
        int total = 0;
        for (int i = 0; i < Count; ++i)
        {
            const auto *name = specimens[i].name;
            auto *mesh = LoadObject<UStaticMesh>(
                nullptr, *FString::Printf(TEXT("/Game/Woodland/SM_%s.SM_%s"), name, name));
            if (!mesh)
            {
                UE_LOG(LogTemp, Error, TEXT("Missing woodland piece %s"), name);
                continue;
            }
            auto *batch = valley.instances(mesh, true, range[i]);
            if (i == Fern || i == Cyclamen || i == Butterbur || i == Flag || i == Caltha || i == Saxifrage ||
                i == Willowherb || i == WinterRose || i == StonePine)
            {
                UMaterialInstanceDynamic *sway = valley.dynamic(*FString::Printf(TEXT("Grove_%s"), name));
                batch->SetMaterial(0, sway);
                valley.lowLeaves.Add(sway);
            }
            if (i == Gneiss || i == Schist || i == FellMoss || i == BrookBed || i == Riven || i == Skerry ||
                i == Torrent || i == Quartzite || i == Driftwood || i == Wash || i == Marble || i == Strata ||
                i == Gravel)
            {
                auto *stone = valley.dynamic(*FString::Printf(TEXT("Grove_%s"), name));
                stone->SetTextureParameterValue(TEXT("ChannelHeight"), heights);
                batch->SetMaterial(0, stone);
            }
            batch->AddInstances(stands[i], false, true, false);
            if (refresh)
            {
                auto &pool = valley.riverShoes.FindOrAdd(FName(name));
                const auto &s = specimens[i];
                for (const auto &instance : stands[i])
                {
                    const V p = instance.GetLocation() * .01;
                    const double reach = (V(s.span, s.depth, s.height) * instance.GetScale3D()).GetMax();
                    if (fabs(p.Z - valley.water(p.X, p.Y)) < reach * 1.31 + .37)
                        pool.Add(instance);
                }
                TArray<UTexture *> maps;
                batch->GetUsedTextures(maps, EMaterialQualityLevel::High);
                for (UTexture *map : maps)
                {
                    if (auto *tex = Cast<UTexture2D>(map))
                        if (tex->GetOutermost()->GetName().StartsWith(TEXT("/Game/Woodland/")))
                            valley.forestMaps[i].AddUnique(tex);
                }
                for (const FTransform &instance : stands[i])
                    valley.forestTiles.FindOrAdd(forestCell(instance.GetLocation() * .01)) |= (uint64(1) << i);
                if (valley.inspectMaps)
                    UE_LOG(LogTemp, Display, TEXT("Forest maps %s %d"), name, valley.forestMaps[i].Num());
            }
            total += stands[i].Num();
            if (inspect)
            {
                const V size = mesh->GetBounds().BoxExtent * .02;
                inventory.Appendf(TEXT("%s,%d,%.4f,%.4f,%.4f,%d\n"), name, stands[i].Num(), size.X, size.Y,
                                  size.Z, refresh ? valley.forestMaps[i].Num() : -1);
                UE_LOG(LogTemp, Display, TEXT("Woodland %s %d, bounds %s"), name, stands[i].Num(),
                       *mesh->GetBounds().BoxExtent.ToString());
            }
        }
        FString dest;
        if (inspect && FParse::Value(FCommandLine::Get(), TEXT("ProofDir="), dest) && !dest.IsEmpty())
        {
            FFileHelper::SaveStringToFile(evidence, *(dest / TEXT("woodland.csv")),
                                          FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
            FFileHelper::SaveStringToFile(inventory, *(dest / TEXT("woodland_load.csv")),
                                          FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
        }
        UE_LOG(LogTemp, Display, TEXT("Woodland planted %d instances"), total);
    }
};
} // namespace Spring::Woodland

namespace Spring
{
void oldGrowth(FValley &v)
{
    // Sample the stream itself even on a stone tilted into the bank.
    // The existing depth map contains the bed, not the free surface.
    // Keep the 25 mm units and the grid centres from the terrain data.
    constexpr int width = Terrain::Width;
    TArray64<uint8> bytes;
    bytes.SetNumUninitialized(width * width * sizeof(uint16));
    const auto *source = reinterpret_cast<const Sample *>(v.data.GetData());
    auto *dest = reinterpret_cast<uint16 *>(bytes.GetData());
    for (int i = 0; i < width * width; ++i)
        dest[i] = source[i].Surface;
    auto *heights = UTexture2D::CreateTransient(width, width, PF_G16, NAME_None, bytes);
    heights->SRGB = false;
    heights->AddressX = heights->AddressY = TA_Clamp;
    heights->Filter = TF_Bilinear;
    heights->NeverStream = true;
    heights->UpdateResource();
    auto *ground = CastChecked<UMaterialInstanceDynamic>(v.material(TEXT("Ground")));
    ground->SetTextureParameterValue(TEXT("ChannelHeight"), heights);
    if (FParse::Param(FCommandLine::Get(), TEXT("NoWoodland")))
        return;
    Woodland::Forest woodland(v);
    woodland.gardens();
    woodland.treeline();
    woodland.ledges();
    woodland.brooks();
    woodland.breaks();
    woodland.scarps();
    woodland.tideline();
    woodland.banks();
    woodland.waterGarden();
    woodland.pierBeds();
    woodland.crevices();
    woodland.winterBanks();
    woodland.furnish(heights);
}
} // namespace Spring

// The same log may be seen meters from a cottage and far across the
// valley in a single draw. Ask for its full set of maps before the camera
// arrives. Using a short lease lets the normal streamer retire them again
// after a pass, without scanning every tree or pinning every texture.
void FValley::approachGlade()
{
    using namespace Spring::Woodland;
    const double now = FPlatformTime::Seconds();
    const V lens = cam->GetActorLocation() * .01;
    const bool request = now >= glanceAt || V::DistSquared(lens, previousGlade) > FMath::Square(17.);
    if (!request && (!inspectMaps || frame % 5 != 0))
        return;
    const auto area = [&](V p, int radius) {
        if (p.Z - height(p.X, p.Y) > 133.)
            return uint64(0);
        const FIntPoint tile = forestCell(p);
        uint64 flags = 0;
        for (int y = -radius; y <= radius; ++y)
            for (int x = -radius; x <= radius; ++x)
                if (const uint64 *bits = forestTiles.Find(tile + FIntPoint(x, y)))
                    flags |= *bits;
        return flags;
    };
    uint64 local = area(lens, 1), wanted = local;
    if (request)
    {
        previousGlade = lens;
        glanceAt = now + .56;
        const V lead = velocity.GetClampedToMaxSize(78.) * .782;
        if (lead.SizeSquared() > 121.)
        {
            wanted |= area(lens + lead * .5, 1);
            wanted |= area(lens + lead, 1);
        }
    }
    int bytes = 0;
    FString coverage;
    int watched = 0, ready = 0;
    for (int i = 0; i < Count; ++i)
    {
        const bool nearby = (wanted & (uint64(1) << i)) != 0;
        if (!nearby && !inspectMaps)
            continue;
        int missing = 0;
        for (auto *map : forestMaps[i])
        {
            if (request && nearby)
                map->SetForceMipLevelsToBeResident(1.96f);
            if (inspectMaps)
            {
                const int held = map->GetNumResidentMips();
                if (held > 0)
                    bytes += map->CalcTextureMemorySize(held);
                missing = FMath::Max(missing, held > 0 ? map->GetNumMips() - held : 1);
            }
        }
        if (inspectMaps && (local & (uint64(1) << i)))
        {
            coverage.Appendf(TEXT(" %s=%d"), specimens[i].name, missing);
            ++watched;
            ready += missing == 0;
        }
    }
    if (inspectMaps && !proof.IsEmpty())
    {
        const FString row = FString::Printf(TEXT("%s%d,%d,%d,%d,%s\n"),
                                            frame == 1 ? TEXT("frame,mib,near,full,missing\n") : TEXT(""), frame,
                                            bytes / 1048576, watched, ready, *coverage);
        FFileHelper::SaveStringToFile(row, *(proof / TEXT("woodland_levels.csv")),
                                      FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(),
                                      frame == 1 ? 0 : FILEWRITE_Append);
    }
}

namespace Workshop
{
bool stackTimber(Site &site, V start, double length)
{
    if (FParse::Param(FCommandLine::Get(), TEXT("NoWoodland")))
        return false;
    auto &vale = site.world;
    const auto &shape = Woodland::specimens[Woodland::Sawcut];
    V far = site.ground(start + X * length);
    const V mid = (start + far) * .5;
    V along = (far - start).GetSafeNormal();
    const V up = along ^ Y;
    const FQuat frame = site.orientation.Quaternion() * FQuat::FindBetweenNormals(X, along);
    FRandomStream woodlot(site.address * 11719 + FMath::RoundToInt(510. * length));
    auto f = [&](double low, double high) { return double(woodlot.FRandRange(low, high)); };
    auto log = [&](V center, FQuat turn, double span, double radius) {
        // Each imported log has its pivot under the bark. Roll about the
        // heartwood instead, so that changing which knots show on the
        // outside of the stack cannot move the contacts off their seats.
        const FQuat rot = turn * FQuat(X, f(-UE_PI, UE_PI));
        V scale(span / shape.span, 2.045 * radius / shape.depth, 2.036 * radius / shape.height);
        vale.cordwood.Emplace(rot, (site.at(center) - rot.GetAxisZ() * radius * 1.018) * 100., scale);
    };
    struct Round
    {
        double across, height, radius;
    };
    Round row[9] = {};
    double run = 0.;
    for (auto &trunk : row)
    {
        trunk.radius = f(.146, .178);
        trunk.across = run + trunk.radius;
        run += 2. * trunk.radius - .004;
    }
    for (auto &trunk : row)
    {
        trunk.across -= run * .5;
        V center = mid + Y * trunk.across;
        // A level bed rests on the high point beneath each end and
        // accommodates a small difference in grade across the pile.
        double support = -.3;
        for (double t : {-.43, -.24, .0, .243, .43})
        {
            V below = center + along * (t * length);
            support = FMath::Max(support, site.ground(below).Z - below.Z);
        }
        trunk.height = trunk.radius + support - .029;
    }
    TimberCourse topLayer[5] = {};
    int count = 9;
    for (int j = 0; j < 5; ++j)
    {
        // Nest each new trunk between its two neighbours. Use both
        // radii instead of translating identical rows by a fixed step.
        if (j > 0)
        {
            --count;
            for (int k = 0; k < count; ++k)
            {
                Round a = row[k], b = row[k + 1];
                double r = f(.142, .174);
                double y = b.across - a.across, z = b.height - a.height;
                double d = sqrt(y * y + z * z);
                double ra = a.radius + r - .009, rb = b.radius + r - .009;
                double t = .5 * (d + (ra * ra - rb * rb) / d);
                double h = sqrt(FMath::Max(.0, ra * ra - t * t));
                row[k] = {a.across + (y * t - z * h) / d, a.height + (z * t + y * h) / d, r};
            }
        }
        for (int k = 0; k < count; ++k)
        {
            const auto &trunk = row[k];
            double nearEnd = f(-.287, .083), farEnd = length + f(-.114, .136);
            if (j == 4 && k == count - 1 && woodlot.FRand() < .69f && site.address != 5)
                continue;
            V center = mid + Y * trunk.across + up * trunk.height + along * ((nearEnd + farEnd - length) * .5);
            FQuat turn = woodlot.FRand() < .5f ? frame : frame * FQuat(Z, UE_PI);
            log(center, turn, farEnd - nearEnd, trunk.radius);
            if (j == 4)
                topLayer[k] = {center, trunk.radius, center.X - (farEnd - nearEnd) * .5 * along.X,
                               center.X + (farEnd - nearEnd) * .5 * along.X};
        }
    }
    // Slight outward splay from the weight of the pile.
    for (double t : {.334, length - .326})
        for (double s : {-1., 1.})
        {
            double h = f(1.684, 1.93), radius = f(.074, .096);
            V base = site.ground(start + X * t + Y * (s * (run * .5 + radius * .82)));
            FQuat turn = site.orientation.Quaternion() *
                         FQuat::FindBetweenNormals(X, (Z + Y * (s * f(.014, .049))).GetSafeNormal());
            log(base + Z * (h * .5 - .212), turn, h, radius);
        }
    if (site.address == 5)
        snowOnTimber(site, topLayer, along);
    else
        Workshop::woodlot(site, start, length, run);
    return true;
}
} // namespace Workshop
