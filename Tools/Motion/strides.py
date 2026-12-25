"""Measure boot support and hip motion on the posed Unreal rig.

The sole has thirteen support marks. For adjacent frames, measure the
world XY displacement of the same physical mark if both clearances are
under 8 mm. Take the mark with the smallest maximum gap. Distinct marks
at heel strike and toe-off may otherwise resemble a 24 cm slip.
Support duration counts frames with any grounded mark. Requiring a pair
to count time would lose one frame per step plus heel-to-toe transfers,
underestimating support by about 0.8 seconds over 20 steps at 30 Hz.
Ground samples come from the runtime 10 cm grid in footing.bin.
"""

import argparse
import csv
import json
import re
import sys
from dataclasses import asdict
from pathlib import Path

import numpy as np

TOOLS = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(TOOLS))
sys.path.insert(0, str(TOOLS / "Cloth"))
from body import BIND, source
from studies import running_steps


def check(ok, message):
    if not ok:
        raise ValueError(message)


def load(folder, rate, *, millimetres=False):
    shots = running_steps(rate)
    with (folder / "takes.csv").open(newline="") as stream:
        actual = list(csv.DictReader(stream))
    check(len(actual) == len(shots), "Missing stride studies")
    count = []
    for row, shot in zip(actual, shots):
        for field, value in asdict(shot).items():
            # studies.write omits the two trailing camera fields when
            # every shot uses their zero defaults.
            if field not in row and field in ("omit", "fixed_heading"):
                check(value == 0, f"Missing {field} in strides")
                continue
            if isinstance(value, str):
                check(row[field] == value, "Unexpected control sequence")
            else:
                check(float(row[field]) == value, f"Unexpected {field} in strides")
        count.append(shot.frames + shot.warmup)
    trace = np.genfromtxt(folder / "flight.csv", delimiter=",", names=True)
    check(len(trace) == sum(count) + 1, "Missing frames")
    d = trace[:-1]  # Allow for Unreal's final drain tick.
    check(np.isfinite(d.view(np.float64)).all(), "Invalid stride telemetry")
    check(
        np.array_equal(d["take"], np.repeat(np.arange(len(count)), count)),
        "Cuts changed",
    )
    frames = np.arange(1, len(d) + 1)
    check(
        np.array_equal(d["frame"], frames)
        and np.max(abs(d["t"] - frames / rate)) < 0.0006,
        "Incorrect stride clock",
    )
    check((d["travel"] == 5).all(), "Unexpected departure")
    sheets = np.memmap(folder / "footing.bin", "<f4", "r").reshape(-1, 1101)[: len(d)]
    check(np.array_equal(sheets[:, 0], frames), "Missing local floor samples")
    axes = sheets[:, 3:12].reshape(-1, 3, 3)
    patch = sheets[:, 12:].reshape(-1, 33, 33)
    root = np.stack([d[c] for c in "xyz"], axis=1)
    previous_format = np.all(sheets[:, 1:3] == 0.0)
    if not (millimetres and previous_format):
        check(
            np.max(np.abs(sheets[:, 1:3] - root[:, :2])) < 0.0006,
            "Mismatched boot and gameplay origins",
        )
    if not millimetres:
        root[:, :2] = sheets[:, 1:3]

    transforms, _, _, _, names, _, _, _ = source(folder, BIND)
    rest = np.load(BIND)["rest"]
    check(len(transforms) == len(trace), "Incomplete pose file")

    def joint(name):
        index = list(names).index(name)
        pose = transforms[: len(d), index]
        return rest[index] @ pose[:, :3] + pose[:, 3], pose[:, :3]

    hip = np.einsum("ni,nij->nj", joint("Hips")[0], axes) + root
    header = (TOOLS.parent / "Source/Petalwake/Riding.h").read_text()
    sole = header.split("V Sole[] = ", 1)[1].split(";", 1)[0]
    marks = np.array(re.findall(r"-?\d*\.\d+", sole), dtype=float).reshape(13, 3)
    soles, clearance = [], []
    for side in ("Left", "Right"):
        ankle, orient = joint(side + "Foot")
        offset = (ankle[:, None] + marks @ orient) @ axes
        xy = offset[:, :, :2] * 10 + 16
        check(
            np.isfinite(offset).all() and np.max(abs(xy - 16)) < 16,
            "Boot outside floor patch",
        )
        i, j = xy.astype(int).transpose(2, 0, 1)
        u, v = (xy % 1).transpose(2, 0, 1)
        k = np.arange(len(d))[:, None]
        near = patch[k, i, j] * (1 - u) + patch[k, i + 1, j] * u
        far = patch[k, i, j + 1] * (1 - u) + patch[k, i + 1, j + 1] * u
        clearance.append(offset[:, :, 2] - near * (1 - v) - far * v)
        soles.append(offset + root[:, None])
    return d, root, hip, np.stack(soles, axis=1), np.stack(clearance, axis=1)


