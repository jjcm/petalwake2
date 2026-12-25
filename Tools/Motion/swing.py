"""Locate visually suspect leg poses between impact and recovery.

Diagnostic, not a pass/fail test. A raised ankle or an inward knee alone
can be a good pose. Compare the actual bend plane to the direction of
the toes and to the rotation of the hips. Print candidates for replay
with landing_pose.py or save individual samples with --csv.
"""

import argparse
import csv
from pathlib import Path

import numpy as np
from settling import BIND, source


def unit(v):
    return v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1.0e-7)


def dot(a, b):
    return np.sum(a * b, axis=-1)


def sample(folder):
    t, _, _, _, names, *_ = source(folder, BIND)
    rest = np.load(BIND)["rest"]
    table = np.genfromtxt(folder / "recovery.csv", delimiter=",", names=True)
    if not len(table):
        return
    row = table["frame"].astype(int) - 1
    if np.any(np.diff(row) <= 0) or row[-1] >= len(t):
        raise ValueError("Missing or unordered pose samples")
    index = {label: k for k, label in enumerate(names)}

    def joint(name):
        j = index[name]
        return np.einsum("i,tik->tk", rest[j], t[row, j, :3]) + t[row, j, 3]

    def local(direction):
        return np.einsum("ti,tji->tj", direction, t[row, 0, :3])

    for prefix, direction in [("Left", -1), ("Right", 1)]:
        hip, knee, ankle, toe = [
            joint(prefix + part) for part in ("UpLeg", "Leg", "Foot", "ToeBase")
        ]
        thigh = knee - hip
        calf = unit(ankle - knee)
        foot = unit(toe - ankle)
        bend = unit(thigh - dot(thigh, calf)[:, None] * calf)
        theta = np.degrees(np.arccos(np.clip(dot(unit(thigh), calf), -1.0, 1.0)))
        toe_dot = dot(bend, foot)
        leg = local(thigh)
        foot_at = local(ankle - hip)
        turn = table["travel"]
        # Large delayed projection errors can fold one leg underneath
        # the other if the pelvis outruns a free ankle after the rebound.
        error = (
            table[prefix[0].lower() + "_raw_ankle"] - table[prefix[0].lower() + "_boot"]
        )
        for i, frame in enumerate(row):
            yield {
                "take": int(table["take"][i]),
                "frame": int(frame + 1),
                "mode": int(turn[i]),
                "age": round(float(table["age"][i]), 4),
                "side": prefix[0],
                "flex": round(float(theta[i]), 2),
                "toe_dot": round(float(toe_dot[i]), 3),
                "knee_out": round(float(leg[i, 1] * direction), 3),
                "knee_forward": round(float(leg[i, 0]), 3),
                "ankle_out": round(float(foot_at[i, 1] * direction), 3),
                "ankle_up": round(float(foot_at[i, 2]), 3),
                "lag": round(float(error[i]), 3),
                "speed": round(float(table["speed_rms"][i]), 3),
            }


def cases(data):
    # Sort and group by the worst frame per approach so very long falls
    # do not displace other examples. Units are degrees and metres.
    for name, measure in [
        ("retroflex", lambda s: -s["toe_dot"] * min(s["flex"] / 90.0, 1.0)),
        ("fold", lambda s: s["flex"]),
        ("adduction", lambda s: -s["knee_out"]),
        ("crossing", lambda s: -s["ankle_out"]),
        ("extension", lambda s: -s["knee_forward"]),
        ("clearance_delta", lambda s: abs(s["lag"])),
    ]:
        worst = {}
        for row in data:
            key = row["take"]
            if key not in worst or measure(row) > measure(worst[key]):
                worst[key] = row
        yield name, sorted(worst.values(), key=measure, reverse=True), measure


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("folder", type=Path)
    p.add_argument("--csv", type=Path)
    p.add_argument("--show", type=int, default=6)
    p.add_argument("--mode", choices=("tumble", "rise"))
    args = p.parse_args()
    data = []
    folders = sorted(args.folder.glob("crossfall30-*")) or [args.folder]
    for directory in folders:
        if not (directory / "recovery.csv").is_file():
            raise ValueError("No verified trace in " + str(directory))
        base = (
            120 * int(directory.name.split("-")[-1])
            if directory.name.startswith("crossfall30-")
            else 0
        )
        for row in sample(directory):
            if args.mode and row["mode"] != (3 if args.mode == "tumble" else 4):
                continue
            row["take"] += base
            data.append(row)
    if not data:
        raise ValueError("Empty pose study")
    if args.csv:
        with args.csv.open("w", newline="") as f:
            writer = csv.DictWriter(f, fieldnames=data[0].keys())
            writer.writeheader()
            writer.writerows(data)
    for label, order, measure in cases(data):
        print(
            label,
            " ".join(
                f"{r['take']}{r['side']}@{r['frame']} {measure(r):.3f}"
                for r in order[: args.show]
            ),
        )


if __name__ == "__main__":
    main()
