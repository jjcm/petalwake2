"""Render a pair of neutral lenses on the exact skin in a recorded game pose.

Run in Blender. In the working directory put the prepared FBX, its
_Colour.jpg and _Normal.png and the matching Bind.npz in Import/. Put
the exports of detail_pose.py in poses/. No animation data is written
back. Cycles uses OptiX, Metal or CPU according to the chosen device.
"""

import argparse
import hashlib
import sys
import time
from math import radians
from pathlib import Path

import bpy
import numpy as np
from mathutils import Euler


def sun(scene, name, direction, energy, angle, tint):
    lamp = bpy.data.lights.new(name, "SUN")
    lamp.energy = energy
    lamp.angle = radians(angle)
    lamp.color = tint
    key = bpy.data.objects.new(name, lamp)
    key.rotation_euler = tuple(map(radians, direction))
    scene.collection.objects.link(key)


def costume(name, mesh):
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    tree = mat.node_tree
    main = tree.nodes.get("Principled BSDF")
    main.inputs["Roughness"].default_value = 0.61
    main.inputs["Specular IOR Level"].default_value = 0.235

    def channel(suffix):
        tex = tree.nodes.new("ShaderNodeTexImage")
        tex.image = bpy.data.images.load(str(Path("Import", name + suffix).resolve()))
        if "Normal" in suffix:
            tex.image.colorspace_settings.name = "Non-Color"
        return tex.outputs[0]

    tree.links.new(channel("_Colour.jpg"), main.inputs["Base Color"])
    normal = tree.nodes.new("ShaderNodeNormalMap")
    normal.inputs[0].default_value = 0.563
    tree.links.new(channel("_Normal.png"), normal.inputs["Color"])
    tree.links.new(normal.outputs[0], main.inputs["Normal"])
    mesh.materials.clear()
    mesh.materials.append(mat)


def skin_source(pose, bindfile, mesh):
    if str(pose["model"]) != hashlib.sha256(bindfile.read_bytes()).hexdigest():
        raise ValueError("Different bind from the capture")
    bind = np.load(bindfile)
    mesh.calc_loop_triangles()
    faces = np.array([tuple(t.vertices) for t in mesh.loop_triangles], dtype=np.int32)
    if not np.array_equal(faces, bind["faces"]) or len(mesh.vertices) != len(bind["v"]):
        raise ValueError("Unexpected FBX mesh or triangle order")
    v = np.c_[bind["v"], np.ones(len(bind["v"]))].astype(np.float32)
    weights = bind["w"].astype(np.float32)
    groups = []
    for bone in range(weights.shape[1]):
        ids = np.flatnonzero(weights[:, bone] > 0.0)
        if len(ids):
            groups.append(
                (bone, ids, np.ascontiguousarray(v[ids] * weights[ids, bone, None]))
            )

    def sample(matrix):
        xyz = np.zeros((len(v), 3), dtype=np.float32)
        for slot, idx, rest in groups:
            xyz[idx] += rest @ matrix[slot]
        return np.ascontiguousarray(xyz[:, [1, 0, 2]] * [-1, -1, 1], dtype=np.float32)

    return sample


def setup(options, scene):
    scene.world = bpy.data.worlds.new("Overcast")
    scene.world.use_nodes = True
    sky = scene.world.node_tree.nodes.get("Background")
    sky.inputs[0].default_value = (0.73, 0.78, 0.84, 1)
    sky.inputs[1].default_value = 0.642
    bpy.ops.mesh.primitive_plane_add(size=280, location=(0, 0, -0.009))
    floor = bpy.context.object
    paper = bpy.data.materials.new("Limestone grey")
    paper.use_nodes = True
    bsdf = paper.node_tree.nodes.get("Principled BSDF")
    bsdf.inputs["Base Color"].default_value = (0.182, 0.197, 0.206, 1.0)
    bsdf.inputs["Roughness"].default_value = 0.98
    bsdf.inputs["Specular IOR Level"].default_value = 0.0
    floor.data.materials.append(paper)
    sun(scene, "Window", (51, -29, 0), 3.11, 37, (1.0, 0.928, 0.807))
    sun(scene, "Sky", (-52, 31, -17), 2.69, 29, (0.799, 0.929, 1.0))
    sun(scene, "Bounce", (66, 35, 12), 1.31, 59, (0.956, 0.962, 0.999))
    bpy.ops.object.camera_add()
    scene.camera = bpy.context.object
    scene.camera.data.type = "ORTHO"
    scene.render.engine = "CYCLES"
    scene.cycles.samples = options.samples
    scene.cycles.max_bounces = 2
    scene.cycles.diffuse_bounces = 1
    scene.cycles.glossy_bounces = 1
    scene.cycles.use_adaptive_sampling = False
    scene.cycles.seed = 457
    scene.cycles.use_denoising = True
    scene.render.use_motion_blur = False
    scene.render.use_persistent_data = True
    scene.render.resolution_percentage = 100
    scene.render.resolution_x = scene.render.resolution_y = options.size
    scene.render.image_settings.file_format = "PNG"
    scene.render.image_settings.color_mode = "RGB"
    scene.render.image_settings.compression = 8
    scene.view_settings.view_transform = "AgX"
    scene.view_settings.look = "AgX - Medium High Contrast"
    if options.device != "CPU":
        prefs = bpy.context.preferences.addons["cycles"].preferences
        prefs.compute_device_type = options.device
        prefs.refresh_devices()
        for unit in prefs.devices:
            unit.use = unit.type == options.device
            if unit.use:
                print("Rendering with", unit.type, unit.name, flush=True)
        if not any(d.use for d in prefs.devices):
            raise RuntimeError("Selected device unavailable")
        scene.cycles.device = "GPU"
    return scene.camera


