"""Check the actual triangulated silk surface, after cubic sampling, body
clearance and tailoring. Requires -SewReport -SilkProbe and a proof folder.
"""

import argparse
from pathlib import Path

import numpy as np
from numba import njit, prange


@njit(inline="always")
def det(a, b, c):
    return (
        a[0] * (b[1] * c[2] - b[2] * c[1])
        - a[1] * (b[0] * c[2] - b[2] * c[0])
        + a[2] * (b[0] * c[1] - b[1] * c[0])
    )


@njit
def pierce(a, b, c, x, y, z):
    # Intersect three finite edges with the opposite triangle.
    u = y - x
    v = z - x
    for i in range(3):
        start = (a, b, c)[i]
        d = (b, c, a)[i] - start
        denom = det(d, u, v)
        if abs(denom) < 1.0e-14:
            continue
        t = det(x - start, u, v) / denom
        if t < 0.0 or t > 1.0:
            continue
        p = det(d, start - x, v) / denom
        q = det(d, u, start - x) / denom
        if p >= 0.0 and q >= 0.0 and p + q <= 1.0:
            return True
    return False


@njit
def overlaps(lo, hi, i, j):
    for axis in range(3):
        if lo[i, axis] > hi[j, axis] or lo[j, axis] > hi[i, axis]:
            return False
    return True


@njit(cache=True)
def conflicts(xyz, faces, lo, hi, first, last):
    hits = np.zeros((2, 44), dtype=np.int32)
    for r in range(88):
        for s in range(r, 88):
            if not overlaps(first, last, r, s):
                continue
            same = r // 44 == s // 44
            for i in range(12 * r, 12 * r + 12):
                a, b, c = faces[i]
                for j in range(max(i + 1, 12 * s), 12 * s + 12):
                    if not overlaps(lo, hi, i, j):
                        continue
                    d, e, f = faces[j]
                    if same and (a in (d, e, f) or b in (d, e, f) or c in (d, e, f)):
                        continue
                    if pierce(xyz[a], xyz[b], xyz[c], xyz[d], xyz[e], xyz[f]) or pierce(
                        xyz[d], xyz[e], xyz[f], xyz[a], xyz[b], xyz[c]
                    ):
                        hits[int(same), r % 44] += 1
    return hits


@njit(cache=True)
def bounds(p, faces, groups):
    first = np.empty((len(groups) - 1, 3), dtype=np.float64)
    last = np.empty_like(first)
    lo = np.empty((len(faces), 3), dtype=np.float64)
    hi = np.empty_like(lo)
    for j in range(len(groups) - 1):
        for axis in range(3):
            bottom, top = 1.0e20, -1.0e20
            for i in range(groups[j], groups[j + 1]):
                a, b, c = faces[i]
                v, w, x = p[a, axis], p[b, axis], p[c, axis]
                lo[i, axis] = min(v, w, x)
                hi[i, axis] = max(v, w, x)
                bottom = min(bottom, lo[i, axis])
                top = max(top, hi[i, axis])
            first[j, axis] = bottom
            last[j, axis] = top
    return lo, hi, first, last


@njit(cache=True, parallel=True)
def scarf_frames(raw, f, groups):
    result = np.empty((len(raw), 2, 44), dtype=np.int32)
    for i in prange(len(raw)):
        p = raw[i].astype(np.float64)
        lo, hi, first, last = bounds(p, f, groups)
        result[i] = conflicts(p, f, lo, hi, first, last)
    return result


def surfaces(folder):
    # The runtime uses Geo.quad(upper left, lower left, lower right,
    # upper right). Match the diagonal and brim cuts, including tip notches.
    grid = np.arange(2 * 45 * 7).reshape(2, 45, 7)
    faces = []
    for panel in grid:
        for row in panel[:-1]:
            for a in row[:-1]:
                faces.extend([[a, a + 8, a + 7], [a, a + 1, a + 8]])
    f = np.asarray(faces)
    raw = np.fromfile(folder / "silk.bin", "<f4").reshape(-1, 630, 3)
    return scarf_frames(raw, f, np.arange(89) * 12)


def describe(folder):
    log = np.genfromtxt(folder / "silk.csv", names=True, delimiter=",")
    assert np.isfinite(log.view(float)).all() and max(log["resets"]) == 0
    print(folder, len(log), "live samples")
    for key in [
        "ms",
        "stretch",
        "contact_mm",
        "proposal_mm",
        "accepted_mm",
        "reach_cm",
        "sway_cm",
    ]:
        print(f"{key:18}", np.percentile(log[key], [0, 50, 95, 100]).round(4))
    if (folder / "silk.bin").is_file():
        result = surfaces(folder)
        assert len(log) == len(result)
        for i, name in enumerate(["panel-panel", "self"]):
            per_frame = result[:, i, :].sum(1)
            frames = np.flatnonzero(per_frame)
            print(
                name,
                len(frames),
                "of",
                len(log),
                "frames, peak",
                max(per_frame),
                "triangle pairs at frame",
                per_frame.argmax() + 1,
            )
            if len(frames):
                ix = np.argsort(-result[:, i].sum(0))
                print(
                    " by row",
                    [
                        (int(j), int(result[:, i, j].sum()))
                        for j in ix[:8]
                        if result[:, i, j].sum()
                    ],
                    "first frames",
                    frames[:10] + 1,
                )
        np.save(folder / "panel_conflicts.npy", result)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("runs", type=Path, nargs="+")
    for run in parser.parse_args().runs:
        describe(run)
