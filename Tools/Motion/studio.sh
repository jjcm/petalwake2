#!/usr/bin/env bash
# Run from the project root. Input plates use simulated t, not wall-clock time.
# Neither the stage performance nor the 24 Hz source is time warped.
set -euo pipefail
out=${1:?studio plates}
first=${2:?index of first heel strike}
count=${3:?frames of complete strides}
label=${4:-Game motion}
old=${5:-}
font="/System/Library/Fonts/Supplemental/Arial Bold.ttf"
test -s "$(printf '%s/frame-%04d.png' "$out" "$((first+count-1))")"
encode=(-an -r 60 -c:v libx264 -threads 6 -preset fast -crf 14 -pix_fmt yuv420p -movflags +faststart)
line='drawbox=x=iw/2-1:y=0:w=2:h=ih:color=black@0.75:t=fill'
ffmpeg -v error -y -framerate 60 -start_number "$first" -i "$out/frame-%04d.png" \
    -vf "trim=end_frame=$count,loop=loop=-1:size=$count:start=0,setpts=N/(60*TB),$line" \
    -frames:v "$((count*((336+count-1)/count)))" "${encode[@]}" "$out/LarkWalk.mp4"

# The two front and profile cameras have a common floor, with the same
# magnification and start frame. Only the source reference needs cropping.
join_profiles () {
    local file="$1" left="$2" left_label="$3" name="$4" side="$5"
    magick -size 1280x64 'xc:#142529' -font "$font" -fill '#c7ddd4' -pointsize 24 \
        -annotate +26+40 "$left_label" -fill '#f2eacd' -annotate +666+40 "$label" \
        -depth 8 "$out/band.png"
    ffmpeg -v error -y -stream_loop -1 -i "$file" -stream_loop -1 -i "$out/LarkWalk.mp4" -i "$out/band.png" \
        -filter_complex "[0:v]$left,crop=640:720:$side:0,setsar=1[a];[1:v]scale=1280:720,crop=640:720:$side:0,setsar=1[b];[a][b]hstack=inputs=2,$line[actors];[actors][2:v]vstack=inputs=2[v]" \
        -map '[v]' -frames:v 405 "${encode[@]}" "$out/$name.mp4"
}
for view in Profile Front;do
    x=640
    if [[ $view = Front ]];then x=0;fi
    join_profiles Tools/Motion/Records/lark/stroll.mp4 \
        'trim=start_frame=39:end_frame=93,setpts=PTS-STARTPTS,fps=60,loop=loop=-1:size=135:start=0,setpts=N/(60*TB),scale=1408:792:flags=lanczos,crop=1280:720:'$((32+x/10))':28' \
        "Motion reference" "Reference$view" "$x"
    if [[ -n $old ]]; then
        join_profiles "$old" 'scale=1280:720' 'Earlier walk' "Game$view" "$x"
    fi
done
ffprobe -v error -select_streams v:0 -show_entries stream=width,height,avg_frame_rate,duration,nb_frames "$out/LarkWalk.mp4"
