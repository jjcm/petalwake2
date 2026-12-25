#pragma once
#include "Brush.h"

namespace Spring
{
// Sole, welt and toe cap in the imported boot's ankle frame.
inline const V Sole[] = {{-.062, .023, -.128}, {-.062, -.023, -.128}, {-.015, .042, -.129}, {-.015, -.042, -.129},
                         {.093, .056, -.129},  {.093, -.052, -.129},  {.125, .054, -.129},  {.125, -.047, -.129},
                         {.161, .036, -.127},  {.161, -.035, -.127},  {.176, .019, -.118},  {.176, -.019, -.118},
                         {.184, .001, -.113}};
// Positions are relative to the shaft, in metres. Each side uses its own
// bind lengths and carries a different load on the inside of a turn.
struct RidingLeg
{
    double femur = .353, shin = .389;
    V hip = V::ZeroVector, knee = V::ZeroVector, ankle = V::ZeroVector;
    FQuat calf = FQuat::Identity, shoe = FQuat::Identity;
    Flexion flex, trail, splay, foot;
    double angle = 0, rake = 0, toe = 0;
    void bend(double side, double seconds, double dt, bool primed, V seat, V joint, double load, double fast,
              double sweep, double residual, double turn, double pitchInput, double rise, double push,
              double brake, double skim, double salute)
    {
        // The inside knee catches the turn. The boot follows a few beats
        // later and trails further out on the recovery. The foot has a
        // lower natural frequency than the upper leg.
        double inner = turn * side;
        double beat = sin(.98 * seconds + .67 * side) + .54 * sin(2.47 * seconds + 2.61 * side);
        double stretch = smooth(.13, .97, fast);
        double shift = side * (sweep + .53 * residual);
        double greet = sin(4.31 * seconds + side * 1.73) * salute;
        double thigh = 35.6 + 8.24 * load + 24.52 * stretch + 6.8 * sweep - 6.6 * inner - 7.8 * push -
                       7.3 * rise - 12.7 * brake + 3.4 * greet + beat * (2.52 - 1.79 * load) -
                       skim * (9. - 4. * load);
        double trailing = 24.8 + 22.3 * load + 20.7 * stretch + 7.4 * sweep + 7.14 * shift + 10. * inner +
                          6.7 * push - (23.2 - 17.5 * skim) * brake + 22.7 * skim + .16 * pitchInput +
                          beat * (4.7 - 2.36 * load) + 4.78 * greet;
        double lateral = .173 + .018 * shift - .019 * inner + .017 * brake + .009 * beat;
        double toeDown = 2.28 + 8.87 * load + 4.1 * stretch - 6.12 * inner - 9.2 * brake - 20.3 * skim +
                         9.5 * push + 5.52 * greet - 3.16 * beat;
        if (!primed)
        {
            flex = {thigh, 0};
            trail = {trailing, 0};
            splay = {lateral, 0};
            foot = {toeDown, 0};
            rake = FMath::Clamp(trailing, 5., 89.);
        }
        angle = FMath::Clamp(flex.step(thigh, 14.9, .736, dt), 20., 79.);
        // Braking as the surface falls away can reverse both the desired
        // angle and the spring force. Limit the speed at the knee joint.
        double desired = trail.step(trailing, 10.93, .712, dt);
        rake += FMath::Clamp(desired - rake, -287. * dt, 287. * dt);
        trail.value = rake = FMath::Clamp(rake, 5., 89.);
        trail.rate = FMath::Clamp(trail.rate, -287., 287.);
        toe = FMath::Clamp(foot.step(toeDown, 10.1, .51, dt), -19., 29.);
        double spread = FMath::Clamp(splay.step(lateral, 12.16, .687, dt), .146, .226);
        // Let the knee skim the front of the pommel, allowing
        // for counter-lean at the hip as the broom is banking.
        const double snug = .166 + .008 * smooth(47., 23., angle);
        spread += .5 * ((snug - spread) + sqrt(FMath::Square(snug - spread) + .000054));
        hip = joint;
        double outward = side * spread - seat.Y * .18 - hip.Y;
        double radius = sqrt(femur * femur - outward * outward);
        double f = FMath::DegreesToRadians(angle);
        knee = hip + V(cos(f) * radius, outward, -sin(f) * radius);
        double r = FMath::DegreesToRadians(rake);
        V axis = V(-sin(r), side * (.018 + .028 * beat + .063 * brake + .079 * inner) - .068 * residual, -cos(r));
        axis = axis.GetSafeNormal();
        double gap = FMath::Max(side * (knee.Y + axis.Y * shin), .12);
        axis.Y = (gap * side - knee.Y) / shin;
        axis = axis.GetSafeNormal();
        ankle = knee + shin * axis;
        FQuat frame = FRotationMatrix::MakeFromZY(-axis, Y).ToQuat();
        calf = frame * FRotator(0., side * (5.4 + 2.3 * beat) - 3.1 * turn, 0.).Quaternion();
        shoe = calf * FRotator(-toe, side * (4.5 - 3.3 * fast), -4. * turn + beat * 2.).Quaternion();
    }
};

} // namespace Spring
