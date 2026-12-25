"""Build baked PBR meshes in Unreal. Use bash Tools/build.sh joinery.
Set PETAL_PROPS to selected catalogue names or leave it unset to rebuild the set.
"""
import os
from pathlib import Path
import sys
import unreal as u

here = Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir())) / "Tools/Joinery"
sys.path.insert(0, str(here))
sys.path.insert(0, str(here.parent))
from catalogue import items

os.environ["PETAL_MATERIALS"] = "ImportedObjects"
import materials as graph

A = u.AssetToolsHelpers.get_asset_tools()
L = u.EditorAssetLibrary
# -run=pythonscript can skip editor-only subsystem creation. These asset
# queries and reduction functions are stateless and operate on the mesh.
S = u.get_default_object(u.StaticMeshEditorSubsystem)
dest = "/Game/Joinery"
src = here.parents[1] / "Saved/Review/Joinery/Import"
reload_assets = os.environ.get("PETAL_REIMPORT_PROPS", "")
reload_models = os.environ.get("PETAL_REIMPORT_MESHES", "").split()


def properties(obj, **kw):
    for k,v in kw.items():
        obj.set_editor_property(k,v)
    return obj


def acquire(path, name, options=None):
    label = dest + "/" + name
    if not L.does_asset_exist(label) or reload_assets or name in reload_models:
        assert path.is_file(), path
        task=properties(u.AssetImportTask(), filename=str(path), destination_path=dest,
                        destination_name=name, automated=True, save=True,
                        replace_existing=True, replace_existing_settings=True)
        if options:
            properties(task, options=options, factory=u.FbxFactory())
        A.import_asset_tasks([task])
        u.log(f"Joinery import {name} -> {task.get_editor_property('imported_object_paths')}")
    asset=L.load_asset(label)
    assert asset,label
    return asset


def texture(path, label, kind, cap, slot, index, carried=False):
    tex=acquire(path,label)
    # A fly-by can begin on the very first tick of an inspection. Queueing
    # even a forced mip request takes several frames. The six little bundles
    # share a 48 MiB budget including mip tails. Scenery continues to stream.
    params=dict(compression_settings=getattr(u.TextureCompressionSettings, "TC_"+kind), never_stream=carried,
                srgb=kind=="BC7", max_texture_size=cap, flip_green_channel=kind=="NORMALMAP")
    if slot=="Grain":
        params.update(power_of_two_mode=u.TexturePowerOfTwoSetting.STRETCH_TO_POWER_OF_TWO,
                      mip_gen_settings=u.TextureMipGenSettings.TMGS_FROM_TEXTURE_GROUP)
    properties(tex,**params)
    assert L.save_loaded_asset(tex,False)
    sampler={"BC7":"COLOR","MASKS":"MASKS","NORMALMAP":"NORMAL"}[kind]
    graph.inputs[slot]=(graph.node("TextureObject",-1770,-385+index*230,texture=tex,
        sampler_type=getattr(u.MaterialSamplerType,"SAMPLERTYPE_"+sampler)),"")


