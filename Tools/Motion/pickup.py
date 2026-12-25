"""Exercise recoveries from both ends of a loose broom on three hillsides.

Test the actual animated geometry. The broom_x,y,z telemetry is its physical
centre, before the rendered swing around Lark's boots. shaft.bin contains
that swing in rider coordinates. footing.bin records her frame on the hill.
"""

import argparse
import csv
import json
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from studies import PICKUPS, pickups

if __package__:
    from . import contact
else:
    import contact


def require(ok, message):
    if not ok:
        raise ValueError(message)


def ease(low, high, t):
    x = np.clip((t - low) / (high - low), 0, 1)
    return x * x * (3 - 2 * x)


def world_swing(folder, data):
    # The horizontal origin and rotation come from the real sole survey.
    # Recover the vertical transfer to the seat using Doorstep::frame.
    keep = np.flatnonzero(data["travel"] != 0)
    frame = np.fromfile(folder / "footing.bin", "<f4").reshape(-1, 1101)
    require(np.array_equal(frame[:, 0], keep + 1), "Missing ground poses")
    rotation = frame[:, 3:12].reshape(-1, 3, 3).transpose(0, 2, 1).astype(float)
    shaft = np.fromfile(folder / "shaft.bin", "<f4").reshape(-1, 3, 3)
    require(len(shaft) == len(data) and np.isfinite(shaft).all(), "Missing shaft poses")
    offset, x, z = shaft[keep].transpose(1, 0, 2)
    axes = rotation @ np.stack([x, np.cross(z, x), z], axis=2)
    require(np.allclose(axes @ axes.transpose(0, 2, 1), np.eye(3), atol=1e-5), "Skewed shaft")
    r = data[keep].view(np.recarray)
    t = r.phase
    height = r.z + (r.broom_z - r.z) * ease(0.433, 0.567, t)
    height += 0.206 * ease(0.121, 0.317, t) * ease(0.562, 0.385, t)
    centre = np.column_stack((frame[:, 1:3], np.where(r.travel == 6, height, r.z)))
    seat = centre + np.einsum("nij,nj->ni", rotation, offset)
    return r, seat, axes


def companion(folder, data):
    cat = contact.load(folder, "paws")
    require(np.array_equal(cat["tick"], data["frame"]), "Missing companion samples")
    points = np.stack([np.stack([cat[f"{k}_{a}"] for a in "xyz"], axis=1) for k in contact.PARTS], axis=1)
    radii = np.array(list(contact.PARTS.values()))
    report = contact.broom_checks(cat, points, radii)
    # Turn and lift can carry the pad past Pip between frame boundaries.
    # Subdivide the measured relative motion as in the takeoff test.
    local = contact.broom_frame(cat, points)
    i = np.flatnonzero(data["travel"] == 6)
    t = np.arange(1, 17) / 16
    index = np.repeat(i - 1, len(t))
    weight = np.tile(t, len(i))
    centres = local[index] + (local[index + 1] - local[index]) * weight[:, None, None]
    board = cat["boarding"]
    support = board[index] + (board[index + 1] - board[index]) * weight
    between = contact.clearance_report(centres, support, index + weight + 1, radii)
    report.update({"sweep_" + k: v for k, v in between.items()})
    ids = np.arange(len(data))
    for name, count, rows, cols in (("seams", 1, 23, 81), ("silk", 2, 45, 7)):
        cloth = np.memmap(folder / (name + ".bin"), "<f4", "r").reshape(-1, count * rows * cols, 3)
        require(len(cloth) == len(data), "Missing " + name)
        gap = contact.clearances(cloth, contact.faces(count, rows, cols), points, radii, ids)
        i, j = np.unravel_index(np.argmin(gap), gap.shape)
        require(np.isfinite(gap).all(), "Invalid contact data")
        report[name] = {
            "inside_volume": int((gap.min(1) < 1).sum()),
            "closest_frame": int(i + 1),
            "closest_part": list(contact.PARTS)[j],
            "minimum_ratio": round(float(gap[i, j]), 4),
        }
    return report


