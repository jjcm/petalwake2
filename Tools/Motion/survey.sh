#!/bin/bash
# Compare an archived Mac package with a later package. Each folder holds
# four deterministic runs. Retain the raw probes for skinned pose review.
# Usage: bash Tools/Motion/survey.sh new-folder [previous-survey-folder]
set -euo pipefail
cd "$(dirname "$0")/../.."
root="${1:?Pass a fresh folder for the landing survey}"
case "$root" in /*) ;; *) root="$PWD/$root" ;; esac
app="${PETAL_APP:-$PWD/Builds/Mac/Petalwake.app}"
case "$app" in /*) ;; *) app="$PWD/$app" ;; esac
exe=$(/usr/libexec/PlistBuddy -c 'Print :CFBundleExecutable' "$app/Contents/Info.plist")
game="$app/Contents/MacOS/$exe"
test -x "$game"
codesign --verify --deep --strict "$app"
python="${PETAL_CLOTH_PYTHON:-Saved/tools-env/bin/python}"
"$python" -c 'import numpy, numba'
mkdir -p "$(dirname "$root")"
mkdir "$root"
shasum -a 256 "$game" > "$root/game.sha256"
export NUMBA_NUM_THREADS="${NUMBA_NUM_THREADS:-6}" VECLIB_MAXIMUM_THREADS=2 OPENBLAS_NUM_THREADS=1
export WIDTH=640 HEIGHT=360
for block in 3 0 1 2; do
    label="crossfall30-$block"
    export PROOF_DIR="$root/$label"
    echo "Checking $label"
    python3 Tools/studies.py "$label" "$PROOF_DIR"
    if ! bash Tools/test.sh "$game" -Study -SimOnly -UseFixedTimeStep -FPS=30 -TrialHz=30 \
        -CastProbe -WeaveProbe -FitProbe -SoleProbe >"$PROOF_DIR/engine.log" 2>&1; then
        tail -20 "$PROOF_DIR/engine.log"
        exit 1
    fi
    grep 'Verified 28801 samples' "$PROOF_DIR/engine.log"
    # Preserve the measures even when the earlier build missed a target.
    "$python" Tools/Motion/recovery.py "$PROOF_DIR" --inspect >"$PROOF_DIR/assessment.log"
    "$python" Tools/Motion/settling.py "$PROOF_DIR" --inspect
done
shasum -a 256 -c "$root/game.sha256"
if [[ -n "${2:-}" ]]; then
    "$python" Tools/Motion/crossfall.py "$2" "$root" "$root/Comparison.json"
fi