def finish(name,spec):
    relief=name in {"Cooper","Mullion"}
    graph.mat("Detail_"+name,world_normal=relief)
    cap=2048 if spec.carried or name=="Homestead" else 4096
    normal=(src/(name+"_Relief.png")).is_file()
    for j,(slot,kind,top) in enumerate([("Paint","BC7",cap),("Fittings","MASKS",1024 if spec.carried else 2048),
                                         ("Relief","NORMALMAP",1024 if spec.carried else 2048)]):
        if slot=="Relief" and not normal:
            continue
        asset=name+"_"+slot
        texture(src/(asset+".png"),asset,kind,top,slot,j,spec.carried)
    inputs="UV Elevation Ambient Paint Fittings"
    graph.inputs["Elevation"]=(graph.node("TextureCoordinate",-1090,822,coordinate_index=1),"")
    graph.inputs["Ambient"]=(graph.node("TextureCoordinate",-1090,967,coordinate_index=2),"")
    prefix=f"const bool hasBump={'true' if normal else 'false'};\n"
    if normal:
        graph.custom("return UnpackNormalMap(Texture2DSample(Relief, ReliefSampler, UV)).xyz;",
                     "NORMAL","Relief UV")
    if relief or name=="Homestead":
        graph.vector("GrainStrength",(1.,1.,1.))
        inputs+=" GrainStrength"
    if spec.prop=="BakersDoor":
        graph.vector("HousePaint",(1.,.17,.074))
        if name=="Homestead":
            texture(here/"Resurface/BakersDoor.png","PatinatedOak","BC7",4096,"Grain",3)
            prefix+=graph.code("polish")
            inputs+=" Grain Pos"
        else:
            prefix+="float3 extra=1.;\n"
        prefix+=graph.code("bakery")
        inputs+=" HousePaint V"
    elif relief:
        texture(here/("Resurface/"+name+".png"),name+"_Restored","BC7",4096,"Grain",3)
        if name=="Mullion":
            graph.vector("HousePaint",(1.,.17,.074))
            graph.textures(Glazing="AlpineSky")
            inputs+=" HousePaint V Glazing"
        inputs+=" Grain Pos"
        prefix+=graph.code(name.lower())+graph.code("oils")
    elif name=="Satchel":
        prefix+=graph.code("satchel")
    elif name=="Trundle":
        prefix+=graph.code("cart")
    elif name=="Postbox":
        prefix+=graph.code("postbox")
    else:
        prefix+=f"const bool honey={'true' if name=='HoneyPot' else 'false'};\n"
        prefix+=f"const bool wool={'true' if name=='WoolMittens' else 'false'};\n"
        prefix+=f"const bool crust={'true' if name=='BakeryLoaf' else 'false'};\n"
        prefix+=graph.code("parcel")
    ports=[("Glint",1,"METALLIC"),("Polish",1,"ROUGHNESS"),
           ("Glow",3,"EMISSIVE_COLOR"),("Shade",1,"AMBIENT_OCCLUSION")]
    if relief:
        ports.append(("Carving",3,"NORMAL"))
    graph.custom(graph.code("casting")+prefix,"BASE_COLOR",inputs,outputs=ports)
    graph.constant("SPECULAR",.42)
    graph.save()
    return graph.m


def furniture(name):
    spec=items[name]
    install(name,finish(name,spec))


def install(name,surface,levels=None):
    opts=properties(u.FbxImportUI(),automated_import_should_detect_type=False,
                    mesh_type_to_import=u.FBXImportType.FBXIT_STATIC_MESH,import_mesh=True,import_as_skeletal=False,
                    import_animations=False,import_materials=False,import_textures=False,create_physics_asset=False)
    properties(opts.get_editor_property("static_mesh_import_data"),convert_scene=True,convert_scene_unit=True,
               force_front_x_axis=True,import_mesh_lods=False,auto_generate_collision=False,
               generate_lightmap_u_vs=False,combine_meshes=True,remove_degenerates=True,
               normal_import_method=u.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS_AND_TANGENTS)
    path=dest+"/SM_"+name
    rebuild=(not L.does_asset_exist(path)) or bool(reload_assets) or ("SM_"+name in reload_models)
    mesh=acquire(src/(name+".fbx"),"SM_"+name,opts)
    assert isinstance(mesh,u.StaticMesh)
    assert S.get_num_uv_channels(mesh,0)>=3
    mesh.set_material(0,surface)
    lods=levels or [(1.,1.),(.43,.164),(.136,.065),(.049,.023)]
    if rebuild or S.get_lod_count(mesh)!=len(lods):
        options=properties(u.StaticMeshReductionOptions(), auto_compute_lod_screen_size=False,
            reduction_settings=[properties(u.StaticMeshReductionSettings(),percent_triangles=t,screen_size=r)
                                for t,r in lods])
        assert S.set_lods(mesh,options)==len(lods)
    counts=[S.get_number_verts(mesh,i) for i in range(S.get_lod_count(mesh))]
    assert min(counts)>0 and counts[-1]<counts[0]
    u.log(f"{dest} ready {name} bounds {mesh.get_bounding_box()} vertices {counts}")
    assert L.save_loaded_asset(mesh,False)


if __name__ == "__main__":
    for item in (os.getenv("PETAL_PROPS","").split() or list(items)):
        furniture(item)
