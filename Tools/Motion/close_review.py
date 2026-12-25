"""Cut the matching full and wrist cameras from a resident fitting session.

Run with --plan for the arguments to close_camera.py. Use this on the
untouched PNGs. Both cameras reference the same frame of the 30 Hz
simulation, with no frame interpolation or time remapping.
"""

import argparse
import json
import subprocess
import tempfile
from hashlib import sha256
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

# Name, slate, caption, first frame, exclusive end, portrait yaw, detail yaw, width
TAKES = (
    ("Tilda", 27, "The morning post", 2, 164, 16, 60, 0.356),
    ("Rosa", 25, "A letter for Kit", 5, 161, 14, 61, 0.378),
    ("Briony", 7, "Thanking Lark", 16, 151, 14, 46, 0.409),
    ("Kit", 12, "Good news", 37, 145, 24, 51, 0.429),
    ("Anja", 8, "Applause", 38, 158, 36, 69, 0.466),
)
PINE = "#13292d"
GOLD = "#f8cc7b"
PAPER = "#faf1d9"
PALE = "#b7d1ce"
SIZE = 960
HZ = 30


def cine_font(name, size):
    path = Path("/System/Library/Fonts/Supplemental", name + ".ttf")
    substitute = {
        "Georgia": "DejaVuSerif",
        "Arial": "DejaVuSans",
        "Arial Bold": "DejaVuSans-Bold",
    }
    if not path.is_file():
        path = substitute[name] + ".ttf"
    return ImageFont.truetype(str(path), size)


def caption(path, name, title, number):
    """Type for the strip under the two renders."""
    card = Image.new("RGB", (2 * SIZE, 120), PINE)
    draw = ImageDraw.Draw(card)
    draw.text((42, 54), name, anchor="lm", font=cine_font("Georgia", 48), fill=PAPER)
    draw.text((236, 62), title, anchor="lm", font=cine_font("Arial", 30), fill=PALE)
    draw.text(
        (910, 62), "Game pose", anchor="rm", font=cine_font("Arial", 24), fill=PALE
    )
    draw.line([(959, 36), (959, 84)], fill="#436264", width=2)
    draw.text(
        (1010, 62), "Right hand", anchor="lm", font=cine_font("Arial", 24), fill=PALE
    )
    draw.text(
        (1782, 63),
        "P E T A L W A K E",
        anchor="rm",
        font=cine_font("Arial Bold", 22),
        fill=GOLD,
    )
    draw.text(
        (1878, 63),
        f"{number:02} / {len(TAKES):02}",
        anchor="rm",
        font=cine_font("Arial", 22),
        fill=PAPER,
    )
    card.save(path)


def plan():
    for i, (name, slate, title, lo, hi, wide, near, width) in enumerate(TAKES):
        shot = f"{name}{slate:02}Right"
        yield (
            shot,
            name,
            title,
            lo,
            hi,
            (
                f"{shot} --start {lo} --stop {hi} --portrait {wide} --yaw {near} "
                f"--width {width} --size {SIZE} --samples 24"
            ),
        )


def encode(base, movie_temp, hz, total, title):
    read = []
    for lens in ("portrait", "detail", "label"):
        read.extend(
            [
                "-threads",
                "2",
                "-framerate",
                str(hz),
                "-start_number",
                "0",
                "-i",
                str(base / f"{lens}-%05d.png"),
            ]
        )
    composite = (
        "[0:v][1:v]hstack=inputs=2,drawbox=959:0:2:960:0x13292d@0.81:t=fill[stage];"
        "[stage][2:v]vstack=inputs=2,scale=in_range=full:out_range=limited:"
        "out_color_matrix=bt709,format=yuv420p[film]"
    )
    subprocess.run(
        [
            "ffmpeg",
            "-nostdin",
            "-loglevel",
            "error",
            "-xerror",
            *read,
            "-filter_complex_threads",
            "3",
            "-filter_complex",
            composite,
            "-map",
            "[film]",
            "-frames:v",
            str(total),
            "-c:v",
            "libx264",
            "-threads",
            "8",
            "-crf",
            "15",
            "-preset",
            "medium",
            "-color_primaries",
            "bt709",
            "-color_trc",
            "bt709",
            "-colorspace",
            "bt709",
            "-movflags",
            "+faststart",
            "-metadata",
            "title=" + title,
            "-metadata",
            f"comment=Recorded game transforms at {hz} Hz on the original skin. Studio lighting and cameras in Blender.",
            str(movie_temp),
        ],
        check=True,
    )
    info = json.loads(
        subprocess.check_output(
            [
                "ffprobe",
                "-v",
                "error",
                "-count_frames",
                "-show_streams",
                "-of",
                "json",
                str(movie_temp),
            ]
        )
    )["streams"]
    (track,) = info
    if (
        track["width"],
        track["height"],
        track["r_frame_rate"],
        int(track["nb_read_frames"]),
    ) != (1920, 1080, f"{hz}/1", total):
        raise ValueError("Studio film is missing frames or has the wrong aspect ratio")


def main(source, movie):
    movie.parent.mkdir(exist_ok=True, parents=True)
    with tempfile.TemporaryDirectory(prefix="Studio-", dir=movie.parent) as folder:
        base = Path(folder)
        movie_temp = base / movie.name
        cuts = []
        total = 0
        for j, (shot, name, title, lo, hi, setup) in enumerate(plan(), start=1):
            label = base / f"card-{j}.png"
            caption(label, name, title, j)
            signature = sha256()
            cuts.append(
                {"title": title, "start": total, "count": hi - lo, "render": setup}
            )
            for index in range(lo, hi):
                for lens in ("portrait", "detail", "label"):
                    src = (
                        label
                        if lens == "label"
                        else source / shot / f"{lens}-{index:04d}.png"
                    )
                    if lens != "label":
                        with Image.open(src) as frame:
                            if frame.size != (SIZE, SIZE):
                                raise ValueError(f"Unexpected resolution at {src}")
                        signature.update(src.read_bytes())
                    (base / f"{lens}-{total:05d}.png").symlink_to(src.resolve())
                total += 1
            cuts[-1]["sha256_pair_sequence"] = signature.hexdigest()
        encode(base, movie_temp, HZ, total, "Petalwake • Hands in conversation")
        manifest = {
            "fps": HZ,
            "frames": total,
            "takes": cuts,
            "sha256": sha256(movie_temp.read_bytes()).hexdigest(),
        }
        movie_temp.replace(movie)
        movie.with_suffix(".json").write_text(json.dumps(manifest, indent=2) + "\n")
        print(movie, total, "frames")


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--plan", action="store_true")
    p.add_argument(
        "source", type=Path, nargs="?", default=Path("Saved/Review/PuppetStudy/dailies")
    )
    p.add_argument(
        "film", type=Path, nargs="?", default=Path("Proof/Tests/Hands/Gestures.mp4")
    )
    args = p.parse_args()
    if args.plan:
        for entry in plan():
            print(entry[-1])
    else:
        main(args.source, args.film)
