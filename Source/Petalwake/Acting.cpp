#include "Acting.h"
#include "Misc/Crc.h"
#include "Misc/FileHelper.h"

namespace Acting
{
namespace
{
struct Bank
{
    TArray<int16> keys;

    Bank()
    {
        // All takes are cooked in a single small file, not per-frame reads.
        // Verify the mapping before using an index generated from a rig.
        TArray<uint8> file;
        if (!FFileHelper::LoadFileToArray(file, *(FPaths::ProjectContentDir() / TEXT("Valley/Acting.pwv"))) ||
            file.Num() < 16 || FMemory::Memcmp(file.GetData(), "ACT1", 4))
            UE_LOG(LogTemp, Fatal, TEXT("Missing or unknown Petalwake motion bank"));

        uint32 header[3];
        FMemory::Memcpy(header, file.GetData() + 4, sizeof(header));
        int count = 0;
        for (const Take &take : Library)
        {
            if (take.Offset != count || take.Frames < 2 || take.Rate < 1 ||
                take.Tracks != (take.Feline ? int(Kitten::Count) : int(Human::Count)))
                UE_LOG(LogTemp, Fatal, TEXT("Invalid animation channel table"));
            count += take.Frames * take.Tracks * 3;
        }
        const int bytes = file.Num() - 16;
        if (header[0] != Schema || header[1] != uint32(bytes) || bytes != 2 * count ||
            FCrc::MemCrc32(file.GetData() + 16, bytes) != header[2])
            UE_LOG(LogTemp, Fatal, TEXT("Motion file and cast are out of sync. Rebuild the motion bank."));
        keys.SetNumUninitialized(count);
        FMemory::Memcpy(keys.GetData(), file.GetData() + 16, bytes);
    }
};
} // namespace

void read(Cue cue, double frame, bool feline, V *dest)
{
    static const Bank film;
    if (cue >= Cue::Count || Library[int(cue)].Feline != feline || !FMath::IsFinite(frame))
        UE_LOG(LogTemp, Fatal, TEXT("Invalid motion cue %u"), unsigned(cue));
    const auto &clip = Library[int(cue)];
    const int end = clip.Frames - 1, order = clip.Tracks * 3;
    double phase = FMath::Clamp(frame, 0., double(end));
    int f = FMath::Min(FMath::FloorToInt(phase), end - 1);
    double t = phase - f;
    // Cubic Hermite with centred finite differences. At 120 Hz the
    // change of hand velocity on a 24 Hz linear key is quite visible.
    double a = Precision * (-.5 * t * (1. - t) * (1. - t));
    double b = Precision * (1. + t * t * (1.5 * t - 2.5));
    double c = Precision * (.5 * t + t * t * (2. - 1.5 * t));
    double d = Precision * (.5 * t * t * (t - 1.));
    const int16 *first = film.keys.GetData() + clip.Offset + f * order;
    const int16 *next = first + order;
    const int16 *before = f ? first - order : first;
    const int16 *after = f + 1 < end ? next + order : next;
    auto channel = [&](int j) { return a * before[j] + b * first[j] + c * next[j] + d * after[j]; };
    for (int j = 0; j < clip.Tracks; ++j)
        dest[j] = V(channel(j * 3), channel(j * 3 + 1), channel(j * 3 + 2));
}
} // namespace Acting
