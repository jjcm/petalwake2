"""Compare two cold-start hatbow captures from the Mac game at the same pose.

Take 1 is the full 93-frame study. The detail view repeats the final 49
frames at one third speed. No optical flow, interpolation or sharpening.
"""
import argparse
import hashlib
import json
import subprocess
from pathlib import Path

from first_frame import report
from PIL import Image, ImageDraw, ImageFont

BASE = Path("/System/Library/Fonts/Supplemental")
FACE = ImageFont.truetype(str(BASE / "Georgia.ttf"), 34)
TYPE = ImageFont.truetype(str(BASE / "Arial.ttf"), 20)
BOLD = ImageFont.truetype(str(BASE / "Arial Bold.ttf"), 19)
PAPER = "#f7efd7"
LEAF = "#a2e2cf"
HONEY = "#ffd686"
INK = "#11262a"
W, H = 1392, 932


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def panel(folders, index, detail):
    screen = Image.new("RGB", (W, H), INK)
    draw = ImageDraw.Draw(screen)
    for side, (folder, title, accent) in enumerate(zip(folders, ("Earlier build", "Updated build"),
                                                       (HONEY, LEAF), strict=True)):
        left = 12 + side * 688
        draw.text((left+18, 33), title, PAPER, FACE, anchor="lm")
        draw.ellipse((left+643, 28, left+654, 39), accent)
        with Image.open(folder / f"study-{index:05d}.png") as picture:
            if detail:
                crop = picture.crop((592, 72, 932, 474))
                crop = crop.resize((680, 804), Image.Resampling.LANCZOS)
            else:
                crop = picture.crop((422, 0, 1102, 804))
            screen.paste(crop.convert("RGB"), (left, 66))
    label = "Briony   /   The bow" if detail else "Briony   /   The first delivery"
    draw.text((30, 899), label, HONEY, BOLD, anchor="lm")
    rate = "2× crop    ·    ⅓ speed" if detail else "Original speed"
    draw.text((W-30, 899), f"{rate}     /     Frame {index:02d}", PAPER, TYPE, anchor="rm")
    draw.rectangle((12, 924, W-13, 926), "#284746")
    draw.rectangle((12, 924, 12+(W-25)*(index+1)//93, 926), LEAF if detail else HONEY)
    return screen


def compare(folders, movie):
    traces = {}
    for filename in ("takes.csv", "neighbours.csv"):
        start, end = (sha(folder / filename) for folder in folders)
        if start != end:
            raise ValueError(f"Different cameras or poses at {filename}")
        traces[filename] = start
    before, after = (report(folder) for folder in folders)
    if after["unresolved"]:
        raise ValueError("Resident textures did not resolve by frame zero")
    movie.parent.mkdir(parents=True, exist_ok=True)
    args = ["ffmpeg", "-nostdin", "-loglevel", "error", "-n", "-f", "rawvideo",
            "-pixel_format", "rgb24", "-s", f"{W}x{H}", "-framerate", "30", "-i", "pipe:0",
            "-vf", "scale=out_color_matrix=bt709:out_range=tv,format=yuv420p",
            "-colorspace", "bt709", "-color_primaries", "bt709", "-color_trc", "bt709",
            "-c:v", "libx264", "-threads", "6", "-preset", "slow", "-crf", "14",
            "-metadata", "title=Petalwake · Briony's bow", "-movflags", "+faststart", str(movie)]
    if movie.exists():
        raise FileExistsError(movie)
    with subprocess.Popen(args, stdin=subprocess.PIPE) as encoder:
        for detail, first, repeats in ((False, 0, 1), (True, 44, 3)):
            for j in range(first, 93):
                frame = panel(folders, j, detail)
                if j == 64 and detail:
                    frame.save(movie.with_suffix(".jpg"), quality=96, subsampling=0)
                encoder.stdin.write(frame.tobytes() * repeats)
        encoder.stdin.close()
        if encoder.wait():
            raise RuntimeError("Encoding error")
    count = subprocess.check_output(["ffprobe", "-v", "error", "-select_streams", "v:0",
                                     "-count_frames", "-show_entries", "stream=nb_read_frames",
                                     "-of", "csv=p=0", str(movie)], text=True)
    if int(count.strip()) != 240:
        raise ValueError("Incomplete close-up")
    data = {"frames": 240, "fps": 30, "matched_sha256": traces, "before": before, "after": after,
            "sha256": sha(movie)}
    movie.with_suffix(".json").write_text(json.dumps(data, indent=2) + "\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("earlier", "current", "movie"):
        parser.add_argument(name, type=Path)
    args = parser.parse_args()
    compare((args.earlier, args.current), args.movie)