def wardrobe(pose):
    name = str(pose["name"])
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(
        filepath=str(Path("Import", name + ".fbx").resolve()), use_anim=False
    )
    scene = bpy.context.scene
    actor = max(
        (ob for ob in scene.objects if ob.type == "MESH"),
        key=lambda x: len(x.data.vertices),
    )
    mesh = actor.data
    point = skin_source(pose, Path("Import", name + "Bind.npz"), mesh)
    for ob in list(scene.objects):
        if ob != actor:
            bpy.data.objects.remove(ob, do_unlink=True)
    actor.parent = None
    actor.modifiers.clear()
    actor.location = (0, 0, 0)
    actor.scale = (1, 1, 1)
    actor.rotation_mode = "XYZ"
    if mesh.has_custom_normals:
        bpy.context.view_layer.objects.active = actor
        bpy.ops.mesh.customdata_custom_splitnormals_clear()
    for polygon in mesh.polygons:
        polygon.use_smooth = True
    costume(name, mesh)
    return scene, actor, point


def render(options):
    pose = np.load(Path("poses") / (options.sequence + ".npz"), allow_pickle=False)
    frames = pose["pose"]
    aim = pose["aim"][:, [1, 0, 2]] * [-1.0, -1.0, 1.0]
    facing = 1 if str(pose["side"]) == "Right" else -1
    scene, actor, point = wardrobe(pose)
    mesh = actor.data
    camera = setup(options, scene)
    directory = Path(options.out) / options.sequence
    directory.mkdir(parents=True, exist_ok=True)
    height = point(frames[0])[:, 2].max()
    for lens in options.lenses:
        tight = lens == "detail"
        angle = radians(facing * (options.yaw if tight else options.portrait))
        tilt = radians(options.dip if tight else 4.0)
        actor.rotation_euler = Euler((0.0, 0.0, angle), "XYZ")
        transform = np.array(actor.rotation_euler.to_matrix())
        camera.rotation_euler = Euler((radians(90.0) - tilt, 0.0, 0.0), "XYZ")
        camera.data.ortho_scale = options.width if tight else height * 0.863
        origin = np.array([0.0, -6.0 * np.cos(tilt), 6.0 * np.sin(tilt)])
        centre = np.array([0.0, 0.0, height * 0.642])
        order = (
            map(int, options.frames.split(","))
            if options.frames
            else range(options.start, min(len(frames), options.stop))
        )
        for n in order:
            path = directory / f"{lens}-{n:04d}.png"
            if path.exists():
                continue
            start = time.monotonic()
            camera.location = tuple(origin + (transform @ aim[n] if tight else centre))
            mesh.vertices.foreach_set("co", point(frames[n]).ravel())
            mesh.update()
            scene.render.filepath = str(path.resolve())
            bpy.ops.render.render(write_still=True)
            print(
                f"Plate {options.sequence} {lens} {n} {time.monotonic() - start:.2f}s",
                flush=True,
            )


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("sequence")
    p.add_argument("--out", default="art")
    p.add_argument("--frames")
    p.add_argument("--start", type=int, default=0)
    p.add_argument("--stop", type=int, default=10000)
    p.add_argument(
        "--lenses",
        nargs="+",
        choices=["detail", "portrait"],
        default=["portrait", "detail"],
    )
    p.add_argument("--size", type=int, default=960)
    p.add_argument("--samples", type=int, default=12)
    p.add_argument("--device", default="METAL", choices=["METAL", "OPTIX", "CPU"])
    p.add_argument("--yaw", type=float, default=53.0)
    p.add_argument("--portrait", type=float, default=14.0)
    p.add_argument("--width", type=float, default=0.394)
    p.add_argument("--dip", type=float, default=7.0)
    render(p.parse_args(sys.argv[sys.argv.index("--") + 1 :]))
