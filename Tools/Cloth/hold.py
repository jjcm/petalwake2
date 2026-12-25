"""Replay the actual skinned hands against the curved grip.

Read -WeaveProbe -FitProbe data. Use a closest-point solve on the cane
centreline, conservative circular leather envelope from Saddlery.h, and the
same transform as the live broom. Report each finger and palm separately.
The hands must clear the leather even as they release it. A flying hand
with no salute or predicted flinch must also keep all five digits and
its palm on the grip. A full brace must instead release both hands.
No test of contacts in the gaps between sampled vertices or ticks.
"""

import argparse
import json
from pathlib import Path

import numpy as np
from body import BIND, skin, source
from numba import njit, prange
from spar import ramp

PATCHES = ("Palm", "Thumb", "Index", "Middle", "Ring", "Pinky")


@njit(cache=True)
def curve(x):
    return (
        0.011 * np.cos(6 * x)
        + 0.113 * ramp(0.014, 0.34, x)
        + 0.079 * ramp(0.76, 1.37, x)
        - 0.034 * ramp(-0.77, -1.15, x)
    )


@njit(cache=True)
def clearance(x, y, z):
    t = max(-1.29, min(1.36, x))
    for j in range(3):
        b = 0.048 * np.cos(4.0 * t)
        c = (curve(t + 0.0001) - curve(t - 0.0001)) / 0.0002
        t = max(
            -1.29,
            min(
                1.36,
                t
                + (x - t + (y - 0.012 * np.sin(4 * t)) * b + (z - curve(t)) * c)
                / (1.0 + b * b + c * c),
            ),
        )
    radius = (
        0.037
        if 0.186 < t < 0.559
        else (0.041 - 0.012 * (t + 1.29) / 2.65 + 0.009 * ramp(1.04, 1.36, t))
    )
    return (
        np.sqrt((x - t) ** 2 + (y - 0.012 * np.sin(4 * t)) ** 2 + (z - curve(t)) ** 2)
        - radius
    ) * 1.0e3


@njit(cache=True, parallel=True)
def measure(rest, joints, w, transforms, shaft, groups):
    contact = np.full((len(transforms), 2, 6), 200.0)
    deepest = np.full((len(transforms), 2, 6), -1, np.int32)
    inside = np.zeros_like(deepest)
    for t in prange(len(transforms)):
        gl = skin(rest, joints, w, transforms[t])
        p, x, z = shaft[t]
        y = np.cross(z, x)
        for i in range(len(gl)):
            a, b, c = gl[i] - p
            v = a * y[0] + b * y[1] + c * y[2]
            if abs(v) > 0.24:
                continue
            h = a * z[0] + b * z[1] + c * z[2]
            if h < -0.274 or h > 0.426:
                continue
            u = a * x[0] + b * x[1] + c * x[2]
            gap = clearance(u, v, h)
            side, k = groups[i] // 6, groups[i] % 6
            if gap < contact[t, side, k]:
                contact[t, side, k] = gap
                deepest[t, side, k] = i
            if gap < 0.0:
                inside[t, side, k] += 1
    return contact, deepest, inside


