"""Append a six-key control strip to the uncut chase-camera flight.

Example from the project root
    PETAL_SCENE=flightkeys WIDTH=1600 HEIGHT=900 bash Tools/Motion/reel.sh Saved/Tests/Tilt
The game frames and stereo mix stay at 60 Hz. Only the telemetry strip is drawn here.
"""

import argparse
import csv
import hashlib
import itertools
import json
import subprocess
import wave
from bisect import bisect_right
from functools import lru_cache
from pathlib import Path
from tempfile import TemporaryDirectory

from close_review import GOLD, PALE, PAPER, PINE, cine_font
from PIL import Image, ImageDraw

HZ, W, H = 60, 1600, 158
MINT, SLATE, RULE = "#91e1cd", "#23444a", "#395b60"
KEYS = (
    ("_", "Space", "Forward", 147),
    ("S", "S", "Tilt up", 109),
    ("W", "W", "Tilt down", 109),
    ("A", "A", "Bank left", 109),
    ("D", "D", "Bank right", 109),
    ("Q", "Q", "Brake", 109),
)
font = lru_cache(None)(cine_font)


def check(ok, message):
    if not ok:
        raise ValueError(message)


def flight(folder):
    receipt = dict(
        line.split("=", 1) for line in (folder / "result.txt").read_text().splitlines()
    )
    check(
        receipt["build"] == "Shipping"
        and receipt["desktop_input_frames"] == "0"
        and receipt["r.ScreenPercentage"] == "100",
        "Use the native offscreen Shipping build",
    )
    with (folder / "takes.csv").open() as stream:
        (shot,) = csv.DictReader(stream)
    with (folder / "flight.csv").open() as stream:
        trace = list(csv.DictReader(stream))
    start, n = int(shot["warmup"]), int(shot["frames"])
    check(
        n == int(receipt["study"]) == len(list(folder.glob("study-*.png"))),
        "Missing pictures",
    )
    check(len(trace) == n + start + 1, "Incomplete flight")
    with wave.open(str(folder / "wind.wav")) as sound:
        check(
            sound.getnchannels() == 2
            and sound.getframerate() == 48000
            and sound.getnframes() == n * 800,
            "Mix and picture length differ",
        )
    keys = [pulse.split(":@") for pulse in shot["inputs"].split("|")]
    times = [int(t) for t, _ in keys]
    held = [keys[bisect_right(times, i) - 1][1] for i in range(start, start + n)]
    run = trace[start : start + n]
    for i, row in enumerate(run):
        check(
            int(row["frame"]) == start + i + 1
            and int(row["take"]) == 0
            and abs(float(row["t"]) * HZ - (start + i + 1)) < 0.04,
            "Unexpected cut or time step",
        )
        check(int(row["travel"]) == 0 and not int(row["crashes"]), "Flight interrupted")
    angle = [float(row["pitch"]) for row in run]
    speed = [float(row["speed"]) * 3.6 for row in run]
    check(
        max(speed) > 89.0 and speed[0] < 1.0 and speed[-1] < 1.0,
        "Missing thrust or brake",
    )
    check(
        max(float(q["roll"]) for q in run) > 18.0
        and min(float(q["roll"]) for q in run) < -18.0,
        "Did not bank both ways",
    )
    moves = []
    for i, (tick, pressed) in enumerate(keys):
        if not ("S" in pressed or "W" in pressed):
            continue
        first, last, until = (t - start for t in times[i : i + 3])
        sign = 1 if "S" in pressed else -1
        curve = [sign * x for x in angle[first:until]]
        check(
            min(curve) >= -0.1 and abs(curve[-1]) < 0.6,
            "Overshoot or unfinished release",
        )
        rise, decay = curve[: last - first], curve[last - first - 1 :]
        check(
            all(a <= b + 0.025 for a, b in itertools.pairwise(rise)),
            "Angle fell while holding",
        )
        check(
            all(a >= b - 0.025 for a, b in itertools.pairwise(decay)),
            "Release reversed",
        )
        if last - first == 6:
            check(0.05 < max(curve) < 1.2, "100 ms correction too large")
        else:
            check(last - first > HZ and max(curve) > 25.0, "Incomplete hold")
        moves.append(
            {
                "key": "S" if sign == 1 else "W",
                "hold_ms": round(1000 * (last - first) / HZ),
                "peak_deg": sign * max(curve),
                "final_deg": sign * curve[-1],
            }
        )
    check([m["key"] for m in moves] == ["S", "S", "W"], "Missing tap, climb or dive")
    stats = {
        "frames": n,
        "fps": HZ,
        "input": shot["inputs"],
        "pitch": moves,
        "top_kmh": round(max(speed), 2),
        "stopped_kmh": round(speed[-1], 2),
        "telemetry_sha256": hashlib.sha256(
            (folder / "flight.csv").read_bytes()
        ).hexdigest(),
    }
    return held, speed, angle, stats


