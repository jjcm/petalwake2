#include "Valley.h"
#include "Airspace.h"
#include "HAL/IConsoleManager.h"

using namespace Spring;
FlightInput FValley::keyboard() const
{
    auto held = [&](FKey k) { return pc->IsInputKeyDown(k); };
    auto tap = [&](FKey k) { return pc->WasInputKeyJustPressed(k); };
    FlightInput input;
    input.pressed = tap(EKeys::E);
    input.interact = held(EKeys::E) || input.pressed;
    input.mount = tap(EKeys::SpaceBar);
    input.pet = tap(EKeys::P);
    input.directions(door.flying(), held(EKeys::W), held(EKeys::S), held(EKeys::A), held(EKeys::D),
                     held(EKeys::SpaceBar), held(EKeys::Q), held(EKeys::Up), held(EKeys::Down),
                     held(EKeys::Left), held(EKeys::Right), held(EKeys::LeftControl));
    input.rush = held(EKeys::LeftShift) || held(EKeys::RightShift);
    input.switchCruise = tap(EKeys::F);
    input.camera = tap(EKeys::C);
    input.detail = tap(EKeys::V);
    input.music = tap(EKeys::N);
    input.chart = tap(EKeys::M);
    if (reading)
    {
        static const FKey digits[] = {EKeys::One, EKeys::Two,   EKeys::Three, EKeys::Four, EKeys::Five,
                                      EKeys::Six, EKeys::Seven, EKeys::Eight, EKeys::Nine};
        static const FKey keypad[] = {EKeys::NumPadOne,   EKeys::NumPadTwo,   EKeys::NumPadThree,
                                      EKeys::NumPadFour,  EKeys::NumPadFive,  EKeys::NumPadSix,
                                      EKeys::NumPadSeven, EKeys::NumPadEight, EKeys::NumPadNine};
        for (int j = 0; j < UE_ARRAY_COUNT(digits); ++j)
            if (tap(digits[j]) || tap(keypad[j]))
                input.launch = j + 1;
    }
    input.glance = int(held(EKeys::X)) - int(held(EKeys::Z));
    input.drag = held(EKeys::RightMouseButton);
    if (input.drag)
    {
        float horizontal = 0.f, vertical = 0.f;
        pc->GetInputMouseDelta(horizontal, vertical);
        input.mouseX = horizontal;
        input.mouseY = vertical;
    }
    input.hud = tap(EKeys::H);
    input.help = tap(EKeys::Tab);
    input.terrain = tap(EKeys::G);
    input.home = tap(EKeys::R);
    input.again = tap(EKeys::Enter);
    input.quit = tap(EKeys::Escape);
    return input;
}

// Sweep the shoulders and boots around the saddle. On a steep bank a
// trailing heel can be uphill of the broom. Use the same radius and
// allowance for the near field of the braking corridor below.
namespace
{
constexpr double SaddleRadius = .71;
constexpr double SoleAllowance = .223;
constexpr double GuideRadius = .17;
} // namespace
double FValley::hullFloor(V center) const
{
    return FMath::Max(avoid(center, .12), bootEdges(center));
}

double FValley::bootEdges(V center, V *touch) const
{
    double bottom = -10000.;
    constexpr double diagonal = .7071067811865475;
    constexpr double petal[8][2] = {{1, 0},  {diagonal, diagonal},   {0, 1},  {-diagonal, diagonal},
                                    {-1, 0}, {-diagonal, -diagonal}, {0, -1}, {diagonal, -diagonal}};
    for (const auto &offset : petal)
    {
        const double x = center.X + SaddleRadius * offset[0], y = center.Y + SaddleRadius * offset[1];
        const double edge = height(x, y) - SoleAllowance;
        if (edge > bottom)
        {
            bottom = edge;
            if (touch)
                *touch = V(x, y, center.Z);
        }
    }
    return bottom;
}

void FValley::warp(V destination, double heading, double runSpeed, double pullBack)
{
    if (door.orders.transfer >= 0 && !simulationOnly)
        homes.packages[door.orders.transfer]->SetVisibility(false);
    door.airborne();
    audio.foley = ValleyAudio::Foley{};
    homes.recipient = -1;
    homes.parcelAge = 12;
    keeper.resetActor();
    for (auto &post : homes.posts)
        post.resetActor();
    for (auto &gull : homes.rookery)
        gull.rise = gull.up = 0.;
    // A changed terrain tile or tree canopy can rise through an old
    // bookmark. Start outside it, before the first flight substep.
    const double bottom = hullFloor(destination);
    const double contact = height(destination.X, destination.Y) < water(destination.X, destination.Y) ? .64 : .79;
    freeSpeed = 150.;
    if (destination.Z < bottom + contact && runSpeed > 0.)
    {
        // A start under the canopy needs room to accelerate. If the
        // surface already falls away in the direction of travel, let
        // the pilot carry that momentum out over the edge. Use a fixed
        // interval here so the first render tick cannot decide the speed.
        const V lip = destination + forwardOf(heading) * (runSpeed * .009);
        freeSpeed = runSpeed * smooth(.045, .12, bottom - hullFloor(lip));
    }
    destination.Z = FMath::Max(destination.Z, bottom + contact + .056);
    // Pictures and saved test setups can predate a change in the arch.
    if (arch.nearby(destination))
    {
        for (int i = 0; i < 48 && arch.distance(destination) < SeaArch::Room + .1; i++)
            destination.Z = FMath::Max(destination.Z + 1., arch.cap(destination) + SeaArch::Room + .9);
    }
    pos = destination;
    pitch = roll = yawRate = rollSpeed = liftSpeed = measuredSpeed = 0;
    steerHold = liftHold = liftTrim = turnArc = 0.;
    levelOut = {};
    course = yaw = heading;
    zoom = pullBack;
    speed = runSpeed;
    cruise = runSpeed > 0;
    clearance = FMath::Clamp(pos.Z - floorZ(pos.X, pos.Y), .66, 10.);
    attached = guide && clearance < 10;
    // A stationary start already has room above the surface beneath
    // the rider. Measure this hover from the same local crown or rock
    // used by the follower, or it adds the obstacle twice on launch.
    if (attached && !cruise)
        clearance = FMath::Clamp(pos.Z - avoid(pos, GuideRadius), .66, 10.);
    velocity = forwardOf(heading) * runSpeed;
    initializeCamera = true;
    orbitView = LookAround{};
    acceleration = 0;
    coverHeight = -10000;
    canopy = headwall = 0;
    overflight = {};
    tuck = 26. + 19. * smooth(0, 59, runSpeed);
    look = turnLag = scarfLift = 0;
    packSway = packVelocity = packLift = packLiftRate = 0;
    crestView = crestAngle = skyView = fieldView = shoulder = shoulderRate = 0;
    brush = Brush{};
    skirt.sewn = false;
    skirt.wave = 0.;
    for (auto &ribbon : streamers)
        ribbon.pinned = false;
    boost = boundary = 0;
    returnDir = 0;
    flies.Reset();
    bloomWake.columns.track.Reset();
    dust.reset();
    branchAir = 0.;
    orchardWind.Reset();
    cloudSeed.Reset();
    audio.veil = moisture = fragments = 0.;
    audio.arch = ArchEcho{};
    track.Reset();
    impact = WaterEntry{};
    audio.plungeAge = 4.;
    audio.inRush = false;
    audio.rushAge = 4.;
    if (tide)
    {
        tide->SetVectorParameterValue(TEXT("WakeGrid"), C::Black);
        tide->SetVectorParameterValue(TEXT("Skimmer"), C(0, 0, -1000, 1));
    }
    pathLength = sprayLoad = slip = streaks = 0;
    touching = false;
    windTrail = pos;
    oldVelocity = V::ZeroVector;
    downwash.clear();
    bendGrid = V::ZeroVector;
}

// Allow full-pixel rendering for a close look at the valley. Preserve the
// player's original scalability settings, including any console overrides.
void FValley::setDetail(bool native)
{
    if (native == nativeDetail)
        return;
    static const FName key(TEXT("PetalwakeDetail"));
    if (auto *fraction = IConsoleManager::Get().FindConsoleVariable(TEXT("r.ScreenPercentage")))
    {
        if (native)
            fraction->Set(100.f, ECVF_SetByGameOverride, key);
        else
            fraction->Unset(ECVF_SetByGameOverride, key);
        nativeDetail = native;
    }
}

