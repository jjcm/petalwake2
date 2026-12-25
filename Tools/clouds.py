"""Build the light transport atlas for the high, sunlit cumulus banks."""

import subprocess
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import numpy as np
from PIL import Image

root = Path(__file__).parent
out = root.parent / "Saved" / "Cumulus"
out.mkdir(exist_ok=True, parents=True)
program = out / "bake"
subprocess.run(
    ["c++", "-std=c++17", "-O3", "-ffast-math", str(root / "CloudModel.cpp"), "-o", str(program)],
    check=True,
)
atlas = np.zeros((2048, 2048, 4), dtype=np.uint8)


def bake(i):
    path = out / f"{i}.raw"
    subprocess.run([str(program), str(i), str(path)], check=True)
    x = i % 2 * 1024
    y = i // 2 * 512
    atlas[y : y + 512, x : x + 1024] = np.fromfile(path, dtype=np.uint8).reshape(512, 1024, 4)
    print("Cumulus tile", i, flush=True)


with ThreadPoolExecutor(max_workers=3) as workers:
    list(workers.map(bake, range(8)))
Image.fromarray(atlas).save(root / "Scans" / "Cloudbank.png")
