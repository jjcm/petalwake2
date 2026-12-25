"""Test crossing the lit volume, hearing the wind change and emerging again."""

import csv
from pathlib import Path
import math
import sys
import wave
from array import array


def rows(path):
    with path.open() as f:
        return list(csv.DictReader(f))


def high_band(samples, frame):
    # Compare first differences to RMS over a single stereo packet. This
    # tracks the muted high end of the wind at the same indicated airspeed.
    data = samples[frame * 3200 : (frame + 1) * 3200]
    energy = sum(x * x for x in data)
    delta = sum((x - y) ** 2 for x, y in zip(data[2:], data))
    return 10.0 * math.log10(max(1, delta) / max(1, energy))


def check(folder):
    takes = rows(folder / "takes.csv")
    samples = rows(folder / "flight.csv")
    if len(takes) != 5:
        raise ValueError("Expected four crossings and one clear pass")
    with wave.open(str(folder / "wind.wav"), "rb") as f:
        if (f.getnchannels(), f.getframerate(), f.getsampwidth()) != (2, 48000, 2):
            raise ValueError("Unexpected audio format")
        audio = array("h", f.readframes(f.getnframes()))
    if sys.byteorder == "big":
        audio.byteswap()
    cursor = number = 0
    muffled = []
    for i, shot in enumerate(takes):
        frames = int(shot["frames"])
        cursor += int(shot["warmup"])
        cut = samples[cursor : cursor + frames]
        cursor += frames
        assert all(int(s["take"]) == i for s in cut)
        moisture = [float(s["moisture"]) for s in cut]
        vapour = [int(s["vapour"]) for s in cut]
        content = [high_band(audio, number + j) for j in range(2, frames - 2)]
        number += frames
        print(
            f"Pass {i + 1} peak water content {max(moisture):.3f}, peak entrained wisps {max(vapour)}, peak wind band {max(content):.2f} dB"
        )
        if i == 4:
            if max(vapour) > 0 or max(moisture) > 0.01:
                raise ValueError("Condensation outside the cloud deck")
            clear = content
            continue
        if not (max(moisture) > 0.68 and max(vapour) >= 16):
            raise ValueError("Missing cloud or broom wake")
        if moisture[0] > 0.065 or moisture[-1] > 0.17 or vapour[-1] > 1:
            raise ValueError("The transect did not start and end in clear air")
        muffled.extend((j, s) for j, s in enumerate(content) if moisture[j + 2] > 0.79)
    if len(muffled) < 42:
        raise ValueError("Not enough dense samples")
    difference = sum(clear[j] - s for j, s in muffled) / len(muffled)
    print(f"Wind high-frequency energy change in dense air {-difference:.2f} dB")
    if difference < 1.5:
        raise ValueError("In-cloud wind damping is inaudible")
    if number * 3200 != len(audio):
        raise ValueError("Wrong number of audio packets")


if __name__ == "__main__":
    check(Path(sys.argv[1]))
