"""Project direct illumination through both distant cloud banks.

Intersect sunlight with the two cylinders used in banks.ush. Back projection
through z=0 maps a ray at any altitude into a single pair of coordinates.
"""

from pathlib import Path
import argparse
import numpy as np
from PIL import Image
from scipy import ndimage

ROOT = Path(__file__).resolve().parents[2]
SIDE = 1024
BASE = (-5900.0, -4100.0)
WIDTH = 10240.0
LIGHT = np.deg2rad(-53.4)
SLOPE = np.tan(np.deg2rad(24.0))


def bake(path):
    with Image.open(ROOT / "Tools/Scans/Horizon.png") as texture:
        alpha = np.array(texture.getchannel("A"), dtype="f") / 255.0
    print("Sky transparency", alpha.shape)
    field = (np.arange(SIDE) + 0.5) * WIDTH / SIDE
    x = BASE[0] + field[None, :]
    y = BASE[1] + field[:, None]
    c, s = np.cos(LIGHT), np.sin(LIGHT)
    near = x * c + y * s
    apart = x * s - y * c
    layers = []
    for layer, (radius, angle) in enumerate([(14700.0, 0.641), (6130.0, 1.11)]):
        h, w = alpha.shape
        t = np.sqrt(np.maximum(0.01, radius * radius - apart**2)) - near
        u = np.arctan2(y + s * t, x + c * t) / np.pi * 0.5 + 0.5
        v = (angle - np.arctan2(t * SLOPE, radius)) / (angle + 0.037)
        col = u * w - 0.5
        line = (layer + np.clip(v, 0.016, 0.984)) * (h * 0.5) - 0.5
        mask = ndimage.map_coordinates(alpha, [line, col], order=1, mode="nearest")
        mask *= (v > 0.014) & (v < 0.972) & (t > 0) & (np.abs(apart) < radius)
        # An angular penumbra around the centre of the sun and a
        # wider, softer component from the surrounding sky.
        px = 0.0026 * radius * SIDE / WIDTH
        band = 0.747 * ndimage.gaussian_filter(mask, px) + 0.253 * ndimage.gaussian_filter(mask, px * 4.7)
        print("Bank", layer, "solar obstruction", np.percentile(band, [2, 25, 50, 75, 98]).round(3))
        layers.append(band)
    trans = (1.0 - 0.61 * layers[0]) * (1.0 - 0.96 * layers[1])
    plane = np.clip(1.0 - trans, 0.0, 1.0)
    for a, b, h in [
        (-680, -280, 241),
        (-395, -213, 127),
        (1100, -28, 2),
        (742, 343, 172),
        (-71, -1096, 525),
        (-460, 740, 823),
        (-178, 302, 985),
    ]:
        i = round((a - c * h / SLOPE - BASE[0]) * SIDE / WIDTH - 0.5)
        j = round((b - s * h / SLOPE - BASE[1]) * SIDE / WIDTH - 0.5)
        print(f"{a} {b} {h} -> {plane[j, i]:.3f}")
    path.parent.mkdir(exist_ok=True, parents=True)
    # The second and third bands soften the penumbra at distance
    # without a hardware mip change during a rapid dive.
    layers = np.stack(
        [plane, ndimage.gaussian_filter(plane, 4.2), ndimage.gaussian_filter(plane, 11.0)], axis=2
    )
    Image.fromarray(np.rint(layers * 255.0).astype("u1")).save(path)


if __name__ == "__main__":
    arg = argparse.ArgumentParser(description=__doc__)
    arg.add_argument("--output", type=Path, default=ROOT / "Tools/Scans/Penumbra.png")
    bake(arg.parse_args().output)
