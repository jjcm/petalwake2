"""Bore a coastal arch and extract a closed rock mass and flight distance field.

The rock, water contact and camera are all in the same half-metre coordinates.
Use --prepare for a separate GPU bake and --resolve to use its result. With
neither option the lighting step compiles as C++ and runs locally on a CPU.
"""

from pathlib import Path
import argparse
import os
import struct
import subprocess

import numpy as np
from PIL import Image
from scipy import ndimage as nd
from skimage.measure import marching_cubes

ROOT = Path(__file__).resolve().parents[2]
VALLEY = ROOT / "Content/Valley"
CACHE = ROOT / "Saved/Geology"
PITCH = 0.5
CENTER = (1110.0, -29.0)
YAW = 5.0
ANGLE = np.deg2rad(YAW)
A, B = float(np.cos(ANGLE)), float(np.sin(ANGLE))
# Array order Z, forward, right. The light solver reads both local and
# world coordinates in metres, with positive altitude above sea level.
LO = (-13.0, -46.0, -86.0)
HI = (85.0, 46.0, 86.0)
SHAPE = tuple(int((hi - lo) / PITCH + 1) for lo, hi in zip(LO, HI))
K, J, I = SHAPE
TIDE = (864, -176, 704, 784)  # pixel corner, pixel count in the littoral atlas
ORIGIN = np.array(LO, dtype="f")
SUN = (np.cos(np.deg2rad(-53.4)), np.sin(np.deg2rad(-53.4)), np.tan(np.deg2rad(24.0)))


def smooth(a, b, x):
    f = np.clip((x - a) / (b - a), 0.0, 1.0)
    return f * f * (3.0 - 2.0 * f)


def union(a, b, radius):
    edge = np.maximum(0.0, radius - np.abs(a - b))
    return np.minimum(a, b) - 0.25 * edge * edge / radius


def intersect(a, b, r):
    return -union(-a, -b, r)


def noise(scales, seed):
    dims = tuple(int(np.ceil(n * PITCH / s)) + 3 for n, s in zip(SHAPE, scales))
    w = np.random.default_rng(seed).normal(0.0, 0.48, dims).astype("f")
    return nd.zoom(w, tuple(n / k for n, k in zip(SHAPE, dims)), order=3)


