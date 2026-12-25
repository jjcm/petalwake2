"""Transfer the original glTF materials and calibrated static geometry to Unreal.
Run with Blender in background mode. The engine generates the distance meshes.
"""
from pathlib import Path
from math import cos, radians, sin, sqrt
import json
import struct
import sys
import time

import bpy
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree
import numpy as np

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import bench
from catalogue import items

DEST = HERE.parents[1]/"Saved/Review/Joinery/Import"
DEST.mkdir(exist_ok=True, parents=True)


def maps(name, source, folder=DEST):
    with source.open("rb") as f:
        header=f.read(20)
        assert header[:4]==b"glTF"
        scene=json.loads(f.read(struct.unpack_from("<I",header,12)[0]))
        base=f.tell()+8
        mat,=scene["materials"]
        pbr=mat["pbrMetallicRoughness"]
        for suffix,slot in [("Paint",pbr["baseColorTexture"]), ("Fittings",pbr["metallicRoughnessTexture"]),
                            ("Relief",mat.get("normalTexture"))]:
            if not slot: continue
            image=scene["images"][scene["textures"][slot["index"]]["source"]]
            assert image["mimeType"]=="image/png"
            view=scene["bufferViews"][image["bufferView"]]
            f.seek(base+view.get("byteOffset",0))
            data=f.read(view["byteLength"])
            assert data[:4]==b"\x89PNG"
            (folder/(name+"_"+suffix+".png")).write_bytes(data)


def skylight(obj, length):
    # Trace from actual 3D surfaces. This is invariant to the atlas seams
    # and respects occlusion from the wheel, the sill and the ironwork.
    mesh=obj.data
    pos=[v.co.copy() for v in mesh.vertices]
    geo=BVHTree.FromPolygons(pos,[tuple(p.vertices) for p in mesh.polygons],all_triangles=True)
    def sample(i,n):
        radius=sqrt((i+.5)/n)
        phi=2.3999632297*i
        return radius*cos(phi),radius*sin(phi),sqrt(1.-radius*radius)
    count=32 if length>.9 else 24
    probes=[sample(i,count) for i in range(count)]
    reach=length*.157
    exposure=[]
    for vertex in mesh.vertices:
        normal=vertex.normal
        t=normal.orthogonal().normalized()
        b=normal.cross(t)
        start=vertex.co+normal*(length*.00077)
        total=0.
        for x,y,z in probes:
            along=t*x+b*y+normal*z
            distance=geo.ray_cast(start,along,reach)[3]
            if distance is not None:
                total+=1.-distance/reach
        exposure.append(1.-total/count)
    # A little diffusion along the surface reduces low sample noise.
    edges=np.asarray([tuple(e.vertices) for e in mesh.edges])
    values=np.asarray(exposure)
    idx=np.hstack([edges[:,0],edges[:,1]])
    other=np.hstack([edges[:,1],edges[:,0]])
    denom=np.bincount(idx,minlength=len(values))
    for _ in range(2):
        average=np.bincount(idx,values[other],minlength=len(values))/np.maximum(1,denom)
        values=values*.58+average*.42
    return values


def bake(name):
    spec=items[name]
    t=time.monotonic()
    objs,stats=bench.asset(HERE,spec.source,spec.prop)
    maps(name,HERE/spec.source/(spec.prop+".glb"))
    obj,=objs
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active=obj
    bpy.ops.object.transform_apply(location=True,rotation=True,scale=True)
    # A reconstruction may exceed the requested triangle budget. Preserve
    # the source GLB, but don't ship a 180k triangle stack of envelopes.
    if spec.carried and len(obj.data.polygons)>42000:
        reducer=obj.modifiers.new("Postal scale","DECIMATE")
        reducer.ratio=38400/len(obj.data.polygons)
        reducer.use_collapse_triangulate=True
        bpy.ops.object.modifier_apply(modifier=reducer.name)
        stats["reduced_faces"]=len(obj.data.polygons)
    mesh=obj.data
    assert all(len(p.vertices)==3 for p in mesh.polygons)
    assert len(mesh.uv_layers)==1
    vis=skylight(obj,spec.height)
    vv=np.array([tuple(v.co) for v in mesh.vertices])
    x,y,z=vv.T
    # The front projection uses exactly the calibration from unlit.py.
    # This can be sampled only on outward faces of the oak. Keep depth
    # and ambient visibility in a third channel, independent of colours.
    glm=mesh.uv_layers.new(name="Elevation",do_init=False)
    ambient=mesh.uv_layers.new(name="Exposure",do_init=False)
    idx=np.array([loop.vertex_index for loop in mesh.loops])
    front=np.column_stack((.5+x/2.16, .5+(z-1.325)/2.88)).astype("f")
    occl=np.column_stack((vis,.5-y*.5)).astype("f")
    mesh.uv_layers[1].uv.foreach_set("vector",front[idx].ravel())
    mesh.uv_layers[2].uv.foreach_set("vector",occl[idx].ravel())
    mesh.uv_layers.active_index=0
    mesh.uv_layers[0].active_render=True
    mesh.materials.clear()
    mesh.materials.append(bpy.data.materials.new("Enamel"))
    mesh.name=name
    obj.name=name
    # FBX import with ForceFrontXAxis maps Blender (x,y,z) to (-y,-x,z).
    # The letter slot, the front of a package and the shopfront face -X.
    # Handles point along -X, so the bed of the handcart lies lengthwise.
    scene=bpy.context.scene
    scene.unit_settings.system="METRIC"
    scene.unit_settings.scale_length=.01
    yaw=-90 if spec.prop=="FlowerCart" else 180
    offset=Vector((0,0,-spec.height*.5 if spec.carried else 0))
    profile=Matrix.Identity(4)
    if name=="Satchel":
        # Keep the leather sling, the scarf collider and the parcel
        # pickup/release points in their original local coordinates.
        offset=Vector((0,.217,.068))
        profile=Matrix.Diagonal((.962,.731,1.,1.))
    obj.matrix_world=Matrix.Scale(100.,4) @ Matrix.Translation(offset) @ profile @ Matrix.Rotation(radians(yaw),4,"Z")
    bpy.ops.object.transform_apply(location=True,rotation=True,scale=True)
    bpy.context.view_layer.update()
    bpy.ops.export_scene.fbx(
        filepath=str(DEST/(name+".fbx")),use_selection=True,object_types={"MESH"},axis_forward="-Y",axis_up="Z",
        apply_unit_scale=True,apply_scale_options="FBX_SCALE_UNITS", bake_anim=False, use_mesh_modifiers=False,
        mesh_smooth_type="FACE", use_tspace=True, use_custom_props=False, path_mode="STRIP")
    stats["visibility"]=np.percentile(vis,[0,10,50,90,100]).tolist()
    stats["asset"]=name
    stats["seconds"]=round(time.monotonic()-t,2)
    (DEST/(name+".json")).write_text(json.dumps(stats,indent=2))
    print("Converted",name,stats["dimensions_m"],stats["seconds"],flush=True)


if __name__ == "__main__":
    for label in sys.argv[sys.argv.index("--")+1:]:
        bake(label)
