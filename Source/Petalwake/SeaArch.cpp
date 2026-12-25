#include "SeaArch.h"
#include "Valley.h"
#include "RidgeShade.h"
#include "Misc/FileHelper.h"
using namespace Spring;

namespace
{
struct ArchPoint
{
    float x, y, z;
    uint8 nx, ny, nz, shade, shadow, bed, pad[2];
};
static_assert(sizeof(ArchPoint) == 20 && sizeof(SeaArch::Header) == 52);
} // namespace

void SeaArch::load(Geo &g)
{
    TArray<uint8> bytes;
    FString path = FPaths::ProjectContentDir() / TEXT("Valley/Arch.pwv");
    if (!FFileHelper::LoadFileToArray(bytes, *path) || bytes.Num() < int32(sizeof(info)))
        UE_LOG(LogTemp, Fatal, TEXT("Missing %s. See Tools/Geology/arch.py"), *path);
    FMemory::Memcpy(&info, bytes.GetData(), sizeof(info));
    if (FMemory::Memcmp(info.tag, "PWR1", 4) != 0 || info.nx != 345 || info.ny != 185 || info.nz != 197 ||
        info.pitch != .5f || info.points <= 0 || info.tris <= 0 ||
        int64(bytes.Num()) !=
            52 + int64(info.nx) * info.ny * (info.nz + 2) + int64(info.points) * 20 + int64(info.tris) * 12)
        UE_LOG(LogTemp, Fatal, TEXT("Invalid or incomplete sea arch"));
    center = V(info.centerX, info.centerY, 0);
    along = forwardOf(info.bearing);
    across = Z ^ along;
    const uint8 *cursor = bytes.GetData() + sizeof(info);
    field.Append(cursor, info.nx * info.ny * info.nz);
    cursor += field.Num();
    profile.Append(cursor, 2 * info.nx * info.ny);
    cursor += profile.Num();
    g.reserve(info.points, info.tris * 3);
    g.uv.Reserve(info.points);
    for (int k = 0; k < info.points; ++k)
    {
        // The volume has an odd number of cells. Copy to an aligned
        // vertex rather than making an unaligned float pointer.
        ArchPoint q;
        FMemory::Memcpy(&q, cursor, sizeof(q));
        cursor += sizeof(q);
        V p(q.x, q.y, q.z);
        V n = V(2. * q.nx - 255., 2. * q.ny - 255., 2. * q.nz - 255.).GetSafeNormal();
        C encoding(q.nx / 255.f, q.ny / 255.f, q.nz / 255.f, 1.f);
        // Exposure affects the underside much more than the sunny cap.
        // Keep a softer version of the shadow after dynamic shadows end.
        double tint = sat(q.bed * (1. - .19 * q.shadow / 255.) / 255.);
        g.tex(p, encoding, n, UV(sat(q.shade * .0051), -4. - tint));
    }
    for (int k = 0; k < info.tris; ++k)
    {
        int32 tri[3];
        FMemory::Memcpy(tri, cursor, sizeof(tri));
        cursor += sizeof(tri);
        if (uint32(tri[0]) >= uint32(info.points) || uint32(tri[1]) >= uint32(info.points) ||
            uint32(tri[2]) >= uint32(info.points))
            UE_LOG(LogTemp, Fatal, TEXT("Invalid sea arch topology"));
        g.tri(tri[0], tri[1], tri[2]);
    }
}

