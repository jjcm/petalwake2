"""Pack the in-flight cloud volumes and a small CPU field for sound and wake."""

import argparse
from pathlib import Path

import numpy as np
from PIL import Image
from scipy.ndimage import gaussian_filter

ROOT = Path(__file__).resolve().parents[2]
COUNT = 8
NX, NY, NZ = 256, 128, 128


def filtered(light, rho):
    # Supply a sensible colour just outside the density boundary. Trilinear
    # hardware filtering and texture compression both cross this shoreline.
    thickness = rho.astype("f")
    k = gaussian_filter(thickness, 1.19)
    divisor = np.maximum(0.01, k)
    for c in range(3):
        radiance = light[:, :, :, c]
        glow = gaussian_filter(thickness * radiance, 1.19)
        radiance[:] = np.where(thickness >= 9, radiance, glow / divisor + 0.5).clip(0, 255).astype("u1")


def pack(path, root):
    n = COUNT * NX * NY * NZ * 4
    assert path.stat().st_size == n + 128**3 * 4
    result = np.memmap(path, mode="r", dtype="u1")
    volumes = result[:n].reshape(COUNT, NZ, NY, NX, 4)
    flow = result[n:].reshape(128, 128, 128, 4)
    art = root / "Tools/Scans"
    physics = root / "Content/Valley"
    atlas = np.zeros((4096, 8192, 4), dtype="u1")
    cpu = np.zeros((COUNT, 32, 32, 64), dtype="u1")
    for i, source in enumerate(volumes):
        f = source.copy()
        a = f[:, :, :, 3]
        if any(np.any(edge) for edge in (a[[0, -1]], a[:, [0, -1]], a[:, :, [0, -1]])):
            raise ValueError(f"Clipped cloud {i}")
        if np.mean(a) < 0.58 or np.max(a) < 64:
            raise ValueError(f"Empty cloud {i}")
        cpu[i] = np.rint(a.reshape(32, 4, 32, 4, 64, 4).mean((1, 3, 5))).astype("u1")
        filtered(f, a)
        x = i % 4 * 2048
        y = i // 4 * 2048
        for z, s in enumerate(f):
            u = x + z % 8 * NX
            v = y + z // 8 * NY
            atlas[v : v + NY, u : u + NX] = s
        print(f"Cloud {i} occupies {(a > 10).mean():.1%} of its volume", flush=True)
    art.mkdir(parents=True, exist_ok=True)
    physics.mkdir(parents=True, exist_ok=True)
    Image.fromarray(atlas).save(art / "Summit.png", compress_level=2)
    wind = flow.reshape(8, 16, 128, 128, 4).transpose(0, 2, 1, 3, 4).reshape(1024, 2048, 4)
    Image.fromarray(wind).save(art / "Eddy.png", compress_level=3)
    cpu.tofile(physics / "Skywater.pwv")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("file", type=Path)
    parser.add_argument("--output", type=Path, default=ROOT)
    args = parser.parse_args()
    pack(args.file, args.output)
