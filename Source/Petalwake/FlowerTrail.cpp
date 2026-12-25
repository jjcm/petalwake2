#include "FlowerTrail.h"
#include "Valley.h"
#include "Wildflower.h"
#include "Airflow.h"
#include "Engine/Texture2D.h"
#include "RHI.h"

using namespace Spring;

namespace
{
constexpr int Width = FlowerTrail::Side;
constexpr double HarvestPitch = .5;

int index(int x, int y)
{
    return (y & (Width - 1)) * Width + (x & (Width - 1));
}

int zone(int x, int y)
{
    return 1 + (8 + FMath::FloorToInt(double(x) / Width)) + 32 * (8 + FMath::FloorToInt(double(y) / Width));
}

int tile(double x)
{
    return FMath::FloorToInt(x / FValley::PlotExtent);
}
} // namespace

Bud::Bud(const FTransform &transform, int plant)
{
    root = FVector3f(transform.GetLocation() * .01);
    V local = flat(plant) * .074 + Z * Wildflower::seed[plant].high;
    tip = FVector3f(transform.TransformPosition(local * 100.) * .01);
    kind = plant;
}

void FlowerTrail::plant(FValley &valley)
{
    map.SetNumZeroed(Side * Side);
    TConstArrayView64<uint8> initial(reinterpret_cast<const uint8 *>(map.GetData()), map.Num() * sizeof(FFloat16Color));
    texture = UTexture2D::CreateTransient(Width, Width, PF_FloatRGBA, NAME_None, initial);
    texture->SRGB = false;
    texture->AddressX = texture->AddressY = TA_Clamp;
    texture->Filter = TF_Nearest;
    texture->NeverStream = true;
    texture->UpdateResource();
    valley.flowerWind->SetTextureParameterValue(TEXT("Harvest"), texture);
    auto *ground = CastChecked<UMaterialInstanceDynamic>(valley.material(TEXT("Ground")));
    ground->SetTextureParameterValue(TEXT("Harvest"), texture);
}

void FlowerTrail::reset(double clock)
{
    // Discard old passages by date. A camera move never clears the
    // history. A fresh run or independent photographic take can.
    epoch = clock + .001;
    lastCut = -100.;
    carried = 0;
    columns.track.Reset();
    random.Reset();
}

void FlowerTrail::upload(int x, int y, int width, int height)
{
    int px = x & (Side - 1), py = y & (Side - 1);
    // A strip can cross the east or north seam of the rolling atlas.
    if (px + width > Side)
    {
        upload(x, y, Side - px, height);
        upload(x + Side - px, y, width - (Side - px), height);
        return;
    }
    if (py + height > Side)
    {
        upload(x, y, width, Side - py);
        upload(x, y + Side - py, width, height - (Side - py));
        return;
    }
    constexpr int bytes = sizeof(FFloat16Color);
    const int stride = width * bytes;
    uint8 *copy = static_cast<uint8 *>(FMemory::Malloc(height * stride));
    for (int row = 0; row < height; ++row)
        FMemory::Memcpy(copy + row * stride, map.GetData() + index(px, py + row), stride);
    auto *region = new FUpdateTextureRegion2D(px, py, 0, 0, width, height);
    texture->UpdateTextureRegions(0, 1, region, stride, bytes, copy, [](uint8 *pixels, const FUpdateTextureRegion2D *r) {
        FMemory::Free(pixels);
        delete r;
    });
}

