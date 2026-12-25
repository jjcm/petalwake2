"""Render orthogonal views of the actual game mesh on one neutral floor.

Run from the project root under Blender after replaying the game with
-WeaveProbe -FitProbe and exporting the recorded skin with walkprint.py.
A single mesh supplies both views. The render does not interpolate poses,
add key frames or correct foot, shoulder, or finger motion.
"""

import os
import sys
import time
from math import radians
from pathlib import Path

import bpy
import numpy as np

out = Path(sys.argv[-1]).resolve()
src = Path(os.getenv("PETAL_ATELIER", "Saved/Review/Atelier")).resolve() / "Import"
pose = np.load(out / "walk.npy", mmap_mode="r")
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.fbx(filepath=str(src / "Lark.fbx"), use_anim=False)
scene = bpy.context.scene
actor = max(
    (x for x in scene.objects if x.type == "MESH"), key=lambda x: len(x.data.vertices)
)
mesh = actor.data
backup = np.load(os.getenv("STAGE_BIND", "Tools/Cloth/LarkBind.npz"))
mesh.calc_loop_triangles()
faces = np.array([tuple(t.vertices) for t in mesh.loop_triangles], dtype=np.int32)
if not np.array_equal(faces, backup["faces"]) or len(mesh.vertices) != pose.shape[1]:
    raise ValueError("The rendered actor is not the measured mesh.")
for obj in list(scene.objects):
    if obj != actor:
        bpy.data.objects.remove(obj, do_unlink=True)
actor.parent = None
actor.modifiers.clear()
actor.rotation_mode = "XYZ"
actor.rotation_euler = (0, 0, 0)
actor.scale = (1, 1, 1)
if mesh.has_custom_normals:
    bpy.context.view_layer.objects.active = actor
    bpy.ops.mesh.customdata_custom_splitnormals_clear()
for f in mesh.polygons:
    f.use_smooth = True
width = float(os.getenv("STAGE_WIDTH", "3.37"))
actor.location = (-width * 0.25, 0.0, 0.0)
other = actor.copy()
scene.collection.objects.link(other)
other.location = (width * 0.25, 0.0, 0.0)
other.rotation_euler.z = radians(90)
# The moving hand is the near one on the profile camera. Keep the
# camera fixed so the wrist arc remains visible against the trousers.
detail = os.getenv("STAGE_HAND") is not None
if detail:
    actor.hide_render = True
    other.location = (0.0, 0.0, 0.0)
    other.rotation_euler.z = radians(float(os.getenv("STAGE_HAND", "86")))
mat = bpy.data.materials.new("Lark")
mat.use_nodes = True
tree = mat.node_tree
bsdf = tree.nodes.get("Principled BSDF")
bsdf.inputs["Roughness"].default_value = 0.63
bsdf.inputs["Specular IOR Level"].default_value = 0.27


def texture(key):
    node = tree.nodes.new("ShaderNodeTexImage")
    node.image = bpy.data.images.load(str(src / key))
    if "Colour" not in key:
        node.image.colorspace_settings.name = "Non-Color"
    return node.outputs[0]


tree.links.new(texture("Lark_Colour.jpg"), bsdf.inputs["Base Color"])
normal = tree.nodes.new("ShaderNodeNormalMap")
normal.inputs[0].default_value = 0.61
tree.links.new(texture("Lark_Normal.png"), normal.inputs["Color"])
tree.links.new(normal.outputs[0], bsdf.inputs["Normal"])
mesh.materials.clear()
mesh.materials.append(mat)
scene.world = bpy.data.worlds.new("Grey")
scene.world.use_nodes = True
sky = scene.world.node_tree.nodes["Background"]
sky.inputs[0].default_value = (0.72, 0.741, 0.796, 1)
sky.inputs[1].default_value = 0.68
bpy.ops.mesh.primitive_plane_add(size=200, location=(0, 0, 0))
floor = bpy.context.object
paper = bpy.data.materials.new("Studio")
paper.use_nodes = True
tree = paper.node_tree
base = tree.nodes.get("Principled BSDF")
base.inputs["Base Color"].default_value = (0.198, 0.198, 0.198, 1)
base.inputs["Roughness"].default_value = 0.93
base.inputs["Specular IOR Level"].default_value = 0.0
floor.data.materials.append(paper)


