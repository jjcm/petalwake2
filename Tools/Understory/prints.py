"""Measure Lark's starts and stops on a slope and Pip's support on three paws.

These use the in-game legs, not the capture skeleton. Split by the requested
shot lengths because recordShot advances the take before posing the last frame.
The recorder has one drain frame.
"""
import csv
import json
from pathlib import Path
import sys

import numpy as np


def require(ok, message):
    if not ok:
        raise ValueError(message)


def studies(folder, filename, parts, count, rate):
    with (folder / "takes.csv").open() as f:
        rows = list(csv.DictReader(f))
    lengths = [int(r["warmup"]) + int(r["frames"]) for r in rows]
    require(len(rows) == count and rate in (30, 60, 120), "Wrong study")
    a = np.genfromtxt(folder / filename, delimiter=",", names=True)
    require(len(a) == (sum(lengths)+1)*parts, "Incomplete pose trace")
    require(np.isfinite(a.view(np.float64)).all(), "Non-finite joint value")
    if parts > 1:
        a = a.reshape(-1, parts)
        require(np.all(a["part"] == np.arange(parts)), "Foot id changed")
        require(np.all(a["frame"] == a["frame"][:, :1]), "Foot sample out of sync")
        clock = a["frame"][:, 0]
    else:
        clock = a["tick"]
    require(np.all(np.diff(clock) == 1), "Missing ticks")
    return np.split(a[:-1], np.cumsum(lengths)[:-1])


def length(v):
    return np.linalg.norm(v, axis=-1)


def trot(folder, hz):
    # Contrast the time each paw lifts with the diagonal pairs in the
    # recorded Trot. A perfectly still toe can still be taking two
    # steps in every cycle if the reach constraint releases it early.
    film = studies(folder, "paws.csv", 1, 7, hz)[0]
    moving = film[(film["time"] > 1.45) & (film["time"] < 5.37)]
    turns = moving["paw_gait"] / (2*np.pi)
    require(11.5 < np.ptp(turns) < 12.3, "Unexpected travel of the cat")
    planted = []
    report = {}
    for name, reference in zip(["lf","rf","lh","rh"], [.485,.985,.854,.354]):
        contact = moving[name+"_stance"] > .5
        planted.append(contact)
        lifts = np.flatnonzero(contact[:-1] & ~contact[1:])+1
        cycles = np.diff(turns[lifts])
        require(10 < len(lifts) < 14 and .38 < contact.mean() < .62, name+" uneven cadence")
        require(.91 < np.median(cycles) < 1.09 and cycles.min() > .63, name+" double step")
        lag = (turns[lifts]-reference+.5)%1-.5
        require(np.median(np.abs(lag)) < .069, name+" lost the filmed diagonal")
        report[name] = dict(lifts=len(lifts), support=round(float(contact.mean()),3),
                            median_phase_error=round(float(np.median(np.abs(lag))),4))
    support = np.sum(planted,axis=0)
    require((support == 2).mean() >= .68 and (support == 0).mean() < .01,
            "Pip lost the trot over the drifts")
    report["two_feet_pct"] = round(float((support == 2).mean()*100.),2)
    return report


