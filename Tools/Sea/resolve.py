"""Build the seamless wave atlas and optionally check the CUDA result on CPU."""

import argparse
from pathlib import Path

import numpy as np
from PIL import Image

from spectrum import PATCH, FRAMES, CELLS, BORDER, LENS, CHOP, space, spectrum


def deposit(x, y, fields):
    x = x - 0.5
    y = y - 0.5
    u, v = np.floor(x).astype("int32"), np.floor(y).astype("int32")
    x, y = x - u, y - v
    sums = [np.zeros(CELLS * CELLS) for _ in fields]
    for j in range(4):
        a, b = j % 2, j // 2
        idx = ((v + b) % CELLS * CELLS + (u + a) % CELLS).ravel()
        w = (x if a else 1.0 - x) * (y if b else 1.0 - y)
        for i, f in enumerate(fields):
            sums[i] += np.bincount(idx, weights=(f * w).ravel(), minlength=CELLS**2)
    return [p.reshape(CELLS, CELLS) for p in sums]


def cpu_frame(a, f):
    # Independent scalar transforms here avoid the complex pairing used by
    # the GPU. Both paths scatter the same displaced surface into two grids.
    n = a.shape[0]
    x, y = space(n)
    inv = CHOP / np.maximum(1.0e-5, np.hypot(x, y))
    wave = (a[..., 0] + 1j * a[..., 1]) * np.exp((-2j * np.pi * f / FRAMES) * a[..., 2].astype("float64"))

    def spatial(coeff):
        return np.fft.ifft2(wave * coeff, norm="forward").real.copy()

    height = spatial(1.0)
    u = (np.arange(n)[None, :] / n + spatial(1j * x * inv) / PATCH) * CELLS
    v = (np.arange(n)[:, None] / n + spatial(1j * y * inv) / PATCH) * CELLS
    hx, hy = spatial(1j * x), spatial(1j * y)
    xx = 1.0 + spatial(-x * x * inv)
    yy = 1.0 + spatial(-y * y * inv)
    xy = spatial(-x * y * inv)
    area = xx * yy - xy * xy
    nx, ny, nz = xy * hy - yy * hx, xy * hx - xx * hy, np.maximum(0.052, area)
    sun = 0.545 * nx - 0.733 * ny + 0.407 * nz
    length = np.sqrt(nx * nx + ny * ny + nz * nz)
    nx /= length
    ny /= length
    nz /= length
    sx, sy, sz, mass = deposit(u, v, (nx, ny, 1.0 - area + 0.94 * height, 1.0))
    co = np.clip(sun / length, 0, 1)
    eta = 1.0 / 1.333
    k = eta * co - np.sqrt(1.0 - eta * eta * (1.0 - co * co))
    reach = (LENS + height) / (0.407 * eta - k * nz) * (CELLS / PATCH)
    tx = u + (-0.545 * eta + k * nx) * reach
    ty = v + (0.733 * eta + k * ny) * reach
    (light,) = deposit(tx, ty, [np.maximum(0.0, sun) / 0.407])
    light *= (CELLS / n) ** 2
    m = 1.0 / np.maximum(0.001, mass)
    pixels = np.stack(
        [0.5 + 1.44 * sx * m, 0.5 + 1.44 * sy * m, light / (1.0 + light), 0.357 + 1.23 * sz * m], axis=2
    )
    return np.rint(np.clip(pixels, 0.0, 1.0) * 255.0).astype("uint8")


def atlas(frames):
    f = frames.astype("float32") * (1.0 / 255.0)
    avg = f.mean(axis=(0, 1, 2))
    sigma = f.std(axis=(0, 1, 2))
    print("RGBA averages", np.round(avg, 4), "standard deviations", np.round(sigma, 4))
    if abs(avg[0] - 0.5) > 0.04 or abs(avg[1] - 0.5) > 0.04 or sigma.min() < 0.038:
        raise ValueError("Missing light or wave detail")
    for axis in (0, 1, 2):
        error = np.mean(np.abs(np.roll(f, 1, axis=axis) - f), axis=tuple(i for i in range(4) if i != axis))
        print(
            ("Loop", "Y wrap", "X wrap")[axis],
            "difference at seam / mean",
            round(error[0] / error.mean(), 3),
        )
        if error[0] > error.mean() * 1.24:
            raise ValueError("Discontinuous tile")
    edge = CELLS + 2 * BORDER
    padded = np.pad(frames, ((0, 0), (BORDER, BORDER), (BORDER, BORDER), (0, 0)), mode="wrap")
    tiles = padded.reshape(8, 16, edge, edge, 4).transpose(0, 2, 1, 3, 4).reshape(8 * edge, 16 * edge, 4)
    return Image.fromarray(tiles)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("output", type=Path)
    parser.add_argument("--gpu", type=Path, help="Raw frames from Swell.cu. By default bake on CPU.")
    parser.add_argument("--check", action="store_true", help="Compare one GPU frame against NumPy")
    parser.add_argument("--size", type=int, choices=[512, 1024, 2048], default=2048)
    args = parser.parse_args()
    if args.gpu:
        frames = np.fromfile(args.gpu, dtype="uint8").reshape(FRAMES, CELLS, CELLS, 4)
        if args.check:
            check = cpu_frame(spectrum(args.size), 59)
            err = np.abs(check.astype("int16") - frames[59])
            print("Absolute error in bytes, mean", round(err.mean(), 5), "max", err.max())
            if err.mean() > 0.013 or err.max() > 2:
                raise ValueError("CPU/GPU mismatch")
    else:
        a = spectrum(args.size)
        frames = np.stack([cpu_frame(a, f) for f in range(FRAMES)])
    atlas(frames).save(args.output, compress_level=3)


if __name__ == "__main__":
    main()
