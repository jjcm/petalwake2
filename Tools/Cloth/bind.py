"""Export a CPU version of the wardrobe test mesh from the prepared FBX.

Run with Blender from the project root after Tools/Characters/prepare.py.
The default output is Saved/Review/Atelier. Replace the template in
Tools/Cloth only after deliberately reimporting that exact character.
"""

import os
import sys
from pathlib import Path

import bpy
import numpy as np

role = sys.argv[-1]
root = Path(os.environ.get("PETAL_ATELIER", "Saved/Review/Atelier"))
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.fbx(
    filepath=str((root / "Import" / (role + ".fbx")).resolve()), use_anim=False
)
arm = next(x for x in bpy.context.scene.objects if x.type == "ARMATURE")
bpy.context.view_layer.update()
bones = {
    x.name.replace(".", "_"): np.array(arm.matrix_world @ x.head_local)
    for x in arm.data.bones
}
basis = np.array([[0.0, -1.0, 0.0], [-1.0, 0.0, 0.0], [0.0, 0.0, 1.0]])
if role == "Pip":
    a = basis @ (bones["chest"] - bones["hips"])
    centre = np.mean([p for k, p in bones.items() if "Foot" in k], axis=0)
    centre[2] = 0
else:
    a = basis @ (bones["headfront"] - bones["Head"])
    centre = (bones["RightUpLeg"] + bones["LeftUpLeg"]) * 0.5
angle = -np.arctan2(a[1], a[0])
c, s = np.cos(angle), np.sin(angle)
basis = np.array([[c, -s, 0.0], [s, c, 0.0], [0.0, 0.0, 1.0]]) @ basis
xyz = np.array([basis @ (p - centre) for p in bones.values()])
for t, v in zip(bones, xyz):
    if t in (
        "RightHand",
        "RightArm",
        "LeftArm",
        "Spine2",
        "Head",
        "headfront",
        "Neck",
        "head",
        "hips",
        "frontFoot_R",
    ):
        print("bind", t, (v * 1000).round())
obj = max(
    (x for x in bpy.context.scene.objects if x.type == "MESH"),
    key=lambda x: len(x.data.vertices),
)
mesh = obj.data
p = np.zeros(len(mesh.vertices) * 3, dtype=np.float32)
mesh.vertices.foreach_get("co", p)
p = p.reshape(-1, 3)
M = np.array(obj.matrix_world)
v = (p @ M[:3, :3].T + M[:3, 3] - centre) @ basis.T
weights = np.zeros((len(v), len(bones)))
indices = [
    list(bones).index(g.name.replace(".", "_"))
    if g.name.replace(".", "_") in bones
    else None
    for g in obj.vertex_groups
]
for vertex in mesh.vertices:
    for g in vertex.groups:
        col = indices[g.group]
        if col is not None:
            weights[vertex.index, col] = g.weight
mesh.calc_loop_triangles()
faces = np.array([tuple(t.vertices) for t in mesh.loop_triangles], np.int32)
print(
    role,
    len(v),
    len(faces),
    len(bones),
    weights.sum(1).min(),
    np.max((weights > 0.0001).sum(1)),
)
np.savez_compressed(
    root / (role + "Bind.npz"),
    rest=xyz,
    labels=np.array(list(bones)),
    v=v,
    w=weights,
    faces=faces,
)
