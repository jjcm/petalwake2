"""Illustrate a north-up courier's map from the same survey that supports flight.

An ordinary texture, made offline. In game the ink marks and the broom are
drawn on top in map metres so the bird's-eye view and the camera agree.
"""

from pathlib import Path
import argparse
import struct

import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage as nd

ROOT = Path(__file__).resolve().parents[1]
VALLEY = ROOT / "Content" / "Valley"
OUT = ROOT / "Tools" / "Scans" / "Chart.png"
# The displayed plate crops the top and bottom 1/16th. See FlightMap.cpp.
RADIUS = 2240
SIDE = 2048
DX = RADIUS * 2 / SIDE


def clamp(a):
    return np.clip(a, 0, 1)


def mix(a, b, weight):
    t = clamp(weight)[..., None]
    return a * (1 - t) + np.asarray(b, dtype="f") * t


def lin(a, b, x):
    return clamp((x - a) / (b - a))


def field(rng, spacing):
    n = round(SIDE / spacing)
    grid = rng.standard_normal((n, n), dtype=np.float32)
    return nd.zoom(grid, SIDE / n, order=3)


def sample():
    src = np.memmap(VALLEY / "Spring.pwv", dtype="<u2", shape=(2561, 2561, 4), mode="r")
    biomes = src.view(np.uint8).reshape(2561, 2561, 8)
    u = 1280 + ((np.arange(SIDE, dtype="f") + 0.5) * DX - RADIUS) * 0.5
    loc = np.array(np.meshgrid(u, u))

    def plate(s):
        return nd.map_coordinates(s.astype("f"), loc[::-1], order=1)

    h = plate(src[..., 0]) * 0.025 - 96
    water = plate(src[..., 1]) * 0.025
    stone, trees, grass, path = [plate(biomes[..., i]) / 255 for i in range(4, 8)]
    # The ridge arch is built above open ocean as a separate solid.
    # Composite its silhouette on the paper. Never fill in the seabed.
    with (VALLEY / "Arch.pwv").open("rb") as src:
        tag, nx, ny, nz, _, _, lz, lv, lu, step, cx, cy, angle = struct.unpack("<4s5i7f", src.read(52))
        if tag != b"PWR1":
            raise ValueError("Unknown arch survey")
        src.seek(nx * ny * nz, 1)
        roof = np.fromfile(src, "u1", nx * ny * 2).reshape(ny, nx, 2)[..., 0].astype("f") * step + lz
    coord = (u - 1280) * 2
    sx = np.flatnonzero(abs(coord - cx) < 108)
    sy = np.flatnonzero(abs(coord - cy) < 108)
    dy, dx = np.ix_(coord[sy] - cy, coord[sx] - cx)
    a, b = np.cos(np.deg2rad(angle)), np.sin(np.deg2rad(angle))
    cap = nd.map_coordinates(
        roof, [(dx * a + dy * b - lv) / step, (dy * a - dx * b - lu) / step], order=1, cval=-99.0
    )
    patch = np.ix_(sy, sx)
    h[patch] = np.maximum(h[patch], cap)
    stone[patch] = np.maximum(stone[patch], lin(-1.0, 24.0, cap) * 0.85)
    return h, water, stone, trees, grass, path


