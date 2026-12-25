"""Refit thumb weights on the original Meshy rider.

Use the unadjusted LarkBind from Blender with PETAL_ORIGINAL_GLOVES=1.
Solve the web in material space, measure edge strain in the closed pose
and store a small transfer table in rest coordinates. Texture seams share
one solution. This is only an asset preparation tool.
"""

import argparse
from pathlib import Path

import numpy as np
from grip import dataset, digits, place, pose, solve
from scipy.optimize import minimize
from scipy.sparse import csr_matrix, diags
from scipy.sparse.csgraph import connected_components, dijkstra
from scipy.sparse.linalg import spsolve

ROOT = Path(__file__).resolve().parents[2]
TABLE = ROOT / "Tools/Characters/Rigs/Gloves.npz"


def raw(fbx, side):
    # Weld UV splits temporarily to measure distances around the glove.
    # Preserve the original vertex indices on export.
    prefix = ("Left" if side < 0 else "Right") + "Hand"
    grp = np.char.startswith(fbx["labels"], prefix)
    allw = fbx["w"]
    ix = np.flatnonzero(allw[:, grp].sum(1) > 0.5)
    r, points, j, w = dataset(fbx, side)
    _p, vert, recover = np.unique(
        np.rint(points * 10000).astype(int),
        axis=0,
        return_index=True,
        return_inverse=True,
    )
    recover = recover.reshape(-1)
    reverse = np.full(len(allw), -1)
    reverse[ix] = recover
    fs = reverse[fbx["faces"]]
    tri = fs[fs.min(1) >= 0]
    ab = np.stack([tri, np.roll(tri, -1, 1)], axis=-1).reshape(-1, 2)
    edges = np.unique(np.sort(ab, axis=1), axis=0)
    dist = np.linalg.norm(points[vert][edges[:, 0]] - points[vert][edges[:, 1]], axis=1)
    return r, points[vert], j[vert], w[vert], edges, dist, tri, ix, recover


def sat(a):
    x = np.clip(a, 0.0, 1.0)
    return x * x * (3.0 - 2.0 * x)


def clean(side, pack):
    r, v, labels, infl, e, l, _tri, _ix, _rec = pack
    w = np.zeros((len(v), 21))
    for i in range(len(v)):
        np.add.at(w[i], labels[i], infl[i])
    # The right wrist joint lies 16.5 mm further down the hand.
    # Split the mesh just beyond the bridge of leather between digits.
    z = -v[:, 2] + (0.0 if side < 0.0 else 16.5)
    mat = csr_matrix((l, e.T), shape=(len(v), len(v)))
    act = np.where(z > 110.5)[0]
    _, idx = connected_components(mat[act, :][:, act], directed=False)
    j = idx[np.argmin(np.linalg.norm(v[act] - r[4], axis=1))]
    thumb = act[idx == j]
    index = act[idx != j]
    if len(thumb) < 40 or len(index) < 400:
        raise ValueError("Digit separation changed")
    t = dijkstra(mat, directed=False, indices=thumb, min_only=True)
    h = dijkstra(mat, directed=False, indices=index, min_only=True)
    # Hard neighborhoods at distal tips. Fair the material transition
    # through the palm along the skin rather than across open air.
    a, b = e.T
    corner = csr_matrix((1.0 / np.maximum(1.2, l) ** 2, (a, b)), shape=mat.shape)
    corner = corner + corner.T
    lap = diags(corner.sum(0).A1) - corner
    stiffness = sat((z - 91.0) / 36.0) * sat((np.abs(h - t) - 8.0) / 31.0)
    fixed = np.maximum(
        sat((64.0 - z) / 16.0),
        np.maximum(sat((14.0 - v[:, 0]) / 8.0), sat((v[:, 1] * side - 50.0) / 17.0)),
    )
    prior = sat((h - t + 19.0) / 45.0) * sat((z - 49.0) / 65.0)
    prior = (1.0 - stiffness) * prior + stiffness * (h > t)
    penalty = 0.004 + 1.5 * fixed + 0.34 * stiffness
    interp = np.clip(
        spsolve(lap + diags(penalty), penalty * prior * (1.0 - fixed)), 0.0, 1.0
    )
    interp = (
        sat((interp - 0.018) / 0.964) * 0.4
        + np.clip((interp - 0.018) / 0.964, 0.0, 1.0) * 0.6
    )
    interp = np.round(interp * 128.0) / 128.0
    w[:, 1:5] = 0.0
    base = w.sum(1)
    w[:, 0] += np.maximum(0.0, 0.02 - base)
    w *= ((1.0 - interp) / w.sum(1))[:, None]
    w[:, 1] = interp
    # Bend centre travels from the fleshy base to the two thumb joints.
    for i, offset in enumerate([89.0, 118.0]):
        q = interp * sat((z - offset + 16.0) / 32.0)
        w[:, i + 1] -= q
        w[:, i + 2] += q
    return w, interp


