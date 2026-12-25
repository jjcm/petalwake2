#include "Valley.h"
#include "Livery.h"
#include "Airflow.h"
#include "DrapeShell.h"
#include "SeatMotion.h"
#include "Harness.h"
#include "Neckerchief.h"
#include "SilkTrim.h"
#include "OutfitProbe.h"

using namespace Spring;
namespace Livery
{
// Unreal already tracks the rigid transform of the mesh. Pack the
// additional displacement of each vertex in that previous frame into
// UV1 and UV2. A PreviousFrameSwitch reads it only for motion vectors.
// Updating the stream in place preserves the index buffer and proxy.
void sew(Geo &geo, M *part, bool continuous, TArray<UV> &xy, TArray<UV> &z)
{
    FProcMeshSection *section = part->GetProcMeshSection(0);
    if (!section)
    {
        geo.upload(part);
        return;
    }
    if (section->ProcVertexBuffer.Num() != geo.p.Num() || section->ProcIndexBuffer.Num() != geo.i.Num())
    {
        UE_LOG(LogTemp, Error, TEXT("Changing topology in the courier's costume"));
        geo.upload(part);
        return;
    }
    FQuat previous = part->GetComponentQuat();
    xy.SetNumUninitialized(geo.p.Num(), EAllowShrinking::No);
    z.SetNumUninitialized(geo.p.Num(), EAllowShrinking::No);
    for (int j = 0; j < geo.p.Num(); j++)
    {
        V offset =
            continuous ? previous.RotateVector(section->ProcVertexBuffer[j].Position - geo.p[j]) : V::ZeroVector;
        xy[j] = UV(offset.X, offset.Y);
        z[j] = UV(offset.Z, 0.);
    }
    if (geo.uv.Num())
        geo.uv.SetNumZeroed(geo.p.Num());
    part->UpdateMeshSection_LinearColor(0, geo.p, geo.n, geo.uv, xy, z, {}, geo.c, {}, false);
}

// The scarf follows the ribs. When she bends double to brush off
// her skirt the waistband follows the hips instead. Catch silk on
// the front of the jacket in that moving frame. Distribute each
// contact along the neighbouring rows so a single corner of the
// notched hem cannot turn inside out.
static void clearWaist(SilkTrim::Surface &cloth, const ScarfFit &fit, const Posture &pose, V pivot)
{
    const double bend = smooth(.095, .159, V::Dist(pose.seat, fit.seat));
    constexpr int end = SilkTrim::Rows;
    const V waist = pose.seat + pose.pelvis.RotateVector(pivot);
    const V front = pose.pelvis.RotateVector(X);
    double push[end + 1] = {}, seam[end + 1] = {};
    for (int j = 1; j <= end; ++j)
    {
        double lift = 0., slip = 0.;
        for (const V &point : cloth[j])
        {
            if (V::DistSquared(point, waist) > .058)
                continue;
            const V at = pose.pelvis.UnrotateVector(point - waist);
            // When the ribbon folds round a hip, move the corner
            // sideways along the curved belt instead of trying to
            // pull it all the way back across the front of the coat.
            const double flank = smooth(.085, .026, fabs(at.X)) * smooth(.069, .028, fabs(at.Z - .06));
            // A straightening torso uncovers the leather belt at the
            // sides. Keep a corner sliding over it through the last
            // part of the turn, after the front is free.
            const double edge = FMath::Lerp(.139, .106, bend);
            const double extra = FMath::Min(.022, edge - fabs(at.Y)) * flank * smooth(.04, .076, fabs(at.Y));
            if (extra > fabs(slip))
                slip = FMath::CopySign(extra, at.Y);
            if (at.X <= .006 || at.X >= .086)
                continue;
            const double r = 1. - FMath::Square(at.Y / .131) - FMath::Square((at.Z - .081) / .085);
            if (r > 0.)
                lift = FMath::Max(lift, (.086 * sqrt(r) - at.X) * smooth(.006, .031, at.X));
        }
        if (lift > 0. || slip != .0)
            for (int k = FMath::Max(1, j - 5); k <= FMath::Min(end, j + 5); ++k)
            {
                const double weight = smooth(6., .0, FMath::Abs(j - k));
                push[k] = FMath::Max(push[k], lift * weight * bend);
                if (fabs(seam[k]) < fabs(slip * weight))
                    seam[k] = slip * weight;
            }
    }
    const V side = pose.pelvis.RotateVector(Y);
    for (int j = 1; j <= end; ++j)
        if (push[j] > 0. || seam[j] != .0)
            for (V &point : cloth[j])
                point = fit.outside(point + front * push[j] + side * seam[j], .0032);
}

// A tucked wrist can stretch a row over the convex back of the
// sleeve. Both stitches clear the arm but the chord can cut through
// the wool. Lift the two rows together, fading into the next pleat.
static void bridgeFold(SilkTrim::Surface &cloth, const ScarfFit &fit, const V middle, const Harness &loop)
{
    constexpr int end = SilkTrim::Rows;
    const V arm = fit.wrist - fit.elbow;
    const double inv = 1. / FMath::Max(.0001, arm.SizeSquared());
    V raise[end + 1];
    for (V &v : raise)
        v = V::ZeroVector;
    auto spread = [&](int row, V correction) {
        for (int i = FMath::Max(1, row - 4); i <= FMath::Min(end, row + 4); ++i)
        {
            V offset = correction * smooth(5., .0, FMath::Abs(i - row));
            if (offset.SizeSquared() > raise[i].SizeSquared())
                raise[i] = offset;
        }
    };
    auto lift = [&](int row, V delta, double radius) {
        const double d2 = delta.SizeSquared();
        if (d2 >= radius * radius || d2 < 1.e-12)
            return;
        const double distance = sqrt(d2);
        spread(row, delta * (FMath::Min(.025, radius - distance) / distance));
    };
    const auto &strap = fit.skirt.leather[1];
    const V back = fit.spine.RotateVector(-X);
    for (int j = 10; j <= end; ++j)
        for (int k = 0; k <= SilkTrim::Columns; ++k)
        {
            const V a = cloth[j - 1][k], b = cloth[j][k];
            if (fit.rolling <= .0)
            {
                // A slack tail can brush a horizontal upper sleeve
                // before the hand reaches its lowest point.
                if (j >= 24)
                {
                    const V nearArm = FMath::ClosestPointOnSegment(b, fit.shoulder, fit.elbow);
                    const V below = b - nearArm;
                    // The puff flares below the joint. Preserve the
                    // much slimmer profile on top and at the elbow.
                    const double puff = smooth(.148, .062, V::Dist(nearArm, fit.shoulder)) *
                                        smooth(-.019, -.075, fit.spine.UnrotateVector(below).Z);
                    lift(j, below, .094 + .032 * puff);
                    for (const auto &leg : fit.skirt.legs)
                        lift(j, b - leg.hip, .158);
                }
                // During the hop off the saddle, a slack ribbon may
                // fall across both edges of the curved shoulder strap.
                // Carry the crease over the back of the leather.
                const V edge = .5 * (a + b);
                if (V::DistSquared(edge, strap.bend) < .009)
                {
                    const V gap = edge - FMath::ClosestPointOnSegment(edge, strap.handle, strap.bend);
                    const double front = gap | back;
                    const double grip = smooth(.024, .012, gap.Size());
                    const double shift = FMath::Clamp(.016 - front, .0, .029) * grip;
                    if (shift > .0)
                    {
                        spread(j - 1, back * shift);
                        spread(j, back * shift);
                    }
                }
                // At the lower turn a strand can fall between the
                // tab and its buckle. Use the real curve of the leather
                // instead of the straight chord through the side seam.
                if (V::DistSquared(b, strap.front) < .015)
                    for (int i = 32; i <= 38; ++i)
                    {
                        const V gap = b - loop.center[i];
                        const V n = loop.normal[i];
                        const double reach = gap | n;
                        const double traction = smooth(.0038, .00063, gap.SizeSquared() - reach * reach) *
                                                smooth(-.041, -.012, reach);
                        if (reach < .021 && traction > .0)
                            spread(j, n * ((.021 - reach) * traction));
                    }
                continue;
            }
            // Curled fingers lie behind the straight line from wrist
            // to knuckle. Use the actual end of the longest finger.
            lift(j, b - middle, .037);
            // A free tip can roll forward under the shoulder and
            // meet the chest strap. Carry the whole silk edge over
            // the leather before resolving the two tails together.
            if (V::DistSquared(b, loop.center[26]) < .014)
                for (int n = 22; n <= 30; ++n)
                {
                    const V diff = b - loop.center[n];
                    const double height = diff | loop.normal[n];
                    if (height >= .015 || height < -.021)
                        continue;
                    const double lateral = diff.SizeSquared() - height * height;
                    const double touch = smooth(.00127, .00033, lateral) * smooth(-.021, -.004, height);
                    if (touch > .0)
                        spread(j, loop.normal[n] * ((.015 - height) * touch));
                }
            // As a knee tucks up during the push-off, lift the
            // complete fold off the outside of the thigh.
            if (j >= 13)
                for (const auto &leg : fit.skirt.legs)
                {
                    const V along = leg.knee - leg.hip;
                    const double u = sat(((b - leg.hip) | along) / FMath::Max(.001, along.SizeSquared()));
                    lift(j, b - leg.hip - u * along, .139 - .046 * u);
                }
            // Keep the pointed tips from curling under the heel.
            if (j >= 26)
                for (const auto &leg : fit.skirt.legs)
                    lift(j, b - leg.ankle, .146);
            if (V::DistSquared(a, b) < .0016)
                continue;
            const V mid = .5 * (a + b);
            const double t = sat(((mid - fit.elbow) | arm) * inv);
            const V delta = mid - (fit.elbow + t * arm);
            const double radius = .073 + .01 * smooth(.0, .36, t) - .025 * smooth(.54, .895, t);
            lift(j - 1, delta, radius);
            lift(j, delta, radius);
        }
    const auto &ground = fit.skirt.floorPatch;
    for (int j = 1; j <= end; ++j)
        if (!raise[j].IsNearlyZero())
            for (V &point : cloth[j])
            {
                const V out = point + raise[j];
                point = fit.outside(out, .0032);
                if (ground.active)
                {
                    // When the elbow pins the scarf, compress the air
                    // under the whole fold. Restoring the full gap here
                    // would drive the middle of the chord into the sleeve.
                    const V full = ground.lift(out, .0063);
                    const double pinch = smooth(.0000001, .000009, V::DistSquared(out, full));
                    const double free = smooth(.000004, .0000001, V::DistSquared(point, full));
                    if (pinch * free > .0)
                        point = FMath::Lerp(point, ground.lift(out, -.006), pinch * free);
                }
            }

    // A fallen brim can trap the same fold against the turf. Reduce
    // the padding there, leaving a thin gap for the cloth itself.
    if (!ground.active || fit.rolling <= .0)
        return;
    const auto &hat = fit.skirt.lining;
    const bool loose = V::DistSquared(hat.centre, fit.skull) > .16;
    for (int j = 10; j <= end; ++j)
        for (V &point : cloth[j])
        {
            if (loose && V::DistSquared(point, hat.centre) < .183)
            {
                const V below = hat.below(point, .004);
                const double shift = V::DistSquared(point, below);
                if (shift > 1.e-10 && shift < .0009)
                    point = ground.lift(below, -.007);
            }
            const double u = sat(((point - fit.elbow) | arm) * inv);
            const V base = fit.elbow + u * arm;
            const V gap = point - base;
            const double radius = .074 + .010 * smooth(.0, .348, u) - .026 * smooth(.55, .891, u);
            if (gap.SizeSquared() >= radius * radius)
                continue;
            const V out = base + radius * gap.GetSafeNormal(1.e-12, Y);
            const double pinch = smooth(.0000001, .000016, V::DistSquared(out, ground.lift(out, .0063)));
            if (pinch > .0)
                point = FMath::Lerp(point, ground.lift(out, -.006), pinch);
        }
}
} // namespace Livery

