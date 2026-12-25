"""Detect a low-resolution face atlas at the start of the Briony close-up.

This uses two different regions of the same colour map. Its coarsest mips
lose both the saturated red of the neckerchief and the blue of the bib.
The windows are specific to the locked 1536 x 864 hatbow camera.
"""
import argparse
import hashlib
import json
from pathlib import Path

import numpy as np
from PIL import Image


def measure(path):
    with Image.open(path) as frame:
        if frame.size != (1536, 864):
            raise ValueError("Use the fixed 1536 x 864 hatbow camera")
        rgb = np.asarray(frame.convert("RGB"), dtype=np.int16)
    neck = rgb[235:362, 694:840]
    bib = rgb[343:490, 696:839]
    red = (neck[:, :, 0] - neck[:, :, 1] > 122).mean()
    blue = ((bib[:, :, 2] - bib[:, :, 0] > 31) & (bib[:, :, 1] < 128)).mean()
    return round(float(red), 4), round(float(blue), 4)


def report(folder):
    shots = sorted(folder.glob("study-*.png"))
    if len(shots) != 93 or any(p.stem != f"study-{i:05d}" for i, p in enumerate(shots)):
        raise ValueError("Incomplete close-up sequence")
    # Once she bows the scarf descends out of the sampling window.
    colours = np.asarray([measure(p) for p in shots[:42]])
    ready = (colours[:, 0] > .098) & (colours[:, 1] > .097)
    frames = np.where(ready)[0]
    return {
        "images": len(shots),
        "frame_zero_sha256": hashlib.sha256(shots[0].read_bytes()).hexdigest(),
        "first_resolved_frame": int(frames[0]) if len(frames) else None,
        "unresolved": np.where(~ready)[0].tolist(),
        "checked": len(colours),
        "red_blue_frame_zero": colours[0].tolist(),
        "red_blue_minimum": colours.min(axis=0).tolist(),
    }


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path)
    parser.add_argument("--report", action="store_true", help="Inspect an earlier capture without gating")
    args = parser.parse_args()
    data = report(args.folder)
    print(data)
    if not args.report:
        if data["unresolved"]:
            raise ValueError("The resident's colour map is missing detail in the first 42 frames")
        (args.folder / "portrait.json").write_text(json.dumps(data, indent=2) + "\n")