void FValley::toggle(const FlightInput &keys)
{
    if (keys.home)
    {
        if (door.orders.active)
            door.start(*this, false);
        else
            warp({-680, -280, floorZ(-680, -280) + 2.2}, 15.54, 0, zoom);
        settling = .266;
        notice = 0;
        cam->GetCameraComponent()->NotifyCameraCut();
    }
    if (keys.switchCruise)
        cruise = !cruise;
    if (keys.brake)
        cruise = false;
    if (keys.hud)
        hide = !hide;
    if (keys.help)
    {
        legend = !legend;
        hide = false;
    }
    if (keys.home)
    {
        idleTime = 10;
        legend = false;
    }
    if (keys.camera)
        zoom = zoom > 1 ? 1 : 2.18;
    if (keys.detail)
        setDetail(!nativeDetail);
    if (keys.music)
        audio.score.enabled = !audio.score.enabled;
    if (keys.terrain)
    {
        guide = !guide;
        coverHeight = -10000.;
        canopy = 0.;
        overflight = {};
        clearance = pos.Z - floorZ(pos.X, pos.Y);
        attached = guide && clearance < 10;
    }
    if (keys.again && target == route.Num())
    {
        if (door.orders.active)
            door.start(*this, true);
        else
        {
            target = 0;
            notice = 0;
            dist = V::Dist(pos, route[0].pos);
            UE_LOG(LogTemp, Display, TEXT("Route reset, all six parcels on board"));
        }
    }
    if (keys.switchCruise || keys.camera || keys.detail || keys.terrain || keys.home || keys.music)
    {
        hintTime = 1.84;
        if (keys.home)
            hint = door.orders.active ? TEXT("Home on the balcony") : TEXT("Back at the meadow");
        else if (keys.music)
            hint = audio.score.enabled ? TEXT("Music on") : TEXT("Music off");
        else if (keys.detail)
            hint = nativeDetail ? TEXT("Native resolution") : TEXT("Automatic resolution");
        else if (keys.terrain)
            hint = guide ? TEXT("Terrain follow on") : TEXT("Terrain follow off");
        else if (keys.camera)
            hint = zoom > 1 ? TEXT("Wide view") : TEXT("Close view");
        else
            hint = cruise ? TEXT("Cruise on") : TEXT("Cruise off");
    }
    if (keys.quit)
        FPlatformMisc::RequestExit(false);
}

// Follow the skyline back down along the route actually flown. Begin
// nearly level across small openings. Limit the sink rate and ease out
// as we regain the pilot's chosen height. Work in metres and seconds so
// a fast broom spans more ground during the same transition.
void FValley::Overflight::follow(double base, double crest, double travel, double dt)
{
    if (floor <= base + .025)
    {
        floor = crest > base + .025 ? crest : None;
        age = 0.;
        return;
    }
    // Approach the next branch gradually. Resetting the descent clock
    // on a single crossing of the two heights makes tiny differences
    // in simulation step size decide whether we dip between crowns.
    const double closed = smooth(.025, 1.2, crest - base) * smooth(1.5 + .015 * travel, 0., floor - crest);
    const double was = age;
    age = FMath::Min(1., age * exp(-7.5 * dt * closed) + dt * (1. - closed));
    const double drop = FMath::Min(5.9 + .187 * travel, 3.18 * (floor - base));
    floor = FMath::Max(crest, floor - dt * drop * smooth(.116, .917, .5 * (was + age)));
}

