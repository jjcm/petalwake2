"""Run AnyMove's two-view joint reader and constrained sequence fit on locally filmed cues.

Run from the pinned AnyMove checkout. Lark and the neighbours have matching labels,
limb paint, camera calibration and axes. Train that reader once on a mixed set of skins.
Fit each actor using their own armature lengths. Keep the label order and transforms of
each original rig for the final in-game retarget.
"""
import argparse
import json
import os
from pathlib import Path
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

import cv2
import numpy as np

sys.path.insert(0, str(Path.cwd()))


def fit(folder):
    role = folder.parents[1].name
    env = dict(os.environ, OMP_NUM_THREADS="1", OPENBLAS_NUM_THREADS="1",
               CUDA_VISIBLE_DEVICES="", MOCAP_CREATURE="assets/"+role)
    script = [sys.executable, "-m", "mocap.solve", str(folder/"det.npz"),
              f"assets/{role}/rigged/rig_info.json",str(folder/"motion.partial")]
    with (folder/"fit.log").open("w") as log:
        result = subprocess.run(script, env=env, stdout=log, stderr=subprocess.STDOUT)
    if result.returncode != 0:
        raise RuntimeError("Solve failed, see "+str(folder/"fit.log"))
    (folder/"motion.partial").replace(folder/"motion.json")
    motion = json.loads((folder/"motion.json").read_text())
    errors = motion["reproj_px"]
    agree = motion["sync"]
    print(f"Fit {role:8} {folder.name:12} front x {errors['front_x_only']:5.1f} px, "
          f"side {errors['side']:5.1f} px, height gap {agree['mean_height_gap_px']:5.1f} px",flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reader",choices=["lark","pip"])
    parser.add_argument("videos",nargs="+",type=Path)
    parser.add_argument("--workers",type=int,default=4)
    parser.add_argument("--force",action="store_true")
    parser.add_argument("--output",default="clips")
    parser.add_argument("--model",type=Path)
    args = parser.parse_args()
    os.environ["MOCAP_CREATURE"] = "assets/"+args.reader
    from mocap import detect, layout
    cv2.setNumThreads(2)
    model,names = detect.load(str(args.model or Path("runs")/args.reader/"reader.pt"))
    with ThreadPoolExecutor(args.workers) as pool:
        jobs = []
        for path in args.videos:
            role = path.parents[1].name
            assert (role=="pip") == (args.reader=="pip")
            folder = path.parents[1]/args.output/path.stem
            if not args.force and (folder/"motion.json").exists():
                continue
            folder.mkdir(parents=True,exist_ok=True)
            rig = json.loads((Path("assets")/role/"rigged/rig_info.json").read_text())
            assert names == [kp["name"] for kp in rig["keypoints"]]
            assert layout.W_FRONT == rig["layout"]["W_FRONT"]
            assert layout.M_PER_PX == rig["layout"]["M_PER_PX"]
            assert layout.GROUND_V == rig["layout"]["GROUND_V"]
            cue = json.loads(path.with_suffix(".json").read_text())
            ref = cv2.imread(str(path.parents[1]/"ref"/cue.get("ref","ref.png")))[...,::-1]
            frames,fps = detect.read_frames(str(path))
            assert len(frames)==cue.get("frames",124) and abs(fps-24)<1.e-4
            matrix = detect.calibrate(frames[0],ref)
            frames = np.stack([cv2.warpAffine(f,matrix,(layout.W,layout.H),flags=cv2.INTER_AREA) for f in frames])
            front,fc = detect.run(model,frames[:,:,:layout.W_FRONT],bs=16)
            side,sc = detect.run(model,frames[:,:,layout.W_FRONT:],bs=16)
            np.savez(folder/"det.npz",front_uv=front,side_uv=side,front_conf=fc,side_conf=sc,
                     fps=fps,names=np.array(names),calib=matrix)
            print(f"Read {role:8} {folder.name:12} {len(frames)} frames, confidence {fc.mean():.2f}/{sc.mean():.2f}",
                  flush=True)
            jobs.append(pool.submit(fit,folder))
            detect.overlay(frames,front,side,fc,names,str(folder/"overlay.mp4"),fps)
        for job in jobs:
            job.result()


if __name__=="__main__":
    main()
