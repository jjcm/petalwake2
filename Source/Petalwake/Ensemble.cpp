#include "Ensemble.h"
#include "Blocking.h"
#include "Applause.h"
#include "Livery.h"
#include "DressForms.h"
#include "Components/PoseableMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/GameModeBase.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Valley.h"

using namespace Spring;

double Expression::eyelids(double seconds)
{
    // A fast downstroke, brief closed interval and softer release.
    // The two intervals in a cycle have different lengths.
    const double phase = FMath::Fmod(seconds + .964, 7.167);
    auto close = [](double elapsed) { return smooth(.0, .071, elapsed) * smooth(.235, .109, elapsed); };
    return close(phase - 2.743) + close(phase - 5.625);
}

void Figure::react(const Expression &face)
{
    // Most of the time only bone poses change. Avoid sending identical
    // parameters across to the render thread.
    if (portrait && (fabs(face.blink - expression.blink) > .0002 || fabs(face.jaw - expression.jaw) > .0002 ||
                     (face.jaw > .005 && fabs(face.smile - expression.smile) > .002)))
        portrait->SetVectorParameterValue(TEXT("Feeling"), C(face.blink, face.jaw, face.smile));
    expression = face;
}

int Figure::bone(FName name) const
{
    if (const int *found = index.Find(name))
        return *found;
    UE_LOG(LogTemp, Fatal, TEXT("Missing character joint %s on %s"), *name.ToString(), *skin->GetName());
    return 0;
}

void Figure::load(FValley &valley, const TCHAR *name, bool person)
{
    const FString path = FString::Printf(TEXT("/Game/Ensemble/%s.%s"), name, name);
    auto *asset = LoadObject<USkeletalMesh>(nullptr, *path);
    if (!asset || !asset->GetSkeleton())
        UE_LOG(LogTemp, Fatal, TEXT("Missing character or skeleton %s"), name);
    skin = valley.comp<UPoseableMeshComponent>();
    skin->SetSkinnedAssetAndUpdate(asset);
    // The valley supplies local poses from the game mode tick. Publish
    // them once, afterwards, in the skinned component's own tick. A
    // second refresh flips both bone buffers to the same pose, so the
    // renderer sees a stationary face even in the middle of a bow.
    skin->AddTickPrerequisiteActor(valley.world->GetAuthGameMode());
    portrait = skin->CreateDynamicMaterialInstance(0);
    skin->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    skin->SetCanEverAffectNavigation(false);
    skin->SetCastShadow(true);
    skin->SetBoundsScale(2.42f);
    if (FCString::Strcmp(name, TEXT("Lark")) != 0)
        skin->SetCullDistance(26500.f);
    const auto &skeleton = asset->GetRefSkeleton();
    const auto &bind = skeleton.GetRefBonePose();
    joints.SetNum(bind.Num());
    component.SetNum(bind.Num());
    for (int i = 0; i < bind.Num(); ++i)
    {
        auto &b = joints[i];
        index.Add(skeleton.GetBoneName(i), i);
        b.parent = skeleton.GetParentIndex(i);
        component[i] = b.parent < 0 ? bind[i] : bind[i] * component[b.parent];
        b.rest = component[i].GetLocation() * .01;
        b.frame = component[i].GetRotation();
    }
    if (person)
    {
        // A DCC can encode the FBX front as +X or -X. Measure it from
        // the bind pose, without including each actor's turned-out toes.
        V direction = rest(bone(TEXT("headfront"))) - rest(bone(TEXT("Head")));
        FQuat facing(Z, -atan2(direction.Y, direction.X));
        for (Joint &b : joints)
        {
            b.rest = facing.RotateVector(b.rest);
            b.frame = facing * b.frame;
        }
        UE_LOG(LogTemp, Display, TEXT("Actor %s with %d joints. Right hand %s, pelvis %s"), name, bind.Num(),
               *rest(bone(TEXT("RightHand"))).ToString(), *rest(bone(TEXT("Hips"))).ToString());
    }
}

void Figure::show(bool visible)
{
    if (skin && skin->IsVisible() != visible)
        skin->SetVisibility(visible);
}

void Figure::begin()
{
    for (auto &b : joints)
        b.oriented = b.pivot = false;
}

void Figure::spin(int i, FQuat delta)
{
    auto &b = joints[i];
    b.oriented = true;
    b.turn = delta;
}

void Figure::set(int i, V location, FQuat delta)
{
    spin(i, delta);
    joints[i].at = location;
    joints[i].pivot = true;
}

// Let contact checks see the same moving surface as the renderer,
// including bones whose turn or pivot is inherited from a parent.
void Figure::inherit()
{
    for (int i = 0; i < joints.Num(); ++i)
    {
        auto &b = joints[i];
        if (b.parent >= 0)
        {
            const auto &parent = joints[b.parent];
            if (!b.pivot)
                b.at = parent.at + parent.turn.RotateVector(b.rest - parent.rest);
            if (!b.oriented)
                b.turn = parent.turn;
        }
        else
        {
            if (!b.pivot)
                b.at = b.rest;
            if (!b.oriented)
                b.turn = FQuat::Identity;
        }
    }
}

void Figure::pose(const FTransform &frame)
{
    // Resolve every local transform before a single skin refresh.
    inherit();
    skin->SetWorldTransform(frame);
    for (int i = 0; i < joints.Num(); ++i)
    {
        const auto &b = joints[i];
        component[i] = FTransform((b.turn * b.frame).GetNormalized(), b.at * 100.);
        skin->BoneSpaceTransforms[i] =
            b.parent < 0 ? component[i] : component[i].GetRelativeTransform(component[b.parent]);
    }
    skin->MarkRefreshTransformDirty();
}

