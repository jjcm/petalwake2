#pragma once
#include "Alpine.h"
#include "ProceduralMeshComponent.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Engine/TextureCube.h"
#include "Engine/Canvas.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "Materials/MaterialInterface.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundWaveProcedural.h"
#include "Components/AudioComponent.h"
#include "UnrealClient.h"
#include "Misc/Paths.h"

#include "Watershed.h"
#include "Paving.h"
#include "Snowfield.h"
#include "Snowbed.h"
#include "Riding.h"
#include "Ensemble.h"
#include "Doorstep.h"
#include "Hem.h"
#include "DrapeShell.h"
#include "LookAround.h"
#include "SeaArch.h"
#include "Downwash.h"
#include "FlowerTrail.h"
#include "Spindrift.h"
#include "Surf.h"
#include "FirstPost.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Components/InstancedStaticMeshComponent.h"

using namespace Spring;
class USceneCaptureComponent2D;

namespace Spring
{
struct RidgeShade;
} // namespace Spring

struct FMeadowPlot
{
    TArray<UInstancedStaticMeshComponent *> groups;
    TArray<Bud> buds;
    bool hasGrass = false;
};
struct FlightInput
{
    double steer = 0., lift = 0.;
    double walkTurn = 0.;
    bool interact = false, pressed = false, mount = false, pet = false;
    double glance = 0., mouseX = 0., mouseY = 0.;
    bool drag = false, detail = false, music = false;
    bool chart = false;
    int launch = 0;
    bool forward = false, brake = false, rush = false;
    bool switchCruise = false, hud = false, help = false, camera = false, terrain = false, home = false,
         again = false, quit = false;

    // The same key changes role when the rider steps off. Bind on
    // consumption, including a key already held through the transition.
    void directions(bool airborne, bool w, bool s, bool a, bool d, bool space, bool q,
                    bool up = false, bool down = false, bool left = false, bool right = false, bool ctrl = false)
    {
        steer = int(d || (airborne && right)) - int(a || (airborne && left));
        walkTurn = airborne ? 0. : int(right) - int(left);
        lift = airborne ? int(s || up) - int(w || down || ctrl) : 0.;
        forward = airborne ? space : w || up;
        brake = airborne ? q : s || down;
    }
};

struct FControlChange
{
    int frame = 0;
    FString hardware;
    FlightInput keys;
};

struct FTake
{
    V origin = V::ZeroVector;
    double direction = 0, speed = 0, zoom = 1;
    FlightInput keys;
    TArray<FControlChange> inputs;
    bool followMail = false, fixedHeading = false;
    int delay = 0, ui = 0, warmup = 0, length = 1, target = 0, plotLayers = 7, omit = 0;
    double bearing = 0, tilt = 0, distance = 0, height = 0, lens = 0, swing = 0;
};
struct FoamNode
{
    V p, side;
    double age, load, distance;
    int run;
};
struct WaterEntry
{
    V origin = V::ZeroVector, axis = X;
    double age = 10., power = 0., fall = 0., glide = 0.;
    bool armed = true;
};
struct SeaRock
{
    V centre, axis;
    double halfLength, halfWidth, crest;
};

// Short, independent returns from the sea arch's two flanks. Keep the
// memory out of the frame allocations and start empty after a cut.
struct ArchEcho
{
    static constexpr int Size = 16384;
    TArray<float> history;
    double delay[2] = {}, colour[2] = {}, rumble[2] = {}, azimuth = 0, inside = 0;
    int cursor = 0;
    void reflect(double (&stereo)[2], double position, double width, double cover);
};

