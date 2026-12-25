"""Flight lines over real valley objects. All motion comes from ordinary keys."""

import csv
import math
from dataclasses import replace
from pathlib import Path

# Coordinates lie on the flight line, near the first crown or chimney.
# The headings match the recorded comparison flights.
RIVERSIDE = (165.379, -27.309, 171)
HOLLOW = (472.493, 388.897, 346)
PINE = (-544.984, 11.35, 198)
BEACON = (826.638, 301.841, 197)
EAVES = (826, 308, 188)
FARM = (-360, -191, 306)
LODGE = (477, 426, 46)
PACES = (10.3, 26, 63)
RATES = (30, 60, 120, 240)


def runs(subject, shot):
    film = subject == "canopyfilm"
    if subject.startswith("lenssurvey"):
        hz = int(subject.removeprefix("lenssurvey") or 60)
    elif subject == "canopyspeeds":
        hz = 60
    else:
        hz = 30 if film else int(subject.removeprefix("treetops"))
    if hz not in RATES:
        raise ValueError("Unexpected treetop rate")
    results = []

    def line(site, speed, start, stop, height=1.82, keys="", seconds=None):
        x, y, heading = site
        duration = seconds if seconds else (start + stop) / speed
        count = round(hz * duration)
        if speed == PACES[0]:
            # One third throttle duty keeps a 36-40 km/h pass without an
            # artificial speed override. F releases the initial cruise.
            events = ["0:FW"]
            for frame in range(0, count, hz // 10):
                if frame:
                    events.append(f"{frame}:W")
                events.append(f"{frame + hz // 30}:_")
            keys = "|".join(events)
        angle = math.radians(heading)
        return shot(
            round(x - start * math.cos(angle), 6),
            round(y - start * math.sin(angle), 6),
            height,
            1,
            heading,
            speed,
            rush=int(speed == 63),
            lens=69,
            warmup=1,
            frames=count - 1,
            inputs=keys,
        )

    if subject.startswith("lenssurvey"):
        # Extra approaches to tree stands, settlements and steep ridges
        # from the valley survey. Repeat each with a longer camera boom.
        with Path(__file__).with_name("glide_lines.csv").open() as stream:
            for r in csv.DictReader(stream):
                site = float(r["x"]), float(r["y"]), int(r["direction"])
                speed = PACES[0] if r["velocity"] == "10.3" else int(r["velocity"])
                # The original 60 Hz capture has a one-tick run-in.
                duration = (int(r["frames"]) + 1) / 60
                results.append(line(site, speed, 0, 0, seconds=duration))
        return results + [replace(s, zoom=2.18) for s in results]

    if subject == "canopyspeeds":
        # Same start point and bearing for the three path profiles.
        return [line(HOLLOW, speed, 116, 214) for speed in PACES]

    if film:
        # Warm up the real chase camera for 600 ms. No dolly or scripted lift.
        for site, speed, start, seconds in [
            (RIVERSIDE, 26, 86, 9.7),
            (HOLLOW, 63, 154, 6.25),
            (FARM, 26, 81, 6.5),
            (BEACON, 26, 80, 7.7),
            (PINE, 10.3, 39, 9.2),
            (LODGE, 26, 85, 6.3),
        ]:
            take = line(site, speed, start, 280)
            results.append(replace(take, warmup=18, frames=round(hz * seconds)))
        return results

    for site in (RIVERSIDE, HOLLOW, BEACON, LODGE, EAVES):
        for speed, start in zip(PACES, (43, 75, 116)):
            stop = 236 if speed == 63 else 170
            if site == LODGE:
                stop = 100
            results.append(line(site, speed, start, stop))

    # Begin above the ground-follow band. A lower tree must not perturb
    # level flight. A taller one must release us at the original altitude.
    for height in (16, 35):
        for speed in PACES[1:]:
            results.append(line(RIVERSIDE, speed, 76 if speed == 26 else 116, 186, height))
    # Brake short of the first tree without changing pitch or requesting a landing.
    results.append(line(RIVERSIDE, 26, 72, 0, keys=f"0:W|{round(2.2 * hz)}:S", seconds=7))
    # An altitude trim near the highest tree, with two durations in each direction.
    for key in ("Q", "U"):
        for tenths in (1, 3):
            press = 4 * hz
            release = press + hz * tenths // 10
            results.append(line(RIVERSIDE, 26, 75, 170, keys=f"0:W|{press}:W{key}|{release}:W"))
    # Change our mind on the way in, then launch close to the tree line.
    for direction in ("A", "D"):
        keys = f"0:B|{hz}:B{direction}|{hz * 17 // 10}:B"
        results.append(line(RIVERSIDE, 63, 126, 0, keys=keys, seconds=4.5))
    results.append(line(RIVERSIDE, 0, 11, 0, keys="0:B", seconds=3))
    return results
