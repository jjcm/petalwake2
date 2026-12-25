#include "Valley.h"
#include "FeltCut.h"
#include "NeDO/LearnedStep.h"

using namespace Spring;

namespace
{
// Sample the broad fingertips and palm with the same moving weights
// as the glove. A fingertip joint alone can sit inside the leather by
// over a centimetre. Only evaluate these points during the hat return.
double palmRoom(const FeltLining &lining, const PlayerRig &actor)
{
    struct Patch
    {
        float point[3];
        uint8 bone[4];
        float weight[4];
    };
    static constexpr Patch palm[] = {
#include "FeltPalm.inl"
    };
    const auto &chain = actor.limb[1];
    int ids[17] = {chain.elbow, chain.wrist};
    int slot = 2;
    for (const auto &digit : chain.digit)
        for (int j = 0; j < 3; ++j)
        {
            if (digit[j] < 0)
                return .0;
            ids[slot++] = digit[j];
        }
    double nearest = 1.e3;
    for (const auto &sample : palm)
    {
        // LarkBind measures points from the centre of the saddle.
        const V rest = actor.saddle + V(sample.point[0], sample.point[1], sample.point[2]);
        V point = V::ZeroVector;
        for (int j = 0; j < 4 && sample.weight[j] > .0f; ++j)
        {
            const auto &joint = actor.joints[ids[sample.bone[j]]];
            point += (joint.at + joint.turn.RotateVector(rest - joint.rest)) * double(sample.weight[j]);
        }
        nearest = FMath::Min(nearest, lining.gap(point, .0012));
    }
    return nearest;
}

double overheadLift(double t)
{
    return .144 * (1. - smooth(1.037, 1.258, t));
}
} // namespace

void HatForm::guidePalm(Posture &pose, const PlayerRig &actor, double time) const
{
    // Once the band is directly over the curls the head takes over.
    // Guide the wrist to the same underside that supported the catch.
    // On release it can drop away freely, but must still clear the lip.
    const double settle = .006 * smooth(.852, 1.12, time) * smooth(Doorstep::FinishHat, 1.44, time);
    const V centre = actor.headAt + pose.head.RotateVector({.032, .01, .034 + settle + overheadLift(time)});
    const FeltLining lining{centre, pose.head, curl, scallop, wave, tip, crease};
    const double room = palmRoom(lining, actor);
    const double bring = smooth(.978, 1.052, time);
    const double release = smooth(1.306, 1.243, time);
    // When the hand turns palm-in the little finger describes the
    // widest arc. Allow that fingertip to drop before the wrist rolls.
    const double drop = .016 * smooth(1.308, 1.373, time) * smooth(1.48, 1.424, time);
    const double move = FMath::Clamp(room - drop, -.109, .043) * bring * (room > drop ? release : 1.);
    pose.side[1].wrist += pose.head.RotateVector(Z) * move;
}

