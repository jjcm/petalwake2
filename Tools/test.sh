#!/bin/bash
# Render on Metal with no visible viewport, splash or sound. Never sends
# desktop input. Verify a new capture directory, to exclude stale frames.
set -euo pipefail
cd "$(dirname "$0")/.."
E="/Users/Shared/Epic Games/UE_5.9/Engine"
app="$E/Binaries/Mac/UnrealEditor.app/Contents/MacOS/UnrealEditor"
# Offscreen editor tests have no use for the editor's MCP server. Avoid a
# port collision with a playable copy, without changing user preferences.
args=("$PWD/Petalwake.uproject" -game '-ini:EditorPerProjectUserSettings:[/Script/ModelContextProtocol.ModelContextProtocolSettings]:bAutoStartServer=False')
quiet=(-unattended -NoCrashReports -NoSplash -NoFocus -RenderOffscreen -windowed -NoSound -stdout
       -DefaultViewportMouseCaptureMode=NoCapture)
out="${PROOF_DIR:-$PWD/Proof}"
mkdir -p "$out" Saved/Tests
test_log="$PWD/Saved/Tests/flight-$$.log"
work="$PWD/Saved/Tests"
if [[ -n "${1:-}" ]]; then
    app="$1"
    args=()
    # During Development startup AppKit may be inside a tracked
    # allocation when UE clears the bootstrap tracker. Keep it alive
    # through PreInit. Shipping compiles this tracker out entirely.
    if [[ "${app##*/}" = Petalwake ]]; then
        quiet+=(-LLM)
    fi
    if [[ "$app" = "$PWD/Builds/Mac/Petalwake.app/Contents/MacOS/Petalwake" && ! -d Builds/Mac/Petalwake.app/Contents/UE ]]; then
        bash Tools/archive.sh
    fi
    # Sandboxed Mac games have write access to their own container. Pass
    # takes there and export only this run's captures once the app exits.
    plist="${app%/MacOS/*}/Info.plist"
    bundle=$(/usr/libexec/PlistBuddy -c 'Print :CFBundleIdentifier' "$plist")
    [[ "$bundle" =~ ^[A-Za-z0-9.-]+$ ]] || exit 1
    work="$HOME/Library/Containers/$bundle/Data/tmp"
    if [[ ! -d "$work" ]]; then
        nice -n 12 "$app" "${quiet[@]}" -PrepareProof -ResX=640 -ResY=360
    fi
    test -d "$work"
fi
run=$(mktemp -d "$work/Petalwake.XXXXXXXX")
function petalwake_export_results {
    # Retain failed captures too. Never clean the user's source folder.
    if ditto "$run" "$out"; then rm -r -- "$run"; fi
}
trap petalwake_export_results EXIT
if [[ -e "$out/takes.csv" ]]; then cp "$out/takes.csv" "$run/"; fi
# A fresh UnrealTraceServer can inherit both output pipes when it
# starts. It outlives the game and keeps a downstream tee open. Wait
# for the game itself, then replay its complete log for the caller.
status=0
nice -n 12 "$app" "${args[@]}" "${quiet[@]}" \
  -ResX="${WIDTH:-1280}" -ResY="${HEIGHT:-720}" -ProofDir="$run/" "-ExecCmds=t.MaxFPS ${FPS_LIMIT:-30}" "${@:2}" >"$test_log" 2>&1 || status=$?
cat "$test_log"
if ((status)); then exit "$status"; fi
python3 Tools/check_flight.py "$run" "$test_log" "${@:2}"
