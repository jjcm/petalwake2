#!/usr/bin/env bash
# Offline video-to-fingers pass for Petalwake. No dependency on the game host.
# Use --apply to replace the selected takes and rebuild the packed performance.
set -euo pipefail
cd "$(dirname "$0")/../.."
motion=Tools/Motion
base=${PETAL_DIGITS:-Saved/Review/Stage/Digits}
python=${PETAL_DIGITS_PYTHON:-$base/python/bin/python}
model=${PETAL_HAND_MODEL:-$base/hand_landmarker.task}
apply=0
if [[ ${1:-} == --apply ]]; then apply=1; shift; fi
if (($# == 0)); then
    # Revisit the accepted takes only. Unregistered gestures keep their
    # procedural motion. A new take can also be selected explicitly.
    for item in "$motion"/Fingers/*/*.npz; do
        item=${item#"$motion"/Fingers/}
        set -- "$@" "${item%.npz}"
    done
fi
test -x "$python" || { echo "Set PETAL_DIGITS_PYTHON as described in Docs/Hands.md" >&2; exit 1; }
echo "fbc2a30080c3c557093b5ddfc334698132eb341044ccee322ccf8bcf3607cde1  $model" | shasum -a 256 -c -
export OPENBLAS_NUM_THREADS=1 VECLIB_MAXIMUM_THREADS=1 OMP_NUM_THREADS=1
"$python" "$motion/test_fingers.py"
mkdir -p "$base"
run=$(mktemp -d "$base/pass.XXXXXXXX")
echo "Writing observations in $run"
inputs=()
for take in "$@"; do
    [[ "$take" =~ ^[a-z]+/[a-zA-Z0-9_-]+$ ]] || { echo "Expected actor/take" >&2; exit 1; }
    src="$motion/Records/$take"
    test -s "$src.json" && test -s "$src.mp4" || { echo "Missing movie or body solve for $take" >&2; exit 1; }
    "$python" "$motion/digits.py" "$src.mp4" "$run/Guided/$take" --model "$model" --pair "$run/Reflected/$take"
    inputs+=("$run/Tracked/$take")
done
"$python" "$motion/handflow.py" "$run" "$@" --export "$run/Tracked"
"$python" "$motion/finger_bake.py" "${inputs[@]}" --report "$run/report.json" --export "$run/Fingers"
if ((apply)); then
    for take in "$@"; do
        mkdir -p "$motion/Fingers/${take%/*}"
        cp "$run/Fingers/$take.npz" "$motion/Fingers/$take.npz"
    done
    "$python" "$motion/bake.py"
    "$python" "$motion/bake.py" --check
else
    echo "Inspect $run/report.json and the staged take(s). Use --apply to rebake."
fi
