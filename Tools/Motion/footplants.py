"""Test Pip's four world-space contacts and airborne arcs.

The near-floor test also works on old captures where no stance state
was exported. The stricter support test uses the world pose, not IK
residuals. A stationary contact is only meaningful if we also see
alternating steps, grounded legs and limited shoulder compensation.
"""

import argparse
import json
from pathlib import Path

import numpy as np
from banking import read

FEET = ("lf", "rf", "lh", "rh")


def summary(folder):
    data, trial = read(folder)
    if not np.array_equal(np.unique(trial["take"]), np.arange(7)):
        raise ValueError("Run pawsteps at the selected rate with -CastProbe")
    if not np.isfinite(data.view(np.float64)).all():
        raise ValueError("Invalid paw pose")
    grounded = (data["hop"] >= 1.0) & (data["boarding"] < 0.001)
    both = grounded[1:] & grounded[:-1] & (np.diff(trial["take"]) == 0)
    dt = float(np.median(np.diff(data["time"])))
    hz = round(1.0 / dt)

    def col(name):
        return np.column_stack([data[foot + "_" + name] for foot in FEET])

    points = np.stack([col(key) for key in "xyz"], axis=-1)
    z = col("height") * 1e3
    planted = col("stance") > 0.5
    supported = planted[1:] & planted[:-1] & both[:, None]
    near = (z[1:] < 11) & (z[:-1] < 11) & both[:, None]
    delta = np.linalg.norm(np.diff(points, axis=0), axis=-1) * 1000
    horizontal = np.linalg.norm(np.diff(points[:, :, :2], axis=0), axis=-1) * 1000
    changes = (planted[1:] & ~planted[:-1]) & both[:, None]
    count = planted.sum(axis=-1)
    state = grounded & (data["scurry"] < 0.78)
    stable = grounded & (data["scurry"] < 0.12)
    speed = (
        np.linalg.norm(
            np.diff(np.stack([trial[k] for k in ("cat_x", "cat_y")], axis=-1), axis=0),
            axis=-1,
        )
        * hz
    )
    calm = state[1:] & state[:-1] & both & (speed < 1.2)
    # Keep each take separate. A teleport at a cut is not a paw jump.
    result = {}
    for take in range(7):
        mask = (trial["take"] == take) & grounded
        test = near & mask[1:, None]
        result[str(take)] = {
            "floor_ticks": int(mask.sum()),
            "near_floor_pairs": int(test.sum()),
            "near_floor_motion_mm": np.round(
                np.percentile(horizontal[test], [50, 90, 100]), 3
            ).tolist()
            if test.any()
            else [],
            "near_floor_total_m": round(float(horizontal[test].sum() * 0.001), 4),
            "touchdowns": (changes & mask[1:, None]).sum(0).tolist(),
        }
    return {
        "samples": len(data),
        "hz": hz,
        "floor_ticks": int(grounded.sum()),
        "locked_pairs": int(supported.sum()),
        "contacts_per_foot": planted.sum(0).tolist(),
        "touchdowns": changes.sum(0).tolist(),
        "standing_mean": round(float(count[stable].mean()), 3),
        "quiet_no_support_pct": round(float(100 * (count[1:][calm] == 0).mean()), 3),
        "ground_step_mm": round(float(delta[supported].max(initial=0.0)), 5),
        "contact_offset_mm": np.round(
            np.percentile(z[planted], [0, 50, 100]), 3
        ).tolist()
        if planted.any()
        else [],
        "near_floor_motion_mm": np.round(
            np.percentile(horizontal[near], [50, 90, 100]), 3
        ).tolist(),
        "near_floor_total_m": round(float(horizontal[near].sum() * 0.001), 4),
        "full_pad_mm": round(float(data["pad_drift"].max() * 1000), 3),
        "min_height_mm": round(float(z[grounded].min()), 3),
        "peak_height_mm": np.round(z[grounded].max(0), 2).tolist(),
        "shoulder_mm": round(float(data["shoulder_slide"].max() * 1000), 3),
        "trials": result,
    }


def validate(report):
    if not (
        min(report["contacts_per_foot"]) > 0.23 * report["floor_ticks"]
        and min(report["touchdowns"]) >= 8
        and report["standing_mean"] > 2.4
        and report["locked_pairs"] > report["floor_ticks"]
        and report["quiet_no_support_pct"] < 3
        and report["ground_step_mm"] < 0.1
        and report["near_floor_motion_mm"][1] < 1.0
        and report["full_pad_mm"] < 1
        and report["shoulder_mm"] < 22
        and report["min_height_mm"] > -0.5
        and min(report["peak_height_mm"]) >= 20
    ):
        raise ValueError("Check paw support, joint stretch and slide")


if __name__ == "__main__":
    args = argparse.ArgumentParser(description=__doc__)
    args.add_argument("folders", type=Path, nargs="+")
    args.add_argument("--baseline", action="store_true")
    options = args.parse_args()
    for path in options.folders:
        report = summary(path)
        print(json.dumps({k: v for k, v in report.items() if k != "trials"}))
        (path / "footplants.json").write_text(json.dumps(report, indent=2) + "\n")
        if not options.baseline:
            validate(report)
