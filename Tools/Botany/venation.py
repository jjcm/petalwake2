"""Bake the thin structures in Petalwake flower petals and leaves.

Each of the three rows of individual petals and three rows of leaves follows
the species order in Wildflower.h. Tangent slopes, pigment and thickness
are stored in linear R, G, B and A. No input photograph is needed.
"""

from pathlib import Path
import numpy as np
from PIL import Image
import scipy.ndimage as nd

ROOT = Path(__file__).resolve().parents[2]
N = 512
Y, X = np.mgrid[:N, :N].astype("f")
Y = (Y + 0.5) / N
X = 2 * (X + 0.5) / N - 1


def smooth(a, b, x):
    f = np.clip((x - a) / (b - a), 0, 1)
    return f * f * (3.0 - 2.0 * f)


def noise(rng, height, width):
    values = rng.standard_normal((height + 4, width + 4)).astype("f")
    return nd.map_coordinates(
        values, [Y * height + 1.47, (0.5 * X + 0.5) * width + 1.58], order=3, mode="reflect"
    )


def petal(rng, species, x, y, wrinkle):
    # Each bundle splays out from the base. Some strands part in the
    # first third. Others divide only just before the free margin.
    veins = np.zeros_like(x)
    narrow = np.zeros_like(x)
    count = (5, 9, 7, 4, 5, 8, 6, 4, 5, 6, 7, 4)[species]
    arch = np.sin(y * np.pi)
    for n in range(count):
        u = (n + 0.5) / count
        destination = 2.0 * u - 1.0 + rng.uniform(-0.51, 0.51) / count
        phase = rng.uniform(0.0, np.pi * 2.0)
        drift = destination * (0.746 + 0.277 * y) + arch * rng.uniform(-0.062, 0.062)
        drift += 0.023 * np.sin(7.74 * y + phase) + 0.011 * np.sin(16.87 * y + phase * 0.772)
        width = rng.uniform(0.008, 0.014) * (1.17 - 0.66 * y)
        dist = (x - drift) / width
        veins += np.exp(-0.5 * dist**2) * (0.92 - 0.44 * y)
        for side in (-1.0, 1.0):
            at = rng.uniform(0.061, 0.73)
            fork = smooth(at, at + rng.uniform(0.16, 0.49), y)
            displacement = side * fork * rng.uniform(0.29, 0.99) / count
            stem = drift + displacement + 0.023 * fork * np.sin(5.36 * y + phase * 2.0)
            width2 = width * (0.54 + 0.28 * fork)
            narrow += np.exp(-0.5 * ((x - stem) / width2) ** 2) * smooth(at - 0.06, at + 0.02, y)
            second = at + rng.uniform(0.111, 0.31)
            top = stem - 0.43 * displacement * smooth(second, second + 0.19, y)
            narrow += 0.51 * np.exp(-(((x - top) / width2) ** 2)) * smooth(second - 0.05, second + 0.18, y)
    veins = np.minimum(veins, 1.24)
    narrow = np.minimum(narrow, 1.18)
    crease = 0.65 * veins + 0.397 * narrow
    ridge = np.cos((x + wrinkle * 0.037 + 0.14 * np.sin(2.0 * y)) * (56 + species * 1.62))
    rim = smooth(0.861, 1.0, np.maximum(1.13 * y, np.abs(x)))
    throat = smooth(0.41, 0.156, y)
    speckle = np.zeros_like(x)
    for _ in range(38):
        u = rng.uniform(-0.95, 0.95)
        v = 0.068 + 0.456 * rng.beta(1.6, 2.31)
        radius = rng.uniform(0.005, 0.028)
        speckle += rng.uniform(0.32, 0.97) * np.exp(
            -(((x - u) * 0.581) ** 2 + (y - v) ** 2) / (radius * radius)
        )
    spotting = (0.29, 0.52, 0.21, 0.63, 0.78, 0.47, 0.81, 0.24, 0.246, 0.968, 0.795, 0.189)[species]
    speckle = np.minimum(speckle, 1.0) * spotting
    colour = 0.519 - 0.241 * crease - 0.293 * speckle + 0.027 * ridge + 0.051 * rim - 0.081 * throat
    if species == 8:  # Crocus, veins lengthen into stripes at the base
        stripes = np.exp(-((0.61 * np.sin(x * 9.6 - 0.058 * y + wrinkle * 0.013) / 0.23) ** 2))
        colour -= 0.139 * stripes * smooth(0.83, 0.17, y)
    elif species == 9:  # Gentian, nectar guides and throat markings
        bars = np.exp(-0.5 * ((abs(x) - 0.521 + 0.19 * y) / 0.068) ** 2) * smooth(0.606, 0.182, y)
        colour -= 0.241 * bars + 0.189 * speckle
    elif species == 10:
        colour -= 0.22 * speckle
    height = 0.726 * crease + 0.169 * ridge + 0.26 * wrinkle + 0.129 * throat
    thickness = 0.407 + 0.39 * crease + 0.173 * throat + 0.128 * speckle - 0.164 * rim
    return height, colour, thickness