void FValley::fly(const FlightInput &keys, double dt)
{
    const double oldSpeed = speed;
    double rush = keys.rush && !keys.brake ? 1. : 0.;
    boost += follow(rush > boost ? 4.6 : 2.8, dt) * (rush - boost);
    double goal = keys.brake ? 0 : rush ? 63 : (cruise || keys.forward) ? 26. : 0.;
    // Carry momentum out of a descent. The broom recovers energy on the way
    // down and spends it on a climb, always retaining enough lift to hover.
    double gravity = FMath::Clamp(-liftSpeed * .31, -6., 16.) * smooth(2, 23, speed);
    const double drive = keys.brake ? 6.2 : goal > speed ? 1.98 : goal == 0 ? 1.47 : 1.23;
    const double pace = FMath::Max(0., goal + (goal > 1 ? gravity : 0.));
    const double thrust = follow(drive, dt);
    // Integrate each exponential response over the substep. Sampling
    // only at the end advances the turn by up to a half-step and can
    // put a fast rider on a different side of a rock at a new tick rate.
    const double meanSpeed = pace + (speed - pace) * thrust / (drive * dt);
    speed += thrust * (pace - speed);
    if (speed < .015)
        speed = 0;
    acceleration += follow(4.4, dt) * ((speed - oldSpeed) / dt - acceleration);
    // A linear yaw filter by itself would still turn a short tap through
    // the full angle, just later. Start with fine control, then let a held
    // key build authority. A new direction always gets its own ramp.
    const double held = steerHold * keys.steer > 0. ? fabs(steerHold) : 0.;
    const double pressure = .24 + .76 * smooth(.026, .56, held + .5 * dt);
    steerHold = keys.steer == 0. ? 0. : FMath::CopySign(FMath::Min(.56, held + dt), keys.steer);
    double steering = keys.steer * pressure;
    const double paceTurn = smooth(22., 66., speed);
    double rate = 86. - 24. * paceTurn;
    // A broad, banked arc brings an outward-facing rider back to the valley.
    double left = FMath::Min(2080. + pos.X, 2030. - pos.X), top = 1820. - fabs(pos.Y);
    V away = left < top ? X * FMath::Sign(pos.X) : Y * FMath::Sign(pos.Y);
    double room = FMath::Min(left, top);
    double edge = smooth(210, 94, room);
    boundary += follow(4.7, dt) * (edge - boundary);
    V pointing = forwardOf(yaw);
    if (edge > 0 && speed > 1.)
    {
        if (returnDir == 0 && (pointing | away) > .03)
            returnDir = (pointing ^ (-away)).Z >= 0 ? 1 : -1;
        if (returnDir && (pointing | away) > -.46)
        {
            // Preserve the automatic turn radius at the valley boundary.
            steering = FMath::Lerp(steering, double(returnDir), edge);
            rate = FMath::Lerp(rate, 99. - 33. * paceTurn, edge);
        }
        else
            returnDir = 0;
    }
    else
        returnDir = 0;
    const double response = keys.brake || !steering || steering * yawRate < 0. ? 14.5 : 10.8;
    const double turning = follow(response, dt);
    const double targetRate = steering * rate;
    const double rotation = dt * targetRate + (yawRate - targetRate) * turning / response;
    yawRate += turning * (targetRate - yawRate);
    // Trail a little of the actual swept arc. An offset proportional
    // to instantaneous yaw rate kicks the camera the wrong way at onset
    // and snaps it back on release. Integrate before wrapping at north.
    constexpr double trail = 5.8;
    const double decay = follow(trail, dt);
    turnArc = turnArc * (1. - decay) + rotation * (decay / (trail * dt));
    // Let course track a rotating target. Use the midpoint tangent for
    // the travelled chord, preserving the final heading for the next tick.
    const double tracking = 14.1 - boost * 4.5;
    const double trackingGain = follow(tracking, dt);
    const double arc = trackingGain * FMath::FindDeltaAngleDegrees(course, yaw) +
                       rotation * (1. - trackingGain / (tracking * dt));
    yaw = FRotator::NormalizeAxis(yaw + rotation);
    course += arc;
    course = FRotator::NormalizeAxis(course);
    V ahead = forwardOf(course - .5 * arc);
    double low = pos.Z - floorZ(pos.X, pos.Y);
    double drift = FMath::Clamp(yawRate / rate, -1., 1.);
    double bank = drift * (22. + smooth(2, 39, speed) * 22.);
    spring(roll, rollSpeed, bank, 10.7, dt);

    // S and W start with the same small correction in either
    // direction. Measure a continuous hold in seconds, not frames.
    // An opposite key first arrests the old momentum, then earns its
    // own full throw. Never apply this curve to terrain avoidance.
    const double priorLiftHold = liftHold;
    const double heldLift = liftHold * keys.lift > 0. ? fabs(liftHold) : 0.;
    constexpr double throwTime = 1.19;
    const double authority = smooth(.064, throwTime, heldLift + .5 * dt);
    liftHold = keys.lift == 0. ? 0. : FMath::CopySign(FMath::Min(throwTime, heldLift + dt), keys.lift);
    // Blend short corrections back into the ground follower. Keep its
    // feed-forward slope term, but avoid kicking the height spring.
    liftTrim = keys.lift ? smooth(.354, .168, fabs(liftHold)) : FMath::Max(.0, liftTrim - dt * 1.88);
    // A correction while carried over a roof belongs to the chosen
    // clearance or cruise altitude. Measuring it from the ground below
    // can leave the pilot stranded at the very top of the arc.
    const double maxUp = 15. + 1.18 * speed, maxDown = 17. + 1.32 * speed;
    const double trimSpeed = 2.23 + .051 * speed;
    // Sweep the flight path through an angle. Interpolating vertical
    // speed here used up most of the visible tilt early in a hold.
    // The virtual airspeed keeps a slow hover manoeuvrable.
    const double flightPace = speed + 4.7;
    const double limitAngle = atan2(keys.lift > 0. ? maxUp * .84 : maxDown, flightPace);
    const double requested = FMath::Lerp(atan2(trimSpeed, flightPace), limitAngle, authority);
    double command = keys.lift * flightPace * tan(requested);
    // Ease off from the path actually achieved. A bank or a roof
    // can have consumed some or all of the requested descent. Do not
    // replay that lost motion once across the obstacle. Taps have no
    // additional coast. Opposite stick, landing and brake take priority.
    if (!attached && !overflight.above() && keys.lift == 0. &&
        priorLiftHold * liftSpeed > 0. && fabs(priorLiftHold) > .177)
    {
        const double extent = smooth(.177, .923, fabs(priorLiftHold));
        const double duration = 1.119 * sqrt(extent);
        if (duration > levelOut.duration - levelOut.clock)
            levelOut = {atan2(liftSpeed, flightPace), 0., duration, pitch};
    }
    if (keys.brake || keys.interact || levelOut.angle * keys.lift < 0.)
        levelOut = {};
    const bool easing = levelOut.active();
    if (easing)
    {
        const double blend = smooth(levelOut.duration, .0, levelOut.clock + .5 * dt);
        const double coast = flightPace * tan(levelOut.angle * blend);
        if (fabs(command) < fabs(coast))
            command = coast;
        else
            levelOut = {};
        levelOut.clock += dt;
    }
    const bool manual = keys.lift != 0. || levelOut.active();
    // When a glide runs out, residual lift still needs the same short
    // settling distance as a tap. Carry it into the clearance target
    // once, before the follower can pull us back to the release point.
    const bool coastEnded = easing && !manual;
    if (coastEnded)
        liftTrim = 1.;
    const bool nudge = guide && keys.lift != 0. && fabs(liftHold) <= .334 &&
                       (overflight.above() || (attached && overflight.active()));
    if (nudge)
    {
        liftTrim = 0.;
        // Here the key trims the height we come back to after the
        // crown. A trim must never inherit the speed of the rising hill.
        const double change = keys.lift * FMath::Lerp(trimSpeed, keys.lift > 0. ? maxUp * .84 : maxDown,
                                                       smooth(.064, .58, heldLift + .5 * dt));
        if (overflight.above())
            overflight.returnZ += change * dt;
        else
            clearance = FMath::Clamp(clearance + change * dt, .79, 9.85);
    }
    else if (manual || !guide)
    {
        attached = false;
        clearance = FMath::Clamp(low, .68, 10.);
    }
    else if (!attached && low <= 9.85 && (liftSpeed <= 3 || low < 3))
    {
        attached = true;
        // Let the last fraction of a nudge coast out. Reattaching at
        // the release height would pull the broom back the other way.
        const double tail = coastEnded || priorLiftHold * liftSpeed > .0
                                ? liftTrim * FMath::Clamp(liftSpeed / 9.6, -.59, .59)
                                : .0;
        clearance = FMath::Clamp(low + tail, .78, 9.85);
    }

    const double travelFactor = 1. - .49 * smooth(20, 82, fabs(pitch));
    // Keep the forward component continuous as a blocked sweep frees up.
    // Releasing the last twig at speed mustn't restore a full frame of
    // forward travel all at once.
    const double carried = freeSpeed;
    freeSpeed = FMath::Min(150., freeSpeed + dt * (33. + 1.76 * speed));
    double horizontal =
        FMath::Min(freeSpeed, (speed > 0. ? meanSpeed : 0.) * travelFactor * (1. - .55 * headwall));
    double resistance = 0.;
    const double contact = height(pos.X, pos.Y) < water(pos.X, pos.Y) ? .64 : .79;
    // A swept corridor distinguishes a hill, which should be followed,
    // from a tree or a roof, which the broom should anticipate and clear.
    // Integrate a braking bound at each time horizon instead of waiting
    // until the local terrain forces a position correction.
    const double ground = pos.Z - low;
    double local = avoid(pos, GuideRadius);
    bool byArch = arch.nearby(pos, horizontal * 1.41 + 3.);
    bool threading = byArch && arch.useOpening(pos, ahead, horizontal);
    if (threading)
        ahead = arch.corridor(pos, ahead, horizontal);
    if (byArch && !threading)
        local = FMath::Max(local, arch.cap(pos) + 2.68);
    // The broad phase covers the opposite shore too. Only suspend
    // impacts while actually routing through the opening.
    const bool hazard = door.orders.active && !threading &&
                        door.forecast(*this, keys, ahead, horizontal, command, dt);
    if (threading)
        door.collision = {};
    const double exposure = hazard ? door.collision.relief : .0;
    const bool level = guide && (!manual || nudge) &&
                       (overflight.above() || (low < 56. && fabs(liftSpeed) < 1.5));
    const bool guided = (attached || level) && !byArch && !(door.orders.active && keys.interact);
    const double shoulderPad = .34 + .33 * smooth(8., 63., horizontal);
    double underRoof = 1000.;
    double rise = ground, canopyTop = local > ground + .23 ? local : -10000.;
    double margin = FMath::Max(.65, horizontal * .053);
    double gentleLimit = -10000, obstacleLimit = -10000;
    double floorAhead = ground, farBank = -10000., rollover = -maxDown;
    // A tall crown at the edge of the flight line can exceed the
    // available climb even at full lift. Solve for the earliest moment
    // the boots could be above it, accelerating up to the pilot's lift
    // budget. Spread the needed loss of forward speed over the approach.
    const double assist = FMath::Min(maxUp, 12.1 + .385 * speed);
    const double liftBudget = FMath::Max(assist, command);
    // At walking and approach speeds, keep the short response that
    // clears a doorstep. Fade it into the softer rush response as the
    // lookahead grows. The pilot can always ask for a quicker pull-up.
    const double fast = smooth(26., 44., speed);
    const double passive = fast * (1. - smooth(assist * .66, assist, command));
    const double pullRate = FMath::Lerp(90. + 5.74 * speed, 68. + 1.29 * speed, passive);
    const double edgeRate = FMath::Lerp(142. + 4.22 * speed, pullRate, fast);
    const double rateBefore = FMath::Min(liftSpeed, liftBudget);
    const double toFull = (liftBudget - rateBefore) / pullRate;
    const double firstRise = (rateBefore + liftBudget) * .5 * toFull;
    double canopyPace = horizontal;
    auto leaveRoom = [&](double top, double metres, double horizon) {
        // A confirmed strike takes precedence at the object itself.
        if (horizontal < 4. || (exposure >= .57 && horizon + .076 > door.collision.seconds))
            return;
        const double metresUp = top + contact + .15 - pos.Z;
        if (metresUp < .024)
            return;
        const double time = metresUp >= firstRise
                                ? toFull + (metresUp - firstRise) / liftBudget
                                : (sqrt(rateBefore * rateBefore + 2. * pullRate * metresUp) - rateBefore) / pullRate;
        if (time > horizon)
            canopyPace = FMath::Min(canopyPace, metres / time);
    };
    for (int i = 1; i <= 18; i++)
    {
        double t = .015 * i + .0031 * i * i;
        double m = t * horizontal;
        double curve = course + yawRate * t * (.46 - .121 * t);
        V p = pos + (threading ? ahead : forwardOf(curve)) * m;
        double hill = floorZ(p.X, p.Y);
        double h = avoid(p, GuideRadius + FMath::Min(guided ? shoulderPad : 2.35, m * .103));
        if (byArch)
        {
            if (threading)
            {
                double ceiling = arch.cap(p, true);
                if (ceiling < 70.)
                {
                    // The first obstruction overhead has priority over
                    // lift, with space left for the tip of the hat.
                    double safe = FMath::Max(1.36, ceiling - 3.39);
                    underRoof =
                        FMath::Min(underRoof, (safe - pos.Z + (.53 * horizontal + 8.) * t * t) / (t + .074));
                }
            }
            else
                h = FMath::Max(h, arch.cap(p) + 2.79);
        }
        if (i == 4)
            floorAhead = hill;
        // An isolated groove can briefly look like a cliff between two
        // hills. Only let go of terrain following if the ground stays
        // well below us across the next stretch of the flight path.
        if (i >= 5 && i <= 13)
            farBank = FMath::Max(farBank, hill);
        rise = FMath::Max(rise, hill - m * (.84 + .59 * t));
        // Span a hollow between two high banks. Look along the actual
        // heading for a lower bound on the vertical speed needed at
        // the next ridge. The quadratic allowance lets us descend into
        // a broad valley or leave a cliff with open water below it.
        if (guided && attached)
        {
            const double climbNeeded = hill + clearance - pos.Z - .16;
            const double budget = (8.7 + .102 * horizontal) * t * t;
            const double tangent = (climbNeeded - budget) / (t + .104);
            const double blend = smooth(1.26, .68, t);
            rollover = FMath::Max(rollover, FMath::Lerp(-maxDown, tangent, blend));
        }
        double braking = .5 * (63. + 2.3 * horizontal) * t * t;
        gentleLimit = FMath::Max(gentleLimit, (hill + contact - pos.Z - .03 - braking) / (t + .012));
        if (h > hill + .22)
        {
            if (!byArch && t < .78)
                leaveRoom(avoid(p, .14), m, t);
            double relief = m * (.044 + .53 * sat(m / (14. + horizontal * .59)) + .13 * t);
            canopyTop = FMath::Max(canopyTop, h - relief);
            // A standing start or a late turn can put a crown inside
            // the whole lead distance at once. Save some forward travel
            // if the outstanding climb would otherwise be near vertical.
            if (guided)
            {
                const double grade = (h + contact - pos.Z) / (m + 1.);
                double close = smooth(.84, .27, t) * smooth(.56, 1.37, grade);
                resistance = FMath::Max(resistance, close);
            }
            double pad = FMath::Min(1.96, m * .13);
            obstacleLimit = FMath::Max(obstacleLimit, (h + contact + pad - pos.Z - .035) / (t + .035) - 13. * t);
        }
    }
    // Thin sea stacks can fit between the long, distant samples. Sweep the
    // near path at roughly one metre intervals, with two shoulder probes.
    // In a plunge this reserves time to ease out before a sharp lip.
    if (horizontal > 2. && low < 144.)
    {
        for (int j = 1; j <= 38; j++)
        {
            double t = j * .0165, m = horizontal * t;
            V fwd = threading ? ahead : forwardOf(course + yawRate * t * (.46 - .121 * t));
            V p = pos + fwd * m, side = (Z ^ fwd) * (SaddleRadius + .72 * smooth(0., 28., m));
            double drop = FMath::Lerp(SoleAllowance, .49, smooth(9., 24., m));
            double h = FMath::Max3(floorZ(p.X, p.Y), floorZ(p.X + side.X, p.Y + side.Y) - drop,
                                   floorZ(p.X - side.X, p.Y - side.Y) - drop);
            if (byArch && !threading)
                h = FMath::Max(h, FMath::Max3(arch.cap(p), arch.cap(p + side), arch.cap(p - side)) + 2.61);
            // Account for the leading and trailing edges of the same
            // shoulder sweep as hullFloor. A narrow summit can fit
            // between the centre and lateral samples in a steep dive.
            if (j <= 15)
            {
                V lead = p + SaddleRadius * fwd, tail = p - SaddleRadius * fwd;
                h = FMath::Max3(h, height(lead.X, lead.Y) - drop, height(tail.X, tail.Y) - drop);
            }
            if (j <= 25)
            {
                // The end of a branch can fall between the long probes.
                // Include its apex when reserving the last few metres of rise.
                double over = avoid(p, .23 + FMath::Min(guided ? shoulderPad : 1.56, m * .097));
                if (over > h + .23)
                {
                    double reserve = FMath::Min(1.77, .22 * m);
                    obstacleLimit = FMath::Max(obstacleLimit,
                                               (over + contact + reserve - pos.Z - .02) / (t + .009) - 13. * t);
                }
            }
            double cost = .5 * (35. + 1.41 * horizontal) * t * t;
            double pad = FMath::Min(1.75, smooth(.0, 9., m) * .024 * horizontal);
            gentleLimit = FMath::Max(gentleLimit, (h + contact + pad - pos.Z - .031 - cost) / (t + .002));
            // Do we have room to bend the trajectory upwards before the
            // next wall? Trade forward speed for climb over a short arc.
            // The grade test leaves ordinary uphill runs unrestricted.
            double deficit = (h + contact - pos.Z - FMath::Max(0., liftSpeed) * t - 1.37 * cost) / (m + 1.);
            double grade = (h - ground) / (m + .55);
            double severity = smooth(.04, .56, deficit) * smooth(.47, 1.48, grade) * smooth(.53, .12, t);
            resistance = FMath::Max(resistance, severity);
        }
    }
    // A diving broom can cross a narrow lip between the long probes.
    // Test the same eight boot offsets as the final sweep, including
    // the diagonals. Leave 8 ms of descent in hand as the probes approach
    // the lip. Otherwise the final sweep divides a few centimetres of
    // overlap by dt and turns that correction into an upward kick.
    const double plunge = smooth(9., 25., -liftSpeed) * smooth(22., 12., low);
    if (plunge > .0)
    {
        constexpr double interval = .008;
        const double reserve = FMath::Min(.32, -liftSpeed * interval);
        double bootLimit = gentleLimit;
        for (int i = 1; i <= 8; ++i)
        {
            const double t = interval * i;
            const V direction = threading ? ahead : forwardOf(course + yawRate * t * (.46 - .121 * t));
            const double floor = hullFloor(pos + direction * (horizontal * t)) + contact;
            const double cost = .5 * (35. + 1.41 * horizontal) * t * t;
            bootLimit = FMath::Max(bootLimit, (floor + reserve - pos.Z - cost) / (t + .002));
        }
        gentleLimit = FMath::Lerp(gentleLimit, bootLimit, plunge);
    }
    // On a standing start the constant-speed probes barely leave the
    // saddle. Anticipate the first fraction of a second of thrust so
    // the boots clear a rising bank before it catches the front sweep.
    if (attached && !byArch && low < 3.5 && pace > speed && speed < 32.)
    {
        const double weight = smooth(32., 20., speed) * smooth(3.5, 2., low);
        double launch = -10000.;
        for (int j = 1; j <= 6; ++j)
        {
            const double t = .025 * j;
            const double surge = (pace - speed) * (t - follow(drive, t) / drive);
            const double m = horizontal * t + surge * travelFactor;
            const double riseAtBoot = hullFloor(pos + ahead * m) + contact - pos.Z;
            // Keep some of the extra distance as room for the vertical
            // response. The sweep itself allows less lift per step at
            // high frame rates, so reserve this in metres, not frames.
            const double reserve = .044 + .25 * smooth(.018, .31, surge);
            launch = FMath::Max(launch, (riseAtBoot + reserve) / (t + .019) - 10. * t);
        }
        gentleLimit = FMath::Lerp(gentleLimit, FMath::Max(gentleLimit, launch), weight);
    }
    resistance *= 1. - exposure;
    headwall += follow(resistance > headwall ? 10.2 : 4.86, dt) * (resistance - headwall);
    double support = ground;
    if (guided)
    {
        // In low flight maintain the chosen height above the skyline.
        // In level flight above the ground-following band, rise only
        // for an obstruction, then recover the entry altitude.
        double roomZ = attached ? clearance : Overflight::HighClearance;
        // Include part of a surge on takeoff. At low speed a
        // constant-velocity projection can miss the first tree.
        const double surge = FMath::Clamp(.24 * (acceleration - 4.), 0., FMath::Max(0., pace - speed));
        double path = approachFloor(ground, FMath::Min(speed, horizontal * 1.18) + surge, roomZ);
        double crest = FMath::Max(path, local);
        if (attached)
            overflight.returnZ = Overflight::None;
        else if (!overflight.above() && crest + roomZ > pos.Z + .025)
            overflight.returnZ = pos.Z;
        double baseZ = attached ? ground : FMath::Max(ground, (overflight.above() ? overflight.returnZ : pos.Z) - roomZ);
        // A descending broom may already be below a receding skyline
        // when the ground falls away. A past crown may soften the drop,
        // but should never pull us back uphill into empty air.
        if (attached && liftSpeed < 0. && overflight.active())
        {
            const double coast = pos.Z - roomZ + .11 * FMath::Min(0., liftSpeed + 8.);
            overflight.floor = FMath::Min(overflight.floor, FMath::Max(crest, coast));
        }
        overflight.follow(baseZ, crest, horizontal, dt);
        if (overflight.above() && !overflight.active() &&
            fabs(overflight.returnZ - pos.Z) < .03 && fabs(liftSpeed) < .14)
            overflight.returnZ = Overflight::None;
        support = overflight.floor;
        coverHeight = -10000.;
        rise = FMath::Max(rise, local);
    }
    else
    {
        // A deliberate dive or landing releases the glide. Keep the
        // near-branch and roof clearance used by manual and free flight.
        overflight = {};
        double letGo = FMath::Lerp(7. + horizontal * .41, maxDown * 1.01, keys.lift < 0 ? authority : 0.);
        coverHeight = FMath::Max(canopyTop, coverHeight - dt * letGo);
        support = coverHeight;
        rise = FMath::Max(rise, coverHeight);
    }
    canopy += follow(7.5, dt) * (smooth(.26, 4.1, support - ground) - canopy);
    double climb = command;
    double required = rise + contact;
    if (door.orders.active && keys.interact && keys.lift == 0.)
    {
        // E requests altitude only. The player still owns the throttle,
        // bank, dive and brake, including the energy carried to touchdown.
        double descend = (rise + .993 - pos.Z) * 2.46;
        climb = FMath::Clamp(descend, -9.8, maxUp);
        clearance = FMath::Clamp(low, .79, 9.85);
    }
    else if (overflight.above())
    {
        const double desiredZ = FMath::Max(overflight.returnZ, support + Overflight::HighClearance);
        climb = FMath::Clamp((desiredZ - pos.Z) * Overflight::Response, -maxDown, maxUp);
    }
    else if (attached && (speed > .7 || overflight.active() || canopy > .025))
    {
        double wanted = FMath::Max(rise, support) + clearance;
        V back = pos - ahead * (horizontal * .052);
        double dz = FMath::Clamp((floorAhead - floorZ(back.X, back.Y)) / .1616, -speed * .97, speed * .9);
        const bool openDrop = FMath::Max(ground, farBank) + clearance + 12. < pos.Z;
        if (openDrop && local <= ground + .15 && dz < -.61 * speed && canopy < .1)
            attached = false;
        else
        {
            const double slope = .89 * dz * (1. - canopy);
            const double driftZ = FMath::Clamp((liftSpeed - slope) / 9.6, -.59, .59);
            const double responseZ = guided ? FMath::Lerp(7.45, Overflight::Response, canopy) : 7.45;
            climb = FMath::Clamp((wanted - pos.Z - liftTrim * driftZ) * responseZ + slope, -maxDown, maxUp);
            if (guided)
            {
                const double weight = smooth(6., 22., horizontal) * smooth(1., .3, canopy);
                climb = FMath::Lerp(climb, FMath::Max(climb, rollover), weight);
            }
        }
    }
    if (pos.Z - required < 8.)
    {
        double fall = FMath::Clamp((floorAhead - ground) / .1096, -.88 * speed, 0.) * (1. - canopy);
        double stopping = FMath::Max(0., pos.Z - required);
        climb = FMath::Max(climb, fall - sqrt(2. * stopping * (42. + speed * 4.1)));
    }
    if (required > pos.Z)
        climb = FMath::Max(climb, 9.2 * (required - pos.Z));
    climb = FMath::Clamp(FMath::Max3(climb, gentleLimit, obstacleLimit), -maxDown, maxUp);
    if (hazard)
    {
        // A fast, nearly normal approach can outfly the broom's lift.
        // Keep what the pilot asked for, including an escape climb.
        // A low run toward a distant building still follows the grass.
        double aimed = command;
        if (!manual && attached && door.collision.seconds > .255)
            aimed = FMath::Clamp(.72 * (floorAhead - ground) / .1096, -8., 8.);
        // Keep enough assistance to clear intervening ground or
        // branches. Cutting all lift for a distant hazard can stop
        // the broom on an unrelated stone long before reaching it.
        // Leave the last few metres free of any pull over the face.
        if (command >= .0 && horizontal > 27.)
        {
            const double lead = door.collision.obstacle ? .061 : .044;
            const double untilFace = FMath::Min(.52, door.collision.seconds - lead);
            for (double t = .021; t < untilFace; t += .021)
            {
                const V sample = pos + ahead * (horizontal * t);
                const double cushion = .147 + .473 * smooth(.052, .178, t);
                const double riseAtBoot = hullFloor(sample) + contact + cushion - pos.Z;
                const double lift = (riseAtBoot + .052 * (riseAtBoot / t - liftSpeed)) / t;
                aimed = FMath::Max(aimed, FMath::Min(27.5, lift));
            }
        }
        climb = FMath::Lerp(climb, FMath::Clamp(aimed, -maxDown, maxUp), exposure);
    }
    if (threading)
        climb = FMath::Clamp(FMath::Min(climb, underRoof), -maxDown, maxUp);
    // Bleed off lift through the last few seconds of a climb. Level
    // into a cruise above the clouds instead of hitting a hard ceiling.
    constexpr double ceiling = 1460.;
    climb = FMath::Min(climb, 1.43 * (ceiling - pos.Z));
    const bool mustRise = climb > liftSpeed &&
                          (pos.Z < required || gentleLimit > liftSpeed || obstacleLimit > liftSpeed);
    const bool reversing = keys.lift * liftSpeed < 0.;
    double verticalResponse = keys.lift && !reversing ? 5.9 : 9.6;
    if (mustRise || (threading && liftSpeed > underRoof))
        verticalResponse = 15.;
    else if (climb > liftSpeed && pos.Z - required < margin + .8)
        verticalResponse = FMath::Lerp(15., verticalResponse, liftTrim);
    // A grade calls for moderate assistance. It cannot throw the
    // pilot into a full-power climb. Preserve the pilot's own pitch
    // authority and the momentum at the start of a release. Apply the
    // same budget to the predictor and the final swept boot clearance.
    const double previousLift = liftSpeed;
    if (canopyPace < horizontal)
    {
        const double brake = (74. + .93 * speed) * dt;
        const double limited = FMath::Max(canopyPace, FMath::Min(horizontal, carried) - brake);
        freeSpeed = horizontal = limited;
    }
    const double sinkBudget = FMath::Min(maxDown, FMath::Max(16.2 + .314 * speed, -command));
    const double intent = FMath::Clamp(climb, -sinkBudget, liftBudget);
    double impulse = follow(verticalResponse, dt) * (intent - liftSpeed);
    liftSpeed += FMath::Clamp(impulse, -(79. + 4.3 * speed) * dt, pullRate * dt);
    liftSpeed = FMath::Clamp(liftSpeed, -maxDown, maxUp);
    const double allowedRate = FMath::Max(liftBudget, FMath::Max(previousLift, liftSpeed));
    // Entering a steep bank at speed can leave less than one step for
    // lift. Limit horizontal travel against the space the boots will
    // actually have at fixed times, including the lip of a narrow ridge.
    if (guided && exposure < .57 && low < 11. && horizontal > 3. &&
        (low < 2.8 || gentleLimit > previousLift + 4. || previousLift > 7.))
    {
        for (double horizon : {.058, .026, .012})
        {
            const double riseRoom = FMath::Max(0., previousLift) + .37 * edgeRate * horizon;
            const double cap = pos.Z + FMath::Min(allowedRate, riseRoom) * horizon;
            auto blocked = [&](double probeSpeed) {
                return hullFloor(pos + ahead * (probeSpeed * horizon)) + contact > cap;
            };
            if (!blocked(horizontal))
                continue;
            double lo = 0., hi = horizontal;
            for (int j = 0; j < 10; ++j)
            {
                double mid = .5 * (lo + hi);
                if (blocked(mid))
                    hi = mid;
                else
                    lo = mid;
            }
            freeSpeed = horizontal = lo;
        }
    }
    V next = pos + ahead * horizontal * dt;
    next.X = FMath::Clamp(next.X, -2080., 2030.);
    next.Y = FMath::Clamp(next.Y, -1820., 1820.);
    next.Z = FMath::Min(ceiling, pos.Z + liftSpeed * dt);
    // Even on a grazing encounter with the corner of a crag, keep the
    // upward impulse bounded. The exact swept test below can always
    // spend less lateral distance instead of catapulting the rider.
    double pull = FMath::Max(0., previousLift) + edgeRate * dt;
    double allowed = pos.Z + FMath::Min(allowedRate, FMath::Max(pull, liftSpeed)) * dt;
    auto solid = [&](V p) {
        double h = hullFloor(p);
        if (byArch && !threading)
            h = FMath::Max(h, arch.cap(p) + 2.38);
        return h;
    };
    double limit = solid(next) + contact;
    if (hazard && exposure >= .57 && next.Z <= limit)
    {
        // Prediction only changes assistance and the brace. Require a
        // real crossing of the swept boot/nose envelope before impact.
        const auto &hit = door.collision;
        // The outer 2.12 m of the object sweep is a soft buffer.
        // Compare the horizontal time-to-object against that buffer
        // plus the nose length. A terrain hit can be mostly vertical.
        const double reach = hit.obstacle ? 2.12 + 1.97 : FMath::Max(1.32, horizontal * .05);
        const double closingPace = hit.obstacle ? horizontal : FMath::Max(horizontal, fabs(liftSpeed));
        const V incoming = ahead * horizontal + liftSpeed * Z;
        const double inward = -(incoming | hit.normal);
        if (hit.seconds <= dt + reach / closingPace &&
            inward > 23. && inward > .432 * incoming.Size())
        {
            double lowT = .0, highT = 1.;
            for (int i = 0; i < 8; ++i)
            {
                const double mid = .5 * (lowT + highT);
                const V point = FMath::Lerp(pos, next, mid);
                if (point.Z > solid(point) + contact)
                    lowT = mid;
                else
                    highT = mid;
            }
            pos = FMath::Lerp(pos, next, lowT);
            door.collision.incoming = incoming;
            door.collision.closing = inward;
            door.strike(*this);
            return;
        }
    }
    if (limit > allowed)
    {
        // A near-vertical wall cannot be crossed in one simulation step.
        // Trade forward travel for lift, preserving the swept ground clearance.
        double lo = 0, hi = 1;
        for (int s = 0; s < 7; s++)
        {
            double f = (lo + hi) * .5;
            if (solid(FMath::Lerp(pos, next, f)) + contact > allowed)
                hi = f;
            else
                lo = f;
        }
        next = FMath::Lerp(pos, next, lo);
        freeSpeed = horizontal * lo;
        limit = allowed;
    }
    if (next.Z < limit)
    {
        next.Z = limit;
        liftSpeed = (next.Z - pos.Z) / dt;
    }
    if (next.Z >= ceiling)
        liftSpeed = FMath::Min(0., liftSpeed);
    if (byArch)
        arch.guide(pos, next, limit, dt, liftSpeed);
    // For a brief trim the broom's visible angle should start settling
    // as soon as the key comes up. Inertia can still carry it a few
    // centimetres. Keep the slope or crown's contribution to lift and
    // fade back to the measured path while reattaching to the ground.
    double tiltSpeed = liftSpeed;
    if (!manual && !keys.interact && !mustRise && !overflight.above() && liftTrim > .0)
    {
        const double supportLift = FMath::Clamp(climb - command, FMath::Min(.0, liftSpeed),
                                               FMath::Max(.0, liftSpeed));
        tiltSpeed = FMath::Lerp(liftSpeed, supportLift, smooth(.0, .47, liftTrim));
    }
    double desired = FMath::RadiansToDegrees(atan2(tiltSpeed, horizontal + 4.7));
    desired *= .53 + .47 * smooth(0., 11., speed);
    // Settle into a hover with the broom level when braking short of
    // the obstacle. A deliberate vertical move keeps its normal pitch.
    if (guided && !keys.lift)
        desired *= smooth(.2, 8., speed);
    // The visible shaft trails path changes. On release, let it
    // fall away from the angle already on screen without finishing
    // the command that was in the filter. Leave safety corrections free.
    if (!keys.lift && levelOut.active() && desired * levelOut.attitude > .0)
    {
        const double decayToLevel = smooth(levelOut.duration, .0, levelOut.clock);
        desired = FMath::CopySign(FMath::Min(fabs(desired), fabs(levelOut.attitude) * decayToLevel), desired);
    }
    double rateLimit = (105. + 35. * smooth(21, 65, speed)) * dt;
    pitch += FMath::Clamp(follow(5.8, dt) * (FMath::Clamp(desired, -72., 59.) - pitch), -rateLimit, rateLimit);
    pos = next;
}

