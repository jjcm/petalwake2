"""Compare two runs of the same inputs with and without close sound effects."""

import csv
import math
import sys
import wave
from array import array
from pathlib import Path

from check_round import FALL, FLY, MOUNT, RUN, WALK, require, sequence, takes


def samples(folder):
    with wave.open(str(folder / "wind.wav"), "rb") as f:
        require(
            (f.getnchannels(), f.getframerate(), f.getsampwidth()) == (2, 48000, 2), "Need 48 kHz stereo PCM"
        )
        raw = array("h", f.readframes(f.getnframes()))
    if sys.byteorder != "little":
        raw.byteswap()
    return raw


def check(root, verbose=True):
    active, control = (root / name for name in ("footsteps", "quietsteps"))
    before, after = samples(control), samples(active)
    require(0 < len(before) == len(after), "Audio duration changed")
    trials = list(takes(active))
    require(len(trials) == 3, "Expected home, fall and controlled dismount")
    for a, b in zip(trials, takes(control), strict=True):
        for key in ("travel", "target", "signatures", "deck", "aboard", "speaker"):
            require(sequence(a, key) == sequence(b, key), "Muting effects changed " + key)
    require(sequence(trials[0], "signatures") == [0, 1], "Missing first pickup")
    with (active / "takes.csv").open() as f:
        schedule = list(csv.DictReader(f))
    durations = [int(t["frames"]) / 30 for t in schedule]
    require(round(sum(durations) * 96000) == len(after), "Video/audio mismatch")

    def measure(take, start, end):
        offset = sum(durations[:take])
        first = 2 * round(48000 * (start + offset))
        last = 2 * round(48000 * (end + offset))
        require(0 <= first < last <= len(after), "Timing out of bounds")
        result = []
        for ch in (0, 1):
            diff = [x - y for x, y in zip(after[first + ch : last : 2], before[first + ch : last : 2])]
            result.append(math.sqrt(sum(x * x for x in diff) / len(diff)))
        return result

    # The walking pace and the motion-matched get-up both affect the
    # time of the next event. Use gameplay samples, independently of the
    # audio we measure. The movie omits each trial's warmup frames.
    def cue(take, key, target, *, last=False):
        group = trials[take]
        entries = [i for i, row in enumerate(group) if row[key] == target
                   and (i == 0 or group[i - 1][key] != target)]
        require(bool(entries), f"Missing {key} transition in take {take}")
        index = entries[-1] if last else entries[0]
        return (index - int(schedule[take]["warmup"])) / 30

    greeting = cue(0, "speaker", 6)
    pickup = cue(0, "signatures", 1)
    board = cue(0, "travel", MOUNT)
    cruise = cue(0, "travel", FLY)
    crash = cue(1, "travel", FALL)
    stand = cue(1, "travel", WALK)
    regain = cue(1, "travel", MOUNT)
    away = cue(1, "travel", FLY, last=True)
    landing = cue(2, "travel", RUN)
    require(greeting + 1.6 < pickup < board < cruise, "Truncated pickup")
    require(crash + 1.6 < stand < regain - 1.7 < away, "Truncated recovery")

    sections = [
        ("before call", 0, 0.03, 0.58, False),
        ("call", 0, 0.93, 1.36, True),
        ("purr", 0, 2.81, 3.61, True),
        ("boards", 0, 4.86, 6.62, True),
        ("conversation", 0, greeting + .11, pickup - .12, False),
        ("pickup", 0, pickup + .16, pickup + .75, True),
        ("mount", 0, board + .07, board + .63, True),
        ("cruise", 0, cruise + .95, durations[0] - .1, False),
        ("spill", 1, crash + .10, crash + .62, True),
        ("lost bell", 1, crash + 1.29, crash + 1.81, True),
        ("grass", 1, stand + .6, regain - .4, True),
        ("remount", 1, regain + .11, regain + .75, True),
        ("quiet flight", 1, away + .95, durations[1] - .1, False),
        ("runout", 2, landing - .42, landing + .35, True),
    ]
    result = {}
    for name, index, first, last, audible in sections:
        require(0 <= first < last <= durations[index], f"Truncated audio for {name}")
        energies = measure(index, first, last)
        rms = math.hypot(*energies) / math.sqrt(2)
        result[name] = round(20 * math.log10(rms / 32768), 1) if rms else None
        if verbose:
            print(f"{name:16s}", result[name], "dBFS" if rms else "identical")
        if audible:
            require(6 < rms < 2400, f"Missing or excessive {name}")
        else:
            require(rms < 1.0, f"Sound bled into {name}")
        if name == "lost bell":
            require(abs(energies[1] - energies[0]) > 1.0, "No stereo location for the dropped broom")
    return result


if __name__ == "__main__":
    check(Path(sys.argv[1]))
