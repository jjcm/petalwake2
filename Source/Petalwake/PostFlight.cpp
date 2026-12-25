#include "Workshop.h"
#include "Soaring.h"
#include "Airflow.h"

namespace
{
void handoff(FValley &valley, double dt)
{
    auto &h = valley.homes;
    if (!h.parcel)
        return;
    if (h.parcelAge > h.parcelDuration + .72 || h.recipient < 0)
    {
        if (h.parcel->IsVisible())
            h.parcel->SetVisibility(false);
        if (h.ribbon->GetProcMeshSection(0))
            h.ribbon->ClearAllMeshSections();
        if (h.magic->GetProcMeshSection(0))
            h.magic->ClearAllMeshSections();
        return;
    }
    // The pack's animated pose is available now. Release at the flap and
    // lead a fast broom so the box can be seen reaching the mailbox.
    if (h.parcelAge == 0.)
        h.source = valley.pack->GetComponentTransform().TransformPosition(V(-35., 9., 42.)) * .01;
    h.parcelAge += dt;
    V end = h.posts[h.recipient].box;
    FRotator camera = valley.cam->GetActorRotation();
    V up = camera.RotateVector(Z), side = camera.RotateVector(Y), n = -camera.Vector();
    Geo silk, glitter;
    const V eye = valley.cam->GetActorLocation() * .01;
    double u = h.parcelAge / h.parcelDuration;
    const double distance = V::Dist(h.source, end);
    const double rise = FMath::Clamp((h.source.Z - end.Z) * .187, -2.26, 4.53);
    // Choose a side at the flap. The package swings out clear of the hat,
    // then rounds the arc to land at the letter slot, even as we bank away.
    const double loop = FMath::Clamp(.22 * distance + 1.2, 1.24, 5.81);
    h.outgoing = FMath::Lerp(h.source, end, .508) + h.launch * loop + Z * (1.98 + rise);
    h.incoming = FMath::Lerp(h.source, end, .86) + h.launch * (loop * .628) + Z * (1.27 + .112 * distance);
    auto arc = [&](double step) { return h.parcelPath(step); };
    V parcel = arc(u);
    double into = smooth(.79, 2.24, (parcel - eye) | (-n));
    double tumble = smooth(.147, .893, u);
    double size = (.071 + 1.222 * smooth(.002, .127, u) * smooth(1., .797, u)) * into;
    FRotator fly(-12. + 23. * sin(6. * u), h.heading + h.spin * (360. * tumble - 9. * sin(UE_PI * u)),
                 h.spin * (-29. * cos(4. * u) + 22. * sin(u * 6.)));
    h.parcel->SetVisibility(u < 1. && size > .012);
    h.parcel->SetWorldLocationAndRotation(parcel * 100, fly);
    h.parcel->SetWorldScale3D(V(FMath::Max(.003, size)));
    const bool caught = u >= 1. && h.parcelAge - dt < h.parcelDuration;
    // Hand this moment to the recipient. Parcel particles stop after
    // .72 s. The resident may keep moving long after the last spark.
    if (caught)
        h.posts[h.recipient].receipt = h.parcelAge - h.parcelDuration;
    if (!valley.proof.IsEmpty() && caught)
    {
        const double error = V::Dist(h.parcel->GetComponentLocation() * .01, end);
        if (error < .005 && h.parcel == h.packages[h.recipient])
        {
            h.arrivals |= 1u << h.recipient;
            UE_LOG(LogTemp, Display, TEXT("Parcel arrival %d of 6, %.3f m to slot"), h.recipient + 1, error);
        }
    }
    C gold = dye(0xffb337), light = dye(0xfff6af);
    // Two fine strands corkscrew around the cubic in its flight plane.
    // Taper at both ends and limit their projected width near the lens.
    if (u < 1.339)
        for (double s : {-1., 1.})
        {
            auto thread = [&](double f) {
                return arc(f) +
                       (.012 + .158 * sin(f * UE_PI)) * (Z * sin(17.8 * f) + h.launch * cos(17.8 * f)) * s;
            };
            double first = FMath::Max(.0, u - .339), last = FMath::Min(1., u);
            for (int j = 0; j <= 31; ++j)
            {
                double t = j / 31., f = FMath::Lerp(first, last, t);
                V p = thread(f);
                double depth = (p - eye) | (-n);
                V tangent = thread(f + .0007) - thread(f - .0007);
                V cross = (tangent ^ n).GetSafeNormal(1.e-12, up);
                double taper = smooth(.0, .55, t) * smooth(1., .917, t) * smooth(1.339, .94, u);
                double fade = smooth(1.19, 4.17, depth) * smooth(.0, .132, f);
                double r = FMath::Clamp(.0056 * depth, .001, .043) * (.41 + .59 * taper);
                C c = tint(blend(gold, light, t), 1., .766 * fade * taper);
                int k = silk.tex(p + cross * r, c, n, UV(.5, .0));
                silk.tex(p - cross * r, c, n, UV(.5, 1.));
                if (j)
                    silk.quad(k - 2, k - 1, k + 1, k);
            }
        }
    auto spark = [&](V p, double r, double strength, C color) {
        // Cap the apparent radius as the flying camera overtakes the box.
        double depth = (p - valley.cam->GetActorLocation() * .01) | camera.Vector();
        if (depth < .53)
            return;
        strength *= smooth(.53, 3.35, depth);
        r = FMath::Min(r, depth * (r > .5 ? .065 : .0096));
        V a = up * r, b = side * r;
        C c = tint(color, 1, sat(strength));
        glitter.card(p - a - b, p - a + b, p + a + b, p + a - b, c, c, n);
    };
    if (u < 1.)
        spark(parcel, .76, .137 * into, light);
    // Flutter at the mouth of the bag as the seal catches the wind.
    if (u < .42)
        for (int i = 0; i < 13; ++i)
        {
            double phase = UE_TWO_PI * i / 13.;
            double k = sat(u * 2.42);
            V delta = up * sin(phase) + side * cos(phase);
            V p = h.source + delta * (.12 + .732 * k) + h.launch * k + Z * (.432 * k);
            spark(p, .036 * (1. + sin(phase * 4.) * .6), .593 * (1. - k), i % 2 ? light : gold);
        }
    FRandomStream seed(458);
    for (int i = 0; i < 82; i++)
    {
        double wave = seed.FRand();
        double t = sat((u - wave) * 1.61);
        V p = arc(wave) + seed.VRand() * (.084 + 1.43 * t) + Z * (t * .93 - t * t * 2.8);
        double f = sin(UE_PI * t);
        if (f > .014)
            spark(p, .018 + .066 * f, .64 * f, i % 3 ? gold : light);
    }
    if (u > 1)
    {
        double t = sat((h.parcelAge - h.parcelDuration) * 1.491);
        spark(end, 1.48 + .815 * t, .622 * (1. - t), light);
        for (int i = 0; i < 35; i++)
        {
            V p = end + seed.VRand() * (.298 + t * 2.12) + Z * (t * 2.568 - t * t * 1.211);
            spark(p, .149, .861 * (1. - t), i % 2 ? light : gold);
        }
    }
    silk.upload(h.ribbon);
    glitter.upload(h.magic);
}
} // namespace

