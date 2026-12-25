"""Pip and Lark contact regression for the real-time pose and wardrobe.

Usage with -SimOnly -CastProbe -WeaveProbe -SewReport on the weavelab or
fourpaws studies. The pillion check uses fitted volumes in the rider frame.
It queries every triangle of the interpolated hem and both silk streamers,
including the inside of a triangle between contact samples. No conditioning
on camera, occlusion or screen resolution is involved.
"""

import argparse
import json
from pathlib import Path

import numpy as np
from numba import njit, prange

# Conservative volumes in metres at the points exported by Kitten::perform.
# Radii are independent of the solver's contact parameters.
PARTS = {
    "brow": (0.093, 0.082, 0.095),
    "nose": (0.041, 0.042, 0.043),
    "back": (0.098, 0.073, 0.091),
    "hip": (0.093, 0.066, 0.087),
    "frontL": (0.041, 0.031, 0.026),
    "frontR": (0.041, 0.031, 0.026),
    "hindL": (0.042, 0.031, 0.026),
    "hindR": (0.042, 0.031, 0.026),
}


def faces(panels, rows, cols):
    grid = np.arange(panels * rows * cols).reshape(panels, rows, cols)
    corner = grid[:, :-1, :-1]
    return (
        corner[..., None, None] + np.array([[0, cols + 1, cols], [0, 1, cols + 1]])
    ).reshape(-1, 3)


@njit(inline="always")
def edge_distance(a, b):
    x, y, z = b[0] - a[0], b[1] - a[1], b[2] - a[2]
    u = -(a[0] * x + a[1] * y + a[2] * z) / max(1.0e-18, x * x + y * y + z * z)
    t = min(1.0, max(0.0, u))
    return (a[0] + x * t) ** 2 + (a[1] + y * t) ** 2 + (a[2] + z * t) ** 2


@njit(inline="always")
def triangle(a, b, c):
    # Nearest point to the origin in ellipsoid coordinates. Use the
    # interior projection if it lies inside, otherwise the nearest edge.
    aa, ab, bb, ac, bc = 0.0, 0.0, 0.0, 0.0, 0.0
    for k in range(3):
        x, y = b[k] - a[k], c[k] - a[k]
        aa += x * x
        bb += y * y
        ab += x * y
        ac -= a[k] * x
        bc -= a[k] * y
    d = aa * bb - ab * ab
    u = bb * ac - ab * bc
    v = aa * bc - ab * ac
    if d > 1.0e-18 and u >= 0 and v >= 0 and u + v <= d:
        distance = 0.0
        for k in range(3):
            distance += (a[k] + ((b[k] - a[k]) * u + (c[k] - a[k]) * v) / d) ** 2
        return distance
    return min(edge_distance(a, b), edge_distance(a, c), edge_distance(c, b))


@njit(cache=True, parallel=True)
def clearances(positions, triangles, centers, radii, tick):
    result = np.empty(centers.shape[:2])
    for t in prange(len(centers)):
        pts = positions[tick[t]]
        scaled = np.empty((pts.shape[0], 3))
        for bone in range(centers.shape[1]):
            best = 1.0e9
            for vertex in range(pts.shape[0]):
                r = 0.0
                for k in range(3):
                    q = (pts[vertex, k] - centers[t, bone, k]) / radii[bone, k]
                    scaled[vertex, k] = q
                    r += q * q
                best = min(best, r)
            for f in triangles:
                a, b, c = scaled[f[0]], scaled[f[1]], scaled[f[2]]
                lower = 0.0
                for k in range(3):
                    span = max(0.0, min(a[k], b[k], c[k]), -max(a[k], b[k], c[k]))
                    lower += span * span
                if lower < best:
                    best = min(best, triangle(a, b, c))
            result[t, bone] = np.sqrt(best)
    return result


def load(folder, name):
    table = np.genfromtxt(folder / (name + ".csv"), names=True, delimiter=",")
    if len(table) < 2 or not np.isfinite(table.view(float)).all():
        raise ValueError(f"Missing or non-finite data in {name}")
    return table


def broom_frame(data, xyz):
    """Express each tracked point relative to the moving pad, in metres."""
    def point(name):
        return np.stack([data[f"{name}_{axis}"] for axis in "xyz"], axis=1)

    pivot = point("pad")
    forward, up = point("dir") - pivot, point("up") - pivot
    axes = np.stack([forward, np.cross(up, forward), up], axis=2)
    if not np.allclose(axes @ axes.transpose(0, 2, 1), np.eye(3), atol=1e-5):
        raise ValueError("Incomplete or skewed pad frame")
    return (xyz - pivot[:, None]) @ axes


def broom_checks(data, xyz, radii):
    return clearance_report(broom_frame(data, xyz), data["boarding"], data["tick"].astype(np.int64), radii)


