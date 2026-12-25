"""Check the sound, the visible gloves and the original film marks together.

Use the applause study with -MixProof -NoScore -NeighbourProbe
-SleeveProbe, then repeat the shot with -NoFoley. Both runs retain the
same ambient sound. Subtracting them measures the actual impact heard
in the game. The separate sleeve check uses full triangle collisions.
"""

import argparse
import csv
import json
import sys
from pathlib import Path

import numpy as np
from scipy.io import wavfile
from scipy.signal import find_peaks
from scipy.spatial import cKDTree

CLOTH = Path(__file__).resolve().parents[1] / "Cloth"
sys.path.insert(0, str(CLOTH))
from sleeves import load, skin

MARKS = {
    5: ("Kit", (np.array([34., 44., 53., 62.5, 72.]) - 6.) / 26.25),
    1: ("Anja", np.array([12., 18., 24., 30., 37., 43.]) / 24.),
}


def require(ok, message):
    if not ok:
        raise ValueError(message)


def measure(main, control, hz=30):
    require(hz in (30, 60), "Use a 30 or 60 Hz applause study")
    for filename in ("neighbours.csv", "takes.csv"):
        require((main / filename).read_bytes() == (control / filename).read_bytes(),
                "Views or actor poses changed between the two recordings")
    with (main / "takes.csv").open() as stream:
        shots = list(csv.DictReader(stream))
    require([int(x["target"]) for x in shots] == list(MARKS), "Expected Kit, then Anja")
    rate, wet = wavfile.read(main / "wind.wav")
    other, dry = wavfile.read(control / "wind.wav")
    total = sum(int(x["frames"]) for x in shots)
    require(rate == other == 48000 and wet.shape == dry.shape == (total * (48000 // hz), 2)
            and wet.dtype == dry.dtype == np.int16, f"Expected matching stereo {hz} Hz captures")
    diff = (wet.astype(float) - dry) / 32768.
    envelope = np.abs(diff.reshape(-1, 48, 2)).max(axis=(1, 2))
    peaks = find_peaks(envelope, height=.01, distance=154)[0]
    require(len(peaks) == sum(len(m) for _, m in MARKS.values()), "Extra or missing impacts")
    probe = np.genfromtxt(main / "neighbours.csv", names=True, delimiter=",")
    collisions = json.loads((main / "sleeves.json").read_text())
    output = {}
    start, image, count = 1, 0, 0
    for take, shot in enumerate(shots):
        actor = int(shot["target"])
        person, marks = MARKS[actor]
        span = int(shot["frames"])
        first = start + int(shot["warmup"])
        rows = probe[(probe["frame"] >= first) & (probe["frame"] < first + span)]
        rows = rows[(rows["actor"] == actor) & (rows["receipt"] < 5.)]
        require(len(rows) >= 3.6 * hz and np.allclose(np.diff(rows["receipt"]), 1/hz, atol=2.e-6),
                person + " has missing poses")
        sample = np.abs(rows["receipt"][:, None] - marks).argmin(axis=0)
        frames = rows["frame"][sample].astype(int) - first
        exact = 1000 * ((image + frames)/hz + marks - rows["receipt"][sample])
        onset = peaks[count:count + len(marks)]
        lag = onset - exact
        require(np.all((lag >= -2.) & (lag <= 40.)), person + " claps out of sync")
        stem = f"speaker-{take:02d}-{actor}"
        name, _, bind, ids, weights, poses, masks = load(main / (stem + ".bin"), CLOTH / "Forms")
        require(person == name and len(poses) == span, person + " has incomplete hand data")
        left, right = (np.unique(masks[s][0]) for s in ("Left", "Right"))
        for side in ("Left", "Right"):
            require(collisions[stem][side]["pierced_frames"] == 0, name + " hand collision")

        separation = []
        for pose in poses[frames[0]:frames[-1] + 1]:
            v = skin(bind, ids, weights, pose)
            separation.append(float(cKDTree(v[left]).query(v[right])[0].min() * 1000.))
        hits = [separation[f - frames[0]] for f in frames]
        open_mm = [max(separation[a:b]) for a, b in zip(frames - frames[0], frames[1:] - frames[0])]
        require(max(hits) < (6. if actor == 5 else 14.), name + " hands did not meet")
        require(min(open_mm) > 86., name + " hands remained together")
        output[name] = {
            "claps": len(hits),
            "picture_frames": (image + frames).tolist(),
            "closest_glove_vertices_mm": np.round(hits, 2).tolist(),
            "openings_mm": np.round(open_mm, 2).tolist(),
            "contact_to_peak_ms": np.round(lag, 2).tolist(),
            "peak_dbfs": np.round(20 * np.log10(envelope[onset]), 2).tolist(),
        }
        start, image, count = first + span, image + span, count + len(marks)
    return output


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("played", type=Path)
    parser.add_argument("control", type=Path)
    parser.add_argument("--hz", type=int, choices=(30, 60), default=30)
    args = parser.parse_args()
    result = measure(args.played, args.control, args.hz)
    report = json.dumps(result, indent=2) + "\n"
    print(report, end="")
    (args.played / "applause.json").write_text(report)
