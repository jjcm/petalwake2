#pragma once

#include "Watershed.h"

namespace Spring
{
// The measured relief of two outcrops. The planes have different strikes:
// the sedimentary beds follow the coast and the other scan cuts across
// them along the longer diagonal joints. Both are continuous across tiles.
struct RockSections
{
    static constexpr int Side = 512;
    TArray<uint8> bytes;
    RockSections()
    {
        FString file = FPaths::ProjectContentDir() / TEXT("Valley/Limestone.pwv");
        if (!FFileHelper::LoadFileToArray(bytes, *file) || bytes.Num() != Side * Side * 4)
            UE_LOG(LogTemp, Fatal, TEXT("Missing limestone relief at %s. See Tools/stonecuts.py"), *file);
    }
    double sample(double u, double v, int channel) const
    {
        double x = u * Side - .5, y = v * Side - .5;
        int a = FMath::FloorToInt(x), b = FMath::FloorToInt(y);
        auto at = [&](int i, int j) {
            int pixel = (j & (Side - 1)) * Side + (i & (Side - 1));
            return reinterpret_cast<const int16 *>(bytes.GetData())[2 * pixel + channel] / 32767.;
        };
        return FMath::Lerp(FMath::Lerp(at(a, b), at(a + 1, b), x - a),
                           FMath::Lerp(at(a, b + 1), at(a + 1, b + 1), x - a), y - b);
    }
    double displacement(V p, V n) const
    {
        double along = p.Z + .087 * p.Y - .056 * p.X + .77 * sin(p.Y * .064) + 1.9 * sin(p.X * .024 + p.Y * .021);
        double bend = .059 * sin(p.Z * .379 + p.Y * .113) + .106 * cos(.108 * p.X + .047 * p.Y);
        double cross = (p.Y + .36 * p.X) + 2.84 * sin(.046 * p.X + .029 * p.Y);
        double a = sample((cross + p.Z * .127) * .0316, along * -.063 + bend * .162, 0);
        double b = sample((p.X + .312 * p.Y - .213 * p.Z) * .0412, along * -.074 + bend * .213, 0);
        double ledge = FMath::Lerp(a, b, smooth(.29, .81, fabs(n.Y)));
        double fault =
            sample((.786 * p.X + .73 * p.Y - .196 * p.Z) * .023 + bend * .376, along * -.029 + .002 * p.X, 1);
        return .738 * ledge + .91 * fault;
    }
};

// Cut the survey triangles along tilted sedimentary beds. Each break crosses
// entire facets, including their long diagonal edges. The shared index table
// makes adjacent polygons meet, even where a wall is nearly vertical.
class Escarpment
{
    struct Stratum
    {
        double bed, weight;
    };
    Geo &mesh;
    const RockSections &sections;
    const Terrain *snowbank;
    TArray<Stratum> field;
    TMap<uint64, int32> joint;
    static constexpr int Density = 5, TopDensity = 3, HighBand = 24;
    static int indexOf(int group)
    {
        return group <= HighBand ? group * Density : HighBand * Density + (group - HighBand) * TopDensity;
    }

    // A soft band, a nearly level lip and a tough core. The gradient of the
    // height field sets the orientation and local exposure of all three.
    static double contour(int k)
    {
        if (k >= HighBand * Density)
        {
            // Higher strata cut across the slope in two wide planes
            // separated by one eroded recess. Reserve the beveled pair
            // of lips for sea-level strata seen at close range.
            constexpr double high[TopDensity] = {0., .239, .721};
            int above = k - HighBand * Density;
            return HighBand + above / TopDensity + high[above % TopDensity];
        }
        int group = FMath::FloorToInt(double(k) / Density);
        constexpr double f[Density] = {0., .062, .246, .716, .944};
        return group + f[k - group * Density];
    }

    // The glacial cirques and the high flower ridges share a formation.
    // The support fades to zero inside the fully tessellated sectors.
    static double highWall(V p)
    {
        double end = smooth(-1260., -916., p.X) * smooth(502., 311., p.X);
        double reach = smooth(512., 816., fabs(p.Y)) * smooth(1511., 1287., fabs(p.Y));
        return end * reach * smooth(332., 553., p.Z);
    }

