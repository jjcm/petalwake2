"""Check the actual colour pass against the survey-only fallback.

The same inputs must give exactly the same flight. A change of reflection
should be visible in the water, not across the hills or on dry land.
"""

from pathlib import Path
from PIL import Image, ImageChops, ImageStat
import csv
import sys


def check(scene, fallback):
    def read(folder):
        with (folder / "flight.csv").open() as source:
            return list(csv.DictReader(source))

    a, b = read(scene), read(fallback)
    if len(a) != len(b) or not a:
        raise ValueError("Different frame counts")
    stable = "t x y z speed yaw pitch wet agl cam_x cam_y cam_z cam_pitch cam_yaw target".split()
    for left, right in zip(a, b):
        for key in stable:
            if left[key] != right[key]:
                raise ValueError(f"Flight diverged on frame {left['frame']} in {key}")
    print(f"{len(a)} identical flight and camera samples")
    sites = ["Lodge", "Orchard", "Sea arch", "Approach", "Tarn", "Narrows", "Cirque", "Glacier", "Meadow"]
    for index, label in enumerate(sites):
        name = f"study-{index:05d}.png"
        frames = []
        for root in (scene, fallback):
            with Image.open(root / name) as f:
                frames.append(f.convert("RGB"))
        if frames[0].size != frames[1].size:
            raise ValueError("Different view sizes")
        width, height = frames[0].size
        # Per-pixel comparisons mistake the motion of a blossom at the
        # edge of a stalk for a change of lighting. Compare patch means
        # and, on land, test the signed difference in each channel.
        small = [image.resize((64, 36), Image.Resampling.BOX) for image in frames]
        difference = ImageChops.difference(*small)
        width, height = difference.size

        def measure(low, high):
            patch = difference.crop((0, round(low * height), width, round(high * height)))
            return sum(ImageStat.Stat(patch).mean) / 3.0

        land = measure(0.036, 0.291)
        water = measure(0.555, 0.926)
        print(f"{label:12} upper {land:.2f}, lower {water:.2f} of 255")
        if land > 2.6:
            raise ValueError(f"Reflection affects the main scene at {label}")
        if label == "Meadow":
            stats = [ImageStat.Stat(im.crop((0, 19, width, 34))).mean for im in small]
            shift = max(abs(a - b) for a, b in zip(*stats))
            print(f"Dry control colour shift {shift:.2f} of 255")
            if shift > 1.0 or water > 3.5:
                raise ValueError("Mirror camera leaking onto dry land")
        elif water < 2.4 or water < 2.5 * land:
            raise ValueError(f"No visible water response at {label}")


if __name__ == "__main__":
    check(Path(sys.argv[1]), Path(sys.argv[2]))
