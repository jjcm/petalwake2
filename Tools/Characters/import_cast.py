"""Build the cast in UE with Tools/build.sh characters. Does not use the network."""
import json
import os
from pathlib import Path

import unreal as u

SRC = Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir())) / "Saved/Review/Atelier/Import"
DEST = "/Game/Ensemble"
L = u.EditorAssetLibrary
A = u.AssetToolsHelpers.get_asset_tools()
E = u.MaterialEditingLibrary
ALL = ("Lark", "Tilda", "Briony", "Anja", "Oren", "Nils", "Rosa", "Kit", "Pip")
GUIDES = json.loads(Path(__file__).with_name("features.json").read_text())
PORTRAIT = (Path(__file__).resolve().parents[1] / "Shaders" / "portrait.ush").read_text()


def set_props(obj, **kw):
    for key, value in kw.items():
        obj.set_editor_property(key, value)
    return obj


def import_one(name, ext, options=None):
    path = SRC / (name + ext)
    assert path.is_file(), path
    address = DEST + "/" + name
    if (not L.does_asset_exist(address) or os.getenv("PETAL_REIMPORT_CAST")
            or (options is not None and os.getenv("PETAL_REIMPORT_RIG"))):
        task = set_props(
            u.AssetImportTask(), filename=str(path), destination_path=DEST, destination_name=name,
            automated=True, save=True, replace_existing=True, replace_existing_settings=True,
        )
        if options:
            set_props(task, options=options, factory=u.FbxFactory())
        A.import_asset_tasks([task])
        u.log(f"Outfit import {name} -> {task.get_editor_property('imported_object_paths')}")
    result = L.load_asset(address)
    assert result, address
    return result


def suit(textures):
    label = "Twill"
    mat = L.load_asset(DEST + "/" + label) if L.does_asset_exist(DEST + "/" + label) else None
    if not mat:
        mat = A.create_asset(label, DEST, u.Material, u.MaterialFactoryNew())
    E.delete_all_material_expressions(mat)
    set_props(mat, used_with_skeletal_mesh=True, two_sided=False)

    def node(cls, x, y, **kw):
        return set_props(E.create_material_expression(mat, getattr(u, "MaterialExpression" + cls), x, y), **kw)

    def plug(part, socket, out=""):
        assert E.connect_material_property(part, out, getattr(u.MaterialProperty, "MP_" + socket)), socket

    def mult(a, b, y, channel="", bias=0.0):
        product = node("Multiply", -450, y, const_b=b)
        assert E.connect_material_expressions(a, channel, product, "A")
        if not bias:
            return product
        shift = node("Add", -235, y, const_b=bias)
        assert E.connect_material_expressions(product, "", shift, "A")
        return shift

    colour, normal, surface = [
        node(
            "TextureSampleParameter2D", -880, y, parameter_name=name, texture=tex,
            sampler_type=getattr(u.MaterialSamplerType, "SAMPLERTYPE_" + sampler),
        )
        for (name, tex), sampler, y in zip(textures.items(), ("COLOR", "NORMAL", "MASKS"), (-422, 0, 407))
    ]
    sources = {
        "Albedo": colour, "Portrait": node("TextureCoordinate", -880, -830, coordinate_index=1),
        "Facing": node("TextureCoordinate", -880, -970, coordinate_index=2),
    }
    for j, label in enumerate(("EyeA", "EyeB", "Shape", "CoverA", "CoverB", "Lip", "Feeling")):
        sources[label] = node("VectorParameter", -1180, 190 * j, parameter_name=label,
                              default_value=u.LinearColor(0., 0., 0., 1.))
    inputs = [set_props(u.CustomInput(), input_name=key) for key in sources]
    surface_tint = node("Custom", -510, -518, code=PORTRAIT, description="Lids and lip line",
                        inputs=inputs, output_type=u.CustomMaterialOutputType.CMOT_FLOAT3)
    for key, source in sources.items():
        assert E.connect_material_expressions(source, "", surface_tint, key), key
    plug(surface_tint, "BASE_COLOR")
    plug(mult(surface_tint, 0.061, -246), "EMISSIVE_COLOR")
    plug(normal, "NORMAL")
    plug(mult(surface, 0.69, 481, "G", 0.222), "ROUGHNESS")
    plug(mult(surface, 0.47, 680, "B"), "METALLIC")
    plug(node("Constant", -412, 265, r=0.29), "SPECULAR")
    E.layout_material_expressions(mat)
    assert L.save_loaded_asset(mat, False)
    return mat