double SeaArch::distance(V p) const
{
    if (!nearby(p))
        return Outside;
    const V q = local(p);
    // A camera can enter from outside the box while its pivot is still
    // outside. Sample the nearest point on the box, then add the exterior
    // distance in quadrature. This is a lower bound for a solid contained
    // in the box and keeps sphere tracing conservative across the boundary.
    const double a0 = (q.X - info.lowU) * 2., b0 = (q.Y - info.lowV) * 2., c0 = (q.Z - info.lowZ) * 2.;
    double u = FMath::Clamp(a0, 0., info.nx - 1.00001), v = FMath::Clamp(b0, 0., info.ny - 1.00001);
    double z = FMath::Clamp(c0, 0., info.nz - 1.00001);
    const double outside = .25 * (FMath::Square(u - a0) + FMath::Square(v - b0) + FMath::Square(z - c0));
    if (outside >= Outside * Outside)
        return Outside;
    int x = int(u), y = int(v), h = int(z);
    int idx = (h * info.ny + y) * info.nx + x;
    double a = u - x, b = v - y;
    auto row = [&](int k) { return double(field[k]) + a * (int(field[k + 1]) - int(field[k])); };
    auto plane = [&](int k) { return FMath::Lerp(row(k), row(k + info.nx), b); };
    double dist = (FMath::Lerp(plane(idx), plane(idx + info.nx * info.ny), z - h) - 128.) * .125;
    return outside > 0. ? FMath::Min(Outside, sqrt(outside + dist * dist)) : dist;
}

V SeaArch::gradient(V p) const
{
    constexpr double a = .683;
    return V(distance(p + X * a) - distance(p - X * a), distance(p + Y * a) - distance(p - Y * a),
             distance(p + Z * a) - distance(p - Z * a))
        .GetSafeNormal();
}

double SeaArch::cap(V p, bool bottom) const
{
    V q = local(p);
    double u = (q.X - info.lowU) * 2., v = (q.Y - info.lowV) * 2.;
    if (u < 0 || u >= info.nx - 1 || v < 0 || v >= info.ny - 1)
        return bottom ? 1000. : -1000.;
    int i = int(u), j = int(v), idx = 2 * (j * info.nx + i) + int(bottom);
    auto row = [&](int k) { return double(profile[k]) + (u - i) * (int(profile[k + 2]) - int(profile[k])); };
    return FMath::Lerp(row(idx), row(idx + 2 * info.nx), v - j) * info.pitch + info.lowZ;
}

bool SeaArch::useOpening(V p, V ahead, double speed) const
{
    if (p.Z >= 41.)
        return false;
    V q = local(p);
    // Keep the open column when changing direction inside the cavern.
    // A climb under the span must never select the top of the rock.
    if (fabs(q.X - 1.61) < 22.3 && fabs(q.Y) < 26. && p.Z < cap(p, true) + .43 &&
        (p.Z < 31.7 || (fabs(q.Y) < 16. && cap(p, true) < 69.)))
        return true;
    const double turn = ahead | along;
    if (fabs(turn) < .391 || turn * q.Y > 0. || fabs(q.Y) < 19.)
        return false;
    double travel = -q.Y / turn;
    if (travel > speed * 1.47 + 35.)
        return false;
    double lateral = q.X + travel * (ahead | across) - 1.22 - .061 * p.Z;
    double radius = 21.36 - 8.24 * smooth(9., 30., p.Z);
    // Test the near edge as well as the centre of the opening. A diagonal
    // approach may cross the foot of a pillar before reaching the centre.
    double nearEdge = lateral - 24. * (ahead | across) / fabs(turn);
    return fabs(lateral) < radius && fabs(nearEdge) < radius + 1.24 && p.Z < 30.;
}

