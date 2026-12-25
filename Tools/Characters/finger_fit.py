"""Fit the missing phalanges of the three incomplete Meshy hand rigs.

Measurements are millimetres from the imported wrist, along the thumb,
across the thickness of the palm and down the hand. The measurements
come from transverse sections of the six original meshes. Keep the glove
geometry, UV seams, sleeve, character scale and forearm bind unchanged.
"""

from math import cos, exp, sin

import bpy
from mathutils import Vector

# Palm knuckle, proximal and distal joints, and terminal marker. Digits
# are ordered from the thumb towards the little finger. A few of the
# characters have a web between the fingers almost to the last joint.
HANDS = {
    "Tilda": (
        [
            [(34, -18, 62), (45, -23, 86), (52, -27, 108), (56, -30, 129)],
            [(35, 0, 102), (38, -2, 134), (39, -8, 162), (39, -16, 182)],
            [(16, 3, 104), (18, 1, 138), (20, -6, 171), (20, -16, 196)],
            [(-6, 2, 102), (-5, 1, 135), (-5, -4, 164), (-5, -11, 186)],
            [(-23, -1, 98), (-25, -3, 127), (-26, -8, 152), (-26, -13, 170)],
        ],
        (-3.0, 4.6, -5.0),
    ),
    "Anja": (
        [
            [(52, -23, 79), (66, -25, 104), (77, -29, 125), (85, -33, 149)],
            [(66, 0, 122), (73, -3, 157), (77, -8, 185), (80, -16, 209)],
            [(44, 3, 124), (51, 0, 164), (56, -6, 197), (60, -16, 226)],
            [(22, 4, 125), (29, 2, 162), (35, -4, 193), (39, -11, 220)],
            [(3, 1, 124), (10, -2, 158), (15, -8, 187), (19, -15, 211)],
        ],
        (-1.8, 4.1, -2.3),
    ),
    "Briony": (
        [
            [(52, -18, 76), (67, -23, 101), (76, -28, 126), (81, -33, 148)],
            [(61, 1, 119), (67, 0, 150), (72, -9, 182), (77, -15, 206)],
            [(38, 6, 121), (45, 4, 161), (51, -4, 194), (56, -14, 221)],
            [(14, 6, 123), (19, 4, 161), (24, -5, 194), (29, -13, 220)],
            [(-10, 2, 119), (-3, -1, 151), (2, -10, 181), (6, -16, 203)],
        ],
        (-7.2, 2.8, -5.8),
    ),
}
DIGITS = ("Thumb", "Index", "Middle", "Ring", "Pinky")
C, S = cos(0.425), sin(0.425)


def local(v, sign):
    out = v.x * sign
    return 1000.0 * Vector((-v.y, C * out + S * v.z, S * out - C * v.z))


def world(v, sign):
    return 0.001 * Vector((sign * (C * v.y + S * v.z), -v.x, S * v.y - C * v.z))


def fade(a, b, x):
    u = max(0.0, min((x - a) / (b - a), 1.0))
    return u * u * (3.0 - 2.0 * u)


def distances(p, chain):
    nearest = float("inf")
    along = 0.0
    for j in range(3):
        start = chain[j]
        vec = chain[j + 1] - start
        q = (p - start).dot(vec) / vec.length_squared
        t = min(1.0, max(0.0, q))
        # Allow the first knuckle to blend back into the palm, rather
        # than assigning all vertices past a plane to a single bone.
        if j == 0:
            t = max(-0.72, min(1.0, q))
        d = (p - start - vec * t).length_squared
        if d < nearest:
            nearest = d
            along = j + t
    return nearest, along


