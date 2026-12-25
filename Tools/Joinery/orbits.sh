#!/bin/bash
# Same camera angles in each column. The stills show materials at full resolution.
set -euo pipefail
root=Saved/Review/Joinery/Spinner
for name in "$@";do
    if [[ "$name" == "BakersDoor" ]];then
        label="The bakery door"
        short="Door"
    else
        label="The flower cart"
        short="Cart"
    fi
    output="Proof/Tests/${short}Orbit.mp4"
    magick -size 1648x94 xc:'#173235' -fill '#ffefcc' \
        -font '/System/Library/Fonts/Supplemental/Georgia.ttf' -pointsize 40 -gravity West -annotate +32+0 'TRELLIS.2' \
        -annotate +856+0 "Hunyuan 3D v3.6" -depth 8 "PNG24:$root/heading.png"
    magick -size 1648x68 xc:'#f6f1e6' -fill '#29423f' -font '/System/Library/Fonts/Supplemental/Arial.ttf' \
        -pointsize 27 -gravity West -annotate +32+0 "$label     /     4K     /     Matched studio light" -gravity East \
        -font '/System/Library/Fonts/Supplemental/Arial Bold.ttf' -fill '#9e4d30' -pointsize 21 -annotate +30+0 'P E T A L W A K E' \
        -depth 8 "PNG24:$root/footing.png"
    test -s "$root/$name-Hunyuan-0239.png" && test -s "$root/$name-Trellis-0239.png"
    nice -n 14 ffmpeg -nostdin -loglevel error -y -framerate 24 -i "$root/$name-Trellis-%04d.png" \
        -framerate 24 -i "$root/$name-Hunyuan-%04d.png" -framerate 24 -loop 1 -i "$root/heading.png" \
        -framerate 24 -loop 1 -i "$root/footing.png" -filter_complex \
        "[0:v][1:v]hstack=inputs=2,drawbox=x=822:y=0:w=4:h=ih:color=0x173235:t=fill[v];[2:v][v][3:v]vstack=inputs=3:shortest=1,scale=in_range=full:out_range=limited:out_color_matrix=bt709,format=yuv420p[movie]" \
        -map '[movie]' -c:v libx264 -crf 15 -preset medium -threads 8 -color_primaries bt709 -color_trc bt709 -colorspace bt709 \
        -metadata title="Petalwake • $label" -movflags +faststart "$output"
    ffprobe -v error -show_entries stream=codec_name,width,height,duration,nb_frames -of csv=p=0 "$output"
done
