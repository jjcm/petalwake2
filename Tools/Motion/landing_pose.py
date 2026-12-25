"""Preserve a tumble from the packaged game for inspection in Blender.

Gather the moving ground surveys in a common grid to make a fixed hill.
The body coordinates come directly from the animation output, including
the correction made for planted boots. Smooth only the camera path.
"""

import argparse
import hashlib
import sys
from pathlib import Path

import numpy as np
from scipy.ndimage import (
    distance_transform_edt,
    gaussian_filter,
    gaussian_filter1d,
    map_coordinates,
)

CLOTH = Path(__file__).resolve().parents[1] / "Cloth"
sys.path.insert(0, str(CLOTH))
from body import BIND, source

# Continue the local slope outside the measured part of the studio floor.
# It is background only and should never reach an actual contact.
PITCH = 0.05
HORIZON = 6.0


def ground(xyz, survey):
    low = np.floor((xyz.min(0)[:2] - HORIZON) / PITCH) * PITCH
    high = xyz.max(0)[:2] + HORIZON
    xs, ys = (np.arange(low[j], high[j], PITCH) for j in range(2))
    x, y = np.meshgrid(xs, ys, indexing="ij")
    z = np.zeros_like(x)
    total = np.zeros_like(x)
    for p, patch in zip(xyz, survey):
        u = np.flatnonzero(abs(xs - p[0]) < 1.59)
        v = np.flatnonzero(abs(ys - p[1]) < 1.59)
        region = np.ix_(u, v)
        local = np.array([x[region] - p[0], y[region] - p[1]])
        value = p[2] + map_coordinates(patch, 16 + 10 * local, order=1)
        weight = np.prod(1 - (local / 1.6) ** 2, axis=0) ** 2
        z[region] += value * weight
        total[region] += weight
    fitted = z / np.maximum(total, 1.0e-16)
    outside, index = distance_transform_edt(
        total < 1.0e-10, return_distances=True, return_indices=True
    )
    inside = total > 0.12
    basis = np.stack((x, y, np.ones_like(z)), axis=-1)
    gradient = np.linalg.lstsq(basis[inside], fitted[inside], rcond=None)[0]
    ramp = basis @ gradient
    # Extrapolate only beyond the measured swath. Smooth away the
    # staircase that a nearest point lookup leaves on tilted hills.
    residual = (fitted - ramp)[tuple(index)]
    extend = gaussian_filter(residual, 5.5) * np.exp(-((0.044 * outside) ** 2))
    z = ramp + np.where(outside == 0, residual, extend)
    for _ in range(9):
        z = np.where(outside == 0, z, gaussian_filter(z, 1.3))
    # Quantify the change introduced by reprojection. Test the inner
    # 2.4 metres of each footprint. Do not realign the body to improve it.
    coords = np.indices((25, 25)) - 12
    location = (xyz[:, :2] - low) / PITCH
    back = map_coordinates(
        z, location.T[:, :, None, None] + coords[:, None] * (0.1 / PITCH), order=1
    )
    errors = abs(back - xyz[:, 2, None, None] - survey[:, 4:29, 4:29])
    return np.stack((x, y, z), axis=-1).astype("<f4"), np.percentile(
        errors * 1.0e3, [50, 95, 100]
    )


def load(folder, dest, cuts, name, hz=60, seconds=4):
    moves = np.genfromtxt(folder / "flight.csv", delimiter=",", names=True)
    matrix = source(folder, BIND)[0]
    data = np.memmap(folder / "footing.bin", "<f4", "r").reshape(-1, 1101)
    xyz = np.stack([moves[a] for a in ("x", "y", "z")], axis=1)
    dest.mkdir(parents=True, exist_ok=True)
    if len(moves) != len(matrix):
        raise ValueError("Mismatched samples")
    for take in cuts:
        # Start at ground impact, at the same timestamps on both builds.
        part = (moves["take"] == take) & np.isin(moves["travel"], [3, 4])
        indices = np.flatnonzero(part)
        first, last = indices[0], indices[-1]
        if not np.all(part[first : last + 1]):
            raise ValueError("More than one fall per shot")
        feet = np.flatnonzero((moves["take"] == take) & (moves["travel"] == 4))[0]
        tail = np.flatnonzero(moves["take"] == take)[-1]
        indices = np.arange(first, min(first + seconds * hz, tail + 1), dtype=int)
        if not np.allclose(np.diff(moves["t"][indices]), 1.0 / hz, atol=0.0011):
            raise ValueError(f"This review expects the {hz} Hz take")
        query = moves["frame"][indices].astype(int)
        match = np.searchsorted(data[:, 0], query)
        if not np.array_equal(data[match, 0], query):
            raise ValueError("Missing terrain patch")
        sheet = data[match]
        rotation = sheet[:, 3:12].reshape(-1, 3, 3)
        root = xyz[indices] - xyz[feet]
        world = matrix[indices] @ rotation[:, None]
        world[:, :, 3] += root[:, None, :]
        patch = sheet[:, 12:].reshape(-1, 33, 33)
        floor, error = ground(root, patch)
        # Use the position over the walking surface. Do not track the
        # pitch of the chest or the height of hands, knees, hat or boots.
        centre = root.copy()
        centre[:, 2] += patch[:, 16, 16] + 0.825
        aim = gaussian_filter1d(centre, 6.35 * hz / 60, axis=0, mode="nearest")
        target = dest / f"{name}{take:02}.npz"
        np.savez_compressed(
            target,
            name="Lark",
            hz=hz,
            take=take,
            frame=query,
            pose=world.astype("<f4"),
            model=hashlib.sha256(BIND.read_bytes()).hexdigest(),
            input=hashlib.sha256((folder / "takes.csv").read_bytes()).hexdigest(),
            terrain=floor,
            error_mm=error,
            aim=aim,
            transfer=feet - first,
            upright=last - first + 1,
            axis=rotation,
            track=xyz[indices],
            world=xyz[feet],
        )
        print(
            target.name,
            first + 1,
            len(query),
            "rise",
            feet - first,
            "upright",
            last - first + 1,
            "survey error (mm)",
            np.round(error, 2),
        )


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("input", type=Path)
    p.add_argument("destination", type=Path)
    p.add_argument("prefix")
    p.add_argument("cuts", type=int, nargs="+")
    p.add_argument("--hz", type=int, default=60, choices=(30, 60, 120))
    p.add_argument("--seconds", type=int, default=4, choices=range(1, 9))
    args = p.parse_args()
    load(args.input, args.destination, args.cuts, args.prefix, args.hz, args.seconds)
