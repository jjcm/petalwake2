"""Rebuild the optional working cache from the official national open-data catalogue.
The game ships a small adapted heightfield and material, not this cache.
© swisstopo. See https://www.swisstopo.admin.ch/en/free-geodata-ogd
"""

import concurrent.futures as cf
from pathlib import Path
import hashlib
import json
import time
import requests

ROOT = Path(__file__).resolve().parents[1]
CACHE = ROOT / "Saved/SourceData"
MANIFEST = ROOT / "Tools/Scans/bernese.json"
X0, Y0, X1, Y1 = 2637, 1152, 2658, 1170


def request(url):
    for i in range(5):
        try:
            r = requests.get(url, timeout=45)
            r.raise_for_status()
            return r
        except requests.RequestException:
            if i == 4:
                raise
            time.sleep(2**i)


def catalog(dataset):
    url = f"https://data.geo.admin.ch/api/stac/v1/collections/ch.swisstopo.{dataset}/items?bbox=7.92341,46.51861,8.19341,46.6784&limit=100"
    best = {}
    while url:
        page = request(url).json()
        for f in page["features"]:
            _, year, tile = f["id"].split("_")
            x, y = [int(i) for i in tile.split("-")]
            if not (X0 <= x < X1 and Y0 <= y < Y1):
                continue
            for name, obj in f["assets"].items():
                if obj["gsd"] == 2 and name.endswith(".tif") and year > best.get(tile, {}).get("year", ""):
                    best[tile] = dict(year=year, url=obj["href"], sha256=obj["file:checksum"][4:].lower())
        url = next((p["href"] for p in page["links"] if p["rel"] == "next"), None)
    assert len(best) == (X1 - X0) * (Y1 - Y0), len(best)
    return best


def download(item):
    name, spec = item
    path = CACHE / (name + ".tif")
    if path.exists() and hashlib.sha256(path.read_bytes()).hexdigest() == spec["sha256"]:
        return
    data = request(spec["url"]).content
    assert hashlib.sha256(data).hexdigest() == spec["sha256"], name
    path.write_bytes(data)


if __name__ == "__main__":
    CACHE.mkdir(parents=True, exist_ok=True)
    if not MANIFEST.exists():
        sources = {}
        for data, short in [("swissalti3d", "dem"), ("swissimage-dop10", "ortho")]:
            print("Collecting", data, flush=True)
            for tile, spec in catalog(data).items():
                sources[short + "-" + tile] = spec
        MANIFEST.write_text(
            json.dumps(
                {"source": "© swisstopo", "tiles": sources}, indent=2, ensure_ascii=False, sort_keys=True
            )
            + "\n"
        )
    items = json.loads(MANIFEST.read_text())["tiles"]
    with cf.ThreadPoolExecutor(max_workers=4) as pool:
        for i, _ in enumerate(pool.map(download, items.items())):
            if i % 40 == 0:
                print(i + 1, "of", len(items), flush=True)
    print("Checked", len(items), "sources.")
