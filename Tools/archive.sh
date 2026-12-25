#!/bin/bash
# Use the staged Xcode product. On UE 5.9 UAT can archive the uncooked binary.
set -eu
cd "$(dirname "$0")/.."
source_app=Saved/StagedBuilds/Mac/Petalwake.app
if [[ ${1:-} == Shipping && -d Saved/StagedBuilds/Mac/Petalwake-Mac-Shipping.app ]]; then
    source_app=Saved/StagedBuilds/Mac/Petalwake-Mac-Shipping.app
fi
output=${PETAL_OUTPUT:-Builds/Mac}
destination="$output/Petalwake.app"
for suffix in pak utoc ucas; do
    test -s "$source_app/Contents/UE/Petalwake/Content/Paks/Petalwake-Mac.$suffix"
done
codesign --verify "$source_app"
mkdir -p "$output"
temp=$(mktemp -d "$output/stage.XXXXXXXX")
ditto "$source_app" "$temp/Petalwake.app"
codesign --verify "$temp/Petalwake.app"
if [[ -d "$destination" ]]; then
    mkdir -p Saved/PreviousBuilds
    mv "$destination" "Saved/PreviousBuilds/$(basename "$temp").app"
fi
mv "$temp/Petalwake.app" "$destination"
rmdir "$temp"
