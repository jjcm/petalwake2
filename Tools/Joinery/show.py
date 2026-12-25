"""Matched stills and orbit renders. Use Blender 5.x -b -P show.py -- [options]."""
from math import cos, sin, radians
from pathlib import Path
import argparse
import json
import sys
import bpy
from mathutils import Vector

sys.path.insert(0, str(Path(__file__).resolve().parent))
import bench

p = argparse.ArgumentParser(description=__doc__)
p.add_argument("names", nargs="+")
p.add_argument("--src", type=Path, default=Path("Saved/Review/Joinery"))
p.add_argument("--out", default="Stills")
p.add_argument("--methods", nargs="+", default=["Trellis","Hunyuan"])
p.add_argument("--views", nargs="+", default=["sun","return","detail"])
p.add_argument("--width", type=int, default=1232)
p.add_argument("--samples", type=int, default=20)
p.add_argument("--orbit", type=int, default=0)
p.add_argument("--device", choices=["OPTIX", "METAL", "CPU"], default="CPU")
p.add_argument("--inspect", action="store_true")
p.add_argument("--denoise", action=argparse.BooleanOptionalAction, default=True)
a=p.parse_args(sys.argv[sys.argv.index("--")+1:])
cart_views = dict(
    sun=(-32,15,(0,0,.62),3.32,.66),
    square=(0,0,(0,0,.60),3.3,.66),
    detail=(-12,9,(.40,-.6,.596),1.52,.66),
    underside=(151,-22,(.05,0,.57),3.3,.66),
    high=(32,51,(0,0,.65),3.34,.71),
    clay=(-27,22,(0,0,.6),3.32,.66),
    end=(-85,14,(.02,0,.63),2.8,.79),
    back=(180,13,(0,0,.6),3.3,.66),
    top=(0,88,(0,0,.59),3.3,.66),
    ret=(139,24,(.0,.0,.62),3.3,.66))
door_views = dict(
    sun=(-8,4,(0,0,1.325),2.14,1.35),
    square=(0,0,(0,0,1.325),2.14,1.35),
    detail=(13,8,(.18,-.1,2.115),1.5,.75),
    side=(-58,13,(0,0,1.32),2.14,1.35),
    clay=(16,11,(0,0,1.32),2.14,1.35),
    end=(-82,4,(0,0,1.325),2.14,1.35),
    back=(180,0,(0,0,1.325),2.14,1.35),
    ret=(142,16,(0,0,1.325),2.14,1.35))
for views in [cart_views,door_views]:
    views["return"] = views["ret"]


def face(ob, target):
    ob.rotation_euler=(Vector(target)-ob.location).to_track_quat("-Z","Y").to_euler()


def softbox(at, target, size, watts, color):
    bpy.ops.object.light_add(type="AREA",location=at)
    ob=bpy.context.object
    ob.data.shape="DISK"
    ob.data.energy=watts
    ob.data.size=size
    ob.data.color=color
    face(ob,target)


def diffuse(name, color):
    m=bpy.data.materials.new(name)
    m.use_nodes=True
    bs=m.node_tree.nodes.get("Principled BSDF")
    bs.inputs["Base Color"].default_value=(*color,1)
    bs.inputs["Roughness"].default_value=.82
    return m


def shoot(name, method):
    obs,stats=bench.asset(a.src,method,name,a.inspect)
    dest=a.src/a.out
    dest.mkdir(exist_ok=True,parents=True)
    tag=name+"-"+method
    (dest/(tag+".json")).write_text(json.dumps(stats,indent=2))
    if a.inspect and a.views==["info"]:
        return
    sc=bpy.context.scene
    sc.render.engine="CYCLES"
    sc.cycles.samples=a.samples
    sc.cycles.max_bounces=5
    sc.cycles.diffuse_bounces=2
    sc.cycles.glossy_bounces=2
    sc.cycles.use_denoising=a.denoise
    sc.render.use_persistent_data=True
    sc.render.resolution_percentage=100
    sc.render.image_settings.file_format="PNG"
    sc.render.image_settings.color_mode="RGB"
    sc.render.image_settings.compression=15
    sc.view_settings.view_transform="AgX"
    sc.view_settings.look="AgX - Medium High Contrast"
    if a.device != "CPU":
        pref=bpy.context.preferences.addons["cycles"].preferences
        pref.compute_device_type=a.device
        pref.get_devices()
        assert any(g.type==a.device for g in pref.devices)
        for g in pref.devices:
            g.use=g.type==a.device
        sc.cycles.device="GPU"
    sc.world=bpy.data.worlds.new("Soft skylight")
    sc.world.color=(.315,.364,.43)
    sc.world.use_nodes=True
    bg=sc.world.node_tree.nodes.get("Background")
    bg.inputs[0].default_value=(.62,.715,.87,1)
    bg.inputs[1].default_value=.425
    bpy.ops.mesh.primitive_plane_add(size=200,location=(0,0,-.003))
    plane=bpy.context.object
    plane.data.materials.append(diffuse("Studio",(.325,.359,.369)))
    aim=(0,0,1 if name=="BakersDoor" else .5)
    softbox((-4.6,-3.4,5.45),aim,2.85,1130,(1.,.857,.692))
    softbox((3.6,-2.9,3.8),aim,4.8,310,(.71,.845,1.))
    softbox((1.2,2.7,4.8),aim,2.5,950,(1.,.867,.731))
    bpy.ops.object.camera_add()
    cam=bpy.context.object
    cam.data.type="ORTHO"
    sc.camera=cam
    iscart=name=="FlowerCart"
    presets=cart_views if iscart else door_views
    if name not in ("FlowerCart","BakersDoor"):
        w,d,h = stats["dimensions_m"]
        width=max(1.22*h,1.22*max(w,d),1.1*(w*w+d*d)**.5)
        presets={v:(yaw,elev,(0.,0.,.5*h),width,1.) for v,yaw,elev in [
            ("sun",15,11),("return",156,13),("square",0,0),("side",90,0),("top",0,88),("clay",32,16)
        ]}
    clay=diffuse("Porcelain",(.25,.233,.211))
    def take(suffix,yaw,elev,target,size,aspect):
        path=dest/(tag+"-"+suffix+".png")
        if a.orbit and path.exists(): return
        sc.render.resolution_x=a.width
        sc.render.resolution_y=int(round(a.width*aspect/2))*2
        sc.view_layers[0].material_override=clay if suffix=="clay" else None
        plane.hide_render=elev<0
        cam.data.ortho_scale=size*max(1,aspect)
        t,h=radians(yaw),radians(elev)
        cam.location=Vector(target)+8*Vector((cos(h)*sin(t),-cos(h)*cos(t),sin(h)))
        face(cam,target)
        sc.render.filepath=str(path.resolve())
        bpy.ops.render.render(write_still=True)
    if a.orbit:
        for i in range(a.orbit):
            phase=360*i/a.orbit
            if iscart:
                take(f"{i:04d}",phase-32,17-6*sin(radians(phase)),(0,0,.595),3.42,.78)
            else:
                take(f"{i:04d}",phase-7,8-5*sin(radians(phase)),(0,0,1.32),2.84,1.04)
    else:
        for v in a.views:
            take(v,*presets[v])


for name in a.names:
    for method in a.methods:
        shoot(name,method)
