"""Measure clearance as Lark crosses the broom during a leap or mount.

Use the broom frame and skinned legs from -FitProbe and -WeaveProbe.
Check the pad frame in -CastProbe when Pip is in the scene. Tests the actual cloth and boot
vertices at sample times against fitted solids. Report the seat seam
separately. The padded saddle and the covered part of the shaft tuck into
the upper thigh mesh while sitting. Test every lower leg and boot vertex,
even on the saddle, and the full legs when the rider leaves the seat. This is independent of
the shapes used for the live cloth simulation. Straw flex, small trim,
interior points on each triangle and sub-frame contacts are not tested.
"""

import argparse
import json
from pathlib import Path

import numpy as np
from body import BIND, skin, source
from numba import njit, prange


@njit(cache=True)
def ramp(a, b, x):
    t = min(1.0, max(0.0, (x - a) / (b - a)))
    return t * t * (3.0 - 2.0 * t)


@njit(cache=True)
def depths(points, pivot, axes, result, nearest, support, riding, joins):
    # Use support measurements from Courier.cpp and the hazel centreline
    # from Livery.h. All positions are metres in the moving broom frame.
    for i in range(len(points)):
        u, v, w = points[i] - pivot
        x = u * axes[0, 0] + v * axes[1, 0] + w * axes[2, 0] - 0.853
        if x < -2.42 or x > 1.59:
            continue
        y = u * axes[0, 1] + v * axes[1, 1] + w * axes[2, 1]
        if abs(y) > 0.32:
            continue
        z = u * axes[0, 2] + v * axes[1, 2] + w * axes[2, 2] + 0.103
        if z < -0.48 or z > 0.44:
            continue
        t = max(-1.29, min(1.36, x))
        r = 0.041 - 0.012 * (t + 1.29) / 2.65 + 0.009 * ramp(1.04, 1.36, t)
        height = (
            0.011 * np.cos(6 * t)
            + 0.113 * ramp(0.014, 0.34, t)
            + 0.079 * ramp(0.76, 1.37, t)
            - 0.034 * ramp(-0.77, -1.15, t)
        )
        tube = (
            np.sqrt((x - t) ** 2 + (y - 0.012 * np.sin(4 * t)) ** 2 + (z - height) ** 2)
            - r
        )
        t = max(-2.082, min(-0.78, x))
        span = (-0.78 - t) / 0.58
        r = 0.052 + 0.076 * ramp(0, 0.73, span) + 0.079 * ramp(1.1, 2.37, span)
        straw = np.sqrt((x - t) ** 2 + y * y + (z + 0.004 + 0.046 * span) ** 2) - r
        tray = max(abs(x + 0.853) - 0.221, abs(y) - 0.128, abs(z - 0.068) - 0.035)
        # Raised cantle and pommel. Include the turns of leather and
        # a 3 mm welt. The test follows the narrowed seat at the front.
        u = (x + 0.048) / 0.202
        seat = 0.10
        if abs(u) <= 1.0:
            ease = np.sqrt(max(0.0, 1.0 - u**4))
            width = (0.073 - 0.033 * np.tanh(1.66 * u)) * ease + 0.0035
            thickness = 0.034 * ease + 0.0035
            rise = 0.036 + (0.021 if u < 0.0 else 0.018) * (u**2)
            seat = thickness * (
                np.sqrt((y / width) ** 2 + ((z - rise) / thickness) ** 2) - 1.0
            )
        values = (tube, straw, tray, seat)
        for j in range(4):
            if riding and support[i] and abs(u) <= 1.0 and (j == 0 or j == 3):
                if values[j] < 0.0:
                    joins[j] += 1
                continue
            if values[j] < result[j]:
                result[j] = values[j]
                nearest[j] = i


