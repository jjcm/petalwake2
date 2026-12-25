"""Reduce the bank models for intersection with Petalwake's water level.

Run in Blender after prepare_floor.py. The result is used once at load
time. Its coordinates already have Unreal's handedness, in metres.
"""
import struct
import sys
from pathlib import Path
import zlib

import bpy
import bmesh
import numpy as np

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from prepare_floor import load_geometry, species

WET = ("Gneiss", "Schist", "BrookBed", "FellMoss", "Skerry", "Torrent", "Quartzite",
       "Riven", "Wash", "Driftwood", "Marble", "Gravel")


def simplify(key):
    obj, _, _ = load_geometry(key)
    mesh = obj.data
    while mesh.uv_layers:
        mesh.uv_layers.remove(mesh.uv_layers[0])
    bm = bmesh.new()
    bm.from_mesh(mesh)
    bmesh.ops.remove_doubles(bm, verts=bm.verts[:], dist=.00018)
    bmesh.ops.delete(bm, geom=[v for v in bm.verts if not v.link_faces], context="VERTS")
    bm.to_mesh(mesh)
    bm.free()
    lod = obj.modifiers.new(name="Water section", type="DECIMATE")
    lod.use_collapse_triangulate = True
    lod.ratio = min(1., (2432 if key in ("BrookBed", "Driftwood") else 1344) / len(mesh.polygons))
    bpy.ops.object.modifier_apply(modifier=lod.name)
    mesh.calc_loop_triangles()
    triangles = np.asarray([tuple(t.vertices) for t in mesh.loop_triangles])
    xyz = np.asarray([tuple(v.co) for v in mesh.vertices]) * (1., -1., 1.)
    assert np.isfinite(xyz).all()
    assert np.max(abs(np.ptp(xyz, axis=0) - np.asarray(species[key].size))) < .145, key
    unique, mapped = np.unique(triangles.ravel(), return_inverse=True)
    assert len(unique) < 65535 and len(key) <= 15
    print("Water section", key, len(unique), len(triangles), flush=True)
    return (struct.pack("<16sII", key.encode("ascii"), len(unique), len(triangles) * 3) +
            xyz[unique].astype("<f4").tobytes() + mapped.astype("<u2").tobytes())


if __name__ == "__main__":
    names = [n for n in WET if n in species]
    payload = b"".join(simplify(key) for key in names)
    out = HERE.parents[1] / "Content/Valley/Streams.pwv"
    header = struct.pack("<4sIII", b"WET1", len(names), len(payload), zlib.crc32(payload))
    out.write_bytes(header + payload)
