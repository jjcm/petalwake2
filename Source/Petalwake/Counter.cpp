#include "PostalInk.h"

namespace Post
{
namespace
{
void keycap(Ink &ui, UV at, const TCHAR *key, double width, C accent)
{
    ui.tile(at.X - width * .5, at.Y - 14.5, width, 30., 7., opacity(ui.ink, .93));
    ui.tile(at.X - width * .5, at.Y - 15., width, 28.5, 7., opacity(accent, .21));
    ui.text(key, at, 16.4, accent, true, true);
}

void invitation(Ink &ui, const FString &text, bool mount, double y)
{
    double span = mount ? 241. : 232., x = (ui.w - span) * .5;
    ui.pill(x, y - 24.5, span, 49.);
    keycap(ui, {x + (mount ? 51. : 30.), y}, mount ? TEXT("Space") : TEXT("E"), mount ? 73. : 32., ui.gold);
    ui.text(text, {x + (mount ? 100. : 58.), y}, 18.66, ui.paper);
}

// Point to the actual person or broom. The compass turns into a small
// floating name tag as soon as the target is in the player's view.
void signpost(Ink &ui, const FValley &v, V world, V screen, const TCHAR *caption, bool dropped, double foot)
{
    V delta = world - v.cam->GetActorLocation() * .01;
    V local = v.cam->GetActorRotation().UnrotateVector(delta);
    UV center(ui.w * .5, ui.h * .5), point = UV(screen.X, screen.Y) / ui.unit;
    const double margin = ui.pad + 84.;
    double rise = 6. * sin(v.clock * 3.18);
    double width = dropped ? 141. : 116.;
    C accent = dropped ? ui.gold : ui.mint;
    UV dir = point - center;
    bool behind = local.X < .287;
    if (behind)
        dir = UV(local.Y < 0. ? -1. : 1., FMath::Clamp(-local.Z / delta.Size(), -.63, .63)) * ui.w;
    bool edge = behind || point.X < margin || point.X > ui.w - margin || point.Y < 91. || point.Y > foot;
    if (edge)
    {
        double fx = (center.X - margin) / FMath::Max(1., fabs(dir.X));
        double fy = (dir.Y < 0. ? center.Y - 91. : foot - center.Y) / FMath::Max(1., fabs(dir.Y));
        point = center + dir * FMath::Min(fx, fy);
    }
    else
        point.Y -= 9.26 + rise * .51;
    // Preserve the rider's silhouette and the space around a recipient's
    // face. Ease the name up over the brim as we approach head-on.
    if (!edge)
    {
        double front = smooth(.206 * ui.h, .088 * ui.h, fabs(point.X - center.X));
        double ceiling = ui.h * (v.door.flying() ? .218 : .199);
        point.Y = FMath::Lerp(point.Y, FMath::Min(point.Y, ceiling), front);
    }
    if (point.X < ui.pad + 394)
        point.Y = FMath::Max(185., point.Y);
    if (point.X > ui.w - ui.pad - 286 && v.door.flying())
        point.Y = FMath::Max(151., point.Y);
    if (fabs(point.X - center.X) < 217. && (v.notice > 0. || v.hintTime > 0.))
        point.Y = FMath::Max(point.Y, 142.);
    ui.pill(point.X - width * .5, point.Y - 17.5, width, 35.);
    UV dot(point.X - width * .5 + 19.4, point.Y);
    if (edge)
    {
        UV fwd = dir.GetSafeNormal(), right(-fwd.Y, fwd.X);
        ui.tri(dot + fwd * 9., dot - fwd * 7. + right * 6.8, dot - fwd * 2., accent);
        ui.tri(dot + fwd * 9., dot - fwd * 7. - right * 6.8, dot - fwd * 2., accent);
    }
    else
    {
        ui.sparkle(dot, 8.14, accent);
        ui.tri(point + UV(-6., 16.5), point + UV(6., 16.5), point + UV(0., 23.4), ui.petrol);
        ui.disc(point + UV(0., 26.), 2.68, accent, 10);
    }
    ui.text(caption, point + UV(7., 0.), 17., ui.paper, true, true);
    double distance = V::Dist(v.pos, world);
    if (distance > (dropped ? 8.6 : 13.7) && (v.notice <= 0. || point.Y > 151.))
    {
        UV at = point + UV(0., -32.);
        ui.pill(at.X - 34., at.Y - 11., 68., 22.);
        ui.text(FString::Printf(TEXT("%.0f m"), distance), at, 14.8, ui.paper, true, true);
    }
}

void landing(Ink &ui, const FValley &v)
{
    const auto &d = v.door;
    bool pickup = d.orders.needs(v);
    bool holding = d.hold > 0.;
    bool upcoming = (v.target == 0 || v.target == 2 || v.target == 4) && v.dist < 104.;
    if (v.legend || !(holding || (pickup && v.dist < 165.) || upcoming))
        return;
    bool risk = d.danger > 1.;
    bool overWater = v.onWater;
    bool far = v.altitude > 3.;
    bool blocked = !d.stable && !far;
    bool dive = d.sink > 6.;
    double x = ui.w * .5;
    double y = ui.h - 77. - 78. * v.instructions;
    C color = (risk || blocked || overWater) ? ui.gold : ui.mint;
    FString line = TEXT("Hold E to step off");
    if (overWater)
        line = TEXT("Find dry ground");
    else if (blocked)
        line = TEXT("Look for open ground");
    else if (risk && d.entrySpeed > 7.95)
        line = TEXT("Brake with Q");
    else if (far)
        line = holding ? TEXT("Descending") : TEXT("Hold E to descend");
    else if (risk)
        line = dive ? TEXT("Ease out of the dive") : TEXT("Level the broom");
    else if (holding)
        line = TEXT("Steady approach");
    ui.pill(x - 182., y - 28., 364., 56.);
    UV hub(x - 147., y);
    ui.ring(hub, 18., 2.7, opacity(ui.cool, .27));
    if (holding)
        ui.ring(hub, 18., 2.7, color, -UE_HALF_PI, UE_TWO_PI * sat(d.hold / Doorstep::Hold));
    ui.text(TEXT("E"), hub, 17.1, color, true, true);
    ui.text(line, {x - 16., y - 10.}, 17.86, ui.paper, true, true);
    ui.text(!holding               ? TEXT("Hold to land")
            : blocked || overWater ? TEXT("Unable to land here")
            : risk && !far         ? TEXT("Risk of a tumble")
                                   : TEXT("Release to cancel"),
            {x - 16., y + 11.}, 14.6, color, false, true);
    ui.line({x + 92., y - 15.}, {x + 92., y + 15.}, 1.2, opacity(ui.cool, .387));
    // Five little wind strokes react to measured approach energy, including
    // sink rate and bank. They can warn about a hard landing at low speed.
    for (int i = 0; i < 5; ++i)
    {
        double a = x + 114. + i * 9.;
        bool full = d.danger >= .211 * i;
        C tint = i < 3 ? ui.mint : i < 4 ? ui.gold : ui.peach;
        ui.tile(a, y + 3. - i * 4.5, 5.8, 8. + 4.5 * i, 2.9, full ? tint : opacity(tint, .281));
    }
}

void walking(Ink &ui, const FValley &v)
{
    const auto &d = v.door;
    const auto &orders = d.orders;
    double x = ui.w * .5, y = ui.h - 64.;
    if (v.legend)
    {
        ui.tile(x - 443., y - 153., 886., 181., 19., opacity(ui.petrol, .958), opacity(ui.ink, .944));
        ui.text(TEXT("On foot"), {x, y - 125.}, 19.6, ui.gold, true, true);
        ui.text(TEXT("W A S D to walk    ·    Shift to run    ·    Z / X or right drag to look around"),
                {x, y - 89.}, 17.4, ui.paper, false, true);
        ui.text(TEXT("E to talk and take parcels    ·    Space to mount    ·    P to pet Pip    ·    M map"),
                {x, y - 59.}, 17.4, ui.paper, false, true);
        ui.text(
            TEXT("R home    ·    H hide    ·    N music    ·    C camera    ·    V resolution    ·    Esc quit"),
            {x, y - 29.}, 16.7, ui.cool, false, true);
        ui.text(TEXT("Tab to close"), {x, y + 4.}, 15.2, ui.gold, true, true);
        return;
    }
    if (d.mode != Travel::Walking || orders.transfer >= 0 || d.pip.petTime < 2.42)
        return;
    int nearby = orders.closest(v, Doorstep::Reach);
    bool canTalk = nearby >= 0 && (orders.needs(v) && orders.sender(v.target) == nearby);
    // A nearby sender takes priority over an invitation to leave.
    bool collecting = orders.needs(v) && v.dist < 18.;
    bool showMount = d.mountReady && !canTalk && (!collecting || d.separate);
    bool prompt = showMount || nearby >= 0;
    if (showMount)
        invitation(ui, d.separate ? TEXT("Recover broom") : TEXT("Mount broom"), true, y - 59.);
    else if (nearby >= 0)
        invitation(ui, FString(TEXT("Talk to ")) + orders.name(nearby), false, y - 59.);
    ui.alpha = prompt ? .924 : FMath::Max(.773, v.instructions);
    if (d.separate || d.deck || v.instructions > .46 || prompt)
    {
        bool near = d.separate || (!d.deck && nearby >= 0);
        bool pet = d.pip.canPet(v) && !prompt;
        double extra = pet ? 126. : 0.;
        ui.pill(x - 297. - extra * .5, y - 24., 594. + extra, 48.);
        x -= extra * .5;
        keycap(ui, {x - 232., y}, TEXT("W A S D"), 84., ui.gold);
        ui.text(TEXT("Walk"), {x - 181., y}, 17., ui.paper, false);
        keycap(ui, {x - 82., y}, TEXT("Shift"), 58., ui.gold);
        ui.text(TEXT("Run"), {x - 44., y}, 17., ui.paper, false);
        keycap(ui, {x + 25., y}, TEXT("RMB"), 55., ui.gold);
        ui.text(TEXT("Look"), {x + 62., y}, 17., ui.paper, false);
        keycap(ui, {x + 158., y}, near ? TEXT("E") : TEXT("Tab"), near ? 31. : 48., ui.gold);
        ui.text(near ? TEXT("Interact") : TEXT("Guide"), {x + 191., y}, 17., ui.paper, false);
        if (pet)
        {
            keycap(ui, {x + 297., y}, TEXT("P"), 31., ui.mint);
            ui.text(d.pip.offersPaw() ? TEXT("High five") : TEXT("Pet Pip"), {x + 325., y}, 17., ui.paper, false);
        }
    }
    ui.alpha = 1.;
}
} // namespace

void fieldGuide(Ink &ui, const FValley &v, V person, V broom)
{
    const Doorstep &d = v.door;
    if (d.flying())
        landing(ui, v);
    else
        walking(ui, v);
    if (v.legend || d.pip.petTime < 2.42 || d.mode == Travel::Mount || d.mode == Travel::Tumble ||
        d.mode == Travel::Leap)
        return;
    int nearby = d.orders.closest(v, Doorstep::Reach);
    if (d.stranded() && !d.mountReady)
        signpost(ui, v, d.broom + Z * .458, broom, TEXT("Broom"), true, ui.h - 127.);
    else if (d.orders.needs(v) && (!d.flying() || v.dist < 27.))
    {
        int sender = d.orders.sender(v.target);
        if (nearby != sender || d.flying())
            signpost(ui, v, d.orders.person(v, sender) + Z * 2.06, person, d.orders.name(sender), false,
                     ui.h - 209.);
    }
    else if (d.deck && !d.mountReady && d.orders.transfer < 0)
        signpost(ui, v, d.broom + Z * .458, broom, TEXT("Broom"), true, ui.h - 142.);
}

void conversation(Ink &ui, const FValley &v)
{
    const auto &orders = v.door.orders;
    int speaker = orders.speaker;
    double ease = smooth(.0, .229, orders.sinceLine);
    double x = ui.w * .5, y = ui.h - 119. + 18. * (1. - ease);
    ui.alpha = ease;
    bool take = orders.needs(v) && speaker == orders.sender(v.target);
    ui.tile(x - 351., y - 83., 702., 165., 22., opacity(ui.petrol, .238));
    ui.tile(x - 349., y - 85., 698., 163., 21., opacity(ui.petrol, .972), opacity(ui.ink, .939));
    ui.text(orders.name(speaker), {x - 317., y - 56.}, 21.4, ui.gold);
    ui.sparkle({x - 211., y - 56.}, 5.74, ui.gold);
    ui.text(orders.place(speaker), {x - 193., y - 56.}, 16.7, ui.cool, false);
    FString first, second;
    FString(orders.line(v)).Split(TEXT("\n"), &first, &second);
    ui.text(first, {x - 317., y - 19.}, 20.6, ui.paper, false);
    ui.text(second, {x - 317., y + 7.}, 20.6, ui.paper, false);
    keycap(ui, {x - 303., y + 48.}, TEXT("E"), 31., ui.mint);
    FString accept =
        take ? FString(TEXT("Take ")) + FString(orders.item(v.target)).ToLower() : TEXT("Say goodbye");
    ui.text(accept, {x - 276., y + 48.}, 17.5, ui.mint);
    if (take)
    {
        keycap(ui, {x + 210., y + 48.}, TEXT("Esc"), 48., ui.cool);
        ui.text(TEXT("Later"), {x + 245., y + 48.}, 17., ui.cool, false);
        ui.airMail({x + 292., y - 29.}, 23.1, ui.sun);
        ui.sparkle({x + 302., y - 51.}, 5.12, ui.gold);
    }
    ui.alpha = 1.;
}
} // namespace Post
