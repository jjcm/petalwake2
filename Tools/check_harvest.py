"""Inspect matching in-engine photographs and repeat a swept line of flowers."""

import csv
from itertools import groupby
from pathlib import Path
import sys

from PIL import Image


def verify(folder):
    def samples(name):
        with (folder / name / "flight.csv").open() as fp:
            rows = list(csv.DictReader(fp))[:-1]
        return [list(g) for _, g in groupby(rows, key=lambda row: row["take"])]

    repeats = samples("recut")
    if len(repeats) != 4:
        raise ValueError("Missing return pass")
    counts = [sum(int(row["cut_buds"]) for row in take) for take in repeats]
    bursts = [sum(int(row["lifted"]) for row in take) for take in repeats]
    print(
        "Flower clumps struck on first pass, instant repeat, high flight and return",
        *counts,
    )
    print("Individual lifted petals", *bursts)
    if counts[0] < 270 or counts[1:3] != [0, 0] or counts[3] != counts[0]:
        raise ValueError("Missing persistent removal or regrowth")
    if bursts[1:3] != [0, 0] or min(bursts[0], bursts[-1]) < 190:
        raise ValueError("Detached petals must come from standing flowers")
    if not any(int(row["restripped"]) for row in repeats[3]):
        raise ValueError("The return never revisited the original patch")

    # Look for yellow, pink and white tips in a narrow band inside the
    # swept corridor and two bands which must remain in full bloom.
    def cover(im, a, b):
        w, h = im.size
        strip = im.crop((a * w, 0, b * w, h))
        pixels = (
            strip.get_flattened_data()
            if hasattr(strip, "get_flattened_data")
            else strip.getdata()
        )
        return sum(r > 164 and (r > g + 15 or blue > 121) for r, g, blue in pixels) / (
            strip.width * h
        )

    frames = []
    for photo in sorted((folder / "regrowth").glob("study-*.png")):
        with Image.open(photo) as im:
            rgb = im.convert("RGB")
            frames.append(
                (cover(rgb, 0.4, 0.6), cover(rgb, 0.02, 0.21), cover(rgb, 0.77, 0.98))
            )
    if len(frames) != 6:
        raise ValueError("Expected six pictures")
    for mid, left, right in frames:
        print(
            f"Bloom coverage {100 * mid:.2f}% in trail, {100 * left:.2f}% and {100 * right:.2f}% outside"
        )
    mid, left, right = zip(*frames)
    full = mid[0]
    if full < 0.087 or max(mid[1], mid[2], mid[5]) > full * 0.14:
        raise ValueError("Bloom layer didn't clear or came back immediately")
    if not 0.07 < mid[3] / full < 0.88 or abs(mid[4] / full - 1.0) > 0.16:
        raise ValueError("Incomplete or abrupt refill")
    for edge in left, right:
        if (
            max(edge[:-1]) - min(edge[:-1]) > 0.04
            or min(edge[:-1]) < 0.057
            or edge[-1] > 0.024
        ):
            raise ValueError(
                "Strip changed outside the wake or the grass control has flowers"
            )

    flights = samples("harvest")
    if len(flights) != 5:
        raise ValueError("Expected five angles on the wake")
    for index, take in enumerate(flights):
        left, right, top, rotating = [
            max(float(r[key]) for r in take)
            for key in ("roll_left", "roll_right", "roll_top", "rotating")
        ]
        paired = sum(
            int(row["roll_left"]) >= 10 and int(row["roll_right"]) >= 10 for row in take
        )
        print(
            f"Pass {index + 1}, peak {int(rotating)} entrained petals, {paired} paired frames, rise {top:.2f} m"
        )
        if min(left, right) < 30 or top < 1.1 or paired < 17:
            raise ValueError("Lost circulation or lift on one side")
        if max(int(r["swirls"]) for r in take) < 23:
            raise ValueError("Incomplete wind trail")
    print("Both vortices, temporary removal and regrowth verified")


if __name__ == "__main__":
    verify(Path(sys.argv[1]))
