"""Look for sudden joint motion, sliding limbs and boots inside surfaces.

Use with a 30 Hz study, including -SimOnly terrain flights. Foot contacts
sample the actual articulated sole (six points on each shoe) in world space.
The units of the arm and leg length errors are metres.
"""

import csv
import math
import statistics
import sys
from pathlib import Path


def verify(output):
    previous = None
    span = 0.0
    count = 0
    worst = (math.inf, 0, 0)
    footfalls = []
    longest = (0.0, 0, 0)
    largest = (0.0, 0, 0)
    bend_peak = 0.0
    angles = [part + "_" + joint for part in ("left", "right") for joint in ("thigh", "shin", "foot")]
    elbow_keys = [(s + "_elbow_x", s + "_elbow_y", s + "_elbow_z") for s in ("l", "r")]
    hover = []
    rush = []
    knee = []
    shin = []
    tilt = []
    with (output / "flight.csv").open() as data:
        for row in csv.DictReader(data):
            count += 1
            tag = (int(row["take"]), int(row["frame"]))
            gap = float(row["toe_room"])
            if not math.isfinite(gap):
                raise ValueError(f"Invalid boot measurement at {tag}")
            worst = min(worst, (gap, *tag))
            if gap < 0:
                footfalls.append((gap, *tag))
            span = max(span, float(row["leg_error"]), float(row["arm_error"]))
            speed = float(row["forward_speed"])
            if speed < 1:
                hover.append(float(row["left_shin"]))
            if speed > 58:
                rush.append(float(row["left_shin"]))
            if "salute" in row:
                bend_peak = max(bend_peak, float(row["salute"]))
            if previous is not None and row["take"] == previous["take"]:
                for keys in elbow_keys:
                    d = math.dist([float(row[k]) for k in keys], [float(previous[k]) for k in keys])
                    longest = max(longest, (d, *tag))
                delta = max(abs(float(row[k]) - float(previous[k])) for k in angles)
                largest = max(largest, (delta, *tag))
            previous = row
            knee.append(float(row["left_thigh"]))
            shin.append(float(row["left_shin"]))
            tilt.append(float(row["right_foot"]))
    print(f"{count} poses, peak segment length error {span * 1e3:.4f} mm")
    print(
        f"Boot clearance {worst[0]:.3f} m on take {worst[1]}, frame {worst[2]}, {len(footfalls)} penetrations"
    )
    print(f"Peak step at elbows {100.0 * longest[0]:.2f} cm on take {longest[1]}, frame {longest[2]}")
    print(f"Peak angular step at legs {largest[0]:.2f}° on take {largest[1]}, frame {largest[2]}")
    print(
        f"Salute peak {bend_peak:.3f}, angle range at hip {max(knee) - min(knee):.1f}°, shin {max(shin) - min(shin):.1f}°, ankle {max(tilt) - min(tilt):.1f}°"
    )
    if len(hover) > 8 and len(rush) > 32:
        a, b = statistics.median(hover), statistics.median(rush)
        print(f"Median boot trail {a:.1f}° hovering and {b:.1f}° at speed")
    if not count or span > 0.0001:
        sys.exit("The joint solve changed the length of a limb")
    if footfalls:
        sys.exit(f"Boot below a solid surface at {worst}")
    if longest[0] > 0.145 or largest[0] > 12.0:
        sys.exit("Inspect the biggest joint step")


if __name__ == "__main__":
    for folder in sys.argv[1:]:
        verify(Path(folder))
