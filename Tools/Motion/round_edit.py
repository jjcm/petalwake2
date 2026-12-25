"""Encode the uncut 30 Hz delivery proof, with chapters at the six stops."""

import argparse
import csv
import json
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from check_round import check_route, takes
from studies import studies

STOPS = ("Bellflower Farm", "Kingfisher Lodge", "Fir Hollow", "Gull Point", "Saltwind Isle", "Snowcap Chalet")


def timeline(folder):
    (group,) = takes(folder)
    trip = check_route(group, rendered=True)
    with (folder / "takes.csv").open() as source:
        (shot,) = csv.DictReader(source)
    count = int(shot["frames"])
    full, = studies("postflight")
    if count not in (3569, full.frames) or int(shot["warmup"]) != 1 or int(shot["ui"]) != full.ui:
        raise ValueError("Expected one uncut postflight study")
    if "build=Shipping" not in (folder / "result.txt").read_text().splitlines():
        raise ValueError("Use the Mac package")
    if any(not (folder / f"study-{i:05d}.png").is_file() for i in range(count)):
        raise ValueError("Incomplete set of frames")
    # Keep the whole playable trip, including the final acknowledgement.
    # The test also records idle time at the chalet to catch late failures.
    count = min(count, round((trip["deliveries_s"][-1] + 4.0) * 30) - 1)
    chapters = [(0, "The balcony")]
    for name, event in zip(STOPS, trip["deliveries_s"]):
        # Cue each approach before the handoff. Account for the
        # run-in frame that is in the telemetry but outside the edit.
        start = round((event - 4.0) * 30) - 1
        chapters.append((start, name))
    chapters.insert(-1, (round((trip["pickups_s"][-1] + 0.75) * 30) - 1, "Across the water"))
    end = [j for j, _ in chapters[1:]] + [count]
    lines = [";FFMETADATA1", "title=Petalwake · Morning Round"]
    for (first, name), last in zip(chapters, end):
        if last <= first:
            raise ValueError("Check the delivery order")
        lines.extend(["[CHAPTER]", "TIMEBASE=1/30", f"START={first}", f"END={last}", "title=" + name])
    return count, chapters, "\n".join(lines) + "\n"


def encode(folder, output):
    frames, chapters, text = timeline(folder)
    if output.exists():
        raise FileExistsError(output)
    output.parent.mkdir(exist_ok=True, parents=True)
    with tempfile.TemporaryDirectory(dir=output.parent) as name:
        path = Path(name)
        markers = path / "stops.txt"
        markers.write_text(text)
        movie = path / "MorningRound.mp4"
        subprocess.run(
            [
                "ffmpeg",
                "-v",
                "error",
                "-nostdin",
                "-threads",
                "4",
                "-framerate",
                "30",
                "-start_number",
                "0",
                "-i",
                str(folder / "study-%05d.png"),
                "-i",
                folder / "wind.wav",
                "-f",
                "ffmetadata",
                "-i",
                markers,
                "-map",
                "0:v",
                "-map",
                "1:a",
                "-map_metadata",
                "2",
                "-map_chapters",
                "2",
                "-t",
                f"{frames / 30:.7f}",
                "-filter_threads",
                "3",
                "-vf",
                "scale=in_range=full:out_range=limited:out_color_matrix=bt709,format=yuv420p",
                "-c:v",
                "libx264",
                "-preset",
                "slow",
                "-crf",
                "15",
                "-threads",
                "7",
                "-color_primaries",
                "bt709",
                "-color_trc",
                "bt709",
                "-colorspace",
                "bt709",
                "-af",
                f"afade=t=in:d=0.03,afade=t=out:st={frames/30-.35:.5f}:d=0.34",
                "-c:a",
                "aac",
                "-b:a",
                "224k",
                "-movflags",
                "+faststart",
                movie,
            ],
            check=True,
        )
        subprocess.run(
            [
                "ffmpeg",
                "-v",
                "error",
                "-nostdin",
                "-xerror",
                "-threads",
                "4",
                "-i",
                movie,
                "-map",
                "0:v",
                "-map",
                "0:a",
                "-f",
                "null",
                "-",
            ],
            check=True,
        )
        data = json.loads(
            subprocess.check_output(
                ["ffprobe", "-v", "error", "-show_streams", "-show_chapters", "-of", "json", movie]
            )
        )
        video, audio = data["streams"][:2]
        if (
            video["width"] != 1280
            or video["height"] != 720
            or video["r_frame_rate"] != "30/1"
            or int(video["nb_frames"]) != frames
            or audio["channels"] != 2
            or abs(float(audio["duration"]) - frames / 30) > 0.02
        ):
            raise ValueError("Incomplete video or audio")
        for chapter, (at, stop) in zip(data["chapters"], chapters, strict=True):
            if chapter["tags"]["title"] != stop or abs(float(chapter["start_time"]) - at / 30) > 0.002:
                raise ValueError("Bad chapter cue for " + stop)
        movie.rename(output)
        print(output, frames, "frames and", len(chapters), "chapters")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("postflight", type=Path)
    parser.add_argument("movie", type=Path)
    args = parser.parse_args()
    encode(args.postflight, args.movie)
