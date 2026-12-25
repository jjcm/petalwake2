"""Compare actual in-game joint locations to the original H3/AnyMove solve.
Run a studio60 fixed-step study with -FitProbe, -WeaveProbe and -SoleProbe.
The cameras, bind, floor height and phase conventions are shared by the
two stages. No rigid alignment or horizontal scale fit is used.
"""

import argparse
import json
import sys
from pathlib import Path

import numpy as np
from bake import HERE, SIDES, Take
from scipy.interpolate import CubicSpline

sys.path.insert(0, str(HERE.parent / "Cloth"))
from body import BIND, source

JOINTS = {
    "UpLeg": "hip",
    "Leg": "knee",
    "Foot": "hpaw",
    "ToeBase": "htoe",
    "Arm": "shoulder",
    "ForeArm": "elbow",
    "Hand": "wrist",
    "HandMiddle3": "ftoe",
}


def measured(folder):
    d = np.genfromtxt(folder / "flight.csv", names=True, delimiter=",")
    floor = np.memmap(folder / "cut.bin", "<f4", "r").reshape(-1, 390, 3)[:, 369, 2]
    t, _, _, _, names, *_ = source(folder, BIND)
    joint = t[:, :, 3] + np.einsum("jc,tjca->tja", np.load(BIND)["rest"], t[:, :, :3])
    joint[:, :, 2] -= floor[:, None]
    if not len(joint) == len(d):
        raise ValueError("Missing measured frames")
    return d, dict(zip(names, joint.transpose(1, 0, 2))), t


def report(folder, before=False, detail=False):
    d, actual, _ = measured(folder)
    data = Take(HERE / "Records/lark/stroll.json")
    k = (d["take"] == 0) & (d["walk"] > (2.26 if before else 1.19))
    indices = np.flatnonzero(k)
    if len(indices) < 2 or np.any(np.diff(indices) > 1):
        raise ValueError("No continuous walk")
    a = d["gait"] / np.pi / 2
    start = int(np.ceil(a[indices[0]]))
    first = indices[np.argmin(abs(a[indices] - start))]
    count = round(2.0 / np.median(np.diff(a[indices])))
    keep = indices[(indices >= first) & (indices < first + count)]
    if len(keep) < 0.95 * 2 / np.median(np.diff(a[indices])):
        raise ValueError("Need two full strides at speed")
    at = 39.0 + 27.0 * (a[keep] - start)
    errs = {}
    for side, tag in SIDES:
        for name, key in JOINTS.items():
            expected = CubicSpline(np.arange(data.n), data.joints[key + tag])(at)
            errs[side + name] = (actual[side + name][keep] - expected) * 1000
    errs["Head"] = (
        actual["Head"][keep] - CubicSpline(np.arange(data.n), data.joints["head"])(at)
    ) * 1000
    speed = np.median(d["walk"][keep])
    duration = np.polyfit(a[keep], d["t"][keep], 1)[0]
    rate = round((len(keep) - 1) / (d["t"][keep[-1]] - d["t"][keep[0]]))
    table = {}
    # A floor offset and the motion of a planted foot shift the entire
    # skeleton. Report that movement explicitly, and measure articulation
    # relative to the same two hip pivots in addition to absolute error.
    anchor = (errs["LeftUpLeg"] + errs["RightUpLeg"]) * 0.5
    articulation = {}
    print(
        folder,
        "start",
        keep[0],
        "n",
        len(keep),
        "rate",
        rate,
        "stride",
        round(duration, 4),
        "speed",
        round(speed, 3),
    )
    print("Joint | mean mm | max mm | mean absolute X,Y,Z mm")
    groups = list(JOINTS.items()) + [("Head", "head")]
    for name, group in groups:
        e = (
            errs["Head"]
            if group == "head"
            else np.vstack([errs[s + name] for s, _ in SIDES])
        )
        delta = np.linalg.norm(e, axis=1)
        relative = e - (anchor if group == "head" else np.tile(anchor, (2, 1)))
        difference = np.linalg.norm(relative, axis=1)
        articulation[group] = {
            "mean": round(float(difference.mean()), 2),
            "p95": round(float(np.percentile(difference, 95)), 2),
            "maximum": round(float(difference.max()), 2),
        }
        table[group] = {
            "mean": round(float(delta.mean()), 2),
            "maximum": round(float(delta.max()), 2),
            "axes": np.round(abs(e).mean(0), 2).tolist(),
        }
        print(group, *table[group].values())
    if detail:
        for i, u in enumerate(at):
            if i % 3 == 0 and u < 67.0:
                print(
                    round(u, 1),
                    *[
                        " ".join(map(str, errs[k][i].round().astype(int)))
                        for k in (
                            "LeftUpLeg",
                            "LeftLeg",
                            "LeftFoot",
                            "LeftArm",
                            "LeftForeArm",
                            "LeftHand",
                        )
                    ],
                    sep=" | ",
                )
    summary = {
        "hz": rate,
        "stride_s": round(float(duration), 6),
        "step_m": round(float(speed * duration * 0.5), 4),
        "speed_m_s": float(speed),
        "sample_count": len(keep),
        "begin": int(keep[0]),
        "joint_error_mm": table,
        "hip_relative_error_mm": articulation,
    }
    (folder / "performance.json").write_text(json.dumps(summary, indent=2) + "\n")
    return summary


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path)
    parser.add_argument("--earlier", action="store_true")
    parser.add_argument("--detail", action="store_true")
    args = parser.parse_args()
    report(args.folder, args.earlier, args.detail)
