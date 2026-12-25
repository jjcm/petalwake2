#include "PostalInk.h"

namespace Post
{
void drawChart(Ink &ui, const FValley &flight, UTexture2D *image);
void conversation(Ink &ui, const FValley &v);
void fieldGuide(Ink &ui, const FValley &v, V person, V broom);

void address(Ink &ui, const FValley &flight)
{
    double x = ui.pad, y = 25;
    bool complete = flight.target == flight.route.Num();
    double width = 334., height = 106.;
    ui.tile(x - 1., y + 2., width + 2., height + 1., 19, opacity(ui.petrol, .217));
    ui.tile(x, y, width, height, 18, opacity(ui.petrol, .949), opacity(ui.ink, .832));
    UV origin(x + 49, y + 54);
    ui.disc(origin, 32.07, opacity(ui.ink, .99));
    ui.ring(origin, 32.6, 1.27, opacity(ui.gold, .74));
    ui.ring(origin, 28.1, 1., opacity(ui.gold, .37), -2.71, 1.725);
    ui.ring(origin, 28.1, 1., opacity(ui.gold, .37), .414, 1.775);
    if (complete)
        ui.tickMark(origin, 19, ui.mint);
    else
        ui.airMail(origin, 18.4, ui.sun);
    ui.sparkle(origin + UV(3, -23), 4.31, ui.gold);
    for (int j = 0; j < flight.route.Num(); j++)
    {
        UV marker(x + 232 + j * 15.4, y + 22.3);
        if (j < flight.target)
            ui.disc(marker, 3.54, ui.mint, 10);
        else if (j == flight.target)
            ui.sparkle(marker, 6.71, ui.gold);
        else
            ui.ring(marker, 3.41, 1.21, opacity(ui.paper, .676));
    }
    ui.text(TEXT("PETALWAKE"), {x + 96, y + 22}, 13.1, ui.gold, true, false, 213);
    if (complete)
    {
        ui.text(TEXT("All six delivered"), {x + 96, y + 51}, 24.6, ui.paper);
        ui.text(TEXT("Free flight   ·   Return to replay"), {x + 96, y + 81}, 15.6, ui.cool, false);
    }
    else if (flight.door.stranded())
    {
        ui.text(TEXT("Find your broom"), {x + 96, y + 51}, 23., ui.paper);
        ui.text(TEXT("Walk over to recover it"), {x + 96, y + 80}, 16., ui.cool, false);
    }
    else if (flight.door.orders.needs(flight))
    {
        const auto &orders = flight.door.orders;
        int sender = orders.sender(flight.target);
        FString title = FString(flight.door.flying() ? TEXT("Land by ") : TEXT("Talk to ")) + orders.name(sender);
        ui.text(title, {x + 96, y + 51}, 23.86, ui.paper);
        ui.text(flight.target == 0 ? TEXT("Collect your first parcel") : orders.place(sender),
                {x + 96, y + 80}, 16.7, ui.cool, false);
    }
    else
    {
        const Stop &stop = flight.route[flight.target];
        ui.text(stop.name, {x + 96, y + 51}, 25.1, ui.paper);
        ui.text(stop.parcel, {x + 96, y + 80}, 17., ui.cool, false);
    }
}

void instrument(Ink &ui, const FValley &flight)
{
    double x = ui.w - ui.pad - 236, y = 25.;
    double velocity = flight.measuredSpeed * 3.6;
    ui.tile(x - 1., y + 2, 238., 77., 17., opacity(ui.petrol, .219));
    ui.tile(x, y, 236., 75., 16., opacity(ui.ink, .853), opacity(ui.petrol, .926));
    const UV hub(x + 38, y + 37.5);
    ui.ring(hub, 23., 2.58, opacity(ui.cool, .34), 2.42, 4.6);
    double gauge = FMath::Clamp(velocity / 276., .013, 1.);
    ui.ring(hub, 23., 2.58, flight.boost > .29 ? ui.gold : ui.mint, 2.42, gauge * 4.6);
    ui.disc(hub + polar(2.42 + gauge * 4.6) * 23., 3.346, ui.gold, 16);
    // Wind curl drawn in the same stroke as the destination symbol.
    ui.line(hub + UV(-11, -3), hub + UV(2, -3), 2.13, ui.sun);
    ui.ring(hub + UV(2, -7), 4., 2.13, ui.sun, -2.89, 4.46);
    ui.line(hub + UV(-7, 2.25), hub + UV(7, 2.25), 2.13, ui.sun);
    ui.ring(hub + UV(7, 6.12), 3.91, 2.13, ui.sun, -1.56, 4.47);
    ui.line(hub + UV(-10, 7), hub + UV(0, 7), 2.13, ui.sun);
    ui.line({x + 151, y + 13}, {x + 151, y + 62}, 1., opacity(ui.cool, .39));
    const bool hover = velocity < 1.8;
    FString mode = hover                                    ? TEXT("HOVER")
                   : flight.boost > .32                     ? TEXT("RUSH")
                   : flight.cruise                          ? TEXT("CRUISE")
                   : flight.onWater && flight.altitude < 4. ? TEXT("SKIM")
                                                            : TEXT("GLIDE");
    ui.text(FString::Printf(TEXT("%.0f"), velocity), {x + 90, y + 29.5}, 27., ui.paper, true, true);
    ui.text(TEXT("km/h"), {x + 114, y + 33}, 12.4, ui.cool, false);
    ui.text(mode, {x + 102, y + 54.5}, 12.5, ui.gold, true, true, 79);
    ui.text(FString::Printf(TEXT("%.0f m"), flight.altitude), {x + 193, y + 27}, 17.6, ui.paper, true, true);
    ui.text(TEXT("HEIGHT"), {x + 193, y + 54.5}, 12.3, ui.cool, true, true, 45);
    if (flight.legend)
    {
        ui.pill(x + 72, y + 85, 164, 34);
        ui.text(flight.guide ? TEXT("Terrain follow on") : TEXT("Terrain follow off"), {x + 154, y + 102}, 15.5,
                flight.guide ? ui.mint : ui.gold, true, true);
    }
}

void waypoint(Ink &ui, const FValley &flight, V projection)
{
    const V destinationPoint = flight.door.orders.objective(flight);
    const V delta = destinationPoint - flight.cam->GetActorLocation() * .01;
    V rel = flight.cam->GetActorRotation().UnrotateVector(delta);
    UV center(ui.w * .5, ui.h * .5);
    UV destination = UV(projection.X, projection.Y) / ui.unit;
    UV direction = destination - center;
    double angular = atan2(rel.Y, rel.X);
    const bool behind = rel.X <= .12;
    if (behind)
    {
        double v = FMath::Clamp(-rel.Z / (1. + delta.Length()), -.57, .57);
        direction = UV(angular >= 0. ? 1. : -1., v) * ui.w;
    }
    double left = ui.pad + 55, top = 78;
    double right = ui.w - left;
    double foot = ui.h - 87. - flight.instructions * (flight.legend ? 165. : 82.);
    UV indicator = center + direction;
    bool outside =
        behind || indicator.X < left || indicator.X > right || indicator.Y < top || indicator.Y > ui.h - 42;
    if (outside)
    {
        double ratioX = (center.X - left) / FMath::Max(1., fabs(direction.X));
        double ratioY = (direction.Y > 0. ? foot - center.Y : center.Y - top) / FMath::Max(1., fabs(direction.Y));
        indicator = center + direction * FMath::Min(ratioX, ratioY);
    }
    indicator.Y = FMath::Min(indicator.Y, foot);
    double dx = fabs(indicator.X - center.X);
    if (indicator.X < ui.pad + 393 && indicator.Y < 179)
        indicator.Y = 179;
    if (indicator.X > ui.w - ui.pad - 296 && indicator.Y < (flight.legend ? 182. : 146.))
        indicator.Y = flight.legend ? 182. : 146.;
    if (dx < 215 && (flight.notice > 0 || flight.hintTime > 0 || flight.boundary > .28))
        indicator.Y = FMath::Max(indicator.Y, 137.);
    // Keep the central silhouette, scarf and broom clear, including in
    // the close chase view over the clouds.
    double safe = flight.camDist < 4.8 ? ui.h * .197 : ui.h * .256;
    if (dx < ui.h * (flight.camDist < 4.8 ? .213 : .131) && indicator.Y > safe && indicator.Y < .887 * ui.h)
        indicator.Y = safe;
    double d = flight.dist;
    double rise = destinationPoint.Z - flight.pos.Z;
    bool vertical = fabs(rise) > FMath::Max(15., .16 * d);
    C color = flight.dist < 62. ? ui.mint : ui.gold;
    double radius = 13.62 + 1.34 * sin(3.48 * flight.clock);
    ui.disc(indicator, radius + 4.376, opacity(ui.petrol, .816));
    if (!outside)
    {
        ui.ring(indicator, radius + 3.92, 1.31, opacity(ui.sun, .93));
        ui.sparkle(indicator, radius, color);
        ui.disc(indicator, 2.6, ui.paper, 10);
        ui.tri(indicator + UV(-4.5, radius + 4.1), indicator + UV(4.5, radius + 4.1),
               indicator + UV(0, radius + 9.5), color);
    }
    else
    {
        UV v = direction.GetSafeNormal(), u = UV(-v.Y, v.X);
        ui.ring(indicator, radius + 3.19, 1.91, color);
        ui.tri(indicator + v * 11., indicator - v * 8. - u * 9., indicator - v * 3., color);
        ui.tri(indicator + v * 11., indicator - v * 8. + u * 9., indicator - v * 3., color);
    }
    FString range = d >= 1000. ? FString::Printf(TEXT("%.1f km"), d * .001) : FString::Printf(TEXT("%.0f m"), d);
    double half = vertical ? 53. : 41.;
    double lineY = indicator.Y + 39;
    ui.pill(indicator.X - half, lineY - 13., half * 2., 27.);
    if (vertical)
    {
        double sign = rise > 0 ? -1. : 1.;
        UV tip(indicator.X - half + 14, lineY + sign * 5.);
        ui.line(tip, tip - UV(0, 9.6 * sign), 1.79, color);
        for (double k : {-1., 1.})
            ui.line(tip, tip - UV(4.17 * k, 4.61 * sign), 1.8, color);
    }
    ui.text(range, {indicator.X + (vertical ? 7 : 0), lineY}, 15.86, ui.paper, true, true);
}
} // namespace Post

