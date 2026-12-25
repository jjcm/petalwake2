#pragma once
#include "SpringGeometry.h"

namespace Spring
{
// Look relative to the chase boom. Steering, inertia and the course through
// the valley do not depend on where the player points the lens.
struct LookAround
{
    double yaw = 0, tilt = 0, yawSpeed = 0, tiltSpeed = 0, dragX = 0, dragY = 0;
    double reach = 1.;
    bool dragging = false;

    double amount() const
    {
        return smooth(0., 59., fabs(yaw) + fabs(tilt) * 1.65);
    }

    void update(double side, bool drag, double dx, double dy, double dt, double available)
    {
        if (drag)
        {
            if (!dragging)
            {
                dragX = yaw;
                dragY = tilt;
            }
            // Clamp single samples as well as the total travel. A mouse
            // recapture on returning to the window can deliver a large delta.
            dragX = FMath::Clamp(dragX + FMath::Clamp(dx, -168., 168.) * .215, -178., 178.);
            dragY = FMath::Clamp(dragY + FMath::Clamp(dy, -142., 142.) * .186, -52., 26.);
        }
        dragging = drag;
        const double goal = (drag ? dragX : side * 71.) * available;
        // Bound the distance that drives the spring to limit angular speed
        // when switching directly from one shoulder to the other.
        const double pull = FMath::Clamp(goal - yaw, -33., 33.);
        spring(yaw, yawSpeed, yaw + pull, drag ? 14. : 11.6, dt);
        spring(tilt, tiltSpeed, drag ? dragY : 0., 12.2, dt);
        if (!drag && !side && fabs(yaw) + fabs(tilt) + fabs(yawSpeed) + fabs(tiltSpeed) < .001)
            yaw = tilt = yawSpeed = tiltSpeed = 0.;
    }
};
} // namespace Spring
