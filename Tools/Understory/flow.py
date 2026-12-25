"""Validate the packed river cross-sections from -SampleWaterline."""

import argparse
import csv
from pathlib import Path
import zlib


def require(condition, message):
    if not condition:
        raise ValueError(message)


def check(folder, sample=False):
    with (folder / "river_edge.csv").open(encoding="utf-8-sig") as handle:
        row, = list(csv.DictReader(handle))
    values = {key: (float(x) if key == "pitch_mm" else int(x)) for key, x in row.items()}
    w, h, interior = (values[key] for key in ("width", "height", "cell"))
    stride = interior + 2
    count = values["tiles"]
    require(w == 4096 and 256 < h <= 4096, "Invalid stream atlas extent")
    require(40 <= interior <= 62 and abs(values["pitch_mm"] * interior - 4000.) < .005,
            "River detail no longer covers a four metre square")
    require(0 < values["pebbles"] < values["stones"] and values["meshes"] >= 11,
            "Expected both wet clasts and surveyed boulders")
    require(values["edges"] > values["stones"] * 3, "Malformed sections")
    require(0 < count <= (w // stride) * ((h - 256) // stride), "Incomplete atlas")
    if not sample:
        return values

    # Decode the actual table the shader reads. The stored bit order is
    # BGRA. A zero blue channel means this square needs no foam.
    import numpy as np
    raw = (folder / "waterline.bgra").read_bytes()
    require(zlib.crc32(raw) == values["crc32"], "Waterline checksum")
    atlas = np.frombuffer(raw, dtype="u1").reshape(h, w, 4)
    table = atlas[:256].reshape(1024, 1024, 4)
    valid = table[:, :, 0] == 255
    require(int(valid.sum()) == count and not table[~valid].any(), "Invalid page index")
    y, x = np.nonzero(valid)
    pos = table[y, x].astype("i4")
    slots = pos[:, 1] * (w // stride) + pos[:, 2]
    require(np.array_equal(np.sort(slots), np.arange(count)), "Overlapping pages")
    offsets = np.column_stack([pos[:, 1] * stride + 256, pos[:, 2] * stride])
    require((offsets + stride <= [h, w]).all(), "A tile extends beyond the texture")
    indices = np.full(valid.shape, -1)
    indices[y, x] = np.arange(count)
    peak = int(atlas[256:, :, 2].max())
    require(peak >= 252, "No rock contacts remain")
    twins = 0
    largest = 0
    for dy, dx in ((0, 1), (1, 0)):
        mask = (y+dy < indices.shape[0]) & (x+dx < indices.shape[1])
        a = np.flatnonzero(mask)
        b = indices[y[a]+dy, x[a]+dx]
        match = b >= 0
        a, b = a[match], b[match]
        twins += len(a)

        # The last interior texel shares a position with the neighbour's
        # gutter. Its own gutter shares the next neighbour texel. At a
        # tie between two stones either normal is valid. Distance still
        # has to agree to the nearest eight-bit unit.
        ii, jj = np.indices((stride, 2) if dx else (2, stride))
        def border(page, shift):
            oy, ox = offsets[page].T
            return atlas[oy[:, None] + ii.ravel() + shift*dy,
                         ox[:, None] + jj.ravel() + shift*dx, 2].astype("i2")
        diff = np.abs(border(a, interior) - border(b, 0))
        largest = max(largest, int(diff.max(initial=0)))
    require(twins > count // 3 and largest <= 1, f"Boundary error {largest} across {twins} pairs")
    values.update(checked_edges=twins, seam_error=largest)
    return values


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("run", type=Path)
    args = parser.parse_args()
    print(check(args.run, sample=True))