namespace Post
{
void toast(Ink &ui, const FValley &flight)
{
    double progress = 1;
    FString line;
    bool post = flight.notice > 0 && flight.target > 0;
    if (post)
    {
        progress = smooth(3., 2.73, flight.notice) * smooth(0., .526, flight.notice);
        line = FString::Printf(TEXT("Delivered to %s"), flight.route[flight.target - 1].name);
    }
    else if (flight.boundary > .25)
    {
        progress = smooth(.25, .67, flight.boundary);
        line = TEXT("Turning back toward the valley");
    }
    else if (flight.hintTime > 0)
    {
        progress = smooth(0., .36, flight.hintTime) * smooth(1.841, 1.702, flight.hintTime);
        line = flight.hint;
    }
    else
        return;
    ui.alpha = progress;
    double x = ui.w * .5, y = 66. - 17. * (1. - progress);
    bool edge = flight.boundary > .25 && !post;
    double width = post || edge || line.Len() > 23 ? 337. : 258.;
    ui.pill(x - width * .5, y - 23., width, 46.);
    if (post)
    {
        UV center(x - width * .5 + 25, y);
        ui.disc(center, 13.8, ui.mint);
        ui.tickMark(center, 8.31, ui.ink);
        ui.sparkle(center + UV(13, -13), 5.2, ui.sun);
    }
    ui.text(line, {x + (post ? 12. : 0.), y}, 17.81, post ? ui.paper : ui.gold, true, true);
    ui.alpha = 1;
}

void controls(Ink &ui, const FValley &flight)
{
    if (flight.instructions < .016)
        return;
    ui.alpha = flight.instructions;
    struct Key
    {
        const TCHAR *button, *action;
        int width, keySize;
    };
    const Key main[] = {{TEXT("Space"), TEXT("Fly"), 112, 66},        {TEXT("A D"), TEXT("Turn"), 99, 44},
                               {TEXT("S"), TEXT("Tilt up"), 95, 28}, {TEXT("W"), TEXT("Tilt down"), 114, 28},
                               {TEXT("Shift"), TEXT("Rush"), 107, 52},  {TEXT("Q"), TEXT("Brake"), 99, 28},
                               {TEXT("F"), TEXT("Cruise"), 107, 28},
                               flight.door.orders.active ? Key{TEXT("E"), TEXT("Land"), 87, 28}
                                                        : Key{TEXT("C"), TEXT("View"), 87, 28},
                               {TEXT("M"), TEXT("Map"), 82, 28},        {TEXT("Tab"), TEXT("Guide"), 103, 45}};
    const Key other[] = {
        {TEXT("Z X"), TEXT("Look"), 103, 44},         {TEXT("RMB"), TEXT("Drag view"), 149, 54},
        {TEXT("G"), TEXT("Terrain follow"), 166, 28}, {TEXT("H"), TEXT("Hide HUD"), 130, 28},
        {TEXT("V"), TEXT("Resolution"), 130, 28},     {TEXT("N"), TEXT("Music"), 94, 28},
        {TEXT("R"), flight.door.orders.active ? TEXT("Home") : TEXT("Meadow"), 114, 28},
        {TEXT("Esc"), TEXT("Quit"), 89, 41}};
    double center = ui.w * .5;
    double y = ui.h - 66. + (1. - flight.instructions) * 9.;
    auto row = [&](const Key *start, int count, double mid) {
        int span = 0;
        for (int i = 0; i < count; ++i)
            span += start[i].width;
        double x = center - span * .5 + 3.;
        for (int i = 0; i < count; ++i)
        {
            const Key &k = start[i];
            ui.tile(x, mid - 13.5, k.keySize, 27., 6.5, opacity(ui.paper, .127));
            ui.text(k.button, {x + k.keySize * .5, mid}, 15.9, ui.gold, true, true);
            ui.text(k.action, {x + k.keySize + 8., mid}, 16.33, ui.paper, false);
            x += k.width;
        }
    };
    if (flight.legend)
    {
        ui.tile(center - 524., y - 117., 1048., 146., 21., opacity(ui.petrol, .935), opacity(ui.ink, .902));
        ui.text(flight.door.orders.active
                    ? TEXT("Fly within 29 m to deliver. Brake with Q and hold E to land for pickups. C changes view.")
                    : TEXT("Fly within 29 m of the marker to deliver. Skim flowers or water to stir a wake."),
                {center, y - 92.}, 18., ui.sun, true, true);
        ui.line({center - 462., y - 68.}, {center + 462., y - 68.}, 1., opacity(ui.cool, .32));
        row(main, UE_ARRAY_COUNT(main), y - 42.);
        row(other, UE_ARRAY_COUNT(other), y);
    }
    else
    {
        ui.pill(center - 499., y - 27., 998., 54.);
        row(main, UE_ARRAY_COUNT(main), y);
    }
    ui.text(TEXT("Terrain data © swisstopo"), {center, ui.h - 19.5}, 13.7, ui.paper, false, true);
    ui.alpha = 1;
}
} // namespace Post

