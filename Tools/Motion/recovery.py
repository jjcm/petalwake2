"""Measure the final rig and hat across real falls, including sloped landings.

Use -CastProbe for a rendered landingfields study. With -SimOnly, add
-WeaveProbe and -FitProbe to keep the actual hat and gloves in the solve.
These checks use the character's posed joints and the sole samples in
world space. The simulation's contact flags alone cannot tell us whether
the skin on the animated character actually reaches the floor.
"""

import argparse
import json
from pathlib import Path

import numpy as np

FALL, RISE = 3, 4


def longest(mask):
    edges = np.flatnonzero(np.diff(np.r_[False, mask, False]))
    return max([0, *(edges[1::2] - edges[::2])])


def metrics(d):
    roll = d[d["travel"] == FALL]
    up = d[d["travel"] == RISE]
    if len(roll) == 0 or len(up) == 0 or not np.all(np.diff(d["frame"]) == 1):
        raise ValueError("Incomplete roll and recovery")
    if np.any(np.diff(d["travel"]) < 0):
        raise ValueError("Multiple events in a single trial")
    dt = float(np.median(np.diff(d["time"])))
    # Probe distances from the same centres and radii used by the
    # dynamics, except the boots, which have a measured contact patch.
    palm = np.minimum(up["l_wrist"], up["r_wrist"]) - 0.072
    boot = np.minimum(up["l_boot"], up["r_boot"])
    knee = np.minimum(up["l_knee"], up["r_knee"]) - 0.137
    elbow = np.minimum(up["l_elbow"], up["r_elbow"]) - 0.089
    support = np.minimum.reduce([palm, boot, knee, elbow, up["hip"] - 0.182])
    # The recovery may begin on either side with a planted shoulder.
    support = np.minimum(support, up["shoulder"] - 0.143)
    balance = up["age"] >= up["match"]
    if not np.any(balance):
        raise ValueError("Recovery interrupted before push-off")
    resting = (d["hat"] > 0.999) & (d["rest"] > 0.01) & (d["hat_gap"] < 0.018)
    ranges = {k: np.ptp(roll[k]) for k in ["l_arm_angle", "r_arm_angle", "l_leg_angle", "r_leg_angle"]}
    # Include the boundary frame, where a change of reference frame
    # used to produce a visible jump.
    hips = np.r_[roll["hip"][-1], up["hip"]]
    head = np.r_[roll["head"][-1], up["head"]]
    hat_pos = np.column_stack([d["hat_" + k] for k in "xyz"])
    hat_speed = np.linalg.norm(np.diff(hat_pos, axis=0), axis=-1) / dt
    settled = resting[:-1] & resting[1:]
    high = np.argmax(support)
    return {
        "take": int(up["take"][0]),
        "entry": ("knee" if up["kneel"][0] else "side")
        + ("_R" if up["mirrored"][0] else "_L")
        + str(int(up["first"][0])),
        "frame": int(up["frame"][0]),
        "roll_s": round(len(roll) * dt, 3),
        "duration_s": round(float(up["duration"][0]), 3),
        "finished": bool(up["age"][-1] + dt * 1.2 >= up["duration"][-1]),
        "arm_and_leg_range_deg": [round(float(v), 1) for v in ranges.values()],
        "peak_unloaded_mm": round(float(support[high] * 1000), 1),
        "at_frame": int(up["frame"][high]),
        "unloaded_s": round(float(longest(support > 0.055) * dt), 4),
        "unloaded_after_catch_s": round(float(longest((support > 0.055) & balance) * dt), 4),
        "boot_min_mm": round(float(min(d["l_boot"].min(), d["r_boot"].min()) * 1000), 1),
        "palm_min_mm": round(float(palm.min() * 1000), 1),
        "knees_min_mm": round(float(knee.min() * 1000), 1),
        "palm_contact_s": round(float(np.count_nonzero(palm < 0.05) * dt), 3),
        "boot_contact_s": round(float(np.count_nonzero(boot < 0.025) * dt), 3),
        "hip_start_m": round(float(hips[0]), 3),
        "hip_end_m": round(float(hips[-1]), 3),
        "peak_hip_speed_mps": round(float(np.max(abs(np.diff(hips))) / dt), 2),
        "peak_head_speed_mps": round(float(np.max(abs(np.diff(head))) / dt), 2),
        "hat_bounces": int(d["skips"].max()),
        "hat_rest_s": round(float(longest(resting) * dt), 3),
        "hat_rest_speed_mps": round(float(hat_speed[settled].max(initial=0)), 3),
        "hat_returned": bool(up["hat"][-1] < 0.01),
    }


def assess(folder):
    rows = np.atleast_1d(np.genfromtxt(folder / "recovery.csv", delimiter=",", names=True))
    if not np.isfinite(rows.view(np.float64)).all():
        raise ValueError("Non-finite recovery pose")
    if len(rows) and not any(np.any(rows["hat_" + k]) for k in "xyz"):
        raise ValueError("Hat trajectory missing. Use -WeaveProbe -FitProbe with -SimOnly.")
    trials = [metrics(rows[rows["take"] == k]) for k in np.unique(rows["take"])]
    if not trials:
        raise ValueError("No falls in study")
    return trials


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folders", nargs="+", type=Path)
    parser.add_argument("--inspect", action="store_true")
    args = parser.parse_args()
    for folder in args.folders:
        rows = assess(folder)
        (folder / "recovery.json").write_text(json.dumps(rows, indent=2) + "\n")
        print(folder, len(rows), "recoveries", sorted({x["entry"] for x in rows}))
        for key in (
            "unloaded_s",
            "unloaded_after_catch_s",
            "peak_unloaded_mm",
            "boot_min_mm",
            "palm_min_mm",
            "palm_contact_s",
            "boot_contact_s",
            "peak_hip_speed_mps",
            "peak_head_speed_mps",
            "hat_rest_s",
            "hat_rest_speed_mps",
        ):
            pairs = [(r[key], r["take"]) for r in rows]
            print(key, min(pairs), max(pairs))
        broken = [
            r["take"]
            for r in rows
            if not (
                r["finished"]
                and r["hat_returned"]
                and r["hat_rest_s"] > 0.15
                and r["unloaded_after_catch_s"] < 0.09
                and r["boot_min_mm"] > -10
                and r["hip_end_m"] > 0.71
                and r["hip_start_m"] < 0.5
                and min(r["arm_and_leg_range_deg"]) > 12
            )
        ]
        if broken and not args.inspect:
            raise ValueError("Check terrain contact, joint flex or hat on trials " + str(broken))
