#include "Valley.h"
#include "SilkTrim.h"
#include "Misc/Crc.h"
#include "Misc/FileHelper.h"
#include "NeDO/LearnedStep.h"

using namespace Spring;

namespace
{
// Both ribbons are cut from one piece of silk. Use denser shaded geometry
// between the warp threads. There are 96 physical nodes on the two panels.
struct Panel
{
    int start;
    int links;
    double reach;
    double side;
    int row(int i) const { return start + i * 3; }
    double span() const { return reach / links; }
    // Both layers wrap the same shoulder. The longer tail is on top.
    // Leave room for the short panel all the way across the first rib,
    // particularly where the arm and the collar meet at a tight angle.
    double lining(double i) const { return side > 0. ? .0094 * smooth(4.85, 1.34, i) : .0; }
    double width(double fraction) const
    {
        return (.0108 + .023 * smooth(0., .166, fraction) + .0052 * sin(UE_PI * fraction)) *
               (1. - .15 * fraction * fraction);
    }
};
constexpr Panel Cut[] = {{0, 13, .739, -1.}, {42, 17, .984, 1.}};
constexpr int N = 96;
static_assert(N <= NeDO::Capacity && Cut[1].start + 3 * (Cut[1].links + 1) == N);

struct SilkWeights
{
    TArray<float> values;
    SilkWeights()
    {
        if (FParse::Param(FCommandLine::Get(), TEXT("StringScarf")))
            return;
        TArray<uint8> bytes;
        uint32 header[4] = {};
        constexpr uint32 size = NeDO::Parameters * sizeof(float);
        if (FFileHelper::LoadFileToArray(bytes, *(FPaths::ProjectContentDir() / TEXT("Valley/Thread.pwv"))) &&
            bytes.Num() == int(sizeof(header) + size))
            FMemory::Memcpy(header, bytes.GetData(), sizeof(header));
        if (FMemory::Memcmp(header, "NDO1", 4) || header[1] != NeDO::Width || header[2] != size ||
            header[3] != NeDO::Checksum ||
            FCrc::MemCrc32(bytes.GetData() + sizeof(header), size) != NeDO::Checksum)
        {
            UE_LOG(LogTemp, Warning, TEXT("Invalid NeDO weight archive. Using the ribbon chain."));
            return;
        }
        values.SetNumUninitialized(NeDO::Parameters);
        FMemory::Memcpy(values.GetData(), bytes.GetData() + sizeof(header), size);
        UE_LOG(LogTemp, Display, TEXT("Loaded NeDO for Lark's clothing (%d parameters)"), NeDO::Parameters);
    }
};

struct Fibre
{
    int a, b;
    double rest, rigidity;
};

struct Stencil
{
    int a, b, c;
    double bend;
};

V readVector(const float *xyz, int index)
{
    return V(xyz[3 * index], xyz[3 * index + 1], xyz[3 * index + 2]);
}
void putVector(float *xyz, int index, V p)
{
    xyz[3 * index] = p.X;
    xyz[3 * index + 1] = p.Y;
    xyz[3 * index + 2] = p.Z;
}
} // namespace

const float *NeDO::model()
{
    static const SilkWeights weights;
    return weights.values.IsEmpty() ? nullptr : weights.values.GetData();
}

// State carried from one accepted step to the next. Scratch buffers,
// the immutable mesh and actual iteration costs stay with the surface.
struct SilkHistory
{
    V point[N], v[N], anchor = V::ZeroVector;
    FQuat neck = FQuat::Identity;
    NeDO::Memory memory;
};

struct SilkSurface : SilkHistory
{
    NeDO::Mesh grid;
    NeDO::Inference network;
    TArray<Fibre> springs;
    TArray<Stencil> bending;
    V predicted[N], work[N], grad[N], pattern[N];
    float derivative[N * 3];
    int softResets = 0, rounds = 0;
    double limit = 0., accepted = 0., tried = 0.;
    bool ready = false;
    TOptional<ScarfFit> lastFit;
    static constexpr int Binding = 22;
    V seam[2][Binding][SilkTrim::Columns + 1];
    bool seamReady = false;

    SilkSurface()
    {
        grid.init(N);
        for (Panel p : Cut)
        {
            // Springs use both bias directions. The message graph has
            // the physical triangular connectivity, plus its self loops.
            for (int i = 0; i <= p.links; ++i)
                for (int k = 0; k < 3; ++k)
                {
                    int a = p.row(i) + k;
                    grid.pinned[a] = (i < 2);
                    const double u = double(i) / p.links;
                    pattern[a] = V(p.span() * i, (k - 1) * p.width(u), .0);
                    auto sew = [&](int b, double strength, bool edge = true) {
                        springs.Add({a, b, V::Dist(pattern[a], pattern[b]), strength});
                        if (edge && !grid.connect(a, b))
                            UE_LOG(LogTemp, Fatal, TEXT("Invalid silk pattern edge"));
                    };
                    if (k)
                        sew(a - 1, 52000.);
                    if (i)
                    {
                        sew(a - 3, 63000.);
                        if (k)
                            sew(a - 4, 18400.);
                        if (k < 2)
                            sew(a - 2, 18400., false);
                    }
                    if (i > 1)
                        bending.Add({a - 6, a - 3, a, 740. + 1580. * smooth(.31, .08, u)});
                    if (k == 2)
                        bending.Add({a - 2, a - 1, a, 1880.});
                }
        }
    }

    void lay(const ScarfFit &fit, double load, bool reset)
    {
        const V shift = fit.tie - anchor;
        // The reinforced fabric at the neck turns with the knot. Transport
        // its angular displacement as well as its position. A loose tail is
        // free to lag behind, especially when a fall turns the body over.
        FQuat swivel = reset ? FQuat::Identity : fit.spine * neck.Inverse();
        neck = fit.spine;
        const double stream = smooth(.082, .71, load);
        if (reset)
            memory = NeDO::Memory{};
        for (Panel p : Cut)
        {
            // The two ends leave the folded knot together. The reinforced
            // fold is sewn along the collar even when the rider ducks.
            V loose = fit.spine.RotateVector(V(-.535, .841, .055));
            V blown = fit.spine.RotateVector(V(-.78, .63, .006));
            V tangent = FMath::Lerp(loose, blown, stream).GetSafeNormal(1.e-12, Y);
            // The folded knot yields along the collarbone before the
            // shoulder meets the bank. Look two rows ahead of the
            // stitching. A knot aimed into the soil would feed both
            // layers into the same compressed loop as she rolls.
            if (fit.rolling > .0 && fit.skirt.floorPatch.active)
            {
                constexpr double run = .148;
                const V tip = fit.tie + tangent * run;
                const V correction = fit.skirt.floorPatch.lift(tip, .041) - tip;
                const V rise = fit.spine.RotateVector(Z);
                const V slip = correction - rise * (.79 * (rise | correction));
                tangent = (tangent + slip * (7.21 * smooth(.0, .64, fit.rolling))).GetSafeNormal(1.e-10, tangent);
            }
            V across = (fit.spine.RotateVector(Z) ^ tangent).GetSafeNormal(1.e-12, -Y);
            V normal = across ^ tangent;
            V offset = (.0093 * p.side) * (-normal + .119 * across);
            V center = fit.tie + offset;
            for (int i = 0; i <= p.links; ++i)
            {
                double u = double(i) / p.links;
                const double sewn = smooth(.309, .045, i * p.span());
                // A startled tuck can carry a shoulder several stitch
                // lengths per frame. Transport the covered fabric in the
                // rolling frame to keep it on the original side of the
                // sleeve. The ends still move freely under their own load.
                const double tucked = smooth(.0, .84, fit.rolling);
                const double coverage = FMath::Lerp(.36 * sewn, .894 - .616 * u, tucked);
                const FQuat transport = FQuat::Slerp(FQuat::Identity, swivel, coverage);
                const double carry = FMath::Lerp(.91 - .63 * smooth(.066, .62, u), .967 - .337 * u, tucked);
                if (i && (i < 2 || reset))
                {
                    V hang = V(-.104 - .157 * p.side, .026 + .086 * p.side, -1.);
                    V fall = FMath::Lerp(hang, V(-1., .064 - .067 * p.side, .076 + .143 * p.side), stream);
                    V next =
                        FMath::Lerp(tangent, fall, smooth(.064, .246, i * p.span())).GetSafeNormal(1.e-12, -Z);
                    across = FQuat::FindBetweenNormals(tangent, next).RotateVector(across);
                    tangent = next;
                    normal = across ^ tangent;
                    center += tangent * p.span();
                    center = fit.outside(center, (i == 1 ? .005 : .024) + p.lining(i));
                }
                for (int k = 0; k < 3; ++k)
                {
                    const int j = p.row(i) + k;
                    if (reset || grid.pinned[j])
                    {
                        point[j] = center + across * ((k - 1) * p.width(u)) + normal * (.0026 * (k == 1));
                        if (i)
                            point[j] = fit.outside(point[j], .004 + p.lining(i));
                        v[j] = V::ZeroVector;
                    }
                    else
                    {
                        // Keep the knots sewn to the actor during a jump,
                        // letting the loose ends lag a turning shoulder.
                        point[j] = anchor + transport.RotateVector(point[j] - anchor) + shift * carry;
                        v[j] = transport.RotateVector(v[j]);
                    }
                }
            }
        }
        anchor = fit.tie;
        ready = true;
    }

    void projectAir(const ScarfFit &fit, V gravity, V flow, double time, double load, double bank, double lift,
                    double h)
    {
        const double stream = load * load;
        const double shelter = smooth(0., 3.5, flow.Size());
        const V drift = flow.GetClampedToMaxSize(6.) * V(.72, 1.37, .88);
        for (Panel p : Cut)
            for (int i = 0; i <= p.links; ++i)
            {
                const double u = double(i) / p.links;
                const int a = p.row(i);
                const V span = (point[a + 2] - point[a]).GetSafeNormal(1.e-12, Y);
                const V tangent =
                    (point[p.row(FMath::Min(p.links, i + 1)) + 1] - point[p.row(FMath::Max(0, i - 1)) + 1])
                        .GetSafeNormal(1.e-12, -Z);
                const V normal = span ^ tangent;
                // Turbulent air slides past the two free edges at different
                // speeds. Pressure depends on the live angle of the cloth.
                double phase = time * (4.87 + load * 6.39) - p.span() * i * (8.69 + 2.2 * p.side);
                V wake(-1.78 - 1.79 * p.side - stream * 48.,
                       .682 + .64 * p.side + stream * (6.1 - 5.37 * p.side + 15.3 * bank),
                       (10.01 + 4.14 * p.side + 8.06 * lift) * stream);
                wake += V(.12, sin(.632 * phase + 1.47 * p.side),
                          sin(phase + p.side) + .256 * sin(phase * 2.11 + .771)) *
                        (.61 * shelter + 15.74 * load);
                wake = drift * (.267 + .526 * u) + wake * (.47 + .53 * smooth(.0, .52, u));
                for (int k = 0; k < 3; ++k)
                {
                    int j = a + k;
                    if (grid.pinned[j])
                    {
                        predicted[j] = work[j] = point[j];
                        continue;
                    }
                    double d = (wake | normal);
                    V pressure = wake + normal * (.373 * d + (k - 1) * (.48 * shelter + load * 6.61) *
                                                                 sin(.836 * phase + .462 * p.side));
                    const V velocity = v[j] * exp(-h * (3.8 + 4.3 * load)) + (gravity * 9.81 + pressure) * h;
                    predicted[j] = point[j] + velocity * h;
                    work[j] = fit.outside(predicted[j], .007);
                }
            }
    }

