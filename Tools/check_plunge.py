"""Exercise the boot sweep on ten fast descents with identical controls across clocks.

Run on the installed application with a fresh output directory. Use --inspect
to collect a baseline even if an older build kicks upwards at the ridge.
"""

import argparse
import csv
import hashlib
import itertools
import json
import math
import os
import plistlib
import subprocess
import sys
from pathlib import Path

from studies import write

RATES = (30, 42, 138, 144, 198, 240)
PASSES = (
    "Ridge",
    "East",
    "West",
    "Clockwise",
    "Counterclockwise",
    "Early dive",
    "Late dive",
    "Cape",
    "Cape clockwise",
    "Cape counterclockwise",
)
BASE = Path(__file__).resolve().parents[1]


def sha(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def capture(app, out):
    app = app.resolve()
    with (app / "Contents/Info.plist").open("rb") as f:
        exe = app / "Contents/MacOS" / plistlib.load(f)["CFBundleExecutable"]
    subprocess.run(["codesign", "--verify", "--deep", "--strict", app], check=True)
    fingerprint = sha(exe)
    out.mkdir(parents=True)
    for rate in RATES:
        name = f"plunge{rate}"
        folder = out / name
        print("Checking", name, flush=True)
        write(name, folder)
        env = dict(os.environ, WIDTH="640", HEIGHT="360", PROOF_DIR=str(folder))
        with (folder / "engine.log").open("w") as log:
            subprocess.run(
                [
                    "bash",
                    "Tools/test.sh",
                    exe,
                    "-Study",
                    "-SimOnly",
                    "-UseFixedTimeStep",
                    "-FPS=30",
                    f"-TrialHz={rate}",
                ],
                env=env,
                cwd=BASE,
                stdout=log,
                stderr=subprocess.STDOUT,
                check=True,
            )
            subprocess.run(
                [sys.executable, "Tools/check_pose.py", folder],
                cwd=BASE,
                stdout=log,
                stderr=subprocess.STDOUT,
                check=True,
            )
    if sha(exe) != fingerprint:
        raise ValueError("Application changed between trials")
    return fingerprint


def measure(root):
    reference, digests = {}, {}
    trials = []
    for rate in RATES:
        folder = root / f"plunge{rate}"
        digests[rate] = sha(folder / "takes.csv")
        with (folder / "flight.csv").open() as f:
            data = list(csv.DictReader(f))
        n = 6 * rate
        if len(data) != len(PASSES) * n + 1:
            raise ValueError(f"Unexpected number of flight samples at {rate} Hz")
        for take, name in enumerate(PASSES):
            frames = data[n * take : n * (take + 1)]
            if any(
                int(r["take"]) != take or abs(float(r["t"]) - i / rate) > 0.00055
                for i, r in enumerate(frames, 1 + n * take)
            ):
                raise ValueError(f"Check the clock at {name}, {rate} Hz")
            points = [tuple(float(r[c]) for c in "xyz") for r in frames[rate // 6 - 1 :: rate // 6]]
            up = [float(r["up"]) for r in frames]
            if not all(math.isfinite(v) for v in itertools.chain(up, *points)):
                raise ValueError(f"Invalid position or speed at {name}, {rate} Hz")
            # Ground projection can still be necessary on impact. A shallow
            # graze in these passes should stay in the acceleration envelope.
            peak = max(b - a for a, b in itertools.pairwise(up)) * rate
            ref = reference.setdefault(name, points)
            delta = max(math.dist(a, b) for a, b in zip(ref, points, strict=True))
            trials.append(
                {
                    "pass": name,
                    "hz": rate,
                    "max_position_delta_m": round(delta, 4),
                    "peak_up_acceleration_m_s2": round(peak, 2),
                }
            )
    return {
        "rates": RATES,
        "takes_sha256": digests,
        "measure": (
            "Maximum distance to the 30 Hz path at 1/6 s intervals. "
            "Peak upward acceleration uses every consecutive pair of vertical velocities."
        ),
        "trials": trials,
        "max_position_delta_m": max(t["max_position_delta_m"] for t in trials),
        "peak_up_acceleration_m_s2": max(t["peak_up_acceleration_m_s2"] for t in trials),
    }


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("folder", type=Path)
    p.add_argument("--app", type=Path, default=BASE / "Builds/Mac/Petalwake.app")
    p.add_argument("--inspect", action="store_true")
    args = p.parse_args()
    output = args.folder.resolve()
    digest = capture(args.app, output)
    record = measure(output)
    record["executable_sha256"] = digest
    (output / "Ridge.json").write_text(json.dumps(record, indent=2, allow_nan=False) + "\n")
    delta = record["max_position_delta_m"]
    acceleration = record["peak_up_acceleration_m_s2"]
    print(f"{len(record['trials'])} descents, maximum deviation {delta} m, peak {acceleration} m/s²")
    # The normal positive lift cap is 90 + 5.74 * speed, at most 544 m/s²
    # at a full 79 m/s dive. Allow for telemetry rounding and tick spacing.
    if not args.inspect and (delta > 1.0 or acceleration > 550.0):
        raise SystemExit("Review boot clearance and the release of the dive key (W) on the ridge")