def outcrop():
    z, v, u = np.ogrid[:K, :J, :I]
    z = z.astype("f") * PITCH + LO[0]
    v = v.astype("f") * PITCH + LO[1]
    u = u.astype("f") * PITCH + LO[2]
    channel = noise((31, 23, 24), 336)
    joint = noise((15, 5.3, 6.7), 747)
    plate = noise((2.5, 9.1, 8.7), 153)
    cone = noise((4.1, 3.4, 2.94), 132)
    # Lower courses flare at the wave-cut platform. A broad, inclined
    # buttress on the east stands above the broken western foot.
    course = (
        z - 0.141 * u + 0.089 * v + 1.57 * np.sin(u * 0.071 + v * 0.061) + 0.93 * channel + 0.47 * plate
    )
    q = course / 5.71 + 0.143 * np.sin(0.239 * course + 0.043 * v)
    phase = q - np.floor(q)
    ledge = (0.46 + 0.813 * smooth(-0.36, 0.57, joint + 0.38 * channel)) * (
        smooth(0.162, 0.713, phase) - phase
    ) + 0.562 * plate
    foot = smooth(16.0, -0.38, z)
    notch = smooth(-0.23, 1.67, z) * smooth(6.13, 2.32, z)
    scale = foot * 3.96 - 1.17 * notch
    w = u + 0.13 * v + 0.087 * z + 2.51 * channel + 0.812 * joint + 0.45 * cone
    s = v - 0.146 * u - 0.049 * z + 2.63 * channel + 1.26 * joint + 0.61 * cone
    broad = smooth(16.0, 48.0, abs(w))
    # Nonparallel faces. Each large fracture has its own bedding and dip.
    abut = 9.612 + 8.83 * broad + 2.51 * np.sin(0.121 * w + 0.41) + 1.881 * np.cos(0.256 * w - 0.117)
    side = abs(s) - abut + 0.149 * (z - 41) - scale
    end0 = -w - 56.3 + 0.36 * z - 0.49 * s - scale
    end1 = w - 68.1 + 0.281 * z + 0.237 * s - scale
    wall = intersect(side, intersect(end0, end1, 4.16), 2.87)
    wall += ledge + 0.349 * cone + 0.19 * joint
    # Cut the crown on the diagonal, then split off several shorter
    # sections on the same bed. No horizontal lid or planar end cap.
    cap = 50.17 + 0.114 * w + 0.257 * s + 2.712 * channel + 1.414 * joint + 0.876 * cone
    cap += 3.71 * smooth(29.0, 43.0, w) + 6.27 * smooth(38.0, 46.0, w)
    cap += 3.17 * smooth(14.0, 25.0, -w) - 10.76 * smooth(27.0, 48.0, -w)
    cap += 2.471 * np.sin(0.083 * w - 0.053 * s) + 1.328 * np.cos(0.185 * w + 0.211 * s)
    cap -= 4.08 * smooth(17.0, 0.14, abs(w + 21.0 - 0.56 * s))
    cap -= 2.46 * smooth(-4.0, -0.23, side)
    solid = intersect(wall, z - cap, 1.416)
    # Free standing island buttresses, slabs and splintered lower skerries.
    # The narrowest four are connected under the tide line.
    for cu, cv, ru, rv, top, tilt, lean in [
        (-51, -12, 15, 11, 28, -0.46, 0.24),
        (-44, 10, 18, 9, 40, 0.39, -0.181),
        (53, 6, 17, 16, 50, 0.24, 0.07),
        (44, 17, 13, 8, 37, -0.13, 0.09),
        (55, -8, 12, 16, 39, -0.25, 0.23),
        (37, -13, 8, 12, 27, -0.51, -0.06),
        (-61, 11, 12, 8, 12, 0.35, 0.31),
        (-43, -22, 14, 6, 8, 0.39, -0.117),
        (69, 11, 7, 7, 9, -0.57, 0.49),
        (42, 26, 10, 6, 17, -0.34, 0.161),
        (-58, -24, 8, 7, 5, 0.378, -0.1),
        (65, 21, 9, 9, 5, 0.061, -0.131),
    ]:
        x = w - cu + lean * z
        y = s - cv + tilt * x * 0.61
        footprint = np.maximum(abs(x) - ru, abs(y) - rv)
        footprint = np.maximum(footprint, 0.747 * abs(x + y) - 0.545 * (ru + rv))
        footprint = np.maximum(footprint, 0.76 * abs(x - y) - 0.581 * (ru + rv))
        skirt = footprint + 0.062 * z - 0.741 * scale + 0.766 * ledge + 0.46 * joint
        block = intersect(skirt, z - top + tilt * x - 0.22 * y - 1.31 * plate, 1.87)
        solid = union(solid, block, 2.414)
    # Sea air has bored through the softer beds on both sides. Opposing
    # joints leave a deliberately asymmetric arch and a short roof shelf.
    throat = u + 0.042 * v - 0.087 * z + 1.483 * channel + 1.116 * joint + 0.412 * cone
    edge = abs(v) * 0.128 + 0.49 * plate
    west = -throat - 25.86 + 0.146 * z - 0.148 * v - edge
    east = throat - 28.57 + 0.069 * z + 0.097 * v - edge
    faultA = z + 0.623 * throat - 42.9 - 0.244 * v
    faultB = z - 0.927 * throat - 45.19 + 0.157 * v
    ceiling = z - 35.187 - 0.121 * throat - 0.043 * v - edge + 1.483 * channel + 0.787 * cone
    hole = intersect(west, east, 1.59)
    hole = intersect(hole, intersect(faultA, faultB, 2.37), 3.73)
    hole = intersect(hole, ceiling, 3.61)
    hole += ledge + 0.417 * cone - 0.42 * notch
    solid = intersect(solid, -hole, 1.77)
    solid = intersect(solid, -z - 8.0, 1.6)
    # The finest level is sampled only in cells near the surface.
    mask = np.nonzero(abs(solid) < 2.96)
    z0, v0, u0 = (i.astype("f") * PITCH + o for i, o in zip(mask, LO))
    rock = np.memmap(VALLEY / "Limestone.pwv", "<i2", "r", shape=(512, 512, 2))

    def cast(x, y, i):
        return nd.map_coordinates(
            rock[:, :, i].astype("f") / 32767.0, [y * 512, x * 512], order=1, mode="grid-wrap"
        )

    cuts = cast(0.081 * u0 + 0.042 * v0 - 0.011 * z0, -0.113 * course[mask], 0)
    slots = cast(0.056 * (u0 - v0) - 0.004 * z0, -0.062 * course[mask] + 0.029 * v0, 1)
    solid[mask] += 0.327 * cuts + 0.59 * slots
    solid += 0.261 * noise((1.43, 1.68, 1.47), 1111)
    solid = nd.gaussian_filter(solid, 0.48)
    # Only retain the mass supported by the primary arch. Tiny inclusions
    # under the surface must not survive the distance transform.
    volume, _ = nd.label(solid < 0)
    connected = 1 + np.argmax(np.bincount(volume.ravel())[1:])
    detached = (volume != 0) & (volume != connected)
    solid[detached] = abs(solid[detached]) + 0.076
    full = nd.binary_fill_holes(solid < 0)
    solid[full & (solid >= 0)] = -0.09
    for dim in range(3):
        if np.min(np.take(solid, [0, -1], axis=dim)) < 0.11:
            raise ValueError(f"Rock touches volume boundary on axis {dim}")
    return solid


