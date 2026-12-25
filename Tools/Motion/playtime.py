"""Verify Pip's balcony gestures, support contacts and interrupted swipes.

Run the same interactive sequence at 30, 60 and 120 Hz with -CastProbe.
The toe and visitor are measured in world space. The limb and face share
the moving rider frame. Do not differentiate one in the other frame.
"""
import argparse
import csv
import json
from pathlib import Path

import numpy as np


def length(v):
    return np.linalg.norm(v, axis=-1)


def closest(point, start, end):
    v = end - start
    t = np.sum((point - start) * v, axis=1) / np.maximum(np.sum(v * v, axis=1), 1e-12)
    return length(start + v * t.clip(0., 1.)[:, None] - point)


def verify(directory):
    output = directory / "playtime.json"
    output.unlink(missing_ok=True)
    hz = int(directory.name.removeprefix("quiet"))
    f, p = [np.genfromtxt(directory / name, names=True, delimiter=",")
            for name in ("flight.csv", "paws.csv")]
    with (directory / "takes.csv").open() as file:
        expected = sum(int(r["warmup"]) + int(r["frames"]) for r in csv.DictReader(file))
    if (hz not in (30, 60, 120) or len(f) != expected + 1 or len(f) != len(p)
            or not np.isfinite(p.view(float)).all()
            or not np.array_equal(p["tick"], f["frame"])
            or not np.array_equal(np.unique(f["take"][:-1]), np.arange(4))
            or f["take"][-1] != 4):
        raise ValueError("Incomplete playtime trace")

    def vec(part):
        return np.stack([p[part + "_" + d] for d in "xyz"], axis=-1)

    feet = ("lf", "rf", "lh", "rh")
    at = np.stack([vec(k) for k in feet], axis=1)
    support = np.stack([p[k + "_stance"] == 1 for k in feet], axis=1)
    paired = support[1:] & support[:-1] & (np.diff(f["take"]) == 0)[:, None]
    step = length(np.diff(at, axis=0))
    slip = 1000. * step[paired].max()
    # The initial turn to face Lark includes a short trot before
    # the first idle. Check anchored feet over the entire session.
    quiet = (f["take"] == 0) & (f["frame"] > hz)
    sequence = p["beat"][quiet].astype(int)
    if (sequence[np.r_[True, np.diff(sequence) != 0]].tolist() != [0, 1, 0, 4, 0, 3, 0]
            or np.any(support[quiet].sum(axis=1) < 3) or slip > .15):
        raise ValueError("Missing swipe, stretch or sniff, or a planted paw slid")
    reach = quiet & (p["beat"] == 1)
    tracked = np.ptp(p["yaw"][reach])
    height = p["rf_height"][reach].max()
    if (not 65. < tracked < 113. or not .19 < height < .317
            or np.max(p["shoulder_slide"][quiet]) > .021):
        raise ValueError("Unexpected head tracking, shoulder extension or paw lift")
    for k in (3, 4):
        beat = quiet & (p["beat"] == k)
        if (np.ptp(p["pitch"][beat]) < 8. or np.ptp(p["beat_frame"][beat]) < 119.
                or not support[beat].all()):
            raise ValueError("Missing performance or support in the stretch or sniff")

    trials = []
    for i, action in enumerate(("watch", "walk", "pet", "mount")):
        shot = f["take"] == i
        moving = shot & (p["swat"] > .000001)
        raised = np.flatnonzero(moving)
        if (len(raised) < hz * .45 or np.any(support[moving, 1])
                or not np.all(p["blue"][moving])):
            raise ValueError(f"Missing visitor or false contact during {action}")
        start, end = int(raised[0]), int(raised[-1])
        speed = step[start-1:end+1, 1].max() * hz
        change = np.abs(np.diff(p["beat_weight"][shot])).max() * hz
        visitor = shot & (p["blue"] > 0.)
        distance = length(vec("blue")[moving] - at[moving, 1]).min()
        up = p["rf_height"][moving]
        path = vec("blue")[visitor]
        fastest = length(np.diff(path, axis=0)).max() * hz
        if (speed > (2.91 if i else 1.34) or change > 8. or fastest > 5.
                or up.min() < -.001 or up.max() < .153 or p["beat_weight"][shot][-1] != 0.
                or (i == 0 and not .045 < distance < .098)):
            raise ValueError(f"Check path, ground, target or transition during {action}")
        gaps = {}
        for feature, margin in (("brow", .124), ("nose", .082)):
            joint = vec(feature)[moving]
            elbow, wrist, paw = [vec(key)[moving] for key in ("rf_elbow", "rf_wrist", "frontR")]
            gap = min(closest(joint, elbow, wrist).min(), closest(joint, wrist, paw).min())
            if gap < margin:
                raise ValueError(f"Foreleg crossed {feature} during {action}")
            gaps[feature + "_mm"] = round(float(gap * 1000), 2)
        trials.append(dict(action=action, near_mm=round(float(distance * 1000), 2),
                           tip_mps=round(float(speed), 3), **gaps))
    walking = f["take"] == 1
    if (np.ptp(f["x"][walking]) + np.ptp(f["y"][walking]) < .73
            or f["petting"][f["take"] == 2].max() < .98
            or p["boarding"][f["take"] == 3].max() < .99):
        raise ValueError("A gesture blocked player input")
    result = dict(samples=len(f), hz=hz, swing_deg=round(float(tracked), 2),
                  peak_lift_mm=round(float(height * 1000), 2),
                  support=int(support[quiet].sum(axis=1).min()),
                  planted_drift_mm=round(float(slip), 5), trials=trials)
    print(directory, result)
    output.write_text(json.dumps(result, indent=2) + "\n")
    return result


if __name__ == "__main__":
    args = argparse.ArgumentParser(description=__doc__)
    args.add_argument("directory", nargs="+", type=Path)
    for path in args.parse_args().directory:
        verify(path)
