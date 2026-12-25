"""Check one continuous delivery run before and after installation.

Use the two route directories from Tools/verify.sh. Performance counters
vary across processes. The fixed clock and all gameplay fields must agree.
"""
import argparse
import csv
import hashlib
import json
from pathlib import Path

import numpy as np
from PIL import Image

TIMINGS = {"wall_ms", "pilot_ms", "animation_ms", "village_ms", "weather_ms",
           "meadow_ms", "wake_ms", "audio_ms", "gpu_ms"}


def compare(first, second):
    for folder in (first, second):
        flags = set((folder / "result.txt").read_text().splitlines())
        if not {"build=Shipping", "route=1", "arrivals=63", "desktop_input_frames=0"} <= flags:
            raise ValueError(f"Incomplete or interactive delivery trace in {folder}")

    digest = hashlib.sha256()
    count = 0
    with (first / "flight.csv").open() as a, (second / "flight.csv").open() as b:
        x, y = csv.DictReader(a), csv.DictReader(b)
        if x.fieldnames != y.fieldnames:
            raise ValueError("Different flight schemas")
        fields = [key for key in x.fieldnames if key not in TIMINGS]
        for count, (before, after) in enumerate(zip(x, y, strict=True), 1):
            for key in fields:
                if before[key] != after[key]:
                    raise ValueError(f"{key} differs at sample {count}")
            digest.update(json.dumps([after[k] for k in fields], separators=(",", ":")).encode())
    if not count:
        raise ValueError("No flight samples")

    def audio(folder):
        with (folder / "wind.wav").open("rb") as stream:
            return hashlib.file_digest(stream, "sha256").hexdigest()

    mix = audio(first)
    if mix != audio(second):
        raise ValueError("Different stereo mixes")

    def frames(folder):
        return sorted(path.name for path in folder.glob("route-*.png"))

    names = frames(first)
    if not names or names != frames(second):
        raise ValueError("Different sets of captured frames")

    def pixels(filename):
        with Image.open(filename) as image:
            return np.asarray(image.convert("RGB"), dtype=np.int16)

    pictures = {}
    for name in names:
        left, right = pixels(first / name), pixels(second / name)
        if left.shape != right.shape:
            raise ValueError(f"Different image sizes for {name}")
        delta = np.abs(left - right)
        pictures[name] = dict(
            mean_abs_channel_error=round(float(delta.mean()), 5),
            p99_abs_channel_error=float(np.percentile(delta, 99)),
            max_abs_channel_error=int(delta.max()),
        )
    return dict(samples=count, matched_fields=fields, matched_values_sha256=digest.hexdigest(),
                stereo_wav_sha256=mix, rgb_range=[0, 255], image_comparison=pictures)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("packaged", type=Path)
    parser.add_argument("installed", type=Path)
    args = parser.parse_args()
    print(json.dumps(compare(args.packaged, args.installed), indent=2, allow_nan=False))
