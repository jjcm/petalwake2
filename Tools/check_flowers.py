"""Measure the flower layer in two registered overhead passes through each meadow."""

import argparse
import csv
from concurrent.futures import ThreadPoolExecutor
import itertools
from pathlib import Path

from PIL import Image, ImageChops, ImageStat

GARDENS = ("Anemone Cape", "Bellflower Meadow", "Snowmelt Ridge")
HEIGHTS = range(24, 137, 4)


def read(path):
    with path.open() as fp:
        return list(csv.DictReader(fp))


def check_inputs(flower, grass):
    a, b = [read(p / "takes.csv") for p in (flower, grass)]
    if len(a) != len(b) or len(a) != len(HEIGHTS) * len(GARDENS):
        raise ValueError("Incomplete climb")
    for i, (full, control) in enumerate(zip(a, b)):
        height = HEIGHTS[i % len(HEIGHTS)]
        if full.pop("layers") != "3" or control.pop("layers") != "1":
            raise ValueError("Expected grass with and without flowers, both with flower shadows off")
        if full != control or abs(float(full["z"]) + 0.2 - height) > 0.001:
            raise ValueError(f"Mismatched camera setup at take {i}")
    first, second = [read(p / "flight.csv") for p in (flower, grass)]
    if len(first) != len(second) or not first:
        raise ValueError("Mismatched flights")
    for left, right in zip(first, second):
        for key in ("t", "cam_x", "cam_y", "cam_z", "cam_yaw", "cam_pitch", "fov"):
            if left[key] != right[key]:
                raise ValueError("Camera or time changed between captures")


def patch(folder, index, height):
    with Image.open(folder / f"study-{index:05d}.png") as im:
        w, h = im.size
        # Keep the ground footprint approximately constant with a 72°
        # lens. The central square covers about eighteen metres per side.
        r = round(w * 6.3 / height)
        if r < 60 or r >= h // 2:
            raise ValueError(f"Invalid frame dimensions {w} x {h}")
        return im.crop((w // 2 - r, h // 2 - r, w // 2 + r, h // 2 + r)).convert("RGB")


def measure(root, index):
    height = HEIGHTS[index % len(HEIGHTS)]
    full = patch(root / "petalrange", index, height)
    grass = patch(root / "baregrass", index, height)
    diff = ImageChops.difference(full, grass)
    hist = diff.convert("L").histogram()
    return dict(
        meadow=GARDENS[index // len(HEIGHTS)],
        height_m=height,
        mean_abs_channel_delta=round(sum(ImageStat.Stat(diff).mean) / 3, 3),
        changed_pct=round(100 * sum(hist[22:]) / sum(hist), 3),
        contrast=round(sum(ImageStat.Stat(full).stddev) / 3, 3),
    )


def check(root, baseline=False):
    check_inputs(root / "petalrange", root / "baregrass")
    with ThreadPoolExecutor(4) as pool:
        rows = list(pool.map(lambda i: measure(root, i), range(len(HEIGHTS) * len(GARDENS))))
    with (root / "FlowerRange.csv").open("w", newline="") as f:
        out = csv.DictWriter(f, fieldnames=rows[0].keys())
        out.writeheader()
        out.writerows(rows)
    for name in GARDENS:
        curve = [r["mean_abs_channel_delta"] for r in rows if r["meadow"] == name]
        peak = max(curve)
        if peak < 4 or curve[0] < 0.65 * peak:
            raise ValueError(f"Missing foreground flowers in {name}")
        step = max(abs(b - a) for a, b in itertools.pairwise(curve)) / peak
        extent = max(h for h, d in zip(HEIGHTS, curve) if d > 0.10 * peak)
        print(f"{name} · maximum 4 m change {step:.1%} of peak, above 10% through {extent} m")
        if not baseline and (step > 0.18 or extent < 92 or max(curve[-3:]) > 0.05 * peak):
            raise ValueError(f"Too abrupt, short or incomplete a transition in {name}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path)
    parser.add_argument("--baseline", action="store_true", help="Measure an earlier build without LOD limits")
    args = parser.parse_args()
    check(args.root, args.baseline)
