"""Inspect short high-frequency impacts from a completed 30 Hz rockfall study.

Usage from the project root, with the same build that produced the study:
    Saved/tools-env/bin/python Tools/Motion/fast_impact.py \
        Saved/Tests/rockfall Saved/Tests/high-rate --app Builds/Mac/Petalwake.app

Add --banks with a new output folder for the 240 Hz follow-up through the
second bounce. This also measures rotation between successive leg poses.

The clips stop soon after contact, so this is a supplement to the full recoveries.
Save any fold-through frames even if the skin and broom checks pass.
"""
import argparse
import csv
import hashlib
import json
import os
from pathlib import Path
import plistlib
import subprocess
import sys

import numpy as np

from rockfall import fabric, flights
from contact import PARTS, broom_checks, load

ROOT = Path(__file__).resolve().parents[2]
# Zero-based indices in the 84 ridge strikes followed by seven directed impacts.
CLIPS = {
    60: (4.22, [16, 18, 26, 29, 34, 36, 40, 57, 58, 62, 64, 70, 73, 79, 85, 88, 89]),
    120: (3.76, [18, 34, 58, 62, 79, 85, 88]),
    240: (2.72, [18, 26, 34, 85]),
}
BANKS = {240: (3.57, [26, 28, 47, 75, 80])}
PROBES = (
    ("spar", "--upper"), ("hold",), ("body", "--hat"), ("fit",),
    ("accessories",), ("inspect_silk",), ("inspect_layers",),
)


def checksum(binary):
    with binary.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def plan(source, rate, selection=CLIPS):
    origins = json.loads((source / "origins.json").read_text())
    with (source / "takes.csv").open() as stream:
        shots = list(csv.DictReader(stream))
    if len(shots) != 91 or len(origins) != len(shots):
        raise ValueError("Expected the complete 91-strike replay")
    duration, ids = selection[rate]
    scale = rate // 30
    take_list = []
    for index in ids:
        row = dict(shots[index])
        warm = int(row["warmup"]) * scale
        row["warmup"] = str(warm)
        row["frames"] = str(min(int(row["frames"]) * scale, int(duration * rate) - warm))
        if row["inputs"]:
            pairs = [entry.split(":", 1) for entry in row["inputs"].split("|")]
            row["inputs"] = "|".join(f"{int(t) * scale}:{key}" for t, key in pairs)
        take_list.append(row)
    leads = ":".join(str(origins[i]["ticks"] * scale) for i in ids)
    return take_list, leads


def play(binary, folder, rate, shots, leads):
    folder.mkdir()
    with (folder / "takes.csv").open("w", newline="") as stream:
        writer = csv.DictWriter(stream, fieldnames=list(shots[0]))
        writer.writeheader()
        writer.writerows(shots)
    cmd = [
        "bash", "Tools/test.sh", binary, "-Study", "-UseFixedTimeStep", "-FPS=30",
        f"-TrialHz={rate}", "-SimOnly", "-WeaveProbe", "-SewReport", "-CastProbe",
        "-FitProbe", "-SoleProbe", f"-StudyLeads={leads}",
    ]
    env = dict(os.environ, PROOF_DIR=str(folder), WIDTH="640", HEIGHT="360")
    with (folder / "engine.log").open("w") as logfile:
        subprocess.run(cmd, env=env, stdout=logfile, stderr=subprocess.STDOUT, check=True, cwd=ROOT)
    for tool, *flags in PROBES:
        cmd = [sys.executable, f"Tools/Cloth/{tool}.py", folder, *flags]
        with (folder / (tool + ".log")).open("w") as logfile:
            subprocess.run(cmd, stdout=logfile, stderr=subprocess.STDOUT, check=True, cwd=ROOT)


