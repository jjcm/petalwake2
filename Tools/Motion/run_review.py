"""Compare identical input from two builds, then match the run to the source stride.

All the plates in the two game columns are the actual recorded skin after IK.
studio.py removes the scenery and accessories for comparison. The delivered
game clock is kept in the first section. The second samples the nearest H3
and AnyMove frames for each recorded phase, without changing the game poses.
"""

import argparse
import subprocess
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFont

if __package__:
    from .gallop import source_frame
else:
    from gallop import source_frame

HERE = Path(__file__).resolve().parent
FONTS = Path("/System/Library/Fonts/Supplemental")
INK = "#10262a"
CREAM = "#fff0ce"
GOLD = "#f5c77c"
MINT = "#9cdec6"
FROST = "#c4d5d2"
W, H = 1540, 1024
S = 378
B = 425
GAP = 4


def face(name, px):
    return ImageFont.truetype(str(FONTS / (name + ".ttf")), px)


def stage(folder, first, second, out):
    old, new = folder / first, folder / second
    record = np.load(new / "walk_times.npy")
    prior = np.load(old / "walk_times.npy")
    if len(record) != len(prior) or not np.allclose(record["t"], prior["t"]):
        raise ValueError("Use recordings of the same length and time step")
    if not (59.9 < (len(record) - 1) / np.ptp(record["t"]) < 60.1):
        raise ValueError("Record the porch at 60 Hz")
    n = len(record)
    data = subprocess.check_output(
        [
            "ffmpeg",
            "-v",
            "error",
            "-i",
            str(HERE / "Records/lark/gallop.mp4"),
            "-f",
            "rawvideo",
            "-pix_fmt",
            "rgb24",
            "-",
        ]
    )
    raw = np.frombuffer(data, np.uint8).reshape((-1, 576, 1024, 3))

    def board(title, sub, columns, w):
        img = Image.new("RGB", (W, H), INK)
        d = ImageDraw.Draw(img)
        d.text((28, 14), title, font=face("Georgia", 34), fill=CREAM)
        d.text(
            (W - 27, 24),
            "P E T A L W A K E",
            fill=GOLD,
            font=face("Trebuchet MS Bold", 21),
            anchor="ra",
        )
        width = len(columns) * (w + GAP) - GAP
        x0 = (W - width) // 2
        for j, label in enumerate(columns):
            x = x0 + j * (w + GAP)
            d.text(
                (x + w // 2, 69),
                label,
                font=face("Trebuchet MS Bold", 24),
                fill=MINT if label == "New run" else FROST,
                anchor="ma",
            )
            d.line(
                (x, 102, x + w - 1, 102),
                fill=MINT if label == "New run" else "#55767a",
                width=2,
            )
        d.text(
            (W // 2, H - 48),
            sub,
            font=face("Trebuchet MS", 22),
            fill=FROST,
            anchor="ma",
        )
        return img, x0

    def plate(root, i):
        with Image.open(root / f"frame-{i:04d}.png") as f:
            return f.convert("RGB")

    def parts(img, width):
        inset = 8 if img.width == 1024 else 0
        left = img.crop((inset, 0, img.width // 2 - inset, img.height))
        right = img.crop((img.width // 2 + inset, 0, img.width - inset, img.height))
        return [im.resize((width, B), Image.Resampling.LANCZOS) for im in (left, right)]

    out.parent.mkdir(parents=True, exist_ok=True)
    enc = subprocess.Popen(
        [
            "ffmpeg",
            "-nostdin",
            "-y",
            "-loglevel",
            "error",
            "-f",
            "rawvideo",
            "-pix_fmt",
            "rgb24",
            "-s",
            f"{W}x{H}",
            "-framerate",
            "60",
            "-i",
            "-",
            "-an",
            "-c:v",
            "libx264",
            "-threads",
            "6",
            "-preset",
            "fast",
            "-crf",
            "17",
            "-pix_fmt",
            "yuv420p",
            "-movflags",
            "+faststart",
            str(out),
        ],
        stdin=subprocess.PIPE,
    )

    def send(im, repeat):
        enc.stdin.write(im.tobytes() * repeat)

    # Assemble front above side. No crop to the moving bounds.
    for repeat in (1, 2):
        info = "Real time" if repeat == 1 else "Half speed"
        base, x = board(
            "Running from a standstill",
            f"{info}    ·    Identical inputs, recorded at 60 Hz    ·    Character only",
            ["Previous run", "New run"],
            692,
        )
        for i in range(n):
            img = base.copy()
            for j, root in enumerate([old, new]):
                for k, part in enumerate(parts(plate(root, i), S)):
                    stripe = Image.new("RGB", (692, B))
                    # Extend the empty studio background with its edges.
                    stripe.paste(part.crop((0, 0, 2, B)).resize((157, B)), (0, 0))
                    stripe.paste(part, (157, 0))
                    stripe.paste(
                        part.crop((S - 2, 0, S, B)).resize((157, B)), (157 + S, 0)
                    )
                    img.paste(stripe, (x + (692 + GAP) * j, 106 + (B + GAP) * k))
            send(img, repeat)
    # The fitted gait is distance based. Match prints against
    # the actual phase the engine recorded after acceleration.
    base, x = board(
        "Matching the stride",
        "Quarter speed    ·    H3 and AnyMove frames matched to the game by stride phase",
        ["H3 reference", "AnyMove prediction", "New run"],
        480,
    )
    if not (
        record[8]["walk"] < 0.01
        and record[12]["walk"] >= 1
        and record[92]["walk"] > 4.7
    ):
        raise ValueError(
            "Expected the same standing start with Shift held from tick 9 to tick 92"
        )
    for i in range(12, 93):
        at = source_frame(record[i]["gait"])
        views = (
            Image.fromarray(raw[at]),
            plate(folder / "gallop-solve", at),
            plate(new, i),
        )
        img = base.copy()
        for j, view in enumerate(views):
            for k, part in enumerate(parts(view, S)):
                stripe = Image.new("RGB", (480, B))
                stripe.paste(part.crop((0, 0, 2, B)).resize((51, B)), (0, 0))
                stripe.paste(part, (51, 0))
                stripe.paste(part.crop((S - 2, 0, S, B)).resize((51, B)), (51 + S, 0))
                img.paste(stripe, (x + (480 + GAP) * j, 106 + (B + GAP) * k))
        if i == 51:
            img.save(out.with_suffix(".jpg"), quality=96)
        send(img, 4)
    enc.stdin.close()
    if enc.wait():
        raise RuntimeError("Failed encoding run comparison")
    if out.stat().st_size > 25_000_000:
        raise ValueError("Comparison exceeds the sharing limit")
    frames = subprocess.check_output(
        [
            "ffprobe",
            "-v",
            "error",
            "-select_streams",
            "v:0",
            "-show_entries",
            "stream=nb_frames",
            "-of",
            "default=nw=1:nk=1",
            str(out),
        ]
    )
    if int(frames) != n * 3 + 4 * (93 - 12):
        raise ValueError("Incomplete comparison")


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("folder", type=Path)
    ap.add_argument("before")
    ap.add_argument("after")
    ap.add_argument("output", type=Path)
    a = ap.parse_args()
    stage(a.folder, a.before, a.after, a.output)
