"""Second fit for deeper poses. Run in the same AnyMove checkout as capture.py.

The random-pose distribution in bind.py is deliberately conservative. A
squat or a very fast stride can use more flexion relative to a tilted pelvis.
Refit against the exact same 2D observations with wider sagittal limits.
Each result records the rig used. Source weights and first fits are untouched.
"""

from __future__ import annotations

import argparse
import json
import os
from pathlib import Path
import subprocess
import sys

FLEX = {
    "upperarm": (-134, 62),
    "forearm": (-139, 7),
    "hand": (-56, 62),
    "thigh": (-125, 41),
    "shin": (-3, 136),
    "hpaw": (-43, 54),
}


def second(take: Path, folder: str):
    role = take.parents[1].name
    if role == "pip":
        raise ValueError("Flex uses the human armature.")
    rig = json.loads((Path("assets") / role / "rigged/rig_info.json").read_text())
    for bone in rig["bones"]:
        name = bone["name"].split("_", 1)[0]
        if name in FLEX:
            bone["limits_deg"][0] = FLEX[name]
    dest = take.parents[1] / folder / take.name
    dest.mkdir(parents=True, exist_ok=True)
    spec = dest / "extended.json"
    spec.write_text(json.dumps(rig))
    raw = take / "det.npz"
    solution = dest / "motion.partial"
    env = dict(
        os.environ,
        MOCAP_CREATURE="assets/" + role,
        CUDA_VISIBLE_DEVICES="",
        OMP_NUM_THREADS="1",
        OPENBLAS_NUM_THREADS="1",
    )
    with (dest / "fit.log").open("w") as log:
        subprocess.run(
            [sys.executable, "-m", "mocap.solve", raw, spec, solution],
            check=True,
            env=env,
            stdout=log,
            stderr=subprocess.STDOUT,
        )
    solution.replace(dest / "motion.json")

    def errors(root):
        return json.loads((root / "motion.json").read_text())["reproj_px"]["side"]

    print(
        f"{role} {take.name}: profile {errors(take):.3f} to {errors(dest):.3f} px",
        flush=True,
    )


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("takes", type=Path, nargs="+")
    parser.add_argument("--to", default="flex")
    args = parser.parse_args()
    for take in args.takes:
        second(take, args.to)
