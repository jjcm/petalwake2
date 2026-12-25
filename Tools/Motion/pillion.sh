#!/usr/bin/env bash
# Match two frames from the original continuous flight to a later set
# of single-frame, full-simulation inspection takes.
set -euo pipefail
cd "$(dirname "$0")/../.."
root=Saved/Review/Garden
a="$root/Hems32/fourpaws"
b="$root/$1/padcheck"
python3 - "$a" "$b" <<'PY'
import csv,sys
from pathlib import Path
def shots(directory):
    return list(csv.DictReader((Path(directory)/"takes.csv").open()))
first,second = map(shots, sys.argv[1:])
for take, idx, pick in [(0,99,3),(1,290,10)]:
    q = dict(first[take])
    offset = sum(int(x['frames']) for x in first[:take])
    q["warmup"] = str(int(q["warmup"]) + idx - offset)
    q["frames"] = "1"
    assert q == second[pick]
PY
heading="/System/Library/Fonts/Supplemental/Georgia.ttf"
typeface="/System/Library/Fonts/Supplemental/Arial Bold.ttf"
magick -size 2560x1618 'xc:#142529' -fill '#f2eacd' -font "$heading" -pointsize 58 \
    -annotate +44+78 "Pip in a headwind" -fill '#f1c47c' -font "$typeface" -pointsize 29 \
    -annotate +2192+69 'P E T A L W A K E' -fill '#c7ddd4' -pointsize 31 \
    -annotate +44+143 'Earlier build' -annotate +1292+143 'Bracing on the pad' \
    \( "$a/study-00099.png" -resize 1224x \) -geometry +44+173 -composite \
    \( "$b/study-00003.png" -resize 1224x \) -geometry +1292+173 -composite \
    \( "$a/study-00290.png" -resize 1224x \) -geometry +44+886 -composite \
    \( "$b/study-00010.png" -resize 1224x \) -geometry +1292+886 -composite \
    -sampling-factor 4:4:4 -quality 94 Proof/Tests/Pillion.jpg
