"""Pack the four seamless height profiles, dye and roughness for the game."""

from pathlib import Path
import argparse
import numpy as np
from PIL import Image

# The surface under a patch, in millimetres. Keep these in step with cloth.ush.
physical = [(172.8, 172.8), (208.0, 208.0), (202.0, 202.0), (174.0, 268.0)]


def load(path):
    fields = np.fromfile(path, "<f4")
    n = int(np.sqrt(fields.size // 12))
    if not np.isfinite(fields).all():
        raise ValueError(f"Non-finite data in {path}")
    return fields.reshape(4, n, n, 3)


def encode(data):
    _, n, _, _ = data.shape
    if n != 960:
        raise ValueError("Expected a 960 px period plus 32 px of wrap on each side")
    layers = []
    for sample, (u, v) in zip(data, physical):
        height, tone, rough = sample.transpose(2, 0, 1)
        dx = (np.roll(height, 1, 1) - np.roll(height, -1, 1)) * (0.5 * n / u)
        dy = (np.roll(height, 1, 0) - np.roll(height, -1, 0)) * (0.5 * n / v)
        length = np.sqrt(1.0 + dx * dx + dy * dy)
        normal = np.stack(
            (0.5 + dx / length * 0.5, 0.5 + dy / length * 0.5, tone / tone.mean() * 0.5, rough), axis=2
        )
        if normal[..., 0].std() < 0.025 or normal[..., 2].std() < 0.021:
            raise ValueError("Missing surface structure")
        padded = np.pad(normal, ((32, 32), (32, 32), (0, 0)), mode="wrap")
        layers.append(np.uint8(np.rint(np.clip(padded, 0, 1) * 255)))
    return np.vstack([np.hstack(part) for part in (layers[:2], layers[2:])])


def check(first, second):
    d = abs(load(first) - load(second))
    print(f"Maximum difference between execution paths {d.max():.3g}")
    if d.max() > 1.0e-4 or d.mean() > 1.0e-6:
        raise ValueError("The CPU and CUDA bakes disagree")


def run():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("raw", type=Path)
    parser.add_argument("texture", type=Path)
    parser.add_argument("--compare", nargs=2, type=Path)
    args = parser.parse_args()
    if args.compare:
        check(*args.compare)
    atlas = encode(load(args.raw))
    # The four tile margins must wrap exactly, including all four corners.
    for y in (0, 1024):
        for x in (0, 1024):
            tile = atlas[y : y + 1024, x : x + 1024]
            if not np.array_equal(tile[:64], tile[-64:]) or not np.array_equal(tile[:, :64], tile[:, -64:]):
                raise ValueError("Mismatched atlas border")
    Image.fromarray(atlas).save(args.texture)
    if not np.array_equal(atlas, np.asarray(Image.open(args.texture))):
        raise ValueError("Atlas changed on export")
    print(f"{args.texture} {atlas.shape[:2]} with periodic borders and four channels")


if __name__ == "__main__":
    run()