    static Stratum material(V p, V n)
    {
        double coast = smooth(618., 842., p.X) * smooth(1532., 1450., p.X) * smooth(886., 698., fabs(p.Y));
        double gorge = smooth(101., 42., fabs(p.X - tributary(p.Y))) * smooth(197., 254., p.Y) *
                       smooth(729., 666., p.Y) * smooth(4.3, 11., fabs(p.X - tributary(p.Y)));
        double saddle = smooth(201., 89., FVector2D(p.X + 684., p.Y + 876.).Size()) * smooth(478., 626., p.Z);
        double weight =
            FMath::Max3(coast, .635 * gorge, .683 * saddle) * smooth(.817, .339, n.Z) * smooth(.13, 3.65, p.Z);
        double limestone = highWall(p);
        weight = FMath::Max(weight, .812 * limestone * smooth(.741, .371, n.Z));
        weight *= smooth(.0, .057, weight);
        double rise = p.Z + .087 * p.Y - .056 * p.X + .77 * sin(p.Y * .064) + 1.9 * sin(p.X * .024 + p.Y * .021);
        // Slow changes in dip and spacing along the coast break the rhythm
        // of successively exposed beds.
        double bed = rise / 8.23 + .304 * sin(rise * .136 + p.X * .021) + .129 * sin(rise * .236 - p.Y * .045);
        bed += .167 * noise(p.X + .16 * p.Z, p.Y, 17.) + .073 * noise(p.X, p.Y + .12 * p.Z, 5.);
        if (p.X < 561. && p.Z > 181.)
        {
            // Match the low formation through the first three beds.
            // Offset the high mass by a steeply inclined joint set.
            double strike = .473 * p.X - .808 * p.Y + .142 * p.Z;
            double normal = .714 * p.X + .475 * p.Y - .193 * p.Z;
            double slump = 5.63 * noise(normal + .063 * p.Z, p.Z, 71.);
            double fault = smooth(-.11, .074, noise(strike, normal, 33.));
            double formation = (rise + .131 * p.X - .181 * p.Y + slump + 2.68 * fault) / 19.381 + 18.01;
            formation += .224 * noise(strike, p.Z, 27.) + .073 * noise(normal, p.Z, 8.6);
            bed = FMath::Lerp(bed, formation, smooth(181., 344., p.Z) * smooth(561., 437., p.X));
        }
        return {bed, weight};
    }

    int intersection(int a, int b, int k)
    {
        if (a > b)
            Swap(a, b);
        // Indices a and b always refer to the original survey tile.
        uint64 key = (uint64(a) << 40) | (uint64(b) << 16) | uint16(k);
        if (auto *id = joint.Find(key))
            return *id;
        double bed = contour(k);
        double t = (bed - field[a].bed) / (field[b].bed - field[a].bed);
        V p = FMath::Lerp(mesh.p[a], mesh.p[b], t) * .01;
        V n = FMath::Lerp(mesh.n[a], mesh.n[b], t).GetSafeNormal();
        UV uv = FMath::Lerp(mesh.uv[a], mesh.uv[b], t);
        C enc((n.X + 1.) * .5, (n.Y + 1.) * .5, (n.Z + 1.) * .5, 0);
        int id = mesh.tex(p, enc, n, uv);
        double weight = FMath::Lerp(field[a].weight, field[b].weight, t);
        field.Add({bed, weight});
        joint.Add(key, id);
        return id;
    }

    void cut(int a, int b, int c)
    {
        if (FMath::Max3(field[a].weight, field[b].weight, field[c].weight) < .00001)
        {
            mesh.i.Append({a, b, c});
            return;
        }
        const double low = FMath::Min3(field[a].bed, field[b].bed, field[c].bed);
        const double high = FMath::Max3(field[a].bed, field[b].bed, field[c].bed);
        int first = indexOf(FMath::FloorToInt(low));
        while (contour(first + 1) <= low)
            ++first;
        if (high <= contour(first + 1))
        {
            mesh.i.Append({a, b, c});
            return;
        }
        const int edge[4] = {a, b, c, a};
        for (int k = first; contour(k) < high; ++k)
        {
            int part[6], count = 0;
            double bottom = contour(k), top = contour(k + 1);
            for (int e = 0; e < 3; e++)
            {
                int i = edge[e], j = edge[e + 1];
                double h = field[i].bed, next = field[j].bed;
                if (h >= bottom && h <= top)
                    part[count++] = i;
                if (h < next)
                {
                    if (h < bottom && next > bottom)
                        part[count++] = intersection(i, j, k);
                    if (h < top && next > top)
                        part[count++] = intersection(i, j, k + 1);
                }
                else
                {
                    if (h > top && next < top)
                        part[count++] = intersection(i, j, k + 1);
                    if (h > bottom && next < bottom)
                        part[count++] = intersection(i, j, k);
                }
            }
            for (int l = 2; l < count; l++)
                mesh.i.Append({part[0], part[l - 1], part[l]});
        }
    }