    void energy(double h)
    {
        // Mass-normalized incremental potential for implicit Euler.
        // Each family has its own stiffness. Bending energy couples three
        // successive points, allowing the scarf to crease without stretching.
        for (int j = 0; j < N; ++j)
            grad[j] = (work[j] - predicted[j]) / (h * h);
        for (const Fibre &s : springs)
        {
            const V d = work[s.b] - work[s.a];
            const V impulse = d * (s.rigidity * (1. - s.rest / FMath::Max(1.e-6, d.Size())));
            grad[s.b] += impulse;
            grad[s.a] -= impulse;
        }
        for (const Stencil &b : bending)
        {
            V stress = (work[b.a] + work[b.c] - 2. * work[b.b]) * b.bend;
            grad[b.a] += stress;
            grad[b.b] -= 2. * stress;
            grad[b.c] += stress;
        }
        for (int i = 0; i < N; ++i)
            putVector(derivative, i, grad[i] * .00037);
    }

    void separate(int layer)
    {
        const Panel &a = Cut[layer], &b = Cut[1 - layer];
        // Closest points on the opposite continuous panel. Project on a
        // centreline first, then interpolate the two neighboring ribs.
        // A signed gap keeps the layers in order as they leave the knot.
        for (int i = 2; i <= a.links; ++i)
        {
            int row = a.row(i);
            for (int k = 0; k < 3; ++k)
            {
                V &source = work[row + k];
                int closest = 0;
                double u = 0., best = .072 * .072;
                for (int other = 0; other < b.links; ++other)
                {
                    int m = b.row(other) + 1;
                    if (V::DistSquared(source, work[m]) > .0225)
                        continue;
                    V along = work[m + 3] - work[m];
                    double t = sat(((source - work[m]) | along) / FMath::Max(.00001, along.SizeSquared()));
                    double d = V::DistSquared(source, work[m] + t * along);
                    if (d < best)
                    {
                        closest = m;
                        u = t;
                        best = d;
                    }
                }
                if (!closest)
                    continue;
                auto rib = [&](int j) { return FMath::Lerp(work[j], work[j + 3], u); };
                V middle = rib(closest);
                V warp = work[closest + 3] - work[closest];
                V width = (rib(closest + 1) - rib(closest - 1)) * .5;
                double h = ((source - middle) | width) / FMath::Max(.00001, width.SizeSquared());
                if (fabs(h) > 1.37)
                    continue;
                double t = FMath::Clamp(h, -1., 1.);
                V corner = rib(closest + (t < 0. ? -1 : 1));
                V pointOnSheet = FMath::Lerp(middle, corner, fabs(t));
                V sep = source - pointOnSheet;
                V n = (warp ^ width).GetSafeNormal(1.e-12, Z) * a.side;
                double distance = sep | n;
                double allowance = i <= 4 ? .016 : .0127;
                if (distance >= allowance || sep.SizeSquared() > .00187)
                    continue;
                if (i > 5 && distance < -.0225)
                    n = -n;
                double depth = FMath::Min(.012, allowance - (sep | n));
                if (depth > 0.)
                    source += n * depth * (layer ? .846 : .46);
            }
        }
    }

    void trim(int direction, double bound)
    {
        for (int j = 0; j < springs.Num(); ++j)
        {
            const Fibre &s = springs[direction ? springs.Num() - 1 - j : j];
            if (grid.pinned[s.a])
                continue;
            V d = work[s.a] - work[s.b];
            double r = FMath::Max(.00001, d.Size());
            double stretch = FMath::Clamp(r, s.rest * .925, s.rest * bound);
            if (stretch == r)
                continue;
            V delta = d * (1. - stretch / r);
            // A greater share of the correction should reach the free
            // end. This is a strain limiter, not a target for the solve.
            work[s.a] -= delta * (grid.pinned[s.b] ? 1. : .682);
            if (!grid.pinned[s.b])
                work[s.b] += delta * .318;
        }
    }

    // A woven cross section can roll around the warp, but a single row
    // cannot turn itself inside out. Transport the last valid width through
    // the new tangent and resist excessive torsion over one stitch.
    void biasLimit()
    {
        for (Panel p : Cut)
        {
            V last = (work[p.row(1) + 1] - work[p.row(0) + 1]).GetSafeNormal(1.e-12, Y);
            V roll = (work[p.row(1) + 2] - work[p.row(1)]).GetSafeNormal(1.e-12, -X);
            for (int i = 2; i <= p.links; ++i)
            {
                int j = p.row(i);
                V centre = work[j + 1];
                V axis = (work[p.row(FMath::Min(p.links, i + 1)) + 1] - work[j - 2]).GetSafeNormal(1.e-12, last);
                V reference = FQuat::FindBetweenNormals(last, axis).RotateVector(roll);
                reference = (reference - axis * (reference | axis)).GetSafeNormal(1.e-12, roll);
                V width = work[j + 2] - work[j];
                V transverse = (width - axis * (width | axis)).GetSafeNormal(1.e-12, reference);
                V lift = axis ^ reference;
                double angle = FMath::Clamp(atan2((transverse | lift), (transverse | reference)), -.516, .516);
                roll = reference * cos(angle) + lift * sin(angle);
                double expected = p.width(double(i) / p.links);
                V bow = (.5 * (work[j] + work[j + 2]) - centre).GetClampedToMaxSize(.006);
                V span = roll * FMath::Clamp(.5 * width.Size(), .969 * expected, 1.036 * expected);
                work[j] = FMath::Lerp(work[j], centre + bow - span, .789);
                work[j + 2] = FMath::Lerp(work[j + 2], centre + bow + span, .789);
                last = axis;
            }
        }
    }

    // Limit the bending radius under a sharp deceleration. A width of
    // folded, bound silk takes space that a massless centreline lacks.
    void creases()
    {
        for (Panel p : Cut)
            for (int i = 1; i < p.links; ++i)
            {
                int j = p.row(i) + 1;
                V chord = work[j + 3] - work[j - 3];
                double length = chord.Size();
                double allowed = 1.78 * p.span();
                if (length >= allowed)
                    continue;
                V shift = chord.GetSafeNormal(1.e-10, (work[j] - work[j - 3]).GetSafeNormal(1.e-10, -X)) *
                          (.68 * (allowed - length));
                V fold = work[j] - .5 * (work[j - 3] + work[j + 3]);
                V excess = fold - fold.GetClampedToMaxSize(.447 * p.span());
                for (int k = j - 1; k <= j + 1; ++k)
                {
                    if (!grid.pinned[k])
                        work[k] -= .52 * excess;
                    if (!grid.pinned[k - 3])
                        work[k - 3] -= .307 * shift - .126 * excess;
                    work[k + 3] += (grid.pinned[k - 3] ? 1. : .693) * shift + .126 * excess;
                }
            }
    }

    // Our time steps are longer than the training steps. Use the local
    // directional curvature of the incremental potential to guard against
    // overshooting in a gust. The search direction still comes from NeDO.
    void search(double h)
    {
        V step[N];
        double slope = 0., curvature = 0.;
        for (int j = 0; j < N; ++j)
        {
            step[j] = grid.pinned[j] ? V::ZeroVector : readVector(memory.delta, j).GetClampedToMaxSize(.0075);
            tried += step[j].SizeSquared();
            slope += grad[j] | step[j];
            curvature += step[j].SizeSquared() / (h * h);
        }
        for (const Fibre &s : springs)
        {
            V d = work[s.a] - work[s.b];
            V delta = step[s.a] - step[s.b];
            double r2 = FMath::Max(.0000001, d.SizeSquared());
            double along = FMath::Square(d | delta) / r2;
            double taut = FMath::Max(0., 1. - s.rest / sqrt(r2));
            curvature += s.rigidity * (along + taut * (delta.SizeSquared() - along));
        }
        for (const Stencil &b : bending)
            curvature += b.bend * (step[b.a] + step[b.c] - 2. * step[b.b]).SizeSquared();
        double alpha = FMath::Clamp(-1.179 * slope / FMath::Max(1.e-12, curvature), .0, 1.);
        for (int j = 0; j < N; ++j)
            work[j] += step[j] * alpha;
        for (float &s : memory.logScale)
            s = FMath::Clamp(s + float(.217 * log(FMath::Max(.17, alpha))), -20.f, -4.825f);
    }

    void edgeContact()
    {
        touch(Cut[0], Cut[1], false);
        // A full turn of the body can bring a tail back to its own
        // shoulder. Check non-neighbouring segments on each length too.
        for (const Panel &p : Cut)
            touch(p, p, true);
    }

    void touch(const Panel &shorter, const Panel &longer, bool same)
    {
        // A loose tip can pass between the ribs when they move quickly.
        // Use the closest points of *segments*, before and after the step,
        // with a radius based on each strip's width along the contact normal.
        for (int i = 0; i < shorter.links; ++i)
        {
            int a = shorter.row(i) + 1;
            for (int j = same ? i + 3 : 0; j < longer.links; ++j)
            {
                if ((i == 0 || j == 0) && i + j < 4)
                    continue;
                int b = longer.row(j) + 1;
                if (V::DistSquared(work[a] + work[a + 3], work[b] + work[b + 3]) > .1296)
                    continue;
                V x, y;
                FMath::SegmentDistToSegmentSafe(work[a], work[a + 3], work[b], work[b + 3], x, y);
                if (V::DistSquared(x, y) > .0118)
                    continue;
                auto along = [&](V p, int index) {
                    V d = work[index + 3] - work[index];
                    return sat(((p - work[index]) | d) / FMath::Max(.00001, d.SizeSquared()));
                };
                double u = along(x, a), v0 = along(y, b);
                V prior = FMath::Lerp(point[b], point[b + 3], v0) - FMath::Lerp(point[a], point[a + 3], u);
                V axis = (y - x).GetSafeNormal(1.e-12, prior.GetSafeNormal(1.e-12, Z));
                if ((prior | axis) < -.002)
                    axis = prior.GetSafeNormal();
                auto radius = [&](int k, double t) {
                    V halfWidth = FMath::Lerp(work[k + 1] - work[k - 1], work[k + 4] - work[k + 2], t) * .5;
                    return .006 + .994 * sqrt(FMath::Square(halfWidth | axis) + .164 * halfWidth.SizeSquared());
                };
                // The sewn ends start on top of one another and are
                // allowed to diverge over the first few centimetres.
                double opening = smooth(1.0, 2.19, FMath::Min(i + u, j + v0));
                // A loose tip returning over the fixed edge of the
                // collar still needs full separation from its hem.
                double apart = fabs((i + u) * shorter.span() - (j + v0) * longer.span());
                opening = FMath::Max(opening, smooth(.102, .196, apart));
                double wanted = FMath::Lerp(.0155, radius(a, u) + radius(b, v0), opening);
                // A fishtail has two projecting corners, either of which
                // may sweep across a strip before its centreline does.
                if (!same && (i + 1 == shorter.links || j + 1 == longer.links))
                    wanted += .021 * FMath::Max(smooth(shorter.links - 1., shorter.links, i + u),
                                                smooth(longer.links - 1., longer.links, j + v0));
                if (same)
                    wanted =
                        .016 + shorter.width((i + u) / shorter.links) + longer.width((j + v0) / longer.links);
                double overlap = wanted - ((y - x) | axis);
                if (overlap <= 0.)
                    continue;
                double a0 = grid.pinned[a] ? 0. : 1. - u, b0 = grid.pinned[b] ? 0. : 1. - v0;
                double a1 = grid.pinned[a + 3] ? 0. : u, b1 = grid.pinned[b + 3] ? 0. : v0;
                double mass = a0 * a0 + a1 * a1 + b0 * b0 + b1 * b1;
                if (mass < .015)
                    continue;
                V impulse = axis * FMath::Min(.008, .758 * overlap / mass);
                for (int k = -1; k <= 1; ++k)
                {
                    work[a + k] -= impulse * a0;
                    work[a + k + 3] -= impulse * a1;
                    work[b + k] += impulse * b0;
                    work[b + k + 3] += impulse * b1;
                }
            }
        }
    }

