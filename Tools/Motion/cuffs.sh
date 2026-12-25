#!/usr/bin/env bash
# Actual wrist and finger poses from a walkprint export. No keyframe synthesis.
set -euo pipefail
src=${1:?plate folder}
first=${2:?first frame}
count=${3:?length in frames}
fps=${4:-60}
dest=${5:-$src/Fingers.mp4}
test -s "$(printf '%s/hand-%04d.png' "$src" "$((first+count-1))")"
ffmpeg -y -v error -framerate "$fps" -start_number "$first" -i "$src/hand-%04d.png" \
    -vf "trim=end_frame=$count,loop=loop=2:size=$count:start=0,setpts=N/($fps*TB)" \
    -an -frames:v "$((3*count))" -r "$fps" -c:v libx264 -threads 5 -preset fast -crf 14 \
    -pix_fmt yuv420p -movflags +faststart "$dest"
ffprobe -v error -show_entries stream=codec_name,nb_frames,duration,avg_frame_rate -of csv "$dest"
