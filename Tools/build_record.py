"""Summarize a completed offscreen run and checksum the tested Mac files.

Run after Tools/verify.sh succeeds. Print JSON to stdout so it can be
kept with a build even when the individual captures are no longer needed.
The game records a final sample after each scripted sequence to let the
last capture finish. That sample is included in the sample totals.
"""

import argparse
import csv
import hashlib
import itertools
import json
import math
import plistlib
import re
import subprocess
import wave
from pathlib import Path

import check_arrivals
import check_ridges
import check_dispatch
import check_footsteps
import check_round
from PIL import Image


def checksum(path):
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(4 * 1024**2), b""):
            digest.update(block)
    return digest.hexdigest()


def fingerprint(app):
    subprocess.run(["codesign", "--verify", "--deep", "--strict", app], check=True)
    root = app / "Contents"
    with (root / "Info.plist").open("rb") as f:
        info = plistlib.load(f)
    executable = root / "MacOS" / info["CFBundleExecutable"]
    packs = sorted((root / "UE/Petalwake/Content/Paks").glob("*"))
    files = [executable] + [p for p in packs if p.suffix in (".pak", ".utoc", ".ucas")]
    if {f.suffix for f in files[1:]} != {".pak", ".utoc", ".ucas"}:
        raise ValueError("Game containers are missing")
    credit = root / "UE/Petalwake/Content/Credits/NeDO.txt"
    if checksum(credit) != checksum(Path(__file__).resolve().parents[1] / "Content/Credits/NeDO.txt"):
        raise ValueError("Staged NeDO attribution differs from the project's copy")
    files.append(credit)
    return {
        "bundle": info["CFBundleIdentifier"],
        "macOS": info["LSMinimumSystemVersion"],
        "architectures": subprocess.check_output(["lipo", "-archs", executable], text=True).split(),
        "sha256": {str(f.relative_to(app)): checksum(f) for f in files},
    }


def read_test(folder):
    evidence = dict(line.split("=", 1) for line in (folder / "result.txt").read_text().splitlines())
    log = (folder / "engine.log").read_text()
    frames = int(evidence["frames"])
    if evidence["build"] != "Shipping" or f"Verified {frames} samples" not in log:
        raise ValueError("Missing packaged flight verification at " + folder.name)
    if evidence.get("desktop_input_frames") != "0":
        raise ValueError("Desktop input isolation not confirmed at " + folder.name)
    materials = [v for k, v in evidence.items() if k.startswith("material.")]
    if not materials or set(materials) != {"1"}:
        raise ValueError("Material failure at " + folder.name)
    count = len(list(folder.glob("*.png")))
    measure = re.search(r"(\d+) flight images (\d+) x (\d+)", log)
    if "route" in evidence and count:
        # Continuous simulation triggers a small number of stills at
        # handoffs. The route verifier checks every still it captures.
        if f"Checked pixel coverage in {count} frames" not in log:
            raise ValueError("Route screenshots do not agree with the log")
    elif (not measure and count) or (measure and int(measure[1]) != count):
        raise ValueError("Screenshot count disagrees with log at " + folder.name)
    result = {
        "platform": evidence["platform"],
        "materials": len(materials),
        "desktop_input_frames": int(evidence["desktop_input_frames"]),
        "samples": frames,
        "images": count,
    }
    coverage = re.search(r"Checked pixel coverage in (\d+) frames", log)
    if coverage:
        result["inspected_images"] = int(coverage[1])
        if not 0 < result["inspected_images"] <= count:
            raise ValueError("Inconsistent coverage check at " + folder.name)
    if (folder / "wind.wav").is_file():
        with wave.open(str(folder / "wind.wav"), "rb") as mix:
            if (mix.getnchannels(), mix.getframerate(), mix.getsampwidth()) != (2, 48000, 2):
                raise ValueError("Expected a 48 kHz stereo mix at " + folder.name)
            result["stereo_sample_pairs"] = mix.getnframes()
            if f"Flight mix {mix.getnframes() / 48000:.2f} s" not in log:
                raise ValueError("Missing audio check at " + folder.name)
    if measure:
        result.update(size=[int(measure[2]), int(measure[3])])
    elif count:
        with Image.open(next(folder.glob("route-*.png"))) as shot:
            result.update(size=list(shot.size))
    if "study" in evidence and int(evidence["study"]) != count:
        raise ValueError("Screenshot count disagrees with game at " + folder.name)
    if "deliveries" in evidence:
        result.update(deliveries=int(evidence["deliveries"]))
    if "route" in evidence:
        if evidence["route"] != "1" or evidence.get("arrivals") != "63":
            raise ValueError("Not all parcels reached the boxes")
        result.update(deliveries=6)
    if folder.name == "postflight":
        if evidence.get("arrivals") != "63":
            raise ValueError("Missing a physical mailbox arrival")
        result.update(deliveries=6, pickups=4)
    if (folder / "takes.csv").exists():
        with (folder / "takes.csv").open() as data:
            result["takes"] = sum(1 for _ in csv.DictReader(data))
    return result