def report(folder):
    frames = np.atleast_1d(
        np.genfromtxt(folder / "flight.csv", delimiter=",", names=True)
    )
    transforms, rest, _, _, names, (joints, w), _, _ = source(folder, BIND)
    labels = names[joints[:, 0]]
    groups = np.full(len(labels), -1)
    for i, hand in enumerate(("LeftHand", "RightHand")):
        groups[labels == hand] = i * 6
        for k, name in enumerate(PATCHES[1:]):
            groups[np.char.startswith(labels, hand + name)] = i * 6 + k + 1
    ix = np.flatnonzero(groups >= 0)
    shaft = np.fromfile(folder / "shaft.bin", "<f4").reshape(-1, 3, 3).astype(float)
    if (
        set(groups[ix]) != set(range(12))
        or len(transforms) != len(frames)
        or len(shaft) != len(frames)
        or not np.isfinite(shaft).all()
        or not np.isfinite(transforms).all()
    ):
        raise ValueError("Incomplete finger, shaft or hand poses")
    gap, deep, inside = measure(
        rest[ix], joints[ix], w[ix], transforms, shaft, groups[ix]
    )
    flying = (frames["travel"] == 0) & (frames["riding"] >= 0.9999)
    brace = frames["precontact"] if "precontact" in frames.dtype.names else np.zeros(len(frames))
    steady = flying & (brace <= .001)
    holds = np.stack([steady, steady & (frames["salute"] == 0.0)], 1)
    # Release is intentional in the last fraction of a second before a
    # strike. The leather still cannot pierce a glove during the reach.
    guarded = flying & (brace >= .812)
    stuck = guarded[:, None] & (np.min(gap, axis=2) < 9.0)
    # A glove can keep its position while the arm twists abruptly.
    # Report changes between consecutive samples within the same take.
    wrist = transforms[
        :, [list(names).index(s + "Hand") for s in ("Left", "Right")], :3
    ]
    wrist_angle = np.zeros_like(holds, dtype=float)
    dot = np.sum(wrist[:-1] * wrist[1:], axis=(2, 3))
    wrist_angle[1:] = np.degrees(np.arccos(np.clip((dot - 1.0) * 0.5, -1.0, 1.0)))
    wrist_angle[1:][np.diff(frames["take"]) != 0] = 0.0
    # A closed fist can enclose the bar with the palm reversed.
    # Require the middle knuckle below the shaft, the dorsum facing
    # down and the index knuckle ahead of the little finger.
    bind = np.load(BIND)["rest"]
    palm = np.empty_like(wrist_angle)
    towards = np.empty_like(palm)
    knuckle_z = np.empty_like(palm)
    for side, prefix in enumerate(("LeftHand", "RightHand")):
        root, middle, index, little = (
            bind[list(names).index(prefix + label)]
            for label in ("", "Middle1", "Index1", "Pinky1")
        )
        back = (1.0 if side == 0 else -1.0) * np.cross(middle - root, index - little)
        palm[:, side] = np.sum(
            (back @ wrist[:, side]) * shaft[:, 2], axis=1
        ) / np.linalg.norm(back)
        row = little - index
        towards[:, side] = np.sum(
            (row @ wrist[:, side]) * shaft[:, 1], axis=1
        ) / np.linalg.norm(row)
        hand = transforms[:, list(names).index(prefix)]
        m = middle @ hand[:, :3] + hand[:, 3] - shaft[:, 0]
        x = np.sum(m * shaft[:, 1], axis=1)
        height = 0.011 * np.cos(6.0 * x)
        slope = np.clip((x - 0.014) / 0.326, 0.0, 1.0)
        height += 0.113 * slope**2 * (3.0 - 2.0 * slope)
        knuckle_z[:, side] = (np.sum(m * shaft[:, 2], axis=1) - height) * 1000.0
    np.savez_compressed(
        folder / "gloves.npz",
        knuckle_z_mm=knuckle_z,
        palm=palm,
        towards=towards,
        degrees=wrist_angle,
        gap=gap,
        vertices=np.where(deep >= 0, ix[deep], -1),
        inside=inside,
        holds=holds,
        patches=PATCHES,
    )
    # The binding, render and pose log use different float packing.
    bad = np.min(gap, 2) < -0.5
    missed = holds & (np.max(gap, 2) > 4.5)
    flipped = holds & ((palm > -0.72) | (towards > -0.75) | (knuckle_z > -44.0))
    affected = (bad | missed | flipped | stuck).any(1)
    info = {
        "samples": len(frames),
        "glove_vertices": len(ix),
        "closed": holds.sum(0).tolist(),
        "braced": int(guarded.sum()),
        "failed_to_release": stuck.sum(0).tolist(),
        "peak_step_degrees": np.round(wrist_angle.max(0), 2).tolist(),
        "p99_step_degrees": np.round(
            np.percentile(wrist_angle, 99, axis=0), 2
        ).tolist(),
        "penetration_ticks": bad.sum(0).tolist(),
        "inside_ticks": (inside.sum(2) > 0).sum(0).tolist(),
        "min_gap_mm": float(gap.min()),
        "worst_patch_mm": float(gap[holds].max()) if holds.any() else None,
        "missed_grip": missed.sum(0).tolist(),
        "incorrect_grasp": flipped.sum(0).tolist(),
        "underhand_min_depth_mm": float(-knuckle_z[holds].max())
        if holds.any()
        else None,
        "upward_min_cosine": float(-palm[holds].max()) if holds.any() else None,
        "affected": int(affected.sum()),
        "first_ticks": (np.flatnonzero(affected)[:14] + 1).tolist(),
    }
    (folder / "gloves.json").write_text(json.dumps(info, indent=2) + "\n")
    print(json.dumps(info))
    if affected.any():
        raise SystemExit("Check the hand contact and palm direction")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path)
    report(parser.parse_args().folder)
