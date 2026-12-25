"""Turntable contact checks from the reconstructed meshes and their own PBR maps.
Blender -b --factory-startup --python Tools/Understory/survey.py -- Name ...
"""
from pathlib import Path
import bpy
from mathutils import Matrix, Vector
from math import radians, cos, sin
import sys, os
import numpy as np

HERE = Path(__file__).resolve().parent
ROOT = Path(os.getenv("NURSERY", HERE.parents[1]/"Saved/Review/Understory"))
OUT = ROOT/"Survey"
OUT.mkdir(exist_ok=True, parents=True)


def load(name):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=str(ROOT/"Scans"/(name+".glb")), merge_vertices=True)
    model, = [o for o in bpy.context.scene.objects if o.type == "MESH"]
    bpy.context.view_layer.update()
    points = np.array([tuple(model.matrix_world @ v.co) for v in model.data.vertices])
    origin = Vector((points.max(axis=0)+points.min(axis=0))*.5)
    yaw = radians(-90 if np.ptp(points[:,1])>np.ptp(points[:,0]) else 0)
    model.matrix_world = Matrix.Rotation(yaw,4,'Z') @ Matrix.Translation(-origin) @ model.matrix_world
    bpy.context.view_layer.update()
    return model


def render(name):
    obj=load(name)
    scene=bpy.context.scene
    scene.render.engine="CYCLES"
    scene.cycles.samples=int(os.getenv("SAMPLES",8))
    scene.cycles.max_bounces = 2
    scene.cycles.use_denoising=True
    if os.getenv("OPTIX"):
        pref=bpy.context.preferences.addons["cycles"].preferences
        pref.compute_device_type="OPTIX"
        pref.refresh_devices()
        for dev in pref.devices:
            dev.use=dev.type=="OPTIX"
        scene.cycles.device="GPU"
    scene.render.resolution_x=int(os.getenv("WIDTH",688))
    scene.render.resolution_y=int(scene.render.resolution_x*.804)
    scene.render.resolution_percentage=100
    scene.render.image_settings.file_format='PNG'
    scene.render.use_persistent_data=True
    scene.world=bpy.data.worlds.new("Skylight")
    scene.world.color=(.415,.47,.54)
    def sun(position,color,energy,size):
        bpy.ops.object.light_add(type='SUN', location=position)
        light=bpy.context.object
        light.rotation_euler=(-light.location).to_track_quat('-Z','Y').to_euler()
        light.data.energy=energy
        light.data.color=color
        light.data.angle=radians(size)
    sun((-3,-2,4),(1.,.816,.605),4.3,13.)
    sun((3,5,2),(1.,.931,.833),2.4,21.)
    bpy.ops.object.camera_add()
    camera=bpy.context.object
    scene.camera=camera
    camera.data.type="ORTHO"
    pts = [obj.matrix_world @ v.co for v in obj.data.vertices]
    for i,(az,el) in enumerate([(-7,16),(154,13),(82,29),(-5,77)]):
        x,z=radians(az),radians(el)
        camera.location=Vector((cos(z)*sin(x),-cos(z)*cos(x),sin(z)))*3.7
        camera.rotation_euler=(-camera.location).to_track_quat('-Z','Y').to_euler()
        bpy.context.view_layer.update()
        inv=camera.matrix_world.inverted()
        xy=np.array([tuple(inv @ v)[:2] for v in pts])
        low,high=xy.min(axis=0),xy.max(axis=0)
        camera.location+=camera.matrix_world.to_quaternion()@Vector((*(.5*(high+low)),.0))
        camera.data.ortho_scale=max((high-low)*[1.06,1.32])
        scene.render.filepath=str(OUT/f"{name}-{i}.png")
        bpy.ops.render.render(write_still=True)


if __name__=="__main__":
    for title in sys.argv[sys.argv.index("--")+1:]:
        render(title)
