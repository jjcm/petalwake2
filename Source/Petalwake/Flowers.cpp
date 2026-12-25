#include "Valley.h"
#include "Windflowers.h"
#include "Grasses.h"
#include "Fell.h"
#include "Async/ParallelFor.h"
#include "Engine/Texture2D.h"
#include "RHI.h"

using namespace Spring;
namespace
{
using namespace Wildflower;
constexpr int Tile = FValley::PlotExtent, GrassKinds = 4, Species = GrassKinds + Wildflower::Count;
constexpr int GrassRadius = 3, Radius = 7, FlowerReach = 124;

// A clump contracts around its own roots long before the renderer can
// drop it. The near carpet, main grasses and flowers need separate fades.
void fadeRange(UInstancedStaticMeshComponent *group, int k)
{
    const int start = k == 3 ? 16 : 28;
    const int end = k == 3 ? 30 : k < GrassKinds ? 54 : FlowerReach;
    group->SetCullDistances(start * 100, end * 100);
}

// A 2 m colour field stays put when individual blossoms are culled. Draw
// colours from the same seed distributions as the foreground and pass
// density separately, so a winding trail can cut cleanly through a colony.
void bloomField(FValley &valley)
{
    constexpr int W = Snowbed::Side, H = Snowbed::Side;
    TArray64<uint8> bytes;
    bytes.SetNumZeroed(W * H * 4);
    auto *pixel = reinterpret_cast<FColor *>(bytes.GetData());
    C colors[Count];
    for (int j = 0; j < Count; j++)
        colors[j] = dye(seed[j].pigment);
    for (int j = 0; j < H; j++)
        for (int k = 0; k < W; k++)
        {
            double x = 2. * k - 2304, y = 2. * j - 2048;
            const auto &ground = valley.grid(int(x), int(y));
            double h = ground.Bed * .025 - 96;
            auto &site = valley.snowbed.pixel(k, j);
            if (site.R > 29)
            {
                C soil = site.ReinterpretAsLinear();
                AlpineColony patch(x, y, soil);
                C petals = C::Black;
                for (double s : {.072, .294, .557, .746, .913})
                    petals += colors[patch.species(s)] * .2;
                double cover = sat(patch.bloom * (.382 + .252 * soil.R));
                pixel[j * W + k] = tint(petals, .878, cover).ToFColor(false);
                continue;
            }
            if (ground.Stone >= 159 || h < ground.Surface * .025 + .093 || h > 567)
                continue;
            double headland = windflowers(x, y, h, ground);
            double density = FMath::Max(ground.Meadow / 255., headland);
            if (density < .049)
                continue;
            Colony patch(x, y, headland);
            C flower = C::Black;
            for (double s : {.072, .294, .557, .746, .913})
                flower += colors[patch.species(s, ground.Forest / 255.)] * .2;
            double light =
                valley.treeShade[(int(y) + Terrain::Limit) / 2 * Terrain::Width + (int(x) + Terrain::Limit) / 2] /
                255.;
            double cover = sat(density + .186 * patch.spot - .392 * light);
            double amount = cover * (.46 + .498 * headland);
            pixel[j * W + k] = tint(flower, .93, amount).ToFColor(false);
        }
    auto *colours = UTexture2D::CreateTransient(W, H, PF_B8G8R8A8, NAME_None, bytes);
    colours->SRGB = false;
    colours->AddressX = colours->AddressY = TA_Clamp;
    colours->Filter = TF_Bilinear;
    colours->NeverStream = true;
    colours->UpdateResource();
    auto *earth = CastChecked<UMaterialInstanceDynamic>(valley.material(TEXT("Ground")));
    earth->SetTextureParameterValue(TEXT("Blossoms"), colours);
    auto *beds = UTexture2D::CreateTransient(W, H, PF_B8G8R8A8, NAME_None, valley.snowbed.cells);
    beds->SRGB = false;
    beds->AddressX = beds->AddressY = TA_Clamp;
    beds->Filter = TF_Bilinear;
    beds->NeverStream = true;
    beds->UpdateResource();
    earth->SetTextureParameterValue(TEXT("Meltbeds"), beds);
}

void foliageBlade(Geo &g, V root, V tip, V offset, C bottom, C top, double width, int lod)
{
    V d = (tip - root).GetSafeNormal(), side = (d ^ offset).GetSafeNormal();
    if (side.IsNearlyZero())
        side = Y;
    V left = side * width;
    V norm = (offset.GetSafeNormal() * .44 + Z).GetSafeNormal();
    int n = g.add(root - left, bottom, norm);
    g.add(root + left, bottom, norm);
    if (!lod)
    {
        V m = (tip + root) * .5 + offset;
        C middle = blend(bottom, top, .53);
        g.add(m + left * .77, middle, norm);
        g.add(m - left * .77, middle, norm);
        g.add(tip, top, norm);
        g.quad(n, n + 1, n + 2, n + 3);
        g.tri(n + 3, n + 2, n + 4);
    }
    else
    {
        g.add(tip, top, norm);
        g.tri(n, n + 1, n + 2);
    }
}

void simpleHead(Geo &g, V o, V axis, const Floret &s, int lod, double fraction)
{
    V u, v;
    axis.FindBestAxisVectors(u, v);
    v = axis ^ u;
    double rad = s.radius * fraction;
    C pigment = dye(s.pigment), heart = dye(s.heart);
    if (lod >= 4)
    {
        distantHead(g, o, axis, s, fraction);
        return;
    }
    if (lod >= 2)
    {
        int count = lod == 2 ? 9 : 6;
        int m = g.add(o, blend(heart, pigment, .39), axis);
        for (int j = 0; j < count; j++)
        {
            double phi = UE_TWO_PI * j / count;
            g.add(o + (u * cos(phi) + v * sin(phi)) * rad + axis * (s.fold * fraction), tint(pigment, 1.13),
                  axis);
            g.tri(m, m + j + 1, m + 1 + (j + 1) % count);
        }
        return;
    }
    for (int j = 0; j < s.count; j++)
    {
        double phi = UE_TWO_PI * j / s.count + .051 * cos(j * 13.);
        V d = u * cos(phi) + v * sin(phi), across = axis ^ d;
        double w = rad * FMath::Min(.71, 3.31 / s.count);
        double cup = s.fold * (1. + .21 * sin(2.63 * j)) * fraction;
        C root = blend(pigment, heart, .42);
        V start = o + d * rad * .105, mid = o + d * rad * .662 + axis * cup * .59;
        V end = o + d * rad * (1 + .087 * cos(j * 2.41)) + axis * cup;
        V n = (axis - d * (.49 * cup / rad)).GetSafeNormal();
        C lip = tint(pigment, 1.14 - .21 * FMath::Abs(cos(j * 1.3)));
        int m = g.add(start, root, axis);
        g.add(mid - across * w, pigment, (n - across * .19).GetSafeNormal());
        g.add(mid + across * w, pigment, (n + across * .19).GetSafeNormal());
        g.add(end, lip, n);
        g.quad(m, m + 1, m + 3, m + 2);
    }
    int m = g.add(o + axis * (rad * .197), tint(heart, 1.17), axis);
    int count = 6;
    for (int j = 0; j < count; j++)
    {
        double phi = UE_TWO_PI * j / count;
        V d = u * cos(phi) + v * sin(phi);
        g.add(o + d * rad * .299 + axis * .009, tint(heart, .77), (axis + d * .64).GetSafeNormal());
        g.tri(m, m + 1 + j, m + 1 + (j + 1) % count);
    }
}

void flowers(Geo &g, int kind, int quality)
{
    if (kind >= Crocus)
    {
        upland(g, kind, quality);
        return;
    }
    const Floret &s = seed[kind];
    const int lod = FMath::Max(0, quality - 1);
    FRandomStream r(41761 + kind * 68);
    const int stems = kind == Lupine ? 1 : kind == Buttercup ? 4 : kind == Edelweiss ? 2 : 3;
    C leaf = dye(kind == Poppy ? 0x859c45 : kind == Edelweiss ? 0x91aa71 : 0x80a342);
    C shade = dye(kind == Lupine ? 0x295729 : 0x425d23);
    for (int j = 0; j < stems; j++)
    {
        V dir = flat(j * 2.4 + kind);
        V root = dir * (j ? .091 : .03);
        double tall = s.high * (1. - j * .081);
        V end = root + Z * tall + dir * (j ? .104 : .044);
        V normal = (Z + dir * r.FRandRange(.35, .77)).GetSafeNormal();
        V mid = (root + end) * .5 + dir * .018;
        if (lod < 3)
        {
            V side = (Z ^ dir) * (lod ? .008 : kind == Lupine ? .006 : .0036);
            for (int t = 0; t < (lod == 0 ? 2 : 1); t++)
            {
                V across = t ? dir * .004 : side;
                int m = g.add(root - across, tint(shade, .54, 0));
                g.add(root + across, tint(shade, .54, 0));
                g.add(mid + across, tint(leaf, .76, .5));
                g.add(mid - across, tint(leaf, .76, .5));
                g.add(end + across * .57, leaf);
                g.add(end - across * .57, leaf);
                g.quad(m, m + 1, m + 2, m + 3);
                g.quad(m + 3, m + 2, m + 4, m + 5);
            }
            if (lod < 2)
                for (int k = 0; k < (lod ? 2 : 5); k++)
                {
                    const double f = .18 + .193 * k;
                    V o = FMath::Lerp(root, mid, f), u = flat(k * 2.44 + j);
                    if (lod)
                        foliageBlade(g, o, o + u * .136 + Z * .047, Z * .052, tint(shade, .93, f * .5),
                                     tint(leaf, .97, f * .5 + .3), .025, lod);
                    else if (kind == Lupine)
                    {
                        V branch = o + u * .102 + Z * .093;
                        foliageBlade(g, o, branch, Z * .01, tint(shade, .93, f * .5),
                                     tint(leaf, .97, f * .5 + .124), .004, 0);
                        for (int b = -2; b <= 2; b++)
                            lance(g, branch, flat(k * 2.44 + b * 1.047), shade, leaf, kind, 1.23 - k * .061,
                                  f * .5 + .124, 1);
                    }
                    else
                        lance(g, o, u, shade, leaf, kind, 1.149 - k * .081 + .06 * sin(j * 4.3), f * .5, quality);
                }
        }
        if (kind == Lupine)
        {
            const int n = lod < 2 ? 17 : 9;
            for (int h = 0; h < n; h++)
            {
                double f = double(h) / n;
                V d = flat(h * 2.39996);
                V node = FMath::Lerp(end, mid, .563 * (1. - f));
                V tip = node + d * .024;
                V axis = (Z * .74 + d).GetSafeNormal();
                if (quality <= 0)
                {
                    int first = g.p.Num();
                    g.tube(node, tip, .003, .002, leaf, 4);
                    lupine(g, tip, d, f, quality < 0);
                    for (int vertex = first; vertex < g.p.Num(); vertex++)
                        g.c[vertex].A = .7185f + .2815f * f;
                }
                else
                    simpleHead(g, tip, axis, s, FMath::Max(1, lod), 1. - f * .47);
            }
            continue;
        }
        if (kind == Harebell)
        {
            V apex = end;
            end += dir * .053 - Z * .033;
            normal = (dir - Z * (.69 + j * .315)).GetSafeNormal();
            if (lod < 2)
            {
                V crook = apex + dir * .025 + Z * .004;
                g.tube(apex, crook, .0026, .0024, leaf, 4);
                g.tube(crook, end, .0024, .0019, leaf, 4);
            }
        }
        if (lod == 0)
        {
            calyx(g, end, normal, s.radius, leaf);
            corolla(g, end, normal, kind, 1., quality);
        }
        else
            simpleHead(g, end, normal, s, lod, 1.);
    }
}
} // namespace

