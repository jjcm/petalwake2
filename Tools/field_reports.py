"""Collect placement, contact and performance evidence after verify.sh.

The individual checks run on their original binary captures during testing.
This pass uses only the standard library. Check that reports are complete
and refer to the same number of frames, then include them with the build.
"""

import csv
from itertools import groupby
import json
import math


def meadow_pressure(folder, tests):
    """Compare actual horizontal travel with emitted petals and lingering trails."""
    report = {}
    for name in ("breezes", "downwash", "windrow", "recut", "harvest"):
        with (folder / name / "flight.csv").open() as stream:
            rows = list(csv.DictReader(stream))
        if len(rows) != tests[name]["samples"]:
            raise ValueError(f"Incomplete wake telemetry in {name}")
        passes = []
        # The last sample drains the render queue.
        for take, samples in groupby(rows[:-1], key=lambda r: r["take"]):
            clip = list(samples)
            previous = None
            last_rush = -math.inf
            below = settled = 0
            for row in clip:
                # The first frame only has the HUD speed, which includes
                # vertical motion. Bound rounding of mm and milliseconds
                # on subsequent horizontal displacements.
                maximum = 3.6 * (float(row["speed"]) + .0005)
                point = float(row["x"]), float(row["y"])
                step = float(row["step_ms"]) - .0005
                if previous is not None and step > 0:
                    distance = math.dist(point, previous) + math.sqrt(2) * .001
                    maximum = min(maximum, distance * 3600 / step)
                previous = point
                now = float(row["t"])
                if maximum >= 100:
                    last_rush = now
                    continue
                below += 1
                if int(row["cut_buds"]) or int(row["lifted"]) or float(row["cut_area"]):
                    raise ValueError(f"Flowers lifted below 100 km/h in {name} take {take}")
                # The previous jet can persist for .492 s. Allow one
                # final segment at the moment its strength falls to zero.
                if now - last_rush > .493 + float(row["step_ms"]) / 1000:
                    settled += 1
                    if int(row["swirls"]):
                        raise ValueError(f"Lingering vortex during slow flight in {name} take {take}")
            peak = max(clip, key=lambda r: float(r["press"]))
            passes.append({
                "samples": len(clip),
                "below_100_kph": below,
                "past_trail_lifetime": settled,
                "peak_pressure": float(peak["press"]),
                "height_at_peak_m": float(peak["agl"]),
                "petals_lifted": sum(int(r["lifted"]) for r in clip),
                "peak_trail_samples": max(int(r["swirls"]) for r in clip),
            })
        if len(passes) != tests[name]["takes"]:
            raise ValueError(f"Incomplete passes in {name}")
        report[name] = passes
    return report


