"""Compare the same right glove in two STAGE_HAND=86 studio renders.

The left pane uses a replay with -NoOpticalHands. The right pane is the
normal Shipping game. Track the base glove only, then crop identical
pixels in both. Repeat source pictures for slow motion. The measurement
is of the furthest fingertip relative to the wrist, in 3D.
"""

import argparse
import subprocess
import tempfile
from pathlib import Path

import numpy as np
from close_review import GOLD, PALE, PAPER, PINE, cine_font
from handprint import sample
from PIL import Image, ImageDraw
from scipy.ndimage import gaussian_filter1d


def windows(folder):
    bind = np.load(Path(__file__).resolve().parents[1] / "Cloth/LarkBind.npz")
    hand = bind["w"][:, np.char.startswith(bind["labels"], "RightHand")].sum(1) > 0.56
    points = np.load(folder / "walk.npy", mmap_mode="r")[:, hand]
    # Orthographic projection of studio.py, without changing the animation.
    a, b = np.deg2rad([86, 4.7])
    x, y, z = -points[..., 1], -points[..., 0], points[..., 2]
    u, v = np.cos(a) * x - np.sin(a) * y, np.sin(a) * x + np.cos(a) * y
    scale = 1920 / 0.817
    px = 960 + scale * (u - 0.036)
    py = 540 - scale * ((z - 0.797) * np.cos(b) + v * np.sin(b))
    centre = np.column_stack((px.mean(1), py.mean(1)))
    xy = gaussian_filter1d(centre, 2.4, axis=0, mode="nearest")
    origins = np.rint(xy - [384, 336]).clip(0, [1152, 408]).astype(int)
    if any(
        (uv - first[:, None]).min() < 50 or (first[:, None] + size - uv).min() < 50
        for uv, first, size in zip((px, py), origins.T, (768, 672), strict=True)
    ):
        raise ValueError("The test camera cut off the glove")
    return origins


def cut(stage, source, dest):
    base = stage / "Bare"
    lens = windows(base)
    t, plain = sample(source / "control/studio60")
    live, normal = sample(source / "played/studio60")
    for key in ["take", "t", "walk", "gait"]:
        if not np.array_equal(t[key], live[key]):
            raise ValueError("Mismatched controls")
    if len(lens) != 362 or not np.array_equal(
        np.where(t["take"] == 0)[0], np.arange(362)
    ):
        raise ValueError("Expected a complete 60 Hz studio walk")
    diffs = np.linalg.norm((plain - normal)[:362, 0, 1, :, -1], axis=-1).max(axis=1)
    name = cine_font("Georgia", 40)
    subtitle = cine_font("Arial", 28)
    value = cine_font("Arial Bold", 28)
    # One uninterrupted walk, then two detail replays of those same frames.
    loops = [
        ("Start to stop", 0, 362, 1),
        ("Backswing", 140, 178, 4),
        ("Settling", 291, 362, 4),
    ]
    with tempfile.TemporaryDirectory(dir=dest.parent) as tmp:
        movie = Path(tmp) / "Compare.mp4"
        cmd = [
            "ffmpeg",
            "-loglevel",
            "error",
            "-xerror",
            "-f",
            "rawvideo",
            "-s",
            "1920x960",
            "-pixel_format",
            "rgb24",
            "-framerate",
            "60",
            "-i",
            "-",
            "-c:v",
            "libx264",
            "-preset",
            "fast",
            "-crf",
            "15",
            "-pix_fmt",
            "yuv420p",
            "-movflags",
            "+faststart",
            str(movie),
        ]
        with subprocess.Popen(cmd, stdin=subprocess.PIPE) as pipe:
            for title, start, end, repeat in loops:
                for i in range(start, end):
                    strip = Image.new("RGB", (1920, 960), PINE)
                    x, y = lens[i]
                    for j, version in enumerate(("Bare", "Walk")):
                        with Image.open(stage / version / f"hand-{i:04d}.png") as im:
                            if im.size != (1920, 1080):
                                raise ValueError("Use the full resolution plates")
                            frame = im.crop((x, y, x + 768, y + 672)).convert("RGB")
                            strip.paste(
                                frame.resize((960, 840), Image.Resampling.LANCZOS),
                                (j * 960, 0),
                            )
                    d = ImageDraw.Draw(strip)
                    d.line(((959, 0), (959, 839)), fill=PINE, width=3)
                    d.line(((959, 873), (959, 927)), fill="#436264", width=2)
                    d.text(
                        (40, 901), "Base animation", anchor="lm", font=name, fill=PAPER
                    )
                    caption = title + (
                        "   /   ¼ speed" if repeat > 1 else "   /   60 fps"
                    )
                    d.text((915, 903), caption, anchor="rm", font=subtitle, fill=PALE)
                    d.text(
                        (1000, 901),
                        "With finger tracking",
                        anchor="lm",
                        font=name,
                        fill=GOLD,
                    )
                    text = f"Tip shift    {diffs[i]:.1f} mm"
                    d.text((1878, 903), text, anchor="rm", font=value, fill=PAPER)
                    pixels = strip.tobytes()
                    for _ in range(repeat):
                        pipe.stdin.write(pixels)
                print(
                    title,
                    end - start,
                    "samples, peak",
                    round(diffs[start:end].max(), 2),
                    "mm",
                    flush=True,
                )
            pipe.stdin.close()
            if pipe.wait():
                raise ValueError("Encoding failed")
        count = int(
            subprocess.check_output(
                [
                    "ffprobe",
                    "-v",
                    "error",
                    "-select_streams",
                    "v",
                    "-show_entries",
                    "stream=nb_frames",
                    "-of",
                    "csv=p=0",
                    str(movie),
                ]
            )
        )
        if count != sum((b - a) * speed for _, a, b, speed in loops):
            raise ValueError("Incomplete comparison")
        movie.replace(dest)


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("stage", type=Path)
    ap.add_argument("source", type=Path)
    ap.add_argument("dest", type=Path)
    args = ap.parse_args()
    cut(args.stage, args.source, args.dest)