def light(name, v, strength, angular, color):
    ob = bpy.data.objects.new(name, bpy.data.lights.new(name, "SUN"))
    scene.collection.objects.link(ob)
    ob.rotation_euler = tuple(map(radians, v))
    ob.data.energy = strength
    ob.data.angle = radians(angular)
    ob.data.color = color


light("North window", (44, -37, 0), 2.46, 44, (1.0, 0.934, 0.829))
light("Hair light", (-46, 30, -14), 2.39, 36, (0.944, 0.96, 1.0))
light("Softbox", (62, 31, 8), 1.42, 65, (0.92, 0.977, 1.0))
# A slightly raked telecentric lens gives a narrow strip of contact shadow.
bpy.ops.object.camera_add(
    location=(0, -6.0, 0.862 + 6.0 * np.tan(np.deg2rad(4.7))),
    rotation=(radians(85.3), 0, 0),
)
camera = bpy.context.object
camera.data.type = "ORTHO"
camera.data.ortho_scale = width
if detail:
    camera.data.ortho_scale = 0.817
    camera.location = (0.036, -4.0, 0.797 + 4.0 * np.tan(np.deg2rad(4.7)))
scene.camera = camera
scene.render.engine = "CYCLES"
scene.cycles.samples = int(os.getenv("STAGE_SAMPLES", "8"))
scene.cycles.use_adaptive_sampling = False
scene.cycles.max_bounces = 1
scene.cycles.diffuse_bounces = 1
scene.cycles.glossy_bounces = 0
scene.cycles.use_denoising = True
scene.cycles.seed = 2781
scene.render.use_persistent_data = True
scene.render.use_motion_blur = False
scene.render.resolution_percentage = 100
scene.render.resolution_x = int(os.getenv("STAGE_PIXELS", "1280"))
scene.render.resolution_y = scene.render.resolution_x * 9 // 16
scene.render.image_settings.file_format = "PNG"
scene.render.image_settings.color_mode = "RGB"
scene.render.image_settings.compression = 11
scene.render.film_transparent = False
scene.view_settings.view_transform = "AgX"
scene.view_settings.look = "AgX - Medium High Contrast"
prefs = bpy.context.preferences.addons["cycles"].preferences
if os.getenv("STAGE_CPU") is None:
    device = os.getenv("STAGE_DEVICE", "METAL")
    prefs.compute_device_type = device
    prefs.refresh_devices()
    for d in prefs.devices:
        d.use = d.type == device
        print("Renderer", d.name, d.use)
    if any(d.use for d in prefs.devices):
        scene.cycles.device = "GPU"
        if device == "OPTIX":
            scene.cycles.denoiser = "OPTIX"
    elif os.getenv("STAGE_DEVICE"):
        raise RuntimeError(f"The requested {device} device is unavailable")

# Convert from Unreal rider coordinates (X toward the viewer, Y to the
# actor's right) back into the source FBX frame. Retain all skin motion.
for i in range(
    int(os.getenv("STAGE_START", "0")),
    min(len(pose), int(os.getenv("STAGE_END", "1000000"))),
):
    shot = out / (("hand-" if detail else "frame-") + f"{i:04d}.png")
    if shot.exists():
        continue
    xyz = pose[i][:, [1, 0, 2]] * np.array([-1.0, -1.0, 1.0], dtype=np.float32)
    mesh.vertices.foreach_set("co", np.ascontiguousarray(xyz).ravel())
    mesh.update()
    scene.render.filepath = str(shot)
    start = time.monotonic()
    bpy.ops.render.render(write_still=True)
    print(f"Plate {i} {time.monotonic() - start:.2f}s", flush=True)
