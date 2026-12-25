#!/usr/bin/env bash
# Compare the same takes under the same lens, without grading.
set -euo pipefail
root=Saved/Review/Garden
dest=${3:-Proof/Tests}
mkdir -p "$dest"
make_comparison () {
    local title="$1" before="$2" after="$3" study="$4" f="$5" g="$6" name="$7" label="$8"
    local a="$root/$before/$study" b="$root/$after/$study"
    local heading="/System/Library/Fonts/Supplemental/Georgia.ttf"
    local typeface="/System/Library/Fonts/Supplemental/Arial Bold.ttf"
    cmp "$a/takes.csv" "$b/takes.csv"
    for path in "$a" "$b";do test -s "$path/result.txt";done
    magick -size 2560x1576 'xc:#142529' -fill '#f2eacd' -font "$heading" -pointsize 58 \
        -annotate +44+78 "$title" -fill '#f1c47c' -font "$typeface" -pointsize 29 \
        -annotate +2192+69 'P E T A L W A K E' -fill '#c7ddd4' -pointsize 31 \
        -annotate +44+145 'Earlier build' -annotate +1292+145 "$label" \
        \( "$a/study-000$f.png" -resize 1224x \) -geometry +44+174 -composite \
        \( "$b/study-000$f.png" -resize 1224x \) -geometry +1292+174 -composite \
        \( "$a/study-000$g.png" -resize '1224x644^' -gravity center -extent 1224x644 \) -gravity northwest -geometry +44+886 -composite \
        \( "$b/study-000$g.png" -resize '1224x644^' -gravity center -extent 1224x644 \) -gravity northwest -geometry +1292+886 -composite \
        -sampling-factor 4:4:4 -quality 96 "$dest/$name.jpg"
}
grip_comparison () {
    local a="$root/Vault16/gauntlets" b="$root/$1/gauntlets"
    cmp "$a/takes.csv" "$b/takes.csv"
    for path in "$a" "$b";do test -s "$path/result.txt";done
    # Use the same windows in both takes. The raw captures were
    # rendered at different resolutions with the same lens and aspect.
    magick -size 1904x1264 'xc:#142529' -fill '#f2eacd' \
        -font "/System/Library/Fonts/Supplemental/Georgia.ttf" -pointsize 52 \
        -annotate +38+69 'Holding the broom' -fill '#f1c47c' \
        -font "/System/Library/Fonts/Supplemental/Arial Bold.ttf" -pointsize 25 \
        -annotate +1560+62 'P E T A L W A K E' -fill '#c7ddd4' -pointsize 27 \
        -annotate +38+123 'Earlier build' -annotate +962+123 'Fitted gloves and leather binding' \
        \( "$a/study-00002.png" -resize 1440x -crop 904x530+0+239 +repage \) -geometry +38+148 -composite \
        \( "$b/study-00002.png" -resize 1440x -crop 904x530+0+239 +repage \) -geometry +962+148 -composite \
        \( "$a/study-00016.png" -resize 1440x -crop 904x530+536+224 +repage \) -geometry +38+696 -composite \
        \( "$b/study-00016.png" -resize 1440x -crop 904x530+536+224 +repage \) -geometry +962+696 -composite \
        -sampling-factor 4:4:4 -quality 96 "$dest/Handle.jpg"
}
case "$1" in
grip) grip_comparison "$2";;
soil) make_comparison 'The flower cart at Saltwind' OldWheel "$2" wheelruts 05 01 WheelTracks 'Wheel tracks and regrowth';;
pleats) make_comparison 'The riding coat' Cut31 "$2" hemlines 07 18 Hem 'Wind, pleats and contact';;
scarf) make_comparison 'Lark at Saltwind' Stitch0 "$2" fitting 00 03 Tailoring 'Fitted hat and NeDO silk';;
esac
