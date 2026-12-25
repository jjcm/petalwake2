#!/usr/bin/env bash
# Before and after from actual gameplay. Use a cold capture of workshop,
# or a second set of takes with the gestures in motion, for the right side.
set -euo pipefail
root=Saved/Review/Garden
old="$root/Before/saltwind"
new="$root/${1:?Directory under Saved/Review/Garden containing the workshop study}/workshop"
out="Proof/Tests/${2:-Saltwind}.jpg"
label="${3:-The new courtyard}"
heading="/System/Library/Fonts/Supplemental/Georgia.ttf"
typeface="/System/Library/Fonts/Supplemental/Arial Bold.ttf"
for f in "$old/study-00000.png" "$new/study-00006.png";do test -s "$f";done
magick -size 2776x1460 'xc:#142529' -fill '#f2eacd' -font "$heading" -pointsize 65 \
    -annotate +54+92 "Saltwind Isle" -fill '#f1c47c' -font "$typeface" -pointsize 31 \
    -annotate +2374+79 'P E T A L W A K E' -fill '#c7ddd4' -pointsize 32 \
    -annotate +54+162 "Earlier build" -annotate +1404+162 "$label" \
    \( "$old/study-00000.png" -resize 1320x \) -geometry +54+200 -composite \
    \( "$new/study-00006.png" -resize 1320x \) -geometry +1404+200 -composite \
    \( "$new/study-00008.png" -resize '878x456^' -gravity center -extent 878x456 \) -gravity northwest -geometry +54+970 -composite \
    \( "$new/study-00009.png" -resize '878x456^' -gravity center -extent 878x456 \) -gravity northwest -geometry +950+970 -composite \
    \( "$new/study-00010.png" -resize '878x456^' -gravity center -extent 878x456 \) -gravity northwest -geometry +1846+970 -composite \
    -sampling-factor 4:4:4 -quality 96 "$out"
