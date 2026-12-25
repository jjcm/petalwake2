"""Validate the two prelit cloud layers and import them as a linear data texture."""

import argparse
import math
from pathlib import Path

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[2]


def prepare(path, output):
    width = math.isqrt(path.stat().st_size // 2)
    if width * width * 2 != path.stat().st_size or width < 512 or width & (width - 1):
        raise ValueError("Expect a complete power-of-two cloud field")
    data = np.memmap(path, mode="r", dtype="u1", shape=(width // 2, width, 4))
    for name, band in zip(("Outer", "Inner"), np.split(data, 2)):
        alpha = band[:, :, 3]
        coverage = np.mean(alpha) / 255.0
        if not 0.02 < coverage < 0.82 or np.max(alpha[[0, -1]]) > 1:
            raise ValueError(f"Clipped or missing {name} cloud layer")
        # Compare samples one pixel apart, including the panorama seam.
        diff = np.abs(np.diff(alpha.astype("i2"), axis=1))
        seam = np.abs(alpha[:, 0].astype("i2") - alpha[:, -1])
        if np.mean(seam) > max(4.0, 8.0 * np.mean(diff)):
            raise ValueError(f"Visible seam in the {name} layer")
        print(f"{name} cloud coverage {coverage:.1%}, longitude seam {seam.mean():.2f}/255")
        for plane in range(3):
            signal = band[:, :, plane][alpha >= 192]
            if np.ptp(signal) < 48:
                raise ValueError(f"Missing light transport in {name} plane {plane}")
    output.parent.mkdir(parents=True, exist_ok=True)
    Image.fromarray(np.asarray(data)).save(output, compress_level=3)
    print(f"Wrote {width} x {width // 2} to {output}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("field", type=Path)
    parser.add_argument("--output", type=Path, default=ROOT / "Tools/Scans/Horizon.png")
    args = parser.parse_args()
    prepare(args.field, args.output)
