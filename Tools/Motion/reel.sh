#!/bin/bash
# Film the short route with the same input, motion and audio as gameplay.
set -euo pipefail
cd "$(dirname "$0")/../.."
app="${PETAL_APP:-$PWD/Builds/Mac/Petalwake.app}"
binary=$(/usr/libexec/PlistBuddy -c 'Print :CFBundleExecutable' "$app/Contents/Info.plist")
export PROOF_DIR="${1:-$PWD/Saved/Tests/FlightSchool-$(date +%Y%m%d-%H%M%S)}"
export PETAL_SCENE="${PETAL_SCENE:-ribbons}"
offsets=()
if [[ "$PETAL_SCENE" == braking ]]; then
    export WIDTH="${WIDTH:-1024}" HEIGHT="${HEIGHT:-1024}"
    offsets=(-StudyLeads=0:0:0)
elif [[ "$PETAL_SCENE" == bracing ]]; then
    export WIDTH="${WIDTH:-1088}" HEIGHT="${HEIGHT:-816}"
else
    export WIDTH="${WIDTH:-1920}" HEIGHT="${HEIGHT:-1080}"
fi
case "$PETAL_SCENE" in
    ribbons) export FPS_LIMIT=30 ;;
    bracing) export FPS_LIMIT=120 ;;
    ribbons60|rudder60|grasp60|planted60|turnover|getup|unfurl|meadowlandings|highpass|flightkeys|takeoff|braking) export FPS_LIMIT=60 ;;
    *) echo "Select a supported motion study with PETAL_SCENE" >&2; exit 2 ;;
esac
if [[ "${2:-}" != --encode ]]; then
    test ! -e "$PROOF_DIR/engine.log"
    python3 Tools/studies.py "$PETAL_SCENE" "$PROOF_DIR"
    bash Tools/test.sh "$app/Contents/MacOS/$binary" -Study -UseFixedTimeStep "-FPS=$FPS_LIMIT" "-FilmHz=$FPS_LIMIT" \
        ${offsets[@]+"${offsets[@]}"} -MixProof -NativeDetail -InspectEveryFrame -WeaveProbe -SewReport -FitProbe -CastProbe \
        > "$PROOF_DIR/engine.log" 2>&1 || {
        tail -14 "$PROOF_DIR/engine.log"
        exit 1
    }
fi
tail -4 "$PROOF_DIR/engine.log"
mkdir -p Proof/Tests
case "$PETAL_SCENE" in
    ribbons|ribbons60) target=FlightSchool ;;
    rudder60) target=Tailwind ;;
    grasp60) target=Hands/Underhand ;;
    planted60) target=Pawsteps ;;
    turnover) target=Hillside ;;
    getup) target=GetUp ;;
    unfurl) target=OffTheBroom ;;
    meadowlandings) target=MeadowLandings ;;
    highpass) target=HighPass ;;
    takeoff) target=TakingFlight ;;
    braking)
        python="${PETAL_PYTHON:-Saved/tools-env/bin/python}"
        [[ -x "$python" ]] || python=python3
        exec "$python" Tools/Motion/braking_review.py "$PROOF_DIR" "${PETAL_FILM:-Proof/Tests/LandingAtSpeed.mp4}"
        ;;
    bracing)
        python="${PETAL_PYTHON:-Saved/tools-env/bin/python}"
        [[ -x "$python" ]] || python=python3
        exec "$python" Tools/Motion/impact_review.py "$PROOF_DIR" "${PETAL_FILM:-Proof/Tests/Bracing.mp4}"
        ;;
    flightkeys)
        python="${PETAL_PYTHON:-Saved/tools-env/bin/python}"
        [[ -x "$python" ]] || python=python3
        exec "$python" Tools/Motion/flight_review.py "$PROOF_DIR" "${PETAL_FILM:-Proof/Tests/FlightKeys.mp4}"
        ;;
esac
output="${PETAL_FILM:-Proof/Tests/$target.mp4}"
mkdir -p "$(dirname "$output")"
# The music engine keeps playing between takes, skipping only pre-roll.
# Preserve sample alignment and take only the first and last fades here.
settings=$(python3 - "$PROOF_DIR" <<'PY'
import csv
import os
from pathlib import Path
import sys
import wave
from Tools.studies import studies

p = Path(sys.argv[1])
assert (p/"result.txt").stat().st_size>0
with (p/"takes.csv").open() as f:
    shots = list(csv.DictReader(f))
fps = int(os.environ["FPS_LIMIT"])
expected = [q.frames for q in studies(os.environ["PETAL_SCENE"])]
assert [int(q["frames"]) for q in shots] == expected
pictures = sum(expected)
assert len(list(p.glob("study-*.png"))) == pictures
with wave.open(str(p/"wind.wav")) as sound:
    assert sound.getframerate()==48000 and sound.getnchannels()==2
    assert sound.getnframes()==pictures*(48000//fps)
print(f"{pictures/fps-.823:.4f}", int(23600*8*fps/pictures)-182)
PY
)
read -r fade bitrate <<<"$settings"
stream=(-nostdin -y -loglevel error -framerate "$FPS_LIMIT" -start_number 0
        -i "$PROOF_DIR/study-%05d.png" -i "$PROOF_DIR/wind.wav" -map 0:v:0
        -vf "scale=in_range=full:out_range=limited:out_color_matrix=bt709,format=yuv420p"
        -c:v libx264 -threads 9 -color_primaries bt709 -color_trc bt709 -colorspace bt709)
mix=(-map 1:a:0 -c:a aac -af "afade=t=in:d=0.115,afade=t=out:st=${fade}:d=0.813"
     -movflags +faststart -metadata title="Petalwake · ${target##*/}")
if [[ "$PETAL_SCENE" == meadowlandings || "$PETAL_SCENE" == highpass || "$PETAL_SCENE" == takeoff ]]; then
    # Two passes keep the original frame rate and stereo mix within
    # the same 25,000,000 byte limit as the other short films.
    logs=$(mktemp -d "$PROOF_DIR/encode.XXXXXXXX")
    trap 'rm -r -- "$logs"' EXIT
    stream+=(-preset fast -b:v "${bitrate}k" -passlogfile "$logs/cuts")
    nice -n 10 ffmpeg "${stream[@]}" -pass 1 -an -f null /dev/null
    nice -n 10 ffmpeg "${stream[@]}" -pass 2 "${mix[@]}" -b:a 160k "$output"
    [[ $(wc -c < "$output") -lt 25000000 ]]
    nice -n 10 ffmpeg -nostdin -v error -xerror -i "$output" -f null -
else
    nice -n 10 ffmpeg "${stream[@]}" -crf 15 -preset medium "${mix[@]}" -b:a 224k "$output"
fi
ffprobe -v error -show_entries stream=codec_name,width,height,duration,nb_frames -of csv=p=0 "$output"