def continuous_metrics(folder):
    with (folder / "flight.csv").open() as data:
        rows = list(csv.DictReader(data))
    # Home is the last event of the test. Exclude the instantaneous
    # return from the distance flown and speed calculation.
    complete = next(i for i, r in enumerate(rows) if r["target"] == "6")
    restart = next(i for i, r in enumerate(rows) if i > complete and r["target"] == "0")
    route = rows[: complete + 1]
    if [int(b["target"]) for a, b in itertools.pairwise(route) if a["target"] != b["target"]] != list(
        range(1, 7)
    ):
        raise ValueError("Unexpected delivery order")
    points = [tuple(float(r[j]) for j in "xyz") for r in route]
    return {
        "deliveries_s": [float(b["t"]) for a, b in itertools.pairwise(route) if a["target"] != b["target"]],
        "seconds_to_last_delivery": float(route[-1]["t"]),
        "restart_s": float(rows[restart]["t"]),
        "path_metres": round(sum(math.dist(a, b) for a, b in itertools.pairwise(points)), 2),
        "max_speed_m_s": max(float(r["speed"]) for r in route),
        "min_rider_clearance_m": min(float(r["cover"]) for r in route),
        "min_camera_clearance_m": min(float(r["cam_clear"]) for r in route),
        "max_camera_pitch_step_deg": round(
            max(abs(float(a["cam_pitch"]) - float(b["cam_pitch"])) for a, b in itertools.pairwise(route)), 3
        ),
    }


def verify_release(tests, extended=False):
    """Fail if an interrupted or partial run is passed as the full delivery suite."""
    series = (
        "pacing grasscost ridgecost tarncost watercost smoke sm5 sm6 route brink footwork "
        "highturns labset archlab score ambience endphrase wide compact standard charts-1024 "
        "charts-1920 charts-5120 mapflight impact dust longarm clearview scatter breakers "
        "airlight plain grove downwash windrow clouds gestures wardrobe aretes passage orbit "
        "motion sunpath snowgarden tarn tarnflight mirrors survey visits ambient "
        "petalrange baregrass flowerline steering30 steering60 steering120 steering240 "
        "vertical30 vertical60 vertical120 vertical240 "
        "treetops30 treetops60 treetops120 treetops240 "
        "silk atelier breezes harvest regrowth recut roundlab30 roundlab60 roundlab120 roundlab240 "
        "arrivals30 arrivals60 arrivals120 arrivals240 "
        "strides30 strides60 strides120 strides240 "
        "ridges30 ridges60 ridges120 ridges240 "
        "landingfields30 landingfields120 dispatch-1024 dispatch-1920 dispatch-5120 errands pip postflight "
        "recovery footsteps quietsteps walkabout30 walkabout120 portraits whiskers hearthlab30 hearthlab120 hearthwalk"
    )
    required = set(series.split())
    required.update(f"narrows{hz}" for hz in check_ridges.BETWEEN)
    required.update("launch-" + str(i) for i in range(1, 13))
    rates = range(30, 241, 6) if extended else (30, 48, 60, 90, 120, 144)
    required.update("rhythm" + str(i) for i in rates)
    if extended:
        required.update(("pickup30", "pickup60", "pickup120"))
        required.update(("weavelab30", "weavelab60", "weavelab120", "foothold", "postrun30", "tripod", "fieldweave30"))
    missing = sorted(required - tests.keys())
    if missing:
        raise ValueError("Missing checks " + ", ".join(missing))
    for name, test in tests.items():
        if test["images"] and not test.get("inspected_images"):
            raise ValueError(f"Install Pillow before testing. No image coverage check at {name}")
    for key in ("smoke", "sm5", "sm6", "route", "postflight"):
        if tests[key].get("deliveries") != 6:
            raise ValueError("Incomplete deliveries at " + key)
    for key in ("sm5", "sm6"):
        if tests[key]["platform"] != "METAL_" + key.upper():
            raise ValueError("Unexpected Metal shader path at " + key)


