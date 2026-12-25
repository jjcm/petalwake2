"""Cut three uninterrupted 60 fps captures on exactly the same game ticks.

Run on a folder with the onthedeck, friendship and padclose studies. Each
must use -FilmHz=60 -CastProbe -MixProof -InspectEveryFrame. Keep the
wide camera's sound through the close angles.
"""

import argparse
import csv
import subprocess
import wave
from pathlib import Path
from tempfile import TemporaryDirectory


def rows(path):
    with path.open() as file:
        return list(csv.DictReader(file))


def cut(folder, output):
    scenes = ("onthedeck", "friendship", "padclose")
    poses = {}
    frames = {}
    for name in scenes:
        path = folder / name
        (shot,) = rows(path / "takes.csv")
        poses[name] = rows(path / "paws.csv")
        begin = int(shot["warmup"])
        count = int(shot["frames"])
        if (
            len(poses[name]) != begin + count + 1
            or f"Checked pixel coverage in {count} frames"
            not in (path / "engine.log").read_text()
        ):
            raise ValueError(f"Incomplete take at {name}")
        clock = rows(path / "flight.csv")
        if len(clock) != len(poses[name]) or any(
            abs(float(frame["step_ms"]) * 60 - 1000.0) > 0.07
            or abs(float(frame["t"]) - (i + 1) / 60.0) > 0.00055
            for i, frame in enumerate(clock)
        ):
            raise ValueError(f"Mismatched world and courier time at {name}")
        frames[name] = range(begin, begin + count)
    wide, medium, detail = scenes
    # Compare the cat's actual moving paw across camera cuts. These
    # recordings make no changes to the poses and have no time stretch.
    for name in (medium, detail):
        for i in frames[name]:
            a, b = poses[wide][i], poses[name][i]
            if any(
                abs(float(a[key]) - float(b[key])) > 1.0e-4
                for key in (
                    "tick",
                    "time",
                    "rf_x",
                    "rf_y",
                    "rf_z",
                    "pat",
                    "high_five",
                    "pet_time",
                )
            ):
                raise ValueError(f"Different motion at {name}, tick {i + 1}")
    timeline = frames[wide]
    mix = folder / wide / "wind.wav"
    with wave.open(str(mix), "rb") as audio:
        if (audio.getnframes(), audio.getframerate(), audio.getnchannels()) != (
            800 * len(timeline),
            48000,
            2,
        ):
            raise ValueError("Sound and action lengths differ")

    with TemporaryDirectory(dir=folder) as work:
        work = Path(work)
        for num, tick in enumerate(timeline):
            angle = wide
            if 45 <= num < 138:
                angle = medium
            if 247 <= num < 320:
                angle = detail
            source = folder / angle / f"study-{frames[angle].index(tick):05d}.png"
            (work / f"{num:04d}.png").symlink_to(source.resolve(strict=True))
        output.parent.mkdir(parents=True, exist_ok=True)
        subprocess.run(
            [
                "ffmpeg",
                "-nostdin",
                "-y",
                "-loglevel",
                "error",
                "-framerate",
                "60",
                "-i",
                str(work / "%04d.png"),
                "-i",
                str(mix),
                "-vf",
                "scale=out_color_matrix=bt709,format=yuv420p",
                "-af",
                f"afade=t=in:d=0.04,afade=t=out:st={len(timeline) / 60 - 0.2}:d=0.2",
                "-colorspace",
                "bt709",
                "-color_primaries",
                "bt709",
                "-color_trc",
                "bt709",
                "-c:v",
                "libx264",
                "-preset",
                "fast",
                "-crf",
                "15",
                "-threads",
                "6",
                "-c:a",
                "aac",
                "-b:a",
                "224k",
                "-movflags",
                "+faststart",
                str(output),
            ],
            check=True,
        )


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    cut(args.folder, args.output)
