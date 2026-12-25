#include "Doorstep.h"
#include "Valley.h"

using namespace Spring;

// The quiet beats use their own clocks. Waiting on the balcony
// is enough to see the visitor. Walking, petting and leaping always
// have priority and a fall can bring Pip's attention back to Lark.
void Kitten::curiosity(FValley &v, const FQuat &angle, double dt)
{
    const Doorstep &d = v.door;
    auto &p = play;
    const bool down = d.mode == Travel::Tumble || d.mode == Travel::Rise;
    if (d.mode == Travel::Tumble)
        p.worry = true;
    else if (aboard || d.walk > .36 || d.deck || d.orders.chatting())
        p.worry = false;
    const bool quiet = !aboard && boarding < .001 && hop >= 1. && arrival > .45 && petTime > 2.772 &&
                       !d.orders.chatting() && scurry < .041 && speed.SizeSquared2D() < .019 &&
                       ((d.mode == Travel::Walking && d.walk < .116) || (down && p.worry));
    if (p.beat != Pastime::Quiet)
    {
        if (!quiet || (d.mode == Travel::Tumble && p.beat != Pastime::Concerned))
            p.leaving = true;
        const double tempo = p.beat == Pastime::Concerned  ? 34.7
                             : p.beat == Pastime::Sniffing ? 31.
                             : p.beat == Pastime::Washing  ? 24.
                             : p.beat == Pastime::Ruffling ? 29.32
                                                           : 26.;
        p.frame += dt * tempo;
        if (p.leaving)
            p.release = FMath::Max(.0, p.release - dt * (aboard ? 6.49 : 4.82));
        p.mix = smooth(.0, 13.7, p.frame) * smooth(123., 102., p.frame) * smooth(.0, 1., p.release);
        if (p.frame >= 123. || p.release <= .0)
        {
            p.beat = Pastime::Quiet;
            p.waiting = .0;
            p.mix = .0;
        }
    }
    if (p.beat == Pastime::Quiet)
    {
        p.waiting = quiet ? p.waiting + dt : .0;
        if (p.worry && p.waiting > .13)
        {
            p.beat = Pastime::Concerned;
            p.worry = false;
        }
        if (!down && p.waiting > (p.turn == 0 ? 3.12 : 8.63 + (p.turn % 3) * 2.17))
        {
            // Keep the longer stretch off steep ground. Blue butterflies
            // visit the flowerboxes and the low meadows in the sunshine.
            bool outside = d.deck ? d.porch.local(pos).Y < .417 : pos.Z < 279.;
            bool level = angle.GetAxisZ().Z > .962;
            const bool snow = !d.deck && v.homes.snow.nearby(pos);
            if (level && ((snow && p.turn % 3 == 0) || p.turn % 6 == 5))
                p.beat = Pastime::Ruffling;
            else if (level && ((!outside && p.turn % 3 == 0) || p.turn % 6 == 3 || (snow && p.turn % 4 == 1)))
                p.beat = Pastime::Washing;
            else if (outside && level && p.turn % 4 == 0)
                p.beat = Pastime::Curious;
            else if (level && p.turn % 2 == 1)
                p.beat = Pastime::Waking;
            else
                p.beat = Pastime::Sniffing;
            ++p.turn;
        }
        if (p.beat != Pastime::Quiet)
        {
            p.frame = p.mix = .0;
            p.release = 1.;
            p.leaving = false;
            if (p.beat == Pastime::Curious)
            {
                visitor.origin = pos;
                visitor.heading = angle;
                visitor.age = 0.;
                visitor.aloft = true;
            }
        }
    }
    if (visitor.aloft)
        visitor.fly(v, *this, dt);
}