def leaf(rng, species, x, y, wrinkle):
    # The tapering midrib feeds alternate curving secondaries. Smaller
    # capillaries fork from them before reaching the serrated margin.
    x = x - 0.013 * np.sin(y * 7.01 + species) - 0.009 * wrinkle
    main = np.exp(-0.5 * (x / (0.049 - 0.028 * y)) ** 2)
    secondary = np.zeros_like(x)
    finer = np.zeros_like(x)
    count = (7, 10, 6, 9, 5, 8, 7, 6, 5, 6, 9, 8)[species]
    for side in (-1.0, 1.0):
        d = side * x
        start = smooth(-0.023, 0.056, d)
        for j in range(count):
            y0 = (j + 0.34 + side * 0.104 + rng.uniform(-0.171, 0.171)) / count - 0.032
            turn = 0.092 + 0.165 * (1.0 - max(y0, 0.01))
            p = y0 + turn * (d * 0.711 + d * d * 0.29) + 0.019 * np.sin(0.677 * j + d * 3.74)
            veins = start * np.exp(-0.5 * ((y - p) / (0.0087 - 0.0041 * d)) ** 2)
            secondary += veins * (0.869 - 0.37 * d)
            for s in (1.0, -1.0):
                f = rng.uniform(0.14, 0.573)
                br = p + s * 0.62 / count * smooth(f, f + 0.429, d)
                finer += start * 0.58 * smooth(f, f + 0.24, d) * np.exp(-0.5 * ((y - br) / 0.0041) ** 2)
    mid = main * (0.96 - 0.37 * y)
    edge = smooth(0.63, 1.0, np.abs(x))
    if species == 8:
        secondary *= 0.12
        finer *= 0.09
        mid += 0.29 * smooth(0.8, 0.69, abs(x)) * (0.52 + 0.48 * np.cos(x * 22.11))
    height = 1.21 * mid + 0.614 * secondary + 0.27 * finer + wrinkle * 0.54
    colour = 0.441 + 0.269 * mid + 0.132 * secondary + 0.098 * finer + 0.066 * edge + wrinkle * 0.058
    thickness = 0.62 + 0.284 * mid + 0.131 * secondary + 0.071 * finer - 0.156 * edge
    return height, colour, thickness


def specimen(index):
    is_leaf = index >= 12
    kind = index % 12
    # Existing species retain their actual vein patterns. Allocate
    # independent seeds for both faces of the four new plants.
    seed = (kind + 8 * int(is_leaf)) if kind < 8 else kind + 8 + 4 * int(is_leaf)
    rng = np.random.default_rng(210317 + seed * 413)
    wrinkle = 0.39 * noise(rng, 5, 12) + 0.216 * noise(rng, 13, 22) + 0.139 * noise(rng, 28, 26)
    pore = 0.78 * noise(rng, 141, 125) + 0.41 * noise(rng, 63, 66)
    grain = noise(rng, 245, 216)
    x = X + 0.007 * noise(rng, 17, 13) + 0.0034 * pore
    y = Y + 0.008 * noise(rng, 7, 12) + 0.0016 * grain
    fn = leaf if is_leaf else petal
    height, colour, thickness = fn(rng, kind, x, y, wrinkle)
    height = nd.gaussian_filter(height + 0.039 * pore + 0.018 * grain, 0.68)
    v, u = np.gradient(height)
    scale = 1.491 if is_leaf else 1.221
    pigment = colour + 0.048 * wrinkle + 0.026 * pore + 0.018 * grain
    optical = nd.gaussian_filter(thickness + 0.049 * wrinkle + 0.03 * pore + 0.021 * grain, 1.74)
    patch = np.stack((0.5 - scale * u, 0.5 - scale * v, pigment, optical), axis=-1)
    return np.uint8(np.clip(patch * 255 + 0.5, 0.0, 255.0))


def main():
    atlas = np.empty((N * 8, N * 4, 4), np.uint8)
    for index in range(24):
        j, i = divmod(index, 4)
        patch = specimen(index)
        atlas[j * N : (j + 1) * N, i * N : (i + 1) * N] = patch
    # Fill the remaining two bands by reflection so the last leaf
    # remains stable as the texture is filtered down for the distance.
    atlas[6 * N :] = atlas[6 * N - 1 : 4 * N - 1 : -1]
    assert (atlas.std(axis=(0, 1)) > 7.0).all()
    print(
        "R/G slopes, B pigment, A thickness",
        atlas.shape,
        "average",
        atlas.mean(axis=(0, 1)).round(2),
        "SD",
        atlas.std(axis=(0, 1)).round(2),
    )
    Image.fromarray(atlas).save(ROOT / "Tools" / "Scans" / "Venation.png")


if __name__ == "__main__":
    main()
