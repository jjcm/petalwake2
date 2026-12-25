#include "PostalInk.h"
#include "Engine/Texture2D.h"

using namespace Spring;

namespace
{
// Location, clearance above the actual surface, initial heading and the
// label offset on the chart. The paper and the controls share this list.
struct StartingPoint
{
    const TCHAR *name;
    const TCHAR *direction;
    double x, y, clearance, heading;
    UV label;
    bool seaLevel = false;
};
const StartingPoint launches[] = {
    {TEXT("Bellflower Meadow"), TEXT("Coast downhill toward the farm."), -680, -280, 2.2, 15.54, {-41, -25}},
    {TEXT("Kingfisher Lake"), TEXT("Skim the lake toward the lodge."), 310, 118, 1.26, 165, {25, -56}},
    {TEXT("Rainbow Falls"), TEXT("Climb above the spray."), -187, 373, 8.8, 102, {-56, 38}},
    {TEXT("Anemone Cape"), TEXT("Bank right toward the lighthouse."), 611, 296, 1.12, -24, {-8, 60}},
    {TEXT("Gull Point Cliffs"), TEXT("Fly off the edge, then tilt with W."), 902, 366, 3.1, 9.1, {50, 38}},
    {TEXT("Sea Arch"), TEXT("Fly low through the opening."), 1339, -8, 1.25, -175, {55, 12}},
    {TEXT("Snowmelt Ridge"), TEXT("Dive into the glacier valley."), -186, -891, 2.56, 96, {45, -26}},
    {TEXT("Above the Clouds"), TEXT("Follow the peaks toward the sea."), -1320, -119, 1158, -46, {-37, 38}, true},
    {TEXT("Mirror Tarn"), TEXT("Skim the glacial lake."), -71, -1096, 1.32, -141, {-42, -39}}};
} // namespace

bool FValley::readChart(FlightInput &keys, double dt)
{
    settling = FMath::Max(0., settling - dt);
    if (keys.chart && !reading)
    {
        reading = true;
        chartTime = 0.;
        audio.foldAge = 0.;
    }
    else if (reading && (keys.chart || keys.quit || keys.home ||
                         (keys.launch >= 1 && keys.launch <= UE_ARRAY_COUNT(launches))))
    {
        const int choice = keys.quit || keys.chart ? 0 : keys.home ? 1 : keys.launch;
        const bool home = keys.home && door.orders.active && choice;
        // Consume Escape and the number on this frame. A held rush or
        // a simultaneous key must not send the broom out of the new view.
        keys = FlightInput{};
        reading = false;
        audio.foldAge = 0.;
        if (home)
        {
            door.start(*this, false);
            settling = .266;
        }
        else if (choice)
        {
            const StartingPoint &start = launches[choice - 1];
            double base = start.seaLevel ? 0. : floorZ(start.x, start.y);
            warp({start.x, start.y, base + start.clearance}, start.heading, 0., zoom);
            cam->GetCameraComponent()->NotifyCameraCut();
            lastLaunch = choice;
            settling = .266;
            notice = 0.;
            idleTime = 10.;
            instructions = 1.;
            legend = false;
            hintTime = 1.84;
            hint = start.name;
            if (route.IsValidIndex(target))
                dist = V::Dist(door.orders.objective(*this), pos);
        }
        return false;
    }
    if (!reading)
        return false;
    chartTime += dt;
    keys = FlightInput{};
    // On the very first frame the chase camera still needs its initial
    // transform and the meadow around the launch point needs to be built.
    return !initializeCamera;
}

void APostalHUD::BeginPlay()
{
    Super::BeginPlay();
    Survey = LoadObject<UTexture2D>(nullptr, TEXT("/Game/Chart.Chart"));
    if (!Survey)
        UE_LOG(LogTemp, Error, TEXT("Missing flight map. Run Tools/chart.py and regenerate the Chart asset."));
}

