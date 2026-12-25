"""Prepare simultaneous full and wrist cameras from a resident pose capture.

Pass an editor -FittingRoom rehearsal or a Shipping -SleeveProbe study.
Store only the transforms, the camera target and the source signatures.
Do not invent intermediate poses or recalculate the wrist rotation.
"""

import argparse
import hashlib
import sys
from pathlib import Path

import numpy as np
from scipy.ndimage import gaussian_filter1d

CLOTH = Path(__file__).resolve().parents[1] / "Cloth"
sys.path.insert(0, str(CLOTH))
from sleeves import load, prepare


def prepare_pose(path, out, side):
    name, labels, _, _, _, frame, _ = load(path, CLOTH / "Forms")
    bind = CLOTH / "Forms" / (name + "Bind.npz")
    rest = prepare(bind)[0]
    # Position the close camera between the heel of the palm and
    # the ends of the fingers. Smooth the camera only.
    ids = [
        labels.tolist().index(side + "Hand" + joint)
        for joint in ("", "Middle2", "Index2", "Ring2", "Pinky2")
    ]
    targets = np.einsum("ij,tijk->tik", rest[ids], frame[:, ids, :3]) + frame[:, ids, 3]
    aim = gaussian_filter1d(targets.mean(1), 3.2, axis=0, mode="nearest")
    out.mkdir(exist_ok=True, parents=True)
    dest = out / (
        name + path.stem.removeprefix("speaker").split("-")[1] + side + ".npz"
    )
    np.savez_compressed(
        dest,
        name=name,
        side=side,
        aim=aim,
        pose=frame.astype("<f4"),
        source=hashlib.sha256(path.read_bytes()).hexdigest(),
        model=hashlib.sha256(bind.read_bytes()).hexdigest(),
    )
    print(name, len(frame), dest)


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("out", type=Path)
    p.add_argument("samples", nargs="+", type=Path)
    p.add_argument("--side", choices=("Right", "Left"), default="Right")
    parsed = p.parse_args()
    for sample in parsed.samples:
        prepare_pose(sample, parsed.out, parsed.side)