void FValley::chase(double dt, V travel)
{
    const double fast = smooth(3., 67., speed);
    const double looking = orbitView.amount();
    const bool near = zoom < 1.5;
    const double carve = near ? smooth(12., 61., speed) : 0.;
    const double steep = smooth(19., 49., pitch) * smooth(76., 10., altitude);
    double yawOffset = -turnArc * (.36 + .29 * fast + .12 * carve) * (1. - .92 * steep);
    V side = Z ^ forwardOf(yaw);
    // Bank with a slope beside the pilot, never with a submerged reef.
    // A straight run through the channel should keep the horizon level.
    const double crossSlope =
        floorZ(pos.X + side.X * 2, pos.Y + side.Y * 2) - floorZ(pos.X - side.X * 2, pos.Y - side.Y * 2);
    double cant = FMath::Clamp(crossSlope * 2.68, -11., 11.) * smooth(13, 1, altitude) * smooth(9, 41, speed);
    double descent = fast * smooth(5., 34., -liftSpeed) * smooth(31., 4., altitude);
    double skim = onWater ? smooth(6.8, 1.72, altitude) * smooth(11., 37., speed) : 0.;
    chaseWater += (initializeCamera ? 1 : follow(3.2, dt)) * (skim - chaseWater);
    // Let the advancing pressure lines occupy the lower half of the
    // frame. Ease back to a level horizon on inland water and in a
    // climb. A deliberate orbit still owns the lens completely.
    const double glide = chaseWater * fast * smooth(739., 981., pos.X) * smooth(35., 9., pos.Z) *
                         (1. - smooth(11., 38., fabs(pitch))) * (near ? 1. : .423);
    double upperAir = smooth(810, 1260, pos.Z) * smooth(88., 318., altitude) * smooth(17., 49., speed) *
                      (1. - smooth(13., 46., fabs(pitch))) * (near ? 1. : 0.);
    skyView += (initializeCamera ? 1. : follow(upperAir > skyView ? 3.6 : 5.8, dt)) * (upperAir - skyView);
    // At a genuine precipice, tuck behind one shoulder to reveal the
    // falling ground. Release the camera as the broom tips into the drop.
    // The wide view keeps its normal framing throughout.
    double close = 0., shoulderAngle = 0.;
    if (near && speed > 19. && altitude < 48. && !onWater)
    {
        double reach = FMath::Clamp(speed * 1.214, 41., 84.);
        V center = pos + forwardOf(course + yawRate * .17) * reach;
        auto floor = [&](V p) { return floorZ(p.X, p.Y); };
        V beam = side * (.229 * reach);
        double h = floor(center), left = floor(center - beam), right = floor(center + beam);
        double fall = pos.Z - altitude - (h * .68 + .16 * (left + right));
        double exposure = smooth(25., 68., fall) * smooth(.46, .87, fall / reach);
        close = exposure * smooth(48., 13., altitude) * smooth(19., 45., speed) * smooth(44., 11., fabs(pitch)) *
                smooth(58., 21., fabs(yawRate));
        shoulderAngle = FMath::Clamp(13.74 + (left - right) * .153, -17., 19.);
    }
    crestView += (initializeCamera ? 1. : follow(close > crestView ? 5.59 : 3.43, dt)) * (close - crestView);
    crestAngle += (initializeCamera ? 1. : follow(5.3, dt)) * (shoulderAngle * close - crestAngle);
    // Move over one shoulder in open air, leaving a little leading room on
    // the other side. Unwind this offset when the rider starts to steer.
    // The camera trails the actual bank in either direction on a curve.
    const double level = 1. - smooth(2.4, 8.5, fabs(turnArc));
    const double offset = skyView * level * (13.61 + 1.24 * sin(clock * .637));
    if (initializeCamera)
        shoulder = offset;
    spring(shoulder, shoulderRate, offset, 11.3, dt);
    yawOffset += crestAngle + shoulder;
    // Ground detail should pass just below the boots on a fast run. Ease
    // the lens out over deep water and as the ground drops away on a dive.
    double across = near ? smooth(5., 47., speed) * smooth(40., 7., altitude) : 0.;
    fieldView += (initializeCamera ? 1. : follow(4.8, dt)) * (across - fieldView);
    const double meadow = fieldView * (1. - crestView) * (1. - chaseWater) * (1. - skyView);
    // Let the camera swing a little further outside a fast, low bend.
    // The pitch term settles with speed and clearance so that a pilot
    // can still read the meadow ahead on the exit.
    yawOffset -= turnArc * meadow * .101 * (1. - steep);
    double pitchTarget = pitch * (.64 + .29 * smooth(24, 62, fabs(pitch))) - 6.8 + fast * 2. - 8.6 * descent +
                         chaseWater * 3.44 + skyView * 5.78 - crestView * 2.08 + meadow * 2.34 - glide * 8.23;
    // Look down the fall line as soon as the lift gives way. Waiting for
    // the saddle to complete its pitch puts the straw across the rider's
    // face and hides the water during the first part of a plunge.
    const double plunge = carve * smooth(5., 31., altitude) * smooth(13., 58., -liftSpeed);
    if (plunge > 0.)
    {
        double path = FMath::RadiansToDegrees(atan2(travel.Z, travel.Size2D() + .15 * dt));
        const double angle = FMath::Max(-78., path - 6.85);
        pitchTarget = FMath::Lerp(pitchTarget, FMath::Min(pitchTarget, angle), .93 * plunge);
    }
    if (liftSpeed < 0 && pitch > 0)
    {
        // A long boom can clear the back of the lip while the rider
        // is still finishing an upward arc in front of it.
        const double arc = smooth(0., 29., -liftSpeed) * smooth(11., 33., pitch);
        pitchTarget = FMath::Lerp(pitchTarget, FMath::Min(pitchTarget, -23.), arc);
    }
    if (pitch > 9 && altitude < 35 && speed > 9.)
    {
        // As a slope rolls over the rider can still be pointing uphill.
        // Start levelling the lens before the camera arrives at that crest.
        double reach = 3.8 + .361 * travel.Size2D() / dt;
        V next = pos + forwardOf(course) * reach;
        double rise = floorZ(next.X, next.Y) - (pos.Z - altitude);
        double terrain = FMath::RadiansToDegrees(atan2(rise, reach));
        double ahead = FMath::Clamp(terrain + 7., -16., 50.);
        double anticipation = smooth(35., 8., altitude) * smooth(9., 35., pitch);
        pitchTarget = FMath::Lerp(pitchTarget, FMath::Min(pitchTarget, ahead), .77 * anticipation);
    }
    double distance = zoom * (5.83 + fast * .57) + .014 * FMath::Clamp(acceleration, -17., 27.);
    distance += chaseWater * (1.147 + 1.441 * boost - (near ? .83 : 0.)) - meadow * 1.91 - skyView * 3.155 -
                crestView * 3.162;
    // Make space for the tail as soon as lift builds, before a rising
    // broom has swung through the bottom of the close chase view.
    const double updraft = smooth(2., 24., liftSpeed) * (1.982 * skyView + 1.58 * crestView + .774 * meadow);
    distance += .48 * skyView * (1. - level) + updraft - .644 * plunge * (1. - crestView) - .436 * glide;
    double fov = 72. + fast * 14.2 + boost * 8.7 - skyView * 9.47 - crestView * 9.72 - meadow * 4.07;
    if (looking > 0.)
    {
        distance = FMath::Lerp(distance, near ? 4.29 + .404 * fast : 8.85 + 1.98 * fast, looking);
        fov = FMath::Lerp(fov, near ? 64.3 + fast * 12.9 : fov, looking);
        pitchTarget = FMath::Lerp(pitchTarget, -7.1 + .21 * pitch, looking);
    }
    pitchTarget = FMath::Clamp(pitchTarget + orbitView.tilt, -84., 70.);
    double rate = initializeCamera ? 1 : follow(7.6, dt);
    double oldYaw = camYaw;
    camYaw += rate * FMath::FindDeltaAngleDegrees(camYaw, yaw + yawOffset);
    // The boom can still be turning in the old direction when the
    // pilot reverses a bank. Continue its measured angular velocity,
    // then integrate its decay into the current turn over the sweep.
    double driftRate = initializeCamera ? 0. : FMath::FindDeltaAngleDegrees(oldYaw, camYaw) / dt - yawRate;
    const double boomYaw = camYaw + orbitView.yaw;
    camPitch += rate * (pitchTarget - camPitch);
    const double bank = roll * (.421 + .068 * carve + .047 * meadow) + cant + crestAngle * .314 + shoulder * .173;
    camRoll += (initializeCamera ? 1 : follow(4.7, dt)) * (FMath::Clamp(bank, -27., 27.) - camRoll);
    camDist += (initializeCamera ? 1 : follow(4.45, dt)) * (distance - camDist);
    camFov += (initializeCamera ? 1 : follow(4.4, dt)) * (fov - camFov);
    const double heightBias = FMath::Lerp(
        .84 - .27 * fast - .254 * chaseWater - .326 * skyView - .379 * crestView - .216 * meadow, .299, looking);
    V focus = pos + Z * heightBias;
    // Swing on an arc about the rider, keeping the framing constant. The
    // outside of a turn travels a different route from the broom. Probe the
    // swept boom ahead to see a tree or cliff before it reaches us.
    double wanted = camPitch;
    double extension = 1.;
    const V turn = Z ^ travel;
    const double orbit = FMath::DegreesToRadians(yawRate);
    // With a long boom the pilot can already be falling on the far
    // side of a ridge while the camera is still climbing the near side.
    // Project more of the available downward acceleration on rollover.
    // Braking just past a crest can leave the broom descending in
    // place while the boom is still on the other side. In that case
    // give a short arm the same lead as the wide chase camera.
    const double dropInPlace = smooth(14., 3., speed) * smooth(6., 17., -liftSpeed) * smooth(24., 11., altitude);
    const double longArm = smooth(7., 13., camDist);
    const double rollover =
        FMath::Max(dropInPlace, longArm * smooth(1., 36., -liftSpeed) * smooth(46., 8., altitude));
    // A glide keeps support long after we pass a treetop. Predict
    // its downward curvature with a bounded acceleration. Projecting
    // an emergency dive here raises the boom metres over a tree we
    // already cleared. Keep the wider sweep for dives and sharp turns.
    const double gliding = overflight.active()
                               ? smooth(.12, .74, canopy) * smooth(54., 12., fabs(yawRate)) *
                                     smooth(24., 11., -liftSpeed)
                               : 0.;
    const double fallBudget = FMath::Lerp(30. + .76 * speed + 34. * canopy + rollover * (28. + .95 * speed),
                                         .5 * (11. + .38 * speed), gliding);
    // A sideways look during a fast climb sweeps the camera across
    // the side of the tree before Lark clears its crown. Check the
    // longer arc early enough to swing up within the pitch limit.
    const double crossing = looking * smooth(9., 27., liftSpeed) * smooth(34., 9., altitude);
    const double crestDive = longArm * smooth(5., 26., pitch) * smooth(42., 14., altitude);
    const double lead = FMath::Max(crossing, crestDive);
    const int scans = 8 + FMath::CeilToInt(5. * lead);
    // On a fast sideways orbit the camera may cover two metres in
    // one sample. Sweep the gaps too, including the near side of a
    // crown that the current flight line only just misses.
    const int divisions = crossing > .0 ? 3 : 1;
    for (int sample = 0; sample <= scans * divisions; sample++)
    {
        const double priorExtension = extension;
        const double slot = double(sample) / divisions;
        double t = slot * .03;
        V start = focus + (travel + .5 * turn * orbit * t) * (t / dt);
        double fall = t * t * fallBudget;
        start.Z = FMath::Max(start.Z - fall, avoid(start, .14) + .68 + heightBias);
        double projectedYaw = boomYaw + (yawRate + orbitView.yawSpeed) * t;
        projectedYaw += FMath::Clamp(driftRate, -231., 231.) * follow(7.6, t) / 7.6;
        V back = -forwardOf(projectedYaw);
        double angle = camPitch;
        const double reach = camDist * FMath::Cos(FMath::DegreesToRadians(.71 * camPitch));
        if (arch.nearby(start, camDist) && arch.distance(start) > 1.5)
        {
            // The overhanging lip can pass between the rider and a
            // sideways camera. Retract before the lens reaches it.
            double pitchRad = FMath::DegreesToRadians(armPitch);
            V ray = back * cos(pitchRad) - Z * sin(pitchRad);
            double fit = arch.viewDistance(start, start + ray * camDist);
            double room = FMath::Max(1.68, fit - .61) + t * (11. + .231 * camDist);
            if (fit < camDist - .001)
                extension = FMath::Min(extension, room / camDist);
        }
        for (int i = 1; i <= 17; i++)
        {
            const double h = reach * i / 17.;
            // A predicted path can momentarily cross the wrong side of a
            // ridge. Near the pivot only the actual pose is authoritative.
            if (sample && h < .66 + 3.8 * t)
                continue;
            V center = start + back * h;
            // Check visibility at the rider end, room for the full near
            // plane at the lens end. A lens-sized sphere at the pivot
            // can lever the entire camera up over a passing rock edge.
            const double width = smooth(.0, 2.4, h);
            const double sweep = t * t * (8.1 * crossing + 2.05 * crestDive);
            double floor = avoid(center, .057 + .155 * width + .637 * t + sweep) + .121 + .44 * width;
            double cap = FMath::RadiansToDegrees(atan2(start.Z - floor, h));
            angle = FMath::Min(angle, cap);
            if (looking > .001 && cap < armPitch - 6.8 - 87. * t + crossing * (5.8 + 46. * t))
            {
                // A side view can intersect the face of a cliff even
                // though the travel direction remains clear. Pull the
                // boom in before the player looks across that face.
                double fit = FMath::Max(2.48 - .87 * crossing, h - .36 - .46 * crossing) +
                             t * (7.6 + .47 * camDist - 5.9 * crossing);
                extension = FMath::Min(extension, fit / camDist);
            }
        }
        const double forecast = angle + t * (79. - 31. * rollover - 34. * lead);
        const double aheadWeight = slot <= 8. ? 1. : smooth(.0, 1., lead * 5. - ceil(slot - 9.));
        const double weight = sample % divisions ? aheadWeight * smooth(.0, .223, crossing) : aheadWeight;
        wanted = FMath::Lerp(wanted, FMath::Min(wanted, forecast), weight);
        extension = FMath::Lerp(priorExtension, extension, weight);
    }
    if (initializeCamera)
        armPitch = wanted;
    double change = follow(wanted < armPitch ? 27.1 : 11.45, dt) * (wanted - armPitch);
    // Keep pace with the saddle through a sustained dive over a lip.
    // The wide lens can spend half a second swinging down from +50°.
    // If we lag the pitch limit the last few degrees arrive all at once.
    const double chaseDive = FMath::Max(dropInPlace, longArm) * smooth(4., 11., armPitch - wanted);
    armPitch += FMath::Clamp(change, -(126. + 28. * chaseDive) * dt, 112. * dt);
    double &reach = orbitView.reach;
    double reopen = FMath::Lerp(1.82, 4.3, smooth(.16, .68, reach)) * (1. - .61 * crossing);
    reach += follow(extension < reach ? 15.8 : reopen, dt) * (extension - reach);
    const V axis = FRotator(armPitch, boomYaw, 0).Vector();
    double arm = reach * camDist;
    V eye = focus - axis * arm;
    // Last, test the exact pose. This covers the remaining horizontal
    // displacement after a pitch change and sharp turns between probes.
    double safeZ = eye.Z;
    for (int i = 1; i <= 18; i++)
    {
        double u = i / 18.;
        V p = FMath::Lerp(focus, eye, u);
        const double width = smooth(.0, 2.4, u * arm);
        double h = avoid(p, .048 + .132 * width) + .09 + .433 * width;
        if (!initializeCamera && looking > .0001 && h > p.Z)
        {
            // If neither the pitch spring nor the forward sweep had
            // space to respond, stay on this side of the obstruction.
            // Keep a spherical margin around the camera's new position.
            const double sight = FMath::RadiansToDegrees(atan2(focus.Z - h, V::Dist2D(focus, p)));
            if (sight < aimPitch - 11.4)
            {
                double nearSide = (i - 1) * arm / 18.;
                double minArm = FMath::Lerp(2.18, 1.28, smooth(34., 64., fabs(orbitView.yaw)));
                if (nearSide > minArm)
                {
                    safeZ = focus.Z + (safeZ - focus.Z) * (nearSide / arm);
                    arm = nearSide;
                    reach = arm / camDist;
                    eye = focus - axis * arm;
                    safeZ = FMath::Max(safeZ, avoid(eye, .18) + .523);
                    break;
                }
            }
        }
        safeZ = FMath::Max(safeZ, focus.Z + (h - focus.Z) / u);
    }
    eye.Z = safeZ;
    // The side of a crown can catch a short boom as Lark emerges,
    // or sit between the saddle and a long boom on a sudden dive.
    // Before forcing the lens to catch up in a single frame, try
    // the steepest sight line that preserves the current framing.
    const double lowest = aimPitch - 12.6 - 142. * dt;
    if (!initializeCamera && (focus - eye).Rotation().Pitch < lowest)
    {
        const V ray = FRotator(lowest, boomYaw, .0).Vector();
        const double step = arm / 32.;
        double length = .0;
        for (int i = 1; i <= 32; ++i)
        {
            const double along = i * step;
            const V p = focus - ray * along;
            const double width = smooth(.0, 2.4, along);
            const double room = p.Z - avoid(p, .048 + .132 * width);
            if (room < .09 + .433 * width)
                break;
            if (room > .523)
                length = along;
        }
        if (length > 1.24)
        {
            arm = length;
            reach = length / camDist;
            eye = focus - ray * arm;
        }
    }
    if (arch.nearby(focus, camDist + 1.))
    {
        double extent = V::Dist(focus, eye);
        double fit = arch.viewDistance(focus, eye);
        if (fit < extent && extent > .001)
        {
            eye = FMath::Lerp(focus, eye, fit / extent);
            reach = FMath::Min(reach, fit / camDist);
        }
    }
    armPitch = (focus - eye).Rotation().Pitch;
    // Keep the rider legible while the field of view opens up and the camera
    // swings outside a bend. Only the camera receives the small air vibration.
    FRotator view = (focus - eye).Rotation();
    // A rock under the end of the boom can move the eye immediately. Allow
    // the rider to move in the frame for a beat while the lens catches up.
    if (initializeCamera)
        aimPitch = view.Pitch;
    // If an orbit is closing against a hillside, let the lens catch
    // the moving boom earlier. A long lag here can use up all the
    // framing room just as we need to clear the edge of a tree.
    double closeIn = smooth(.945, .52, reach) * smooth(2.4, 6., fabs(view.Pitch - aimPitch));
    double pitchStep = follow(16. + 10. * closeIn + 5. * chaseDive, dt) * (view.Pitch - aimPitch);
    aimPitch += FMath::Clamp(pitchStep, -(136. + 19. * chaseDive) * dt, 136. * dt);
    aimPitch = FMath::Clamp(aimPitch, view.Pitch - 12.8, view.Pitch + 12.8);
    aimError = view.Pitch - aimPitch;
    view.Pitch = aimPitch;
    initializeCamera = false;
    view.Yaw += (FMath::Clamp(turnArc * .167, -3., 3.) + fast * .087 * sin(clock * 12.17) - crestAngle * .394 -
                 shoulder * .522) *
                (1. - looking);
    view.Pitch += fast * .12 * sin(clock * 13.6);
    view.Roll = camRoll * (1. - .788 * looking);
    auto *lens = cam->GetCameraComponent();
    lens->SetFieldOfView(camFov);
    lens->PostProcessSettings.MotionBlurAmount = .163 + fast * .148 + boost * .053 - .081 * plunge;
    cam->SetActorLocationAndRotation(eye * 100, view);
    sky->SetWorldLocation(eye * 100);
    pc->SetControlRotation(view);
}

