"""Verify the camera cuts and the generated audio of a native gameplay capture."""

import argparse
import csv
import json
import math
import subprocess
import tempfile
import wave
from array import array
from pathlib import Path

from PIL import Image, ImageChops, ImageStat
from studies import write


def read(file):
    with file.open() as f:
        return list(csv.DictReader(f))


def require(condition, explanation):
    if not condition:
        raise ValueError(explanation)


def verify_edits(film, shots):
    """Look for momentary obstructions within takes, ignoring the planned cuts."""
    # A single chimney puff in front of the lens and a pass through a
    # flower could both pass the camera position and pixel coverage tests.
    # A small box-filtered picture keeps the signal from a full-screen
    # change while averaging away the movement of individual petals.
    size = 128, 72
    stride = size[0] * size[1] * 3
    preview = subprocess.check_output(
        [
            "ffmpeg",
            "-v",
            "error",
            "-xerror",
            "-i",
            str(film),
            "-map",
            "0:v:0",
            "-vf",
            "scale=128:72:flags=area:in_color_matrix=bt709",
            "-pix_fmt",
            "rgb24",
            "-f",
            "rawvideo",
            "-",
        ]
    )
    require(len(preview) == stride * sum(int(s["frames"]) for s in shots), "Frame count after decode")
    index = 0
    largest = (0.0, 0)
    for shot in shots:
        previous = None
        for _ in range(int(shot["frames"])):
            offset = index * stride
            frame = Image.frombytes("RGB", size, preview[offset : offset + stride])
            if previous is not None:
                change = sum(ImageStat.Stat(ImageChops.difference(previous, frame)).mean) / 3
                require(change > 0, f"Repeated picture at frame {index}")
                largest = max(largest, (change, index))
            previous = frame
            index += 1
    print(f"No repeated pictures. Peak within-shot RGB change {largest[0]:.1f}/255 at frame {largest[1]}")
    require(largest[0] < 50, f"Inspect possible lens obstruction at frame {largest[1]}")


def check(folder, film=None, firstlight=False):
    shots = read(folder / "takes.csv")
    hz = 60 if firstlight else 30
    samples = 2 * (48000 // hz)
    with tempfile.TemporaryDirectory() as temp:
        write("firstlight" if firstlight else "reel", Path(temp))
        require(read(Path(temp) / "takes.csv") == shots, "Capture uses a different edit")
    rows = read(folder / "flight.csv")
    require(all(abs(float(row["step_ms"]) - 1000 / hz) < .001 for row in rows), "Wrong game rate")
    with wave.open(str(folder / "wind.wav"), "rb") as audio:
        require(
            audio.getnchannels() == 2 and audio.getsampwidth() == 2 and audio.getframerate() == 48000,
            "Expected 48 kHz stereo",
        )
        pcm = array("h", audio.readframes(audio.getnframes()))
    start = count = 0
    longest = jump = angle = 0
    peak = 0
    shots_in_chase = 0
    for n, shot in enumerate(shots):
        k = int(shot["frames"])
        start += int(shot["warmup"])
        take = rows[start : start + k]
        require(len(take) == k and all(int(r["take"]) == n for r in take), f"Incomplete take {n}")
        require(all(r["native"] == "1" and float(r["scale"]) == 100 for r in take), "Automatic scale in reel")
        travel = max(
            math.dist([float(a[j]) for j in "xyz"], [float(b[j]) for j in "xyz"])
            for a, b in zip(take, take[1:])
        )
        dp = max(abs(float(a["cam_pitch"]) - float(b["cam_pitch"])) for a, b in zip(take, take[1:]))
        if float(shot["distance"]) == 0:
            shots_in_chase += 1
            angle = max(angle, dp)
        require(travel < 5.6, f"Apparent teleport in take {n}")
        if count:
            jump = max(jump, max(abs(pcm[i] - pcm[i - 2]) for i in range(count * samples, count * samples + 2)))
        block = pcm[samples * count : samples * (count + k)]
        require(len(block) == samples * k, f"Audio length on take {n}")
        level = max(max(block), -min(block))
        peak = max(peak, level)
        require(180 < level < 31700, f"Silent or overloaded take {n}")
        longest = max(longest, travel)
        start += k
        count += k
    require(start + 1 == len(rows), "Telemetry mismatch")
    require(
        count == hz * 64 and len(pcm) == count * samples,
        f"Expected 64 s with exactly {samples // 2} stereo samples per frame",
    )
    require(angle < 6.0, f"Large camera step {angle} during continuous flight")
    require(jump < 2100, f"Sound discontinuity at a cut {jump}")
    print(
        f"{len(shots)} takes, {shots_in_chase} chase camera, {count} frames. "
        f"Peak travel {longest:.2f} m, pitch step {angle:.2f}°"
    )
    print(
        f"{len(pcm) // 2} stereo sample pairs, peak {20 * math.log10(peak / 32768):.1f} dBFS, "
        f"largest cut step {jump}/32768"
    )
    if film:
        report = subprocess.check_output(
            ["ffprobe", "-v", "error", "-show_streams", "-of", "json", str(film)]
        )
        tracks = json.loads(report)["streams"]
        picture = next(row for row in tracks if row["codec_type"] == "video")
        soundtrack = next(row for row in tracks if row["codec_type"] == "audio")
        require(
            (
                picture["codec_name"],
                picture["width"],
                picture["height"],
                picture["avg_frame_rate"],
                int(picture["nb_frames"]),
            )
            == ("h264", 1920, 1080, f"{hz}/1", count),
            "Movie format mismatch",
        )
        require(
            (soundtrack["codec_name"], soundtrack["channels"], int(soundtrack["sample_rate"]))
            == ("aac", 2, 48000),
            "Soundtrack format mismatch",
        )
        for track in (picture, soundtrack):
            require(abs(float(track["duration"]) - count / hz) < 1.0 / hz, "Out of sync")
        subprocess.run(["ffmpeg", "-v", "error", "-xerror", "-i", str(film), "-f", "null", "-"], check=True)
        verify_edits(film, shots)
        print(f"Complete H.264 / AAC decode, 1920 × 1080, {hz} frames/s, {count / hz:.2f} s")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--firstlight", action="store_true")
    parser.add_argument("folder", type=Path)
    parser.add_argument("film", type=Path, nargs="?")
    check(**vars(parser.parse_args()))
