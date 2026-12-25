"""Compare automatic lift before and after impact handling, then try pilot overrides.

For the earlier executable, --prepare previous writes the matching 30 Hz
action script with the legacy brake action. For this build, --prepare choices
writes the 60 Hz physical key study. Launch each with -SimOnly and the
matching -TrialHz. Supply -StudyLeads with zeros for choices to sync wind.
See Docs/Flight.md for the full workflow.
"""

import argparse
import csv
import hashlib
import json
import statistics
from dataclasses import astuple, fields, replace
from pathlib import Path

from check_ridges import REACTIONS
from studies import Shot, studies

# The fifteen full-thrust approaches with the longest time before a strike
# in the 30 Hz test. Index by course, never by how well the recovery worked.
COURSES = (219, 131, 84, 222, 106, 196, 46, 10, 86, 54, 171, 51, 183, 56, 14)
CHOICES = {
    "straight": "0:@B|186:@Q",
    "pull_at_start": "0:@BS|114:@B|186:@Q",
    "pull_after_50_ticks": "0:@B|50:@BS|115:@B|186:@Q",
    "brake_after_55_ticks": "0:@B|55:@Q",
    "brake_and_pull_after_68_ticks": "0:@B|68:@QS|108:@Q",
}


def require(value, message):
    if not value:
        raise ValueError(message)


def plan(kind):
    if kind == "current":
        return studies("ridges30")
    if kind == "previous":
        return [replace(s, inputs="0:B|93:S") for s in studies("ridges30")]
    bank = studies("ridges60")
    return [replace(bank[i], frames=332, inputs=keys) for i in COURSES for keys in CHOICES.values()]


def prepare(kind, out):
    shots = plan(kind)
    out.mkdir(parents=True, exist_ok=True)
    with (out / "takes.csv").open("x", newline="") as stream:
        writer = csv.writer(stream)
        writer.writerow(c.name for c in fields(Shot))
        writer.writerows(astuple(s) for s in shots)
    if kind == "choices":
        print("-StudyLeads=" + ":".join("0" for s in shots))


def read(folder, kind):
    receipt = dict(line.split("=", 1) for line in (folder / "result.txt").read_text().splitlines())
    require(
        receipt["build"] == "Shipping" and receipt["desktop_input_frames"] == "0", "Use offscreen Shipping"
    )
    with (folder / "takes.csv").open() as stream:
        shots = list(csv.DictReader(stream))
    specs = plan(kind)
    require(len(specs) == len(shots), f"Incomplete {kind} study")
    rate = 60 if kind == "choices" else 30
    total, summaries = 0, []
    with (folder / "flight.csv").open() as stream:
        data = csv.DictReader(stream)
        for i, (shot, spec) in enumerate(zip(shots, specs)):
            require(
                all(str(getattr(spec, k)) == v for k, v in shot.items()), f"Different keys or pose {kind} {i}"
            )
            peak, hit, reaction = 0.0, None, None
            prefix = hashlib.sha256()
            for j in range(spec.frames + spec.warmup):
                r = next(data)
                total += 1
                tick = j + 1 if kind == "choices" else total
                require(
                    int(r["take"]) == i
                    and int(r["frame"]) == total
                    and abs(float(r["t"]) - tick / rate) < 0.0006,
                    f"Missing step {kind} {i}",
                )
                if int(r["travel"]) == 0:
                    peak = max(peak, float(r["up"]))
                elif hit is None:
                    require(kind != "previous" and int(r["crashes"]) == 1, f"Unexpected landing {i}")
                    hit, reaction = j + 1, REACTIONS[int(r["arrival"])]
                if j < 50:
                    prefix.update(",".join(r[k] for k in ("x", "y", "z", "yaw", "pitch", "roll")).encode())
            summaries.append({"peak_mps": peak, "hit": hit, "reaction": reaction, "prefix": prefix.digest()})
        require(sum(1 for _ in data) == 1 and int(receipt["frames"]) == total + 1, "Wrong capture length")
    return summaries


def compare(previous, current, choices):
    old = read(previous, "previous")
    now = read(current, "current")
    tests = iter(read(choices, "choices"))
    latest = sorted((i for i, r in enumerate(now) if r["hit"]), key=lambda i: -now[i]["hit"])[: len(COURSES)]
    require(tuple(latest) == COURSES, "Rebuild the list of longest approaches for this version")

    rows = []
    for i in COURSES:
        runs = {key: next(tests) for key in CHOICES}
        first = runs["straight"]
        require(
            first["reaction"] == now[i]["reaction"] and abs(first["hit"] - 2 * now[i]["hit"]) <= 3,
            f"Different 60 Hz strike on course {i}",
        )
        require(
            all(v["prefix"] == first["prefix"] for k, v in runs.items() if k != "pull_at_start"),
            f"Different approach before input on course {i}",
        )
        rows.append(
            {
                "course": i,
                "reaction": first["reaction"],
                "straight_time_s": round(first["hit"] / 60, 3),
                "hit_tick": {k: v["hit"] for k, v in runs.items()},
            }
        )

    def summary(items):
        return {
            "flights": len(items),
            "strikes": sum(r["hit"] is not None for r in items),
            "peak_climb_mps": max(r["peak_mps"] for r in items),
            "median_of_peaks_mps": round(statistics.median(r["peak_mps"] for r in items), 3),
            "above_40_mps": sum(r["peak_mps"] > 40 for r in items),
        }

    return {
        "automatic_30hz": {"previous": summary(old), "current": summary(now)},
        "pilot_60hz": {
            "flights_per_choice": len(COURSES),
            "inputs": CHOICES,
            "strikes": {k: sum(row["hit_tick"][k] is not None for row in rows) for k in CHOICES},
            "trials": rows,
        },
    }


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--prepare", choices=["previous", "choices"])
    mode.add_argument("--compare", nargs=3, type=Path, metavar=("PREVIOUS", "CURRENT", "CHOICES"))
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    if args.prepare:
        prepare(args.prepare, args.output)
    else:
        report = compare(*args.compare)
        args.output.write_text(json.dumps(report, indent=2) + "\n")
        print(report["automatic_30hz"], report["pilot_60hz"]["strikes"])
