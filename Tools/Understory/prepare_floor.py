"""Trim isolated fragments, measure a support grid and export metre-scaled UE meshes.

Run with Blender -b --factory-startup --python Tools/Understory/prepare_floor.py -- [names].
No image-space edits. All maps remain aligned to the original reconstruction UVs.
"""
from pathlib import Path
from math import radians
import json
import os
import shutil
import sys

import bmesh
import bpy
import numpy as np
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree

HERE=Path(__file__).resolve().parent
sys.path[:0]=[str(HERE), str(HERE.parent/"Joinery")]
from fieldbook import all_props as species, brood
from prepare import maps

ROOT=Path(os.getenv("PETAL_GROVE_SOURCE", HERE/"Sources")).resolve()
OUT=HERE.parents[1]/"Saved/Review/Understory/Import"
OUT.mkdir(exist_ok=True,parents=True)


def trim(mesh,bed,plume=False):
    bm=bmesh.new()
    bm.from_mesh(mesh)
    # Join only exact same-position seams in the 1 m source cube.
    bmesh.ops.remove_doubles(bm,verts=list(bm.verts),dist=.000002)
    bm.verts.index_update()
    bm.verts.ensure_lookup_table()
    islands=[]
    for v in bm.verts:
        if v.tag:
            continue
        pending=[v]
        v.tag=True
        for i in pending:
            for edge in i.link_edges:
                j=edge.other_vert(i)
                if not j.tag:
                    pending.append(j)
                    j.tag=True
        islands.append(pending)
    islands.sort(key=len,reverse=True)
    core=islands[0]
    main={p.index:i for i,p in enumerate(core)}
    hull=BVHTree.FromPolygons([p.co for p in core],
           [[main[x.index] for x in f.verts] for f in bm.faces if f.verts[0].index in main], all_triangles=True)
    discard=[]
    for island in islands[1:]:
        # The river shingle is naturally a collection of disjoint stones.
        # Sub-voxel fragments above a patch of moss are not connected.
        # Willow blades and florets can form separate islands. Keep
        # their faces but reject tiny fragments left by decimation.
        keep=len(island)>=(4 if plume else 12 if bed else 20)
        if keep and not bed and not plume:
            keep=any(hull.find_nearest(p.co,.0038)[0] is not None for p in island)
        if not keep:
            discard.extend(island)
    bmesh.ops.delete(bm,geom=discard,context="VERTS")
    bm.to_mesh(mesh)
    bm.free()
    mesh.update()
    return len(islands),len(discard)


def grid(mesh,extent):
    # Nine cross sections, five probes across each. Probe the true
    # underside too. A broken log does not meet the ground in a box.
    tree=BVHTree.FromPolygons([v.co for v in mesh.vertices],
        [tuple(f.vertices) for f in mesh.polygons], all_triangles=True)
    w,d,h=extent
    rows=[]
    for i in range(-4,5):
        for j in range(-2,3):
            # FBX import maps Blender +Y to the local -Y of this profile.
            x, y = i*.103*w,-j*.182*d
            low=tree.ray_cast(Vector((x,y,-h)), Vector((0,0,1)))[0]
            high=tree.ray_cast(Vector((x,y,2*h)), Vector((0,0,-1)))[0]
            if low is not None and high is not None:
                rows.append([round(v,5) for v in (x,-y,low.z,high.z)])
    assert len(rows)>=8,rows
    return rows


def load_geometry(name):
    spec=species[name]
    file=ROOT/"Bake"/(name+".glb")
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=str(file),merge_vertices=True)
    obj,=[o for o in bpy.context.scene.objects if o.type=="MESH"]
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active=obj
    def apply():
        bpy.ops.object.transform_apply(location=True,rotation=True,scale=True)
        bpy.context.view_layer.update()
    apply()
    mesh=obj.data
    # A narrow shadow gap isolates three full planks in the sled.
    # The second ski and bindings can also be independent islands.
    separate=name in ("BrookBed","Riven","Splitwood","Bolts","Pinecone","Toboggan","AshSkis","Nook","Redbreast","Edelweiss")
    pieces,loose=trim(mesh,separate,name in ("Willowherb", "WinterRose"))
    if obj.dimensions.y>obj.dimensions.x:
        obj.matrix_world=Matrix.Rotation(radians(-90),4,"Z")
        apply()
    vertices=np.array([tuple(v.co) for v in mesh.vertices])
    if name in brood:
        # Detect the bill end by the centre of the upper head. The
        # reconstruction may choose either direction for its long axis.
        span=np.ptp(vertices,axis=0)
        head=vertices[vertices[:,2]>vertices[:,2].min()+.826*span[2]]
        if head[:,0].mean() < .5*(vertices[:,0].min()+vertices[:,0].max()):
            obj.matrix_world=Matrix.Rotation(radians(180),4,"Z")
            apply()
            vertices=np.array([tuple(v.co) for v in mesh.vertices])
    box=np.ptp(vertices,axis=0)
    center=(vertices.max(0)+vertices.min(0))*.5
    center[2]=vertices[:,2].min()
    obj.matrix_world=Matrix.Diagonal((*tuple(np.asarray(spec.size)/box),1.)) @ Matrix.Translation(-Vector(center))
    apply()
    return obj, pieces, loose


