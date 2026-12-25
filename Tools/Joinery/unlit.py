"""Render the TRELLIS.2 albedo into a calibrated orthographic view.
Keep this frame linear through the shader so that display lighting never
gets baked into the texture. Save sRGB, just like the original GLB.
"""
from pathlib import Path
import sys
import bpy
from mathutils import Vector, Matrix
from math import pi

root = Path(__file__).resolve().parent
sys.path.insert(0, str(root))
import bench

dest = root.parents[1]/"Saved/Review/Joinery/Projected"
dest.mkdir(exist_ok=True,parents=True)
for name in sys.argv[sys.argv.index("--")+1:]:
    props,stats=bench.asset(root,"Trellis",name)
    sc=bpy.context.scene
    for m in bpy.data.materials:
        if not m.node_tree: continue
        nodes=m.node_tree.nodes
        out=next(n for n in nodes if n.type=="OUTPUT_MATERIAL")
        bs=next(n for n in nodes if n.type=="BSDF_PRINCIPLED")
        emit=nodes.new("ShaderNodeEmission")
        m.node_tree.links.new(bs.inputs["Base Color"].links[0].from_socket, emit.inputs[0])
        m.node_tree.links.new(emit.outputs[0], out.inputs[0])
    sc.world=bpy.data.worlds.new("Grey")
    sc.world.color=(.164,.164,.164)
    sc.render.engine="CYCLES"
    sc.cycles.samples=4
    sc.cycles.max_bounces=0
    sc.cycles.use_denoising=False
    sc.display_settings.display_device="sRGB"
    sc.view_settings.view_transform="Standard"
    sc.view_settings.look="None"
    sc.render.resolution_percentage=100
    sc.render.image_settings.file_format="PNG"
    sc.render.image_settings.color_mode="RGB"
    sc.render.image_settings.color_depth="8"
    width,height,span,h={
        "BakersDoor": (1536,2048,2.88,1.325),
        "FlowerCart": (2048,1152,3.1,.65),
        "Cooper": (2048,2048,1.92,.4105),
        "Mullion": (2048,1536,2.56,.802)
    }[name]
    if name=="Cooper":
        # Every quadrant is an orthographic view. Use the identical
        # solid and lens for overlaps at each quarter turn of the cask.
        original,=props
        mat=original.matrix_world.copy()
        for i in range(4):
            instance=original if not i else original.copy()
            if i: sc.collection.objects.link(instance)
            xyz=Vector((.48 if i%2 else -.48,0.,.48 if i<2 else -.48))
            instance.matrix_world=Matrix.Translation(xyz) @ Matrix.Rotation(-i*pi/2,4,"Z") @ mat
    sc.render.resolution_x=width
    sc.render.resolution_y=height
    bpy.ops.object.camera_add()
    cam=bpy.context.object
    cam.location=Vector((0,-6,h))
    cam.rotation_euler=Vector((0,1,0)).to_track_quat("-Z","Y").to_euler()
    cam.data.type="ORTHO"
    cam.data.ortho_scale=span
    sc.camera=cam
    sc.render.filepath=str(dest/(name+".png"))
    bpy.ops.render.render(write_still=True)
