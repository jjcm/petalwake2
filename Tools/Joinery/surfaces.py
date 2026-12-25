"""Fetch the Poly Haven CC0 material scans used for the courier stops."""
from hashlib import md5
import json
from pathlib import Path
import requests
from requests.adapters import HTTPAdapter
from urllib3.util.retry import Retry

out = Path(__file__).resolve().parents[1]/"Scans"
session = requests.Session()
session.headers["User-Agent"] = "Petalwake/1.0 (Unreal alpine game, manual asset bake)"
session.mount("https://", HTTPAdapter(max_retries=Retry(total=3,backoff_factor=1,status_forcelist=[429,502,503,504])))

def fetch(url):
    answer = session.get(url,timeout=90)
    answer.raise_for_status()
    return answer.content

for key,slug,extras in [
    ("Hewn","rough_wood",("Rough",)),
    ("Roughcast","worn_mossy_plasterwall",()),
    ("Court","grassy_cobblestone",("Displacement","AO")),
    ("Cobble","mossy_rock",("Displacement",)),
    ("Quarry","mossy_sandstone",()),
    ("Beech","weathered_brown_planks",()),
    ("Loam","dry_ground_rocks",("Displacement",)),
    ("Trampled","grass_path_2",()),
]:
    index = out/(slug+".json")
    if not index.exists():
        index.write_bytes(fetch("https://api.polyhaven.com/files/"+slug))
    files = json.loads(index.read_text())
    for layer in ("Diffuse","nor_dx",*extras):
        meta = files[layer]["2k"]["jpg"]
        path = out/f"{key}{layer}.jpg"
        b = path.read_bytes() if path.exists() else fetch(meta["url"])
        if md5(b).hexdigest()!=meta["md5"]:
            raise ValueError(f"Failed to verify {key} {layer}")
        if not path.exists():
            path.write_bytes(b)
        print(f"{slug}: {path.name} {len(b):,}",flush=True)
