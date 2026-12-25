"""The slow lane, cruise, accelerating, braking and threshold tests."""
import csv
from itertools import groupby
from pathlib import Path
import sys


def verify(where):
    with (where / "flight.csv").open() as f:
        rows = list(csv.DictReader(f))[:-1]
    takes = [list(g) for _, g in groupby(rows, lambda r: r["take"])]
    if len(takes) != 5 or not all(len(g) == 65 for g in takes):
        raise ValueError("Incomplete meadow speed sweep")

    def peak(samples, name):
        return max(float(r[name]) for r in samples)

    names = ("Meander", "Cruise", "Rush", "Brake", "Coast")
    for name, samples in zip(names, takes):
        speeds = [float(s["speed"]) * 3.6 for s in samples]
        lifted = sum(int(s["lifted"]) for s in samples)
        starts = [v for s, v in zip(samples, speeds) if float(s["cut_area"]) > 0]
        print(
            f"{name:8s} {min(speeds):5.1f}–{max(speeds):5.1f} km/h, "
            f"peak pressure {peak(samples, 'press'):.3f}, {lifted} petals",
            f"lowest cutting speed {min(starts):.2f} km/h" if starts else "",
        )
        if starts and min(starts) < 100.0:
            raise ValueError("A slow broom stripped the meadow")
        for row, speed in zip(samples, speeds):
            if speed <= 100 and (int(row["lifted"]) or int(row["cut_buds"])):
                raise ValueError("A slow broom pulled up petals")
        if name in ("Meander", "Cruise"):
            if any(peak(samples, field) for field in ("swirls", "rotating", "puffs", "field_petals", "cut_area")):
                raise ValueError("Visible vortices, dust or stripped flowers during " + name)
        if name == "Meander":
            if not 30 <= min(speeds) < 37 or max(speeds) > 46:
                raise ValueError("Not a valid slow flight")
            if not .01 < peak(samples, "press") < .09 or not 2 < peak(samples, "stem_area") < 35:
                raise ValueError("Meandering flight must rustle just the nearby stems")
        if name == "Rush":
            if not starts or lifted < 520 or peak(samples, "swirls") < 50 or peak(samples, "rotating") < 135:
                raise ValueError("A fast pass failed to develop a pair of vortices")
        if name == "Brake":
            if not starts or any(peak(samples[-7:], field) for field in ("swirls", "rotating", "puffs", "lifted")):
                raise ValueError("The vortex remained attached after stopping")
        if name == "Coast" and (not starts or not 0 < lifted < 145):
            raise ValueError("Missing or excessive lift close to the threshold")
    print("Meadow pressure, lift threshold, full rush and decay verified")


if __name__ == "__main__":
    verify(Path(sys.argv[1]))
