"""Compare two shipping builds with exactly the same 100 ms control inputs.

Capture the liftfilm study at 30 Hz with -NativeDetail -InspectEveryFrame.
Show consecutive game frames and the rider's vertical displacement measured
from the last tick before each keystroke. No poses are synthesised here.
"""

import argparse
import csv
from functools import lru_cache
from hashlib import sha256
import json
import math
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory

from PIL import Image, ImageDraw
from close_review import PINE, GOLD, PALE, PAPER, cine_font

HZ, WINDOW, LEAD, TAP = 30, 90, 34, 24
MINT = "#8ae6cc"
font = lru_cache(None)(cine_font)


def read(folder):
    def data(file):
        with (folder / file).open() as f:
            return list(csv.DictReader(f))

    info = (folder / "result.txt").read_text()
    if "build=Shipping" not in info or "r.ScreenPercentage=100" not in info:
        raise ValueError(f"Expected native shipping capture in {folder}")
    takes, rows = data("takes.csv"), data("flight.csv")
    if (len(takes) != 2 or len(rows) != 2 * (LEAD + WINDOW) + 1
            or len(list(folder.glob("study-*.png"))) != WINDOW * 2):
        raise ValueError("Incomplete capture")
    result = {"takes_sha256": sha256((folder / "takes.csv").read_bytes()).hexdigest(),
              "flight_sha256": sha256((folder / "flight.csv").read_bytes()).hexdigest(),
              "passes": []}
    for i, key in enumerate(("U", "Q")):
        take = takes[i]
        if (int(take["warmup"]) != LEAD or int(take["frames"]) != WINDOW
                or take["inputs"] != f"0:W|58:W{key}|61:W"):
            raise ValueError("Unexpected controls")
        start = i * (LEAD + WINDOW) + LEAD
        run = rows[start:start + WINDOW]
        base = float(run[TAP - 1]["z"])
        heights, camera = [], []
        for j, r in enumerate(run):
            if (int(r["take"]) != i or int(r["frame"]) != start+j+1
                    or abs(float(r["t"]) - (start+j+1)/HZ) > .00055):
                raise ValueError("Capture clock changed")
            heights.append(round(float(r["z"]) - base, 3))
            camera.append(round(float(r["cam_pitch"]) - float(run[TAP-1]["cam_pitch"]), 3))
        if not all(map(math.isfinite, heights + camera)):
            raise ValueError("Invalid height or camera samples")
        result["passes"].append({"key": "Space" if not i else "Q",
                                 "height_m": heights, "camera_change_deg": camera})
    return result


