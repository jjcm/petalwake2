#!/bin/bash
set -eo pipefail
cd "$(dirname "$0")/.."
E="/Users/Shared/Epic Games/UE_5.9/Engine"
P="$PWD/Petalwake.uproject"
case "$1" in
editor|game) suffix=Editor; if [[ $1 == game ]]; then suffix=""; fi
"$E/Build/BatchFiles/Mac/Build.sh" Petalwake$suffix Mac Development "$P" -architecture=arm64 -MaxParallelActions=6 -WaitMutex ;;
assets) "$E/Binaries/Mac/UnrealEditor.app/Contents/MacOS/UnrealEditor" "$P" -run=pythonscript -script="$PWD/Tools/materials.py" -unattended -NoCrashReports -nullrhi -nosound -nosplash -NoFocus -stdout -notinnerprocess ;;
characters) "$E/Binaries/Mac/UnrealEditor.app/Contents/MacOS/UnrealEditor" "$P" -run=pythonscript -script="$PWD/Tools/Characters/import_cast.py" -unattended -NoCrashReports -nullrhi -nosound -nosplash -NoFocus -stdout -notinnerprocess '-ini:Engine:[ConsoleVariables]:Interchange.FeatureFlags.Import.FBX=False' ;;
joinery) "$E/Binaries/Mac/UnrealEditor.app/Contents/MacOS/UnrealEditor" "$P" -run=pythonscript -script="$PWD/Tools/Joinery/import_props.py" -unattended -NoCrashReports -nullrhi -nosound -nosplash -NoFocus -stdout -notinnerprocess '-ini:Engine:[ConsoleVariables]:Interchange.FeatureFlags.Import.FBX=False' ;;
wilds) "$E/Binaries/Mac/UnrealEditor.app/Contents/MacOS/UnrealEditor" "$P" -run=pythonscript -script="$PWD/Tools/Understory/import_floor.py" -unattended -NoCrashReports -nullrhi -nosound -nosplash -NoFocus -stdout -notinnerprocess '-ini:Engine:[ConsoleVariables]:Interchange.FeatureFlags.Import.FBX=False' ;;
package|restage|shipping)
# Reuse the last asset cook only for C++ iterations on the same machine.
cook="-cook"
configuration=Development
if [[ $1 = shipping ]]; then configuration=Shipping; fi
mkdir -p Saved/Logs
cook_log=$(mktemp "$PWD/Saved/Logs/Petalwake-cook.XXXXXXXX")
rejected=Saved/Logs/Petalwake-cook-rejected
if [[ $1 == restage ]]; then
    if [[ -e $rejected ]]; then
        echo "The previous cook failed. Run bash Tools/build.sh package after repairing the materials." >&2
        exit 1
    fi
    test -s Saved/Cooked/Mac/ue.projectstore
    cook="-skipcook"
else
    # Block reuse of a partial or invalid cook even if UAT is interrupted.
    printf '%s\n' "$cook_log" > "$rejected"
fi
"$E/Build/BatchFiles/RunUAT.sh" BuildCookRun -project="$P" -noP4 -platform=Mac -clientconfig="$configuration" -architecture=arm64 -map=/Engine/Maps/Entry -ubtargs="-MaxParallelActions=6" -build "$cook" -stage -pak -unattended -additionalcookeroptions="-NoCrashReports -NoSound -NoSplash -NoFocus" 2>&1 | tee "$cook_log"
# UAT can exit 0 when one of the two Mac feature levels has fallen back
# to the engine checkerboard. Do not replace a working game in that case.
if grep -Eiq 'Failed to compile Material|Default Material will be used|invalid ShaderMap|exceeding the limit of [0-9]+|Ensure condition failed' "$cook_log"; then
    printf '%s\n' "$cook_log" > "$rejected"
    echo "Cook failed validation. Previous app retained. See $cook_log" >&2
    exit 1
fi
rm -f "$rejected"
bash Tools/archive.sh "$configuration" ;;
*) echo "Usage: bash Tools/build.sh editor|game|assets|characters|joinery|wilds|package|restage|shipping" >&2; exit 2 ;;
esac
