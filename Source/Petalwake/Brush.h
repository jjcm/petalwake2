#pragma once
#include "SpringGeometry.h"

namespace Spring
{
// Damped oscillators in the frame of the broom. Unlike a mass on an
// explicit time step these modes can cross the set point without becoming
// unstable if a long frame coincides with a change of direction.
struct Flexion
{
    double value = 0., rate = 0.;
    double step(double goal, double w, double damping, double dt)
    {
        double a = w * damping, b = w * sqrt(1. - damping * damping);
        double x = value - goal;
        double amp = exp(-a * dt);
        double c = cos(b * dt) * amp, s = sin(b * dt) * amp / b;
        value = goal + c * x + s * (rate + a * x);
        rate = c * rate - s * (a * rate + w * w * x);
        return value;
    }
};

struct Brush
{
    Flexion bow, lift, fan, rider;
    V displacement = V::ZeroVector, activity = V::ZeroVector;
    bool primed = false;
    double lastClimb = 0.;

    double respond(double dt, V air, double yawRate, double speed, double climb, double brake, double boost,
                   double clock, double impact)
    {
        double liftForce = primed ? (climb - lastClimb) / dt : 0.;
        lastClimb = climb;
        primed = true;
        double load = FMath::Clamp(liftForce / 81., -.92, 1.);
        const double pressure = smooth(.0, 56., speed);
        // A turn sweeps the free end across the relative wind. The
        // binding stays fixed to the shaft; only the outer straw can lag.
        double turn = .073 * yawRate - .584 * air.Y;
        double tailLift = 2.64 * pressure - .423 * air.Z - 6.93 * load + 4.9 * impact - 1.96;
        // A fast stream combs the loose ends into groups. The outer
        // stalks retain a little camber even at full thrust.
        double flare = .129 - .121 * pressure + .271 * brake - .043 * boost + .222 * impact;
        double gust = sin(6.29 * clock) + .497 * sin(10.24 * clock + .832) + .271 * sin(14.67 * clock);
        double side = bow.step(FMath::Clamp(turn, -15., 15.) + gust * (.396 + 1.83 * pressure), 13.8, .551, dt);
        double up = lift.step(FMath::Clamp(tailLift, -14., 14.) + (.48 + 1.59 * pressure) * cos(clock * 6.97),
                              15.4, .489, dt);
        double spread = fan.step(flare, 17.84, .433, dt);
        // Shortening in X approximates an inextensible bent cane.
        displacement = V((up * up + side * side) / 128., side, up);
        activity = V(spread, pressure, boost);
        return rider.step(load, 15.72, .636, dt);
    }
    V spark(double t, double angle) const
    {
        double weight = smooth(.095, 1., t);
        double d = (.098 + .114 * t * t) * (1. + activity.X * weight);
        return V(.049 - .907 * t, cos(angle) * d, sin(angle) * d - .091 * t) + displacement * (.01 * weight);
    }
};
} // namespace Spring