void FValley::nursery()
{
    windowGardens();
    bloomField(*this);
    bloomWake.plant(*this);
    // The previous and current frames share a texture. Alternate its two
    // halves so Metal only needs a single small region upload each tick.
    bentStems = UTexture2D::CreateTransient(Downwash::Side, 2 * Downwash::Side, PF_B8G8R8A8);
    bentStems->SRGB = false;
    bentStems->AddressX = bentStems->AddressY = TA_Clamp;
    bentStems->Filter = TF_Bilinear;
    bentStems->NeverStream = true;
    bentStems->UpdateResource();
    for (auto *plantsInWind : {flowerWind, grassWind})
        plantsInWind->SetTextureParameterValue(TEXT("BentStems"), bentStems);
    for (int k = 0; k < Species; k++)
    {
        TArray<Geo> lods;
        bool grass = k < GrassKinds;
        lods.SetNum(grass ? (k == 3 ? 3 : 4) : 7);
        for (int l = 0; l < lods.Num(); l++)
            if (grass)
                Pasture::grass(lods[l], k, l);
            else
                flowers(lods[l], k - GrassKinds, l - 1);
        TArray<float> sizes;
        if (k == 3)
            sizes = {1, .102f, .056f};
        else if (grass)
            sizes = {1, .077f, .046f, .022f};
        else
            sizes = {1, .307f, .133f, .078f, .034f, .019f, .012f};
        auto *mesh = prototype(lods, sizes, grass ? TEXT("Verdure") : TEXT("Breeze"));
        // Registered components keep the transient prototypes alive even when
        // the player starts at sea or returns from an extended high flight.
        plants.Add(instances(mesh, false, 0));
    }
}

