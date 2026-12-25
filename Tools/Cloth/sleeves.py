"""Replay an in-game conversation against each resident's actual clothing.

Capture with -Study -NeighbourProbe -SleeveProbe. Export the seven FBX
bind meshes first using Tools/Cloth/bind.py and Blender. Scan each hand
against the rest of the skinned character excluding its own sleeve seam.
A triangle touching the far hand, a beard or a cap can indicate deliberate
contact. Inspect these in the corresponding numbered screenshots.
"""

import argparse
import json
from functools import lru_cache
from pathlib import Path

import numpy as np
from body import BIND, scan, skin, source, transforms, tree
from numba import njit, prange

NAMES = ["Briony", "Anja", "Oren", "Nils", "Rosa", "Kit", "Tilda"]


@lru_cache(maxsize=len(NAMES))
def prepare(bind):
    with np.load(bind) as b:
        v, w, faces = b["v"], b["w"], b["faces"]
        rest, labels = b["rest"], b["labels"]
    j = np.argsort(-w, axis=1)[:, : (w > 0).sum(1).max()]
    weight = np.take_along_axis(w, j, axis=1)
    owner = w[faces].sum(axis=1).argmax(axis=1)
    masks = {}
    if bind.name == "PipBind.npz":
        return rest, labels, v, j.astype(np.int32), weight, masks
    for part in ("Left", "Right"):
        # Several source rigs have a second thumb metacarpal without
        # a finger name. Include its skin in the same hand, checking it
        # against the other hand and all clothing just like the thumb.
        chain = np.char.startswith(labels, part + "Hand")
        delta = rest[None, :, :] - rest[chain, None, :]
        helper = np.char.startswith(labels, "Bone_") & (
            np.linalg.norm(delta, axis=2).min(0) < 0.05
        )
        hand = (chain | helper)[owner]
        forearm = labels[owner] == part + "ForeArm"
        body = ~hand & ~forearm
        # Compare disjoint regions. The cuff can share a few mixed
        # weights with the palm and should not be tested against itself.
        order, cuts = tree(v, faces[body])
        masks[part] = (
            faces[hand],
            faces[body][order],
            cuts,
            owner[hand],
            owner[body][order],
        )
    return rest, labels, v, j.astype(np.int32), weight, masks


@njit(cache=True, parallel=True)
def find(bind, joints, weights, frames, hand, other, cuts):
    hit = np.empty((len(frames), len(hand)), dtype=np.int32)
    for i in prange(len(frames)):
        pose = skin(bind, joints, weights, frames[i])
        hit[i] = scan(pose, hand, pose, other, cuts)
    return hit


def load(file, atelier):
    data = np.fromfile(file, dtype="<f4")
    n, actor = map(int, data[1:3])
    data = data.reshape(-1, 1 + 3 * n, 3)
    if (
        not np.all(data[:, 0, 0] == np.arange(len(data)))
        or not np.all(data[:, 0, 1:] == [n, actor])
        or not np.isfinite(data).all()
    ):
        raise ValueError("Broken pose sequence in " + str(file))
    name = "Pip" if actor == len(NAMES) else NAMES[actor]
    rest, labels, v, j, w, masks = prepare(atelier / (name + "Bind.npz"))
    table = np.genfromtxt(
        file.with_suffix(".csv"),
        delimiter=",",
        names=True,
        dtype=None,
        encoding="utf-8",
    )
    mapping = {str(a["name"]).casefold(): int(a["id"]) for a in table}
    ids = [mapping[label.casefold()] for label in labels]
    ordered = np.column_stack([table[k] for k in "xyz"])[np.argsort(table["id"])]
    error = np.abs(ordered[ids] - rest).max()
    if len(mapping) != n or len(set(ids)) != len(ids) or error > 1.0e-5:
        raise ValueError(f"Wrong source FBX for {file.name}, error {error:g}")
    t = transforms(data[:, 1:].reshape(len(data), n, 3, 3)[:, ids].astype(float))
    t[:, :, 3] -= np.einsum("jc,tjca->tja", rest, t[:, :, :3])
    return name, labels, v, j, w, t, masks


def inspect(file, atelier):
    if file.name == "outfit.bin":
        name = "Lark"
        t, *_ = source(file.parent, BIND)
        _, labels, v, j, w, masks = prepare(BIND)
    else:
        name, labels, v, j, w, t, masks = load(file, atelier)
    report = {"name": name, "frames": len(t)}
    for side, (hand, body, cuts, on_hand, on_body) in masks.items():
        hits = find(v, j, w, t, hand, body, cuts)
        count = (hits >= 0).sum(1)
        issue = np.flatnonzero(count)
        evidence = {}
        if len(issue):
            i, k = np.nonzero(hits >= 0)
            a, b = labels[on_hand[k]], labels[on_body[hits[i, k]]]
            for region in np.unique(b):
                indices = np.unique(i[b == region])
                evidence[str(region)] = {
                    "frames": indices.tolist(),
                    "bones": np.unique(a[b == region]).tolist(),
                }
            print(
                name,
                side,
                f"{len(issue)} frames {issue.min()}..{issue.max()} peak {count.max()} at {count.argmax()}",
                " ".join(evidence),
            )
        report[side] = {
            "hand_faces": len(hand),
            "body_faces": len(body),
            "pierced_frames": len(issue),
            "peak": int(count.max()),
            "contacts": evidence,
        }
    return report


def run(directory, atelier, rider=False):
    files = (
        [directory / "outfit.bin"] if rider else sorted(directory.glob("speaker-*.bin"))
    )
    reports = {p.stem: inspect(p, atelier) for p in files}
    if not reports:
        raise ValueError("No speaker poses. Record the study with -SleeveProbe")
    frames = sum(r["frames"] for r in reports.values())
    totals = sum(
        r[s]["pierced_frames"] for r in reports.values() for s in ("Left", "Right")
    )
    output = "rider_gloves.json" if rider else "sleeves.json"
    (directory / output).write_text(json.dumps(reports, indent=2) + "\n")
    print(
        directory.name,
        "frames",
        frames,
        "hands with contacts across all frames",
        totals,
    )
    return totals


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folders", type=Path, nargs="+")
    parser.add_argument(
        "--atelier", type=Path, default=Path(__file__).with_name("Forms")
    )
    parser.add_argument(
        "--rider",
        action="store_true",
        help="Check Lark instead, recorded with -FitProbe",
    )
    parser.add_argument("--strict", action="store_true")
    args = parser.parse_args()
    contacts = sum(
        run(directory, args.atelier, args.rider) for directory in args.folders
    )
    if args.strict and contacts:
        raise ValueError("Hand contacts require inspection")