def verify_recovery(recovery, samples):
    """Cross-check the rider, companion and loose broom against the replay."""
    size = recovery["ridge_strikes"] + recovery["directed"]
    pip = recovery["pip"]
    if not size == recovery["returned_hats"] == recovery["walkable_paths"] == pip["landings"]:
        raise ValueError("Unfinished recovery in rockfall")
    if not samples == pip["samples"] == recovery["broom"]["samples"] == recovery["clothing"]["samples"]:
        raise ValueError("Incomplete rockfall probes")
    broom = recovery["broom"]
    if (broom["affected"] or broom["measured"] != samples
            or not size <= broom.get("upper_frames", 0) <= samples
            or broom.get("upper_vertices", 0) < 10000
            or any(set(broom[g]) != {"shaft", "pad", "straw", "saddle"} or any(broom[g].values())
                   for g in ("hem", "silk", "leg", "upper"))):
        raise ValueError("Missing coverage or loose broom crossed rider or clothing in rockfall")
    outfit = recovery["clothing"]
    if (outfit["contact_frames"] or any(outfit["contacts"].values())
            or not all(outfit["joins"].values())):
        raise ValueError("Incomplete fit or clothing cut through rider in rockfall")
    if (set(recovery.get("fabric", {})) != {"short_skirt", "long_skirt", "skirt_self", "tail_tail", "tail_self"}
            or any(recovery["fabric"].values())):
        raise ValueError("Missing fabric check or garment crossing in rockfall")
    gloves, trim = recovery["gloves"], recovery["accessories"]
    if (gloves["samples"] != samples or gloves["affected"] or trim["samples"] != samples
            or any(trim["crossing_frames"].values())):
        raise ValueError("Incomplete or failed accessories or hand contacts in rockfall")
    for part in ("pad", "shaft", "straw", "silk", "hem"):
        if pip[part]["inside_volume"] or pip[part]["minimum_ratio"] < 1:
            raise ValueError("Passenger clearance failure at " + part)


