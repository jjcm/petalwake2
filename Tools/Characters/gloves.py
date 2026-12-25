"""Apply the baked Lark hand weights before the skeletal FBX export."""

from pathlib import Path

import numpy as np
from mathutils.kdtree import KDTree


def apply(mesh, rig):
    table = np.load(Path(__file__).with_name("Rigs") / "Gloves.npz")

    def bone(name):
        return np.asarray(rig.matrix_world @ rig.data.bones[name].head_local)

    # Same frame as Tools/Cloth/bind.py. The prepared Blender scene is
    # in centimetres and the fitted surface is in wrist-local mm.
    basis = np.array([[0.0, -1.0, 0.0], [-1.0, 0.0, 0.0], [0.0, 0.0, 1.0]])
    front = basis @ (bone("headfront") - bone("Head"))
    a = -np.arctan2(front[1], front[0])
    c, s = np.cos(a), np.sin(a)
    basis = np.array([[c, -s, 0.0], [s, c, 0.0], [0.0, 0.0, 1.0]]) @ basis
    vertices = mesh.data.vertices
    pos = np.empty(len(vertices) * 3, dtype=np.float32)
    vertices.foreach_get("co", pos)
    matrix = np.asarray(mesh.matrix_world)
    world = pos.reshape(-1, 3) @ matrix[:3, :3].T + matrix[:3, 3]
    for side in ("Left", "Right"):
        xyz = table[side + "xyz"]
        weights = table[side + "layers"]
        names = table[side + "names"].tolist()
        groups = [
            mesh.vertex_groups["mixamorig:" + n]
            if "mixamorig:" + n in mesh.vertex_groups
            else mesh.vertex_groups[n]
            for n in names
        ]
        ids = {g.index for g in groups}
        tree = KDTree(len(xyz))
        for i, q in enumerate(xyz):
            tree.insert(tuple(q), i)
        tree.balance()
        used = set()
        count = 0
        points = 10.0 * (world - bone(side + "Hand")) @ basis.T
        for k in np.flatnonzero(np.max(np.abs(points), axis=1) < 250.0):
            _, i, distance = tree.find(tuple(points[k]))
            if distance > 0.005:
                continue
            assigned = [
                (g.group, g.weight) for g in vertices[int(k)].groups if g.group in ids
            ]
            mass = sum(weight for _, weight in assigned)
            if not 0.499 < mass < 1.0001:
                raise ValueError(
                    f"Mismatch in {side} glove at {k}, expected hand influence"
                )
            row = weights[i].astype(float)
            row[0] = max(0.0, row[0] - (1.0 - mass))
            row *= mass / row.sum()
            for gid, _ in assigned:
                mesh.vertex_groups[gid].remove([int(k)])
            for col in np.flatnonzero(row > 1.0e-7):
                groups[col].add([int(k)], float(row[col]), "REPLACE")
            used.add(i)
            count += 1
        if len(used) != len(xyz):
            raise ValueError(
                f"Rebuild the {side} glove. Found {len(used)} of {len(xyz)} points"
            )
        print(side, count, "glove vertices at", len(used), "distinct positions")
