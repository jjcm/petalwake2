"""Inspect the garment surfaces produced by the running game.

Run after weavelab with -WeaveProbe -SewReport. Tests the triangulation of
each panel after interpolation. The symbolic contact shapes aren't a proxy
for this check. It intentionally excludes piping, tassels and embroidery.
"""

import argparse
import csv
import json
from pathlib import Path

import numpy as np
from inspect_layers import drape
from inspect_silk import surfaces


def check(directory, route=False, movie=False):
    output = directory / "tailoring.json"
    output.unlink(missing_ok=True)

    def read(name):
        table = np.genfromtxt(directory / (name + ".csv"), names=True, delimiter=",")
        if len(table) < 2 or not np.isfinite(table.view(float)).all():
            raise ValueError("Missing or non-finite data in " + name)
        return table

    flight, scarf, hat, skirt = map(read, ("flight", "silk", "millinery", "pleats"))
    n = len(flight)
    with (directory / "takes.csv").open() as file:
        expected = sum(
            int(r["warmup"]) + int(r["frames"]) for r in csv.DictReader(file)
        )
    if n != expected + 1 or not all(len(q) == n for q in (scarf, hat, skirt)):
        raise ValueError("Incomplete time series")
    if (
        scarf["resets"].max()
        or min(scarf["iterations"]) <= 0
        or min(skirt["iterations"]) <= 0
        or min(np.median(q["accepted_mm"]) for q in (scarf, skirt)) <= 0.01
    ):
        raise ValueError("No learned motion or loss of solver history")
    span = hat["max_cm"] - hat["min_cm"]
    if np.ptp(span) < 0.35 or span.max() > 6.5 or max(abs(hat["tip_x"])) > 10.0:
        raise ValueError("Missing or excessive hat flex")

    impact = np.isin(flight["travel"], [3, 4])  # Tumble, Rise
    sprint = (flight["travel"] == 0) & (flight["forward_speed"] > 58.0)
    hovering = (flight["travel"] == 0) & (flight["forward_speed"] < 1.0)
    if min(sprint.sum(), hovering.sum()) < 20:
        raise ValueError("Missing sprint or hover")
    raised = flight["salute"] > 0.8
    waves = np.count_nonzero(raised[1:] & ~raised[:-1])
    if route:
        def sequence(field):
            a = flight[field]
            return a[np.r_[True, np.diff(a) != 0]].tolist()

        if (
            sequence("signatures") != [0, 1, 3, 7, 15]
            or sequence("target") != list(range(7))
            or sequence("mounts") != list(range(5))
            or sequence("dismounts") != list(range(4))
            or max(flight["spills"]) or impact.any()
            or waves != 6 or raised.sum() < 100
        ):
            raise ValueError("Missing a pickup, wave or safe arrival on the route")
    elif movie:
        travel = flight["travel"]
        # All timestamps include pre-roll and the final exit sample.
        # Require a complete controlled landing and departure in one
        # take each, along with motion from both conversations.
        def progression(*phases):
            starts = np.flatnonzero(np.r_[True, np.diff(flight["take"]) != 0])
            for run in np.split(travel, starts[1:]):
                seq = run[np.r_[True, np.diff(run) != 0]]
                if list(seq) == list(phases):
                    return True
            return False

        if (
            not progression(5, 6, 0) or not progression(0, 1, 2, 5)
            or impact.any() or max(flight["spills"])
            or waves < 1 or raised.sum() < 15
            or np.count_nonzero(flight["petting"] > 0.85) < 12
            or max(flight["petals"]) < 100
            or any(np.count_nonzero((flight["exchange"] < 1) &
                                    (flight["target"] == t)) < 20 for t in (0, 5))
        ):
            raise ValueError("Missing a safe arrival, departure, exchange, pet, wave or wake")
    elif impact.sum() < 20:
        raise ValueError("Missing hard landing")
    slow = np.median(skirt["flutter"][hovering])
    fast = np.median(skirt["flutter"][sprint])
    flutter = np.std((flight["hem_left"] - flight["hem_right"])[sprint])
    hem_hits = drape(directory)
    silk_hits = surfaces(directory)
    np.save(directory / "panel_conflicts.npy", silk_hits)
    if len(hem_hits) != n or len(silk_hits) != n:
        raise ValueError("Incomplete surface recording")
    hits = np.column_stack((hem_hits.sum((2, 3)), silk_hits.sum(2)))
    checks = ("short_skirt", "long_skirt", "skirt_self", "tails", "silk_self")
    ms = {"silk": scarf["ms"], "felt": hat["ms"], "skirt": skirt["ms"]}
    ms["combined"] = sum(ms.values())
    result = {
        "samples": n,
        "impact_samples": int(impact.sum()),
        "route_completed": route,
        "delivery_waves": int(waves),
        "wave_samples": int(raised.sum()),
        "triangle_crossing_frames": dict(
            zip(checks, np.count_nonzero(hits, axis=0).tolist())
        ),
        "first_crossing_frames": (1 + np.flatnonzero(hits.sum(1))).tolist()[:16],
        "crossings_during_roll": int(np.count_nonzero(hits[impact].sum(1))),
        "solver_median_ms": {k: round(float(np.median(v)), 4) for k, v in ms.items()},
        "solver_p95_ms": {
            k: round(float(np.percentile(v, 95)), 4) for k, v in ms.items()
        },
        "scarf_resets": int(max(scarf["resets"])),
        "peak_scarf_contact_mm": float(max(scarf["contact_mm"])),
        "brim_range_cm": round(float(span.max()), 4),
        "hem_hover_mps": round(float(slow), 4),
        "hem_sprint_mps": round(float(fast), 4),
        "differential_cm": round(float(flutter) * 100, 3),
    }
    print(json.dumps(result, indent=2))
    if (
        fast < slow * 1.3
        or fast >= 4.0
        or flutter < 0.025
        or skirt["extension_mm"][~impact].max() > 55
        or skirt["extension_mm"].max() > 105
    ):
        raise ValueError("Stiff or overstretched hem")
    if scarf["contact_mm"].max() > 1.0 or scarf["stretch"].max() > 0.52:
        raise ValueError("Excessive silk stretch or contact")

    if hits.any():
        raise ValueError("Triangulated panels intersect")
    output.write_text(json.dumps(result, indent=2) + "\n")
    return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("runs", type=Path, nargs="+")
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--movie", action="store_true",
                      help="require the filmed interactions, landing and departure")
    mode.add_argument("--route", action="store_true",
                        help="require the full six-delivery route with no crashes")
    args = parser.parse_args()
    for path in args.runs:
        check(path, args.route, args.movie)
