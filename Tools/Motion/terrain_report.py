"""Account for changes in flight before a landing, then check recovery.

Use approach_report for Space/Q-only changes, and crossfall for repeats
of the same physics. These surveys share the pilot's inputs exactly.
"""

import argparse
import collections
import csv
import itertools
import json
import math
from pathlib import Path

from approach_report import paired
from crossfall import compare


def require(ok, why):
    if not ok:
        raise ValueError(why)


def entries(root):
    """Sample the last instant before the first request to dismount."""
    for block in range(4):
        directory = root / f"crossfall30-{block}"
        with (directory / "takes.csv").open() as stream:
            actions = list(csv.DictReader(stream))
        with (directory / "flight.csv").open() as stream:
            reader = csv.reader(stream)
            keys = next(reader)
            cols = {
                name: keys.index(name) for name in ("x", "y", "z", "speed", "cover", "pitch", "travel", "guide")
            }
            for j, shot in enumerate(actions):
                label = f"approach {120 * block + j}"
                press = next(int(e.split(":")[0]) for e in shot["inputs"].split("|") if "I" in e)
                rows = list(itertools.islice(reader, 240))
                require(len(rows) == 240 and 0 < press < 240, f"Missing samples in {label}")
                flight = rows[press - 1]
                require(
                    flight[cols["travel"]] == "0" and flight[cols["guide"]] == "1",
                    f"Unexpected controls in {label}",
                )
                state = {k: float(flight[cols[k]]) for k in ("x", "y", "z", "speed", "cover", "pitch")}
                require(all(map(math.isfinite, state.values())), f"Invalid position in {label}")
                modes = {int(r[cols["travel"]]) for r in rows}
                outcome = "fall" if 3 in modes else "landed" if 5 in modes else "aloft"
                yield {"before_hold": state, "outcome": outcome, "input": shot["inputs"]}


def report(before, after, repeat):
    result = paired(before, after)
    early, current = list(entries(before)), list(entries(after))
    require(len(early) == len(current) == 480, "Incomplete survey")
    changed = []
    for i, (old, new) in enumerate(zip(early, current, strict=True)):
        if old["outcome"] == new["outcome"]:
            continue
        a, b = old["before_hold"], new["before_hold"]
        delta = math.dist([a[c] for c in "xyz"], [b[c] for c in "xyz"])
        require(delta > 0.05, f"Different outcome without a change in the flight path on approach {i}")
        changed.append({"index": i, "distance_apart_m": round(delta, 3), "earlier": old, "current": new})
    tumbles = [c["index"] for c in changed if "fall" in (c["earlier"]["outcome"], c["current"]["outcome"])]
    require(tumbles == [c["index"] for c in result["changed_outcomes"]], "Fall markers disagree")
    result.update(
        entry_measure="Last sample before the first landing request. Positions and clearance in metres.",
        changed_approaches=changed,
        earlier_outcomes=collections.Counter(s["outcome"] for s in early),
        current_outcomes=collections.Counter(s["outcome"] for s in current),
        executable_sha256=(after / "game.sha256").read_text().split()[0],
        earlier_sha256=(before / "game.sha256").read_text().split()[0],
    )
    if repeat:
        require(
            result["executable_sha256"] == (repeat / "game.sha256").read_text().split()[0],
            "Repeat used another game",
        )
        require(current == list(entries(repeat)), "Different pre-landing positions or outcomes on repeat")
        same = compare(after, repeat)
        require(not same["changes"] and not any(same["current_findings"]), "Recovered differently on repeat")
        result["repeat_approaches"] = same["approaches"]
    return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("earlier", type=Path)
    parser.add_argument("current", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--repeat", type=Path)
    args = parser.parse_args()
    data = report(args.earlier, args.current, args.repeat)
    args.output.write_text(json.dumps(data, indent=2, allow_nan=False) + "\n")
    print(data["current_outcomes"], len(data["changed_approaches"]), "changed approaches")
    final = data["new_total"]
    if (
        any(data["new_findings"])
        or data["hat_motion"]["under_25_mm"]
        or final["failed_to_stand"]
        or final["missing_hat"]
        or final["over_110_mm"]
        or final["deepest_mm"] < -10
        or final["lost_support_after_catch"]
    ):
        raise SystemExit("Review outstanding contacts in " + str(args.output))
