#include "FirstPost.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace Spring
{
void FirstPost::prepare(double speed, double height, double sea)
{
    if (!prepared)
    {
        prepared = true;
        const FString file = FPaths::ProjectContentDir() / TEXT("Valley/Letter.pwv");
        const uint32 header[4] = {0x31305750u, 24000u, Frames, 3u};
        if (!FFileHelper::LoadFileToArray(data, *file) || data.Num() != 16 + Frames * 12 ||
            FMemory::Memcmp(data.GetData(), header, sizeof(header)))
        {
            data.Empty();
            UE_LOG(LogTemp, Warning, TEXT("Missing or incompatible First Post score. Keeping flight ambience."));
            return;
        }
        UE_LOG(LogTemp, Display, TEXT("First Post ready, 144 s, three stereo parts"));
    }
    target[0] = .122 + .202 * speed;
    target[1] = .066 + .196 * speed + .059 * height;
    target[2] = .028 + .079 * height + .04 * speed + .043 * sea;
}

void FirstPost::next(double (&stereo)[2], double eventLevel)
{
    if (data.IsEmpty())
        return;
    volume += .000132 * ((enabled ? 1. : 0.) - volume);
    for (int j = 0; j < 3; ++j)
        gain[j] += .000044 * (target[j] - gain[j]);
    const int i = head / 2;
    const bool half = head & 1;
    if (++head == 2 * Frames)
        head = 0;
    if (volume < .000002)
        return;

    // The packed source is little endian, stereo, three adjacent
    // parts at 24 kHz. Interpolate the intervening 48 kHz samples
    // across the repeat, including the room return from the last bar.
    const int16 *samples = reinterpret_cast<const int16 *>(data.GetData() + 16);
    const int16 *a = samples + 6 * i;
    const double level = volume * eventLevel / 32768.;
    const int16 *prev = i == 0 ? samples + 6 * (Frames - 1) : a - 6;
    const int16 *b = i + 1 >= Frames ? samples : a + 6;
    const int16 *c = i + 2 >= Frames ? samples + 6 * (i + 2 - Frames) : a + 12;
    for (int j = 0; j < 6; ++j)
    {
        double x = half ? (.0625 * (9 * (a[j] + b[j]) - prev[j] - c[j])) : double(a[j]);
        stereo[j & 1] += x * gain[j / 2] * level;
    }
}
} // namespace Spring
