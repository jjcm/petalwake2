#include "Valley.h"
#include "DrapeShell.h"

using namespace Spring;

void ScarfFit::interpolate(const ScarfFit &from, double t)
{
    // Cloth substeps need the moving surfaces at their own times.
    // The skirt planes are indexed by a fixed set of normals. Blending
    // their support distances encloses the moving edges between poses.
    auto mix = [t](auto &to, const auto &previous) { to = FMath::Lerp(previous, to, t); };
    auto turn = [t](FQuat &to, FQuat previous) { to = FQuat::Slerp(previous, to, t); };
    mix(seat, from.seat);
    mix(shoulder, from.shoulder);
    mix(elbow, from.elbow);
    mix(pack, from.pack);
    mix(wrist, from.wrist);
    mix(tie, from.tie);
    mix(skull, from.skull);
    mix(rolling, from.rolling);
    turn(spine, from.spine);
    turn(bag, from.bag);
    turn(gaze, from.gaze);
    const auto &old = from.skirt;
    mix(skirt.shoulder, old.shoulder);
    mix(skirt.elbow, old.elbow);
    mix(skirt.ground, old.ground);
    mix(skirt.up, old.up);
    skirt.up = skirt.up.GetSafeNormal(1.e-12, Z);
    auto &floor = skirt.floorPatch;
    if (floor.active && old.floorPatch.active)
    {
        turn(floor.axis, old.floorPatch.axis);
        for (int x = 0; x < floor.Width; ++x)
            for (int y = 0; y < floor.Width; ++y)
                mix(floor.z[x][y], old.floorPatch.z[x][y]);
    }
    mix(skirt.spar, old.spar);
    turn(skirt.facing, old.facing);
    auto &hat = skirt.lining;
    mix(hat.centre, old.lining.centre);
    turn(hat.gaze, old.lining.gaze);
    mix(hat.curl, old.lining.curl);
    mix(hat.scallop, old.lining.scallop);
    mix(hat.wave, old.lining.wave);
    mix(hat.tip, old.lining.tip);
    mix(hat.crease, old.lining.crease);
    mix(skirt.companion.head, old.companion.head);
    mix(skirt.companion.chest, old.companion.chest);
    mix(skirt.companion.hips, old.companion.hips);
    for (int i = 0; i < 4; ++i)
        mix(skirt.companion.paws[i], old.companion.paws[i]);
    for (int j = 0; j < 2; ++j)
    {
        mix(skirt.legs[j].hip, old.legs[j].hip);
        mix(skirt.legs[j].knee, old.legs[j].knee);
        mix(skirt.legs[j].ankle, old.legs[j].ankle);
        mix(skirt.legs[j].tip, old.legs[j].tip);
        mix(skirt.gloves[j].cuff, old.gloves[j].cuff);
        mix(skirt.gloves[j].palm, old.gloves[j].palm);
        mix(skirt.gloves[j].fingers, old.gloves[j].fingers);
        mix(skirt.gloves[j].open, old.gloves[j].open);
        mix(skirt.gloves[j].thumb, old.gloves[j].thumb);
        mix(skirt.gloves[j].pinky, old.gloves[j].pinky);
        mix(skirt.gloves[j].normal, old.gloves[j].normal);
        skirt.gloves[j].normal = skirt.gloves[j].normal.GetSafeNormal(1.e-10, Z);
        mix(skirt.leather[j].front, old.leather[j].front);
        mix(skirt.leather[j].side, old.leather[j].side);
        mix(skirt.leather[j].behind, old.leather[j].behind);
        mix(skirt.leather[j].handle, old.leather[j].handle);
        mix(skirt.leather[j].bend, old.leather[j].bend);
        mix(skirt.leather[j].shoulderSeam, old.leather[j].shoulderSeam);
    }
    for (int i = 0; i < DrapeShell::Count; ++i)
        mix(skirt.planes[i].reach, old.planes[i].reach);
}

