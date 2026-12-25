"""Measure actual climbs, the dips between branches and the return to open ground."""

import argparse
import csv
import itertools
import json
import math
from dataclasses import fields
from pathlib import Path

if __package__:
    from . import studies, treetops
else:
    import studies
    import treetops


# The lead and return marks measure crossings of the same four metre
# clearance on each pass, relative to a fixed landmark on that flight line.
SITES = (treetops.RIVERSIDE, treetops.HOLLOW, treetops.BEACON, treetops.LODGE, treetops.EAVES)
NAMES = ("river", "hollow", "beacon", "chalet", "eaves")
SPECIAL = (
    "level cruise",
    "level rush",
    "high cruise",
    "high rush",
    "braking",
    "W 100 ms",
    "W 300 ms",
    "S 100 ms",
    "S 300 ms",
    "left",
    "right",
    "launch",
)
COLUMNS = [
    "frame",
    "t",
    "take",
    "x",
    "y",
    "z",
    "up",
    "agl",
    "pitch",
    "cam_pitch",
    "cam_clear",
    "cover",
    "forward_speed",
]


def require(ok, text):
    if not ok:
        raise ValueError(text)


def captures(folder, hz):
    # Compare each timed key, including the throttle duty used for slow flight.
    expected = treetops.runs(f"treetops{hz}", studies.Shot)
    with (folder / "takes.csv").open() as stream:
        shots = list(csv.DictReader(stream))
    require(len(shots) == len(expected) == 15 + len(SPECIAL), "Incomplete flight plan")
    with (folder / "flight.csv").open() as stream:
        trace = csv.reader(stream)
        columns = next(trace)
        indices = [columns.index(k) for k in COLUMNS]
        total = 0
        for index, (shot, plan) in enumerate(zip(shots, expected)):
            label = f"{hz} Hz flight {index}"
            for key in fields(plan):
                if key.name != "omit" and key.name != "fixed_heading":
                    require(shot[key.name] == str(getattr(plan, key.name)), "Changed controls in " + label)
            rows = []
            count = plan.warmup + plan.frames
            for row in itertools.islice(trace, count):
                frame, time, take, *sample = (float(row[k]) for k in indices)
                total += 1
                require(
                    take == index and frame == total and abs(time - total / hz) < 0.00055,
                    "Invalid clock in " + label,
                )
                require(all(map(math.isfinite, sample)), "Non-finite trace in " + label)
                rows.append(sample)
            require(len(rows) == count, "Incomplete " + label)
            yield index, rows
        require(sum(1 for _ in trace) == 1, "Expected a single drain sample")


def dip(values):
    # Largest descent followed by a climb. A clean climb over a hill
    # followed by a return to the ground counts as zero.
    left = itertools.accumulate(values, max)
    right = reversed(list(itertools.accumulate(reversed(values), max)))
    return max(min(a, b) - z for a, b, z in zip(left, right, values))


def travel(values):
    return sum(abs(a - b) for a, b in itertools.pairwise(values))


def aim_motion(angles, hz):
    # A pitch down and back up can be lost in total angular travel.
    # Check instantaneous speed and a reversal over two tenths. Using
    # a time window for acceleration avoids differentiating quantized
    # angles twice at high frame rates.
    step = hz // 10
    rates = [10 * (b - a) for a, b in zip(angles, angles[step:])]
    return {
        "peak_camera_deg_s": hz * max(abs(b - a) for a, b in itertools.pairwise(angles)),
        "peak_camera_deg_s2": 10 * max(abs(b - a) for a, b in zip(rates, rates[step:])),
    }