    // A fast limb can undo the length projection in the last contact
    // pass. Share local tension with adjacent free stitches, rechecking
    // both ends against the contacted body. Low-load folds are untouched.
    void relieve(const ScarfFit &fit)
    {
        auto safe = [&](V point) {
            for (int k = 0; k < 5; ++k)
            {
                V q = fit.outside(point, .0025);
                if (V::DistSquared(q, point) < 1.e-9)
                    return q;
                point = q;
            }
            return point;
        };
        for (int pass = 0; pass < 5; ++pass)
        {
            bool underTension = false;
            for (int i = 0; i < springs.Num(); ++i)
            {
                const Fibre &f = springs[(pass & 1) ? springs.Num() - 1 - i : i];
                if (grid.pinned[f.a])
                    continue;
                const V line = work[f.a] - work[f.b];
                const double bound = 1.194 * f.rest;
                if (line.SizeSquared() <= bound * bound)
                    continue;
                const V trimBy = line * (1. - bound / line.Size());
                const bool anchorB = grid.pinned[f.b];
                work[f.a] = safe(work[f.a] - trimBy * (anchorB ? 1. : .62));
                if (!anchorB)
                    work[f.b] = safe(work[f.b] + trimBy * .38);
                underTension = true;
            }
            if (!underTension)
                break;
        }
    }

    // At a concave contact, the closest free position can lie on
    // the other side of the pin. Try sliding either end over that
    // lip. Accept a move only if it clears the garment AND reduces
    // total strain in the incident warp, weft and bias threads.
    void feed(const ScarfFit &fit, bool trapped = false)
    {
        auto cost = [&](int index, V x) {
            double sum = .0;
            for (const auto &s : springs)
                if (s.a == index || s.b == index)
                {
                    const double r = (x - work[s.a == index ? s.b : s.a]).Size() / s.rest;
                    sum += FMath::Square(FMath::Max(.0, r - 1.08)) +
                           .36 * FMath::Square(FMath::Max(.0, .87 - r));
                    if (trapped)
                        sum += 27. * FMath::Square(FMath::Max(.0, r - 1.269));
                }
            return sum;
        };
        for (int pass = 0; pass < 6; ++pass)
        {
            double worst = .0;
            int index = -1;
            V best;
            for (const Fibre &f : springs)
            {
                if (grid.pinned[f.a] ||
                    V::DistSquared(work[f.a], work[f.b]) < FMath::Square(f.rest * 1.319))
                    continue;
                for (int j : {f.a, f.b})
                {
                    if (grid.pinned[j])
                        continue;
                    const V old = work[j];
                    const V near = work[j == f.a ? f.b : f.a];
                    const double start = cost(j, old);
                    auto slide = [&](V q) {
                        for (int i = 0; i < 8; ++i)
                        {
                            V next = fit.outside(q, .0014);
                            if (V::DistSquared(q, next) < 1.e-9)
                                break;
                            q = next;
                        }
                        const double gain = start - cost(j, q) - V::DistSquared(old, q) * 2.;
                        if (gain > worst && V::DistSquared(q, fit.outside(q, .0)) < 1.e-8)
                        {
                            worst = gain;
                            best = q;
                            index = j;
                        }
                    };
                    if (!trapped)
                    {
                        for (V q : {FMath::Lerp(old, near, .311), FMath::Lerp(old, near, .575),
                                    FMath::Lerp(old, near, .845), point[j], FMath::Lerp(point[j], old, .52)})
                            slide(q);
                        continue;
                    }
                    // A direct pull can press the stitch harder into
                    // the brim or a cuff. Search around the stretched
                    // thread for a way to slide along the obstacle.
                    const V line = old - near;
                    const V axis = line.GetSafeNormal(1.e-12, X);
                    V beside, up;
                    axis.FindBestAxisVectors(beside, up);
                    const V aim = near + axis * (1.17 * f.rest);
                    slide(aim);
                    for (int k = 0; k < 8; ++k)
                    {
                        const double angle = k * (UE_PI / 4.);
                        const V around = (beside * cos(angle) + up * sin(angle)) * f.rest;
                        slide(aim + .47 * around);
                        slide(aim + .83 * around - .29 * f.rest * axis);
                    }
                }
            }
            if (index < 0)
                break;
            work[index] = best;
        }
    }

    void integrate(const float *weights, const ScarfFit &fit, double h, int iterations)
    {
        V before[N];
        for (int it = 0; it < iterations; ++it)
        {
            energy(h);
            network.step(weights, grid, derivative, memory);
            ++rounds;
            for (int j = 0; j < N; ++j)
                before[j] = work[j];
            search(h);
            edgeContact();
            creases();
            // The learned optimizer supplies the deformation. Contact,
            // attachment and the ultimate extension of a woven thread
            // are geometric limits, imposed before saving update history.
            biasLimit();
            // Resist bending and torsion next to the knot. Load on the
            // facing travels into all three warp threads, not just one
            // edge, even if the two loose ends are blown in opposition.
            for (Panel p : Cut)
            {
                int j = p.row(1);
                V dir = (work[j + 1] - work[j - 2]).GetSafeNormal(1.e-10, Y);
                V transverse = (work[j + 2] - work[j]).GetSafeNormal(1.e-10, -X);
                V normal = (dir ^ transverse).GetSafeNormal(1.e-10, Z);
                for (int k = 0; k < 3; ++k)
                {
                    V pref = work[j + 1] + (dir + .154 * p.side * normal) * p.span() +
                             transverse * ((k - 1) * p.width(2. / p.links));
                    work[j + 3 + k] = FMath::Lerp(work[j + 3 + k], pref, .317);
                }
            }
            trim(it & 1, 1.03);
            if (it + 1 == iterations)
            {
                trim(1, 1.029);
                trim(0, 1.029);
                trim(0, 1.036);
            }
            for (int layer = 0; layer < 2; ++layer)
            {
                const Panel &p = Cut[layer];
                for (int j = p.start + 6; j < p.row(p.links + 1); ++j)
                    work[j] = fit.outside(work[j], .007 + p.lining((j - p.start) / 3));
                separate(layer);
            }
            // Resolve the edge pairs again after the body has displaced
            // the cloth. The collar and satchel can otherwise trap one
            // strip inside the other at the end of a short step.
            if (it + 1 == iterations)
                edgeContact();
            for (int j = 0; j < N; ++j)
            {
                if (!grid.pinned[j])
                {
                    const Panel &p = Cut[int(j >= Cut[1].start)];
                    V safe = fit.outside(work[j], .007 + p.lining((j - p.start) / 3));
                    if (it + 1 == iterations && V::DistSquared(safe, work[j]) > .000001)
                    {
                        // The arm and rolling satchel can meet over the
                        // skirt. Project alternately until the stitch is
                        // outside both instead of putting it back inside
                        // the previous obstacle on the last iteration.
                        for (int pass = 0; pass < 8; ++pass)
                        {
                            V next = fit.outside(safe, .0015);
                            const double moved = V::DistSquared(safe, next);
                            safe = next;
                            if (moved < 1.e-9)
                                break;
                        }
                    }
                    work[j] = safe;
                }
            }
            if (it + 1 == iterations)
            {
                relieve(fit);
                // The last length correction can slide a corner out
                // of one collider but back into its neighbour. Finish
                // that correction before recording the accepted step.
                for (int j = 0; j < N; ++j)
                {
                    if (grid.pinned[j])
                        continue;
                    V q = fit.outside(work[j], .0);
                    if (V::DistSquared(q, work[j]) < 1.e-8)
                        continue;
                    for (int pass = 0; pass < 16; ++pass)
                    {
                        V next = fit.outside(q, .0006);
                        const double delta = V::DistSquared(q, next);
                        q = next;
                        if (delta < 1.e-10)
                            break;
                    }
                    work[j] = q;
                }
                // An end caught where the jacket meets the bag can be
                // ejected to the far side of the buckle by that last
                // projection. Feed the extra pull into both neighbours.
                for (const Fibre &f : springs)
                    if (!grid.pinned[f.a] &&
                        V::DistSquared(work[f.a], work[f.b]) > FMath::Square(f.rest * 1.414))
                    {
                        feed(fit);
                        // Spend the extra projection work only if a
                        // thread is still trapped after sharing the load.
                        for (const Fibre &edge : springs)
                            if (!grid.pinned[edge.a] &&
                                V::DistSquared(work[edge.a], work[edge.b]) > FMath::Square(edge.rest * 1.492))
                            {
                                feed(fit, true);
                                break;
                            }
                        break;
                    }
            }
            for (int j = 0; j < N; ++j)
            {
                V change = work[j] - before[j];
                accepted += change.SizeSquared();
                putVector(memory.delta, j, change);
            }
        }
        for (int j = 0; j < N; ++j)
        {
            const V velocity = (work[j] - point[j]) / h;
            v[j] = velocity.GetClampedToMaxSize(5.1);
            point[j] = work[j];
        }
    }
};

