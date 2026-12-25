"""Pack and audit the two orthogonal projections of the small vortex."""

from pathlib import Path
import argparse

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
SIDE = 192
FRAME = 256


def pack(path, output):
    fields = np.fromfile(path, dtype=np.uint8).reshape(64, SIDE, SIDE, 4)
    density = fields[..., ::2]
    light = fields[..., 1::2]
    if np.any(light > density):
        raise ValueError("Light in empty space")
    if np.any(density[:, [0, -1]]) or np.any(density[:, :, [0, -1]]):
        raise ValueError("Clipped projection")
    coverage = density.mean((1, 2))
    difference = np.abs(np.diff(density.astype(np.int16), axis=0)).mean((1, 2))
    if coverage.min() < 5.0 or coverage.max() > 32.0 or difference.max() > 2.8 or difference.min() < 0.016:
        raise ValueError("Empty, frozen or discontinuous gust")
    print(
        f"Mean density {coverage.min():.2f}–{coverage.max():.2f}, largest frame step {difference.max():.3f}"
    )
    # Leave black around each tile even in the lower mips. Store
    # integrated rather than mean light so empty texels interpolate.
    # Invert the last channel. Texture importers that fill the RGB
    # of transparent PNG borders must not alter the first projection.
    if light[..., 1].max() == 255:
        raise ValueError("Reserve opaque padding for the second view")
    fields[..., 3] = 255 - fields[..., 3]
    atlas = Image.new("RGBA", (FRAME * 8, FRAME * 8), (0, 0, 0, 255))
    for i, f in enumerate(fields):
        # All four values are independent, including the last one.
        # Ordinary RGBA interpolation would premultiply the first view
        # by the light in the other one.
        channels = [
            Image.fromarray(a.copy()).resize((240, 240), Image.Resampling.BICUBIC)
            for a in f.transpose(2, 0, 1)
        ]
        atlas.paste(Image.merge("RGBA", channels), (FRAME * (i % 8) + 8, FRAME * (i // 8) + 8))
    atlas.save(output, compress_level=2)
    print(output)


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("source", type=Path)
    p.add_argument("--output", type=Path, default=ROOT / "Tools/Scans/Spindrift.png")
    args = p.parse_args()
    pack(args.source, args.output)