// Plants on the sea arch have no height-map address. Sow by triangle
// area on the actual ledges, favouring sunny cracks above the spray line.
void FValley::seedLedges(const Geo &stone)
{
    FRandomStream r(871113);
    TArray<FTransform> pieces[Species];
    for (int k = 0; k < stone.i.Num(); k += 3)
    {
        int i = stone.i[k], j = stone.i[k + 1], l = stone.i[k + 2];
        V a = stone.p[i] * .01;
        if (a.Z < 4. || stone.n[i].Z < .38 || stone.uv[i].X > .515)
            continue;
        V u = stone.p[j] * .01 - a, v = stone.p[l] * .01 - a;
        V area = v ^ u;
        if (area.Z < .00001 || area.Z < .456 * area.Length())
            continue;
        double exposure = smooth(4., 22., a.Z) * smooth(.511, .116, stone.uv[i].X);
        double clump = noise(a.X, a.Y, 3.41) + .418 * noise(a.X, a.Y, 9.63);
        double probability =
            area.Z * 1.98 * smooth(.42, .831, stone.n[i].Z) * exposure * smooth(-.312, .283, clump + .06);
        int count = int(probability + r.FRand());
        for (int t = 0; t < count; ++t)
        {
            double f = sqrt(r.FRand()), g = r.FRand();
            V p = a + f * (u * (1. - g) + v * g);
            V n = (stone.n[i] * (1. - f) + f * (stone.n[j] * (1. - g) + stone.n[l] * g)).GetSafeNormal();
            if (n.Z < .476)
                continue;
            bool bloom = r.FRand() < .21 * smooth(.58, .85, n.Z);
            int kind = clump < .07 ? Daisy : clump < .39 ? Anemone : Buttercup;
            int type = bloom ? GrassKinds + kind : (clump < .33 ? 0 : 2);
            double width = r.FRandRange(.68, 1.26);
            double tall = r.FRandRange(.55, 1.09) * (.66 + .37 * exposure);
            V up = FMath::Lerp(Z, n, bloom ? .346 : .82).GetSafeNormal();
            FQuat rot = FQuat::FindBetweenNormals(Z, up) * FQuat(Z, UE_TWO_PI * r.FRand());
            pieces[type].Emplace(rot, (p - .042 * up) * 100., V(width, width, tall));
            if (bloom)
            {
                FIntPoint id(FMath::FloorToInt(p.X / Tile), FMath::FloorToInt(p.Y / Tile));
                bloomWake.ledges.FindOrAdd(id).Emplace(pieces[type].Last(), kind);
            }
        }
    }
    int tufts = 0, blooms = 0;
    for (int k = 0; k < Species; k++)
        if (!pieces[k].IsEmpty())
        {
            (k < GrassKinds ? tufts : blooms) += pieces[k].Num();
            auto *group = instances(plants[k]->GetStaticMesh(), k >= GrassKinds, 0);
            fadeRange(group, k);
            group->AddInstances(pieces[k], false, true, false);
        }
    UE_LOG(LogTemp, Display, TEXT("Sea arch ledges: %d tussocks and %d flower clusters"), tufts, blooms);
}

