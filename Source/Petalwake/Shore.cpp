#include "Valley.h"
#include "RockPiece.h"
#include "Engine/Texture2D.h"
#include "RHI.h"

using namespace Spring;

namespace
{
constexpr int ReefWidth = 2048, ReefHeight = 4096;
constexpr double Resolution = 2.;
const V reefMin(608., -1024., 0.);

// The scattered blocks have a different outline from the height grid. Draw a
// distance ramp on the water around each shoe, then let the wave fronts deform it.
void shoreContact(TArray64<uint8> &map, const SeaRock &rock)
{
    V a = (rock.centre - reefMin) * Resolution;
    V out = Z ^ rock.axis;
    double width = 1.681 + FMath::Min(3.18, rock.halfLength * .863);
    double rise = FMath::Max(0., rock.crest) * .927;
    const V shadow = V(-.596, .803, 0) * (rise * 2.246);
    V ux = V(rock.axis.X, rock.axis.Y, 0);
    double run = shadow | ux, side = shadow | out;
    double alongRad = .931 * rock.halfLength + .236;
    double acrossRad = .926 * rock.halfWidth + .236;
    double dxRun = run / alongRad, dyRun = side / acrossRad;
    double inv = 1. / FMath::Max(.001, dxRun * dxRun + dyRun * dyRun);
    double size = (rock.halfLength + FMath::Max(width, shadow.Size()) + 1.) * Resolution;
    int x1 = FMath::Max(1, int(a.X - size)), x2 = FMath::Min(ReefWidth - 2, int(a.X + size));
    int y1 = FMath::Max(1, int(a.Y - size)), y2 = FMath::Min(ReefHeight - 2, int(a.Y + size));
    for (int j = y1; j <= y2; j++)
        for (int k = x1; k <= x2; k++)
        {
            V p = (V(k + .5, j + .5, 0) - a) / Resolution;
            double u = p | ux, v = p | out;
            double along = fabs(u), across = fabs(v);
            double dx = FMath::Max(0., along - .723 * rock.halfLength);
            double dy = FMath::Max(0., across - .71 * rock.halfWidth);
            double distance = sqrt(dx * dx + dy * dy) - .137 * rock.halfWidth;
            double energy = smooth(width, 0., distance) * smooth(.023, .538, rock.crest + .211);
            uint8 *pixel = &map[(j * ReefWidth + k) * 4];
            pixel[2] = FMath::Max(pixel[2], uint8(energy * 255.));
            // Project a rounded, tapered slab along the sun vector. Accumulate
            // its penumbra and the lost sky at the foot before uploading once.
            if (rise <= .001)
                continue;
            double sx = u / alongRad, sy = v / acrossRad;
            double t = sat((sx * dxRun + sy * dyRun) * inv);
            double r = FMath::Square(sx - t * dxRun) + FMath::Square(sy - t * dyRun);
            double sun = smooth(1.412, .64, r + .186 * t) * smooth(.0, .36, rise);
            double shade = .46 * rise / (rise + .067 + FMath::Max(.0, distance));
            pixel[3] = FMath::Max(pixel[3], uint8(sun * 255.));
            pixel[0] = FMath::Max(pixel[0], uint8(shade * 255.));
        }
}

} // namespace

