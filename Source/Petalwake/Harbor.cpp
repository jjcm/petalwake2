#include "Workshop.h"
#include "Airflow.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
using namespace Workshop;

UStaticMeshComponent *fitting(Site &site, const TCHAR *name, V base, double yaw, V scale = V(1.))
{
    return site.prop(name, base, FRotator(.0, yaw, .0), scale, Site::Collection::Woodland);
}

// Old oak treads and planking. Neighbours share the long wavering
// saw cut. The outer lip has lost more material, knots take a little
// longer to wear, and the busy centre of the stair is worn hollow.
struct Plank
{
    Geo &g;
    double x0, x1, station, top;
    bool stair;
    void lay() const
    {
        const double length = x1 - x0;
        const int count = FMath::Max(6, FMath::CeilToInt(length / .215));
        const double phase = 1.697 * station + 31.071 * x0 - 14.43 * x1;
        const double pitch = stair ? .293 : .29, h = stair ? .185 : .181;
        const double grain = .513 + .079 * sin(phase * 3.21);
        const double tone = 1. + .081 * sin(phase * .953) + .105 * cos(station * 3.842);
        const C heart = blend(dye(0x805034), dye(0xb78655), .454 + .284 * cos(phase * .827));
        const C silver = blend(dye(0xa58b76), dye(0xc19e78), .46 + .316 * sin(phase));
        auto height = [&](double x) {
            const double path = smooth(1.04, .187, fabs(x + .093 * sin(.66 * station)));
            const double ends = smooth(.438, .0, FMath::Min(x - x0, x1 - x));
            return top + .0062 * sin(phase + 2.612 * x) + .0043 * cos(phase * 2.137 - .939 * x) +
                   .0042 * ends * cos(6.82 * phase) - path * (stair ? .022 : .006);
        };
        auto cut = [](double x, double y) {
            return y + .0061 * sin(2.716 * x + .69 * y) + .0053 * sin(1.311 * x - 5.916 * y);
        };
        // Follow the rim continuously so the end of a plank exposes
        // short grain where its long fibres turn over the worn edge.
        constexpr int rings = 16;
        int first = g.p.Num();
        for (int i = 0; i <= count; i++)
        {
            const double u = double(i) / count;
            const double x = x0 + length * u;
            const double elevation = height(x);
            const double slope = (height(x + .015) - height(x - .015)) / .03;
            const double edge = smooth(.397, .0, FMath::Min(x - x0, x1 - x));
            const double worn = smooth(1.04, .202, fabs(x + .086 * cos(station)));
            const double twist = .031 * cos(phase + 2.61 * x);
            V last(0.);
            double run = 0.;
            for (int k = 0; k <= rings; k++)
            {
                const int arc = (k % rings) / 4, j = k % 4;
                double unit = arc * UE_HALF_PI + UE_HALF_PI * FMath::Min(j, 2) * .5;
                double a = cos(unit), b = sin(unit);
                const double r =
                    .013 + .0045 * cos(2.08 * phase + 7.02 * x + 3.137 * arc) + (stair ? .008 : .003) * worn;
                double sy = (arc == 0 || arc == 3) ? 1. : -1., sz = arc < 2 ? 1. : -1.;
                if (j == 3)
                {
                    if (arc % 2)
                        sz = 0.;
                    else
                        sy = 0.;
                }
                const double chipped = .0035 * cos(8.24 * x + phase + 1.831 * arc);
                const double y = cut(x, station + sy * .5 * pitch) - sy * (r + .006 + chipped) + a * r;
                const double z = elevation - .5 * h + sz * (.5 * h - r) + b * r + (y - station) * twist +
                                 .0017 * cos(4.83 * x + u + arc);
                const double dx =
                    (i == 0 || i == count) ? .007 * sin(8.418 * phase + arc * .79 + 7.681 * z + 9.331 * y) : 0.;
                V point(x + dx, y, z);
                if (k)
                    run += V::Dist(point, last);
                last = point;
                const double foot = .31 * worn + .124 + .211 * (1. - b);
                C hue = blend(heart, silver, foot);
                const double line = j == 1 ? 1.088 : 1.;
                const double brightness =
                    tone * line * (.723 + .274 * FMath::Max(0., b) - .067 * edge + .048 * sin(phase + 7.53 * x));
                V n = V(-b * slope, a - twist * b, b + .014 * sin(phase + 8.7 * y)).GetSafeNormal();
                int m = g.tex(point, tint(hue, brightness, .70), n,
                              {x * grain + .27 * phase, run * grain + .189 * phase});
                if (i && k)
                    g.quad(m - rings - 2, m - rings - 1, m, m - 1);
            }
        }
        for (int end = 0; end < 2; end++)
        {
            int offset = first + end * count * (rings + 1);
            V normal = end ? X : -X;
            V centre = .5 * (g.p[offset] + g.p[offset + rings / 2]) * .01;
            auto cap = [&](V p) {
                return g.tex(p, tint(heart, .61 * tone, .70), normal,
                             {(p.Y - station) * .691 + phase, (p.Z - top) * .648 + phase});
            };
            int middle = cap(centre);
            for (int j = 0; j <= rings; j++)
            {
                int k = cap(g.p[offset + j] * .01);
                if (j)
                    g.tri(middle, end ? k - 1 : k, end ? k : k - 1);
            }
        }
        // Recessed iron pegs follow the slope of the finished face.
        for (double axis : {-4.567, -1.209, -.888, .888, 1.209, 4.567})
        {
            if ((stair && fabs(axis) > .99) || (!stair && fabs(axis) < 1.) || axis < x0 - .02 || axis > x1 + .02)
                continue;
            double at = FMath::Clamp(axis, x0 + .057, x1 - .057);
            for (double s : {-1., 1.})
            {
                double x = at + .012 * sin(phase + 3.71 * s + axis);
                V centre(x, station + s * .064 + .008 * sin(phase + 4.21 * x), height(x) + .0032);
                g.tube(centre - Z * .009, centre, .015, .012, metal(0x56382a), 7);
                g.tube(centre - Z * .003, centre + Z * .002, .009, .008, metal(0x6f6454), 6);
            }
        }
    }
};