def paint(p, curves):
    lines = [distances(p, c) for c in curves]
    closest = min(t[0] for t in lines)
    if closest > 36.0**2 or all(t[1] < -0.60 for t in lines):
        return None
    # A wider soft boundary in the web keeps joined surfaces continuous.
    # Narrow it progressively as fingers separate at their ends.
    blur = 9.1 - 1.65 * fade(111.0, 187.0, p.z)
    share = [exp(-0.5 * (d - closest) / blur**2) for d, a in lines]
    divisor = sum(share)
    weights = {}
    for d, (_, a) in enumerate(lines):
        part = share[d] / divisor
        if part < 0.001:
            continue
        lift = fade(-0.63, 0.33, a)
        flex = fade(0.56, 1.40, a)
        tip = fade(1.60, 2.37, a)
        weights[d, 0] = part * (lift - flex)
        weights[d, 1] = part * (flex - tip)
        weights[d, 2] = part * tip
    weights[None] = max(0.0, 1.0 - sum(weights.values()))
    # Limit to eight influences after merging neighbours at a seam.
    top = sorted(
        ((k, w) for k, w in weights.items() if w > 0.0015), key=lambda v: -v[1]
    )[:8]
    total = sum(w for k, w in top)
    return {k: w / total for k, w in top}


def fit_fingers(name, mesh, rig):
    if name not in HANDS:
        return
    template, offset = HANDS[name]
    for side, sign in (("Left", 1.0), ("Right", -1.0)):
        parent = side + "Hand"
        wrist = rig.matrix_world @ rig.data.bones[parent].head_local
        bias = Vector(offset) if side == "Right" else Vector()
        curves = [[Vector(sample) + bias for sample in chain] for chain in template]
        keys = [[parent + digit + str(j + 1) for j in range(4)] for digit in DIGITS]
        arm = rig.data.bones[side + "ForeArm"]
        previous = {x.name for x in [arm, *arm.children_recursive]}
        previous.update(k for row in keys for k in row)
        # Snapshot the edit set before modifying any weight. Include the
        # anonymous bones in the original hands, exclude neighbouring props.
        pending = []
        loc = mesh.matrix_world
        for v in mesh.data.vertices:
            p = local(loc @ v.co - wrist, sign)
            if p.z < 37.0 or p.z > 252.0 or abs(p.x) > 119.0 or abs(p.y) > 77.0:
                continue
            weight = sum(
                g.weight
                for g in v.groups
                if mesh.vertex_groups[g.group].name in previous
            )
            if weight < 0.48:
                continue
            values = paint(p, curves)
            if values is not None:
                pending.append((v.index, values))
        if len(pending) < 90:
            raise ValueError(
                f"{name} {parent} failed hand registration ({len(pending)} vertices)"
            )
        bpy.context.view_layer.objects.active = rig
        rig.select_set(True)
        bpy.ops.object.mode_set(mode="EDIT")
        bones = rig.data.edit_bones
        for d, chain in enumerate(curves):
            previous_bone = bones[parent]
            points = [
                rig.matrix_world.inverted() @ (wrist + world(v, sign)) for v in chain
            ]
            points.append(points[-1] + (points[-1] - points[-2]).normalized() * 0.004)
            for j, key in enumerate(keys[d]):
                bone = bones.get(key) or bones.new(key)
                bone.use_connect = False
                for child in bone.children:
                    child.use_connect = False
                bone.parent = previous_bone
                bone.head = points[j]
                bone.tail = points[j + 1]
                bone.roll = 0.0
                bone.use_deform = True
                previous_bone = bone
        bpy.ops.object.mode_set(mode="OBJECT")

        def group(key):
            existing = mesh.vertex_groups.get(key)
            return (
                existing if existing is not None else mesh.vertex_groups.new(name=key)
            )

        labels = {(d, j): group(row[j]) for d, row in enumerate(keys) for j in range(3)}
        labels[None] = group(parent)
        counts = {key: 0 for key in labels}
        for idx, values in pending:
            group_ids = [item.group for item in mesh.data.vertices[idx].groups]
            for g in group_ids:
                mesh.vertex_groups[g].remove([idx])
            for key, weight in values.items():
                labels[key].add([idx], weight, "REPLACE")
                counts[key] += 1
        if min(counts.values()) < 2:
            raise ValueError(
                f"No skin influence for a joint on {name} {parent} {counts}"
            )
        print(
            f"Hand fit {name} {side} {len(pending)} vertices, minimum support {min(counts.values())}"
        )
        bpy.context.view_layer.update()