def sparse(w):
    j = np.argsort(-w, axis=1)[:, : int((w > 1.0e-7).sum(1).max())]
    weights = np.take_along_axis(w, j, 1)
    return j, weights


def thumbBasis(z):
    b = np.zeros((len(z), 21))
    b[:, 1] = 1.0
    for k, mid in enumerate([89.0, 118.0]):
        mass = sat((z - mid + 16.0) / 32.0)
        b[:, 1 + k] -= mass
        b[:, 2 + k] += mass
    return b


def mend(side, pack):
    r, v, _j, _w, e, l, _tri, _ix, _rec = pack
    fresh, interp = clean(side, pack)
    other = fresh.copy()
    other[:, 1:5] = 0.0
    other[other.sum(1) < 1.0e-8, 0] += 1.0
    other /= other.sum(1)[:, None]
    z = -v[:, 2] + (0.0 if side < 0.0 else 16.5)
    thumb = thumbBasis(z)
    v0, v1 = e.T
    mix = interp.copy()
    mask = (v[:, 0] > 13.0) & (z > 54.0) & (z < 145.0) & (v[:, 1] * side < 57.0)
    lo = interp.copy()
    hi = interp.copy()
    lo[mask] = 0.0
    hi[mask] = 1.0
    bounds = [(a, b) for a, b in zip(lo, hi)]

    def blend():
        return other * (1.0 - mix[:, None]) + thumb * mix[:, None]

    # Alternate a rigid-joint fit and a skin fit. Each vertex moves
    # on the line between fully assigned and fully released, which
    # allows an analytic gradient through the edge lengths.
    for _ in range(2):
        pp = blend()
        par = solve(side, (r, v, *sparse(pp)), verbose=False)
        c, rot = place(par, side, r)
        mat = np.einsum("nab,ncb->nca", rot, v[None] - r[:, None]) + c[:, None]
        base = np.einsum("nj,jna->na", other, mat)
        stiff = np.einsum("nj,jna->na", thumb, mat) - base
        band = 1.0 / np.maximum(l, 2.0)

        # Penalize distortion, sliding through the leather, changes
        # to the distal attachment and jumps between adjacent weights.
        def cost(m, base=base, stiff=stiff, band=band):
            q = base + stiff * m[:, None]
            edges = q[v0] - q[v1]
            dist = np.sqrt((edges**2).sum(1) + 1e-7)
            excess = dist - l
            loss = np.sum(excess**2 * band)
            edgeD = edges * (excess * band / dist)[:, None]
            norm = np.linalg.norm(q[:, 1:], axis=1)
            depth = np.minimum(norm - 37.91, 0.0)
            repel = 5.0
            loss += repel * np.sum(depth * depth)
            nudge = repel * depth / norm
            grad = nudge * np.sum(q[:, 1:] * stiff[:, 1:], 1)
            grad += np.bincount(v0, np.sum(edgeD * stiff[v0], 1), len(v)) - np.bincount(
                v1, np.sum(edgeD * stiff[v1], 1), len(v)
            )
            prior = (13.0 + 881.0 * sat((z - 120.0) / 25.0)) * 1.0
            loss += np.sum(prior * (m - interp) ** 2)
            grad += prior * (m - interp)
            diff = m[v0] - m[v1]
            smooth = 13.0
            loss += smooth * np.sum(diff**2)
            grad += smooth * (
                np.bincount(v0, diff, len(v)) - np.bincount(v1, diff, len(v))
            )
            return 0.5 * loss, grad

        a = minimize(
            cost,
            mix,
            method="L-BFGS-B",
            jac=True,
            bounds=bounds,
            options={"maxiter": 120, "ftol": 0.0000001},
        )
        if not a.success and a.status != 1:
            raise ValueError(a.message)
        mix = np.rint(a.x * 511.0) / 511.0
    out = blend()
    # Preserve four weights at most and reproduce the import threshold.
    out[out < 0.0107] = 0
    out[np.arange(len(out))[:, None], np.argsort(-out, axis=1)[:, 4:]] = 0.0
    out /= out.sum(1)[:, None]
    return out


