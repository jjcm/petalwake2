"""Survey opposite banks, varying approach angle, speed and terrain.

A survey consists of the four blocks of the crossfall30 study, recorded
with -SimOnly -CastProbe -WeaveProbe -FitProbe -SoleProbe -TrialHz=30.
For each block run recovery.py --inspect and settling.py --inspect first.
Pair by exact take definitions, including any change in the input script.
Distances are to the mesh, measured at the final physics pose before
recovery. As in the studio comparison, an arm can rest on its sleeve.
"""

import argparse
import csv
import hashlib
import json
import statistics
from collections import Counter
from pathlib import Path


def load_survey(folder):
    takes, trials, playback = [], {}, []
    for block in range(4):
        source = folder / f"crossfall30-{block}"
        with (source / "takes.csv").open() as stream:
            shots = list(csv.DictReader(stream))
        if len(shots) != 120 or any(
            int(s["frames"]) + int(s["warmup"]) != 240 for s in shots
        ):
            raise ValueError(f"Expected three sets of 40 approaches at {source}")
        for left, right in zip(shots[::2], shots[1::2], strict=True):
            opposite = dict(left, inputs=left["inputs"].replace("A", "D"))
            if opposite != right or opposite == left:
                raise ValueError("Approaches do not have paired steering")
        takes.extend(shots)
        settle = json.loads((source / "settling.json").read_text())
        rise = json.loads((source / "recovery.json").read_text())
        entries = {r["take"]: r for r in rise}
        if (
            len(rise) != len(entries)
            or len(entries) != len(settle["rest"])
            or settle["hz"] != 30
            or len(entries) != settle["trials"]
        ):
            raise ValueError(f"Inconsistent number of recoveries at {source}")
        # Do not infer a crash from the presence of a recovery report.
        # Require the game to enter the fall in its separate flight trace.
        fall, standing = set(), set()
        with (source / "flight.csv").open() as stream:
            for n, row in enumerate(csv.DictReader(stream)):
                index = int(row["take"])
                if n < 28800 and index != n // 240:
                    raise ValueError("Missing frame in a landing approach")
                if row["travel"] == "3":
                    fall.add(index)
                if row["travel"] == "5" and index in fall:
                    standing.add(index)
        if n != 28800 or entries.keys() != fall or standing != fall:
            raise ValueError(f"Unfinished landing or missing contact data at {source}")
        for r in settle["rest"]:
            k = r["take"]
            j = entries[k]
            gaps = [
                round(min(h, s), 1)
                for h, s in zip(r["hands_mm"], r["sleeves_mm"], strict=True)
            ]
            if (
                len(gaps) != 2
                or len(r["boots_mm"]) != 2
                or j["frame"] != r["frame"] + 1
            ):
                raise ValueError("Pose is not the last frame of the fall")
            trials[120 * block + k] = {
                "arms_mm": gaps,
                "boots_mm": r["boots_mm"],
                "entry": j["entry"],
                "roll_s": j["roll_s"],
                "support_gap_s": j["unloaded_after_catch_s"],
                "hat_bounces": j["hat_bounces"],
                "hat_rest_s": j["hat_rest_s"],
                "stood": j["finished"],
                "hat_returned": j["hat_returned"],
            }
        playback.append(settle["violations"])
    return takes, trials, playback


def summarise(trials):
    arms = [v for m in trials.values() for v in m["arms_mm"]]
    boots = [v for m in trials.values() for v in m["boots_mm"]]
    peaks = {k: max(m["boots_mm"] + m["arms_mm"]) for k, m in trials.items()}
    gaps = arms + boots
    return {
        "falls": len(trials),
        "tips": len(gaps),
        "middle_mm": round(statistics.median(gaps), 2),
        "p95_mm": round(statistics.quantiles(gaps, n=100, method="inclusive")[94], 2),
        "max_arm_mm": max(arms),
        "max_boot_mm": max(boots),
        "deepest_mm": min(gaps),
        "worst_index": max(peaks, key=peaks.get),
        "over_110_mm": [k for k, v in peaks.items() if v > 110],
        "median_roll_s": statistics.median(m["roll_s"] for m in trials.values()),
        "peak_roll_s": max(m["roll_s"] for m in trials.values()),
        "rise_entries": dict(
            sorted(Counter(r["entry"] for r in trials.values()).items())
        ),
        "lost_support_after_catch": [
            k for k, m in trials.items() if m["support_gap_s"] >= 0.09
        ],
        "failed_to_stand": [k for k, m in trials.items() if not m["stood"]],
        "no_hat_bounce": [k for k, m in trials.items() if not m["hat_bounces"]],
        "missing_hat": [k for k, m in trials.items() if not m["hat_returned"]],
    }


def compare(left, right):
    original, older, findings = load_survey(left)
    updated, newer, review = load_survey(right)
    if original != updated or newer.keys() != older.keys():
        raise ValueError("Controls or landing outcomes changed")
    changes = []
    for index in sorted(older):
        old, new = older[index], newer[index]
        if new != old:
            changes.append({"approach": index, "previous": old, "current": new})
    return {
        "study": "crossfall30",
        "hz": 30,
        "approaches": len(original),
        "starting_points": len(original) // 2,
        "takes_sha256": hashlib.sha256(
            json.dumps(original, sort_keys=True).encode()
        ).hexdigest(),
        "previous": summarise(older),
        "current": summarise(newer),
        "previous_findings": findings,
        "current_findings": review,
        "changes": changes,
    }


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("earlier", type=Path)
    parser.add_argument("current", type=Path)
    parser.add_argument("out", type=Path)
    parser.add_argument("--inspect", action="store_true")
    args = parser.parse_args()
    report = compare(args.earlier, args.current)
    args.out.write_text(json.dumps(report, indent=2, allow_nan=False) + "\n")
    for name in ("previous", "current"):
        print(name, report[name])
    final = report["current"]
    if not args.inspect and (
        any(report["current_findings"])
        or final["failed_to_stand"]
        or final["missing_hat"]
        or final["over_110_mm"]
        or final["lost_support_after_catch"]
    ):
        raise SystemExit("Review the unsatisfactory contacts in the report")