def position(zvu):
    z, v, u = zvu.T
    return np.stack([CENTER[0] + A * v - B * u, CENTER[1] + B * v + A * u, z], axis=-1)


def sample(field, indices):
    return nd.map_coordinates(field.astype("f", copy=False), indices.T, order=1, mode="nearest")


def extract(surface):
    # Use the same field for the watertight visual hull, camera, and
    # collision. Reinitialise distances to the *nearest* surface even at
    # corners where several CSG operations overlap.
    xyz, faces, _, _ = marching_cubes(surface, level=0.0, allow_degenerate=False)
    xyz = xyz.copy()
    triangles = faces.astype("<u4", copy=True)
    gradient = np.stack([sample(nd.sobel(surface, axis=j), xyz) for j in range(3)], axis=-1)
    normal = gradient / np.maximum(0.001, np.linalg.norm(gradient, axis=1, keepdims=True))
    cross = np.cross(xyz[faces[:, 1]] - xyz[faces[:, 0]], xyz[faces[:, 2]] - xyz[faces[:, 0]])
    if np.sum(cross * normal[faces[:, 0]]) < 0:
        triangles = triangles[:, ::-1].copy()
    occupied = surface < 0
    # Distance to the opposing centres, corrected by half a cell. For
    # cells sharing a surface edge, improve the zero crossing using the
    # actual subcell offset of the isosurface.
    outside = nd.distance_transform_edt(~occupied).astype("f")
    inside = nd.distance_transform_edt(occupied).astype("f")
    field = (outside - inside) * PITCH + np.where(occupied, 0.5 * PITCH, -0.5 * PITCH).astype("f")
    nearby = abs(field) < 0.485
    norm = np.sqrt(sum((nd.sobel(surface, axis=j)[nearby] / (32.0 * PITCH)) ** 2 for j in range(3)))
    field[nearby] = (
        0.73 * np.clip(surface[nearby] / np.maximum(0.72, norm), -0.616, 0.616) + 0.27 * field[nearby]
    )
    packed = np.clip(np.rint(128.0 + field * 8.0), 1, 255).astype("u1")
    # Keep a coarser roof profile to anticipate the climb when the rider
    # approaches the cap. Overhangs are resolved with the full field.
    highest = K - 1 - np.argmax(occupied[::-1], axis=0)
    lowest = np.argmax(occupied, axis=0)
    occupied2 = occupied.any(axis=0)
    skin = np.stack(
        [np.where(occupied2, highest + 1, 0), np.where(occupied2, lowest - 1, 255)], axis=-1
    ).astype("u1")
    positions = xyz * PITCH + ORIGIN
    d = (sample(packed, xyz) - 128) / 8
    print(
        "Mesh",
        len(xyz),
        "points",
        len(faces),
        "triangles, max mesh-to-field distance",
        round(abs(d).max(), 3),
        flush=True,
    )
    if abs(d).max() > 0.39:
        raise ValueError("Field diverges from the visual surface")
    center = packed[int(-LO[0] / PITCH) + 4, :, I // 2 - 22 : I // 2 + 22]
    if center.min() < 176:
        raise ValueError("Central underpass obstructed")
    return packed, skin, positions, normal.astype("f"), triangles


def prepare():
    print("Carving sea arch", SHAPE, flush=True)
    solid = outcrop()
    packed, skin, p, n, triangles = extract(solid)
    np.savez(CACHE / "Arch.npz", field=packed, skin=skin, p=p, n=n, faces=triangles)
    # The optional GPU process only needs the distances, vertices and
    # local normals, with the extents and pose as a small header.
    with (CACHE / "Arch.raw").open("wb") as f:
        f.write(struct.pack("<4I4i10f", I, J, K, len(p), *TIDE, *LO, PITCH, *CENTER, A, B, *SUN[:2]))
        packed.tofile(f)
        np.concatenate([p, n], axis=1).astype("<f4").tofile(f)


def reflection_atlas(field):
    """Pair adjacent slices for one bilinear fetch per reflected ray step."""
    z, v, u = np.ogrid[:65, :128, :256]
    coords = np.broadcast_arrays(
        (z * 1.2 - 0.6 - LO[0]) / PITCH,
        ((v - 64.0) * 0.825 - LO[1]) / PITCH,
        ((u - 128.0) * 0.75 - LO[2]) / PITCH,
    )
    sdf = nd.map_coordinates(field, coords, order=1, cval=255)
    h, y, x = np.gradient(sdf.astype("f"), 1.2, 0.825, 0.75)
    inv = 1.0 / np.sqrt(x * x + y * y + h * h + 1.0e-4)
    lit = np.clip(
        (0.407 * h + 0.914 * (SUN[0] * (A * y - B * x) + SUN[1] * (A * x + B * y))) * inv, 0.0, 1.0
    )
    sky = np.clip(0.491 + 0.38 * h * inv + 0.19 * lit, 0.0, 1.0)
    tint = np.clip(0.171 + 0.531 * lit + 0.272 * sky, 0.0, 1.0)
    atlas = np.empty((1024, 2048, 4), dtype="u1")
    for k in range(64):
        a = (k // 8) * 128
        b = (k % 8) * 256
        out = atlas[a : a + 128, b : b + 256]
        out[:, :, 0] = sdf[k]
        out[:, :, 1] = sdf[k + 1]
        out[:, :, 2] = np.rint(255 * tint[k])
        out[:, :, 3] = np.rint(255 * sky[k])
    Image.fromarray(atlas).save(ROOT / "Tools/Scans/ArchStone.png")


def resolve(light):
    data = np.load(CACHE / "Arch.npz")
    reflection_atlas(data["field"])
    p, n, triangles = data["p"], data["n"], data["faces"]
    z, v, u = p.T
    box = np.asarray(TIDE).astype("i4")
    with open(light, "rb") as f:
        count, w, h = struct.unpack("<3I", f.read(12))
        assert count == len(p) and w == box[2] and h == box[3]
        lit = np.fromfile(f, dtype="u1", count=count * 2).reshape(count, 2)
        sky = np.fromfile(f, dtype="u1").reshape(h, w, 2)
    verts = position(p).astype("f")
    nz, nv, nu = n.T
    axes = np.stack([A * nv - B * nu, B * nv + A * nu, nz], axis=1)
    normal = np.clip(np.rint((axes + 1) * 127.5), 0, 255).astype("u1")
    shelf = np.sin(0.618 * z - 0.083 * u + 0.06 * v + 0.65 * np.sin(0.084 * u))
    luma = np.clip(0.638 + 0.063 * shelf + 0.17 * np.sin(0.061 * v + 0.13 * u + 0.144 * z), 0.31, 0.863)
    vertex = np.empty((len(p), 20), dtype="u1")
    vertex[:, :12] = verts.astype("<f4").view("u1")
    vertex[:, 12:15] = normal
    vertex[:, 15:17] = lit
    vertex[:, 17] = np.rint(255 * luma)
    vertex[:, 18:] = 0
    with (VALLEY / "Arch.pwv").open("wb") as f:
        f.write(
            struct.pack("<4s5I7f", b"PWR1", I, J, K, len(vertex), len(triangles), *LO, PITCH, *CENTER, YAW)
        )
        data["field"].tofile(f)
        # Inflate the overflight envelope by four metres around the
        # *entire* silhouette including the overhangs. The through path
        # uses the original underside and the fine distance field.
        bounds = data["skin"].copy()
        roof = nd.maximum_filter(bounds[:, :, 0], size=17).astype("f")
        bounds[:, :, 0] = np.rint(nd.gaussian_filter(roof, 1.33))
        bounds.tofile(f)
        vertex.tofile(f)
        triangles.astype("<u4").tofile(f)
    # Pixel centres agree with half-metre littoral cells. Keep the sun
    # and wave contact separate for a moving edge and a fixed shadow.
    field = data["field"][int(-LO[0] / PITCH)]
    y, x = np.ogrid[:h, :w]
    dx = box[0] - CENTER[0] + (x + 0.5) * 0.5
    dy = box[1] - CENTER[1] + (y + 0.5) * 0.5
    sea = nd.map_coordinates(
        field, [(A * dx + B * dy - LO[1]) / PITCH, (A * dy - B * dx - LO[2]) / PITCH], order=1, cval=255.0
    )
    reach = np.maximum(0.0, nd.distance_transform_edt(sea > 128) * 0.5 - 0.25)
    atlas = np.empty((h, w, 4), dtype="u1")
    atlas[:, :, 0] = sky[:, :, 0]
    atlas[:, :, 1] = np.rint(np.clip(reach / 24.0, 0.0, 1.0) * 255)
    atlas[:, :, 2] = np.rint(255 * smooth(3.86, 0.1, reach))
    atlas[:, :, 3] = sky[:, :, 1]
    np.savez_compressed(ROOT / "Tools/Scans/ArchLight.npz", box=box, pixels=atlas)
    print(
        "Vertex exposure",
        np.percentile(lit, [1, 50, 99], axis=0).astype(int).tolist(),
        "water shadow %.0f square metres" % float(sky[:, :, 1].sum() / 1020),
    )
    print("Arch.pwv", (VALLEY / "Arch.pwv").stat().st_size, "bytes")


if __name__ == "__main__":
    cmd = argparse.ArgumentParser(description=__doc__)
    cmd.add_argument("--prepare", action="store_true")
    cmd.add_argument("--resolve", type=Path)
    args = cmd.parse_args()
    CACHE.mkdir(exist_ok=True, parents=True)
    if not args.resolve:
        prepare()
        if args.prepare:
            raise SystemExit
        args.resolve = CACHE / "ArchLight.raw"
        exe = CACHE / "archlight"
        subprocess.run(
            [
                os.getenv("CXX", "c++"),
                "-x",
                "c++",
                "-pthread",
                "-std=c++17",
                "-O3",
                str(Path(__file__).with_name("ArchLight.cu")),
                "-o",
                str(exe),
            ],
            check=True,
        )
        subprocess.run([str(exe), str(CACHE / "Arch.raw"), str(args.resolve)], check=True)
    resolve(args.resolve)
