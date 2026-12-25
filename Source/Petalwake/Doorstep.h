#pragma once

#include "Ensemble.h"
#include "Riding.h"

struct FValley;
struct FlightInput;
struct PostBox;
class UPointLightComponent;

namespace Spring
{
// Motion of the rider and the broom can be separated at any point on
// a low approach. Pos remains the camera pivot near the rider's hips.
enum class Travel : uint8
{
    Flying,
    Leap,
    Runout,
    Tumble,
    Rise,
    Walking,
    Mount
};

struct Porch
{
    V base = V::ZeroVector;
    double heading = 15.4;
    static constexpr double HalfWidth = 2.69, HalfLength = 5.36;
    static constexpr double Threshold = HalfWidth, Passage = 1.057, Rear = 9.39;
    M *fire = nullptr, *kettle = nullptr, *keepsakes[6] = {};
    UPointLightComponent *firelight = nullptr;
    V local(V point) const { return FRotator(0., heading, 0.).UnrotateVector(point - base); }
    V at(V point) const { return base + FRotator(0., heading, 0.).RotateVector(point); }
    bool above(V point, double room = 0.) const;
    bool space(V point, double room = 0.) const;
    V dock() const { return at({3.04, -.86, .81}); }
    V floorCenter() const { return at({0., 3.273, 0.}); }
    void build(FValley &valley);
    void furnish(FValley &valley);
    void warmth(FValley &valley);
    bool path(V a, V b, double clearance) const;
    V companion(V paws, V destination) const;
    void frame(V position, V &subject, V &desired, double &fov, double cuddle) const;
    void guard(V position, V &eye, V &focus) const;
};

struct Kitten : Figure
{
    // Surface of the pad relative to the hazel shaft, in metres.
    static V saddle() { return {-.853, 0., .103}; }
    M *pad = nullptr;
    // Interruptible gestures while the feet are supporting her on the
    // ground. The butterfly flies on independently if the courier sets off.
    struct Pastime
    {
        enum Beat
        {
            Quiet,
            Curious,
            Concerned,
            Sniffing,
            Waking,
            Washing,
            Ruffling
        };
        Beat beat = Quiet;
        double frame = 0., waiting = .0, release = 1., mix = .0;
        int turn = 0;
        bool worry = false;
        bool leaving = false;
        double pawLift = 0.;
    } play;
    struct Blue
    {
        M *wings = nullptr;
        V origin = V::ZeroVector, path = V::ZeroVector;
        FQuat heading = FQuat::Identity;
        double age = 0.;
        bool aloft = false;
        void fly(FValley &v, const Kitten &cat, double dt);
    } visitor;
    void curiosity(FValley &v, const FQuat &angle, double dt);
    V pos = V::ZeroVector, speed = V::ZeroVector;
    double yaw = 0., gait = 0., look = 0., gaze = 0., scurry = 0.;
    double petTime = 5., petYaw = 0., hop = 0., boarding = 0., blocked = 0.;
    double duration = .5, arch = .43, launchArc = 0.;
    V dodge = V::ZeroVector;
    V landing = V::ZeroVector, crown = V::ZeroVector;
    // After a pat, Pip will offer one paw for a few seconds.
    bool invitation = false, pawGame = false;
    V raisedPad = V::ZeroVector, lastPat = V::ZeroVector;
    FQuat placement = FQuat::Identity;
    double gameClock = 0.;
    bool offersPaw() const { return invitation && petTime >= 2.581 && petTime < 11.4; }
    double pawTime() const { return FMath::Min(gameClock, 2.581); }
    double letGo() const { return smooth(1.938, 2.152, petTime); }
    double reachPaw() const
    {
        return pawGame
                   ? stroke() * smooth(.511, .965, pawTime()) * smooth(1.981, 1.68, pawTime()) * (1. - letGo())
                   : .0;
    }
    bool canPet(const FValley &v) const;
    double stroke() const { return smooth(.176, .748, petTime) * smooth(2.581, 1.938, petTime); }
    void strokeStart(FValley &v);
    void leapOff(const FValley &v, V goal, bool crossing);
    bool aboard = false, ready = false;
    int hips, head, neck, chest, ear[2], lid;
    int back, breast, nape;
    int vertebra[4];
    double turnToFront = 0.;
    double pressure = 0., sway = 0., arrival = 1., airTime = 0.;
    double leanRate = 0., middleBend = 0., tipBend = 0.;
    struct PawStep
    {
        V anchor = V::ZeroVector, aim = V::ZeroVector, at = V::ZeroVector;
        V previous = V::ZeroVector, velocity = V::ZeroVector;
        FQuat orientation = FQuat::Identity, lifted = FQuat::Identity;
        double age = 0., duration = .16, clearance = .024;
        bool grounded = false, set = false;
    } pawPlan[4];
    V earsAt = V::ZeroVector, chestAt = V::ZeroVector, rumpAt = V::ZeroVector;
    V pawsAt[4] = {};
    FString poses;
    void perform(FValley &v, const FQuat &angle, double dt, bool leaving);
    V foothold(FValley &v, int i, V socket, V filmed, const FQuat &angle, double dt, FQuat &pawTurn);
    void stepPaw(int i, V shoulder, V elbow, V wrist, V toe, const FQuat &pawTurn);

