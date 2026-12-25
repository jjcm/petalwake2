"""Two offline passes on the survey, with CPU and CUDA implementations.

For a local build, use Tools/watershed.py and Tools/foothills.py normally.
For a separate GPU machine, set PETAL_PREPARE=1, process the resulting
float heightfield with Weather.cu, then rebuild with PETAL_GEOLOGY=external.
No GPU tooling is needed to use the generated terrain.
"""

from pathlib import Path
import hashlib
import os
import subprocess

import numpy as np

SRC = Path(__file__).resolve().parent
CACHE = SRC.parents[1] / "Saved" / "Geology"


def weather(z, step):
    if step not in (2, 16) or z.shape != ((2561, 2561) if step == 2 else (1025, 1025)):
        raise ValueError("Unexpected survey dimensions")
    CACHE.mkdir(exist_ok=True, parents=True)
    surface = np.asarray(z, dtype="<f4", order="C")
    name = "Inner" if step == 2 else "Outer"
    origin = CACHE / (name + ".raw")
    key = hashlib.sha256(surface.tobytes()).hexdigest()
    print("Weathering", name, key[:12], flush=True)
    if os.getenv("PETAL_PREPARE"):
        surface.tofile(origin)
        (CACHE / (name + ".sha256")).write_text(key)
        print("Prepared", origin)
        raise SystemExit
    result = CACHE / (name + ".dat")
    if os.getenv("PETAL_GEOLOGY") == "external":
        expected = (CACHE / (name + ".sha256")).read_text().strip()
        if key != expected or not result.exists():
            raise ValueError("The geology bake does not match the current survey")
    else:
        exe = CACHE / "weather"
        subprocess.run(
            [
                os.getenv("CXX", "c++"),
                "-x",
                "c++",
                "-std=c++17",
                "-O3",
                "-pthread",
                str(SRC / "Weather.cu"),
                "-o",
                str(exe),
            ],
            check=True,
        )
        surface.tofile(origin)
        subprocess.run([str(exe), str(origin), str(result), str(step)], check=True)
    with result.open("rb") as f:
        recorded = np.fromfile(f, "<f4", z.size).reshape(z.shape)
        if not np.array_equal(recorded, surface):
            raise ValueError("Bad input signature on " + name)
        data = np.fromfile(f, "<f4").reshape(z.shape + (4,))
    if not np.all(np.isfinite(data)) or data[:, :, 1:].min() < 0 or data[:, :, 1:].max() > 1:
        raise ValueError("Invalid weathering field")
    print(
        "Uplift",
        np.percentile(data[:, :, 0] - surface, [0, 5, 50, 95, 100]).round(1),
        "shadow/sky/drainage",
        data[:, :, 1:].mean(axis=(0, 1), dtype=np.float64).round(3),
    )
    return tuple(data[:, :, i] for i in range(4))