void PlayerRig::cast(FValley &valley, const TCHAR *name)
{
    load(valley, name, true);
    centre = bone(TEXT("Hips"));
    spine[0] = bone(TEXT("Spine"));
    spine[1] = bone(TEXT("Spine1"));
    spine[2] = bone(TEXT("Spine2"));
    neck = bone(TEXT("Neck"));
    skull = bone(TEXT("Head"));
    lip = bone(TEXT("LowerLip"));
    arch[0] = bone(TEXT("BrowA"));
    arch[1] = bone(TEXT("BrowB"));
    cheek[0] = bone(TEXT("CornerA"));
    cheek[1] = bone(TEXT("CornerB"));
    static const TCHAR *digits[] = {TEXT("Thumb"), TEXT("Index"), TEXT("Middle"), TEXT("Ring"), TEXT("Pinky")};
    for (int i = 0; i < 2; ++i)
    {
        FString prefix = i ? TEXT("Right") : TEXT("Left");
        auto find = [&](const TCHAR *key) { return bone(FName(*(prefix + key))); };
        auto &l = limb[i];
        l.hip = find(TEXT("UpLeg"));
        l.knee = find(TEXT("Leg"));
        l.ankle = find(TEXT("Foot"));
        l.toe = find(TEXT("ToeBase"));
        l.clavicle = find(TEXT("Shoulder"));
        l.arm = find(TEXT("Arm"));
        l.elbow = find(TEXT("ForeArm"));
        l.wrist = find(TEXT("Hand"));
        l.upper = V::Dist(rest(l.arm), rest(l.elbow));
        l.lower = V::Dist(rest(l.elbow), rest(l.wrist));
        for (int d = 0; d < 5; ++d)
            for (int k = 0; k < 4; ++k)
            {
                FName joint(*FString::Printf(TEXT("%sHand%s%d"), *prefix, digits[d], k + 1));
                const int *found = index.Find(joint);
                l.digit[d][k] = found ? *found : -1;
            }
    }
    saddle = (rest(limb[0].hip) + rest(limb[1].hip)) * .5;
}

namespace
{
FQuat aim(V bone, V direction)
{
    return FQuat::FindBetweenNormals(bone.GetSafeNormal(1.e-12, -Z), direction.GetSafeNormal(1.e-12, -Z));
}
// Measure each swing in the moving frame of the proximal joint. A
// shortest arc from a fixed world axis loses the twist of the torso
// and can spin an entire sleeve when the rider rolls upside down.
FQuat swing(FQuat joint, V bone, V direction)
{
    return joint * aim(bone, joint.UnrotateVector(direction));
}
} // namespace