bool Silk::solve(const ScarfFit &fit, V gravity, V air, double dt, double speedLoad, double turn, double seconds,
                 double rise, bool reset, bool testing)
{
    const float *weights = NeDO::model();
    if (!weights)
        return false;
    if (!panel)
        panel = MakeShared<SilkSurface>();
    SilkSurface &s = *panel;
    static const bool logSilk = FParse::Param(FCommandLine::Get(), TEXT("SewReport"));
    bool measure = testing && logSilk;
    double start = measure ? FPlatformTime::Seconds() : 0.;
    const double elapsed = FMath::Clamp(dt, 1. / 480., 1. / 12.);
    int substeps = FMath::Max(1, FMath::CeilToInt(elapsed * 60. - 1.e-5));
    s.rounds = 0;
    s.tried = s.accepted = 0.;
    const bool fresh = !s.ready || reset || V::DistSquared(s.anchor, fit.tie) > .33;
    if (fresh)
        s.seamReady = false;
    // In a fall an elbow can sweep several times its own width
    // between two frames. Bound the distance moved in each contact
    // solve. Ordinary flight keeps the original integration budget.
    bool sweeping = !fresh && s.lastFit.IsSet() && (fit.rolling > .0 || s.lastFit->rolling > .0);
    if (sweeping)
    {
        const auto &was = *s.lastFit;
        const double sweep =
            FMath::Max3(V::Dist(fit.wrist, was.wrist), V::Dist(fit.elbow, was.elbow), V::Dist(fit.tie, was.tie));
        substeps = FMath::Max(substeps, FMath::Min(8, FMath::CeilToInt(sweep / .057)));
        // When a hand opens against the ground the fingertips can
        // sweep much further than the wrist. Follow the relative
        // motion of each approaching stitch and glove. Spend the
        // shorter steps only where a crossing is possible.
        double closure = 0.;
        for (int arm = 0; arm < 2; ++arm)
        {
            const auto &current = fit.skirt.gloves[arm];
            const auto &previous = was.skirt.gloves[arm];
            V travel = current.palm - previous.palm;
            for (int j = 0; j < N; ++j)
            {
                V relative = s.point[j] - previous.palm;
                V delta = elapsed * s.v[j] - travel;
                V closest = relative - delta * sat((relative | delta) / FMath::Max(delta.SizeSquared(), 1.e-10));
                if (closest.SizeSquared() < .037)
                {
                    V offset = elapsed * s.v[j];
                    double path = FMath::Max3(delta.Size(), (current.fingers - previous.fingers - offset).Size(),
                                              (current.thumb - previous.thumb - offset).Size());
                    closure = FMath::Max(closure, path);
                }
            }
        }
        substeps = FMath::Max(substeps, FMath::Min(10, FMath::CeilToInt(closure / .026)));
    }
    auto advanceFrame = [&]() {
        const double h = elapsed / substeps;
        if (!sweeping)
            s.lay(fit, speedLoad, fresh);
        for (int step = 1; step <= substeps; ++step)
        {
            auto advance = [&](const ScarfFit &pose) {
                if (sweeping)
                    s.lay(pose, speedLoad, false);
                s.projectAir(pose, gravity, air, seconds - elapsed + h * step, speedLoad, turn, rise, h);
                s.edgeContact();
                s.integrate(weights, pose, h, h < .009 ? 3 : 5);
            };
            if (sweeping && step < substeps)
            {
                ScarfFit intermediate = fit;
                intermediate.interpolate(*s.lastFit, double(step) / substeps);
                advance(intermediate);
            }
            else
                advance(fit);
        }
    };
    // A cuff sometimes traps one edge until the hand turns away.
    // Retrying every tense stitch also disturbs ribbons which would
    // have slipped free by themselves. Subdivide only a failed pull,
    // replaying from the same knot, velocities and optimizer history.
    const int fine = FMath::CeilToInt(elapsed * 120. - 1.e-5);
    if (sweeping && substeps < fine)
    {
        auto pull = [&]() {
            double worst = 0.;
            for (const Fibre &f : s.springs)
                if (!s.grid.pinned[f.a])
                    worst = FMath::Max(worst, V::DistSquared(s.point[f.a], s.point[f.b]) / FMath::Square(f.rest));
            return worst;
        };
        SilkHistory &history = s;
        const SilkHistory initial = history;
        advanceFrame();
        const double strain = pull();
        if (strain > FMath::Square(1.5))
        {
            const SilkHistory coarse = history;
            const int original = substeps;
            history = initial;
            substeps = fine;
            advanceFrame();
            if (pull() >= strain)
            {
                history = coarse;
                substeps = original;
            }
        }
    }
    else
        advanceFrame();
    s.lastFit = fit;
    for (const V &p : s.point)
        if (p.ContainsNaN() || V::DistSquared(fit.tie, p) > 1.82)
        {
            ++s.softResets;
            s.lay(fit, speedLoad, true);
            break;
        }
    if (measure)
    {
        double ms = 1000. * (FPlatformTime::Seconds() - start);
        if (survey.IsEmpty())
            survey = TEXT("time,load,substeps,iterations,ms,proposal_mm,accepted_mm,stretch,contact_mm,reach_cm,"
                          "low_cm,sway_cm,resets\n");
        double extension = 0., contact = 0.;
        for (const Fibre &f : s.springs)
            if (!s.grid.pinned[f.a])
                extension = FMath::Max(extension, V::Dist(s.point[f.a], s.point[f.b]) / f.rest - 1.);
        for (int j = 0; j < N; ++j)
            if (!s.grid.pinned[j])
                contact = FMath::Max(contact, V::Dist(s.point[j], fit.outside(s.point[j], 0.)));
        double inv = 1. / (s.rounds * (N - 12.));
        V end = s.point[N - 2] - fit.tie;
        survey.Appendf(TEXT("%.4f,%.4f,%d,%d,%.4f,%.5f,%.5f,%.5f,%.5f,%.3f,%.3f,%.3f,%d\n"), seconds, speedLoad,
                       substeps, s.rounds, ms, 1000. * sqrt(s.tried * inv), 1000. * sqrt(s.accepted * inv),
                       extension, 1000. * contact, -100. * end.X, -100. * end.Z, 100. * end.Y, s.softResets);
    }
    return true;
}

V Silk::at(int sheet, double t, double across) const
{
    const Panel &p = Cut[sheet];
    double u = t * p.links;
    int row = FMath::Clamp(FMath::FloorToInt(u), 0, p.links - 1);
    auto sample = [&](int i) {
        const V *v = panel->point + p.row(i);
        return v[1] + .5 * across * (v[2] - v[0] + across * (v[2] + v[0] - 2. * v[1]));
    };
    V a = sample(row), b = sample(row + 1);
    V da = row ? .5 * (b - sample(row - 1)) : (b - a);
    V db = row + 1 < p.links ? .5 * (sample(row + 2) - a) : (b - a);
    return FMath::CubicInterp(a, da, b, db, u - row);
}

namespace Spring::SilkTrim
{
static void strain(int sheet, Surface &weave, const ScarfFit &fit, int end, int iterations,
                   bool pressed = false)
{
    const Panel &cut = Cut[sheet];
    auto span = [&](int j) { return weave[j][Columns] - weave[j][0]; };
    auto line = [&](int j) { return (weave[j][0] + weave[j][Columns / 2] + weave[j][Columns]) / 3.; };

    for (int pass = 0; pass < iterations; ++pass)
    {
        bool moved = false;
        // Independent contact projections on either side of a sleeve
        // crease can switch the order of two stitches. Resist inversion
        // in the local tangent plane. Moving along the area gradients
        // preserves the centre and lets all three corners share the strain.
        for (int j = pressed ? 8 : 1; j < end; ++j)
        {
            const V run = line(j + 1) - line(j);
            const V adjacent = (line(FMath::Min(end, j + 2)) - line(FMath::Max(0, j - 1)));
            const V up =
                ((run + adjacent * (.374 * fit.rolling)) ^ (span(j) + span(j + 1))).GetSafeNormal(1.e-16);
            const double threshold =
                (pressed ? .108 : .217 + .062 * fit.rolling) * cut.reach / Rows *
                (2. * cut.width(double(j) / Rows) / Columns);
            auto keepArea = [&](V &a, V &b, V &c) {
                const double loss = threshold - (up | ((b - a) ^ (c - a)));
                if (loss <= 0.)
                    return;
                moved = true;
                const V gb = (c - a) ^ up;
                const V gc = up ^ (b - a);
                const V ga = -gb - gc;
                const double amount =
                    loss / FMath::Max(1.e-9, ga.SizeSquared() + gb.SizeSquared() + gc.SizeSquared());
                const double pad = .0032 * smooth(.0, .12, double(j) / Rows);
                auto correct = [&](V p, V gradient) {
                    // After a sharp crease the outer collision envelope
                    // can trap two stitches on the same line. Allow the
                    // last pass to use some of the padded space.
                    if (pressed)
                        return p + (gradient * amount).GetClampedToMaxSize(.0023);
                    return fit.outside(p + (gradient * amount).GetClampedToMaxSize(.0036), pad);
                };
                a = correct(a, ga);
                b = correct(b, gb);
                c = correct(c, gc);
            };
            for (int k = 0; k < Columns; ++k)
            {
                keepArea(weave[j][k], weave[j + 1][k], weave[j + 1][k + 1]);
                keepArea(weave[j][k], weave[j + 1][k + 1], weave[j][k + 1]);
            }
        }

        if (!moved)
            break;
    }
}
} // namespace Spring::SilkTrim

// Both sides of the V have a doubled facing. The corner occasionally
// catches on a fold while the interior slides past it. Detect incipient
// inversion from the signed area of the actual shaded triangles. Under
// compression carry the bias of the last handspan down to the corner.
void Spring::SilkTrim::facing(int sheet, Surface &weave, const ScarfFit &fit)
{
    const Panel &cut = Cut[sheet];
    constexpr int first = Rows - 6;
    auto centre = [&](int j) { return .5 * (weave[j][0] + weave[j][Columns]); };
    auto span = [&](int j) { return weave[j][Columns] - weave[j][0]; };
    auto line = [&](int j) { return (weave[j][0] + weave[j][Columns / 2] + weave[j][Columns]) / 3.; };
    strain(sheet, weave, fit, first, 1);
    double area = 1.;
    for (int j = first; j < Rows; ++j)
    {
        const V up = ((line(j + 1) - line(j)) ^ (span(j) + span(j + 1))).GetSafeNormal(1.e-16);
        for (int k = 0; k < Columns; ++k)
        {
            V a = weave[j][k], b = weave[j][k + 1], c = weave[j + 1][k + 1], d = weave[j + 1][k];
            area = FMath::Min3(area, up | ((d - a) ^ (c - d)), up | ((c - b) ^ (b - a)));
        }
    }
    const double cell = cut.reach / Rows * (2. * cut.width(1.) / Columns);
    const double hold = smooth(.411, .157, area / cell);
    if (hold <= 0.)
        return;
    V across = V::ZeroVector;
    for (int j = first; j <= Rows; ++j)
        across += span(j);
    V start = centre(first);
    V along = (centre(Rows) - start)
                  .GetSafeNormal(1.e-14, (centre(first) - centre(first - 1)).GetSafeNormal(1.e-12, -X));
    V width = (across - along * (across | along)).GetSafeNormal(1.e-12, span(first).GetSafeNormal(1.e-12, Y));
    for (int j = first + 1; j <= Rows; ++j)
    {
        double t = double(j) / Rows;
        double weight = hold * smooth(0., .76, double(j - first) / (Rows - first));
        V shift = V::ZeroVector;
        for (int k = 0; k <= Columns; ++k)
        {
            double a = 2. * k / Columns - 1.;
            V reinforced =
                start + along * ((notch(t, a) - double(first) / Rows) * cut.reach) + width * (cut.width(t) * a);
            V &point = weave[j][k];
            point = FMath::Lerp(point, reinforced, weight);
            // An obstacle lifts the whole facing. Projecting one edge
            // only can put the fold straight back into the notch.
            V delta = fit.outside(point, .0037) - point;
            if (delta.SizeSquared() > shift.SizeSquared())
                shift = delta;
        }
        for (V &point : weave[j])
            point = fit.outside(point + shift, .0026);
    }
}

