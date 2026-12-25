"""Compare moving clothes to the skinned character from the source FBX.

Build the bind file with Blender using Tools/Cloth/bind.py. For a physics
capture use -WeaveProbe -FitProbe -SewReport. The CPU replay uses full
precision weights, without GPU packing, and measures contacts without
occlusion. A contact inside a cuff, hat or waistband may be intentional.
"""

import argparse
from pathlib import Path

import numpy as np
from inspect_layers import lattice
from inspect_silk import pierce
from numba import njit, prange

BIND = Path(__file__).with_name("LarkBind.npz")


def transforms(joints):
    at, x, y = np.moveaxis(joints, -2, 0)
    return np.stack((x, y, np.cross(x, y), at), axis=-2)


def source(directory, mesh):
    header = np.fromfile(directory / "outfit.bin", "<f4", count=3)
    n, straps = map(int, header[1:])
    poses = np.memmap(directory / "outfit.bin", "<f4", "r").reshape(
        -1, 1 + 3 * n + 5 + straps, 3
    )
    assert np.all(poses[:, 0, 0] == np.arange(1, len(poses) + 1))
    f = np.genfromtxt(
        directory / "stature.csv",
        delimiter=",",
        dtype=None,
        encoding="utf-8",
        names=True,
    )
    u = np.array([list(row)[2:] for row in f])
    b = np.load(mesh)
    if len(f) != n or sorted(f["id"]) != list(range(n)):
        raise ValueError("Joint count mismatch")
    # FName lookups are case insensitive. A packaged game can spell
    # Spine and Neck in lower case while the editor keeps the FBX case.
    # Still require an unambiguous joint and its measured bind position.
    lookup = {str(name).casefold(): i for i, name in enumerate(f["name"])}
    expected = [str(name).casefold() for name in b["labels"]]
    if len(lookup) != n or len(set(expected)) != len(expected):
        raise ValueError("Ambiguous joint names")
    missing = set(expected).difference(lookup)
    if missing:
        raise ValueError(f"Missing joints in the running build: {sorted(missing)}")
    order = [lookup[name] for name in expected]
    bone_ids = f["id"][order]
    assert np.abs(b["rest"] - u[order]).max() < 1.0e-5, "The bind pose has changed"
    w = b["w"]
    j = np.argsort(-w, axis=1)[:, : (w > 0).sum(1).max()]
    weights = np.take_along_axis(w, j, axis=1)
    faces = b["faces"]
    body = b["v"]
    names = b["labels"]
    own = w[faces].sum(axis=1).argmax(axis=1)
    t = transforms(
        poses[:, 1 : 1 + 3 * n].reshape(len(poses), n, 3, 3)[:, bone_ids].astype(float)
    )
    t[:, :, 3] -= np.einsum("jc,tjca->tja", b["rest"], t[:, :, :3])
    mv = poses[:, 1 + 3 * n : 1 + 3 * n + 5].astype(float)
    return (
        t,
        body,
        faces,
        own,
        names,
        (j.astype(np.int32), weights),
        poses[:, -straps:],
        mv,
    )


