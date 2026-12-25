"""Check emitted landscape placements, including the cooked version.

Call with a directory from a -WoodlandProbe camera study. Matrix and
depth data are from the engine. Dimensions are from the reference meshes.
"""
import argparse
import csv
from collections import Counter
import json
import math
from pathlib import Path
import re

if __package__:
    from .fieldbook import species
    from .flow import check as waterline
    from .stage import posts
else:
    from fieldbook import species
    from flow import check as waterline
    from stage import posts


def require(ok, message):
    if not ok:
        raise ValueError(message)


def table(path):
    with path.open(encoding="utf-8-sig") as handle:
        for n, row in enumerate(csv.DictReader(handle), 2):
            kind = row.pop("kind")
            require(kind in species, f"{path.name} row {n}, unknown piece {kind}")
            values = {k: float(v) for k, v in row.items()}
            require(all(math.isfinite(v) for v in values.values()), f"{path.name} row {n} has invalid numbers")
            yield kind, values


def inventory(path):
    if (path / "woodland_load.csv").is_file():
        for name, d in table(path / "woodland_load.csv"):
            yield name, int(d["count"]), tuple(d[k] for k in "xyz"), int(d["maps"])
    else:
        # Development editor builds also print the extents in centimetres.
        text = (path / "engine.log").read_text()
        bounds = re.findall(r"Woodland (\w+) (\d+), bounds X=([.\d]+) Y=([.\d]+) Z=([.\d]+)", text)
        maps = dict(re.findall(r"Forest maps (\w+) (\d+)", text))
        for name, count, x, y, z in bounds:
            yield name, int(count), tuple(float(v) / 50 for v in (x, y, z)), int(maps.get(name, -1))


def inspect(path):
    expected = json.loads(Path(__file__).with_name("Measurements.json").read_text())
    require({m["asset"] for m in expected} == set(species), "Regenerate the mesh profiles")
    for item in expected:
        name = item["asset"]
        require(species[name].size == tuple(item["meters"]), name + " scale mismatch")
        require(item["faces"] > 200 and item["sections"] >= 8, name + " insufficient geometry")
    counts, village, riparian = Counter(), Counter(), Counter()
    anchors = open_floor = 0
    min_contact, max_fraction, min_path = math.inf, 0, math.inf
    for name, d in table(path / "woodland.csv"):
        site = int(d["site"])
        require(-1 <= site < len(posts), "Unknown delivery garden")
        length, width, ht = (s * d["s" + a] for s, a in zip(species[name].size, "xyz"))
        require(min(length, width, ht) > 0, "Reflected instance " + name)
        q2 = sum(d["q" + a] ** 2 for a in "xyzw")
        require(abs(q2 - 1) < .00001, name + " orientation")
        # The printed pose has a scale tolerance of 0.00005.
        require(-.00001 <= d["contact"] <= ht * .712 + .0003, name + " missing or buried footprint")
        require(d["high"] >= .245 * ht - .0003, name + " has no exposed crown")
        require(d["z"] <= d["low"] + .134 * ht + .0001, name + " suspended over terrain")
        min_contact = min(min_contact, d["contact"])
        max_fraction = max(max_fraction, d["contact"] / ht)
        counts[name] += 1
        if name in ("Flag", "Caltha", "Butterbur", "Gravel"):
            require(site == -1 and not d["solid"], f"{name} obstructs flight")
            require(d["water"] > 0. and -.12 <= d["low"] - d["water"] <= .89,
                    f"{name} outside the stream bank")
            riparian[name] += 1
        if site != -1:
            village[site] += 1
        if d["solid"]:
            # The inner approach and delivery interaction remain walkable.
            dist = min(math.hypot(d["x"] - x, d["y"] - y) for x, y, _ in posts)
            clear = dist - .5 * math.hypot(length, width)
            require(clear > 4., f"{name} blocks the approach at site {site}")
            min_path = min(min_path, clear)
            if site == -1:
                require(dist > 16., name + " random scatter inside a courtyard")
            open_floor += 1
        anchors += 1
    require(min(village[i] for i in range(len(posts))) >= 3, f"Incomplete gardens {village}")
    shore, shallow, field = 0, 0, Counter()
    for name, d in table(path / "waterworn.csv"):
        require(d["slope"] >= .6799 and min(d["radius"], d["width"], d["rise"]) > 0, "Invalid stone")
        require(d["seat"] >= 0 and d["burial"] >= .054 * d["rise"] - .00002, "Suspended " + name)
        # Submerged and cliff-recessed stones are intentional. The bank is
        # surveyed before the final horizontal recess of the terrain mesh.
        shallow += int(d["z"] + d["crown"] < d["level"])
        shore += int(d["seat"] > .0)
        counts[name] += 1
        field[name] += 1
    require(sum(field.values()) > 0 and field["Torrent"] and field["Skerry"], "Missing loose stones")
    loaded = {}
    for name, count, bounds, maps in inventory(path):
        require(name not in loaded, "Duplicate mesh family " + name)
        require(max(abs(x - y) for x, y in zip(bounds, species[name].size)) < .003, name + " import scale")
        require(maps in (-1, 4), name + " lost one or more surface maps")
        require(count > 0 and (name == "Sawcut" or count == counts[name]), name + " count mismatch")
        loaded[name] = count
    require(set(loaded) == set(species), f"Missing loaded meshes {set(species)-set(loaded)}")
    require(sum(loaded.values()) == anchors + sum(field.values()) + loaded["Sawcut"], "Unreported instance")
    require(len(riparian) == 4 and min(riparian.values()) > 15, "A riverside population disappeared")
    flow = waterline(path, (path / "waterline.bgra").exists())
    result = dict(total=sum(loaded.values()), family=loaded, cordwood=loaded["Sawcut"],
                  waterline=flow, riverbank=sum(riparian.values()),
                  foundations=anchors, solid_foundations=open_floor, courtyards=sum(village.values()),
                  gardens=[village[i] for i in range(len(posts))], nearest_approach_m=round(min_path, 3),
                  least_contact_mm=round(1000 * min_contact, 2), greatest_burial_fraction=round(max_fraction, 5),
                  loose_stones=sum(field.values()), deeply_seated=shore, below_water=shallow)
    (path / "understory.json").write_text(json.dumps(result, indent=2)+"\n")
    print(f"Verified {result['total']} instances of {len(loaded)} meshes, "
          f"{sum(field.values())} loose stones, {sum(village.values())} courtyard placements and "
          f"{loaded['Sawcut']} stacked logs. Minimum clear approach {min_path:.2f} m.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    inspect(parser.parse_args().directory)
