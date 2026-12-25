#!/bin/bash
# Capture the local app once. Pass a completed capture folder to re-encode.
set -euo pipefail
cd "$(dirname "$0")/.."
command -v ffmpeg >/dev/null
command -v ffprobe >/dev/null
mkdir -p Saved/Tests Proof/Tests
name=Petalwake-Flight
target=Proof
rate=30
scene=reel
description="Flight in the Mac game"
if [[ ${1:-} == --firstlight ]]; then
    shift
    name=FirstLight
    target=Proof/Tests
    rate=60
    scene=firstlight
    description="A morning with Lark and Pip in the Mac game"
fi
target="${PETAL_FILM_DIR:-$target}"
mkdir -p "$target"
check_capture() {
    if [[ $scene == firstlight ]]; then
        python3 Tools/check_reel.py --firstlight "$@"
    else
        python3 Tools/check_reel.py "$@"
    fi
}
if [[ -n "${1:-}" ]]; then
    directory="$1"
else
    directory=$(mktemp -d "$PWD/Saved/Tests/Film.XXXXXXXX")
    app="${PETAL_APP:-$PWD/Builds/Mac/Petalwake.app}"
    exe=$(/usr/libexec/PlistBuddy -c 'Print :CFBundleExecutable' "$app/Contents/Info.plist")
    codesign --verify --deep "$app"
    echo "Recording in $directory"
    python3 Tools/studies.py "$scene" "$directory"
    WIDTH=1920 HEIGHT=1080 PROOF_DIR="$directory" FPS_LIMIT=$rate bash Tools/test.sh \
        "$app/Contents/MacOS/$exe" -Study -UseFixedTimeStep -FPS=$rate -FilmHz=$rate -NativeDetail \
        -MixProof -InspectEveryFrame > "$directory/engine.log" 2>&1 || {
        tail -18 "$directory/engine.log"
        exit 1
    }
    tail -8 "$directory/engine.log"
fi
check_capture "$directory"
movie="$directory/$name.mp4"
nice -n 12 ffmpeg -y -loglevel error -framerate "$rate" -start_number 0 \
    -i "$directory/study-%05d.png" -i "$directory/wind.wav" \
    -map 0:v:0 -map 1:a:0 -vf 'scale=in_range=full:out_range=limited:out_color_matrix=bt709,format=yuv420p' \
    -c:v libx264 -threads 10 -crf 15 -preset medium -color_primaries bt709 -color_trc bt709 -colorspace bt709 \
    -af 'afade=t=out:st=63.25:d=0.75' -c:a aac -b:a 224k -movflags +faststart \
    -metadata title='Petalwake' -metadata comment="$description. Music by the in-game First Post ensemble." \
    "$movie"
check_capture "$directory" "$movie"
cp "$movie" "$target/$name.mp4"
du -h "$target/$name.mp4"