struct ValleyAudio
{
    // Age is advanced by sound samples, independently of how many
    // movement substeps or device callbacks happen in a video frame.
    struct Foley
    {
        struct SoleStrike
        {
            double age = 8., pitch = 1., force = 1., side = 0., rug = 0., powder = 0.;
            bool board = false;
        } shoes[3];
        int steps = 0;
        struct Turf
        {
            double age = 1., pitch = 0., force = 0., pan = 0.;
        } hits[4];
        int contacts = 0;
        struct PalmStrike
        {
            double time = 1., pitch = 1., gain = 0., pan = 0., lastReceipt = 10.;
        } bravo, snowsun;
        double lastContact = -1., grit = 0., glide = 0., rubbing = 0., swish = 0.;
        V lastPalm = V::ZeroVector;
        bool brushing = false;
        void strike(double time, double force, double pitch, double balance);
        double landing = 8., cloth = 8., power = 0., roll = 0.;
        double recall = 8., recallPan = 0., lastRecall = -1.;
        double gift = 8., tag = 8., mew = 8., purr = 8., phase = .0;
        double tagPan = 0., tagGain = 0., catPan = 0., voice = 1.;
        // The fire has its own sequence of pops. Entering the cottage
        // must never change the random stream of the valley sound bed.
        FRandomStream coals{17314};
        double shelter = 0., inside = 0., stove = 0., heat = 0., hearthSide = 0., hearthPan = 0.;
        double pop = 0., popAge = 1., popPitch = 1., popGain = 0., ember = 0.;
        bool mounting = false;
        void step(bool board, double pace, double foot, double rug = 0., double powder = 0.);
        void spring(bool mount);
        void impact(double force, bool tumble);
        void call(double delay, double pitch);
        void prepare(const FValley &world, V right, double dt);
        void sample(double (&stereo)[2], const ValleyAudio &air, double stepTime);
    } foley;
    bool hearFoley = true;
    static constexpr int SampleRate = 48000;
    FRandomStream random{41251};
    double wind[2] = {}, low[2] = {}, body[2] = {}, shore[2] = {}, wash[2] = {}, hiss[2] = {}, whistle[2] = {};
    double glide = 0, river = 0, wet = 0, pan = 0, airflow = 0, land = 0, magic = 0, turn = 0, flutter = 0;
    double seconds = 0, chime = 200, phase = 0, chorus = 0, takeFade = 1;
    struct LandingStage
    {
        double peep[2] = {}, hull[2] = {}, stir = 0., startleTime = 9.;
        bool alert = false;
    } dock;
    double fall[2] = {}, surfBass[2] = {}, thunder[2] = {}, cascadeMid[2] = {};
    double rigging[2] = {}, gulls[2] = {}, belfry[2] = {}, bellAge = 40;
    double hinge = 0, rushAge = 4;
    double plungeAge = 4, plunge = 0;
    double foldAge = 10, quiet = 0;
    double veil = 0, condenser[2] = {};
    ArchEcho arch;
    FirstPost score;
    bool inRush = false;
    int delivered = 0;
    bool render = false, record = true, atInPoint = false, atOutPoint = false;
    TArray<int16> samples;
    void save(const FString &filename);
};