// A hat has a memory of its blocked shape. Solve small displacements
// from that shape, with a much stiffer reed around the crown and an
// independent, soft bend at the tip. All vectors are in the head frame.
struct FeltSurface
{
    static constexpr int Sectors = 12, Neck = 36, Nodes = 48;
    NeDO::Mesh mesh;
    NeDO::Memory memory;
    NeDO::Inference solver;
    V rest[Nodes], delta[Nodes], speed[Nodes], goal[Nodes], x[Nodes], force[Nodes];
    float gradient[3 * Nodes];
    FQuat last = FQuat::Identity;
    FQuat returning = FQuat::Identity;
    bool catching = false, brushed = false, inWake = false;
    V offset = V::ZeroVector;
    V priorVelocity = V::ZeroVector, angular = V::ZeroVector, gust = V::ZeroVector;
    bool ready = false;
    struct Edge
    {
        int i, j;
        double k;
    };
    TArray<Edge> seams;
    FeltSurface()
    {
        mesh.init(Nodes);
        auto add = [&](int i, int j, double k) {
            if (!mesh.connect(i, j))
                UE_LOG(LogTemp, Fatal, TEXT("Invalid hat grid"));
            seams.Add({i, j, k});
        };
        for (int ring = 0; ring < 3; ++ring)
            for (int j = 0; j < Sectors; ++j)
            {
                int i = ring * Sectors + j;
                double a = UE_TWO_PI * j / Sectors;
                double u = .236 + .382 * ring;
                rest[i] = V(-.016, 0., .134 + .029 * u * u * sin(2 * a + .27) + .041 * u * sin(a + .7)) +
                          flat(a) * (.148 + .184 * u);
                mesh.pinned[i] = ring == 0;
                add(i, ring * Sectors + (j + 1) % Sectors, ring == 2 ? 731. : 1174.);
                if (ring)
                {
                    add(i, i - Sectors, ring == 1 ? 2870. : 926.);
                    add(i, (ring - 1) * Sectors + (j + 1) % Sectors, 147.);
                }
            }
        for (int ring = 0; ring < 4; ++ring)
            for (int j = 0; j < 3; ++j)
            {
                int i = Neck + ring * 3 + j;
                double u = .144 + ring * .273;
                double droop = smooth(.48, 1., u);
                rest[i] = V(-.02 - .073 * u - .167 * droop, .019 * sin(4.6 * u) + .218 * droop,
                            .096 + .58 * u - .145 * droop) +
                          flat(j * UE_TWO_PI / 3.) * (.201 * pow(1. - .985 * u, .84));
                mesh.pinned[i] = ring == 0;
                add(i, Neck + 3 * ring + (j + 1) % 3, 1328.);
                if (ring)
                {
                    add(i, i - 3, 1836. - 318. * ring);
                    add(i, Neck + 3 * (ring - 1) + (j + 1) % 3, 231.);
                }
            }
    }
    void clear(FQuat frame, V velocity, V wind)
    {
        last = frame;
        priorVelocity = velocity;
        angular = V::ZeroVector;
        gust = wind;
        memory = NeDO::Memory{};
        for (int i = 0; i < Nodes; ++i)
            delta[i] = speed[i] = V::ZeroVector;
        ready = true;
    }
    void bending(int a, int b, int c, double k)
    {
        V bend = k * (x[a] + x[c] - 2. * x[b]);
        force[a] += bend;
        force[b] -= 2. * bend;
        force[c] += bend;
    }
    void project(const float *weights, double h)
    {
        for (int i = 0; i < Nodes; ++i)
        {
            x[i] = goal[i];
            if (mesh.pinned[i])
                x[i] = goal[i] = V::ZeroVector;
        }
        for (int pass = 0; pass < 4; ++pass)
        {
            for (int i = 0; i < Nodes; ++i)
            {
                double springK = i < Neck ? 649. : i < Neck + 9 ? 463. : 239.;
                force[i] = (x[i] - goal[i]) / (h * h) + springK * x[i];
            }
            for (const Edge &e : seams)
            {
                V f = (x[e.i] - x[e.j]) * e.k;
                force[e.i] += f;
                force[e.j] -= f;
            }
            for (int i = 0; i < Sectors; ++i)
            {
                bending(i, i + Sectors, i + 2 * Sectors, 2146.);
                bending(2 * Sectors + i, 2 * Sectors + (i + 1) % Sectors, 2 * Sectors + (i + 2) % Sectors, 732.);
            }
            for (int i = 0; i < 6; ++i)
                bending(Neck + i, Neck + 3 + i, Neck + 6 + i, i < 3 ? 1179. : 559.);
            for (int i = 0; i < Nodes; ++i)
            {
                gradient[i * 3] = float(.00126 * force[i].X);
                gradient[i * 3 + 1] = float(.00126 * force[i].Y);
                gradient[i * 3 + 2] = float(.00126 * force[i].Z);
            }
            solver.step(weights, mesh, gradient, memory);
            for (float &s : memory.logScale)
                s = FMath::Clamp(s, -20.f, -5.4037f);
            for (int j = 0; j < Nodes; ++j)
            {
                float *d = memory.delta + j * 3;
                V next = x[j];
                if (!mesh.pinned[j])
                {
                    V move(d[0], d[1], d[2]);
                    next += move.GetClampedToMaxSize(.0047);
                    if (j < Neck)
                    {
                        // Reed-stiffened felt resists radial stretch.
                        next.X = next.Y = 0.;
                        next.Z = FMath::Clamp(next.Z, -.032, .034);
                    }
                    else
                        next = next.GetClampedToMaxSize(.084);
                }
                d[0] = next.X - x[j].X;
                d[1] = next.Y - x[j].Y;
                d[2] = next.Z - x[j].Z;
                x[j] = next;
            }
        }
        for (int i = 0; i < Nodes; ++i)
        {
            speed[i] = ((x[i] - delta[i]) / h).GetClampedToMaxSize(1.76);
            delta[i] = x[i];
        }
    }
};