V ScarfFit::outside(V point, double clearance) const
{
    auto project = [&](V center, FQuat angle, V radii) {
        V shape = radii + V(clearance);
        V local = angle.UnrotateVector(point - center) / shape;
        double norm = local.SizeSquared();
        if (norm < 1.)
            point = center + angle.RotateVector(shape * local.GetSafeNormal(1.e-12, Y));
    };
    // The turned collar stands above the shoulder. Its low, wide cross
    // section is distinct from the sleeve that follows the upper arm.
    project(seat + spine.RotateVector(V(.0, .0, .184)), spine, {.121, .136, .116});
    project(seat + spine.RotateVector(V(-.004, .0, .334)), spine, {.142, .166, .156});
    // During a tumble the fabric pressure can reverse in less than
    // a tenth of a second. Bridge the armhole as the sleeve folds
    // onto the side seam. A trailing tip cannot pass between them.
    if (rolling > .0)
    {
        // The waist of the jacket projects beyond the skirt's
        // gathered seam when the torso curls over the belt.
        project(seat + spine.RotateVector(V(.0, .0, .102)), spine, V(.128, .147, .099) * rolling);
        V inside = seat + spine.RotateVector({-.004, .124, .317});
        project(inside, spine, V(.122, .105, .142) * rolling);
        // Leave no channel between the carrying handle and the
        // nape. A loose end blown over the far shoulder in a roll
        // should ride down the outside of the upper flap.
        project(seat + spine.RotateVector(V(-.106, .0, .394)), spine,
                V(.126, .189, .123) * smooth(.0, .71, rolling));
        // The leather straps follow the top edges of the jacket.
        // Across the collar they form a continuous shelf against
        // the nape, even if one shoulder drops during the roll.
        for (double side : {-1., 1.})
        {
            const V seam = seat + spine.RotateVector({-.056, .091 * side, .397});
            project(seam, spine, V(.115, .099, .091) * smooth(.0, .706, rolling));
        }
    }
    // Protect the back of the collar if a loose end is thrown
    // over the opposite shoulder during a roll.
    project(seat + spine.RotateVector(V(-.021, .0, .458)), spine, {.094, .108, .113});
    project(skirt.shoulder + spine.RotateVector(V(.0, -.004, -.009)), spine, {.080, .084, .089});
    project(shoulder + spine.RotateVector(V(.0, .004, -.009)), spine, {.074, .077, .085});
    V arm = elbow - shoulder;
    if (rolling > .0)
    {
        // As the elbow crosses the chest, the shoulder blade and the
        // back of the sleeve close the space beside the bag. Give the
        // loose scarf one continuous surface to slide around there.
        // A forward reach lifts the shoulder blade as well. Support
        // the trailing ribbon before the shoulder rolls onto it so
        // the slack can travel up the whole length of the cloth.
        const V reach = spine.UnrotateVector(arm);
        const double fold = FMath::Max(smooth(-.078, -.151, reach.Y),
                                       smooth(.143, .19, reach.X)) * rolling;
        if (fold > .0)
            project(shoulder + spine.RotateVector(V(-.053, -.059, -.006)), spine, V(.106, .103, .111) * fold);
    }
    double along = sat(((point - shoulder) | arm) / FMath::Max(.00001, arm.SizeSquared()));
    project(shoulder + arm * along, spine, V(.078 - .009 * along));
    V forearm = wrist - elbow;
    along = sat(((point - elbow) | forearm) / FMath::Max(.00001, forearm.SizeSquared()));
    // The blouse gathers just above the close-fitting gauntlet.
    // Fit the broadest section of the moving sleeve at mid forearm.
    double cuff = smooth(.55, .891, along);
    double radius = .069 + .011 * smooth(.0, .348, along) - .029 * cuff;
    project(elbow + forearm * along, spine, V(radius));
    project(wrist, spine, V(.062));
    if (rolling > .0 && V::DistSquared(wrist, point) < .033)
    {
        // Keep the folded knuckles off the knot when she covers
        // her head. The cuff and the flat of the palm alone leave
        // the outside edge of the curled hand uncovered.
        project(FMath::Lerp(wrist, skirt.gloves[1].palm, .6), spine, V(.053 * rolling));
    }
    // Three rounded sections follow the satchel and the leather handle
    // as one swings away from the other side of the coat.
    project(pack + bag.RotateVector(V(-.009, .0, -.002)), bag, {.143, .247, .211});
    project(pack + bag.RotateVector(V(-.021, .144, -.042)), bag, {.113, .096, .143});
    project(pack + bag.RotateVector(V(-.029, .0, .177)), bag, {.052, .076, .055});
    project(skull + gaze.RotateVector(V(.012, .011, .113)), gaze, {.17, .18, .177});
    point = skirt.lining.below(point, clearance + .0027);
    return skirt.outside(point, clearance + .0031);
}

V ScarfFit::guide(double s, double sign, double airflow) const
{
    // A short, doubled section is stiffer than the single layers at the
    // tips. It leaves the knot over the shoulder and rolls around the bag.
    double drop = smooth(.096, .349, s);
    V loose(-.31 - .217 * drop, .947 - .793 * drop + .03 * sign, .087 - .961 * drop + .068 * sign);
    V taut(-.968, .251 + .102 * sign, .115 + .071 * sign);
    return spine.RotateVector(FMath::Lerp(loose, taut, smooth(.147, .769, airflow)).GetSafeNormal(1.e-12, -X));
}

