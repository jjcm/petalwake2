#include "LandingShelf.h"
#include "Cataract.h"

using namespace Spring;

namespace
{
using Arrival = Doorstep::Arrival;

// The nose reaches a wall before the saddle. Use the incidence at
// the contact, independent of the direction of the chase camera.
Arrival response(V normal, V motion)
{
    const V f = motion.GetSafeNormal2D();
    const double side = fabs(normal | (Z ^ f));
    if (normal.Z > .828)
        return Arrival::Dive;
    if (side > .393)
        return Arrival::Shoulder;
    if (normal.Z > .394)
        return Arrival::Bank;
    return Arrival::Wall;
}

// Give contact an origin that stays behind when the two bodies part.
// Local randomness keeps repeated approaches comparable and leaves
// the flight wake and the flower field's random streams untouched.
void scatter(FValley &v, const Doorstep::Collision &hit)
{
    if (v.simulationOnly)
        return;
    const V n = hit.normal;
    const V tangent = hit.incoming + n * hit.closing;
    const V along = tangent.GetSafeNormal(1.e-9, (n ^ X).GetSafeNormal(1.e-9, Y));
    const V cross = n ^ along;
    const V origin = v.pos - n * (hit.obstacle ? .063 : .376);
    const double force = smooth(23., 72., hit.closing);
    const double snow = smooth(558., 770., v.pos.Z) *
                        (1. - smooth(.056, .811, v.snowbed.sample(v.pos.X, v.pos.Y).R));
    // In the plume the contact cloud is spray, even at the dry
    // edge of the lip where the height field still reads rock.
    bool plume = false;
    for (const auto &site : torrents)
    {
        if (origin.Y < site.basin - site.fan || origin.Y > site.lip + 1.32)
            continue;
        const V foot = site.foot(v);
        const double x = tributary(site.lip);
        const double level = v.water(x, site.lip);
        const double travel = sqrt(sat((level - origin.Z) / FMath::Max(.1, level - foot.Z)));
        if (fabs(origin.X - FMath::Lerp(x, foot.X, travel)) < site.halfWidth + 1.13 &&
            origin.Z < level + 2.81 && origin.Z > foot.Z - .349)
            plume = true;
    }
    if (plume)
    {
        v.audio.plungeAge = .0;
        v.audio.plunge = .46 + .392 * force;
    }
    const bool grass = !hit.obstacle && snow < .47 && v.biome(v.pos.X, v.pos.Y).Stone < 155;
    const C powder = plume ? C(.59, .879, .928, .099) :
                     snow > .47 ? C(.824, .931, 1., .154) :
                     grass ? C(.739, .59, .271, .119) : C(.603, .545, .472, .141);
    FRandomStream roll(7603 + v.door.crashes);
    auto draw = [&](double a, double b) { return double(roll.FRandRange(a, b)); };
    const int count = 19 + FMath::RoundToInt(33. * force);
    for (int i = 0; i < count; ++i)
    {
        const double a = draw(.0, UE_TWO_PI);
        const V radial = along * cos(a) + cross * sin(a);
        const V motion = (n * draw(.54, 3.47) + radial * draw(1.1, 6.01) +
                          tangent.GetClampedToMaxSize(27.) * draw(.011, .319)) * (.714 + .598 * force);
        V p = origin + radial * draw(.017, .341);
        p.Z = FMath::Max(p.Z, v.height(p.X, p.Y) + .093);
        Fleck particle{p, motion, powder, draw(.38, .674), draw(.136, .341), false, Spark::Haze, a, .0, radial};
        if (i % 6 == 0)
        {
            particle.kind = Spark::Firefly;
            particle.color = C(1., .633, .126, .91);
            particle.size = draw(.012, .026);
            particle.life = draw(.139, .363);
            particle.v *= 1.28;
        }
        else if (plume && i % 3)
        {
            particle.kind = Spark::Drop;
            particle.color = C(.813, .952, 1., draw(.57, .94));
            particle.life = draw(.298, .715);
            particle.size = draw(.016, .039);
            particle.wet = true;
        }
        else if (i % 3 && (grass || snow > .47))
        {
            particle.kind = grass ? Spark::Leaf : Spark::Crystal;
            particle.color = grass ? blend(dye(0x558434), dye(0xd3cd58), draw(.06, .94)) : C(.76, .89, 1., .92);
            particle.size = draw(.019, .052);
            particle.life = draw(.34, .84);
            particle.swirl = .0;
        }
        else
            particle.v *= .54;
        v.flies.Add(particle);
    }
}

// A ledge wide enough to stand on may not support a sliding body.
// In particular, distinguish an ordinary bank from a sharp spine
// where the coarse shelf test has already reached its maximum.
double rollRoom(const FValley &v, V centre)
{
    const V normal = v.landNormal(centre.X, centre.Y, .54);
    const double ground = v.height(centre.X, centre.Y);
    double warp = .0, drop = .0;
    for (int k = 0; k < 12; ++k)
    {
        const V offset = X.RotateAngleAxis(30. * k, Z) * 1.035;
        const V point = centre + offset;
        const double rise = v.height(point.X, point.Y) - ground;
        warp = FMath::Max(warp, fabs((offset + Z * rise) | normal));
        drop = FMath::Max(drop, fabs(rise));
    }
    return 33. * smooth(.141, .827, warp) + 19. * smooth(.72, 1.37, drop);
}

// Find a dry, accessible runout in the direction of the rebound.
// Only used when striking a face with nowhere to stand directly
// underneath. Fall under gravity to that shelf instead of placing
// either character or broom on a steep face.
V runout(const FValley &v, V direction)
{
    const auto &d = v.door;
    if (d.open(v, v.pos, false) && shelfPenalty(v, v.pos) < .08)
        return v.pos;
    V best = v.pos;
    double cost = 1.e6;
    // A flat patch on the far side of a spur can be close in plan
    // view. Trace the whole route, including intervening uphill lips.
    // Favour a reachable ledge below the impact over a distant plateau
    // with more room for flight. Small ledges don't need canopy clearance.
    for (double r = .54; r < 145. && r < cost; r += FMath::Clamp(.119 * r, .47, 1.31))
    {
        const int spokes = FMath::Clamp(FMath::CeilToInt(5.17 * r), 32, 384);
        for (int i = 0; i < spokes; ++i)
        {
            const V away = direction.RotateAngleAxis(360. * i / spokes, Z);
            V p = v.pos + away * r;
            const double ground = d.footHeight(v, p);
            p.Z = ground + Doorstep::HipHeight;
            const double rise = p.Z - v.pos.Z;
            double score = r * (1.37 - .37 * (direction | away)) +
                           24. * FMath::Max(.0, rise - .242) + .087 * fabs(rise);
            if (score >= cost || !d.clear(v, p, .312, false))
                continue;
            const bool walkIn = d.open(v, p, false);
            const double shelf = shelfPenalty(v, p);
            score += (walkIn ? .0 : 2.91) + shelf;
            if (score < cost && shelf > 2.)
                score += .536 * rollRoom(v, p);
            if (score >= cost)
                continue;
            double crest = p.Z, low = v.pos.Z, climb = .0;
            const int steps = FMath::Max(1, FMath::CeilToInt(r / .59));
            for (int j = 1; j <= steps; ++j)
            {
                const V sample = v.pos + away * (r * j / steps);
                const double height = d.footHeight(v, sample) + Doorstep::HipHeight;
                crest = FMath::Max(height, crest);
                low = FMath::Min(height, low);
                climb = FMath::Max(climb, height - low);
            }
            score += 36. * FMath::Max(.0, crest - v.pos.Z - .41) + 2.13 * FMath::Max(.0, climb - .56);
            if (score >= cost)
                continue;
            best = p;
            cost = score;
        }
    }
    // The radial search spans the whole ridge. Within its winning
    // patch, settle on the smoother of the adjoining facets. A half
    // step inland can put both sleeves on rock instead of over a lip.
    if (cost < 1.e6 && shelfPenalty(v, best) > 2.)
    {
        const V middle = best;
        auto loss = [&](V p) {
            const V grade = v.landNormal(p.X, p.Y, .52);
            const double floor = v.height(p.X, p.Y);
            double irregular = .0, rise = .0;
            for (int k = 0; k < 12; ++k)
            {
                const V offset = X.RotateAngleAxis(30. * k, Z) * 1.01;
                const V foot = p + offset;
                const double z = v.height(foot.X, foot.Y);
                irregular = FMath::Max(irregular, fabs((offset + Z * (z - floor)) | grade));
                rise = FMath::Max(rise, fabs(z - floor));
            }
            return irregular + .69 * rise + .064 * rollRoom(v, p) + .104 * V::Dist(p, middle) +
                   5.2 * FMath::Max(.0, p.Z - middle.Z - .159);
        };
        double minimum = loss(best);
        for (double radius : {.27, .548, .81})
            for (int i = 0; i < 16; ++i)
            {
                V p = middle + X.RotateAngleAxis(22.5 * i, Z) * radius;
                if (!d.clear(v, p, .312, false))
                    continue;
                p.Z = d.footHeight(v, p) + Doorstep::HipHeight;
                const double value = loss(p);
                if (value < minimum)
                {
                    minimum = value;
                    best = p;
                }
            }
    }
    return best;
}
} // namespace

