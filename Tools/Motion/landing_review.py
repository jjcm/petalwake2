"""Match two offscreen settle60 sweeps by input and measure the last
tumble tick in each. Then cut the corresponding Blender studio views.
The actor and hill are replayed from the game. Measurements always use
the original 33 by 33 patches, independently of the filming surface.
"""

import argparse
import hashlib
import json
import tempfile
from pathlib import Path

import numpy as np
from close_review import GOLD, PALE, PAPER, PINE, SIZE, cine_font, encode
from PIL import Image, ImageDraw
from settling import BIND, FALL, RISE, part, scan, source

HZ = 60
LIMBS = ("Left arm", "Right arm", "Left boot", "Right boot")
# Take, azimuth, dip, vertical adjustment, optical width, highlighted limb.
# The same lens and light apply to both releases of each pass.
VIEWS = (
    (0, 6, 16, -0.142, 2.263, 1),
    (6, 69, 16, -0.065, 2.593, 2),
    (1, 173, 17, -0.092, 2.19, 2),
    (12, -14, 16, -0.13, 2.264, 3),
)


# Four ledges from the last block of crossfall30. The fourth pair shows
# a switch from the long side recovery into a planted knee.
BANKS = (
    (2, 78, 19, -0.1, 2.62, 3),
    (28, -12, 16, -0.09, 2.83, 3),
    (117, 0, 18, -0.077, 2.87, 2),
    (118, -58, 24, -0.084, 2.83, None),
)


def sha(file):
    h = hashlib.sha256()
    with Path(file).open("rb") as f:
        for block in iter(lambda: f.read(1 << 20), b""):
            h.update(block)
    return h.hexdigest()


