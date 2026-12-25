#!/bin/bash
# Two-pass H.264 for the tours and camera comparison under 25,000,000 bytes.
set -euo pipefail
cd "$(dirname "$0")/.."
source_file="${1:-Proof/Tests/FirstLight.mp4}"
destination="${2:-${source_file%.mp4}-Share.mp4}"
test -f "$source_file"
if [[ -e "$destination" ]]; then
    echo "Choose a new path for the share copy. Already present $destination" >&2
    exit 1
fi
command -v ffmpeg >/dev/null
command -v ffprobe >/dev/null
mkdir -p Saved/Tests "$(dirname "$destination")"
work=$(mktemp -d "$PWD/Saved/Tests/Share.XXXXXXXX")
trap 'rm -r -- "$work"' EXIT
film="$work/Share.mp4"
case "${3:-}" in
    "")
        width=1280 height=720 frames=1920
        rates=(2890 2800 2670)
        audio=(-c:a aac -b:a 128k -ac 2 -ar 48000)
        title="First Light"
        ;;
    --treetops)
        width=1536 height=684 frames=1101
        rates=(4900 4720 4520)
        audio=(-c:a copy)
        title="Over the Treetops"
        ;;
    --round)
        # The take runs through four seconds past the last delivery.
        # Keep every frame and all chapter cuts when the route changes.
        width=960 height=540
        frames=$(ffprobe -v error -select_streams v:0 -show_entries stream=nb_frames -of csv=p=0 "$source_file")
        [[ "$frames" =~ ^[0-9]+$ ]] && ((frames > 0)) || exit 1
        target=$((193000 * 30 / frames - 112))
        ((target > 0)) || exit 1
        rates=("$target" "$((target * 97 / 100))" "$((target * 92 / 100))")
        audio=(-c:a aac -b:a 112k -ac 2 -ar 48000)
        title="Morning Round"
        ;;
    *) echo "Expected an input, destination and optional --treetops or --round" >&2; exit 1 ;;
esac
seconds=$(ffprobe -v error -show_entries format=duration -of csv=p=0 "$source_file")
python3 -c 'import sys
if abs(float(sys.argv[1])-int(sys.argv[2])/30)>.05: raise SystemExit("Unexpected film length")' "$seconds" "$frames"

# Allow for the container, packet boundaries and encoder variance. Retain
# the original stereo wind, score and effects. Retry if the encoder overshoots.
for bitrate in "${rates[@]}"; do
    for pass in 1 2; do
        output=(-an -f null /dev/null)
        if [[ $pass == 2 ]]; then
            output=(-map 0:a:0 -map_chapters 0 "${audio[@]}" -movflags +faststart
                    -metadata title="Petalwake · $title" "$film")
        fi
        nice -n 12 ffmpeg -loglevel error -nostdin -y -threads 4 -i "$source_file" \
            -map 0:v:0 -filter_threads 3 \
            -vf "fps=30,scale=$width:$height:flags=lanczos+accurate_rnd+full_chroma_int,setsar=1" \
            -preset slow -threads 7 -c:v libx264 -profile:v high -level 4.0 -pix_fmt yuv420p \
            -b:v "${bitrate}k" -g 90 -pass "$pass" -passlogfile "$work/share" \
            -colorspace bt709 -color_primaries bt709 -color_trc bt709 "${output[@]}"
    done
    if [[ $(wc -c < "$film") -lt 25000000 ]]; then break; fi
done
nice -n 10 ffmpeg -nostdin -v error -xerror -threads 4 -i "$film" -map 0:v -map 0:a -f null -
python3 - "$film" "$width" "$height" "$frames" "$source_file" "${3:-}" <<'PY'
from pathlib import Path
import json, subprocess, sys

p = Path(sys.argv[1])
width, height, frames = map(int, sys.argv[2:5])
duration = frames / 30
info = json.loads(subprocess.check_output([
    "ffprobe", "-v", "error", "-show_streams", "-show_format", "-show_chapters", "-of", "json", str(p)
]))
video, sound = [s for s in info["streams"] if s["codec_type"] in ("video", "audio")]
if sys.argv[6] == "--round":
    source = json.loads(subprocess.check_output([
        "ffprobe", "-v", "error", "-show_chapters", "-of", "json", sys.argv[5]
    ]))
    def markers(data):
        return [(c["tags"]["title"], c["start_time"], c["end_time"]) for c in data["chapters"]]
    if len(info["chapters"]) != 8 or markers(source) != markers(info):
        raise SystemExit("The delivery chapters changed")
if ((video["codec_name"], video["width"], video["height"], video["r_frame_rate"],
     int(video["nb_frames"])) != ("h264", width, height, "30/1", frames)
        or (sound["codec_name"], sound["channels"], sound["sample_rate"]) != ("aac", 2, "48000")
        or abs(float(sound["duration"]) - duration) > .04
        or abs(float(info["format"]["duration"]) - duration) > .04
        or p.stat().st_size >= 25_000_000):
    raise SystemExit("Unexpected format, duration or file size")
print(f"Verified {frames:,} frames and {duration:g} s of stereo sound in {p.stat().st_size:,} bytes.")
PY
cp -n "$film" "$destination"
cmp "$film" "$destination"
echo "$destination"
