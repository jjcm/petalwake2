"""Look for ground penetration while Lark catches herself and gets up.

From a study with -WeaveProbe -FitProbe -SoleProbe. The floor at each
point is bilinearly interpolated on a local 10 cm grid. Includes the
path, soil and porch. The estimate covers full precision skin positions
and the visible dresses. Water is a support surface. Blades of grass
and small props are excluded. This is a diagnostic, not an assertion
about subframe collisions or the gaps between adjacent flagstones.
"""

import argparse
import json
from pathlib import Path

import numpy as np
from body import BIND, felt, skin, source
from numba import njit, prange

PARTS = [
    "torso",
    "head",
    "sleeve",
    "hand",
    "thigh",
    "shin",
    "boot",
    "skirt",
    "silk",
    "strap",
    "felt",
]


@njit(cache=True, inline="always")
def survey(vertex, sheet):
    x, y, z = 0.0, 0.0, 0.0
    for i in range(3):
        x += vertex[i] * sheet[3 + i * 3]
        y += vertex[i] * sheet[4 + i * 3]
        z += vertex[i] * sheet[5 + i * 3]
    dx = 16.0 + 10.0 * x
    dy = 16.0 + 10.0 * y
    if dx < 0.0 or dy < 0.0 or dx > 32.0 or dy > 32.0:
        return 1000.0
    i, j = min(31, int(dx)), min(31, int(dy))
    n = 12 + 33 * i + j
    u, v = dx - i, dy - j
    a = sheet[n] * (1.0 - u) + u * sheet[n + 33]
    b = sheet[n + 1] * (1.0 - u) + u * sheet[n + 34]
    return z - ((1.0 - v) * a + v * b)


@njit(cache=True, parallel=True)
def scan(floors, points, joints, weights, transforms, groups, clothes, cuts):
    n = len(floors)
    gap = np.full((n, 11), 1000.0)
    ids = np.full((n, 11), -1, np.int32)
    for i in prange(n):
        row = floors[i]
        body = skin(points, joints, weights, transforms[i])
        for j in range(len(body)):
            g = groups[j]
            a = survey(body[j], row)
            if a < gap[i, g]:
                gap[i, g] = a
                ids[i, g] = j
        for k in range(len(cuts) - 1):
            for j in range(cuts[k], cuts[k + 1]):
                a = survey(clothes[i, j], row)
                if a < gap[i, k + 7]:
                    gap[i, k + 7] = a
                    ids[i, k + 7] = j - cuts[k]
    return gap, ids


def region(name):
    for i, b in enumerate(["Head", "Arm", "Hand", "UpLeg", "Leg", "Foot"]):
        if b in name:
            return i + 1
    return 6 if "Toe" in name else 0


def inspect(folder):
    tf, rest, _, _, names, (j, w), loops, m = source(folder, BIND)
    data = np.genfromtxt(folder / "flight.csv", names=True, delimiter=",")
    sheet = np.fromfile(folder / "footing.bin", "<f4").reshape(-1, 12 + 33 * 33)
    k = sheet[:, 0].astype(int) - 1
    assert len(data) == len(tf) and len(k) > 0 and np.all(np.diff(k) > 0)
    assert np.all(data["frame"][k] == sheet[:, 0])

    def load(name, count):
        return np.memmap(folder / (name + ".bin"), "<f4", "r").reshape(-1, count, 3)

    h = load("seams", 1863)
    s = load("silk", 630)
    group = np.array([region(label) for label in names], np.int32)[j[:, 0]]
    clearance = []
    indices = []
    for start in range(0, len(k), 512):
        batch = slice(start, start + 512)
        a = k[batch]
        shapes = [h[a], s[a], loops[a], felt(folder, m[a], a)]
        f = np.concatenate(shapes, axis=1).astype(np.float32)
        cuts = np.cumsum([0] + [q.shape[1] for q in shapes])
        gap, idx = scan(sheet[batch], rest, j, w, tf[a], group, f, cuts)
        clearance.append(gap)
        indices.append(idx)
    values = 1000.0 * np.concatenate(clearance)
    ids = np.concatenate(indices)
    np.savez_compressed(
        folder / "footing.npz", frames=k + 1, parts=PARTS, gap=values, ids=ids
    )
    summary = {}
    for title, mask in [
        ("all", np.ones(len(k), bool)),
        ("fall", np.isin(data["travel"][k], (3, 4))),
    ]:
        if not mask.any():
            continue
        print(
            title,
            np.sum(mask),
            "samples  /  mm below or above ground, count below -10 and -35, worst frame",
        )
        q = values[mask]
        seen = {}
        for i, name in enumerate(PARTS):
            cols = q[:, i]
            keep = cols < 9.0e5
            if np.any(keep):
                seen[name] = {
                    "min_mm": round(float(np.min(cols)), 2),
                    "below10": int(np.sum(cols < -10.0)),
                    "below35": int(np.sum(cols < -35.0)),
                    "frame": int(k[mask][np.argmin(cols)] + 1),
                    "samples": int(np.sum(keep)),
                }
                print(f"{name:7}", *seen[name].values())
        summary[title] = seen
    (folder / "footing.json").write_text(json.dumps(summary, indent=2) + "\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path)
    inspect(parser.parse_args().folder)
