"""Replay both sets of jacket weights on exactly the same recorded Kit poses.

Use the first Snowcap recipient file from a -FittingRoom capture. For the
original arms-up pose use the archived snowthanks performance. The current
Snowcap applause uses the same skeleton with a different performance.
"""

import argparse
import json
import sys
from hashlib import sha256
from itertools import pairwise
from pathlib import Path

import numpy as np
from test_coat import FORMS, inspect

sys.path.insert(0, str(FORMS.parent))
from sleeves import load, skin


def replay(clip, forms):
    actor, labels, v, joints, weights, frames, _ = load(clip, forms)
    if actor != "Kit":
        raise ValueError("Use the Kit capture from Snowcap")
    x, y, z = v.T
    # Both front pocket flaps and adjoining material in bind space.
    # Subtract motion of the pelvis so a lean or a bounce does not read
    # as a pocket following the gloves.
    side = np.abs(y + .01)
    patch = (z > -.056) & (z < .066) & (x > .018) & (side > .092) & (side < .181)
    if patch.sum() != 292:
        raise ValueError("Recheck the measured pocket patch on the new topology")
    cloth = np.array([skin(v[patch], joints[patch], weights[patch], f) for f in frames])
    hips = frames[:, list(labels).index("Hips")]
    height = np.einsum("tpa,ta->tp", cloth - hips[:, None, 3], hips[:, 2])
    rise = 1000 * (height - z[None, patch])
    with np.load(forms / "KitBind.npz") as rig:
        forearms = rig["w"][patch][:, np.char.endswith(labels, "ForeArm")]
    if not np.isfinite(rise).all():
        raise ValueError("Invalid pocket pose")
    return {
        "vertices": int(patch.sum()),
        "max_forearm_weight": round(float(forearms.max()), 6),
        "largest_lift_mm": round(float(rise.max()), 2),
        "frame_of_largest_lift": int(rise.max(1).argmax()),
        "peak_lift_by_frame_mm": np.round(rise.max(1), 2).tolist(),
    }


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("recording", type=Path)
    p.add_argument("--before", type=Path)
    p.add_argument("--applause", type=Path, help="Clap markers from the same recorded performance")
    args = p.parse_args()
    # Check identical rest positions and topology on an A/B comparison.
    inspect("Kit", FORMS, args.before)
    report = {"pose_sha256": sha256(args.recording.read_bytes()).hexdigest(),
              "measure": "Maximum vertical displacement in the pelvis frame of the two pocket patches",
              "frame_origin": 0, "tailored": replay(args.recording, FORMS)}
    if args.before:
        report["original"] = replay(args.recording, args.before)
    if report["tailored"]["max_forearm_weight"] > .00001:
        raise ValueError("An arm still moves the pocket")
    if args.applause is not None:
        clap = json.loads(args.applause.read_text())["Kit"]
        marks = clap["picture_frames"]
        if len(marks) != 5 or any(b <= a for a, b in pairwise(marks)):
            raise ValueError("Expected five contacts in time order")
        # Kit is the first take. Check the marker file is from the
        # same shot and listener, then measure the opening as well
        # as the instants where the hands are closest.
        if args.applause.parent.resolve() != args.recording.parent.resolve() or args.recording.stem != "speaker-00-5":
            raise ValueError("Use the first take from the same applause capture")
        report["contact_frames"] = marks
        for key in ("original", "tailored"):
            if key in report:
                values = report[key]
                lift = values["peak_lift_by_frame_mm"]
                values["clap_lift_mm"] = [lift[i] for i in marks]
                values["max_lift_during_claps_mm"] = max(lift[marks[0]:marks[-1]+1])
        if report["tailored"]["max_lift_during_claps_mm"] > 12.:
            raise ValueError("Kit’s pockets rise by more than 12 mm during applause")
    print(json.dumps(report, indent=2))
