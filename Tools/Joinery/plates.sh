#!/usr/bin/env bash
# Contact sheets of untouched Cycles renders. Run from Petalwake's root.
set -euo pipefail
src=Saved/Review/Joinery/Stills
large=Proof/Tests
mkdir -p "$large"
sans="/System/Library/Fonts/Supplemental/Arial.ttf"
bold="/System/Library/Fonts/Supplemental/Arial Bold.ttf"
serif="/System/Library/Fonts/Supplemental/Georgia.ttf"
for name in "$@"; do
    if [[ "$name" == FlowerCart ]]; then
        title="The flower cart"
        line="Wheel hub and iron binding"
        short=Cart
        first=660
        detail=660
        end=330
    else
        title="The bakery door"
        line="Carved arch and glazing"
        short=Door
        first=1350
        detail=750
        end=675
    fi
    for method in Trellis Hunyuan;do
        base="$src/$name-$method"
        if [[ $method == Trellis ]];then model="TRELLIS.2"; else model="Hunyuan 3D v3.6";fi
        data=$(python3 -c 'import json,sys
m=json.load(open(sys.argv[1]))
print("{:,} triangles     /     {:,} px".format(m["faces"], max(max(v) for v in m["textures"].values())))' "$base.json")
        magick -size 1000x96 xc:'#173235' -fill '#ffefcc' -font "$serif" -pointsize 43 -gravity West -annotate +32+0 "$model" \
            -font "$sans" -pointsize 22 -fill '#d3e2de' -gravity East -annotate +30+0 "$data" "$base-head.png"
        magick -size 1000x64 xc:'#f6f1e6' -fill '#374b46' -font "$bold" -pointsize 26 -gravity West -annotate +8+0 "$line" "$base-detail-head.png"
        magick -size 1000x64 xc:'#f6f1e6' -fill '#374b46' -font "$bold" -pointsize 26 -gravity West \
            -annotate +8+0 "Reverse" -annotate +514+0 "Geometry only" "$base-back-head.png"
        magick \( "$base-return.png" -resize "498x${end}!" \) -size "4x${end}" xc:'#f6f1e6' \
            \( "$base-clay.png" -resize "498x${end}!" \) +append "$base-extras.png"
        magick "$base-head.png" \( "$base-sun.png" -resize "1000x${first}!" \) "$base-detail-head.png" \
            \( "$base-detail.png" -resize "1000x${detail}!" \) "$base-back-head.png" "$base-extras.png" -append "$base-col.png"
    done
    magick -size 2016x152 xc:'#f6f1e6' -gravity West -font "$serif" -pointsize 70 -fill '#173235' -annotate +4+5 "$title" \
        -gravity East -font "$bold" -pointsize 25 -fill '#995032' -annotate +12+0 "P E T A L W A K E      /      M O D E L   S T U D Y" "$src/$name-title.png"
    magick -size 2016x84 xc:'#f6f1e6' -gravity West -font "$sans" -pointsize 25 -fill '#345150' \
        -annotate +6+0 "One source image per prop. Matching scale, camera and light. Both generators targeted 58,000 triangles and 4K materials." \
        "$src/$name-foot.png"
    magick "$src/$name-title.png" \( "$src/$name-Trellis-col.png" -size "16x$((first+detail+end+224))" xc:'#f6f1e6' \
        "$src/$name-Hunyuan-col.png" +append \) "$src/$name-foot.png" -append -bordercolor '#f6f1e6' -border 40x10 \
        -sampling-factor 4:4:4 -quality 94 "$large/${short}Comparison.jpg"
done