void PlayerRig::hand(const Chain &l, const Posture::Side &target, double sign, V direction)
{
    int middle = l.digit[2][0];
    V axis = middle < 0 ? rest(l.wrist) - rest(l.elbow) : rest(middle) - rest(l.wrist);
    V fingers = target.fingers.GetSafeNormal(1.e-10, direction);
    FQuat turn = swing(joints[l.elbow].turn, axis, fingers);
    if (target.performance > .0)
        turn = FQuat::Slerp(turn, target.handTurn, target.performance);
    if (target.grip > .001 || target.offer > .001 || target.brace > .001)
    {
        // Rotate the row of knuckles along the shaft before curling
        // individual joints. The thumb stays on the opposite side.
        V knuckles = l.digit[1][0] >= 0 && l.digit[4][0] >= 0 ? rest(l.digit[1][0]) - rest(l.digit[4][0]) : X;
        V across = turn.RotateVector(knuckles);
        V a = (across - fingers * (across | fingers)).GetSafeNormal(1.e-10, X);
        // Keep the index forward, even when opening a cupped palm.
        // A parcel has its own support plane.
        const bool serving = target.offer > target.grip;
        V along = serving ? sign * (Z ^ fingers) : target.gripFrame.RotateVector(X);
        double strength = serving ? target.offer : target.grip;
        // Turn the palm towards the ground to take the weight
        // of a fall, thumb inwards and the knuckles level.
        if (target.brace > strength)
        {
            along = -sign * (target.palmUp ^ fingers);
            strength = target.brace;
        }
        V b = (along - fingers * (along | fingers)).GetSafeNormal(1.e-10, a);
        double roll = atan2((a ^ b) | fingers, a | b);
        turn = FQuat(fingers, strength * roll) * turn;
    }
    // Open the fingers before turning the wrist away from the leather.
    // Blend in palm space so each joint follows the same wrist arc
    // through the salute even when the arm is twisting.
    const auto &grasp = Livery::Gloves[sign > .0];
    const double hold = smooth(.278, .911, target.grip);
    const double close = smooth(.417, .999, target.grip);
    const double relaxed = target.curl * (1. - smooth(.0, .452, target.grip));
    if (hold > .0)
        turn = FQuat::Slerp(turn, target.gripFrame * grasp.joint[0], hold);
    if (target.salute > .0)
    {
        // Unroll around the handle first. A shortest arc between the two
        // palm normals can flip at the half turn as the elbow rises.
        const V tangent = target.gripFrame.RotateVector(X);
        const double lift = smooth(.097, .836, target.salute);
        turn = FQuat(tangent, -sign * 2.061 * lift) * target.gripFrame * grasp.joint[0];
        if (target.salute > .34)
        {
            const V up = turn.RotateVector(axis.GetSafeNormal());
            const FQuat look = FQuat::FindBetweenNormals(up, fingers);
            turn = FQuat::Slerp(FQuat::Identity, look, smooth(.34, .91, target.salute)) * turn;
            turn = FQuat(fingers, -sign * .348 * smooth(.4, .9, target.salute)) * turn;
        }
    }
    // When a tumbling arm passes through the pole of its aim, two
    // equivalent solutions can be nearly a half-turn apart. Bound
    // the angular speed of a free hand, easing out at grasp contact.
    if (target.handStep > .0 && hold < 1.)
    {
        FQuat previous = joints[l.wrist].turn;
        if (target.brace > .0)
        {
            // First transport the hand onto the support plane. The
            // remaining rotation is a turn *on* that plane. Limiting
            // both together could drive the fingers into the ground.
            const V normal = target.palmUp;
            V carried = previous.RotateVector(turn.UnrotateVector(normal));
            FQuat level = FQuat::FindBetweenNormals(carried, normal);
            // Avoid snapping to the ground normal if the first fast
            // collision occurs between display frames.
            double area = smooth(.0, .87, target.brace);
            double bend = level.GetAngle();
            if (bend > 1.e-5)
                area = FMath::Min(area, 12.6 * target.handStep / bend);
            previous = FQuat::Slerp(previous, level * previous, area);
        }
        double angle = previous.AngularDistance(turn);
        double limit = 19.1 * target.handStep + UE_PI * smooth(.734, 1., hold);
        if (angle > limit)
            turn = FQuat::Slerp(previous, turn, limit / angle);
        // The wrist turns on the supporting plane. Its rate limit
        // cannot leave the leading fingertips below that plane.
        if (target.brace > .384 && hold < .01)
        {
            const V ray = turn.RotateVector(axis.GetSafeNormal());
            const V normal = target.palmUp;
            const double down = ray | normal;
            const double low = -.127 - .873 * smooth(.912, .384, target.brace);
            if (down < low)
            {
                const V tangent = (ray - normal * down).GetSafeNormal(1.e-9, fingers);
                const V open = normal * low + tangent * sqrt(FMath::Max(.0, 1. - low * low));
                turn = aim(ray, open) * turn;
            }
        }
    }
    // Let the forearm supinate with the hand so the glove seam
    // never has to absorb all of the roll at the base of the palm.
    // Distribute just the twist. The elbow, wrist and every fingertip
    // stay on their solved trajectories.
    const double roll =
        FMath::Max(smooth(.398, .937, target.grip), target.salute > .0 ? smooth(.739, .077, target.salute) : .0);
    if (roll > .0)
    {
        FQuat forearm = joints[l.elbow].turn;
        V fore = (rest(l.wrist) - rest(l.elbow)).GetSafeNormal();
        const FQuat relative = forearm.Inverse() * turn;
        double along = relative.X * fore.X + relative.Y * fore.Y + relative.Z * fore.Z;
        const double twist = 2. * atan2(fabs(along), FMath::Max(.0001, fabs(relative.W)));
        // Keep the supinating branch continuous when the bend exceeds
        // a half-turn. Otherwise the entire sleeve can reverse in a frame.
        const double load = -sign * roll * FMath::Min(1.06, .584 * twist);
        spin(l.elbow, forearm * FQuat(fore, load));
        V upper = (rest(l.elbow) - rest(l.arm)).GetSafeNormal();
        spin(l.arm, joints[l.arm].turn * FQuat(upper, .22 * load));
    }
    spin(l.wrist, turn);
    if (relaxed < .001 && close <= .0 && target.articulation < .001)
        return;
    for (int d = 0; d < 5; ++d)
        for (int k = 0; k < 3; ++k)
        {
            int id = l.digit[d][k];
            if (id < 0)
                continue;
            // Keep the filmed wrist. Curl in palm space, with the
            // flexion of the last joint coupled to the middle one. The
            // little and ring fingers close first, then the index. The
            // thumb opposes the fingers about its own sloping axis.
            const double lag = .27 * (4 - d);
            // Blend periodic responses, never the two clocks. The
            // unwrapped stride and world time have different periods.
            auto pulse = [&](double frequency, double phase) {
                return FMath::Lerp(sin((target.fingerPhase - lag) * frequency + phase),
                                   sin((target.stridePhase - lag) * frequency + phase), target.performance);
            };
            double freedom = target.articulation * (1. - target.brace) * (1. - smooth(.0, .39, target.grip));
            // Film is evidence of the intended gesture. A support,
            // a grip or a gameplay point has priority over the film.
            double expressive = freedom * (1. - target.offer) * (1. - target.emphasis);
#if !UE_BUILD_SHIPPING
            static const bool raw = FParse::Param(FCommandLine::Get(), TEXT("NoOpticalHands"));
            if (raw)
                expressive = 0.;
#endif
            auto trace = [&](double natural, const V &data, double x, double low, double high) {
                // Cubic time interpolation can overshoot a zero on the
                // edge of an occlusion. Limit the result in angle space.
                if (data.Z <= .002 || expressive <= .0)
                    return natural;
                return FMath::Lerp(natural, FMath::Clamp(x / data.Z, low, high),
                                   expressive * FMath::Min(.78, data.Z));
            };
            const V &fanData = target.captured[5];
            const double spread = freedom * trace(target.spread, fanData, fanData.Y, .0, .98);
            static constexpr double extent[5] = {.48, .746, .996, 1.187, 1.261};
            static constexpr double fan[5] = {.0, -.105, -.022, .044, .137};
            static constexpr double bend[3] = {.756, 1.742, 2.298};
            const double recoil = .105 * pulse(1., .0) + .034 * pulse(2., -.711);
            double fold = FMath::Lerp(relaxed, extent[d] * (relaxed + recoil * freedom), freedom);
            if (d == 1)
                fold *= 1. - .91 * target.emphasis;
            if (d > 1)
                fold += target.emphasis * .235;
            fold = FMath::Clamp(fold, .0, .71);
            double angle = FMath::Lerp(d ? .45 + .873 * k : -.17 - .26 * k, bend[k], freedom);
            V curlAxis = -X;
            if (d && l.digit[1][0] >= 0 && l.digit[4][0] >= 0)
            {
                V row = rest(l.digit[4][0]) - rest(l.digit[1][0]);
                V along = axis.GetSafeNormal();
                curlAxis = FMath::Lerp(-X, (row - along * (along | row)).GetSafeNormal(1.e-9, -X), freedom)
                               .GetSafeNormal();
            }
            double separate = fan[d] * spread;
            if (!d && freedom > 0.)
            {
                curlAxis = FMath::Lerp(-X, V(.673, -.49 * sign, .552), freedom).GetSafeNormal();
                const double opening = .118 + .129 * pulse(1., -.484) - .268 * target.spread;
                separate = freedom * trace(opening, fanData, fanData.X, -.226, .219);
                angle *= .71;
            }
            const V &curve = target.captured[d];
            // The photographed middle and distal hinges are coupled
            // along each chain. Rotation is cumulative from the wrist.
            const double factor = k == 0 ? .0 : (k == 1 ? 1. : 1.57);
            const double bendAngle = trace(fold * angle, curve, curve.X + factor * curve.Y, .0,
                                           d ? .56 + .872 * factor : .37 + .37 * factor);
            FQuat lifted = turn * FQuat(Y, separate) * FQuat(curlAxis, sign * bendAngle);
            if (close > .0)
            {
                FQuat contact = turn * grasp.joint[0].Inverse() * grasp.joint[1 + d * 3 + k];
                // The four fingers uncurl down and away from the far
                // side. The thumb slides back on the near side.
                if (d && target.release > .0)
                    contact = FQuat(target.gripFrame.RotateVector(X), sign * target.release) * contact;
                lifted = FQuat::Slerp(lifted, contact, close);
            }
            spin(id, lifted);
        }
}