void FValley::animate(double dt)
{
    using namespace Livery;
    const double fast = smooth(0, 64, speed), windLoad = smooth(0, 35, speed);
    const double turn = FMath::Clamp(yawRate / 78., -1., 1.);
    const double inertia = FMath::Clamp(acceleration / 50., -1., 1.);
    const double lift = FMath::Clamp(liftSpeed / 77., -1., 1.);
    const double breathe = sin(clock * 2.4);
    const double parcelTime = 3. - notice;
    const double salute = smooth(.075, .528, parcelTime) * smooth(1.674, 1.157, parcelTime);
    const double wave = sin(14.3 * (parcelTime - .39));
    turnLag += follow(4.7, dt) * (turn - turnLag);
    tuck += follow(6.7, dt) * (26. + fast * 19. + boost * 8.2 + inertia * 5. - lift * 7. - tuck);
    // Follow the pilot's glance into a turn. During the wave, follow the
    // recipient with the head without steering or moving the chase camera.
    double feature = FMath::Clamp(orbitView.yaw * .28, -24., 24.);
    double glance = turn * 22.7 + (turn - turnLag) * 9.7 + feature + sin(clock * .97) * (1. - windLoad) * 6.;
    if (salute > 0. && route.IsValidIndex(target - 1))
    {
        V letterBox = route[target - 1].pos - pos;
        double across = (letterBox | forwardOf(yaw + 90.));
        double along = (letterBox | forwardOf(yaw));
        double receiver = FMath::RadiansToDegrees(atan2(across, FMath::Max(3., along)));
        glance = FMath::Lerp(glance, FMath::Clamp(receiver, -40., 40.), .87 * salute);
    }
    look += follow(8.9, dt) * (FMath::Clamp(glance, -46., 46.) - look);
    scarfLift += follow(4.1, dt) * (-lift - scarfLift);
    const FTransform rootTransform = door.frame(*this);
    Airflow wind(pos, clock);
    if (door.deck)
    {
        // The fabric still picks up the courier's movement inside. A
        // draught comes through the open doors and fades in the room.
        V room = door.porch.local(pos);
        double shelter = smooth(1.913, 4.136, room.Y);
        double stream = .073 + .237 * smooth(1.568, .0, fabs(room.X)) * smooth(6.77, 2.79, room.Y);
        double flow = FMath::Lerp(1., stream, shelter);
        wind.v *= flow;
        wind.gust *= flow;
    }
    const V gust = rootTransform.InverseTransformVectorNoScale(wind.v);
    const V apparent = rootTransform.InverseTransformVectorNoScale(velocity) - gust;
    const V oldBend = brush.displacement, oldMotion = brush.activity;
    bool continuous = brush.primed;
    coatWind = continuous ? FMath::Lerp(coatWind, gust, follow(8.81, dt)) : gust;
    double splash = impact.power * smooth(.32, .04, impact.age);
    double push =
        brush.respond(dt, apparent, yawRate, speed, liftSpeed, FMath::Max(.0, -inertia), boost, clock, splash);
    // Compress over the saddle as the broom pulls out of a dive. Let
    // the torso recover first, then the boots, lagging satchel and scarf.
    const Acting::SeatMotion motion(clock, windLoad, fast, push, .678 * turn + .322 * turnLag, salute, parcelTime,
                                    target);
    V hip = V(-.046 - .012 * push, .045 * turn, .134 + .004 * breathe - .025 * push) + motion.weight;
    // Fold farther over the pommel through a steep arrest. Use the
    // shorter of the two available reaches, so neither hand can float
    // free and their separation stays constant on the leather wrap.
    double crouch = FMath::Max(27., tuck - .94 * breathe + 6.48 * push);
    // Countersteer from the ribcage. Her hips can still lean into
    // the turn, while her inside elbow clears the leather strap.
    FQuat spine =
        FRotator(-crouch, look * .276, 1.47 * turn - 6.27 * turnLag).Quaternion() * Acting::orient(motion.back);
    FQuat pelvis = FQuat::Slerp(FQuat::Identity, spine, .25) * Acting::orient(motion.hips);
    V waist = hip + pelvis.RotateVector(rider.rest(rider.centre) - rider.saddle);
    // At a full racing tuck let the hands travel up the wrapping.
    // Otherwise the forearm can be trapped against the breast buckle.
    double slide = -.054 * smooth(37., 53., crouch);
    for (int i = 0; i < 2; ++i)
    {
        const auto &limb = rider.limb[i];
        V socket = waist + spine.RotateVector(rider.rest(limb.arm) - rider.rest(rider.centre));
        V span = grip(i ? 1. : -1., 0.) - socket;
        double goal = limb.upper + limb.lower + .007;
        double gap = span.X - sqrt(FMath::Max(.0001, goal * goal - span.Y * span.Y - span.Z * span.Z));
        slide = .5 * (gap + slide + sqrt(FMath::Square(gap - slide) + .00013));
    }
    // The rear turn of the leather is just ahead of the left cuff.
    // Leave room for the skirt as it billows forward on a sharp stop.
    slide = FMath::Min(.026, slide);
    auto chest = [&](V p) { return hip + spine.RotateVector(p); };
    FQuat gaze = FRotator(-tuck * .18 - .25 * pitch + sin(clock * 2) * 1.68 + push * 2.55, look,
                          -.37 * roll - 5. * turnLag)
                     .Quaternion();
    gaze =
        gaze * FRotator(salute * (1.18 + 4.02 * sin(8.1 * parcelTime)), -.9 * salute, 5.6 * salute).Quaternion();
    gaze = gaze * Acting::orient(motion.look);
    V salutePosition = chest({.048, .468 + .047 * wave, .526 - .021 * wave});
    V hand = FMath::Lerp(grip(1., slide), salutePosition, salute) + Z * (.05 * sin(UE_PI * salute));
    waveAmount = salute;
    Posture stance;
    stance.seat = hip;
    stance.trunk = spine;
    stance.pelvis = pelvis;
    stance.head = gaze;
    // Start lifting the boots while still descending, before the shaft
    // levels itself over a river. Keep the feet tucked through braking.
    double skim = smooth(4.78, 1.36, altitude + FMath::Min(0., liftSpeed) * .169);
    legError = armError = 0.;
    toeRoom = 1.e5;
    for (int i = 0; i < 2; ++i)
    {
        auto &leg = legs[i];
        auto &side = stance.side[i];
        const auto &limb = rider.limb[i];
        double sign = i ? 1. : -1.;
        leg.femur = V::Dist(rider.rest(limb.hip), rider.rest(limb.knee));
        leg.shin = V::Dist(rider.rest(limb.knee), rider.rest(limb.ankle));
        V joint = hip + stance.pelvis.RotateVector(rider.rest(limb.hip) - rider.saddle);
        leg.bend(sign, clock, dt, continuous, hip, joint, windLoad, fast, FMath::Max(0., inertia), turn - turnLag,
                 turn, pitch, lift, push, FMath::Max(0., -inertia), skim, salute);
        side.knee = leg.knee;
        side.ankle = leg.ankle;
        side.shoe = leg.shoe;
        side.wrist = i ? hand : grip(-1., slide);
        side.grip = i ? 1. - salute : 1.;
        side.curl = i ? FMath::Lerp(.136, 1., side.grip) : 1.;
        side.articulation = i ? salute : .0;
        side.spread = .88 * side.articulation;
        side.fingerPhase = 5.76 * clock;
        side.gripFrame = handleFrame(sign, slide);
        V knuckle = rider.rest(limb.digit[2][0]) - rider.rest(limb.wrist);
        V grasp = (side.gripFrame * Gloves[i].joint[0]).RotateVector(knuckle.GetSafeNormal());
        side.fingers = FMath::Lerp(Z + Y * (.47 * wave), grasp, side.grip);
        side.pole = V(-.64, sign * .77, -.55);
        motion.arm(rider, stance, i);
        if (!i)
            side.pole += V(.624, -.175, .0);
    }
    if (door.collision.weight > .001 && (door.flying() || door.mode == Travel::Leap ||
                                          door.mode == Travel::Tumble))
    {
        door.flinch(*this, stance);
        spine = stance.trunk;
        gaze = stance.head;
    }
    if (!door.flying())
    {
        door.pose(*this, stance, rootTransform, continuous ? dt : .0);
        hip = stance.seat;
        spine = stance.trunk;
        gaze = stance.head;
        waveAmount *= door.riding();
    }
    if (!proof.IsEmpty())
        for (const auto &leg : legs)
        {
            legError = FMath::Max3(legError, fabs(V::Dist(leg.hip, leg.knee) - leg.femur),
                                   fabs(V::Dist(leg.knee, leg.ankle) - leg.shin));
            for (V foot : Sole)
            {
                V at = rootTransform.TransformPosition((leg.ankle + leg.shoe.RotateVector(foot)) * 100.) * .01;
                toeRoom = FMath::Min(toeRoom, at.Z - door.footHeight(*this, at));
                if (arch.nearby(at))
                    toeRoom = FMath::Min(toeRoom, arch.distance(at));
            }
        }
    const double impactFrame = door.flying() || door.mode == Travel::Leap ? 1. :
                               door.mode == Travel::Tumble ? smooth(.138, .035, door.age) : .0;
    // A short approach may leave little time to lift the forearms.
    // The recoil still reaches its full pose, so give the wrists the
    // full clearance under the brim as soon as they leave the shaft.
    const double elapsed = door.mode == Travel::Leap ? door.age : door.vaultTime + door.age;
    const double recoil = door.collision.hit ? smooth(.0, .096, elapsed) : .0;
    const double brace = FMath::Max(smooth(.22, .742, door.collision.weight), recoil) * impactFrame;
    if (brace > .0)
    {
        // A shielding forearm can cross the face in the filmed take.
        // On the courier the same motion must fit under a wide brim.
        // Keep the hand in front of the nose and drop the elbow so
        // that the cuff passes below the felt, even through recoil.
        const FQuat neck = FQuat::Slerp(FQuat::Slerp(stance.trunk, stance.head, .72),
                                        stance.nape, stance.performance);
        V head = rider.chest(stance, rider.neck) +
                 neck.RotateVector(rider.rest(rider.skull) - rider.rest(rider.neck));
        const V band = head + gaze.RotateVector(V(.032, .01, .034));
        for (int i = 0; i < 2; ++i)
        {
            auto &arm = stance.side[i];
            const V local = gaze.UnrotateVector(arm.wrist - band);
            const double high = smooth(-.264, -.089, local.Z);
            const double under = brace * high * smooth(.553, .236, local.Size2D());
            const double lower = FMath::Max(.0, local.Z + .135);
            const double front = FMath::Clamp(.324 - local.X, .0, .118);
            arm.wrist += gaze.RotateVector(V(front, .037 * (i ? 1. : -1.), -lower)) * under;
            // At release the shielding arm and the hat separate.
            // Fan the elbow around the front adjuster as she braces.
            const double out = door.mode == Travel::Tumble ? smooth(.091, .022, door.age) : .0;
            const double side = i ? 1. : -1.;
            arm.pole += gaze.RotateVector(V(.066, side * .132, -.712)) * (under * (1. - out));
            arm.pole += stance.trunk.RotateVector(Y) * (side * .235 * out * under);
        }
    }
    const FTransform shaft = pilot->GetComponentTransform().GetRelativeTransform(rootTransform);
    for (int i = 0; i < 2; ++i)
    {
        auto &side = stance.side[i];
        side.handStep = continuous ? dt : .0;
        side.salute = (i && door.flying()) ? salute : .0;
        if (side.grip > .001)
        {
            // Use actual displacement relative to the moving grip, so
            // the gesture reverses on landing a hand and responds to
            // either a wave or the broom slipping out under the rider.
            const double sign = i ? 1. : -1.;
            const V contact = shaft.TransformPosition(100. * grip(sign, slide)) * .01;
            const FQuat tangent = shaft.GetRotation() * side.gripFrame;
            const V delta = tangent.UnrotateVector(side.wrist - contact);
            // First lower the knuckles and unhook the tips. Only then can
            // the glove rise outside the handle. Drive the arc by relative
            // travel so it works in reverse on a remount. A departing
            // broom can release the glove even before the arm moves.
            const double distance = FMath::Max(delta.Length(), .473 * (1. - side.grip));
            if (distance > .000001)
            {
                const double open = smooth(.0, .052, distance);
                const double out = smooth(.019, .163, distance);
                const double free = smooth(.103, .199, distance);
                const double spread = .038 * open + .116 * out;
                const V around((side.salute > .0 ? .012 : .002) * out, sign * spread,
                               -.025 * open + .049 * smooth(.094, .179, distance));
                const double blend =
                    side.salute > .0 ? smooth(.087, .308, distance) : smooth(.138, .338, distance);
                const V swing = contact + tangent.RotateVector(around);
                const double followArm = side.salute > .0 ? smooth(.116, .362, distance) : blend;
                const V opened = FMath::Lerp(swing, side.wrist, followArm);
                side.wrist = V(opened.X, opened.Y, FMath::Lerp(swing.Z, side.wrist.Z, blend));
                side.gripFrame = FQuat::Slerp(tangent, side.gripFrame, blend);
                side.grip *= 1. - free;
                side.release = .69 * open;

                // On a steep dismount the handle can fall away before
                // the rider has fully unfolded. Uncurl as she runs out
                // of reach, keeping a little bend in the elbow as the
                // hand peels away in the plane outside the wrap.
                const auto &arm = rider.limb[i];
                const V socket = rider.chest(stance, arm.arm) + side.collar;
                const V reach = side.wrist - socket;
                const double slack = arm.upper + arm.lower + .074 - reach.Size();
                const double letGo = smooth(.021, -.009, slack) * smooth(.004, .053, distance);
                if (letGo > .0)
                {
                    const V draw = socket - side.wrist;
                    const V escape = tangent.RotateVector(V(.0, sign * .082, -.003));
                    V away = (draw.GetSafeNormal() + escape * 7.).GetSafeNormal();
                    side.wrist += letGo * away * (.019 + 1.21 * FMath::Max(.0, -slack));
                    // Roll the tips over the last edge before the palm
                    // rotates. Opening too soon spears the binding.
                    side.grip *= 1. - letGo * smooth(.139, .231, distance);
                    side.release = FMath::Max(side.release, .71 * letGo);
                }
            }
        }
        if (brace > .0 && door.collision.reaction == Doorstep::Arrival::Bank)
        {
            const double swing = smooth(.241, .541, door.collision.weight) *
                                 smooth(.873, .633, door.collision.weight) * impactFrame;
            side.wrist += V(.026, i ? .076 : -.076, .071) * swing;
        }
        if (door.collision.hit && door.mode == Travel::Tumble)
        {
            // When a forearm folds back flat against the chest, slide
            // the wrist outboard along the webbing on that shoulder.
            const V socket = rider.chest(stance, rider.limb[i].arm) + side.collar;
            const V offset = spine.UnrotateVector(side.wrist - socket);
            const double direction = i ? 1. : -1.;
            const double close = smooth(.083, .037, fabs(offset.X)) * smooth(.167, .102, fabs(offset.Z)) *
                                 smooth(.088, .029, fabs(offset.Y)) * smooth(.051, .009, offset.Z);
            side.wrist += spine.RotateVector(V(.005, .039 * direction, .0)) * (close * door.rolling());
        }
        if (!i && door.mode == Travel::Leap)
        {
            // The trailing fingers leave the leather later. Once the
            // palm has rolled out, carry them above the open gore.
            const double open = smooth(.861, .581, door.riding()) * smooth(.244, .506, door.riding());
            side.wrist += V(.018, -.032, .012) * open * (1. - side.grip);
        }
    }
    stance.face.blink = FMath::Max(Expression::eyelids(clock), door.mode == Travel::Tumble ? .997 : .0);
    stance.face.smile = sat(.146 + .54 * salute + .748 * door.pip.stroke() + .41 * door.orders.talk);
    stance.face.brow = .173 * sin(clock * 2.117) + .358 * door.orders.talk - .397 * boost;
    stance.face.lilt = .336 * sin(clock * 1.657);
    if (door.repose.weight > .0)
    {
        const auto &beat = door.repose;
        const bool inhale = beat.beat == Doorstep::Rest::Breathe;
        const bool winter = beat.beat == Doorstep::Rest::Cold;
        const double breath = smooth(1.741, 2.365, beat.time) * smooth(3.822, 3.21, beat.time) * beat.weight;
        stance.face.blink = FMath::Max(stance.face.blink, (inhale ? .996 : winter ? .576 : .092) * breath);
        stance.face.smile = sat(stance.face.smile + (inhale ? .639 : .198) * breath);
        stance.face.jaw += winter ? .379 * breath : .0;
        stance.face.brow += (inhale ? .279 : -.329) * breath;
    }
    const double hatTime = door.summonTime();
    if (hatTime > .978 && hatTime < Doorstep::FinishHat)
    {
        rider.play(stance, rootTransform, false);
        rider.inherit();
        hatShape.guidePalm(stance, rider, hatTime);
    }
    rider.play(stance, rootTransform, !simulationOnly || (measureActor() && !proof.IsEmpty()));
    if (simulationOnly && hatTime >= .0)
        rider.inherit();
    if (!proof.IsEmpty())
        for (int i = 0; i < 2; ++i)
        {
            const auto &limb = rider.limb[i];
            armError = FMath::Max3(armError, fabs(V::Dist(rider.shoulder[i], rider.elbowAt[i]) - limb.upper),
                                   fabs(V::Dist(rider.wristAt[i], rider.elbowAt[i]) - limb.lower));
        }
    static const bool layerTest = FParse::Param(FCommandLine::Get(), TEXT("WeaveProbe"));
    const bool measureLayers = layerTest && !proof.IsEmpty();
    if (simulationOnly && !measureLayers)
        return;
    // Apply the same pelvis/trunk pivot as PlayerRig::play. In flight
    // the spine leans much further than the hips and the resulting
    // difference at the shoulder exceeds the thickness of the harness.
    V pivot = rider.rest(rider.centre) - rider.saddle;
    hip = rider.chest(stance, rider.centre) - spine.RotateVector(pivot);
    // The band settles over the hair after the glove lets go.
    const double settle = .006 * smooth(.852, 1.12, hatTime) * smooth(Doorstep::FinishHat, 1.44, hatTime);
    const double springUp = door.mode == Travel::Leap ? smooth(.0, .104, door.age) * smooth(.0, .156, door.airTime - door.age) : .0;
    V skull = rider.headAt + gaze.RotateVector(V(.032, .01, .034 + settle + .007 * brace + .005 * springUp));
    auto vector = [](V p) { return C(p.X, p.Y, p.Z, 1.f); };
    if (!simulationOnly)
    {
        rushWind->SetVectorParameterValue(TEXT("OldBend"), vector(continuous ? oldBend : brush.displacement));
        rushWind->SetVectorParameterValue(TEXT("Bend"), vector(brush.displacement));
        rushWind->SetVectorParameterValue(TEXT("OldMotion"), vector(continuous ? oldMotion : brush.activity));
        rushWind->SetVectorParameterValue(TEXT("Motion"), vector(brush.activity));
    }
    // Keep the straps attached to the shoulder seams. The heavy bottom
    // of the bag can swing a little about the leather carrying handle.
    spring(packSway, packVelocity, -3.4 * turn + 8.1 * (turnLag - turn) + .61 * sin(3.7 * clock), 12.2, dt);
    spring(packLift, packLiftRate, 3.5 * inertia + 3.1 * scarfLift + 6.18 * push + 1.64 * fast * sin(6.6 * clock),
           14.8, dt);
    FQuat bagRotation = spine * FRotator(packLift, .54 * packSway, packSway).Quaternion();
    V hinge(-.132, 0, .414);
    constexpr double scale = .847;
    V bagRoot = chest({-.128, 0., .377}) - bagRotation.RotateVector(hinge * scale) +
                Z * (.0022 * packLift + .0014 * sin(9. * clock));
    // Raising the chest draws the lower strap around the belt.
    // Let the bottom of the bag hang clear rather than burying the
    // buckle in the jacket as the shoulders roll backwards.
    const double stretch = door.repose.weight;
    bagRoot -= spine.RotateVector(X) * (.024 * stretch);
    V luggage = bagRoot + bagRotation.RotateVector(V(-.205, 0, .267) * scale);
    if (!simulationOnly)
    {
        pack->SetWorldTransform(FTransform(bagRotation, bagRoot * 100., V(scale)) * rootTransform);
    }

    // Crown and brim receive different parts of the pressure wave. The
    // embroidery, feather and band inherit the deformation of the felt.
    V hatAt = skull;
    FQuat hatRotation = gaze;
    V feltVelocity = hatShape.carry(hatAt, hatRotation, rootTransform, *this, velocity, wind.v, dt, !continuous);
    V previousScallop = hatShape.scallop, previousWave = hatShape.wave, previousCrease = hatShape.crease;
    FQuat headFrame = rootTransform.GetRotation() * hatRotation;
    V feltAir = hatRotation.UnrotateVector(gust - rootTransform.InverseTransformVectorNoScale(feltVelocity));
    hatShape.step(headFrame, feltVelocity, feltAir, windLoad, wind.gust, turnLag, clock, dt, !continuous,
                  !proof.IsEmpty());
    if (!simulationOnly)
    {
        auto deformHat = [&](FName oldName, FName name, V previous, V value) {
            feltWind->SetVectorParameterValue(oldName, vector(continuous ? previous : value));
            feltWind->SetVectorParameterValue(name, vector(value));
        };
        deformHat(TEXT("OldTip"), TEXT("Tip"), lastTip, hatShape.tip);
        deformHat(TEXT("OldCurl"), TEXT("Curl"), lastBrim, hatShape.curl);
        deformHat(TEXT("OldScallop"), TEXT("Scallop"), previousScallop, hatShape.scallop);
        deformHat(TEXT("OldWave"), TEXT("Wave"), previousWave, hatShape.wave);
        deformHat(TEXT("OldCrease"), TEXT("Crease"), previousCrease, hatShape.crease);
        lastTip = hatShape.tip;
        lastBrim = hatShape.curl;
        bonnet->SetWorldTransform(FTransform(hatRotation, hatAt * 100., FeltCut::scale()) * rootTransform);
        FRotator brushAngle(1.07 * sin(6 * clock) - scarfLift * 3., -2.2 * turnLag + .74 * sin(clock * 5),
                            turnLag * 3.72);
        plume->SetWorldTransform(FTransform(brushAngle, V(-124.6, 0., -4.1)) * pilot->GetComponentTransform());
    }
    // The topology of the soft parts of the costume stays constant so
    // that the render proxy and index buffer survive from one frame to the next.
    auto &g = cloth;
    g.p.Reset();
    g.n.Reset();
    g.c.Reset();
    g.i.Reset();
    g.uv.Reset();
    Harness harness[2];
    for (int i = 0; i < 2; ++i)
    {
        double sign = i ? 1. : -1.;
        auto tab = [&](V p) { return bagRoot + bagRotation.RotateVector(p * scale); };
        // Her close backswing presses the straps against the bag.
        const double walk = stance.side[i].performance;
        V top = {-.126 - .014 * walk, (.113 - .019 * walk) * sign, .432};
        V bottom = {-.137 - (i ? .018 : .026) * walk, (.152 - (i ? .043 : .037) * walk) * sign, .156};
        // At full inhalation the coat expands around her waist.
        // The lower loop opens out along the bag's rounded side.
        if (door.repose.beat != Doorstep::Rest::Gloves)
            bottom += V(-.019, .027 * sign, .004) * stretch;
        harness[i].shape(rider, i, hip, spine, tab(top), tab(bottom), walk, door.rolling());
        if ((door.mode == Travel::Leap || door.mode == Travel::Runout) && !door.separate)
        {
            // The bottom rivet pulls away from the jacket as she
            // straightens. Keep the strap inside the swinging elbow.
            const double raise = door.mode == Travel::Leap ? smooth(.047, .19, door.age)
                                                            : smooth(.363, .109, door.age);
            auto &loop = harness[i];
            for (int j = 30; j <= 43; ++j)
            {
                const double belt = smooth(34., 36., j) * smooth(43., 41., j);
                const double elbow = smooth(30., 32., j) * smooth(36., 34., j);
                loop.center[j] += (loop.normal[j] * (.021 * belt) +
                                   spine.RotateVector(V(.008, -sign * .009, .0)) * elbow) * raise;
            }
        }
        if (door.separate && (door.mode == Travel::Leap || door.mode == Travel::Tumble))
        {
            auto &loop = harness[i];
            const double extent = door.mode == Travel::Leap ? smooth(-.051, .148, door.age)
                                                            : smooth(.695, .184, door.age);
            for (int j = 33; j <= 43; ++j)
                loop.center[j] += loop.normal[j] * (.012 * extent * smooth(33., 37., j) * smooth(44., 41., j));
        }
        if (brace > .0)
        {
            auto &loop = harness[i];
            for (int j = 32; j <= 43; ++j)
                loop.center[j] += loop.normal[j] *
                                  (.014 * brace * smooth(32., 36., j) * smooth(43., 41., j));
        }
        if (door.collision.hit && door.rolling() > .0)
        {
            // Give the leather a little loft where an arm folds
            // across the shoulder on impact.
            auto &loop = harness[i];
            const V upper = rider.elbowAt[i] - rider.shoulder[i];
            for (int j = 7; j <= 18; ++j)
            {
                const V delta = loop.center[j] - rider.shoulder[i];
                const double pinch = smooth(.084, .064, delta.Size()) * smooth(.04, .128, upper | delta.GetSafeNormal());
                loop.center[j] += delta.GetSafeNormal() *
                                  (.0042 * pinch * door.rolling() * smooth(7., 10., j) * smooth(18., 14., j));
            }
        }
        if (door.rolling() > .0)
        {
            auto &loop = harness[i];
            const V elbow = rider.elbowAt[i] - rider.shoulder[i];
            const V arm = spine.UnrotateVector(elbow);
            // Reaching back over the shoulder can close the gap to
            // the leather handle. Let the rear tab slide inwards.
            const double hook = smooth(-.072, -.144, arm.X) * smooth(.072, .131, arm.Z) *
                                smooth(.078, .014, fabs(arm.Y));
            for (int j = 1; j <= 12; ++j)
                loop.center[j] += spine.RotateVector(V(-.008, -.011 * sign, .009)) *
                                  (hook * door.rolling() * smooth(1., 4., j) * smooth(12., 6., j));
            // A high-reaching arm can push the strap towards the
            // collar before her elbow has come all the way forward.
            const double raised = smooth(.094, .182, arm.Z) * smooth(.012, -.008, sign * arm.Y) *
                                  smooth(.132, .042, fabs(arm.X)) * door.rolling();
            for (int j = 5; j <= 19; ++j)
            {
                const double pinch = raised * smooth(5., 10., j) * smooth(19., 14., j);
                loop.center[j] += spine.RotateVector(V(.011, -.009 * sign, .018)) * pinch;
                loop.width[j] *= 1. - .235 * pinch;
            }
            // The outside edge sits on the sleeve cap. As the arm
            // comes up almost vertically, let the edge gather towards
            // the neck instead of cutting through the shoulder.
            const double overhead = smooth(.143, .192, arm.Z) * smooth(.112, .065, fabs(arm.Y)) *
                                    smooth(.154, .083, fabs(arm.X)) * door.rolling();
            for (int j = 6; j <= 17; ++j)
            {
                const double gather = overhead * smooth(6., 10., j) * smooth(17., 13., j);
                loop.center[j] += spine.RotateVector(V(.0, -.0021 * sign, .0014)) *
                                  (gather * smooth(9., 10., j));
                loop.width[j] *= 1. - .534 * gather;
            }
            const double cross = smooth(.092, .165, arm.X) * smooth(.012, -.079, sign * arm.Y);
            const double side = smooth(.05, .146, arm.X) * smooth(.126, .025, fabs(arm.Z));
            for (int j = 21; j <= 32; ++j)
            {
                const double lower = smooth(24., 28., j) * smooth(32., 29., j);
                const double under = smooth(23., 25., j) * smooth(30., 26., j);
                loop.center[j] += door.rolling() *
                                  (loop.normal[j] * (.0031 * lower * side) +
                                   spine.RotateVector(V(.0046, -.006 * sign, -.0018)) * (under * cross));
            }
        }
        if (door.mode == Travel::Walking && door.walk < .41)
        {
            // Resting on one hip can draw the last rivet down into
            // the belt. Feed the tab out a little and let the thicker
            // part of the leather compress under a close elbow.
            auto &loop = harness[i];
            const double slack = smooth(.41, .02, door.walk);
            for (int j = 37; j <= 43; ++j)
            {
                const double height = (loop.center[j] - rider.joints[rider.centre].at) | stance.pelvis.RotateVector(Z);
                const double drape = smooth(.093, .069, height) * smooth(39., 41., j) * smooth(44., 42., j);
                const double fold = smooth(.065, .046, V::Dist(loop.center[j], rider.elbowAt[i])) *
                                    smooth(37., 39., j) * smooth(42., 40., j);
                loop.center[j] += loop.normal[j] * ((.0035 * drape - .0056 * fold) * slack);
            }
        }
        harness[i].sew(g);
    }
    const V hips[] = {legs[0].hip, legs[1].hip};
    V base(pos.X, pos.Y, door.footHeight(*this, pos));
    V normal = door.flying() || door.deck ? Z : door.footNormal(*this, pos.X, pos.Y, .414);
    auto &passenger = skirt.passenger;
    passenger.gather = 0.;
    if (door.orders.active && door.riding() > .0 && door.pip.ready)
    {
        // The pad is rigid to the broom, while Pip moves independently
        // of it during take-off. Pick up the tapes before she touches down.
        auto local = [&](V q) { return rootTransform.InverseTransformPosition(q * 100.) * .01; };
        passenger.gather = smooth(0., .88, door.riding());
        passenger.pressure = door.pip.pressure;
        passenger.pad = local(pilot->GetComponentTransform().TransformPosition(Kitten::saddle() * 100.) * .01);
        passenger.shoulder = local(door.pip.chestAt);
        passenger.brow = local(door.pip.earsAt);
    }
    DrapeShell::Footing terrainPatch;
    // The last few frames of a rise are already upright, but the
    // feet are still exchanging support. Keep sampling the uphill
    // bank until the walking posture takes over.
    const bool onBank = (door.upright() || door.mode == Travel::Rise) && normal.Z < .92;
    if ((door.rolling() > .0 || door.brushing > .0 || onBank) && !door.deck)
    {
        auto &patch = terrainPatch;
        const V origin = rootTransform.GetLocation() * .01;
        patch.active = true;
        patch.axis = rootTransform.GetRotation();
        for (int x = 0; x < patch.Width; ++x)
            for (int y = 0; y < patch.Width; ++y)
            {
                V q = origin + V(x - patch.Radius, y - patch.Radius, 0.) * patch.Step;
                patch.z[x][y] = float(door.footHeight(*this, q) - origin.Z);
            }
    }
    skirt.step(stance, rider, hips, rootTransform.GetRotation(), wind.v, velocity, door.riding(), door.walk, dt,
               clock, rootTransform.InverseTransformPosition(base * 100.) * .01,
               rootTransform.InverseTransformVectorNoScale(normal), door.rolling(), terrainPatch,
               !proof.IsEmpty());
    if (measureLayers)
    {
        // Also retain the unforced pattern and its collision frame.
        auto &pattern = skirt.patternProbe;
        for (const auto &column : skirt.net)
            for (const auto &k : column)
                pattern.Emplace(k.drape);
        pattern.Emplace(rootTransform.InverseTransformPosition(base * 100.) * .01);
        pattern.Emplace(rootTransform.InverseTransformVectorNoScale(normal));
        for (int i = 0; i < 2; ++i)
        {
            pattern.Emplace(hips[i]);
            pattern.Emplace(stance.side[i].knee);
            pattern.Emplace(stance.side[i].ankle);
            pattern.Emplace(rider.shoulder[i]);
            pattern.Emplace(rider.elbowAt[i]);
            pattern.Emplace(rider.wristAt[i]);
        }
        pattern.Emplace(stance.seat);
        pattern.Emplace(luggage);
        pattern.Emplace(bagRotation.RotateVector(X));
        pattern.Emplace(bagRotation.RotateVector(Y));
        pattern.Emplace(hatAt);
        pattern.Emplace(hatRotation.RotateVector(X));
        pattern.Emplace(hatRotation.RotateVector(Y));
    }
    int skirtStart = g.p.Num();
    skirt.tailor(g, measureLayers);
    DrapeShell shell(TArrayView<const V>(g.p.GetData() + skirtStart, g.p.Num() - skirtStart),
                     rootTransform.InverseTransformPosition(base * 100.) * .01,
                     rootTransform.InverseTransformVectorNoScale(normal));

    if (terrainPatch.active)
        shell.floorPatch = terrainPatch;
    shell.shoulder = rider.shoulder[0];
    shell.elbow = rider.elbowAt[0];
    if (door.orders.active && door.pip.ready)
    {
        auto local = [&](V q) { return rootTransform.InverseTransformPosition(100. * q) * .01; };
        shell.companion = {local(door.pip.earsAt), local(door.pip.chestAt), local(door.pip.rumpAt)};
        for (int i = 0; i < 4; ++i)
            shell.companion.paws[i] = local(door.pip.pawsAt[i]);
    }
    shell.spar = shaft.GetLocation() * .01;
    shell.facing = shaft.GetRotation();
    shell.lining = {hatAt,         hatRotation,  hatShape.curl,  hatShape.scallop,
                    hatShape.wave, hatShape.tip, hatShape.crease};
    for (int i = 0; i < 2; ++i)
    {
        const auto &boot = stance.side[i];
        shell.legs[i] = {hips[i], boot.knee, boot.ankle, boot.ankle + boot.shoe.RotateVector(V(.132, 0., -.067))};
        const auto &loop = harness[i];
        shell.leather[i] = {loop.center[36], loop.center[39], loop.center[42],
                            loop.center[2],  loop.center[6],  loop.center[10]};
        V at = rider.wristAt[i];
        const auto &limb = rider.limb[i];
        V knuckle = rider.rest(limb.digit[2][0]) - rider.rest(limb.wrist);
        V axis = rider.joints[limb.wrist].turn.RotateVector(knuckle.GetSafeNormal());
        // During a sprint her fingers curl as the wrist swings
        // through the loose end of the scarf. Follow the actual tip.
        const double fist = door.mode == Travel::Walking ? smooth(1.64, 3.62, door.walk) : .0;
        V fingers = at + .169 * axis;
        if (fist > .0)
            fingers = FMath::Lerp(fingers, rider.fingertip(i, 2), fist);
        shell.gloves[i] = {at,
                           at + .098 * axis,
                           fingers,
                           stance.side[i].palmUp,
                           rider.fingertip(i, 0),
                           rider.fingertip(i, 4),
                           stance.side[i].brace};
    }
    // The rolled knot sits on the right side of the high collar.
    ScarfFit fit{hip,
                 rider.shoulder[1],
                 rider.elbowAt[1],
                 luggage,
                 spine,
                 bagRotation,
                 chest({-.082, .092, .496}),
                 rider.headAt,
                 gaze,
                 rider.wristAt[1],
                 shell,
                 door.rolling()};
    // Her chin comes forward while her curls trail over the collar.
    // Let the knot slide along the shoulder seam until the double fold
    // clears the moving nape. Projecting each layer independently here
    // would squeeze them onto the same surface at a deep lean.
    const V seam = spine.RotateVector(V(-.024, .974, -.149).GetSafeNormal());
    const V cap(.179, .203, .194);
    const V start = (gaze.UnrotateVector(fit.tie - fit.skull) - V(.005, .011, .107)) / cap;
    const V sweep = gaze.UnrotateVector(seam) / cap;
    const double b = sweep | start;
    const double disc = b * b + sweep.SizeSquared() * (1. - start.SizeSquared());
    const double slideKnot = FMath::Clamp((sqrt(FMath::Max(.0, disc)) - b) / sweep.SizeSquared(), .0, .087);
    const V knotShift = seam * slideKnot;
    fit.tie += knotShift;
    // Keep the underside of the sewn tail above the puffed sleeve
    // when the clavicle comes up to brace against a fall.
    if (door.mode == Travel::Tumble || door.mode == Travel::Rise)
    {
        double contact = (door.mode == Travel::Tumble) ? smooth(.0, .159, door.age)
                                                       : smooth(.99, .67, door.age / door.rag.rise.duration);
        fit.tie += spine.RotateVector(V(-.006, .006, .024)) * contact;
        // When a raised sleeve goes behind the ear, let the sewn knot
        // slip around the back of the neck. Moving both roots with the
        // brooch keeps them together under the pressure of the arm.
        const V sleeve = fit.elbow - fit.shoulder;
        const double u = sat(((fit.tie - fit.shoulder) | sleeve) / FMath::Max(.0001, sleeve.SizeSquared()));
        const double separation = V::Dist(fit.tie, fit.shoulder + sleeve * u);
        const V local = spine.UnrotateVector(sleeve);
        const double wrap = contact * smooth(.104, .034, separation) * smooth(.062, .145, local.Z) *
                            smooth(.016, -.057, local.X);
        fit.tie += spine.RotateVector(V(-.041, -.042, .007)) * wrap;
        // A vertical upper arm compresses the brooch against the ear,
        // even when the elbow hasn't swung behind the head.
        const double high = smooth(.148, .203, local.Z) * smooth(.072, -.012, local.X) *
                            smooth(.139, .073, separation) * contact;
        fit.tie += spine.RotateVector(V(-.015, -.012, .002)) * high;
        // A tucked elbow can travel behind the head. Route the sewn
        // roots to the inside of the wrist together, past its cuff.
        const V cuff = FMath::ClosestPointOnSegment(fit.tie, fit.elbow, fit.wrist);
        const double pinch = contact * smooth(-.132, -.184, local.X) *
                             smooth(.162, .077, V::Dist(fit.tie, cuff));
        fit.tie += spine.RotateVector(V(-.024, -.048, .002)) * pinch;
    }
    if (!door.separate && (door.mode == Travel::Leap || door.mode == Travel::Runout))
    {
        // The landing arm sweeps back through the roots of the silk.
        const double open = door.mode == Travel::Leap ? smooth(.62, .98, door.age / FMath::Max(.1, door.airTime))
                                                        : smooth(.29, .12, door.age);
        fit.tie += spine.RotateVector(V(-.014, -.016, .026)) * open;
    }
    if (door.mode == Travel::Walking && door.brushing > .0)
    {
        const double clearingKnot = stance.performance * smooth(.0, .44, door.brushing);
        fit.tie += spine.RotateVector(V(-.013, .004, .027)) * clearingKnot;
    }
    if (stretch > .0)
        fit.tie += spine.RotateVector(V(-.016, .003, .026)) * smooth(.0, .419, stretch);
    // The collar settles differently against a walking shoulder.
    // The first row belongs to the knot, so lift the whole seam
    // with the strap instead of trying to free individual stitches.
    if (door.upright())
        fit.tie += spine.RotateVector(Z) * (.009 * smooth(.192, .952, door.walk) * smooth(2.31, 1.62, door.walk));
    if (door.mode == Travel::Walking && door.walk > 1.62)
    {
        // As her arm drives back, the cap of the puffed sleeve rises
        // under the brooch. Move both silk layers with that shoulder.
        const V sleeve = FMath::ClosestPointOnSegment(fit.tie, fit.shoulder, fit.elbow);
        const double seamLift = smooth(1.62, 2.31, door.walk) * smooth(.089, .06, V::Dist(fit.tie, sleeve));
        fit.tie += spine.RotateVector(V(-.006, .002, .015)) * seamLift;
    }
    // The knot sits on a moving collar. The filmed leap raises the
    // shoulder under it well before both feet leave the saddle. Move
    // both bound edges together as soon as the sleeve takes their load.
    if (door.flying() && door.collision.weight > .0)
    {
        const double press = smooth(.394, .866, door.collision.weight);
        fit.tie += spine.RotateVector(V(-.013, -.006, .019)) * press;
    }
    if (door.mode == Travel::Leap || door.mode == Travel::Runout ||
        (door.mode == Travel::Tumble && door.age < .3) ||
        (door.mode == Travel::Walking && door.dismounts && door.age < .931))
    {
        const V closest = FMath::ClosestPointOnSegment(fit.tie, fit.shoulder, fit.elbow);
        const double pressureAtKnot = smooth(.099, .052, V::Dist(fit.tie, closest));
        const double relax = door.mode == Travel::Tumble ? smooth(.3, .092, door.age)
                             : door.mode == Travel::Walking ? smooth(.931, .625, door.age)
                                                             : 1.;
        fit.tie += spine.RotateVector(V(-.015, -.005, .031)) * (pressureAtKnot * relax);
    }
    V gravity = rootTransform.InverseTransformVectorNoScale(-Z);
    V sideWind = coatWind;
    if (door.upright() || door.rolling() > .0)
        sideWind -= rootTransform.InverseTransformVectorNoScale(velocity).GetClampedToMaxSize(4.8);
    double pressure = .743 * windLoad + .257 * fast;
    bool panels = scarf.solve(fit, gravity, sideWind, dt, pressure, turnLag, clock, scarfLift, !continuous,
                              !proof.IsEmpty());
    V pull = panels ? (.5 * (scarf.at(0, .064, 0.) + scarf.at(1, .054, 0.)) - fit.tie).GetSafeNormal(1.e-10, -X)
                    : fit.guide(.053, .0, pressure);
    neckerchief(g, hip, spine, gaze, fit.tie, pull);
    constexpr int rows = SilkTrim::Rows, columns = SilkTrim::Columns;
    SilkTrim::Surface tails[2];
    for (int ribbon = 0; ribbon < 2; ribbon++)
    {
        double sign = ribbon ? 1. : -1.;
        auto &chain = streamers[ribbon];
        if (!panels)
            chain.solve(fit, gravity, ribbon ? 1.156 : .862, dt, pressure, turnLag, sign, clock, scarfLift,
                        sideWind);
        // Parallel transport the hem. Reprojecting a fixed 'up' direction
        // at each row used to flip the entire ribbon through a half turn
        // when a loose end hung nearly vertically.
        auto &weave = tails[ribbon];
        V last = spine.RotateVector(Y), across = spine.RotateVector(-X);
        for (int j = 0; j <= rows; ++j)
        {
            double t = double(j) / rows;
            if (panels)
            {
                for (int k = 0; k <= columns; ++k)
                {
                    double a = 2. * k / columns - 1.;
                    double f = SilkTrim::notch(t, a);
                    V point = scarf.at(ribbon, f, a);
                    weave[j][k] = j == 0 ? point : fit.outside(point, .0042 * smooth(.0, .12, t));
                }
                continue;
            }
            V axis = (chain.at(t + .003) - chain.at(t - .003)).GetSafeNormal(1.e-14, last);
            across = FQuat::FindBetweenNormals(last, axis).RotateVector(across);
            across = (across - axis * (axis | across)).GetSafeNormal(1.e-12, Z);
            last = axis;
            double phase = clock * (3.147 + 3.11 * fast) - t * 7.21 + sign * 1.31;
            double twistAngle =
                .227 * sign +
                smooth(.038, .474, t) * (.314 * sign + (.292 + .363 * fast) * sin(phase) + .43 * turnLag);
            V stroke = FQuat(axis, twistAngle).RotateVector(across);
            V fold = axis ^ stroke;
            double width = (.013 + .026 * smooth(.0, .15, t) + .004 * sin(UE_PI * t)) * (1. - .264 * t * t);
            for (int k = 0; k <= columns; ++k)
            {
                double a = 2. * k / columns - 1.;
                double f = t * (1. - .048 * smooth(.84, 1., t) * (1. - fabs(a)));
                V point = chain.at(f) + stroke * (width * a) + fold * (.158 * width * (1. - a * a));
                weave[j][k] = fit.outside(point, .0054);
            }
        }
        if (panels)
        {
            // The satchel can push the middle of a rib farther than
            // either edge. In a grazing contact this reverses the last
            // millimetre of weft even if the three solver nodes remain
            // ordered. Redistribute only that collapsed row, retaining
            // the convex outline and the notch at the free end.
            for (int j = 1; j <= rows; ++j)
            {
                V span = weave[j][columns] - weave[j][0];
                double limit = span.SizeSquared() / columns;
                double narrow = limit;
                for (int k = 1; k <= columns; ++k)
                    narrow = FMath::Min(narrow, span | (weave[j][k] - weave[j][k - 1]));
                if (narrow >= .381 * limit || limit < 1.e-11)
                    continue;
                const double amount = smooth(.381, .041, narrow / limit);
                const double distance = .0042 * smooth(.0, .12, double(j) / rows);
                for (int k = 1; k < columns; ++k)
                {
                    V chord = weave[j][0] + span * (double(k) / columns);
                    weave[j][k] = fit.outside(FMath::Lerp(weave[j][k], chord, amount), distance);
                }
            }
            SilkTrim::facing(ribbon, weave, fit);
            clearWaist(weave, fit, stance, pivot);
        }
    }
    if (panels)
    {
        // A free tail can be blown over the leading shoulder
        // while she reaches for the returning brim.
        if (fit.rolling <= .0 &&
            (door.mode == Travel::Leap || door.mode == Travel::Runout || door.mode == Travel::Rise))
            for (auto &tail : tails)
                bridgeFold(tail, fit, V::ZeroVector, harness[1]);
        SilkTrim::separate(tails, fit);
        if (fit.rolling > .0)
        {
            const V middle = rider.fingertip(1, 2);
            for (auto &tail : tails)
                bridgeFold(tail, fit, middle, harness[1]);
            SilkTrim::unfold(tails, fit);
            // The curled fingertips and the rounded rear of the
            // shoulder can catch a free corner after the scarf has
            // been laid against the ground. Use the visible joints
            // for the last row of contact.
            V tips[2][4];
            for (int i = 0; i < 2; ++i)
                for (int finger = 1; finger <= 4; ++finger)
                    tips[i][finger - 1] = rider.fingertip(i, finger);
            for (auto &tail : tails)
                for (int j = SilkTrim::Rows - 17; j <= SilkTrim::Rows; ++j)
                    for (V &point : tail[j])
                    {
                        V shove = V::ZeroVector;
                        auto clear = [&](V at, double radius) {
                            const V gap = point - at;
                            if (gap.SizeSquared() < radius * radius)
                            {
                                const V move = gap.GetSafeNormal() * (radius - gap.Size());
                                if (move.SizeSquared() > shove.SizeSquared())
                                    shove = move;
                            }
                        };
                        for (int i = 0; i < 2; ++i)
                        {
                            const double sign = i ? 1. : -1.;
                            clear(rider.shoulder[i] + spine.RotateVector(V(-.062, -.057 * sign, -.009)), .068);
                            if (V::DistSquared(point, rider.wristAt[i]) < .063)
                            {
                                clear(shell.gloves[i].palm, .051);
                                for (const V &tip : tips[i])
                                    clear(tip, .0415);
                            }
                        }
                        point += shove * (smooth(SilkTrim::Rows - 17., SilkTrim::Rows - 12., j) * fit.rolling);
                    }
        }

        // When the returning hand reaches forward the right sleeve
        // closes the gap over the chest strap. A tip blown over the
        // shoulder can be trapped in that crease. Slip it forwards.
        if (hatTime > .0 && hatTime < Doorstep::FinishHat)
        {
            const double arm = smooth(.19, .536, hatTime) * smooth(1.193, .901, hatTime);
            const V front = spine.RotateVector(X);
            for (auto &tail : tails)
                for (int j = 28; j <= SilkTrim::Rows; ++j)
                    for (V &point : tail[j])
                    {
                        const V seamAt = FMath::ClosestPointOnSegment(point, fit.shoulder, fit.elbow);
                        const V delta = point - seamAt;
                        const double puff = smooth(.017, .008, delta.SizeSquared()) *
                                            smooth(.0, .044, delta | front);
                        double gap = puff * FMath::Clamp(.099 - (delta | front), .0, .048);
                        const auto &tab = harness[1];
                        if (V::DistSquared(point, tab.center[26]) < .01)
                            for (int n = 23; n <= 30; ++n)
                            {
                                const V off = point - tab.center[n];
                                const double height = off | front;
                                const double overlap = smooth(.0027, .00038, off.SizeSquared() - height * height);
                                gap = FMath::Max(gap, (.017 - height) * overlap * smooth(-.03, -.009, height));
                            }
                        gap *= arm;
                        if (gap > .0)
                            point = fit.outside(point + gap * front, .0031);
                    }
        }
        const bool thrown = fit.rolling > .0 || (door.mode == Travel::Leap && door.separate);
        if (thrown || door.mode == Travel::Rise)
            for (auto &tail : tails)
                SilkTrim::relaxFolds(tail, fit, thrown);
        // As she pushes up off the slope the ribbon can straddle
        // the rear buckle. Support the width of a stitch on both
        // sides of the leather, even if both ends clear its edges.
        if (door.mode == Travel::Rise || fit.rolling > .0)
            for (const auto &strap : harness)
                for (auto &tail : tails)
                    for (int j = 9; j <= SilkTrim::Rows; ++j)
                    {
                        if (V::DistSquared(tail[j][3], strap.center[3]) > .035)
                            continue;
                        for (auto &point : tail[j])
                        {
                            double nearest = .056 * .056;
                            V peel = V::ZeroVector;
                            for (int n = 0; n < 6; ++n)
                            {
                                const V gap = point - FMath::ClosestPointOnSegment(
                                                          point, strap.center[n], strap.center[n + 1]);
                                if (gap.SizeSquared() >= nearest)
                                    continue;
                                nearest = gap.SizeSquared();
                                const V out = strap.normal[n];
                                const double h = gap | out;
                                const double spread = (gap - out * h).Size();
                                const double pad = smooth(.041, .025, spread) * smooth(-.019, -.008, h);
                                peel = out * (FMath::Max(.0, .009 - h) * pad);
                            }
                            point += peel;
                        }
                    }
        // A long edge at the swallowtail can straddle the lower
        // strap even when both end points have cleared the leather.
        // Keep the very corner on the same side as its adjacent row.
        if (door.mode == Travel::Rise || fit.rolling > .0)
            for (auto &tail : tails)
                for (const auto &strap : harness)
                    for (int k : {0, SilkTrim::Columns})
                    {
                        V &tip = tail[SilkTrim::Rows][k];
                        const V from = tail[SilkTrim::Rows - 1][k];
                        if (V::DistSquared(tip, strap.center[38]) > .023)
                            continue;
                        for (int j = 34; j <= 41; ++j)
                        {
                            const V plane = strap.normal[j];
                            const double startGap = (from - strap.center[j]) | plane;
                            const double tipGap = (tip - strap.center[j]) | plane;
                            if (startGap * tipGap >= .0 || fabs(tipGap) > .041)
                                continue;
                            const V crossing = FMath::Lerp(from, tip, startGap / (startGap - tipGap));
                            const V closest = FMath::ClosestPointOnSegment(crossing, strap.center[j], strap.center[j + 1]);
                            const double press = smooth(.023, .016, V::Dist(closest, crossing));
                            tip += plane * ((.005 * FMath::Sign(startGap) - tipGap) * press);
                        }
                    }
        // A crease releasing under the arm can leave the ribbons
        // resting on opposite sides of the same fold. Recheck their
        // seam after the last buckle and sleeve adjustments.
        if (thrown)
            for (int pass = 0; pass < 3 && SilkTrim::unfold(tails, fit); ++pass)
                for (auto &tail : tails)
                    SilkTrim::relaxFolds(tail, fit, true);
        SilkTrim::steadyBinding(*scarf.panel, tails, thrown);
        // As the crown settles back on the curls, two parts of a
        // twisted ribbon can be pressed against the same underside.
        // Let the free edge fall a little before the bound edge. This
        // gives the fold depth without lifting silk through the brim.
        if (door.mode == Travel::Rise && door.wearHat() > .736)
        {
            const V down = hatRotation.RotateVector(-Z) *
                           (smooth(.736, .927, door.wearHat()) * smooth(.0, .063, Doorstep::FinishHat - door.summonTime()));
            for (auto &tail : tails)
                for (int j = 8; j <= SilkTrim::Rows; ++j)
                    for (int k = 1; k <= SilkTrim::Columns; ++k)
                    {
                        V &point = tail[j][k];
                        const V local = hatRotation.UnrotateVector(point - hatAt);
                        double caught = smooth(.04, .081, local.Z) * smooth(.135, .108, local.Z) *
                                        smooth(.253, .185, local.Size2D());
                        point += down * (.007 * caught * k / SilkTrim::Columns);
                    }
        }
    }
    for (int ribbon = 0; ribbon < 2; ++ribbon)
    {
        const auto &weave = tails[ribbon];
        static const bool inspectCloth = FParse::Param(FCommandLine::Get(), TEXT("SilkProbe"));
        if ((inspectCloth || layerTest) && !proof.IsEmpty())
            for (const auto &row : weave)
                for (V vertex : row)
                    scarf.triangles.Emplace(vertex);
        for (int j = 0; j <= rows; ++j)
            for (int k = 0; k <= columns; ++k)
            {
                double a = 2. * k / columns - 1., t = double(j) / rows;
                V dr = weave[FMath::Min(rows, j + 1)][k] - weave[FMath::Max(0, j - 1)][k];
                V dw = weave[j][FMath::Min(columns, k + 1)] - weave[j][FMath::Max(0, k - 1)];
                V n = (dr ^ dw).GetSafeNormal(1.e-16, Z);
                C col = j == rows - 2 || k == 0 || k == columns ? felt(0xf2ae59)
                        : j == rows - 3 || j == rows - 1 ? felt(0x891120)
                                                         : blend(poppy(), felt(0xd9321b), .53 + .36 * cos(3 * a));
                int m = g.tex(weave[j][k], col, n, UV(.413 * (a + 1.), 3. + t * (ribbon ? 6.69 : 4.99)));
                if (j && k)
                    g.quad(m - columns - 2, m - 1, m, m - columns - 1);
            }
    }
    for (const auto &loop : harness)
        loop.finish(g);
    if (measureLayers && measureActor())
        recordPose(*this, g, skirtStart, shaft);
    if (simulationOnly)
        return;
    sew(g, silk, continuous, seamXY, seamZ);
    silk->SetWorldTransform(rootTransform);
}