// A distant plot needs only its blossoms. The first time we approach
// it, add the grasses without disturbing the flowers or their wind phase.
struct FValley::FSeedBatch
{
    FIntPoint id;
    bool grass, addGrassOnly;
    TArray<FTransform> pieces[Species];
};

void FValley::gatherSeeds(FSeedBatch &batch) const
{
    const auto id = batch.id;
    const bool grass = batch.grass, addGrassOnly = batch.addGrassOnly;
    auto &pieces = batch.pieces;
    FRandomStream r(15009 + GetTypeHash(id));
    bool cape = Tile * id.X > 463 && Tile * id.X < 1110 && Tile * id.Y > 64 && Tile * id.Y < 570;
    // The original seed stream interleaves layers. Skip unused tails
    // only, so positions agree whether the layers are planted together
    // or on separate frames.
    const int count = cape ? (grass ? 3260 : 2890) : (addGrassOnly ? 1280 : 2060);
    for (int i = 0; i < count; i++)
    {
        double x = Tile * (id.X + r.FRand()), y = Tile * (id.Y + r.FRand());
        auto &s = biome(x, y);
        if (s.Stone > 147 || r.FRand() < s.Path / 255.f)
            continue;
        double z = height(x, y), surface = water(x, y);
        if (z < surface + .12 || z > 753)
            continue;
        if (z > 326. && snowbed.sample(x, y).R > (.056 + r.FRand()) * .632)
            continue;
        double shoulderBloom = cape ? windflowers(x, y, z, s) : 0.;
        if (i >= 2060 && (shoulderBloom < .08 || r.FRand() > shoulderBloom))
            continue;
        const double alpine = smooth(435., 595., z), snow = smooth(578., 753., z);
        if (alpine > 0. && (r.FRand() < snow || landNormal(x, y).Z < .75))
            continue;
        double patch = noise(x, y, 7.) + .47 * noise(x, y, 2.7);
        double bloom = FMath::Lerp(s.Meadow / 255., .364 * (1. - s.Stone / 171.), alpine);
        bloom = FMath::Max(bloom, shoulderBloom * .957);
        double bush = s.Forest / 255.;
        bool blossom = i >= 1280 && i < 2890;
        int type = 0;
        if (blossom)
        {
            if (r.FRand() > bloom * 1.08 + patch * .37 - .056)
                continue;
            Colony colony(x, y, shoulderBloom);
            int flower = colony.species(r.FRand(), bush);
            if (r.FRand() < .21 - .166 * shoulderBloom)
                flower = r.RandRange(0, 6);
            if (alpine > 0. && r.FRand() < alpine)
                flower = colony.spot < -.16 ? Harebell : colony.spot > .23 ? Buttercup : Edelweiss;
            type = GrassKinds + flower;
        }
        else
        {
            if (r.FRand() > .87 - .26 * bush + .17 * patch - .5 * s.Stone / 255. - alpine * .373)
                continue;
            type = patch + r.FRandRange(-.44, .44) + .14 * shoulderBloom > .31
                       ? 2
                       : (bush + r.FRand() > .61 + .41 * shoulderBloom ? 1 : 0);
        }
        double h = r.FRandRange(.69, 1.26) * (blossom ? 1.16 - .261 * alpine : .96 - .55 * alpine);
        double w = r.FRandRange(.77, 1.37) * (1. + .326 * shoulderBloom);
        h *= 1. + (blossom ? .072 : -.168) * shoulderBloom;
        FRotator orient(r.FRandRange(-7, 7), r.FRandRange(-180, 180), r.FRandRange(-8, 8));
        if ((blossom && addGrassOnly) || (!blossom && !grass))
            continue;
        // Align the base with the bank. Tall flowers retain a mild
        // geotropic bias while their roots stay inside the soil.
        V up = landNormal(x, y, .26);
        if (up.Z < (blossom ? .66 : .594))
            continue;
        double anchor = blossom ? .031 : .036;
        V a(x, y, z - anchor * h);
        V plane = FMath::Lerp(Z, up, blossom ? .346 : .896).GetSafeNormal();
        FQuat align = FQuat::FindBetweenNormals(Z, plane);
        pieces[type].Emplace(align * orient.Quaternion(), a * 100., V(w, w, h));
    }
    // A shorter, knitted layer fills the space around tall individual
    // plants. Stratification prevents persistent rows and large bald spots.
    // A separate stream leaves the flowering colonies unchanged.
    FRandomStream roots(23133 + GetTypeHash(id) * 27u);
    constexpr int cells = 26;
    for (int j = 0; grass && j < cells; j++)
        for (int i = 0; i < cells; i++)
        {
            double x = Tile * (id.X + (i + roots.FRandRange(.083, .917)) / cells);
            double y = Tile * (id.Y + (j + roots.FRandRange(.083, .917)) / cells);
            const auto &site = biome(x, y);
            if (site.Stone > 133 || site.Path >= roots.FRandRange(14., 215.))
                continue;
            double z = height(x, y);
            if (z < water(x, y) + .078 || z > 639)
                continue;
            if (z > 326. && snowbed.sample(x, y).R > (.056 + roots.FRand()) * .632)
                continue;
            V up = landNormal(x, y, .313);
            if (up.Z < .618)
                continue;
            double alpine = smooth(401., 627., z);
            if (roots.FRand() < alpine * .874 + .316 * site.Forest / 255.)
                continue;
            double size = roots.FRandRange(.88, 1.24);
            double tall = (1. - alpine * .602) * roots.FRandRange(.722, 1.273);
            FQuat align = FQuat::FindBetweenNormals(Z, up) * FQuat(Z, roots.FRand() * UE_TWO_PI);
            pieces[3].Emplace(align, V(x, y, z - .026 * tall) * 100., V(size, size, tall));
        }
    // Keep a separate seed stream so expanding the field up the ridges
    // has no effect on the lowland flight. Looking every 5 m in a tile is
    // enough to find narrow sheltered gullies beside an exposed face.
    bool viable = false;
    for (int j = 0; !viable && j < 5; ++j)
        for (int k = 0; k < 5; ++k)
        {
            C soil = snowbed.sample(Tile * id.X + 5 * k, Tile * id.Y + 5 * j);
            if (soil.R > .071f)
            {
                viable = true;
                break;
            }
        }
    if (viable)
    {
        FRandomStream winds(3174831 + GetTypeHash(id) * 131u);
        // 36x36 grass cells, 26x26 flowers and 22x22 basal clumps.
        // Offset the lattices with separate jitter to avoid recurring
        // rows when the courier banks and looks along the slope.
        for (int layer = 0; layer < (grass ? 3 : 2); ++layer)
        {
            int gridN = layer == 0 ? 36 : layer == 1 ? 26 : 22;
            for (int j = 0; j < gridN; ++j)
                for (int k = 0; k < gridN; ++k)
                {
                    double x = Tile * (id.X + (k + winds.FRand()) / gridN);
                    double y = Tile * (id.Y + (j + winds.FRand()) / gridN);
                    C soil = snowbed.sample(x, y);
                    if (soil.R < .074f)
                        continue;
                    double sward = smooth(.041, .79, soil.R);
                    if (winds.FRand() > sward + .11 || biome(x, y).Path > 127)
                        continue;
                    double z = height(x, y);
                    if (z <= water(x, y) + .11)
                        continue;
                    double bands = noise(x + 19., y - 51., 4.86);
                    int type = 3;
                    bool blossom = layer == 1;
                    if (blossom)
                    {
                        AlpineColony patch(x, y, soil);
                        if (winds.FRand() > patch.bloom)
                            continue;
                        int kind = patch.species(winds.FRand());
                        if (kind == Alpenrose && winds.FRand() > .72)
                            continue;
                        type = GrassKinds + kind;
                    }
                    else if (!layer)
                    {
                        if (winds.FRand() > sward + .067 + .304 * bands)
                            continue;
                        type = bands + .34 * (soil.B - soil.G) + .431 * winds.FRand() > .787 ? 2
                               : soil.G + .311 * bands + .17 * winds.FRand() > .484          ? 1
                                                                                             : 0;
                    }
                    V up = landNormal(x, y, .38);
                    if (up.Z < (blossom ? .723 : .636))
                        continue;
                    double heightScale = blossom      ? (type == GrassKinds + Buttercup ? .79 : 1.13)
                                         : layer == 2 ? .771
                                                      : .521;
                    double tall =
                        heightScale * winds.FRandRange(.757, 1.324) * (.838 + .209 * soil.B + .16 * bands);
                    double width = winds.FRandRange(.818, 1.393) * (blossom ? 1.123 : .988);
                    double azimuth = winds.FRand() * UE_TWO_PI;
                    if ((blossom && addGrassOnly) || (!blossom && !grass))
                        continue;
                    V out = FMath::Lerp(Z, up, blossom ? .576 : .926).GetSafeNormal();
                    FQuat orient = FQuat::FindBetweenNormals(Z, out) * FQuat(Z, azimuth);
                    V base(x, y, z - (blossom ? .034 : .031) * tall - .009);
                    pieces[type].Emplace(orient, base * 100., V(width, width, tall));
                }
        }
    }
    // The survey describes the steep, shaly cut at the jetty as rock.
    // Let low fescue, seed heads and a few sheltered stands of flowers
    // occupy its pockets. Keep this stream independent so that creating
    // the distant colonies before the grass gives identical results.
    if (id.X >= 5 && id.X <= 7 && id.Y >= 9 && id.Y <= 11)
    {
        FRandomStream edge(423776u + GetTypeHash(id));
        auto f = [&](double a, double b) { return double(edge.FRandRange(a, b)); };
        constexpr int clumps = 51;
        for (int i = 0; i < clumps; ++i)
            for (int j = 0; j < clumps; ++j)
            {
                double x = Tile * (id.X + (i + f(.04, .96)) / clumps);
                double y = Tile * (id.Y + (j + f(.04, .96)) / clumps);
                double dx = fabs(x - 138.);
                if (dx > 17.6 || dx < .958 || y > 228.68 || y < 198.8)
                    continue;
                const auto &earth = biome(x, y);
                if (earth.Stone < 76 || earth.Path > 18)
                    continue;
                double z = height(x, y);
                double bank = z - water(x, y);
                if (bank < .023)
                    continue;
                V up = landNormal(x, y, .19);
                if (up.Z < .523)
                    continue;
                double patch = noise(x, y, 1.713) + .681 * noise(x, y, 4.682);
                double cover = smooth(17.6, 8.75, dx) * smooth(228.68, 216., y) * smooth(78., 168., earth.Stone) *
                               smooth(.023, .52, bank) * (.643 + .418 * patch + .246 * smooth(3.891, 1.178, dx));
                if (f(.0, 1.) > cover)
                    continue;
                bool flower = f(.0, 1.) < .084 + .124 * patch && bank > .36 && dx > 1.53;
                int k = flower                ? GrassKinds + (patch > .28 ? Harebell : Buttercup)
                        : edge.FRand() < .334 ? 3
                                              : edge.RandRange(0, 2);
                double size = f(.681, 1.226);
                double high = f(.573, 1.114) * (.793 + .33 * sat(patch + .31));
                double turn = f(-UE_PI, UE_PI);
                if ((flower && addGrassOnly) || (!flower && !grass))
                    continue;
                V plane = FMath::Lerp(Z, up, flower ? .339 : .874).GetSafeNormal();
                FQuat angle = FQuat::FindBetweenNormals(Z, plane) * FQuat(Z, turn);
                pieces[k].Emplace(angle, V(x, y, z - .043 * high) * 100., V(size, size, high));
            }
    }
    // Flatten the survivors on compacted ground. The hand-planted
    // verge goes in afterwards so it can grow right up to an iron rim.
    if (homes.paving.soil.plots.Contains(id))
        for (int kind = 0; kind < Species; ++kind)
            pieces[kind].RemoveAllSwap(
                [&](FTransform &piece) { return !homes.paving.soil.grow(piece, kind >= GrassKinds); },
                EAllowShrinking::No);
    // Clip ordinary meadow scatter only inside a paved yard. Tufts rooted
    // in the scanned cracks share the meadow's distance, wake and regrowth.
    if (auto *between = homes.paving.tufts.Find(id))
    {
        for (auto &plantsHere : pieces)
            plantsHere.RemoveAllSwap(
                [&](const FTransform &p) { return homes.paving.lift(p.GetLocation() * .01) > .003; },
                EAllowShrinking::No);
        for (auto &plant : *between)
            if (plant.kind < GrassKinds ? grass : !addGrassOnly)
                pieces[plant.kind].Add(plant.place);
    }
    if (auto *buried = talus.Find(id))
        for (auto &plantsHere : pieces)
            plantsHere.RemoveAllSwap(
                [&](const FTransform &piece) {
                    V p = piece.GetLocation() * .01;
                    for (auto &foot : *buried)
                        if (foot.inside(p))
                            return true;
                    return false;
                },
                EAllowShrinking::No);
}

