"""Create an AnyMove tracking rig from the actual Petalwake skin.
Run from an AnyMove checkout with Blender in background mode (see build.sh).
The little marker meshes never ship. We keep and sum Meshy's painted weights,
bake a relaxed pose in world space and standardize flexion to the local X axis.
"""
import json
import math
import os
from pathlib import Path
import sys

import bpy
import numpy as np
from mathutils import Matrix, Vector

label = sys.argv[sys.argv.index("--")+1]
cat = label == "Pip"
work = Path.cwd()
dest = work/"assets"/label.lower()
folder = dest/"rigged"
folder.mkdir(parents=True, exist_ok=True)
os.environ["MOCAP_CREATURE"] = str(dest)
sys.path.insert(0, str(work/"blender"))
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=str(work/"input"/(label+".glb")), import_pack_images=True)
scene = bpy.context.scene
rig, = [o for o in scene.objects if o.type == "ARMATURE"]
body, = [o for o in scene.objects if o.type == "MESH" and o.find_armature() == rig]
rig.animation_data_clear()
for b in rig.data.bones:
    b.name = b.name.replace("mixamorig:", "")
for pb in rig.pose.bones:
    pb.matrix_basis = Matrix.Identity(4)
bpy.context.view_layer.update()


def rotate(name, axis, degrees):
    pb = rig.pose.bones[name]
    world = rig.matrix_world
    pivot = Matrix.Translation(world @ pb.head)
    rot = pivot @ Matrix.Rotation(math.radians(degrees), 4, axis) @ pivot.inverted()
    pb.matrix = world.inverted() @ rot @ world @ pb.matrix
    bpy.context.view_layer.update()


# Pip's scan looks over the left shoulder. Unwind it along the neck to give the camera a frontal view.
turn = Matrix.Rotation(math.radians(57.1 if cat else 0), 3, "Z")
magnify = 2.35 if cat else 1.0
if cat:
    rotate("neck1", "Z", -30)
    rotate("neck2", "Z", -11)
    rotate("head", "Z", -30)
    rotate("tail_01", "Z", 26)
else:
    for side, sign in (("Left", 1), ("Right", -1)):
        rotate(side+"Arm", "Y", 12*sign)
        rotate(side+"Arm", "X", 6)
        rotate(side+"ForeArm", "X", -10)

dg = bpy.context.evaluated_depsgraph_get()
ev = body.evaluated_get(dg)
src = ev.to_mesh()
assert len(src.vertices) == len(body.data.vertices)
p = np.empty(len(src.vertices)*3, dtype=np.float32)
src.vertices.foreach_get("co", p)
world = np.array(turn.to_4x4() @ ev.matrix_world)
p = (p.reshape(-1, 3) @ world[:3, :3].T + world[:3, 3])*magnify
ev.to_mesh_clear()
coords = {pb.name: turn @ (rig.matrix_world @ pb.head) * magnify for pb in rig.pose.bones}
center = (coords["chest"]+coords["hips"])/2 if cat else coords["Hips"].copy()
center.z = float(p[:, 2].min())
center.y = float((p[:, 1].max()+p[:, 1].min())*.5) if cat else 0
p -= np.array(center)
coords = {name: v-center for name, v in coords.items()}
print(label, "bounds", np.round(p.min(0), 3), np.round(p.max(0), 3))

joints, weights, limits, bones, paint = {}, {}, {}, [], {}


def joint(k, v):
    joints[k] = list(coords[v] if isinstance(v, str) else v)


def limb(n, start, end, parent, x, y, z, *groups):
    bones.append([n, start, end, parent])
    limits[n] = [[-a, a] if isinstance(a, (int,float)) else list(a) for a in (x,y,z)]
    for g in groups:
        weights[g] = n


def mark(group, col, *chain):
    paint[group] = dict(color=col, bones=chain)


