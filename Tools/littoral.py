"""Trace the estimated area of visible sky, sun and wave reach around the islands.

Terrain depth is sampled in exactly the same triangles as the game. The red
channel is left empty for the run-time sea stacks, which cast into this map too.
"""

from pathlib import Path
import argparse
import numpy as np
import scipy.ndimage as nd

root = Path(__file__).resolve().parents[1]
extent = (4096, 2048)
origin = (608, -1024)


def survey(bed, left, bottom, w, h, pitch):
    """Height at texel centres, using the SW to NE diagonal of each survey cell."""
    x = (left + 2560 + pitch * (0.5 + np.arange(w, dtype="f"))) * 0.5
    y = (bottom + 2560 + pitch * (0.5 + np.arange(h, dtype="f"))) * 0.5
    j = np.clip(y.astype("i"), 0, 2559)[:, None]
    i = np.clip(x.astype("i"), 0, 2559)[None, :]
    u = np.clip(x[None, :] - i.astype("f"), 0, 1)
    v = np.clip(y[:, None] - j.astype("f"), 0, 1)
    a = (1 - np.maximum(u, v)) * bed[j, i] + np.minimum(u, v) * bed[j + 1, i + 1]
    return a + np.maximum(u - v, 0) * bed[j, i + 1] + np.maximum(v - u, 0) * bed[j + 1, i]


def shading(bed):
    # On a horizontal receiver, sin^2(elevation) is the fraction of the
    # cosine-weighted ambient light hidden in one azimuthal slice.
    outer = 300
    h, w = (a // 2 for a in extent)
    field = survey(bed, origin[0] - outer, origin[1] - 1210, w + outer + 900, h + outer + 1210, 1)

    def at(dx, dy):
        ix, iy = outer + int(round(dx)), 1210 + int(round(dy))
        return field[iy : iy + h, ix : ix + w]

    sky = np.zeros((h, w), "f")
    n = 20
    for i in range(n):
        azimuth = (i + 0.31) * 2 * np.pi / n
        x, y = np.cos(azimuth), np.sin(azimuth)
        slope = np.zeros_like(sky)
        for r in (1.83, 3.48, 5.8, 9.0, 14.0, 23.0, 38.0, 68.0, 113.0, 186.0, 281.0):
            np.maximum(slope, at(x * r, y * r) / r, out=slope)
        slope *= slope
        sky += slope / (1.0 + slope) / n
    sun = np.zeros_like(sky)
    # Direction *towards* the directional light, in the island coordinates.
    dx, dy = np.cos(np.radians(-53.4)), np.sin(np.radians(-53.4))
    tan = np.tan(np.radians(24.0))
    # A small penumbra also filters sub-metre survey quantization.
    t = 1.8
    while t < 1475.0:
        blocked = (at(dx * t, dy * t) - float(tan * t)) / float(1.47 + 0.047 * t) + 0.5
        np.maximum(sun, blocked, out=sun)
        t += 1.05 + t * 0.046

    def expand(a, sigma):
        return nd.zoom(nd.gaussian_filter(a, sigma), 2, order=1, mode="nearest", grid_mode=True)

    return expand(sky, 0.68), expand(np.minimum(sun, 1.0), 0.58)


def write(path):
    grid = np.fromfile(root / "Content/Valley/Spring.pwv", dtype="<u2").reshape(2561, 2561, 4)
    bed = grid[:, :, 0].astype("f") * 0.025 - 96
    h, w = extent
    z = survey(bed, *origin, w, h, 0.5)
    wet = z < 0.001
    # Correct EDT (pixel centres) back towards the submerged line.
    span = np.maximum(0.0, nd.distance_transform_edt(wet) * 0.5 - 0.25).astype("f")
    reach = nd.gaussian_filter(np.minimum(span / 24.0, 1.0), 0.86)
    sky, sun = shading(bed)
    bgra = np.zeros((h, w, 4), "u1")
    for k, layer in ((0, sky), (1, reach), (3, sun)):
        bgra[:, :, k] = np.round(255 * np.clip(layer, 0, 1)).astype("u1")
    # This patch is traced through the three-dimensional arch. Its upper
    # span casts shade on the water without closing the channel below it.
    with np.load(root / "Tools/Scans/ArchLight.npz") as cover:
        x, y, w, h = cover["box"]
        u, v = (x - origin[0]) * 2, (y - origin[1]) * 2
        if u < 0 or v < 0 or u + w > extent[1] or v + h > extent[0]:
            raise ValueError("Arch light falls outside the coastal survey")
        sea = bgra[v : v + h, u : u + w]
        coat = cover["pixels"]
        for k in (0, 2, 3):
            sea[:, :, k] = np.maximum(sea[:, :, k], coat[:, :, k])
        sea[:, :, 1] = np.minimum(sea[:, :, 1], coat[:, :, 1])
    # Mark the atlas rim as unused under clamp sampling.
    bgra[[0, -1], :] = bgra[:, [0, -1]] = (0, 255, 0, 0)
    assert bgra.nbytes == 33554432 and 0.02 < sky.mean() < 0.67
    assert 0 < sun[wet].mean() < 0.7
    path.parent.mkdir(exist_ok=True, parents=True)
    bgra.tofile(path)
    print(
        f"{path.name} — {wet.sum():,} sea samples, sky blocked {sky[wet].mean():.1%}, sun blocked {sun[wet].mean():.1%}"
    )


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, default=root / "Content/Valley/Littoral.pwv")
    write(parser.parse_args().output)