def strip(held, speed, pitch, frame):
    # Draw at double size, then antialias the type and one-pixel trace.
    canvas = Image.new("RGB", (2 * W, 2 * H), PINE)
    d = ImageDraw.Draw(canvas)

    def label(x, y, words, size=22, ink=PALE, style="Arial", anchor="mm"):
        d.text(
            (2 * x, 2 * y), words, anchor=anchor, fill=ink, font=font(style, 2 * size)
        )

    def line(a, b, color, width=1):
        d.line([tuple(2 * i for i in p) for p in (a, b)], fill=color, width=2 * width)

    x = 34
    for char, name, action, w in KEYS:
        active = char in held[frame]
        ink = GOLD if char in "SW" else MINT
        d.rounded_rectangle(
            (2 * x, 52, (x + w) * 2, 184),
            radius=22,
            fill=ink if active else SLATE,
            outline=ink if active else RULE,
            width=2,
        )
        label(x + w / 2, 59, name, 31, PINE if active else PAPER, "Arial Bold")
        label(x + w / 2, 119, action, 20, ink if active else PALE)
        x += w + 13
    line((827, 25), (827, H - 25), RULE)
    label(932, 41, "Speed", 21)
    label(932, 91, str(round(speed[frame])), 45, PAPER, "Georgia")
    label(932, 128, "km/h", 17)
    line((1033, 25), (1033, H - 25), RULE)
    label(1076, 43, "Broom pitch", 21, PALE, anchor="lm")
    value = pitch[frame]
    text = f"{value:+.1f}°".replace("-", "−") if abs(value) >= 0.05 else "0.0°"
    label(1075, 99, text, 39, PAPER, "Georgia", "lm")
    x0, x1, mid = 1247, W - 42, H / 2
    line((x0, mid), (x1, mid), RULE)
    for x in range(x0, x1, 52):
        line((x, mid - 3), (x, mid + 3), PALE)
    points = []
    for k in range(max(frame - 310, 0), frame + 1):
        x = x1 - frame + k
        y = mid - pitch[k] * 1.07
        points.append((2 * x, 2 * y))
        if "W" in held[k] or "S" in held[k]:
            line((x, H - 20), (x, H - 17), GOLD)
    if len(points) > 1:
        d.line(points, fill=MINT, width=6, joint="curve")
    x, y = points[-1]
    d.ellipse((x - 11, y - 11, x + 11, y + 11), fill=GOLD)
    return canvas.resize((W, H), Image.Resampling.LANCZOS)


def render(folder, out):
    held, speed, pitch, stats = flight(folder)
    n = len(pitch)
    out.parent.mkdir(exist_ok=True, parents=True)
    with TemporaryDirectory(dir=folder) as scratch:
        # Match the game's exact clock. Millisecond timestamps can put
        # the strip one frame ahead of the PNGs when stacked at 60 Hz.
        band = Path(scratch) / "keys.nut"
        with subprocess.Popen(
            [
                "ffmpeg",
                "-v",
                "error",
                "-f",
                "rawvideo",
                "-pix_fmt",
                "rgb24",
                "-s",
                f"{W}x{H}",
                "-r",
                str(HZ),
                "-i",
                "-",
                "-threads",
                "3",
                "-c:v",
                "ffv1",
                str(band),
            ],
            stdin=subprocess.PIPE,
        ) as process:
            for f in range(n):
                process.stdin.write(strip(held, speed, pitch, f).tobytes())
            process.stdin.close()
            check(process.wait() == 0, "Failed to draw input strip")
        rate = int(23300 * 8 * HZ / n) - 190
        for part in (1, 2):
            args = [
                "ffmpeg",
                "-y",
                "-v",
                "error",
                "-framerate",
                str(HZ),
                "-i",
                str(folder / "study-%05d.png"),
                "-i",
                str(band),
                "-i",
                str(folder / "wind.wav"),
                "-filter_complex",
                (
                    f"[1:v]settb=1/{HZ},setpts=N[strip];"
                    "[0:v]scale=1600:900:flags=lanczos,format=rgb24[play];"
                    "[play][strip]vstack=shortest=1,"
                    "scale=in_range=full:out_range=limited:out_color_matrix=bt709,format=yuv420p[v]"
                ),
                "-map",
                "[v]",
                "-threads",
                "9",
                "-c:v",
                "libx264",
                "-preset",
                "fast",
                "-b:v",
                f"{rate}k",
                "-pass",
                str(part),
                "-passlogfile",
                str(Path(scratch) / "pass"),
                "-color_primaries",
                "bt709",
                "-color_trc",
                "bt709",
                "-colorspace",
                "bt709",
            ]
            args += (
                ["-an", "-f", "null", "/dev/null"]
                if part == 1
                else [
                    "-map",
                    "2:a:0",
                    "-af",
                    f"afade=t=in:d=0.135,afade=t=out:st={n / HZ - 0.63}:d=0.62",
                    "-c:a",
                    "aac",
                    "-b:a",
                    "160k",
                    "-movflags",
                    "+faststart",
                    "-metadata",
                    "title=Petalwake · Flight controls",
                    str(out),
                ]
            )
            subprocess.run(args, check=True)
    check(out.stat().st_size < 25_000_000, "Video exceeds the sharing limit")
    subprocess.run(
        ["ffmpeg", "-v", "error", "-xerror", "-i", str(out), "-f", "null", "-"],
        check=True,
    )
    metadata = json.loads(
        subprocess.check_output(
            [
                "ffprobe",
                "-v",
                "error",
                "-of",
                "json",
                "-show_entries",
                "stream=codec_type,nb_frames,avg_frame_rate,duration,start_time",
                str(out),
            ]
        )
    )
    streams = {s["codec_type"]: s for s in metadata["streams"]}
    video = streams["video"]
    check(
        int(video["nb_frames"]) == n and video["avg_frame_rate"] == f"{HZ}/1",
        "Video frame mismatch",
    )
    for track in (video, streams["audio"]):
        check(
            float(track["start_time"]) == 0.0
            and abs(float(track["duration"]) - n / HZ) < 0.001,
            "Telemetry, flight and audio must share a clock",
        )
    stats["bytes"] = out.stat().st_size
    out.with_suffix(".json").write_text(json.dumps(stats, indent=2) + "\n")
    print(json.dumps(stats))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    render(args.folder, args.output)
