#pragma once

#include "SpringGeometry.h"

class UPoseableMeshComponent;
class UMaterialInstanceDynamic;
struct FValley;

namespace Spring
{
struct Expression
{
    double blink = 0., jaw = 0., smile = 0., brow = 0., lilt = 0.;
    static double eyelids(double seconds);
};

// Author all poses in metres, X forward and Z up. Each imported character
// keeps its own proportions, bind axes, weights and finger hierarchy.
struct Figure
{
    UPoseableMeshComponent *skin = nullptr;
    UMaterialInstanceDynamic *portrait = nullptr;
    Expression expression;
    void react(const Expression &face);
    struct Joint
    {
        V rest = V::ZeroVector;
        FQuat frame = FQuat::Identity;
        int parent = -1;
        V at = V::ZeroVector;
        FQuat turn = FQuat::Identity;
        bool pivot = false, oriented = false;
    };
    TArray<Joint> joints;
    TMap<FName, int> index;
    TArray<FTransform> component;
    int bone(FName name) const;
    V rest(int i) const { return joints[i].rest; }
    void begin();
    void spin(int i, FQuat delta);
    void set(int i, V location, FQuat delta);
    void inherit();
    void pose(const FTransform &frame);
    void load(FValley &valley, const TCHAR *name, bool person);
    void show(bool visible);
};

struct Conversation
{
    int resident;
    double welcome, approach, thanks, receipt, speak, give, phrase, exchange;
    bool collected;
};

struct Posture
{
    Expression face;
    V seat = V::ZeroVector;
    FQuat pelvis = FQuat::Identity, trunk = FQuat::Identity, head = FQuat::Identity;
    // When an optical solve is playing, preserve twist about each bone.
    // The constrained positions still have final say over its direction.
    double performance = 0.;
    FQuat abdomen = FQuat::Identity, nape = FQuat::Identity;
    struct Side
    {
        FQuat armTurn = FQuat::Identity, elbowTurn = FQuat::Identity, handTurn = FQuat::Identity;
        FQuat thighTurn = FQuat::Identity, shinTurn = FQuat::Identity;
        double performance = 0.;
        V knee = V::ZeroVector, ankle = V::ZeroVector, wrist = V::ZeroVector, collar = V::ZeroVector;
        FQuat shoe = FQuat::Identity;
        V pole = V::ZeroVector, fingers = V::ZeroVector;
        double curl = 0., grip = 0., offer = 0.;
        double fingerPhase = 0., stridePhase = 0., spread = 0., emphasis = 0., articulation = 0.;
        // Confidence-premultiplied, first and middle knuckle angles
        // for all five digits, then thumb and finger splay.
        V captured[6] = {V::ZeroVector, V::ZeroVector, V::ZeroVector,
                         V::ZeroVector, V::ZeroVector, V::ZeroVector};
        FQuat gripFrame = FQuat::Identity;
        double release = .0, handStep = .0, salute = .0;
        V palmUp = V::ZeroVector;
        double brace = 0.;
    } side[2];
};

struct PlayerRig : Figure
{
    struct Chain
    {
        int hip, knee, ankle, toe, clavicle, arm, elbow, wrist;
        int digit[5][4];
        double upper, lower;
    } limb[2];
    int centre, spine[3], neck, skull, lip, arch[2], cheek[2];
    V saddle, headAt, shoulder[2], elbowAt[2], wristAt[2];
    V chest(const Posture &p, int i) const
    {
        const V hips = p.seat + p.pelvis.RotateVector(rest(centre) - saddle);
        const V subject = hips + p.trunk.RotateVector(rest(i) - rest(centre));
        if (p.performance <= 0.)
            return subject;
        V waist = hips + p.pelvis.RotateVector(rest(spine[1]) - rest(centre));
        V thorax = waist + p.abdomen.RotateVector(rest(spine[2]) - rest(spine[1]));
        return FMath::Lerp(subject, thorax + p.trunk.RotateVector(rest(i) - rest(spine[2])), p.performance);
    }
    double gripError = 0.;
    void cast(FValley &valley, const TCHAR *name);
    void play(const Posture &stance, const FTransform &world, bool draw = true);
    void hand(const Chain &chain, const Posture::Side &target, double sign, V direction);
    V fingertip(int i, int d) const;
    void plant(Posture &posture, int i) const;
    void neighbour(const FTransform &world, FQuat gaze, double t, const Conversation &beat);
};
} // namespace Spring