@njit(cache=True, parallel=True)
def panels(vertices, pad, axes, ticks):
    gap = np.full((len(ticks), 4), 0.1)
    nearest = np.full((len(ticks), 4), -1, dtype=np.int32)
    for i in prange(len(ticks)):
        depths(
            vertices[ticks[i]],
            pad[i],
            axes[i],
            gap[i],
            nearest[i],
            np.empty(0, np.bool_),
            False,
            np.zeros(4, np.int32),
        )
    return gap, nearest


@njit(cache=True, parallel=True)
def boots(bind, indices, weights, transforms, pad, axes, ticks, support, riding):
    joins = np.zeros((len(ticks), 4), dtype=np.int32)
    gap = np.full((len(ticks), 4), 0.1)
    nearest = np.full((len(ticks), 4), -1, dtype=np.int32)
    for i in prange(len(ticks)):
        moving = skin(bind, indices, weights, transforms[ticks[i]])
        depths(
            moving, pad[i], axes[i], gap[i], nearest[i], support, riding[i], joins[i]
        )
    return gap, nearest, joins


def evaluate(folder, upper=False):
    flight = np.genfromtxt(folder / "flight.csv", delimiter=",", names=True)
    ticks = np.arange(len(flight))
    if not np.array_equal(flight["frame"], ticks + 1):
        raise ValueError("Missing pilot poses")
    shaft = folder / "shaft.bin"
    if shaft.exists():
        samples = np.fromfile(shaft, "<f4").reshape(-1, 3, 3).astype(float)
        if len(samples) != len(flight) or not np.isfinite(samples).all():
            raise ValueError("Incomplete broom data")
        axis = samples[:, 1]
        up = samples[:, 2]
        pad = samples[:, 0] - 0.853 * axis + 0.103 * up
    if (folder / "paws.csv").exists():
        data = np.atleast_1d(
            np.genfromtxt(folder / "paws.csv", delimiter=",", names=True)
        )
        passenger = data["tick"].astype(int) - 1
        if np.any(np.diff(passenger) < 1) or not np.array_equal(
            data["tick"], flight["frame"][passenger]
        ):
            raise ValueError("The pilot and passenger are out of step")

        def vector(k):
            return np.stack([data[k + "_" + c] for c in "xyz"], 1)

        seat = vector("pad")
        if shaft.exists():
            for capture, reference in (
                (pad, seat),
                (axis, vector("dir") - seat),
                (up, vector("up") - seat),
            ):
                if not np.allclose(capture[passenger], reference, atol=2.0e-5):
                    raise ValueError("Broom and passenger have different support poses")
        else:
            # Read older, partial captures for before/after reports.
            ticks = passenger
            pad = seat
            axis = vector("dir") - pad
            up = vector("up") - pad
    elif not shaft.exists():
        raise ValueError("Missing broom and pad data")
    rotation = np.stack([axis, np.cross(up, axis), up], 2)
    if not np.allclose(rotation @ rotation.transpose(0, 2, 1), np.eye(3), atol=1e-5):
        raise ValueError("Invalid moving broom coordinates")
    records = {"ticks": ticks}
    for key, path, size in (("silk", "silk.bin", 630), ("hem", "seams.bin", 1863)):
        v = np.memmap(folder / path, "<f4", "r").reshape(-1, size, 3)
        if len(v) != len(flight) or not np.isfinite(v).all():
            raise ValueError("Incomplete garment log")
        records[key], records[key + "_point"] = panels(v, pad, rotation, ticks)

    transforms, bind, _, _, names, (ids, w), _, _ = source(folder, BIND)
    # A 35 cm femur runs down the -Z axis of the bind pose. The
    # top two thirds of the thigh carry the seated rider. Intersections
    # outside the actual length of the saddle are always reported.
    joints = names[ids[:, 0]]
    check = np.isin(
        joints,
        [
            s + k
            for s in ("Left", "Right")
            for k in ("UpLeg", "Leg", "Foot", "ToeBase", "Toe_End")
        ],
    )
    vertices = np.flatnonzero(check)
    support = np.isin(joints[vertices], ["LeftUpLeg", "RightUpLeg"]) & (
        bind[vertices, 2] > -(0.35 * 2 / 3)
    )
    riding = flight["riding"][ticks] > 0.92
    if len(vertices) < 10000 or len(transforms) != len(flight):
        raise ValueError("Missing leg skin or transforms")
    records["leg"], which, joins = boots(
        bind[vertices],
        ids[vertices],
        w[vertices],
        transforms,
        pad,
        rotation,
        ticks,
        support,
        riding,
    )
    records["support"] = joins
    records["leg_point"] = np.where(which >= 0, vertices[which], -1)
    if upper:
        # Keep the intended hand grip and seated pelvis out of the test.
        # A tumbling rider may fold back over the shaft as the broom spins.
        # Use the moving skinned surfaces, including both sleeves.
        active = np.isin(flight["travel"][ticks], (1, 3, 4))
        upper_ids = np.flatnonzero(
            np.isin(joints, [
                "Spine", "Spine1", "Spine2", "Neck", "Head", "HeadTop_End",
                "headfront", "BrowA", "BrowB", "CornerA", "CornerB", "LowerLip",
                "LeftShoulder", "RightShoulder", "LeftArm", "RightArm",
                "LeftForeArm", "RightForeArm",
            ])
        )
        if not active.any() or len(upper_ids) < 10000:
            raise ValueError("Missing detachment or upper body skin")
        gaps, near, _ = boots(
            bind[upper_ids], ids[upper_ids], w[upper_ids], transforms,
            pad[active], rotation[active], ticks[active],
            np.zeros(len(upper_ids), bool), np.zeros(active.sum(), bool),
        )
        records["upper_active"] = active
        records["upper"] = np.full_like(records["leg"], 0.1)
        records["upper_point"] = np.full_like(records["leg_point"], -1)
        records["upper"][active] = gaps
        records["upper_point"][active] = np.where(near >= 0, upper_ids[near], -1)
    # Kitten::update only shows the pillion during the story. Classic
    # flight still has the cane, the straw and Lark's leather seat.
    # Keep the raw gaps in the archive for both sets of poses.
    pad_present = flight["story"][ticks] == 1
    records["pad_present"] = pad_present
    np.savez_compressed(folder / "spar.npz", **records)
    result = {
        "samples": len(flight),
        "measured": len(ticks),
        "leg_vertices": len(vertices),
        "seat_join_frames": int((joins.sum(axis=1) > 0).sum()),
        "pad_frames": int(pad_present.sum()),
    }
    bad = np.zeros(len(ticks), dtype=bool)
    groups = ["hem", "silk", "leg"]
    if upper:
        groups.append("upper")
        result["upper_vertices"] = len(upper_ids)
        result["upper_frames"] = int(active.sum())
    for item in groups:
        values = records[item]
        if not np.isfinite(values).all():
            raise ValueError("Invalid garment or joint")
        tally = {}
        for j, label in enumerate(("shaft", "straw", "pad", "saddle")):
            failures = values[:, j] < 0
            if label == "pad":
                failures &= pad_present
            bad |= failures
            tally[label] = int(failures.sum())
        result[item] = tally
    result["affected"] = int(bad.sum())
    result["first_ticks"] = (1 + ticks[bad][:16]).tolist()
    return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("runs", type=Path, nargs="+")
    parser.add_argument("--report", action="store_true")
    parser.add_argument("--upper", action="store_true",
                        help="also check torso, head and both sleeves during impacts")
    args = parser.parse_args()
    for folder in args.runs:
        out = folder / "spar.json"
        out.unlink(missing_ok=True)
        data = evaluate(folder, args.upper)
        print(str(folder), data)
        if not args.report:
            if data["measured"] != data["samples"]:
                raise ValueError("Incomplete broom coverage. Capture with -FitProbe")
            if data["affected"]:
                raise ValueError("Check the broom against the rider and clothing surfaces")
        out.write_text(json.dumps(data, indent=2) + "\n")
