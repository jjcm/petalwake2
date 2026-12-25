"""Refit rapid two-camera performances with smaller solver time steps.

Run from the capture checkout with motion/flex.py beside this script. AnyMove
penalises acceleration per *sample*. Subdivide the paths between detections
before fitting so a quick heel kick isn't mistaken for jitter. Keep every
observed frame and write the FK prediction only at those real timestamps.
No new samples enter the runtime clip. The original solve stays available for
reprojection and visual checks. The same subject and reader are required.
"""
import argparse
import json
import os
from pathlib import Path
import sys

import numpy as np
from flex import FLEX

sys.path.insert(0, str(Path.cwd()))
os.environ.setdefault("MOCAP_CREATURE", "assets/lark")
os.environ["CUDA_VISIBLE_DEVICES"] = ""
from mocap import solve


def split(a, rate):
    # Slope-limited cubic Hermite. Never invent a higher knee or a
    # deeper footfall between the two cameras' actual observations.
    slopes = np.diff(a, axis=0)
    m = np.zeros_like(a)
    m[0], m[-1] = slopes[0], slopes[-1]
    before, after = slopes[:-1], slopes[1:]
    np.divide(2 * before * after, before + after,
              out=m[1:-1], where=(before * after > 0.0))
    x = np.arange((len(a) - 1) * rate + 1)
    i = np.minimum(x // rate, len(a) - 2)
    t = (x / rate - i).reshape((-1,) + (1,) * (a.ndim - 1))
    f = t * t * (3 - 2 * t)
    return (a[i] * (1 - f) + a[i + 1] * f +
            t * (1 - t) * ((1 - t) * m[i] - t * m[i + 1]))


def refit(folder, rate):
    src = json.loads((folder / "motion.json").read_text())
    bones = json.loads(Path("assets/lark/rigged/rig_info.json").read_text())
    assert src["bones"] == [b["name"] for b in bones["bones"]]
    for bone in bones["bones"]:
        name = bone["name"].split("_", 1)[0]
        if name in FLEX:
            bone["limits_deg"][0] = FLEX[name]
    raw = np.load(folder / "det.npz", allow_pickle=False)
    assert list(raw["names"]) == src["joint_names"]
    assert not src["swaps"] and float(raw["fps"]) == src["fps"]
    d = {k: raw[k].copy() for k in ("front_uv", "side_uv", "front_conf", "side_conf")}
    if src["sync"]["front_shift_frames"] is not None:
        solve.align_views(d, src["joint_names"])
    data = {k: split(v, rate) for k, v in d.items()}
    for k in d:
        np.testing.assert_allclose(data[k][::rate], d[k], atol=1e-6)
    prediction = solve.fit(data, bones, log=False)
    out = {k: src[k] for k in ("fps", "sync", "swaps", "bones", "joint_names")}
    for key in ("euler", "joints", "trans"):
        out[key] = prediction[key][::rate].round(7).tolist()
    out["root_quat"] = solve.to_quat(prediction["root_rotmat"][::rate]).round(8).tolist()
    front, side = solve.project(solve.torch.as_tensor(prediction["joints"][::rate]))
    delta = front.numpy() - d["front_uv"]
    out["reproj_px"] = {
        "front": float(np.linalg.norm(delta, axis=2).mean()),
        "front_x_only": float(abs(delta[..., 0]).mean()),
        "side": float(np.linalg.norm(side.numpy() - d["side_uv"], axis=2).mean()),
    }
    out["substeps"] = rate
    path = folder.parents[1] / f"sub{rate}" / folder.name
    path.mkdir(exist_ok=True, parents=True)
    (path / "motion.json").write_text(json.dumps(out, separators=(",", ":")) + "\n")
    print(folder.name, rate, "profile", round(src["reproj_px"]["side"], 2),
          "to", round(out["reproj_px"]["side"], 2), "front x",
          round(out["reproj_px"]["front_x_only"], 2), flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--rate", type=int, choices=[2, 3, 4], default=3)
    parser.add_argument("folders", type=Path, nargs="+")
    args = parser.parse_args()
    for folder in args.folders:
        refit(folder, args.rate)
