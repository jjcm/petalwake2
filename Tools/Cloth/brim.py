"""Check that the returning hat actually reaches its supporting glove.

Replay the full skinned right hand independently of FeltPalm.inl. The
closest pair of vertices gives an upper bound on the glove-to-felt gap.
Use the deformed brim, including its underside and the edge binding.
fit.py separately checks triangle intersections against the whole body.
"""

import argparse
import csv
import json
from pathlib import Path

import numpy as np
from body import BIND, felt, skin, source
from scipy.spatial import cKDTree


def report(directory):
    output = directory / "brim.json"
    output.unlink(missing_ok=True)
    csv_path = directory / "flight.csv"
    with csv_path.open() as stream:
        keys = next(csv.reader(stream))
    cols = ["frame", "take", "travel", "hat_catch", "hat_wear", "return_s"]
    log = np.genfromtxt(csv_path, delimiter=",", names=True,
                        usecols=[keys.index(c) for c in cols])
    # The palm catches the moving rim at 604 ms. The hand can slip out
    # once the head takes the load, 1266 ms into the return.
    held = np.flatnonzero((log["travel"] == 4) & (log["return_s"] >= .604)
                          & (log["return_s"] < 1.266))
    if not len(held) or np.min(log["hat_catch"][held]) < .999:
        raise ValueError("No valid catch in this replay")
    rig, rest, _, _, names, (bones, weights), _, modes = source(directory, BIND)
    if len(rig) != len(log) or not np.array_equal(log["frame"], np.arange(len(log)) + 1):
        raise ValueError("Glove scan and return times do not match")
    hand = np.char.startswith(names[bones[:, 0]], "RightHand")
    points, links, amounts = rest[hand], bones[hand], weights[hand]
    hat = np.fromfile(directory / "hat.bin", "<f4").reshape(-1, 3)
    radius = np.linalg.norm(hat[:, :2] + [1.6, 0.0], axis=1)
    seam = np.flatnonzero(np.isclose(radius, 12.1, atol=1e-4)
                          & np.isclose(hat[:, 2], 14.9))
    if len(seam) != 96:
        raise ValueError("Missing turned-in edge of hat")
    brim = (np.arange(len(radius)) < seam[0]) & (radius > 18.)
    gaps = []
    for start in range(0, len(held), 48):
        ids = held[start:start + 48]
        rims = felt(directory, modes[ids], ids)[:, brim]
        for i, rim in zip(ids, rims):
            glove = skin(points, links, amounts, rig[i])
            gaps.append(1000. * cKDTree(rim).query(glove)[0].min())
    worst = log[held[np.argmax(gaps)]]
    result = {
        "takes": len(np.unique(log["take"][held])),
        "samples": len(held),
        "glove_vertices": len(points),
        "rim_vertices": int(np.count_nonzero(brim)),
        "median_mm": round(float(np.median(gaps)), 2),
        "p95_mm": round(float(np.percentile(gaps, 95)), 2),
        "max_mm": round(float(np.max(gaps)), 2),
        "max_frame": int(worst["frame"]),
        "max_take": int(worst["take"]),
        "max_time": float(worst["return_s"]),
    }
    print(json.dumps(result))
    if not np.isfinite(gaps).all() or np.percentile(gaps, 95) > 18. or max(gaps) > 24.:
        raise ValueError("Check the gap between the fingers and the moving brim")
    output.write_text(json.dumps(result, indent=2) + "\n")
    return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    report(parser.parse_args().directory)
