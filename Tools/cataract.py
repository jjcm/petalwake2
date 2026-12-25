"""Periodic textures for aerated water. R: torn sheet. G: channels.
B: lateral drift. A: beads. Run with numpy, scipy and Pillow before the
first material import or when changing the profile of the curtains.
"""

from pathlib import Path
import numpy as np
from scipy import ndimage
from PIL import Image

N = 1024
rng = np.random.default_rng(27842)
y, x = np.mgrid[:N, :N].astype("f")


def field(n, m):
    # Generate a periodic field with independently controlled correlation
    # across and along the water. Normalize before warping so the filaments
    # do not all disappear at short wavelength.
    p = rng.standard_normal((m, n), dtype="f")
    r = ndimage.zoom(p, (N / m, N / n), order=3, mode="grid-wrap", grid_mode=True)
    return (r - r.mean()) / r.std()


def displaced(p, dx, dy):
    return ndimage.map_coordinates(p, [y + dy, x + dx], order=1, mode="grid-wrap")


def threshold(a, b, v):
    t = np.clip((v - a) / (b - a), 0, 1)
    return t * t * (3.0 - 2.0 * t)


def main():
    # The curl of a shared potential changes the width and direction of
    # falling filaments. Small vortices sit on the large, slower rolls.
    stream = field(8, 5) * 23.0 + field(19, 11) * 8.0 + field(43, 29) * 2.3
    sx = (np.roll(stream, -1, 0) - np.roll(stream, 1, 0)) * 4.2
    sy = (np.roll(stream, 1, 1) - np.roll(stream, -1, 1)) * 4.2
    dx = sx + field(6, 7) * 13.0 + field(16, 14) * 4.0 + field(88, 106) * 1.61
    dy = sy + field(9, 6) * 19.0 + field(36, 23) * 5.34
    belts = field(19, 7) * 0.63 + field(41, 21) * 0.53 + field(119, 67) * 0.287 + field(247, 118) * 0.2
    torn = displaced(belts, dx * 0.74, dy * 0.85)
    threads = field(88, 6) * 0.56 + field(164, 13) * 0.49 + field(412, 33) * 0.29 + field(23, 5) * 0.36
    jet = displaced(threads, dx * 0.497, dy * 0.41)
    gust = displaced(field(11, 6) + 0.64 * field(36, 17) + 0.321 * field(114, 72), dx * 0.417, dy * 0.58)
    bead = displaced(
        field(152, 97) * 0.76 + field(417, 324) * 0.53 + field(54, 57) * 0.32, dx * 0.81, dy * 0.61
    )
    # Keep intermediate alpha, so droplets pull apart over time in the
    # shader and distant mip levels converge back to a translucent body.
    layers = [
        threshold(-1.41, 1.26, torn),
        threshold(-1.24, 1.31, jet),
        threshold(-2.49, 2.49, gust),
        threshold(-0.367, 1.67, bead + 0.184 * torn),
    ]
    data = np.stack(layers, axis=-1)
    print("Mean", data.mean(axis=(0, 1)).round(3), "spread", data.std(axis=(0, 1)).round(3))
    assert data.shape == (N, N, 4) and np.isfinite(data).all()
    Image.fromarray((data * 255.0 + 0.5).astype("u1")).save(
        Path(__file__).parent / "Scans/Cataract.png", compress_level=5
    )


if __name__ == "__main__":
    main()
