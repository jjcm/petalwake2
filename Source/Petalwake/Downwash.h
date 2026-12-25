#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

// World-anchored displacement of the flower meadow, in metres. There
// are no engine dependencies here. Tools/DownwashTrial.cpp exercises
// the same sweep, spring response and texture bytes as the Mac game.
namespace Spring
{
// All flight effects see the same horizontal speed in metres per second.
// A dive, a stationary climb and a broom pushing into a wall must not
// strip the meadow. The HUD includes the vertical component as well.
struct MeadowWind
{
    static double ramp(double lo, double hi, double v)
    {
        const double u = std::clamp((v - lo) / (hi - lo), 0., 1.);
        return u * u * (3. - 2. * u);
    }
    static double lift(double speed)
    {
        return ramp(100., 148., speed * 3.6);
    }
    static constexpr double MaxClearance = 5.73;
    static double exposure(double speed, double clearance)
    {
        // In a rush the pressure core fills the same vertical band as the
        // full-strength foliage response (leeward.ush). The outer limit
        // stays fixed so a high flyover leaves the hillside untouched.
        const double core = 1.14 + (2.433 - 1.14) * lift(speed);
        return ramp(MaxClearance, core, clearance);
    }
    static double bend(double speed)
    {
        // A breeze brushes the tips, then flexes the stems. Fully
        // flattening them takes much more force than a level cruise.
        return .066 * ramp(1.25, 11.7, speed) + .316 * ramp(9., 26., speed) + .618 * ramp(25., 42., speed);
    }
};

struct Downwash
{
    static constexpr int Side = 256;
    static constexpr float Pitch = .328125f, Span = Pitch * Side;
    static constexpr double Life = 1.65;
    struct Position
    {
        double x, y, z;
    };
    struct Stroke
    {
        Position p;
        double time;
        float dirX, dirY, amount, reach;
    };
    struct Bend
    {
        float x, y, load, height, mass;
    };
    // Byte order for PF_B8G8R8A8. Alpha records height independently of
    // the deflection. A fly-under cannot bend flowers on an arch above.
    struct Texel
    {
        uint8_t load, y, x, height;
    };
    static_assert(sizeof(Texel) == 4);
    static constexpr int Count = Side * Side;
    std::vector<Stroke> path;
    std::vector<Bend> cells;
    std::vector<Texel> frame;
    Position origin{};
    bool active = false;
    float peak = 0., returning = 0.;
    int touched = 0;

    static float unit(float f)
    {
        return std::clamp(f, 0.f, 1.f);
    }
    static float ease(float f)
    {
        f = unit(f);
        return f * f * (3.f - 2.f * f);
    }

    void clear()
    {
        path.clear();
        active = false;
        peak = returning = 0.f;
        touched = 0;
    }

    // Integrate along the actual substep chord. Weight by arc length so
    // that a high frame rate does not make the pressure pulse stronger.
    void passAtHeight(Position a, Position b, double now, double seconds, double clearance)
    {
        if (clearance >= MeadowWind::MaxClearance || seconds < .00001)
            return;
        double x = b.x - a.x, y = b.y - a.y;
        double travel = std::sqrt(x * x + y * y);
        double speed = travel / seconds;
        if (speed < 1.25 || speed > 156.)
            return;
        int samples = std::max(1, int(std::ceil(travel / .47)));
        float fraction = float(travel / samples);
        float rush = float(MeadowWind::bend(speed));
        float push = rush * float(MeadowWind::exposure(speed, clearance));
        if (push < .004f)
            return;
        float reach = 1.291f + 2.096f * rush;
        float strength = push * fraction / (2.07f * 1.066667f);
        for (int i = 0; i < samples; ++i)
        {
            double t = (i + .5) / samples;
            Position p{a.x + x * t, a.y + y * t, a.z + (b.z - a.z) * t};
            path.push_back({p, now - seconds * (1. - t), float(x / travel), float(y / travel), strength, reach});
        }
    }