// The loose corners can reach past the solver ribs. Find the separating
// directions of the two little pieces of rendered cloth. Use the shortest
// displacement, spread over neighbouring rows so the point of a V cannot
// snag on a single stitch. Velocities still belong to the physical panels.
namespace Spring::SilkTrim
{
namespace
{
struct Strip
{
    V low, high, tangent, width;
    const V (*p)[Columns + 1];

    void sample(const Surface &s, int i)
    {
        p = s + i;
        low = high = p[0][0];
        for (int r = 0; r < 2; ++r)
            for (const V &q : p[r])
            {
                low = low.ComponentMin(q);
                high = high.ComponentMax(q);
            }
        tangent = p[1][Columns / 2] - p[0][Columns / 2];
        width = (p[0][Columns] - p[0][0]) + (p[1][Columns] - p[1][0]);
    }

    double support(V n) const
    {
        double peak = -1.e8;
        for (int r = 0; r < 2; ++r)
            for (const V &q : p[r])
                peak = FMath::Max(peak, n | q);
        return peak;
    }

    // Use the same diagonal as the shaded cloth. A bounding strip
    // alone includes the space between the points of the notch.
    bool crosses(const Strip &other, bool joined = false) const
    {
        if ((low - other.high).GetMax() > .0 || (other.low - high).GetMax() > .0)
            return false;
        auto pierce = [](const V (&a)[3], const V (&b)[3]) {
            const V u = b[1] - b[0], v = b[2] - b[0], n = u ^ v;
            for (int i = 0; i < 3; ++i)
            {
                const V d = a[(i + 1) % 3] - a[i];
                const double den = d | n;
                if (fabs(den) < 1.e-14)
                    continue;
                const V r = a[i] - b[0];
                const double t = -(r | n) / den;
                if (t < .0 || t > 1.)
                    continue;
                const V cross = d ^ r;
                const double x = (cross | v) / den, y = -(cross | u) / den;
                if (x >= .0 && y >= .0 && x + y <= 1.)
                    return true;
            }
            return false;
        };
        for (int i = 0; i < 2 * Columns; ++i)
        {
            const int x = i / 2;
            const V a[] = {p[0][x], p[1][x + 1], p[1 - i % 2][x + i % 2]};
            for (int j = 0; j < 2 * Columns; ++j)
            {
                const int y = j / 2;
                // Adjacent rows need not share a sewn vertex. The
                // opposite halves of two quads can fold through one
                // another even in the same column. Exclude only the
                // overlapping index ranges on their common row.
                if (p == other.p)
                {
                    // On a single rib, opposite triangles of adjacent
                    // quads can meet without sharing a vertex.
                    if (y <= x || (y == x + 1 && (i % 2 || !(j % 2))))
                        continue;
                }
                else if (joined && x + i % 2 <= y + j % 2 && y <= x + 1)
                    continue;
                const V b[] = {other.p[0][y], other.p[1][y + 1], other.p[1 - j % 2][y + j % 2]};
                if (pierce(a, b) || pierce(b, a))
                    return true;
            }
        }
        return false;
    }

