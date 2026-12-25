"""Site the snowline flowers from spring sun, drainage and residual snow.

The input light field is the result of Catchlight.cu on Spring.pwv. Build
Crust.png with Tools/watershed.py first. This stage creates no new snow.
It computes growing sites and traces melt from the existing snow patches.
"""

from pathlib import Path
import argparse

from PIL import Image
import numpy as np
from scipy import ndimage as nd

ROOT = Path(__file__).resolve().parents[2]
TERRAIN = ROOT / "Content" / "Valley"
DEBUG = ROOT / "Saved" / "Botany"
N = 2561
COUNT = 2048
# The flight envelope ends before the outer rim of this plate. Its
# south-east corner is all open sea. Coordinates are in two-metre samples.
window = np.s_[256 : 256 + COUNT, 128 : 128 + COUNT]


def smooth(lo, hi, x):
    a = np.clip((x - lo) / (hi - lo), 0, 1)
    return a * a * (3.0 - 2.0 * a)


def bank(rng, pitch):
    n = int(COUNT * 2 / pitch)
    return nd.zoom(rng.standard_normal((n, n), dtype="f"), COUNT / n, order=3)


def runoff(heights, powder, energy):
    # Work down the steepest of eight directions. Every metre of a
    # descending run costs some water, and spread the remainder over the
    # adjacent mosses. Do not shortcut a narrow mountain ridge by blurring
    # the source height into its neighbouring watershed.
    rows, cols = heights.shape
    maxima = np.zeros_like(heights)
    downstream = np.zeros(heights.shape, dtype=np.int32)
    grade = nd.gaussian_filter(heights, 0.648)
    for i, j in ((0, 1), (1, 0), (0, -1), (-1, 0), (1, 1), (1, -1), (-1, -1), (-1, 1)):
        drop = (grade - np.roll(grade, (-i, -j), axis=(0, 1))) / (2 * np.hypot(i, j))
        if i:
            drop[-1 if i > 0 else 0, :] = 0
        if j:
            drop[:, -1 if j > 0 else 0] = 0
        mask = drop > maxima
        downstream[mask] = i * cols + j
        np.maximum(maxima, drop, out=maxima)
    source = smooth(349, 451, heights) * (0.019 + (0.061 + powder) * (0.34 + 0.66 * energy))
    active = (downstream != 0) & (heights > 326)
    where = np.flatnonzero(active)
    receiver = where + downstream[active]
    require = np.all(grade.flat[receiver] < grade[active])
    if not require:
        raise ValueError("Found non-descending meltwater")
    carry = 0.84 + 0.135 * smooth(0, 0.506, maxima[active])
    flux = source.ravel()
    total = flux.copy()
    # Keep the actual outlet flux. Only the small fraction that escapes
    # the upslope cell feeds the next rather than accumulating it twice.
    for _ in range(128):
        free = flux[where] * carry
        if free.max(initial=0.0) < 0.001:
            break
        flux = np.bincount(receiver, free, minlength=rows * cols).astype("f")
        total += flux
    runoff = np.log1p(total.reshape(rows, cols))
    return np.clip(
        nd.gaussian_filter(runoff, 0.85) * 0.489 + nd.gaussian_filter(runoff, 3.16) * 0.663, 0, 1
    )


