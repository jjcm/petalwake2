"""Remove stray sleeve influences from the body of the villagers' clothes.

Blender and the offline FBX check both use the same geometry query in metres.
At waist height a mitten can be closer to a pocket than its own cuff. Follow
mesh connectivity up from the belt instead of selecting by distance to bones.
"""

from collections import defaultdict

import numpy as np

NEIGHBOURS = ("Kit", "Briony", "Anja", "Rosa", "Tilda", "Nils", "Oren")


def lower_garment(points, edges, joints):
    # Weld only for tracing connectivity. Never change UV or normal splits.
    vox, inverse = np.unique(np.round(points, 4), axis=0, return_inverse=True)
    inverse = inverse.ravel()
    graph = [[] for _ in vox]
    for a, b in inverse[edges]:
        if a != b:
            graph[a].append(b)
            graph[b].append(a)

    def seed(bone):
        return int(np.argmin(np.sum((vox - joints[bone])**2, axis=1)))

    belt = seed("Hips")
    wrists = (seed("LeftHand"), seed("RightHand"))

    def flood(top):
        seen = np.zeros(len(vox), dtype=bool)
        stack = [belt]
        seen[belt] = True
        while stack:
            for neighbour in graph[stack.pop()]:
                if not seen[neighbour] and vox[neighbour, 2] < top:
                    seen[neighbour] = True
                    stack.append(neighbour)
        return seen

    # Find the first point where either sleeve meets the trunk. A separate
    # seam for each silhouette keeps the fit below the armpit on thick coats.
    low = max(vox[i, 2] for i in (belt, *wrists)) + .015
    high = max(joints[side+"Arm"][2] for side in ("Left", "Right")) + .07
    for _ in range(10):
        mid = (low + high) * .5
        if any(flood(mid)[list(wrists)]):
            high = mid
        else:
            low = mid
    top = low - .004
    trunk = flood(top)
    if any(trunk[list(wrists)]) or trunk.sum() < 1000 or top <= joints["Hips"][2] + .104:
        raise ValueError("Could not distinguish a jacket from both sleeves")
    # Keep the original upper chest blend. Ensure both sides of every
    # texture seam end up at the same location after each bone rotation.
    t = np.clip((top - vox[inverse, 2]) / .097, 0., 1.)
    return trunk[inverse] * t * t * (3. - 2. * t), top


def arm(name):
    return name.startswith(("LeftHand", "RightHand")) or name in {
        "LeftShoulder", "RightShoulder", "LeftArm", "RightArm", "LeftForeArm", "RightForeArm"
    }


def fit_coat(name, obj, rig):
    if name not in NEIGHBOURS:
        return
    mesh = obj.data
    points = np.array([obj.matrix_world @ v.co for v in mesh.vertices])
    joints = {b.name: np.array(rig.matrix_world @ b.head_local) for b in rig.data.bones}
    edges = np.array([tuple(e.vertices) for e in mesh.edges])
    blend, top = lower_garment(points, edges, joints)
    groups = obj.vertex_groups
    sleeves = {g.index for g in groups if arm(g.name)}
    remove = defaultdict(list)
    updates = []
    for i in np.flatnonzero(blend > 0):
        weights = {g.group: g.weight for g in mesh.vertices[int(i)].groups if g.weight > 0}
        pull = sum(w for g, w in weights.items() if g in sleeves)
        if pull < 1.e-7:
            continue
        # Redistribute the stray influence among the same vertex's original
        # hips, legs and spine. This preserves the painted waist bend.
        body = sum(w for g, w in weights.items() if g not in sleeves)
        if body < .001:
            raise ValueError(f"{name} belt region includes a sleeve at vertex {i}")
        keep = (1 - blend[i]) * pull / (body + pull)
        for g, w in weights.items():
            value = w * (keep / pull if g in sleeves else (1. - keep) / body)
            if value <= 1.e-8:
                remove[g].append(int(i))
            else:
                updates.append((g, int(i), value))
    for g, ids in remove.items():
        groups[g].remove(ids)
    for g, i, value in updates:
        groups[g].add([i], value, "REPLACE")
    print("Tailored", name, "armhole at", round(top, 4), "m, adjusted", len({v for _, v, _ in updates}), "vertices")