    int tail[7], paw[4], knee[4], upper[4], ankle[4];
    V origin = V::ZeroVector;
    void cast(FValley &valley);
    void home(const Porch &porch);
    void update(FValley &valley, double dt);
};

struct Spill
{
    // Constraint particles with finite collision radii. Hip and shoulder
    // segments hold the torso while the elbows and feet are free to trail.
    enum Link
    {
        Pelvis,
        Rib,
        Neck,
        Head,
        HipL,
        HipR,
        KneeL,
        KneeR,
        FootL,
        FootR,
        ShoulderL,
        ShoulderR,
        ElbowL,
        ElbowR,
        HandL,
        HandR,
        Satchel,
        Count
    };
    struct Ball
    {
        V p, v;
        double weight, radius;
    } ball[Count];
    struct Rod
    {
        int a, b;
        double distance, stiffness;
    };
    TArray<Rod> rods;
    V side = Y, up = Z;
    double contact = 0., spin = 0., movement = 0., quietTime = 0., armSupport = 0., sliding = 0.;
    V arrival = V::ZeroVector;
    struct GetUp
    {
        // Chosen once at the end of the roll, in the floor frame.
        bool otherSide = false, kneeling = false;
        double first = 0., bearing = 0., duration = 1.71, score = 0., match = .29;
        V palm[2] = {V::ZeroVector, V::ZeroVector};
        V boot[2] = {V::ZeroVector, V::ZeroVector};
    } rise;
    void choose(FValley &v);
    void getUp(FValley &v, Posture &p, const FTransform &frame) const;
    // Positions of the last rendered bend joints in world space.
    V elbowContact[2] = {V::ZeroVector, V::ZeroVector};
    V kneeContact[2] = {V::ZeroVector, V::ZeroVector};
    V kneeOffset[2] = {V::ZeroVector, V::ZeroVector};
    V wristContact[2] = {V::ZeroVector, V::ZeroVector};
    V bootContact[2] = {V::ZeroVector, V::ZeroVector};
    FQuat bootTurn[2] = {FQuat::Identity, FQuat::Identity};
    bool fitted[2] = {};
    FString survey;
    FQuat ribTurn = FQuat::Identity;
    double torso(FQuat basis, V grade, FQuat &hip, FQuat &chest) const;
    void release(FValley &v, V velocity, double severity, double twist);
    void advance(FValley &v, double dt);
    void stance(FValley &v, Posture &p, const FTransform &frame, double influence) const;
};

struct PostalRound
{
    static constexpr int PostOffice = 6;
    bool active = false;
    int available = 0, speaker = -1, transfer = -1;
    uint8 signatures = 0;
    double talk = 0., exchange = 3., sinceLine = 0.;
    // The listener can finish lowering a hand after the panel closes.
    int replying = -1;
    double replyTime = 8.;
    bool chatting() const { return speaker >= 0; }
    bool hasMail(int destination) const { return !active || destination < available; }
    int sender(int destination) const;
    int closest(const FValley &v, double reach) const;
    bool needs(const FValley &v) const;
    V objective(const FValley &v) const;
    V person(const FValley &v, int index) const;
    const TCHAR *name(int index) const;
    const TCHAR *item(int destination) const;
    const TCHAR *line(const FValley &v) const;
    const TCHAR *place(int index) const;
    void begin(bool story, int destination);
    void dismiss();
    void speak(FValley &v);
    void update(FValley &v, double dt);
    void receive(FValley &v);
    void showParcel(FValley &v) const;
};

struct Doorstep
{
    static constexpr double HipHeight = .869, Hold = .38, Reach = 2.22;
    // The selected performance and the physics state have different
    // lifetimes. Keep the former through the first few steps and recovery.
    enum class Arrival : uint8 { Step, Hop, Stride, Roll, Spill, Dive, Bank, Wall, Shoulder };
    enum class Boarding : uint8 { Porch, Vault, Gather, RunningVault };
    Arrival arrival = Arrival::Step;
    Boarding boardingStyle = Boarding::Porch;
    struct Collision
    {
        V normal = Z, incoming = V::ZeroVector, rest = V::ZeroVector;
        Arrival reaction = Arrival::Dive;
        double approach = 0., seconds = 10., closing = 0., weight = 0., relief = 0.;
        V perch = V::ZeroVector;
        bool obstacle = false, hit = false, guideHandle = false;
    } collision;
    bool forecast(const FValley &v, const FlightInput &keys, V direction, double horizontal,
                  double command, double dt);
    void strike(FValley &v);
    bool pathToHandle(const FValley &v, V handle) const;
    void settleHandle(const FValley &v);
    void flinch(const FValley &v, Posture &pose) const;
    void transition(const FValley &v, Posture &pose) const;
    void recall(const FValley &v, Posture &pose) const;
    double summonTime() const
    {
        return mode == Travel::Rise ? age - .71 * rag.rise.duration : -1.;
    }
    double catchHat() const { return smooth(.0, .604, summonTime()); }
    double wearHat() const { return smooth(.741, 1.266, summonTime()); }
    static constexpr double FinishHat = 1.63;
    int crashes = 0;
    // The steady part of LarkStroll repeats every 27 source frames.
    // The planted boot travels back 50 mm per frame of that take.
    static constexpr double WalkStep = .675, WalkRate = 2. * WalkStep * 24. / 27.;
    // Three complete strides in Gallop, with a planted ankle moving
    // backwards by about 147 mm per frame between heel and toe.
    static constexpr double RunCycle = 55.15 / 3., RunStep = 1.351;
    static double runWeight(double pace) { return smooth(1.65, 4.45, pace); }
    // Distance the centre advances before the first heel strike in
    // the start of Stroll. It is shorter than a travelling stride.
    static constexpr double FirstHeel = 11.5, FirstTravel = 6.7;
    struct WeightShift
    {
        V anchor[2] = {V::ZeroVector, V::ZeroVector};
        double airborne[2] = {};
        FQuat tilt[2] = {FQuat::Identity, FQuat::Identity};
        double time = .0, edge = .0, finish = .0, yaw = .0, resume = .0;
        double release = .0, dash = .0;
        bool pushed = false, starting = false, stopping = false;
        double braking() const { return stopping ? dash * smooth(.147, .0, resume) : .0; }
        int first = 0;
        // Record the centre of the sole after the ankle and knee pass.
        // The ankle itself travels in an arc on a perfectly planted toe.
        struct Boot
        {
            V last = V::ZeroVector, rate = V::ZeroVector;
            V carry = V::ZeroVector;
            double amount = .0;
            bool ready = false;
        } boot[2];
        double interval = .0;
        void sample(int i, V ankle, FQuat shoe, double dt);
        void measure(const FValley &v, bool leaving, double step);
        void place(const FValley &v, Posture &p, const FTransform &frame) const;
    } balance;
    struct Footprint
    {
        V position = V::ZeroVector;
        double yaw = 0.;
        bool loaded = false;
    } footprint[2];
    double startFrames = 1.e3;
    // When taking off from rest at a sprint, start on the anticipation
    // in Gallop. The speed estimator lags the first push by a few frames.
    double sprintLead = .0;
    double strideMix() const { return FMath::Max3(runWeight(walk), sprintLead, balance.braking()); }
    void advanceStride(double distance, double stepLength)
    {
        const double last = gait;
        gait += distance * UE_PI / stepLength;
        startFrames = FMath::Min(999., startFrames + (gait - last) * 27. / UE_TWO_PI);
    }
    Porch porch;
    Kitten pip;
    PostalRound orders;
    Spill rag;
    Travel mode = Travel::Flying;
    V broom = V::ZeroVector, broomV = V::ZeroVector;
    FRotator facing = FRotator::ZeroRotator;
    double spin = 0., wobble = 0., settled = 0.;
    V momentum = V::ZeroVector, releaseAt = V::ZeroVector;
    double hold = 0., age = 0., intensity = 0., danger = 0., sink = 0., incidence = 0., load = 0.;
    double bank = 0., entrySpeed = 0., rollSide = 1., carry = 0.;
    bool deck = false, separate = false, stable = true, mountReady = false, wasHeld = false;
    double gait = 0., walk = 0., sideStep = 0., facingYaw = 0., cameraYaw = 0., cameraTilt = -10.;
    double bodyYaw = 0., tilt = 0., crouch = 0.;
    double airTime = 0., hat = 0., vaultTime = 0.;
    int dismounts = 0, spills = 0, mounts = 0;
    double recovery = 0., maxGap = 0., sinceMount = 100.;
    double brushing = 0.;
    // Ambient performances are always interruptible. Their clock is
    // separate from the walking, landing and conversation clocks.
    struct Rest
    {
        enum Beat
        {
            Still,
            Breathe,
            Cold,
            Gloves
        };
        Beat beat = Still;
        double waiting = 0., time = 0., release = 1., weight = 0.;
        int count = 0;
        void advance(bool quiet, bool outdoors, bool winter, double dt);
    } repose;
    V camera = V::ZeroVector, focus = V::ZeroVector;
    V pressure = V::ZeroVector, lastPivot = V::ZeroVector, lastHandle = V::ZeroVector;
    V mountStart = V::ZeroVector, mountTarget = V::ZeroVector, lastStride = V::ZeroVector;
    V takeOff = V::ZeroVector, takeOffCamera = V::ZeroVector, takeOffFocus = V::ZeroVector;
    FRotator onLaunch = FRotator::ZeroRotator;
    double startYaw = 0., launchHeading = 0.;
    double boardingClock = 0., unwind = 0.;
    static constexpr int PickupIntervals = 28;
    V drawAt[PickupIntervals + 1];
    FQuat drawTurn[PickupIntervals + 1];
    void tracePickup(const FValley &v);
    bool flying() const { return mode == Travel::Flying; }
    bool upright() const { return mode == Travel::Walking || mode == Travel::Runout; }
    bool ready() const { return mode == Travel::Walking && !orders.chatting() && orders.exchange >= 1.; }
    bool stranded() const { return separate && !flying(); }
    double riding() const;
    // The rider's boot and the departing broom use the same guided
    // swing. Any upward difference is an obstruction under the shaft.
    double swingTime() const
    {
        return separate ? FMath::Lerp(.298, .212, intensity) : FMath::Clamp(airTime, .311, .462);
    }
    static double seatDrop(double phase)
    {
        return .781 * smooth(.0, .348, phase) * smooth(1.086, .611, phase);
    }
    double rolling() const
    {
        if (mode == Travel::Tumble)
            return smooth(.0, .114, age);
        return mode == Travel::Rise ? smooth(.92, .28, age / rag.rise.duration) : .0;
    }
    double footHeight(const FValley &v, V point) const;
    V footNormal(const FValley &v, double x, double y, double step) const;
    bool clear(const FValley &v, V point, double radius, bool balcony) const;
    bool physicalSpace(const FValley &v, V point, double radius, double floor) const;
    bool open(const FValley &v, V point, bool balcony) const;
    V slide(const FValley &v, V from, V drift, double radius) const;
    void airborne();
    void start(FValley &v, bool restart);
    void controls(FValley &v, FlightInput &input, double dt);
    void step(FValley &v, const FlightInput &keys, double dt);
    void approach(FValley &v, const FlightInput &keys, double dt);
    void leap(FValley &v);
    void unseat(FValley &v, double dt);
    void skate(FValley &v, double dt);
    void stroll(FValley &v, const FlightInput &keys, double dt);
    void ride(FValley &v);
    void saddleUp(FValley &v, double dt);
    void pose(FValley &v, Posture &body, const FTransform &frame, double dt);
    FTransform frame(const FValley &v) const;
    FTransform swingBroom(const FValley &v) const;
    void view(FValley &v, double dt);
    void footprints(FValley &v, double dt);
};
} // namespace Spring