void FValley::plantSeeds(const FSeedBatch &batch)
{
    const auto id = batch.id;
    const auto &pieces = batch.pieces;
    auto &plot = batch.addGrassOnly ? fields.FindChecked(id) : fields.Add(id);
    if (!batch.addGrassOnly && !reservePlots.IsEmpty())
        plot = reservePlots.Pop(EAllowShrinking::No);
    plot.hasGrass = batch.grass;
    if (!batch.addGrassOnly)
        plot.buds.Reset();
    if (plot.groups.IsEmpty())
        plot.groups.SetNumZeroed(Species);
    for (int k = 0; k < (batch.addGrassOnly ? GrassKinds : Species); k++)
    {
        auto *&group = plot.groups[k];
        if (group && group->GetInstanceCount())
            group->ClearInstances();
        if (pieces[k].IsEmpty())
            continue;
        if (!group)
        {
            group = instances(plants[k]->GetStaticMesh(), k >= GrassKinds && plot.hasGrass, 0);
            fadeRange(group, k);
        }
        // PerInstanceRandom selects both the tint and the fade interval.
        // Reusing a component must not change either on the flight back.
        group->InstancingRandomSeed = int32(HashCombineFast(GetTypeHash(id), uint32(k + 1)) | 1u);
        group->AddInstances(pieces[k], false, true, false);
        if (k >= GrassKinds)
            for (const auto &stem : pieces[k])
                plot.buds.Emplace(stem, k - GrassKinds);
    }
    showPlot(plot);
}