// The brim is blown loose when the courier tumbles. It retains
// horizontal speed until drag takes over. Only the return to the head
// uses the progress through the selected recovery.
V HatForm::carry(V &at, FQuat &angle, const FTransform &root, const FValley &valley, V velocity, V air, double dt,
                 bool reset)
{
    const Doorstep &door = valley.door;
    const double lift = door.hat;
    const bool rising = door.mode == Travel::Rise;
    V speed = velocity;
    gap = restTime > .0 ? .0 : gap;
    if (surface && (reset || !rising || lift <= 0.))
        surface->catching = false;
    if (lift > .0)
    {
        const V across = door.rollSide * (Z ^ forwardOf(door.tilt));
        const V breeze = air.GetClampedToMaxSize(5.7);
        const V anchor = root.TransformPosition(at * 100.) * .01;
        const V centre = root.GetLocation() * .01;
        const FQuat head = root.GetRotation() * angle;
        if (!loose || reset)
        {
            // Carry motion through impact. Keep the original direction
            // in the valley frame when the rider tumbles underneath.
            const V outward = door.rollSide * (Z ^ forwardOf(door.bodyYaw));
            floating = anchor + head.RotateVector(Z) * .052;
            drift = door.rag.arrival.GetClampedToMaxSize(10.3) * .643 + Z * (1.76 + .47 * door.intensity) +
                    2.18 * outward;
            attitude = FQuat::Slerp(head, root.GetRotation(), .55);
            spinAxis = root.GetRotation().RotateVector(V(-2.4 * door.rollSide, 1.43, 5.62 * door.rollSide));
            restTime = .0;
            skips = 0;
            if (!surface)
                surface = MakeShared<FeltSurface>();
            surface->brushed = surface->inWake = false;
            if (door.collision.hit)
            {
                // On a cliff the felt can catch the upper lip while
                // the rider drops another fifty metres. The slipstream
                // draws it down to the same patch of rock. Pick a free
                // edge of the patch, outside the reach of the roll.
                const V base = door.collision.rest;
                const V side = drift.GetSafeNormal2D(1.e-8, outward);
                V target = base + side * 1.61;
                double best = 1.e6;
                for (int k = 0; k < 16; ++k)
                {
                    const V dir = side.RotateAngleAxis(22.5 * k, Z);
                    for (double r : {1.83, 1.48, 1.21})
                    {
                        const V spot = base + dir * r;
                        const double floor = door.footHeight(valley, spot);
                        const V grade = door.footNormal(valley, spot.X, spot.Y, .41);
                        const double cost = 4.7 * fabs(floor + Doorstep::HipHeight - base.Z) +
                                            9.6 * (1. - grade.Z) + .57 * (1. - (side | dir)) +
                                            (door.clear(valley, spot, .18, false) ? .0 : 7.) + 1.83 - r;
                        if (cost < best)
                        {
                            best = cost;
                            target = spot;
                        }
                    }
                }
                surface->offset = target - base;
            }
        }
        // Measure the turned-under lip. The fitted pivot is at the
        // skull, below the lowest part of the hat. Sample the same
        // moving edge on the outward bounce and on its return path.
        auto rimGap = [&](V centreAt, const FQuat &orientation, V &low, bool binding = false) {
            double clearance = 1.e3;
            const int sectors = binding ? 32 : 18;
            for (int k = 0; k < sectors; ++k)
            {
                const double a = UE_TWO_PI * k / sectors;
                V local = FeltCut::at(.372, a);
                const double bend = curl.X + curl.Y * cos(a) + curl.Z * sin(a) + scallop.X * cos(2. * a) +
                                    scallop.Y * sin(2. * a) + scallop.Z * cos(3. * a) + wave.X * sin(3. * a) +
                                    wave.Y * cos(4. * a) + wave.Z * sin(4. * a);
                local.Z += .01 * FMath::Clamp(bend, -3.2, 3.4) - (binding ? .004 : .014);
                V point = centreAt + orientation.RotateVector(local * FeltCut::scale());
                const double elevation = point.Z - door.footHeight(valley, point);
                if (elevation < clearance)
                {
                    clearance = elevation;
                    low = point;
                }
            }
            return clearance;
        };
        // Integrate spin and velocity independently of both rider and
        // display. A broad brim loses speed quickly in a crosswind.
        const int steps = FMath::Max(1, FMath::CeilToInt(dt * 120. - 1.e-5));
        const double h = FMath::Clamp(dt / steps, .0001, .01);
        for (int j = 0; j < steps; ++j)
        {
            V n = door.deck ? Z : door.footNormal(valley, floating.X, floating.Y, .248);
            const double friction = smooth(.0, .078, restTime);
            const V up = attitude.RotateVector(Z);
            const V relative = breeze * .411 - drift;
            const double drag = .971 + .197 * fabs(relative | up);
            drift += (relative * ((1. - friction) * drag) - 9.81 * Z) * h;
            if (door.collision.hit && surface && (rising || door.age > .118))
            {
                // A small skip on the grass is free. If the rider is
                // falling away from the brim, let her downdraft take
                // it along too. Accelerate the loose hat, preserving
                // its spin and all contacts, then let it land by itself.
                const V offset = floating - centre;
                const V delta = centre + surface->offset - floating;
                const bool lost = offset.Size2D() > 3.29 || fabs(offset.Z) > 2.24;
                surface->inWake |= lost || (n.Z < .74 && gap < .54);
                if (surface->inWake)
                {
                    const double pull = rising ? smooth(.0, -.27, door.summonTime()) :
                                                 smooth(.118, .39, door.age);
                    const V motion = rising ? V::ZeroVector : door.rag.ball[Spill::Pelvis].v;
                    const V slide = (V(delta.X, delta.Y, .0) * 4.8).GetClampedToMaxSize(14.3);
                    const double drop = FMath::Clamp((delta.Z - .41) * 4.1, -38., 19.);
                    V want = slide + Z * drop + motion;
                    const double sweep = smooth(.11, .98, delta.Size2D());
                    const double down = smooth(.04, 1.32, fabs(delta.Z - .25));
                    // Do not lift the brim off the turf just to align
                    // it with the chest. Let it tumble to rest.
                    // The column moves with a long fall. The brim
                    // still catches the air as it gets near the ledge.
                    const double falling = smooth(3.6, 12., offset.Z) * smooth(1., 4., gap);
                    want.Z = FMath::Min(want.Z, -27.9 * falling);
                    drift += (want - drift).GetClampedToMaxSize(6.87 + falling * 1.91) *
                             (follow(9.67, h) * pull * FMath::Max(sweep, down));
                }
                // Air pushed out by a rolling shoulder carries loose
                // felt away from the planted foot. Leave a hat that
                // has already settled where it is.
                const double wind = smooth(.23, .47, door.age + (rising ? 1. : .0)) *
                                    smooth(1.18, .46, offset.Size2D()) * smooth(2.1, .94, fabs(offset.Z)) *
                                    smooth(.019, .233, gap);
                if (wind > .0)
                {
                    V out = offset.GetSafeNormal2D(1.e-7, across);
                    out -= n * FMath::Min(.0, out | n);
                    drift += out * (FMath::Max(.0, 3.652 - (drift | out)) * wind * follow(7.83, h));
                }
            }
            floating += drift * h;
            const V level = FMath::Lerp(Z, n, smooth(.45, .11, gap));
            const V windTorque = (up ^ relative) * ((1. - friction) * .416);
            spinAxis += (windTorque + (up ^ level) * (6.92 + 33.4 * friction)) * h;
            spinAxis *= exp(-h * (1.164 + 6.97 * friction));
            attitude = (FQuat::MakeFromRotationVector(spinAxis * h) * attitude).GetNormalized();

            // A shin or the toe of a turning boot can flick the
            // descending brim. Transfer the contact impulse and a
            // little spin, then let the normal ground test catch it.
            if (lift > .91 && V::DistSquared(floating, centre) < 4.)
            {
                const V axis = attitude.RotateVector(Z);
                auto deflect = [&](V a, V b, double radius, bool soft = false) {
                    const V rim = floating + axis * .104;
                    const V line = b - a;
                    double t = sat(((rim - a) | line) / FMath::Max(line.SizeSquared(), .00001));
                    const V contact = a + line * t;
                    const V offset = rim - contact;
                    if (offset.SizeSquared() > .305)
                        return;
                    const double height = offset | axis;
                    const V radial = offset - axis * height;
                    const double range = radial.Size();
                    // The turned-up felt has a rounded outside edge.
                    const double edge = FMath::Max(.0, range - .323);
                    const double vertical = FMath::Max(.0, fabs(height) - .087);
                    const double push = radius + .017 - sqrt(edge * edge + vertical * vertical);
                    if (push <= .0)
                        return;
                    const V away = radial.GetSafeNormal(1.e-9, across);
                    V hitNormal =
                        (away * (edge + .034) + axis * FMath::Sign(height) * vertical).GetSafeNormal(1.e-9, away);
                    // When caught between boot and turf the rim can
                    // skate sideways but must not burrow into the bank.
                    hitNormal -= n * (smooth(.36, .097, gap) * FMath::Min(.0, hitNormal | n));
                    hitNormal = hitNormal.GetSafeNormal(1.e-9, away);
                    const double speedIn = FMath::Max(.0, -(hitNormal | drift));
                    // Curls catch the felt, absorbing tangential speed.
                    // The rigid boot returns more of the normal impulse.
                    if (soft)
                    {
                        if (surface)
                            surface->brushed = true;
                        const V tangent = drift - (hitNormal | drift) * hitNormal;
                        const double bend = smooth(.14, 2.4, speedIn);
                        drift -= tangent * (.59 * bend);
                        spinAxis *= 1. - .45 * bend;
                    }
                    const double impulse = soft ? FMath::Min(.21, 2.9 * push) + speedIn
                                                : FMath::Min(.93, 8.7 * push) + 1.14 * speedIn;
                    floating += push * hitNormal;
                    drift += impulse * hitNormal;
                    spinAxis += ((contact - floating) ^ hitNormal) * (.79 * impulse);
                    restTime = .0;
                };
                // The rider can roll downhill underneath the descending
                // brim. Let it glance off her curls just as it would off
                // a boot. Leave the initial peel from the crown alone.
                if (rising || door.age > .24)
                {
                    const V hair = anchor + head.RotateVector({.012, .0, .111});
                    deflect(hair, hair, .174, true);
                }
                auto place = [&](V q) { return root.TransformPosition(100. * q) * .01; };
                // Once clear of the crown, a tumbling sleeve or the
                // back of a glove can scoop the rim away from a hand
                // planted on the slope. Release the felt for the catch.
                const auto &actor = valley.rider;
                for (int i = 0; i < 2; ++i)
                {
                    const V elbow = place(actor.elbowAt[i]);
                    const V wrist = place(actor.wristAt[i]);
                    deflect(place(actor.shoulder[i]), elbow, .077, true);
                    deflect(elbow, wrist, .071, true);
                    deflect(wrist, place(actor.fingertip(i, 2)), .053, true);
                }
                for (const auto &leg : valley.legs)
                {
                    const V ankle = place(leg.ankle);
                    const V knee = place(leg.knee);
                    const V toe = place(leg.ankle + leg.shoe.RotateVector(V(.144, .0, -.061)));
                    deflect(place(leg.hip), knee, .103);
                    deflect(knee, ankle, .096);
                    deflect(ankle, toe, .087);
                }
                if (rising && door.collision.hit && valley.skirt.sewn && V::DistSquared(centre, floating) < 1.96)
                {
                    // An uphill hem can sweep well outside both knees
                    // as she gets up. Let the moving folds nudge the
                    // loose brim before the hat starts its return.
                    for (int fold = 0; fold <= RidingSkirt::Across; fold += 2)
                    {
                        const auto *thread = valley.skirt.net[fold];
                        for (int k = 2; k < RidingSkirt::Down; k += 2)
                            deflect(place(thread[k].point), place(thread[k + 2].point), .013, true);
                    }
                }
            }

            gap = floating.Z - door.footHeight(valley, floating);
            if (gap > .48 && !door.collision.hit)
                continue;
            V low = floating;
            gap = rimGap(floating, attitude, low);
            if (door.collision.hit && gap < .14)
                n = door.footNormal(valley, low.X, low.Y, .21);
            const bool brushed = surface && surface->brushed;
            const bool looseRim = brushed || (door.collision.hit && drift.SizeSquared() < .21);
            if (looseRim && restTime > .0 && gap > .007 && gap < .021 && (drift | n) <= .03)
            {
                // The compressed lip can flex a few millimetres as
                // it rolls along the bank. Keep a descending brim in
                // contact across that gap without restraining a bounce.
                const double compression = FMath::Min(.79 * h, gap - .007);
                floating.Z -= compression;
                gap -= compression;
            }
            if (gap > .011)
            {
                restTime = .0;
                continue;
            }
            floating.Z += FMath::Max(.0, .006 - gap);
            gap = FMath::Max(.006, gap);
            const double incoming = FMath::Max(.0, -(drift | n));
            if (incoming > .67)
            {
                ++skips;
                const V arm = low - floating;
                spinAxis += ((arm ^ n) * (1.45 * incoming)).GetClampedToMaxSize(2.86);
            }
            // A brim striking a steep bank edge-on digs in. Apply
            // friction on impact as well as throughout a slide. Without
            // it a short skip renews the downhill slide every frame.
            const double bank = (brushed || door.collision.hit) ? smooth(.943, .781, n.Z) : .0;
            // Below the turned-under thickness of the felt the lip
            // takes the rebound in flex. It still transfers torque to
            // the crown and lets the hat slide across a steep bank.
            const double rebound = incoming > .67 ? incoming * (.232 - .178 * bank) : .0;
            const double crushed = 2. * 9.81 * n.Z * (.005 * bank);
            const double bounce = bank > .0 ? sqrt(FMath::Max(.0, rebound * rebound - crushed)) : rebound;
            drift += (incoming + bounce) * n;
            const V slide = drift - n * (drift | n);
            const double dragAtImpact = bank * FMath::Min(.73, .69 * incoming / FMath::Max(.01, slide.Size()));
            drift -= slide * (1. - (1. - dragAtImpact) * exp(-h * (9.8 + 33. * friction)));
            spinAxis *= 1. - .45 * dragAtImpact;
            if (bounce < .01 && drift.SizeSquared() < .046)
                drift = V::ZeroVector;
            restTime = bounce > .0 ? .0 : restTime + h;
        }

        // Let the landing finish before calling the hat back. The
        // right glove is already posed, so use this frame's knuckles
        // as the moving target of the return, even on a slope.
        V world;
        FQuat turn;
        if (!rising)
        {
            const double peel = smooth(.0, .896, lift);
            const double arc = 4. * peel * (1. - peel);
            world = FMath::Lerp(anchor, floating, peel) + head.RotateVector(Z) * (.245 * arc) + Z * (.137 * arc);
            turn = FQuat::Slerp(head, attitude, peel);
        }
        else
        {
            const double t = door.summonTime();
            const double catchUp = door.catchHat();
            const double raise = smooth(.678, .992, t);
            const auto &actor = valley.rider;
            const auto &arm = actor.limb[1];
            const int index = arm.digit[2][0];
            const V grip = index >= 0 ? actor.rest(index) - actor.rest(arm.wrist) : X * .081;
            const V knuckles = actor.wristAt[1] + actor.joints[arm.wrist].turn.RotateVector(grip);
            const V hand = root.TransformPosition(knuckles * 100.) * .01;
            // The glove catches the underside. Lift along the outside
            // of the curls before transferring the brim to the crown.
            const double lean = 1. - raise;
            const FQuat cupped = root.GetRotation() * FRotator(-7. * lean, 13. * lean, -11. * lean).Quaternion();
            const FQuat carried = FQuat::Slerp(cupped, head, smooth(.762, 1.052, t));
            // Roll the brim over the palm as she lifts it. End on
            // the right side so the fingers can slide out underneath.
            const double angleAtPalm = -2.03 - 3.071 * smooth(.807, 1.042, t);
            const V rim = FeltCut::at(.282, angleAtPalm) * FeltCut::scale();
            const double support = .054 + .046 * smooth(.878, .766, t);
            const V handTarget = hand - carried.RotateVector(rim - Z * support);
            const V crown = head.RotateVector(Z);
            const V overhead = anchor + crown * overheadLift(t);
            const double pass = smooth(.929, 1.064, t);
            V goal = FMath::Lerp(handTarget, overhead, pass);
            // The knuckles give a lateral grip. Seat the flexible
            // underside on whichever gloved finger is highest while
            // the brim rolls across the palm. Ease off as the band
            // reaches the head and the hand can slip out underneath.
            const double hold = smooth(.391, .565, t) * smooth(1.258, 1.129, t);
            if (hold > .0)
            {
                const FeltLining lining{root.InverseTransformPosition(goal * 100.) * .01,
                                        root.GetRotation().Inverse() * carried, curl, scallop, wave, tip, crease};
                const double room = palmRoom(lining, actor);
                // On first contact the rim still has angular velocity.
                // Allow for that last flex before it rests on the glove.
                const double margin = .005 * smooth(.711, .611, t);
                goal -= carried.RotateVector(Z) * FMath::Clamp(room - margin, -.093, .106) * hold;
            }
            // Start by lifting from the grass, then drift in above the
            // shoulder. Keep a return from below a cliff clear of terrain.
            const double progress = smooth(.024, .995, catchUp);
            world = FMath::Lerp(floating, goal, progress);
            const double arc = 4. * catchUp * (1. - catchUp);
            const double drop = FMath::Max(.0, goal.Z - floating.Z - 1.76);
            world.Z = FMath::Lerp(floating.Z, goal.Z, catchUp) +
                      drop * (smooth(.0, .579, catchUp) - catchUp);
            const double arcHeight = .823 + .061 * FMath::Min(3., V::Dist2D(floating, goal));
            // A hat resting downhill of the free arm must climb
            // before it swings across. Lead with the upward motion
            // and put the lateral sweep in the second half of the arc.
            const V from = root.GetRotation().UnrotateVector(floating - anchor);
            const double leftBank = smooth(-.263, -.834, from.Y) * smooth(.0, -.547, from.Z) *
                                  smooth(.674, .294, catchUp);
            const V swing(.245, .603 * (1. - leftBank), .0);
            world += (Z * (arcHeight + .39 * leftBank) + root.GetRotation().RotateVector(swing)) * arc;
            // A scattered hat can come from either side, even directly
            // behind the rider. Clear the crown before crossing to the
            // catching side. Hold the brim over the curls on the return
            // stroke until it is centred for the final drop.
            const double distanceToHead = V::Dist2D(world, anchor);
            const double liftOff = smooth(.0, .173, catchUp);
            const double over = smooth(.627 + .321 * leftBank, .411 + .183 * leftBank, distanceToHead) * liftOff;
            const double avoid = anchor.Z + .129 + .111 * (1. - raise);
            world.Z += FMath::Max(.0, avoid - world.Z) * over * smooth(1.077, 1.013, t);
            if (catchUp > .0 && catchUp < 1.)
                world.Z = FMath::Max(world.Z, door.footHeight(valley, world) + .09 * arc);

            // Follow the same spin across the 180 degree boundary.
            // Choosing the shortest arc independently per frame can
            // suddenly reverse a half-finished turn during the catch.
            if (!surface)
                surface = MakeShared<FeltSurface>();
            FQuat target = attitude.Inverse() * carried;
            if ((surface->catching && (surface->returning | target) < .0) ||
                (!surface->catching && target.W < .0))
                target = target * -1.;
            surface->returning = target;
            surface->catching = true;
            turn = catchUp >= .837 ? carried :
                   attitude * FQuat::SlerpFullPath(FQuat::Identity, target, smooth(.02, .837, catchUp));
            if (catchUp > .0 && catchUp < 1.)
            {
                // The centre can already have crossed a hillside
                // while the uphill edge is still below the grass.
                // As the hat turns upright the low side of the brim
                // can brush the curls even with its centre overhead.
                const double tilt = turn.RotateVector(Z).Size2D();
                world.Z += .148 * tilt * smooth(.58, .29, distanceToHead) * arc;
                V low = world;
                world.Z += FMath::Max(.0, .006 + .029 * arc - rimGap(world, turn, low));
            }
        }
        if (door.collision.hit && (!rising || door.catchHat() < .06) && (lift < .999 || gap < .19))
        {
            // In the space between the curls and the first free bounce
            // the visible brim can sweep an arc below both endpoints.
            // At a steep tilt the cord around the edge touches first.
            V low = world;
            const double clearance = rimGap(world, turn, low, true);
            if (clearance < .065)
            {
                const V normal = door.footNormal(valley, low.X, low.Y, .09);
                const double reach = .009 + .004 * smooth(.82, .33, normal.Z);
                world += normal * FMath::Clamp(reach - clearance * normal.Z, .0, .055);
            }
            // The plume bends with the tip. Support the very end
            // without feeding its light brush into the rigid impulse.
            const double rollAmount = smooth(.18, .514, .398);
            const V plume = V(-.303, -.241, .398) + .01 * (rollAmount * tip + 4. * rollAmount * (1. - rollAmount) * crease);
            const V point = world + turn.RotateVector(plume * FeltCut::scale());
            const double height = point.Z - door.footHeight(valley, point);
            if (height < .032)
            {
                const V normal = door.footNormal(valley, point.X, point.Y, .096);
                world += normal * FMath::Clamp(-.004 - height * normal.Z, .0, .019);
            }
        }
        at = root.InverseTransformPosition(world * 100.) * .01;
        angle = root.GetRotation().Inverse() * turn;
    }
    else
    {
        gap = restTime = .0;
        skips = 0;
    }
    // As Lark bends to stroke Pip the back of the brim rides over
    // the compression of the curls above her collar.
    const double pet = door.pip.stroke();
    // Hair follows the moving nape under the rear seam when Lark
    // uncurls from the brush-off. Seat the blocked shape a few
    // millimetres aft as the curls come up.
    const double reply =
        door.orders.replying < 0 ? .0 : door.orders.talk * smooth(5.71, 4.852, door.orders.replyTime);
    const double back =
        .0042 * smooth(.0, .61, door.brushing) + .0076 * smooth(.0, .439, FMath::Max(door.repose.weight, reply));
    at += angle.RotateVector({-back, .0, .0046 + .035 * pet * (1. - pet)});
    const V world = root.TransformPosition(at * 100.) * .01;
    if (loose && !reset && dt > .0)
        speed = ((world - prior) / dt).GetClampedToMaxSize(24.);
    loose = lift > .0;
    prior = world;
    return speed;
}