void FValley::sendParcel(int stopIndex)
{
    if (simulationOnly || !pilot->IsVisible())
        return;
    if (homes.parcel)
        homes.parcel->SetVisibility(false);
    homes.parcel = homes.packages[stopIndex];
    V side = Z ^ forwardOf(course);
    double off = side | (homes.posts[stopIndex].box - pos);
    homes.spin = off > .75 ? 1. : -1.;
    homes.launch = side * homes.spin;
    homes.heading = course;
    homes.recipient = stopIndex;
    double forward = velocity | (homes.posts[stopIndex].box - pos).GetSafeNormal();
    homes.parcelDuration = FMath::Clamp(28. / (14.1 + FMath::Max(0., forward)), .386, 1.024);
    homes.parcelAge = 0;
}

void FValley::village(double dt)
{
    FRotator camera = cam->GetActorRotation();
    V eye = cam->GetActorLocation() * .01, side = camera.RotateVector(Y), up = camera.RotateVector(Z);
    Geo smoke, flags;
    homes.sails->SetWorldRotation(homes.mill.Quaternion() *
                                  FRotator(0, 0, 26.23 * clock + 25.6 + 2.8 * sin(clock * .47)).Quaternion());
    homes.lens->SetWorldRotation(FRotator(0, clock * 36.1, 0));
    moor();
    homes.ducks.paddle(*this, dt);
    for (V a : homes.smokestacks)
    {
        double visibility = smooth(681, 312, V::Dist(eye, a));
        if (visibility < .005)
            continue;
        Airflow fresh(a, clock), elder(a, clock - 2.41), oldest(a, clock - 4.19);
        for (int j = 0; j < 31; ++j)
        {
            double f = FMath::Frac(800. + clock * .148 + j / 31. + a.X * .055);
            double r = (.414 + f * 2.867) * (.93 + .136 * sin(j * 32.));
            double wobble = sin(f * 21. - clock * 1.7) + .15 * cos(j * 8.31);
            V wind = (fresh.v * (1. - f) + elder.v * (2. - f) * f + oldest.v * (f * f)) / (1. + f);
            V p = a + Z * (f * 11.625 + .234 * sin(13.62 * j)) + wind * (.562 * f + f * f * 2.269) +
                  Y * (wobble * f * 1.13);
            double alpha = .203 * smooth(.978, .02, f) * visibility;
            C c = tint(dye(0xf1e8d9), 1, alpha);
            V h = up * r, w = side * r * 1.07;
            smoke.card(p - w - h, p + w - h, p + w + h, p - w + h, c, c, -camera.Vector());
        }
    }
    keeper.greet(pos + Z * .63, clock, dt, PostalRound::PostOffice);
    for (int j = 0; j < homes.posts.Num(); j++)
    {
        auto &post = homes.posts[j];
        post.greet(pos + Z * .63, clock, dt, j);
        const Airflow flow(post.mast, clock);
        const V wind = flow.v.GetSafeNormal(), normal = Z ^ wind;
        auto point = [&](double t, double h) {
            double flutter = sin(t * 12.7 - 8.8 * clock + j + .375 * h + .93 * flow.wave);
            double strain = .741 + .259 * flow.gust;
            double f = t * (h == 0 ? .738 : 1.);
            return post.mast + wind * (.147 + f * 2.372 * strain) +
                   Z * (.47 * (h - 1) + f * (.142 * flutter - .817 + .66 * flow.gust)) +
                   normal * (t * .27 * flutter * strain);
        };
        for (int k = 0; k < 16; k++)
            for (int h = -1; h < 1; h++)
            {
                double t = k / 16., u = (k + 1) / 16.;
                C red = dye(j < target ? 0x1f9686 : 0xe83818);
                C pennant = k == 3 || k == 13 ? dye(0xffce54) : red;
                flags.face(point(t, h), point(u, h), point(u, h + 1), point(t, h + 1), pennant);
            }
    }
    homes.snow.condense(*this, smoke);
    smoke.upload(homes.smoke);
    flags.update(homes.pennants);
    handoff(*this, dt);
    door.orders.showParcel(*this);
    birdLife(dt);
}

