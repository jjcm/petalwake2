"""Compare altitude controls on the cross-country flight survey.

Use crossfall.py for the release gate between builds with the same controls.
When changing the input response an identical key sequence can give a different
landing. Report every changed outcome, both whole sets, and paired statistics
only on the approaches which led to a fall on both builds.
"""

import argparse
import csv
import hashlib
import itertools
import json
import math
from pathlib import Path

from crossfall import load_survey, summarise


def hat_motion(folder, trials):
    """Check for a pinned hat during free flight, including over a drop."""
    loose = {i: [] for i in trials}
    for block in range(4):
        with (folder / f"crossfall30-{block}" / "recovery.csv").open() as stream:
            for row in csv.DictReader(stream):
                if float(row["hat"]) < 0.999:
                    continue  # Ignore the handoff between dynamics and attachment.
                i = block * 120 + int(row["take"])
                frame = int(row["frame"])
                gap = float(row["hat_gap"])
                center = tuple(float(row["hat_" + axis]) for axis in "xyz")
                if not all(math.isfinite(v) for v in (gap, *center)):
                    raise ValueError(f"Invalid hat trace on approach {i}")
                loose[i].append((frame, gap, center))

    windows = []
    no_bounce = []
    for i, samples in loose.items():
        if not samples or samples[-1][0] - samples[0][0] != len(samples) - 1:
            raise ValueError(f"Missing loose hat frames on approach {i}")
        if not trials[i]["hat_bounces"]:
            no_bounce.append(
                {
                    "approach": i,
                    "drop_while_loose_m": round(samples[0][2][2] - samples[-1][2][2], 3),
                    "min_clearance_m": round(min(s[1] for s in samples), 3),
                }
            )
        # 7 consecutive poses span 200 ms at the survey rate of 30 Hz.
        # Follow the path so a genuine reversal at the apex is not a stall.
        for j in range(len(samples) - 6):
            span = samples[j : j + 7]
            if min(s[1] for s in span) >= 0.10:
                distance = sum(math.dist(a[2], b[2]) for a, b in itertools.pairwise(span))
                windows.append((distance, i, span[0][0]))
    if not windows:
        raise ValueError("No sustained free flight in the hat traces")
    return {
        "loose_hats": len(loose),
        "measure": (
            "Distance travelled by the detached crown in 200 ms. "
            "Only windows with at least 100 mm of ground clearance count."
        ),
        "eligible_falls": len({i for _, i, _ in windows}),
        "windows": len(windows),
        "minimum_travel_mm": round(1000 * min(windows)[0], 1),
        "under_25_mm": [{"approach": i, "frame": f} for d, i, f in windows if d < 0.025],
        "without_a_bounce": no_bounce,
    }


def paired(before, after):
    left, a, findings_a = load_survey(before)
    right, b, findings_b = load_survey(after)
    if left != right or len(left) != 480:
        raise ValueError("Controls or starting positions differ")
    ids = sorted(a.keys() & b.keys())
    changes = []
    for i in sorted(a.keys() ^ b.keys()):
        changes.append(
            {"index": i, "inputs": left[i]["inputs"], "earlier_tumble": i in a, "new_tumble": i in b}
        )
    report = {
        "study": "crossfall30",
        "approaches": len(left),
        "controls_sha256": hashlib.sha256(json.dumps(left, sort_keys=True).encode()).hexdigest(),
        "changed_outcomes": changes,
        "paired_tumbles": len(ids),
        "measure": (
            "Vertical clearance in millimetres on the last tumble tick. Each arm uses the "
            "lower of sleeve and glove. Negative values extend below the sampled terrain."
        ),
        "earlier_matched": summarise({k: a[k] for k in ids}),
        "new_matched": summarise({k: b[k] for k in ids}),
        "earlier_total": summarise(a),
        "new_total": summarise(b),
        "hat_motion": hat_motion(after, b),
        "earlier_findings": findings_a,
        "new_findings": findings_b,
    }
    return report


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("earlier", type=Path)
    p.add_argument("current", type=Path)
    p.add_argument("output", type=Path)
    args = p.parse_args()
    data = paired(args.earlier, args.current)
    args.output.write_text(json.dumps(data, indent=2, allow_nan=False) + "\n")
    print(data["paired_tumbles"], "common tumbles,", len(data["changed_outcomes"]), "changed outcomes")
    if any("Q" not in c["inputs"] and "U" not in c["inputs"] for c in data["changed_outcomes"]):
        raise SystemExit("A landing changed without vertical input")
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
