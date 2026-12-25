"""Compare four approaches at one fifth speed, synced by the actual collision.

Film with PETAL_SCENE=bracing WIDTH=1088 HEIGHT=816 bash Tools/Motion/reel.sh
Each pane advances one captured simulation tick per frame. The comparison is silent.
"""

import argparse
import csv
import hashlib
import json
import math
from functools import lru_cache
from pathlib import Path

from close_review import GOLD, PALE, PAPER, PINE, cine_font
from comparison import film, require
from PIL import Image, ImageDraw

CAPTURE, PLAYBACK = 120, 24
LEAD, FOLLOW = 40, 104
N = LEAD + FOLLOW
W, H, TOP, FOOT = 1920, 720, 82, 84
HEIGHT = H + TOP + FOOT
MINT, RULE = "#93e0cd", "#456669"
TITLES = {5: "Meadow dive", 6: "Rising bank", 7: "Head-on collision", 8: "Glancing impact"}
font = lru_cache(None)(cine_font)


def measure(folder, chosen):
    result = dict(line.split("=", 1) for line in (folder / "result.txt").read_text().splitlines())
    require(
        result["build"] == "Shipping" and result["desktop_input_frames"] == "0", "Use an offscreen package"
    )
    require(result["r.ScreenPercentage"] == "100", "Select native detail")
    with (folder / "flight.csv").open() as stream:
        trace = list(csv.DictReader(stream))
    with (folder / "takes.csv").open() as stream:
        shots = list(csv.DictReader(stream))
    first, image = 0, 0
    reels = {}
    for i, shot in enumerate(shots):
        lead, length = int(shot["warmup"]), int(shot["frames"])
        data = trace[first : first + lead + length]
        if i in chosen:
            require(
                all(
                    int(q["take"]) == i
                    and int(q["frame"]) == first + j + 1
                    and abs(float(q["t"]) * CAPTURE - (first + j + 1)) < 0.065
                    for j, q in enumerate(data)
                ),
                "Mixed inputs or wrong capture rate",
            )
            frame = next(j for j, q in enumerate(data) if int(q["crashes"]))
            start = frame - LEAD
            hit = data[frame]
            kind = int(hit["arrival"])
            require(kind not in reels and kind in TITLES, f"Unexpected reaction in take {i}")
            require(start >= lead and frame + FOLLOW <= len(data), "Missing lead or tail at collision")
            require(int(hit["travel"]) == 1 and int(data[frame - 1]["travel"]) == 0, "Missing separation")
            pose = next(
                j
                for j, q in enumerate(data[:frame])
                if float(q["precontact"]) >= 0.10 and int(q["hazard"]) == kind
            )
            fall = next(j for j, q in enumerate(data) if int(q["travel"]) == 3)
            require(pose < frame < fall < frame + FOLLOW, "Unexpected order of motion")
            slope = math.degrees(math.acos(max(-1.0, min(1.0, float(hit["wall_nz"])))))
            reels[kind] = {
                "scene": TITLES[kind],
                "first_image": image + start - lead,
                "take": i,
                "pose_tick": pose,
                "hit_tick": frame,
                "fall_tick": fall,
                "slope_deg": round(slope, 1),
                "normal_speed_m_s": float(hit["normal_speed"]),
                "inputs": shot["inputs"],
            }
        first += lead + length
        image += length
    require(
        len(trace) == first + 1
        and int(result["study"]) == image
        and len(list(folder.glob("study-*.png"))) == image,
        "Incomplete film",
    )
    require(set(reels) == set(TITLES), "Missing a contact angle")
    return reels


def frame(folder, a, b, i):
    board = Image.new("RGB", (W, HEIGHT), PINE)
    draw = ImageDraw.Draw(board)

    def label(x, y, text, size, color=PALE, style="Arial", anchor="lm"):
        draw.text((x, y), text, anchor=anchor, fill=color, font=font(style, size))

    for j, take in enumerate((a, b)):
        x = j * (W // 2)
        path = folder / f"study-{take['first_image'] + i:05d}.png"
        with Image.open(path) as src:
            require(3 * src.width == 4 * src.height, "Expected 4 by 3 film")
            board.paste(src.convert("RGB").resize((W // 2, H), Image.Resampling.LANCZOS), (x, TOP))
        label(x + 34, 39, take["scene"], 37, PAPER, "Georgia")
        delta = take["hit_tick"] + i - LEAD
        if delta < take["pose_tick"]:
            tag, color = "Approach", PALE
        elif delta < take["hit_tick"]:
            tag, color = "Brace", MINT
        elif delta < take["fall_tick"]:
            tag, color = "Impact", GOLD
        else:
            tag, color = "Tumble", PAPER
        label(x + W // 2 - 35, 43, tag, 26, color, "Arial Bold", "rm")
    draw.line([(W // 2, 18), (W // 2, TOP + H)], fill=PINE, width=4)
    draw.line([(W // 2, 18), (W // 2, TOP - 18)], fill=RULE, width=2)
    y = HEIGHT - FOOT // 2
    label(34, y, "P E T A L W A K E", 20, GOLD, "Arial Bold")
    label(268, y, "1/5 speed", 24)
    lo, hi = 486, 1529
    x = lo + (hi - lo) * i / (N - 1)
    contact = lo + (hi - lo) * LEAD / (N - 1)
    draw.line((lo, y, hi, y), fill=RULE, width=3)
    draw.line((lo, y, x, y), fill=MINT, width=4)
    draw.line((contact, y - 15, contact, y + 15), fill=GOLD, width=3)
    draw.ellipse((x - 9, y - 9, x + 9, y + 9), fill=GOLD if i == LEAD else PAPER)
    time = abs(i - LEAD) / CAPTURE
    stamp = "Impact" if i == LEAD else f"{time:.2f} s {'before' if i < LEAD else 'after'} impact"
    label(W - 34, y, stamp, 25, PAPER, "Arial", "rm")
    return board


def render(folder, out, chosen):
    reels = measure(folder, chosen)
    pair = ((5, 6), (7, 8))
    frames = (frame(folder, reels[left], reels[right], i) for left, right in pair for i in range(N))
    film(folder, out, W, HEIGHT, PLAYBACK, frames, "Petalwake · Bracing for impact")
    record = {
        "capture_hz": CAPTURE,
        "playback_fps": PLAYBACK,
        "frames": 2 * N,
        "impact_frame_in_pair": LEAD,
        "bytes": out.stat().st_size,
        "shots": reels,
        "trace_sha256": hashlib.sha256((folder / "flight.csv").read_bytes()).hexdigest(),
    }
    out.with_suffix(".json").write_text(json.dumps(record, indent=2) + "\n")
    print(f"{len(reels)} impacts, {2 * N} frames at {PLAYBACK} fps")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--takes", type=int, nargs=4, default=(0, 1, 2, 3))
    args = parser.parse_args()
    render(args.folder, args.output, args.takes)
