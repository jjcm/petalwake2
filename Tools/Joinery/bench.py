"""The same rigid alignment, scale and floor are used for Cycles and the game bake.
Blender uses +Z up, -Y toward the viewer and +X toward the rear of the cart.
"""
from pathlib import Path
from math import radians
import json

import bpy
import numpy as np
from mathutils import Matrix
from catalogue import items

# In-plane corrections only, in degrees. No geometry, shader or texture repair.
ANGLES = {
    ("Trellis", "FlowerCart"): -90.,
    ("Hunyuan", "FlowerCart"): 0.,
    ("Trellis", "BakersDoor"): 0.,
    ("Hunyuan", "BakersDoor"): 0.,
}
PHYSICAL = {"FlowerCart": 2.82, "BakersDoor": 2.65}
for item in items.values():
    ANGLES.setdefault((item.source,item.prop),item.yaw)
    PHYSICAL.setdefault(item.prop,item.height)


def verts(obj):
    p = np.zeros(3*len(obj.data.vertices), np.float32)
    obj.data.vertices.foreach_get("co", p)
    mat = np.array(obj.matrix_world)
    return p.reshape(-1, 3) @ mat[:3,:3].T + mat[:3,3]


def inspect(vertices):
    # Find the narrowest horizontal bounding box (wooden sides).
    a = np.radians(np.arange(-90.,90.,.25))
    p = vertices[:,:2]
    ext = []
    for chunk in np.array_split(a,16):
        ext.extend(np.ptp(p@np.array([np.cos(chunk),np.sin(chunk)]),axis=0))
    axis = np.rad2deg(a[np.argmax(np.array(ext)/np.roll(ext, len(ext)//2))])
    print("Long axis", axis, "extent", np.ptp(vertices,axis=0))
    for z, count in ((.23,0),(.72,0),(.72,1)):
        lo = (vertices[:,2]-vertices[:,2].min())/np.ptp(vertices[:,2])
        val = vertices[lo < z if z<.5 else lo>z, count]
        h = np.histogram(val, range=(vertices[:,count].min(),vertices[:,count].max()),bins=37)[0]
        print(" - "+"xy"[count],z,"".join(" .:;|ji708#@"[int(v)] for v in np.round(11*h/h.max())))
    print("Layers", np.histogram(vertices[:,2],bins=16)[0].tolist())


def asset(base, method, name, debug=False):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    src = base/method/(name+".glb")
    bpy.ops.import_scene.gltf(filepath=str(src.resolve()), import_scene_extras=False)
    objects = [o for o in bpy.context.scene.objects if o.type == "MESH"]
    for o in objects:
        m = o.matrix_world.copy()
        o.parent = None
        o.matrix_world = Matrix.Rotation(radians(ANGLES[method,name]),4,'Z') @ m
    bpy.context.view_layer.update()
    p = np.vstack([verts(o) for o in objects])
    if debug:
        inspect(p)
    span = np.ptp(p,axis=0)
    width = name == "FlowerCart" or any(i.prop==name and i.width for i in items.values())
    d = PHYSICAL[name] / span[0 if width else 2]
    org = (p.min(axis=0)+p.max(axis=0))*.5
    org[2] = p[:,2].min()
    for o in objects:
        o.matrix_world = Matrix.Scale(d,4) @ Matrix.Translation(-org) @ o.matrix_world
    bpy.context.view_layer.update()
    tris = sum(len(o.data.loop_triangles) for o in objects)
    maps = {n.image.name: list(n.image.size) for m in bpy.data.materials if m.node_tree
            for n in m.node_tree.nodes if n.type=='TEX_IMAGE' and n.image}
    stats = dict(prop=name, renderer="Cycles", source=method, faces=tris,
                 dimensions_m=(d*span).tolist(), yaw=ANGLES[method,name], textures=maps)
    print(json.dumps(stats),flush=True)
    return objects, stats