V SeaArch::corridor(V p, V ahead, double speed) const
{
    if (speed < 1.)
        return ahead;
    V q = local(p);
    const double approach = smooth(56., 22., fabs(q.Y));
    double side = ahead | across, run = ahead | along;
    double x = q.X - 1.1 - .054 * q.Z;
    double width = 17.34 - 5. * smooth(11., 31., q.Z);
    double reach = 4. + .192 * speed;
    // Hold the requested line while it fits. When a late turn or a climb
    // would carry the broom through stone, slide along the open
    // passage until the last buttress has cleared the rider's shoulder.
    double lower = FMath::Clamp((-width - x) / reach, -1., .55);
    double upper = FMath::Clamp((width - x) / reach, -.55, 1.);
    double safe = FMath::Clamp(side, lower, upper);
    double depth = run >= 0. ? q.Y : -q.Y;
    double gate = approach * smooth(36., 17., depth);
    side = FMath::Lerp(side, safe, gate);
    double advance = sqrt(FMath::Max(0., 1. - side * side));
    double smoothSign = FMath::Clamp(run * 6., -1., 1.);
    return across * side + along * FMath::Lerp(run, smoothSign * advance, gate);
}
void SeaArch::guide(V start, V &end, double minZ, double dt, double &lift) const
{
    const double gap = distance(end);
    if (gap > Room + 1.86)
        return;
    // Project the intended substep onto the tangent of the rock before
    // reaching the wall. A pilot with climb held can still move through
    // the opening. On a descent the same rule softens a landing on top.
    V delta = end - start;
    V n = gradient(end);
    double into = FMath::Max(0., -(delta | n));
    double strength = smooth(Room + 1.86, Room + .19, gap);
    V choice = end + n * (into * strength);
    choice.Z = FMath::Max(minZ, choice.Z);
    for (int j = 0; j < 3; ++j)
    {
        const double d = distance(choice);
        if (d >= Room)
            break;
        n = gradient(choice);
        choice += n * FMath::Min(.14, Room + .041 - d);
        choice.Z = FMath::Max(minZ, choice.Z);
    }
    const double allowed = delta.Size() + .006;
    if (V::DistSquared(start, choice) > allowed * allowed)
        choice = start + (choice - start).GetSafeNormal() * allowed;
    // Near a concave corner the normal can change over the substep.
    // Preserve the last clear point rather than crossing a thin edge.
    if (distance(choice) < Room)
    {
        V safe = start, hit = choice;
        for (int j = 0; j < 9; ++j)
        {
            V p = (safe + hit) * .5;
            if (distance(p) >= Room)
                safe = p;
            else
                hit = p;
        }
        choice = safe;
    }
    if (fabs(end.Z - choice.Z) > .00001)
        lift = (choice.Z - start.Z) / dt;
    end = choice;
}

// Trace from the rider towards the camera. Stop on the near side of a
// pillar even if the arm ends in free space on the other side.
double SeaArch::viewDistance(V start, V end) const
{
    V span = end - start;
    double length = span.Size();
    if (!nearby(start, length) || length < .001)
        return length;
    V axis = span / length;
    double s = 0, safe = 0;
    for (int i = 0; i < 55; i++)
    {
        double d = distance(start + axis * s) - .868;
        if (d < .058)
        {
            for (int step = 0; step < 6 && s - safe > .01; step++)
            {
                double middle = (s + safe) * .5;
                if (distance(start + axis * middle) < .926)
                    s = middle;
                else
                    safe = middle;
            }
            return FMath::Max(.01, safe - .046);
        }
        if (s >= length)
            return length;
        safe = s;
        s = FMath::Min(length, s + FMath::Clamp(d * .72, .049, 2.42));
    }
    return s;
}

void FValley::seaGate(RidgeShade &sun)
{
    Geo g;
    arch.load(g);
    sun.add(g);
    seedLedges(g);
    g.upload(make(TEXT("Ground")));
    tide->SetVectorParameterValue(TEXT("GateOrigin"),
                                  C(arch.center.X, arch.center.Y, FMath::DegreesToRadians(arch.info.bearing)));
    // Follow the physical contour at high tide to place the low breakers.
    // The wave mask, sunlight and shade in Littoral use the same surface.
    FRandomStream salt(22674);
    for (int i = 0; i < 2800; ++i)
    {
        V p = arch.world(salt.FRandRange(-79., 79.), salt.FRandRange(-35., 35.), 0.);
        double d = arch.distance(p);
        if (d < .31 || d > 1.24)
            continue;
        V n = arch.gradient(p);
        n.Z = 0.;
        if (!n.Normalize() || arch.distance(p + 2.13 * n) < 1.5)
            continue;
        bool occupied = false;
        for (int j = breakers.Num() - 1; j >= 0; j--)
        {
            if (V::DistSquared2D(p, breakers[j].centre) < 36.)
            {
                occupied = true;
                break;
            }
        }
        if (!occupied)
            breakers.Add({p, Z ^ n, salt.FRandRange(1.46, 3.14), .32, salt.FRandRange(.71, 2.47)});
    }
    UE_LOG(LogTemp, Display, TEXT("Sea arch: %d tris, %d distance samples"), arch.info.tris, arch.field.Num());
}