constexpr double sole = -.245;
const V cleats[] = {V(-2.213, .065, .604), V(2.231, .579, .507)};
const V piles[] = {V(-1.311, -15.75, .789), V(4.736, -15.75, .847)};
const V landing(138., 206., 0.);

void rowlock(Site &boat, double x, double y, double z)
{
    const V foot(x, y, z);
    boat.g.tube(foot - Z * .039, foot + Z * .013, .045, .045, metal(0x392e27), 12);
    boat.g.tube(foot, foot + Z * .068, .017, .018, brass(), 10);
    boat.g.tube(foot + Z * .066 - X * .087, foot + Z * .066 + X * .087, .019, .017, brass(), 9);
}

void oar(Site &boat, V from, V to)
{
    const V axis = (to - from).GetSafeNormal();
    const V side = (Z ^ axis).GetSafeNormal();
    const V up = axis ^ side;
    Geo &g = boat.g;
    const double length = V::Dist(to, from);
    g.tube(from, from + axis * .21, .021, .023, wood(0x67331b), 9);
    g.tube(from + axis * .199, to - axis * .40, .028, .031, wood(0xb2763f), 10);
    g.tube(from + axis * .205, from + axis * .224, .029, .029, brass(), 10);
    g.tube(from + axis * (length * .433), from + axis * (length * .494), .032, .032, detail(0x733928), 10);
    for (int i = 0; i < 13; i++)
    {
        double t = i / 12.;
        double spread = .027 + .058 * smooth(.0, .51, t) - .009 * smooth(.84, 1., t);
        double thickness = .031 - .018 * smooth(0., .7, t);
        C colour = i >= 11 ? detail(0x225766) : i == 10 ? detail(0xffd297) : wood(0xc7884b);
        for (int j = 0; j <= 10; j++)
        {
            double angle = j * UE_TWO_PI / 10.;
            V n = side * (cos(angle) * thickness) + up * (sin(angle) * spread);
            V p = to + axis * (.542 * (t - 1.)) + side * (spread * cos(angle)) + up * (thickness * sin(angle));
            int m = g.add(p, colour, n.GetSafeNormal());
            if (i && j)
                g.quad(m - 12, m - 11, m, m - 1);
            if (i == 12 && j >= 2)
                g.tri(m - j, m - 1, m);
        }
    }
}
} // namespace