def boots(folder, hz):
    trials = studies(folder, "impressions.csv", 6, 7, hz)
    peak = 0.
    maximum_gap = 0.
    totals = []
    for i, a in enumerate(trials):
        stamps = a["stamp"].astype(bool)
        planted = a["contact"].astype(bool)
        require(np.all(planted[stamps]) and np.all(a["in_snow"][stamps]), f"False print in cut {i}")
        require(np.ptp(a["depth"]) > .07, f"Drifts missing in cut {i}")
        require(np.all(a["gap"][:, :2] >= -.002), f"Boot below the surface in cut {i}")
        require(np.all(np.abs(a["gap"][:, 2:][planted[:, 2:]]) < .004), f"Paw detached in cut {i}")
        gap = a["gap"][:, :2].min(1)
        # During a sprint both boots can be off the ground.
        maximum_gap = max(maximum_gap, gap[a["speed"][:, 0] < 1.35].max())
        at = np.stack((a["x"], a["y"]), axis=-1)
        pace = length(np.diff(at[:, :2], axis=0))*hz
        peak = max(peak, pace.max())
        for part in range(6):
            marks = at[stamps[:, part], part]
            require(len(marks) and np.all(length(np.diff(marks, axis=0)) > (.245 if part < 2 else .03)),
                    f"Missing or repeated stamp in cut {i}, foot {part}")
        totals.append([int(stamps[:, :2].sum()), int(stamps[:, 2:].sum())])
        if i == 0:
            start = at[16*hz//30:25*hz//30, 1]
            drift = length(start-start[0]).max()
            low = a["gap"][:, :2] < .009
            landing = (pace/hz)*(low[1:] & low[:-1])
            stop = landing[165*hz//30:185*hz//30].sum(0).max()
            require(drift < .003 and stop < .032, "A load-bearing boot slid at a start or stop")
            require(np.all(stamps[:, :2].sum(0) == 6) and stamps[:, 2:].sum() in range(64, 83),
                    "Wrong cadence on the straight walk")
            walk = np.flatnonzero(stamps[:, :2].sum(1) & (a["speed"][:, 0] > 1.15))
            feet = stamps[walk, :2].argmax(1)
            spacing = length(np.diff(at[walk, feet], axis=0))
            require(len(walk) >= 7 and np.all(np.diff(feet) != 0) and
                    np.all((spacing > .56) & (spacing < .78)), "Stance lost the recorded stride")
    require(maximum_gap < .035, "Both feet lifted during an ordinary walk")
    require(peak < 11.4, "An interruption snapped the boot into a new pose")
    return dict(rate=hz, samples=sum(map(len, trials)), boot_and_paw_marks=totals, trot=trot(folder, hz),
                start_drift_mm=round(float(drift)*1000, 2),
                stop_travel_mm=round(float(stop)*1000, 2),
                peak_foot_speed_m_s=round(float(peak), 3),
                largest_walking_gap_mm=round(float(maximum_gap)*1000, 2))


def groom(folder, hz):
    trials = studies(folder, "paws.csv", 1, 4, hz)
    report = []
    for k, a in enumerate(trials):
        def point(name):
            return np.stack([a[name+"_"+axis] for axis in "xyz"], axis=-1)

        active = a["swat"] > .000001
        require(np.all(a["beat"][active] == 5) and active.sum() > .9*hz, "No washing gesture")
        require(not np.any(a["rf_stance"][active]) and a["beat_weight"][-1] == 0.,
                "Failed to lift or settle the washing paw")
        peak = length(np.diff(point("rf"), axis=0))[active[1:]].max()*hz
        require(peak < 2.24 and a["rf_height"][active].min() > -.002, "Paw snapped or sank")
        if k == 0:
            for limb in ("lf", "lh", "rh"):
                support = point(limb)[active]
                require(a[limb+"_stance"][active].all() and length(support-support[0]).max() < .0002,
                        f"{limb} slid while washing")
            # 'frontR' and 'nose' are both in Pip's local space. 'rf'
            # includes the character transform and is only used for slip.
            distance = length(point("frontR")-point("nose"))[active]
            brow = length(point("frontR")-point("brow"))[active]
            require(.021 < distance.min() < .052 and brow.min() > .094 and
                    .12 < a["rf_height"].max() < .174, "Wrong reach to the muzzle")
        report.append(round(float(peak), 3))
    return dict(rate=hz, samples=sum(map(len, trials)), paw_peak_m_s=report,
                closest_muzzle_mm=round(float(distance.min())*1000, 2))


if __name__ == "__main__":
    for name in sys.argv[1:]:
        path = Path(name)
        job = boots if path.name.startswith("understoryprints") else groom
        rate = int(path.name.removeprefix("understoryprints").removeprefix("understorywash"))
        result = job(path, rate)
        (path / "contacts.json").write_text(json.dumps(result, indent=2)+"\n")
        print(path.name, result)