// Sample the same articulated phalanges even during a simulation
// without a skin refresh. The web and little finger are the two edges
// of the hand a loose scarf can catch when she puts her palm down.
V PlayerRig::fingertip(int i, int d) const
{
    const Chain &l = limb[i];
    V point = wristAt[i];
    int previous = l.wrist;
    FQuat turn = joints[previous].turn;
    for (int id : l.digit[d])
    {
        if (id < 0)
            break;
        point += turn.RotateVector(rest(id) - rest(previous));
        if (joints[id].oriented)
            turn = joints[id].turn;
        previous = id;
    }
    return point;
}

void PlayerRig::play(const Posture &p, const FTransform &world, bool draw)
{
    begin();
    auto base = [&](int i) { return p.seat + p.pelvis.RotateVector(rest(i) - saddle); };
    const V waist = base(centre);
    auto chestAt = [&](int i) { return chest(p, i); };
    set(centre, waist, p.pelvis);
    for (int k = 0; k < 2; ++k)
    {
        int id = spine[k];
        V rotated = waist + p.trunk.RotateVector(rest(id) - rest(centre));
        set(id, FMath::Lerp(rotated, base(id), p.performance),
            FQuat::Slerp(p.trunk, k ? p.abdomen : p.pelvis, p.performance));
    }
    set(spine[2], chestAt(spine[2]), p.trunk);
    FQuat look = FQuat::Slerp(FQuat::Slerp(p.trunk, p.head, .72), p.nape, p.performance);
    set(neck, chestAt(neck), look);
    headAt = chestAt(neck) + look.RotateVector(rest(skull) - rest(neck));
    set(skull, headAt, p.head);
    if (draw)
    {
        react(p.face);
        auto shift = [&](int joint, V offset) {
            set(joint, headAt + p.head.RotateVector(rest(joint) - rest(skull) + offset), p.head);
        };
        const auto &f = expression;
        shift(lip, V(.0013, .0, -.00857) * f.jaw + Z * (.0007 * f.smile));
        for (int i = 0; i < 2; ++i)
        {
            double side = i ? -1. : 1.;
            double lift = .00493 * f.brow + side * .0021 * f.lilt - .0018 * f.blink;
            shift(arch[i], Z * lift);
            shift(cheek[i], V(.0003, side * .00216, .00313) * f.smile - Z * (.0009 * f.jaw));
        }
    }
    gripError = 0.;
    for (int i = 0; i < 2; ++i)
    {
        const auto &l = limb[i];
        const auto &side = p.side[i];
        const double sign = i ? 1. : -1.;
        auto fitted = [&](FQuat parent, FQuat film, V boneAxis, V posed) {
            FQuat reference = side.performance > 0. ? FQuat::Slerp(parent, film, side.performance) : parent;
            return swing(reference, boneAxis, posed);
        };
        V upper = base(l.hip);
        FQuat thigh = fitted(p.pelvis, side.thighTurn, rest(l.knee) - rest(l.hip), side.knee - upper);
        set(l.hip, upper, thigh);
        set(l.knee, side.knee,
            fitted(thigh, side.shinTurn, rest(l.ankle) - rest(l.knee), side.ankle - side.knee));
        set(l.ankle, side.ankle, side.shoe);
        // Slide the collarbone a little before straightening the elbow.
        // The wrist can hold the same point throughout the lean and bank.
        V joint = chestAt(l.arm) + side.collar;
        V line = side.wrist - joint;
        V dir = line.GetSafeNormal(1.e-12, -Z);
        double reach = FMath::Clamp(line.Length(), fabs(l.upper - l.lower) + .008, l.upper + l.lower - .001);
        joint += dir * FMath::Clamp(line.Length() - reach, -.032, .075);
        V wrist = joint + dir * reach;
        gripError = FMath::Max(gripError, V::Dist(wrist, side.wrist) * side.grip);
        V pole = (side.pole - dir * (side.pole | dir)).GetSafeNormal(1.e-10, Y * sign);
        double along = (l.upper * l.upper - l.lower * l.lower + reach * reach) / (2. * reach);
        V elbow = joint + along * dir + pole * sqrt(FMath::Max(0., l.upper * l.upper - along * along));
        FQuat shoulderTurn = swing(p.trunk, rest(l.arm) - rest(l.clavicle), joint - chestAt(l.clavicle));
        FQuat upperArm = fitted(shoulderTurn, side.armTurn, rest(l.elbow) - rest(l.arm), elbow - joint);
        set(l.clavicle, chestAt(l.clavicle), shoulderTurn);
        set(l.arm, joint, upperArm);
        set(l.elbow, elbow, fitted(upperArm, side.elbowTurn, rest(l.wrist) - rest(l.elbow), wrist - elbow));
        hand(l, side, sign, (wrist - elbow).GetSafeNormal());
        shoulder[i] = joint;
        elbowAt[i] = elbow;
        wristAt[i] = wrist;
    }
    if (draw)
        pose(world);
}