void FValley::harbor()
{
    using namespace Workshop;
    const double pool = water(138, 193);
    Site quay(*this, landing + Z * pool, 0);
    Geo &g = quay.g;
    auto elevation = [&](double y) { return FMath::Max(.565, quay.ground({0, y, 0}).Z + .688); };
    // Preserve the surveyed stair and the flight clearance over both rails.
    for (int k = 0; k < 100; k++)
    {
        const double y = .293 * k;
        Plank{g, -1.209 + quay.vary(-.035, .018), 1.21 + quay.vary(-.024, .036), y, elevation(y), true}.lay();
    }
    for (double side : {-1., 1.})
        for (int k = 0; k <= 12; k++)
        {
            double y = 2.411 * k;
            V p(side * 1.082, y, elevation(y));
            const V top = p + Z * (1.087 + .023 * sin(k * 3.47 + side));
            quay.hew(p - Z * 1.653, top, .086, .083, upright(0x794530));
            if (k > 0)
            {
                V b(side * 1.082, y - 2.411, elevation(y - 2.411));
                quay.hew(b + Z * 1.029, p + Z * 1.029, .069, .073, wood(0xb58052), -.018);
                quay.hew(b - Z * .224, p - Z * .224, .129, .138, dark());
                quay.hew(b + Z * .412, p + Z * .412, .037, .051, wood(0x85513a), -.025);
            }
            if (k % 3 == 0)
            {
                g.tube(top - Z * .023, top + Z * .021, .122, .116, metal(0x453430), 8);
                g.tube(top + Z * .018, top + Z * .035, .106, .061, brass(), 8);
            }
            if (side > 0)
                quay.clear(p - X * 1.082, 2.14, p.Z + 1.12);
        }
    // The planks on the head of the jetty butt together above
    // stringers, alternating the joint. Dark gaps show real water.
    for (int k = 0; k < 56; k++)
    {
        double y = -.29 * (k + 1);
        double limit = k < 41 ? 1.533 : 5.094;
        double a = -limit + quay.vary(-.039, .041), b = limit + quay.vary(-.033, .051);
        if (k < 41)
            Plank{g, a, b, y, .558, false}.lay();
        else
        {
            double cut = (k % 2 ? 1.212 : -1.212) + quay.vary(-.021, .021);
            Plank{g, a, cut - .007, y, .558, false}.lay();
            Plank{g, cut + .007, b, y, .558, false}.lay();
        }
    }
    for (double side : {-1., 1.})
    {
        for (int k = 0; k < 7; k++)
        {
            double y = -.81 - k * 2.49;
            auto post = [&](V p) {
                // A long submerged pile continues below the detailed
                // upper section to the bed of the lake.
                fitting(quay, TEXT("Piling"), p - Z * 1.45, quay.vary(-180, 180));
                g.tube({p.X, p.Y, -6.45}, p - Z * 1.412, .159, .161, upright(0x482d23), 10);
            };
            V p(side * 1.311, y, .861);
            post(p);
            quay.clear(p, 2.182, 1.03);
            if (k > 4)
            {
                V corner(side * 4.736, y, .987);
                post(corner);
                quay.clear(corner, 2.404, 1.08);
            }
        }
        quay.hew({side * 1.23, -16.288, .239}, {side * 1.23, .11, .239}, .131, .143, dark());
        quay.hew({-4.93, side * 1.612 - 14.144, .186}, {4.93, side * 1.612 - 14.144, .186}, .138, .165, dark());
        // Sawn braces and short bolted joists are exposed beyond
        // the head of the jetty. Keep their ends under the treads.
        for (double y : {-13.26, -15.75})
        {
            V a(side * 4.736, y, -.316), b(side * 3.36, y, .233);
            quay.hew(a, b, .055, .068, dark());
        }
        fitting(quay, TEXT("QuayCase"), {side * 2.886, -14.963, .531}, side < 0 ? -8. : 15.,
                side < 0 ? V(.98, .99, .98) : V(1., 1., .974));
    }
    V lamp(-4.719, -13.4, .559);
    quay.hew(lamp - Z * .341, lamp + Z * 3.458, .106, .094, upright(0x68422f));
    quay.hew(lamp + V(-.2, .0, 3.342), lamp + V(.934, .0, 3.314), .096, .091, dark(), .029);
    quay.hew(lamp + V(.0, .0, 2.814), lamp + V(.436, .0, 3.329), .047, .067, wood(0x845335));
    for (double h : {.093, .241, 3.231})
        g.tube(lamp + Z * h, lamp + Z * (h + .074), .139, .141, metal(0x403031), 10);
    quay.lantern(lamp + X * .711 + Z * 2.92);
    quay.clear(lamp, 1.311, 4.02);

    fitting(quay, TEXT("Hawser"), {-1.258, -14.018, .543}, 18.);
    fitting(quay, TEXT("Creel"), {-2.48, -13.845, .546}, 25.);
    fitting(quay, TEXT("Netting"), {-3.888, -14.091, .525}, -56.);
    fitting(quay, TEXT("Netting"), {3.686, -15.671, .536}, 115., V(.91, .88, .843));
    fitting(quay, TEXT("Hawser"), {3.622, -13.809, .546}, 119., V(.801));
    fitting(quay, TEXT("Creel"), {2.161, -15.41, .543}, -37., V(.877));
    for (V tie : piles)
        g.cord([=](double t) { return tie - Z * (.105 - .097 * t) + flat(UE_TWO_PI * (.18 + 3.08 * t)) * .182; },
               .0168, detail(0xc7a47c), 59, 7, Z);
    quay.build();

    homes.mooring = V(139.75, 188.394, pool);
    Site boat(*this, homes.mooring, 2);
    for (V tie : cleats)
        rowlock(boat, tie.X, tie.Y, tie.Z);
    // A pair of idle oars lie across the two thwarts, leaving the
    // near gunwale clear. The creel rests lower on the bottom boards.
    oar(boat, {-1.674, -.211, .401}, {1.799, -.398, .427});
    oar(boat, {1.734, -.174, .418}, {-1.614, -.076, .393});
    homes.skiff = boat.build();
    for (auto *part : {fitting(boat, TEXT("Kingfisher"), Z * sole, 0.),
                       fitting(boat, TEXT("Creel"), {.177, .301, .132}, -14., V(.724))})
        part->AttachToComponent(homes.skiff, FAttachmentTransformRules::KeepWorldTransform);
    homes.mooringLines = make(TEXT("Foundry"));
    for (int i = 0; i < Brood::Count; i++)
    {
        auto &bird = homes.ducks.family[i];
        bird.mesh = fitting(quay, i ? TEXT("Duckling") : TEXT("Mallard"), V(.0, -21., .0), .0);
        bird.mesh->SetVisibility(false);
        bird.mesh->SetBoundsScale(1.254f);
        bird.down = bird.mesh->CreateDynamicMaterialInstance(0);
        bird.size = i ? 1.047 + .088 * cos(i * 3.917) : 1.;
        double coat = i ? sin(5.483 * i) : .0;
        bird.down->SetVectorParameterValue(TEXT("DownTint"),
                                           C(1. + .113 * coat, 1. + .134 * coat, 1. - .048 * coat));
    }
    obstacle(homes.mooring, 2.541, pool + .965);
}

