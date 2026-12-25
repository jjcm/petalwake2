"""Check Pip's four takeoffs and three jumps down on the delivery run.

Use the postrun study with -CastProbe. Prevent tunnelling between animation
samples by testing the interpolated body and paw paths in the moving pad
frame. These are linear substeps between recorded poses, not extra renders.
"""

import argparse
import json
from pathlib import Path

import numpy as np
from contact import PARTS, broom_frame, clearance_report, load

SUBSTEPS = 16


def leaps(data):
    ticks = data["tick"]
    if not np.array_equal(ticks, np.arange(1, len(ticks) + 1)):
        raise ValueError("Missing or reordered poses")
    xyz = np.stack([
        np.stack([data[f"{part}_{axis}"] for axis in "xyz"], axis=1)
        for part in PARTS
    ], axis=1)
    local = broom_frame(data, xyz)
    radii = np.array(list(PARTS.values()))
    hop, weight = data["hop"], data["boarding"]
    starts = np.flatnonzero(np.diff(hop) < 0)
    if len(starts) != 7:
        raise ValueError(f"Expected seven leaps, observed {len(starts)}")
    reports = []
    for number, start in enumerate(starts):
        rest = np.flatnonzero(hop[start + 1:] == 1)
        if not len(rest):
            raise ValueError("Unfinished leap")
        end = start + 1 + rest[0]
        direction = number % 2
        if weight[start] != direction or weight[end] != 1 - direction:
            raise ValueError("Leap did not transfer weight to its destination")
        t = np.arange((end - start) * SUBSTEPS + 1) / SUBSTEPS + start
        left = np.minimum(t.astype(int), end - 1)
        f = (t - left)[:, None, None]
        centers = local[left] + (local[left + 1] - local[left]) * f
        support = np.interp(t, np.arange(start, end + 1), weight[start:end + 1])
        report = clearance_report(centers, support, t + 1, radii)
        for name, item in report.items():
            if item["inside_volume"]:
                raise ValueError(f"{item['closest_part']} overlaps {name} near frame "
                                 f"{item['closest_frame']} on leap {number + 1}")
        reports.append({
            "direction": "off" if direction else "on",
            "from": int(ticks[start]),
            "to": int(ticks[end]),
            "samples": len(t),
            "broom": report,
        })
    return reports


def check(folder):
    output = folder / "leaps.json"
    output.unlink(missing_ok=True)
    data = load(folder, "paws")
    motions = leaps(data)
    minimum = min(c["minimum_ratio"] for m in motions for c in m["broom"].values())
    result = {
        "frames": len(data),
        "substeps": SUBSTEPS,
        "minimum_ratio": minimum,
        "leaps": motions,
    }
    print(f"{folder.name}  {len(motions)} leaps  {sum(m['samples'] for m in motions)} samples  "
          f"minimum clearance ratio {minimum:.4f}")
    output.write_text(json.dumps(result, indent=2) + "\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("folders", nargs="+", type=Path)
    for path in parser.parse_args().folders:
        check(path)