def measure(i, rows, hz=60):
    x, y, z, up, agl, pitch, camera, clear, cover, velocity = zip(*rows)
    site = i // 3 if i < 15 else 0
    x0, y0, degrees = SITES[site]
    angle = math.radians(degrees)
    along = [(a - x0) * math.cos(angle) + (b - y0) * math.sin(angle) for a, b in zip(x, y)]
    end = 95 if i < 6 else 33
    # End the measurement before the next unrelated hillside. Keep the
    # whole take for clearance, steering, braking and override checks.
    segment = [j for j, d in enumerate(along) if i >= 15 or -42 < d < end]
    require(segment, f"Never reached landmark {i}")
    cut = slice(segment[0], segment[-1] + 1)
    item = {
        "name": NAMES[site] if i < 15 else SPECIAL[i - 15],
        "peak_vertical_mps": max(map(abs, up[cut])),
        "dip_m": dip(z[cut]),
        "pitch_travel_deg": travel(pitch[cut]),
        "camera_travel_deg": travel(camera[cut]),
        **aim_motion(camera[cut], hz),
        "obstacle_m": max(a - b for a, b in zip(agl[cut], cover[cut])),
        "peak_agl_m": max(agl[cut]),
        "min_cover_m": min(cover),
        "min_camera_m": min(clear),
        "exit_agl_m": agl[-1],
        "exit_dz_m": z[-1] - z[0],
        "excursion_m": max(abs(a - z[0]) for a in z),
        "exit_pitch_deg": pitch[-1],
        "exit_mps": velocity[-1],
    }
    if i < 15:
        item.update(
            pace=("slow", "cruise", "rush")[i % 3],
            lead_m=next((-d for d, h in zip(along, agl) if d < 0 and h > 4), None),
            return_m=next((d for d, h in zip(along, agl) if d > (100 if i < 6 else 20) and h < 4), None),
            end_m=along[-1],
        )
    return {k: round(v, 3) if isinstance(v, float) else v for k, v in item.items()}


