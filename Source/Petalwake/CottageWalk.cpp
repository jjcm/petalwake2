#include "Doorstep.h"

using namespace Spring;

namespace
{
// Keep these footprints in the same metre coordinates as the carpentry.
// The player, Pip and the camera share the same door opening. Furniture
// shorter than the lens does not shorten the boom when looking over it.
struct Footprint
{
    double left, front, right, back, height;

    double distance(V p) const
    {
        double dx = FMath::Max(left - p.X, p.X - right);
        double dy = FMath::Max(front - p.Y, p.Y - back);
        if (FMath::Min(dx, dy) < .0)
            return FMath::Max(dx, dy);
        return sqrt(dx * dx + dy * dy);
    }

    double intercept(V a, V b, double margin) const
    {
        double enter = .0, leave = 1.;
        auto trim = [&](double first, double second, double lo, double hi) {
            double delta = second - first;
            if (fabs(delta) < .000001)
                return first >= lo - margin && first <= hi + margin;
            double u = (lo - margin - first) / delta, v = (hi + margin - first) / delta;
            enter = FMath::Max(enter, FMath::Min(u, v));
            leave = FMath::Min(leave, FMath::Max(u, v));
            return enter <= leave;
        };
        if (trim(a.X, b.X, left, right) && trim(a.Y, b.Y, front, back) && trim(a.Z, b.Z, -1.2, height))
            return enter;
        return 1.;
    }

    // If the boom grazes a corner while turning, the nearest safe
    // eye lies alongside it. Retracting by the full length past the
    // corner instead makes a one-frame jump even at high frame rates.
    void slide(V start, V &eye) const
    {
        constexpr double margin = .092;
        double t = intercept(start, eye, margin);
        if (t >= 1.)
            return;
        // A small tangent slide can leave the lens clear around the
        // corner. For a head-on approach, pull the lens up to the face.
        double travel = V::Dist2D(start, eye);
        V best = FMath::Lerp(start, eye, t);
        double cost = V::DistSquared2D(eye, best);
        auto consider = [&](V candidate) {
            double d = V::DistSquared2D(eye, candidate);
            if (d < cost && intercept(start, candidate, margin - .004) > .9999)
            {
                best = candidate;
                cost = d;
            }
        };
        for (double x : {left - margin, right + margin})
        {
            consider({x, eye.Y, eye.Z});
            for (double y : {front - margin, back + margin})
            {
                consider({eye.X, y, eye.Z});
                V corner(x, y, start.Z);
                V away = (corner - start).GetSafeNormal2D();
                double len = FMath::Min(travel, (eye - start) | away);
                if (len <= .0)
                    continue;
                V candidate = start + len * away;
                candidate.Z = eye.Z;
                consider(candidate);
            }
        }
        eye.X = best.X;
        eye.Y = best.Y;
    }
};

constexpr Footprint Walls[] = {
    {-11., 2.385, -Porch::Passage, 3.078, 8.},
    {Porch::Passage, 2.385, 11., 3.078, 8.},
    {-11., 2.385, -5.079, 15., 8.},
    {5.079, 2.385, 11., 15., 8.},
    {-11., 9.106, 11., 15., 8.},
    {-5.269, 1.47, -2.18, 2.62, 1.03}, // Window seat
    {1.92, 1.47, 4.51, 2.62, 1.308},   // Sorting desk
    {-5.2, 6.55, -3.14, 9.25, .91},    // Bed and bedside lamp
    {-5.2, 8.17, -2.42, 9.25, 1.772},
    {-2.42, 8.537, .26, 9.25, 2.578}, // Shelves
    {.42, 7.436, 2.88, 9.25, 3.26},   // Fireplace
    {.42, 7.19, 2.88, 7.46, .407},
    {3.49, 8.28, 5.25, 9.25, 1.129}, // Cupboard
    {3.84, 4.41, 5.2, 7.14, 1.315},  // Breakfast table
    {3.168, 4.776, 3.923, 5.514, .652},
    {-5.26, 3.10, -4.32, 4.19, 2.251},
    {1.846, 3.267, 2.254, 3.705, .121}, // Milk bowl
};

constexpr Footprint Postmistress{2.422, .514, 3.048, 1.132, 1.754};

bool aisle(V a, V b, double r)
{
    // The postmistress can be passed on either side of the counter.
    if (Postmistress.intercept(a, b, r) < 1.)
        return false;
    for (const auto &wall : Walls)
        if (wall.intercept(a, b, r) < 1.)
            return false;
    return true;
}
} // namespace

bool Porch::space(V point, double room) const
{
    V p = local(point);
    if (fabs(p.X) > HalfLength - room - .19 || p.Y < -HalfWidth + room + .24 || p.Y > Rear - room)
        return false;
    for (const auto &block : Walls)
        if (block.distance(p) < room)
            return false;
    return true;
}

bool Porch::path(V a, V b, double clearance) const
{
    V start = local(a), end = local(b);
    start.Z = end.Z = .13;
    return aisle(start, end, clearance);
}