// The scarf lives in broom space. Only the first point is sewn to the collar.
// Carry the previous position between frames and rescale its displacement
// when the frame (or final substep) changes length.
void RibbonState::solve(const ScarfFit &fit, V gravity, double reach, double dt, double air, double turn,
                        double sign, double seconds, double rise, V crossWind)
{
    const double length = reach / Links;
    const double drape = smooth(.326, .013, air);
    const V shoulder = fit.tie;
    if (!pinned)
    {
        V at = shoulder;
        for (int j = 0; j <= Links; j++)
        {
            if (j)
                at = fit.outside(at + fit.guide(length * j, sign, air) * length, .02);
            node[j] = previous[j] = at;
        }
        pinned = true;
    }
    const double gust = air * air;
    const double ventilation = FMath::Lerp(1., smooth(.071, 2.74, crossWind.Size()), drape);
    const int steps = FMath::Max(1, FMath::CeilToInt(dt * 120));
    const double h = dt / steps;
    V original = node[0];
    for (int step = 1; step <= steps; step++)
    {
        double now = seconds - dt + step * h;
        double drag = exp(-h * (5.46 + 5.11 * air + 1.16 * drape)) * h / lastDt;
        lastDt = h;
        node[0] = FMath::Lerp(original, shoulder, double(step) / steps);
        for (int i = 1; i <= Links; i++)
        {
            double f = double(i) / Links;
            // The low eddy rolls off the shoulder and reaches each hem a
            // fraction of a second later. Give the two lengths different lift.
            double phase = now * (4.922 + 4.56 * air) - f * (7.5 + 2.2 * sign) + 1.17 * sign;
            V wind(-4.65 - 69. * gust,
                   1.79 + gust * (12.6 + 6.3 * sign + 18. * turn) + (1.37 + 18.4 * air) * sin(.732 * phase),
                   gust * (9.1 + 6.22 * sign + 13.1 * rise) +
                       (2.38 + 18.5 * air) * (sin(phase) + .36 * cos(phase * 2.13)));
            // A fold near the neck is sheltered. The loose ends catch
            // the same moving air as the leaves, even while hovering.
            wind *= .216 + .784 * ventilation;
            wind += crossWind * V(.88, 1.54 + 1.02 * air, 1.08) * (.311 + .764 * f);
            V velocity = (node[i] - previous[i]) * drag;
            previous[i] = node[i];
            node[i] += velocity + (wind + gravity * (9.81 + 1.95 * drape)) * (h * h);
        }
        // Bend resistance, then a length projection interleaved with a
        // rounded collision volume around the satchel and the rolled map.
        for (int i = 1; i < Links; i++)
            node[i] = FMath::Lerp(node[i], (node[i - 1] + node[i + 1]) * .5, 1. - exp(-48. * h));
        for (int pass = 0; pass < 8; pass++)
        {
            for (int i = 1; i <= Links; i++)
            {
                V v = node[i] - node[i - 1];
                double r = FMath::Max(.0001, v.Size());
                V correction = v * (1. - length / r);
                node[i] -= correction * (i == 1 ? 1. : .52);
                if (i != 1)
                    node[i - 1] += .48 * correction;
                double travel = i * length;
                double bias = smooth(.371, .038, travel);
                if (bias > 0.)
                {
                    V guide = fit.guide(travel, sign, air);
                    node[i] = FMath::Lerp(node[i], node[i - 1] + length * guide, bias * (.23 + .52 * bias));
                }
                if (travel < .88)
                    node[i] = fit.outside(node[i], .011 + .029 * smooth(.0, .123, travel));
                if (drape > .001 && gravity.Z < -.87)
                {
                    // Soft bending limit on a slack fold. A gust can
                    // carry it out horizontally, but it cannot stay
                    // propped up in still air.
                    double cap = node[i - 1].Z + length * (.073 - .177 * smooth(.18, .514, i * length));
                    node[i].Z -= FMath::Max(0., node[i].Z - cap) * .278 * drape;
                }
            }
        }
        for (int i = 1; i <= Links; i++)
        {
            V delta = node[i] - node[i - 1];
            node[i] = node[i - 1] + delta.GetSafeNormal(1.e-12, -X) * length;
            node[i] = fit.outside(node[i], .01 + .023 * smooth(.0, .134, i * length));
        }
    }
}

// Catmull-Rom through the simulated links, including linear extrapolation
// at either end so the shaded fabric normal survives at the last vertex.
V RibbonState::at(double t) const
{
    double p = t * Links;
    int index = FMath::Clamp(FMath::FloorToInt(p), 0, Links - 1);
    double f = p - index;
    const V &a = node[index], &b = node[index + 1];
    V m0 = index > 0 ? (b - node[index - 1]) * .5 : b - a;
    V m1 = index + 1 < Links ? (node[index + 2] - a) * .5 : b - a;
    return a + f * (m0 + f * (3. * (b - a) - 2. * m0 - m1 + f * (2. * (a - b) + m0 + m1)));
}