def pat(fbx, side):
    prefix = ("Left" if side < 0 else "Right") + "Hand"
    pack = raw(fbx, side)
    r, v, j, w, e, l, _tri, ix, rec = pack
    if len(v) < 1200 or len(v) > 1400:
        raise ValueError("Incompatible rider")
    new = mend(side, pack)
    old = np.zeros_like(new)
    for k in range(len(v)):
        np.add.at(old[k], j[k], w[k])
    # Keep the wrist seam and weights from the jacket completely intact.
    change = (np.max(np.abs(new - old), axis=1) > 0.0001) & (
        np.sum(old[:, 1:5] + new[:, 1:5], axis=1) > 0.0001
    )
    if not 470 < change.sum() < 800:
        raise ValueError("Unexpected web size")
    final = np.where(change[:, None], new, old)
    names = [prefix] + [prefix + d + str(i) for d in digits for i in range(1, 5)]
    keys = [list(fbx["labels"]).index(name) for name in names]
    touched = ix[change[rec]]
    # The fitting solve temporarily assigns residual sleeve influence
    # to the wrist. Blender restores that mass to the original bones.
    if np.min(fbx["w"][touched][:, keys].sum(1)) < 0.5:
        raise ValueError("Change leaves the glove")
    for mode, weights in [("original", old), ("refit", final)]:
        sample = (r, v, *sparse(weights))
        params = solve(side, sample, verbose=False)
        points = pose(params, side, *sample)[0]
        distance = np.linalg.norm(points[e[:, 0]] - points[e[:, 1]], axis=1)
        damaged = (distance > 2 * l) | (distance < 0.3 * l)
        print(
            prefix,
            mode,
            change.sum(),
            "adjusted vertices,",
            int(damaged.sum()),
            "severe edges, maximum length change",
            round(np.max(np.abs(distance - l)), 2),
            "mm",
        )
        if mode == "refit" and (
            damaged.sum() > 25 or np.max(np.abs(distance - l)) > 15.0
        ):
            raise ValueError("Thumb strain out of range")
    return {
        "xyz": v[change],
        "layers": final[change].astype("<f4"),
        "names": np.array(names),
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("original", type=Path)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    source = np.load(args.original)
    results = {}
    for side, tag in [(-1.0, "Left"), (1.0, "Right")]:
        for key, value in pat(source, side).items():
            results[tag + key] = value
    if args.check:
        stored = np.load(TABLE)
        if set(stored.files) != set(results) or any(
            not np.array_equal(v, stored[k]) for k, v in results.items()
        ):
            raise SystemExit("Stale hand weights")
    else:
        np.savez_compressed(TABLE, **results)


if __name__ == "__main__":
    main()