def slate(directories, readings, take, j):
    canvas = Image.new("RGB", (1920, 820), PINE)
    draw = ImageDraw.Draw(canvas)
    key = "Space" if take == 0 else "Q"
    title = "A tap to climb" if take == 0 else "A tap to dive"
    draw.text((39, 47), title, fill=PAPER, font=font("Georgia", 48), anchor="lm")
    draw.text((1881, 48), "P E T A L W A K E     /     F L I G H T", fill=GOLD,
              font=font("Arial Bold", 22), anchor="rm")
    pressed = TAP <= j < TAP+3
    draw.rounded_rectangle((802, 25, 918, 72), radius=10, fill=MINT if pressed else "#314e50")
    draw.text((860, 49), key, font=font("Arial Bold", 28), fill=PINE if pressed else PAPER, anchor="mm")
    draw.text((939, 49), "100 ms at cruise", font=font("Arial", 26), fill=PALE, anchor="lm")
    x = 39 + round(1842 * j / (WINDOW - 1))
    draw.line((39, 96, 1881, 96), fill="#395357", width=3)
    draw.rectangle((536, 91, 597, 100), fill=GOLD)
    draw.ellipse((x-7, 89, x+7, 103), fill=PAPER)
    for col, (folder, label, color, run) in enumerate(zip(
            directories, ("Earlier build", "Gradual controls"), (GOLD, MINT), readings)):
        left = col * 960
        with Image.open(folder / f"study-{take * WINDOW + j:05d}.png") as frame:
            if abs(frame.width / frame.height - 16 / 9) > .004:
                raise ValueError("Expected widescreen capture")
            canvas.paste(frame.convert("RGB").resize((960, 540), Image.Resampling.LANCZOS), (left, 119))
        draw.text((left+38, 705), label, font=font("Arial Bold", 32), anchor="lm", fill=color)
        heights = run["passes"][take]["height_m"]
        val = heights[j] if j >= TAP else 0.
        display = f"{val:+.2f} m".replace("-", "−") if abs(val) >= .005 else "0.00 m"
        draw.text((left+921, 705), display, fill=PAPER, font=font("Georgia", 41), anchor="rm")
        origin = 795 if take == 0 else 747
        def graph(k):
            return left+39+round(882*k/(WINDOW-1)), origin-round(15*heights[k])
        draw.line((left+39, origin, left+921, origin), fill="#426064", width=2)
        if j >= TAP:
            pts = [graph(k) for k in range(TAP-1, j+1)]
            draw.line(pts, fill=color, width=4, joint="curve")
            a, b = pts[-1]
            draw.ellipse((a-5,b-5,a+5,b+5), fill=color)
    draw.rectangle((958, 119, 961, 800), fill=PINE)
    return canvas


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("earlier", type=Path)
    p.add_argument("current", type=Path)
    p.add_argument("movie", type=Path)
    args = p.parse_args()
    folders = (args.earlier, args.current)
    before, after = readings = [read(folder) for folder in folders]
    if before["takes_sha256"] != after["takes_sha256"]:
        raise ValueError("Mismatched inputs")
    if any(abs(r["height_m"][j]) > .01 for r in readings[0]["passes"] + readings[1]["passes"]
           for j in range(TAP)):
        raise ValueError("Broom still rising before tap")
    for take, sign in enumerate([1, -1]):
        for run in readings:
            if run["passes"][take]["height_m"][-1] * sign <= .01:
                raise ValueError("Key did not move the broom in the intended direction")
    args.movie.parent.mkdir(parents=True, exist_ok=True)
    receipt = args.movie.with_suffix(".json")
    if args.movie.exists() or receipt.exists():
        raise FileExistsError("Choose a new name for this edit")
    with TemporaryDirectory(dir=args.movie.parent) as work:
        film = Path(work) / "Height.mp4"
        cmd = [
            "ffmpeg", "-nostdin", "-v", "error", "-f", "rawvideo", "-pix_fmt", "rgb24",
            "-s:v", "1920x820", "-r", str(HZ), "-i", "-", "-an", "-filter_threads", "2",
            "-vf", "scale=in_range=full:out_range=limited:out_color_matrix=bt709,format=yuv420p",
            "-c:v", "libx264", "-preset", "fast", "-crf", "15", "-threads", "6",
            "-color_primaries", "bt709", "-colorspace", "bt709", "-color_trc", "bt709",
            "-movflags", "+faststart", "-metadata", "title=Petalwake · Height control", str(film)
        ]
        with subprocess.Popen(cmd, stdin=subprocess.PIPE) as process:
            for take in range(2):
                for j in range(WINDOW):
                    process.stdin.write(slate(folders, readings, take, j).tobytes())
            process.stdin.close()
            if process.wait():
                raise RuntimeError("Encoding failed")
        n = int(subprocess.check_output(["ffprobe", "-v", "error", "-select_streams", "v:0",
            "-count_frames", "-show_entries", "stream=nb_read_frames", "-of", "csv=p=0", str(film)]))
        if n != 2 * WINDOW:
            raise ValueError("Incomplete edit")
        info = {"frames": n, "fps": HZ, "input_ms": 100, "first_key_tick": TAP,
                "height_reference": "Last frame before the key press",
                "earlier": before, "current": after, "movie_sha256": sha256(film.read_bytes()).hexdigest()}
        receipt.write_text(json.dumps(info, indent=2) + "\n")
        film.rename(args.movie)
    for d in readings:
        print([f"{r['key']} {r['height_m'][-1]:+.3f} m" for r in d['passes']])


if __name__ == "__main__":
    main()