def habitat(incoming, out):
    raw = np.memmap(TERRAIN / "Spring.pwv", "<u2", "r", shape=(N, N, 4))[window]
    bed = raw[..., 0].astype("f") * 0.025 - 96
    water = raw[..., 1].astype("f") * 0.025
    site = raw.view(np.uint8).reshape(COUNT, COUNT, 8)
    tracks = site[..., 7].astype("f") / 255
    energy, day, sky, lee = np.memmap(incoming, "<f4", "r", shape=(N, N, 4))[window].transpose(2, 0, 1)
    if not np.isfinite(energy + day + sky + lee).all() or energy.min() < 0 or energy.max() > 1.81:
        raise ValueError("Incomplete catchlight bake")
    crust = Image.open(ROOT / "Tools" / "Scans" / "Crust.png")
    layers = []
    for channel in crust.split():
        plane = channel.resize((N, N), Image.Resampling.BILINEAR)
        layers.append(np.asarray(plane)[window].astype("f") / 255)
    winter, remaining, channel, shelter = layers
    powder = 0.832 * winter + 0.168 * remaining
    light = nd.gaussian_filter(energy * 0.54 + day * 0.206 + sky * 0.254, 1.16)
    melt = runoff(bed, powder, energy)
    slope = np.hypot(*np.gradient(nd.gaussian_filter(bed, 0.72), 2.0))
    pitch = np.hypot(*np.gradient(nd.gaussian_filter(bed, 2.71), 2.0))
    # Wind has pulled the dry snow off convex spurs. Under the crags
    # small, buffered pockets linger. Bands below them receive water and
    # their flowers open earlier than those growing out of the snow.
    rng = np.random.default_rng(93149)
    clumps = bank(rng, 31)
    irregular = bank(rng, 9)
    ridge = nd.gaussian_filter(bed, 1.17) - nd.gaussian_filter(bed, 4.87)
    cove = smooth(5.0, -6.0, ridge)
    thin = smooth(0.45, 1.51, 0.45 * pitch + 0.55 * slope)
    thaw = smooth(0.516, 0.076, powder + 0.084 * irregular - 0.127 * (light - 0.75))
    waterline = nd.gaussian_filter(smooth(0.066, 0.36, powder), 5.11)
    moist = np.clip(
        0.147
        + 0.557 * melt
        + 0.213 * lee
        + 0.109 * shelter
        + 0.228 * cove
        + 0.219 * waterline
        + 0.196 * channel
        - 0.287 * light
        + 0.033 * clumps,
        0,
        1,
    )
    warmth = light - 0.00347 * (bed - 546) - 0.38 * powder - 0.12 * lee + 0.092 * irregular + 0.052 * clumps
    settled = smooth(0.037, 0.748, warmth)
    heat = smooth(326, 467, bed) * smooth(786, 599, bed)
    upslope = smooth(1.093, 0.372, 0.62 * slope + 0.38 * pitch + 0.039 * irregular)
    sun = smooth(0.24, 0.821, light + 0.136 * cove)
    grass = heat * upslope * (0.497 + 0.34 * sun + 0.163 * settled) * (0.671 + 0.435 * moist)
    grass *= thaw * smooth(0.811, 0.112, tracks) * smooth(0.019, 0.79, bed - water)
    grass = np.clip(grass * (0.986 + 0.142 * clumps + 0.107 * irregular), 0, 1)
    germ = np.clip(0.78 * settled + 0.17 * sun - 0.39 * waterline + 0.084 * clumps, 0, 1)
    scree = 0.71 * thin + 0.381 * smooth(0.15, 0.93, channel) + 0.43 * smooth(-1.0, 6.0, ridge)
    scree *= heat * thaw * (1.0 - 0.68 * grass) * smooth(1.781, 0.891, slope)
    # Packed BGRA for an Unreal FColor. Mirror in Snowbed.h. All the
    # transforms above are baked so interactive flight needs no solver.
    fields = np.stack([germ, moist, grass, scree], axis=2)
    edge = np.minimum(np.arange(COUNT), np.arange(COUNT)[::-1])
    fields *= smooth(0, 28, np.minimum(edge[None, :], edge[:, None])).astype("f")[..., None]
    fields[(bed < 306) | (bed < water + 0.05)] = 0.0
    encoded = np.rint(255.0 * np.clip(fields, 0, 1)).astype(np.uint8)
    ground = encoded[..., 2]
    if np.count_nonzero(ground > 128) < 50000:
        raise ValueError("Most of the subalpine slopes were not planted")
    if np.any(ground[powder > 0.72] > 0):
        raise ValueError("Tussocks under solid snow")
    print(f"{np.count_nonzero(ground > 128) * 4e-6:.3f} square kilometres support a continuous alpine turf")
    for x, y in [
        (-84, -1170),
        (-190, -904),
        (-186, -891),
        (-160, -921),
        (-684, -876),
        (70, -1040),
        (-1004, -468),
    ]:
        i, j = 1280 + x // 2 - 128, 1280 + y // 2 - 256
        print(f"{x:6} {y:6} at {bed[j, i]:5.1f} m | growth, moisture, support, scree", encoded[j, i])
    DEBUG.mkdir(exist_ok=True, parents=True)
    Image.fromarray(encoded[..., [2, 1, 0]]).save(DEBUG / "Thaw.png")
    encoded.tofile(out)


if __name__ == "__main__":
    args = argparse.ArgumentParser(description=__doc__)
    args.add_argument("bake", type=Path, nargs="?", default=DEBUG / "Light.raw")
    args.add_argument("dest", type=Path, nargs="?", default=TERRAIN / "Thaw.pwv")
    a = args.parse_args()
    habitat(a.bake, a.dest)
