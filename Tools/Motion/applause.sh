#!/bin/bash
# Two simultaneous views of the in-game applause. Run with a fresh folder.
set -euo pipefail
cd "$(dirname "$0")/../.."
root="${1:?Supply a new capture folder}"
case "$root" in /*) ;; *) root="$PWD/$root" ;; esac
app="${PETAL_APP:-$PWD/Builds/Mac/Petalwake.app}"
case "$app" in /*) ;; *) app="$PWD/$app" ;; esac
binary=$(/usr/libexec/PlistBuddy -c 'Print :CFBundleExecutable' "$app/Contents/Info.plist")
exe="$app/Contents/MacOS/$binary"
python="${PETAL_CLOTH_PYTHON:-Saved/tools-env/bin/python}"
"$python" -c 'import numpy, numba, scipy'
codesign --verify --strict --deep "$app"
mkdir -p "$(dirname "$root")"
mkdir "$root"
shasum -a 256 "$exe" > "$root/game.sha256"
export NUMBA_NUM_THREADS="${NUMBA_NUM_THREADS:-6}" VECLIB_MAXIMUM_THREADS=2 OPENBLAS_NUM_THREADS=1
export WIDTH=1920 HEIGHT=1080 FPS_LIMIT=60
for view in front side quiet; do
    echo "Checking $view"
    export PROOF_DIR="$root/$view"
    study=applause60
    flags=(-Study -FPS=60 -FilmHz=60 -UseFixedTimeStep -MixProof -NoScore
           -NativeDetail -InspectEveryFrame -NeighbourProbe -SleeveProbe)
    case "$view" in
        side) study=applauseprofile60 ;;
        quiet) flags+=(-NoFoley) ;;
    esac
    python3 Tools/studies.py "$study" "$PROOF_DIR"
    if ! bash Tools/test.sh "$exe" "${flags[@]}" >"$PROOF_DIR/engine.log" 2>&1; then
        tail -16 "$PROOF_DIR/engine.log"
        exit 1
    fi
    grep -E 'Flight mix|flight images|Verified [0-9]+ samples' "$PROOF_DIR/engine.log"
    if [[ "$view" == front ]]; then
        "$python" Tools/Cloth/sleeves.py --strict "$PROOF_DIR"
    else
        # A camera change or a muted sound must leave every joint unchanged.
        for trace in speaker-00-5.bin speaker-01-1.bin neighbours.csv; do
            cmp "$root/front/$trace" "$PROOF_DIR/$trace"
        done
    fi
done
shasum -a 256 -c "$root/game.sha256"
"$python" Tools/Motion/applause.py --hz 60 "$root/front" "$root/quiet"
"$python" Tools/Characters/pockets.py "$root/front/speaker-00-5.bin" \
    --applause "$root/front/applause.json" > "$root/Pockets.json"
bash Tools/Motion/clap_edit.sh "$root"
