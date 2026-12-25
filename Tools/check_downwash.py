"""Look for compression, rebound and release in the rendered meadow passes."""

import csv
from pathlib import Path
import sys


def expect(ok, message):
    if not ok:
        raise SystemExit(message)


def read(filename):
    with filename.open() as stream:
        return list(csv.DictReader(stream))


def check(out):
    takes = read(out / "takes.csv")
    rows = read(out / "flight.csv")
    expect(len(takes) == 5, "Expected five fixed-camera wind tests")
    peaks = []
    cursor = 0
    for index, take in enumerate(takes):
        duration = int(take["warmup"]) + int(take["frames"])
        cut = rows[cursor : cursor + duration]
        cursor += duration
        expect(len(cut) == duration, "Incomplete shot")
        expect(all(int(r["take"]) == index for r in cut), "Misplaced cut")

        def values(field):
            return [float(row[field]) for row in cut]

        pressure = values("press")
        recovery = values("recover")
        cover = values("stem_area")
        peaks.append(max(pressure))
        print(
            f"Pass {index}, pressure {max(pressure):.3f}, rebound {max(recovery):.3f}, "
            f"active area {max(cover):.1f} m²"
        )
        expect(max(cover[:26]) == 0.0, "A cut carried over the previous field")
        if index == 0:
            expect(max(cover) == 0 and max(pressure) == 0, "A stationary broom pressed the meadow")
            continue
        # A cruise brushes an intact canopy. It should no longer compress
        # or cover anything like as much of it as a full-speed pass.
        if index in (1, 4):
            expect(0.22 < max(pressure) < 0.48, "Cruise pressure outside the gentle band")
            expect(max(cover) > 44.0, "No trail of rustling stems")
        else:
            expect(max(pressure) > 0.8 and max(cover) > 85.0, "Weak rush response")
        expect(max(recovery) > 0.071, "No lateral recovery wave")
        if index in (1, 2, 3):
            # The measured spring return must outlive the pressure pulse.
            expect(
                any(p < 0.071 and r > 0.055 and a > 42.0 for p, r, a in zip(pressure, recovery, cover)),
                "The grass snapped back at the end of a pass",
            )
            expect(pressure[-1] < 0.018 and recovery[-1] < 0.022, "The field did not settle")
        if index == 3:
            expect(max(cover[-5:]) == 0.0, "Residual bend after the wake expired")
    expect(peaks[2] > peaks[1] * 2.4, "A rush did not produce a stronger impulse than cruising")
    print("Rest, cruise, rush, braking, recovery and cuts verified")


if __name__ == "__main__":
    check(Path(sys.argv[1]))