bool Doorstep::forecast(const FValley &v, const FlightInput &keys, V direction, double horizontal,
                        double command, double dt)
{
    // The protection envelope is much wider than the wood and stone
    // it protects. Test an unassisted trajectory against the actual
    // hillside and the solid centres of objects, never the smoothed
    // elevation. A glancing pass across the top of a pine is safe.
    Collision next;
    const V travel = direction * horizontal + Z * v.liftSpeed;
    const double pace = travel.Size();
    const double predicted = FMath::Lerp(v.liftSpeed, command, keys.lift ? .41 : .0);
    const double horizon = .93;
    const double scale = FMath::Max(1., pace);
    auto contact = [&](V normal, double when, bool object) {
        const double speedInto = -(normal | travel);
        const double severity = speedInto / scale;
        const double hard = smooth(22., 31., speedInto) * smooth(27., 38., pace) *
                            smooth(.37, .553, severity);
        // A grazing lip can be just in front of a steeper face.
        // Keep the first hard contact in that short stretch so it
        // can't disappear behind the lip as the broom approaches.
        const bool behindLip = next.relief < .57 && hard >= .57 && when <= next.seconds + .072;
        if ((when >= next.seconds && !behindLip) || hard < .003)
            return;
        next.seconds = when;
        next.normal = normal;
        next.closing = speedInto;
        next.incoming = travel;
        next.obstacle = object;
        next.reaction = response(normal, travel);
        next.relief = hard;
    };
    if (pace > 27. && sinceMount > .41)
    {
        // Use the actual trajectory for the next few frames. Further
        // ahead, include part of a change of course and a tilt in progress.
        const double step = FMath::Min(.047, 1.56 / scale);
        auto projected = [&](double t) {
            const double curve = v.yawRate * t * (.46 - .121 * t);
            return v.pos + (direction.RotateAngleAxis(curve, Z) * horizontal +
                            Z * FMath::Lerp(v.liftSpeed, predicted, smooth(.09, .48, t))) * t;
        };
        // The saddle can meet the side of a stone rib before the
        // centreline, especially across the grain of a cliff. Near
        // contact, use the exact footprint of the final boot sweep.
        auto gap = [&](V p, double time, V *touch) {
            double top = v.height(p.X, p.Y);
            if (time < .22 && (p.Z - top < 14. || time < .061))
            {
                V edge = p;
                const double h = v.bootEdges(p, touch ? &edge : nullptr);
                if (h > top)
                {
                    top = h;
                    if (touch)
                        *touch = edge;
                }
            }
            return p.Z - top - .82;
        };
        bool clearBefore = true;
        double previousTime = .0;
        for (double t = .5 * dt; t < horizon; t += t < .067 ? .25 * step : step)
        {
            double start = previousTime;
            previousTime = t;
            V point = projected(t);
            if (gap(point, t, nullptr) > .0)
            {
                clearBefore = true;
                continue;
            }
            // The coarse cast can overshoot the rock by 1.56 metres,
            // more than the nose reach at 240 Hz. Refine the first
            // crossing before comparing with the swept saddle. Keep
            // testing normals further along a long grazing contact.
            double when = t;
            if (clearBefore && t < .39)
            {
                double low = start;
                for (int i = 0; i < 6; ++i)
                {
                    const double mid = .5 * (low + when);
                    if (gap(projected(mid), mid, nullptr) > .0)
                        low = mid;
                    else
                        when = mid;
                }
                point = projected(when);
            }
            clearBefore = false;
            gap(point, when, &point);
            const V n = v.landNormal(point.X, point.Y, .692);
            if (v.height(point.X, point.Y) > v.water(point.X, point.Y) + .051)
                contact(n, when, false);
            if (next.relief >= .57 || t >= next.seconds + .072 || (v.liftSpeed < -9. && n.Z > .83))
                break;
        }

        // Swept segment versus upright footprints. Test distance to
        // the centre line, then solve entry time into the core. Dense
        // canopies and low garden clutter retain the soft follower.
        if (horizontal > 37. && fabs(v.yawRate) < 46.)
        {
            V end = v.pos + direction * (horizontal * 1.911);
            V lo = v.pos.ComponentMin(end) - V(11.);
            V hi = v.pos.ComponentMax(end) + V(11.);
            for (int x = FMath::FloorToInt(lo.X / 32.); x <= FMath::FloorToInt(hi.X / 32.); ++x)
                for (int y = FMath::FloorToInt(lo.Y / 32.); y <= FMath::FloorToInt(hi.Y / 32.); ++y)
                {
                    const auto *cell = v.obstacles.Find(FIntPoint(x, y));
                    if (!cell)
                        continue;
                    for (const auto &o : *cell)
                    {
                        const double height = o.top - o.center.Z;
                        if (height < 2.16 || o.radius < .47)
                            continue;
                        const V offset = o.center - v.pos;
                        const double along = offset | direction;
                        if (along <= .0 || along > horizontal * 1.86 + o.radius)
                            continue;
                        const double r = o.tree ? FMath::Clamp(.14 * o.radius, .18, .58) : o.radius * .84;
                        const V across = direction * along - V(offset.X, offset.Y, .0);
                        if (across.SizeSquared2D() >= r * r)
                            continue;
                        const double entry = sqrt(FMath::Max(.0, r * r - across.SizeSquared2D()));
                        // Only a line through the rigid core can cause an
                        // impact. After that test, measure time to the outside
                        // of the eaves or branches. Contact against the canopy
                        // can otherwise stop the broom before it hits the trunk.
                        const double rim = sqrt(FMath::Square(FMath::Max(o.radius, r)) - across.SizeSquared2D());
                        const double t = FMath::Max(.0, (along - rim) / horizontal);
                        if (t >= next.seconds + (next.relief < .57 ? .072 : .0))
                            continue;
                        const double centreTime = FMath::Max(.0, (along - entry) / horizontal);
                        const double z = v.pos.Z + centreTime * predicted;
                        const double cap = o.tree ? o.center.Z + .375 * height : o.top - .24;
                        if (z >= cap || z < o.center.Z - .73)
                            continue;
                        if (fabs(v.yawRate) * centreTime * centreTime * horizontal * .007 > r)
                            continue;
                        contact((across - entry * direction).GetSafeNormal(), t, true);
                    }
                }
        }
    }
    // The pilot can steer out of a forecast. Unwind a brace, with no
    // locked-in outcome or delayed collision after the hazard is gone.
    if (next.relief > .0)
    {
        next.approach = smooth(.314, .043, next.seconds);
        const bool same = collision.reaction == next.reaction;
        const double previous = same ? collision.weight : FMath::Min(collision.weight, .279);
        next.weight = FMath::Lerp(previous, next.approach * next.relief, follow(19., dt));
    }
    else
    {
        next.reaction = collision.reaction;
        next.normal = collision.normal;
        next.weight = collision.weight * exp(-14. * dt);
    }
    collision = next;
    return next.relief > .0;
}

