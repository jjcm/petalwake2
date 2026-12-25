"""Look for camera dives on quiet sections of both chase views.

With --previous, compare with a second capture made by this script. The
flight path and inputs must match at every tick. --baseline lets an older
application record a failing camera for this comparison.
"""

import argparse
import csv
import hashlib
import itertools
import json
import math
import os
from pathlib import Path
import plistlib
from statistics import median
import subprocess

from studies import write
from treetops import RATES

PROJECT = Path(__file__).resolve().parents[1]


def digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def capture(app, folder, hz):
    with (app / "Contents/Info.plist").open("rb") as f:
        exe = app / "Contents/MacOS" / plistlib.load(f)["CFBundleExecutable"]
    subprocess.run(["codesign", "--verify", "--deep", "--strict", app], check=True)
    fingerprint = digest(exe)
    folder.mkdir(parents=True)
    write(f"lenssurvey{hz}", folder)
    with (folder / "engine.log").open("w") as log:
        subprocess.run(
            ["bash", "Tools/test.sh", exe, "-Study", "-SimOnly", "-UseFixedTimeStep", "-FPS=30", f"-TrialHz={hz}"],
            env=dict(os.environ, PROOF_DIR=str(folder), WIDTH="640", HEIGHT="360"),
            cwd=PROJECT, stdout=log, stderr=subprocess.STDOUT, check=True,
        )
    if digest(exe) != fingerprint:
        raise ValueError("Application changed during the survey")
    return fingerprint


def quick_dip(camera):
    """Depth lost and regained within this window, in millidegrees.

    A down-up jolt can leave the endpoints identical. For each trough
    count only the angle with a higher point on *both* sides. A smooth
    downward pan, even a steep one, scores zero here.
    """
    left = itertools.accumulate(camera, max)
    right = list(itertools.accumulate(reversed(camera), max))
    return max(min(a, b) - value for a, b, value in zip(left, reversed(right), camera))


def largest_drop(samples, hz):
    """Use a sliding fifth of a second. No minimum delay between windows."""
    steps = hz // 5
    drops = []
    dip = start_dip = 0
    for end in range(steps, len(samples)):
        window = samples[end - steps : end + 1]
        height, pitch, camera = zip(*window)
        if max(height) - min(height) <= 1000 and max(pitch) - min(pitch) <= 5000:
            drops.append((camera[0] - camera[-1], end - steps))
            rebound = quick_dip(camera)
            if rebound > dip:
                dip, start_dip = rebound, end - steps
    if not drops:
        raise ValueError("No steady sections in a flight")
    maximum, start = max(drops)
    return {
        "windows": len(drops),
        "max_drop_deg": max(0, maximum) / 1000,
        "start_frame": start,
        "quick_dip_deg": dip / 1000,
        "dip_start_frame": start_dip,
    }


def measure(folder, fingerprint, hz):
    with (folder / "takes.csv").open() as f:
        shots = list(csv.DictReader(f))
    if len(shots) != 236 or any(dict(a, zoom="2.18") != b for a, b in zip(shots, shots[118:])):
        raise ValueError("Expected both views of 118 approaches")
    position = hashlib.sha256()
    views = {}
    count = 0
    with (folder / "flight.csv").open() as f:
        reader = csv.reader(f)
        header = next(reader)
        keys = "take frame t x y z pitch speed up agl cover cam_pitch".split()
        columns = [header.index(k) for k in keys]
        for i, shot in enumerate(shots):
            samples = []
            length = int(shot["warmup"]) + int(shot["frames"])
            view = {"1": "near", "2.18": "wide"}[shot["zoom"]]
            for line in itertools.islice(reader, length):
                values = [line[j] for j in columns]
                count += 1
                if int(values[0]) != i or int(values[1]) != count or abs(float(values[2]) - count / hz) > .00051:
                    raise ValueError(f"Unexpected clock or cut at frame {count}")
                if not all(math.isfinite(float(v)) for v in values):
                    raise ValueError(f"Invalid telemetry at frame {count}")
                position.update((",".join(values[:-1]) + "\n").encode())
                # Work in mm and millidegrees to keep exact range boundaries.
                samples.append(tuple(round(float(values[j]) * 1000) for j in (5, 6, -1)))
            if len(samples) != length:
                raise ValueError(f"Incomplete capture of flight {i}")
            views.setdefault(view, []).append(largest_drop(samples, hz))
        if sum(1 for _ in reader) != 1:
            raise ValueError("Expected one render queue drain sample")
    summary = {
        "executable_sha256": fingerprint,
        "takes_sha256": digest(folder / "takes.csv"),
        "trajectory_sha256": position.hexdigest(),
        "frames": count,
    }
    for view, runs in views.items():
        worst = max(range(len(runs)), key=lambda j: runs[j]["max_drop_deg"])
        bounce = max(range(len(runs)), key=lambda j: runs[j]["quick_dip_deg"])
        drops = [r["max_drop_deg"] for r in runs]
        summary[view] = {
            "passes": len(runs),
            "qualifying_windows": sum(r["windows"] for r in runs),
            "passes_over_10_deg": sum(d > 10 for d in drops),
            "median_max_drop_deg": round(median(drops), 4),
            "max_drop_deg": drops[worst],
            "worst_pass_index": worst,
            "window_start_frame": runs[worst]["start_frame"],
            "max_quick_dip_deg": runs[bounce]["quick_dip_deg"],
            "quick_dip_pass_index": bounce,
            "quick_dip_window_start_frame": runs[bounce]["dip_start_frame"],
        }
    return summary


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("out", type=Path)
    p.add_argument("--app", type=Path, default=PROJECT / "Builds/Mac/Petalwake.app")
    p.add_argument("--rate", type=int, choices=RATES, default=60)
    mode = p.add_mutually_exclusive_group()
    mode.add_argument("--baseline", action="store_true")
    mode.add_argument("--previous", type=Path, help="Path to the earlier Lens.json")
    args = p.parse_args()
    folder = args.out.resolve()
    now = measure(folder, capture(args.app.resolve(), folder, args.rate), args.rate)
    result = {
        "hz": args.rate,
        "window_s": .2,
        "max_broom_height_range_m": 1,
        "max_broom_pitch_range_deg": 5,
        "current": now,
    }
    if args.previous:
        baseline = json.loads(args.previous.read_text())
        if baseline["hz"] != args.rate:
            raise ValueError("Use the same clock rate for both flights")
        prior = baseline["current"]
        for key in ("takes_sha256", "trajectory_sha256", "frames"):
            if prior[key] != now[key]:
                raise ValueError(f"Different flight in earlier survey ({key})")
        result["previous"] = prior
    for view in ("near", "wide"):
        print(view, now[view])
    (folder / "Lens.json").write_text(json.dumps(result, indent=2, allow_nan=False) + "\n")
    if not args.baseline and max(now[v]["max_drop_deg"] for v in ("near", "wide")) > 8.:
        raise SystemExit("Review camera pitch while the broom is steady")
    if not args.baseline and max(now[v]["max_quick_dip_deg"] for v in ("near", "wide")) > 1.:
        raise SystemExit("Review brief camera dips that reverse while the broom is steady")


if __name__ == "__main__":
    main()
