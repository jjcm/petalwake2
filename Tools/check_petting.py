"""Measure a stroke on the posed glove and crown using the game skin samples.

The older wrist + a fixed translation estimate cannot follow wrist rotation
or avoid an ear. Replay the two weight tables with each final pose. This
uses the standard library. The extended friends test separately reconstructs
all the triangles from the source FBX and checks for penetration.
"""

import csv
import math
import re
import struct
from bisect import bisect_left
from pathlib import Path

TABLE = Path(__file__).resolve().parents[1] / "Source/Petalwake/FurLine.inl"


def skin(folder, table, index, stream):
    data = TABLE.read_text()
    lines = data.split(f"{table}Joints[] = {{", 1)[1].split("};", 1)[0]
    joints = re.findall(r'TEXT\("([^"]+)"\)', lines)
    body = data.split(f"Point {table}[] = {{", 1)[1].split("};", 1)[0]
    with (folder / index).open() as f:
        basis = {
            row["name"].casefold(): (
                int(row["id"]),
                tuple(float(row[c]) for c in "xyz"),
            )
            for row in csv.DictReader(f)
        }
    bones = [basis[name.casefold()] for name in joints]
    samples = []
    for row in re.findall(r"\{([^{}]+)\}", body):
        x, y, z, a, b, c, u, v = map(int, row.split(","))
        influences = []
        for joint, weight in ((a, 255 - u - v), (b, u), (c, v)):
            if weight:
                tx, ty, tz = bones[joint][1]
                influences.append(
                    (
                        joint,
                        weight / 255.0,
                        x * 0.0001 - tx,
                        y * 0.0001 - ty,
                        z * 0.0001 - tz,
                    )
                )
        samples.append(influences)
    if not bones or not samples:
        raise ValueError("Incomplete contact tables")
    path = folder / stream
    glove = table == "Glove"
    with path.open("rb") as f:
        base, joints, extra = struct.unpack("<3f", f.read(12))
    count = int(joints)
    if (
        base != int(glove)
        or count != len(basis)
        or sorted(b[0] for b in basis.values()) != list(range(count))
    ):
        raise ValueError(f"Wrong pose header in {stream}")
    stride = 12 * (1 + 3 * count + (5 + int(extra) if glove else 0))
    frame_bytes = 12 + 36 * count
    read = struct.Struct("<9f").unpack_from

    def sample(frame):
        with path.open("rb") as f:
            f.seek((frame - 1) * stride)
            pose = f.read(frame_bytes)
        if struct.unpack_from("<3f", pose) != (frame - 1 + base, count, extra):
            raise ValueError(f"Pose stream is out of sync in {stream}")
        current = []
        for ix, _ in bones:
            tx, ty, tz, xx, xy, xz, yx, yy, yz = read(pose, 12 + 36 * ix)
            current.append(
                (
                    tx,
                    ty,
                    tz,
                    xx,
                    xy,
                    xz,
                    yx,
                    yy,
                    yz,
                    xy * yz - xz * yy,
                    xz * yx - xx * yz,
                    xx * yy - xy * yx,
                )
            )
        points = []
        for weights in samples:
            x = y = z = 0.0
            for k, w, i, j, h in weights:
                tx, ty, tz, xx, xy, xz, yx, yy, yz, zx, zy, zz = current[k]
                x += w * (tx + i * xx + j * yx + h * zx)
                y += w * (ty + i * xy + j * yy + h * zy)
                z += w * (tz + i * xz + j * yz + h * zz)
            if not math.isfinite(x + y + z):
                raise ValueError("Nonfinite contact sample")
            points.append((x, y, z))
        return points

    return sample


def gaps(folder, frames):
    glove = skin(folder, "Glove", "stature.csv", "outfit.bin")
    crown = skin(folder, "Curls", "friend.csv", "friend.bin")
    distances = []
    for frame in frames:
        ear = crown(frame)
        # Sort once along the stroke. Restrict the search to samples
        # which could improve on the shortest distance found so far.
        ear.sort()
        best = 0.25
        for a in glove(frame):
            start = bisect_left(ear, (a[0] - best,))
            end = bisect_left(ear, (a[0] + best,))
            for j in range(start, end):
                b = ear[j]
                if abs(b[1] - a[1]) < best and abs(b[2] - a[2]) < best:
                    best = min(best, math.dist(a, b))
        distances.append(best)
    return distances