void Doorstep::strike(FValley &v)
{
    auto &hit = collision;
    hit.hit = true;
    ++crashes;
    scatter(v, hit);
    deck = false;
    const V n = hit.normal, incoming = hit.incoming;
    const V tangent = incoming + n * hit.closing;
    const V away = (n + .014 * tangent).GetSafeNormal2D(1.e-9, -forwardOf(v.course));
    entrySpeed = incoming.Size2D();
    sink = hit.closing;
    incidence = FMath::RadiansToDegrees(asin(sat(sink / FMath::Max(1., incoming.Size()))));
    danger = FMath::Max(7., FMath::Square(sink / 9.1));
    momentum = incoming;
    leap(v);
    arrival = hit.reaction;
    const V right = Z ^ forwardOf(bodyYaw);
    if (fabs(n | right) > .13)
        rollSide = -FMath::Sign(n | right);
    // Eject the long brush away from the rock. The short nose
    // spins back towards the old flight line as the bristles clear.
    spin = rollSide * (82. + 1.42 * FMath::Min(entrySpeed, 67.));
    hit.rest = runout(v, away);
    // Momentum parallel to a bank survives. Normal momentum rebounds,
    // with more energy absorbed by turf than by an upright wall.
    const double rebound = FMath::Lerp(.174, .035, n.Z);
    momentum = (tangent * .316 + n * (hit.closing * rebound)).GetClampedToMaxSize(13.2);
    momentum.Z = FMath::Clamp(momentum.Z, -8.2, 2.4);
    if (arrival == Arrival::Dive)
        momentum.Z = FMath::Min(.387, momentum.Z);
    broomV = (tangent * .45 + n * (hit.closing * .238)).GetClampedToMaxSize(17.3) -
             right * (rollSide * 6.8) + Z * .81;
    broomV.Z = FMath::Clamp(broomV.Z, -11., 4.4);
    airTime = .17;
    v.audio.foley.impact(1., true);
}

