#pragma once

#include "Ensemble.h"
#include "Livery.h"

namespace Livery
{
struct ShoulderSection
{
    struct Vector
    {
        int16 x, y, z;
        V unpack() const { return .0001 * V(x, y, z); }
    } middle, across;
    struct Pin
    {
        Vector point;
        uint8 weights[10];
        V locate(const PlayerRig &actor, const int (&joints)[10]) const
        {
            V p = point.unpack() + actor.saddle;
            V out = V::ZeroVector;
            for (int i = 0; i < 10; ++i)
                if (weights[i])
                {
                    auto &joint = actor.joints[joints[i]];
                    out += (joint.at + joint.turn.RotateVector(p - joint.rest)) * double(weights[i]);
                }
            return out / 255.;
        }
    } pin[3];
};
#include "SatchelFit.inl"

// A strip of heavy leather bends more gently than the jacket. Project
// three points per section onto the actual bind mesh offline. At runtime
// evaluate their skin weights with this frame's bones, smooth the strip
// lengthwise and lay both edges over the convex side of the coat.
struct Harness
{
    static constexpr int Count = 45;
    V center[Count], width[Count], normal[Count];
    void shape(const PlayerRig &actor, int side, V hip, FQuat spine, V start, V end, double walk, double roll)
    {
        const auto &arm = actor.limb[side];
        const int bones[] = {actor.spine[0], actor.centre,  actor.neck, actor.skull,
                             arm.clavicle,   arm.arm,       arm.hip,    actor.limb[1 - side].clavicle,
                             actor.spine[1], actor.spine[2]};
        auto chest = [&](V p) { return hip + spine.RotateVector(p); };
        const auto &sections = Pattern[side];
        // When the upper arm swings back, the sleeve bunches between
        // the edge of the bag and the tab. Let the rear strap slide a
        // few millimetres towards the spine along the top buckle.
        const V upper = spine.UnrotateVector(actor.elbowAt[side] - actor.shoulder[side]);
        const V fore = spine.UnrotateVector(actor.wristAt[side] - actor.elbowAt[side]);
        const double bent = smooth(.11, .19, side ? fore.Y : -fore.Y);
        // The punched end lifts slightly away from the bag when
        // a hanging sleeve brushes the rear edge of the strap.
        const double tug = roll * smooth(-.13, -.16, upper.X) * smooth(-.05, -.117, upper.Z) *
                           smooth(.098, .054, fabs(upper.Y));
        const V slide = spine.RotateVector({-.003, side ? -.0044 : .0044, .0016}) * smooth(-.126, -.179, upper.X);
        // Lifting the arm carries the coat's side seam up and out
        // beneath the last tab. Pay out a little extra belt there.
        const double gather = smooth(.11, .196, fabs(upper.Y)) * smooth(-.173, -.061, upper.Z);
        // When an elbow closes against the ribs, compress the wool
        // under the punched end. A free buckle keeps its full loft.
        const double squeeze =
            smooth(.101, .058, fabs(upper.Y)) * smooth(.109, .047, fabs(upper.X)) * smooth(-.153, -.207, upper.Z);
        const V inward = spine.RotateVector(Y) * ((side ? -.0053 : .0053) * squeeze);
        V first = start - chest(sections[0].middle.unpack());
        V last = end - chest(sections[Count - 1].middle.unpack());
        V jacket[Count][3];
        for (int j = 0; j < Count; ++j)
        {
            auto &q = sections[j];
            V back = chest(q.middle.unpack());
            V edge = spine.RotateVector(q.across.unpack());
            double followBody = smooth(1., 8., j) * smooth(43., 35., j);
            V stitch[3];
            for (int i = 0; i < 3; ++i)
            {
                jacket[j][i] = q.pin[i].locate(actor, bones);
                stitch[i] = FMath::Lerp(back + edge * ((i - 1) * .01475), jacket[j][i], followBody);
            }
            center[j] = .25 * (stitch[0] + 2. * stitch[1] + stitch[2]) + first * smooth(6., 0., j) +
                        last * smooth(35., 44., j);
            width[j] = FMath::Lerp((stitch[2] - stitch[0]) / .0295, edge, .17);
        }
        auto fair = [](V(&line)[Count]) {
            for (int pass = 0; pass < 5; ++pass)
            {
                V preceding = line[0];
                for (int j = 1; j < Count - 1; ++j)
                {
                    V current = line[j];
                    line[j] = .25 * (preceding + 2. * current + line[j + 1]);
                    preceding = current;
                }
            }
        };
        fair(center);
        fair(width);
        double loft[Count];
        for (int j = 0; j < Count; ++j)
        {
            V along = center[FMath::Min(Count - 1, j + 1)] - center[FMath::Max(0, j - 1)];
            normal[j] = (along ^ width[j]).GetSafeNormal(1.e-12, Z);
            width[j] = (normal[j] ^ along).GetSafeNormal(1.e-12, Y);
            double clearance = -1.;
            for (const V &q : jacket[j])
                clearance = FMath::Max(clearance, (q - center[j]) | normal[j]);
            loft[j] = .0058 + FMath::Clamp(clearance + .00096, -.0009, .017);
            if (j >= 39)
                loft[j] = .013;
        }
        for (int pass = 0; pass < 2; ++pass)
        {
            double previous = loft[0];
            for (int j = 1; j < Count - 1; ++j)
            {
                double current = loft[j];
                loft[j] = FMath::Max(current, .25 * (previous + 2. * current + loft[j + 1]));
                previous = current;
            }
        }
        for (int j = 0; j < Count; ++j)
        {
            if (j < 6)
                loft[j] = FMath::Clamp(loft[j], .0075, .0131) + .0027 * smooth(.0, 2., j) * smooth(6., 3., j);
            if (j >= 38)
            {
                // Thicker doubled-over leather at the punched end.
                // Allow space for the side seam pulling up as the
                // shoulder rolls across the body.
                constexpr double leatherTab[] = {.0305, .0315, .0275, .019, .012, .007, .003};
                loft[j] = leatherTab[j - 38];
            }
            loft[j] += .0132 * gather * smooth(34., 36., j) * smooth(42., 39., j);
            // Hold the lower strap clear of the seam as the buckle
            // slides inwards under the elbow on the return swing.
            // On a backswing the coat also gathers under the
            // chest strap, particularly on a hurried first step.
            loft[j] += walk * (.0021 * smooth(17., 20., j) * smooth(25., 22., j) +
                               .010 * smooth(32., 35., j) * smooth(42., 39., j) +
                               .0114 * smooth(38., 40., j) * smooth(43., 40., j));
            // The jacket pulls taut along the rib cage when the bag
            // tumbles over. Keep the lower rivet outside the cinch.
            loft[j] += roll * (.02 * smooth(36., 39., j) * smooth(44., 41., j) +
                               .003 * smooth(6., 10., j) * smooth(17., 14., j));
            // A raised elbow pulls the lower turn over the hip.
            // A close forward reach traps the opposite edge under
            // the sleeve. Let it slide a few mm towards the buttons.
            loft[j] += .008 * roll * smooth(.055, .132, upper.Z) * smooth(34., 37., j) * smooth(41., 38., j);
            // As a steeply raised elbow rolls a sleeve into the yoke,
            // let the strap slip towards the collar. Allow the hip
            // loop to float out with the bag on a high forward reach.
            const double overhead = roll * smooth(.103, .169, upper.Z) * smooth(.11, .066, fabs(upper.Y));
            center[j] += spine.RotateVector({.0, side ? -.012 : .012, .0061}) *
                         (overhead * smooth(5., 9., j) * smooth(17., 13., j));
            // A crossed sleeve presses down on the front loop.
            // Follow the sleeve only at the centre of the loose strap.
            const double across = (side ? -1. : 1.) * upper.Y;
            const double press = roll * smooth(.13, .049, fabs(upper.Z)) * smooth(19., 23., j) *
                                 smooth(31., 27., j);
            // A reach across the brass adjuster nudges the leather
            // towards the buttons before the sleeve draws it down.
            const double slip = smooth(.11, .172, upper.X) * (.0044 * smooth(.03, .1, across) +
                                                              .0033 * bent * smooth(.012, .041, across));
            center[j] += spine.RotateVector({.0, side ? -slip : slip, -.006 * smooth(.057, .16, across)}) * press;
            center[j] += spine.RotateVector(X) * (.0086 * tug * smooth(39., 43., j));
            const double reach = roll * smooth(-.057, .041, upper.Z) * smooth(.024, .118, upper.X);
            loft[j] += .012 * reach * smooth(34., 36., j) * smooth(41., 38., j);
            // An outward reach draws the bottom rivet up, and the
            // sleeve presses the facing above it towards the buttons.
            const double spread = roll * smooth(.104, .17, upper.X) * smooth(.034, .084, -across);
            center[j] += spine.RotateVector(Y) * ((side ? -.0027 : .0027) * spread * smooth(25., 28., j) *
                                                  smooth(32., 30., j) * smooth(-.027, -.073, upper.Z));
            center[j] += spine.RotateVector(Z) * (.0041 * spread * smooth(.011, .057, upper.Z) *
                                                  smooth(33., 36., j) * smooth(40., 38., j));
            const double narrow = smooth(.092, .013, fabs(upper.Y)) * smooth(.078, .147, upper.X);
            width[j] *= 1. - .159 * narrow * smooth(25., 29., j) * smooth(34., 30., j);
            center[j] += normal[j] * loft[j] + slide * smooth(10., 5., j);
            center[j] += inward * (smooth(34., 38., j) * smooth(44., 40., j));
            center[j] += spine.RotateVector({-.005, side ? -.004 : .004, .002}) * (roll * smooth(14., 4., j));
        }
    }
    V leather(int j, double e) const { return center[j] + width[j] * (.0135 * e) - normal[j] * (.00085 * e * e); }
    void sew(Geo &g) const
    {
        for (int j = 0; j < Count; ++j)
            for (int k = -2; k <= 2; ++k)
            {
                const double e = k * .5;
                C dyeColor = abs(k) == 2 ? hideColor(0x612828) : hideColor(0x963f20);
                V n = (normal[j] + width[j] * (.143 * e)).GetSafeNormal();
                int m = g.tex(leather(j, e), dyeColor, n, UV(.16 * e, 3. + .133 * j));
                if (j && k != -2)
                    g.quad(m - 6, m - 1, m, m - 5);
            }
    }
    void finish(Geo &g) const
    {
        for (double side : {-1., 1.})
        {
            // Rolled, burnished edges. The little broken thread line
            // along each one follows the same deformation as the leather.
            g.cord(
                [&](double t) {
                    int j = FMath::RoundToInt(t * (Count - 1));
                    return leather(j, side) - .0008 * normal[j];
                },
                .00156, conker(), Count - 1, 5, normal[0]);
            C thread = hideColor(0xd19259);
            for (int j = 3; j < Count - 3; ++j)
            {
                for (double start : {.05, .55})
                {
                    for (double f : {start, start + .31})
                        for (double w : {-.00059, .00059})
                        {
                            double e = side * .78;
                            auto at = [&](int i) { return leather(i, e) + w * width[i] + .00048 * normal[i]; };
                            g.add(FMath::Lerp(at(j), at(j + 1), f), thread,
                                  FMath::Lerp(normal[j], normal[j + 1], f));
                        }
                    int a = g.p.Num() - 4;
                    g.quad(a, a + 2, a + 3, a + 1);
                }
            }
        }
        // A small antique brass length adjuster doubly secured at
        // the breast, where its glint reads in the delivery close-up.
        int k = 23;
        V along = (center[k + 1] - center[k - 1]).GetSafeNormal();
        auto corner = [&](double a, double b) {
            return center[k] + width[k] * (.0162 * a) + along * (.0114 * b) + normal[k] * .002;
        };
        for (double side : {-1., 1.})
        {
            g.tube(corner(side, -1.), corner(side, 1.), .00254, .00254, brass(), 8);
            g.tube(corner(-1., side), corner(1., side), .00254, .00254, brass(), 8);
            g.oval(corner(side, side), V(.00267), brass(), 8);
            g.oval(corner(side, -side), V(.00267), brass(), 8);
        }
        g.tube(corner(-1., 0.), corner(1., 0.), .00174, .00174, brass(), 8);
        g.oval(center[k + 3] + normal[k + 3] * .0016, V(.00268), brass(), 8);
    }
};
} // namespace Livery