if cat:
    joint("pelvis", "hips")
    joint("back", "spine_06")
    joint("chest", "neck_02")
    joint("neck", "neck2")
    joint("head", "head")
    joint("nose", coords["head"]+Vector((0, -.094, -.037))*magnify)
    limb("pelvis", "pelvis", "back", None, 19, 10, 14, "hips", "spine_05")
    limb("spine", "back", "chest", "pelvis", 22, 10, 15, "spine_06", "spine_04", "spine_03", "root", "chest")
    limb("cervical", "chest", "neck", "spine", (-44,32), 18, 22, "neck_02", "neck1")
    limb("nape", "neck", "head", "cervical", (-27,30), 14, 20, "neck2")
    limb("skull", "head", "nose", "nape", 39, 26, 51, "head")
    for side in ("L", "R"):
        t = "_"+side
        f = "."+side
        front = "clavicle.L" if side == "L" else "frontUpr.R"
        joint("shoulder"+t, front)
        joint("elbow"+t, "frontLwr"+f)
        joint("wrist"+t, "frontHorselink"+f)
        joint("fpaw"+t, "frontFoot"+f)
        joint("ftoe"+t, "frontToe"+f)
        joint("hip"+t, "rearUpr"+f)
        joint("knee"+t, "rearLwr"+f)
        joint("hock"+t, "rearHorselink"+f)
        joint("hpaw"+t, "rearFoot"+f)
        joint("htoe"+t, "rearToe"+f)
        limb("upperarm"+t,"shoulder"+t,"elbow"+t,"spine",(-46,58),13,17,front)
        limb("forearm"+t,"elbow"+t,"wrist"+t,"upperarm"+t,(-95,18),10,12,"frontLwr"+f)
        limb("carpal"+t,"wrist"+t,"fpaw"+t,"forearm"+t,(-22,76),9,12,"frontHorselink"+f)
        limb("fpaw"+t,"fpaw"+t,"ftoe"+t,"carpal"+t,(-48,43),8,18,"frontFoot"+f,"frontToe"+f)
        limb("thigh"+t,"hip"+t,"knee"+t,"pelvis",(-59,58),16,18,"rearUpr"+f)
        limb("shin"+t,"knee"+t,"hock"+t,"thigh"+t,(-44,68),12,15,"rearLwr"+f)
        limb("tarsal"+t,"hock"+t,"hpaw"+t,"shin"+t,(-71,43),8,11,"rearHorselink"+f)
        limb("hpaw"+t,"hpaw"+t,"htoe"+t,"tarsal"+t,(-36,52),9,13,"rearFoot"+f,"rearToe"+f)
        mark("F"+side, "#F53CD1" if side == "L" else "#2F6BFF", "upperarm"+t,"forearm"+t,"carpal"+t,"fpaw"+t)
        mark("H"+side, "#FFD21F" if side == "L" else "#19D3E0", "thigh"+t,"shin"+t,"tarsal"+t,"hpaw"+t)
    chain = ["tail_01","tail1","tail3","tail4","tail_06","tail_07"]
    for i, name in enumerate(chain):
        joint(f"t{i}", name)
        if i:
            limb(f"tail{i}",f"t{i-1}",f"t{i}",f"tail{i-1}" if i>1 else "pelvis",
                 (-44,78) if i==1 else 30,10,52 if i==1 else 29,chain[i-1])
    weights.update(tail_02="tail1",tail_07="tail5")
    W, ground, mpp = 454, 600, .00250
else:
    joint("pelvis", "Hips")
    joint("waist", "Spine1")
    joint("chest", "Spine2")
    joint("neck", "Neck")
    joint("head", "Head")
    joint("crown", coords.get("HeadTop_End", Vector((0.,0.,p[:,2].max()-.011))))
    joint("nose", coords["Head"]+Vector((0,-.135,.055)))
    limb("pelvis","pelvis","waist",None,14,15,11,"Hips","Spine")
    limb("spine","waist","chest","pelvis",(-14,26),15,13,"Spine1")
    limb("torso","chest","neck","spine",(-12,22),16,12,"Spine2")
    limb("nape","neck","head","torso",18,21,13,"Neck")
    limb("skull","head","crown","nape",(-25,32),41,21,"Head","HeadTop_End")
    limb("face","head","nose","skull",.1,.1,.1)
    for side, s in (("Left","L"), ("Right","R")):
        t = "_"+s
        if side+"HandMiddle3" not in coords:
            v = coords[side+"Hand"]-coords[side+"ForeArm"]
            coords[side+"HandMiddle3"] = coords[side+"Hand"] + v.normalized()*.102
        for j,g in [("scap","Shoulder"),("shoulder","Arm"),("elbow","ForeArm"),("wrist","Hand"),
                    ("ftoe","HandMiddle3"),("hip","UpLeg"),("knee","Leg"),("hpaw","Foot"),("htoe","ToeBase")]:
            joint(j+t, side+g)
        limb("clavicle"+t,"scap"+t,"shoulder"+t,"torso",14,13,17,side+"Shoulder")
        limb("upperarm"+t,"shoulder"+t,"elbow"+t,"clavicle"+t,(-87,43),47,(-56,14) if s=="L" else (-14,56),side+"Arm")
        limb("forearm"+t,"elbow"+t,"wrist"+t,"upperarm"+t,(-119,10),38,14,side+"ForeArm")
        limb("hand"+t,"wrist"+t,"ftoe"+t,"forearm"+t,35,39,32,side+"Hand")
        limb("thigh"+t,"hip"+t,"knee"+t,"pelvis",(-72,31),19,17,side+"UpLeg")
        limb("shin"+t,"knee"+t,"hpaw"+t,"thigh"+t,(-3,106),7,6,side+"Leg")
        limb("hpaw"+t,"hpaw"+t,"htoe"+t,"shin"+t,(-26,44),10,13,side+"Foot")
        mark("F"+s, "#F53CD1" if s=="L" else "#2F6BFF","upperarm"+t,"forearm"+t,"hand"+t)
        mark("H"+s, "#FFD21F" if s=="L" else "#19D3E0","thigh"+t,"shin"+t,"hpaw"+t)
    W, ground, mpp = 640, 650, .00291

