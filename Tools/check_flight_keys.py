"""Compare the keys used by the game with the action-driven pitch and steering studies.

Run from the project root with a new folder. Uses the offscreen simulation only.
The @ pulses exercise FlightInput::directions, without posting desktop events.
"""
import argparse
import csv
from dataclasses import astuple, fields, replace
import hashlib
import itertools
import json
import math
import os
from pathlib import Path
import plistlib
import subprocess

from studies import Shot, studies

ROOT = Path(__file__).resolve().parents[1]
KEYS = dict(W="_", U="S", Q="W", S="Q", A="A", D="D", B="B")
MEASURES = "x y z yaw pitch roll speed up cam_pitch cam_yaw cam_z cruise travel".split()


def pulses(text):
    """Keep the time and all simultaneous directions, including an empty release."""
    for change in text.split("|"):
        frame, held = change.split(":")
        yield frame + ":@" + "".join(KEYS[key] for key in held)


def scripts(hz):
    primary = studies(f"vertical{hz}") + studies(f"steering{hz}")
    mapped = [replace(t, inputs="|".join(pulses(t.inputs))) for t in primary]
    # Pull to a stop from a climb and a dive. Check opposing keys,
    # diagonals, a direction change and the priority of Q during thrust.
    for action, physical in [
        ("WU", "_S"), ("WQ", "_W"), ("WAU", "_AS"), ("WDQ", "_DW"),
        ("W", "_WSAD"), ("B", "B"), ("BAD", "BAD"), ("WUQ", "_WS"),
    ]:
        shot = Shot(0, 0, 1000, 0, 0, 26, warmup=hz, frames=4 * hz)
        primary.append(replace(shot, inputs=f"0:W|{hz}:{action}|{2*hz}:S|{3*hz}:W|{4*hz}:S"))
        mapped.append(replace(shot, inputs=f"0:@_|{hz}:@{physical}|{2*hz}:@_Q|{3*hz}:@_|{4*hz}:@Q"))
    return primary, mapped


def capture(binary, path, hz, shots):
    path.mkdir()
    with (path / "takes.csv").open("w", newline="") as stream:
        writer = csv.writer(stream)
        writer.writerow([f.name for f in fields(Shot)][:23])
        writer.writerows(astuple(t)[:23] for t in shots)
    with (path / "engine.log").open("w") as log:
        subprocess.run(["bash", "Tools/test.sh", binary, "-Study", "-SimOnly",
                        "-UseFixedTimeStep", "-FPS=30", f"-TrialHz={hz}"], cwd=ROOT,
                       env=dict(os.environ, WIDTH="640", HEIGHT="360", PROOF_DIR=str(path)),
                       stdout=log, stderr=subprocess.STDOUT, check=True)
    if "desktop_input_frames=0" not in (path / "result.txt").read_text().splitlines():
        raise ValueError(f"Desktop input in {path}")


def compare(base, hz, shots):
    frames = 0
    stops = []
    with (base / "actions/flight.csv").open() as a, (base / "keys/flight.csv").open() as b:
        both = zip(csv.DictReader(a), csv.DictReader(b), strict=True)
        for take, shot in enumerate(shots):
            samples = shot.frames + shot.warmup
            motion = []
            for expected, actual in itertools.islice(both, samples):
                frames += 1
                for row in (expected, actual):
                    if int(row["take"]) != take or int(row["frame"]) != frames:
                        raise ValueError(f"Missing sample at {hz} Hz, take {take}, frame {frames}")
                for field in MEASURES:
                    if not math.isfinite(float(actual[field])) or float(actual[field]) != float(expected[field]):
                        raise ValueError(f"{hz} Hz, take {take}, frame {frames}, {field} differs "
                                         f"({actual[field]} vs {expected[field]})")
                motion.append(float(actual["speed"]))
            if len(motion) != samples:
                raise ValueError("Incomplete trace")
            if take >= len(shots) - 8:
                # Both brakes must work, with Space held as well as released.
                v = [motion[i*hz-1] for i in (2, 3, 4, 5)]
                if not (v[0] > 15 and v[1] < 2 and v[2] > 15 and v[3] < 2):
                    raise ValueError(f"Brake or restart missed at {hz} Hz, take {take}: {v}")
                stops.append(v)
        if len(list(both)) != 1:
            raise ValueError("Missing or extra export tick")
    return dict(takes=len(shots), samples=frames, matched_fields=MEASURES, speed_m_s=stops)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("--app", type=Path, default=ROOT / "Builds/Mac/Petalwake.app")
    parser.add_argument("--rates", type=int, nargs="+", default=[30, 60, 120, 240])
    args = parser.parse_args()
    app = args.app.resolve()
    with (app / "Contents/Info.plist").open("rb") as stream:
        binary = app / "Contents/MacOS" / plistlib.load(stream)["CFBundleExecutable"]
    out = args.output.resolve()
    out.mkdir(parents=True)
    signature = hashlib.sha256(binary.read_bytes()).hexdigest()
    report = dict(executable_sha256=signature, rates={},
                  speed_columns=["before_braking", "space_and_q", "resumed", "q_alone"])
    for hz in args.rates:
        path = out / str(hz)
        path.mkdir()
        direct, mapped = scripts(hz)
        capture(binary, path / "actions", hz, direct)
        capture(binary, path / "keys", hz, mapped)
        readings = compare(path, hz, direct)
        if signature != hashlib.sha256(binary.read_bytes()).hexdigest():
            raise ValueError("Different binary after test")
        report["rates"][hz] = readings
        print(hz, "Hz", readings["takes"], "flights", readings["samples"], "matched samples", flush=True)
        (out / "FlightBindings.json").write_text(json.dumps(report, indent=2, allow_nan=False) + "\n")


if __name__ == "__main__":
    main()