// Both ropes have fixed attachment points on the boat and dock.
// As the hull swings towards a piling, put the unused length into
// the droop. A line going taut straightens without a direction flip.
void FValley::moor()
{
    using namespace Workshop;
    const V base = homes.mooring;
    const double swell = clock * 1.23 + .41 * sin(.477 * clock);
    const V bob =
        V(.041 * cos(clock * .829), .059 * sin(clock * .692), .028 * sin(swell) + .011 * sin(swell * 2.214));
    FRotator pose(.571 * sin(clock * 1.381), 2.1 + 1.252 * cos(clock * .567),
                  1.77 * sin(clock * 1.856) + .38 * cos(clock * .621));
    homes.skiff->SetWorldLocationAndRotation((base + bob) * 100., pose);
    if (tide)
        tide->SetVectorParameterValue(TEXT("Keel"),
                                      C(base.X + bob.X, base.Y + bob.Y, FMath::DegreesToRadians(pose.Yaw)));
    auto *lines = homes.mooringLines;
    if (V::DistSquared(cam->GetActorLocation() * .01, base) > 182. * 182.)
    {
        if (lines->IsVisible())
            lines->SetVisibility(false);
        return;
    }
    if (!lines->IsVisible())
        lines->SetVisibility(true);
    Geo strands;
    for (int i = 0; i < 2; i++)
    {
        V foot = landing + piles[i] + Z * base.Z;
        V ring = base + bob + pose.RotateVector(cleats[i] + Z * .049);
        V lead = ring - foot;
        V tie = foot + lead.GetSafeNormal2D() * .178 - Z * .058;
        V delta = ring - tie;
        const double slack = FMath::Max(.0, (i ? 1.944 : 2.137) - delta.Size());
        const double sag = FMath::Min(.412, sqrt(.375 * slack * delta.Size2D() + .001));
        V across = (Z ^ delta).GetSafeNormal();
        for (int k = 0; k < 3; k++)
            strands.cord(
                [&](double t) {
                    const double spin = UE_TWO_PI * (t * 13. + k / 3.);
                    const double curve = 4. * t * (1. - t);
                    return tie + delta * t - Z * (curve * sag) +
                           across * (curve * .021 * sin(1.733 * clock + 4. * t + i)) +
                           .0079 * (Z * cos(spin) + across * sin(spin));
                },
                .0091,
                detail(k == 0   ? 0x96734b
                       : k == 1 ? 0xbe9a6a
                                : 0xd6b886),
                60, 5, Z);
    }
    strands.update(lines);
}