// A headless timing study can isolate the three passes without changing
// placement, the draw distance, the ground shader or any simulation cost.
void FValley::showPlot(FMeadowPlot &plot)
{
    for (int k = 0; k < plot.groups.Num(); k++)
    {
        auto *group = plot.groups[k];
        if (!group || !group->GetInstanceCount())
            continue;
        bool flowersVisible = k >= GrassKinds;
        bool visible = (fieldLayers & (flowersVisible ? 2 : 1)) != 0;
        if (group->IsVisible() != visible)
            group->SetVisibility(visible);
        if (flowersVisible)
            group->SetCastShadow(plot.hasGrass && (fieldLayers & 4) != 0);
    }
}

void FValley::meadow()
{
    // The chase camera may be a full plot behind the broom. Centre
    // residency on the same eye that determines on-screen mesh size.
    V eye = cam->GetActorLocation() * .01;
    const FIntPoint middle(FMath::FloorToInt(eye.X / Tile), FMath::FloorToInt(eye.Y / Tile));
    const bool high = eye.Z - floorZ(eye.X, eye.Y) > (aboveField ? 197. : 212.);
    if (plotComplete && middle == fieldOrigin && high == aboveField)
        return;
    bool jump = frame <= 1 || aboveField || abs(middle.X - fieldOrigin.X) > GrassRadius ||
                abs(middle.Y - fieldOrigin.Y) > GrassRadius;
    fieldOrigin = middle;
    aboveField = high;
    for (auto it = fields.CreateIterator(); it; ++it)
    {
        auto diff = it.Key() - middle;
        if (high || abs(diff.X) > Radius || abs(diff.Y) > Radius || diff.SizeSquared() > 64)
        {
            for (auto *group : it.Value().groups)
                if (group)
                    group->SetVisibility(false);
            reservePlots.Add(MoveTemp(it.Value()));
            it.RemoveCurrent();
        }
    }
    plotComplete = true;
    if (high)
        return;
    int budget = jump ? 46 : settling > .05 ? 26 : 8;
    TArray<FSeedBatch, TInlineAllocator<8>> pending;
    for (int ring = 0; ring <= Radius && budget > 0; ring++)
        for (int a = -ring; a <= ring && budget > 0; a++)
            for (int b = -ring; b <= ring; b++)
            {
                if ((abs(a) != ring && abs(b) != ring) || a * a + b * b > 64)
                    continue;
                FIntPoint key = middle + FIntPoint(a, b);
                const bool grass = ring <= GrassRadius;
                auto *existing = fields.Find(key);
                if (existing && (!grass || existing->hasGrass))
                    continue;
                auto &batch = pending.AddDefaulted_GetRef();
                batch.id = key;
                batch.grass = grass;
                batch.addGrassOnly = existing != nullptr;
                budget -= grass ? 2 : 1;
                if (budget <= 0)
                    break;
            }
    plotComplete = budget > 0;
    // Only read the immutable surveys on workers. This joins before
    // touching any component, then publishes each plot in survey order.
    ParallelFor(pending.Num(), [&](int32 i) { gatherSeeds(pending[i]); }, EParallelForFlags::Unbalanced);
    for (const auto &batch : pending)
        plantSeeds(batch);
}

