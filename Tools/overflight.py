"""Encode full-length chase flights with chapter markers from the gameplay log.

python3 Tools/overflight.py path/to/canopyfilm TerrainAssist.mp4
python3 Tools/overflight.py --recovery path/to/recovery BackAboard.mp4
For side-by-side comparisons with an older build use treetop_film.py.
"""

import argparse
import json
import subprocess
import tempfile
import wave
from pathlib import Path

from check_reel import require, verify_edits
from check_round import RISE, WALK, MOUNT, check_recovery, takes
from studies import write
from treetop_film import HZ, SAMPLES, recording


TITLES = (
    "Riverside woods", "The high forest", "Bellflower Farm",
    "Gull Point lighthouse", "A single pine", "Fir Hollow",
)


def recovery_marks(folder):
    with tempfile.TemporaryDirectory() as preview:
        write("recovery30", Path(preview))
        require((folder / "takes.csv").read_bytes() == (Path(preview) / "takes.csv").read_bytes(),
                "Expected the uninterrupted recovery pass")
    receipt = (folder / "result.txt").read_text().splitlines()
    require("build=Shipping" in receipt and "desktop_input_frames=0" in receipt, "Expected a packaged replay")
    group, = takes(folder)
    check_recovery(group, rendered=True)
    # The telemetry includes a single run-in frame before the first picture.
    count = len(group) - 1
    require(count == len(list(folder.glob("study-*.png"))), "Unexpected frame total")
    marks = [(0, "A hard landing")]
    for phase, title in [(RISE, "Calling the hat"), (WALK, "Finding the broom"), (MOUNT, "Back aboard")]:
        start = next(i for i, row in enumerate(group) if row["travel"] == phase) - 1
        require(marks[-1][0] < start < count, "Unexpected recovery order")
        marks.append((start, title))
    return marks, [count]


def encode(folder, output, recovery=False):
    if recovery:
        marks, lengths = recovery_marks(folder)
        title, rate = "Back aboard", "12400k"
    else:
        shots = recording(folder)
        require(len(shots) == len(TITLES), "Expected the six canopyfilm passes")
        marks = [(start, label) for (start, _), label in zip(shots, TITLES)]
        lengths = [len(path) for _, path in shots]
        title, rate = "Over the treetops", "4000k"
    frames = sum(lengths)
    with wave.open(str(folder / "wind.wav"), "rb") as audio:
        require(audio.getnframes() == frames * SAMPLES, "Missing or extra sound")
        require(audio.getframerate() == 48000 and audio.getnchannels() == 2, "Expected 48 kHz stereo")

    metadata = [";FFMETADATA1", f"title=Petalwake · {title}"]
    ends = [n for n, _ in marks[1:]] + [frames]
    for (start, label), end in zip(marks, ends):
        metadata.extend([
            "[CHAPTER]", f"TIMEBASE=1/{HZ}", f"START={start}",
            f"END={end}", f"title={label}",
        ])
    cuts = ",".join(f"{start / HZ:.5f}" for start, _ in marks)
    output.parent.mkdir(exist_ok=True, parents=True)
    with tempfile.TemporaryDirectory(dir=output.parent) as scratch:
        tmp = Path(scratch)
        manifest = tmp / "route.txt"
        manifest.write_text("\n".join(metadata) + "\n")
        movie = tmp / "capture.mp4"
        source = [
            "ffmpeg", "-v", "error", "-nostdin", "-y", "-threads", "4",
            "-framerate", str(HZ), "-i", folder / "study-%05d.png",
        ]
        video = [
            "-map", "0:v", "-vf", "scale=1280:720:flags=lanczos,format=yuv420p",
            "-c:v", "libx264", "-threads", "6", "-preset", "medium",
            "-force_key_frames", cuts, "-b:v", rate, "-passlogfile", tmp / "pass",
        ]
        subprocess.run(source + video + ["-pass", "1", "-an", "-f", "null", "/dev/null"], check=True)
        sound = ["-i", folder / "wind.wav", "-f", "ffmetadata", "-i", manifest]
        subprocess.run(source + sound + video + [
            "-pass", "2", "-map", "1:a", "-map_metadata", "2", "-map_chapters", "2",
            "-c:a", "aac", "-b:a", "128k", "-movflags", "+faststart", movie,
        ], check=True)
        probe = json.loads(subprocess.check_output([
            "ffprobe", "-v", "error", "-of", "json", "-show_streams", "-show_chapters", movie,
        ]))
        film, mix = probe["streams"][:2]
        require(film["avg_frame_rate"] == f"{HZ}/1" and int(film["nb_frames"]) == frames, "Video timing")
        require(mix["channels"] == 2 and abs(float(mix["duration"]) - frames / HZ) < .02, "Audio drift")
        require(len(probe["chapters"]) == len(marks), "Missing chapter")
        for (start, title), chapter in zip(marks, probe["chapters"]):
            require(chapter["tags"]["title"] == title, "Incorrect flight name")
            require(abs(float(chapter["start_time"]) - start / HZ) <= .002, "Incorrect chapter time")
        require(movie.stat().st_size < 25_000_000, "Share copy exceeds 25 MB")
        verify_edits(movie, [{"frames": n} for n in lengths])
        movie.replace(output)
    print("Verified", frames, "frames across", len(marks), "chapters,", output.stat().st_size, "bytes")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("recording", type=Path)
    parser.add_argument("--recovery", action="store_true", help="Use the recovery study and mark each stage")
    parser.add_argument("movie", type=Path)
    args = parser.parse_args()
    encode(args.recording, args.movie, args.recovery)
