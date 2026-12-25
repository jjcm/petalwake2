"""Export the full skinned courier in the local walking frame, in metres."""

import argparse
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "Cloth"))
from body import BIND, skin, source


def printwalk(folder, out, take):
    d = np.genfromtxt(folder / "flight.csv", names=True, delimiter=",")
    frames, rest, _, _, _names, (joints, weights), _, _ = source(folder, BIND)
    k = np.flatnonzero(d["take"] == take)
    if (
        len(k) < 2
        or len(frames) != len(d)
        or np.any(d["travel"][k] != 5)
        or not np.all(d["deck"][k])
    ):
        raise ValueError("Expected a walk on the balcony")
    ground = np.memmap(folder / "cut.bin", "<f4", "r").reshape(-1, 390, 3)[k, 369, 2]
    if np.ptp(ground) > 0.0001:
        raise ValueError("Not a flat walk")
    out.mkdir(parents=True, exist_ok=True)
    result = np.lib.format.open_memmap(
        out / "walk.npy", mode="w+", dtype="<f4", shape=(len(k), len(rest), 3)
    )
    for i, index in enumerate(k):
        xyz = skin(rest, joints, weights, frames[index])
        xyz[:, 2] -= ground[i]
        result[i] = xyz
    result.flush()
    np.save(out / "walk_times.npy", d[k])
    print(
        out,
        result.shape,
        "floor",
        ground[0],
        "simulated Hz",
        round((len(k) - 1) / np.ptp(d["t"][k])),
    )
    print("height", (float(result[:, :, 2].min()), float(result[:, :, 2].max())))
    print("gait", np.round(d["gait"][k[::30]], 2))


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("folder", type=Path)
    ap.add_argument("out", type=Path)
    ap.add_argument("--take", type=int, default=0)
    args = ap.parse_args()
    printwalk(args.folder, args.out, args.take)
