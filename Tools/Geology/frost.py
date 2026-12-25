"""Wind deposition, avalanching and late spring melt on the two-metre grid.

Red holds the remaining snow cover, green the winter mantle on supporting
slopes, blue a running-water stain and alpha the fraction of occluded sky.
"""

from pathlib import Path
import argparse
import numpy as np
from scipy import ndimage as nd
from PIL import Image

ROOT = Path(__file__).resolve().parents[2]


def smooth(lo, hi, g):
    t = np.clip((g - lo) / (hi - lo), 0, 1)
    return t * t * (3 - 2 * t)


def lay(z, sun, shelter, channels, destination):
    # Concentrate the redistribution pass on the mountain side of the
    # survey. The low plains and sea retain the two exposure channels.
    image = np.zeros(z.shape + (4,), np.uint8)
    image[:, :, 2] = np.rint(nd.gaussian_filter(channels, 0.56) * 255)
    image[:, :, 3] = np.rint(nd.gaussian_filter(shelter, 0.76) * 255)
    region = np.s_[:, 0:1705]
    h = z[region]
    g = nd.gaussian_filter(h, 1.37)
    wide = nd.gaussian_filter(h, 5.7)
    dy, dx = np.gradient(g, 2.0)
    sy, sx = np.gradient(wide, 2.0)
    grade = np.hypot(dx, dy)
    incline = np.hypot(sx, sy)
    up = 1 / np.sqrt(1 + grade * grade)
    broad = 1 / np.sqrt(1 + incline * incline)
    shade = nd.gaussian_filter(sun[region], 3.4)
    north = (0.733 * sy - 0.545 * sx) * broad
    lee = (0.831 * sx + 0.556 * sy) * broad
    x = np.arange(h.shape[1], dtype="f")[None, :] * 2 - 2560
    y = np.arange(h.shape[0], dtype="f")[:, None] * 2 - 2560
    ridge = g - wide
    saddle = np.hypot(x + 684.0, y + 876.0)
    # Snow falls on the high ground, collects behind the saddle and
    # survives longer on faces turned away from the afternoon sun.
    cold = h + 38 * shade - 56 * north + 26 * shelter[region] + 98 * smooth(172, 28, saddle)
    fall = smooth(526, 839, cold)
    powder = fall * (0.92 - 0.352 * lee - 0.28 * smooth(0, 15, ridge) + 0.28 * smooth(-1.0, -16, ridge))
    # The stable fraction depends on the shoulder, not a single steep
    # sample. A cliff can shed a whole catchment into a persistent fan.
    angle = grade * 0.54 + incline * 0.46
    store = (0.053 + 0.97 * smooth(1.88, 0.31, angle)) * (0.523 + 0.648 * fall)
    snow = powder.copy()
    directions = [(-1, 0), (1, 0), (0, -1), (0, 1), (-1, -1), (-1, 1), (1, -1), (1, 1)]
    slopes = []
    total = np.zeros_like(snow)
    for a, b in directions:
        drop = np.maximum(g - np.roll(g, (-a, -b), (0, 1)), 0.0)
        drop *= 0.707 if a * b else 1.0
        if a:
            drop[-1 if a > 0 else 0, :] = 0
        if b:
            drop[:, -1 if b > 0 else 0] = 0
        drop *= drop
        slopes.append(drop)
        total += drop
    for delta in slopes:
        delta /= np.maximum(0.001, total)
    mobile = smooth(0.016, 0.34, total) * (0.19 + 0.69 * smooth(0.23, 0.89, angle))
    for _ in range(26):
        out = np.maximum(snow - store, 0) * mobile
        snow -= out
        for delta, (a, b) in zip(slopes, directions):
            snow += np.roll(out * delta, (a, b), (0, 1))
    before = powder.sum(dtype=np.float64)
    after = snow.sum(dtype=np.float64)
    if not np.isclose(after, before, rtol=1.0e-5):
        raise ValueError("Lost snow while redistributing " + str(after - before))
    melt = (1.0 - smooth(541.0, 834.0, cold)) * (0.412 + 0.216 * smooth(0, 9, ridge))
    cap = np.maximum(snow - melt, 0.0)
    # Banked material can survive at 35-40 degrees. Narrow chips and
    # vertical faces remain bare, including the roll-over at a crest.
    holding = smooth(0.332, 0.851, 0.621 * up + 0.379 * broad)
    depth = (0.846 * cap + 0.26 * powder * holding) * smooth(493.0, 684.0, cold)
    depth += 0.04 * fall
    depth = np.clip(depth, 0, 1)
    aged = nd.gaussian_filter(depth, 2.03)
    sheet = depth * 0.689 + aged * 0.311
    mineral = holding * fall
    image[region + (0,)] = np.rint(nd.gaussian_filter(sheet, 0.63) * 255)
    image[region + (1,)] = np.rint(nd.gaussian_filter(mineral, 1.52) * 255)
    # A separate resize per plane avoids a colour conversion wherever
    # the ambient occlusion (alpha) plane happens to be zero.
    layers = [
        Image.fromarray(plane).resize((4096, 4096), Image.Resampling.BICUBIC)
        for plane in image.transpose(2, 0, 1)
    ]
    Image.merge("RGBA", layers).save(destination, compress_level=1)
    print(
        "Winter mass residual",
        round(abs(after - before) / max(1.0, before), 9),
        "km² > half covered",
        round(np.count_nonzero(sheet > 0.5) * 0.000004, 2),
    )


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("field", type=Path, default=ROOT / "Saved/Geology/Inner.dat", nargs="?")
    args = parser.parse_args()
    data = np.memmap(args.field, "<f4", mode="r", offset=4 * 2561**2, shape=(2561, 2561, 4))
    lay(*[data[:, :, k] for k in range(4)], ROOT / "Tools/Scans/Crust.png")


if __name__ == "__main__":
    main()