void FlowerTrail::sweep(FValley &valley, V from, double dt)
{
    // Use the petals still caught in the two columns on the last tick.
    // Once a sustained run fills the wake, let the old petals spiral out
    // before adding the extra shower from a dense patch of blossoms.
    const double room = smooth(330., 150., double(carried));
    plucked = lifted = newCells = rebloom = carried = spinLeft = spinRight = 0;
    highest = 0.;
    V to = valley.pos;
    V line = to - from;
    const double travel = line.Size2D(), pace = travel / dt, now = valley.clock;
    double drive = MeadowWind::lift(pace);
    double low = smooth(4.21, 1.16, valley.altitude);
    bool ledge = valley.arch.nearby(to) && to.Z > 18.;
    if (ledge)
        low = FMath::Max(low, smooth(4.21, 1.16, valley.arch.distance(to)));
    double energy = drive * low;
    bool cut = valley.door.flying() && to.Z < 759. && energy > .004 && (!valley.onWater || ledge) &&
               valley.pilot->IsVisible();
    C state(now, epoch, (cut || now - lastCut < 18.) ? 1.f : 0.f);
    C past(now - dt, epoch, state.B);
    valley.flowerWind->SetVectorParameterValue(TEXT("Regrowth"), state);
    valley.flowerWind->SetVectorParameterValue(TEXT("OldRegrowth"), past);
    CastChecked<UMaterialInstanceDynamic>(valley.material(TEXT("Ground")))->SetVectorParameterValue(TEXT("Regrowth"), state);
    columns.update(valley, dt);
    if (!cut)
        return;
    const V axis(line.X / travel, line.Y / travel, 0.);
    const V across = Z ^ axis;
    const double fast = smooth(20., 62., pace);
    const double radius = (.68 + 1.19 * drive + 1.31 * fast) * sqrt(energy);
    const double pad = radius + .73;
    const int x0 = FMath::FloorToInt((FMath::Min(to.X, from.X) - pad) / HarvestPitch);
    const int y0 = FMath::FloorToInt((FMath::Min(to.Y, from.Y) - pad) / HarvestPitch);
    const int x1 = FMath::FloorToInt((FMath::Max(to.X, from.X) + pad) / HarvestPitch);
    const int y1 = FMath::FloorToInt((FMath::Max(to.Y, from.Y) + pad) / HarvestPitch);
    // Use full precision on the CPU. Two halves encode the large and
    // small parts of the timestamp separately for long evening flights.
    const int block = FMath::FloorToInt(now / 16.);
    FFloat16Color mark(C(block, now - block * 16., 0.f, 0.f));
    const int w = x1 - x0 + 1, h = y1 - y0 + 1;
    if (w > 96 || h > 96)
        return; // Repositioned in one frame.
    TArray<uint8, TInlineAllocator<1024>> struck;
    struck.SetNumZeroed(w * h);
    int xmin = x1, ymin = y1, xmax = x0, ymax = y0;
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++)
        {
            V center((x + .5) * HarvestPitch, (y + .5) * HarvestPitch, from.Z);
            double along = (center - from) | axis;
            double sideways = (center - from) | across;
            double edge = radius * (1. + .076 * sin(center.X * 2.19 + .77 * center.Y)
                                        + .05 * sin(center.X * 1.04 - 2.52 * center.Y));
            // Pluck behind the rider. A leading disk would make a hole
            // in front of her before the flowers actually meet the broom.
            if (along < -.28 || along > travel + .023 || fabs(sideways) > edge)
                continue;
            double z = from.Z + line.Z * sat(along / travel);
            auto &record = map[index(x, y)];
            C old = record.GetFloats();
            double date = old.R * 16. + old.G;
            if (old.A == zone(x, y) && fabs(old.B - z) < 4.8 && date >= epoch)
            {
                if (now - date < 12.6)
                    continue;
                rebloom++;
            }
            mark.B = float(z);
            mark.A = float(zone(x, y));
            record = mark;
            struck[(y - y0) * w + x - x0] = 1;
            newCells++;
            xmin = FMath::Min(x, xmin);
            ymin = FMath::Min(y, ymin);
            xmax = FMath::Max(x, xmax);
            ymax = FMath::Max(y, ymax);
        }
    if (!newCells)
        return;
    lastCut = now;
    upload(xmin, ymin, xmax - xmin + 1, ymax - ymin + 1);

    auto roll = [&](double a, double b) { return double(random.FRandRange(a, b)); };
    TArray<const Bud *, TInlineAllocator<192>> headsHere;
    auto pick = [&](const TArray<Bud> &heads) {
        for (const auto &bud : heads)
        {
            int x = FMath::FloorToInt(bud.root.X / HarvestPitch) - x0;
            int y = FMath::FloorToInt(bud.root.Y / HarvestPitch) - y0;
            if (x < 0 || x >= w || y < 0 || y >= h || !struck[y * w + x])
                continue;
            if (fabs(map[index(x + x0, y + y0)].B.GetFloat() - bud.root.Z) < 4.69)
                headsHere.Add(&bud);
        }
    };
    for (int x = tile(xmin * HarvestPitch); x <= tile((xmax + 1) * HarvestPitch); ++x)
        for (int y = tile(ymin * HarvestPitch); y <= tile((ymax + 1) * HarvestPitch); ++y)
        {
            FIntPoint coord(x, y);
            if (auto *plot = valley.fields.Find(coord))
                pick(plot->buds);
            if (auto *patch = ledges.Find(coord))
                pick(*patch);
        }
    plucked = headsHere.Num();
    // Limit close, individually shaded petals per swept metre, not
    // per frame. Stratify across all the clumps so the far side of a
    // plot or the last species never loses its share of the plume.
    double quota = newCells * .25 * (6.86 + 2.01 * drive + 1.13 * fast) * sqrt(energy) / (2. * radius);
    // A dense pocket of standing flowers should send up more petals
    // than the same stretch of sparse turf. Give heavy clumps a share
    // of the wake only at speed and keep the cost bounded per metre.
    quota += room * FMath::Min(.443 * quota, .248 * plucked * energy) * smooth(.217, .701, drive);
    double perStem = FMath::Min(1. + 1.087 * energy, quota / FMath::Max(1, plucked));
    double credit = roll(0., 1.);
    for (const Bud *head : headsHere)
    {
        const auto &bud = *head;
        V p(bud.tip);
        double station = sat(((V(bud.root) - from) | axis) / travel);
        V passage = from + station * line;
        const auto &floret = Wildflower::seed[bud.kind];
        double offset = (p - passage) | across;
        V outward = offset < 0. ? -across : across;
        // Gather the heads in a narrow rotating column on each side.
        // A clump gives up several petals, with the same pigment and
        // size distribution as the blossoms on that actual stem.
        double load = energy * (.93 + .07 * sin(3.1 * passage.X - passage.Y));
        credit += perStem;
        int count = int(credit);
        credit -= count;
        V lift = Airflow(p, now).v * .012;
        for (int k = 0; k < count && valley.flies.Num() < 2650; ++k)
        {
            V tip = p + lift + flat(roll(0., UE_TWO_PI)) * roll(.02, .14) + Z * roll(-.08, .052);
            V center = tip + outward * ((.71 + .43 * fast) * sqrt(load) - .74 * fabs(offset))
                           + Z * (.626 + .322 * fast + roll(-.169, .17));
            V drift = (axis * pace + Z * FMath::Clamp(line.Z / dt, -31., 31.)) * roll(.776, .964);
            C color = tint(dye(floret.pigment), roll(.93, 1.28));
            double size = FMath::Clamp(floret.radius * roll(.813, 1.35), .035, .091);
            Fleck petal{tip, drift + 6.1 * Z, color, roll(.78, 1.51), size, false, Spark::Petal};
            petal.plant = bud.kind;
            petal.phase = roll(0., UE_TWO_PI);
            petal.outward = outward;
            petal.age = -dt * station;
            petal.center = center;
            petal.drift = drift;
            petal.pressure = (.286 + .714 * load) * (.583 + .417 * fast);
            petal.radius = (.298 + .562 * petal.pressure) * roll(.743, 1.164);
            valley.flies.Add(petal);
            ++lifted;
        }
    }
}