def assess(folder, rate):
    data = contact.load(folder, "flight")
    with (folder / "takes.csv").open(newline="") as stream:
        script = list(csv.DictReader(stream))
    shots = pickups(rate)
    require(len(script) == len(shots) == len(PICKUPS), "Incomplete approach coverage")
    require(np.array_equal(data["frame"], np.arange(1, len(data) + 1)), "Missing frames")
    expected = [s.frames + s.warmup for s in shots]
    require(
        np.array_equal(data["take"][:-1], np.repeat(np.arange(len(shots)), expected)), "Frame count mismatch"
    )
    rows, seat, axes = world_swing(folder, data)
    brush = seat + axes @ [-2.082, 0, -0.107]
    handle = seat + axes @ [1.36, 0, 0.193]
    results = []
    passed = []
    for j, (case, shot) in enumerate(zip(script, shots)):
        require(case["inputs"] == shot.inputs, f"Changed approach {j}")
        take = data[:-1][data["take"][:-1] == j].view(np.recarray)
        transitions = take.travel[np.r_[True, np.diff(take.travel) != 0]]
        require(transitions.tolist() == [0, 1, 3, 4, 5, 6, 0], f"Incomplete recovery {j}")
        walk = take[take.travel == 5]
        ride = take[take.travel == 6]
        require(
            take.spills[-1] == take.mounts[-1] == take.dismounts[-1] == 1
            and np.max(take.arrival) == 4
            and np.all(ride.boarding == 2),
            f"Wrong mount {j}",
        )
        require(
            walk[0].broom_gap > 3
            and walk[-1].broom_gap < 2.22
            and walk.separate.all()
            and not walk.aboard.any()
            and take.aboard[-1],
            f"Missing walk or passenger {j}",
        )
        idx = np.flatnonzero((rows["take"] == j) & (rows.travel == 6))
        delta = axes[idx] - axes[idx - 1]
        angle = np.degrees(np.arccos(np.clip(1 - np.sum(delta * delta, axis=(1, 2)) / 4, -1, 1)))
        start = idx[0] - 1
        end = idx[-1]
        side = (seat[start] - [rows.x[start], rows.y[start], rows.z[start]]) @ axes[start, :, 0]
        passed.append(side)
        turn = np.degrees(np.arccos(np.clip(axes[start, :, 0] @ axes[end, :, 0], -1, 1)))

        def peak(array, idx=idx):
            return round(float(np.linalg.norm(array[idx] - array[idx - 1], axis=1).max() * rate), 3)

        results.append(
            {
                "take": j,
                "approach_m": round(float(side), 3),
                "remount_s": round(len(idx) / rate, 3),
                "turn_deg": round(float(turn), 2),
                "angular_deg_s": round(float(rate * max(angle)), 3),
                "saddle_mps": peak(seat),
                "tip_mps": max(peak(brush), peak(handle)),
                "vertical_fraction": round(float(np.abs(axes[idx, 2, 0]).max()), 4),
            }
        )
    require(all(a * b < 0 for a, b in zip(passed[:3], passed[3:])), "Must approach from opposite ends")
    return {"hz": rate, "samples": len(data), "takes": results, "pip": companion(folder, data)}


def run(folder, rate):
    record = folder / "pickup.json"
    record.unlink(missing_ok=True)
    report = assess(folder, rate)
    print(json.dumps(report, indent=2))
    for row in report["takes"]:
        require(row["turn_deg"] > 115 and row["remount_s"] < 1.55, "Missing a long swing")
        require(
            row["angular_deg_s"] < 745
            and row["saddle_mps"] < 16
            and row["tip_mps"] < 26
            and row["vertical_fraction"] < 0.70,
            f"Abrupt or inverted swing {row['take']}",
        )
    require(not any(m["inside_volume"] for m in report["pip"].values()), "Pip intersects a moving surface")
    record.write_text(json.dumps(report, indent=2) + "\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path, nargs="?")
    parser.add_argument("--rate", type=int, required=True)
    parser.add_argument("--leads", action="store_true")
    args = parser.parse_args()
    if args.leads:
        print(":".join(str(i * 32 * args.rate) for i, _ in PICKUPS))
    else:
        run(args.folder, args.rate)
