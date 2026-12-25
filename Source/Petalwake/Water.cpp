#include "Valley.h"
#include "Engine/Texture2D.h"
#include "RHI.h"

using namespace Spring;
namespace
{
constexpr int MapSize = 512;
constexpr int AtlasWidth = 2 * MapSize;
constexpr double Span = 43.52;
constexpr double Density = MapSize / Span;
} // namespace

// Preserve 16-bit heights and align with the 2 m terrain centres. A fixed
// heightfield and aerial colour atlas reflect the terrain beyond the
// camera's field of view and in streams too steep for a planar view.
void FValley::takeSoundings()
{
    tide = dynamic(TEXT("Tide"));
    TArray64<uint8> bytes;
    bytes.SetNumUninitialized(Width * Width * sizeof(uint16));
    const auto *source = reinterpret_cast<const Sample *>(data.GetData());
    auto *dest = reinterpret_cast<uint16 *>(bytes.GetData());
    for (int i = 0; i < Width * Width; ++i)
        dest[i] = source[i].Bed;
    auto linear = [](UTexture2D *image) {
        image->SRGB = false;
        image->AddressX = TA_Clamp;
        image->AddressY = TA_Clamp;
        image->Filter = TF_Bilinear;
        image->NeverStream = true;
        image->UpdateResource();
    };
    auto *bathymetry = UTexture2D::CreateTransient(Width, Width, PF_G16, NAME_None, bytes);
    linear(bathymetry);
    tide->SetTextureParameterValue(TEXT("DepthGrid"), bathymetry);
    wakeData = UTexture2D::CreateTransient(AtlasWidth, MapSize, PF_B8G8R8A8);
    linear(wakeData);
    tide->SetTextureParameterValue(TEXT("Tracks"), wakeData);
    tide->SetVectorParameterValue(TEXT("WakeGrid"), C::Black);
    prepareReflection();
}

