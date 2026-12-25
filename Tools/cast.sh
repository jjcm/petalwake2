#!/bin/bash
# Nine close camera views rendered in real time in the playable valley.
set -euo pipefail
cd "$(dirname "$0")/.."
captures="${1:?Pass the directory from the faces test}"
destination="${2:-Proof/Neighbors.jpg}"
faces=()

function petalwake_portrait {
    local path shift_x focused
    path=$(printf '%s/%s/study-%05d.png' "$captures" "$1" "$2")
    test -s "$path"
    shift_x=$(printf '%+d' "$3")

    # A sharp wall behind an out-of-focus face can fool a whole-frame
    # check. Measure detail around the eyes using the RMS difference
    # from a blur. This probe never changes the frames in the montage.
    focused=$(magick "$path" -alpha off -gravity center \
        -crop "${eyes}${shift_x}${shift_y}" +repage -colorspace Gray \
        \( +clone -blur "$blur" \) -compose difference -composite \
        -format '%[fx:255*sqrt(mean^2+standard_deviation^2)>4.5]' info:)
    if [[ "$focused" != 1 ]]; then
        echo "Soft portrait in $path. Repeat the faces check with the close-up lens." >&2
        exit 1
    fi
    faces+=( '(' "$path" -gravity center -crop "${crop}${shift_x}+0" +repage ')' )
}

if [[ -d "$captures/cast" ]]; then
    # Full HD stills. Each offset follows the actor across the fixed lens.
    crop=1257x1080 eyes=414x306 shift_y=-48 blur=0x4.5
    petalwake_portrait cast 8 112  # Lark
    petalwake_portrait cast 7 -18  # Pip
    petalwake_portrait cast 0 0    # Tilda
    petalwake_portrait cast 1 15   # Briony
    petalwake_portrait cast 4 0    # Anja
    petalwake_portrait cast 2 0    # Oren
    petalwake_portrait cast 5 0    # Nils
    petalwake_portrait cast 3 0    # Rosa
    petalwake_portrait cast 6 0    # Kit
else
    # Older recordings only have the two 720p acting studies.
    crop=838x720 eyes=276x204 shift_y=-32 blur=0x3
    petalwake_portrait whiskers 193 109
    petalwake_portrait whiskers 21 -7
    petalwake_portrait portraits 52 54
    petalwake_portrait portraits 113 13
    petalwake_portrait portraits 262 -25
    petalwake_portrait portraits 130 -42
    petalwake_portrait portraits 377 220
    petalwake_portrait portraits 227 -13
    petalwake_portrait portraits 438 -2
fi
magick montage -font /System/Library/Fonts/Supplemental/Arial.ttf \
    "${faces[@]}" -gravity center -tile 3x3 -geometry '720x619+3+3' \
    -background '#142c30' -quality 95 "$destination"