config = dict(name=label.lower(),paint=paint,feet=(["fpaw_L","fpaw_R"] if cat else [])+["hpaw_L","hpaw_R"],
              layout=dict(W_FRONT=W,W_SIDE=1280-W,GROUND_V=ground,M_PER_PX=mpp),
              camera=dict(cam="-3.2,-3.3,1.3",target="0,0,0.52" if cat else "0,0,0.85",lens=50))
(dest/"creature.json").write_text(json.dumps(config,indent=2))
import common  # noqa: E402

# Merge groups in bulk. Do not let proximity-based weighting pull in the tail, dress or fingers.
names = []
for g in body.vertex_groups:
    b = rig.data.bones.get(g.name)
    while b and b.name not in weights:
        b = b.parent
    names.append(weights[b.name] if b else "pelvis")
weight_list = []
for v in body.data.vertices:
    bins = {}
    for g in v.groups:
        name = names[g.group]
        bins[name] = bins.get(name, 0.0)+g.weight
    weight_list.append(bins or {"pelvis":1})
body.modifiers.clear()
body.parent = None
body.matrix_world = Matrix.Identity(4)
body.name = "body"
body.vertex_groups.clear()
body.data.vertices.foreach_set("co",np.ascontiguousarray(p.ravel(),dtype=np.float32))
body.data.update()
for obj in list(bpy.data.objects):
    if obj!=body:
        bpy.data.objects.remove(obj,do_unlink=True)
arm = bpy.data.objects.new("rig",bpy.data.armatures.new("capture"))
scene.collection.objects.link(arm)
bpy.context.view_layer.objects.active = arm
bpy.ops.object.mode_set(mode="EDIT")
eb = arm.data.edit_bones
for name,h,t,parent in bones:
    b = eb.new(name)
    b.head,b.tail = joints[h],joints[t]
    d = (b.tail-b.head).normalized()
    z = Vector((1,0,0)).cross(d)
    if z.length < .5:
        z = Vector((0,0,1)).cross(d).cross(d)
    b.align_roll(z.normalized())
    if parent:
        b.parent = eb[parent]
bpy.ops.object.mode_set(mode="OBJECT")
groups = {name:body.vertex_groups.new(name=name) for name,*_ in bones}
for n,bins in enumerate(weight_list):
    for name,w in bins.items():
        groups[name].add([n],w,"REPLACE")
body.parent = arm
body.matrix_parent_inverse = Matrix.Identity(4)
body.modifiers.new("Skin","ARMATURE").object = arm
bpy.context.view_layer.update()
common.write_rig_info(arm,joints,bones,limits,folder/"rig_info.json")
(folder/"bind.json").write_text(json.dumps(dict(scale=magnify,joints=joints,groups=weights),indent=2))
bpy.ops.file.pack_all()
bpy.ops.wm.save_as_mainfile(filepath=str(folder/"plain.blend"))
common.paint_legs(body)
bpy.ops.wm.save_as_mainfile(filepath=str(folder/"rigged.blend"))
