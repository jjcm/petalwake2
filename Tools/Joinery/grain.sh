#!/usr/bin/env bash
# Matched crops of the same UE frames. Use the carving study at native
# 1920 x 1080 with and without -OriginalGrain. Never grade either frame.
set -euo pipefail
raw="${1:-Raw3}" finish="${2:-Restored}"
root=Saved/Review/Garden
for run in "$raw" "$finish"; do
    test -s "$root/$run/carving/result.txt"
done
cmp "$root/$raw/carving/takes.csv" "$root/$finish/carving/takes.csv"
sans="/System/Library/Fonts/Supplemental/Arial.ttf"
bold="/System/Library/Fonts/Supplemental/Arial Bold.ttf"
serif="/System/Library/Fonts/Supplemental/Georgia.ttf"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
ink='#eae2cc'
base='#172627'
light='#aec9bf'
for run in "$raw" "$finish"; do
    if [[ "$run" == "$raw" ]];then
        caption="TRELLIS.2   /   Original texture"
    else
        caption="TRELLIS.2   /   Nano Banana 3 detail"
    fi
    magick -background "$base" -fill "$ink" -font "$bold" -gravity west -pointsize 28 -size 832x74 label:"$caption" "$tmp/$run-title.png"
    for frame in 02 05 06; do
        case $frame in
            02) crop=832x428+567+356 ;;
            05) crop=832x428+545+416 ;;
            06) crop=832x428+8+118 ;;
        esac
        f="$root/$run/carving/study-000$frame.png"
        test "$(magick identify -ping -format '%wx%h' "$f")" = 1920x1080
        magick "$f" -crop "$crop" +repage "$tmp/$run-$frame.png"
    done
    magick "$tmp/$run-title.png" "$tmp/$run-02.png" -size 832x12 "xc:$base" \
        "$tmp/$run-05.png" -size 832x12 "xc:$base" "$tmp/$run-06.png" -append "$tmp/$run.png"
done
magick "$tmp/$raw.png" -size 16x1382 "xc:$base" "$tmp/$finish.png" +append "$tmp/pair.png"
magick -size 1760x1624 "xc:$base" -font "$serif" -fill "$ink" -pointsize 52 -annotate +40+76 'The cooper and the carpenter' \
    -font "$bold" -fill '#e3b876' -pointsize 21 -annotate +1446+68 'P E T A L W A K E' \
    "$tmp/pair.png" -geometry +40+105 -composite \
    -font "$sans" -pointsize 26 -fill "$light" \
    -annotate +40+1542 'Cask, lintel and shutter   /   100% crops from matching Unreal Engine frames' \
    -annotate +40+1583 'Same camera, geometry and light. The right side adds fine detail from 4K edits to the original materials.' \
    -sampling-factor 4:4:4 -quality 98 Proof/Tests/Grain.jpg
