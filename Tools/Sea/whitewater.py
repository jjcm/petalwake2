"""Check periodicity and total tracer mass, pack the four-second foam atlas."""

from pathlib import Path
import argparse

import numpy as np
import scipy.ndimage as nd
from PIL import Image

ROOT = Path(__file__).resolve().parents[2]


def pack(source, dest):
    cells = np.fromfile(source, "<f4").reshape(65, 240, 240, 4)
    if not np.isfinite(cells).all() or not np.array_equal(cells[0], cells[-1]):
        raise ValueError("Open seam or invalid foam value")
    # Expected total mass, including the short fade as bubbles enter
    # and leave. The GPU accumulates the nearest 1/256 of a bubble.
    t = (np.arange(64) + 0.5) / 64.0
    mass = np.minimum(1.0, 7 * t) * np.minimum(1.0, 5.0 * (1.0 - t))
    quarter = np.clip(1.5 - t * 3.7, 0.0, 1.0)
    target = np.rint(np.array([mass, mass * quarter]) * 256.0).mean(axis=-1) / 256.0
    total = cells[:, :, :, :2].mean(axis=(1, 2), dtype="f8")
    drift = np.abs(total / target - 1.0).max()
    if drift > 0.00008:
        raise ValueError(f"Lost foam mass ({drift:.7f})")
    cells = cells[:-1]
    a, b, _, s = np.moveaxis(cells, -1, 0)
    # Aged lines are thin, compressed and broken. A young patch
    # scatters more evenly, and still shows the shape of its source.
    old = np.log(np.maximum(0.017, a - b))
    short = nd.gaussian_filter(old, (0, 1.06, 1.06), mode="wrap")
    long = nd.gaussian_filter(short, (0, 5.389, 5.389), mode="wrap")
    net = np.clip(0.487 + 0.673 * (old - long) + 0.314 * (long + 0.617), 0.0, 1.0)
    dense = np.clip(0.456 + 0.723 * (np.log(np.maximum(a, 0.017)) + 0.234), 0.0, 1.0)
    young = np.clip(0.437 + (b - 0.19) * 3.81, 0.0, 1.0)
    source = 0.54 - 0.548 * s
    coverage = np.stack((dense, net, young, source), axis=-1)
    # Keep the alpha channel nonzero. Some image loaders can discard
    # the colour data behind a fully transparent sample.
    img = np.rint(np.clip(coverage, 1.0 / 255.0, 1.0) * 255.0).astype("u1")
    pace = np.abs(img.astype("f") - np.roll(img.astype("f"), 1, axis=0)).mean(axis=(1, 2, 3))
    if pace.min() < 2.0 or pace[0] > 1.82 * np.median(pace):
        raise ValueError("Frozen or broken loop")
    skirt = np.pad(img, ((0, 0), (8, 8), (8, 8), (0, 0)), mode="wrap")
    atlas = skirt.reshape(8, 8, 256, 256, 4).transpose(0, 2, 1, 3, 4).reshape(2048, 2048, 4)
    dest.parent.mkdir(parents=True, exist_ok=True)
    Image.fromarray(atlas).save(dest)
    print(
        f"64 frames, 8 m patch, max relative mass error {drift:.7f}, seam step {pace[0]:.3f} vs median {np.median(pace):.3f}"
    )
    print(dest)


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("source", type=Path)
    p.add_argument("--output", type=Path, default=ROOT / "Tools/Scans/Bubbles.png")
    opt = p.parse_args()
    pack(opt.source, opt.output)
