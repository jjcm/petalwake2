"""Exercise the live impact and recovery paths on the same 256 ridge approaches."""

import argparse
import csv
import itertools
import json
import math
from collections import Counter, namedtuple
from operator import itemgetter
from pathlib import Path

if __package__:
    from .studies import NARROW_APPROACHES, studies
else:
    from studies import NARROW_APPROACHES, studies


RATES = (30, 60, 120, 240)
BETWEEN = (48, 72, 90, 144, 165, 180, 216)
REACTIONS = {5: "dive", 6: "bank", 7: "wall", 8: "shoulder"}
Sample = namedtuple(
    "Sample",
    """
    take crashes arrival x y z travel up walk_path precontact cat_x cat_y cat_z
    broom_gap cam_clear normal_speed hat_wear hat_catch hat_rise
""",
)


def check(folder, rate, short=False, *, lift_peaks=None):
    plans = studies(("narrows" if short else "ridges") + str(rate))
    with (folder / "takes.csv").open() as f:
        shots = list(csv.DictReader(f))
    if len(plans) != len(shots) or len(plans) != (len(NARROW_APPROACHES) if short else 256):
        raise ValueError("Incomplete ridge study")
    events = {}
    with (folder / "flight.csv").open() as f:
        traces = csv.reader(f)
        header = next(traces)
        select = itemgetter(*(header.index(k) for k in Sample._fields))
        for i, (settings, plan) in enumerate(zip(shots, plans)):

            def require(ok, why, i=i):
                if not ok:
                    raise ValueError(f"{rate} Hz ridge {i} failed {why}")

            require(all(str(getattr(plan, k)) == v for k, v in settings.items()), "input replay")
            count = plan.warmup + plan.frames
            rows = [Sample(*map(float, select(row))) for row in itertools.islice(traces, count)]
            require(len(rows) == count and all(row.take == i for row in rows), "take length")
            require(min(row.cam_clear for row in rows) > 0.09, "camera clearance")
            # These runs begin at full thrust without the climb key. Include
            # the flybys, where a protective kick used to hide a missed impact.
            ascent = max((row.up for row in rows if row.travel == 0), default=0.)
            require(ascent < 40.0, f"automatic lift reached {ascent:.2f} m/s")
            if lift_peaks is not None:
                lift_peaks.append(ascent)
            end = rows[-1]
            phases = [int(k) for k, _ in itertools.groupby(row.travel for row in rows)]
            if i == (0 if short else 152):
                require(end.crashes == 1, "climbed over a shoreline cliff")
                require(ascent < 35.0, "launched off a beach rock")
            if end.crashes == 0:
                require(phases == [0] and not any(row.crashes for row in rows), "lost a flyby")
                continue
            require(end.crashes == 1, "repeated crash")
            first = next(j for j, row in enumerate(rows) if row.crashes > 0)
            hit = rows[first]
            # Some starts already overlap the nose test in the first tick.
            expected = [0, 1, 3, 4, 5] if first else [1, 3, 4, 5]
            require(phases == expected, "missing crash, fall, rise or control")
            require(hit.arrival in REACTIONS and hit.normal_speed > 20.0, "angle response")
            require(hit.precontact > 0.1, "no initial brace")
            require(max(row.hat_rise for row in rows) > 0.9, "hat did not come free")
            caught = next((j for j, row in enumerate(rows) if row.hat_catch > 0.99), None)
            worn = next((j for j, row in enumerate(rows) if row.hat_wear > 0.99), None)
            require(caught is not None and worn is not None and worn > caught, "hat recovery order")
            require(end.walk_path and end.broom_gap < 18.0, "stranded broom")
            companion = math.dist((end.x, end.y, end.z), (end.cat_x, end.cat_y, end.cat_z))
            require(companion < 4.0, "stranded Pip")
            peak = max(row.z for row in rows[first:]) - hit.z
            require(peak < 2.0, "snapped back up a cliff")
            recovery = next(j for j, row in enumerate(rows) if row.travel == 5)
            events[i] = {
                "time": first / rate,
                "control": recovery / rate,
                "reaction": REACTIONS[hit.arrival],
                "peak": peak,
                "companion": companion,
                "broom": end.broom_gap,
            }
        if len(list(traces)) != 1:
            raise ValueError("Missing the final drain frame or extra test samples")
    if short:
        if len(events) != len(plans):
            raise ValueError(f"Missed an impact at {rate} Hz")
        return events
    if not 32 <= len(events) < len(plans) // 2:
        raise ValueError("Expected both impacts and clean flybys")
    if not {"bank", "shoulder", "wall"} <= {e["reaction"] for e in events.values()}:
        raise ValueError("Missing a ridge response")
    return events


def sweep(root):
    report = {}
    traces = []
    for hz in RATES:
        peaks = []
        events = check(root / f"ridges{hz}", hz, lift_peaks=peaks)
        traces.append(events)
        report[hz] = {
            "approaches": 256,
            "peak_automatic_lift_mps": round(max(peaks), 3),
            "impacts": len(events),
            "reactions": dict(Counter(e["reaction"] for e in events.values())),
            "latest_control_s": round(max(e["control"] for e in events.values()), 3),
            "peak_rebound_m": round(max(e["peak"] for e in events.values()), 3),
            "furthest_broom_m": round(max(e["broom"] for e in events.values()), 3),
            "furthest_pip_m": round(max(e["companion"] for e in events.values()), 3),
        }
    for hz, row in zip(RATES, traces):
        if row.keys() != traces[0].keys():
            raise ValueError(f"Changed impact outcomes at {hz} Hz on {sorted(row.keys() ^ traces[0].keys())}")
    changes = [i for i in traces[0] if len({row[i]["reaction"] for row in traces}) > 1]
    spread = max(
        max(row[i]["time"] for row in traces) - min(row[i]["time"] for row in traces) for i in traces[0]
    )
    if changes or spread > 0.04:
        raise ValueError(f"Contact varied by {spread:.3f} seconds or changed faces at {changes}")
    between = {}
    for hz in BETWEEN:
        hits = check(root / f"narrows{hz}", hz, short=True)
        for j, i in enumerate(NARROW_APPROACHES):
            baseline, sample = traces[0][i], hits[j]
            if abs(baseline["time"] - sample["time"]) > .04 or baseline["reaction"] != sample["reaction"]:
                raise ValueError(f"Ridge {i} changed contact at {hz} Hz")
        between[hz] = {
            "impacts": len(hits),
            "shore": hits[0]["reaction"],
            "shore_time_s": round(hits[0]["time"], 3),
        }
    return {
        "rates": report,
        "changes_of_face": changes,
        "max_time_spread_s": round(spread, 4),
        "intermediate_rates": between,
    }


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path)
    result = parser.parse_args()
    outcome = sweep(result.root)
    (result.root / "ridges.json").write_text(json.dumps(outcome, indent=2) + "\n")
    print(json.dumps(outcome))
