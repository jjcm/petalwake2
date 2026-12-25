#!/bin/bash
# Publish only verified screenshots, keeping the six original jump cuts.
set -euo pipefail
cd "$(dirname "$0")/.."
flight="${1:?Pass a Tools/verify.sh results directory}"
app="Builds/Mac/Petalwake.app"
binary=$(/usr/libexec/PlistBuddy -c 'Print :CFBundleExecutable' "$app/Contents/Info.plist")
exe="$app/Contents/MacOS/$binary"
test -x "$exe"
codesign --verify "$app"
grep -q 'Verified 415 samples' "$flight/smoke/engine.log"
if [[ -s "$flight/route/result.txt" ]]; then
    grep -qx 'route=1' "$flight/route/result.txt"
    grep -qx 'arrivals=63' "$flight/route/result.txt"
else
    grep -q 'Continuous route PASS' "$flight/route/engine.log"
fi
grep -q 'All 6 stops' "$flight/route/engine.log"
grep -q 'Verified 1322 samples' "$flight/pacing/engine.log"
mkdir -p Proof Saved/Review
temp=$(mktemp -d "$PWD/Saved/Review/Gallery.XXXXXXXX")
pictures=()
for frame in 85 145 210 270 330 390; do
    file="$flight/smoke/flight-$frame.png"
    test -s "$file" && test "$file" -nt "$exe" || exit 1
    cp "$file" "$temp/"
    pictures+=("$file")
done
magick montage -font /System/Library/Fonts/Supplemental/Arial.ttf "${pictures[@]}" -geometry '832x468+3+3' -tile 2x3 -background '#17272a' -quality 92 "$temp/view.jpg"
# The route captures the final delivery and a later hover, both labelled 6.
# Pick the first numbered frame after each handoff to show the parcel in flight.
handoffs=()
for stop in 1 2 3 4 5 6; do
    frames=("$flight/route"/route-[0-9][0-9][0-9][0-9]-"$stop".png)
    file="${frames[0]}"
    test -s "$file" && test "$file" -nt "$exe" || exit 1
    handoffs+=("$file")
done
magick montage -font /System/Library/Fonts/Supplemental/Arial.ttf "${handoffs[@]}" -geometry '832x468+3+3' -tile 2x3 -background '#17272a' -quality 92 "$temp/Handoffs.jpg"
for pair in '1 Meadow' '2 Orchard' '3 Cascade' '4 Wildflowers' '6 Saltwater' '7 HighPass'; do
    file=$(printf '%s/pacing/study-%05d.png' "$flight" "${pair%% *}")
    test -s "$file" && test "$file" -nt "$exe" || exit 1
    cp "$file" "$temp/${pair#* }.png"
done
if [[ -f "$flight/charts-1920/result.txt" ]]; then
    grep -q 'Verified 225 samples' "$flight/charts-1920/engine.log"
    map="$flight/charts-1920/study-00000.png"
    test -s "$map" && test "$map" -nt "$exe" || exit 1
    cp "$map" "$temp/Map.png"
fi
cp "$temp"/*.png "$temp/view.jpg" "$temp/Handoffs.jpg" Proof/
echo "Updated Proof from $flight"
