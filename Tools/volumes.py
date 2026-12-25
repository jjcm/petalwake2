"""Pack four illuminated 256 x 128 x 128 cumulus volumes for the mountain pass.
The same deterministic density and light transport as the high sky are used.
"""

import subprocess
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import numpy as np
from PIL import Image

root = Path(__file__).parent
out = root.parent / "Saved" / "Cumulus"
out.mkdir(exist_ok=True, parents=True)
program = out / "volume"
subprocess.run(
    ["c++", "-std=c++17", "-O3", "-ffast-math", str(root / "CloudModel.cpp"), "-o", str(program)],
    check=True,
)
atlas = np.zeros((4096, 4096, 4), dtype=np.uint8)


def bake(item):
    index, shape = item
    path = out / f"body{index}.raw"
    subprocess.run([str(program), str(shape), str(path), "volume"], check=True)
    data = np.fromfile(path, dtype="u1").reshape(128, 128, 256, 4)
    x = index % 2 * 2048
    y = index // 2 * 2048
    for z, frame in enumerate(data[::-1]):
        i = (z % 8) * 256 + x
        j = (z // 8) * 128 + y
        atlas[j : j + 128, i : i + 256] = frame
    print("Cloud volume", index, shape, flush=True)


with ThreadPoolExecutor(max_workers=2) as workers:
    list(workers.map(bake, enumerate([0, 1, 4, 6])))
Image.fromarray(atlas).save(root / "Scans" / "CloudVolumes.png", compress_level=2)