void FValley::shoreline(TArray<FTransform> &shingle, TArray64<uint8> &map)
{
    RockSections casts;
    FRandomStream seed(144237);
    auto vary = [&](double a, double b) { return double(seed.FRandRange(a, b)); };
    FString atlas = FPaths::ProjectContentDir() / TEXT("Valley/Littoral.pwv");
    if (!FFileHelper::LoadFileToArray(map, *atlas) || map.Num() != ReefWidth * ReefHeight * 4)
        UE_LOG(LogTemp, Fatal, TEXT("Missing or incomplete %s. See Tools/littoral.py"), *atlas);
    // Pebbles collect in pockets between the larger fractures and stream
    // out in the direction of the backwash. Their random stream is kept
    // separate so a new patch never rearranges the climbable sea stacks.
    FRandomStream sand(46861);
    auto pickGrain = [&](double a = 0., double b = 1.) { return double(sand.FRandRange(a, b)); };
    auto scatter = [&](V p, V n, V along, V sea, Geo &out) {
        double cove = smooth(-.49, .41, noise(p.X - 3., p.Y, 27.6) + .53 * noise(p.X, p.Y, 8.73));
        double bedrock = smooth(.935, .429, n.Z);
        if (pickGrain() > .119 + .397 * cove + .073 * bedrock)
            return;
        if (bedrock > .287 && pickGrain() < .279 + .217 * cove)
        {
            // A broken course projects a short distance into the foam.
            double len = pickGrain(.618, 1.708), wide = len * pickGrain(.46, .91);
            V u = flat(-.627 + .47 * noise(p.X, p.Y, 211.) + pickGrain(-.411, .473));
            V a = p + sea * pickGrain(.054, .49);
            const double bottom = height(a.X, a.Y);
            if (bottom < .2 && bottom > -len * 3.37)
            {
                SeaRock ledge = {a, u, len, wide, pickGrain(.086, .607) * len};
                fracturedBlock(out, sand, ledge, FMath::Min(-.61, bottom - len), pickGrain(-.15, .17),
                               pickGrain(-.17, .14), casts);
                shoreContact(map, ledge);
                obstacle(a, len * 1.15, ledge.crest + len * .179);
            }
        }
        V bank = p - sea * pickGrain(-.19, 3.84);
        double reach = pickGrain(.48, 2.48), turn = pickGrain(-.57, .69);
        int count = sand.RandRange(7, 27);
        for (int j = 0; j < count; ++j)
        {
            double x = pickGrain(-1., 1.) * reach;
            V a = bank + along * x + sea * (turn * x + pickGrain(-1.07, .96) * pickGrain(.27, 1.84));
            a.Z = height(a.X, a.Y);
            double r = .054 + pickGrain(.163, .842) * pow(pickGrain(), 2.71);
            if (a.Z < -r * .52 || a.Z > 4.13 || water(a.X, a.Y) > .026)
                continue;
            V slope = landNormal(a.X, a.Y, FMath::Max(.28, .826 * r));
            if (slope.Z < .347)
                continue;
            V normal = FMath::Lerp(slope, Z, .11).GetSafeNormal();
            V direction = (along + sea * pickGrain(-.59, .59)).GetSafeNormal();
            auto facing = FRotationMatrix::MakeFromZX(normal, direction).ToQuat();
            double width = r * pickGrain(.419, .963), thick = r * pickGrain(.22, .576);
            // Loose gravel rolls off the steep faces. Only consolidated
            // strata and large angular blocks survive there above the surf.
            if (slope.Z < .742 || (a.Z > .718 && landNormal(a.X, a.Y, 1.36).Z < .695))
                continue;
            if (a.Z > .13 && slope.Z < .967)
                a = Escarpment::anchor(*this, casts, a);
            V centre = a - normal * (thick * .176);
            shingle.Emplace(facing, centre * 100., V(r, width, thick));
            double top = centre.Z + thick * normal.Z + .82 * r * sqrt(FMath::Max(.0, 1. - normal.Z * normal.Z));
            if (top - a.Z > .411)
                obstacle(a, r, top);
            if (r > .189 && a.Z < .93)
                shoreContact(map, {centre, direction, r, width, top});
        }
    };
    int stones = 0;
    // Find actual intersections with the sea on both shores of every
    // island. This works where a beach winds around the end of a stack.
    for (int iy = -4; iy < 4; iy++)
        for (int ix = 2; ix < 7; ix++)
        {
            Geo g;
            for (int y = iy * 256; y < (iy + 1) * 256; y += Grid)
                for (int x = ix * 256; x < (ix + 1) * 256; x += Grid)
                {
                    if (x < 718 || x > 1574 || abs(y) > 964 || water(x, y) > .018)
                        continue;
                    double z = height(x, y);
                    double dx = height(x + Grid, y), dy = height(x, y + Grid);
                    bool across = (dx > 0) != (z > 0);
                    if (!across && ((dy > 0) == (z > 0)))
                        continue;
                    V p = V(x, y, 0) + (across ? X : Y) * (Grid * z / (z - (across ? dx : dy)));
                    V n = landNormal(p.X, p.Y, 5.231);
                    V sea = V(n.X, n.Y, 0).GetSafeNormal();
                    if (sea.IsNearlyZero())
                        continue;
                    V along = Z ^ sea;
                    scatter(p, n, along, sea, g);
                    double broad = noise(x, y, 67.8) + .44 * noise(x, y, 24.6);
                    double exposed = smooth(-.494, .504, broad) * smooth(.97, .4, n.Z);
                    if (vary(0., 1.) < .032 + .073 * exposed)
                    {
                        // A bare, exposed face also tosses up spray, even
                        // when no detached slab survives at its foot.
                        breakers.Add({p + sea * .347, along, 2.47, .457, 1.5 + exposed * 2.487});
                    }
                    if (vary(0., 1.) > .021 + .169 * exposed)
                        continue;
                    double scale = vary(1.04, 3.236) * (.57 + 1.075 * exposed);
                    double dip = vary(-.248, .132), tilt = vary(-.218, .167);
                    double strike = -.536 + .49 * noise(x, y, 211.) + vary(-.29, .217);
                    int layers = seed.RandRange(6, 17);
                    for (int j = 0; j < layers; j++)
                    {
                        double size = scale * (j ? pow(vary(.14, .886), 1.42) : 1.);
                        V axis = flat(strike + vary(-.35, .35));
                        double sweep = scale * vary(-1.831, 1.866);
                        double off = j ? scale * vary(.239, 2.182) : scale * vary(-.387, .785);
                        V a = p + sea * off + along * sweep;
                        double bed = height(a.X, a.Y);
                        if (bed > size * .814 || bed < -size * 2.53 - .747 || water(a.X, a.Y) > .031)
                            continue;
                        double crest = FMath::Max(bed, -size * .225) + size * vary(.241, .864);
                        double width = size * vary(.371, .814);
                        SeaRock rock = {a, axis, size, width, crest};
                        double low = FMath::Min(bed - size * 1.206, -.74);
                        fracturedBlock(g, seed, rock, low, dip, tilt, casts);
                        shoreContact(map, rock);
                        if (crest > .247)
                            obstacle(a, 1.266 * size, crest + size * .287);
                        if (crest > .53 && size > 1.164 && j < 4)
                            breakers.Add(rock);
                        stones++;
                    }
                }
            if (g.i.Num())
                g.upload(make(TEXT("Ground")));
        }
    auto *coast = UTexture2D::CreateTransient(ReefWidth, ReefHeight, PF_B8G8R8A8, NAME_None, map);
    coast->SRGB = false;
    coast->AddressX = coast->AddressY = TA_Clamp;
    coast->Filter = TF_Bilinear;
    coast->NeverStream = true;
    coast->UpdateResource();
    tide->SetTextureParameterValue(TEXT("Reefs"), coast);
    FString surf = FPaths::ProjectContentDir() / TEXT("Valley/Surf.pwv");
    if (!FFileHelper::LoadFileToArray(rollers.data, *surf) ||
        rollers.data.Num() != CoastalWaves::Width * CoastalWaves::Height * 4)
        UE_LOG(LogTemp, Fatal, TEXT("Missing or incomplete %s. See Tools/Sea/breakers.py"), *surf);
    auto *waves = UTexture2D::CreateTransient(CoastalWaves::Width, CoastalWaves::Height, PF_R8G8B8A8, NAME_None,
                                              rollers.data);
    waves->SRGB = false;
    waves->AddressX = waves->AddressY = TA_Clamp;
    waves->Filter = TF_Bilinear;
    waves->NeverStream = true;
    waves->UpdateResource();
    tide->SetTextureParameterValue(TEXT("Rollers"), waves);
    auto *ground = CastChecked<UMaterialInstanceDynamic>(material(TEXT("Ground")));
    ground->SetTextureParameterValue(TEXT("Rollers"), waves);
    UE_LOG(LogTemp, Display, TEXT("Shoreline: %d detached slabs, %d pebbles, %d breakers"), stones, shingle.Num(),
           breakers.Num());
}

