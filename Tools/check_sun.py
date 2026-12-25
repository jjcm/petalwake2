"""Compare sun-space shadowing with independent long rays through the survey."""

from array import array
import math
from pathlib import Path
import random
import sys


def data(path, n):
    buf = array("H")
    with path.open("rb") as stream:
        buf.fromfile(stream, n)
        if stream.read(1):
            raise ValueError(f"Unexpected data in {path}")
    if sys.byteorder != "little":
        buf.byteswap()
    return buf


def check(folder):
    grid = data(folder / "RidgeDepth.raw", 4096 * 2048)
    heights = data(Path(__file__).resolve().parents[1] / "Content/Valley/Spring.pwv", 2561 * 2561 * 4)
    yaw, pitch = map(math.radians, (126.6, 24))
    dx, dy = -math.cos(yaw), -math.sin(yaw)
    dz = math.tan(pitch)

    def depth(x, y, z):
        along = x * dx + y * dy
        u = -dy * x + dx * y
        v = z * math.cos(pitch) - along * math.sin(pitch)
        d = along * math.cos(pitch) + z * math.sin(pitch)
        col = int((u + 3712) / 1.8125)
        row = int((v + 1536) / 1.8125)
        return grid[row * 4096 + col] / 8 - 4096.0 - d

    counts = [0, 0]
    mismatch = []
    # Intersect a world-space terrain column every four metres along
    # each ray. Compare only unambiguous points away from penumbras,
    # coastal arches, grazing contacts and differences in triangle LOD.
    rng = random.Random(77141)
    for t in range(2400):
        x = rng.randrange(-1760, 770, 2)
        y = rng.randrange(-1400, 1450, 2)
        h = heights[4 * ((y // 2 + 1280) * 2561 + x // 2 + 1280)] * 0.025 - 96.0
        z = max(0.0, h) + rng.choice((4.0, 19.0, 74.0, 149.0, 284.0, 371.0))
        best = -1000.0
        near = -1000.0
        for dist in range(14, 3500, 4):
            a = int(1280.5 + (x + dx * dist) * 0.5)
            b = int(1280.5 + (y + dy * dist) * 0.5)
            if a >= 2561 or b < 0:
                break
            terrain = heights[4 * (a + b * 2561)] * 0.025 - 96
            margin = terrain - z - dist * dz
            if dist >= 80:
                best = max(best, margin)
            else:
                near = max(near, margin)
        if best > 18:
            obscured = True
        elif best < -18 and near < -9:
            obscured = False
        else:
            continue
        counts[obscured] += 1
        gap = depth(x, y, z)
        if (gap > 34) != obscured:
            mismatch.append((x, y, z, round(best, 2), round(gap, 2)))
    print(
        f"Sun rays over measured valley terrain, {counts[0]} clear, {counts[1]} blocked, {len(mismatch)} disagreements."
    )
    if min(counts) < 50 or len(mismatch) > 0.005 * sum(counts):
        raise ValueError(f"Shadow field inconsistent with heights and direction {mismatch[:5]}")


if __name__ == "__main__":
    check(Path(sys.argv[1]))
