#!/bin/bash
# Record the garment test in the signed game, including its own stereo mix.
set -euo pipefail
cd "$(dirname "$0")/../.."
app="${PETAL_APP:-$PWD/Builds/Mac/Petalwake.app}"
binary=$(/usr/libexec/PlistBuddy -c 'Print :CFBundleExecutable' "$app/Contents/Info.plist")
export PROOF_DIR="${1:-$PWD/Saved/Tests/Couture-$(date +%Y%m%d-%H%M%S)}" WIDTH=1600 HEIGHT=900
test ! -e "$PROOF_DIR/engine.log"
python3 Tools/studies.py couture "$PROOF_DIR"
bash Tools/test.sh "$app/Contents/MacOS/$binary" -Study -UseFixedTimeStep -FPS=30 \
    -MixProof -NativeDetail -InspectEveryFrame -WeaveProbe -SewReport >"$PROOF_DIR/engine.log" 2>&1 || {
    tail -14 "$PROOF_DIR/engine.log"
    exit 1
}
tail -4 "$PROOF_DIR/engine.log"
# Cut on the step, after the lens has cleared the balcony geraniums.
mkdir -p Proof/Tests
out=Proof/Tests/ThreadAndWind.mp4
nice -n 10 ffmpeg -nostdin -y -loglevel error -framerate 30 -start_number 0 \
    -i "$PROOF_DIR/study-%05d.png" -i "$PROOF_DIR/wind.wav" \
    -filter_complex "[0:v]select='not(between(n,83,104))',setpts=N/(30*TB),scale=in_range=full:out_range=limited:out_color_matrix=bt709,format=yuv420p[film];[1:a]asplit=2[x][y];[x]atrim=end_sample=132800,afade=t=in:d=0.15[first];[y]atrim=start_sample=168000,asetpts=PTS-STARTPTS,afade=t=in:d=0.07[second];[first][second]concat=n=2:v=0:a=1,afade=t=out:st=20.6:d=0.52[mix]" \
    -map '[film]' -map '[mix]' -c:a aac -b:a 224k \
    -c:v libx264 -threads 10 -crf 15 -preset medium -color_primaries bt709 -color_trc bt709 \
    -colorspace bt709 -movflags +faststart -metadata title="Petalwake · Thread and Wind" "$out"
ffprobe -v error -show_entries stream=codec_name,width,height,duration,nb_frames -of csv=p=0 "$out"