void FValley::pressGrass(V a, V b, double end, double dt)
{
    if (b.Z > 759. || V::DistSquared2D(a, b) < dt * dt)
        return;
    double land = height(b.X, b.Y);
    double elevation = b.Z - land;
    // Allow for the upper surface on a sea arch. The texture records the
    // vertical position too, so a pass under the roof leaves it intact.
    if (arch.nearby(b) && b.Z > 18. && arch.distance(b) < 6.5)
        elevation = FMath::Min(elevation, arch.distance(b));
    downwash.passAtHeight({a.X, a.Y, a.Z}, {b.X, b.Y, b.Z}, end, dt, elevation);
}

void FValley::gust(double dt)
{
    V oldGrid = bendGrid;
    bendGrid = V::ZeroVector;
    const V center = pos - velocity * .302;
    downwash.resolve({center.X, center.Y, pos.Z}, clock);
    if (downwash.active)
    {
        constexpr int n = Downwash::Side, bytes = n * n * sizeof(Downwash::Texel);
        static FUpdateTextureRegion2D rows[2] = {{0, 0, 0, 0, n, n}, {0, n, 0, 0, n, n}};
        uint8 *copy = static_cast<uint8 *>(FMemory::Malloc(bytes));
        FMemory::Memcpy(copy, downwash.frame.data(), bytes);
        bentStems->UpdateTextureRegions(0, 1, &rows[bendSlice], n * 4, 4, copy,
                                        [](uint8 *p, const FUpdateTextureRegion2D *) { FMemory::Free(p); });
        auto origin = downwash.origin;
        bendGrid = {origin.x, origin.y, (bendSlice ? -1. : 1.) * (origin.z + 128.)};
        bendSlice ^= 1;
    }
    V oldTrail = windTrail;
    windTrail += follow(3.1, dt) * (pos - windTrail);
    auto set = [](UMaterialInstanceDynamic *m, const TCHAR *name, V a) {
        m->SetVectorParameterValue(name, C(a.X, a.Y, a.Z));
    };
    for (auto *foliage : {flowerWind, grassWind})
    {
        set(foliage, TEXT("OldBendGrid"), oldGrid);
        set(foliage, TEXT("BendGrid"), bendGrid);
    }
    auto stream = [&](UMaterialInstanceDynamic *foliage) {
        set(foliage, TEXT("OldPassing"), pos - velocity * dt);
        set(foliage, TEXT("OldVelocity"), oldVelocity);
        set(foliage, TEXT("OldTrail"), oldTrail);
        set(foliage, TEXT("Passing"), pos);
        set(foliage, TEXT("Velocity"), velocity);
        set(foliage, TEXT("Trail"), windTrail);
    };
    stream(treeWind);
    stream(gardenWind);
    for (auto *leaves : lowLeaves)
        stream(leaves);
    oldVelocity = velocity;
}