def collect(folder, tests):
    result = {"meadow": meadow_pressure(folder, tests)}

    def require(ok, name):
        if not ok:
            raise ValueError(f"Missing or inconsistent release evidence at {name}")

    def load(name, kind, *, drain=None):
        require(name in tests, name)
        path = folder / name / f"{kind}.json"
        data = json.loads(path.read_text())
        require(bool(data), path)
        if drain is not None:
            # Some probes skip the single drain tick at the end of the movie.
            require(data["samples"] + drain == tests[name]["samples"], path)
        result.setdefault(kind, {})[name] = data
        return data

    coat = json.loads((folder / "Coats.json").read_text())
    require(len(coat) == 7 and max(c["max_sleeve_weight"] for c in coat.values()) < .00001, "coat panels")
    result["coats"] = coat
    portrait = load("hatbow", "portrait")
    require(portrait["images"] == tests["hatbow"]["images"] == 93 and portrait["checked"] == 42
            and portrait["first_resolved_frame"] == 0 and not portrait["unresolved"], "opening close-up")
    applause = load("applause", "applause")
    for clip in ("applause", "quietclaps"):
        require(clip in tests and tests[clip].get("stereo_sample_pairs") == 1600 * tests[clip]["images"], clip)
    require(tests["applause"]["images"] == tests["quietclaps"]["images"] == 306, "glove test frames")
    for name, beats in (("Kit", 5), ("Anja", 6)):
        take = applause[name]
        require(take["claps"] == beats and len(take["contact_to_peak_ms"]) == beats
                and max(take["contact_to_peak_ms"]) <= 40., name)
    trim = json.loads((folder / "Vertical.json").read_text())
    require(trim["rates"] == [30, 60, 120, 240] and trim["trials"] == 264, "vertical input")
    result["vertical"] = {k: trim[k] for k in ("rates", "trials", "tap_spread_m", "max_delta_spread_m")}
    result["vertical"]["tap_100_ms"] = [r for r in trim["runs"]["60"] if r.get("ms") == 100.]
    taps = result["vertical"]["tap_100_ms"]
    require(sorted(r["key"] for r in taps) == ["S"] * 3 + ["W"] * 3, "S and W at three speeds")

    trees = json.loads((folder / "Treetops.json").read_text())
    profiles = trees["runs"]
    require(trees["trials"] == 108 and set(profiles) == {"30", "60", "120", "240"}, "treetop flights")
    for hz, cases in profiles.items():
        require(len(cases) == tests["treetops" + hz]["takes"] == 27, f"canopy cases at {hz} Hz")
    gap = max(r.get("max_gap_from_30hz_m", 0.) for seq in profiles.values() for r in seq)
    require(gap == trees["max_gap_from_30hz_m"] and gap < 1., "flight path variation")
    passes = [r for group in profiles.values() for r in group[:15]]
    turn_rate = max(r["peak_camera_deg_s"] for r in passes)
    tilt_acceleration = max(r["peak_camera_deg_s2"] for r in passes)
    require(len(passes) == 60 and 0 < turn_rate < 60 and 0 < tilt_acceleration < 375, "chase camera")
    result["treetops"] = {
        "peak_camera_deg_s": turn_rate,
        "peak_camera_deg_s2": tilt_acceleration,
        "trials": trees["trials"],
        "max_gap_from_30hz_m": gap,
        "hollow_60hz": profiles["60"][3:6],
        "min_cover_m": min(r["min_cover_m"] for seq in profiles.values() for r in seq),
        "min_lens_m": min(r["min_camera_m"] for seq in profiles.values() for r in seq),
    }

    for rate in (30, 60, 120, 240):
        name = f"maphover{rate}"
        hover = load(name, "hover")
        require(hover["rate_hz"] == rate and hover["launches"] == tests[name]["takes"] == 18, name)
        require(tests[name]["samples"] == 18 * 6 * rate + 1 and hover["seconds_each"] == 5, name)
        require(hover["drift_m"] < .005 and hover["peak_mps"] < .1, name)

    survey = load("understory", "understory")
    require(sum(survey["family"].values()) == survey["total"], "understory")
    require(survey["total"] > 0 and survey["waterline"]["edges"] > 0, "waterline")
    for name in (
        "stonebanks",
        "understoryharbor",
        "understorychalet",
        "understorycrags",
    ):
        require(name in tests, name)
        # Keep a single copy of the census. At the shore the extra check
        # reads back the pixels, so compare the shared geometry fields.
        other = json.loads((folder / name / "understory.json").read_text())
        for key in (
            "family",
            "cordwood",
            "foundations",
            "gardens",
            "riverbank",
            "loose_stones",
        ):
            require(other[key] == survey[key], f"{name}/{key}")
        for key in ("crc32", "stones", "edges", "pitch_mm"):
            require(
                other["waterline"][key] == survey["waterline"][key], f"{name}/{key}"
            )
        if name == "stonebanks":
            result["shoreline"] = other["waterline"]
    require(tests.get("understorytea", {}).get("images") == 6, "tea set")
    pond = load("understorypond", "swimming")
    require(
        pond["frames"] == tests["understorypond"]["samples"] and pond["birds"] == 5,
        "pond",
    )

    if "sidefalls30" in tests:
        extra = load("sidefalls30", "sidefalls", drain=0)
        require(extra["samples"] == 2881 and extra["recoveries"] == 12, "sidefalls30")
        poses = extra["runs"]["sidefalls30"]
        require(not any(poses["skin_contacts"].values()) and not poses["garment_crossings"]
                and not any(poses["accessory_crossings"].values()), "sidefalls30")

    for name in ("fieldweave30", "sidefalls30"):
        if name in tests:
            catch = load(name, "brim")
            require(0 < catch["takes"] <= tests[name]["takes"] and
                    0 < catch["samples"] <= tests[name]["samples"], f"{name}/catch")
            require(catch["glove_vertices"] == 1772 and catch["rim_vertices"] == 4819 and
                    0. <= catch["median_mm"] <= catch["p95_mm"] <= 18. and
                    catch["p95_mm"] <= catch["max_mm"] <= 24., f"{name}/brim")
            require(.604 <= catch["max_time"] < 1.266 and
                    0 < catch["max_frame"] <= tests[name]["samples"], f"{name}/transfer")

    strokes = load("pip", "stroke")
    require(set(strokes) == {"0", "1", "2", "3"}, "pip/recordings")
    for name, row in strokes.items():
        require(not row["pierced"] and row["samples"] > 0, f"pip/contact/{name}")
        require(len(row["gap_mm"]) == len(row["frames"]), f"pip/timing/{name}")
    complete = strokes["0"]
    require(
        len(complete["gap_mm"]) > 32 and max(complete["gap_mm"]) < 20.0, "pip/stroke"
    )
    require(not strokes["3"]["frames"], "pip/interrupt")

    for name in ("steep", "fieldweave30", "settle60", "settle120"):
        fall = load(name, "settling")
        fit = load(name, "outfit", drain=0)
        require(not any(fit["contacts"].values()), name)
        require(
            not fall["violations"] and len(fall["rest"]) == fall["trials"] > 0, name
        )
        require(0 < fall["samples"] <= tests[name]["samples"], name)
        require(
            all(0 < r["frame"] <= tests[name]["samples"] for r in fall["rest"]), name
        )

    for name in (
        "hellos",
        "receipts",
        "applause",
        "private",
        "greetings",
        "listening",
        "pawgame30",
        "pawgame60",
        "pawgame120",
    ):
        rider = name == "listening" or name.startswith("pawgame")
        cast = load(name, "rider_gloves" if rider else "sleeves")
        expected = tests[name]["samples"]
        frames = sum(actor["frames"] for actor in cast.values())
        require(frames == expected if rider else frames > 0, name)
        for actor in cast.values():
            for side in ("Left", "Right"):
                hand = actor[side]
                require(
                    hand["hand_faces"]
                    and hand["body_faces"]
                    and not hand["pierced_frames"],
                    name,
                )
        if rider:
            fit = load(name, "outfit", drain=0)
            require(not any(fit["contacts"].values()), name)
        if name in ("hellos", "receipts"):
            cues = load(name, "neighbours")
            require(len(cues) == (7 if name == "hellos" else 6), name)
            require({c["name"] for c in cast.values()} == set(cues), name)
            require(max(c["sole_drift_mm"] for c in cues.values()) <= 3.0, name)
            if name == "receipts":
                for person, hand in applause.items():
                    require(cues[person]["claps"] == hand["claps"], person + " catch")
        if name.startswith("pawgame"):
            games = load(name, "partners")
            require(set(games) == {str(i) for i in range(7)}, name)
            for game in games.values():
                require(not game["pierced"] and not game["stroke"]["pierced"], name)
                require(len(game["gap_mm"]) == game["contact_frames"], name)
                require(max(game["gap_mm"], default=0.0) <= 3.0, name)
            for take in ("0", "5", "6"):
                game = games[take]
                require(
                    game["contact_frames"] > 0
                    and game["supports"] == 3
                    and game["drift_mm"] <= 1.0,
                    name,
                )

    for rate in (30, 60, 120, 240):
        for scene, kind in (("pawsteps", "footplants"), ("lean", "banking")):
            name = f"{scene}{rate}"
            data = load(name, kind, drain=1)
            require(data["hz"] == rate, name)
        name = f"leap{rate}"
        route = load(name, "leaps")
        require(route["frames"] == tests[name]["samples"] == 185 * rate + 1, name)
        require(route["substeps"] == 16 and route["minimum_ratio"] >= 1, name)
        require([s["direction"] for s in route["leaps"]] == ["on", "off"] * 3 + ["on"], name)
        end = 0
        for step in route["leaps"]:
            require(end < step["from"] < step["to"] <= route["frames"], name)
            require(step["samples"] == (step["to"] - step["from"]) * route["substeps"] + 1, name)
            require(set(step["broom"]) == {"pad", "straw", "shaft"}, name)
            for region in step["broom"].values():
                require(step["from"] <= region["closest_frame"] <= step["to"], name)
                require(region["minimum_ratio"] >= 1 and not region["inside_volume"], name)
            end = step["to"]
        if rate == 240:
            continue
        for scene in ("understorywash", "understoryprints"):
            name = f"{scene}{rate}"
            data = load(name, "contacts", drain=1)
            require(data["rate"] == rate, name)
        name = f"quiet{rate}"
        play = load(name, "playtime", drain=0)
        require(play["hz"] == rate and play["support"] == 3, name)
        name = f"release{rate}"
        hand = load(name, "gloves", drain=0)
        require(not hand["affected"] and not any(hand["incorrect_grasp"]), name)
        require(not load(name, "spar", drain=0)["affected"], name)
    return result
