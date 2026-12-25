"""Compare ten keyboard flights at six or 36 simulation rates, aligned to 1/6 s."""

import argparse
import csv
import itertools
import math
import statistics
from pathlib import Path

RATES = (30, 48, 60, 90, 120, 144)
CASES = 10
SECONDS = 6


def trial(root, hz):
    with (root / f"rhythm{hz}" / "flight.csv").open() as f:
        data = list(csv.DictReader(f))
    if len(data) != 1 + hz * CASES * SECONDS:
        raise ValueError(f"Incomplete {hz} Hz simulation")
    for j, r in enumerate(data[:-1]):
        if abs(float(r["t"]) - (j + 1) / hz) > 0.00055:
            raise ValueError(f"Wrong clock in {hz} Hz simulation at {j + 1}")
    # A hard start uphill from Anemone Cape used to reach the front
    # clearance limit and briefly lose speed in the first third of a
    # second. Sampling only the aligned positions can miss the hitch.
    start = hz * SECONDS
    launch = data[start : start + hz // 3]
    if any(float(a["speed"]) > float(b["speed"]) for a, b in itertools.pairwise(launch)):
        raise ValueError(f"Interruption during takeoff at {hz} Hz")
    return data[hz // 6 - 1 : -1 : hz // 6]


def check(root, rates=RATES, table=None):
    base = trial(root, 30)
    reports = []
    for hz in rates:
        data = base if hz == 30 else trial(root, hz)
        if len(data) != CASES * SECONDS * 6:
            raise ValueError(f"Too few comparison points at {hz} Hz")
        distances = []
        angles = []
        for a, b in zip(base, data):
            distances.append(math.dist([float(a[k]) for k in "xyz"], [float(b[k]) for k in "xyz"]))
            angles.append(abs((float(a["yaw"]) - float(b["yaw"]) + 180.0) % 360.0 - 180.0))
        worst = distances.index(max(distances))
        i, f = divmod(worst, 6 * SECONDS)
        cape = data[6 * SECONDS + 2]
        with (root / f"rhythm{hz}" / "takes.csv").open() as f_in:
            origin = list(csv.DictReader(f_in))[1]
        reach = math.hypot(*(float(cape[c]) - float(origin[c]) for c in "xy"))
        reports.append(
            {
                "hz": hz,
                "median_distance_vs_30hz_m": round(statistics.median(distances), 5),
                "max_distance_vs_30hz_m": round(max(distances), 5),
                "max_heading_delta_deg": round(max(angles), 3),
                "cape_horizontal_displacement_at_half_second_m": round(reach, 5),
            }
        )
        if hz != 30:
            print(
                f"{hz} Hz vs 30 Hz. Position error median {statistics.median(distances):.3f} m, "
                f"worst {max(distances):.3f} m on pass {i + 1} at {(1 + f) / 6:.2f} s, "
                f"heading difference {max(angles):.2f} degrees"
            )
        # A metre is the approximate height of a low pass. Reject a
        # timing difference large enough to change a near miss by that
        # much, even when most of the sampled points still agree.
        if max(angles) > 0.25 or statistics.median(distances) > 0.10 or max(distances) > 1.0:
            raise ValueError("Frame rate affects control response")
        for j in range(CASES):
            k = (j + 1) * 6 * SECONDS - 1
            if base[k]["target"] != data[k]["target"]:
                raise ValueError(f"Pass {j + 1} missed a delivery at {hz} Hz")
    starts = [r["cape_horizontal_displacement_at_half_second_m"] for r in reports]
    if max(starts) - min(starts) > 0.05:
        raise ValueError("Uneven acceleration across clocks at the cape")
    print(f"Uphill launch at 0.5 s, {min(starts):.3f} to {max(starts):.3f} m")
    print(f"Checked {CASES} flights, {len(rates)} tick rates, {CASES * SECONDS * sum(rates)} samples")
    if table:
        with table.open("w", newline="") as f_out:
            writer = csv.DictWriter(f_out, fieldnames=list(reports[0]))
            writer.writeheader()
            writer.writerows(reports)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    parser.add_argument("--extended", action="store_true", help="check every sixth rate from 30 to 240 Hz")
    parser.add_argument("--table", type=Path, help="write a CSV of position, heading and launch measurements")
    args = parser.parse_args()
    check(args.directory, range(30, 241, 6) if args.extended else RATES, args.table)
