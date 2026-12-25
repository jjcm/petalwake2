"""Exercise the rider in matched, side-on and trailing camera passes."""

import csv
import math
from pathlib import Path
import statistics
import sys


def check(folder):
    with (folder / "flight.csv").open() as fp:
        rows = list(csv.DictReader(fp))[:-1]
    if not rows:
        raise ValueError("Missing courier data")

    def values(key, subset=rows):
        result = [float(row[key]) for row in subset]
        if not all(map(math.isfinite, result)):
            raise ValueError(f"Non-finite {key}")
        return result

    hover = [r for r in rows if float(r["forward_speed"]) < 1.0]
    rush = [r for r in rows if float(r["forward_speed"]) > 58.0]
    if min(len(hover), len(rush)) < 28:
        raise ValueError("Need a full hover and a powered flight")
    before = statistics.median(values("hem_motion", hover))
    during = statistics.median(values("hem_motion", rush))
    left, right = values("hem_left", rush), values("hem_right", rush)
    span = values("hem_span")
    load = values("hem_stretch")
    error = max(values("grip_error"))
    change = statistics.pstdev(a - b for a, b in zip(left, right))
    print(f"{len(rows)} poses, worst grip error {error * 1e3:.1f} mm")
    print(f"Median hem speed {before:.2f} m/s at rest, {during:.2f} m/s in a rush")
    print(
        f"Panel width {min(span):.3f}–{max(span):.3f} m, relative motion {change:.3f} m"
    )
    print(f"Peak seam extension {max(load) * 1e3:.1f} mm")
    if error > 0.005:
        raise ValueError("A wrist slid off the shaft")
    if during <= before * 1.3 or change < 0.025 or during > 4.0:
        raise ValueError(
            "No differential pressure across the skirt or excessive flutter"
        )
    if min(span) < 0.38 or max(span) > 1.21 or max(load) > 0.055:
        raise ValueError("Collapsed or badly stretched panel")


if __name__ == "__main__":
    check(Path(sys.argv[1]))