namespace
{
// Coordinates relative to Pip's feet, in metres. The split-screen
// performance looks left, follows a dive to the right and bats across
// once at frame 56. The insect slips just above the returning paw.
V flight(double frame)
{
    struct Arc
    {
        double tick;
        V at;
    };
    static const Arc mark[] = {
        {0., {-.428, -1.765, .879}},  {12., {.341, -.716, .597}}, {24., {.439, -.289, .431}},
        {34., {.472, -.095, .487}},   {44., {.386, .154, .367}},  {49., {.338, .183, .349}},
        {55., {.314, .082, .34}},     {60., {.416, -.063, .438}}, {73., {.52, -.167, .549}},
        {88., {.358, -.117, .763}},   {99., {.244, .196, .829}},  {112., {-.173, .871, 1.253}},
        {124., {-.721, 2.313, 1.883}}};
    constexpr int last = UE_ARRAY_COUNT(mark) - 1;
    int i = 0;
    while (i < last - 1 && mark[i + 1].tick < frame)
        ++i;
    const Arc &a = mark[i], &b = mark[i + 1], &before = mark[FMath::Max(0, i - 1)],
              &after = mark[FMath::Min(last, i + 2)];
    const double span = b.tick - a.tick;
    V u = (b.at - before.at) * (span / (b.tick - before.tick));
    V w = (after.at - a.at) * (span / (after.tick - a.tick));
    V at = FMath::CubicInterp(a.at, u, b.at, w, sat((frame - a.tick) / span));
    double f = frame / 26.;
    return at + V(.014 * cos(12.2 * f), .021 * sin(16.3 * f), .024 * sin(17.5 * f) + .009 * sin(43.1 * f));
}

// Each of the four wings has a dark margin, a line of small ocelli
// and pale scallops. The hindwings lag behind at the top of the beat.
void wing(Geo &g, double side, bool rear, double beat)
{
    const double wave = sin(beat - (rear ? .287 : .0));
    const double angle = .387 + .829 * wave;
    V span(0., side * cos(angle), sin(angle));
    V n = side * (X ^ span);
    const double root = rear ? -.0021 : .0024;
    auto point = [&](double u, double t) {
        double phi = UE_PI * (.5 - u);
        double reach = (rear ? .0267 : .0362) * (.147 + .853 * pow(FMath::Max(.0, cos(phi)), .681));
        double chord = (rear ? .0113 : .0159) * sin(phi);
        chord += reach * (rear ? -.497 : .339);
        double lag = (rear ? -.0018 : .0) - .0053 * wave * t * t + .0022 * sin(phi) * cos(beat) * t;
        reach *= 1. - .016 * cos(UE_TWO_PI * 8. * u);
        return X * (root + chord * t) + span * (reach * t + .00063) + n * lag;
    };
    const C dark = dye(0x251d37), bright = dye(rear ? 0x59dafa : 0x47caff),
            iris = dye(rear ? 0x3152ba : 0x3555d5);
    constexpr int fans = 40;
    constexpr double rings[] = {.0, .31, .66, .751, .809, .87, .934, .968, 1.};
    int origin = g.p.Num();
    for (int i = 0; i <= fans; ++i)
    {
        double u = double(i) / fans;
        for (double t : rings)
        {
            double rim = smooth(.041, .126, u) * smooth(.96, .861, u);
            C color = FMath::Lerp(iris, bright, .5 + .43 * cos(UE_PI * (u - .43)) * sin(UE_PI * t));
            color = FMath::Lerp(dark, color, rim * smooth(.925, .751, t) * smooth(.0, .341, t));
            if (i % 5 == 0 && t < .87)
                color *= .58;
            if (i >= 5 && i <= 35 && i % 5 == 2 && t == .809)
                color = dye(rear ? 0xff9436 : 0xffe99b);
            if (t >= .968)
                color = dye(i % 5 ? 0xffedce : 0x493744);
            color.A = 1.;
            g.add(point(u, t), color, n);
        }
    }
    constexpr int width = UE_ARRAY_COUNT(rings);
    for (int i = 0; i < fans; ++i)
        for (int j = 0; j < width - 1; ++j)
        {
            int k = origin + i * width + j;
            if (side > 0.)
                g.quad(k, k + 1, k + width + 1, k + width);
            else
                g.quad(k, k + width, k + width + 1, k + 1);
        }
}
} // namespace

void Kitten::Blue::fly(FValley &v, const Kitten &cat, double dt)
{
    age += dt * 26.;
    // Continue in world space even if the player calls Pip partway
    // through. A sudden change of yaw must not drag the visitor too.
    if (age >= 124. || V::DistSquared(cat.pos, origin) > 16.)
    {
        aloft = false;
        if (wings)
            wings->SetVisibility(false);
        return;
    }
    V local = flight(age);
    path = origin + heading.RotateVector(local);
    if (v.simulationOnly || !wings)
        return;
    const double beat = age * (UE_TWO_PI * 7.341 / 26.) + .681 * sin(.481 * age);
    Geo body;
    body.reserve(1810, 9410);
    const C dark = dye(0x281526);
    body.tube(-.013 * X, .007 * X, .0013, .0021, dark, 6);
    body.oval(X * .008, {.00236, .0023, .00227}, dye(0x534135), 6);
    for (double sign : {-1., 1.})
    {
        V antenna(.0167, sign * .005, .005);
        body.tube(X * .008, antenna, .00037, .00023, dark, 4);
        body.oval(antenna, V(.00051), dye(0xf7c071), 4);
        wing(body, sign, false, beat);
        wing(body, sign, true, beat);
    }
    const double size = 1.28 * smooth(.0, 12., age) * smooth(124., 106., age);
    FRotator turn = (flight(age + 1.) - flight(age - 1.)).Rotation();
    turn.Pitch = FMath::Clamp(.34 * turn.Pitch + 10., -22., 37.);
    turn.Roll = 22. * sin(.316 * age);
    body.update(wings);
    wings->SetWorldTransform(FTransform(heading * turn.Quaternion(), path * 100., V(FMath::Max(size, .002))));
    wings->SetVisibility(true);
}
