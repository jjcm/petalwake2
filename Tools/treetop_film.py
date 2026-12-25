"""Cut matching offscreen flights with live profiles from the recorded positions.

python3 Tools/treetop_film.py Earlier Later Proof/Tests/Treetops.mp4
Both folders must contain the Shipping canopyfilm study at 30 Hz, with -MixProof.
Use --camera with matched glides to isolate the pitch near the four-second mark.
"""

import argparse
import csv
import itertools
import json
import math
import subprocess
import tempfile
import wave
from array import array
from functools import cache
from pathlib import Path

from check_reel import require, verify_edits
from PIL import Image, ImageDraw, ImageFont
from studies import write

HZ = 30
SAMPLES = 48000 // HZ
W, H = 1920, 540
TOP, BOTTOM = 90, 224
INK, TEXT, FAINT = "#10282a", "#faf0d8", "#bbd0c8"
CORN, MINT = "#ffbf77", "#86eed6"
EARTH, WOOD = "#776a51", "#34786c"
# Source take, first image within the take, end trim, place, flight mode.
CUTS = (
    (0, 0, 18, "Riverside woods", "Cruise"),
    (4, 2, 22, "A single pine", "Slow flight"),
    (5, 0, 0, "Fir Hollow", "Cruise"),
    (3, 0, 20, "Gull Point", "Cruise"),
    (1, 12, 0, "The high forest", "Full speed"),
)


def recording(folder):
    with tempfile.TemporaryDirectory() as preview:
        write("canopyfilm", Path(preview))
        require(
            (folder / "takes.csv").read_bytes() == (Path(preview) / "takes.csv").read_bytes(),
            "The two builds must use the original camera and key timings",
        )
    receipt = dict(s.split("=", 1) for s in (folder / "result.txt").read_text().splitlines())
    require(
        receipt["build"] == "Shipping" and receipt["desktop_input_frames"] == "0",
        "Expected a packaged, offscreen flight",
    )
    with (folder / "takes.csv").open() as stream:
        shots = list(csv.DictReader(stream))
    first, total, result = 0, 0, []
    with (folder / "flight.csv").open() as stream:
        trace = csv.DictReader(stream)
        for i, shot in enumerate(shots):
            n, skip = int(shot["frames"]), int(shot["warmup"])
            rows = list(itertools.islice(trace, skip + n))
            require(len(rows) == n + skip, "Short flight")
            path = []
            for j, row in enumerate(rows):
                total += 1
                require(
                    int(row["take"]) == i and abs(float(row["t"]) - total / HZ) <= 0.00055, "Bad sample time"
                )
                if j < skip:
                    continue
                x, y, z, agl, cover, speed = map(
                    float, (row[k] for k in ("x", "y", "z", "agl", "cover", "speed"))
                )
                d = math.hypot(x - float(shot["x"]), y - float(shot["y"]))
                require(cover > 0.36 and float(row["cam_clear"]) > 0.21, "Contact during comparison")
                require(not path or path[-1][0] < d, "Expected a forward pass")
                path.append((d, z, z - agl, z - cover, speed * 3.6, float(row["cam_pitch"]), float(row["cam_clear"])))
            result.append((first, path))
            first += n
        require(len(list(trace)) == 1, "Extra frames after the last flight")
    require(len(list(folder.glob("study-*.png"))) == first, "Unexpected frame total")
    return result


@cache
def face(size, style="medium"):
    if style == "book":
        return ImageFont.truetype("/System/Library/Fonts/Palatino.ttc", size)
    return ImageFont.truetype(
        "/System/Library/Fonts/Avenir Next.ttc", size, index={"medium": 5, "bold": 2, "heavy": 0}[style]
    )


def label(draw, xy, text, size, fill=TEXT, style="medium", anchor="lm"):
    draw.text(xy, text, fill, font=face(size, style), anchor=anchor)


