"""Resolve the summit approach on a one-metre mesh.

The outer edge is constrained to the longer edges of the neighbouring
tiles. Within that outline we retain a mix of the original slope and
cubic curvature, imprinted with the same two casts used for the coast.
"""

from pathlib import Path
import numpy as np
from scipy import ndimage as nd
from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
VALLEY = ROOT / "Content/Valley"


def build():
    start, end = -896, -384
    base, top = -1152, -640
    data = np.memmap(VALLEY / "Spring.pwv", dtype="<u2", mode="r", shape=(2561, 2561, 4))
    z = data[(base + 2560) // 2 : (top + 2560) // 2 + 1, (start + 2560) // 2 : (end + 2560) // 2 + 1, 0]
    z = z.astype("f") * 0.025 - 96
    casts = np.memmap(VALLEY / "Limestone.pwv", dtype="<i2", mode="r", shape=(512, 512, 2))
    x = np.arange(start, end + 1, dtype="f")[None, :]
    y = np.arange(base, top + 1, dtype="f")[:, None]
    i = (x - start) * 0.5
    j = (y - base) * 0.5
    ground = nd.map_coordinates(z, np.broadcast_arrays(j, i), order=3, mode="mirror")
    edge = nd.map_coordinates(z, np.broadcast_arrays(j, i), order=1)
    # Remove narrow unsupported crests left by the DEM resampling.
    # Filtering across the ridge is limited to a few metres.
    dx, dy = [nd.gaussian_filter(ground, 0.98, order=order) for order in [(0, 1), (1, 0)]]
    grade = np.hypot(dx, dy)
    pitch = 1 / np.sqrt(1 + grade * grade)
    interior = np.minimum(np.minimum(x - start, end - x), np.minimum(y - base, top - y))

    def mix(a, b, f):
        return a + (b - a) * f

    def fade(g, a, b):
        u = np.clip((g - a) / (b - a), 0, 1)
        return u * u * (3.0 - 2.0 * u)

    mask = (
        fade(interior, 1.2, 27.0)
        * fade(np.hypot(x + 684.0, y + 876.0), 24.0, 59.0)
        * fade(ground, 505.0, 626.0)
    )
    curvature = nd.gaussian_filter(ground, 1.136) - ground
    smoothed = ground + np.clip(curvature, -2.1, 1.84) * (0.389 + 0.33 * fade(grade, 0.39, 1.75))

    def cut(a, b, channel):
        u, v = np.broadcast_arrays(512.0 * b - 0.5, 512.0 * a - 0.5)
        return (
            nd.map_coordinates(casts[:, :, channel].astype("f"), [u, v], mode="grid-wrap", order=1)
            / 32767.0
        )

    # Two strikes cut the same bed. Warp the fracture lines past buried
    # bands so the chip spacing can change across a continuous wall.
    dip = smoothed + 0.087 * y - 0.056 * x + 0.77 * np.sin(0.064 * y) + 1.9 * np.sin(0.024 * x + 0.021 * y)
    faults = cut((0.786 * x + 0.73 * y - 0.196 * smoothed) * 0.023, -0.029 * dip + 0.002 * x, 1)
    grain = cut((y + 0.319 * x - 0.121 * smoothed) * 0.0321 + 0.022 * faults, -0.049 * dip + 0.011 * x, 0)
    cross = cut((x - 0.463 * y - 0.103 * smoothed) * 0.058 + 0.038 * grain, 0.094 * dip + 0.013 * y, 1)
    veins = cut((x + 0.764 * y) * 0.148, dip * 0.193 + 0.021 * faults, 0)
    cast = mix(grain, cross, np.abs(dy) / (grade + 0.001)) * 0.62 + 0.8 * faults + 0.23 * veins
    scale = 0.219 + 0.779 * fade(pitch, 0.866, 0.213)
    flank = smoothed + cast * scale
    # The unconsolidated part of a snow cornice bridges small cracks
    # and spills past the sharp crest of a block. Let it round off
    # the lee side instead of stamping the bare rock over the snow.
    # Keep adjustments in the shared plate used by flight, shade, the
    # plant anchors and the detailed mesh, including the tile joins.
    with Image.open(ROOT / "Tools/Scans/Crust.png") as source:
        plane = np.asarray(source.getchannel("R"), dtype="f") / 255.0
    sy, sx = np.broadcast_arrays(0.5 + y / 5122.0, 0.5 + x / 5122.0)
    pack = nd.map_coordinates(plane, [sy * 4096.0 - 0.5, sx * 4096.0 - 0.5], order=1)
    drift = fade(pack, 0.47, 0.946) * fade(ground, 669.0, 763.0)
    roundcap = nd.gaussian_filter(smoothed, 2.06)
    cornice = nd.shift(roundcap, (0.67, 0.99), order=3, mode="nearest")
    shelf = mix(roundcap, cornice, 0.37)
    bank = nd.gaussian_filter(smoothed, 0.93) + 0.072 * cast
    bank += np.clip((shelf - bank) * 0.736, -1.06, 0.942) + 0.17
    flank = mix(flank, bank, drift)
    z1 = mix(edge, flank, mask)
    assert np.isfinite(z1).all() and np.max(abs(z1 - edge)) < 14
    raw = np.rint((z1 + 96) * 40).astype("<u2")
    raw.tofile(VALLEY / "Cirque.pwv")
    print(
        "Saddle range",
        z1.min(),
        z1.max(),
        "m. Maximum offset",
        round(float(np.max(abs(z1 - edge))), 3),
        "m",
    )


if __name__ == "__main__":
    build()
