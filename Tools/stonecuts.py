"""Prepare two signed relief fields for the carved cliff mesh, in survey order.
CC0 height samples are from the same scans as the diffuse and normal layers.
Generate before packaging if replacing Content/Valley/Limestone.pwv.
"""

from pathlib import Path
import hashlib
import json
import numpy as np
import requests
from PIL import Image
from scipy.ndimage import gaussian_filter

root = Path(__file__).resolve().parents[1]
cache = root / "Saved/SourceData/cliff"
cache.mkdir(parents=True, exist_ok=True)


def field(asset):
    src = json.loads((root / f"Tools/Scans/{asset}.json").read_bytes())
    item = src["Displacement"]["2k"]["png"]
    path = cache / (asset + ".png")
    if not path.exists():
        response = requests.get(
            item["url"], timeout=48, headers={"User-Agent": "Petalwake/1.0 (terrain preparation)"}
        )
        response.raise_for_status()
        if hashlib.md5(response.content).hexdigest() != item["md5"]:
            raise ValueError(item["url"])
        path.write_bytes(response.content)
    if hashlib.md5(path.read_bytes()).hexdigest() != item["md5"]:
        raise ValueError(path)
    a = np.asarray(Image.open(path), dtype="f")
    if a.ndim == 3:
        a = a[:, :, 0]
    if a.shape != (2048, 2048):
        raise ValueError(a.shape)
    # Only the part of the signal resolved by the surface mesh.
    sub = a.reshape(512, 4, 512, 4).mean((1, 3))
    b = gaussian_filter(sub, 3.2, mode="wrap")
    # Suppress broad mounds repeated at the size of a whole tile. Leave
    # horizontal ledges and narrow joints. The world mesh sets the dip.
    b = b - 0.8 * gaussian_filter(sub, 68, mode="wrap")
    b -= b.mean()
    print(asset, a.min(), a.max(), b.std(), flush=True)
    return (np.clip(b / (b.std() * 2.72), -1, 1) * 32767).round().astype("<i2")


if __name__ == "__main__":
    result = np.stack([field(asset) for asset in ("cliff_side", "marble_cliff_01")], axis=2)
    result.tofile(root / "Content/Valley/Limestone.pwv")
