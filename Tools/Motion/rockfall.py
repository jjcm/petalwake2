"""Replay actual ridge strikes with the full character and terrain probes.

The cheap flight survey identifies where an impact actually happened.
Keep the original clock offset for each strike so wind and body motion
agree with that flight, even though the uninteresting passes are skipped.
"""

import argparse
import csv
import itertools
import json
import math
import sys
from collections import Counter
from dataclasses import astuple, fields, replace
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from arrivals import cases
from studies import Shot, studies

DIRECTED = ("dive", "bank", "building", "shoulder", "cliff", "rib", "outcrop")
LEAP, FALL, RISE, WALK = 1, 3, 4, 5


def flights(path):
    with (path / "takes.csv").open() as stream:
        count = len(list(csv.DictReader(stream)))
    with (path / "flight.csv").open() as stream:
        rows = csv.DictReader(stream)
        for index, group in itertools.groupby(rows, key=lambda row: int(row["take"])):
            samples = list(group)
            if index == count and len(samples) == 1:
                continue  # terminal tick from the study driver
            yield index, samples


def prepare(survey, out):
    bank = studies("ridges30")
    if (out / "flight.csv").exists():
        raise FileExistsError(f"Choose an empty replay directory, found {out}")
    out.mkdir(parents=True, exist_ok=True)
    with (survey / "takes.csv").open() as stream:
        actual = list(csv.DictReader(stream))
    if len(actual) != len(bank):
        raise ValueError("Use the full 30 Hz ridge survey")
    clips, meta = [], []
    tick, count = 0, 0
    for index, rows in flights(survey):
        shot = bank[index]
        n = shot.frames + shot.warmup
        if index != count or len(rows) != n:
            raise ValueError(f"Missing survey samples on line {index}")
        if any(str(getattr(shot, key)) != value for key, value in actual[index].items()):
            raise ValueError(f"Survey has different controls or starting point on line {index}")
        hit = next((j for j, row in enumerate(rows[:n]) if int(row["travel"]) == LEAP), None)
        if hit is not None:
            clips.append(shot)
            meta.append(dict(line=index, ticks=tick, first=hit, arrival=int(rows[hit]["arrival"])))
        tick += n
        count += 1
    if count != len(bank) or not clips:
        raise ValueError("Incomplete survey or no ridge strikes")
    directed = cases(30, Shot, studies)
    for name in DIRECTED:
        clips.append(directed[name])
        meta.append(dict(line=name, ticks=0))
    with (out / "takes.csv").open("w", newline="") as stream:
        writer = csv.writer(stream)
        writer.writerow(f.name for f in fields(Shot))
        for s in clips:
            writer.writerow(astuple(replace(s, frames=min(330 - s.warmup, s.frames))))
    (out / "origins.json").write_text(json.dumps(meta, indent=2) + "\n")
    print(":".join(str(record["ticks"]) for record in meta))


def xyz(row, prefix=""):
    return tuple(float(row[prefix + axis]) for axis in "xyz")


def passenger(folder, count):
    """Check the arc from the pad to the ledge with the same volumes as ordinary flight."""
    import numpy as np
    from contact import PARTS, broom_checks, clearances, faces, load

    data, flights = load(folder, "paws"), load(folder, "flight")
    ids = data["tick"].astype(np.int64) - 1
    if not np.array_equal(ids, np.arange(len(flights))) or not np.array_equal(
        flights["frame"], data["tick"]
    ):
        raise ValueError("Incomplete passenger track")
    touches = np.flatnonzero(
        (data["hop"][:-1] < 1) & (data["hop"][1:] == 1)
        & (flights["take"][:-1] == flights["take"][1:])
    ) + 1
    if not np.array_equal(flights["take"][touches], np.arange(count)):
        raise ValueError("Expected one landing by Pip per strike")
    speeds = 30 * (flights["cat_z"][touches - 1] - flights["cat_z"][touches])
    parts = np.stack([
        np.column_stack([data[f"{part}_{axis}"] for axis in "xyz"]) for part in PARTS
    ], axis=1)
    radii = np.array(list(PARTS.values()))
    result = {
        "landings": len(touches),
        "peak_last_step_mps": round(float(speeds.max()), 3),
        "samples": len(flights),
        **broom_checks(data, parts, radii),
    }
    for label, file, grid in (
        ("hem", "seams.bin", (1, 23, 81)), ("silk", "silk.bin", (2, 45, 7))
    ):
        points = np.memmap(folder / file, "<f4", "r").reshape(-1, math.prod(grid), 3)
        if len(points) != len(flights):
            raise ValueError(f"Missing {label} samples")
        gap = clearances(points, faces(*grid), parts, radii, ids)
        i, j = np.unravel_index(gap.argmin(), gap.shape)
        if not np.isfinite(gap).all():
            raise ValueError(f"Invalid {label} clearance")
        result[label] = {
            "inside_volume": int((gap.min(axis=1) < 1.).sum()),
            "minimum_ratio": round(float(gap[i, j]), 4),
            "closest_frame": int(data["tick"][i]),
            "closest_part": list(PARTS)[j],
        }
    return result