def inspect(folder, rate, shots, selection=CLIPS):
    _, ids = selection[rate]
    with (folder / "takes.csv").open() as stream:
        if list(csv.DictReader(stream)) != shots:
            raise ValueError("High-rate inputs differ")
    # The study driver starts physics before it starts saving images.
    # Warm-up samples and one trailing export tick are in the traces.
    studies = list(flights(folder))
    if [i for i, _ in studies] != list(range(len(ids))) or any(
        len(rows) != int(shots[i]["frames"]) + int(shots[i]["warmup"])
        for i, rows in studies
    ):
        raise ValueError("Incomplete impact trace")
    paws = load(folder, "paws")
    samples = len(paws)
    if (samples != 1 + sum(len(rows) for _, rows in studies)
            or not np.array_equal(paws["tick"], np.arange(1, samples + 1))):
        raise ValueError("Incomplete character samples")
    parts = np.stack([
        np.column_stack([paws[f"{part}_{axis}"] for axis in "xyz"]) for part in PARTS
    ], axis=1)
    pip = broom_checks(paws, parts, np.array(list(PARTS.values())))
    reports = {key: json.loads((folder / (key + ".json")).read_text())
               for key in ("outfit", "gloves", "spar", "accessories")}
    if any(item["samples"] != samples for item in reports.values()):
        raise ValueError("Missing collision probes")
    if any(entry["inside_volume"] for entry in pip.values()):
        raise ValueError("Pip intersected the broom envelope")
    if reports["spar"]["measured"] != samples or reports["spar"]["upper_frames"] == 0:
        raise ValueError("Missing upper-body probe")
    folds = fabric(folder, samples)
    events = []
    for file, names in [
        ("layers.npy", ("short_skirt", "long_skirt", "skirt_self")),
        ("panel_conflicts.npy", ("tail_tail", "tail_self")),
    ]:
        flags = np.load(folder / file, mmap_mode="r").reshape(samples, len(names), -1).any(2)
        for frame, mode in np.argwhere(flags):
            first = 0
            for take, rows in studies:
                if frame < first + len(rows):
                    events.append(dict(frame=int(frame + 1), source_strike=ids[take],
                                       take_frame=int(frame - first + 1), kind=names[mode]))
                    break
                first += len(rows)
            else:
                raise ValueError("Unexpected contact on terminal frame")
    return {
        "rate_hz": rate, "strikes": ids, "samples": samples,
        "upper_body_samples": reports["spar"]["upper_frames"],
        "body": reports["outfit"]["contact_frames"],
        "hands": reports["gloves"]["affected"],
        "broom": reports["spar"]["affected"],
        "accessories": reports["accessories"]["crossing_frames"],
        "pip": pip, "folds": folds, "events": events,
    }


def leg_motion(folder, ids):
    """Find consecutive bone directions in the rider frame during the loose fall."""
    with (folder / "stature.csv").open() as stream:
        names = {r["name"].casefold(): int(r["id"]) for r in csv.DictReader(stream)}
    with (folder / "flight.csv").open() as stream:
        rows = list(csv.DictReader(stream))
    # Each joint has three vectors in outfit.bin, its origin and two basis axes.
    data = np.memmap(folder / "outfit.bin", dtype="<f4", mode="r")
    count, straps = map(int, data[1:3])
    at = data.reshape(-1, 1 + 3 * count + 5 + straps, 3)
    if len(names) != count or len(at) != len(rows) or not np.array_equal(
        at[:, 0, 0], np.arange(1, 1 + len(rows))
    ):
        raise ValueError("Leg pose and flight probes differ")

    take = np.array([int(r["take"]) for r in rows])
    rolling = np.array([int(r["travel"]) == 3 for r in rows])
    mask = (take[1:] == take[:-1]) & rolling[1:] & rolling[:-1]
    peaks = []
    for side in ("left", "right"):
        hip, knee, boot = (
            at[:, 1 + 3 * names[side + suffix]].astype(float)
            for suffix in ("upleg", "leg", "foot")
        )
        for bone, vectors in (("thigh", knee - hip), ("shin", boot - knee)):
            lengths = np.linalg.norm(vectors, axis=1)
            if not np.isfinite(lengths).all() or (lengths[rolling] < .05).any():
                raise ValueError("Invalid leg position")
            axis = vectors / np.maximum(lengths[:, None], 1.e-6)
            angles = np.degrees(np.arccos((axis[1:] * axis[:-1]).sum(1).clip(-1, 1)))
            for i, strike in enumerate(ids):
                indices = np.flatnonzero(mask & (take[1:] == i))
                if not len(indices):
                    raise ValueError("No consecutive tumble frames for strike " + str(strike))
                j = int(indices[np.argmax(angles[indices])])
                peaks.append(dict(strike=strike, side=side, bone=bone, frame=j+2,
                                  peak_step_deg=round(float(angles[j]), 3)))
    return peaks


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--app", type=Path, required=True)
    parser.add_argument("--banks", action="store_true", help="Follow five later bounces at 240 Hz")
    args = parser.parse_args()
    selection = BANKS if args.banks else CLIPS
    app = args.app.resolve()
    with (app / "Contents/Info.plist").open("rb") as stream:
        binary = app / "Contents/MacOS" / plistlib.load(stream)["CFBundleExecutable"]
    signature = checksum(binary)
    out = args.output.resolve()
    out.mkdir(parents=True)
    report = {"executable_sha256": signature, "rates": {}}
    for rate in selection:
        work = out / str(rate)
        shots, leads = plan(args.source, rate, selection)
        play(binary, work, rate, shots, leads)
        result = inspect(work, rate, shots, selection)
        if args.banks:
            result["leg_motion"] = leg_motion(work, result["strikes"])
        report["rates"][rate] = result
        if signature != checksum(binary):
            raise ValueError("Executable changed during high-rate study")
        print(rate, result["samples"], "frames,", result["folds"], flush=True)
        (out / "FastImpacts.json").write_text(json.dumps(report, indent=2, allow_nan=False) + "\n")


if __name__ == "__main__":
    main()
