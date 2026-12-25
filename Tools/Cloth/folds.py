"""Validate targeted slope and tight-fold checks at three display rates.

Read the fit, body, glove, saddle, garment and recovery probes from a
package. These landing-only shots include no hover or wave. They measure
intersections independently from the full wardrobe and flight tests.
"""
import argparse
import hashlib
import json
from pathlib import Path

import numpy as np


def check(directory, rate, trials):
    def load(filename):
        return json.loads((directory / (filename + ".json")).read_text())

    def expect(condition, reason):
        if not condition:
            raise ValueError(f"{directory.name} failed {reason}")

    total = 8 * rate * trials + 1
    result = (directory / "result.txt").read_text().splitlines()
    expect("build=Shipping" in result and f"frames={total}" in result, "package capture")
    clothes, gloves, saddle = (load(name) for name in ("outfit", "gloves", "spar"))
    expect(clothes["samples"] == gloves["samples"] == saddle["measured"] == total, "sampling")
    expect(not any(clothes["contacts"].values()) and all(clothes["joins"].values()), "seams and skin")
    expect(not gloves["affected"] and not saddle["affected"], "broom contact")
    layers = np.load(directory / "layers.npy", mmap_mode="r")
    panels = np.load(directory / "panel_conflicts.npy", mmap_mode="r")
    expect(layers.shape == (total, 3, 22, 80) and panels.shape == (total, 2, 44), "surface topology")
    expect(not layers.any() and not panels.any(), "fabric crossings")
    landing, rises = load("settling"), load("recovery")
    expect(landing["hz"] == rate and landing["trials"] == trials == len(rises), "landing count")
    expect(not landing["violations"], "support at rest")
    expect(all(x["finished"] and x["hat_returned"] and x["hat_rest_s"] > .15 for x in rises),
           "recovery and brim contact")
    silk = np.genfromtxt(directory / "silk.csv", names=True, delimiter=",")
    stretch = silk["stretch"]
    expect(len(stretch) == total and np.isfinite(silk.view(float)).all(), "solver coverage")
    expect(not silk["resets"].any() and silk["iterations"].min() > 0, "continuous solver history")
    expect(stretch.max() <= .52 and silk["contact_mm"].max() <= 1., "thread extension or contact")
    trim = load("accessories")
    expect(trim["samples"] == total and not any(trim["crossing_frames"].values()), "hat or leather")
    return {
        "takes_sha256": hashlib.sha256((directory / "takes.csv").read_bytes()).hexdigest(),
        "hz": rate,
        "falls": trials,
        "samples": total,
        "skin_contacts": clothes["contacts"],
        "garment_crossings": int(np.count_nonzero(layers) + np.count_nonzero(panels)),
        "hat_contact_min_s": min(x["hat_rest_s"] for x in rises),
        "hat_returns": sum(1 for x in rises if x["hat_returned"]),
        "accessory_crossings": trim["crossing_frames"],
        "silk_contact_max_mm": round(float(silk["contact_mm"].max()), 5),
        "broom_crossings": 0,
        "glove_failures": 0,
        "max_limb_gap_mm": landing["rest_max_mm"],
        "min_limb_gap_mm": landing["rest_min_mm"],
        "silk_max_extension": round(float(stretch.max()), 5),
        "silk_p99_extension": round(float(np.quantile(stretch, .99)), 5),
        "silk_frames_over_52_percent": (np.where(stretch > .52)[0]+1).tolist(),
    }


def record(root):
    stamp = (root / "Folds.sha256").read_text().split()[0]
    if len(stamp) != 64 or not all(c in "0123456789abcdef" for c in stamp):
        raise ValueError("Missing package fingerprint")
    runs = {}
    for rate in (30, 60, 120):
        for study, count in (("silkpin", 6), ("slopefit", 10)):
            name = study + str(rate)
            runs[name] = check(root / name, rate, count)
    return {
        "executable_sha256": stamp,
        "scope": ("Sixteen eight-second approaches at each rate. Three approaches appear in both sets "
                  "at different phases of the wind. Intentional joins inside the hat and at the waistband are allowed."),
        "samples": sum(x["samples"] for x in runs.values()),
        "recoveries": sum(x["falls"] for x in runs.values()),
        "runs": runs,
    }


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path)
    parser.add_argument("report", type=Path)
    parser.add_argument("--sidefalls", action="store_true",
                        help="check the separate 12 side rolls on steep banks")
    args = parser.parse_args()
    if args.sidefalls:
        run = check(args.root / "sidefalls30", 30, 12)
        # The hat pivot can clear a hill while its uphill rim is
        # buried during the catch. Inspect the deformed felt vertices.
        footing = json.loads((args.root / "sidefalls30" / "footing.json").read_text())
        brim = footing["fall"]["felt"]
        if brim["samples"] < 30 or brim["below10"] or not np.isfinite(brim["min_mm"]):
            raise ValueError("Missing or buried hat during a hillside recovery")
        run["brim_above_ground_mm"] = brim["min_mm"]
        data = {"samples": run["samples"], "recoveries": run["falls"], "runs": {"sidefalls30": run}}
    else:
        data = record(args.root)
    args.report.write_text(json.dumps(data, indent=2, allow_nan=False) + "\n")
    print(data["samples"], "samples", data["recoveries"], "recoveries")
