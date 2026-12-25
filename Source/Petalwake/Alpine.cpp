#include "Alpine.h"
#include "Valley.h"
#include "Engine/GameViewportClient.h"
#include "RidgeShade.h"
#include "Airspace.h"
#include "Woodland.h"

using namespace Spring;

UMaterialInterface *FValley::material(const TCHAR *name)
{
    if (auto **found = mats.Find(name))
        return *found;
    auto *mat = LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/%s.%s"), name, name));
    if (!mat)
        UE_LOG(LogTemp, Fatal, TEXT("Missing Petalwake material %s"), name);
    mats.Add(name, mat);
    return mat;
}
UMaterialInstanceDynamic *FValley::dynamic(const TCHAR *name)
{
    auto *mat = UMaterialInstanceDynamic::Create(material(name), root);
    mats.Add(name, mat);
    return mat;
}
void FValley::start(UWorld *levelWorld)
{
    world = levelWorld;
    if (FParse::Param(FCommandLine::Get(), TEXT("NativeDetail")))
        setDetail(true);
    readTerrain();
    snowbed.load();
    root = world->SpawnActor<AActor>();
    pc = world->GetFirstPlayerController();
    cam = world->SpawnActor<ACameraActor>();
    auto *lens = cam->GetCameraComponent();
    lens->SetConstraintAspectRatio(false);
    lens->bOverrideAspectRatioAxisConstraint = true;
    lens->SetAspectRatioAxisConstraint(EAspectRatioAxisConstraint::AspectRatio_MaintainYFOV);
    auto &post = cam->GetCameraComponent()->PostProcessSettings;
    post.bOverride_AutoExposureBias = true;
    post.AutoExposureBias = -.2f;
    post.bOverride_MotionBlurAmount = true;
    post.MotionBlurAmount = .22f;
    post.bOverride_BloomIntensity = true;
    post.BloomIntensity = .318f;
    post.bOverride_ColorContrast = true;
    post.ColorContrast = FVector4(1, 1, 1, 1.077);
    post.bOverride_ColorSaturation = true;
    post.ColorSaturation = FVector4(1.019, .991, 1.022, 1.063);
    post.bOverride_VignetteIntensity = true;
    post.VignetteIntensity = .28;
    pc->bAutoManageActiveCameraTarget = false;
    pc->SetViewTarget(cam);
    if (FParse::Param(FCommandLine::Get(), TEXT("RenderOffscreen")))
    {
        // The study player supplies its own controls. No desktop input
        // should reach this viewport, even if the user changes windows.
        if (auto *viewport = world->GetGameViewport())
            viewport->SetIgnoreInput(true);
    }
    else
        pc->SetInputMode(FInputModeGameOnly());
    auto *sun = comp<UDirectionalLightComponent>();
    sun->SetMobility(EComponentMobility::Movable);
    sun->SetWorldRotation(FRotator(-24, 126.6, 0));
    sun->SetIntensity(7.03);
    sun->SetLightColor(C(1, .828, .658));
    sun->SetDynamicShadowDistanceMovableLight(25400);
    sun->SetDynamicShadowCascades(4);
    auto *dome = comp<USkyLightComponent>();
    dome->SetMobility(EComponentMobility::Movable);
    dome->SourceType = SLS_SpecifiedCubemap;
    dome->SetCubemap(LoadObject<UTextureCube>(nullptr, TEXT("/Game/Sky.Sky")));
    dome->SetIntensity(.945);
    auto *fog = comp<UExponentialHeightFogComponent>();
    fog->SetFogDensity(.00296);
    fog->SetFogHeightFalloff(.042);
    fog->SetFogInscatteringColor(C(.39, .61, .89));
    fog->SetStartDistance(4800);
    fog->SetFogCutoffDistance(2650000);
    fog->SetWorldLocation(Z * 27000);
    firmament = dynamic(TEXT("Firmament"));
    sky = make(TEXT("Firmament"), false);
    Geo cloud;
    cloud.oval(V::ZeroVector, V(39000), C::White, 32);
    cloud.upload(sky);
    seedClouds(*this);
    if (!FParse::Param(FCommandLine::Get(), TEXT("NoAirlight")))
    {
        // This small inside-out box supplies one ray per pixel. The
        // scene depth decides where the scattering integral stops.
        shafts = dynamic(TEXT("Airlight"));
        auto *sunbeams = make(TEXT("Airlight"), false);
        sunbeams->SetHiddenInSceneCapture(true);
        sunbeams->SetTranslucentSortPriority(-12);
        Geo shell;
        shell.box(V::ZeroVector, V(1.3), C::White);
        for (int i = 0; i < shell.i.Num(); i += 3)
            Swap(shell.i[i], shell.i[i + 1]);
        shell.upload(sunbeams);
        sunbeams->AttachToComponent(cam->GetCameraComponent(),
                                    FAttachmentTransformRules::SnapToTargetNotIncludingScale);
    }
    if (!cloudShells.IsEmpty())
    {
        shadeClouds = dynamic(TEXT("Daylight"));
        sun->SetLightFunctionMaterial(shadeClouds);
        sun->SetLightFunctionFadeDistance(581000.f);
        sun->SetLightFunctionDisabledBrightness(1.f);
    }
    pos.Z = floorZ(pos.X, pos.Y) + 2.2;
    dynamic(TEXT("Ground"));
    dynamic(TEXT("Firn"));
    dynamic(TEXT("Foundry"));
    dynamic(TEXT("Causeway"));
    places();
    door.porch.build(*this);
    treeShade.SetNumZeroed(Width * Width);
    stone();
    scree();
    treeWind = dynamic(TEXT("Canopy"));
    flowerWind = dynamic(TEXT("Breeze"));
    grassWind = dynamic(TEXT("Verdure"));
    takeSoundings();
    grove();
    oldGrowth(*this);
    homes.paving.soil.settle(*this);
    bakeContacts();
    TArray<FTransform> shingle;
    TArray64<uint8> shoreSurvey;
    shoreline(shingle, shoreSurvey);
    RidgeShade shade;
    land(shade);
    rapids();
    understory();
    nursery();
    seaGate(shade);
    soundShore(shoreSurvey);
    shoreSurvey.Empty();
    shade.bind(shadeClouds, tide, shafts);
    riverbanks(shingle);
    treeShade.Empty();
    courier();
    door.pip.cast(*this);
    FString capture;
    // Image studies opt in per take. Keep the free-flight benchmarks
    // comparable across releases, with a full mailbag at the meadow.
    if (!FParse::Value(FCommandLine::Get(), TEXT("ProofDir="), capture) &&
        !FParse::Param(FCommandLine::Get(), TEXT("Seaside")))
        door.start(*this, true);
    audio.score.enabled = !FParse::Param(FCommandLine::Get(), TEXT("NoScore"));
    audio.hearFoley = !FParse::Param(FCommandLine::Get(), TEXT("NoFoley"));
    if (!FParse::Param(FCommandLine::Get(), TEXT("NoSound")))
    {
        auto *source = comp<UAudioComponent>();
        air = NewObject<USoundWaveProcedural>(source);
        air->SetSampleRate(ValleyAudio::SampleRate);
        air->NumChannels = 2;
        air->Duration = INDEFINITELY_LOOPING_DURATION;
        source->SetSound(air);
        mix(.016);
        source->Play();
    }
    if (FParse::Param(FCommandLine::Get(), TEXT("Seaside")))
    {
        warp({1420, -34, 1.05}, 166, 26);
    }
    UE_LOG(LogTemp, Display, TEXT("Petalwake valley ready"));
}
AAlpineMode::AAlpineMode()
{
    PrimaryActorTick.bCanEverTick = true;
    DefaultPawnClass = nullptr;
    HUDClass = APostalHUD::StaticClass();
}
void AAlpineMode::BeginPlay()
{
    Super::BeginPlay();
    // A first run on a new Mac may need the app container before the
    // host can stage camera cuts. No level or viewport input is required.
    if (FParse::Param(FCommandLine::Get(), TEXT("PrepareProof")) &&
        FParse::Param(FCommandLine::Get(), TEXT("RenderOffscreen")))
    {
        FPlatformMisc::RequestExit(false);
        return;
    }
    Valley = new FValley;
    Valley->start(GetWorld());
}
void AAlpineMode::Tick(float dt)
{
    Super::Tick(dt);
    if (!Valley)
        return;
    int count = Valley->simulationOnly ? 160 : 1;
    for (int i = 0; i < count && !IsEngineExitRequested(); i++)
        Valley->move(dt);
}
void AAlpineMode::EndPlay(const EEndPlayReason::Type reason)
{
    if (Valley)
        Valley->setDetail(false);
    delete Valley;
    Valley = nullptr;
    Super::EndPlay(reason);
}
