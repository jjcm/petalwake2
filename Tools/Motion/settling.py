"""Regression checks for boot turns and a relaxed landing on uneven ground.

Run a falling study with -SoleProbe -FitProbe -WeaveProbe -CastProbe.
recovery.py measures the particle solve and the transfer of support.
Here the movie is sampled again after IK, using the real skinned soles,
gloves, sleeves, local terrain patches and the returning hat frame.
"""

import argparse
import json
from pathlib import Path
import sys

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "Cloth"))
from body import BIND, source, transforms
from footing import scan

FALL, RISE = 3, 4


def part(name):
    side = int(name.startswith("Right"))
    for i, tags in enumerate((("Hand",), ("Arm",), ("Foot", "Toe"))):
        if any(tag in name for tag in tags):
            return i * 2 + side
    return 6


def angle(rotation):
    trace = np.sum(rotation[1:] * rotation[:-1], axis=(-2, -1))
    return np.degrees(np.arccos(np.clip((trace - 1.) * .5, -1., 1.)))


def measure(folder):
    d = np.atleast_1d(np.genfromtxt(folder / "recovery.csv", delimiter=",", names=True))
    if not len(d) or not np.isfinite(d.view(np.float64)).all():
        raise ValueError("Missing or invalid roll data")
    matrix, rest, _, _, names, (j, w), _, _ = source(folder, BIND)
    frame = d["frame"].astype(int)
    take, mode = d["take"], d["travel"]
    seq = (take[1:] == take[:-1])
    if not np.all(np.diff(frame)[seq] == 1) or not np.all(np.diff(d["time"])[seq] > 0.):
        raise ValueError("Recovery has lost a frame")
    sheet = np.memmap(folder / "footing.bin", "<f4", "r").reshape(-1, 12 + 33 * 33)
    found = np.searchsorted(sheet[:, 0], frame)
    if np.max(found) >= len(sheet) or not np.array_equal(sheet[found, 0], frame):
        raise ValueError("Terrain survey does not cover every recovery frame")
    poses = matrix[frame - 1]
    root = sheet[found, 3:12].reshape(-1, 3, 3).astype(float)
    first = np.flatnonzero((mode[1:] == RISE) & (mode[:-1] == FALL) & seq)
    if len(first) != len(np.unique(take)) or len(np.unique(take[first])) != len(first):
        raise ValueError("One continuous fall and rise expected in each take")
    groups = np.array([part(k) for k in names], dtype=np.int32)[j[:, 0]]
    gaps, _ = scan(sheet[found[first]], rest, j, w, poses[first], groups,
                   np.zeros((len(first), 1, 3)), np.array([0]))
    gaps = gaps[:, :7]
    if not np.isfinite(gaps).all() or gaps.max() > 3.:
        raise ValueError("Missing skinned contact group")
    arms = np.minimum(gaps[:, :2], gaps[:, 2:4])
    boots = gaps[:, 4:6]
    outside = np.maximum(arms.max(1), boots.max(1))
    index = names.tolist().index
    shoes = poses[:, [index("LeftFoot"), index("RightFoot")], :3] @ root[:, None]
    soles = angle(shoes).max(1)
    # Compare the two body frames before applying the world rotation.
    # A somersault turns them together. A twist changes their relative
    # rotation, including when a shoulder catches on a small ledge.
    hips = poses[:, index("Hips"), :3]
    torso = poses[:, index("Spine2"), :3] @ hips.transpose(0, 2, 1)
    flex = np.degrees(np.arccos(np.clip((np.trace(torso, axis1=1, axis2=2) - 1.) * .5, -1., 1.)))
    cuts = np.memmap(folder / "cut.bin", "<f4", "r").reshape(-1, 390, 3)
    brim = transforms(cuts[frame-1, -3:].astype(float))
    head = poses[:, index("Head"), :3]
    tilted = brim[:, :3] @ head.transpose(0, 2, 1)
    hat = angle(tilted)
    home = (d["hat"][1:] < .3) & (d["hat"][:-1] < .3)
    duration = np.where(seq, np.diff(d["time"]), 1.)
    roll = seq & (mode[1:] == FALL) & (d["age"][1:] > .2)
    up = seq & (mode[1:] == RISE)

    def peak(value, mask):
        if not np.isfinite(value[mask]).all() or not mask.any():
            raise ValueError("Bad or empty phase in a landing")
        i = np.argmax(np.where(mask, value, -np.inf))
        return {"value": round(float(value[i]), 3), "frame": int(frame[i+1]), "take": int(take[i+1])}

    result = dict(
        trials=len(first), samples=len(frame), hz=round(1./np.median(duration[seq])),
        rest_max_mm=round(float(outside.max()*1000), 2),
        rest_min_mm=round(float(gaps[:, :6].min()*1000), 2),
        roll_boot_deg_per_s=peak(soles / duration, roll),
        rise_boot_deg_per_s=peak(soles / duration, up),
        boot_step_deg=peak(soles, roll | up),
        torso_deg=peak(flex[1:], roll),
        torso_step_deg=peak(angle(torso), roll),
        hat_final_step_deg=peak(hat, up & home),
        hat_final_deg_per_s=peak(hat / duration, up & home),
    )
    for key, label in zip("weak", ["hand", "elbow", "ankle", "knee"]):
        pos = np.stack([np.column_stack([d[f"{s}_{key}_{axis}"] for axis in "xyz"])
                        for s in ("l", "r")], axis=1)
        speed = np.linalg.norm(np.diff(pos, axis=0), axis=-1).max(1)/duration
        result["rise_"+label+"_mps"] = peak(speed, up)
    result["rest"] = [dict(take=int(take[f]), frame=int(frame[f]),
                          hands_mm=pair[:2].tolist(), sleeves_mm=pair[2:4].tolist(),
                          boots_mm=pair[4:6].tolist()) for f, pair in zip(first, np.round(gaps*1000, 1))]
    return result


def validate(result):
    errors = []
    if result["rest_max_mm"] > 110 or result["rest_min_mm"] < -10:
        errors.append("a boot or an arm failed to settle against the terrain")
    for key, limit in (("rise_boot_deg_per_s", 775), ("roll_boot_deg_per_s", 1350),
                       ("hat_final_deg_per_s", 750), ("rise_ankle_mps", 7.5),
                       ("rise_knee_mps", 6.), ("rise_hand_mps", 6.)):
        if result[key]["value"] > limit:
            errors.append(f"{key} at frame {result[key]['frame']} exceeded {limit}")
    return errors


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("studies", type=Path, nargs="+")
    parser.add_argument("--inspect", action="store_true")
    args = parser.parse_args()
    for study in args.studies:
        data = measure(study)
        errors = validate(data)
        data["violations"] = errors
        (study / "settling.json").write_text(json.dumps(data, indent=2, allow_nan=False) + "\n")
        print(study, "rest gap", data["rest_max_mm"], "mm,", data["trials"], "trials at", data["hz"], "Hz")
        print({k: v["value"] for k, v in data.items() if isinstance(v, dict)})
        if errors:
            if not args.inspect:
                raise ValueError(", ".join(errors))
            print(errors)
