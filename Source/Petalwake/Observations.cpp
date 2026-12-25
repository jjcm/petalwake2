#include "Valley.h"
#include "ProofRate.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Application/SlateUser.h"
#include "Engine/GameViewportClient.h"
#include "Livery.h"
#include "Misc/FileHelper.h"
#include "DynamicRHI.h"
#include "RHIStats.h"
#include "RHIStrings.h"
#include "MaterialShared.h"
#include "Materials/MaterialInterface.h"
#include "Misc/App.h"
#include "HAL/IConsoleManager.h"
#include "HAL/FileManager.h"
#if WITH_EDITOR
#include "ShaderCompiler.h"
#endif

using namespace Spring;

// Record only the exposed frames of a dialogue lens. The offline
// replay skins the original FBX to these bone transforms and checks
// every finger against clothing, headwear and the opposite hand.
static void recordFigure(const FString &root, const Figure &rig, int actor, int sample, V bindOrigin,
                         V offset = V::ZeroVector, FQuat angle = FQuat::Identity)
{
    if (!sample)
    {
        FString bones = TEXT("id,name,x,y,z\n");
        for (const auto &entry : rig.index)
        {
            const V r = rig.rest(entry.Value) - bindOrigin;
            bones.Appendf(TEXT("%d,%s,%.8f,%.8f,%.8f\n"), entry.Value, *entry.Key.ToString(), r.X, r.Y, r.Z);
        }
        if (!FFileHelper::SaveStringToFile(bones, *(root + TEXT(".csv")),
                                           FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
            UE_LOG(LogTemp, Fatal, TEXT("Cannot record guest bind pose"));
    }
    TUniquePtr<FArchive> file(
        IFileManager::Get().CreateFileWriter(*(root + TEXT(".bin")), sample ? FILEWRITE_Append : 0));
    if (!file)
        UE_LOG(LogTemp, Fatal, TEXT("Cannot open guest pose proof"));
    TArray<FVector3f, TInlineAllocator<384>> points;
    points.Emplace(float(sample), float(rig.joints.Num()), float(actor));
    for (const auto &joint : rig.joints)
    {
        points.Emplace(offset + angle.RotateVector(joint.at));
        points.Emplace((angle * joint.turn).RotateVector(X));
        points.Emplace((angle * joint.turn).RotateVector(Y));
    }
    file->Serialize(points.GetData(), points.Num() * sizeof(FVector3f));
    if (!file->Close())
        UE_LOG(LogTemp, Fatal, TEXT("Cannot finish guest pose proof"));
}

static void recordGuest(const FString &directory, const PlayerRig &rig, int shot, int actor, int sample)
{
    recordFigure(directory / FString::Printf(TEXT("speaker-%02d-%d"), shot, actor), rig, actor, sample,
                 rig.saddle);
}

#if WITH_EDITOR
// Offline stress pass for the named skinned actors. Run once in an
// editor study. Rehearse the contact regions even when the hands are
// hidden by the other speaker, a parcel, or the dialogue caption.
static void rehearse(FValley &v)
{
    constexpr double dt = 1. / 30.;
    for (int i = 0; i <= PostalRound::PostOffice; ++i)
    {
        PostBox &source = i == PostalRound::PostOffice ? v.keeper : v.homes.posts[i];
        for (int scene = 0; scene < 5; ++scene)
        {
            if ((i == PostalRound::PostOffice && scene == 1) ||
                (scene == 4 && i != 0 && i != PostalRound::PostOffice))
                continue;
            PostBox subject = source;
            subject.resetActor();
            const double gap = scene >= 3 ? 1.719 : 8.563;
            const V visitor = source.feet - gap * forwardOf(source.facing.Yaw) + Z * 1.55;
            const int count = scene == 0 ? 136 : scene == 1 ? 171 : scene == 2 ? 561 : 177;
            // Shots 0..6 approach, 7..12 catch, 14..20 resting and
            // 21..27 conversation. Both parcel handoffs are last.
            double start = i * (scene == 0 ? 141 : 176) * dt;
            subject.arrived = scene >= 2;
            for (int k = -5; k < count; ++k)
            {
                subject.phrase = FMath::Max(.0, k * dt);
                if (scene == 1 && k == 47)
                    subject.receipt = .0;
                if (scene >= 3)
                    subject.speaking += follow(7.3, dt) * (1. - subject.speaking);
                if (scene == 4 && k >= 105)
                {
                    double handoff = (k - 105) * dt / .94;
                    subject.passProgress = handoff;
                    subject.offering = smooth(.0, .181, handoff) * smooth(.59, .286, handoff);
                    subject.speaking = smooth(.84, .311, handoff);
                }
                subject.greet(visitor, start + (k + 6) * dt, dt, i);
                if (k >= 0)
                    recordGuest(v.proof, subject.person, 7 * scene + i, i, k);
            }
        }
        source.person.pose(FTransform(source.stance(), 100. * source.feet));
    }
}
#endif

void FValley::inspect()
{
#if WITH_EDITOR
    // A freshly regenerated graph may get its first instanced permutation
    // when the first frame submits the meadow. Finish that work before
    // measuring or photographing a study. Cooked builds have frozen maps.
    if (frame == 1 && !proof.IsEmpty() && !simulationOnly && GShaderCompilingManager)
    {
        GShaderCompilingManager->FinishAllCompilation();
        lastSample = startSeconds = FPlatformTime::Seconds();
    }
#endif
    if (++frame == 1)
    {
        auto *cmd = FCommandLine::Get();
        FParse::Value(cmd, TEXT("ProofDir="), proof);
        if (proof.IsEmpty())
            return;
        // Shipping omits the benchmark -FPS argument. Keep world time,
        // material clocks and motion vectors on the same frame as the
        // flight recorder. A regular play session never enters this block.
        const bool series = FParse::Param(cmd, TEXT("Study")) || FParse::Param(cmd, TEXT("RouteFlight"));
        int testRate = 30;
        // Exercise different game tick rates without changing any normal
        // capture, the route recorder or the player's own frame timing.
        if (FParse::Param(cmd, TEXT("Study")) && FParse::Param(cmd, TEXT("SimOnly")) &&
            FParse::Value(cmd, TEXT("TrialHz="), testRate) && testRate >= 30 && testRate <= 240)
            studyStep = 1. / double(testRate);
        if (const int hz = Spring::filmRate(cmd))
            studyStep = 1. / double(hz);
        // Resume a section of a long wind and wardrobe study with the
        // same phase of the breeze. Advance with identical rounding.
        int leadFrames = 0;
        if (FParse::Param(cmd, TEXT("Study")) && FParse::Value(cmd, TEXT("StudyLead="), leadFrames))
            for (int i = 0; i < FMath::Clamp(leadFrames, 0, 1000000); ++i)
                clock += studyStep;
        FApp::SetFixedDeltaTime(series ? studyStep : 1. / 60.);
        FApp::SetUseFixedTimeStep(true);
        lastSample = startSeconds = FPlatformTime::Seconds();
        audio.render = FParse::Param(cmd, TEXT("MixProof"));
        if (audio.render && FParse::Param(cmd, TEXT("EndPhrase")))
            audio.score.head = FirstPost::Frames * 2 - ValleyAudio::SampleRate;
        routeTest = FParse::Param(cmd, TEXT("RouteFlight"));
        simulationOnly = (routeTest || FParse::Param(cmd, TEXT("Study"))) && FParse::Param(cmd, TEXT("SimOnly"));
        if (!routeTest && FParse::Param(cmd, TEXT("Study")))
            loadTakes();
        flightReport =
            TEXT("frame,t,x,y,z,speed,yaw,pitch,roll,up,agl,wet,cam_z,target,step_ms,cam_pitch,cam_yaw,cam_roll,"
                 "cam_range,cam_clear,canopy,edge,cover,boost,fov,take,aim_offset,wall_ms,cruise,guide,hide,"
                 "legend,zoom,impact,impact_s,petals,beads,branches,loose,swept,pilot_ms,animation_ms,village_ms,"
                 "weather_ms,meadow_ms,wake_ms,audio_ms,draws,primitives,gpu_ms,in_view,rising,moisture,vapour,"
                 "hat_x,hat_y,tail_x,tail_y,saddle_x,saddle_y,arm_pitch,cam_x,cam_y,course,look_yaw,look_tilt,"
                 "forward_speed,wall_slow,press,recover,stem_area,native,scale,toe_room,leg_error,arm_error,"
                 "salute,left_thigh,right_thigh,left_shin,right_shin,left_foot,right_foot,l_elbow_x,l_elbow_y,l_"
                 "elbow_z,r_elbow_x,r_elbow_y,r_elbow_z,chart,launch,puffs,sea_time,prev_sea_time,field_petals,"
                 "aloft,grip_error,hem_span,hem_stretch,hem_motion,hem_left,hem_mid,hem_right,cut_buds,lifted,"
                 "cut_area,restripped,rotating,roll_left,roll_right,roll_top,swirls,"
                 "story,travel,phase,deck,hold,entry_speed,sink,incidence,bank,danger,load,stable,separate,broom_"
                 "x,broom_y,broom_z,broom_gap,broom_speed,walk,gait,spin,contact,kinetic,foot_ok,nearest,speaker,"
                 "exchange,available,signatures,dismounts,spills,mounts,cat_x,cat_y,cat_z,aboard,goal_x,goal_y,"
                 "goal_z,recovery,hat_rise,riding,aircover,aircam,petting,glove_to_pip,hop,blink,jaw,smile,brow,"
                 "lark_blink,pip_blink,arrival,boarding,crashes,hazard,precontact,reach_s,normal_speed,wall_nz,"
                 "hit_solid,hat_catch,hat_wear,return_s,tilt_s,return_angle,walk_path,handle_glide,shelf_x,shelf_y,shelf_z\n");
        UE_LOG(LogTemp, Display, TEXT("Flight study: %s"),
               routeTest ? TEXT("continuous, simulated controls") : TEXT("positioned screenshots"));
    }
    if (proof.IsEmpty() || routeTest || !studies.IsEmpty())
        return;
    auto capture = [&](const FString &name) {
        FScreenshotRequest::RequestScreenshot(proof / (name + TEXT(".png")), false, false);
    };
    if (frame == 85 || frame == 145 || frame == 210 || frame == 270 || frame == 330 || frame == 390)
        capture(FString::Printf(TEXT("flight-%d"), frame));
    if (frame == 95)
        warp(pos + Z * 135, 32, 0, 2.18);
    if (frame == 155)
        warp({1405., -26., .83}, 172, 28, 1.33);
    if (frame == 220)
        warp({-680, -280, floorZ(-680, -280) + 1.05}, 15.54, 26);
    if (frame == 280)
        warp(route[0].pos + V(-36, -7, 11), 11);
    if (frame == 340)
        warp({836, 308, floorZ(826, 308) + 51}, 6, 0, 1.85);
    if (frame >= 400 && frame < 406)
        warp(route[frame - 400].pos + Z * 1.6, 0);
    if (frame == 415)
    {
        UE_LOG(LogTemp, Display, TEXT("Proof deliveries %d of 6"), target);
        FPlatformMisc::RequestExit(false);
    }
}

FlightInput FValley::routeInputs()
{
    // This test can only press the same flight controls as a player. In
    // particular there is no assignment to the position, speed or target.
    FlightInput k;
    if (target == route.Num())
    {
        k.brake = true;
        if (!nextFrame)
            nextFrame = frame + 98;
        if (frame == nextFrame)
            k.again = true;
        return k;
    }
    if (nextFrame)
        return k;
    if (frame == 4)
        k.switchCruise = true;
    if (frame == 17 || frame == 56)
        k.hud = true;
    if (frame == 59 || frame == 137)
        k.camera = true;
    if (frame == 11 || frame == 18)
        k.terrain = true;
    V delta = route[target].pos - pos;
    double distance = delta.Size2D();
    double angle = FMath::FindDeltaAngleDegrees(yaw, delta.Rotation().Yaw);
    double steering = angle - yawRate * .121;
    k.steer = steering > 1.56 ? 1 : steering < -1.56 ? -1 : 0;
    k.rush = distance > 110 && fabs(angle) < 25 && frame > 44;
    if (distance < 66 && (fabs(delta.Z) > 24 || fabs(angle) > 45))
        k.brake = true;
    if (distance < 33 && fabs(delta.Z) > 12)
        k.brake = true;
    if (fabs(angle) > 61)
        k.brake = true;
    if (!cruise && frame > 4 && !k.brake)
        k.forward = true;
    // Follow the slope on the first descent. Elsewhere use short taps to
    // trim altitude above the desired approach angle.
    if (target > 0 || (delta.Z < -12 && altitude > 4) || distance < 90)
    {
        double above = delta.Z - 4 - liftSpeed * .18;
        if (above > 11 && !k.brake)
            k.lift = 1;
        if (above < -16 || (distance < 80 && above < -8))
            k.lift = -1;
        if (above > 15 && distance < 80)
            k.lift = 1;
    }
    return k;
}

// Capture independent movement relative to the filmed wrist. In a
// simulation-only study the villagers may be absent, and the player
// may have skipped the final skin refresh, so use the solved rotations.
static void measureHands(const FValley &v)
{
    TArray<FVector3f, TInlineAllocator<320>> sample;
    auto points = [&](const PlayerRig &actor) {
        if (actor.joints.IsEmpty())
        {
            sample.AddZeroed(40);
            return;
        }
        for (int i = 0; i < 2; ++i)
        {
            const auto &chain = actor.limb[i];
            const auto wrist = actor.joints[chain.wrist].turn;
            for (int d = 0; d < 5; ++d)
            {
                V pt = V::ZeroVector;
                int prior = chain.wrist;
                FQuat rotation = wrist;
                for (int id : chain.digit[d])
                {
                    if (id < 0 || prior < 0)
                    {
                        sample.Emplace(FVector3f::ZeroVector);
                        prior = -1;
                        continue;
                    }
                    pt += rotation.RotateVector(actor.rest(id) - actor.rest(prior));
                    sample.Emplace(wrist.UnrotateVector(pt));
                    if (actor.joints[id].oriented)
                        rotation = actor.joints[id].turn;
                    prior = id;
                }
            }
        }
    };
    points(v.rider);
    for (int i = 0; i < PostalRound::PostOffice; ++i)
    {
        if (v.homes.posts.IsValidIndex(i))
            points(v.homes.posts[i].person);
        else
            sample.AddZeroed(40);
    }
    points(v.keeper.person);
    const auto path = v.proof / TEXT("fingers.bin");
    TUniquePtr<FArchive> output(IFileManager::Get().CreateFileWriter(*path, v.frame == 1 ? 0 : FILEWRITE_Append));
    if (!output)
        UE_LOG(LogTemp, Fatal, TEXT("Unable to save measured hands"));
    output->Serialize(sample.GetData(), sizeof(FVector3f) * sample.Num());
}

void FValley::telemetry(double realDt)
{
    if (proof.IsEmpty())
        return;
#if WITH_EDITOR
    if (frame == 1 && !simulationOnly && !studies.IsEmpty() &&
        FParse::Param(FCommandLine::Get(), TEXT("FittingRoom")))
        rehearse(*this);
#endif
    // A proof can finish with a free cursor after briefly capturing it.
    // Check the whole run, including the first simulated frame.
    auto &slate = FSlateApplication::Get();
    if (slate.IsRenderingOffScreen())
    {
        auto *viewport = world->GetGameViewport();
        const auto user = slate.GetCursorUser();
        if (!viewport || !viewport->IgnoreInput() || viewport->CaptureMouseOnLaunch() ||
            viewport->GetMouseCaptureMode() != EMouseCaptureMode::NoCapture || viewport->LockDuringCapture() ||
            slate.IsUsingPlatformCursorForCursorUser() || slate.IsUsingHighPrecisionMouseMovment() ||
            (!user || user->HasCursorCapture()))
            ++desktopInputFrames;
    }
    static const bool digitProbe = FParse::Param(FCommandLine::Get(), TEXT("FingerProbe"));
    if (digitProbe)
        measureHands(*this);
    double stamp = FPlatformTime::Seconds();
    int petals = 0, beads = 0, loose = 0, swept = 0, field = 0, rising = 0, condensed = 0, fieldPetals = 0,
        aloft = 0;
    const FQuat lens = cam->GetActorQuat();
    // Count only the close, central part of a 16:9 frustum. This reports
    // positions in the shot, without a synchronous readback or depth test.
    const double half = tan(FMath::DegreesToRadians(cam->GetCameraComponent()->FieldOfView * .5));
    for (const auto &particle : flies)
    {
        petals += particle.kind == Spark::Petal || particle.kind == Spark::Leaf;
        beads += particle.kind == Spark::Drop;
        condensed += particle.kind == Spark::Vapour;
        loose += particle.swirl < .1;
        bool fromTree = particle.swirl >= .1 && particle.swirl < 1.;
        bool fromField = particle.swirl >= 1. && (particle.kind == Spark::Leaf || particle.kind == Spark::Petal);
        if (fromTree || fromField)
        {
            swept += fromTree;
            V point = lens.UnrotateVector(particle.p - lastCam);
            if (point.X > .52 && point.X < 8.46 && fabs(point.Y) < half * .887 * point.X &&
                fabs(point.Z) < half * .483 * point.X && particle.age < particle.life * .83)
            {
                field += fromTree;
                fieldPetals += fromField;
                if (particle.p.Z > pos.Z - .24)
                {
                    rising += fromTree;
                    aloft += fromField;
                }
            }
        }
    }
    // The obstacle apron for high-speed flight extends several metres
    // beyond each roof. On foot use the physical walking plane, including
    // the balcony. Keep reporting the original envelope separately.
    double aircam = FMath::Min(lastCam.Z - avoid(lastCam), arch.nearby(lastCam) ? arch.distance(lastCam) : 1.e5);
    double aircover = FMath::Min(pos.Z - avoid(pos), arch.nearby(pos) ? arch.distance(pos) : 1.e5);
    bool houseFloor = door.deck && door.porch.local(lastCam).Y > Porch::Threshold;
    double lensGround =
        houseFloor || door.porch.above(lastCam) ? door.porch.base.Z : floorZ(lastCam.X, lastCam.Y);
    int currentShot = !studies.IsEmpty() && takeFrame == 0 ? take - 1 : take;
    bool closeUp = studies.IsValidIndex(currentShot) && studies[currentShot].ui == -4;
    flightReport += FString::Printf(
        TEXT("%d,%.3f,%.3f,%.3f,%.3f,%.3f,%.2f,%.2f,%.2f,%.3f,%.3f,%d,%.3f,%d,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,"
             "%.3f,%.3f,%.3f,%.3f,%d,%.3f,%.3f,%d,%d,%d,%d,%.3f,%.3f,%.3f,%d,%d,%.3f,%d,%d"),
        frame, clock, pos.X, pos.Y, pos.Z, measuredSpeed, yaw, pitch, roll, liftSpeed, altitude, int(onWater),
        lastCam.Z, target, realDt * 1000, cam->GetActorRotation().Pitch, cam->GetActorRotation().Yaw,
        cam->GetActorRotation().Roll, V::Dist(pos, lastCam),
        door.flying() && !closeUp ? aircam : lastCam.Z - lensGround, canopy, boundary,
        door.flying() ? aircover : pos.Z - door.footHeight(*this, pos), boost,
        cam->GetCameraComponent()->FieldOfView, currentShot, aimError, (stamp - lastSample) * 1000, int(cruise),
        int(guide), int(hide), int(legend), zoom, impact.power, impact.age, petals, beads, branchAir, loose,
        swept);
    // Same asynchronous counters used by Unreal's built-in unit display.
    // They can lag the presented frame. Never wait on a GPU fence to sample.
    int draws = simulationOnly ? 0 : GNumDrawCallsRHI[0];
    int prims = simulationOnly ? 0 : GNumPrimitivesDrawnRHI[0];
    double gpu = simulationOnly ? 0. : FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles());
    flightReport +=
        FString::Printf(TEXT(",%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%d,%d,%.3f,%d,%d,%.3f,%d"), costs.pilot,
                        costs.character, costs.village, costs.atmosphere, costs.fields, costs.particles,
                        costs.audio, draws, prims, gpu, field, rising, moisture, condensed);
    // Express the crown tip, centre of the bent straw fan and saddle as
    // fractions of the same 16:9 reference gate. With animation disabled
    // in the stress suite, use fixed landmarks in the rider's local frame.
    auto project = [&](M *part, V point) {
        V local =
            lens.UnrotateVector(part->GetComponentTransform().TransformPosition(point * 100.) * .01 - lastCam);
        const double depth = FMath::Max(.01, local.X) * half;
        return UV(.5 + .5 * local.Y / depth, .5 - (8. / 9.) * local.Z / depth);
    };
    UV hat =
        simulationOnly ? project(pilot, V(.0, 0, 1.14)) : project(bonnet, V(-.26, .199, .52) + lastTip * .01);
    UV fan = simulationOnly ? project(pilot, V(-2.104, 0, -.132))
                            : project(plume, (brush.spark(1., 0.) + brush.spark(1., UE_PI)) * .5);
    UV seat = project(pilot, V::ZeroVector);
    static auto *scale = IConsoleManager::Get().FindConsoleVariable(TEXT("r.ScreenPercentage"));
    flightReport += FString::Printf(
        TEXT(",%.5f,%.5f,%.5f,%.5f,%.5f,%.5f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.5f,%.5f,%.4f,%d,%.3f"),
        hat.X, hat.Y, fan.X, fan.Y, seat.X, seat.Y, armPitch, lastCam.X, lastCam.Y, course, orbitView.yaw,
        orbitView.tilt, speed, headwall, downwash.peak, sqrt(downwash.returning),
        downwash.touched * Downwash::Pitch * Downwash::Pitch, int(nativeDetail),
        scale ? scale->GetFloat() : -1.f);
    flightReport += FString::Printf(
        TEXT(",%.5f,%.7f,%.7f,%.4f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f,%d,%d,%d,%.6f,%."
             "6f,%d,%d"),
        toeRoom, legError, armError, waveAmount, legs[0].angle, legs[1].angle, legs[0].rake, legs[1].rake,
        legs[0].toe, legs[1].toe, rider.elbowAt[0].X, rider.elbowAt[0].Y, rider.elbowAt[0].Z, rider.elbowAt[1].X,
        rider.elbowAt[1].Y, rider.elbowAt[1].Z, int(reading), lastLaunch, dust.motes.Num(),
        tide && !simulationOnly ? tide->K2_GetScalarParameterValue(TEXT("SeaTime")) : 0.f,
        tide && !simulationOnly ? tide->K2_GetScalarParameterValue(TEXT("LastSeaTime")) : 0.f, fieldPetals,
        aloft);
    flightReport +=
        FString::Printf(TEXT(",%.6f,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f"), rider.gripError, skirt.breadth,
                        skirt.stretch, skirt.flutter, skirt.sewn ? skirt.sample(.75, 1.).Z : 0.,
                        skirt.sewn ? skirt.sample(.50, 1.).Z : 0., skirt.sewn ? skirt.sample(.25, 1.).Z : 0.);
    flightReport +=
        FString::Printf(TEXT(",%d,%d,%.2f,%d,%d,%d,%d,%.4f,%d"), bloomWake.plucked, bloomWake.lifted,
                        .25 * bloomWake.newCells, bloomWake.rebloom, bloomWake.carried, bloomWake.spinLeft,
                        bloomWake.spinRight, bloomWake.highest, bloomWake.columns.track.Num());
    const auto &post = door.orders;
    V goal = post.objective(*this);
    flightReport += FString::Printf(TEXT(",%d,%d,%.4f,%d,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%d,%d,%.4f,%.4f,%.4f,"
                                         "%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f"),
                                    int(post.active), int(door.mode), door.age, int(door.deck), door.hold,
                                    door.entrySpeed, door.sink, door.incidence, door.bank, door.danger, door.load,
                                    int(door.stable), int(door.separate), door.broom.X, door.broom.Y,
                                    door.broom.Z, V::Dist(door.broom, pos), door.broomV.Size(), door.walk,
                                    door.gait, door.rag.spin, door.rag.contact, door.rag.movement);
    flightReport += FString::Printf(
        TEXT(",%d,%d,%d,%.4f,%d,%d,%d,%d,%d,%.4f,%.4f,%.4f,%d,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f"),
        int(!door.upright() || door.clear(*this, pos, .224, door.deck)),
        post.active ? post.closest(*this, Doorstep::Reach) : -1, post.speaker, post.exchange, post.available,
        int(post.signatures), door.dismounts, door.spills, door.mounts, door.pip.pos.X, door.pip.pos.Y,
        door.pip.pos.Z, int(door.pip.aboard), goal.X, goal.Y, goal.Z, door.recovery, door.hat, door.riding(),
        aircover, aircam);
    double petting = door.pip.stroke();
    V glove = door.frame(*this).TransformPosition((rider.wristAt[1] + V(.064, 0., -.027)) * 100.) * .01;
    flightReport += FString::Printf(TEXT(",%.4f,%.5f,%.4f"), petting,
                                    petting > .001 ? V::Dist(glove, door.pip.crown) : 0., door.pip.hop);
    Expression face;
    if (post.chatting() && !simulationOnly)
        face = (post.speaker == PostalRound::PostOffice ? keeper : homes.posts[post.speaker]).person.expression;
    flightReport += FString::Printf(TEXT(",%.5f,%.5f,%.5f,%.5f,%.5f,%.5f"), face.blink, face.jaw, face.smile,
                                    face.brow, rider.expression.blink, door.pip.expression.blink);
    const auto &hit = door.collision;
    flightReport += FString::Printf(
        TEXT(",%d,%d,%d,%d,%.5f,%.5f,%.5f,%.5f,%d,%.5f,%.5f,%.5f,%.5f,%.5f,%d,%d,%.3f,%.3f,%.3f\n"),
        int(door.arrival), int(door.boardingStyle), door.crashes, int(hit.reaction), hit.weight, hit.seconds,
        hit.closing, hit.normal.Z, int(hit.obstacle), door.catchHat(), door.wearHat(), door.summonTime(),
        liftHold, levelOut.active() ? FMath::RadiansToDegrees(levelOut.angle) : .0,
        int(hit.hit && door.ready() && V::Dist(door.broom, pos) < 20. && door.pathToHandle(*this, door.broom)),
        int(hit.guideHandle), hit.rest.X, hit.rest.Y, hit.rest.Z);
    lastSample = stamp;
    if (routeTest)
    {
        if (frame % 150 == 0)
            UE_LOG(LogTemp, Display, TEXT("Route at %.1fs, %d of 6, position %s, %.1fm left, dy %.1f, lift %.1f"),
                   clock, target, *pos.ToCompactString(), dist, yaw, liftSpeed);
        if (!simulationOnly && (frame == 18 || frame == 57 || frame == 103 || (notice > 2.965 && notice < 2.98) ||
                                (nextFrame && frame == nextFrame - 2)))
        {
            FString name = FString::Printf(TEXT("route-%04d-%d.png"), frame, target);
            FScreenshotRequest::RequestScreenshot(proof / name, false, false);
        }
    }
    // Record the actual solved actor in local metres, including IK and
    // finger articulation. Keep this independent of the film reader.
    static const bool welcomeTrace = FParse::Param(FCommandLine::Get(), TEXT("NeighbourProbe"));
    static const bool garmentTrace = FParse::Param(FCommandLine::Get(), TEXT("SleeveProbe"));
    static const bool friends = FParse::Param(FCommandLine::Get(), TEXT("FriendProbe"));
    if (friends && door.pip.ready)
    {
        // Both meshes are replayed in Lark's rig frame. Even a small
        // yaw mismatch would conceal a paw going through a fingertip.
        const auto relative = door.frame(*this);
        recordFigure(proof / TEXT("friend"), door.pip, 7, frame - 1, V::ZeroVector,
                     .01 * relative.InverseTransformPosition(door.pip.pos * 100.),
                     relative.GetRotation().Inverse() * door.pip.placement);
    }
    if (garmentTrace && !simulationOnly && studies.IsValidIndex(currentShot))
    {
        const auto &lensShot = studies[currentShot];
        if (lensShot.target == PostalRound::PostOffice || homes.posts.IsValidIndex(lensShot.target))
        {
            int progress = takeFrame == 0 ? lensShot.length - 1 : takeFrame - lensShot.warmup - 1;
            if (progress >= 0)
            {
                const auto &subject =
                    lensShot.target == PostalRound::PostOffice ? keeper : homes.posts[lensShot.target];
                recordGuest(proof, subject.person, currentShot, lensShot.target, progress);
            }
        }
    }
    if (welcomeTrace && !simulationOnly && studies.IsValidIndex(take))
    {
        const auto &shot = studies[take];
        const auto &guest = shot.target == PostalRound::PostOffice ? keeper : homes.posts[shot.target];
        const auto &rig = guest.person;
        if (welcomeReport.IsEmpty())
        {
            welcomeReport = TEXT("frame,take,view,actor,approach,receipt,speak,smile,head_x,head_y,head_z");
            for (const TCHAR *side : {TEXT("l"), TEXT("r")})
                for (const TCHAR *pt :
                     {TEXT("boot"), TEXT("shoulder"), TEXT("elbow"), TEXT("wrist"), TEXT("thumb"), TEXT("index"),
                      TEXT("middle"), TEXT("ring"), TEXT("little")})
                    for (const TCHAR *axis : {TEXT("x"), TEXT("y"), TEXT("z")})
                        welcomeReport += FString::Printf(TEXT(",%s_%s_%s"), side, pt, axis);
            welcomeReport += TEXT("\n");
        }
        welcomeReport +=
            FString::Printf(TEXT("%d,%d,%d,%d,%.6f,%.6f,%.6f,%.5f"), frame, take, shot.ui, shot.target,
                            guest.approach, guest.receipt, guest.speaking, rig.expression.smile);
        auto point = [&](V p) { welcomeReport += FString::Printf(TEXT(",%.6f,%.6f,%.6f"), p.X, p.Y, p.Z); };
        point(rig.headAt + rig.joints[rig.skull].turn.RotateVector(V(.042, 0, .097)));
        for (int side = 0; side < 2; side++)
        {
            point(rig.joints[rig.limb[side].ankle].at);
            point(rig.shoulder[side]);
            point(rig.elbowAt[side]);
            point(rig.wristAt[side]);
            for (int digit = 0; digit < 5; digit++)
                point(rig.fingertip(side, digit));
        }
        welcomeReport += TEXT("\n");
    }
    static const bool supportTrace = FParse::Param(FCommandLine::Get(), TEXT("CastProbe"));
    if (supportTrace && (door.mode == Travel::Tumble || door.mode == Travel::Rise))
    {
        const auto &match = door.rag.rise;
        FString &rows = door.rag.survey;
        if (rows.IsEmpty())
            rows = TEXT("frame,take,time,travel,age,kneel,mirrored,first,bearing,duration,match,cost,"
                        "hat,hat_gap,skips,rest,hat_x,hat_y,hat_z,hip,shoulder,head,forward,"
                        "l_boot,l_knee,l_wrist,l_elbow,l_arm_angle,l_leg_angle,"
                        "r_boot,r_knee,r_wrist,r_elbow,r_arm_angle,r_leg_angle,"
                        "l_raw_shoulder,l_raw_elbow,l_raw_wrist,l_raw_knee,l_raw_ankle,"
                        "r_raw_shoulder,r_raw_elbow,r_raw_wrist,r_raw_knee,r_raw_ankle,"
                        "hip_twist,speed_rms,carry,"
                        "l_w_x,l_w_y,l_w_z,l_e_x,l_e_y,l_e_z,l_k_x,l_k_y,l_k_z,l_a_x,l_a_y,l_a_z,"
                        "r_w_x,r_w_y,r_w_z,r_e_x,r_e_y,r_e_z,r_k_x,r_k_y,r_k_z,r_a_x,r_a_y,r_a_z,strikes,latest_"
                        "hit,slide,shelf_x,shelf_y,shelf_z,normal_z\n");
        const FTransform body = door.frame(*this);
        const auto joint = [&](int id) { return body.TransformPosition(rider.joints[id].at * 100.) * .01; };
        const auto height = [&](V q) { return q.Z - door.footHeight(*this, q); };
        const auto angle = [](V a, V b, V c) {
            return FMath::RadiansToDegrees(
                acos(FMath::Clamp((b - a).GetSafeNormal() | (c - b).GetSafeNormal(), -1., 1.)));
        };
        V neck = joint(rider.neck);
        V hip = .5 * (joint(rider.limb[0].hip) + joint(rider.limb[1].hip));
        V chin = body.TransformPosition(100. * rider.headAt) * .01;
        const V axis = body.TransformVectorNoScale(rider.joints[rider.centre].turn.RotateVector(X));
        rows.Appendf(TEXT("%d,%d,%.5f,%d,%.5f,%d,%d,%.0f,%.4f,%.6f,%.6f,%.5f,"
                          "%.5f,%.6f,%d,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f"),
                     frame, currentShot, clock, int(door.mode), door.age, int(match.kneeling),
                     int(match.otherSide), match.first, match.bearing, match.duration, match.match, match.score,
                     door.hat, hatShape.gap, hatShape.skips, hatShape.restTime, hatShape.prior.X,
                     hatShape.prior.Y, hatShape.prior.Z, height(hip), height(neck), height(chin), axis.Z);
        for (int i = 0; i < 2; ++i)
        {
            const auto &limb = rider.limb[i];
            V ankle = joint(limb.ankle);
            FQuat foot = body.GetRotation() * rider.joints[limb.ankle].turn;
            double lowest = 10.;
            for (V corner : Sole)
                lowest = FMath::Min(lowest, height(ankle + foot.RotateVector(corner)));
            V knee = joint(limb.knee), wrist = joint(limb.wrist), elbow = joint(limb.elbow);
            rows.Appendf(TEXT(",%.6f,%.6f,%.6f,%.6f,%.5f,%.5f"), lowest, height(knee), height(wrist),
                         height(elbow), angle(joint(limb.arm), elbow, wrist),
                         angle(joint(limb.hip), knee, ankle));
        }
        for (int i = 0; i < 2; ++i)
            for (int k : {Spill::ShoulderL, Spill::ElbowL, Spill::HandL, Spill::KneeL, Spill::FootL})
                rows.Appendf(TEXT(",%.6f"), height(door.rag.ball[k + i].p));
        const double twist = FMath::RadiansToDegrees(
            rider.joints[rider.centre].turn.AngularDistance(rider.joints[rider.spine[2]].turn));
        rows.Appendf(TEXT(",%.6f,%.6f,%.6f"), twist, door.rag.movement, door.rag.contact);
        for (const auto &arm : rider.limb)
            for (int boneIndex : {arm.wrist, arm.elbow, arm.knee, arm.ankle})
            {
                const V point = joint(boneIndex);
                rows.Appendf(TEXT(",%.6f,%.6f,%.6f"), point.X, point.Y, point.Z);
            }
        const V shelf = door.collision.rest;
        rows.Appendf(TEXT(",%d,%.6f,%.6f,%.5f,%.5f,%.5f,%.5f\n"), audio.foley.contacts, audio.foley.lastContact,
                     door.mode == Travel::Tumble ? audio.foley.grit : .0, shelf.X, shelf.Y, shelf.Z,
                     door.footNormal(*this, pos.X, pos.Y, .63).Z);
    }
    const bool finish = !studies.IsEmpty() ? take > studies.Num()
                        : routeTest        ? (frame >= 4800 || (nextFrame && frame >= nextFrame + 2))
                                           : frame == 415;
    if (finish)
    {
        UE_LOG(LogTemp, Display,
               TEXT("Flight checks: %d frames in %.2fs, minimum clearance %.2f m, peak vertical step %.2f m, eye "
                    "above ground %.2f m"),
               frame, FPlatformTime::Seconds() - startSeconds, lowestFlight, peakStep, nearestEye);
        if (!door.rag.survey.IsEmpty())
            FFileHelper::SaveStringToFile(door.rag.survey, *(proof / TEXT("recovery.csv")),
                                          FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
        if (!homes.snow.report.IsEmpty())
            FFileHelper::SaveStringToFile(homes.snow.report, *(proof / TEXT("impressions.csv")),
                                          FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
        if (!homes.ducks.trace.IsEmpty())
            FFileHelper::SaveStringToFile(homes.ducks.trace, *(proof / TEXT("paddling.csv")),
                                          FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
        if (!welcomeReport.IsEmpty())
            FFileHelper::SaveStringToFile(welcomeReport, *(proof / TEXT("neighbours.csv")),
                                          FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
        if (!door.pip.poses.IsEmpty())
            FFileHelper::SaveStringToFile(door.pip.poses, *(proof / TEXT("paws.csv")),
                                          FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
        if (!scarf.survey.IsEmpty())
            FFileHelper::SaveStringToFile(scarf.survey, *(proof / TEXT("silk.csv")),
                                          FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
        if (!hatShape.report.IsEmpty())
            FFileHelper::SaveStringToFile(hatShape.report, *(proof / TEXT("millinery.csv")),
                                          FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
        if (!skirt.report.IsEmpty())
            FFileHelper::SaveStringToFile(skirt.report, *(proof / TEXT("pleats.csv")),
                                          FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
        if (!skirt.patternProbe.IsEmpty())
            FFileHelper::SaveArrayToFile(
                TArrayView<const uint8>(reinterpret_cast<const uint8 *>(skirt.patternProbe.GetData()),
                                        skirt.patternProbe.Num() * sizeof(FVector3f)),
                *(proof / TEXT("cut.bin")));
        if (!skirt.surfaceProbe.IsEmpty())
            FFileHelper::SaveArrayToFile(
                TArrayView<const uint8>(reinterpret_cast<const uint8 *>(skirt.surfaceProbe.GetData()),
                                        skirt.surfaceProbe.Num() * sizeof(FVector3f)),
                *(proof / TEXT("seams.bin")));
        if (!scarf.triangles.IsEmpty())
            FFileHelper::SaveArrayToFile(
                TArrayView<const uint8>(reinterpret_cast<const uint8 *>(scarf.triangles.GetData()),
                                        scarf.triangles.Num() * sizeof(FVector3f)),
                *(proof / TEXT("silk.bin")));
        if (!FFileHelper::SaveStringToFile(flightReport, *(proof / TEXT("flight.csv")),
                                           FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
            UE_LOG(LogTemp, Error, TEXT("Could not write the flight report under %s"), *proof);
        if (audio.render)
            audio.save(proof / TEXT("wind.wav"));
        // Shipping has no console log. Record the actual selected Metal
        // path and completed material maps, and require this receipt in
        // addition to the independent image and flight checks.
        FString receipt = FString::Printf(TEXT("build=%s\nplatform=%s\nframes=%d\n"),
                                          UE_BUILD_SHIPPING ? TEXT("Shipping") : TEXT("Development"),
                                          *LexToString(GMaxRHIShaderPlatform), frame);
        if (slate.IsRenderingOffScreen())
            receipt += FString::Printf(TEXT("desktop_input_frames=%d\n"), desktopInputFrames);
        for (const TCHAR *key : {TEXT("r.AntiAliasingMethod"), TEXT("r.TSR.History.ScreenPercentage"),
                                 TEXT("r.MotionBlurQuality"), TEXT("r.RayTracing"), TEXT("r.VelocityOutputPass"),
                                 TEXT("r.ScreenPercentage"), TEXT("r.Shadow.MaxCSMResolution"),
                                 TEXT("r.SSR.Quality"), TEXT("r.ShadowQuality"), TEXT("r.PostProcessAAQuality"),
                                 TEXT("r.ViewDistanceScale"), TEXT("r.Nanite.MaterialBuffers.AsyncUpdates")})
        {
            if (auto *setting = IConsoleManager::Get().FindConsoleVariable(key))
                receipt += FString::Printf(TEXT("%s=%s\n"), key, *setting->GetString());
        }
#if WITH_EDITOR
        receipt += TEXT("editor=1\n");
#endif
        for (const auto &entry : mats)
        {
            auto *resource = entry.Value->GetMaterialResource(GMaxRHIShaderPlatform);
            // In the editor, on-demand permutations can remain unrequested.
            // Check the compiled shaders used for rendering on both paths.
            auto *map = resource ? resource->GetGameThreadShaderMap() : nullptr;
            int32 shaders = 0, pipelines = 0;
            if (map && map->IsValidForRendering())
                map->CountNumShaders(shaders, pipelines);
            bool ready = (shaders + pipelines) > 0 && (!FPlatformProperties::RequiresCookedData() ||
                                                       resource->IsGameThreadShaderMapComplete());
#if WITH_EDITOR
            // An unloaded permutation with no draw call in this study
            // has no frozen shader yet. Distinguish it from a compile
            // error. The cooked game must have every map in memory.
            if (!resource || !resource->GetCompileErrors().IsEmpty())
                ready = false;
            else if (!ready && !shaders && !pipelines)
            {
                receipt += FString::Printf(TEXT("deferred.%s=1\n"), *entry.Key);
                continue;
            }
#endif
            receipt += FString::Printf(TEXT("material.%s=%d\n"), *entry.Key, int(ready));
            receipt += FString::Printf(TEXT("shaders.%s=%d\n"), *entry.Key, shaders + pipelines);
        }
        if (!studies.IsEmpty())
        {
            receipt += FString::Printf(TEXT("study=%d\narrivals=%u\n"), still, uint32(homes.arrivals));
            UE_LOG(LogTemp, Display, TEXT("Study complete, %d captured frames"), still);
            FPlatformMisc::RequestExit(false);
        }
        if (routeTest)
        {
            bool passed = (simulationOnly || homes.arrivals == 63u) && target == 0 && nextFrame > 0 && !cruise &&
                          !hide && zoom == 1 && guide && lowestFlight > .36 && nearestEye > .21;
            receipt += FString::Printf(TEXT("route=%d\narrivals=%u\n"), int(passed), uint32(homes.arrivals));
            UE_LOG(LogTemp, Display, TEXT("Continuous route %s: deliveries, braking, free flight and Return"),
                   passed ? TEXT("PASS") : TEXT("FAIL"));
            FPlatformMisc::RequestExit(false);
        }
        if (!routeTest && studies.IsEmpty())
            receipt += FString::Printf(TEXT("deliveries=%d\n"), target);
        if (!FFileHelper::SaveStringToFile(receipt, *(proof / TEXT("result.txt")),
                                           FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
            UE_LOG(LogTemp, Error, TEXT("Could not write flight result under %s"), *proof);
    }
}

// Opt-in frame capture. Input files only select camera, coordinates and player
// buttons. No paths, commands or code are taken from the CSV.
void FValley::loadTakes()
{
    TArray<FString> rows;
    FFileHelper::LoadFileToStringArray(rows, *(proof / TEXT("takes.csv")));
    for (int r = 1; r < rows.Num(); r++)
    {
        TArray<FString> values;
        int columns = rows[r].ParseIntoArray(values, TEXT(","), false);
        if (columns < 20 || columns > 25)
            continue;
        auto number = [&](int i) { return FCString::Atod(*values[i]); };
        FTake t;
        t.origin = {number(0), number(1), number(2)};
        if (number(3))
            t.origin.Z += floorZ(t.origin.X, t.origin.Y);
        t.direction = number(4);
        t.speed = number(5);
        t.zoom = number(6);
        t.keys.steer = number(7);
        t.keys.lift = number(8);
        t.keys.rush = number(9) != 0;
        t.delay = int(number(10));
        t.bearing = number(11);
        t.tilt = number(12);
        // A negative radius in an offscreen study tracks the outgoing item.
        t.followMail = number(13) < 0.;
        t.distance = fabs(number(13));
        t.height = number(14);
        t.lens = number(15);
        t.swing = number(16);
        t.ui = int(number(17));
        t.warmup = FMath::Max(1, int(number(18)));
        t.length = FMath::Max(1, int(number(19)));
        if (columns >= 21)
            t.target = FMath::Clamp(int(number(20)), 0, route.Num());
        if (columns >= 22)
            t.plotLayers = FMath::Clamp(int(number(21)), 0, 7);
        if (columns >= 25)
            t.fixedHeading = number(24) != 0.;
        if (columns >= 24)
            t.omit = FMath::Clamp(int(number(23)), 0, 9);
        if (columns >= 23 && !values[22].IsEmpty())
        {
            TArray<FString> changes;
            values[22].ParseIntoArray(changes, TEXT("|"), true);
            for (const FString &change : changes)
            {
                TArray<FString> parts;
                change.ParseIntoArray(parts, TEXT(":"), false);
                if (parts.Num() != 2 && parts.Num() != 4)
                    continue;
                const FString &down = parts[1];
                FControlChange pulse;
                pulse.frame = FCString::Atoi(*parts[0]);
                if (pulse.frame < 0 || (!t.inputs.IsEmpty() && pulse.frame <= t.inputs.Last().frame))
                    continue;
                auto &k = pulse.keys;
                k.steer = int(down.Contains(TEXT("D"))) - int(down.Contains(TEXT("A")));
                k.lift = int(down.Contains(TEXT("U"))) - int(down.Contains(TEXT("Q")));
                k.glance = int(down.Contains(TEXT("X"))) - int(down.Contains(TEXT("Z")));
                k.forward = down.Contains(TEXT("W"));
                k.rush = down.Contains(TEXT("B"));
                k.brake = down.Contains(TEXT("S"));
                k.camera = down.Contains(TEXT("C"));
                k.music = down.Contains(TEXT("N"));
                k.detail = down.Contains(TEXT("V"));
                k.switchCruise = down.Contains(TEXT("F"));
                k.terrain = down.Contains(TEXT("G"));
                // P is the paper map. M with two deltas is an orbit.
                k.chart = down.Contains(TEXT("P"));
                k.hud = down.Contains(TEXT("H"));
                k.help = down.Contains(TEXT("T"));
                k.home = down.Contains(TEXT("R"));
                k.quit = down.Contains(TEXT("E"));
                k.again = down.Contains(TEXT("J"));
                k.pressed = k.interact = down.Contains(TEXT("I"));
                k.mount = down.Contains(TEXT("U"));
                // Historical takes encode actions. An @ take records actual
                // directional keys, with _ for Space. No desktop input.
                if (down.StartsWith(TEXT("@")))
                {
                    pulse.hardware = down;
                    k.mount = down.Contains(TEXT("_"));
                }
                k.pet = down.Contains(TEXT("K"));
                k.walkTurn = int(down.Contains(TEXT(">"))) - int(down.Contains(TEXT("<")));
                for (int i = 1; i <= 9; ++i)
                    if (down.Contains(FString::FromInt(i)))
                        k.launch = i;
                k.drag = down.Contains(TEXT("M"));
                if (k.drag && parts.Num() == 4)
                {
                    k.mouseX = FCString::Atod(*parts[2]);
                    k.mouseY = FCString::Atod(*parts[3]);
                }
                t.inputs.Add(pulse);
            }
        }
        studies.Add(MoveTemp(t));
    }
    if (studies.IsEmpty())
    {
        UE_LOG(LogTemp, Error, TEXT("No valid rows in takes.csv"));
        FPlatformMisc::RequestExit(false);
    }
}

// Paired, offscreen timing flights can omit a single rendering pass at
// a cut. Actor layout, plant placement and flight code are unchanged.
void FValley::isolate(int pass)
{
    if (omittedPass == pass)
        return;
    const TCHAR *names[] = {TEXT(""),     TEXT("Canopy"),  TEXT("Ground"),
                            TEXT("Tide"), TEXT("Cumulus"), TEXT("Hinterland")};
    auto change = [&](int id, bool restore) {
        if (!id)
            return;
        if (id < 6)
        {
            auto *surface = mats.Find(names[id]);
            if (!surface)
                return;
            TInlineComponentArray<UMeshComponent *> meshes(root);
            for (auto *part : meshes)
                if (part->GetMaterial(0) == *surface)
                    part->SetVisibility(restore);
        }
        else if (id == 6)
        {
            TInlineComponentArray<UDirectionalLightComponent *> lights(root);
            for (auto *light : lights)
                light->SetCastShadows(restore);
        }
        else
        {
            auto &post = cam->GetCameraComponent()->PostProcessSettings;
            if (id == 7)
            {
                post.bOverride_ScreenSpaceReflectionIntensity = !restore;
                post.ScreenSpaceReflectionIntensity = 0.f;
            }
            if (id == 8)
            {
                post.bOverride_AmbientOcclusionIntensity = !restore;
                post.AmbientOcclusionIntensity = 0.f;
            }
            if (id == 9)
            {
                post.bOverride_BloomIntensity = true;
                post.BloomIntensity = restore ? .318f : 0.f;
            }
        }
    };
    change(omittedPass, true);
    change(pass, false);
    omittedPass = pass;
}

FlightInput FValley::perform()
{
    // A side view is a second camera. Return the gameplay camera
    // before reading controls. In particular a landing inherits the
    // view heading that was active *before* the inspection shot.
    if (chaseLens > 0.)
    {
        cam->SetActorTransform(chaseTransform);
        cam->GetCameraComponent()->SetFieldOfView(chaseLens);
        pc->SetControlRotation(chaseTransform.Rotator());
        chaseLens = 0.;
    }
    if (!studies.IsValidIndex(take))
        return {};
    const auto &shot = studies[take];
    const bool arrivalLens = shot.ui == 25 || shot.ui == 26;
    const int setup = arrivalLens                        ? 9
                      : (shot.ui >= 22 && shot.ui <= 24) ? 4
                                                         : (shot.ui >= 10 ? shot.ui - 10 : shot.ui);
    if (!takeFrame)
    {
        // Replaying a few individual takes from a long cloth study
        // must put every gust back in phase. These offsets have no
        // effect outside the opt-in, offscreen study harness.
        FString leads;
        if (FParse::Value(FCommandLine::Get(), TEXT("StudyLeads="), leads))
        {
            TArray<FString> offsets;
            leads.ParseIntoArray(offsets, TEXT(":"), true);
            if (offsets.IsValidIndex(take))
            {
                clock = .0;
                const int ticks = FMath::Clamp(FCString::Atoi(*offsets[take]), 0, 1000000);
                for (int i = 0; i < ticks; ++i)
                    clock += studyStep;
            }
        }
        isolate(shot.omit);
        if (fieldLayers != shot.plotLayers)
        {
            fieldLayers = shot.plotLayers;
            for (auto &field : fields)
                showPlot(field.Value);
        }
        reading = false;
        chartTime = 0;
        settling = 0;
        lastLaunch = 0;
        target = shot.target;
        audio.delivered = target;
        audio.chime = 100.;
        notice = 0;
        hide = shot.ui <= 0 || shot.ui >= 10;
        legend = shot.ui == 2;
        idleTime = 10;
        instructions = 1;
        const bool actors = shot.ui != -1 && shot.ui != -4 && shot.ui != -5;
        rider.show(actors);
        pack->SetVisibility(actors);
        for (auto *part : {pilot, plume, silk, bonnet, wake, mist, stars, foam})
            part->SetVisibility(actors);
        warp(shot.origin, shot.direction, shot.speed, shot.zoom);
        door.orders.begin(setup >= 3, target);
        door.spills = door.dismounts = door.mounts = 0;
        if (setup == 3 || setup == 6 || setup == 10 || setup == 11 ||
            (setup == 9 && shot.target == PostalRound::PostOffice))
            door.start(*this, setup != 9 && setup != 11);
        else if (shot.ui == 27)
        {
            // Walking study at a surveyed position in the valley.
            // After this one start frame use the ordinary play controls.
            yaw = course = door.cameraYaw = door.bodyYaw = door.facingYaw = shot.direction;
            pos.Z = door.footHeight(*this, pos) + Doorstep::HipHeight;
            door.mode = Travel::Walking;
            door.broom = pos + (Z ^ forwardOf(yaw)) * 1.22;
            door.facing = FRotator(.0, yaw, .0);
        }
        else if (setup == 4 || setup == 8)
            door.orders.available = FMath::Min(route.Num(), target + 1);
        else if ((setup == 5 && target >= 1 && target < route.Num()) || setup == 9)
        {
            int sender = setup == 9 ? shot.target : door.orders.sender(target);
            const auto &post = homes.posts[sender];
            yaw = course = door.cameraYaw = door.bodyYaw = door.facingYaw = post.facing.Yaw;
            pos = post.feet - forwardOf(yaw) * (arrivalLens ? 8.563 : 1.719);
            pos.Z = floorZ(pos.X, pos.Y) + Doorstep::HipHeight;
            door.mode = Travel::Walking;
            door.broom = pos - (Z ^ forwardOf(yaw)) * .93;
            door.facing = post.facing;
        }
        if (shot.ui != -3)
            bloomWake.reset(clock);
        UE_LOG(LogTemp, Display, TEXT("Begin take %d at frame %d, first output %d"), take, frame, still);
    }
    if (shot.ui == 26 && takeFrame == 21 && homes.posts.IsValidIndex(shot.target))
        sendParcel(shot.target);
    if (shot.ui >= 10)
        hide = true;
    if (setup == 6 || setup == 8)
        return roundInputs(setup == 8);
    auto controls = shot.keys;
    if (takeFrame < shot.delay)
        controls.steer = controls.lift = 0;
    const FControlChange *held = nullptr;
    for (const auto &change : shot.inputs)
    {
        if (change.frame > takeFrame)
            break;
        held = &change;
        controls = change.keys;
        if (change.frame != takeFrame)
        {
            controls.music = controls.camera = controls.detail = controls.switchCruise = controls.terrain = false;
            controls.chart = controls.hud = controls.help = controls.home = false;
            controls.quit = controls.pressed = controls.mount = controls.again = false;
            controls.pet = false;
            controls.launch = 0;
        }
    }
    if (held && !held->hardware.IsEmpty())
    {
        const auto &keys = held->hardware;
        controls.directions(door.flying(), keys.Contains(TEXT("W")), keys.Contains(TEXT("S")),
                            keys.Contains(TEXT("A")), keys.Contains(TEXT("D")), keys.Contains(TEXT("_")),
                            keys.Contains(TEXT("Q")), keys.Contains(TEXT("^")), keys.Contains(TEXT("~")),
                            keys.Contains(TEXT("<")), keys.Contains(TEXT(">")));
    }
    if (!reading && !door.orders.chatting())
        controls.quit = false;
    return controls;
}

void FValley::recordShot()
{
    if (!studies.IsValidIndex(take))
    {
        audio.record = false;
        take++;
        return;
    }
    auto &shot = studies[take];
    if (shot.distance > 0)
    {
        double travel = sat(double(takeFrame - shot.warmup) / FMath::Max(1, shot.length - 1));
        // Use a fixed compass heading for a dolly across a turn.
        double heading = shot.fixedHeading ? shot.direction : yaw;
        FRotator view(shot.tilt, heading + shot.bearing + shot.swing * travel, roll * .18);
        V focus = (shot.ui < 0 && shot.speed == 0. ? shot.origin : pos) + Z * shot.height;
        if (shot.ui == -2)
        {
            // A fixed field camera looking across a marked strip 15 m
            // downrange. The courier and wake stay visible in this view.
            focus = shot.origin + forwardOf(shot.direction) * 15.;
            focus.Z = floorZ(focus.X, focus.Y) + shot.height;
        }
        if (shot.ui == -5 && homes.ducks.near)
        {
            const Paddler &tracked = homes.ducks.family[shot.target % Brood::Count];
            // Frame from the actual flock. The observer never steers it.
            focus = tracked.at + tracked.flow * studyStep + Z * shot.height;
            if (shot.target == Brood::Count)
            {
                focus = V::ZeroVector;
                for (const auto &bird : homes.ducks.family)
                    focus += bird.at + bird.flow * studyStep;
                focus = focus / double(Brood::Count) + Z * shot.height;
            }
        }
        if (shot.ui == 19 || shot.ui == 25 || shot.ui == 26)
        {
            const auto &post = shot.target == PostalRound::PostOffice ? keeper : homes.posts[shot.target];
            view = FRotator(shot.tilt, (post.feet - pos).Rotation().Yaw + shot.bearing + shot.swing * travel, .0);
            focus = post.feet + Z * (post.person.rest(post.person.skull).Z + shot.height);
        }
        if (shot.ui == 20)
        {
            const double aim = shot.fixedHeading ? shot.direction : door.pip.yaw + 180.;
            view = FRotator(shot.tilt, aim + shot.bearing + shot.swing * travel, .0);
            focus = door.pip.pos + Z * shot.height;
            if (!shot.fixedHeading)
                focus += forwardOf(door.pip.yaw) * .174;
        }
        // A pad-relative camera separates Pip's performance from the
        // roll of the broom. The second lens leaves the horizon level.
        if (shot.ui == 22 || shot.ui == 23)
        {
            const FQuat rotation = pilot->GetComponentQuat();
            const FQuat mountLens = shot.ui == 22 ? rotation : FRotator(.0, yaw, .0).Quaternion();
            // recordShot runs before the kitten update. Use this frame's
            // moving seat, not last frame's position two metres behind.
            focus = pilot->GetComponentTransform().TransformPosition(
                        100. * (Kitten::saddle() + V(-.031, .0, shot.height))) *
                    .01;
            view =
                (mountLens * FRotator(shot.tilt, shot.bearing + shot.swing * travel, .0).Quaternion()).Rotator();
        }
        if (shot.ui == 24)
        {
            // A shaft-relative macro lens keeps both gloves at the
            // centre during a dive and a hard flare.
            focus =
                pilot->GetComponentTransform().TransformPosition(100. * (Livery::shaft(.347) + Z * shot.height)) *
                .01;
            view = (pilot->GetComponentQuat() *
                    FRotator(shot.tilt, shot.bearing + shot.swing * travel, .0).Quaternion())
                       .Rotator();
        }
        if (shot.followMail && homes.recipient >= 0 && homes.parcelAge > 0.)
            focus = homes.parcelPath((homes.parcelAge + studyStep) / homes.parcelDuration) + Z * shot.height;
        V eye = focus - view.Vector() * shot.distance;
        // A fixed inspection lens can get closer to a window or barrel
        // than the flying chase camera's wing clearance allows.
        double ground = shot.ui == -5   ? avoid(eye, .131) + .277
                        : shot.ui == -4 ? floorZ(eye.X, eye.Y) + .24
                                        : (door.flying() ? avoid(eye, .13) : door.footHeight(*this, eye)) + .518;
        if (eye.Z < ground)
        {
            eye.Z = ground;
            view.Pitch = (focus - eye).Rotation().Pitch;
        }
        aimError = 0;
        chaseTransform = cam->GetActorTransform();
        chaseLens = cam->GetCameraComponent()->FieldOfView;
        cam->SetActorLocationAndRotation(eye * 100, view);
        cam->GetCameraComponent()->SetFieldOfView(shot.lens);
        // Opt in on a close study. A fixed lens on the tripod keeps
        // the focus plane on the subject even when the unseen chase
        // camera is looking across the valley to the next destination.
        static const bool closeLens = FParse::Param(FCommandLine::Get(), TEXT("PortraitGlass"));
        if (closeLens)
        {
            auto &optics = cam->GetCameraComponent()->PostProcessSettings;
            optics.bOverride_DepthOfFieldFstop = true;
            optics.bOverride_DepthOfFieldFocalDistance = true;
            optics.DepthOfFieldFstop = 3.46;
            optics.DepthOfFieldFocalDistance = FMath::Max(41., 100. * V::Dist(focus, eye));
        }
        pc->SetControlRotation(view);
        sky->SetWorldLocation(eye * 100);
    }
    if (takeFrame == 0)
        cam->GetCameraComponent()->NotifyCameraCut();
    audio.record = takeFrame >= shot.warmup;
    const int index = takeFrame - shot.warmup;
    audio.atInPoint = index == 0;
    audio.atOutPoint = index == shot.length - 1;
    // A one-frame picture still owns a packet. Ease the cut at
    // sample resolution, leaving that packet audible for audio tests.
    audio.takeFade =
        shot.length < 4 ? double(audio.record) : sat((index + 1.) / 2.) * sat((shot.length - index) / 2.);
    if (!simulationOnly && takeFrame >= shot.warmup)
        FScreenshotRequest::RequestScreenshot(proof / FString::Printf(TEXT("study-%05d.png"), still++), false,
                                              false);
    if (++takeFrame >= shot.warmup + shot.length)
    {
        take++;
        takeFrame = 0;
    }
}
