"""Derive small secondary joints and expression coordinates from the bind pose.

The frontal reference is a 180 mm square centred on the head in a 360 unit
grid. The upper edge is 270 mm above the reference height in features.json.
Pip's face has its own 240 mm square and is turned relative to the spine.
These are measurements of the original characters. Refit a replacement rig.
"""

import json
import math
from pathlib import Path

import bpy
from mathutils import Vector


def ease(lo, hi, x):
    t = min(1, max(0, (x - lo) / (hi - lo)))
    return t * t * (3 - 2 * t)


def fit(name, mesh, rig):
    marks = json.loads(Path(__file__).with_name("features.json").read_text())[name]
    paws = name == "Pip"
    parent = "head" if paws else "Head"
    head = rig.matrix_world @ rig.data.bones[parent].head_local
    pending = {}
    if paws:
        # Project the actual skull orientation. Its forward direction
        # differs from the long axis of the kitten's body by about 71°.
        front = Vector((0.49, -1.939, 0.0)).normalized()
        side = Vector((-front.y, front.x, 0.0))
        pixel = 0.24 / 360
        middle = head
        names = ("FlickA", "FlickB", "SoftLid")
    else:
        front = Vector((0, -1, 0))
        side = Vector((1, 0, 0))
        pixel = 0.0005
        middle = Vector((0.0, head.y, marks["zero"] + 0.18))
        names = ("BrowA", "BrowB", "CornerA", "CornerB", "LowerLip")
    weight = {key: [] for key in names}
    for v in mesh.data.vertices:
        coord = mesh.matrix_world @ v.co - middle
        x, y = 180 + side.dot(coord) / pixel, 180 - coord.z / pixel
        depth = front.dot(coord)
        # The kitten's eye surface is recessed. Its outer edge is just
        # 24 mm forward of the joint, inside the surrounding brow.
        cover = ease(0.005, 0.021, depth) if paws else ease(0.028, 0.059, depth)
        pending[v.index] = (
            (max(-2, min(3, x / 360)), max(-4, min(3, 1 - y / 360))),
            (cover, 0.5),
        )
        if paws:
            for key, cx in zip(names[:2], (64, 292)):
                factor = ease(192, 76, y) * ease(93, 51, abs(x - cx)) * ease(0.08, 0.04, abs(depth))
                if factor > 0.01:
                    weight[key].append((v.index, factor * 0.95))
            for ex, ey, width in (marks["left"], marks["right"]):
                r = math.hypot((x - ex) / width, (y - ey) / marks["shape"][0])
                f = cover * ease(1.36, 0.53, r) * ease(0.044, 0.033, depth)
                if f > 0.01:
                    weight["SoftLid"].append((v.index, f))
            continue
        if cover == 0 or abs(180 - x) > 193 or y < -38:
            continue
        for key, eye in zip(names[:2], (marks["left"], marks["right"])):
            dx = (eye[0] - x) / 75
            dy = (marks["brow"] - y) / 32
            factor = cover * math.exp(-1.18 * (dx * dx + dy * dy))
            if factor > 0.012:
                weight[key].append((v.index, factor))
        mx, my, width = marks["lip"]
        u = (x - mx) / width
        line = my - min(1, u * u) * marks["shape"][2]
        if abs(u) <= 1.82 and line - 61 < y < my + 122:
            f = cover * ease(1.82, 0.8, abs(u))
            for key, s in zip(names[2:4], (-1, 1)):
                d = ((x - mx - s * width * 0.87) / 37) ** 2 + ((y - line) / 31) ** 2
                if d < 4.6:
                    weight[key].append((v.index, f * 0.89 * math.exp(-d)))
            factor = f * ease(-8, 18, y - line) * ease(my + 122, my + 54, y)
            if factor > 0.012:
                weight[names[-1]].append((v.index, factor))

    # Use additional UV sets so facial motion follows the skinned surface
    # exactly, including across the painted albedo's UV seams.
    for i, label in enumerate(("Portrait", "Facing")):
        uv = mesh.data.uv_layers.new(name=label, do_init=False)
        for loop in mesh.data.loops:
            uv.uv[loop.index].vector = pending[loop.vertex_index][i]
    mesh.data.uv_layers.active_index = 0
    mesh.data.uv_layers[0].active_render = True

    bpy.context.view_layer.objects.active = rig
    rig.select_set(True)
    bpy.ops.object.mode_set(mode="EDIT")
    joints = rig.data.edit_bones
    for i, key in enumerate(names):
        assert len(weight[key]) >= 3, (name, key, len(weight[key]))
        joint = joints.new(key)
        joint.parent = joints[parent]
        joint.head = joint.parent.head + Vector((0, 0, 0.001 * (i + 1)))
        joint.tail = joint.head + Vector((0, 0, 0.008))
    bpy.ops.object.mode_set(mode="OBJECT")
    # Reserve part of each original weight for the expression. Preserve
    # relative weights at the edges of the neck, cheeks, hair and ears.
    groups = {key: mesh.vertex_groups.new(name=key) for key in names}
    for key, entries in weight.items():
        print(name, key, "affected vertices", len(entries))
        for index, amount in entries:
            existing = [(g.group, g.weight) for g in mesh.data.vertices[index].groups]
            for j, w in existing:
                mesh.vertex_groups[j].add([index], (1.0 - amount) * w, "REPLACE")
            groups[key].add([index], amount, "REPLACE")
    bpy.context.view_layer.update()
