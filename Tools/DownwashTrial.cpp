// Build from the project root with
// c++ -O3 -std=c++17 Tools/DownwashTrial.cpp -o Saved/DownwashTrial
#include "../Source/Petalwake/Downwash.h"
#include <cstdio>
#include <cstdlib>
#include <chrono>

using Map = Spring::Downwash;
using P = Map::Position;

static void expect(bool condition, const char *message)
{
    if (!condition)
    {
        std::fprintf(stderr, "%s\n", message);
        std::exit(1);
    }
}

static int cell(const Map &air, P p)
{
    int x = int(std::floor((p.x - air.origin.x) / Map::Pitch)) + Map::Side / 2;
    int y = int(std::floor((p.y - air.origin.y) / Map::Pitch)) + Map::Side / 2;
    expect(x >= 0 && x < Map::Side && y >= 0 && y < Map::Side, "Outside test field");
    return y * Map::Side + x;
}

static P line(double t)
{
    return {125.38 + 41. * t, 83.06, 78.12};
}
static P bend(double t)
{
    const double arc = 1.514 * t;
    return {-610. + 23. * std::sin(arc), 318. + 23. * (1. - std::cos(arc)), 94.7 - 7.25 * t};
}

template <typename Path> static void fly(Map &air, int hz, Path path, double clearance = 1.)
{
    for (int i = 0; i < hz; i++)
    {
        double a = double(i) / hz, b = double(i + 1) / hz;
        air.passAtHeight(path(a), path(b), b, b - a, clearance);
    }
    air.resolve(path(1.), 1.);
    expect(air.active, "No wake");
}

int main()
{
    Map low, high;
    double previous = 0.;
    for (int kph = 0; kph <= 252; ++kph)
    {
        auto strength = Spring::MeadowWind::lift(kph / 3.6);
        expect(strength >= previous && strength <= 1., "Non-monotone wake");
        expect(kph > 100 || strength == 0., "The rider can strip flowers below 100 km/h");
        expect(kph <= 100 || strength > 0., "No slipstream after crossing the threshold");
        expect(kph < 148 || strength == 1., "Missing full-strength rush");
        previous = strength;
    }
    using Wind = Spring::MeadowWind;
    for (int cm = 0; cm <= 600; ++cm)
    {
        double height = cm * .01;
        double last = 0.;
        for (int kph = 0; kph <= 252; ++kph)
        {
            const double speed = kph / 3.6, p = Wind::exposure(speed, height);
            expect(p >= last && p <= 1., "The pressure band narrowed as speed increased");
            expect(p >= Wind::exposure(speed, height + .01), "Pressure grew with height");
            expect(kph > 100 || p == Wind::ramp(5.73, 1.14, height), "The slow pass changed");
            expect(cm < 573 || p == 0., "The wake reached too far below the broom");
            last = p;
        }
    }
    for (int kph : {30, 40, 94, 100, 110, 125, 150, 220})
    {
        const double v = kph / 3.6;
        low.clear();
        fly(low, 60, [=](double t) -> P { return {v * t, 26.04, 15.}; });
        std::printf("%3d km/h  pressure %.3f  lift %.3f  %d cells\n", kph, low.peak, Spring::MeadowWind::lift(v),
                    low.touched);
        if (kph <= 40)
            expect(low.peak > .005 && low.peak < .09, "Expected just a rustle");
        if (kph >= 150)
            expect(low.peak > .75, "Weak sprint");
    }
    for (int hz : {30, 60, 120, 240})
    {
        low.clear();
        high.clear();
        auto sprint = [](double t) -> P { return {43. * t, 26.04, 15.}; };
        fly(low, hz, sprint, 3.);
        fly(high, hz, sprint, 5.);
        std::printf("%3d Hz  sprint pressure at 3 m %.3f, at 5 m %.3f\n", hz, low.peak, high.peak);
        expect(low.peak > .8 && low.peak < 1., "No wake over a rolling meadow");
        expect(high.peak < .16, "Too much pressure at height");
    }
    low.clear();
    high.clear();
    fly(low, 30, line);
    fly(high, 144, line);
    double square = 0, peak = 0;
    int count = 0;
    for (int k = 0; k < Map::Count; k++)
    {
        auto a = low.frame[k], b = high.frame[k];
        if (a.x == 128 && a.y == 128 && !a.load && b.x == 128 && b.y == 128 && !b.load)
            continue;
        int gap = std::max({std::abs(a.x - b.x), std::abs(a.y - b.y), std::abs(a.load - b.load)});
        peak = std::max(peak, double(gap));
        square += gap * gap;
        count++;
    }
    expect(count > 700 && peak <= 4 && square / count < 1.5, "Wake depends on sample rate");
    std::printf("30 vs 144 Hz along 41 m: %d cells, peak %.0f, RMS %.3f byte values\n", count, peak,
                std::sqrt(square / count));
    P a = line(1. - .093), b = a;
    a.y -= .79;
    b.y += .79;
    auto left = low.cells[cell(low, a)], right = low.cells[cell(low, b)];
    std::printf("Left/right curl %.3f, %.3f, peak compression %.3f\n", left.y, right.y, low.peak);
    expect(left.y < -.51 && right.y > .51 && low.peak > .739, "Missing outward wave or pressure");
    low.resolve(line(1.), 1.226);
    auto returnFlow = low.cells[cell(low, b)].y;
    std::printf("Rebound after braking %.3f\n", returnFlow);
    expect(returnFlow < -.12, "No spring return after braking");
    low.resolve(line(1.), 2.711);
    expect(!low.active && low.path.empty(), "Bend survived decay");
    fly(low, 30, bend);
    P mid = bend(.5), cut = bend(.0), end = bend(1.);
    cut.x = .5 * (cut.x + end.x);
    cut.y = .5 * (cut.y + end.y);
    auto curve = low.cells[cell(low, mid)], chord = low.cells[cell(low, cut)];
    std::printf("Bend mass on arc %.3f, on chord %.3f\n", curve.mass, chord.mass);
    expect(curve.mass > .071 && chord.mass == 0, "Broom flew a curve but the wake cut the corner");
    auto old = low.frame[cell(low, mid)];
    P shifted = {end.x - 8.3, end.y - 6.8, end.z};
    low.resolve(shifted, 1.);
    auto moved = low.frame[cell(low, mid)];
    expect(old.x == moved.x && old.y == moved.y && old.load == moved.load && old.height == moved.height,
           "World-space displacement changed while moving the window");
    low.clear();
    expect(low.path.empty() && !low.active, "A cut retained old displacement");
    low.passAtHeight(bend(0.), bend(.03), 1., .03, 6.);
    low.resolve(end, 1.);
    expect(!low.active, "A high pass bent grass");
    using Clock = std::chrono::steady_clock;
    auto start = Clock::now();
    for (int i = 0; i < 360; ++i)
    {
        double t = double(i) / 60.;
        auto rush = [](double s) -> P { return {65. * s, 33., 107.}; };
        low.passAtHeight(rush(t), rush(t + 1. / 60.), t + 1. / 60., 1. / 60., 1.);
        low.resolve(rush(t - .267), t + 1. / 60.);
    }
    double us = std::chrono::duration<double, std::micro>(Clock::now() - start).count() / 360.;
    std::printf("65 m/s run: %.0f us/frame (%zu impulses, %d cells)\n", us, low.path.size(), low.touched);
    expect(low.path.size() < 350 && low.touched > 1460, "Unbounded or fragmented history");
}