    // A damped lateral spring rolls the tips outward, then back towards
    // the centre line. A faster heavily damped mode compresses the stems.
    // Integrating sparse impulses instead of advecting texels keeps a
    // curved track in place while the sampling window follows the broom.
    void apply(const Stroke &s, double now)
    {
        const float age = float(now - s.time);
        if (age < 0.f || age >= Life)
            return;
        float x = float(s.p.x - origin.x), y = float(s.p.y - origin.y);
        float h = float(s.p.z - origin.z);
        constexpr float limit = Span * .5f + 4.1f;
        if (std::abs(x) > limit || std::abs(y) > limit || std::abs(h) > 38.f)
            return;
        float fade = ease((float(Life) - age) * 2.6f);
        float curl = std::sin(14.68f * age) * 1.352f * std::exp(-3.66f * age) * fade;
        float crush = (1.f - std::exp(-37.f * age)) * 1.7f * std::exp(-6.36f * age);
        float radius = s.reach + .64f * ease(age * 3.4f);
        float widen = 1.f / (radius * radius);
        float push = s.amount * s.reach / radius;
        float occupied = std::abs(curl) + crush;
        float gx = x / Pitch + (Side * .5f - .5f), gy = y / Pitch + (Side * .5f - .5f);
        int extent = int(radius / Pitch) + 1;
        int minX = std::max(0, int(gx) - extent), maxX = std::min(Side - 1, int(gx) + extent + 1);
        int minY = std::max(0, int(gy) - extent), maxY = std::min(Side - 1, int(gy) + extent + 1);
        for (int j = minY; j <= maxY; ++j)
        {
            float dy = (j - gy) * Pitch;
            Bend *row = cells.data() + j * Side;
            for (int i = minX; i <= maxX; ++i)
            {
                float dx = (i - gx) * Pitch;
                float along = dx * s.dirX + dy * s.dirY;
                float across = dy * s.dirX - dx * s.dirY;
                float inside = 1.f - .23338f * along * along - across * across * widen;
                if (inside <= 0.f)
                    continue;
                float power = inside * inside * push;
                // The forward slip is strongest in the middle. Away
                // from the centre, two counter-rotating lobes take over.
                float side = across / std::sqrt(.178f + across * across);
                float drag = .77f - .37f * side * side;
                float impulse = curl * power;
                Bend &v = row[i];
                v.x += impulse * (s.dirX * drag - 1.156f * s.dirY * side);
                v.y += impulse * (s.dirY * drag + 1.156f * s.dirX * side);
                v.load += power * crush;
                v.height += power * occupied * h;
                v.mass += power * occupied;
            }
        }
    }

    static uint8_t signedByte(float f)
    {
        return uint8_t(std::clamp(128.5f + 127.f * f, 1.f, 255.f));
    }

    void resolve(Position focus, double now)
    {
        auto first =
            std::find_if(path.begin(), path.end(), [now](const Stroke &s) { return now - s.time < Life; });
        path.erase(path.begin(), first);
        touched = 0;
        peak = returning = 0.f;
        active = false;
        if (path.empty())
            return;
        origin = {std::round(focus.x / Pitch) * Pitch, std::round(focus.y / Pitch) * Pitch, std::round(focus.z)};
        cells.assign(Count, {});
        for (const auto &s : path)
            apply(s, now);
        frame.resize(Count);
        for (int i = 0; i < Count; i++)
        {
            const Bend &v = cells[i];
            Texel p = {0, 128, 128, 128};
            if (v.mass > .002f)
            {
                p.x = signedByte(v.x);
                p.y = signedByte(v.y);
                p.load = uint8_t(unit(v.load) * 255.f + .5f);
                p.height = signedByte((v.height / v.mass) / 40.f);
                if (p.x != 128 || p.y != 128 || p.load)
                {
                    ++touched;
                    peak = std::max(peak, v.load);
                    if (v.load < .055f)
                        returning = std::max(returning, v.x * v.x + v.y * v.y);
                }
            }
            frame[i] = p;
        }
        active = touched > 0;
    }
};
} // namespace Spring