    void recess(int j)
    {
        double exposure = field[j].weight;
        if (exposure < .00001)
            return;
        double phase = field[j].bed - FMath::FloorToDouble(field[j].bed);
        V a = mesh.p[j] * .01;
        double groove = smooth(.716, .944, phase) + smooth(.246, .062, phase);
        double flare = sin(.71 * a.Z - .064 * a.Y + .035 * a.X);
        double hardness = noise(a.Y + a.X * .36, a.Z * 1.76, 27.);
        double weak = smooth(-.366, .396, hardness + .251 * flare);
        double jointWidth = fabs(noise(a.X - .16 * a.Z, a.Y + .22 * a.Z, 8.26));
        double flake = noise(a.X - .18 * a.Z, a.Y + .22 * a.Z, 2.62);
        double split = smooth(.188, .014, jointWidth);
        V n = mesh.n[j];
        double cast = sections.displacement(a, n);
        double depth =
            .36 + (.137 + .732 * weak) * groove + .437 * split + .16 * flake + .079 * flare - .736 * cast;
        double north = highWall(a);
        double rake = .0;
        if (north > 0.)
        {
            double cross = .714 * a.X + .475 * a.Y - .193 * a.Z;
            double strike = .473 * a.X - .808 * a.Y + .142 * a.Z;
            double fissure = noise(strike + .039 * a.Z, cross, 33.);
            double notch = smooth(.156, .02, fabs(fissure));
            double shear = sections.sample(.0346 * cross, .0371 * a.Z + .014 * strike, 1);
            rake = north * (.627 * notch + .46 * groove + .31 * shear + .326 * split - .437 * cast);
        }
        double inset = exposure * FMath::Clamp(depth + rake, .006, 1.971 + north * .361);
        // Lower the retreat on steep, short triangles to avoid folding a
        // thin projection back over the next intact layer.
        inset *= 1. - .365 * north * smooth(.38, .65, n.Z);
        // All ledges retreat into the original solid. The flight floor is
        // conservative, and the collision surface remains inexpensive.
        mesh.p[j] -= 100. * V(n.X, n.Y, 0) * inset;
        mesh.uv[j].X = FMath::Max(mesh.uv[j].X, sat(.297 * inset + .242 * split * exposure));
    }

    // Use the exposed surface after cutting, with a small amount of
    // smoothing across very skinny triangles on the sides of a joint.
    void fitSurface()
    {
        TArray<V> sum;
        sum.SetNumZeroed(mesh.p.Num());
        for (int j = 0; j < mesh.i.Num(); j += 3)
        {
            int a = mesh.i[j], b = mesh.i[j + 1], c = mesh.i[j + 2];
            if (field[a].weight + field[b].weight + field[c].weight < .001)
                continue;
            V plane = (mesh.p[c] - mesh.p[a]) ^ (mesh.p[b] - mesh.p[a]);
            if ((plane | mesh.n[b]) < 0)
                plane = -plane;
            plane *= FMath::InvSqrt(3680000. + plane.SizeSquared());
            sum[a] += plane;
            sum[b] += plane;
            sum[c] += plane;
        }
        for (int j = 0; j < mesh.p.Num(); ++j)
        {
            double strength = field[j].weight;
            if (strength < .008 || sum[j].IsNearlyZero())
                continue;
            V n = FMath::Lerp(mesh.n[j], sum[j].GetSafeNormal(), .554 * strength).GetSafeNormal();
            mesh.c[j] = C((n.X + 1.) * .5, (n.Y + 1.) * .5, (n.Z + 1.) * .5, 0);
        }
    }

