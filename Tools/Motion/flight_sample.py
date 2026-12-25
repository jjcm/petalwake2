"""Join the Mac gameplay proofs into one chaptered, sub-25 MB H.264 file.

Run after reel.sh for meadowlandings, highpass and flightkeys. All shots
play at the captured 60 Hz. Keep the input display and the stereo game
mix, and cut at whole take boundaries.
"""
import argparse
import json
from pathlib import Path
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from studies import studies

FPS = 60
SOUND = 48000
FILMS = {
    "MeadowLandings": "meadowlandings",
    "FlightKeys": "flightkeys",
    "HighPass": "highpass",
}
# One-based inclusive ranges in the named camera rolls.
PARTS = (
    ("Running start", "MeadowLandings", 1, 2),
    ("Flying the broom", "FlightKeys", 1, 1),
    ("Hop and running dismount", "MeadowLandings", 4, 5),
    ("Diving into the meadow", "HighPass", 2, 3),
    ("Waterfall, cliff, cottage and bank", "HighPass", 4, 9),
    ("Shoulder roll and hat recall", "MeadowLandings", 6, 8),
)


def inspect(path, expected):
    data = json.loads(subprocess.check_output([
        "ffprobe", "-v", "error", "-show_streams", "-show_chapters", "-print_format", "json", path
    ]))
    video, audio = [next(s for s in data["streams"] if s["codec_type"] == k) for k in ("video", "audio")]
    if (video["r_frame_rate"] != "60/1" or int(video["nb_frames"]) != expected
            or int(audio["sample_rate"]) != SOUND or audio["channels"] != 2
            or abs(float(audio["duration"]) - expected / FPS) > .003):
        raise ValueError(f"Unexpected length, time base or sound layout in {path}")
    return [ch["tags"]["title"] for ch in data["chapters"]]


def assemble(folder, output):
    stream = ["ffmpeg", "-nostdin", "-v", "error", "-y", "-filter_complex_threads", "2"]
    sizes = {key: [shot.frames for shot in studies(name)] for key, name in FILMS.items()}
    for key, frames in sizes.items():
        inspect(folder / f"{key}.mp4", sum(frames))
    total = 0
    metadata = [";FFMETADATA1", "title=Petalwake · Flight practice"]
    filters = []
    for i, (title, key, first, last) in enumerate(PARTS):
        start = sum(sizes[key][:first - 1])
        n = sum(sizes[key][first - 1:last])
        metadata.extend(["[CHAPTER]", f"TIMEBASE=1/{FPS}", f"START={total}", f"END={total+n}", f"title={title}"])
        total += n
        stream += ["-ss", f"{start/FPS:.9f}", "-t", f"{(n+2)/FPS:.9f}", "-threads", "2",
                   "-i", str(folder / f"{key}.mp4")]
        filters.append(
            f"[{i}:v]trim=end_frame={n},setpts=N/({FPS}*TB),"
            "scale=1280:720:flags=lanczos:force_original_aspect_ratio=decrease:force_divisible_by=2,"
            f"pad=1280:720:(ow-iw)/2:(oh-ih)/2:0x11272A,setsar=1,format=yuv420p[v{i}]")
        end = n / FPS
        fade = .62 if i == len(PARTS) - 1 else .073
        filters.append(
            f"[{i}:a]atrim=end_sample={n*(SOUND//FPS)},asetpts=N/SR/TB,"
            f"afade=t=in:d=0.054,afade=t=out:st={end-fade:.8f}:d={fade},volume=4dB[a{i}]")
    count = len(PARTS)
    filters.append("".join(f"[v{i}][a{i}]" for i in range(count)) + f"concat=n={count}:v=1:a=1[v][a]")
    bitrate = int(23_950_000 * 8 * FPS / total / 1000) - 160
    output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output.parent) as tmp:
        work = Path(tmp)
        chapters = work / "chapters.txt"
        chapters.write_text("\n".join(metadata) + "\n")
        movie = work / output.name
        stream += ["-f", "ffmetadata", "-i", str(chapters), "-filter_complex", ";".join(filters),
                   "-map", "[v]", "-map", "[a]", "-map_metadata", str(count), "-map_chapters", str(count),
                   "-c:v", "libx264", "-threads", "6", "-preset", "medium", "-b:v", f"{bitrate}k",
                   "-g", "120", "-color_primaries", "bt709", "-color_trc", "bt709", "-colorspace", "bt709",
                   "-passlogfile", str(work / "join"), "-c:a", "aac", "-b:a", "160k"]
        subprocess.run(stream + ["-pass", "1", "-f", "null", "-"], check=True)
        subprocess.run(stream + ["-pass", "2", "-movflags", "+faststart", str(movie)], check=True)
        if inspect(movie, total) != [p[0] for p in PARTS] or movie.stat().st_size >= 25_000_000:
            raise ValueError("Check the chapter markers and size of the preview")
        subprocess.run(["ffmpeg", "-nostdin", "-v", "error", "-xerror", "-i", str(movie), "-f", "null", "-"],
                       check=True)
        movie.replace(output)
    print(f"{output} · {total} frames · {total / FPS:.2f} s · {output.stat().st_size:,} bytes")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", nargs="?", type=Path, default=Path("Proof/Tests"))
    parser.add_argument("--out", type=Path)
    opts = parser.parse_args()
    assemble(opts.source, opts.out or opts.source / "FlightPractice.mp4")
