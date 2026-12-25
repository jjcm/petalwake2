"""Verify the 16:9 reference composition across uninterrupted camera moves."""

import csv
from pathlib import Path
import statistics
import sys


def expect(value, problem):
    if not value:
        raise SystemExit(problem)


def read(path):
    with path.open() as f:
        return list(csv.DictReader(f))


def check(output):
    cases = read(output / "takes.csv")
    rows = read(output / "flight.csv")
    expect(len(cases) == 15, "Missing camera moves")
    cursor = 0
    framed = []
    max_step = 0.0
    for i, shot in enumerate(cases):
        expect(float(shot["distance"]) == 0.0, "Only check the real player camera")
        end = cursor + int(shot["warmup"]) + int(shot["frames"])
        # A short rehearsal keeps all the motion telemetry and only
        # writes the last image of each pass. Verify the same frames.
        start = 12 if int(shot["frames"]) == 1 else int(shot["warmup"])
        take = rows[cursor + start : end]
        expect(len(take) == (150 if i in (3, 4) else 82), f"Incomplete camera move {i}")
        cursor = end
        for a, b in zip(take, take[1:]):
            dp = abs(float(a["cam_pitch"]) - float(b["cam_pitch"]))
            max_step = max(max_step, dp)
            expect(dp < 6.0, f"Pitch jump on take {i} frame {b['frame']}")
        for f in take:
            for mark in ("saddle", "hat"):
                for axis in ("x", "y"):
                    value = float(f[mark + "_" + axis])
                    expect(0.08 < value < 0.92, f"Lost sight of {mark} on frame {f['frame']}")
        tails = [0.05 < float(r["tail_x"]) < 0.95 and 0.05 < float(r["tail_y"]) < 0.99 for r in take]
        framed.extend(tails)
        if i in (7, 8, 9):
            expect(sum(tails) >= 0.97 * len(tails), f"Tail fell out of the sky view on take {i}")
        if i == 9:
            span = statistics.median(float(r["tail_y"]) - float(r["hat_y"]) for r in take)
            expect(0.44 < span < 0.78, "Cloud flight lost the close chase view")
            expect(all(float(r["tail_x"]) > 0.58 for r in take), "Missing shoulder offset")
        if i == 11:
            expect(all(float(r["cam_range"]) > 9.0 for r in take), "Wide view moved too close")
        if i == 3:
            expect(min(float(r["cam_pitch"]) for r in take) < -55, "Camera missed the plunge")
            expect(max(float(r["impact"]) for r in take) > 0, "No sea contact after the plunge")
    print(f"All 15 camera moves kept the rider in frame, peak pitch step {max_step:.2f}°")
    print(f"Straw tip inside the 16:9 gate on {sum(framed)}/{len(framed)} frames")


if __name__ == "__main__":
    check(Path(sys.argv[1]))
