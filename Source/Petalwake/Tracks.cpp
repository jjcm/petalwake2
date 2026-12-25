#include "Snowfield.h"
#include "Components/PoseableMeshComponent.h"
#include "Airflow.h"
#include "Valley.h"
#include "Engine/Texture2D.h"
#include "RHI.h"

namespace Workshop
{
using namespace Spring;

double Snowfield::coordinate(int i)
{
    const double a = (i - Centre) * Spacing;
    return a + FMath::Sign(a) * .793 * FMath::Square(FMath::Max(.0, fabs(a) - 13.6));
}

double Snowfield::surface(V p) const
{
    auto index = [](double d) {
        double a = fabs(d);
        // Invert the quadratic spacing outside the swept area.
        if (a > 13.6)
            a = 13.6 + (sqrt(1. + 4. * .793 * (a - 13.6)) - 1.) / (2. * .793);
        const int cell = FMath::Clamp(FMath::FloorToInt(Centre + FMath::Sign(d) * a / Spacing), 0, Width - 2);
        const double low = coordinate(cell);
        return cell + sat((d - low) / (coordinate(cell + 1) - low));
    };
    const V q = local(p);
    double x = index(q.X), y = index(q.Y);
    const int i = FMath::Min(Width - 2, int(x)), j = FMath::Min(Width - 2, int(y));
    x -= i;
    y -= j;
    const int n = i + Width * j;
    // Drift::point joins lower left to upper right. Bilinear
    // interpolation cuts through sharp creases along that diagonal.
    return (1. - FMath::Max(x, y)) * levels[n] + FMath::Min(x, y) * levels[n + Width + 1] +
           (x > y ? levels[n + 1] * (x - y) : levels[n + Width] * (y - x));
}

double Snowfield::cushion(const FValley &level, V p) const
{
    if (!nearby(p) || level.door.deck)
        return .0;
    const double blanket = surface(p);
    const double top = level.door.footHeight(level, p);
    return smooth(.008, .098, blanket - level.floorZ(p.X, p.Y)) * smooth(.013, .001, top - blanket);
}

// The runners come up the drive from beyond the open gate, then
// gradually straighten at the spot where the toboggan now rests.
double Snowfield::runnerLine(double x)
{
    return 4.867 - 1.86 * smooth(-9.11, -16.37, x) + .571 * smooth(-14., -22.5, x);
}

void Snowfield::shape(V origin, FRotator rotation)
{
    base = origin;
    along = rotation.Vector();
    across = Z ^ along;
    levels.SetNumUninitialized(Width * Width);
    pressure.SetNumZeroed(Size * Size);
}

// Send only the small square touched by this foot. At 128 texels per
// metre an adult heel occupies ten texels, a cat's toe about two.
void Snowfield::transmit(int u, int v, int width)
{
    if (!texture)
        return;
    auto *copy = static_cast<uint8 *>(FMemory::Malloc(width * width));
    for (int y = 0; y < width; ++y)
        FMemory::Memcpy(copy + y * width, pressure.GetData() + u + (v + y) * Size, width);
    auto *region = new FUpdateTextureRegion2D(u, v, 0, 0, width, width);
    texture->UpdateTextureRegions(0, 1, region, width, 1, copy,
                                  [](uint8 *bytes, const FUpdateTextureRegion2D *block) {
                                      FMemory::Free(bytes);
                                      delete block;
                                  });
}

void Snowfield::imprint(V foot, V forward, double scale, bool paw, double weight)
{
    V centre = local(foot);
    const double x = (centre.X - Path) * Density + Size * .5;
    const double y = centre.Y * Density + Size * .5;
    // The boot is measured from the ankle. The pad is measured
    // from the paw's contact point, including the four smaller toes.
    const int width = paw ? 16 : 64;
    int u = FMath::FloorToInt(x) - width / 2, v = FMath::FloorToInt(y) - width / 2;
    if (u < 0 || v < 0 || u + width > Size || v + width > Size)
        return;
    double c = (forward | along) / (Density * scale), s = (forward | across) / (Density * scale);
    for (int j = v; j < v + width; ++j)
        for (int i = u; i < u + width; ++i)
        {
            const double dx = i + .5 - x, dy = j + .5 - y;
            const double a = dx * c + dy * s, b = dy * c - dx * s;
            auto oval = [&](double ax, double by, double rx, double ry) {
                return FMath::Square((a - ax) / rx) + FMath::Square((b - by) / ry);
            };
            const uint32 h = (uint32(i) * 2891336453u) ^ (uint32(j) * 747796405u);
            const double grit = ((h ^ (h >> 15)) & 255) * (.21 / 255.) - .105;
            double deep;
            if (paw)
            {
                double pad = oval(-.007, 0., .012, .015);
                for (double sign : {1., -1.})
                    pad = FMath::Min3(pad, oval(.0145, sign * .006, .009, .0065),
                                      oval(.007, sign * .0175, .008, .006));
                deep = smooth(1.71, .28, pad + grit);
            }
            else
            {
                double heel = FMath::Square(oval(-.028, .0, .041, .067)) + FMath::Square(b / .052);
                double toe = oval(.103, .003, .081, .055);
                double arch = oval(.039, .008, .066, .034);
                double welt = FMath::Min(heel, toe);
                deep = FMath::Max(smooth(1.34, .746, welt + grit), smooth(1.27, .553, arch + grit) * .52);
                // Recessed tread behind the rounded toe. The heel edge
                // and outer welt remain continuous under a turning foot.
                const double cleats = smooth(.38, .97, cos(313. * (a + .34 * fabs(b))));
                deep *= 1. - .326 * cleats * smooth(.721, .398, welt) * smooth(.17, .122, a);
            }
            uint8 &p = pressure[i + j * Size];
            p = FMath::Max(p, uint8(255. * sat(weight * deep * (.967 + grit))));
        }
    transmit(u, v, width);
}

void Snowfield::fit(FValley &level)
{
    // Old, softened traffic goes out from the door to the post and
    // branches off towards the woodpile. Sand and thaw show through
    // near the steps, with deeper impressions on the open snow.
    auto old = [&](V at, V direction, double weight) {
        const V p = base + along * at.X + across * at.Y;
        const V heading = (direction.X * along + direction.Y * across).GetSafeNormal2D();
        if (surface(p) > level.height(p.X, p.Y) + .004)
            imprint(p, heading, 1.093, false, weight);
    };
    for (int k = 0; k < 28; k++)
    {
        const double x = -6.946 - k * .501 + .047 * sin(3.831 * k);
        const double y = -.244 * sin(x * .928);
        const double sign = (k & 1) ? 1. : -1.;
        old(V(x, y + .11 * sign + .046 * cos(k * 1.745), .0), V(-1., .22 * cos(x * .928) + sign * .14, .0),
            (.328 + .106 * sin(k * 2.679)) * smooth(28., 16., k));
    }
    for (int k = 0; k < 15; k++)
    {
        const double y = -1.71 - k * .448, sign = (k & 1) ? 1. : -1.;
        old(V(-8.693 + .178 * cos(y) + .144 * sign, y, .0), V(.182 * sign, -1., .0), .358 + .083 * cos(3.78 * k));
    }
    // Trace both blade edges at print resolution. The broader ridges
    // alongside them are formed in the actual mesh in winterGarden.
    for (int u = 0; u < Size; ++u)
    {
        const double x = Path + (u + .5) / Density - Span * .5;
        const double wear = smooth(-22.09, -14.0, x) * smooth(-7.51, -7.91, x);
        if (wear <= 0.)
            continue;
        const double centre = runnerLine(x);
        const double pitch = (runnerLine(x + .01) - runnerLine(x - .01)) * 50.;
        for (double sign : {-1., 1.})
        {
            const double y = centre + sign * .247 * sqrt(1. + pitch * pitch) + .006 * cos(5.3 * x);
            const double cell = (y + Span * .5) * Density;
            const double weight =
                wear * (.505 + .093 * sin(4.79 * x + .71 * sign) + .080 * cos(1.84 * x) + .047 * cos(12.1 * x));
            for (int j = int(cell) - 9; j <= int(cell) + 9; ++j)
            {
                const double radius = fabs(j + .5 - cell);
                const double scratch = .801 + .199 * cos(radius * 3.13 + .16 * sin(23. * x));
                const double edge = smooth(6.2, 2.67, radius) * scratch;
                uint8 &value = pressure[u + j * Size];
                value = FMath::Max(value, uint8(255. * weight * edge));
            }
        }
    }
    for (int k = 0; k < 19; ++k)
    {
        const double x = -9.56 - k * .478 + .047 * sin(3.895 * k), sign = k % 2 ? 1. : -1.;
        const double y = runnerLine(x) - .553 + sign * .091 + .147 * sin(x * 1.12);
        old(V(x, y, .0), V(1., (runnerLine(x + .1) - runnerLine(x - .1)) * 5. + sign * .141, .0),
            (.316 + .059 * cos(3.45 * k)) * smooth(19., 13., k));
    }
    texture = UTexture2D::CreateTransient(Size, Size, PF_G8, NAME_None, pressure);
    texture->SRGB = false;
    texture->AddressX = texture->AddressY = TA_Clamp;
    texture->Filter = TF_Bilinear;
    texture->NeverStream = true;
    texture->UpdateResource();
    auto *snow = CastChecked<UMaterialInstanceDynamic>(level.material(TEXT("Firn")));
    const V mid = base + along * Path;
    snow->SetTextureParameterValue(TEXT("Imprints"), texture);
    snow->SetVectorParameterValue(TEXT("SnowOrigin"), C(mid.X, mid.Y, mid.Z));
    snow->SetVectorParameterValue(TEXT("SnowAxis"), C(along.X, along.Y, 1. / Span));
}
void Snowfield::condense(FValley &v, Geo &cards)
{
    const V eye = v.cam->GetActorLocation() * .01;
    if (!nearby(eye) || !v.homes.posts.IsValidIndex(5))
        return;
    const auto camera = v.cam->GetActorRotation();
    const V side = camera.RotateVector(Y), up = camera.RotateVector(Z);
    const double now = v.clock;
    auto emit = [&](const PlayerRig &actor, int index, double intensity) {
        if (!actor.skin || !actor.skin->IsVisible() || intensity < .02 || now - lastCloud[index] < .052)
            return;
        const FTransform frame = actor.skin->GetComponentTransform();
        const V lip = frame.TransformPosition(100. * actor.joints[actor.lip].at) * .01;
        const double far = smooth(11.56, 5.5, V::Dist(lip, eye));
        if (far < .001)
            return;
        const V aim = frame.TransformVectorNoScale(actor.joints[actor.skull].turn.GetAxisX());
        auto &particle = mist[nextCloud++ % UE_ARRAY_COUNT(mist)];
        particle.at = lip + aim * .029 + .008 * Z;
        particle.jet = aim * (.973 + .229 * sin(now * 37.1)) + Z * .087;
        // Several puffs overlap when looking straight down the jet.
        // Preserve the plume in profile without obscuring the face.
        const double overlap = smooth(.64, .981, aim | (eye - lip).GetSafeNormal());
        particle.amount = far * intensity * (1. - .54 * overlap);
        lastCloud[index] = particle.born = now;
    };
    auto exhale = [](double t) {
        double local = FMath::Fmod(t, 3.76);
        return smooth(.0, .21, local) * smooth(1.14, .573, local);
    };
    const auto &d = v.door;
    if (d.upright() && nearby(v.pos))
    {
        const auto &idle = d.repose;
        const double warm = idle.beat == Doorstep::Rest::Cold ? idle.weight : .0;
        const double huff = smooth(2.317, 2.489, idle.time) * smooth(3.273, 2.813, idle.time);
        emit(v.rider, 0, FMath::Lerp(.621 * exhale(now), 1.119 * huff, warm));
    }
    const auto &kit = v.homes.posts[5];
    if (V::DistSquared(v.pos, kit.feet) < 88. * 88.)
        emit(kit.person, 1, .51 * exhale(now * 1.023 + 1.7));
    const Airflow breeze(eye, now);
    for (const auto &p : mist)
    {
        double a = now - p.born;
        if (a > .819 || a < .0)
            continue;
        // An exhalation separates from the face, rises and blends
        // into the same gust that is lifting the loose end of the scarf.
        const V lift = Z * (.171 + .047 * sin(p.born * 31.));
        V spot = p.at + p.jet * (.176 * (1. - exp(-6.16 * a))) +
                 breeze.v.GetClampedToMaxSize(3.) * (.192 * a * a) + lift * a +
                 side * (a * .046 * cos(p.born * 18.));
        const double opacity = .174 * p.amount * smooth(.004, .124, a) * smooth(.819, .149, a);
        const double span = .038 + .182 * a + .063 * sqrt(a);
        V w = side * span, h = up * (span * .73);
        C c = tint(dye(0xe8edf0), 1., opacity);
        cards.card(spot - w - h, spot + w - h, spot + w + h, spot - w + h, c, c, -camera.Vector());
    }
}

void Snowfield::follow(FValley &v)
{
    const auto &door = v.door;
    if (!nearby(v.pos) || door.deck || !door.orders.active || !v.pilot->IsVisible() || door.flying())
    {
        for (auto &foot : steps)
            foot = Plant{};
        return;
    }
    static const bool probe = FParse::Param(FCommandLine::Get(), TEXT("FlurryProbe"));
    auto mark = [&](int id, V point, V axis, double gap, bool contact) {
        auto &step = steps[id];
        const bool paw = id >= 2;
        const V q = local(point);
        const double depth = surface(point) - v.floorZ(point.X, point.Y);
        const bool blanket = depth > .005 && surface(point) > door.footHeight(v, point) - .004 &&
                             FMath::Max(fabs(q.X - Path), fabs(q.Y)) < Span * .5 - .26;
        contact &= gap < (paw ? .012 : .024) && gap > -.042;
        // The sole can graze a ridge on the way forward. Press it into
        // the snow once during loading, never repeatedly during a swing.
        const double phase = paw ? .0 : FMath::Frac(door.gait / UE_TWO_PI + id * .5);
        const bool walking = !paw && door.walk > .233;
        if (walking)
        {
            const double run = smooth(1.68, 4.71, door.walk);
            if (phase > .49 || phase < .028 || !door.upright())
                step.planted = false;
            contact &= phase >= .101 - .066 * run && phase <= .395 - .121 * run;
        }
        else if (!contact || (!paw && V::DistSquared2D(point, step.last) > .281 * .281))
            step.planted = false;
        const double minTravel = paw ? .031 : (walking ? .336 : .253);
        const bool plant = contact && blanket && !step.planted &&
                           (!step.marked || V::DistSquared2D(point, step.last) > FMath::Square(minTravel));
        if (plant)
        {
            imprint(point, axis.GetSafeNormal2D(), paw ? 1.087 : 1., paw,
                    (paw ? .92 : 1.) * (.69 + .31 * smooth(.0, .119, depth)));
            step.last = point;
            step.marked = step.planted = true;
        }
        if (probe)
        {
            if (report.IsEmpty())
                report = TEXT("frame,take,part,x,y,depth,gap,contact,in_snow,stamp,speed,phase\n");
            report.Appendf(TEXT("%d,%d,%d,%.6f,%.6f,%.6f,%.6f,%d,%d,%d,%.6f,%.6f\n"), v.frame, v.take, id, q.X,
                           q.Y, depth, gap, int(contact), int(blanket), int(plant), door.walk, phase);
        }
    };
    const FTransform pose = door.frame(v);
    for (int i = 0; i < 2; i++)
    {
        const auto &leg = v.legs[i];
        const FQuat tilt = pose.GetRotation() * leg.shoe;
        const V ankle = pose.TransformPosition(leg.ankle * 100.) * .01;
        double gap = 1.;
        for (V sample : Sole)
        {
            V at = ankle + tilt.RotateVector(sample);
            gap = FMath::Min(gap, at.Z - door.footHeight(v, at));
        }
        mark(i, ankle + tilt.RotateVector(-Z * .126), tilt.GetAxisX(), gap,
             door.upright() && tilt.GetAxisZ().Z > .65);
    }
    const auto &cat = door.pip;
    for (int i = 0; i < 4; i++)
    {
        const auto &pad = cat.pawPlan[i];
        const bool down = cat.ready && !cat.aboard && cat.hop >= 1. && pad.set && pad.grounded &&
                          (i != 1 || cat.play.pawLift <= .000001);
        V at = pad.set ? pad.at : cat.pos;
        mark(2 + i, at, pad.orientation.GetAxisX(), at.Z - door.footHeight(v, at), down);
    }
}
} // namespace Workshop