    // The uppermost snow catches direct sun at a grazing angle. A
    // metre-long triangle there can cast a readily visible sawtooth
    // shadow. Interpolate its crest from the surrounding survey with
    // a Catmull-Rom patch, constraining it to the navigation surface.
    double contourHeight(V p) const
    {
        auto cubic = [](double a, double b, double c, double d, double t) {
            return b + .5 * t * (c - a + t * (2. * a - 5. * b + 4. * c - d + t * (3. * (b - c) + d - a)));
        };
        int x = FMath::FloorToInt(p.X), y = FMath::FloorToInt(p.Y);
        auto line = [&](int j) {
            return cubic(snowbank->bedAt(x - 1, j), snowbank->bedAt(x, j), snowbank->bedAt(x + 1, j),
                         snowbank->bedAt(x + 2, j), p.X - x);
        };
        double spline = .025 * cubic(line(y - 1), line(y), line(y + 1), line(y + 2), p.Y - y) - 96.;
        double floorZ = snowbank->height(p.X, p.Y);
        return FMath::Clamp(spline, floorZ - .113, floorZ + .036);
    }

    bool onShoulder(int a) const
    {
        V p = mesh.p[a];
        return p.Z > 72300. && mesh.n[a].Z > .747 && p.X > -88700. && p.X < -39300. && p.Y > -114300. &&
               p.Y < -64900.;
    }

    int bisect(int a, int b)
    {
        bool bank = mesh.p[a].Z > 14900. && mesh.p[b].Z > 14900.;
        if (bank)
        {
            if (!snowbank || !onShoulder(a) || !onShoulder(b))
                return -1;
        }
        else if (field[a].weight + field[b].weight < .158)
            return -1;
        if (a > b)
            Swap(a, b);
        uint64 key = (uint64(a) << 40) | (uint64(b) << 16) | 65535ULL;
        if (auto *id = joint.Find(key))
            return *id;
        V p = (mesh.p[a] + mesh.p[b]) * .005;
        if (bank)
            p.Z = contourHeight(p);
        V n = (mesh.n[a] + mesh.n[b]).GetSafeNormal();
        C enc((n.X + 1.) * .5, (n.Y + 1.) * .5, (n.Z + 1.) * .5, 0);
        int id = mesh.tex(p, enc, n, (mesh.uv[a] + mesh.uv[b]) * .5);
        field.Add(material(p, n));
        joint.Add(key, id);
        return id;
    }

    // Each decision belongs to an edge, not a triangle. Its neighbour
    // takes the same split even on the boundary of a survey tile.
    void refine(int a, int b, int c, bool first = true)
    {
        int ab = bisect(a, b), bc = bisect(b, c), ca = bisect(c, a);
        if (ab < 0 && bc < 0 && ca < 0)
        {
            cut(a, b, c);
            return;
        }
        // On a partially refined triangle the unsplit long edge
        // remains ineligible. A second subdivision is shared by the
        // two children meeting along each new half-metre edge.
        const bool crest = first && snowbank && (onShoulder(a) || onShoulder(b) || onShoulder(c));
        auto face = [&](int u, int v, int w) {
            if (crest)
                refine(u, v, w, false);
            else
                cut(u, v, w);
        };
        if (ab >= 0 && bc >= 0 && ca >= 0)
        {
            face(a, ab, ca);
            face(ab, b, bc);
            face(ca, bc, c);
            face(ab, bc, ca);
            return;
        }
        int corner[3] = {a, b, c}, mid[3] = {ab, bc, ca};
        for (int j = 0; j < 3; ++j)
        {
            int k = (j + 1) % 3, l = (j + 2) % 3;
            if (mid[j] < 0 || mid[l] >= 0)
                continue;
            face(corner[j], mid[j], corner[l]);
            if (mid[k] < 0)
                face(mid[j], corner[k], corner[l]);
            else
            {
                face(mid[j], corner[k], mid[k]);
                face(mid[j], mid[k], corner[l]);
            }
            break;
        }
    }

  public:
    Escarpment(Geo &g, const RockSections &relief, const Terrain *bank = nullptr)
        : mesh(g), sections(relief), snowbank(bank)
    {
    }
    static bool detailedSector(int x, int y)
    {
        return (x >= 512 && x < 1792 && abs(y + Terrain::Chunk) < 1536) ||
               (x >= -512 && x <= 0 && y >= 0 && y < 768) ||
               (x >= -1280 && x <= 256 && ((y >= -1536 && y < -512) || (y >= 512 && y < 1536)));
    }