def measure(folder, rate, *, millimetres=False):
    d, root, hip, sole, gap = load(folder, rate, millimetres=millimetres)
    speed, take, time = d["walk"], d["take"], d["t"]
    same = take[1:] == take[:-1]
    grounded = gap.min(axis=2) < 0.008
    high = np.maximum(gap[1:], gap[:-1])
    contact = high.min(axis=2) < 0.008
    step = np.linalg.norm(np.diff(sole[..., :2], axis=0), axis=3)
    slip = np.take_along_axis(step, high.argmin(axis=2, keepdims=True), axis=2)[:, :, 0]
    drift = np.linalg.norm(np.diff((hip - root)[:, :2], axis=0), axis=1) * rate
    heave = np.abs(np.diff((hip - root)[:, 2])) * rate
    flight = gap.min(axis=(1, 2)) > 0.015

    def stats(use):
        section = use[1:] & use[:-1] & same
        movement = slip[section[:, None] & contact]
        check(len(movement) > 0, "No sole contacts")
        velocity = movement * rate
        land = grounded[1:] & ~grounded[:-1] & section[:, None]
        single = (
            grounded[1:-1]
            & ~grounded[2:]
            & ~grounded[:-2]
            & (section[1:] & section[:-1])[:, None]
        )
        return {
            "duration_s": round(float(section.sum()) / rate, 3),
            "support_s": round(float(grounded[use].sum()) / rate, 3),
            "same_mark_s": round(len(movement) / rate, 3),
            "contacts": land.sum(axis=0).tolist(),
            "single_frame_contacts": int(single.sum()),
            "both_up": round(float(flight[use].mean()), 3),
            "slip_m": round(float(movement.sum()), 4),
            "median_m_s": round(float(np.median(velocity)), 4),
            "p95_m_s": round(float(np.percentile(velocity, 95)), 4),
            "max_m_s": round(float(velocity.max()), 4),
            "hip_p95_m_s": round(float(np.percentile(drift[section], 95)), 4),
            "peak_vertical_m_s": round(float(heave[section].max()), 4),
        }

    steady = speed >= 4.45
    return {
        "hz": rate,
        "samples": len(d),
        "takes": int(take.max()) + 1,
        "downhill": stats((take == 1) & steady),
        "uphill": stats((take == 8) & steady),
        "start": stats((take == 0) & (time < 0.57)),
        "stop": stats((take == 0) & (time >= 1.55)),
        "pace_changes": stats(take == 2),
        "cornering": stats(take == 3),
        "step_finishes": stats((take >= 4) & (take <= 7) & (speed < 4.45)),
        "interruptions": stats(take >= 9),
    }


def verify(report):
    for name in ("downhill", "uphill"):
        run = report[name]
        check(run["duration_s"] > 5.5, f"{name} never reached a steady pace")
        check(0.25 < run["both_up"] < 0.63, f"{name} lost the aerial phase or a step")
        check(run["contacts"] == [10, 10], f"{name} changed step count on one side")
        check(not run["single_frame_contacts"], f"{name} tapping without planting")
        check(2.1 < run["support_s"] < 3.1, f"{name} changed stance duration")
        check(
            run["same_mark_s"] > run["support_s"] * 0.6,
            f"{name} too few consistent boot contacts to judge sliding",
        )
        check(
            run["median_m_s"] < 0.12 and run["p95_m_s"] < 0.43,
            f"{name} slipping in stance",
        )
        check(run["slip_m"] < 0.44, f"{name} accumulating ground slip")
        check(run["hip_p95_m_s"] < 0.48, f"{name} foot lock displaced the waist")
        check(
            run["peak_vertical_m_s"] < 4.8, f"{name} sudden change of height at toe-off"
        )
    for name in ("start", "stop"):
        check(report[name]["slip_m"] < 0.12, f"Ground slip during {name}")
    check(report["stop"]["support_s"] > 0.78, "Missing last step")
    check(report["cornering"]["slip_m"] < 0.82, "Lost a planted boot on a bend")
    check(report["pace_changes"]["slip_m"] < 1.6, "Unstable change of gait")
    check(report["step_finishes"]["p95_m_s"] < 0.91, "Skating during interrupted steps")
    check(report["interruptions"]["p95_m_s"] < 1.9, "Unstable pivot or restart")


def compare(previous, current, rate):
    """Use identical world precision even if the older probe omitted XY."""
    a, b = (measure(f, rate, millimetres=True) for f in (previous, current))
    traces = [
        np.genfromtxt(f / "flight.csv", delimiter=",", names=True)
        for f in (previous, current)
    ]
    result = {"hz": rate, "origin_precision_mm": 1}
    for take, label in ((1, "downhill"), (8, "uphill")):
        paths = [
            np.stack([d[c] for c in ("t", "x", "y", "z", "walk")], axis=1)[
                (d["take"] == take) & (d["walk"] >= 4.45)
            ]
            for d in traces
        ]
        check(np.array_equal(*paths), f"{label} tests followed different paths")
        length = np.linalg.norm(np.diff(paths[0][:, 1:3], axis=0), axis=1).sum()
        result[label] = {"horizontal_m": round(float(length), 3)}
        for build, sample in (("previous", a[label]), ("current", b[label])):
            result[label][build] = {
                "duration_s": sample["duration_s"],
                "same_mark_s": sample["same_mark_s"],
                "slip_m": sample["slip_m"],
                "mean_slip_m_s": round(sample["slip_m"] / sample["same_mark_s"], 4),
            }
    return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path)
    parser.add_argument("rate", type=int, choices=(30, 60, 120, 240))
    parser.add_argument(
        "--previous", type=Path, help="compare to the same takes from an earlier build"
    )
    args = parser.parse_args()
    result = measure(args.folder, args.rate)
    print(json.dumps(result, indent=2))
    verify(result)
    (args.folder / "strides.json").write_text(json.dumps(result, indent=2) + "\n")
    if args.previous:
        paired = compare(args.previous, args.folder, args.rate)
        print(json.dumps(paired, indent=2))
        (args.folder / "paired_strides.json").write_text(
            json.dumps(paired, indent=2) + "\n"
        )