void APostalHUD::DrawHUD()
{
    Super::DrawHUD();
    auto *mode = Cast<AAlpineMode>(GetWorld()->GetAuthGameMode());
    if (!mode || !mode->Valley || !Canvas)
        return;
    const FValley &flight = *mode->Valley;
    if (flight.hide && !flight.reading && flight.settling <= 0.)
        return;
    Post::Ink ui(Canvas);
    if (flight.reading)
    {
        Post::drawChart(ui, flight, Survey);
        ui.flush();
        return;
    }
    if (!flight.hide && flight.door.orders.chatting())
        Post::conversation(ui, flight);
    else if (!flight.hide && flight.door.orders.transfer < 0)
    {
        Post::address(ui, flight);
        const auto &d = flight.door;
        if (d.flying())
            Post::instrument(ui, flight);
        if (flight.route.IsValidIndex(flight.target) && !d.stranded() &&
            (d.flying() || (!d.deck && !d.orders.needs(flight))) &&
            !(d.orders.needs(flight) && flight.dist < 27.))
        {
            auto a = d.orders.objective(flight);
            Post::waypoint(ui, flight, Project(a * 100));
        }
        Post::toast(ui, flight);
        if (d.flying())
            Post::controls(ui, flight);
        if (d.orders.active)
        {
            V person = d.orders.objective(flight) + Z * 2.06;
            Post::fieldGuide(ui, flight, Project(person * 100.), Project((d.broom + Z * .458) * 100.));
        }
    }
    // Give the foreground time to fill in after a long jump.
    if (flight.settling > 0.)
        ui.tile(0., 0., ui.w, ui.h, 0., Post::opacity(ui.petrol, .79 * smooth(.0, .286, flight.settling)));
    ui.flush();
}