def tree(points, indices):
    mid = points[indices].mean(1)
    leaves = 2 ** round(np.log2(len(indices) / 7))
    cuts = (np.arange(leaves + 1) * len(indices)) // leaves

    def partition(index, node, span):
        if span == 1:
            return index
        center = mid[index]
        axis = np.ptp(center, axis=0).argmax()
        offset = cuts[node + span // 2] - cuts[node]
        v = index[np.argpartition(center[:, axis], offset)]
        return np.concatenate(
            (
                partition(v[:offset], node, span // 2),
                partition(v[offset:], node + span // 2, span // 2),
            )
        )

    return partition(np.arange(len(mid)), 0, leaves), cuts.astype(np.int32)


@njit(cache=True)
def skin(points, joints, weights, frame):
    xyz = np.empty_like(points)
    for i in range(len(points)):
        for a in range(3):
            p = 0.0
            for k in range(joints.shape[1]):
                if not weights[i, k]:
                    break
                j = joints[i, k]
                p += weights[i, k] * (
                    points[i, 0] * frame[j, 0, a]
                    + points[i, 1] * frame[j, 1, a]
                    + points[i, 2] * frame[j, 2, a]
                    + frame[j, 3, a]
                )
            xyz[i, a] = p
    return xyz


@njit(cache=True)
def box(p, f, lo, hi):
    for a in range(3):
        x, y, z = p[f[0], a], p[f[1], a], p[f[2], a]
        lo[a] = min(x, y, z)
        hi[a] = max(x, y, z)


@njit(cache=True)
def refit(body, faces, cuts):
    leaves = len(cuts) - 1
    n = 2 * leaves
    low = np.empty((n + len(faces), 3))
    high = np.empty_like(low)
    for i in range(len(faces)):
        box(body, faces[i], low[n + i], high[n + i])
    for i in range(n - 1, 0, -1):
        if i >= leaves:
            j = i - leaves
            start, end = n + cuts[j], n + cuts[j + 1]
        else:
            start, end = 2 * i, 2 * i + 2
        for a in range(3):
            u, v = low[start, a], high[start, a]
            for j in range(start + 1, end):
                u = min(u, low[j, a])
                v = max(v, high[j, a])
            low[i, a], high[i, a] = u, v
    return low, high


@njit(inline="always")
def overlap(lo, hi, low, high, i):
    for a in range(3):
        if lo[a] > high[i, a] or hi[a] < low[i, a]:
            return False
    return True


@njit(cache=True)
def scan(points, index, body, faces, cuts):
    # Body tree built on the bind mesh, refitted in the current pose.
    # Record a body triangle per intersected garment triangle.
    low, high = refit(body, faces, cuts)
    result = np.full(len(index), -1, dtype=np.int32)
    lo = np.empty(3)
    hi = np.empty(3)
    stack = np.empty(48, dtype=np.int32)
    leaves = len(cuts) - 1
    for i in range(len(index)):
        box(points, index[i], lo, hi)
        stack[0] = 1
        count = 1
        while count > 0 and result[i] < 0:
            count -= 1
            k = stack[count]
            if not overlap(lo, hi, low, high, k):
                continue
            if k < leaves:
                stack[count] = k * 2
                stack[count + 1] = k * 2 + 1
                count += 2
                continue
            for j in range(cuts[k - leaves], cuts[k - leaves + 1]):
                if not overlap(lo, hi, low, high, 2 * leaves + j):
                    continue
                a, b, c = index[i]
                x, y, z = faces[j]
                if pierce(
                    points[a], points[b], points[c], body[x], body[y], body[z]
                ) or pierce(body[x], body[y], body[z], points[a], points[b], points[c]):
                    result[i] = j
                    break
    return result


@njit(cache=True, parallel=True)
def contact(points, index, bind, joint, weight, frames, faces, cuts):
    result = np.empty((len(frames), len(index)), dtype=np.int32)
    for t in prange(len(frames)):
        body = skin(bind, joint, weight, frames[t])
        result[t] = scan(points[t], index, body, faces, cuts)
    return result


def smooth(lo, hi, x):
    t = np.clip((x - lo) / (hi - lo), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def felt(directory, movement, chosen):
    # Match Tools/Shaders/brim.ush including the tip and front crease.
    point = np.fromfile(directory / "hat.bin", "<f4").reshape(-1, 3).astype(float)
    q = point[:, :2] + [1.6, 0.0]
    radius = np.linalg.norm(q, axis=1)
    a = np.arctan2(q[:, 1], q[:, 0])
    modes = np.stack(
        [np.ones_like(a)] + [f(k * a) for k in range(1, 5) for f in (np.cos, np.sin)]
    )
    lift = movement[:, :3].reshape(-1, 9) @ modes
    brim = smooth(19.8, 34.0, radius) * (1.0 - smooth(21.5, 32.2, point[:, 2]))
    y = smooth(18.0, 51.4, point[:, 2])[None, :, None]
    local = (
        point[None, :, :]
        + movement[:, 3, None, :] * y
        + movement[:, 4, None, :] * (4.0 * y * (1.0 - y))
    )
    local[:, :, 2] += brim * np.clip(lift, -3.2, 3.4)
    c = np.memmap(directory / "cut.bin", "<f4", "r").reshape(-1, 390, 3)
    f = transforms(c[chosen, -3:, :].astype(float))
    return (local * np.array([0.00887, 0.00896, 0.00858])) @ f[:, :3, :] + f[
        :, 3, None, :
    ]


def garments(directory, straps, movement, chosen, hat):
    straps_n = straps.shape[1]

    def read(name, n):
        return np.memmap(directory / (name + ".bin"), "<f4", "r").reshape(-1, n, 3)[
            chosen
        ]

    faces = np.fromfile(directory / "cloth_faces.bin", "<i4").reshape(-1, 3)
    groups = [
        ("short", read("silk", 630)[:, :315], lattice(45, 7, 0, 12)),
        ("long", read("silk", 630)[:, 315:], lattice(45, 7, 0, 12)),
        ("skirt", read("seams", 1863), lattice(23, 81, 0)),
        ("straps", straps[chosen], faces[faces.max(1) < straps_n]),
    ]
    if hat:
        groups.append(
            (
                "felt",
                felt(directory, movement[chosen], chosen),
                np.fromfile(directory / "hat_faces.bin", "<i4").reshape(-1, 3),
            )
        )
    return groups


def report(ticks, groups, result, own, labels):
    start = 0
    for name, _, triangles in groups:
        q = result[:, start : start + len(triangles)]
        rows = np.where(q >= 0)
        count = np.count_nonzero(q >= 0, axis=1)
        print(
            f"{name:8} {np.count_nonzero(count):4} of {len(count)} frames, peak {count.max()} at {ticks[count.argmax()] + 1}"
        )
        start += len(triangles)
        b = own[q[rows]]
        for part in np.argsort(-np.bincount(b)):
            mask = b == part
            if not mask.any():
                break
            region = rows[1][mask]
            if name == "skirt":
                region //= 160
            elif name == "short" or name == "long":
                region //= 12
            elif name == "straps":
                region = (region // 8) % 44
            samples = ticks[rows[0][mask]] + 1
            print(
                f"  {labels[part]:21} n={len(np.unique(samples)):4} range={samples.min()}–{samples.max()} sections={region.min()}–{region.max()}"
            )


def evaluate(directory, mesh=BIND, stride=1, hat=False):
    if stride <= 0:
        raise ValueError("Expected a positive sample stride")
    if hat:
        (directory / "outfit.json").unlink(missing_ok=True)
    t, v, faces, own, names, weights, straps, movement = source(directory, mesh)
    if not np.isfinite(t).all() or not np.isfinite(weights[1]).all():
        raise ValueError("Non-finite rig")
    indices, cuts = tree(v, faces)
    ticks = np.arange(0, len(t), stride)
    for i in range(0, len(ticks), 80):
        take = ticks[i : i + 80]
        groups = garments(directory, straps, movement, take, hat)
        if i == 0:
            start = 0
            geometry = []
            for _, p, tri in groups:
                geometry.append(tri + start)
                start += p.shape[1]
            f = np.vstack(geometry)
            result = np.empty((len(ticks), len(f)), dtype=np.int32)
        points = np.concatenate([g[1] for g in groups], axis=1).astype(float)
        if not np.isfinite(points).all():
            raise ValueError("Non-finite clothing")
        h = contact(points, f, v, *weights, t[take], faces[indices], cuts)
        result[i : i + len(take)] = np.where(h < 0, -1, indices[h])
    report(ticks, groups, result, own, names)
    out = "fit_hat.npz" if hat else "fit.npz"
    np.savez_compressed(
        directory / out,
        hits=result,
        vertex_count=len(v),
        source_triangles=len(faces),
        ticks=ticks,
        own=own,
        labels=names,
        groups=[x[0] for x in groups],
        counts=[len(x[2]) for x in groups],
    )


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    parser.add_argument("--bind", type=Path, default=BIND)
    parser.add_argument("--hat", action="store_true")
    parser.add_argument("--stride", type=int, default=1)
    args = parser.parse_args()
    evaluate(args.directory, args.bind, args.stride, args.hat)