def export(name):
    spec=species[name]
    file=ROOT/"Bake"/(name+".glb")
    meta=json.loads(file.with_suffix(".json").read_text())
    light=json.loads((ROOT/"Dense"/(name+".json")).read_text())
    assert light["triangles"] == meta["triangles"] and light["seed"] == meta["seed"]
    assert light["faces"] == meta["source_faces"]
    maps(name,file,OUT)
    for kind in ("Relief","Irradiance"):
        src=ROOT/"Dense"/(name+"_"+kind+".png")
        shutil.copy2(src,OUT/src.name)
    obj, pieces, loose = load_geometry(name)
    mesh = obj.data
    ground=grid(mesh,spec.size)
    assert len(mesh.uv_layers)==1
    # Object-space coordinates and normal permit truly three-dimensional
    # grain. The reconstruction UVs change islands thousands of times.
    v=np.array([tuple(x.co) for x in mesh.vertices])
    # The regular support rays can hit the canopy but miss the thin
    # stem entirely. Use the base of the actual stem as the first pin.
    # In deep snow this prevents seating a plant on its lowest leaves.
    if name in ("WinterRose","StonePine"):
        x,y,z=v[np.argmin(v[:,2])]
        radius=.021*spec.size[2]
        top=v[np.hypot(v[:,0]-x,v[:,1]-y)<radius,2].max()
        assert len(ground)<45 and top-z>.001
        ground.insert(0,[round(float(a),5) for a in (x,-y,z,top)])
    n=np.array([tuple(x.normal) for x in mesh.vertices])
    keys=np.array([l.vertex_index for l in mesh.loops])
    for key,group in [("Plane",v[:,:2]),("Height",np.c_[v[:,2],n[:,2]]),("Slope",n[:,:2])]:
        layer=mesh.uv_layers.new(name=key,do_init=False)
        layer.uv.foreach_set("vector",group[keys].astype("f").ravel())
    mesh.uv_layers.active_index=0
    mesh.uv_layers[0].active_render=True
    mesh.materials.clear()
    mesh.materials.append(bpy.data.materials.new("Weathered"))
    mesh.name=name
    obj.name=name
    scene=bpy.context.scene
    scene.unit_settings.system="METRIC"
    scene.unit_settings.scale_length=.01
    obj.matrix_world=Matrix.Scale(100.,4) @ Matrix.Rotation(radians(-90),4,"Z")
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    bpy.context.view_layer.update()
    bpy.ops.export_scene.fbx(filepath=str(OUT/(name+".fbx")),use_selection=True,object_types={"MESH"},
        axis_forward="-Y",axis_up="Z",apply_unit_scale=True,apply_scale_options="FBX_SCALE_UNITS",
        bake_anim=False,use_mesh_modifiers=False,mesh_smooth_type="FACE",use_tspace=True,
        use_custom_props=False,path_mode="STRIP")
    record=dict(asset=name,meters=spec.size,faces=len(mesh.polygons),original=meta["source_faces"],
                source=meta["triangles"],islands=pieces,loose_vertices=loose,pins=ground,
                lighting=light["side"],rays=light["rays"],texels=light["used"])
    (OUT/(name+".json")).write_text(json.dumps(record,indent=2)+"\n")
    print("Measured",name,spec.size,"faces",record["faces"],"removed",loose,"anchors",len(ground),flush=True)


if __name__=="__main__":
    for label in sys.argv[sys.argv.index("--")+1:] or list(species):
        export(label)