void FlowerTrail::advance(Fleck &f, double dt, double time)
{
    if (dt < 1.e-7)
        return;
    // Each packet inherits the tangent of its own piece of the path.
    // Integrate the free stream and angular decay over elapsed time,
    // including the fractional frame on which a stem was stripped.
    const double end = f.age, start = end - dt;
    const Airflow air(f.p, time);
    const V out = f.outward;
    auto integral = [&](double k) { return (exp(-k * start) - exp(-k * end)) / k; };
    double coast = integral(.826 + .612 * (1. - f.pressure));
    V current = air.v * (.027 + .217 * end);
    V radial = f.p - f.center;
    double u = radial | out, z = radial.Z;
    double r = sqrt(u * u + z * z);
    double pulse = .28 * sin(f.phase) + .19 * air.wave;
    double sweep = (11.85 + 11.36 * f.pressure + pulse) * (integral(1.384) - .632 * integral(19.2));
    double theta = atan2(z, u) + sweep;
    double radius = FMath::Lerp(r, f.radius * (1. + .141 * end), follow(9.76, dt));
    V headway = f.drift * coast + current * dt;
    f.center += headway + out * ((.56 + .24 * f.pressure) * dt) +
                Z * ((5.11 + f.pressure * 2.2) * integral(8.84) + .37 * dt);
    V swirl = f.center + (cos(theta) * out + sin(theta) * Z) * radius;
    V stream = air.v * .618 + (.84 + 1.173 * air.gust) * flat(f.phase + time * 7.) +
               Z * (-1.61 + 1.21 * cos(f.phase + end * 6.73));
    double free = smooth(.244 + .2 * f.pressure, .621 + .188 * f.pressure, end);
    V drift = stream * dt + (f.v - stream) * (follow(6.2, dt) / 6.2);
    V delta = FMath::Lerp(swirl - f.p, drift, free);
    f.p += delta;
    f.v = delta / dt;
    if (free < .5)
    {
        ++carried;
        // The right and left axes are opposite, so positive local
        // circulation must produce opposite world angular momenta.
        double spin = u * (delta.Z - headway.Z) - z * ((delta - headway) | out);
        if (spin > 0.)
        {
            if (((out ^ Z) | f.drift) > 0.)
                ++spinRight;
            else
                ++spinLeft;
        }
        highest = FMath::Max(highest, f.p.Z - f.center.Z + f.radius);
    }
}

