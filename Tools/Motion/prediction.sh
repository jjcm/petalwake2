#!/usr/bin/env bash
# Synchronize by stride only in this diagnostic. The right panel is
# sampled by phase so one can compare the same instant of each step.
set -euo pipefail
src=${1:?folder of raw AnyMove plates from prediction.py}
live=${2:?same two views from Unreal poses, e.g. Before/LarkWalk.mp4}
out=${3:?destination}
frames=${4:-36}
label=${5:-Game before tuning}
mkdir -p "$out"
test -s "$src/frame-0092.png"
font="/System/Library/Fonts/Supplemental/Arial Bold.ttf"
encode=(-an -c:v libx264 -threads 6 -preset fast -crf 14 -pix_fmt yuv420p -movflags +faststart)
magick -size 1920x64 'xc:#142529' -font "$font" -fill '#c7ddd4' -pointsize 25 \
    -annotate +26+40 "H3 reference" -fill '#f2eacd' -annotate +666+40 "AnyMove prediction" \
    -fill '#f1c47c' -annotate +1306+40 "$label" -depth 8 "$src/title.png"
ffmpeg -v error -y -framerate 24 -start_number 39 -i "$src/frame-%04d.png" \
    -vf "trim=end_frame=54,loop=loop=2:size=54:start=0,setpts=N/(24*TB),drawbox=x=iw/2-1:y=0:w=2:h=ih:color=black@0.75:t=fill" \
    -r 24 -frames:v 162 "${encode[@]}" "$out/AnyMove.mp4"

for view in Profile Front; do
    x=640
    if [[ $view == Front ]];then x=0;fi
    ffmpeg -v error -y -i Tools/Motion/Records/lark/stroll.mp4 -i "$out/AnyMove.mp4" \
        -stream_loop -1 -i "$live" -i "$src/title.png" \
        -filter_complex "[0:v]trim=start_frame=39:end_frame=93,setpts=PTS-STARTPTS,loop=loop=2:size=54:start=0,setpts=N/(24*TB),scale=1408:792:flags=lanczos,crop=640:720:$((32+x+x/10)):28,setsar=1[a];[1:v]scale=1280:720:flags=lanczos,crop=640:720:$x:0,setsar=1[b];[2:v]settb=1/6000,setpts=N*27*6000/(24*$frames),fps=24,scale=1280:720,crop=640:720:$x:0,setsar=1[c];[a][b][c]hstack=inputs=3:shortest=1,drawbox=x=639:y=0:w=2:h=ih:color=black@0.8:t=fill,drawbox=x=1279:y=0:w=2:h=ih:color=black@0.8:t=fill[d];[d][3:v]vstack=inputs=2[v]" \
        -map '[v]' -frames:v 162 -r 24 "${encode[@]}" "$out/Matched$view.mp4"
done
for clip in "$out"/Matched*.mp4; do ffprobe -v error -show_entries stream=width,height,duration,nb_frames -of csv "$clip";done