void PlayerRig::plant(Posture &posture, int i) const
{
    // The ankle may have moved while planting or transitioning to the
    // mount. Solve the knee again, keeping each imported bone's length.
    const auto &leg = limb[i];
    auto &foot = posture.side[i];
    V hip = posture.seat + posture.pelvis.RotateVector(rest(leg.hip) - saddle);
    double thigh = V::Dist(rest(leg.knee), rest(leg.hip));
    double shin = V::Dist(rest(leg.ankle), rest(leg.knee));
    V line = foot.ankle - hip;
    double distance = FMath::Clamp(line.Size(), fabs(thigh - shin) + .012,
                                   thigh + shin - FMath::Lerp(.0017, .00018, foot.performance));
    V direction = line.GetSafeNormal(1.e-12, -Z);
    V pole = foot.knee - hip;
    if (foot.performance > .0)
    {
        // Transport the original bend plane with the line of the leg.
        // Projecting an old knee point onto a corrected ankle can flip
        // its sign when the knee is nearly straight.
        V upper = foot.thighTurn.RotateVector(rest(leg.knee) - rest(leg.hip));
        V original = upper + foot.shinTurn.RotateVector(rest(leg.ankle) - rest(leg.knee));
        V along = original.GetSafeNormal(1.e-10, -Z);
        V offset = upper - along * (along | upper);
        V transported = aim(original, direction).RotateVector(offset);
        transported += posture.pelvis.RotateVector(X) * (.023 * smooth(.05, .003, offset.Size()));
        pole = FMath::Lerp(pole - direction * (direction | pole), transported, foot.performance);
    }
    pole = (pole - direction * (pole | direction)).GetSafeNormal(1.e-12, X);
    double along = (thigh * thigh - shin * shin + distance * distance) / (2. * distance);
    foot.knee = hip + direction * along + pole * sqrt(FMath::Max(0., thigh * thigh - along * along));
    foot.ankle = hip + direction * distance;
}
void PlayerRig::neighbour(const FTransform &world, FQuat gaze, double t, const Conversation &beat)
{
    const auto &[actor, welcome, approach, thanks, receipt, speak, give, phrase, exchange, collected] = beat;
    using H = Acting::Human;
    using Take = Acting::Cue;
    static constexpr Take voices[] = {Take::BrionyDirections, Take::AnjaFalls,   Take::OrenStory,
                                      Take::NilsHorizon,      Take::RosaExplain, Take::KitSurprise,
                                      Take::TildaTalk};
    check(actor >= 0 && actor < int(UE_ARRAY_COUNT(voices)));
    auto cue = voices[actor];
    if (collected && actor == 4)
        cue = Take::RosaLetter;
    if (collected && actor == 6)
        cue = Take::TildaStory;

    // Let each person go back to work between arrivals. Keep the time
    // staggered, even when the player drops in on adjacent neighbours.
    Acting::Performance clip = Acting::idle(t * .82);
    const double greeting = smooth(.032, .29, approach) * smooth(4.07, 3.13, approach);
    // Crossfade directly from a wave if mail arrives halfway through.
    // A previous, completed delivery should never suppress a new greeting.
    const double wave = greeting * welcome * (smooth(.81, .39, receipt) + smooth(4.1, 5.3, receipt));
    static constexpr Take waiting[] = {Take::BrionyLook, Take::AnjaListen, Take::OrenStretch, Take::NilsBeard,
                                       Take::RosaApron,  Take::KitShelter, Take::TildaCount};
    static constexpr double period[] = {13.18, 16.43, 14.91, 18.13, 12.38, 11.07, 15.57};
    static constexpr double delays[] = {5.63, 1.87, 4.13, .365, 10.13, .0, 7.38};
    const double beatTime = FMath::Fmod(t + delays[actor], period[actor]);
    const double busyFrame = beatTime * 24.;
    const double business = smooth(0., .537, beatTime) * smooth(5.038, 4.056, beatTime) *
                            (smooth(5.97, 6.81, approach) + smooth(.25, .0, approach)) *
                            (smooth(4.93, 5.24, receipt) + smooth(.268, .0, receipt)) * (1. - speak) *
                            (1. - give);
    if (business > .0001)
        clip.blend(Acting::at<H>(waiting[actor], busyFrame), .96 * business);
    if (wave > .0001)
    {
        // Frame ranges are in each original 24 Hz performance. Keep
        // Briony's wave and each person's different time to notice us.
        static constexpr Take greetings[] = {Take::BrionyWelcome, Take::AnjaTour, Take::OrenCap,  Take::NilsHello,
                                             Take::RosaFlour,     Take::KitCheer, Take::TildaGlad};
        static constexpr double rate[] = {21.23, 26.68, 25.82, 26.61, 29.22, 25.14, 24.17};
        // Kit comes out of the cold when the courier first arrives. Save
        // his little victory for the letter. If we return later he waves.
        auto greetingTake = actor == 5 && !collected ? Take::KitShelter : greetings[actor];
        clip.blend(Acting::at<H>(greetingTake, approach * rate[actor]), wave);
    }
    // Maintain the last speaking pose as the other actor reaches in.
    // In particular there is no one-frame return to idle on a fast skip.
    double talk = speak * smooth(.0, .281, phrase) * smooth(5.78, 4.42, phrase);
    if (talk > .0001)
    {
        const double timing = actor == 6 ? .887 : (actor == 5 ? 1.074 : 1.);
        clip.blend(Acting::at<H>(cue, Acting::frameAt(cue, phrase * timing)), talk);
    }
    const double acknowledge = smooth(.0, .368, receipt) * smooth(3.45, 2.622, receipt) * (1. - talk);
    const double snowFrame = Applause::snowFrameAt(receipt);
    if (acknowledge > .0001)
    {
        static constexpr Take replies[] = {Take::BrionyThanks, Take::AnjaBravo, Take::OrenThanks,
                                           Take::NilsSignal,   Take::RosaDear,  Take::KitSnowsun,
                                           Take::TildaGlad};
        const Take answer = replies[actor];
        const double at = answer == Take::KitSnowsun ? snowFrame
                          : answer == Take::OrenThanks ? 11. + receipt * 25.1
                                                       : receipt * (answer == Take::AnjaBravo ? Applause::BravoRate : 29.82);
        clip.blend(Acting::at<H>(answer, at), acknowledge);
    }
    double passing = smooth(0., .174, exchange) * smooth(.93, .412, exchange);
    if (passing > .0001)
    {
        const auto parcel = actor == 0 ? Take::BrionyBasket : Take::TildaSeeds;
        const double frame = exchange < .25 ? FMath::Lerp(43., 69., smooth(-.05, .26, exchange))
                                            : FMath::Lerp(69., 102., smooth(.25, .999, exchange));
        clip.blend(Acting::at<H>(parcel, frame), passing);
    }
    Posture p;
    // Two short phrases with a breath between them. End the gesture
    // while a reader lingers over the text. The gaze still tracks Lark.
    double sentence = speak * smooth(.068, .253, phrase) * smooth(4.71, 4.163, phrase);
    double breath = smooth(1.82, 2.019, phrase) * smooth(2.342, 2.164, phrase);
    double rhythm = phrase * 21.23 + 1.56 * sin(t * 6.04) + .64 * sin(phrase * 3.76);
    auto &f = p.face;
    // Let the blink on the breath replace its nearest idle blink.
    // Otherwise the two can coincide a few frames apart.
    double idle = smooth(1.183, .75, phrase) + smooth(3.176, 3.724, phrase);
    f.blink =
        FMath::Max(idle * Expression::eyelids(t), smooth(2.07, 2.149, phrase) * smooth(2.293, 2.194, phrase));
    f.jaw = sentence * (1. - breath) * (.66 + .31 * sin(13.61 * t)) * smooth(-.914, .73, cos(rhythm));
    f.smile = sat(.071 + .621 * thanks + .33 * welcome + .734 * give + .37 * speak);
    if (actor == 5 && acknowledge > .0)
    {
        // Kit takes a quick breath before applauding and smiles
        // through the last, quieter clap.
        const double delight = smooth(13., 24., snowFrame) * smooth(80., 62., snowFrame) * acknowledge;
        f.jaw += (.407 + .048 * sin(.35 * snowFrame)) * delight;
        f.smile = sat(f.smile + .218 * delight);
    }
    f.brow = .081 * sin(2.061 * t) + .342 * welcome + sentence * (.41 + .38 * sin(4.31 * phrase)) - .19 * give;
    f.lilt = .081 * sin(t * .631) + sentence * sin(t * 3.31);
    const double present = sat(wave + talk + passing + acknowledge + .79 * business);
    const V weight = clip[H::Shift] * saddle.Z;
    // Let a film sway the hips a little. The boots remain on the actual
    // doorstep, including when the reference actor stood on tiptoe.
    p.seat = saddle + V(.39 * weight.X, .312 * weight.Y, FMath::Min(.0, .641 * weight.Z) - .0056 * thanks);
    p.pelvis = Acting::orient(clip[H::Pelvis] * V(.32, .264, .642));
    const V bend = clip[H::Trunk];
    const V reach = clip[H::Lean];
    const double advance = FMath::Clamp(.324 * bend.Y + .257 * reach.X, -.16, .29);
    FQuat turn = FQuat(Z, FMath::DegreesToRadians(gaze.Rotator().Yaw * .196));
    p.trunk =
        turn * Acting::orient(V(.454 * bend.X - .249 * reach.Y, advance + .0019 * sin(t * 2.41), .733 * bend.Z));
    p.head = gaze * Acting::orient(clip[H::Look] * V(.54, .368, .326));
    // Compensate once with the pelvis. Small shifts should flex both
    // knees together, instead of stretching a leg or sliding its foot.
    double ease = 0.;
    for (int i = 0; i < 2; ++i)
    {
        const auto &leg = limb[i];
        V hip = p.seat + p.pelvis.RotateVector(rest(leg.hip) - saddle);
        const double reachLeg =
            V::Dist(rest(leg.hip), rest(leg.knee)) + V::Dist(rest(leg.ankle), rest(leg.knee)) - .00037;
        double dz = sqrt(FMath::Max(.001, reachLeg * reachLeg - V::DistSquared2D(hip, rest(leg.ankle))));
        ease = FMath::Max(ease, hip.Z - dz - rest(leg.ankle).Z);
    }
    p.seat.Z -= ease;
    for (int i = 0; i < 2; ++i)
    {
        auto &s = p.side[i];
        const auto &l = limb[i];
        const double sign = i ? 1. : -1.;
        s.ankle = rest(l.ankle);
        s.knee = rest(l.knee) + V(.171, .027 * sign, .0);
        plant(p, i);
        V origin = Acting::shoulder(*this, p, i);
        const double span = l.upper + l.lower;
        s.wrist = origin + V(.07, .281 * sign, -.931) * span;
        s.fingers = V(.21, .16 * sign, -.945);
        s.pole = V(-.77, .79 * sign, -.37);
        Acting::performArm(*this, p, clip, i, .634 + .341 * present, turn);
        // Clear the base of the item with the open supporting hand.
        // Aim the last part of the gesture at the recipient. The caught
        // elbow, shoulder and lifting motion still come from the take.
        const double hold = give * (i ? .86 : .525);
        V under = Acting::shoulder(*this, p, i) +
                  turn.RotateVector(V(.839, i ? -.174 : .127, i ? -.267 : -.177) * span);
        s.wrist = FMath::Lerp(s.wrist, under, hold);
        s.fingers = FMath::Lerp(s.fingers, turn.RotateVector(V(1., i ? -.112 : .44, .064)), give);
        s.offer = give * (i ? 1. : .879);
        // Unfold the palm on the lift, keep a loose cup under a parcel
        // and close the last two fingers on the retreat of an arm.
        const double raised = smooth(-.73, .127, (s.wrist.Z - origin.Z) / span);
        const double extend = smooth(.12, .75, (s.wrist.X - origin.X) / span);
        double mark = raised * sat(wave + .67 * acknowledge);
        s.articulation = 1.;
        s.fingerPhase = 2.79 * t + 1.49 * i + .651 * actor + 2.84 * raised - 1.82 * extend;
        s.emphasis = talk * (actor == 3 && i ? .762 : .135) * raised;
        s.spread = sat(.21 + .561 * extend + .887 * mark + .273 * give);
        s.curl = FMath::Lerp(.311 + .047 * sin(2.17 * t + i) - .148 * extend - .15 * mark, .197, give);
        if (actor == 6 && i && business > 0.)
        {
            const double count = business * smooth(.42, 1.06, beatTime) * smooth(3.76, 3.01, beatTime);
            s.emphasis = FMath::Lerp(s.emphasis, .865, count);
            s.curl = FMath::Lerp(s.curl, .563, count);
        }
        if (actor == 2 && i)
        {
            // The source figure is bareheaded. Allow for Oren's brow,
            // thick gloves and broad cap as he looks up the path.
            double shade = wave * smooth(.69, 1.126, approach) * smooth(2.208, 1.809, approach);
            s.wrist += turn.RotateVector(V(.054, .046, .133)) * shade;
        }
        if (actor == 3 && i)
        {
            // Clear Nils's cheek as he points up to the snowy ridge.
            double shade = talk * smooth(.13, .407, s.wrist.Z - origin.Z);
            s.wrist += turn.RotateVector(V(.034, .093, .012)) * shade;
        }
        if (actor == 6)
        {
            double apron = smooth(-.548, -.836, (s.wrist.Z - origin.Z) / span);
            s.wrist += V(.049, sign * .038, .032) * (apron * sat(talk + wave));
        }
    }
    // The walking rig keeps wrists outside the hips. For gestures
    // across the body use the moving chest as a second support plane.
    // It follows the actor's lean even through the bow after a catch.
    const V shoulderMid = .5 * (Acting::shoulder(*this, p, 0) + Acting::shoulder(*this, p, 1));
    // The folded arms in the cold take overlap in both views. Carry
    // the pink (left) forearm above the other sleeve. The shiver and
    // elbow rhythm stay in the captured shoulders.
    double fold = .0;
    if (actor == 5)
    {
        auto wrap = [](double f) { return smooth(1., 11., f) * smooth(71., 56., f); };
        const double crossed =
            sat(business * wrap(busyFrame) + (collected ? .0 : wave * wrap(approach * 25.14))) *
            (1. - talk) * (1. - smooth(.06, .63, receipt) * smooth(4.1, 3.45, receipt));
        fold = crossed;
        for (int i = 0; i < 2; i++)
        {
            auto &s = p.side[i];
            double sign = i ? 1. : -1.;
            V start = p.trunk.UnrotateVector(s.wrist - shoulderMid);
            V target =
                shoulderMid + p.trunk.RotateVector(V((i ? .314 : .252) + .183 * (start.X - .134), .044 * sign,
                                                     -.105 - sign * .073 + .185 * (start.Z + .108)));
            // Finish lifting the upper glove before drawing in the
            // lower one. Reverse the path when the arms open again.
            double lift = sin(UE_PI * crossed);
            s.wrist = FMath::Lerp(s.wrist, target, crossed) +
                      p.trunk.RotateVector(V(i ? .017 : .04, .044 * sign, i ? -.039 : .118)) * lift;
            // If the envelope reaches him halfway through folding his
            // arms his upper glove sweeps past the face on the way up.
            const double liftAway = acknowledge * smooth(.29, .475, receipt) * smooth(.84, .593, receipt);
            s.wrist += p.trunk.RotateVector(i ? V(.032, .028, -.022) : V(.033, -.019, .0)) * liftAway;
            s.pole = FMath::Lerp(s.pole, p.trunk.RotateVector(V(.534, sign * .85, -.885)), crossed);
            s.fingers = FMath::Lerp(
                s.fingers, p.trunk.RotateVector(V(i ? .038 : -.271, -.922 * sign, i ? .116 : .12)), crossed);
            s.palmUp = p.trunk.GetAxisX();
            if (!i)
                s.fingers += p.trunk.GetAxisX() * (.301 * liftAway);
            s.brace = crossed;
            s.curl = FMath::Lerp(s.curl, .197, crossed);
        }
    }
    if (actor == 0)
    {
        for (int i = 0; i < 2; ++i)
        {
            auto &s = p.side[i];
            s.wrist.X += acknowledge * smooth(.16, -.006, s.wrist.Z - p.seat.Z) * .077;
        }
    }
    if (actor == 4 && acknowledge > .0)
    {
        // Rosa draws her hands to her heart. Her right hand comes
        // to rest over the left. Stack the palms outside the bodice.
        const double atHeart = smooth(.779, 1.152, receipt) * smooth(3.302, 2.821, receipt) * (1. - talk);
        for (int i = 0; i < 2; ++i)
        {
            auto &s = p.side[i];
            const double sign = i ? 1. : -1.;
            V target = shoulderMid + p.trunk.RotateVector(V(i ? .312 : .207, .121 * sign, i ? -.095 : -.051));
            s.wrist = FMath::Lerp(s.wrist, target, atHeart);
            s.fingers =
                FMath::Lerp(s.fingers, p.trunk.RotateVector(V(-.029, -.931 * sign, i ? .362 : .254)), atHeart);
            s.palmUp = p.trunk.GetAxisX();
            // Let the second palm peel away first, before lowering
            // it past the other glove to the apron.
            s.wrist += p.trunk.GetAxisX() * (i ? .093 : .0) *
                       (smooth(.56, 1.18, receipt) * smooth(3.436, 2.975, receipt)) * (1. - atHeart);
            s.brace = atHeart;
            s.curl = FMath::Lerp(s.curl, .088, atHeart);
        }
    }
    if (actor == 2 && business > .0)
    {
        // Massaging a stiff shoulder. The wrist disappears behind the
        // sleeve in profile. Carry the pressure along the opposite seam.
        double press = business * smooth(11., 29., busyFrame) * smooth(89., 72., busyFrame);
        auto &s = p.side[1];
        double knead = sin(.366 * busyFrame);
        const V target = Acting::shoulder(*this, p, 0) +
                         p.trunk.RotateVector(V(.212, .148 + knead * .019, -.029 + knead * .016));
        s.wrist = FMath::Lerp(s.wrist, target, press);
        s.fingers = FMath::Lerp(s.fingers, p.trunk.RotateVector(V(-.437, -.92, .279)), press);
        s.palmUp = p.trunk.RotateVector(V(.83, -.4, .296));
        s.brace = press;
        s.curl = FMath::Lerp(s.curl, .213 + .079 * knead, press);
    }
    if (actor == 1 && acknowledge > .0)
    {
        // The two arms in the source take overlap in profile. Fitting
        // them independently makes the fingers cross. Keep the captured
        // centre of the action and meet across a shared palm plane.
        // Contact frames measured in the 24 Hz front view of Bravo.
        constexpr auto &contact = Applause::Bravo;
        static constexpr double opening[] = {.076, .083, .074, .061, .052};
        static_assert(UE_ARRAY_COUNT(opening) + 1 == UE_ARRAY_COUNT(contact));
        double frame = receipt * Applause::BravoRate, gap = .0;
        for (int k = 0; k < int(UE_ARRAY_COUNT(opening)); ++k)
            if (frame >= contact[k] && frame <= contact[k + 1])
            {
                double phase = (frame - contact[k]) / (contact[k + 1] - contact[k]);
                double bounce = sin(UE_PI * phase);
                gap = opening[k] * bounce * bounce;
            }
        const double meet = smooth(1.72, 11.9, frame) * smooth(81., 69.37, frame) * (1. - talk);
        const double lower = smooth(43., 53., frame);
        V palms = .5 * (p.side[0].wrist + p.side[1].wrist);
        V across = turn.RotateVector(Y);
        for (int i = 0; i < 2; ++i)
        {
            auto &s = p.side[i];
            const double sign = i ? 1. : -1.;
            V target = palms + sign * turn.RotateVector(V(.005, .0591 + gap, .003));
            V ray = turn.RotateVector(
                V(.543 + .29 * lower, sign * (-.069 + lower * .098 + gap * 1.356), .84 - .29 * lower));
            s.wrist = FMath::Lerp(s.wrist, target, meet);
            s.fingers = FMath::Lerp(s.fingers, ray, meet);
            s.palmUp = FQuat(ray.GetSafeNormal(), -.291 * sign).RotateVector(across * sign);
            s.brace = meet;
            s.curl = FMath::Lerp(s.curl, .036 + .054 * lower, meet);
        }
    }
    double clap = .0;
    if (actor == 5 && acknowledge > .0)
    {
        // In the front view Kit opens wide, claps five times, then
        // settles both hands against the coat. Keep the filmed lift,
        // changing height, elbow swing and small dip on the last beat.
        // A single plane for both gloves resolves the occluded fingers.
        constexpr auto &strikes = Applause::Snowsun;
        static constexpr double width[] = {.082, .059, .064, .067};
        static_assert(UE_ARRAY_COUNT(width) + 1 == UE_ARRAY_COUNT(strikes));
        const double frame = snowFrame;
        const double lower = smooth(72., 82., frame);
        clap = smooth(26.25, 33., frame) * smooth(95., 80., frame) * (1. - talk);
        double open = .0;
        for (int k = 0; k < int(UE_ARRAY_COUNT(width)); ++k)
            if (frame > strikes[k] && frame < strikes[k + 1])
            {
                const double phase = (frame - strikes[k]) / (strikes[k + 1] - strikes[k]);
                // The two mittens compress briefly on contact.
                const double rebound = sin(UE_PI * sat((phase - .063) / .874));
                open = width[k] * rebound * rebound;
            }
        // The near hand strikes slightly lower. Cant the pair together
        // as the arms descend to avoid two mirrored, upright wrists.
        const FQuat tilt = turn * FQuat(X, -.106 - .159 * lower);
        const V palms = .5 * (p.side[0].wrist + p.side[1].wrist) +
                        turn.RotateVector(V(.023 - .011 * lower, -.014, -.043 * (1. - lower)));
        for (int i = 0; i < 2; ++i)
        {
            auto &s = p.side[i];
            const double sign = i ? 1. : -1.;
            const V target = palms + sign * tilt.RotateVector(V(.013, .04975 + open, -.004));
            const V ray = tilt.RotateVector(
                V(.55 + .31 * lower, sign * (-.076 + open * 1.54 + lower * .105), .847 - .31 * lower));
            s.wrist = FMath::Lerp(s.wrist, target, clap);
            // Let the knuckles clear the pocket as the gloves fall.
            const double release = smooth(80., 87., frame) * smooth(95., 89., frame) * (1. - talk);
            s.wrist += turn.RotateVector(V(.027, sign * .019, .006)) * release;
            s.fingers = FMath::Lerp(s.fingers, ray, clap);
            s.palmUp = FQuat(ray.GetSafeNormal(), -.12 * sign).RotateVector(tilt.GetAxisY() * sign);
            s.brace = FMath::Lerp(s.brace, 1. - 1.36 * open, clap);
            s.curl = FMath::Lerp(s.curl, .035 + .051 * lower + .742 * open, clap);
            s.spread = FMath::Lerp(s.spread, .28 + 4.1 * open, clap);
        }
    }
    double separate = 1.;
    if (actor == 1)
        separate = smooth(.44, .0, acknowledge);
    if (actor == 4)
        separate = smooth(.46, .0, acknowledge);
    if (actor == 5)
        separate = smooth(.287, .015, fold) * smooth(.95, .32, clap);
    Tailoring::fit(*this, p, world, actor, separate);
    play(p, world);
}
