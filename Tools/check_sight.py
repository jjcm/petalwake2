"""Check the cumulative effect of airborne dust in the wide chase view.

Compare like-for-like player camera frames with and without volumetric
particles. The projected saddle and hat define a central area while
the rest of the slipstream is measured in a larger surrounding patch.
"""

import csv
import statistics
import sys
from pathlib import Path

from PIL import Image, ImageChops, ImageStat


def read(file):
    with file.open() as f:
        return list(csv.DictReader(f))


def residual(scene, plain, index, r):
    name = f"study-{index:05d}.png"
    with Image.open(scene / name) as left, Image.open(plain / name) as right:
        if left.size != right.size:
            raise ValueError("View sizes do not agree")
        diff = ImageChops.difference(left.convert("RGB"), right.convert("RGB")).convert(
            "L"
        )
    width, height = diff.size
    sx, sy, hx, hy = [float(r[v]) for v in ("saddle_x", "saddle_y", "hat_x", "hat_y")]
    x, y = (sx * 0.61 + hx * 0.39) * width, (sy * 0.61 + hy * 0.39) * height
    reach = height / float(r["cam_range"])

    def area(a, b, d):
        return diff.crop(
            tuple(
                round(v)
                for v in (x - a * reach, y - b * reach, x + a * reach, y + d * reach)
            )
        )

    # Compare the coat and satchel against the strongest nearby
    # changes, including the portion trailing below the broom.
    focus = ImageStat.Stat(area(0.291, 0.387, 0.387)).mean[0]
    plume = area(2.47, 0.667, 2.88)
    peak = plume.resize((16, 12), Image.Resampling.BOX).getextrema()[1]
    return focus, peak


def check(scene, plain):
    shots = read(scene / "takes.csv")
    a, b = [read(root / "flight.csv") for root in (scene, plain)]
    labels = ("Turn", "Meadow", "Cape", "Sea", "Chalet", "Cruise")
    if len(shots) != len(labels) or len(a) != len(b) or not a:
        raise ValueError("Incomplete wide view study")
    stable = [
        "take",
        "t",
        "x",
        "y",
        "z",
        "cam_x",
        "cam_y",
        "cam_z",
        "cam_pitch",
        "cam_yaw",
        "hat_x",
        "hat_y",
        "saddle_x",
        "saddle_y",
    ]
    for first, second in zip(a, b):
        if any(first[k] != second[k] for k in stable):
            raise ValueError(f"Flight diverged at frame {first['frame']}")
    count = cursor = 0
    for label, shot in zip(labels, shots):
        cursor += int(shot["warmup"])
        countHere = int(shot["frames"])
        rows = a[cursor : cursor + countHere]
        if min(float(r["cam_range"]) for r in rows) < 8.8:
            raise ValueError("Wrong chase distance at " + label)
        central, plumes = zip(
            *(residual(scene, plain, count + i, r) for i, r in enumerate(rows))
        )
        mean = statistics.mean(central)
        upper = sorted(central)[int(0.95 * len(rows))]
        peak = max(plumes)
        print(
            f"{label} centre mean {mean:.2f}, 95th percentile {upper:.2f}, surrounding peak {peak}, of 255"
        )
        if mean > 16.0 or upper > 33.0:
            raise ValueError("Loss of visibility at " + label)
        if label in ("Turn", "Meadow", "Cape") and peak < 20:
            raise ValueError("Dust missing at " + label)
        if label == "Cruise":
            if max(float(r["speed"]) for r in rows) * 3.6 >= 100:
                raise ValueError("Quiet control exceeded the flower release threshold")
            if peak >= 10 or any(int(r["field_petals"]) for r in rows):
                raise ValueError("A plume intruded on the quiet pass")
        cursor += countHere
        count += countHere
    if cursor + 1 != len(a):
        raise ValueError("Unexpected telemetry duration")
    print(f"{count} wide-view image pairs, {len(a)} matched camera and flight samples")


if __name__ == "__main__":
    check(Path(sys.argv[1]), Path(sys.argv[2]))