bool Doorstep::pathToHandle(const FValley &v, V handle) const
{
    // Test the same foot radius as walking, all the way to the handle.
    // Two metres horizontally is no help on the wrong side of a drop.
    const double distance = V::Dist2D(v.pos, handle);
    const int count = FMath::Max(1, FMath::CeilToInt(distance / .145));
    double last = footHeight(v, v.pos);
    for (int i = 1; i <= count; ++i)
    {
        V sample = FMath::Lerp(v.pos, handle, double(i) / count);
        if (!clear(v, sample, .262, false))
            return false;
        double ground = footHeight(v, sample);
        if (fabs(last - ground) > .209)
            return false;
        last = ground;
    }
    return true;
}

void Doorstep::settleHandle(const FValley &v)
{
    // A second shelf or a narrow ravine can strand the broom. Use
    // its remaining magic to glide to a walkable spot on this shelf,
    // then let it drop. No tether once the rider starts walking.
    auto &hit = collision;
    const double gap = V::Dist(v.pos, broom);
    if (!hit.hit && (deck || gap > 2.63))
        return;
    // A kitten can reach a narrow shelf while the brush is still
    // airborne. Reserve space for her when choosing the handle's
    // resting place, including the ends of the broom broadside.
    auto pipRoom = [&](V p) {
        if (!hit.hit || !pip.ready || pip.aboard)
            return true;
        const V q = pip.hop < 1. ? pip.landing : pip.pos;
        const V axis = (Z ^ (p - v.pos)).GetSafeNormal2D(1.e-8, X);
        const double along = FMath::Clamp((q - p) | axis, -2.08, 2.08);
        return V::DistSquared2D(p + axis * along, q) > .79 * .79;
    };
    if (gap > 2.61 && gap < 14.8 && pipRoom(broom) && pathToHandle(v, broom) &&
        fabs(footHeight(v, broom) - broom.Z) < 2.2 && broomV.Size2D() < 1.36)
        return;
    const V aim = (broom - v.pos).GetSafeNormal2D(1.e-8, -forwardOf(bodyYaw));
    V best = v.pos;
    double score = -.01;
    for (int i = 0; i < 24; ++i)
    {
        const double angle = (i & 1 ? -1. : 1.) * ((i + 1) / 2) * 15.;
        const V dir = aim.RotateAngleAxis(angle, Z);
        for (double r : {7.31, 5.91, 4.31, 3.14, 2.41, 1.42, .81})
        {
            const double value = r * (1. + .437 * (dir | aim));
            if (value <= score)
                break;
            V p = v.pos + dir * r;
            if (pathToHandle(v, p))
            {
                best = p;
                score = value;
                break;
            }
        }
    }
    // A narrow spur may only admit one or two walking lines. Probe
    // between the coarse directions before accepting a perch within
    // immediate reach. Prefer leaving at least one step to the player.
    if (hit.hit && (V::Dist2D(best, v.pos) < Reach || !pipRoom(best)))
    {
        const bool occupied = !pipRoom(best);
        double room = occupied ? .0 : V::Dist2D(best, v.pos);
        for (int i = 0; i < 64; ++i)
        {
            const V dir = aim.RotateAngleAxis(i * (360. / 64.), Z);
            for (double r : {3.32, 2.73, 2.31, 2.04, 1.78, 1.54, 1.28, 1.07, .86, .694})
            {
                if (r <= room)
                    break;
                const V p = v.pos + dir * r;
                if (pipRoom(p) && pathToHandle(v, p))
                {
                    room = r;
                    best = p;
                    break;
                }
            }
        }
    }
    hit.perch = best;
    hit.perch.Z = footHeight(v, best) + .19;
    hit.guideHandle = true;
    settled = .0;
}