void FValley::churn(double dt, double load, V dir)
{
    tide->SetVectorParameterValue(TEXT("Skimmer"), C(pos.X, pos.Y, pos.Z, 1));
    tide->SetVectorParameterValue(TEXT("FlightAxis"), C(dir.X, dir.Y, speed, 1));
    for (auto &pt : track)
        pt.age += dt;
    int expired = 0;
    while (expired < track.Num() && track[expired].age > 2.27)
        expired++;
    if (expired)
        track.RemoveAt(0, expired, EAllowShrinking::No);
    if (load > .017)
    {
        if (!touching)
            run++;
        touching = true;
        V shoe = pos - dir * .36;
        if (!track.IsEmpty())
            pathLength += V::Dist2D(shoe, track.Last().p);
        track.Add({shoe, Z ^ dir, 0., load, pathLength, run});
    }
    else
        touching = false;
    bool rings = impact.age < 1.96 && V::DistSquared2D(pos, impact.origin) < 97. * 97.;
    if (track.Num() < 2 && !rings)
    {
        tide->SetVectorParameterValue(TEXT("WakeGrid"), C::Black);
        return;
    }
    const V center(FMath::RoundToDouble(pos.X * Density) / Density,
                   FMath::RoundToDouble(pos.Y * Density) / Density, 0);
    uint8 *pixels = static_cast<uint8 *>(FMemory::Malloc(AtlasWidth * MapSize * 4));
    FMemory::Memzero(pixels, AtlasWidth * MapSize * 4);

    // Two scales in one texture. The left half resolves bubbles near the
    // brush. The right keeps the pressure waves in the water when looking
    // back. Both use the same world-space history, including through turns.
    auto strip = [&](V a, V b, double radius, double strength, int channel, int offset, double density) {
        V pa = (a - center) * density + V(MapSize * .5 - .5), pb = (b - center) * density + V(MapSize * .5 - .5);
        double r = FMath::Max(1.06, radius * density);
        int x0 = FMath::Max(0, FMath::FloorToInt(FMath::Min(pa.X, pb.X) - r));
        int x1 = FMath::Min(MapSize - 1, FMath::CeilToInt(FMath::Max(pa.X, pb.X) + r));
        int y0 = FMath::Max(0, FMath::FloorToInt(FMath::Min(pa.Y, pb.Y) - r));
        int y1 = FMath::Min(MapSize - 1, FMath::CeilToInt(FMath::Max(pa.Y, pb.Y) + r));
        auto delta = pb - pa;
        float dx = delta.X, dy = delta.Y, inv = 1.f / (.000001f + dx * dx + dy * dy), rr = 1 / (r * r);
        float opacity = 255.f * float(sat(strength));
        for (int j = y0; j <= y1; j++)
            for (int i = x0; i <= x1; i++)
            {
                float x = i - pa.X, y = j - pa.Y;
                float along = FMath::Clamp((x * dx + y * dy) * inv, 0.f, 1.f);
                x -= along * dx;
                y -= along * dy;
                float d = 1.f - (x * x + y * y) * rr;
                if (d > 0)
                {
                    uint8 &val = pixels[(j * AtlasWidth + offset + i) * 4 + channel];
                    val = FMath::Max(val, uint8(d * d * opacity));
                }
            }
    };
    auto stamp = [&](V a, V b, double radius, double strength, int channel) {
        if (strength < .006)
            return;
        strip(a, b, radius, strength, channel, 0, Density);
        strip(a, b, radius, strength, channel, MapSize, Density * .25);
    };
    // A vertical plunge has no line of travel. Propagate its pressure ring
    // from the touch point even when the broom stays still. A glancing blow
    // carries some of this water forward and breaks the front of the crown.
    if (rings)
    {
        const double t = impact.age, p = impact.power;
        const double pulse = p * smooth(1.96, .078, t);
        const double radius = .21 + (.64 + .36 * p) * (1. - exp(-.981 * t)) * 6.76;
        const V along = impact.axis, side = Z ^ along;
        const V foot = impact.origin + along * (impact.glide * 1.72 * (1. - exp(-3. * t)));
        auto ray = [&](double phi) {
            double r = radius * (1. + .029 * sin(7. * phi + .3) + .016 * cos(13. * phi - 1.86 * t) +
                                 .023 * cos(3. * phi - .61));
            return along * (cos(phi) * r * (1. + impact.glide * .437)) + side * (sin(phi) * r);
        };
        V a = ray(0.);
        for (int j = 1; j <= 48; ++j)
        {
            double angle = UE_TWO_PI * j / 48;
            V b = ray(angle);
            double spread =
                .789 + .257 * sin(6. * angle + 3. * t) + .23 * cos(11. * angle) + .194 * sin(15. * angle + 2.37);
            double rough = pulse * spread * (1. - impact.glide * .84 * smooth(.23, .89, cos(angle)));
            stamp(foot + a, foot + b, .151 + .096 * t, rough * 1.35 * smooth(1.36, .11, t), 2);
            stamp(foot + a * .84, foot + b * .84, .284 + .36 * t, rough * .92, 1);
            stamp(foot + a * 1.36, foot + b * 1.36, .14 + .227 * t, rough * .84, 0);
            stamp(foot + a * .52, foot + b * .52, .16 + .28 * t, rough * .76, 0);
            a = b;
        }
        stamp(foot, foot, .7 + 1.12 * t, pulse * smooth(1.31, .14, t), 1);
    }
    // Resample the broom's path by distance. A 70 m/s skim can cover
    // several metres between frames. Use the persistent arc length for the
    // vortices so they stay in the sea when the player steers or brakes.
    for (int j = 1; j < track.Num(); j++)
    {
        const auto &a = track[j - 1];
        const auto &b = track[j];
        if (a.run != b.run || V::DistSquared2D(a.p, center) > 102. * 102.)
            continue;
        double length = b.distance - a.distance;
        if (length < .001)
            continue;
        double speedAtBirth = length / FMath::Max(.0001, a.age - b.age);
        double fast = smooth(12., 68., speedAtBirth);
        int count = FMath::Clamp(FMath::CeilToInt(length / (a.age < .54 ? .41 : .81)), 1, 22);
        auto point = [&](int k) {
            double f = double(k) / count;
            return FoamNode{FMath::Lerp(a.p, b.p, f),     FMath::Lerp(a.side, b.side, f),
                            FMath::Lerp(a.age, b.age, f), FMath::Lerp(a.load, b.load, f),
                            a.distance + length * f,      a.run};
        };
        FoamNode u = a;
        for (int k = 1; k <= count; ++k)
        {
            FoamNode v = point(k);
            const double age = .5 * (u.age + v.age);
            const double arc = .5 * (u.distance + v.distance);
            double force = .5 * (u.load + v.load) * smooth(2.24, .13, age);
            double ring = impact.power * smooth(.24, .02, fabs(impact.age - age));
            double bloom = 1. - exp(-12.2 * age);
            double jitter = .67 + .192 * cos(3.19 * arc + age * 3.1) + .121 * sin(.837 * arc + 2.71 * age);
            // Alpha measures the central trough. Green is entrained air,
            // red is the turbulent rim and blue the spreading pressure wave.
            stamp(u.p, v.p, .163 + .221 * bloom + .21 * age, force * (.76 - .27 * bloom), 3);
            stamp(u.p, v.p, .151 + .254 * bloom + .621 * age, force * (.336 + .387 * jitter + .361 * ring), 1);
            for (double side : {-1., 1.})
            {
                auto position = [&](const FoamNode &pt, double spread, double rollOut) {
                    double t = pt.age;
                    double d = pt.distance;
                    double billow = sin(d * 1.14 + side + 3.09 * t) + .61 * cos(d * 3.71 - side * 1.6 - 5.17 * t);
                    double eddy = sin(.647 * d + side * 1.459 - 4.07 * t);
                    double width = .037 + (.117 + .042 * fast) * (1. - exp(-18. * t));
                    double fan = width * spread + rollOut * t + (.018 + .118 * t) * billow + .21 * t * eddy;
                    return pt.p + pt.side * (side * fan);
                };
                double breakUp = .49 + .219 * sin(arc * 1.961 + side * 1.83 - 4.1 * age) +
                                 .193 * sin(arc * 4.71 + side * 2.86 + .74 * age) +
                                 .118 * cos(.64 * arc + 2.26 * side);
                double energy = force * (.381 + .782 * breakUp + .28 * ring);
                double outer = .54 + .24 * sin(.736 * arc + 5.72 * side + 3.87 * age) + .148 * cos(2.16 * arc);
                stamp(position(u, 1., .946), position(v, 1., .946), .124 + .081 * breakUp + .212 * age,
                      energy * smooth(1.82, .091, age), 2);
                stamp(position(u, 1.27, 2.68 + 1.21 * fast), position(v, 1.27, 2.68 + 1.21 * fast),
                      .142 + .262 * age, force * (.167 + .389 * outer), 0);
                stamp(position(u, 1.61, 4.69 + 1.74 * fast), position(v, 1.61, 4.69 + 1.74 * fast),
                      .101 + .186 * age, force * .374 * outer, 0);
                if (breakUp > .38)
                    stamp(position(u, 1.35, 2.44), position(v, 1.35, 2.44), .103 + .161 * age + .057 * breakUp,
                          energy * .493, 1);
            }
            u = v;
        }
    }
    static FUpdateTextureRegion2D full(0, 0, 0, 0, AtlasWidth, MapSize);
    wakeData->UpdateTextureRegions(0, 1, &full, AtlasWidth * 4, 4, pixels,
                                   [](uint8 *dataIn, const FUpdateTextureRegion2D *) { FMemory::Free(dataIn); });
    tide->SetVectorParameterValue(TEXT("WakeGrid"), C(center.X, center.Y, 1. / Span));
}