void Slipstream::update(const FValley &valley, double dt)
{
    double now = valley.clock;
    int first = 0;
    while (first < track.Num() && now - track[first].time > .492)
        first++;
    if (first)
        track.RemoveAt(0, first, EAllowShrinking::No);
    double pace = valley.velocity.Size2D();
    double kick = valley.door.flying() ? MeadowWind::lift(pace) * (.37 + .63 * smooth(33., 64., pace)) : 0.;
    double energy = kick * (.138 + .862 * smooth(5.42, 1.45, valley.altitude));
    if (valley.onWater)
        energy *= .26;
    if (energy <= .002 && (track.IsEmpty() || track.Last().energy <= .002))
        return;
    V forward = valley.velocity.GetSafeNormal(1.e-10, forwardOf(valley.course));
    V side = (Z ^ forward).GetSafeNormal(1.e-12, Y);
    V up = forward ^ side;
    V collar = valley.pos - forward * .77 + up * .055;
    Slice next{collar, side, up, energy, now};
    if (!track.IsEmpty() && now - track.Last().time < dt + .001)
    {
        Slice a = track.Last();
        int steps = FMath::Clamp(FMath::CeilToInt(dt * 155.), 1, 16);
        for (int n = 1; n < steps; ++n)
        {
            double t = double(n) / steps;
            track.Add({FMath::Lerp(a.center, collar, t), FMath::Lerp(a.right, side, t), FMath::Lerp(a.up, up, t),
                       FMath::Lerp(a.energy, energy, t), FMath::Lerp(a.time, now, t)});
        }
    }
    track.Add(next);
}

void Slipstream::draw(Geo &glints, Geo &vapor, const V &eye, const V &ahead, double time) const
{
    // Two sheets of sunlit pollen. The helix broadens as it leaves
    // the bristles, travelling through each recorded bend of the path.
    // UVs keep a soft edge even in a close tracking shot.
    for (double side : {-1., 1.})
        for (int strand = 0; strand < 3; strand++)
        {
            Geo &mesh = strand ? glints : vapor;
            V prior = V::ZeroVector;
            int prev = -1;
            double last = 0.;
            for (const Slice &s : track)
            {
                double age = time - s.time;
                double rate = smooth(.0, .093, age);
                double spin = time * 8.93 + .47 * side + (strand == 2 ? 2.27 : .21 * strand) +
                              3.61 * rate + 41.6 * age + .27 * sin(s.time * 13.19);
                double radius = (.171 + .646 * rate + .538 * age) * (strand == 1 ? .95 : 1.);
                V outward = s.right * side;
                V radial = outward * sin(spin) - s.up * cos(spin);
                V p = s.center + outward * (.38 + .976 * rate + .864 * age) +
                      s.up * (.411 * rate + .136 * age) + radius * radial;
                double depth = (p - eye) | ahead;
                if (depth < .34 || s.energy < .004)
                {
                    prev = -1;
                    continue;
                }
                if (s.time - last > .041)
                    prev = -1;
                V tangent = prev >= 0 ? p - prior : (s.up ^ s.right);
                V normal = (eye - p).GetSafeNormal(1.e-12, -ahead);
                V offset = (tangent ^ normal).GetSafeNormal(1.e-12, s.up);
                double drape = (.714 + .286 * cos(spin * 1.36 + side + 1.7 * strand));
                double gain = smooth(.001, .026, age) * smooth(.46, .178, age) * s.energy * smooth(.46, 1.9, depth);
                double width = (strand ? (strand == 2 ? .013 : .028 + .026 * rate) : .176 + .44 * age) * drape;
                double alpha = gain * (strand ? (strand == 2 ? .369 : .466) : .227) * drape;
                C c = strand == 2 ? C(1., .689, .297, alpha) : C(.68, .916, 1., alpha);
                int m = mesh.tex(p - offset * width, c, normal, UV(.5, 0.));
                mesh.tex(p + offset * width, c, normal, UV(.5, 1.));
                if (prev >= 0)
                    mesh.quad(prev, prev + 1, m + 1, m);
                prev = m;
                prior = p;
                last = s.time;
            }
        }
}
