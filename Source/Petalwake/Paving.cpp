#include "Paving.h"
#include "Workshop.h"
#include "Wildflower.h"
#include "Misc/FileHelper.h"

namespace Workshop
{
namespace
{
struct Survey
{
    TArray<uint8> cells;
    Survey()
    {
        if (!FFileHelper::LoadFileToArray(cells, *(FPaths::ProjectContentDir() / TEXT("Valley/Court.pwv"))) ||
            cells.Num() != 256 * 256 * 3)
            UE_LOG(LogTemp, Fatal, TEXT("Missing cobble height and joint survey"));
    }
    double sample(UV coord, int channel) const
    {
        double u = coord.X * 256. - .5, v = coord.Y * 256. - .5;
        int x = FMath::FloorToInt(u), y = FMath::FloorToInt(v);
        auto h = [&](int i, int j) { return cells[3 * ((i & 255) + 256 * (j & 255)) + channel]; };
        double a = u - x, b = v - y;
        return (1. - b) * ((1. - a) * h(x, y) + a * h(x + 1, y)) +
               b * ((1. - a) * h(x, y + 1) + a * h(x + 1, y + 1));
    }
};
const Survey &survey()
{
    static const Survey values;
    return values;
}

void normals(Geo &mesh)
{
    // Accumulate in metre-space across the grid, avoiding derivatives
    // that cross the boundary between adjacent stones.
    for (int i = 0; i < mesh.i.Num(); i += 3)
    {
        int a = mesh.i[i], b = mesh.i[i + 1], c = mesh.i[i + 2];
        V n = (mesh.p[c] - mesh.p[a]) ^ (mesh.p[b] - mesh.p[a]);
        for (int idx : {a, b, c})
            mesh.n[idx] += n;
    }
    for (V &n : mesh.n)
        n = FMath::Lerp(Z, n.GetSafeNormal(1.e-12, Z), .578).GetSafeNormal();
}

void path(Site &site, V sill)
{
    auto &world = site.world;
    auto &paving = world.homes.paving;
    auto &post = world.homes.posts[site.address];
    auto &walk = paving.lanes.AddDefaulted_GetRef();
    const bool winter = site.address == 5;
    walk.sill = site.at(sill - X * .712);
    V toward = post.feet - walk.sill;
    toward.Z = 0.;
    double span = toward.Size();
    walk.along = toward.GetSafeNormal();
    walk.side = Z ^ walk.along;
    const bool cart = site.address == 4;
    if (cart)
        walk.across += 92;
    int width = walk.across;
    double length = span + 5.264;
    walk.rows = FMath::CeilToInt(length / Walk::Step) + 1;
    walk.relief.Reserve(width * walk.rows);
    Geo mesh;
    mesh.reserve(width * walk.rows, width * walk.rows * 6);
    // Vary both the angle of the mason's courses and their local scale.
    // UV0, the surface survey and the root sampler all use this projection.
    double shift = site.address * 5.713;
    V row = forwardOf(19. + 39. * site.address), across = Z ^ row;
    auto &maps = survey();
    FRandomStream garden(90075 + site.address * 137);
    int clumps = 0, flowers = 0;
    for (int i = 0; i < walk.rows; i++)
    {
        double u = i * Walk::Step;
        V line = walk.along * u;
        double turn = sin(UE_PI * u / span) * FMath::Min(span * .082, .518);
        double radius = .921 + .233 * cos(.847 * u + shift) + .464 * exp(-.437 * FMath::Square(u - span)) +
                        .33 * smooth(2., .1, u);
        for (int j = 0; j < width; j++)
        {
            double v = (j - Walk::Middle) * Walk::Step;
            V p = line + walk.side * v;
            V spot = walk.sill + p;
            double earth = world.height(spot.X, spot.Y);
            double soft = noise(u, v + shift, .763), chunk = noise(u + shift, v, .272);
            double margin = radius - fabs(v - turn) + .382 * soft + .191 * chunk;
            // The cart is wheeled in over a faded spur of the same
            // surface. Use a single grid for a seamless fork in the lane.
            if (cart && v > .0)
            {
                double track = (.792 - .436 * smooth(2.3, 4.66, v)) - fabs(u - 7.21 + .831 * v + .221 * soft);
                track += .466 * soft + .183 * chunk;
                margin = FMath::Max(margin, track - .57 * smooth(3.711, 5.111, v));
            }
            double worn = smooth(.14, .89, margin);
            double ending = FMath::Min(length - u + soft * .437, u);
            double slope = smooth(-.193, .386, margin) * smooth(.009, .728, ending) *
                           smooth(.0, .217, FMath::Min(j, width - 1 - j) * Walk::Step);
            UV uv((p | row) / 2.3 + .107 * noise(u + shift, v, 2.14) + .024 * soft,
                  (p | across) / 2.3 + .12 * noise(v - shift, u, 2.57) + .021 * chunk);
            double displacement = maps.sample(uv, 0);
            double shade = maps.sample(uv, 1);
            double joint = smooth(157., 82., shade) * smooth(129., 74., displacement);
            double z = .028 + .00037 * (displacement - 104.) + .004 * soft - .013 * joint;
            z = FMath::Lerp(-.036, z - .007 * worn, slope);
            if (winter)
                z -= .029 - .035 * worn + .031 * soft;
            double grain =
                FMath::Clamp(.913 + .122 * soft + .117 * chunk - .219 * joint - .14 * (1. - slope), .35, 1.);
            C tinting = blend(C(.777, .857, .558), C(1., .896, .823), .317 + .54 * worn + .243 * chunk);
            if (winter)
                tinting = blend(tinting, C(.819, .927, 1.), .753);
            spot.Z = earth + z;
            int vertex = mesh.tex(spot - site.base, tint(tinting, grain, .019 + .402 * worn), V::ZeroVector, uv);
            walk.relief.Add(uint8(FMath::Clamp(FMath::RoundToInt(4000. * z), 0, 255)));
            if (i && j)
            {
                int k = vertex - width - 1;
                if (walk.relief[k] || walk.relief[k + 1] || walk.relief[vertex] || walk.relief[vertex - 1])
                    mesh.quad(k, vertex - 1, vertex, k + 1);
            }
            if (winter || u < 1.15 || ending < .12 || V::DistSquared2D(spot, post.feet) < .174)
                continue;
            // Low occlusion values identify the actual cracks. At the
            // margins grass has room to seed and a few tall flowers return.
            double verge = smooth(.48, -.212, margin) * smooth(-.961, -.309, margin);
            double colony = smooth(-.286, .261, noise(shift + v * 1.68, u, 1.174) + .36 * chunk);
            double root = joint * (.211 - .083 * worn) + verge * (.025 + .093 * colony);
            if (garden.FRand() > root)
                continue;
            bool bloom = garden.FRand() < verge * .154 * colony + joint * (1. - worn) * .086;
            double size = garden.FRandRange(.66, 1.116);
            double tall = size * (.312 + .312 * verge + .135 * soft) * (1. - .493 * worn);
            double spread = size * (.273 + .657 * verge - .094 * worn);
            int kind = (garden.FRand() < .436 ? 3 : 0);
            if (bloom)
            {
                int petals = garden.FRand() < .463  ? Wildflower::Daisy
                             : garden.FRand() < .61 ? Wildflower::Buttercup
                             : garden.FRand() < .49 ? Wildflower::Lupine
                                                    : Wildflower::Poppy;
                kind = 4 + petals;
                tall *= 1. + .395 * verge;
                spread *= .937;
                ++flowers;
            }
            else
                ++clumps;
            spot.Z = earth + FMath::Max(0., z) - .024 * tall;
            constexpr int tile = FValley::PlotExtent;
            FIntPoint key(FMath::FloorToInt(spot.X / tile), FMath::FloorToInt(spot.Y / tile));
            auto &plant = paving.tufts.FindOrAdd(key).AddDefaulted_GetRef();
            plant.kind = kind;
            plant.place = FTransform(FRotator(garden.FRandRange(-13., 14.), garden.FRandRange(-180., 180.),
                                              garden.FRandRange(-10., 10.)),
                                     spot * 100., V(spread, spread, tall));
        }
    }
    // The grid uses two horizontal world axes and is translated only.
    normals(mesh);
    auto *component = world.make(TEXT("Causeway"), false);
    component->SetWorldLocation(site.base * 100.);
    component->SetCullDistance(14600.f);
    mesh.upload(component);
    double lift = walk.lift(post.feet);
    post.feet += Z * lift;
    post.neck += Z * lift;
    UE_LOG(LogTemp, Display, TEXT("Paving %d: %d faces, %d clumps, %d blooms, threshold %.4f"), site.address,
           mesh.i.Num() / 3, clumps, flowers, lift);
}

// Project six grids onto a rounded blank. Edges share coordinates under
// the same low frequency deformation. The high points of the stone survey
// break up the lip, and the centre of each tread sinks under traffic.
void course(Geo &mesh, V center, V half, double bevel, double age, C color, bool step)
{
    V core = half - V(bevel);
    const Survey &maps = survey();
    int cuts[3];
    for (int i = 0; i < 3; i++)
        cuts[i] = FMath::Clamp(FMath::CeilToInt(half[i] * (step ? 54. : 31.)), 7, 64);
    auto stone = [&](V q, V &normal, C &mark) {
        V seed = q.BoundToBox(-core, core);
        normal = (q - seed).GetSafeNormal();
        V shell = seed + normal * bevel;
        double x = shell.X, y = shell.Y, z = shell.Z;
        double along = center.Y + y;
        double grit = maps.sample({.531 * y + .291 * z + age, .63 * x + .421 * z + age}, 2);
        double veins = noise(y + age, x + .764 * z, .12);
        double side = noise(2.1 * x + age, along + .815 * z, .53);
        double worn = step ? exp(-1.663 * FMath::Square(along + .061 * cos(age + 5. * x))) : 0.;
        double nosing = smooth(.29, .015, half.X + x);
        double upper = smooth(-.05, half.Z, z);
        double pit = FMath::Square(smooth(.28, .71, veins)) * nosing;
        double chip = FMath::Clamp((grit - 151.) * .000097, -.013, .009) + .008 * veins + .015 * side;
        double polished = upper * worn;
        shell += normal * (chip * (1. - .686 * polished) - .024 * pit);
        shell.Z -= upper * (.009 * side + .028 * worn * (.66 + .45 * nosing) + .009 * pit);
        shell.X += nosing * (.028 * worn + .018 * noise(along, age, .24));
        shell.Y += .009 * side;
        double clean = .757 + .189 * upper + .076 * worn - .253 * pit + .142 * veins;
        mark = tint(color, clean, step ? .62 : .931);
        normal = (normal + V(.08 * side, .082 * veins, 0.) * (1. - .68 * worn)).GetSafeNormal();
        return shell + center;
    };
    for (int face = 0; face < 3; face++)
    {
        int a = (face + 1) % 3, b = (face + 2) % 3;
        for (double sign : {-1., 1.})
        {
            if (face == 2 && sign < 0.)
                continue;
            for (int j = 0; j <= cuts[b]; j++)
            {
                auto coord = [&](int axis, int index) {
                    // Extra resolution around the eroded bevel.
                    int n = cuts[axis], near = FMath::Min(index, n - index);
                    double x = near < 3 ? bevel * near * .37 : bevel + (index - 3.) * (2. * core[axis]) / (n - 6);
                    return near < 3 ? (index * 2 < n ? -1. : 1.) * (half[axis] - x) : x - half[axis];
                };
                for (int i = 0; i <= cuts[a]; i++)
                {
                    V q(0.);
                    q[face] = half[face] * sign;
                    q[a] = coord(a, i);
                    q[b] = coord(b, j);
                    V n;
                    C tinting;
                    V p = stone(q, n, tinting);
                    UV uv = face == 2 ? UV(p.Y, p.X) : UV(face == 0 ? p.Y : p.X, -p.Z);
                    uv = uv / (step ? 2.47 : 2.12) + UV(age, .431 * age);
                    int l = mesh.tex(p, tinting, n, uv);
                    if (!i || !j)
                        continue;
                    int r = l - cuts[a] - 2;
                    if (sign > 0.)
                        mesh.quad(r, r + 1, l, l - 1);
                    else
                        mesh.quad(r, l - 1, l, r + 1);
                }
            }
        }
    }
}
} // namespace

void Site::entrance(V sill, bool primary)
{
    // Only one public entrance at the lodge. Its smaller guest cottage
    // has its own masonry landing but shares the lodge's approach path.
    if (primary && world.homes.posts.IsValidIndex(address))
        path(*this, sill);
    Geo dressed;
    for (int tier = 0; tier < 3; tier++)
    {
        double high = .429 - .142 * tier;
        double deep = tier ? .462 : .799;
        double front = .766 + .414 * tier;
        double width = 1.104 + tier * .111;
        double thin = tier == 2 ? .153 : .121;
        double piece = width;
        double start = -width;
        int count = tier == 1 ? 2 : 1;
        if (count == 2)
            piece = width * .64;
        for (int i = 0; i < count; i++)
        {
            double length = i == count - 1 ? width - start : piece;
            double y = start + length * .5;
            V o = sill + V(.51 * deep - front, y, high - thin - .458);
            double age = 6.741 * address + 3.46 * tier + .443 * i;
            course(dressed, o, V(.5 * deep, .5 * length - .004, thin), .058, age,
                   blend(C(.988, .946, .835), C(.852, .836, .813), .44 + .32 * cos(age)), true);
            start += length;
        }
        // Dark rock below each nosing, recessed from the sides and front.
        if (tier < 2)
            g.box(sill + V(.496 * deep - front + .066, 0., .5 * high - .593),
                  V(.5 * deep - .038, width - .086, .5 * high + .042), stone(0x5e5045));
    }
    auto *rock = world.make(TEXT("Causeway"));
    dressed.upload(rock);
    rock->SetWorldLocationAndRotation(base * 100, orientation);
    rock->SetCullDistance(25700.f);
}
} // namespace Workshop
