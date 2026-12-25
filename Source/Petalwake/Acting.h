#pragma once

#include "SpringGeometry.h"
#include "ActingData.inl"

// All positions use Unreal axes in metres. Joint angles are logarithms of
// rotations relative to the bind pose, expressed in the same component axes.
// Cues retain the original frame numbering in the two-camera reference films.
namespace Acting
{
using Spring::V;

template <class Track> struct Sample
{
    V data[int(Track::Count)];

    V &operator[](Track part) { return data[int(part)]; }
    V operator[](Track part) const { return data[int(part)]; }

    V side(Track left, int i) const
    {
        constexpr int step = int(Track::RightShoulder) - int(Track::LeftShoulder);
        static_assert(int(Track::RightShoulder) + step == int(Track::Count));
        check(int(left) >= int(Track::LeftShoulder) && int(left) < int(Track::RightShoulder) &&
              (i == 0 || i == 1));
        return data[int(left) + i * step];
    }

    void blend(const Sample &other, double howMuch)
    {
        double t = Spring::sat(howMuch);
        for (int j = 0; j < int(Track::Count); ++j)
            data[j] += (other.data[j] - data[j]) * t;
    }
};

using Performance = Sample<Human>;
using Pounce = Sample<Kitten>;

inline double frameAt(Cue cue, double seconds)
{
    return seconds * Library[int(cue)].Rate;
}
inline double last(Cue cue)
{
    return Library[int(cue)].Frames - 1;
}

void read(Cue cue, double frame, bool feline, V *dest);
template <class Track> Sample<Track> at(Cue cue, double frame)
{
    Sample<Track> sample;
    read(cue, frame, std::is_same_v<Track, Kitten>, sample.data);
    return sample;
}

// For quiet holds use the body of the filmed take. Crossfade the cut
// where both poses are close so the actor never resets to the first frame.
template <class Track> Sample<Track> sustain(Cue cue, double frame, double first, double end, double fade)
{
    double period = end - first - fade;
    check(period > fade && first >= 0. && end <= last(cue) && fade > 0.);
    double phase = first + FMath::Fmod(FMath::Max(.0, frame), period);
    auto pose = at<Track>(cue, phase);
    if (phase < first + fade)
        pose.blend(at<Track>(cue, phase + period), Spring::smooth(first + fade, first, phase));
    return pose;
}

inline FQuat orient(V radians, double scale = 1.)
{
    return FQuat::MakeFromRotationVector(radians * scale);
}
} // namespace Acting