struct PostBox
{
    V box, mast;
    FRotator facing;
    // The resident's feet stay planted. All joint positions are in metres.
    V feet, neck;
    PlayerRig person;
    double speaking = 0., offering = 0., turn = 0., phrase = 9.;
    double glance = 0., lookUp = 0., approach = 10., receipt = 10., passProgress = 2.;
    bool arrived = false, collected = false;
    void resetActor()
    {
        glance = lookUp = speaking = offering = turn = 0.;
        approach = receipt = phrase = 10.;
        passProgress = 2.;
        arrived = collected = false;
    }
    FQuat stance() const { return facing.Quaternion() * FQuat(Z, UE_PI + FMath::DegreesToRadians(turn)); }
    void greet(V rider, double clock, double dt, int index);
};
struct CoastalGull
{
    M *mesh = nullptr;
    double rise = 0., up = 0.;
};
struct FValley;
// World coordinates in metres over the sheltered water below the quay.
struct Paddler
{
    UStaticMeshComponent *mesh = nullptr;
    UMaterialInstanceDynamic *down = nullptr;
    V at = V::ZeroVector, flow = V::ZeroVector;
    double yaw = 0., gaze = 0., turn = 0., dip = 0., nod = 0., size = 1., stroke = 0.;
    C look = C::Black, glide = C::Black, facing = C::Black;
};
struct Brood
{
    static constexpr int Count = 5;
    Paddler family[Count];
    TArray<V> course;
    V away = Y;
    double age = 0., lap = 0., alarm = 0.;
    bool near = false;
    FString trace;
    void paddle(FValley &valley, double dt);
};
struct FVillage
{
    Workshop::Approach paving;
    Workshop::Snowfield snow;
    TArray<V> smokestacks;
    TArray<V> seabirds;
    CoastalGull rookery[5];
    Brood ducks;
    TArray<FTransform> gardens[8];
    TArray<FTransform> vines[3];
    TArray<PostBox> posts;
    M *sails = nullptr, *lens = nullptr, *pennants = nullptr, *smoke = nullptr, *skiff = nullptr;
    M *ribbon = nullptr, *magic = nullptr, *birds = nullptr, *mooringLines = nullptr;
    UStaticMeshComponent *parcel = nullptr, *packages[6] = {};
    V launch = Y, outgoing = V::ZeroVector, incoming = V::ZeroVector;
    uint32 arrivals = 0;
    V parcelPath(double fraction) const
    {
        double f = sat(fraction), q = 1. - f;
        return source * (q * q * q) + outgoing * (3. * q * q * f) + incoming * (3. * q * f * f) +
               posts[recipient].box * (f * f * f);
    }
    double heading = 0., spin = 1.;
    FRotator mill;
    V mooring = V::ZeroVector, source = V::ZeroVector;
    int recipient = -1;
    double parcelAge = 12, parcelDuration = 1;
};
// Keep the collar, the actual shoulder seam, the sleeve and the moving
// satchel in the same frame as the silk solver, including while banking.
struct ScarfFit
{
    V seat, shoulder, elbow, pack;
    FQuat spine, bag;
    V tie;
    V skull;
    FQuat gaze;
    V wrist;
    DrapeShell skirt;
    double rolling;
    void interpolate(const ScarfFit &from, double t);
    V outside(V point, double clearance) const;
    V guide(double s, double sign, double airflow) const;
};
struct RibbonState
{
    static constexpr int Links = 18;
    V node[Links + 1], previous[Links + 1];
    double lastDt = 1. / 120;
    bool pinned = false;
    void solve(const ScarfFit &fit, V gravity, double reach, double dt, double air, double turn, double sign,
               double seconds, double rise, V crossWind);
    V at(double t) const;
};
struct SilkSurface;
struct Silk
{
    TSharedPtr<SilkSurface> panel;
    FString survey;
    TArray<FVector3f> triangles;
    bool solve(const ScarfFit &fit, V gravity, V air, double dt, double speedLoad, double turn, double seconds,
               double rise, bool reset, bool testing);
    V at(int sheet, double t, double across) const;
};
struct FeltSurface;
struct HatForm
{
    TSharedPtr<FeltSurface> surface;
    // Free-flight state is in valley space, independent of the roll.
    V floating = V::ZeroVector, drift = V::ZeroVector, prior = V::ZeroVector;
    FQuat attitude = FQuat::Identity;
    V spinAxis = V::ZeroVector;
    double gap = 0., restTime = 0.;
    int skips = 0;
    bool loose = false;
    void guidePalm(Posture &pose, const PlayerRig &actor, double time) const;
    V carry(V &at, FQuat &angle, const FTransform &root, const FValley &valley, V velocity, V air, double dt,
            bool reset);
    V curl = V::ZeroVector, scallop = V::ZeroVector, wave = V::ZeroVector;
    V tip = V::ZeroVector, crease = V::ZeroVector;
    FString report;
    void step(FQuat frame, V velocity, V localWind, double load, double gust, double turn, double clock,
              double dt, bool reset, bool testing);
};
struct FValley : Terrain
{
    UWorld *world;
    AActor *root;
    APlayerController *pc;
    ACameraActor *cam;
    M *sky, *pilot, *wake, *silk;
    PlayerRig rider;
    RidingSkirt skirt;
    M *plume;
    RidingLeg legs[2];
    double toeRoom = 0, legError = 0, armError = 0, waveAmount = 0;
    UStaticMeshComponent *pack = nullptr;
    M *bonnet;
    RibbonState streamers[2];
    Silk scarf;
    HatForm hatShape;
    Brush brush;
    V lastTip = V::ZeroVector, lastBrim = V::ZeroVector;
    UMaterialInstanceDynamic *feltWind = nullptr, *rushWind = nullptr;
    TArray<UV> seamXY, seamZ;
    V coatWind = V::ZeroVector;
    double packSway = 0, packVelocity = 0, packLift = 0, packLiftRate = 0;
    M *mist, *stars, *foam;
    UMaterialInstanceDynamic *tide = nullptr, *cloudLight = nullptr;
    TArray<uint8> skywater;
    UMaterialInstanceDynamic *shadeClouds = nullptr;
    UMaterialInstanceDynamic *shafts = nullptr;
    UMaterialInstanceDynamic *firmament = nullptr;
    TArray<M *> cloudShells;
    V weatherShift = V::ZeroVector;
    FRandomStream cloudSeed{88331};
    double moisture = 0, fragments = 0;
    UTexture2D *wakeData = nullptr;
    USceneCaptureComponent2D *mirror = nullptr;
    bool reflected = false;
    void prepareReflection();
    void reflectionTile(int x, int y);
    void reflectShore();
    M *spindrift = nullptr, *droplets = nullptr;
    TArray<SeaRock> breakers;
    CoastalWaves rollers;
    struct ImpactSite
    {
        V anchor, face;
        C light;
        double rate, phase, otherRate, otherPhase, amplitude, interference;
    };
    TArray<ImpactSite> swash;
    SeaArch arch;
    Snowbed snowbed;
    void seaGate(RidgeShade &sun);
    void seedLedges(const Geo &stone);
    void shoreline(TArray<FTransform> &shingle, TArray64<uint8> &map);
    void soundShore(const TArray64<uint8> &map);
    void riverbanks(const TArray<FTransform> &shingle);
    void seaMist(Geo &vapor, Geo &spray, V eye, V up, V right, V normal);
    void rapids();
    void sprayPlumes();
    void takeSoundings();
    void churn(double dt, double load, V dir);
    double tuck = 26, look = 0, turnLag = 0, scarfLift = 0;
    Geo cloth;
    void animate(double dt);
    TMap<FString, UMaterialInterface *> mats;
    FRandomStream rng{7643};
    V pos = V(-680, -280, 0), lastCam = V::ZeroVector;
    double yaw = 15.54, pitch = 0, roll = 0, speed = 0, clock = 0, dist = 0, notice = 0, zoom = 1;
    bool cruise = false, hide = false, guide = true, legend = false;
    bool nativeDetail = false;
    bool reading = false;
    double chartTime = 0, settling = 0;
    int lastLaunch = 0;
    double instructions = 1, idleTime = 10, hintTime = 0;
    FString hint;
    int target = 0;
    TArray<Stop> route;
    TArray<Fleck> flies;
    Spindrift dust;
    void liftDust(double dt, V direction, bool wet, double force, double leaf, double snow, double meadow);
    TArray<FoamNode> track;
    WaterEntry impact;
    double pathLength = 0, sprayLoad = 0, slip = 0, streaks = 0;
    int run = 0;
    bool touching = false;
    FRandomStream gusts{894};
    TMap<FIntPoint, TArray<OrchardCrown>> crowns;
    FRandomStream orchardWind{9656};
    double branchAir = 0.;
    void stirCrowns(double dt, V across);
    void mix(double dt);
    static constexpr int PlotExtent = 20;
    struct ScreeFoot
    {
        V origin;
        double along, across;
        V axis;
        bool inside(V rootPoint) const
        {
            V d = rootPoint - origin;
            double a = d | axis, b = d | (Z ^ axis);
            return along * a * a + across * b * b < 1.;
        }
    };
    TMap<FIntPoint, TArray<ScreeFoot>> talus;
    TArray<FTransform> cordwood;
    struct StoneCourse
    {
        V left, right;
        int address;
    };
    TArray<StoneCourse> courses;
    // Shape and footprint of detached stones, shared by the collision and render passes.
    TArray<FTransform> waterworn;
    // Construction only. Reuse the exact stone transforms when
    // intersecting the river surface. Released after baking the wakes.
    TMap<FName, TArray<FTransform>> riverShoes;
    // A cell contains one bit per mesh family. A single instanced batch
    // has a valley-sized bound and cannot predict a close pass on its own.
    TArray<TArray<UTexture2D *>> forestMaps;
    TMap<FIntPoint, uint64> forestTiles;
    V previousGlade = V::ZeroVector;
    double glanceAt = -1.;
    bool inspectMaps = false;
    void approachGlade();
    void scree();
    TMap<FIntPoint, FMeadowPlot> fields;
    TArray<FMeadowPlot> reservePlots;
    TArray<UInstancedStaticMeshComponent *> plants;
    TArray<uint8> treeShade;
    TArray64<uint8> footings;
    void groundContacts(const Geo &mesh, V location, const FRotator &bearing, int siteIndex);
    void rootShadow(V center, double radius);
    void bakeContacts();
    FIntPoint fieldOrigin = FIntPoint::ZeroValue;
    bool plotComplete = false, aboveField = false;
    UMaterialInstanceDynamic *treeWind = nullptr, *flowerWind = nullptr, *grassWind = nullptr;
    UMaterialInstanceDynamic *gardenWind = nullptr;
    TArray<UMaterialInstanceDynamic *> lowLeaves;
    Downwash downwash;
    FlowerTrail bloomWake;
    UTexture2D *bentStems = nullptr;
    V bendGrid = V::ZeroVector;
    int bendSlice = 0;
    V windTrail = V::ZeroVector, oldVelocity = V::ZeroVector;
    void pressGrass(V a, V b, double end, double dt);
    struct FSeedBatch;
    void gatherSeeds(FSeedBatch &batch) const;
    void plantSeeds(const FSeedBatch &batch);
    int fieldLayers = 7;
    void showPlot(FMeadowPlot &plot);
    void nursery();
    void windowGardens();
    void gust(double dt);
    USoundWaveProcedural *air = nullptr;
    ValleyAudio audio;
    double rnd(double a = 0, double b = 1) { return rng.FRandRange(a, b); }
    template <class T> T *comp()
    {
        auto *a = NewObject<T>(root);
        root->AddInstanceComponent(a);
        a->RegisterComponent();
        return a;
    }
    M *make(const TCHAR *name, bool shadow = true)
    {
        M *a = comp<M>();
        a->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        a->SetCastShadow(shadow);
        a->SetMaterial(0, material(name));
        // A water surface must never sample its own render target
        // while the view across the opposite bank is being rendered.
        if (tide && a->GetMaterial(0) == tide)
            a->SetHiddenInSceneCapture(true);
        return a;
    }

