"""Measure the actuated fingertips in wrist space from Unreal -FingerProbe.

'players' covers all seven neighbours. The standalone studio walk uses
-SimOnly and records only Lark. Pass --bind to verify wrist/knuckle offsets
and lengths against an independent FBX export from Tools/Cloth/bind.py.
"""

import argparse
import json
from pathlib import Path

import numpy as np

CAST = ("Lark", "Briony", "Anja", "Oren", "Nils", "Rosa", "Kit", "Tilda")
DIGITS = ("Thumb", "Index", "Middle", "Ring", "Pinky")
SIDES = ("Left", "Right")


def landmarks(bind):
    with np.load(bind) as data:
        rest = dict(zip(data["labels"], data["rest"], strict=True))
    return (
        np.stack(
            [
                [
                    [
                        rest[side + "Hand" + digit + str(j)] - rest[side + "Hand"]
                        for j in range(1, 5)
                    ]
                    for digit in DIGITS
                ]
                for side in SIDES
            ]
        )
        * 1000.0
    )


def lengths(points):
    return np.linalg.norm(np.diff(points, axis=-2), axis=-1)


def sample(folder):
    d = np.genfromtxt(folder / "flight.csv", names=True, delimiter=",")
    xyz = (
        np.fromfile(folder / "fingers.bin", dtype="<f4")
        .astype("f8")
        .reshape(-1, 8, 2, 5, 4, 3)
        * 1000.0
    )
    if not np.isfinite(xyz).all() or len(d) != len(xyz):
        raise ValueError("Invalid hand timing or pose")
    return d, xyz


def evaluate(folder, all_players=False, binds=None, control=None):
    d, xyz = sample(folder)
    summary = {}
    walking = folder.name.startswith("studio")
    control_data = None
    if control:
        first, control_data = sample(control)
        for key in ("take", "t", "gait", "walk"):
            if not np.array_equal(first[key], d[key]):
                raise ValueError("The two studies are out of phase")
    for j, role in enumerate(CAST):
        if j and not all_players:
            continue
        if j:
            mask = d["speaker"] == j - 1
        elif walking:
            mask = (d["take"] == 0) & (d["walk"] > 1.187)
        else:
            mask = np.ones(len(xyz), dtype=bool)
        if not mask.any():
            raise ValueError(f"No performance for {role}")
        p = xyz[mask, j]
        links = lengths(p)
        if links.min() < 2.0 or links.max() > 65.0:
            raise ValueError(
                f"{role} missing or implausible digit link {links.min()}..{links.max()}"
            )
        distortion = np.max(np.ptp(links, axis=0))
        if distortion > 0.02:
            raise ValueError(f"{role} digit stretching by {distortion} mm")
        thumb = p[:, :, :, 0]
        tips = p[:, :, :, -1]
        path = np.linalg.norm(np.ptp(tips, axis=0), axis=-1)
        # A wrist-only rotation is constant in these coordinates.
        if np.min(path) < 1.0:
            raise ValueError(f"{role} unarticulated fingers {path}")
        row = {
            "samples": len(p),
            "max_length_drift_mm": round(float(distortion), 5),
            "tip_range_mm": {
                s: dict(zip(DIGITS, path[i].round(2).tolist(), strict=True))
                for i, s in enumerate(SIDES)
            },
        }
        if binds and (binds / (role + "Bind.npz")).exists():
            r = landmarks(binds / (role + "Bind.npz"))
            diff = max(
                abs(links - lengths(r)).max(),
                np.linalg.norm(thumb - r[:, :, 0], axis=-1).max(),
            )
            row["bind_deviation_mm"] = round(float(diff), 5)
            if diff > 0.35:
                raise ValueError(f"{role} differs from the fitted mesh by {diff} mm")
        if control is not None:
            delta = np.linalg.norm(control_data[mask, j, :, :, -1] - tips, axis=-1)
            row["measured_vs_animated"] = {
                "frames_over_half_mm": int((delta.max((1, 2)) > 0.5).sum()),
                "max_mm": round(float(delta.max()), 2),
            }
        summary[role] = row
        print(
            role,
            len(p),
            "tip range mm",
            path.min().round(1),
            path.max().round(1),
            "bind",
            row.get("bind_deviation_mm", "-"),
            row.get("measured_vs_animated", ""),
        )
    (folder / "fingers.json").write_text(json.dumps(summary, indent=2) + "\n")
    return summary


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path)
    parser.add_argument("--cast", action="store_true")
    parser.add_argument("--bind", type=Path)
    parser.add_argument("--control", type=Path)
    args = parser.parse_args()
    evaluate(args.folder, args.cast, args.bind, args.control)