namespace Post
{
namespace
{
void compass(Ink &ui, UV origin)
{
    ui.disc(origin, 34., opacity(ui.petrol, .88));
    ui.ring(origin, 30.7, 1., opacity(ui.sun, .75));
    ui.ring(origin, 20.7, .92, opacity(ui.sun, .57));
    for (int j = 0; j < 8; ++j)
    {
        UV a = polar(j * UE_PI / 4.);
        UV b(-a.Y, a.X);
        double length = (j % 2) == 0 ? 28. : 13.;
        C accent = j == 6 ? ui.peach : ui.sun;
        ui.tri(origin, origin + a * length, origin + b * 5.1, accent);
        ui.tri(origin, origin - b * 5.1, origin + a * length, opacity(accent, .48));
    }
    ui.disc(origin, 4., ui.petrol);
    ui.disc(origin, 2.1, ui.gold);
    ui.text(TEXT("N"), origin - UV(0, 43), 15.7, ui.paper, true, true);
}

void heading(Ink &ui, UV p, double yaw, double r)
{
    UV v = polar(FMath::DegreesToRadians(yaw)), side(-v.Y, v.X);
    auto dart = [&](C a, C b, double radius) {
        UV front = p + v * (1.19 * radius), tail = p - v * .345 * radius;
        for (double sign : {-1., 1.})
        {
            C tone = sign > 0 ? a : b;
            UV tip = p + (-.817 * v + sign * side * .801) * radius;
            ui.tri(front, tip, tail, tone);
            auto edge = [&](UV from, UV to) {
                UV d = to - from, n = UV(d.Y, -d.X).GetSafeNormal() * (sign * 1.13 / ui.unit);
                ui.feather(from, to, to + n, from + n, tone, tone);
            };
            edge(front, tip);
            edge(tip, tail);
        }
    };
    ui.disc(p, r * 1.24, opacity(ui.petrol, .83));
    dart(ui.paper, ui.paper, r);
    dart(ui.peach, dye(0xb23a26), r * .78);
}

void addressMark(Ink &ui, UV at, bool active, bool delivered)
{
    double r = active ? 13.4 : 8.;
    ui.disc(at, r + 1.87, ui.petrol);
    if (delivered)
    {
        ui.disc(at, r, ui.mint);
        ui.tickMark(at, r * .72, ui.ink);
    }
    else if (active)
    {
        ui.ring(at, r, 1.9, ui.gold);
        ui.sparkle(at, r * .736, ui.gold);
        ui.disc(at, 2.14, ui.paper, 12);
    }
    else
    {
        ui.disc(at, r, ui.paper);
        ui.tile(at.X - 5.6, at.Y - 3.8, 11.2, 7.6, 1., ui.ink);
        for (double side : {-1., 1.})
            ui.line(at + UV(4.55 * side, -2.64), at + UV(0, .71), 1.14, ui.paper);
    }
}

void number(Ink &ui, int j, UV p, double r)
{
    ui.disc(p, r + 1.34, ui.petrol);
    ui.ring(p, r - .71, 1.56, ui.sun);
    ui.text(FString::FromInt(j + 1), p, 1.24 * r, ui.sun, true, true);
}
} // namespace

void drawChart(Ink &ui, const FValley &flight, UTexture2D *image)
{
    double open = smooth(.0, .116, flight.chartTime);
    ui.tile(0., 0., ui.w, ui.h, 0., opacity(dye(0x0f2025), .69 * open));
    ui.alpha = .58 + .42 * open;
    const double x = ui.w * .5 - 546., y = ui.h * .5 - 374. + (1. - open) * 12.;
    auto here = [&](double x1, double y1) { return UV(x + x1, y + y1); };
    ui.tile(x - 3, y + 4, 1098., 751., 21, opacity(ui.petrol, .41));
    ui.tile(x, y, 1092., 748., 18., ui.ink, ui.petrol);
    constexpr double side = 736., height = side * .875;
    const UV corner = here(17., 18.);
    ui.tile(corner.X - 2, corner.Y - 2, side + 4, height + 4, 3., ui.sun);
    ui.flush();
    if (image && image->GetResource())
    {
        FCanvasTileItem plate(corner * ui.unit, image->GetResource(), UV(side, height) * ui.unit, UV(0., .0625),
                              UV(1., .9375), C::White);
        plate.BlendMode = SE_BLEND_Opaque;
        ui.canvas->DrawItem(plate);
    }
    const double scale = side / 4480.;
    auto pin = [&](V place) { return corner + UV(side, height) * .5 + UV(place.X, place.Y) * scale; };
    // The marginal ticks correspond to 250 m, with longer kilometre marks.
    for (int j = -8; j <= 8; j++)
    {
        double tick = j % 4 ? 3.5 : 7.13;
        for (double edge : {-1., 1.})
        {
            UV p = corner + UV(side * .5 + j * 250 * scale, edge < 0 ? 0. : height);
            ui.line(p, p - UV(0, edge * tick), 1.58, ui.ink);
            if (abs(j) <= 7)
            {
                p = corner + UV(edge < 0 ? 0. : side, height * .5 + j * 250 * scale);
                ui.line(p, p - UV(edge * tick, 0), 1.58, ui.ink);
            }
        }
    }
    compass(ui, corner + UV(side - 64., 77.));
    UV key = corner + UV(side - 64., height - 29.);
    ui.text(TEXT("500 m"), key - UV(0, 14.), 13.9, ui.paper, true, true, 49);
    ui.line(key - UV(scale * 250, 0.), key + UV(scale * 250, 0.), 2.14, ui.paper);
    for (double i : {-1., 0., 1.})
        ui.line(key + UV(scale * 250 * i, 0.), key + UV(scale * 250 * i, -5), 1.79, ui.paper);
    // The shortest bearing to the next address is always visible, even
    // if the player entered the chart with the flight information hidden.
    UV broom = pin(flight.pos);
    bool done = !flight.route.IsValidIndex(flight.target);
    const auto &orders = flight.door.orders;
    bool pickup = orders.needs(flight);
    if (!done)
    {
        UV delta = pin(orders.objective(flight)) - broom;
        int steps = FMath::Max(1, FMath::RoundToInt(delta.Size() / 9.4));
        for (int j = 1; j < steps; ++j)
        {
            UV p = broom + delta * (double(j) / steps);
            ui.disc(p, 2.53, opacity(ui.ink, .79), 12);
            ui.disc(p, 1.76, ui.gold, 12);
        }
    }
    for (int j = 0; j < UE_ARRAY_COUNT(launches); ++j)
    {
        const StartingPoint &place = launches[j];
        UV dot = pin(V(place.x, place.y, 0));
        UV label = dot + place.label;
        ui.line(dot, label, 3.8, ui.petrol);
        ui.line(dot, label, 1.37, ui.paper);
        ui.disc(dot, 4.7, ui.petrol, 16);
        ui.disc(dot, 2.67, ui.sun, 16);
        number(ui, j, label, 15.54);
    }
    for (int j = 0; j < flight.route.Num(); j++)
        addressMark(ui, pin(flight.route[j].pos), j == flight.target && !pickup, j < flight.target);
    if (pickup)
        addressMark(ui, pin(orders.objective(flight)), true, false);
    heading(ui, broom, flight.yaw, 13.8);

    const double rail = 778.;
    auto label = [&](double a, double b) { return here(rail + a, b); };
    ui.airMail(label(23., 39.), 16.7, ui.gold);
    ui.text(TEXT("VALLEY POST"), label(56., 39.), 16.2, ui.sun, true, false, 182);
    ui.text(FString::Printf(TEXT("%d / %d"), flight.target, flight.route.Num()), label(265., 39.), 16.6, ui.mint,
            true, true);
    auto rule = [&](double h) { ui.line(label(0., h), label(289., h), 1., opacity(ui.cool, .32)); };
    rule(70.);
    if (pickup)
    {
        int sender = orders.sender(flight.target);
        ui.text(TEXT("NEXT PICKUP"), label(0., 96.), 13.6, ui.gold, true, false, 118);
        ui.text(orders.place(sender), label(0., 126.), 25.61, ui.paper);
        ui.text(FString::Printf(TEXT("Talk to %s   ·   %.0f m"), orders.name(sender), flight.dist),
                label(0., 154.), 17., ui.cool, false);
    }
    else if (!done)
    {
        const Stop &next = flight.route[flight.target];
        ui.text(TEXT("NEXT DELIVERY"), label(0., 96.), 13.6, ui.gold, true, false, 118);
        ui.text(next.name, label(0., 126.), 25.61, ui.paper);
        ui.text(FString::Printf(TEXT("%s   ·   %.0f m"), next.parcel, flight.dist), label(0., 154.), 17., ui.cool,
                false);
    }
    else
    {
        ui.text(TEXT("ROUND COMPLETE"), label(0., 96.), 13.6, ui.mint, true, false, 117);
        ui.text(TEXT("All six delivered"), label(0., 126.), 25.61, ui.paper);
        ui.text(TEXT("Return in flight to start over."), label(0., 154.), 17., ui.cool, false);
    }
    rule(182.);
    ui.text(TEXT("Scenic starts"), label(0., 213.), 23.4, ui.paper);
    ui.text(flight.door.stranded() ? TEXT("Recover your broom to travel.") : TEXT("Choose a number from 1 to 9."),
            label(0., 238.), 16.55, ui.cool, false);
    for (int j = 0; j < UE_ARRAY_COUNT(launches); ++j)
    {
        const StartingPoint &place = launches[j];
        double row = 275. + j * 45.5;
        number(ui, j, label(16., row), 14.5);
        ui.text(place.name, label(45., row - 9.), 17.6, ui.paper);
        ui.text(place.direction, label(45., row + 10.6), 15.44, ui.cool, false);
    }
    rule(669.);
    ui.tile(x + rail, y + 688, 36, 30, 5., opacity(ui.paper, .131));
    ui.text(TEXT("M"), label(18., 703.), 18.7, ui.gold, true, true);
    ui.text(flight.door.flying() ? TEXT("Resume flight") : TEXT("Resume"), label(48., 703.), 18., ui.paper);
    double base = 692.;
    heading(ui, here(40., base), -90., 10.3);
    ui.text(TEXT("You"), here(61., base), 16.58, ui.paper, false);
    addressMark(ui, here(140., base), true, false);
    ui.text(TEXT("Next stop"), here(164., base), 16.58, ui.paper, false);
    addressMark(ui, here(287., base), false, false);
    ui.text(TEXT("Address"), here(306., base), 16.58, ui.paper, false);
    addressMark(ui, here(421., base), false, true);
    ui.text(TEXT("Delivered"), here(441., base), 16.58, ui.paper, false);
    ui.text(TEXT("Terrain data © swisstopo"), here(658., base), 14.42, ui.cool, false, true);
    ui.text(!orders.active ? TEXT("Flight paused   ·   Moving to a scenic start keeps your deliveries.")
              : flight.door.stranded() ? TEXT("Paused   ·   Walk back to your broom before choosing a scenic start.")
              : TEXT("Paused   ·   R returns home. Scenic starts keep your deliveries and your mail."),
            here(28., 721.), 15.96,
            ui.cool, false);
    ui.alpha = 1.;
}
} // namespace Post
