"""Classify the crossings reported by body.py --hat.

There are two intentional joins to the skinned artwork. The top of the
skirt is tucked under the coat and the hat fits over the roots of the
hair. Keep both counts in the report. A hand at the belt or a boot at
the lining still fails the test. All distances here are model coordinates
before applying the hat's scale. Match the topology in Courier.cpp.
"""

import argparse
import json
from pathlib import Path

import numpy as np


def inner_felt(directory):
    vertices = np.fromfile(directory / "hat.bin", "<f4").reshape(-1, 3)
    indices = np.fromfile(directory / "hat_faces.bin", "<i4").reshape(-1, 3)
    radius = np.linalg.norm(vertices[:, :2] + [1.6, 0.0], axis=1)
    # The last ring of the turned-in edge is also the last geometry
    # before the crown. The feather and ribbon follow the crown.
    rim = np.flatnonzero(
        np.isclose(radius, 12.1, atol=1e-4) & np.isclose(vertices[:, 2], 14.9)
    )
    if len(rim) != 96:
        raise ValueError("Hat lining topology changed")
    crown = np.flatnonzero(indices.min(1) > rim[-1])[0]
    # Exclude even a partially exposed triangle from the inner join.
    return (np.arange(len(indices)) < crown) & (radius[indices].max(1) < 19.6)


def classify(directory, strict=True):
    output = directory / "outfit.json"
    output.unlink(missing_ok=True)
    f = np.genfromtxt(directory / "flight.csv", delimiter=",", names=True)
    data = np.load(directory / "fit_hat.npz", allow_pickle=False)
    ticks = data["ticks"]
    count = len(f)
    if not np.array_equal(ticks, np.arange(count)):
        raise ValueError("Costume scan is incomplete")
    if not np.array_equal(f["frame"], ticks + 1):
        raise ValueError("Outfit and flight samples are out of step")
    groups = data["groups"].tolist()
    if groups != ["short", "long", "skirt", "straps", "felt"]:
        raise ValueError("Missing garment in bind scan")
    inside = inner_felt(directory)
    sizes = data["counts"]
    if not np.array_equal(sizes, [528, 528, 3520, 704, len(inside)]):
        raise ValueError("Check garment topology against the updated model")
    hits = data["hits"]
    owners, names = data["own"], data["labels"]
    if (
        hits.shape != (count, sum(sizes))
        or np.min(hits) < -1
        or np.max(hits) >= len(owners)
        or len(owners) != data["source_triangles"]
    ):
        raise ValueError("Corrupt fit data")
    impact = np.isin(f["travel"], (3, 4))
    result = {
        "samples": count,
        "vertices": int(data["vertex_count"]),
        "triangles": len(owners),
        "bones": len(names),
        "impact_samples": int(impact.sum()),
        "triangle_counts": dict(zip(groups, sizes.tolist())),
        "joins": {},
        "contacts": {},
        "impact_contacts": {},
    }
    any_contact = np.zeros(count, dtype=bool)
    for name, layer in zip(groups, np.split(hits, np.cumsum(sizes)[:-1], axis=1)):
        frames, faces = np.nonzero(layer >= 0)
        # Each hit identifies the first pierced surface, by dominant joint.
        parts = owners[layer[frames, faces]]
        if name in ("skirt", "felt"):
            if name == "skirt":
                pins = faces < 2 * 80 * 2  # rows to v=.134 at the waistband
                body = ("Hips", "LeftUpLeg", "RightUpLeg", "Spine")
                label = "waistband"
            else:
                pins = inside[faces]
                body = ("Head", "BrowA", "BrowB")
                label = "hair_in_lining"
            allowed = np.flatnonzero(np.isin(names, body))
            attached = pins & np.isin(parts, allowed)
            result["joins"][label] = len(np.unique(frames[attached]))
            frames = frames[~attached]
        touched = np.unique(frames)
        result["contacts"][name] = len(touched)
        result["impact_contacts"][name] = int(impact[touched].sum())
        any_contact[touched] = True
    result["contact_frames"] = int(any_contact.sum())
    result["first_contacts"] = (np.flatnonzero(any_contact)[:16] + 1).tolist()
    print(json.dumps(result, indent=2))
    if strict:
        if not all(result["joins"].values()):
            raise ValueError("Lost contact at hat or waistband")
        if any_contact.any():
            raise ValueError("Unexpected crossings with the moving character")
    output.write_text(json.dumps(result, indent=2) + "\n")
    return result


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("paths", type=Path, nargs="+")
    p.add_argument(
        "--report",
        action="store_true",
        help="record contacts during development without enforcing a clean result",
    )
    args = p.parse_args()
    for path in args.paths:
        classify(path, not args.report)