def record(app, folder, full=False, extended=False):
    tests = {d.name: read_test(d) for d in sorted(folder.iterdir()) if (d / "engine.log").is_file()}
    if not tests:
        raise ValueError("No test results")
    if full or extended:
        verify_release(tests, extended)
    report = {
        "application": fingerprint(app),
        "runs": tests,
        "totals": {
            "runs": len(tests),
            "desktop_input_frames": sum(t["desktop_input_frames"] for t in tests.values()),
            "samples": sum(t["samples"] for t in tests.values()),
            "images": sum(t["images"] for t in tests.values()),
            "inspected_images": sum(t.get("inspected_images", 0) for t in tests.values()),
            "stereo_mixes": sum("stereo_sample_pairs" in t for t in tests.values()),
        },
    }
    if all(f"arrivals{hz}" in tests for hz in check_arrivals.RATES):
        report["flight_and_landings"] = check_arrivals.sweep(folder)
    if (all(f"ridges{hz}" in tests for hz in check_ridges.RATES)
            and all(f"narrows{hz}" in tests for hz in check_ridges.BETWEEN)):
        report["ridge_approaches"] = check_ridges.sweep(folder)
    if "rockfall" in tests:
        detail = folder / "rockfall"
        report["ridge_recovery"] = json.loads((detail / "rockfall.json").read_text())["summary"]
        report["ridge_recovery"]["broom"] = json.loads((detail / "spar.json").read_text())
        report["ridge_recovery"]["clothing"] = json.loads((detail / "outfit.json").read_text())
        for part in ("gloves", "accessories", "footing"):
            report["ridge_recovery"][part] = json.loads((detail / (part + ".json")).read_text())
        verify_recovery(report["ridge_recovery"], tests["rockfall"]["samples"])
    if "route" in tests:
        report["continuous_flight"] = continuous_metrics(folder / "route")
    for name in (
        "tripod",
        "postrun30",
        "postflight",
        "recovery",
        "errands",
        "pip",
        "portraits",
        "whiskers",
        "cast",
        "walkabout30",
        "walkabout120",
        "hearthlab30",
        "hearthlab120",
    ):
        if name in tests:
            report[name] = check_round.run(folder / name)
    labs = {name: check_round.run(folder / name) for name in tests if name.startswith("roundlab")}
    if labs:
        if len({lab["landings"] for lab in labs.values()}) != 1:
            raise ValueError("Inconsistent landing results across frame rates")
        report["rounds"] = labs
    for name, test in tests.items():
        if name.startswith("pickup"):
            here = folder / name
            pickup = json.loads((here / "pickup.json").read_text())
            outfit = json.loads((here / "outfit.json").read_text())
            gloves = json.loads((here / "gloves.json").read_text())
            spar = json.loads((here / "spar.json").read_text())
            fittings = json.loads((here / "accessories.json").read_text())
            if (any(d["samples"] != test["samples"] for d in (pickup, outfit, gloves, spar, fittings))
                    or len(pickup["takes"]) != 6 or pickup["hz"] != int(name[6:])
                    or any(x["inside_volume"] for x in pickup["pip"].values())
                    or any(outfit["contacts"].values()) or any(fittings["crossing_frames"].values())
                    or gloves["affected"] or spar["affected"]):
                raise ValueError("Incomplete broom recovery or costume data for " + name)
            report.setdefault("loose_broom", {})[name] = pickup
        if name.startswith("strides"):
            steps = json.loads((folder / name / "strides.json").read_text())
            outfit = json.loads((folder / name / "outfit.json").read_text())
            if (steps["takes"] != 12 or steps["hz"] != int(name[7:]) or
                    steps["samples"] + 1 != test["samples"] or outfit["samples"] != test["samples"] or
                    any(outfit["contacts"].values())):
                raise ValueError("Incomplete stride or wardrobe data for " + name)
            report.setdefault("strides", {})[name] = steps
            if name == "strides60" and (folder / name / "gallop.json").is_file():
                gait = json.loads((folder / name / "gallop.json").read_text())
                if (gait["rate_hz"] != steps["hz"] or gait["take"] != "Gallop" or
                        not 0 < gait["first_frame"] < gait["last_frame"] <= steps["samples"] or
                        gait["last_frame"] - gait["first_frame"] + 1 != gait["samples"] or
                        len(gait["braking"]["events"]) != gait["braking"]["airborne"]):
                    raise ValueError("Incomplete running pose or release data")
                report["running_pose"] = gait
        if name.startswith("weavelab") or name in ("postrun30", "foothold", "fieldweave30"):
            details = json.loads((folder / name / "tailoring.json").read_text())
            if test["samples"] != details["samples"] or any(details["triangle_crossing_frames"].values()):
                raise ValueError("Incomplete garment checks for " + name)
            if name == "postrun30" and (
                not details["route_completed"] or details["impact_samples"]
                or details["delivery_waves"] != 6 or details["wave_samples"] < 100
            ):
                raise ValueError("Incomplete wave inspection on the route")
            report.setdefault("tailoring", {})[name] = details
            layers = folder / name / "accessories.json"
            if extended or layers.exists():
                accessories = json.loads(layers.read_text())
                required = {f"{p}_{q}" for p in ("short", "long", "skirt") for q in ("felt", "straps")}
                if (
                    accessories["samples"] != test["samples"]
                    or set(accessories["crossing_frames"]) != required
                    or any(accessories["crossing_frames"].values()) or accessories["first_contacts"]
                ):
                    raise ValueError("Incomplete hat or strap contact checks for " + name)
                report.setdefault("accessories", {})[name] = accessories
            outfit = folder / name / "outfit.json"
            if extended or outfit.exists():
                fit = json.loads(outfit.read_text())
                if (
                    fit["samples"] != test["samples"]
                    or fit["impact_samples"] != details["impact_samples"]
                    or set(fit["contacts"]) != {"short", "long", "skirt", "straps", "felt"}
                    or any(fit["contacts"].values())
                    or not fit["joins"]["hair_in_lining"]
                    or not fit["joins"]["waistband"]
                ):
                    raise ValueError("Incomplete character contact checks for " + name)
                report.setdefault("outfit", {})[name] = fit
            broom = folder / name / "spar.json"
            if extended or broom.exists():
                spar = json.loads(broom.read_text())
                if (
                    spar["samples"] != test["samples"] or spar["measured"] != test["samples"]
                    or spar["leg_vertices"] < 10000 or spar["affected"] or not spar["seat_join_frames"]
                    or any(set(spar[g]) != {"shaft", "pad", "straw", "saddle"}
                           or any(spar[g].values()) for g in ("hem", "silk", "leg"))
                ):
                    raise ValueError("Missing or failed broom contacts for " + name)
                report.setdefault("broom", {})[name] = spar
            glove = folder / name / "gloves.json"
            if extended or glove.exists():
                hold = json.loads(glove.read_text())
                if (
                    hold["samples"] != test["samples"] or min(hold["closed"]) < 1
                    or hold["glove_vertices"] < 3000 or hold["affected"]
                    or any(hold["penetration_ticks"]) or any(hold["missed_grip"]) or any(hold["incorrect_grasp"])
                    or not -.5 <= hold["min_gap_mm"] <= hold["worst_patch_mm"] <= 4.5
                ):
                    raise ValueError("Incomplete or failed hand contacts for " + name)
                report.setdefault("gloves", {})[name] = hold
            contact = folder / name / "passenger.json"
            if extended or contact.exists():
                measured = json.loads(contact.read_text())
                transition = "jump_off" if name.startswith("fieldweave") else "boarding"
                phases = [measured[p] for p in (transition, "riding", "on_foot_and_departing")]
                if (
                    measured["samples"] != test["samples"]
                    or sum(p["samples"] for p in phases) != measured["tracked_samples"]
                    or any(p["samples"] <= 0 or p["inside_volume"] for p in phases)
                    or measured["pad_drift_mm"] > 1.0
                    or set(measured["broom"]) != {"pad", "shaft", "straw"}
                    or any(q["inside_volume"] or q["minimum_ratio"] < 1 for q in measured["broom"].values())
                ):
                    raise ValueError("Incomplete pillion checks for " + name)
                report.setdefault("passenger", {})[name] = measured
            footing = folder / name / "footing.json"
            if extended or footing.exists():
                floors = json.loads(footing.read_text())
                if not floors["all"]["boot"]["samples"] or not floors["all"]["silk"]["samples"]:
                    raise ValueError("No surface samples for " + name)
                report.setdefault("footing", {})[name] = floors
        if name.startswith(("landingfields", "fieldweave")):
            report.setdefault("approaches", {})[name] = check_round.run(folder / name)
        if name.startswith("dispatch-"):
            test["text_regions"] = check_dispatch.check(folder / name, verbose=False)
    if len({r["outcomes"] for r in report.get("approaches", {}).values()}) > 1:
        raise ValueError("Cross-country landing outcomes changed with frame rate")
    if {"footsteps", "quietsteps"} <= tests.keys():
        report["sound_effects_dbfs"] = check_footsteps.check(folder, verbose=False)
    return report


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("directory", type=Path)
    p.add_argument("--app", type=Path, default=Path("Builds/Mac/Petalwake.app"))
    p.add_argument("--full", action="store_true", help="require the complete set of Mac release checks")
    p.add_argument("--extended", action="store_true", help="require the full release checks and all 36 rates")
    p.add_argument("--complete", action="store_true",
                   help="also require terrain, villagers, recovery and companion probes")
    args = p.parse_args()
    summary = record(args.app, args.directory, args.full, args.extended or args.complete)
    if args.complete:
        import field_reports

        if "running_pose" not in summary:
            raise ValueError("Missing Gallop run for complete release")
        if "ridge_recovery" not in summary:
            raise ValueError("Missing rockfall replay for complete release")
        summary["field_reports"] = field_reports.collect(args.directory, summary["runs"])
    print(json.dumps(summary, indent=2, allow_nan=False))
