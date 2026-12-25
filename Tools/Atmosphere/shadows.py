"""Project the volume samples toward the terrain along the afternoon sun.
Different channels represent the total remaining extinction above each of
four altitude bands. The UE light function interpolates as the rider climbs.
"""

import csv
import math
from pathlib import Path

import numpy as np
from PIL import Image
from scipy import ndimage

ROOT = Path(__file__).resolve().parents[2]
N = 2048
DX = 5.0
MIN = np.array([-5900.0, -4100.0])
HEIGHTS = np.array([438.0, 792.0, 1032.0, 1281.0])
ALT = math.radians(24)
YAW = math.radians(-53.4)
FALL = np.array([math.cos(YAW), math.sin(YAW)]) / math.tan(ALT)


def layout():
    with Path(__file__).with_name("clouds.csv").open() as f:
        for row in list(csv.reader(f))[1:]:
            x, y, z, r, deg, idx = map(int, row[:6])
            alpha, aspect = map(float, row[6:])
            assert 0 < aspect <= 1 and 0 < alpha <= 1 and 0 <= idx < 8
            yield x, y, z, r, deg, idx, alpha, aspect


def project(volume, geometry):
    x, y, z, r, az, _, alpha, aspect = geometry
    a = math.radians(az)
    scale = np.array([2.0, 0.78, aspect]) * r
    grid = np.array([64, 32, 32])
    unit = scale / grid
    points = np.argwhere(volume > 1)
    weight = volume[tuple(points.T)].astype("f") / 255.0
    pt = ((points[:, ::-1] + 0.5) / grid - 0.5) * scale
    flat = pt[:, :2] @ np.array([[math.cos(a), math.sin(a)], [-math.sin(a), math.cos(a)]])
    height = pt[:, 2] + z
    q = (flat + [x, y] - height[:, None] * FALL - MIN) / DX - 0.5
    # A sample represents a small volume of water. After projection its
    # optical depth is diluted by the footprint perpendicular to sunlight.
    mass = np.prod(unit) * alpha * 31.76 / (DX * DX * math.sin(ALT) * r)
    partial = np.clip(0.5 + (height[:, None] - HEIGHTS) / unit[2], 0, 1)
    return q, mass * weight[:, None] * partial


def add(field, geometry, q, mass):
    sigma = math.hypot(0.026 * geometry[3], 9.7) / DX
    lo = np.maximum(0, np.floor(q.min(0) - sigma * 4).astype("i"))
    hi = np.minimum(N, np.ceil(q.max(0) + sigma * 4).astype("i"))
    if (hi <= lo).any():
        return
    x0, y0 = lo
    x1, y1 = hi
    cells = np.rint(q).astype("i")
    active = np.all((cells >= lo) & (cells < hi), axis=1)
    ix, iy = (cells[active] - lo).T
    w, h = x1 - x0, y1 - y0
    for i in range(4):
        weights = mass[active, i]
        if not np.any(weights):
            continue
        total = np.bincount(ix + iy * w, weights, minlength=w * h).reshape(h, w)
        field[y0:y1, x0:x1, i] += ndimage.gaussian_filter(total, sigma, mode="constant")


def main():
    mass = np.fromfile(ROOT / "Content/Valley/Skywater.pwv", dtype="u1").reshape(8, 32, 32, 64)
    field = np.zeros((N, N, 4), dtype="f")
    text = ["// Generated from Tools/Atmosphere/clouds.csv by shadows.py"]
    for model in layout():
        x, y, z, span, yaw, shape, opacity, aspect = model
        q, total = project(mass[shape], model)
        add(field, model, q, total)
        text.append(f"    {{{{{x},{y},{z}}},{span},{yaw},{shape},{opacity:.4f}f,{aspect:.4f}f}},")
    # Diffusion on a sunlit day retains plenty of skylight in a shadow.
    blocked = 1.0 - np.exp(-0.142 * field)
    if (np.diff(blocked, axis=-1) > 0.001).any():
        raise ValueError("Non-monotonic extinction")
    print(
        len(text) - 1,
        "banks. Fraction of rays attenuated per level",
        np.round((blocked > 0.2).mean((0, 1)), 3),
    )
    for at in [(-680, -280, 244), (-400, -199, 127), (790, 363, 154), (0, 0, 1100)]:
        u, v = np.rint((np.array(at[:2]) - at[2] * FALL - MIN) / DX - 0.5).astype(int)
        print(at, "occlusion at capture", np.round(blocked[v, u], 3))
    (ROOT / "Source/Petalwake/CloudBanks.inl").write_text("\n".join(text) + "\n")
    Image.fromarray(np.rint(blocked * 255).astype("u1")).save(
        ROOT / "Tools/Scans/CloudShadow.png", compress_level=3
    )


if __name__ == "__main__":
    main()
