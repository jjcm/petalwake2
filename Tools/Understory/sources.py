"""Audit the selected 3D reconstructions outside of Unreal.

Run with --record after replacing art deliberately. A normal run only reads
files. The 4K fields store baked microrelief and visibility from the dense
surface. The GLB carries the lighter textured mesh for Blender and Unreal.
"""

import argparse
import json
import struct
from hashlib import sha256
from pathlib import Path

from fieldbook import all_props
from profiles import build

here = Path(__file__).resolve().parent
archive = here / "Sources"
manifest = archive / "Checksums.json"


def digest(path):
    checksum = sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            checksum.update(block)
    return checksum.hexdigest()


def require(ok, key):
    if not ok:
        raise ValueError(f"Survey and selected source disagree at {key}")


def check(name):
    glb = archive / "Bake" / (name + ".glb")
    light = archive / "Dense" / (name + ".json")
    survey = archive / "Survey" / (name + ".json")
    model, shading, fitted = [
        json.loads(p.read_text()) for p in (glb.with_suffix(".json"), light, survey)
    ]
    require(model["seed"] == shading["seed"], name)
    require(model["triangles"] == shading["triangles"] == fitted["source"], name)
    require(model["source_faces"] == shading["faces"] == fitted["original"], name)
    require(
        shading["rays"] == fitted["rays"] and shading["side"] == fitted["lighting"],
        name,
    )
    require(tuple(fitted["meters"]) == all_props[name].size, name)
    with glb.open("rb") as stream:
        kind, version, size, length, fmt = struct.unpack("<4sIII4s", stream.read(20))
        require(
            (kind, version, size, fmt) == (b"glTF", 2, glb.stat().st_size, b"JSON"),
            name,
        )
        header = json.loads(stream.read(length))
    faces = 0
    for mesh in header["meshes"]:
        for primitive in mesh["primitives"]:
            require(
                primitive.get("mode", 4) == 4
                and "TEXCOORD_0" in primitive["attributes"],
                name,
            )
            faces += header["accessors"][primitive["indices"]]["count"]
    require(len(header["images"]) >= 2 and faces == model["triangles"] * 3, name)
    files = [glb, glb.with_suffix(".json"), light, survey]
    files.extend(here / "Concepts" / (name + suffix) for suffix in (".png", ".txt"))
    for suffix in ("Relief", "Irradiance"):
        path = light.with_name(f"{name}_{suffix}.png")
        with path.open("rb") as f:
            require(f.read(8) == b"\x89PNG\r\n\x1a\n", path)
            f.seek(16)
            require(struct.unpack(">II", f.read(8)) == (shading["side"],) * 2, path)
        files.append(path)
    return files, fitted["faces"]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--record",
        action="store_true",
        help="replace Checksums.json after changing art",
    )
    args = parser.parse_args()
    build(archive / "Survey", check=True)
    record = {}
    triangles = 0
    for key in sorted(all_props):
        files, faces = check(key)
        triangles += faces
        for path in files:
            record[str(path.relative_to(here))] = digest(path)
    if args.record:
        manifest.write_text(json.dumps(record, sort_keys=True, indent=2) + "\n")
    else:
        known = json.loads(manifest.read_text())
        require(known.keys() == record.keys(), "manifest")
        for key in known:
            require(record[key] == known[key], key)
    print(
        f"Checked {len(record)} files for {len(all_props)} assets, {triangles:,} trimmed triangles"
    )


if __name__ == "__main__":
    main()
