"""Measure the scarf and skirt against the flexing felt and leather.

Use on a run with -FitProbe -WeaveProbe. Each garment is checked at its
shaded resolution. The hat includes the feather and stitching. For the
straps this test covers the leather panel, excluding buckles and thread.
"""

import argparse
import json
from pathlib import Path

import numpy as np
from body import BIND, garments, scan, source, tree
from numba import njit, prange


@njit(cache=True, parallel=True)
def touch(xyz, tri, other, faces, cuts):
    found = np.empty((len(xyz), len(tri)), dtype=np.int32)
    for k in prange(len(xyz)):
        found[k] = scan(xyz[k], tri, other[k], faces, cuts)
    return found


def check(folder, strict=True):
    output = folder / "accessories.json"
    output.unlink(missing_ok=True)
    _, _, _, _, _, _, straps, movement = source(folder, BIND)
    count = len(straps)
    results = {}
    indices = {}
    panels = ("short", "long", "skirt")
    for start in range(0, count, 64):
        f = np.arange(start, min(start + 64, count))
        groups = garments(folder, straps, movement, f, True)
        layers = {key: (points.astype(float), tri) for key, points, tri in groups}
        xyz = np.concatenate([layers[k][0] for k in panels], axis=1)
        if start == 0:
            vert = np.cumsum([0] + [layers[k][0].shape[1] for k in panels])
            split = np.cumsum([len(layers[k][1]) for k in panels])[:-1]
            t = np.vstack(
                [layers[key][1] + offset for key, offset in zip(panels, vert[:-1])]
            )
        for name in ("felt", "straps"):
            points, faces = layers[name]
            if start == 0:
                # Partition the hat in its own frame. Refit on each
                # pose to account for deformation, rotation and scale.
                if name == "felt":
                    template = np.fromfile(folder / "hat.bin", "<f4").reshape(-1, 3)
                else:
                    template = straps[0]
                order, leaves = tree(template, faces)
                indices[name] = order, leaves, faces[order]
            order, leaves, tri = indices[name]
            hits = touch(xyz, t, points, tri, leaves)
            for piece, contacts in zip(panels, np.split(hits, split, axis=1)):
                label = piece + "_" + name
                if start == 0:
                    results[label] = np.zeros((count, contacts.shape[1]), np.int32)
                results[label][f] = np.where(contacts < 0, -1, order[contacts])
    summary = {"samples": count, "crossing_frames": {}, "first_contacts": {}}
    for key, hits in results.items():
        frames = np.flatnonzero(np.any(hits >= 0, axis=1))
        summary["crossing_frames"][key] = len(frames)
        if len(frames):
            summary["first_contacts"][key] = (frames[:12] + 1).tolist()
    print(json.dumps(summary, indent=2))
    cache = folder / "accessories.npz"
    cache.unlink(missing_ok=True)
    if summary["first_contacts"]:
        np.savez_compressed(cache, **results)
        if strict:
            raise ValueError("Garment pierced hat or leather")
    output.write_text(json.dumps(summary, indent=2) + "\n")
    return summary


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path, nargs="+")
    parser.add_argument(
        "--report",
        action="store_true",
        help="save the report even when a crossing is found",
    )
    options = parser.parse_args()
    for directory in options.folder:
        check(directory, not options.report)
