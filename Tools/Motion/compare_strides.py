"""Verify the same recorded rider motion before and after installation.

Pass two Tools/verify.sh results folders containing the strides check.
Each take ends on its last measured frame. One extra export tick at
the end of the study is included in file hashes but excluded from totals.
"""
import argparse
import csv
import hashlib
import json
from pathlib import Path

import numpy as np


def checksum(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def compare(first, second, hz):
    hashes = {}
    files = ["takes.csv", "strides.json", "stature.csv", "outfit.bin",
             "seams.bin", "silk.bin", "shaft.bin", "footing.bin", "hat.bin", "cut.bin"]
    if hz == 60:
        files.append("gallop.json")
    for filename in files:
        digest = checksum(first / filename)
        if not (first / filename).stat().st_size or digest != checksum(second / filename):
            raise ValueError(f"{hz} Hz, missing or different data in {filename}")
        hashes[filename] = digest

    study = json.loads((first / "strides.json").read_text())
    with (first / "takes.csv").open() as stream:
        takes = list(csv.DictReader(stream))
    frames = sum(int(t["warmup"]) + int(t["frames"]) for t in takes)
    if (study["hz"], study["takes"], study["samples"]) != (hz, len(takes), frames):
        raise ValueError(f"{hz} Hz, incomplete stride study")

    # OutfitProbe.h records a frame header, three vectors per joint, five
    # hat controls and the satchel straps. Check frame order and all sizes
    # independently of the digest so two truncated recordings cannot pass.
    pose = np.memmap(first / "outfit.bin", dtype="<f4", mode="r").reshape(frames + 1, -1, 3)
    with (first / "stature.csv").open() as stream:
        joints = len(list(csv.DictReader(stream)))
    straps = int(pose[0, 0, 2])
    if (joints < 1 or straps < 1 or pose.shape[1] != 6 + joints * 3 + straps
            or not np.array_equal(pose[:, 0, 0], np.arange(1, frames + 2))
            or not (pose[:, 0, 1] == joints).all() or not (pose[:, 0, 2] == straps).all()
            or not np.isfinite(pose).all()):
        raise ValueError(f"{hz} Hz, invalid pose trace")
    for filename, vectors in (("seams.bin", 23 * 81), ("silk.bin", 630), ("shaft.bin", 3)):
        if (first / filename).stat().st_size != (frames + 1) * vectors * 12:
            raise ValueError(f"{hz} Hz, wrong length of {filename}")
    return dict(takes=len(takes), frames=frames, joints=joints, sha256=hashes)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("packaged", type=Path)
    parser.add_argument("installed", type=Path)
    args = parser.parse_args()
    if args.packaged.samefile(args.installed):
        parser.error("Pass two different runs")
    rates = {}
    for hz in (30, 60, 120, 240):
        name = f"strides{hz}"
        rates[hz] = compare(args.packaged / name, args.installed / name, hz)
    print(json.dumps(dict(matched_frames=sum(item["frames"] for item in rates.values()),
                          rates=rates), indent=2, allow_nan=False))
