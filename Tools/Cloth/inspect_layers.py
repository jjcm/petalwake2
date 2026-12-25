"""Measure intersections between the rendered scarf and overskirt.

Pass -WeaveProbe -SewReport with a study. With -SimOnly this also exercises
the clothing solver between captures, without the cost of drawing a valley.
We use the triangle indices of the shaded panels, including the split tips,
on the CPU side of the temporal motion-vector pass.
"""

import argparse
from pathlib import Path

import numpy as np
from inspect_silk import bounds, overlaps, pierce
from numba import njit, prange


def lattice(rows, cols, start, partition=8):
    # Groups of four consecutive quads in each row for the broad phase.
    num = np.arange(start, start + rows * cols).reshape(rows, cols)
    upper = num[:-1, :-1].reshape(-1)
    faces = (
        upper[:, None, None] + np.array([[0, cols + 1, cols], [0, 1, cols + 1]])
    ).reshape(-1, 3)
    assert len(faces) % partition == 0
    return faces.astype(np.int32)


@njit(cache=True)
def narrow(pos, faces, lo, hi, first, last, groups):
    # 88 rows of 12 silk triangles and 440 blocks of 8 skirt triangles.
    # Ignore adjacent pairs. Contact along a sewn edge is expected.
    hits = np.zeros((3, 22, 80), dtype=np.int32)
    for r in range(88, len(groups) - 1):
        for s in range(r + 1):
            if not overlaps(first, last, r, s):
                continue
            for i in range(groups[r], groups[r + 1]):
                a, b, c = faces[i]
                for j in range(groups[s], min(i, groups[s + 1])):
                    if not overlaps(lo, hi, i, j):
                        continue
                    d, e, f = faces[j]
                    if a in (d, e, f) or b in (d, e, f) or c in (d, e, f):
                        continue
                    if pierce(pos[a], pos[b], pos[c], pos[d], pos[e], pos[f]) or pierce(
                        pos[d], pos[e], pos[f], pos[a], pos[b], pos[c]
                    ):
                        k = (i - 1056) // 2
                        hits[min(2, s // 44), k // 80, k % 80] += 1
    return hits


@njit(cache=True, parallel=True)
def layers(silk, hem, faces, groups):
    result = np.empty((len(silk), 3, 22, 80), dtype=np.int32)
    for i in prange(len(silk)):
        p = np.concatenate((silk[i], hem[i])).astype(np.float64)
        lo, hi, first, last = bounds(p, faces, groups)
        result[i] = narrow(p, faces, lo, hi, first, last, groups)
    return result


def drape(directory):
    silk = np.memmap(directory / "silk.bin", "<f4", "r").reshape(-1, 630, 3)
    hem = np.memmap(directory / "seams.bin", "<f4", "r").reshape(-1, 23 * 81, 3)
    assert len(silk) == len(hem) and np.isfinite(hem).all() and np.isfinite(silk).all()
    faces = np.concatenate(
        [lattice(45, 7, 0), lattice(45, 7, 315), lattice(23, 81, 630)]
    )
    groups = np.concatenate(
        [np.arange(0, 1056, 12), np.arange(1056, len(faces) + 1, 8)]
    )
    m = layers(silk, hem, faces, groups)
    np.save(directory / "layers.npy", m)
    for j, name in enumerate(("short vs skirt", "long vs skirt", "skirt self")):
        per_frame = m[:, j].sum((1, 2))
        frames = np.flatnonzero(per_frame) + 1
        print(
            name,
            len(frames),
            "of",
            len(m),
            "frames, peak",
            max(per_frame),
            "pairs at",
            1 + per_frame.argmax() if len(frames) else "-",
        )
        if len(frames):
            print(" first", frames[:8], "last", frames[-1])
            loc = m[:, j].sum(0)
            for axis, label in [(0, "cols"), (1, "rows")]:
                density = loc.sum(axis)
                span = np.flatnonzero(density)
                print(
                    " ",
                    label,
                    span.min(),
                    "to",
                    span.max(),
                    "peak indices",
                    np.argsort(density)[::-1][:5],
                )
    return m


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("runs", type=Path, nargs="+")
    for directory in parser.parse_args().runs:
        print(directory)
        drape(directory)