def dress(name, shared):
    opts = set_props(
        u.FbxImportUI(), automated_import_should_detect_type=False,
        mesh_type_to_import=u.FBXImportType.FBXIT_SKELETAL_MESH, import_mesh=True, import_as_skeletal=True,
        import_animations=False, import_materials=False, import_textures=False, create_physics_asset=False,
    )
    set_props(opts.get_editor_property("skeletal_mesh_import_data"),
              convert_scene=True, convert_scene_unit=True, force_front_x_axis=True,
              import_mesh_lods=False, import_morph_targets=False,
              normal_import_method=u.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS_AND_TANGENTS)
    sk = import_one(name, ".fbx", opts)
    assert isinstance(sk, u.SkeletalMesh)
    skeleton = sk.get_editor_property("skeleton")
    assert skeleton, f"Missing bind skeleton for {name}"
    assert L.save_loaded_asset(skeleton, False)
    textures = {}
    for suffix, codec in [("Colour", "DEFAULT"), ("Normal", "NORMALMAP"), ("Surface", "MASKS")]:
        stem = name + "_" + suffix
        ext = ".png" if (SRC / (stem + ".png")).exists() else ".jpg"
        tex = import_one(stem, ext)
        cap = 4096 if name == "Lark" else 2048
        if suffix == "Surface":
            cap = 1024
        if suffix == "Normal" and name != "Lark":
            cap = 1024
        # These nine recurring actors can fill the frame in a single
        # cut. Keep their face and embroidery pages in the package's
        # resident mip tail. Preserve filtered mips for distance views.
        set_props(tex, compression_settings=getattr(u.TextureCompressionSettings, "TC_" + codec),
                  srgb=suffix == "Colour", flip_green_channel=suffix == "Normal",
                  never_stream=suffix == "Colour", max_texture_size=cap)
        assert L.save_loaded_asset(tex, False)
        textures[suffix] = tex
    if not shared:
        shared = suit(textures)
    label = name + "_Cloth"
    address = DEST + "/" + label
    instance = L.load_asset(address) if L.does_asset_exist(address) else None
    if not instance:
        instance = A.create_asset(label, DEST, u.MaterialInstanceConstant, u.MaterialInstanceConstantFactoryNew())
    E.set_material_instance_parent(instance, shared)
    for key, tex in textures.items():
        assert E.set_material_instance_texture_parameter_value(instance, key, tex), key
    guide = GUIDES[name]
    for key, label in [("EyeA", "left"), ("EyeB", "right"), ("Shape", "shape"), ("Lip", "lip"),
                       ("CoverA", "lid"), ("CoverB", "other")]:
        value = guide.get(label, guide["lid"])
        if key.startswith("Cover"):
            value = [((c / 255. + .055) / 1.055) ** 2.4 for c in value]
        assert E.set_material_instance_vector_parameter_value(instance, key, u.LinearColor(*value, 1.)), key
    assert L.save_loaded_asset(instance, False)
    slots = sk.get_editor_property("materials")
    assert len(slots) == 1
    cloth_slot = slots[0].copy()
    cloth_slot.set_editor_property("material_interface", instance)
    set_props(sk, materials=[cloth_slot])
    assert L.save_loaded_asset(sk, False)
    u.log(f"Outfit ready {name} {sk.get_bounds()} {skeleton}")
    return shared


L.make_directory(DEST)
ensemble = None
if L.does_asset_exist(DEST + "/Twill") and not os.getenv("PETAL_REMAKE_TWILL"):
    ensemble = L.load_asset(DEST + "/Twill")
for member in os.environ.get("PETAL_CAST", "").split() or ALL:
    assert member in ALL
    ensemble = dress(member, ensemble)