def survey(folder, hz):
    flight = np.genfromtxt(folder / "flight.csv", names=True, delimiter=",")
    matrix, rest, _, _, names, (joint, weight), _, _ = source(folder, BIND)
    floor = np.fromfile(folder / "footing.bin", "<f4").reshape(-1, 1101)
    mode, index = flight["travel"], flight["take"].astype(int)
    if len(matrix) != len(flight) or not np.array_equal(
        flight["frame"], np.arange(1, len(flight) + 1)
    ):
        raise ValueError("Pose stream does not match the flight")
    last = np.flatnonzero(
        (mode[:-1] == FALL) & (mode[1:] == RISE) & (index[:-1] == index[1:])
    )
    if hz == 60:
        expected = np.arange(14)
    else:
        checks = json.loads((folder / "settling.json").read_text())
        expected = np.array([r["take"] for r in checks["rest"]])
        if (
            checks["hz"] != hz
            # The recorder emits one closing sample under take 120.
            or not np.array_equal(index, np.arange(28801) // 240)
            or len(np.unique(expected)) != len(expected)
        ):
            raise ValueError("Incomplete set of ledge approaches")
    if not np.array_equal(index[last], expected):
        raise ValueError("Tumble count or order differs")
    query = np.searchsorted(floor[:, 0], last + 1)
    if not np.array_equal(floor[query, 0], last + 1):
        raise ValueError("No ground for this frame")
    groups = np.array([part(n) for n in names], dtype=np.int32)[joint[:, 0]]
    g, _ = scan(
        floor[query],
        rest,
        joint,
        weight,
        matrix[last],
        groups,
        np.zeros((len(last), 1, 3)),
        np.array([0]),
    )
    # The arm may rest on its sleeve. Count its closest surface.
    samples = np.c_[np.minimum(g[:, :2], g[:, 2:4]), g[:, 4:6]] * 1000
    if not np.isfinite(samples).all() or np.max(abs(samples)) > 1200:
        raise ValueError("Missing limbs")
    cases = [] if hz == 60 else {}
    for row, stop in enumerate(last):
        i = int(index[stop])
        hit = np.flatnonzero((index == i) & (mode == FALL))
        rise = np.flatnonzero((index == i) & (mode == RISE))
        if not np.all(np.diff(np.r_[hit, rise]) == 1) or not np.allclose(
            np.diff(flight["t"][np.r_[hit, rise]]), 1 / hz, atol=0.0011
        ):
            raise ValueError("Broken landing clock")
        at = flight[hit[0]]
        trial = {
            "take": i,
            "impact": int(hit[0] + 1),
            "rest": int(stop + 1),
            "rise_frames": len(rise),
            "entry_mps": float(at["entry_speed"]),
            "gaps_mm": np.round(samples[row], 3).tolist(),
        }
        if hz == 60:
            cases.append(trial)
        else:
            cases[i] = trial
    return {
        "data": {
            name: sha(folder / name)
            for name in (
                "takes.csv",
                "flight.csv",
                "stature.csv",
                "footing.bin",
                "outfit.bin",
            )
        },
        "trials": cases,
        "median_mm": round(float(np.median(samples)), 3),
        "arm_max_mm": round(float(samples[:, :2].max()), 3),
        "boot_max_mm": round(float(samples[:, 2:].max()), 3),
        "min_mm": round(float(samples.min()), 3),
        "p95_mm": round(float(np.percentile(samples, 95)), 3),
        "max_mm": round(float(samples.max()), 3),
    }


def compare(a, b, hz=HZ):
    before, after = survey(a, hz), survey(b, hz)
    if hz == 30 and before["trials"].keys() != after["trials"].keys():
        raise ValueError("Different falls")
    if before["data"]["takes.csv"] != after["data"]["takes.csv"]:
        raise ValueError("Controls or starting positions differ")
    return {
        "fps": hz,
        "measure": "Vertical distance to local ground on last tumble tick. The arm uses the lower of glove and sleeve.",
        "limbs": LIMBS,
        "bind_sha256": sha(BIND),
        "before": before,
        "after": after,
    }


def plate(path, chosen, report):
    take, _, _, _, _, limb = chosen
    canvas = Image.new("RGB", (SIZE * 2, 120), PINE)
    pen = ImageDraw.Draw(canvas)
    for x, caption, variant in (
        (0, "Earlier build", "before"),
        (SIZE, "Current build", "after"),
    ):
        trial = report[variant]["trials"][take]
        if limb is None:
            what = "Time to push off"
            value = f"{(trial['rest'] - trial['impact'] + 1) / report['fps']:.2f} s"
        else:
            what = LIMBS[limb] + " at rest"
            mm = trial["gaps_mm"][limb]
            value = f"{mm / 10:.1f} cm" if abs(mm) >= 1.0 else "Touching"
        shifted = report.get("alignment") == "impact" and (
            report["before"]["trials"][take]["impact"] != report["after"]["trials"][take]["impact"]
        )
        if shifted:
            pen.text((x + 40, 90), "Synced at first impact", anchor="lm",
                     font=cine_font("Arial", 21), fill=PALE)
        pen.text(
            (x + 40, 42 if shifted else 55),
            caption,
            anchor="lm",
            font=cine_font("Georgia", 42),
            fill=PAPER,
        )
        pen.text(
            (x + 710, 62),
            what,
            anchor="rm",
            font=cine_font("Arial", 26),
            fill=PALE,
        )
        pen.text(
            (x + 915, 62),
            value,
            anchor="rm",
            font=cine_font("Arial Bold", 34),
            fill=GOLD,
        )
    pen.line([(959, 23), (959, 97)], fill="#436264", width=2)
    canvas.save(path)


def plan(views=VIEWS):
    for take, yaw, dip, lift, width, _ in views:
        for name in ("Prior", "Run"):
            yield (
                f"{name}{take:02} --yaw {yaw} --dip {dip} --lift {lift} --width {width} "
                f"--size {SIZE} --samples 32 --grid"
            )


def render(source, result, movie, *, impact_aligned=False):
    movie.parent.mkdir(exist_ok=True, parents=True)
    frames = 0
    hz = result["fps"]
    views, count, title = (
        (VIEWS, 240, "Four landings") if hz == 60 else (BANKS, 150, "On the slope")
    )
    result["alignment"] = "impact" if impact_aligned else "input"
    result["cuts"] = []
    with tempfile.TemporaryDirectory(prefix="Stage-", dir=movie.parent) as tmp:
        base = Path(tmp)
        for option in views:
            take = option[0]
            label = base / f"label{take}.png"
            plate(label, option, result)
            checks = []
            for tag, variant in (("Prior", "before"), ("Run", "after")):
                pose = source.parent / "poses" / f"{tag}{take:02}.npz"
                info = np.load(pose)
                trial = result[variant]["trials"][take]
                if (
                    str(info["input"]) != result[variant]["data"]["takes.csv"]
                    or str(info["model"]) != result["bind_sha256"]
                    or int(info["transfer"]) != trial["rest"] - trial["impact"] + 1
                    or not np.array_equal(
                        info["frame"], np.arange(count) + trial["impact"]
                    )
                ):
                    raise ValueError("Renders and measurements do not match")
                checks.append(
                    {
                        "shot": pose.stem,
                        "survey_p95_mm": round(float(info["error_mm"][1]), 3),
                    }
                )
            # The altitude controls can change the time to touchdown.
            # Each source strip is independently checked above against
            # the first frame of its own flight-to-tumble transition.
            delta = result["after"]["trials"][take]["impact"] - result["before"]["trials"][take]["impact"]
            if delta and not impact_aligned:
                raise ValueError("Different impact frames for the paired cut")
            result["cuts"].append({"take": take, "first": frames, "impact_delta_frames": delta, "views": checks})
            for i in range(count):
                for col, prefix in (("portrait", "Prior"), ("detail", "Run")):
                    src = source / f"{prefix}{take:02}" / f"film-{i:04}.png"
                    with Image.open(src) as picture:
                        if picture.size != (SIZE, SIZE):
                            raise ValueError("Unexpected frame size at " + str(src))
                    (base / f"{col}-{frames:05}.png").symlink_to(src.resolve())
                (base / f"label-{frames:05}.png").symlink_to(label.resolve())
                frames += 1
        temp = base / movie.name
        encode(base, temp, hz, frames, "Petalwake • " + title)
        result["frames"] = frames
        result["sha256"] = sha(temp)
        temp.replace(movie)
        movie.with_suffix(".json").write_text(json.dumps(result, indent=2) + "\n")
        print(movie, frames, "frames")


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--plan", action="store_true")
    p.add_argument("--impact-aligned", action="store_true",
                   help="Use the first impact in each flight as the start and label differing timestamps")
    p.add_argument(
        "--bank", action="store_true", help="Compare pairs of crossfall30-3 captures"
    )
    p.add_argument(
        "--data", type=Path, help="Measure only and write the comparison here"
    )
    p.add_argument("before", type=Path, nargs="?")
    p.add_argument("after", type=Path, nargs="?")
    p.add_argument("--source", type=Path, default=Path("Saved/Review/PuppetStudy/hike"))
    p.add_argument("--movie", type=Path)
    args = p.parse_args()
    if args.plan:
        for spec in plan(BANKS if args.bank else VIEWS):
            print(spec)
    else:
        if args.before is None or args.after is None:
            p.error("Pass both captures")
        if args.movie is None:
            args.movie = Path("Proof/Tests") / (
                "OnTheSlope.mp4" if args.bank else "FourLandings.mp4"
            )
        result = compare(args.before, args.after, 30 if args.bank else HZ)
        if args.data:
            args.data.write_text(json.dumps(result, indent=2) + "\n")
        else:
            render(args.source, result, args.movie, impact_aligned=args.impact_aligned)
        for version in ("before", "after"):
            print(
                version, {k: v for k, v in result[version].items() if k.endswith("_mm")}
            )
