"""A camera gesture must not affect the flight or leave a residual turn."""

from pathlib import Path
from check_chase import expect, read
import sys


def check(out):
    rows = read(out / "flight.csv")
    takes = read(out / "takes.csv")
    expect(len(takes) == 8, "Missing orbit tests")
    cursor = 0
    flights = []
    for i, case in enumerate(takes):
        end = cursor + int(case["warmup"]) + int(case["frames"])
        trial = rows[cursor:end]
        cursor = end
        flights.append(trial)
        if i % 2:
            peak = max(abs(float(r["look_yaw"])) for r in trial)
            expect(peak > 57.0, f"No side view in take {i}")
            expect(abs(float(trial[-1]["look_yaw"])) < 0.5, f"Camera did not return on take {i}")
            expect(min(float(r["cam_clear"]) for r in trial) > 0.21, f"Obstructed view on take {i}")
            first = flights[-2]
            for a, b in zip(first, trial):
                for name in ["x", "y", "z", "yaw", "roll", "speed", "up", "target"]:
                    expect(a[name] == b[name], f"Looking around affected flight {name} on take {i}")
            print(f"Move {i // 2 + 1} reached a {peak:.1f} degree angle and returned to chase")
    print("Matched four uninterrupted flight paths with and without the orbit camera")


if __name__ == "__main__":
    check(Path(sys.argv[1]))