void FValley::deliver(V before, double dt)
{
    notice = FMath::Max(0., notice - dt);
    if (!route.IsValidIndex(target) || !pilot->IsVisible() || !door.orders.hasMail(target) ||
        door.orders.exchange < 1. || (!door.flying() && !door.ready()))
        return;
    auto &stop = route[target];
    dist = V::Dist(stop.pos, pos);
    V closest = FMath::ClosestPointOnSegment(stop.pos, before, pos);
    const bool passing = door.flying() && V::DistSquared(stop.pos, closest) < 29. * 29.;
    const bool inPerson = door.ready() && V::DistSquared(pos, homes.posts[target].feet) < 4. * 4.;
    if (passing || inPerson)
    {
        UE_LOG(LogTemp, Display, TEXT("Parcel %d at %s, %.1f m, %.1f s"), target + 1, stop.name, dist, clock);
        sendParcel(target);
        target++;
        notice = 3;
        if (route.IsValidIndex(target))
            dist = V::Dist(route[target].pos, pos);
    }
}

void FValley::move(float delta)
{
    inspect();
    const bool measure = !proof.IsEmpty() && !simulationOnly;
    double tick = measure ? FPlatformTime::Seconds() : 0.;
    auto lap = [&](double &field) {
        if (!measure)
            return;
        double sample = FPlatformTime::Seconds();
        field = 1000. * (sample - tick);
        tick = sample;
    };
    double dt = proof.IsEmpty()                     ? FMath::Clamp(double(delta), .0001, .1)
                : (routeTest || !studies.IsEmpty()) ? studyStep
                                                    : 1. / 60;
    FlightInput keys;
    if (proof.IsEmpty())
        keys = keyboard();
    else if (routeTest)
        keys = routeInputs();
    else if (!studies.IsEmpty())
        keys = perform();
    else
    {
        // Test the toggles after the six smoke-test pictures. Use the
        // same action path as the keyboard, with no desktop events.
        keys.switchCruise = frame == 391;
        keys.brake = frame == 392;
        keys.hud = frame == 393;
        keys.help = frame == 394 || frame == 395;
        keys.camera = frame == 396 || frame == 397;
        keys.terrain = frame == 398 || frame == 399;
        keys.detail = frame == 391 || frame == 399;
        keys.home = frame == 408;
    }
    if (door.orders.active)
        door.controls(*this, keys, dt);
    // A map is a safe stop even in mid-dive. Preserve every flight
    // integrator, the orbit, and the recipient's animation until resume.
    if (readChart(keys, dt))
    {
        if (!studies.IsEmpty())
            recordShot();
        if (!simulationOnly)
            mix(dt);
        telemetry(delta);
        return;
    }
    clock += dt;
    hintTime = FMath::Max(0., hintTime - dt);
    toggle(keys);
    V start = pos;
    // Aim for 120 Hz with enough headroom to keep 30 and 60 Hz on
    // four and two steps through small variations in display timing.
    // A 48 Hz frame needs three terrain probes on a steep approach.
    constexpr double minimumStepRate = 120. * .90;
    int steps = FMath::Max(1, FMath::CeilToInt(dt * minimumStepRate));
    for (int i = 0; i < steps; i++)
    {
        V before = pos;
        if (door.orders.active)
        {
            // At full sprint even a 120 Hz step can travel further than
            // the radius of a solid obstacle. Split the approach before
            // the follower can turn a direct hit into a vertical launch.
            // Camera, animation, cloth and the wake still tick as before.
            const double interval = dt / steps;
            const int probes = door.flying() && speed * interval > .47 ? 2 : 1;
            for (int probe = 0; probe < probes; ++probe)
                door.step(*this, keys, interval / probes);
        }
        else
            fly(keys, dt / steps);
        if (!simulationOnly && (door.flying() || (!door.deck && door.mode != Travel::Mount)))
            pressGrass(before, pos, clock - (steps - i - 1) * dt / steps, dt / steps);
    }
    V travel = pos - start;
    velocity = travel / dt;
    measuredSpeed = velocity.Size();
    idleTime = measuredSpeed < 1.5 ? idleTime + dt : 0;
    double helper = (legend || idleTime > .854) ? 1. : 0.;
    instructions += follow(helper > 0 ? 6.6 : 4., dt) * (helper - instructions);
    peakStep = FMath::Max(peakStep, fabs(travel.Z));
    altitude = pos.Z - floorZ(pos.X, pos.Y);
    lowestFlight = FMath::Min(lowestFlight, altitude);
    onWater = height(pos.X, pos.Y) <= water(pos.X, pos.Y) + .035;
    orientation = FRotator(pitch, yaw, roll);
    if (door.flying())
    {
        door.broom = pos + Z * (.048 * sin(clock * 2));
        door.facing = orientation;
    }
    const FTransform handle = door.swingBroom(*this);
    pilot->SetWorldLocationAndRotation(handle.GetLocation(), handle.GetRotation());
    // At the foot of a wall there may be nowhere on the requested side
    // to put a camera. Lean the orbit back along the clear approach path,
    // then restore the angle as soon as the broom crests the ridge.
    double wall = smooth(18., 53., pitch) * smooth(44., 9., altitude) * smooth(9., 32., velocity.Z);
    if (door.flying())
    {
        orbitView.update(keys.glance, keys.drag, keys.mouseX, keys.mouseY, dt, 1. - .814 * wall);
        chase(dt, travel);
    }
    deliver(start, dt);
    if (door.orders.active)
    {
        door.orders.update(*this, dt);
        door.view(*this, dt);
    }
    if (!studies.IsEmpty())
        recordShot();
    if (!proof.IsEmpty())
    {
        lastCam = cam->GetActorLocation() * .01;
        nearestEye = FMath::Min(nearestEye, lastCam.Z - avoid(lastCam));
    }
    if (!simulationOnly && !forestTiles.IsEmpty())
        approachGlade();
    lap(costs.pilot);
    // The same pose solve runs during automated clearance sweeps. Mesh
    // generation and the rest of the scene are skipped on those sweeps.
    if (!simulationOnly || door.orders.active)
        door.pip.update(*this, dt);
    animate(dt);
    static const bool trackSnow = FParse::Param(FCommandLine::Get(), TEXT("FlurryProbe"));
    if (!simulationOnly || trackSnow)
        homes.snow.follow(*this);
    if (!simulationOnly)
    {
        lap(costs.character);
        door.footprints(*this, dt);
        door.porch.warmth(*this);
        village(dt);
        lap(costs.village);
        // Keep waves and spray advancing on observer cameras too.
        // These deliberately skip the broom and its wake.
        tide->SetScalarParameterValue(TEXT("SeaTime"), clock);
        tide->SetScalarParameterValue(TEXT("LastSeaTime"), clock - dt);
        CastChecked<UMaterialInstanceDynamic>(material(TEXT("Ground")))
            ->SetScalarParameterValue(TEXT("SeaTime"), clock);
        sprayPlumes();
        gust(dt);
        crossClouds(*this, dt);
        lap(costs.atmosphere);
        meadow();
        bloomWake.sweep(*this, start, dt);
        lap(costs.fields);
        if (pilot->IsVisible())
            effects(dt, onWater, altitude);
        reflectShore();
        lap(costs.particles);
        mix(dt);
        lap(costs.audio);
    }
    telemetry(delta);
}