    V contact(const Strip &other) const
    {
        constexpr double gap = .0037;
        if ((low - other.high).GetMax() >= gap || (other.low - high).GetMax() >= gap)
            return V::ZeroVector;
        V centre = (other.low + other.high) - (low + high);
        double depth = .3;
        V normal = V::ZeroVector;
        for (V n : {centre, tangent ^ width, other.tangent ^ other.width, tangent ^ other.tangent,
                    width ^ other.width, tangent ^ other.width, width ^ other.tangent})
        {
            if (!n.Normalize(1.e-15))
                continue;
            if ((n | centre) < .0)
                n = -n;
            double overlap = gap + support(n) + other.support(-n);
            if (overlap <= .0)
                return V::ZeroVector;
            if (overlap < depth)
            {
                depth = overlap;
                normal = n;
            }
        }
        return normal * FMath::Min(depth * .538, .0062);
    }
};
} // namespace

// The reinforced silk in the knot cannot fold back on itself as sharply
// as the free silk. Under pressure from the ground, relax the curvature
// of each warp thread between its anchor and the next untrapped rib.
// Keep the free end's direction and the simulation history intact.
static void collar(Surface &weave, const Panel &cut, const ScarfFit &fit)
{
    constexpr int releaseRow = 7;
    double reach = cut.reach * releaseRow / Rows;
    V from = weave[0][Columns / 2];
    V to = weave[releaseRow][Columns / 2];
    double held = smooth(.906, .724, V::Dist(from, to) / reach) * smooth(.0, .54, fit.rolling);
    if (held < 1.e-6)
        return;
    for (int k = 0; k <= Columns; k++)
    {
        V start = weave[0][k], end = weave[releaseRow][k];
        V control = FMath::Lerp(start, weave[1][k], 1.29);
        for (int j = 1; j < releaseRow; ++j)
        {
            double p = double(j) / releaseRow;
            V arc = FMath::Lerp(FMath::Lerp(start, control, p), FMath::Lerp(control, end, p), p);
            V &point = weave[j][k];
            point = fit.outside(FMath::Lerp(point, arc, .965 * held), .0032 * smooth(0, 5., j));
        }
    }
}

// If two neighbouring stitches are squeezed around opposite sides of
// a sleeve, both contacts can be legal but their gap is much too large.
// Resist that bend over several rows. Average the panel frame, preserving
// bias at the cut edge, before projecting the stitches back to the surface.
static void easeCreases(int sheet, Surface &weave, const ScarfFit &fit)
{
    const Panel &cut = Cut[sheet];
    auto mid = [&](int j) { return .5 * (weave[j][0] + weave[j][Columns]); };
    auto span = [&](int j) { return weave[j][Columns] - weave[j][0]; };
    constexpr int reach = 3;
    double amount[Rows + 1]{};
    bool pressed = false;
    for (int j = 7; j < Rows; ++j)
    {
        const double width = 2. * cut.width(double(j) / Rows) / Columns;
        const double step = cut.reach / Rows;
        const V along = mid(FMath::Min(Rows, j + 2)) - mid(j - 1);
        const V normal = (along ^ (span(j) + span(j + 1))).GetSafeNormal(1.e-12);
        double pressure = 0.;
        for (int k = 0; k < Columns; ++k)
        {
            const V a = weave[j][k], b = weave[j + 1][k], c = weave[j + 1][k + 1], d = weave[j][k + 1];
            const double area = FMath::Min(normal | ((b - a) ^ (c - a)), normal | ((c - a) ^ (d - a)));
            pressure = FMath::Max(pressure, smooth(.161, -.126, area / (width * step)));
            pressure = FMath::Max(pressure, smooth(3.3, 8.1, V::DistSquared(a, d) / (width * width)));
            if (j < Rows - 5)
                pressure = FMath::Max(pressure, smooth(2.98, 6.21, V::DistSquared(c, d) / (step * step)));
        }
        if (pressure <= .0)
            continue;
        pressed = true;
        for (int k = FMath::Max(6, j - reach + 1); k <= FMath::Min(Rows, j + reach); k++)
            amount[k] = FMath::Max(amount[k], pressure * smooth(3.45, .89, fabs(k - j - .5)));
    }
    if (!pressed)
        return;
    Surface target;
    for (int j = 6; j <= Rows; j++)
    {
        if (amount[j] <= .0)
            continue;
        int lo = j - reach, hi = FMath::Min(Rows, j + reach);
        V u = V::ZeroVector;
        for (int i = lo; i <= hi; i++)
            u += span(i);
        const V along = (mid(hi) - mid(lo)).GetSafeNormal(1.e-12, -X);
        const V across = (u - along * (u | along)).GetSafeNormal(1.e-12, span(j).GetSafeNormal(1.e-12, Y));
        const V centre = FMath::Lerp(mid(lo), mid(hi), double(j - lo) / (hi - lo));
        const double t = double(j) / Rows;
        for (int k = 0; k <= Columns; k++)
        {
            double a = 2. * k / Columns - 1.;
            const V straight = centre + across * (a * cut.width(t)) + along * ((notch(t, a) - t) * cut.reach);
            target[j][k] = FMath::Lerp(weave[j][k], straight, .863 * amount[j]);
        }
    }
    for (int j = 6; j <= Rows; j++)
        if (amount[j] > .0)
            for (int k = 0; k <= Columns; k++)
                weave[j][k] = fit.outside(target[j][k], .0038);
    strain(sheet, weave, fit, Rows, 5);
}

// Neighbouring strips normally share a fold. In a twisting release
// the two opposite hems can reach each other before a triangle flips.
// Check just this neighbourhood skipped by the strip test. Reopen
// the pinched section about its local tangent, leaving the cut width
// and the rest of the panel alone.
static void releaseTwist(Surface &cloth, const ScarfFit &fit)
{
    double lift[Rows + 1]{};
    bool pressed = false;
    for (int j = 6; j < Rows; ++j)
        for (int i = j + 1; i <= FMath::Min(Rows, j + 5); ++i)
        {
            const double gap = FMath::Min(V::DistSquared(cloth[j][0], cloth[i][Columns]),
                                          V::DistSquared(cloth[j][Columns], cloth[i][0]));
            if (gap >= .018 * .018)
                continue;
            const double load = .582 * smooth(.018, .005, sqrt(gap));
            for (int k = j - 2; k <= FMath::Min(Rows, i + 2); ++k)
                lift[k] = FMath::Max(lift[k], load * smooth(3., .0, FMath::Max3(0, j - k, k - i)));
            pressed = true;
        }
    if (!pressed)
        return;
    Surface target;
    auto mid = [&](int j) { return .5 * (cloth[j][0] + cloth[j][Columns]); };
    auto span = [&](int j) { return cloth[j][Columns] - cloth[j][0]; };
    for (int j = 1; j <= Rows; ++j)
    {
        if (lift[j] <= .0)
            continue;
        int a = FMath::Max(1, j - 2), b = FMath::Min(Rows, j + 2);
        const V axis = (mid(b) - mid(a)).GetSafeNormal(1.e-12, -X);
        V around = V::ZeroVector;
        for (int k = a; k <= b; ++k)
            around += span(k);
        const V across = (around - axis * (axis | around)).GetSafeNormal(1.e-12, span(j).GetSafeNormal());
        const V centre = FMath::Lerp(mid(a), mid(b), double(j - a) / (b - a));
        const V width = span(j).Size() * across;
        for (int k = 0; k <= Columns; ++k)
        {
            const V open = centre + (double(k) / Columns - .5) * width;
            target[j][k] = fit.outside(FMath::Lerp(cloth[j][k], open, lift[j]), .001);
        }
    }
    for (int j = 1; j <= Rows; ++j)
        if (lift[j] > .0)
            for (int k = 0; k <= Columns; ++k)
                cloth[j][k] = target[j][k];
}

static void supportCorners(Surface (&tails)[2], const ScarfFit &fit)
{
    // Strain can pull a free corner back through a curved contact
    // even after every simulation node is clear. Support the hem,
    // heel and embroidered shoulder against the final shaded mesh.
    // Keep the clavicle over its full width through the last part
    // of a rise, after the larger satchel envelope fades out.
    for (auto &weave : tails)
        for (int j = 12; j <= Rows; ++j)
            for (V &point : weave[j])
            {
                if (j >= 26)
                    for (const auto &leg : fit.skirt.legs)
                    {
                        const V delta = point - leg.ankle;
                        if (delta.SizeSquared() < .142 * .142)
                            point = fit.outside(leg.ankle + .142 * delta.GetSafeNormal(1.e-12, Y), .0031);
                    }
                if (V::DistSquared(point, fit.seat) < .554)
                    point = fit.skirt.separate(point, .0078);
                if (V::DistSquared(point, fit.tie) >= .243 || fit.rolling > .42)
                    continue;
                const V local = fit.spine.UnrotateVector(point - fit.seat);
                const V pivot(-.046, local.Y < .0 ? -.103 : .103, .337);
                const V radius(.084, .080, .089);
                const V rel = (local - pivot) / radius;
                if (rel.SizeSquared() < 1.)
                {
                    const V target = pivot + radius * rel.GetSafeNormal(1.e-12, Z);
                    point = FMath::Lerp(point, fit.seat + fit.spine.RotateVector(target),
                                        smooth(.42, .23, fit.rolling));
                }
            }
}

static void easeStitches(Surface (&tails)[2])
{
    // A pinched strip can fold its inner stitches back through
    // the bound edge when the sleeve lets go. Ease the compressed
    // part of that row toward its own chord. Keep both edges and
    // the sewn section fixed, leaving ordinary folds untouched.
    for (auto &weave : tails)
        for (int j = 8; j <= Rows; ++j)
        {
            auto &row = weave[j];
            const V width = row[Columns] - row[0];
            const double span = width.SizeSquared();
            if (span < .0001)
                continue;
            double gap = span;
            for (int k = 1; k <= Columns; ++k)
                gap = FMath::Min(gap, (row[k] - row[k - 1]) | width);
            if (gap >= .05 * span)
                continue;
            const double ease = .772 * smooth(.05, .0, gap / span);
            for (int k = 1; k < Columns; ++k)
                row[k] = FMath::Lerp(row[k], row[0] + (double(k) / Columns) * width, ease);
        }
}

static void straightenFolds(Surface &cloth, int layer)
{
    // When one edge turns back onto itself the two triangles
    // can both face outwards and still cross at their tips.
    // Share the weft direction over a handspan. Hold the
    // centre seam fixed so the tail can still curl freely.
    V span[Rows + 1], middle[Rows + 1];
    for (int j = 0; j <= Rows; ++j)
    {
        span[j] = cloth[j][Columns] - cloth[j][0];
        middle[j] = .5 * (cloth[j][0] + cloth[j][Columns]);
    }
    double soften[Rows + 1]{};
    for (int j = 9; j < Rows - 2; ++j)
    {
        const V path = (middle[j + 2] - middle[j - 2]).GetSafeNormal(1.e-10);
        double stride = .002;
        for (int r = j - 2; r < j + 2; ++r)
            for (int k = 0; k <= Columns; ++k)
                stride = FMath::Min(stride, path | (cloth[r + 1][k] - cloth[r][k]));
        const double width = FMath::Min3(span[j - 1].SizeSquared(), span[j].SizeSquared(),
                                        span[j + 1].SizeSquared());
        soften[j] = .552 * FMath::Max(smooth(.002, -.002, stride), smooth(.035, .019, sqrt(width)));
    }
    for (int j = 9; j < Rows - 2; ++j)
    {
        if (soften[j] <= .0)
            continue;
        const V across = (span[j - 2] + span[j - 1] + span[j] + span[j + 1] + span[j + 2]) / 5.;
        for (int k = 0; k <= Columns; ++k)
        {
            const V target = cloth[j][Columns / 2] + across * (double(k) / Columns - .5);
            cloth[j][k] += ((target - cloth[j][k]) * soften[j]).GetClampedToMaxSize(.008);
        }
    }
    // The two points of the V can be squeezed together under
    // a rolling boot. Open the tips using the previous four
    // widths without straightening the notched centre.
    const double pinch = .376 * smooth(.028, .012, span[Rows].Size());
    if (pinch > .0)
    {
        const V along = (middle[Rows - 1] - middle[Rows - 5]).GetSafeNormal(1.e-12, -X);
        V width = .25 * (span[Rows - 6] + span[Rows - 5] + span[Rows - 4] + span[Rows - 3]);
        width -= along * (width | along);
        for (int j = Rows - 3; j <= Rows; ++j)
            for (int k = 0; k <= Columns; ++k)
            {
                const double across = double(k) / Columns - .5;
                const double depth = (1. - notch(1., 2. * across)) * Cut[layer].reach;
                const V open = middle[j] + across * width - along * (depth * smooth(Rows - 6., Rows, j));
                cloth[j][k] = FMath::Lerp(cloth[j][k], open, pinch * smooth(Rows - 4., Rows - 1., j));
            }
    }
}

static void clearHem(Surface &cloth, const ScarfFit &fit)
{
    // At the long end the two sides of the binding can land on
    // opposite sides of a crease. If the weft turns over 50 degrees
    // in a single stitch, share the turn between adjacent rows.
    constexpr int start = Rows - 15;
    V width[Rows + 1], mid[Rows + 1];
    double fold[Rows + 1]{};
    for (int j = start; j <= Rows; ++j)
    {
        width[j] = cloth[j][Columns] - cloth[j][0];
        mid[j] = .5 * (cloth[j][Columns] + cloth[j][0]);
        if (j > start)
        {
            const double c = (width[j] | width[j - 1]) /
                             FMath::Max(1.e-9, width[j].Size() * width[j - 1].Size());
            if (c >= .65)
                continue;
            for (int k = j - 2; k <= FMath::Min(Rows, j + 1); ++k)
                fold[k] = FMath::Max(fold[k], .363 * smooth(.65, .35, c));
        }
    }
    for (int j = start + 2; j < Rows - 2; ++j)
        if (fold[j] > .0)
        {
            const V path = (mid[j + 2] - mid[j - 2]).GetSafeNormal(1.e-10);
            V span = V::ZeroVector;
            double size = .0;
            for (int r = j - 2; r <= j + 2; ++r)
            {
                span += width[r];
                size += width[r].Size();
            }
            const V across = (span - path * (span | path)).GetSafeNormal(1.e-10) * (.2 * size);
            for (int k = 0; k <= Columns; ++k)
            {
                const V target = .5 * (mid[j - 2] + mid[j + 2]) + across * (double(k) / Columns - .5);
                cloth[j][k] = FMath::Lerp(cloth[j][k], target, fold[j]);
            }
        }
    // A diagonal can cut across the corner of the turned
    // skirt even though both end points clear it. Support
    // the middle of each stitch along the long free end.
    for (int j = 29; j < Rows; ++j)
    {
        if (V::DistSquared(cloth[j][Columns / 2], fit.seat) > .571)
            continue;
        auto edge = [&](V &a, V &b) {
            const V mid = .5 * (a + b);
            const V shift = fit.skirt.separate(mid, .0064) - mid;
            a += shift;
            b += shift;
        };
        for (int k = 0; k <= Columns; ++k)
        {
            edge(cloth[j][k], cloth[j + 1][k]);
            if (k < Columns)
                edge(cloth[j][k], cloth[j + 1][k + 1]);
        }
    }
}

static void bridgeLeather(Surface &cloth, const ScarfFit &fit)
{
    // A stretched stitch can straddle the lower turn of the satchel
    // strap, even if its ends clear the leather. Lift the whole rib in
    // the direction of the free cloth. Share the displacement along
    // the warp so that a single corner cannot fold through its row.
    V lift[Rows + 1]{};
    for (auto &step : lift)
        step = V::ZeroVector;
    for (int j = 10; j < Rows; ++j)
    {
        auto midway = [&](int k) { return .5 * (cloth[j][k] + cloth[j + 1][k]); };
        const V centre = midway(Columns / 2);
        for (const auto &tab : fit.skirt.leather)
        {
            if (V::DistSquared(centre, tab.side) > .026)
                continue;
            for (const V &end : {tab.front, tab.behind})
            {
                auto offset = [&](V p) { return p - FMath::ClosestPointOnSegment(p, tab.side, end); };
                const V out = offset(centre).GetSafeNormal(1.e-10);
                double rise = .0;
                for (int k = 0; k <= Columns; ++k)
                {
                    const V gap = offset(midway(k));
                    if (gap.SizeSquared() < .019 * .019)
                        rise = FMath::Max(rise, FMath::Clamp(.019 - (gap | out), .0, .021) *
                                                   smooth(.019, .013, gap.Size()));
                }
                if (rise <= 1.e-6)
                    continue;
                for (int i = j - 4; i <= FMath::Min(Rows, j + 5); ++i)
                {
                    const double share = smooth(5., .0, fabs(i - j - .5) - .5);
                    const V shift = out * (share * rise);
                    if (shift.SizeSquared() > lift[i].SizeSquared())
                        lift[i] = shift;
                }
            }
        }
    }
    for (int i = 6; i <= Rows; ++i)
        if (lift[i].SizeSquared() > .0)
            for (V &point : cloth[i])
                point += lift[i];
}

static bool clearLayers(Surface (&tails)[2], const ScarfFit &fit, bool freeEnds, bool finalPass)
{
    const V face = (tails[1][0][Columns / 2] - tails[0][0][Columns / 2]).GetSafeNormal(1.e-12, Z);
    for (int pass = 0; pass < (freeEnds ? 4 : fit.rolling > 0. ? 8 : 4); ++pass)
    {
        Strip spans[2 * Rows];
        V push[2][Rows + 1];
        for (int layer = 0; layer < 2; ++layer)
        {
            for (V &q : push[layer])
                q = V::ZeroVector;
            for (int i = 0; i < Rows; ++i)
                spans[layer * Rows + i].sample(tails[layer], i);
        }
        double largest = 0.;
        auto spread = [&](int row, V move) {
            int j = row % Rows;
            for (int k = FMath::Max(1, j - 2); k <= FMath::Min(Rows, j + 3); ++k)
            {
                double weight = 1. - smooth(.57, 3.26, fabs(k - j - .5));
                V &p = push[row / Rows][k];
                V shift = move * weight;
                if (p.SizeSquared() < shift.SizeSquared())
                    p = shift;
            }
        };
        for (int i = 0; i < 2 * Rows; ++i)
            for (int j = i + 1; j < 2 * Rows; ++j)
            {
                if (finalPass && i / Rows == j / Rows)
                    continue;
                if (freeEnds && (i % Rows < 10 || j % Rows < 10 || i / Rows == j / Rows))
                    continue;
                if (i / Rows == j / Rows && j < i + 7)
                    continue;
                if (i < 4 && j < Rows + 4 && j >= Rows && fit.rolling <= .0)
                    continue;
                V move = spans[i].contact(spans[j]);
                if (move.SizeSquared() < 1.e-9 || (finalPass && !spans[i].crosses(spans[j])))
                    continue;
                // A collar can block the shortest way out. If a
                // notched end remains caught slide it along the far
                // edge, where the two strips overlap at the corners.
                if (finalPass && pass >= 2 && (i % Rows >= Rows - 3 || j % Rows >= Rows - 3))
                {
                    const V slide = (spans[j].low + spans[j].high) - (spans[i].low + spans[i].high);
                    move = slide.GetSafeNormal(1.e-12, move.GetSafeNormal()) * .0059;
                }
                if (i < 8 && j >= Rows && j < Rows + 8 && fit.rolling > .0)
                {
                    // These turns are sewn in order. A shortest
                    // translation under pressure can wrongly choose
                    // the far side of the fold. Resolve the signed
                    // overlap across the cloth instead.
                    const double gap = spans[i].support(face) + spans[j].support(-face) + .0029;
                    move = face * FMath::Clamp(gap * .559, 0., .0057);
                }
                spread(i, -move);
                spread(j, move);
                largest = FMath::Max(largest, move.SizeSquared());
            }
        if (largest == .0)
            return pass != 0;
        for (int layer = 0; layer < 2; ++layer)
            for (int j = 1; j <= Rows; ++j)
                if (push[layer][j].SizeSquared() > .0)
                    for (V &p : tails[layer][j])
                        p = fit.outside(p + push[layer][j], .0029);
    }
    return true;
}

void relaxFolds(Surface &cloth, const ScarfFit &fit, bool whole)
{
    // Pressing silk between the ascending wrist and collar can
    // kink an individual edge thread all the way across the width
    // of the adjacent rib. Release that thread over a longer chord.
    // Only touch cloth where disjoint triangles actually cross.
    const int start = whole ? 0 : Rows - 16;
    for (int pass = 0; pass < 22; ++pass)
    {
        Strip spans[Rows];
        for (int i = start; i < Rows; ++i)
            spans[i].sample(cloth, i);
        bool changed = false;
        for (int i = start; i < Rows && !changed; ++i)
            for (int j = i; j < Rows; ++j)
                if (spans[i].crosses(spans[j], j == i + 1))
                {
                    if (j - i > 4)
                    {
                        // A loose end that has folded back onto the
                        // shoulder stays folded. Slide it away from
                        // the neighbouring face of the knot.
                        V delta = 2. * spans[i].contact(spans[j]);
                        // A shoulder can block the separating normal.
                        // Feed a trapped tip past the edge of the knot
                        // along the fabric after the first few passes.
                        if (pass >= 4)
                        {
                            const V along = (spans[j].low + spans[j].high) - (spans[i].low + spans[i].high);
                            delta = along.GetSafeNormal(1.e-10, delta.GetSafeNormal()) * .009;
                        }
                        for (int r = j - 2; r <= FMath::Min(j + 3, Rows); ++r)
                            for (V &point : cloth[r])
                                point = fit.outside(point + delta * smooth(3.5, .5, fabs(r - j - .5)), .0031);
                        changed = true;
                        break;
                    }
                    // The two prongs of a notched end can double back
                    // across its centre. Smoothing lengthwise cannot
                    // release a fold pinned by the very last row. Open
                    // only the crossed width and keep the notch depth.
                    if (j == Rows - 1 && pass >= 4)
                    {
                        const V along = (cloth[Rows][Columns / 2] - cloth[Rows - 3][Columns / 2]).GetSafeNormal();
                        const V span = cloth[Rows][Columns] - cloth[Rows][0];
                        const V across = (span - along * (span | along)).GetSafeNormal();
                        for (int r = Rows - 2; r <= Rows; ++r)
                            for (int k = 1; k < Columns; ++k)
                            {
                                V &point = cloth[r][k];
                                const V rib = FMath::Lerp(cloth[r][0], cloth[r][Columns], double(k) / Columns);
                                const double ease = FMath::Clamp(((rib - point) | across) * .73, -.006, .006);
                                point = fit.outside(point + across * ease, .0031);
                            }
                    }
                    // The brooch can compress several very short rows
                    // into one plane. Span the full reinforced section
                    // if the nearer chord has folded back on itself.
                    const bool bound = pass >= 16 && j < 10;
                    const int a = bound ? 0 : FMath::Max(0, i - 2);
                    const int b = bound ? 11 : i < 3 && pass >= 3 ? 8 : FMath::Min(Rows, j + 2);
                    for (int r = a + 1; r < b; ++r)
                        for (int k = 0; k <= Columns; ++k)
                        {
                            const V chord = FMath::Lerp(cloth[a][k], cloth[b][k], double(r - a) / (b - a));
                            V &point = cloth[r][k];
                            const V step = ((chord - point) * .581).GetClampedToMaxSize(.012);
                            point = fit.outside(point + step, .0031);
                        }
                    changed = true;
                    break;
                }
        if (!changed)
            break;
    }
}

// After a sharp turn a sleeve can pin a folded ribbon against its
// own fixed edge. Test only triangles near the knot. If the static
// pass cannot release that fold, transport the last clear stitches
// with the knot, fading back to the live cloth down each tail.
void steadyBinding(SilkSurface &s, Surface (&tails)[2], bool thrown)
{
    if (!thrown)
    {
        s.seamReady = false;
        return;
    }
    constexpr int end = SilkSurface::Binding;
    const V anchor = tails[0][0][Columns / 2];
    const FQuat basis = FRotationMatrix::MakeFromXY(tails[1][0][Columns / 2] - anchor,
                                                   tails[0][0][Columns] - tails[0][0][0]).ToQuat();
    auto caught = [](const Surface (&weave)[2], int stop) {
        Strip spans[Rows * 2];
        for (int j = 0; j < Rows * 2; ++j)
            spans[j].sample(weave[j / Rows], j % Rows);
        for (int i = 0; i < 2 * Rows; ++i)
            for (int j = i; j < 2 * Rows; ++j)
                if ((i % Rows < stop || j % Rows < stop) &&
                    spans[i].crosses(spans[j], j == i + 1 && i / Rows == j / Rows))
                    return true;
        return false;
    };

    if (caught(tails, end / 2))
    {
        if (s.seamReady)
        {
            Surface candidate[2];
            FMemory::Memcpy(candidate, tails, sizeof(candidate));
            for (int sheet = 0; sheet < 2; ++sheet)
                for (int j = 1; j < end; ++j)
                    for (int k = 0; k <= Columns; ++k)
                    {
                        const V carried = anchor + basis.RotateVector(s.seam[sheet][j][k]);
                        V &at = candidate[sheet][j][k];
                        at = FMath::Lerp(at, carried, smooth(end, 12., j));
                    }
            if (!caught(candidate, end))
                FMemory::Memcpy(tails, candidate, sizeof(candidate));
        }
        // Never hold a fold for a second frame.
        s.seamReady = false;
        return;
    }

    for (int sheet = 0; sheet < 2; ++sheet)
        for (int j = 1; j < end; ++j)
            for (int k = 0; k <= Columns; ++k)
                s.seam[sheet][j][k] = basis.UnrotateVector(tails[sheet][j][k] - anchor);
    s.seamReady = true;
}

bool unfold(Surface (&tails)[2], const ScarfFit &fit)
{
    // The last slide over the glove or buckle can return a forked
    // tip into the other tail. Separate actual crossings at rest.
    return clearLayers(tails, fit, false, true);
}

void separate(Surface (&tails)[2], const ScarfFit &fit)
{
    if (fit.rolling > 0.)
        for (int layer = 0; layer < 2; ++layer)
            collar(tails[layer], Cut[layer], fit);
    clearLayers(tails, fit, false, false);
    for (int layer = 0; layer < 2; ++layer)
    {
        // A strand can be flattened between the bank and a sleeve.
        // A floor projection alone would push it back through the cloth.
        // Let it slide along their intersection before removing stretch
        // in the individual stitches. Use the final pose, after IK.
        if (fit.rolling > .0)
            for (int j = 2; j <= Rows; ++j)
                for (V &point : tails[layer][j])
                {
                    if (j < 8)
                        continue;
                    // A clavicle may roll forward or back under a
                    // stationary collar. Keep the lining over the
                    // embroidered yoke and the leather shoulder tabs
                    // that bridge the gap to the satchel.
                    if (V::DistSquared(point, fit.tie) < .243)
                    {
                        auto deflect = [&](V a, V b, double radius) {
                            V path = b - a;
                            double t = sat(((point - a) | path) / FMath::Max(1.e-9, path.SizeSquared()));
                            V p = a + path * t;
                            if (V::DistSquared(point, p) < radius * radius)
                                point = fit.outside(
                                    p + radius * (point - p).GetSafeNormal(1.e-10, fit.spine.RotateVector(Z)),
                                    .0034);
                        };
                        for (int pass = 0; pass < 3; ++pass)
                        {
                            V prior = point;
                            for (int side = 0; side < 2; ++side)
                            {
                                const V local = fit.spine.UnrotateVector(point - fit.seat);
                                V base(-.067, side ? .091 : -.091, .394), scale(.111, .094, .087);
                                V delta = (local - base) / scale;
                                if (delta.SizeSquared() < 1.)
                                    point =
                                        fit.outside(fit.seat + fit.spine.RotateVector(
                                                                   base + scale * delta.GetSafeNormal(1.e-12, Z)),
                                                    .0034);
                                const auto &tab = fit.skirt.leather[side];
                                // The short lining is held between the bag and the
                                // outside panel. It cannot be pulled under the rivet.
                                // The long free end can curl around either edge. Sliding
                                // around the two sides of a capsule independently can put one
                                // corner under the strap. Continue its outer face over the
                                // jacket so the whole cloth passes the buckle on the same side.
                                if (layer == 0 && V::DistSquared(point, tab.side) < .017)
                                {
                                    const V sideUp = fit.spine.RotateVector(side ? Y : -Y);
                                    auto cover = [&](V a, V b) {
                                        const V unit = (b - a).GetSafeNormal(1.e-10);
                                        V n = (sideUp - unit * (unit | sideUp)).GetSafeNormal(1.e-10, sideUp);
                                        V q = FMath::ClosestPointOnSegment(point, a, b);
                                        const V off = point - q;
                                        const double depth = off | n;
                                        if (depth >= .027 || depth < -.086)
                                            return;
                                        const double across = (off - n * depth).SizeSquared();
                                        const double lift = (.027 - depth) * smooth(.00397, .00043, across) *
                                                            smooth(-.086, -.041, depth);
                                        if (lift > .000005)
                                            point = fit.outside(point + n * lift, .0033);
                                    };
                                    cover(tab.front, tab.side);
                                    cover(tab.side, tab.behind);
                                }
                                deflect(tab.front, tab.side, layer ? .037 : .031);
                                deflect(tab.side, tab.behind, layer ? .038 : .031);
                                deflect(tab.handle, tab.bend, .028);
                                deflect(tab.bend, tab.shoulderSeam, .033);
                            }
                            if (V::DistSquared(point, prior) < 1.e-9)
                                break;
                        }
                    }
                    for (const auto &leg : fit.skirt.legs)
                    {
                        const V delta = point - leg.ankle;
                        if (delta.SizeSquared() < .141 * .141)
                            point = fit.outside(leg.ankle + .141 * delta.GetSafeNormal(1.e-12, Y), .0031);
                    }
                    if (V::DistSquared(point, fit.elbow) > .168)
                        continue;
                    auto freeSleeve = [&](V a, V b, bool cuff) {
                        V axis = b - a;
                        const double run = 1. / FMath::Max(.000001, axis.SizeSquared());
                        for (int pass = 0; pass < 6; ++pass)
                        {
                            const double t = sat(((point - a) | axis) * run);
                            const V center = a + t * axis;
                            const V offset = point - center;
                            const double radius =
                                cuff ? .080 + .012 * smooth(.0, .33, t) - .034 * smooth(.57, .914, t)
                                     : .097 - .020 * smooth(.383, .976, t);
                            if (offset.SizeSquared() >= radius * radius)
                                break;
                            const V out = center + radius * offset.GetSafeNormal(1.e-12, Y);
                            const V lifted =
                                fit.skirt.floorPatch.active ? fit.skirt.floorPatch.lift(out, .005) : out;
                            const V n = (lifted - out).GetSafeNormal(1.e-12);
                            point = lifted;
                            if (!n.IsNearlyZero())
                            {
                                const double h = (lifted - center) | n;
                                const V slide = (offset - n * (offset | n)).GetSafeNormal(1.e-12);
                                const double distance = sqrt(FMath::Max(.0, radius * radius - h * h));
                                point = center + n * h + slide * distance;
                            }
                            point = fit.outside(point, .0031);
                        }
                    };
                    freeSleeve(fit.shoulder, fit.elbow, false);
                    freeSleeve(fit.elbow, fit.wrist, true);
                }
        strain(layer, tails[layer], fit, Rows, 7);
        if (fit.rolling > 0.)
        {
            facing(layer, tails[layer], fit);
            strain(layer, tails[layer], fit, Rows, 4);
            easeCreases(layer, tails[layer], fit);
        }
    }
    // A sleeve can press both layers together after the last
    // collision pass. Open just the free ends, away from the knot.
    if (fit.rolling > .0)
    {
        clearLayers(tails, fit, true, false);
        for (auto &weave : tails)
            releaseTwist(weave, fit);
        // Let the back of the bicep take the load when the knot
        // follows the raised collar during the last push to standing.
        // A free corner can fall behind it after the length solve.
        const V upper = fit.elbow - fit.shoulder;
        const V ahead = fit.spine.RotateVector(X), right = fit.spine.RotateVector(Y);
        const double unit = 1. / FMath::Max(.00001, upper.SizeSquared());
        for (auto &weave : tails)
            for (int j = 10; j <= Rows; ++j)
                for (V &point : weave[j])
                {
                    const double u = sat(((point - fit.shoulder) | upper) * unit);
                    const V offset = point - (fit.shoulder + upper * u);
                    // Only the inside edge needs this extra clearance.
                    // Pushing the outside edge as well would narrow the
                    // tail where it folds over the point of the elbow.
                    const double inside = smooth(-.006, -.026, offset | right) *
                                          smooth(-.006, -.026, offset | ahead) * smooth(.515, .355, u);
                    const double push = (.106 - offset.Size()) * inside;
                    if (push > .0)
                        point = fit.outside(point + push * offset.GetSafeNormal(1.e-10, -X), .0032);
                }
        // A full turn can sweep the forearm across the middle of
        // either tail. Recheck the folded cuff after the last length
        // and crease solves, including the reverse of the glove.
        const V arm = fit.wrist - fit.elbow;
        const double inv = 1. / FMath::Max(.00001, arm.SizeSquared());
        for (auto &weave : tails)
            for (int j = 10; j <= Rows; j++)
                for (V &point : weave[j])
                {
                    const auto &glove = fit.skirt.gloves[1];
                    if (V::DistSquared(point, glove.palm) < .0121)
                        point = fit.outside(point, .005);
                    double t = sat(((point - fit.elbow) | arm) * inv);
                    const V base = fit.elbow + arm * t;
                    const V offset = point - base;
                    const double radius = .078 + .009 * smooth(0., .348, t) - .029 * smooth(.55, .891, t);
                    if (offset.SizeSquared() >= radius * radius)
                        continue;
                    const V out = base + radius * offset.GetSafeNormal(1.e-12, Y);
                    point = fit.outside(out, .0033);
                    if (fit.skirt.floorPatch.active)
                    {
                        // When the cuff pins the cloth flat to the
                        // ground, give up the air gap under the silk.
                        // Sliding either corner away from the contact
                        // independently would split the panel in half.
                        const V close = fit.skirt.floorPatch.lift(out, -.005);
                        const V spare = fit.skirt.floorPatch.lift(out, .0064);
                        const double pinched = smooth(.000001, .000049, V::DistSquared(out, spare));
                        point = FMath::Lerp(point, close,
                                            pinched * smooth(.002, .00005, V::DistSquared(point, spare)));
                    }
                }

        supportCorners(tails, fit);
        easeStitches(tails);
        for (int layer = 0; layer < 2; ++layer)
        {
            auto &cloth = tails[layer];
            strain(layer, cloth, fit, Rows, 4, true);
            straightenFolds(cloth, layer);
            if (layer == 1)
                clearHem(cloth, fit);
            bridgeLeather(cloth, fit);
        }
        // If the loose end curls all the way back to the brooch, it
        // can reach the fixed row after projection off a bent sleeve.
        // The order here is known. Carry the free fold around the
        // knot, without moving either of its sewn edges.
        for (int layer = 0; layer < 2; ++layer)
        {
            Strip root, knot;
            root.sample(tails[1 - layer], 0);
            knot.sample(tails[layer], 0);
            const V around = (knot.p[0][Columns / 2] - root.p[0][Columns / 2]).GetSafeNormal(1.e-10, Z);
            auto &tail = tails[layer];
            for (int j = 9; j < Rows; ++j)
            {
                if (V::DistSquared(tail[j][Columns / 2], root.p[0][Columns / 2]) > .0121)
                    continue;
                Strip loose;
                loose.sample(tail, j);
                if (root.contact(loose).SizeSquared() < 1.e-9 && knot.contact(loose).SizeSquared() < 1.e-9)
                    continue;
                const V shift = around * FMath::Clamp(
                    .333 * (.004 + knot.support(around) + loose.support(-around)), .0, .014);
                for (int r = j - 3; r <= FMath::Min(Rows, j + 4); ++r)
                {
                    const V delta = shift * (2.23 * smooth(4.5, .5, fabs(r - j - .5)));
                    for (V &point : tail[r])
                        point = fit.outside(point + delta, .0031);
                }
            }
        }
    }
    // A cuff can crush the first stitch of a fold into a hairpin.
    // Limit only the reversal. A long bend stays free to billow.
    for (auto &tail : tails)
    {
        double pressure[Rows + 1]{};
        for (int j = 1; j < Rows - 1; ++j)
        {
            const V a = tail[j][Columns / 2] - tail[j - 1][Columns / 2];
            const V b = tail[j + 1][Columns / 2] - tail[j][Columns / 2];
            const double angle = (a | b) / sqrt(FMath::Max(1.e-16, a.SizeSquared() * b.SizeSquared()));
            const double tension = j == 1 ? smooth(.47, .288, angle) : smooth(.179, -.163, angle);
            if (tension <= .0)
                continue;
            for (int r = FMath::Max(1, j - 3); r <= FMath::Min(j + 3, Rows - 1); ++r)
                pressure[r] = FMath::Max(pressure[r], tension * smooth(4., 1., FMath::Abs(r - j)));
        }
        for (int j = 1; j < Rows; ++j)
        {
            if (pressure[j] == .0)
                continue;
            const int low = FMath::Max(0, j - 3), high = FMath::Min(j + 3, Rows);
            for (int col = 0; col <= Columns; ++col)
            {
                const V chord = FMath::Lerp(tail[low][col], tail[high][col], double(j - low) / (high - low));
                V &point = tail[j][col];
                point = FMath::Lerp(point, chord, .91 * pressure[j]);
            }
        }
        // Two neighbouring reversals can press against each other.
        // Spread the load between a common pair of anchors along
        // each warp thread, without moving the brooch.
        if (fit.rolling <= .0)
            continue;
        auto bend = [&](int j) {
            const V a = tail[j][Columns / 2] - tail[j - 1][Columns / 2];
            const V b = tail[j + 1][Columns / 2] - tail[j][Columns / 2];
            return (a | b) / sqrt(FMath::Max(1.e-16, a.SizeSquared() * b.SizeSquared()));
        };
        auto relax = [&](int j, int radius, double ease) {
            const int low = FMath::Max(0, j - radius), high = FMath::Min(j + radius + 1, Rows);
            for (int r = low + 1; r < high; ++r)
                for (int col = 0; col <= Columns; ++col)
                {
                    const V chord = FMath::Lerp(tail[low][col], tail[high][col], double(r - low) / (high - low));
                    V &point = tail[r][col];
                    point = FMath::Lerp(point, chord, ease);
                }
        };
        for (int j = 2; j < Rows - 1; ++j)
            if (pressure[j] > .0)
            {
                const double turn = bend(j);
                if (turn < .0)
                    relax(j, 3, .84 * smooth(.0, -.35, turn));
            }
        // A half twist at the tip can squeeze the binding narrower
        // than the stitch spacing. Keep the weft straight at that
        // pinch. Split a sharp twist between adjacent ribs otherwise.
        auto width = [&](int r) { return tail[r][Columns] - tail[r][0]; };
        for (int j = 2; j < Rows - 3; ++j)
        {
            const V here = width(j), next = width(j + 1);
            if (here.SizeSquared() < .010 * .010)
            {
                const double weight = smooth(.010, .005, here.Size());
                for (int r = j - 1; r <= j + 1; ++r)
                {
                    const V across = width(r), center = tail[r][Columns / 2];
                    for (int k = 0; k <= Columns; ++k)
                    {
                        const V flat = center + across * (double(k) / Columns - .5);
                        tail[r][k] = FMath::Lerp(tail[r][k], flat, weight);
                    }
                }
            }
            else if (next.SizeSquared() > .010 * .010)
            {
                const double dot = here | next;
                if (dot < .0 || dot * dot < .16 * here.SizeSquared() * next.SizeSquared())
                    relax(j, 2, .372 * smooth(.4, .224, dot / sqrt(here.SizeSquared() * next.SizeSquared())));
            }
            if (j < 14 && pressure[j] > .0)
            {
                const double turn = bend(j);
                if (turn < .189)
                    relax(j, 1, .978 * smooth(.189, .063, turn));
            }
        }
    }
}
} // namespace Spring::SilkTrim
