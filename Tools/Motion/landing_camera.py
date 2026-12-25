"""Blender camera on the recorded 60 Hz body over measured ground.

Use the outputs of landing_pose.py for a pair of builds. Set the same
view and optical width for both. The camera follows the recorded ground
track. Leave off accessories to reveal the silhouette at each contact.
"""

import argparse
import sys
import time
from math import radians
from pathlib import Path

import numpy as np
from mathutils import Euler

sys.path.insert(0, str(Path(__file__).resolve().parent))
from close_camera import setup, wardrobe


def hillside(obj, field):
    """Rebuild the recorded patch. The last row of quads extends the horizon."""
    field = np.pad(field, ((1, 1), (1, 1), (0, 0)), mode="edge")
    field[0, :, 0] -= 200
    field[-1, :, 0] += 200
    field[:, 0, 1] -= 200
    field[:, -1, 1] += 200
    n, m = field.shape[:2]
    pts = field.reshape(-1, 3)[:, [1, 0, 2]] * [-1.0, -1.0, 1.0]
    start = np.arange(n * m).reshape(n, m)[:-1, :-1].ravel()
    faces = np.stack([start, start + 1, start + m + 1, start + m], axis=1)
    mesh = obj.data
    mesh.clear_geometry()
    mesh.from_pydata(pts.tolist(), [], faces.tolist())
    mesh.update()
    mesh.polygons.foreach_set("use_smooth", np.ones(len(faces), dtype=bool))
    obj.location = (0.0, 0.0, 0.0)


def reference_grid(obj, origin):
    """Faint half-metre registration marks. Keep the origin fixed in world space."""
    mat = obj.data.materials[0]
    tree = mat.node_tree

    def node(kind, inputs):
        n = tree.nodes.new(kind)
        for slot, item in enumerate(inputs):
            if isinstance(item, (tuple, float)):
                n.inputs[slot].default_value = item
            else:
                tree.links.new(item, n.inputs[slot])
        return n

    coord = node("ShaderNodeTexCoord", []).outputs["Object"]
    local = node("ShaderNodeSeparateXYZ", [coord]).outputs

    def math_node(op, a, b):
        n = tree.nodes.new("ShaderNodeMath")
        n.operation = op
        tree.links.new(a, n.inputs[0])
        if isinstance(b, float):
            n.inputs[1].default_value = b
        else:
            tree.links.new(b, n.inputs[1])
        return n.outputs[0]

    lines = []
    for channel, offset in zip(local[:2], (-origin[1], -origin[0])):
        loc = math_node("ADD", channel, float(offset % 0.5))
        lines.append(math_node("PINGPONG", loc, 0.25))
    near = math_node("MINIMUM", lines[0], lines[1])
    mark = node("ShaderNodeMapRange", [near, 0.001, 0.005, 0.0, 1.0])
    mark.clamp = True
    tint = node(
        "ShaderNodeMixRGB",
        [mark.outputs[0], (0.134, 0.151, 0.157, 1.0), (0.199, 0.216, 0.221, 1.0)],
    )
    tree.links.new(tint.outputs[0], tree.nodes["Principled BSDF"].inputs["Base Color"])


def render(options):
    pose = np.load(Path("poses") / (options.sequence + ".npz"), allow_pickle=False)
    frames = pose["pose"]
    aim = pose["aim"][:, [1, 0, 2]] * [-1.0, -1.0, 1.0]
    scene, actor, point = wardrobe(pose)
    camera = setup(options, scene)
    field = next(obj for obj in scene.objects if obj != actor and obj.type == "MESH")
    hillside(field, pose["terrain"])
    if options.grid:
        reference_grid(field, pose["world"])
    scene.objects["Window"].data.angle = radians(13.0)
    scene.objects["Window"].data.energy = 4.02
    scene.objects["Bounce"].data.energy = 0.94
    if options.device == "OPTIX":
        scene.cycles.denoiser = "OPTIX"
    target = Path(options.out, options.sequence)
    target.mkdir(parents=True, exist_ok=True)
    tilt = radians(options.dip)
    camera.rotation_euler = Euler((radians(90.0) - tilt, 0.0, 0.0), "XYZ")
    camera.data.ortho_scale = options.width
    field.rotation_euler = actor.rotation_euler = Euler(
        (0.0, 0.0, radians(options.yaw)), "XYZ"
    )
    transform = np.asarray(actor.rotation_euler.to_matrix())
    origin = np.array([0.0, -8.0 * np.cos(tilt), 8.0 * np.sin(tilt)])
    order = (
        map(int, options.frames.split(","))
        if options.frames
        else range(options.start, min(options.stop, len(frames)))
    )
    for n in order:
        path = target / f"film-{n:04d}.png"
        if path.exists():
            continue
        start = time.monotonic()
        camera.location = tuple(
            origin + transform @ aim[n] + [options.pan, 0.0, options.lift]
        )
        actor.data.vertices.foreach_set("co", point(frames[n]).ravel())
        actor.data.update()
        scene.render.filepath = str(path.resolve())
        import bpy

        bpy.ops.render.render(write_still=True)
        print(
            f"Plate {options.sequence} {n} {time.monotonic() - start:.2f}s", flush=True
        )


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("sequence")
    parser.add_argument("--out", default="art")
    parser.add_argument("--frames")
    parser.add_argument("--grid", action="store_true")
    parser.add_argument("--start", type=int, default=0)
    parser.add_argument("--stop", type=int, default=240)
    parser.add_argument("--size", type=int, default=960)
    parser.add_argument("--samples", type=int, default=18)
    parser.add_argument("--device", choices=("METAL", "OPTIX", "CPU"), default="METAL")
    parser.add_argument("--yaw", type=float, required=True)
    parser.add_argument("--dip", type=float, default=14.0)
    parser.add_argument("--width", type=float, default=2.42)
    parser.add_argument("--pan", type=float, default=0.0)
    parser.add_argument("--lift", type=float, default=0.0)
    render(parser.parse_args(sys.argv[sys.argv.index("--") + 1 :]))
