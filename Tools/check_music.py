"""Measure the in-game mix against an otherwise identical flight with music off."""

from array import array
import csv
import math
from pathlib import Path
import struct
import sys
import wave

RATE = 48000
ROOT = Path(__file__).resolve().parents[1]


def read(folder):
    with wave.open(str(folder / "wind.wav"), "rb") as stream:
        if (stream.getframerate(), stream.getnchannels(), stream.getsampwidth()) != (RATE, 2, 2):
            raise ValueError("Expected 48 kHz stereo PCM")
        audio = array("h", stream.readframes(stream.getnframes()))
    with (folder / "flight.csv").open() as f:
        flight = list(csv.DictReader(f))
    return audio, flight


def db(signal):
    ms = sum(x * x for x in signal) / len(signal)
    return 10 * math.log10(max(1.0e-13, ms / 32768**2))


def loop(folder, dry):
    # Both recordings begin in the same place, in still air. The source
    # is at exactly half rate. Compare the first notes of the repeat
    # directly against the master and bound the derivative at the seam.
    last, _ = read(folder)
    boundary = 2 * RATE
    step = max(abs(last[i] - last[i - 2]) for i in range(boundary - 4, boundary + 6))
    with (ROOT / "Content/Valley/Letter.pwv").open("rb") as f:
        header = struct.unpack("<4sIII", f.read(16))
        if header != (b"PW01", 24000, 3456000, 3) or f.seek(0, 2) != 16 + 3456000 * 12:
            raise ValueError("Bad music format")
        f.seek(16)
        chart = array("h", f.read(24000 * 2 * 12))
    for ear in (0, 1):
        aa = bb = ab = 0.0
        for sample in range(2400, 46000, 3):
            i = boundary + sample * 4 + ear
            heard = last[i] - dry[i]
            score = sum(
                chart[sample * 6 + 2 * k + ear] * gain for k, gain in enumerate((0.122, 0.066, 0.028))
            )
            aa += heard * heard
            bb += score * score
            ab += heard * score
        agreement = ab / math.sqrt(max(1.0, aa * bb))
        print(
            f"Repeat, channel {ear + 1}, correlation with opening notes {agreement:.4f}, seam step {step}/32768"
        )
        if agreement < 0.945 or step > 3850:
            raise ValueError("Misaligned repeat or audible discontinuity")


def check(enabled, disabled, ending=None):
    wet, a = read(enabled)
    dry, b = read(disabled)
    if len(wet) != len(dry) or len(wet) != 555 * 3200 or len(a) != len(b):
        raise ValueError("Different lengths or incomplete mixes")
    same = "t x y z speed cam_x cam_y cam_z cam_pitch cam_roll cam_yaw chart target sea_time".split()
    for x, y in zip(a, b):
        if any(x[k] != y[k] for k in same):
            raise ValueError(f"Flight changed on sample {x['frame']}")
    print(f"{len(a)} matching samples, {len(wet) / (2 * RATE):.2f} s at 48 kHz")

    def difference(start, end):
        left = int(start * RATE * 2)
        right = int(end * RATE * 2)
        return db([wet[i] - dry[i] for i in range(left, right)])

    opening = difference(0.5, 2.6)
    off = difference(4.55, 5.55)
    on = difference(6.36, 8.62)
    paper = difference(9.31, 10.31)
    wind = difference(12.2, 14.0)
    peak = max(max(wet), -min(wet)) / 32768.0
    print(
        f"Change vs ambience (dBFS). Opening {opening:.1f}, N off {off:.1f}, "
        f"N on {on:.1f}, map {paper:.1f}, rush {wind:.1f}, peak {20 * math.log10(peak):.1f}"
    )
    if not (
        -48 < opening < -27
        and off < -80
        and -48 < on < -27
        and paper < on - 12
        and -40 < wind < -15
        and peak < 0.94
    ):
        raise ValueError("Missing score, switch or map duck, or insufficient headroom")
    if ending is not None:
        loop(ending, dry)


if __name__ == "__main__":
    check(*map(Path, sys.argv[1:]))