def validate(hz, items):
    prefix = f"{hz} Hz "
    for i, r in enumerate(items):
        label = prefix + r["name"] + " " + r.get("pace", "")
        require(r["min_cover_m"] > 0.36 and r["min_camera_m"] > 0.21, "Clipping on " + label)
        if i < 15:
            require(r["end_m"] > 80 and r["lead_m"] is not None, "Missed pass on " + label)
            require(r["obstacle_m"] > (19, 16, 24, 11, 5)[i // 3], "No obstacle on " + label)
            limit = (11, 14, 19) if i < 6 else (18, 24, 34)
            require(r["peak_vertical_mps"] < limit[i % 3], "Sudden lift or drop on " + label)
            require(r["dip_m"] < (2.9, 0.9, 0.9)[i % 3], "Bobbing on " + label)
            require(r["pitch_travel_deg"] < (174, 80, 36)[i % 3], "Broom pitch oscillation on " + label)
            require(r["camera_travel_deg"] < (133, 61, 39)[i % 3], "Lens pitch oscillation on " + label)
            require(r["peak_camera_deg_s"] < 60, "Sudden camera tilt on " + label)
            require(r["peak_camera_deg_s2"] < 375, "Sudden camera reversal on " + label)
            if i >= 12:
                require(r["peak_agl_m"] < 12, "Climbed to a neighbouring tower on " + label)
        elif i < 19:
            require(abs(r["exit_dz_m"]) < 0.36, "Lost cruise altitude on " + label)
            if i < 17:
                require(7 < r["excursion_m"] < 15, "Missed upper branches on " + label)
            else:
                require(r["excursion_m"] < 0.1, "Phantom lift on " + label)
        elif i == 19:
            require(
                r["exit_mps"] < 0.3 and abs(r["exit_pitch_deg"]) < 1 and abs(r["exit_agl_m"] - 1.82) < 0.25,
                "Did not settle after braking",
            )
        elif i < 24:
            lo, hi = ((1.2, 1.7), (0.7, 1.1), (2.0, 2.5), (3.5, 4.7))[i - 20]
            require(lo < r["exit_agl_m"] < hi, "Lost altitude trim on " + label)
        else:
            require(
                r["exit_mps"] > 30 and r["peak_vertical_mps"] < (34 if i < 26 else 47),
                "Turn or launch interrupted on " + label,
            )
    for start in (0, 3, 6, 9):
        slow, cruise, fast = items[start : start + 3]
        require(slow["lead_m"] + 8 < cruise["lead_m"] < fast["lead_m"] - 20, "Wrong approach order")
        require(
            14 < slow["lead_m"] < 40 and 32 < cruise["lead_m"] < 63 and fast["lead_m"] > 68,
            "Wrong lead distance on " + slow["name"],
        )
    # The forest and lighthouse lines end on open ground at all speeds.
    # On other lines the faster broom can already see the next hillside.
    for start in (3, 6):
        a, b, c = [r["return_m"] for r in items[start : start + 3]]
        require(
            None not in (a, b, c) and a + 12 < b < c - 12, "Wrong descent distance on " + items[start]["name"]
        )


def study(root, hz, reference=None):
    runs, samples = [], []
    for i, rows in captures(root / f"treetops{hz}", hz):
        runs.append(measure(i, rows, hz))
        # Compare world positions on the common 30 Hz clock. The end
        # frames are rounded to the closest tick at each capture rate.
        step = hz // 30
        points = [row[:3] for row in rows[step - 1 :: step]]
        if reference is not None:
            require(abs(len(points) - len(reference[i])) <= 1, "Trace lengths do not agree")
            gap = max(math.dist(a, b) for a, b in zip(reference[i], points))
            runs[-1]["max_gap_from_30hz_m"] = round(gap, 4)
            require(gap < 1.0, f"Frame-dependent movement on {hz} Hz pass {i} ({gap:.2f} m)")
        samples.append(points)
    validate(hz, runs)
    return runs, samples


def camera_comparison(earlier, current, rates):
    """A camera-only change must leave the broom at the same point on every tick."""
    results = {}
    for hz, runs in rates.items():
        previous = captures(earlier / f"treetops{hz}", hz)
        replay = captures(current / f"treetops{hz}", hz)
        old, new = [], []
        count = 0
        for (i, a), (j, b) in zip(previous, replay, strict=True):
            require(i == j, "Different flight order")
            for x, y in zip(a, b, strict=True):
                # Exclude the two lens fields, pitch and clearance.
                require(x[:6] == y[:6] and x[8:] == y[8:], f"Changed flight at {hz} Hz on pass {i}")
                count += 1
            if i < 15:
                old.append(measure(i, a, hz)["peak_camera_deg_s"])
                new.append(runs[i]["peak_camera_deg_s"])
        results[hz] = {
            "matching_samples": count,
            "direct_passes": len(old),
            "reduced_peak_tilt": sum(a > b for a, b in zip(old, new)),
            "previous_peak_deg_s": max(old),
            "revised_peak_deg_s": max(new),
        }
    return results


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path)
    parser.add_argument("--before", type=Path, help="Previous treetops60 recording")
    parser.add_argument("--previous-glide", type=Path, help="Same flight physics with the old chase camera")
    args = parser.parse_args()
    reference, rates = None, {}
    for hz in treetops.RATES:
        rates[hz], samples = study(args.root, hz, reference)
        if hz == 30:
            reference = samples
    gap = max(r.get("max_gap_from_30hz_m", 0) for group in rates.values() for r in group)
    report = {"runs": rates, "trials": sum(map(len, rates.values())), "max_gap_from_30hz_m": gap}
    if args.before:
        report["before_60hz"] = [measure(i, rows) for i, rows in captures(args.before, 60)]
    if args.previous_glide:
        report["camera_comparison"] = camera_comparison(args.previous_glide, args.root, rates)
    (args.root / "Treetops.json").write_text(json.dumps(report, indent=2) + "\n")
    print("Hollow at slow, cruise and rush")
    for row in rates[60][3:6]:
        print(f"{row['lead_m']:.1f} m lead, {row['return_m']:.1f} m return, {row['dip_m']:.2f} m dip")
    print(f"Verified {report['trials']} flights. Largest gap from 30 Hz was {gap:.3f} m")


if __name__ == "__main__":
    main()
