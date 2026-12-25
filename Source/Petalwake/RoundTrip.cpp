#include "Valley.h"

using namespace Spring;

namespace
{
// Offscreen input only. Turn at the same rate as a held Z or X key,
// take steps and use Space within reach. No resets or position writes.
FlightInput walkTo(const FValley &v, V point, bool mount)
{
    FlightInput input;
    V delta = point - v.pos;
    if (v.door.age < .147 || !v.door.ready())
        return input;
    if (delta.Size() < (mount ? 1.855 : 1.924))
    {
        input.mount = mount;
        input.pressed = input.interact = !mount;
        return input;
    }
    double heading = FMath::FindDeltaAngleDegrees(v.door.cameraYaw, delta.Rotation().Yaw);
    if (fabs(heading) > 2.24)
        input.glance = FMath::Sign(heading);
    input.forward = fabs(heading) < 26.;
    input.rush = delta.Size2D() > 6.4;
    return input;
}

FlightInput approachSender(const FValley &v, int person)
{
    FlightInput k;
    const auto &post = v.homes.posts[person];
    // Enter by the gate, leaving a few metres to walk to each porch.
    V field = post.feet + post.facing.RotateVector({-7.183, .709, 0.});
    field.Z = v.floorZ(field.X, field.Y) + 1.7;
    V delta = field - v.pos;
    double dist = delta.Size2D();
    double angle = FMath::FindDeltaAngleDegrees(v.yaw, delta.Rotation().Yaw);
    double turn = angle - .142 * v.yawRate;
    if (dist > 1.83 && fabs(turn) > 1.63)
        k.steer = FMath::Sign(turn);
    // Q and E are deliberately different clocks. Start the flare
    // first, swap from a dive to a level approach, then step off.
    bool slow = dist < 2.08 + v.speed * .175;
    k.brake = slow || fabs(angle) > 57. || (dist < 34. && delta.Z < -18.2);
    k.rush = !k.brake && dist > 96. && fabs(angle) < 20.;
    k.forward = !k.brake && !k.rush;
    if (v.door.orders.needs(v) && (dist < 2.537 || (v.door.hold > 0. && dist < 4.)) && v.speed < 10.5)
    {
        k.brake = k.interact = true;
        k.pressed = v.door.hold <= 0.;
        k.steer = 0.;
        k.forward = false;
    }
    else
    {
        double above = delta.Z - v.liftSpeed * .516;
        if (above > 12.4 && dist < 78.)
            k.lift = 1.;
        if ((above < -12.1 && v.altitude > 7.) || (dist < 84. && above < -6.37))
            k.lift = -1.;
    }
    return k;
}

// A proof flight has the same controls as the player. Give it time
// to level out and look across the next ridge before committing to
// a dive. Cut power on a blind approach instead of trusting the
// low-altitude follower to pull it over a rock face at sprint speed.
FlightInput lookAhead(const FValley &v, FlightInput k)
{
    if (k.brake || k.interact || (v.speed < 17. && !k.rush))
        return k;
    const V f = forwardOf(v.course);
    const double pace = FMath::Max(v.speed, k.rush ? 63. : 20.);
    const double dropping = FMath::Min(.0, v.liftSpeed);
    double highest = -1.e4;
    double rise = -1.e4;
    for (double t = .14; t < 3.15; t += .13)
    {
        V p = v.pos + f * (pace * t);
        const double up = v.floorZ(p.X, p.Y) - v.pos.Z;
        highest = FMath::Max(highest, up - 3.6 * t);
        rise = FMath::Max(rise, (up - .19 * v.liftSpeed - 6.) / t);
    }
    if (k.lift < .0 && (highest > -11. + .657 * dropping || v.altitude < 18. - .7 * dropping))
        k.lift = 0.;
    const bool rim = v.altitude > 26. && highest > -17.;
    const bool brace = v.door.collision.seconds < 1.12 && v.door.collision.relief > .28;
    if (rise > 11. || (highest > -7. && dropping < -17.) || rim || brace)
        k.lift = 1.;
    if (brace)
    {
        k.rush = k.forward = false;
        k.brake = true;
    }
    else if (rise > 18. && k.rush)
    {
        k.rush = false;
        k.forward = true;
        if (rise > 31. && v.speed > 25.)
        {
            k.brake = true;
            k.forward = false;
        }
    }
    return k;
}
} // namespace

FlightInput FValley::roundInputs(bool spill)
{
    FlightInput k;
    if (spill)
    {
        if (!door.dismounts)
        {
            k.rush = true;
            k.interact = takeFrame * studyStep >= .2;
            return k;
        }
        if (door.stranded() && door.ready())
        {
            if (door.age < .173)
            {
                // Neither action should rescue a faraway broom.
                k.mount = k.home = true;
                return k;
            }
            return walkTo(*this, door.broom, true);
        }
        if (door.flying())
            k.forward = true;
        return k;
    }

    if (door.orders.chatting())
    {
        k.interact = k.pressed = door.orders.sinceLine > 1.714;
        return k;
    }
    if (door.ready())
    {
        if (door.stranded())
            return walkTo(*this, door.broom, true);
        if (door.orders.needs(*this))
            return walkTo(*this, door.orders.objective(*this), false);
        return walkTo(*this, door.broom, true);
    }
    if (!door.flying())
        return k;
    if (target >= route.Num())
    {
        k.brake = true;
        return k;
    }
    if (door.orders.needs(*this))
        k = approachSender(*this, door.orders.sender(target));
    else if (target == 0 || target == 2 || target == 4)
        k = approachSender(*this, target);
    else
        k = routeInputs();
    return lookAhead(*this, k);
}
