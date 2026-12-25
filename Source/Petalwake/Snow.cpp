#include "Workshop.h"
#include "Woodland.h"

namespace Workshop
{
namespace
{
// Lay a continuous sheet over the underlying material. Its ragged edge
// turns into the substrate so it also works when seen from underneath.
struct Drift
{
    Geo sheet;
    int across;
    Drift(int width, int height) : across(width)
    {
        sheet.reserve(width * height, (width - 1) * (height - 1) * 6);
    }

    void point(V a, double light, double fresh, double stretch = 1.)
    {
        int k = sheet.tex(a, tint(dye(0xf2f8ff), light, sat(fresh)), Z, UV(a.X, stretch * a.Y) * .393);
        if (k >= across && k % across)
            sheet.quad(k - across - 1, k - across, k, k - 1);
    }

    void finish(Site &place)
    {
        const auto &p = sheet.p;
        for (int k = 0; k < p.Num(); k++)
        {
            V dx = p[k + (k % across < across - 1)] - p[k - (k % across != 0)];
            V dy = p[k + across < p.Num() ? k + across : k] - p[k >= across ? k - across : k];
            sheet.n[k] = (dx ^ dy).GetSafeNormal();
        }
        auto *snow = place.world.make(TEXT("Firn"));
        sheet.upload(snow);
        snow->SetWorldLocationAndRotation(place.base * 100, place.orientation);
    }
};

double mound(double x, double y)
{
    return smooth(1., 0., x * x + y * y);
}
} // namespace

void snowOnTimber(Site &place, const TimberCourse (&row)[5], V direction)
{
    // A snow drift bridges the shallow gaps between the top five logs.
    // The edge turns back into the actual bark, including both cut ends.
    // Work in the local frame of the rack so a sloping floor carries
    // both the grain and the drift.
    constexpr int columns = 88, lines = 46;
    Drift cap(columns, lines);
    for (int j = 0; j < lines; ++j)
    {
        const double t = j / double(lines - 1);
        const double lane = t * 4.78 - .39;
        const double index = FMath::Clamp(lane, 0., 4.);
        const int k = FMath::Min(3, FMath::FloorToInt(index));
        const auto &a = row[k], &b = row[k + 1];
        double u = index - k, soften = smooth(.0, 1., u);
        V middle = FMath::Lerp(a.at, b.at, u);
        const double r = FMath::Lerp(a.radius, b.radius, soften);
        const double left = FMath::Lerp(a.nearEdge, b.nearEdge, soften);
        const double right = FMath::Lerp(a.farEdge, b.farEdge, soften);
        const double y = middle.Y + (lane - index) * 1.98 * r;
        for (int i = 0; i < columns; ++i)
        {
            double s = i / double(columns - 1);
            double x = FMath::Lerp(left + .018, right - .019, s);
            double seam = noise(x, y, .387);
            double powder = noise(x, y, .117);
            double along = FMath::Min(s, 1. - s) * (right - left);
            double edge = FMath::Min(along, FMath::Min(t, 1. - t) * 1.594);
            double high = smooth(.0, .131 + .068 * seam, edge);
            const double depth = .135 + .047 * seam + .032 * noise(x, y, .761) + .011 * powder;
            double top = middle.Z + (x - middle.X) * direction.Z / direction.X + r;
            top -= FMath::Square(sin(UE_PI * lane)) * .024;
            double z = top + FMath::Lerp(-.161, depth, sqrt(high));
            cap.point(V(x, y, z), .84 + .15 * high + .066 * seam, .72 + .24 * high + .094 * powder);
        }
    }
    cap.finish(place);
}

void Site::snowRoof(V peak, double length, double width, double slope)
{
    // A wind-loaded ridge, warm chimney and south-facing slates make
    // three different rates of melt across the same roof.
    constexpr int nx = 163, ny = 141;
    Drift cap(nx, ny);
    for (int j = 0; j < ny; ++j)
        for (int i = 0; i < nx; ++i)
        {
            double x = (2. * i / (nx - 1) - 1) * (length + .146);
            double y = (2. * j / (ny - 1) - 1) * (width + .213);
            double drip = noise(1.32 * x, y, .56);
            double fall = noise(.928 * x, .41 * y, 1.56);
            double rim = FMath::Min(length + .136 - fabs(x), width + .206 - fabs(y));
            double cold = smooth(-1., 1., y);
            double chimney = mound((x - 3.3) / 1.32, (y + 1.72) / 1.61);
            double chute = smooth(-1.66, -5.17, y) * mound((x - 3.36 + .117 * y) / 1.27, 0);
            double glaze = .322 + .173 * cold + .166 * fall + .074 * drip + .019 * noise(x, y, .187);
            glaze += .146 * mound(0, y / .805) + .073 * sin(y * 2. + x * .217);
            glaze -= .514 * chimney + .384 * chute;
            glaze -= smooth(2.067, .28, rim) * (.093 + .232 * (1. - cold) + .21 * noise(x, .18 * y, .89));
            double thickness = sat((glaze - .045) * 2.1) * .43 + .138;
            thickness -= .146 * smooth(.42, 1., chimney + chute);
            thickness += .145 * mound(0, y / .447);
            double extent = smooth(-.026, .186, rim + .044 * drip);
            double bed = -slope * (sqrt(y * y + .026) - .071);
            double z = bed + FMath::Lerp(-.217, thickness, extent);
            cap.point(peak + V(x, y, z), (.978 + .036 * fall - .303 * chimney) * (.8 + .2 * extent),
                      thickness * 1.85, 1.25);
        }
    cap.finish(*this);
    for (double sign : {-1., 1.})
    {
        V lip = peak + V(0., sign * (width + .179), -slope * width - .079);
        for (double x = -length + .117; x < length - .061; x += vary(.074, .165))
        {
            double bead = FMath::Max(0., noise(x, sign, 1.17) + .23);
            if (vary() > .31 + bead * .63)
                continue;
            V tip = lip + V(x, sign * vary(-.025, .055), vary(.002, .063));
            double r = vary(.021, .051), h = vary(.11, .31) + bead * vary(.13, .524);
            g.tube(tip + Z * .067, tip - Z * (h * .41), r * 1.19, r * .664, detail(0xb9deef), 7);
            g.tube(tip - Z * (h * .4), tip - Z * h, r * .672, .003, detail(0x95c0d9), 7);
            g.oval(tip - Z * h, V(.011, .011, .018), detail(0xf8faff), 6);
        }
    }
}

void Site::winterGarden()
{
    // Accumulate in the lee of the hut and rails. Wind has scoured the
    // higher ground. Foot traffic packs a separate winding trail to the post.
    auto heightAt = [&](double x, double y) {
        double detailN = noise(x, y, .596);
        double waist = noise(x + .883, y, 1.893);
        double swell = noise(x, y, 5.24);
        double wall = FMath::Max(fabs(x - 1.) - 6.45, fabs(y) - 5.44);
        double edge = FMath::Min(fabs(x + 12.) + FMath::Max(0., 6. - fabs(y)), fabs(fabs(y + .707) - 14.23));
        double fence = smooth(2.57, .152, edge) * smooth(16, 10, fabs(x + 1.)) * smooth(19, 14, fabs(y));
        double pile = smooth(3.53, .34, wall) + .81 * fence;
        double path = fabs(y + .332 * sin(x * .928) + .31 * detailN) - .169 * waist;
        double track = smooth(1.128, .39, path) * smooth(-4., -7., x) * smooth(-35., -17., x);
        double porch = mound((x + 6.41) / 1.957, y / 1.76);
        double box = mound((x + 10.37) / 2.12, (y + 2.11) / 3.65);
        double woodpath = mound((x + 8.775) / 1.836, (y + 4.547) / 5.87);
        double thaw = sat(porch + track + .89 * box + .82 * woodpath);
        double radial = FVector2D(x, y).Size();
        double height = .186 + .121 * swell + .084 * waist + .042 * detailN + .377 * pile;
        height *= .84 + .65 * smooth(9., 26., radial);
        height -= smooth(8., 25., radial) * (.16 - .222 * noise(x, y, 7.83));
        height = FMath::Lerp(height, .064 + .024 * detailN + .043 * waist, thaw);
        // Shovelled snow lingers in the joints between the stones.
        // The path bends towards Kit, and the snow builds back up in a
        // little raised edge where the shovel stopped.
        const double road = fabs(y - .826 * (x + 6.26) + .211 * detailN - .113 * waist);
        const double open = smooth(-5.12, -6.32, x) * smooth(-12.01, -10.39, x);
        const double worn = smooth(1.06, .493, road) * open;
        const double remnant = .012 + .013 * swell + .019 * detailN;
        height = FMath::Max(remnant, height - .132 * box - .173 * porch);
        height = FMath::Lerp(height, remnant, worn) +
                 .043 * open * smooth(.293, .037, fabs(road - 1.13 - .117 * waist));
        const double runner = fabs(fabs(y - Snowfield::runnerLine(x)) - .247);
        const double trace = smooth(-20.7, -14., x) * smooth(-7.454, -7.88, x);
        height += trace * (.011 * smooth(.222, .108, runner) - .032 * smooth(.113, .0, runner));
        return FMath::Lerp(FMath::Min(height, .478), -1.824, smooth(21, 42, radial + 6. * swell + 2. * waist)) -
               smooth(33, 45, radial) * 11.;
    };
    // Denser samples around the swept doorstep and fence. Avoid a smooth
    // white disk by letting the snow taper into hollows on the rocky slope.
    auto &drift = world.homes.snow;
    drift.shape(base, orientation);
    constexpr int n = Snowfield::Width;
    Drift yard(n, n);
    for (int j = 0; j < n; j++)
        for (int i = 0; i < n; i++)
        {
            double x = Snowfield::coordinate(i), y = Snowfield::coordinate(j);
            V p = ground({x, y, 0});
            double thickness = heightAt(x, y);
            double wall = FMath::Max(fabs(x - 1.) - 6.57, fabs(y) - 5.54);
            double occlusion = smooth(2.86, .18, wall) * .346 + .23 * mound((x + 4.91) / 3.9, (y + 8.2) / 3.11);
            occlusion += .34 * mound((x + 10.43) / 1.782, (y + 2.3) / 1.98);
            occlusion += .52 * mound((x + 8.43) / 1.437, (y - 4.87) / .788);
            occlusion += .372 * mound((x + 5.94) / .547, (y - 1.91) / .921);
            occlusion += .41 * mound((x - 5.047) / 3.413, (y - 8.268) / 2.48);
            double rail = FMath::Min(fabs(x + 12.) + FMath::Max(0., 5. - fabs(y)), fabs(fabs(y + .707) - 14.23));
            occlusion +=
                .19 * smooth(1.04, .05, rail) * smooth(15., 10., fabs(x + 1.)) * smooth(18., 14., fabs(y));
            double exposure = FMath::Max(.24, .941 + .097 * noise(x, y, 3.431) - occlusion);
            yard.point(p + Z * thickness, exposure, smooth(-.147, .283, thickness));
            drift.levels[j * n + i] = float(base.Z + p.Z + thickness);
        }
    yard.finish(*this);

    // Both the old traffic and new footsteps use a surface impression.
    drift.fit(world);
    auto dustLogs = [&](V stack, double len) {
        V a = ground(stack);
        for (int j = -2; j <= 2; j++)
        {
            V start = a + V(-vary(.034, .15), j * .326, 1.476);
            if (!world.cordwood.IsEmpty())
                continue; // The scanned logs carry snow fitted to the stack.
            g.sweep([&](double t) { return start + X * (t * (len + .074)) + Z * (.027 * sin(13. * t + j)); },
                    [&](double t) {
                        return (.18 + .048 * sin(7. * t + .65 * j)) * smooth(-.06, .056, FMath::Min(t, 1. - t));
                    },
                    detail(j == 2 ? 0xd2e8f5 : 0xe1f4ff), 33, 8, Y, .71);
        }
    };
    dustLogs({-6.73, -8.217, 0}, 3.68);
    dustLogs({2.941, 8.268, 0}, 4.28);

    // Rest the ski tails and both pole baskets in the drift. Their
    // heads tilt back towards the wall just beneath the eaves.
    auto surface = [&](double x, double y) { return drift.surface(at(V(x, y, .0))) - base.Z; };
    V skis(-6.201, 1.925, surface(-6.201, 1.925) - .065);
    prop(TEXT("AshSkis"), skis, FRotator(.0, 90., -17.1), V(1.), Collection::Woodland);
    for (double s : {-1., 1.})
    {
        V start(-6.342 - .023 * s, skis.Y + s * .333, .0);
        start.Z = surface(start.X, start.Y) - .133;
        V end = start + V(.561, -s * .407, 1.831 + s * .041);
        V direction = (end - start).GetSafeNormal();
        V side = (direction ^ X).GetSafeNormal(), poleNormal = direction ^ side;
        g.tube(start, end, .011, .017, wood(0xc88341), 9);
        g.tube(end - direction * .164, end + direction * .026, .026, .024, dark(), 10);
        for (int k = 0; k < 3; ++k)
        {
            V atGrip = end - direction * (k * .066);
            g.tube(atGrip, atGrip + .013 * direction, .028, .028, metal(0x9c6131), 10);
        }
        V hub = start + direction * .192;
        auto hoop = [&](double t) {
            return hub + .085 * (sin(t * UE_TWO_PI) * side + cos(t * UE_TWO_PI) * poleNormal);
        };
        g.sweep(hoop, [](double) { return .006; }, wood(0x87532d), 22, 6, direction);
        for (int k = 0; k < 6; ++k)
            g.tube(hub, hoop(k / 6.), .006, .004, wood(0x492f17), 5);
        g.cord(
            [&](double t) {
                return end + direction * (-.209 * sin(UE_PI * t) - .04 * t) +
                       side * (s * (.126 * sin(UE_PI * t) + .023)) + .041 * poleNormal * sin(UE_TWO_PI * t);
            },
            .009, dark());
    }
    // Fit a support plane through the four runner contacts, then sink
    // the high side just far enough for the low end to meet the surface.
    constexpr double cx = -8.43, cy = 4.867, span = .555, half = .246;
    double a = surface(cx - span, cy - half), b = surface(cx - span, cy + half);
    double c = surface(cx + span, cy - half), d = surface(cx + span, cy + half);
    const double pitch = atan((a + b - c - d) / (4. * span));
    const double roll = atan((b + d - a - c) / (4. * half));
    V sled(cx, cy, .25 * (a + b + c + d - fabs(a + d - b - c)) - .042);
    const FRotator restAngle(FMath::RadiansToDegrees(pitch), 180., FMath::RadiansToDegrees(roll));
    prop(TEXT("Toboggan"), sled, restAngle, V(1.), Collection::Woodland);
    // The scan carries the lashings at the turned-up ends. Tie in two
    // lengths of plaited cord there, and let the handle rest just inside
    // the snow. Pick up every change of slope along each slack strand.
    V ends[2];
    for (int i = 0; i < 2; ++i)
    {
        const double s = i ? 1. : -1.;
        const V knot = sled + restAngle.RotateVector(i ? V(.734, -.27, .469) : V(.829, .236, .469));
        V handle(cx - 1.71 + s * .029, cy - .117 + s * .114, .0);
        handle.Z = surface(handle.X, handle.Y) + .013;
        ends[i] = handle;
        auto cord = [&](double t) {
            V p = FMath::Lerp(knot, handle, t) + V(-.042, s * .082, .0) * sin(UE_PI * t) -
                  Z * (.208 * sin(t * UE_PI));
            p.Z = FMath::Max(p.Z, surface(p.X, p.Y) + .008 + .004 * sin(13.1 * t + s));
            return p;
        };
        for (int strand = 0; strand < 3; ++strand)
            g.cord(
                [&](double t) {
                    const double phase = UE_TWO_PI * (14.1 * t + strand / 3.);
                    const V cross =
                        (cord(FMath::Max(.0, t - .01)) - cord(FMath::Min(1., t + .01))).GetSafeNormal() ^ Y;
                    return cord(t) + .0054 * (sin(phase) * Y + cos(phase) * cross);
                },
                .0077,
                detail(strand == 0   ? 0xb54323
                       : strand == 1 ? 0x862815
                                     : 0xe69344),
                111, 6, Y);
        g.oval(handle, V(.025), wood(0x72381a), 10);
    }
    g.tube(ends[0], ends[1], .021, .022, wood(0xb87942), 14);
    for (double k : {.12, .18, .82, .88})
        g.tube(FMath::Lerp(ends[0], ends[1], k), FMath::Lerp(ends[0], ends[1], k + .033), .022, .023, brass(),
               12);
    clear(sled, 1.04, sled.Z + .605);
    for (double y : {-3.46, 3.46})
        warmth({-6.14, y, 1.806}, .827, 2.27);
    warmth({-6.14, .014, 4.88}, .558, 2.34);
}
} // namespace Workshop