    TMap<FIntPoint, TArray<Obstacle>> obstacles;
    void obstacle(V a, double radius, double top, bool tree = false);
    double avoid(V p, double reach = 0., bool includeTrees = true) const;
    struct Overflight
    {
        static constexpr double None = -10000.;
        static constexpr double Response = 4.63;
        static constexpr double HighClearance = 1.68;
        double floor = None, age = 0., returnZ = None;
        bool active() const { return floor != None; }
        bool above() const { return returnZ != None; }
        void follow(double base, double crest, double travel, double dt);
    } overflight;
    double approachFloor(double ground, double travel, double room) const;
    UMaterialInterface *material(const TCHAR *name);
    UMaterialInstanceDynamic *dynamic(const TCHAR *name);
    UStaticMesh *prototype(const TArray<Geo> &lods, const TArray<float> &sizes, const TCHAR *name);
    UInstancedStaticMeshComponent *instances(UStaticMesh *mesh, bool shadows, int endDistance);
    void land(RidgeShade &sun);
    void stone();
    void grove();
    void understory();
    FVillage homes;
    PostBox keeper;
    Doorstep door;
    void village(double dt);
    void sendParcel(int stopIndex);
    void harbor();
    void moor();
    void birdLife(double dt);
    void places();
    void meadow();
    void courier();
    void effects(double dt, bool wet, double alt);
    void start(UWorld *levelWorld);
    FString proof;
    int frame = 0;
    void inspect();
    void move(float delta);
    FlightInput keyboard() const;
    void setDetail(bool native);
    bool readChart(FlightInput &keys, double dt);
    void toggle(const FlightInput &keys);
    double bootEdges(V center, V *touch = nullptr) const;
    double hullFloor(V center) const;
    void fly(const FlightInput &keys, double dt);
    void chase(double dt, V travel);
    void deliver(V before, double dt);
    void warp(V destination, double heading, double runSpeed = 0, double pullBack = 1);
    double liftSpeed = 0, yawRate = 0, course = 15.54, rollSpeed = 0, clearance = 2.2, boost = 0, boundary = 0;
    double steerHold = 0, liftHold = 0, liftTrim = 0, turnArc = 0;
    struct LevelOut
    {
        double angle = 0., clock = 0., duration = 0., attitude = 0.;
        bool active() const { return clock < duration; }
    } levelOut;
    double camPitch = -6, camYaw = 15.54, camRoll = 0, camDist = 5.85, camFov = 73, aimPitch = -6;
    double armPitch = -6, chaseWater = 0, aimError = 0, lastSample = 0;
    double crestView = 0, crestAngle = 0, skyView = 0, fieldView = 0, shoulder = 0, shoulderRate = 0;
    double measuredSpeed = 0, altitude = 0, acceleration = 0, coverHeight = -10000, canopy = 0;
    double headwall = 0, freeSpeed = 150;
    LookAround orbitView;
    int returnDir = 0;
    bool attached = true, initializeCamera = true, onWater = false;
    V velocity = V::ZeroVector;
    FRotator orientation = FRotator::ZeroRotator;
    bool routeTest = false, simulationOnly = false;
    double studyStep = 1. / 30.;
    FlightInput routeInputs();
    TArray<FTake> studies;
    FTransform chaseTransform = FTransform::Identity;
    double chaseLens = 0.;
    int take = 0, takeFrame = 0, still = 0;
    int omittedPass = 0;
    void isolate(int pass);
    void loadTakes();
    FlightInput perform();
    FlightInput roundInputs(bool spill);
    void recordShot();
    void telemetry(double realDt);
    int testPhase = 0, nextFrame = 0;
    double testSeconds = 0, startSeconds = 0;
    FString flightReport, welcomeReport;
    int desktopInputFrames = 0;
    // Work done on the game thread for one measured frame. These numbers
    // exclude render-thread scheduling and asynchronous Metal execution.
    struct FlightCost
    {
        double pilot = 0, character = 0, village = 0, atmosphere = 0, fields = 0, particles = 0, audio = 0;
    } costs;
    double lowestFlight = 1000, peakStep = 0, nearestEye = 1000;
};
