#!/bin/bash
# full-res 16:9 and 32:9 replays of the companions study. Never upscale.
set -euo pipefail
cd "$(dirname "$0")/.."
standard=${1:?Pass the finished 3840x2160 companions directory}
wide=${2:?Pass the finished 5120x1440 companions directory}
python3 - "$standard" "$wide" <<'PY'
from pathlib import Path
import csv, sys
from PIL import Image

def read(file):
    with file.open() as stream:
        return list(csv.DictReader(stream))

def validate(root, size):
    takes = read(root / "takes.csv")
    rows = read(root / "flight.csv")
    if len(takes) != 17 or len(rows) != 1 + sum(int(t["warmup"]) + 1 for t in takes):
        raise ValueError("Incomplete replay")
    if any(t["ui"] != "14" or t["frames"] != "1" for t in takes):
        raise ValueError("Use the companions study with Pip aboard")
    if any(r["aboard"] != "1" or r["native"] != "1" or float(r["scale"]) != 100 for r in rows):
        raise ValueError("Lost the passenger or native rendering")
    for i in range(len(takes)):
        with Image.open(root / f"study-{i:05d}.png") as im:
            if im.size != size:
                raise ValueError(f"Wrong picture size on take {i}")
            im.verify()
    return takes, [(r["x"], r["y"], r["z"], r["t"]) for r in rows]

if validate(Path(sys.argv[1]), (3840, 2160)) != validate(Path(sys.argv[2]), (5120, 1440)):
    raise ValueError("The two aspect ratios used different flight paths")
PY

work=$(mktemp -d "$PWD/Saved/Review/Postcards.XXXXXXXX")
mkdir "$work/4K" "$work/Ultrawide"
function print_set {
    local folder="$1" target="$2" montage="$3" layout="$4" scale="$5"
    shift 5
    local pictures=()
    local pair path name
    for pair in "$@"; do
        path=$(printf '%s/study-%05d.png' "$folder" "${pair%% *}")
        name="$work/$target/${pair#* }.png"
        cp "$path" "$name"
        cmp -s "$path" "$name"
        pictures+=("$name")
    done
    magick montage -font /System/Library/Fonts/Supplemental/Arial.ttf "${pictures[@]}" \
        -geometry "$scale" -tile "$layout" -background '#13292d' -quality 94 "$work/$montage.jpg"
}
print_set "$standard" 4K Postcards 2x4 '1000x563+2+2' \
    '0 Bellflower' '2 TheWave' '4 MirrorTarn' '6 Anemones' '9 GullPoint' \
    '11 TheArch' '12 Snowmelt' '15 Skylight'
print_set "$wide" Ultrawide Panoramas 1x6 '1440x405+0+2' \
    '0 Bellflower' '4 MirrorTarn' '9 GullPoint' '10 OpenSea' '13 Valley' '15 Skylight'
mkdir -p Proof/{4K,Ultrawide}
cp "$work"/4K/*.png Proof/4K/
cp "$work"/Ultrawide/*.png Proof/Ultrawide/
cp "$work"/*.jpg Proof/
echo "Published eight full-size stills and six panoramas from $work"