    static V surveyNormal(const Terrain &land, int x, int y, double h, int step)
    {
        // A shared boundary uses a single normal on the two sides. A
        // displaced edge must have exactly the same cast on both tiles.
        double width = (x % Terrain::Chunk == 0 || y % Terrain::Chunk == 0) ? 2. : step * .86;
        V normal = land.landNormal(x, y, width);
        if (h > 466.)
        {
            // Snow follows the average pitch of a bank. A
            // single steep sample can otherwise expose a
            // regular row of dark triangular cuts through it.
            // Use the same metre scale on both sides of a
            // change in terrain resolution.
            const double span = 4.61;
            V broad = land.landNormal(x, y, span);
            V diagonal = land.landNormal(x - span * .47, y + span * .47, span) +
                         land.landNormal(x + span * .47, y - span * .47, span) +
                         land.landNormal(x + span * .47, y + span * .47, span) +
                         land.landNormal(x - span * .47, y - span * .47, span);
            V filtered = (broad * 3. + diagonal).GetSafeNormal();
            normal = FMath::Lerp(normal, filtered, .89 * smooth(466., 627., h)).GetSafeNormal();
        }
        return normal;
    }

    // The original height field remains a safe flight envelope, but the
    // hem of a grass tuft or the bottom of a pebble needs the actual cut
    // surface. Reconstruct just its triangle, then carry the barycentric
    // point through the same three vertex displacements as the full tile.
    static V anchor(const Terrain &land, const RockSections &rock, V p)
    {
        constexpr int tile = Terrain::Chunk;
        int bx = FMath::FloorToInt(p.X / (tile * 2.)) * tile * 2,
            by = FMath::FloorToInt(p.Y / (tile * 2.)) * tile * 2;
        if (!detailedSector(bx, by))
            return p;
        int step = Terrain::tileStep(FMath::FloorToInt(p.X / tile), FMath::FloorToInt(p.Y / tile));
        int x = FMath::FloorToInt(p.X / step) * step, y = FMath::FloorToInt(p.Y / step) * step;
        Geo g;
        Escarpment patch(g, rock, &land);
        for (int j = 0; j < 4; ++j)
        {
            int a = x + step * (j == 1 || j == 2), b = y + step * (j >= 2);
            V q = land.groundAt(a, b);
            V n = surveyNormal(land, a, b, q.Z, step);
            g.tex(q, C::Black, n, UV::ZeroVector);
            patch.field.Add(material(q, n));
        }
        if (land.opposite(x, y, step))
        {
            if (p.X - x + p.Y - y <= step)
                patch.refine(1, 0, 3);
            else
                patch.refine(1, 3, 2);
        }
        else if (p.X - x > p.Y - y)
            patch.refine(0, 2, 1);
        else
            patch.refine(0, 3, 2);
        for (int j = 0; j < g.i.Num(); j += 3)
        {
            int a = g.i[j], b = g.i[j + 1], c = g.i[j + 2];
            V u = g.p[b] - g.p[a], v = g.p[c] - g.p[a], w = p * 100. - g.p[a];
            double norm = (u ^ v).Z;
            if (fabs(norm) < 1.e-11)
                continue;
            double s = (w ^ v).Z / norm, t = (u ^ w).Z / norm;
            if (s < -.000001 || t < -.000001 || s + t > 1.000001)
                continue;
            patch.recess(a);
            patch.recess(b);
            patch.recess(c);
            V result = (g.p[a] * (1. - s - t) + g.p[b] * s + g.p[c] * t) * .01;
            return {result.X, result.Y, p.Z};
        }
        return p;
    }

    void carve()
    {
        auto source = MoveTemp(mesh.i);
        mesh.i.Reserve(source.Num() * 2);
        field.Reserve(mesh.p.Num() * 2);
        for (int j = 0; j < mesh.p.Num(); j++)
            field.Add(material(mesh.p[j] * .01, mesh.n[j]));
        for (int k = 0; k < source.Num(); k += 3)
            refine(source[k], source[k + 1], source[k + 2]);
        for (int j = 0; j < mesh.p.Num(); j++)
            recess(j);
        fitSurface();
    }
};
} // namespace Spring