// Choose the stronger arriving train once at each rock. The second
// train raises or lowers its crest at the instant of impact. Evaluating
// a whole fan from its start time keeps it from pulsing in mid-air.
void FValley::soundShore(const TArray64<uint8> &map)
{
    bool record = FParse::Param(FCommandLine::Get(), TEXT("SurfSurvey"));
    FString rows = TEXT("x,y,nx,ny,omega,phase,omega2,phase2,envelope,secondary,light\n");
    swash.Reserve(breakers.Num());
    for (const auto &rock : breakers)
    {
        V outward = rock.axis ^ Z;
        V outside = rock.centre + outward * 2., inside = rock.centre - outward * 2.;
        if (height(outside.X, outside.Y) > height(inside.X, inside.Y))
            outward = -outward;
        V rootPoint = rock.centre + outward * (rock.halfWidth * .825);
        FVector4d q = rollers.coefficients(rootPoint);
        double main = sqrt(q.X * q.X + q.Y * q.Y), crossing = sqrt(q.Z * q.Z + q.W * q.W) * (.106 / .137);
        double theta = atan2(q.Y, q.X), angle = atan2(q.W, q.Z);
        double rate = CoastalWaves::Fast, second = CoastalWaves::Slow;
        if (crossing > main)
        {
            Swap(main, crossing);
            Swap(theta, angle);
            Swap(rate, second);
        }
        V texel = (rootPoint - reefMin) * Resolution;
        int ix = FMath::Clamp(int(texel.X), 0, ReefWidth - 1), iy = FMath::Clamp(int(texel.Y), 0, ReefHeight - 1);
        const uint8 *pixel = map.GetData() + 4 * (iy * ReefWidth + ix);
        C light = blend(dye(0xd7edf3), C(.235, .398, .566), pixel[3] / 255.);
        light = tint(light, 1. - .539 * (pixel[0] / 255.));
        swash.Add({rootPoint, outward, light, rate, theta, second, angle, main, crossing});
        if (record)
            rows += FString::Printf(TEXT("%.6f,%.6f,%.6f,%.6f,%.4f,%.7f,%.4f,%.7f,%.6f,%.6f,%.5f\n"), rootPoint.X,
                                    rootPoint.Y, outward.X, outward.Y, rate, theta, second, angle, main, crossing,
                                    light.G);
    }
    if (record)
    {
        FString dest;
        if (FParse::Value(FCommandLine::Get(), TEXT("ProofDir="), dest) && !dest.IsEmpty())
            FFileHelper::SaveStringToFile(rows, *(dest / TEXT("breakers.csv")),
                                          FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
    }
}

void FValley::seaMist(Geo &vapor, Geo &spray, V eye, V up, V right, V normal)
{
    if (eye.X < 341. || eye.Z > 448.)
        return;
    for (int k = 0; k < breakers.Num(); k++)
    {
        const auto &rock = breakers[k];
        V delta = rock.centre - eye;
        if (delta.SizeSquared() > 426. * 426. || (delta | normal) > 25.)
            continue;
        double range = delta.Size(), energy = smooth(422., 184., range);
        double near = smooth(116., 55., range);
        // Each train rolls through a stretch of coastline. A breaking
        // wave throws a short fan of water out and the wind catches the
        // finer mist, pulling the high end of the plume back over land.
        const auto &site = swash[k];
        if (site.amplitude < .026)
            continue;
        const C light = site.light;
        double period = UE_TWO_PI / site.rate;
        double phase = (clock * site.rate - site.phase + .626) / UE_TWO_PI;
        double age = (phase - FMath::FloorToDouble(phase)) * period;
        // Ballistic droplets return under gravity in seconds, even on
        // a long period swell. Only the gap to the next burst changes.
        double t = age * (CoastalWaves::Fast / UE_TWO_PI);
        if (t > .679)
            continue;
        double arrival = clock - age + .626 / site.rate;
        double combined = site.amplitude + site.interference * cos(site.otherRate * arrival - site.otherPhase);
        double flood = .242 + 1.061 * smooth(.024, 1.69, combined);
        energy *= smooth(.031, .496, combined);
        if (energy < .003)
            continue;
        double size = FMath::Clamp(.563 + .443 * rock.crest, .487, 2.89) * flood;
        V side = rock.axis, forward = site.face;
        V a = site.anchor;
        FRandomStream seed(98032 + 27453 * k);
        auto vary = [&](double x, double y) { return double(seed.FRandRange(x, y)); };
        const V drift = V(-1.629, .563, 0) * size;
        if (t < .477)
        {
            // The sheet remains pinned at the impact. A fast, irregular
            // lip fans out above it, breaks into streaks, then drains.
            for (int blade = 0; blade < 3; ++blade)
            {
                double start = .041 * blade;
                if (t < start)
                    continue;
                double phaseIn = sat((t - start) * 2.59);
                double raise = pow(sat(sin(phaseIn * UE_PI)), .738);
                double scale = size * (1. - .137 * blade);
                double halfWidth = FMath::Min(rock.halfLength * 1.32, 2.18 * size);
                int steps = near > .1 ? 23 : 11;
                for (int j = 0; j <= steps; j++)
                {
                    double u = double(j) / steps, f = 2. * u - 1.;
                    double smoothEdge = sin(UE_PI * u);
                    double jets =
                        .124 * sin(f * 12. + blade * 2.16 + k) + .106 * cos(f * 18. + k * 1.07 + phaseIn * 4.7);
                    double windward = .903 + .193 * sin(f * 3.31 + .87 * blade + k * 21.63);
                    double h = raise * scale * (1.38 - .137 * blade) * (.64 + .54 * smoothEdge + jets) * windward;
                    V shore = a + side * (halfWidth * (.68 * f + .237 * (blade - 1))) + forward * (.16 * blade);
                    for (int row = 0; row < 4; row++)
                    {
                        double v = row / 3.;
                        V q = shore + forward * (scale * v * (.654 + .21 * blade) * raise) +
                              side * (f * scale * .936 * v * v) + drift * (v * phaseIn * phaseIn) * .796;
                        q.Z += v * h - .162 * (1. - v);
                        double alpha = energy * .831 * raise * smooth(.21, 3.27, V::Dist(eye, q)) * smoothEdge;
                        int m = vapor.tex(q, tint(light, 1, alpha), normal, UV(2. + u, v));
                        if (row && j)
                            vapor.quad(m - 5, m - 1, m, m - 4);
                    }
                }
            }
        }
        for (int j = 0; j < 13; j++)
        {
            double u = (t - vary(.0, .11)) * vary(1.841, 2.781);
            double x = vary(-.81, .93), h = vary(.41, 1.423);
            double r = size * (vary(.216, .512) + .79 * u);
            if (u < 0 || u > 1.)
                continue;
            V p = a + side * (x * rock.halfLength) + forward * (size * u * .641) + drift * (u * u * .91);
            p.Z += size * (.116 + u * h + 1.42 * u * (1. - u));
            double alpha =
                energy * .183 * smooth(.0, .16, u) * smooth(1., .21, u) * smooth(.32, 3.1, V::Dist(p, eye));
            C c = tint(light, 1., alpha);
            V w = right * r * 1.419, b = up * (r * 1.073) + forward * (r * .37) + drift * (.07 * u);
            vapor.card(p - w - b, p + w - b, p + w + b, p - w + b, c, c, normal);
        }
        if (near < .002 || t > .556)
            continue;
        for (int j = 0; j < 91; j++)
        {
            double s = age - vary(.0, .23);
            V p = a + side * vary(-rock.halfLength * .863, rock.halfLength * .86);
            V v = Z * (sqrt(19.62 * size) * vary(.312, 1.214)) + forward * vary(.63, 3.273) +
                  side * vary(-1.484, 1.53);
            double radius = vary(.012, .061) * size;
            if (s < 0)
                continue;
            p += v * s + (drift - Z * 4.905) * s * s;
            if (p.Z <= .04)
                continue;
            double strength = near * energy * .715 * smooth(.034, .271, p.Z) * smooth(.41, 1.873, V::Dist(p, eye));
            C c = tint(light, 1., strength);
            V w = right * radius, b = up * radius + (v - Z * (9.81 * s)) * .013;
            spray.card(p - w - b, p + w - b, p + w + b, p - w + b, c, c, normal);
        }
    }
}
