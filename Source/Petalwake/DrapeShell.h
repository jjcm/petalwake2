#pragma once

#include "SpringGeometry.h"
#include "FeltCut.h"

namespace Spring
{
// Secondary contact for lightweight silk against a heavy riding skirt.
// A small set of supporting planes is refit to the animated folds every
// frame. Sampling the entire finished surface includes the turned hem and
// keeps a thin streamer from catching between individual embroidered petals.
struct DrapeShell
{
    struct Plane
    {
        V normal;
        double reach;
    };
    static constexpr int Count = 50;
    Plane planes[Count];
    V ground, up, spar, shoulder, elbow;
    // A single plane at the hips can be far under a rising bank at
    // the scarf tip. While rolling, keep a local patch of the same
    // walkable floor used by the feet, in horizontal world directions.
    struct Footing
    {
        static constexpr int Radius = 10;
        static constexpr int Width = 2 * Radius + 1;
        static constexpr double Step = .175;
        FQuat axis = FQuat::Identity;
        float z[Width][Width] = {};
        bool active = false;

        V lift(V q, double thickness) const
        {
            V point = axis.RotateVector(q);
            for (int pass = 0; pass < 2; ++pass)
            {
                double x = FMath::Clamp(Radius + point.X / Step, .0, double(Width - 1));
                double y = FMath::Clamp(Radius + point.Y / Step, .0, double(Width - 1));
                int i = FMath::Min(Width - 2, int(x)), j = FMath::Min(Width - 2, int(y));
                double u = x - i, v = y - j;
                double a = z[i][j], b = z[i + 1][j], c = z[i][j + 1], d = z[i + 1][j + 1];
                double low = FMath::Lerp(a, b, u), high = FMath::Lerp(c, d, u);
                double gap = point.Z - FMath::Lerp(low, high, v);
                if (gap > .174)
                    break;
                V n(FMath::Lerp(a - b, c - d, v), low - high, Step);
                n.Normalize();
                const double correction = thickness + .011 - gap * n.Z;
                if (correction <= 0.)
                    break;
                point += n * correction;
            }
            return axis.UnrotateVector(point);
        }
    } floorPatch;
    struct Passenger
    {
        V head, chest, hips;
        V paws[4] = {V(10.), V(10.), V(10.), V(10.)};
    } companion{V(10.), V(10.), V(10.)};
    FQuat facing;
    FeltLining lining;
    struct Leg
    {
        V hip, knee, ankle, tip;
    } legs[2];
    struct Glove
    {
        V cuff, palm, fingers, normal, thumb, pinky;
        double open;
    } gloves[2];
    struct Tab
    {
        V front, side, behind, handle, bend, shoulderSeam;
    } leather[2];
    explicit DrapeShell(TArrayView<const V> points, V origin, V groundNormal) : ground(origin), up(groundNormal)
    {
        int index = 0;
        auto add = [&](V n) {
            double support = -1.e10;
            for (const V &p : points)
                support = FMath::Max(support, n | p);
            planes[index++] = {n, .01 * support};
        };
        add(Z);
        add(-Z);
        for (int j = 0; j < 16; ++j)
        {
            V direction = flat((j + 4) * UE_TWO_PI / 16.);
            add(direction);
        }
        for (int j = 0; j < 16; ++j)
        {
            V direction = flat((j + 4) * UE_TWO_PI / 16.);
            add((direction * .8) + Z * .6);
            add((direction * .8) - Z * .6);
        }
        check(index == Count);
    }
    V separate(V p, double thickness) const
    {
        double overlap = 1.e8;
        V exit = Y;
        for (const auto &plane : planes)
        {
            double d = plane.reach + thickness - (plane.normal | p);
            if (d <= 0.)
                return p;
            if (d < overlap)
            {
                overlap = d;
                exit = plane.normal;
            }
        }
        // At a ridge two exits can be nearly equally short. Choosing
        // either independently on every stitch can turn the notch
        // back on itself. Blend nearby normals, then travel to the first
        // supporting plane so the full clearance is still attained.
        V direction = V::ZeroVector;
        const double spread = .013 + FMath::Min(.023, overlap);
        for (const auto &plane : planes)
        {
            double d = plane.reach + thickness - (plane.normal | p) - overlap;
            if (d < spread)
                direction += plane.normal * (sat(plane.normal | exit) * FMath::Square(1. - d / spread));
        }
        direction = direction.GetSafeNormal(1.e-12, exit);
        double step = overlap / FMath::Max(.001, exit | direction);
        for (const auto &plane : planes)
        {
            const double along = plane.normal | direction;
            if (along > .001)
                step = FMath::Min(step, (plane.reach + thickness - (plane.normal | p)) / along);
        }
        return p + direction * step;
    }
    V outside(V point, double thickness) const
    {
        V q = point;
        auto round = [&](V a, V b, double start, double end, const Glove *hand = nullptr) {
            V axis = b - a;
            double t = sat(((q - a) | axis) / FMath::Max(1.e-10, axis.SizeSquared()));
            V at = a + t * axis;
            double r = FMath::Lerp(start, end, t) + thickness;
            if (V::DistSquared(q, at) < r * r)
            {
                // A round fist opens flat against the hillside. Leave
                // room for trapped silk to slide out under the fingers
                // instead of stretching it between the hand and floor.
                V d = q - at;
                V test = d;
                if (hand && hand->open > .0)
                    test += hand->normal * ((d | hand->normal) * hand->open * (r / (.026 + thickness) - 1.));
                double length = test.Size();
                if (length < r)
                    q = at + (length < 1.e-8 ? Y * r : d * (r / length));
            }
        };
        for (const auto &leg : legs)
        {
            if (V::DistSquared(q, leg.knee) < .299)
            {
                round(leg.hip, leg.knee, .113, .079);
                round(leg.knee, leg.ankle, .107, .107);
            }
            // The toe can sweep behind the shoulder during a tumble.
            if (V::DistSquared(q, leg.tip) < .095)
                round(leg.ankle, leg.tip, .105, .077);
        }
        // A crosswind on a bank can carry either tail over the
        // opposite sleeve. Follow the cuff as well as the elbow.
        if (V::DistSquared(q, elbow) < .117)
        {
            round(shoulder, elbow, .084, .077);
            round(elbow, gloves[0].cuff, .084, .066);
        }
        // Pip braces and lowers her back in the slipstream. Let a
        // loose end trail over her shoulders even mid-leap.
        if (V::DistSquared(q, companion.chest) < .228)
        {
            round(companion.hips, companion.chest, .101, .104);
            round(companion.chest, companion.head, .104, .113);
            // At takeoff the front feet extend well beyond the
            // chest. Let a loose end slide off the extended paw.
            for (const V &paw : companion.paws)
                if (V::DistSquared(q, paw) < .005)
                    round(paw, paw, .044, .044);
        }
        // Include the far hand when a tail whips around the body.
        for (const auto &glove : gloves)
            if (V::DistSquared(q, glove.palm) < .038)
            {
                round(glove.cuff, glove.palm, .049, .059, &glove);
                round(glove.palm, glove.fingers, .059, .068, &glove);
                round(glove.cuff, glove.thumb, .039, .026);
                round(glove.palm, glove.pinky, .037, .029);
            }
        // The last fold of leather stands proud of the jacket and
        // flexes as a hand is raised to receive the parcel.
        for (const auto &tab : leather)
        {
            // A loose tail can slide under the turned edge between
            // the shoulder seam and the upper edge of the bag.
            if (V::DistSquared(q, tab.bend) < .019)
            {
                round(tab.handle, tab.bend, .017, .017);
                round(tab.bend, tab.shoulderSeam, .017, .016);
            }
            if (V::DistSquared(q, tab.side) < .03)
            {
                round(tab.front, tab.side, .021, .026);
                round(tab.side, tab.behind, .026, .023);
            }
        }
        // Fit the rounded saddle and shaft in the same frame as the
        // rolling garment. In a slow start the long tail can settle
        // on the pommel before the slipstream reaches it.
        if ((q - spar).SizeSquared() < 5.65)
        {
            const V at = facing.UnrotateVector(q - spar);
            if (fabs(at.Y) < .29 && fabs(at.Z) < .356)
            {
                auto wood = [&](V a, V b, double ra, double rb) {
                    round(spar + facing.RotateVector(a), spar + facing.RotateVector(b), ra, rb);
                };
                if (at.X > -.341 && at.X < .268)
                    wood({-.157, .0, .035}, {.076, .0, .035}, .111, .109);
                if (at.X < .157)
                    wood({-.829, .0, -.0}, {.054, .0, .015}, .054, .052);
                if (at.X > -.062)
                {
                    wood({.015, .0, .012}, {.341, .01, .111}, .052, .05);
                    wood({.341, .01, .111}, {.79, .0, .122}, .051, .051);
                    wood({.79, .0, .122}, {1.36, -.01, .192}, .05, .067);
                }
                if (at.X < -.501)
                {
                    wood({-.692, .0, .055}, {-1.043, .0, .032}, .148, .157);
                    // The fanned straw extends past the last tie. A
                    // loose broom can brush that end across the scarf.
                    wood({-1.03, .0, -.025}, {-2.082, .0, -.107}, .13, .219);
                }
            }
        }
        q = separate(q, thickness);
        if (floorPatch.active)
            return floorPatch.lift(q, thickness);
        return q + up * FMath::Max(.0, ((ground - q) | up) + thickness + .006);
    }
};
} // namespace Spring
