"""Check a real-time swim, a fast approach and a quiet return at Kingfisher Lodge.

Use -BroodProbe with the understorypond study. No fixed frame counts:
include warmup frames and compare the motion against the simulation clock.
"""
import argparse
import json
from pathlib import Path

import numpy as np


def require(ok, message):
    if not ok:
        raise ValueError(message)


def inspect(folder):
    a = np.atleast_1d(np.genfromtxt(folder / "paddling.csv", delimiter=",", names=True))
    require(len(a) and len(a) % 5 == 0 and np.isfinite(a.view(float)).all(), "Missing or damaged brood probe")
    a = a.reshape(-1, 5)
    for field in ("frame", "take", "age", "alarm"):
        require(np.all(a[field] == a[field][:, :1]), f"Unsynchronised birds in {field}")
    require(np.all(a["bird"] == np.arange(5)), "Missing or repeated member of the family")
    hen = a[:, 0]
    dt = np.diff(hen["age"])
    require(np.all(np.diff(hen["frame"]) == 1) and np.all((dt > 0.) & (dt < .05)), "Swimming discontinuity")
    watch, pass_by, after = [hen["take"] == i for i in range(3)]
    require(watch.sum() > 1 and pass_by.sum() > 1 and after.sum() > 1, "Incomplete encounter")
    require(hen["age"][watch][-1] > 8. and np.ptp(hen["age"][after]) > 5., "Observation period too short")
    hint = hen["alarm"]
    require(hint[watch].max() < .001 and hint[pass_by].max() > .60 and hint[after][-1] < .005,
            "Incorrect response to the approaching and departing broom")
    require(hen["speed"][pass_by].max() > 1.35 * hen["speed"][watch].max(), "Hen did not accelerate")

    def length(vector):
        return np.linalg.norm(vector, axis=-1)

    pos = np.stack((a["x"], a["y"]), axis=-1)
    speed = length(np.diff(pos, axis=0)) / dt[:, None]
    span = np.ptp(pos, axis=0)
    yaw = np.abs(np.diff(np.unwrap(a["yaw"], axis=0), axis=0)) / dt[:, None]
    require(np.all(span > 1.5) and speed.max() < 3.85 and yaw.max() < 7.5,
            "Stuck, jumping or spinning at the waterline")
    require(np.all((a["scale"] > .90) & (a["scale"] < 1.18)), "Bad bird scale")
    margin = a["scale"] * np.array([.284] + [.087] * 4)
    pairs = length(pos[:, None] - pos[:, :, None])
    clearance = pairs - margin[:, None, :] - margin[:, :, None] + np.eye(5)[None] * 100.
    require(clearance.min() > -.01, "Body centres crossed the swimming separation limit")
    require(pairs[:, 0].max() < 2.6 and pairs[after, 0][-1].max() < 1.76, "Lost a chick")
    require(a["depth"].min() > 1. and np.allclose(a["z"], a["level"]), "Outside the pool")
    belly = (a["level"] - a["belly"]) / a["scale"]
    require(np.all((belly[:, 0] > .046) & (belly[:, 0] < .113)) and
            np.all((belly[:, 1:] > .019) & (belly[:, 1:] < .056)), "Bird lifted clear or sank")
    require(np.all(a["dip"].max(0) > .50) and np.all(np.ptp(a["look"], axis=0) > .52)
            and np.all(np.ptp(a["roll"], axis=0) > .036), "Inactive head or body")
    result = dict(birds=5, frames=len(a), seconds=round(float(hen["age"][-1]), 3),
                  fastest_m_s=round(float(speed.max()), 3),
                  peak_response=round(float(hint.max()), 4),
                  final_response=round(float(hint[after][-1]), 5),
                  min_water_m=round(float(a["depth"].min()), 3),
                  min_margin_mm=round(1000. * float(clearance.min()), 2),
                  max_follow_m=round(float(pairs[:, 0].max()), 3))
    (folder / "swimming.json").write_text(json.dumps(result, indent=2) + "\n")
    print(f"Verified {len(a)} frames of five swimming birds, "
          f"{result['max_follow_m']} m maximum separation from the hen. Low pass and regroup passed.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path)
    inspect(parser.parse_args().folder)
