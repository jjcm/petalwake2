"""Check that light shafts respond to the sun, intervening terrain and depth."""

import csv
from pathlib import Path
import sys

from PIL import Image, ImageChops, ImageStat


def check(lit, plain):
    def read(path):
        with (path / "flight.csv").open() as source:
            return list(csv.DictReader(source))

    a, b = read(lit), read(plain)
    if len(a) != len(b) or not a:
        raise ValueError("Study lengths differ")
    stable = "t x y z speed yaw pitch wet agl cam_x cam_y cam_z cam_pitch cam_yaw cam_roll target".split()
    for left, right in zip(a, b):
        for key in stable:
            if left[key] != right[key]:
                raise ValueError(f"Flight diverged on frame {left['frame']} in {key}")
    print(f"{len(a)} matching flight and camera samples")

    def pixels(index, box=(0, 0, 256, 144)):
        name = f"study-{index:05d}.png"
        frames = []
        for folder in (lit, plain):
            with Image.open(folder / name) as pic:
                frames.append(pic.convert("RGB").resize((256, 144)).crop(box))
        diff = ImageChops.difference(*frames).convert("L")
        delta = ImageStat.Stat(diff).mean[0]
        gain = (
            ImageStat.Stat(frames[0].convert("L")).mean[0] - ImageStat.Stat(frames[1].convert("L")).mean[0]
        )
        return delta, gain

    # Exclude the courier in the sea view, a few metres of optical
    # path give little scatter even with the sun in front of the eye.
    back = max(pixels(k)[0] for k in (9, 19))
    water = pixels(7, (8, 93, 99, 142))[0]
    arch = pixels(10, (0, 0, 65, 137))[0]
    low = pixels(0)[0]
    high = pixels(24)[0]
    upland = [pixels(k)[1] for k in (3, 13, 14, 15, 16)]
    print(
        f"Absolute pixel change, /255. Backlit slopes {min(upland):.2f} to {max(upland):.2f}, "
        f"launch {low:.2f}, high clouds {high:.2f}, near water {water:.2f}, "
        f"arch wall {arch:.2f}, facing away from the sun {back:.2f}"
    )
    if min(upland) < 2.8 or max(upland) > 18.5:
        raise ValueError("Missing scatter or excessive haze over the mountains")
    if max(arch, water, back) > 2.6 or max(low, high) > 3.7:
        raise ValueError("Haze at a short distance or outside the solar lobe")
    mountain = pixels(15, (11, 55, 87, 117))[1]
    if mountain < 8.0 or mountain > 47.0:
        raise ValueError(f"Expected light above the pass, got {mountain:.2f}/255")
    print(f"Light over the pass {mountain:.2f}/255")


if __name__ == "__main__":
    check(*map(Path, sys.argv[1:]))
