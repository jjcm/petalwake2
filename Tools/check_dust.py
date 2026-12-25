"""Check that a spindrift follows effort, detaches and disperses."""

import csv
from pathlib import Path
import sys


def check(output):
    def read(key):
        with (output / (key + ".csv")).open() as f:
            return list(csv.DictReader(f))

    shots = read("takes")
    flight = read("flight")
    n = 0
    trails = []
    for shot in shots:
        count = int(shot["warmup"]) + int(shot["frames"])
        trails.append(flight[n : n + count])
        n += count
    # RecordShot advances once after the last readback so that the
    # renderer can finish writing the last image. It is a sentinel.
    if len(trails) != 6 or n + 1 != len(flight) or int(flight[-1]["take"]) != 6:
        raise ValueError("Incomplete spindrift study")
    if any(int(row["take"]) != index for index, trail in enumerate(trails) for row in trail):
        raise ValueError("Samples crossed take boundaries")

    def peak(rows, key):
        return max(float(r[key]) for r in rows)

    names = ["Cape", "Brake", "Sea", "Climb", "Sky", "Hover"]
    for i, (label, rows) in enumerate(zip(names, trails)):
        p = peak(rows, "puffs")
        print(
            f"{label:8} {int(p)} clouds, {int(peak(rows, 'petals'))} petals, {int(peak(rows, 'beads'))} droplets"
        )
        if i <= 3 and p < 10:
            raise ValueError("Missing column at " + label)
        if p > 215:
            raise ValueError("Excessive emission")
        if i >= 4 and p:
            raise ValueError("Started blowing dust in clear air or at rest")
        if i in (1, 3) and int(rows[-1]["puffs"]):
            raise ValueError("Broom towed a cloud behind it")
    if peak(trails[0], "petals") < 10 or peak(trails[2], "beads") < 45:
        raise ValueError("Loss of individual petals or drops")
    if peak(trails[2], "wet") != 1 or peak(trails[0], "wet") != 0:
        raise ValueError("Wrong terrain for gust control")
    # The engine projects each wind-blown flower or leaf into an inset
    # central frustum. This does not count displaced grass or tree leaves.
    for name, trail in zip(names[:2], trails[:2]):
        field = [int(r["field_petals"]) for r in trail]
        aloft = [int(r["aloft"]) for r in trail]
        if any(not 0 <= a <= f <= int(r["petals"]) for f, a, r in zip(field, aloft, trail)):
            raise ValueError("Inconsistent petal projection")
        launched = sum(a >= 6 for a in aloft)
        print(
            f"{name} central frustum peak {max(field)}, {max(aloft)} at broom height, {launched} frames with a plume"
        )
        if not 28 <= max(field) <= 190 or max(aloft) < 20 or launched < 16:
            raise ValueError("Inadequate or excessive lifted petals during " + name)
    if int(trails[1][-1]["petals"]) or any(peak(rows, "field_petals") for rows in trails[2:]):
        raise ValueError("Loose petals in a stopped, wet or airborne control")


if __name__ == "__main__":
    check(Path(sys.argv[1]))