void FValley::birdLife(double dt)
{
    Geo wings;
    const V eye = cam->GetActorLocation() * .01;
    const V flocks[] = {{859, 262, 158}, {1168, -151, 109}, {1169, -362, 42}, {1413, 65, 19},
                        {1095, 139, 75}, {-298, -85, 179},  {43, 26, 96},     {-150, 340, 216},
                        {246, 155, 124}, {-437, -820, 632}};
    int id = 0;
    for (V center : flocks)
    {
        ++id;
        if (V::DistSquared(eye, center) > 594. * 594.)
            continue;
        for (int j = 0; j < 4 + id % 4; j++)
        {
            bool alpine = id > 5;
            double f = clock * (.169 + .013 * j) + 1.478 * j + id * 1.77;
            double h = .37 * clock + j, rad = 34. + 3.735 * j;
            V a = center + flat(f) * rad + Z * (5.293 * sin(h) - j * 1.926);
            a.Z = FMath::Max(a.Z, floorZ(a.X, a.Y) + 13.201 + 2.811 * j);
            V direction = flat(f + UE_HALF_PI) * (rad * (.169 + .013 * j)) + Z * (1.958 * cos(h));
            double span = (alpine ? .516 : .883) + .153 * sin(3.67 * j);
            double beat = clock * ((alpine ? 21.93 : 16.36) + .473 * j) + j + sin(f * 3.81);
            double effort = smooth(-.51, .33, sin(1.61 * f)) * (.64 + .21 * cos(h));
            Soaring::bird(wings, eye, a, direction, span, .126 + .041 * sin(h), beat, effort, alpine);
        }
    }
    homes.seabirds.Reset();
    if (V::DistSquared(eye, arch.center) < 424. * 424.)
    {
        // Opposing circuits on the seaward pillar. The pair high in
        // the opening crosses well above the three low skimmers.
        for (int j = 0; j < 5; ++j)
        {
            bool high = j >= 3;
            double rate = high ? -.181 : .203;
            double theta = rate * clock + (high ? 1.623 - .137 * j : -.381 - .108 * j);
            double c = cos(theta), s = sin(theta);
            double radius = 44. - (j % 3) * 2.15;
            double reach = 66. + (j % 3) * 6.;
            double rock = high ? 14.26 : 3.079;
            double wobble = 3. * theta + 1.78 * j;
            // Climb with the headland, glide inches over the crests in
            // the middle of the strait, and climb again on a near pass.
            double h = rock + 1.176 * (j % 3) + 1.272 * sin(wobble) + 4.9 * (1. - c);
            V a = arch.world(47. - radius * c, reach * s, h);
            V d = (arch.across * (radius * s) + arch.along * (reach * c) + Z * (3.816 * cos(wobble) + 4.9 * s)) *
                  rate;
            V delta = pos + Z * .49 - a, closing = velocity - d;
            double meet = FMath::Clamp(-(delta | closing) / (closing.SizeSquared() + .001), 0., .79);
            double nearPass = smooth(8.3, 1.86, (delta + meet * closing).Size()) * smooth(.79, .39, meet);
            auto &gull = homes.rookery[j];
            double goal = pilot->IsVisible() ? nearPass * 5.88 : 0.;
            spring(gull.rise, gull.up, goal, goal > gull.rise ? 8.43 : 2.84, dt);
            a.Z += gull.rise;
            d.Z += gull.up;
            double gullBank = (high ? -1. : 1.) * (.172 + .071 * c * c) + .094 * sin(2. * theta + j);
            double stroke = clock * (15.68 + .514 * j) + 2.787 * j + .918 * cos(theta * 4.);
            double effort = .076 + .823 * smooth(-.173, .827, sin(theta * 4.83 + j) + .168 * gull.rise);
            // A separate transform supplies the renderer with the bird's
            // real centre-of-mass velocity, including during a camera pan.
            Geo flight;
            Soaring::bird(flight, eye - a, V::ZeroVector, d, .967 + .089 * sin(j * 7.), gullBank, stroke, effort);
            if (!gull.mesh)
                gull.mesh = make(TEXT("Paint"));
            gull.mesh->SetWorldLocation(a * 100);
            auto *section = gull.mesh->GetProcMeshSection(0);
            if (section && section->ProcVertexBuffer.Num() == flight.p.Num() &&
                section->ProcIndexBuffer.Num() == flight.i.Num())
                flight.update(gull.mesh);
            else
                flight.upload(gull.mesh);
            homes.seabirds.Add(a);
        }
    }
    else
        for (auto &gull : homes.rookery)
            if (gull.mesh && gull.mesh->GetProcMeshSection(0))
                gull.mesh->ClearAllMeshSections();
    wings.upload(homes.birds);
}
