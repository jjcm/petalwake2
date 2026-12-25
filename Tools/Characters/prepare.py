"""Convert the source GLBs to centimetre FBXs. Run in Blender with -- Name ..."""
import json
import os
from pathlib import Path
import struct
import sys

import bpy

sys.path.insert(0, str(Path(__file__).resolve().parent))
from features import fit  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
DATA = ROOT / "Saved/Review/Atelier"
DEST = Path(os.environ.get("PETAL_ATELIER", DATA)) / "Import"


def unpack(name, glb):
    # Use the original PBR textures byte-for-byte, without Blender's
    # display transform. The normal map's green channel is flipped in UE.
    with glb.open("rb") as f:
        header = f.read(20)
        assert header[:4] == b"glTF"
        data = json.loads(f.read(struct.unpack_from("<I", header, 12)[0]))
        binary = f.tell() + 8
        mat = data["materials"][0]
        pbr = mat["pbrMetallicRoughness"]
        for key, slot in [
            ("Colour", pbr["baseColorTexture"]),
            ("Normal", mat["normalTexture"]),
            ("Surface", pbr["metallicRoughnessTexture"]),
        ]:
            tex = data["images"][data["textures"][slot["index"]]["source"]]
            span = data["bufferViews"][tex["bufferView"]]
            f.seek(binary + span.get("byteOffset", 0))
            ext = {"image/png": ".png", "image/jpeg": ".jpg"}[tex["mimeType"]]
            (DEST / f"{name}_{key}{ext}").write_bytes(f.read(span["byteLength"]))


def prepare(name):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    src = DATA / "Meshy" / name / "rig.glb"
    if not src.is_file():
        src = ROOT / "Tools/Characters/Rigs" / f"{name}.glb"
    unpack(name, src)
    bpy.ops.import_scene.gltf(filepath=str(src), import_pack_images=False)
    scene = bpy.context.scene
    scene.unit_settings.system = "METRIC"
    scene.unit_settings.scale_length = 0.01
    (rig,) = [x for x in scene.objects if x.type == "ARMATURE"]
    # Blender also creates mesh widgets for the armature controls.
    (mesh,) = [x for x in scene.objects if x.type == "MESH" and x.find_armature() == rig]
    rig.name, mesh.name = "Frame", name
    rig.data.pose_position = "REST"
    for bone in rig.data.bones:
        bone.name = bone.name.replace("mixamorig:", "")
    fit(name, mesh, rig)
    from finger_fit import fit_fingers
    fit_fingers(name, mesh, rig)
    from coat_fit import fit_coat
    fit_coat(name, mesh, rig)
    bpy.ops.object.select_all(action="DESELECT")
    for ob in (mesh, rig):
        ob.select_set(True)
    bpy.context.view_layer.objects.active = rig
    # Preserve the bind matrices while applying the unit conversion to
    # the mesh and armature. All root and bone scales should end at one.
    bpy.ops.transform.resize(value=(100.0, 100.0, 100.0))
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    bpy.context.view_layer.update()
    if name == "Lark" and not os.environ.get("PETAL_ORIGINAL_GLOVES"):
        from gloves import apply
        apply(mesh, rig)
    print(name, len(mesh.data.polygons), "faces", mesh.dimensions, rig.scale, mesh.scale)
    for b in rig.data.bones:
        p = rig.matrix_world @ b.head_local
        print("Joint", b.name, *(round(v, 3) for v in p))
    mesh.data.materials.clear()
    mesh.data.materials.append(bpy.data.materials.new("Suit"))
    bpy.ops.export_scene.fbx(
        filepath=str(DEST / f"{name}.fbx"),
        use_selection=True, object_types={"ARMATURE", "MESH"}, axis_forward="-Y", axis_up="Z",
        apply_unit_scale=True, apply_scale_options="FBX_SCALE_UNITS", bake_anim=False,
        add_leaf_bones=False, use_mesh_modifiers=False, mesh_smooth_type="FACE",
        use_tspace=True, use_custom_props=False, path_mode="STRIP",
    )


DEST.mkdir(exist_ok=True, parents=True)
for character in sys.argv[sys.argv.index("--") + 1:]:
    prepare(character)
