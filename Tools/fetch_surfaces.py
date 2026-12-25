"""Get the CC0 cliff and alpine ground scans used in the material graphs."""

from pathlib import Path
import requests
import hashlib
import json

here = Path(__file__).parent / "Scans"
for key, asset in [
    ("Ledge", "cliff_side"),
    ("Fault", "marble_cliff_01"),
    ("Alpine", "rocky_terrain_02"),
    ("Sward", "leafy_grass"),
    ("Gravel", "river_small_rocks"),
    ("Pine", "wood_planks"),
    ("Slate", "roof_slates_02"),
    ("Blocks", "stone_wall_05"),
    ("Powder", "snow_02"),
    ("Bark", "pine_bark"),
]:
    path = here / (asset + ".json")
    if not path.exists():
        r = requests.get(
            "https://api.polyhaven.com/files/" + asset,
            headers={"User-Agent": "Petalwake/1.0 (Unreal)"},
            timeout=35,
        )
        r.raise_for_status()
        path.write_bytes(r.content)
    files = json.loads(path.read_text())
    for layer in ["Diffuse", "nor_dx"]:
        entry = files[layer]["2k"]["jpg"]
        out = here / (key + layer + ".jpg")
        if not out.exists():
            r = requests.get(entry["url"], timeout=45)
            r.raise_for_status()
            assert hashlib.md5(r.content).hexdigest() == entry["md5"]
            out.write_bytes(r.content)
        if hashlib.md5(out.read_bytes()).hexdigest() != entry["md5"]:
            raise ValueError(f"Unexpected checksum for {out}")
        print(asset, layer, out.name)
