"""Measure steering all the way through release, when a tap has finished turning."""

import csv
import itertools
from pathlib import Path
import sys


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def trials(folder, hz):
    with (folder / "takes.csv").open() as f:
        cases = list(csv.DictReader(f))
    require(len(cases) == 54, f"Incomplete steering test at {hz} Hz")
    result = []
    with (folder / "flight.csv").open() as f:
        samples = csv.DictReader(f)
        for i, case in enumerate(cases):
            name = f"{hz} Hz, flight {i}"
            length = hz + int(case["frames"])
            flight = list(itertools.islice(samples, length))
            require(len(flight) == length and int(case["warmup"]) == hz, name)
            # step_ms describes the engine tick, which may contain many
            # accelerated -SimOnly trials. The broom has its own clock.
            for row in flight:
                require(abs(float(row["t"]) - int(row["frame"]) / hz) < 0.00055, "Incorrect clock in " + name)
            # All runs start on heading 0 and are shorter than a half turn.
            direction = -1 if "A" in case["inputs"].split("|")[1 if i < 48 else 0] else 1
            yaw = [direction * float(r["yaw"]) for r in flight]
            result.append(yaw[-1])
            if i >= 48:
                if i % 3 == 0:
                    require(abs(yaw[-1] - 3 * result[18]) < 0.2, "Accumulating steering pressure in " + name)
                elif i % 3 == 1:
                    peak = yaw.index(max(yaw)) + 1
                    require(2 * hz < peak < 2.18 * hz, "Slow reversal in " + name)
                    require(abs(yaw[-1]) < 0.25, "Unbalanced reversal in " + name)
                else:
                    require(1 < yaw[-1] - result[22] < 2.5, "Tap after a held bank in " + name)
                continue
            release = length - 2 * hz
            require(all(b >= a for a, b in itertools.pairwise(yaw)), "Turn overshoot in " + name)
            require(yaw[-1] - yaw[release + round(hz * 0.3) - 1] < 0.15, "Turn drift in " + name)
            view = [direction * float(r["cam_yaw"]) for r in flight]
            # Leave room for the small high-speed camera vibration.
            require(min(view) > -0.12, "Camera initially turned away in " + name)
            require(min(b - a for a, b in itertools.pairwise(view)) > -0.05, "Camera kick in " + name)
            if i % 8 == 2:
                roll = max(abs(float(r["roll"])) for r in flight)
                require(1.0 < yaw[-1] < 2.3 and roll < 3.5, "100 ms trim too strong or lost in " + name)
                require(yaw[release - 1] > 0.4, "Delayed response in " + name)
            if i % 8 == 7:
                require(100.0 < yaw[-1] < 167.0, "Sustained turn outside usable range in " + name)
                segment = result[-8:]
                require(all(b > a for a, b in itertools.pairwise(segment)), "Uneven ramp in " + name)
            if i % 16 >= 8:
                require(abs(yaw[-1] - result[i - 8]) < 0.05, "Asymmetric controls in " + name)
        require(len(list(samples)) == 1, "Expected one final sample")
    print(
        f"{hz} Hz, 100 ms in hover, cruise and rush: {result[2]:.2f}°, {result[18]:.2f}°, {result[34]:.2f}°"
    )
    return result


def check(root):
    rates = (30, 60, 120, 240)
    data = [trials(root / f"steering{hz}", hz) for hz in rates]
    spread = max(max(group) - min(group) for group in zip(*data))
    require(spread < 0.10, "Frame rate changed the turn")
    print(f"{len(rates) * len(data[0])} turns and reversals. Maximum final heading spread {spread:.2f}°")


if __name__ == "__main__":
    check(Path(sys.argv[1]))