def fabric(out, samples):
    """Count frames with pierced triangles independently of the skin tests."""
    import numpy as np

    result = {}
    for file, names in (
        ("layers.npy", ("short_skirt", "long_skirt", "skirt_self")),
        ("panel_conflicts.npy", ("tail_tail", "tail_self")),
    ):
        pairs = np.load(out / file, mmap_mode="r")
        if pairs.shape[:2] != (samples, len(names)) or pairs.dtype.kind not in "ui":
            raise ValueError(f"Incomplete triangle check in {file}")
        hits = pairs.reshape(samples, len(names), -1).any(axis=2).sum(axis=0)
        result.update(zip(names, map(int, hits)))
    return result


def analyse(out, check_fabric=False):
    meta = json.loads((out / "origins.json").read_text())
    recoveries = json.loads((out / "recovery.json").read_text())
    settled = json.loads((out / "settling.json").read_text())
    if len(meta) != len(recoveries) or len(meta) != len(settled["rest"]):
        raise ValueError("Missing recovery or support poses")
    lines = []
    for index, rows in flights(out):
        src = meta[index]
        modes = [int(row["travel"]) for row in rows]
        stages = [key for key, _ in itertools.groupby(modes)]
        # A strike already inside the first substep has no pre-roll.
        if stages not in ([0, LEAP, FALL, RISE, WALK], [LEAP, FALL, RISE, WALK]):
            raise ValueError(f"Interrupted recovery on {src['line']} with stages {stages}")
        first, last = modes.index(LEAP), modes.index(WALK)
        arrival = int(rows[first]["arrival"])
        if first != src.get("first", first) or arrival != src.get("arrival", arrival):
            raise ValueError(f"Replay changed impact on line {src['line']}")
        ground = rows[last:]
        dropped = float(rows[first]["z"]) - float(ground[0]["z"])
        pitch = [float(row["cam_pitch"]) for row in rows]
        lines.append({
            "line": src["line"], "arrival": arrival, "drop_m": dropped,
            "impact_to_walk_s": (last - first) / 30,
            "broom_distance_m": float(rows[-1]["broom_gap"]),
            "path": bool(int(rows[-1]["walk_path"])),
            "pip_distance_m": math.dist(xyz(rows[-1]), xyz(rows[-1], "cat_")),
            "pitch_step_deg": max(abs(a - b) for a, b in itertools.pairwise(pitch)),
            "hat_rest_s": recoveries[index]["hat_rest_s"],
        })
    if len(lines) != len(meta):
        raise ValueError("Incomplete replay")
    summary = {
        "hz": 30, "ridge_strikes": len(lines) - len(DIRECTED), "directed": len(DIRECTED),
        "walkable_paths": sum(item["path"] for item in lines),
        "returned_hats": sum(bool(item["hat_returned"]) for item in recoveries),
        "arrivals": dict(sorted(Counter(item["arrival"] for item in lines).items())),
        "max_rest_gap_mm": settled["rest_max_mm"],
        "min_rest_gap_mm": settled["rest_min_mm"],
        "torso_deg": settled["torso_deg"]["value"],
        "torso_step_deg": settled["torso_step_deg"]["value"],
        "pip": passenger(out, len(lines)),
    }
    for key in ("drop_m", "impact_to_walk_s", "broom_distance_m", "pip_distance_m", "pitch_step_deg", "hat_rest_s"):
        values = [row[key] for row in lines]
        summary[key] = [round(fn(values), 3) for fn in (min, max)]
    if check_fabric:
        summary["fabric"] = fabric(out, summary["pip"]["samples"])
    print(json.dumps(summary, indent=2))
    (out / "rockfall.json").write_text(json.dumps(dict(summary=summary, runs=lines), indent=2, allow_nan=False) + "\n")
    if summary["walkable_paths"] != len(lines) or summary["returned_hats"] != len(lines):
        raise ValueError("Lost access to the broom or hat")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("replay", type=Path)
    parser.add_argument("--prepare", type=Path, metavar="RIDGES30")
    parser.add_argument("--fabric", action="store_true", help="include the scarf and hem triangle checks")
    args = parser.parse_args()
    if args.prepare:
        prepare(args.prepare, args.replay)
    else:
        analyse(args.replay, args.fabric)