def clearance_report(q, boarding, tick, radii):
    """Measure pad, shaft and bundled straw in the moving broom frame.

    These fitted shapes are derived from Courier.cpp and Livery.h, in metres.
    The shafts are tested at transverse slices. Loose flying straw ends,
    individual stitches, the tail and fur are outside this measurement.
    """
    def smooth(a, b, x):
        u = np.clip((x - a) / (b - a), 0, 1)
        return u * u * (3 - 2 * u)

    x, y, z = q[:, :, 0] - 0.853, q[:, :, 1], q[:, :, 2] + 0.103
    pad = np.maximum(np.abs(q + [0.0, 0.0, 0.035]) - [0.221, 0.128, 0.035], 0)
    cushion = np.linalg.norm(pad / radii, axis=-1)
    # The paws sink into the padding by design. Include them until
    # the final part of the flight onto the cushion, and after release.
    cushion[boarding > 0.92, 4:] = np.inf

    def swept(line, lateral, lift, radius):
        delta = np.stack([x - line, y - lateral, z - lift], axis=-1)
        return np.linalg.norm(delta / (radii + radius[:, :, None]), axis=-1)

    edge = np.clip(x, -1.29, 1.36)
    radius = 0.041 - 0.012 * (edge + 1.29) / 2.65 + 0.009 * smooth(1.04, 1.36, edge)
    height = (
        0.011 * np.cos(6 * edge)
        + 0.113 * smooth(0.014, 0.34, edge)
        + 0.079 * smooth(0.76, 1.37, edge)
        - 0.034 * smooth(-0.77, -1.15, edge)
    )
    shaft = swept(edge, 0.012 * np.sin(4 * edge), height, radius)
    brush = np.clip(x, -2.082, -0.78)
    span = (-0.78 - brush) / 0.58
    width = 0.052 + 0.076 * smooth(0, 0.73, span) + 0.079 * smooth(1.1, 2.37, span)
    straw = swept(brush, 0.0, -0.004 - 0.046 * span, width)
    report = {}
    for label, ratios in (("pad", cushion), ("shaft", shaft), ("straw", straw)):
        i, j = np.unravel_index(np.argmin(ratios), ratios.shape)
        if not np.isfinite(ratios[i, j]):
            raise ValueError(f"Invalid {label} distance")
        report[label] = {
            "inside_volume": int(np.count_nonzero(ratios.min(1) < 1)),
            "minimum_ratio": round(float(ratios[i, j]), 4),
            "closest_frame": tick[i].item(),
            "closest_part": list(PARTS)[j],
        }
    return report


def check(folder, field=False):
    output = folder / "passenger.json"
    output.unlink(missing_ok=True)
    data = load(folder, "paws")
    flight = load(folder, "flight")
    ids = data["tick"].astype(np.int64) - 1
    if not np.array_equal(flight["frame"][ids], data["tick"]) or min(np.diff(ids)) < 1:
        raise ValueError("Invalid mapping between animation and cloth")
    controls = flight[ids]
    riding = (
        (data["boarding"] == 1.0) & (data["hop"] == 1.0) & (controls["travel"] == 0.0)
    )
    # The field matrix ends on foot, so measure the jump off the
    # broom there. The round and rehearsal runs require the jump on.
    hopping = (data["hop"] < 1.0) & (controls["travel"] == 6.0)
    if field:
        if not np.array_equal(ids, np.arange(len(flight))):
            raise ValueError("Incomplete passenger tracking in landing trials")
        hopping = (data["hop"] < 1.0) & np.isin(controls["travel"], [1, 2, 3, 4, 5])
    slow = riding & (controls["forward_speed"] < 3.0) & (data["pressure"] < 0.08)
    rush = riding & (controls["forward_speed"] > 54.0) & (data["pressure"] > 0.924)
    if min(riding.sum(), slow.sum(), rush.sum(), hopping.sum()) < 5:
        raise ValueError("Missing a flight phase")
    head = data["skull_z"]
    lift = np.median(head[slow]) - np.median(head[rush])
    tail_arc = np.ptp(data["tail_y"][riding])
    drift = data["pad_drift"][riding].max()
    shoulder = data["shoulder_slide"].max()

    xyz = np.stack(
        [np.stack([data[f"{key}_{axis}"] for axis in "xyz"], axis=1) for key in PARTS],
        axis=1,
    )
    radii = np.array(list(PARTS.values()))

    def scan(name, count, rows, cols):
        points = np.memmap(folder / name, "<f4", "r").reshape(
            -1, count * rows * cols, 3
        )
        if len(points) != len(flight):
            raise ValueError(f"Incomplete surface data for {name}")
        return clearances(points, faces(count, rows, cols), xyz, radii, ids)

    hem = scan("seams.bin", 1, 23, 81)
    silk = scan("silk.bin", 2, 45, 7)
    gap = np.minimum(hem, silk)
    if not np.isfinite(gap).all():
        raise ValueError("Invalid triangle position")

    def summary(mask):
        subset = gap[mask]
        where = np.unravel_index(subset.argmin(), subset.shape)
        return {
            "samples": int(mask.sum()),
            "inside_volume": int((subset.min(1) < 1.0).sum()),
            "closest_frame": int(data["tick"][mask][where[0]]),
            "closest_part": list(PARTS.keys())[where[1]],
            "minimum_ratio": round(float(subset.min()), 4),
        }

    report = {
        "samples": len(flight),
        "tracked_samples": len(data),
        "riding": summary(riding),
        "broom": broom_checks(data, xyz, radii),
        ("jump_off" if field else "boarding"): summary(hopping),
        "on_foot_and_departing": summary(~(riding | hopping)),
        "head_drop_cm": round(float(lift * 100), 3),
        "tail_excursion_cm": round(float(tail_arc * 100), 3),
        "pad_drift_mm": round(float(drift * 1000), 3),
        "shoulder_correction_mm": round(float(shoulder * 1000), 3),
    }
    print(json.dumps(report, indent=2))
    if drift > 0.001 or shoulder > 0.022 or lift < 0.062 or tail_arc < 0.055:
        raise ValueError("Paw drift, extended limb or insufficient movement")
    if any(p["inside_volume"] for p in report["broom"].values()):
        raise ValueError("Broom inside a measured contact volume")
    if np.any(gap < 1.0):
        raise ValueError("Garment triangle inside a measured contact volume")
    output.write_text(json.dumps(report, indent=2) + "\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("runs", type=Path, nargs="+")
    parser.add_argument("--field", action="store_true",
                        help="check the landing trials with no remount")
    args = parser.parse_args()
    for folder in args.runs:
        check(folder, args.field)