def charts(paths, number, place, pace):
    # Both sides share a metre scale. Each marker follows its own broom.
    # The two riders may be different distances along the path at a given time.
    strip = Image.new("RGB", (W, TOP + BOTTOM), INK)
    pen = ImageDraw.Draw(strip)
    label(pen, (36, 47), f"{number:02d}   /   {len(CUTS):02d}", 22, CORN, "bold")
    label(pen, (156, 47), place, 46, TEXT, "book")
    label(pen, (W - 34, 46), pace, 30, TEXT, "bold", "rm")
    label(pen, (W / 2, 46), "P E T A L W A K E", 23, CORN, "heavy", "mm")
    pen.line([(W // 2, TOP), (W // 2, TOP + BOTTOM)], "#345254", 2)
    x0 = min(p[0][0] for p in paths)
    x1 = max(p[-1][0] for p in paths)
    low = min(v[2] for p in paths for v in p) - 2
    high = max(v[1] for p in paths for v in p) + 1
    sx, sy = (W // 2 - 134) / (x1 - x0), (BOTTOM - 94) / (high - low)
    tracks = []
    for side, (path, name, colour) in enumerate(zip(paths, ("Earlier build", "With smoothing"), (CORN, MINT))):
        left = side * W // 2
        label(pen, (left + 34, TOP + 35), name, 34, colour, "bold")
        # Render the static curves at double resolution for anti-aliasing.
        graph = Image.new("RGB", (W, (BOTTOM - 64) * 2), INK)
        ink = ImageDraw.Draw(graph)

        def point(d, z):
            return (round(92 + (d - x0) * sx), round(BOTTOM - 89 - (z - low) * sy))

        sky = [point(d, z) for d, z, *_ in path]
        tracks.append([(left + x, TOP + 64 + y) for x, y in sky])
        for key, shade in ((3, WOOD), (2, EARTH)):
            edge = [point(row[0], row[key]) for row in path]
            a, b = edge[0][0], edge[-1][0]
            outline = [(a, BOTTOM - 89)] + edge + [(b, BOTTOM - 89)]
            ink.polygon([(2 * x, 2 * y) for x, y in outline], fill=shade)
        ink.line([(2 * x, 2 * y) for x, y in sky], colour, width=8, joint="curve")
        strip.paste(graph.resize((W // 2, BOTTOM - 64), Image.Resampling.LANCZOS), (left, TOP + 64))
        axis_x = left + 75
        axis_y = TOP + BOTTOM - 25
        label(pen, (axis_x - 14, round(axis_y - 5 * sy)), "10 m", 20, FAINT, "medium", "rm")
        pen.line((axis_x, axis_y, axis_x, round(axis_y - 10 * sy)), FAINT, 2)
        for y in (axis_y, round(axis_y - 10 * sy)):
            pen.line((axis_x - 5, y, axis_x + 5, y), FAINT, 2)
        pen.line((left + 350, TOP + 35, left + 387, TOP + 35), colour, 4)
        label(pen, (left + 399, TOP + 35), "Broom", 23)
        landmark = {"Fir Hollow": "Roofs", "Gull Point": "Tower"}.get(place, "Trees")
        for offset, shade, words in ((503, EARTH, "Terrain"), (655, WOOD, landmark)):
            pen.rectangle((left + offset, TOP + 26, left + offset + 18, TOP + 44), shade)
            label(pen, (left + offset + 29, TOP + 35), words, 23, FAINT)
    for j in range(len(paths[0])):
        frame = strip.copy()
        draw = ImageDraw.Draw(frame)
        for side, colour in enumerate((CORN, MINT)):
            x, y = tracks[side][j]
            draw.line((x, y, x, TOP + BOTTOM - 25), "#dceaeb", 2)
            draw.ellipse((x - 11, y - 11, x + 11, y + 11), INK, colour, 3)
            draw.ellipse((x - 5, y - 5, x + 5, y + 5), TEXT)
            speed = round(paths[side][j][4])
            label(draw, ((side + 1) * W // 2 - 31, TOP + 35), f"{speed} km/h", 26, TEXT, "bold", "rm")
        yield frame


def lens_comparison(paths):
    # The old boom kicks as the tallest tree passes beneath the rider.
    # This is a comparison of cameras, so require the same physical flight.
    old, new = paths
    require(len(old) == len(new) == 273, "Missing frames from the riverside glide")
    require(all(a[:5] == b[:5] for a, b in zip(old, new)), "The flight paths differ")
    start, end = round(HZ * 3.9), round(HZ * 4.1)

    def measures(path):
        angles = [p[5] for p in path]
        crest = angles[start : end + 1]
        return {
            "pitch_start_deg": crest[0],
            "pitch_end_deg": crest[-1],
            "pitch_drop_deg": round(crest[0] - crest[-1], 3),
            "peak_pitch_speed_deg_s": round(HZ * max(abs(b - a) for a, b in itertools.pairwise(crest)), 3),
            "full_take_peak_pitch_speed_deg_s": round(
                HZ * max(abs(b - a) for a, b in itertools.pairwise(angles)), 3
            ),
            "minimum_camera_clearance_m": min(p[6] for p in path),
        }

    before, after = measures(old), measures(new)
    require(before["pitch_drop_deg"] > 9., "Use the earlier glide with the abrupt camera tilt")
    require(
        0 < after["pitch_drop_deg"] < 2.5 and after["full_take_peak_pitch_speed_deg_s"] < 30,
        "Sudden tilt in the riverside chase",
    )
    return {
        "location": "Riverside woods",
        "seconds": [start / HZ, end / HZ],
        "frames_compared": len(old),
        "rate_hz": HZ,
        "matching_flight": "Identical distance, height, terrain, obstacles and speed at each recorded sample",
        "height_gain_m": round(old[end][1] - old[start][1], 3),
        "previous": before,
        "revised": after,
    }


def camera_charts(paths, number, place, pace):
    """Draw the unfiltered in-game lens pitch on the same scale on both sides."""
    colours = (CORN, MINT)
    w = W // 2
    strip = Image.new("RGB", (W, TOP + BOTTOM), INK)
    pen = ImageDraw.Draw(strip)
    label(pen, (36, 47), place, 45, TEXT, "book")
    label(pen, (w, 46), "P E T A L W A K E", 23, CORN, "heavy", "mm")
    pen.line((w, TOP, w, TOP + BOTTOM), "#345254", 2)
    marks = []
    n = len(paths[0])
    for side, (path, name, colour) in enumerate(zip(paths, ("Previous camera", "Revised camera"), colours)):
        left = side * w
        label(pen, (left + 35, TOP + 34), name, 33, colour, "bold")
        label(pen, (left + w - 154, TOP + 35), "Camera pitch", 24, FAINT, anchor="rm")
        # The highlighted band spans exactly 3.90 to 4.10 seconds.
        plot = Image.new("RGB", (2 * (w - 137), 260), INK)
        ink = ImageDraw.Draw(plot)
        x0, y0 = left + 97, TOP + 67

        def x(j):
            return round(j * (plot.width - 2) / (n - 1))

        def y(degrees):
            return round(10 * (7.5 - degrees))

        ink.rectangle((x(117), 0, x(123), plot.height), "#2b4747")
        for angle in (5, 0, -10):
            label(pen, (x0 - 16, y0 + y(angle) / 2), f"{angle}°", 21, FAINT, anchor="rm")
            ink.line((0, y(angle), plot.width, y(angle)), "#53716c" if not angle else "#294343", 2)
        points = [(x(j), y(row[5])) for j, row in enumerate(path)]
        require(all(0 <= h < plot.height for _, h in points), "Camera pitch outside chart")
        ink.line(points, colour, width=7, joint="curve")
        strip.paste(plot.resize((plot.width // 2, plot.height // 2), Image.Resampling.LANCZOS), (x0, y0))
        marks.append([(x0 + px // 2, y0 + py // 2) for px, py in points])
        label(pen, (x0 + x(120) // 2, TOP + BOTTOM - 16), "4 s", 20, TEXT, "bold", "mm")
    for j in range(n):
        panel = strip.copy()
        pen = ImageDraw.Draw(panel)
        label(pen, (W - 34, 46), f"Real time    {j / HZ:.2f} s", 29, TEXT, "bold", "rm")
        for side, colour in enumerate(colours):
            a, b = marks[side][j]
            pen.line((a, TOP + 67, a, TOP + 197), "#c0d6d3", 2)
            pen.ellipse((a - 10, b - 10, a + 10, b + 10), INK, colour, 3)
            pen.ellipse((a - 4, b - 4, a + 4, b + 4), TEXT)
            label(pen, ((side + 1) * w - 36, TOP + 35), f"{paths[side][j][5]:.1f}°", 28, TEXT, "bold", "rm")
        yield panel


def soundtrack(folder, edits, destination):
    # Use the new flight's stereo mix, with short ramps at the picture cuts.
    with wave.open(str(folder / "wind.wav")) as src, wave.open(str(destination), "wb") as out:
        require((src.getnchannels(), src.getsampwidth(), src.getframerate()) == (2, 2, 48000), "Wrong format")
        out.setparams(src.getparams())
        for number, (start, paths, _, _) in enumerate(edits):
            src.setpos(start * SAMPLES)
            frames = len(paths[0]) * SAMPLES
            pcm = array("h", src.readframes(frames))
            require(len(pcm) == frames * 2, "Truncated flight audio")
            for i, duration in enumerate((0.10, 0.70 if number == len(edits) - 1 else 0.16)):
                length = int(duration * 48000)
                for j in range(length):
                    k = 2 * (j if not i else frames - j - 1)
                    w = 0.5 - 0.5 * math.cos(math.pi * j / length)
                    pcm[k], pcm[k + 1] = round(w * pcm[k]), round(w * pcm[k + 1])
            out.writeframes(pcm)


def prepare(folders, temp, camera=False):
    sources = [recording(folder) for folder in folders]
    edits, offset = [], 0
    cuts = CUTS[:1] if camera else CUTS
    for index, skip, trim, place, pace in cuts:
        first = sources[0][index][0] + skip
        length = len(sources[0][index][1]) - skip - trim
        paths = [s[index][1][skip : skip + length] for s in sources]
        require(len(paths[0]) == len(paths[1]) == length, "Different cut lengths")
        # Give the encoder a continuous sequence of links to the original
        # pictures. No resampling, time warping or optical flow.
        for j in range(length):
            for side, src in enumerate(folders):
                take = src / f"study-{first + j:05d}.png"
                require(take.is_file(), "Missing " + str(take))
                (temp / f"{side}-{offset + j:05d}.png").symlink_to(take.resolve())
        edits.append((first, paths, place, pace))
        offset += length
    soundtrack(folders[1], edits, temp / "mix.wav")
    return edits


def produce(folder, edits, output, camera=False):
    graph = (
        f"[0:v]split=2[upper][lower];[upper]crop={W}:{TOP}:0:0[top];"
        f"[lower]crop={W}:{BOTTOM}:0:{TOP}[bottom];"
        "[1:v]scale=960:540:flags=lanczos,format=rgb24,setsar=1[before];"
        "[2:v]scale=960:540:flags=lanczos,format=rgb24,setsar=1[after];"
        "[before][after]hstack,drawbox=x=959:y=0:w=2:h=ih:color=0x10282a:t=fill[video];"
        "[top][video][bottom]vstack=inputs=3,"
        "scale=in_range=full:out_range=limited:out_color_matrix=bt709,format=yuv420p[compare]"
    )
    encoding = [
        "ffmpeg",
        "-y",
        "-nostdin",
        "-loglevel",
        "error",
        "-xerror",
        "-f",
        "rawvideo",
        "-video_size",
        f"{W}x{TOP + BOTTOM}",
        "-framerate",
        str(HZ),
        "-pix_fmt",
        "rgb24",
        "-i",
        "pipe:0",
    ]
    for side in (0, 1):
        encoding += ["-framerate", str(HZ), "-threads", "3", "-i", str(folder / f"{side}-%05d.png")]
    encoding += [
        "-i",
        str(folder / "mix.wav"),
        "-filter_complex",
        graph,
        "-map",
        "[compare]",
        "-map",
        "3:a",
        "-c:v",
        "libx264",
        "-threads",
        "10",
        "-crf",
        "20" if camera else "16",
        "-preset",
        "medium",
        "-color_primaries",
        "bt709",
        "-color_trc",
        "bt709",
        "-colorspace",
        "bt709",
        "-c:a",
        "aac",
        "-b:a",
        "192k",
        "-movflags",
        "+faststart",
        "-metadata",
        "title=Petalwake • Riverside camera" if camera else "title=Petalwake • Flying over the trees",
        "-metadata",
        "comment=Real-time Mac flights with identical controls. Profiles sampled from each game.",
        str(output),
    ]
    with subprocess.Popen(encoding, stdin=subprocess.PIPE) as proc:
        for number, (_, paths, place, pace) in enumerate(edits, 1):
            draw = camera_charts if camera else charts
            for strip in draw(paths, number, place, pace):
                proc.stdin.write(strip.tobytes())
        proc.stdin.close()
        if proc.wait():
            raise RuntimeError("Movie encoding failed")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("before", type=Path)
    parser.add_argument("after", type=Path)
    parser.add_argument("movie", type=Path)
    parser.add_argument("--camera", action="store_true", help="Isolate lens movement at Riverside")
    args = parser.parse_args()
    args.movie.parent.mkdir(exist_ok=True, parents=True)
    with tempfile.TemporaryDirectory(dir=args.movie.parent) as staging:
        folder = Path(staging)
        movie = folder / "comparison.mp4"
        edits = prepare((args.before, args.after), folder, args.camera)
        if args.camera:
            result = lens_comparison(edits[0][1])
        produce(folder, edits, movie, args.camera)
        lengths = [{"frames": len(c[1][0])} for c in edits]
        verify_edits(movie, lengths)
        info = json.loads(
            subprocess.check_output(["ffprobe", "-v", "error", "-show_streams", "-of", "json", movie])
        )
        video, audio = info["streams"]
        require((video["width"], video["height"]) == (W, H + TOP + BOTTOM), "Unexpected video size")
        require(video["r_frame_rate"] == "30/1" and audio["channels"] == 2, "Expected 30 Hz with stereo audio")
        require(abs(float(video["duration"]) - float(audio["duration"])) < 1 / HZ, "Audio drift")
        movie.replace(args.movie)
        if args.camera:
            args.movie.with_suffix(".json").write_text(json.dumps(result, indent=2, allow_nan=False) + "\n")
    print("Verified", args.movie, "duration", video["duration"])


if __name__ == "__main__":
    main()
