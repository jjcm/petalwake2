"""Cross-check CPU wave timing against the packed atlas and rendered coast."""

from collections import Counter
import csv
from math import cos, hypot, isfinite, sin
from pathlib import Path
import sys

from PIL import Image, ImageChops, ImageStat


def check_map(folder, atlas):
    with (folder / "breakers.csv").open() as f:
        sites = [{k: float(v) for k, v in row.items()} for row in csv.DictReader(f)]
    if not sites or len(atlas) != 1024 * 2048 * 4:
        raise ValueError("Missing sea measurements")
    peak = 0.0
    trains = Counter()
    arch = 0
    for site in sites:
        x, y = site["x"], site["y"]
        if not all(isfinite(v) for v in site.values()):
            raise ValueError("Invalid measurement")
        if not (0.99999 < hypot(site["nx"], site["ny"]) < 1.00001):
            raise ValueError("Spray direction is invalid")
        if abs(x - 1110.0) < 40 and abs(y + 29.0) < 76:
            arch += 1
        u, v = x - 608.5, y + 1023.5
        if not (0 < u < 1023 and 0 < v < 2047):
            raise ValueError("Spray outside the wave volume")
        i, j = int(u), int(v)
        a, b = u - i, v - j
        # Interpolate the four signed channels independently. Reconstruct
        # each complex number from the phases used by the spray launcher.
        coeff = [0.0] * 4
        for r, s, weight in [
            (0, 0, (1.0 - a) * (1.0 - b)),
            (1, 0, a * (1.0 - b)),
            (0, 1, (1.0 - a) * b),
            (1, 1, a * b),
        ]:
            address = 4 * ((j + s) * 1024 + i + r)
            for c in range(4):
                coeff[c] += weight * (atlas[address + c] - 128.0) / 53.0
        expected = {2.173: complex(*coeff[:2]), 1.532: complex(*coeff[2:]) * (0.106 / 0.137)}
        if {site["omega"], site["omega2"]} != set(expected):
            raise ValueError("Wrong wave period")
        if site["secondary"] > site["envelope"] + 0.00001:
            raise ValueError("Using the weaker train")
        for angle, weight, rate in [("phase", "envelope", "omega"), ("phase2", "secondary", "omega2")]:
            phase = site[angle]
            value = site[weight] * complex(cos(phase), sin(phase))
            peak = max(peak, abs(value - expected[site[rate]]))
        trains[site["omega"]] += 1
    if min(trains[1.532], trains[2.173]) < 75 or arch < 20:
        raise ValueError("Missing impacts at the islands or arch")
    if peak > 1.0e-4:
        raise ValueError("Spray phase mismatch")
    print(
        f"{len(sites)} surveyed impacts including {arch} by the arch, largest complex amplitude error {peak:.7f}"
    )


def check_clock(folder):
    with (folder / "flight.csv").open() as f:
        rows = list(csv.DictReader(f))
    paused = None
    stopped = 0
    resumed = False
    for r in rows:
        now = float(r["sea_time"])
        prev = float(r["prev_sea_time"])
        if abs(now - float(r["t"])) > 0.00056 or abs(now - prev - 1.0 / 30) > 0.00001:
            raise ValueError(f"Wave and flight clocks disagree on frame {r['frame']}")
        if int(r["chart"]):
            if stopped and now != paused:
                raise ValueError("Waves advanced under flight chart")
            stopped += 1
            paused = now
        elif stopped and not resumed:
            if abs(now - paused - 1.0 / 30) > 0.00001:
                raise ValueError("Skipped a wave when chart closed")
            resumed = True
    if stopped < 31 or not resumed:
        raise ValueError("Missing chart transition")
    print(f"{len(rows)} synchronized times and previous positions including {stopped} on the chart")


def check_pixels(folder):
    # Each fixed camera watches the sea for at least 4.1 seconds.
    # Check multiple intervals. A single coincident phase can be quiet.
    for i, name in enumerate(("Stack", "Arch", "Inlet")):
        images = []
        for n in range(0, 126, 10):
            with Image.open(folder / f"study-{i * 126 + n:05d}.png") as f:
                tiny = f.convert("L").resize((128, 72), Image.Resampling.BOX)
                images.append(tiny.crop((26, 30, 102, 69)))
        delta = [ImageStat.Stat(ImageChops.difference(a, b)).mean[0] for a, b in zip(images, images[1:])]
        print(f"{name} mean luma motion over 1/3 s {sum(delta) / len(delta):.2f} on 0–255")
        if sum(d > 0.3 for d in delta) < 9:
            raise ValueError(f"Water stopped moving in {name}")


if __name__ == "__main__":
    target = Path(sys.argv[1])
    check_map(target, (Path(__file__).resolve().parents[1] / "Content/Valley/Surf.pwv").read_bytes())
    check_clock(target)
    check_pixels(target)