void HatForm::step(FQuat frame, V velocity, V localWind, double load, double air, double turn, double clock,
                   double dt, bool reset, bool testing)
{
    static const bool inspect = FParse::Param(FCommandLine::Get(), TEXT("SewReport"));
    const bool record = testing && inspect;
    double start = record ? FPlatformTime::Seconds() : 0.;
    V direction = localWind.GetSafeNormal(1.e-10, -X);
    double stream = smooth(0., 44., localWind.Size());
    const float *weights = NeDO::model();
    if (!weights)
    {
        tip = V(-3.97 * load, 5.37 * turn, -1.28 * load) + direction * .67;
        curl = V(0., -1.37 * load, 1.2 * turn);
        return;
    }
    if (!surface)
        surface = MakeShared<FeltSurface>();
    FeltSurface &f = *surface;
    if (reset || !f.ready)
        f.clear(frame, velocity, localWind);
    dt = FMath::Clamp(dt, 1. / 480., .084);
    FQuat rotation = f.last.Inverse() * frame;
    rotation.EnforceShortestArcWith(FQuat::Identity);
    V omega = (rotation.ToRotationVector() / dt).GetClampedToMaxSize(9.);
    V spin = ((omega - f.angular) / dt).GetClampedToMaxSize(81.);
    V inertia = frame.UnrotateVector((f.priorVelocity - velocity) / dt).GetClampedToMaxSize(63.);
    V disturbance = (localWind - f.gust).GetClampedToMaxSize(8.);
    f.gust = FMath::Lerp(f.gust, localWind, follow(7.39, dt));
    f.angular = omega;
    f.priorVelocity = velocity;
    f.last = frame;
    const int steps = FMath::Max(1, FMath::CeilToInt(dt * 60. - 1.e-5));
    double h = dt / steps;
    for (int j = 0; j < steps; ++j)
    {
        double now = clock - dt + (j + 1) * h;
        double current = .149 + .57 * stream + .31 * air;
        for (int i = 0; i < f.Nodes; ++i)
        {
            V position = f.rest[i];
            V acceleration = (inertia - (spin ^ position) - (omega ^ (omega ^ position))) * .279;
            V wind =
                direction * ((.673 + 23.84 * stream) + current * 5.52 * sin(6.73 * now + position.Z * 8.43)) +
                disturbance * 1.14 + Y * (6.27 * turn);
            if (i < f.Neck)
            {
                V radial = position.GetSafeNormal2D();
                double edge = -(radial | direction);
                double angle = UE_TWO_PI * (i % f.Sectors) / f.Sectors;
                double ripple =
                    sin(9.277 * now - 2. * angle + 2.1 * turn) + .414 * cos(13.247 * now + 3. * angle);
                double flutter = (5.6 + 12.6 * stream) * current * ripple;
                double lift = (16.2 * edge + 13.8 * direction.Z) * stream + flutter + .27 * wind.Z +
                              8.6 * turn * radial.Y - 3.169;
                acceleration = Z * (acceleration.Z + lift * (i >= 2 * f.Sectors ? 1. : .47));
            }
            else
                acceleration += wind + Z * (current * 11.72 * sin(6.3 * now - 4.1 * position.Z) - 4.56);
            f.goal[i] = f.delta[i] + f.speed[i] * (h * exp(-h * 11.31)) + acceleration * (h * h);
        }
        f.project(weights, h);
    }

    // Reconstruct the rim using its lowest circular modes. The same
    // continuous surface deforms the upper face, underside and stitches.
    double coeff[9] = {};
    double low = 0., high = 0.;
    for (int j = 0; j < f.Sectors; ++j)
    {
        double a = UE_TWO_PI * j / f.Sectors;
        double z = f.delta[2 * f.Sectors + j].Z * 100.;
        low = FMath::Min(low, z);
        high = FMath::Max(high, z);
        coeff[0] += z / f.Sectors;
        for (int k = 1; k <= 4; ++k)
        {
            coeff[2 * k - 1] += z * cos(k * a) * 2. / f.Sectors;
            coeff[2 * k] += z * sin(k * a) * 2. / f.Sectors;
        }
    }
    curl = V(coeff[0], coeff[1], coeff[2]);
    scallop = V(coeff[3], coeff[4], coeff[5]);
    wave = V(coeff[6], coeff[7], coeff[8]);
    auto ring = [&](int k) {
        int i = f.Neck + k * 3;
        return (f.delta[i] + f.delta[i + 1] + f.delta[i + 2]) * (100. / 3.);
    };
    tip = ring(3);
    crease = ring(2) - tip * .616;
    if (record)
    {
        double ms = 1000. * (FPlatformTime::Seconds() - start);
        if (report.IsEmpty())
            report = TEXT("time,load,ms,min_cm,max_cm,tip_x,tip_y,tip_z\n");
        report.Appendf(TEXT("%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f\n"), clock, load, ms, low, high, tip.X,
                       tip.Y, tip.Z);
    }
}