def print_map(outfile):
    rng = np.random.default_rng(72133)
    bed, water, stone, trees, grass, path = sample()
    depth = water - bed
    wet = depth > 0.0
    sea = nd.distance_transform_edt(wet).astype("f") * DX
    height = nd.gaussian_filter(np.maximum(water, bed), 1.5)
    # Alpenglow in the northwest, a little bounce off the snow to the south.
    dy, dx = np.gradient(height, DX)
    slope = np.hypot(dy, dx)
    light = (0.6 * dy + 0.74 * dx + 0.72) / np.sqrt(1.0 + 1.14 * slope * slope) - 0.61
    bush = nd.gaussian_filter(trees, 4.05)
    chalk = nd.gaussian_filter(stone, 4.0)
    flower = nd.gaussian_filter(grass, 3.5)
    fibre = field(rng, 21.0)
    salt = field(rng, 6.0)
    rag = field(rng, 94.0)
    paper = rng.standard_normal(height.shape, dtype="f")
    wash = fibre * 0.072 + salt * 0.057 + rag * 0.067
    ink = mix(np.array([181.0, 191.0, 129.0], dtype="f"), [101.0, 154.0, 113.0], 0.44 + wash)
    ink = mix(ink, [226, 206, 122], lin(0.08, 0.86, flower + 0.134 * fibre) * 0.89)
    ink = mix(ink, [33, 101, 82], lin(0.015, 0.584, bush + 0.062 * fibre) * 0.926)
    ink = mix(ink, [170, 158, 133], lin(0.136, 0.971, chalk + wash) * 0.78)
    snow = lin(504, 819, height + 21.0 * rag + 17.0 * fibre - 69.0 * slope)
    ink = mix(ink, [250, 243, 216], snow)
    # Cut light into the raised side of each contour and drag a dry
    # nib along its shaded rim. Line weights are measured on the plate.
    for period, width, opacity in ((50, 1.22, 0.31), (200, 2.07, 0.36)):
        z = (height + 0.16 * salt) % period
        dist = np.minimum(z, period - z) / (DX * np.maximum(0.071, slope))
        line = lin(width, 0.0, dist) * lin(0.04, 0.31, slope) * lin(4.3, 1.17, slope)
        ink = mix(ink, [85, 73, 52], line * opacity)
    relief = np.tanh(light * 1.55)
    ink = mix(ink, [250, 239, 186], 0.54 * np.maximum(0.0, relief))
    ink = mix(ink, [41, 74, 83], 0.69 * np.maximum(0.0, -relief))
    # Thin warm trails over the relief. Widen only subpixel paths.
    road = nd.maximum_filter(path, 3)
    ink = mix(ink, [236, 176, 92], nd.gaussian_filter(road, 0.64) * 0.89)
    ink = mix(ink, [255, 239, 187], path * 0.92)
    ink = mix(ink, [241, 214, 157], nd.maximum_filter(wet, 5) * 0.64)
    ocean = mix(
        np.array([122.0, 189.0, 169.0], dtype="f"),
        [27, 102, 123],
        0.32 + lin(0, 259, sea) * 0.572 + 0.63 * wash,
    )
    ocean = mix(ocean, [19, 80, 103], lin(260, 763, sea) * 0.623)
    channel = lin(0.01, 2.0, depth)
    freshwater = lin(0, 9, water)
    ocean = mix(ocean, [36, 118, 134], freshwater * (0.83 + 0.12 * channel))
    # Bathymetric ribbons break into flecks where the shore is steep.
    for radius, opacity in ((8, 0.87), (17, 0.5), (30, 0.32), (51, 0.17), (88, 0.122)):
        stroke = lin(3.85, 0.0, abs(sea - radius - 0.5 * salt))
        ocean = mix(ocean, [232, 240, 196], stroke * opacity)
    ink = mix(ink, ocean, wet.astype("f"))
    # A handful of broken, shallow wavelets in the open water.
    grain = 2.86 * fibre + 1.5 * rag + 2.1 * salt + 3.41 * paper
    ink += grain[..., None]
    out = Image.fromarray(np.uint8(np.clip(ink, 0, 255)))
    pen = ImageDraw.Draw(out, "RGBA")
    for x, y in rng.integers(9, SIDE - 9, size=(5349, 2)):
        if sea[y, x] < 81:
            continue
        length = int(rng.integers(6, 15))
        pen.arc((x - length, y - 5, x, y + 1), 20, 160, fill=(218, 237, 214, 65))
        pen.arc((x, y - 5, x + length, y + 1), 20, 160, fill=(218, 237, 214, 65))
    # Cluster little spruce silhouettes inside the dark forest strokes.
    for x, y in rng.integers(6, SIDE - 8, size=(27256, 2)):
        if wet[y, x] or bush[y, x] < 0.32 or trees[y, x] < rng.uniform(0.18, 1.25):
            continue
        w = int(rng.integers(2, 5))
        pen.polygon([(x - w, y + 3), (x, y - 2 * w), (x + w, y + 3)], fill=(20, 58, 51, 137))
        pen.line([(x - w, y + 2), (x - 1, y - 2 * w)], fill=(242, 233, 175, 171))
    outfile.parent.mkdir(exist_ok=True, parents=True)
    out.save(outfile, compress_level=3)
    print(f"Chart saved to {outfile}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", nargs="?", type=Path, default=OUT)
    print_map(parser.parse_args().output)
