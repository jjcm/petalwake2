"""Synchronous comparison of actual deliveries filmed with -NeighbourProbe."""
import argparse
import csv
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory

from PIL import Image, ImageDraw, ImageFont

RES = (1920, 992)
NAMES = "Briony Anja Oren Nils Rosa Kit".split()
COLS = (32, 656, 1280)
GOLD, CREAM, SKY, MINT = "#facb78", "#fff1ce", "#c1d0cd", "#96e6c9"


def plate(where, actors):
    single = len(actors) == 1
    sheet = Image.new("RGB", RES, "#12272b")
    dr = ImageDraw.Draw(sheet)
    def label(x, y, text, size, color, title=False, anchor="lm"):
        name = "Georgia" if title else "Arial Bold"
        font = Path("/System/Library/Fonts/Supplemental", name + ".ttf")
        alt = "DejaVuSerif.ttf" if title else "DejaVuSans-Bold.ttf"
        face = ImageFont.truetype(str(font) if font.exists() else alt, size)
        dr.text((x, y), text, fill=color, font=face, anchor=anchor)
    label(32, 51, "The morning post", 54, CREAM, True)
    label(1888, 49, "P E T A L W A K E", 26, GOLD, anchor="rm")
    dr.line((32, 99, 1888, 99), fill="#355557", width=2)
    label(32, 141, "Earlier build", 29, SKY)
    label(976 if single else 32, 141 if single else 557, "New reactions", 29, MINT)
    if single:
        for x in [944, 1888]:
            label(x, 140, NAMES[actors[0]] + "   /   Snowcap", 25, GOLD, anchor="rm")
    else:
        for x, a in zip(COLS, actors):
            label(x+608, 141, NAMES[a], 25, GOLD, anchor="rm")
    sheet.save(where)


def render(before, after, out):
    def records(folder):
        with (folder / "takes.csv").open() as f:
            return list(csv.DictReader(f))
    rows = records(before)
    assert rows == records(after) and len(rows) == len(NAMES)
    assert all(int(r["target"]) == i and int(r["ui"]) == 26 for i, r in enumerate(rows))
    assert all(int(r["frames"]) == 171 for r in rows)
    with TemporaryDirectory() as tmp:
        inputs, chain, clips = [], [], []
        def source(*args):
            n = inputs.count("-i")
            inputs.extend(str(s) for s in args)
            return f"[{n}:v]"
        for chapter, actors in enumerate(((5,), (0, 2, 3), (1, 4, 5))):
            card = Path(tmp, f"Post{chapter}.png")
            plate(card, actors)
            start = 11 if chapter == 0 else 33
            length = 171 - start
            base = source("-framerate", 30, "-loop", 1, "-i", card)
            stage = f"[plate{chapter}]"
            chain.append(f"{base}trim=end_frame={length},format=yuv444p{stage}")
            for row, where in enumerate([before, after]):
                for col, actor in enumerate(actors):
                    at = start + 171 * actor
                    name = f"shot{chapter}{row}{col}"
                    frame = source("-threads", 2, "-framerate", 30, "-start_number", at,
                                   "-t", f"{length/30:.6f}", "-i", where/"study-%05d.png")
                    if len(actors) == 1:
                        x, y, fit = 32 + 944 * row, 178, "scale=-2:782:flags=lanczos,crop=912:782"
                    else:
                        x, y, fit = COLS[col], 178 + 416 * row, "scale=608:342:flags=lanczos"
                    chain.append(f"{frame}trim=end_frame={length},setpts=PTS-STARTPTS,"
                                 f"{fit},setsar=1[{name}]")
                    result = f"[{name}mix]"
                    chain.append(f"{stage}[{name}]overlay={x}:{y}:format=yuv444{result}")
                    stage = result
            clips.append(stage)
        chain.append("".join(clips) + f"concat=n={len(clips)}:v=1:a=0,format=yuv420p[out]")
        subprocess.run(["ffmpeg", "-nostdin", "-y", "-v", "error", "-xerror",
                        "-filter_complex_threads", "4", *inputs,
                        "-filter_complex", ";".join(chain), "-map", "[out]",
                        "-vcodec", "libx264", "-crf", "15", "-preset", "fast", "-r", "30",
                        "-pix_fmt", "yuv420p", "-movflags", "+faststart", out], check=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ("before", "after", "out"):
        parser.add_argument(key, type=Path)
    render(**vars(parser.parse_args()))
