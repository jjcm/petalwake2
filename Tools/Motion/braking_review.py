"""Show a matched approach with actual inputs from the same approach.

Record with PETAL_SCENE=braking bash Tools/Motion/reel.sh Saved/Tests/Braking
Use half speed through the fall, then normal speed to watch them get up. The film is silent.
"""

import argparse
import csv
import hashlib
import json
from functools import lru_cache
from pathlib import Path

from close_review import GOLD, PALE, PAPER, PINE, cine_font
from comparison import film, require
from PIL import Image, ImageDraw

RATE, PLAYBACK, SLOW = 60, 30, 192
W, TOP, PANE, FOOT = 1920, 92, 640, 164
H = TOP + PANE + FOOT
MINT, RULE, BLUE = "#93e0cd", "#456669", "#244146"
font = lru_cache(None)(cine_font)


def draw_frame(index, runs, paths):
    canvas = Image.new("RGB", (W, H), PINE)
    pen = ImageDraw.Draw(canvas)

    def label(x, y, text, size, color=PAPER, face="Arial", anchor="lm"):
        pen.text((x, y), text, anchor=anchor, fill=color, font=font(face, size))

    label(32, 42, "Landing at speed", 45, PAPER, "Georgia")
    label(W - 278, 46, "Half speed" if index < SLOW else "Real time", 24, PALE, anchor="rm")
    pen.line((W - 250, 28, W - 250, 64), fill=RULE, width=2)
    label(W - 30, 46, "P E T A L W A K E", 22, GOLD, "Arial Bold", "rm")

    # Pull back as she leaves the shaft to fit the tumbling boots.
    # All three views share a crop throughout. Never interpolate poses.
    def ease(t):
        t = max(0.0, min(1.0, t))
        return t * t * (3.0 - 2.0 * t)

    wide = ease((index - 77) / 46.0) * (1.0 - ease((index - 161) / 88.0))
    for j, (result, path) in enumerate(zip(runs, paths)):
        x = j * PANE
        y = TOP + PANE
        with Image.open(path) as image:
            require(image.width == image.height and image.width >= 900, "Use a square master")
            edge = image.width * 0.148 * (1.0 - wide)
            box = (edge, edge, image.width - edge, image.height - edge)
            tile = image.convert("RGB").resize((PANE, PANE), Image.Resampling.LANCZOS, box=box)
            canvas.paste(tile, (x, TOP))
        hit = result["departure"]
        cue = result["cue"]
        action = result["choice"]
        label(x + 32, y + 43, action, 36, PAPER, "Georgia")
        keys = ["Space"] if index < cue else result["keys"]
        right = x + PANE - 32
        for key in reversed(keys):
            ink = MINT if cue <= index < hit else PALE
            active = index < hit
            span = 104 if key == "Space" else 48
            pen.rounded_rectangle(
                (right - span, y + 20, right, y + 68), radius=10, fill=ink if active else BLUE
            )
            label(right - span // 2, y + 44, key, 24, PINE if active else PALE, "Arial Bold", "mm")
            right -= span + 9

        status = "On approach" if index < cue else "Landing" if index < hit else result["outcome"]
        speed = result["horizontal_kmh"][min(index, hit)]
        label(x + 32, y + 99, status, 27, PALE if index < hit else GOLD, "Arial Bold")
        caption = "Exit speed   " if index >= hit else ""
        label(x + PANE - 32, y + 99, f"{caption}{speed:.0f} km/h", 26, PAPER, anchor="rm")
        length = PANE - 64
        rail = (x + 32, y + 135, x + 32 + length, y + 141)
        pen.rounded_rectangle(rail, 3, fill=BLUE)
        dx = min(1, speed / 100) * length
        if dx > 0:
            pen.rounded_rectangle(
                (rail[0], rail[1], rail[0] + dx, rail[3]), 3, fill=MINT if index < hit else GOLD
            )
        if j:
            pen.line((x, TOP, x, y - 1), fill=PINE, width=5)
            pen.line((x, y + 20, x, H - 20), fill=RULE, width=2)
    return canvas


def measure(folder):
    result = dict(line.split("=", 1) for line in (folder / "result.txt").read_text().splitlines())
    require(
        result["build"] == "Shipping"
        and result["desktop_input_frames"] == "0"
        and result["r.ScreenPercentage"] == "100",
        "Use a native offscreen capture",
    )
    with (folder / "flight.csv").open() as stream:
        trace = list(csv.DictReader(stream))
    with (folder / "takes.csv").open() as stream:
        shots = list(csv.DictReader(stream))
    require(len(shots) == 3, "Three takes required")
    anchor = {k: v for k, v in shots[0].items() if k != "inputs"}
    start, count = int(anchor["warmup"]), int(anchor["frames"])
    require(
        int(result["study"]) == 3 * count == len(list(folder.glob("study-*.png")))
        and len(trace) == 3 * (start + count) + 1,
        "Incomplete capture",
    )
    captions = {0: "Step down", 1: "Easy hop", 2: "Running landing", 3: "Shoulder roll", 4: "Hard fall"}
    runs = []
    for i, (shot, choice, key, keys) in enumerate(
        zip(shots, ["Brake", "Coast", "Accelerate"], ["QI", "I", "_I"], [["Q", "E"], ["E"], ["Space", "E"]])
    ):
        require({k: v for k, v in shot.items() if k != "inputs"} == anchor, "Different starting conditions")
        first = i * (start + count)
        data = trace[first : first + start + count]
        # The counter spans all three passes. StudyLeads restarts the
        # world clock in each to put the same gusts in the same phase.
        require(
            all(
                int(r["frame"]) == first + j + 1
                and int(r["take"]) == i
                and abs(float(r["t"]) * RATE - (j + 1)) < 0.033
                for j, r in enumerate(data)
            ),
            "Dropped frame or incorrect step",
        )
        pulses = [pulse.split(":@") for pulse in shot["inputs"].split("|")]
        require(len(pulses) == 3, "Unexpected controls")
        cue = int(pulses[1][0])
        require(pulses == [["0", "_"], [str(cue), key], [pulses[2][0], ""]], "Unexpected command")
        fields = ("x", "y", "z", "pitch", "yaw", "roll", "entry_speed")
        require(
            all(r[k] == trace[j][k] for j, r in enumerate(data[:cue]) for k in fields),
            "Approaches diverged before the landing cue",
        )
        depart = next(j for j, r in enumerate(data) if int(r["travel"]))
        hit = data[depart]
        require(
            int(hit["travel"]) == 1
            and start < cue < depart < int(pulses[-1][0])
            and not int(data[-1]["crashes"]),
            "Missing or forced dismount",
        )
        code = int(hit["arrival"])
        require(code in ((0, 1, 2), (3,), (4,))[i], "Unexpected landing for " + choice)
        require(int(data[-1]["spills"]) == (i > 0), "Inconsistent fall")
        require(
            int(data[-1]["travel"]) == 5 and float(data[-1]["hat_rise"]) < 0.015,
            "The end of the recovery was cut off",
        )
        if i > 0:
            require(int(data[start + SLOW]["travel"]) == 3, "Change playback speed during the tumble")
        speeds = [round(float(r["entry_speed"]) * 3.6, 2) for r in data[start : depart + 1]]
        runs.append(
            {
                "choice": choice,
                "inputs": shot["inputs"],
                "cue": cue - start,
                "departure": depart - start,
                "keys": keys,
                "outcome": captions[code],
                "exit_kmh": speeds[-1],
                "sink_mps": float(hit["sink"]),
                "load": float(hit["load"]),
                "horizontal_kmh": speeds,
            }
        )
    require(len({(m["cue"], m["departure"]) for m in runs}) == 1, "Landings are out of sync")
    return runs, count


def render(folder, out):
    runs, count = measure(folder)
    # Preserve the actual time of all three landings and switch speeds
    # together when the two falls have both reached the meadow.
    ticks = list(range(SLOW)) + list(range(SLOW, count, 2))
    frames = (
        draw_frame(i, runs, [folder / f"study-{j * count + i:05d}.png" for j in range(3)]) for i in ticks
    )
    film(folder, out, W, H, PLAYBACK, frames, "Petalwake · Landing at speed")
    record = {
        "capture_hz": RATE,
        "playback_fps": PLAYBACK,
        "frames": len(ticks),
        "realtime_frame": SLOW,
        "bytes": out.stat().st_size,
        "trace_sha256": hashlib.sha256((folder / "flight.csv").read_bytes()).hexdigest(),
        "runs": runs,
    }
    out.with_suffix(".json").write_text(json.dumps(record, indent=2) + "\n")
    for run in runs:
        print(f"{run['choice']} at {run['exit_kmh']:.1f} km/h, {run['outcome']}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    render(args.folder, args.output)