V Porch::companion(V paws, V destination) const
{
    V a = local(paws), b = local(destination);
    a.Z = b.Z = .13;
    // Most frames are a direct run. In an alcove or across a doorway,
    // route around convex corners. Re-evaluate from the current paws so
    // an abrupt turn by Lark never leaves an old destination queued up.
    if (aisle(a, b, .117))
        return destination;
    const V nodes[] = {
        a,
        b,
        {-.69, 1.973, .13},
        {.69, 1.973, .13},
        {0., 2.71, .13},
        {-.699, 3.47, .13},
        {.699, 3.47, .13},
        {2.039, .164, .13},
        {3.473, .115, .13},
        {1.59, 1.031, .13},
        {4.841, 1.181, .13},
        {-1.884, 1.136, .13},
        {-3.958, 4.529, .13},
        {-2.73, 6.17, .13},
        {-2.085, 7.811, .13},
        {.02, 6.825, .13},
        {3.183, 6.821, .13},
        {3.184, 7.909, .13},
        {3.471, 7.473, .13},
        {2.789, 5.821, .13},
        {2.794, 4.385, .13},
        {3.519, 4.106, .13},
    };
    constexpr int n = UE_ARRAY_COUNT(nodes);
    bool done[n] = {};
    double length[n];
    int first[n] = {};
    for (double &d : length)
        d = 1000.;
    length[0] = .0;
    for (int j = 0; j < n; ++j)
    {
        int pick = -1;
        for (int k = 0; k < n; ++k)
            if (!done[k] && length[k] < 999. && (pick < 0 || length[k] < length[pick]))
                pick = k;
        if (pick == -1)
            break;
        if (pick == 1)
            return at(nodes[first[1]]);
        done[pick] = true;
        for (int k = 1; k < n; ++k)
        {
            if (done[k])
                continue;
            double cost = length[pick] + V::Dist2D(nodes[pick], nodes[k]);
            if (cost < length[k] && aisle(nodes[pick], nodes[k], pick && k != 1 ? .202 : .078))
            {
                length[k] = cost;
                first[k] = pick ? first[pick] : k;
            }
        }
    }
    return destination;
}

// The soft limit acts on how much of the boom can extend. It is measured
// along the whole sight line rather than at the lens alone, so pivoting
// past the edge of the open door doesn't suddenly add a few metres.
void Porch::frame(V position, V &subject, V &desired, double &fov, double cuddle) const
{
    V person = local(position), from = local(subject), to = local(desired);
    V look = (subject - desired).GetSafeNormal2D();
    V tether = person;
    tether.Z = from.Z;
    double inside = smooth(2.576, 2.018, -to.Y) * smooth(5.31, 4.87, fabs(to.X));
    to.Z = FMath::Max(to.Z, 1.418 - .753 * cuddle * inside);
    if (to.Y > 2.19)
        to.Z = FMath::Min(to.Z, 2.673);
    // When running sideways through the doors the whole camera arm
    // would hit a jamb on the same frame. Tuck in before the threshold.
    double across = fabs((to - from).GetSafeNormal2D().X);
    double lateral = smooth(.327, .963, across) * smooth(1.936, .815, fabs(person.X)) *
                     smooth(2.793, .677, fabs(person.Y - 2.748));
    double reach = FMath::Lerp(1., .181, lateral);
    for (const auto &wall : Walls)
    {
        if (wall.height < 1.41 && to.Z > 1.408)
            continue;
        double start = wall.distance(tether);
        for (int i = 1; i <= 34; ++i)
        {
            double t = double(i) / 34.;
            if (t >= reach)
                break;
            V p = FMath::Lerp(tether, to, t);
            double d = wall.distance(p);
            if (d >= .574 || d > start + .264 || p.Z >= wall.height + .12)
                continue;
            double away = smooth(.0, .264, d - start);
            double restriction = (1. - t) * smooth(.574, .089, d) * (1. - away);
            reach = FMath::Min(reach, 1. - restriction);
        }
        reach = FMath::Min(reach, wall.intercept(tether, to, .086));
    }
    double length = V::Dist2D(tether, to) * reach;
    double close = smooth(2.32, .638, length) * smooth(.883, .212, reach);
    V end = FMath::Lerp(tether, to, reach);
    end.Z = FMath::Max(end.Z, 1.41 + 1.116 * close - .744 * cuddle * inside * (1. - close));
    if (fabs(end.Y - Threshold) < .45)
        end.Z = FMath::Min(end.Z, 2.402);
    desired = at(end);
    // In a tight corner keep the room ahead in view above the brim.
    // Looking down at the original target would fill the lens with felt.
    subject += (look * 1.621 + Z * .541) * close;
    fov += 9.7 * close;
}

// A fast run can outrun the smoothed camera. Project that last fraction
// onto the same side of the actual wall as the courier, preserving the
// optical axis of the damped orbit while the boom catches up.
void Porch::guard(V position, V &eye, V &focus) const
{
    V start = local(position), end = local(eye);
    start.Z = 1.364;
    V next = end;
    for (const auto &wall : Walls)
    {
        if (wall.height < 1.41)
        {
            // Retain the low camera for Pip. If a table would rise
            // into the shot, crane over its edge before sweeping past.
            double stand = smooth(.624, .127, wall.distance(next));
            next.Z = FMath::Max(next.Z, .659 + stand * (wall.height - .548));
            continue;
        }
        wall.slide(start, next);
    }
    // A nearby second wall can block the tangent solution at a corner.
    double reach = 1.;
    for (const auto &wall : Walls)
        if (wall.height >= 1.41)
            reach = FMath::Min(reach, wall.intercept(start, next, .061));
    double heightAtEye = next.Z;
    next = FMath::Lerp(start, next, reach);
    double proximity = smooth(1.769, .657, V::Dist2D(start, next));
    next.Z = FMath::Max(heightAtEye, .628 + 1.793 * proximity);
    double door = smooth(.741, .44, fabs(next.Y - Threshold));
    double height = FMath::Lerp(2.662, 2.408, door);
    if (next.Y > 2.02 || (next.X > 1.29 && next.Y > .243))
        next.Z = FMath::Min(next.Z, height);
    if (!next.Equals(local(eye), .000001))
    {
        V correction = at(next) - eye;
        eye += correction;
        focus += correction;
    }
}
