#!/bin/bash
# Use the exact same output frames from the two game cameras and the
# uncut stereo track from the front. No retiming or frame generation.
set -euo pipefail
cd "$(dirname "$0")/../.."
root="${1:?Supply the result of applause.sh}"
test -s "$root/front/applause.json"
for trace in speaker-00-5.bin speaker-01-1.bin neighbours.csv; do
    cmp "$root"/{front,side}/"$trace"
done
output="$root/TwoViews.mp4"
for view in front side; do
    test "$(find "$root/$view" -name 'study-*.png' | wc -l)" -eq 612
done
nice -n 10 ffmpeg -nostdin -v error -y -threads 3 -framerate 60 -start_number 0 \
    -i "$root/front/study-%05d.png" -threads 3 -framerate 60 -start_number 0 \
    -i "$root/side/study-%05d.png" -i "$root/front/wind.wav" -filter_complex_threads 3 \
    -filter_complex "[0:v]crop=1280:1080:320:0[a];[1:v]crop=1280:1080:320:0[b];[a][b]hstack,drawbox=x=1278:y=0:w=4:h=ih:color=0x142625:t=fill,scale=in_range=full:out_range=limited:out_color_matrix=bt709,format=yuv420p[v]" \
    -map '[v]' -map 2:a -c:v libx264 -crf 15 -threads 5 -preset slow \
    -colorspace bt709 -color_trc bt709 -color_primaries bt709 -movflags +faststart \
    -af 'volume=3,afade=t=in:st=0:d=0.05,afade=t=out:st=10:d=0.2' -c:a aac -b:a 192k \
    -metadata title='Petalwake · Kit and Anja' "$output"
ffmpeg -nostdin -v error -xerror -i "$output" -f null -
python3 - "$output" <<'PY'
import hashlib
import json
from pathlib import Path
import subprocess
import sys
info = json.loads(subprocess.check_output(["ffprobe", "-v", "error", "-of", "json",
                                          "-show_streams", "-show_format", sys.argv[1]]))
v, a = info["streams"]
if (v["width"] != 2560 or v["height"] != 1080 or int(v["nb_frames"]) != 612
        or v["r_frame_rate"] != "60/1" or a["channels"] != 2 or int(a["sample_rate"]) != 48000
        or abs(float(a["duration"])-10.2) > .015 or abs(float(v["duration"])-10.2) > .001):
    raise ValueError("Unexpected synchronized camera output")
print("Verified 612 frame pairs with 10.2 seconds of stereo audio", info["format"]["size"], "bytes")

# The full capture includes the third audio control and a pose-space coat
# measurement. Bind those results to the delivered movie on every export.
def sha(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


movie = Path(sys.argv[1])
folder = movie.parent
if (folder / "Pockets.json").is_file():
    applause = json.loads((folder / "front/applause.json").read_text())
    pockets = json.loads((folder / "Pockets.json").read_text())
    matched = {}
    for trace in ("neighbours.csv", "speaker-00-5.bin", "speaker-01-1.bin"):
        hashes = {sha(folder / view / trace) for view in ("front", "side", "quiet")}
        if len(hashes) != 1:
            raise ValueError(f"Different performances in {trace}")
        matched[trace] = hashes.pop()
    if (pockets["contact_frames"] != applause["Kit"]["picture_frames"]
            or pockets["pose_sha256"] != matched["speaker-00-5.bin"]):
        raise ValueError("The coat test does not match the rendered performance")
    report = {
        "frames": int(v["nb_frames"]), "fps": 60, "stereo_hz": int(a["sample_rate"]),
        "description": "Both cameras show the same performance. The stereo track comes from the front view. "
                       "A third recording with glove sounds muted isolates the impact peaks.",
        "bytes": movie.stat().st_size,
        "sha256": sha(movie),
        "executable_sha256": (folder / "game.sha256").read_text().split()[0],
        "matched_sha256": matched,
        "applause": applause,
        "pockets": pockets,
    }
    movie.with_suffix(".json").write_text(json.dumps(report, indent=2, allow_nan=False) + "\n")
PY
