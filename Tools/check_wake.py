"""Regression check for the rendered 'impact' flight sequence and its own mix."""

import csv
import math
import sys
import wave
from array import array
from pathlib import Path


def samples(source):
    with source.open() as stream:
        return list(csv.DictReader(stream))


def energy(pcm, first, length):
    section = pcm[3200 * first : 3200 * (first + length)]
    return math.sqrt(sum(v * v for v in section) / len(section))


def expect(condition, problem):
    if not condition:
        raise SystemExit(problem)


def check(out):
    telemetry = samples(out / "flight.csv")
    shots = samples(out / "takes.csv")
    with wave.open(str(out / "wind.wav"), "rb") as file:
        pcm = array("h", file.readframes(file.getnframes()))
    expect(len(shots) == 9, "Expected nine impact and breeze tests")
    start = capture = 0
    power = []
    for number, shot in enumerate(shots):
        frames, warmup = int(shot["frames"]), int(shot["warmup"])
        rows = telemetry[start + warmup : start + warmup + frames]
        entries = [i for i, r in enumerate(rows) if float(r["impact_s"]) == 0]
        if number < 4:
            expect(
                len(entries) == 1,
                f"Expected exactly one splash on take {number}, got {entries}",
            )
            hit = entries[0]
            row = rows[hit]
            expect(
                int(row["wet"]) == 1 and float(row["agl"]) < 1.8,
                "Splash above dry ground",
            )
            expect(int(row["beads"]) >= 42, "The initial crown did not shed droplets")
            power.append(float(row["impact"]))
            if number == 0:
                expect(
                    len({r["x"] for r in rows}) == len({r["y"] for r in rows}) == 1,
                    "The vertical-only take moved laterally",
                )
                expect(
                    int(rows[-1]["beads"]) == 0, "The vertical splash did not disperse"
                )
                before = energy(pcm, capture + hit - 4, 4)
                after = energy(pcm, capture + hit, 6)
                gain = 20 * math.log10(after / max(1, before))
                expect(gain > 1.4, "The splash was missing from the stereo mix")
                print(
                    f"Vertical contact had {row['beads']} beads and a {gain:.1f} dB attack"
                )
        else:
            expect(
                len(rows) == frames and all(int(r["take"]) == number for r in rows),
                "Missing dry pass",
            )
            expect(
                not entries and not any(int(r["wet"]) for r in rows),
                "Dry pass touched water",
            )
            peak = max(int(r["field_petals"]) for r in rows)
            speeds = [float(r["speed"]) * 3.6 for r in rows]
            print(
                f"Lane {number} at {min(speeds):.1f}–{max(speeds):.1f} km/h, {peak} field petals"
            )
            if number < 7:
                expect(
                    max(speeds) > 148 and peak >= 14,
                    f"Expected a dry petal trail on take {number}",
                )
            else:
                expect(
                    max(speeds) < 100 and not peak,
                    f"Disturbed flowers on quiet pass {number}",
                )
                expect(
                    not any(int(r["petals"]) for r in rows),
                    "A visible trail at low speed",
                )
                if number == 7:
                    expect(
                        min(speeds) < 32 and max(speeds) >= 40,
                        "Missed 30–40 km/h cruise",
                    )
        start += frames + warmup
        capture += frames
    expect(power[-1] > power[0], "Cliff dive was weaker than the hover drop")
    print("Four water entries, three rushes and two low-speed controls verified")


if __name__ == "__main__":
    check(Path(sys.argv[1]))
