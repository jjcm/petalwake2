"""Check baked geography independently of Unreal, using the delivered elevations."""

import numpy as np
from scipy import ndimage as nd

from watershed import OUT, stops, river
from banks import spill


def check_stream(name, surface, depth, labels, x, y, ocean):
    u = np.rint((x + 2560) / 2).astype(int)
    v = np.rint((y + 2560) / 2).astype(int)
    p = depth[v, u]
    z = surface[v, u]
    dry = np.flatnonzero((p < 0.1) | (labels[v, u] != ocean))
    if len(dry):
        i = int(dry[0])
        raise ValueError(f"Broken {name} near ({x[i]:.1f}, {y[i]:.1f}), depth {p[i]:.2f}")
    rises = np.flatnonzero(np.diff(z) > 0.049)
    if len(rises):
        i = int(rises[0])
        raise ValueError(f"Upstream flow in {name} at ({x[i]:.1f}, {y[i]:.1f}), {z[i]} to {z[i + 1]}")
    print(f"{name} runs {z[0]:.1f} to {z[-1]:.1f} m. Minimum centre depth {p.min():.2f} m")


def check_shelf(bed, x0, x1, name):
    # Find one-sample spires with a large drop on *both* sides. A 150 m
    # cliff is fine, a row of narrow teeth along its top spoils a dive.
    b = bed[750:1802, 1280 + x0 // 2 : 1280 + x1 // 2]
    across = np.maximum(b[1:-1, 2:], b[1:-1, :-2])
    down = np.maximum(b[2:, 1:-1], b[:-2, 1:-1])
    spike = b[1:-1, 1:-1] - np.minimum(across, down)
    if spike.max() > 8.0:
        j, i = np.unravel_index(np.argmax(spike), spike.shape)
        raise ValueError(
            f"Spike on {name} near {x0 + 2 * (i + 1)}, {2 * (751 + j - 1280)} ({spike.max():.1f} m)"
        )
    print(f"Largest one-cell spike on {name} {spike.max():.1f} m")


def validate():
    n = 2561
    data = np.fromfile(OUT / "Spring.pwv", "<u2").reshape(n, n, 4)
    bed = data[:, :, 0] * 0.025 - 96
    water = data[:, :, 1] * 0.025
    depth = water - bed
    if not np.all(np.isfinite(depth)) or bed.max() > 1530 or bed.min() < -93:
        raise ValueError("Invalid or clipped height range")
    labels, _ = nd.label(depth > 0.01)
    sea = labels[1280, 2111]
    if not sea:
        raise ValueError("Expected open sea to the east")
    x = np.arange(-2050, 1302, 2)
    check_stream("Main river", water, depth, labels, x, river(x), sea)
    y = np.arange(710, -113, -2)
    branch = -91 + 65 * np.sin(y * 0.0072) - 0.185 * y + 19 * np.sin(y * 0.024)
    check_stream("Meltwater", water, depth, labels, branch, y, sea)
    # An independent inlet test for the alpine tarn. No rushing sheet
    # of water should show through the moraine beyond the shelf.
    mask = (water > 500.0) & (depth > 0.01)
    lakes = np.unique(labels[mask])
    if len(lakes) != 1 or not lakes[0] or sea in lakes:
        raise ValueError("Lake has a leak or an isolated puddle")
    deep = depth[mask].max()
    coverage = 4 * mask.sum()
    if np.ptp(water[mask]) > 0.01 or abs(water[mask][0] - 524.25) > 0.01:
        raise ValueError("Lake surface tilted")
    if deep < 5.0 or deep > 18.0 or coverage < 7000 or coverage > 22000:
        raise ValueError("Unexpected extent of the alpine lake")
    for x, y in ((-70, -1104), (-120, -1152)):
        if not mask[1280 + y // 2, 1280 + x // 2]:
            raise ValueError("A meltwater hollow dried out")
    print(f"Alpine lake at {water[mask][0]:.2f} m. Area {coverage} m² and maximum depth {deep:.2f} m")
    # A downhill edge outside the marked rapids should meet dry rock
    # before the hidden edge of the water drops away beneath the bank.
    exposed = spill(water, bed)
    rows = np.arange(-2560, 2561, 2)[:, None]
    cols = rows.T
    branch = -91 + 65 * np.sin(rows * 0.0072) - 0.185 * rows + 19 * np.sin(rows * 0.024)
    rapids = (
        ((rows >= 276) & (rows <= 302)) | ((rows >= 448) & (rows <= 462)) | ((rows >= 538) & (rows <= 642))
    )
    unintended = exposed[~(rapids & (abs(cols - branch) < 32))]
    if unintended.max() > 1.04:
        raise ValueError(f"Water dropping through an open bank by {unintended.max():.2f} m")
    print(f"Largest visible drop per edge outside rapids {unintended.max():.2f} m")
    for a, b in stops:
        i, j = round(1280 + a / 2), round(1280 + b / 2)
        site = np.s_[j - 4 : j + 5, i - 4 : i + 5]
        if np.ptp(bed[site]) > 0.75 or depth[site].max() > -1:
            raise ValueError(f"Unsuitable foundation at {(a, b)}")
    print(f"{len(stops)} stable delivery foundations")
    # The refined one-metre pass is surrounded by two-metre edges.
    # Compare every edge, including the interpolated odd positions.
    saddle = np.fromfile(OUT / "Cirque.pwv", "<u2").reshape(513, 513) * 0.025 - 96.0
    base = bed[704:961, 832:1089]
    residual = 0.0
    for a, b in [
        (saddle[0], base[0]),
        (saddle[-1], base[-1]),
        (saddle[:, 0], base[:, 0]),
        (saddle[:, -1], base[:, -1]),
    ]:
        residual = max(residual, np.abs(a - np.interp(np.arange(513) * 0.5, np.arange(257), b)).max())
    if residual > 0.013:
        raise ValueError(f"Step at saddle edge: {residual:.3f} m")
    # The new plate has its own triangles. Check the actual cabin site.
    if np.ptp(saddle[268:285, 204:221]) > 0.75:
        raise ValueError("Chalet footing shifted")
    if np.max(abs(saddle[::2, ::2] - base)) > 7.0:
        raise ValueError("Saddle detail exceeds its parent relief")
    print(f"Pass boundary agrees to {residual:.4f} m before stitching")
    check_shelf(bed, 688, 1050, "headland")
    check_shelf(bed, 1064, 1532, "sea stacks")
    # The remote faces can pass the one-cell test and still project a
    # needle above the horizon. A 36 m opening measures the prominence
    # above continuous bedrock, excluding the isolated offshore stacks.
    mainland = bed[:, 1570:1840]
    prominence = mainland - nd.grey_opening(mainland, size=19)
    spike = prominence[:, 55:240].max()
    if spike > 69:
        raise ValueError(f"Unsupported coastal needle rises {spike:.2f} m")
    print(f"Largest narrow outcrop on the mainland rises {spike:.2f} m")
    far = np.fromfile(OUT / "Skyline.pwv", "<u2").reshape(1025, 1025, 3)
    join = far[352:673, 352:673, 0] * 0.0625 - 160
    delta = np.abs(join - bed[::8, ::8])
    seam = max(delta[0].max(), delta[-1].max(), delta[:, 0].max(), delta[:, -1].max())
    if seam > 0.051:
        raise ValueError(f"Gap at survey edge is {seam:.3f} m")
    print(f"Largest height discrepancy around the skyline join {seam:.3f} m before runtime stitching")


if __name__ == "__main__":
    validate()
