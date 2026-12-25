#!/bin/bash
# Run the packaged game without a desktop window, key events or live audio.
# Results stay in a new directory under Saved. An optional second argument
# selects a subset of the checks.
set -euo pipefail
cd "$(dirname "$0")/.."
app="${PETAL_APP:-$PWD/Builds/Mac/Petalwake.app}"
case "$app" in /*) ;; *) app="$PWD/$app" ;; esac
binary=$(/usr/libexec/PlistBuddy -c 'Print :CFBundleExecutable' "$app/Contents/Info.plist")
exe="$app/Contents/MacOS/$binary"
destination="${1:-$PWD/Saved/Tests/$(date +%Y%m%d-%H%M%S)}"
selection="${2:-smoke route stress visits standard wide compact roundlab errands dispatch pip recovery postflight}"
case "$destination" in
    /*) ;;
    *) destination="$PWD/$destination" ;;
esac
mkdir -p "$destination"
echo "Saving headless flight results in $destination"
test -x "$exe"
test -s "$app/Contents/UE/Petalwake/Content/Paks/Petalwake-Mac.pak"
codesign --verify --verbose=2 "$app"
function petalwake_flight_check {
    local case_name="$1" result="$destination/$1"
    export PROOF_DIR="$result" WIDTH="$2" HEIGHT="$3"
    shift 3
    echo "Checking $case_name at ${WIDTH}x${HEIGHT}"
    mkdir -p "$result"
    if ! bash Tools/test.sh "$exe" "$@" >"$result/engine.log" 2>&1; then
        tail -20 "$result/engine.log"
        return 1
    fi
    grep -E 'Flight checks:|Continuous route PASS|Minimum clearance|All 6 stops|Trial 24 |camera clearance|Verified [0-9]+ samples|flight images|Checked three|Flight mix|Cruise, brake|Checked Metal|material maps ready' "$result/engine.log"
}
function petalwake_study {
    local case_name="$1" subject="$2" width="$3" height="$4"
    shift 4
    python3 Tools/studies.py "$subject" "$destination/$case_name"
    petalwake_flight_check "$case_name" "$width" "$height" -Study -UseFixedTimeStep -FPS=30 "$@"
}
function petalwake_fold_check {
    local study="$1" rate="$2" name here check
    name="$study$rate"
    here="$destination/$name"
    petalwake_study "$name" "$name" 640 360 -SimOnly -WeaveProbe -CastProbe \
        -FitProbe -SewReport -SoleProbe "-TrialHz=$rate"
    "$python" Tools/Cloth/body.py "$here" --hat
    for check in Cloth/fit Cloth/accessories Cloth/spar Cloth/hold Cloth/inspect_layers \
                 Cloth/inspect_silk Motion/settling Motion/recovery; do
        "$python" "Tools/$check.py" "$here"
    done
}
for run in $selection; do
    case "$run" in
        smoke) petalwake_flight_check "$run" 1920 1080 -MixProof ;;
        sm5|sm6) petalwake_flight_check "$run" 1280 720 "-$run" ;;
        route) petalwake_flight_check "$run" 1280 720 -RouteFlight -UseFixedTimeStep -FPS=30 -MixProof ;;
        stress|explore|flightlab|ridgelab|headwalls|maneuvers) petalwake_study "$run" "$run" 640 360 -SimOnly ;;
        labset|footwork|highturns|brink)
            petalwake_study "$run" "$run" 640 360 -SimOnly
            python3 Tools/check_pose.py "$destination/$run"
            ;;
        gestures)
            petalwake_study "$run" "$run" 1152 648 -NativeDetail
            python3 Tools/check_pose.py "$destination/$run"
            ;;
        applause)
            python="${PETAL_CLOTH_PYTHON:-Saved/tools-env/bin/python}"
            [[ -x "$python" ]] || python=python3
            "$python" Tools/Characters/test_coat.py > "$destination/Coats.json"
            listen=(-MixProof -NoScore -NativeDetail -InspectEveryFrame -NeighbourProbe -SleeveProbe)
            petalwake_study applause applause 1280 720 "${listen[@]}"
            petalwake_study quietclaps applause 1280 720 "${listen[@]}" -NoFoley
            "$python" Tools/Cloth/sleeves.py --strict "$destination/applause"
            "$python" Tools/Motion/applause.py "$destination/applause" "$destination/quietclaps"
            ;;
        people)
            python="${PETAL_CLOTH_PYTHON:-Saved/tools-env/bin/python}"
            [[ -x "$python" ]] || python=python3
            petalwake_study hatbow hatbow 1536 864 -NativeDetail -InspectEveryFrame -NeighbourProbe
            "$python" Tools/Motion/first_frame.py "$destination/hatbow"
            for shot in hellos receipts private greetings; do
                petalwake_study "$shot" "$shot" 1152 648 -NativeDetail -InspectEveryFrame -NeighbourProbe -SleeveProbe
                if [[ "$shot" == hellos || "$shot" == receipts ]]; then
                    "$python" Tools/Motion/neighbours.py "$destination/$shot"
                fi
                "$python" Tools/Cloth/sleeves.py --strict "$destination/$shot"
            done
            ;;
        friends)
            python="${PETAL_CLOTH_PYTHON:-Saved/tools-env/bin/python}"
            [[ -x "$python" ]] || python=python3
            for name in listening pawgame30 pawgame60 pawgame120; do
                rate=30
                flags=(-SoleProbe)
                if [[ "$name" == pawgame* ]]; then
                    rate="${name#pawgame}"
                    flags+=(-FriendProbe)
                fi
                result="$destination/$name"
                petalwake_study "$name" "$name" 640 360 -SimOnly -WeaveProbe -CastProbe -FitProbe -SewReport "-TrialHz=$rate" "${flags[@]}"
                if [[ "$name" == pawgame* ]]; then
                    "$python" Tools/Cloth/partners.py --strict "$result"
                fi
                "$python" Tools/Cloth/sleeves.py --strict --rider "$result"
                "$python" Tools/Cloth/body.py --hat "$result"
                "$python" Tools/Cloth/fit.py "$result"
            done
            ;;
        flurry)
            python="${PETAL_CLOTH_PYTHON:-Saved/tools-env/bin/python}"
            [[ -x "$python" ]] || python=python3
            for rate in 30 60 120; do
                for shot in "understoryprints$rate" "understorywash$rate"; do
                    petalwake_study "$shot" "$shot" 640 360 -SimOnly -CastProbe -FlurryProbe "-TrialHz=$rate"
                    "$python" Tools/Understory/prints.py "$destination/$shot"
                done
            done
            for shot in understorychalet understorycrags; do
                petalwake_study "$shot" "$shot" 1600 900 -NativeDetail -InspectEveryFrame -WoodlandProbe -MipReport
                "$python" Tools/Understory/check.py "$destination/$shot"
            done
            cmp "$destination/understorychalet/woodland.csv" "$destination/understorycrags/woodland.csv"
            ;;
        forest)
            python="${PETAL_CLOTH_PYTHON:-Saved/tools-env/bin/python}"
            [[ -x "$python" ]] || python=python3
            petalwake_study "understory" understory 1600 900 -NativeDetail -InspectEveryFrame -WoodlandProbe -MipReport
            python3 Tools/Understory/check.py "$destination/understory"
            petalwake_study "stonebanks" stonebanks 1600 900 -NativeDetail -InspectEveryFrame -WoodlandProbe -MipReport -SampleWaterline
            "$python" Tools/Understory/check.py "$destination/stonebanks"
            cmp "$destination/understory/river_edge.csv" "$destination/stonebanks/river_edge.csv"
            cmp "$destination/understory/woodland.csv" "$destination/stonebanks/woodland.csv"
            cmp "$destination/understory/waterworn.csv" "$destination/stonebanks/waterworn.csv"
            petalwake_study understoryharbor understoryharbor 1600 900 -NativeDetail -InspectEveryFrame -WoodlandProbe -MipReport
            "$python" Tools/Understory/check.py "$destination/understoryharbor"
            cmp "$destination/understory/woodland.csv" "$destination/understoryharbor/woodland.csv"
            petalwake_study understorytea understorytea 1440 810 -NativeDetail -InspectEveryFrame
            petalwake_study understorypond understorypond 1280 720 -NativeDetail -InspectEveryFrame -BroodProbe
            "$python" Tools/Understory/pond.py "$destination/understorypond"
            ;;
        paws|grasp|falls|playtime)
            python="${PETAL_CLOTH_PYTHON:-Saved/tools-env/bin/python}"
            [[ -x "$python" ]] || python=python3
            if [[ "$run" == paws ]]; then
                for rate in 30 60 120 240; do
                    petalwake_study "pawsteps$rate" "pawsteps$rate" 640 360 -SimOnly -CastProbe "-TrialHz=$rate"
                    "$python" Tools/Motion/footplants.py "$destination/pawsteps$rate"
                    petalwake_study "lean$rate" "lean$rate" 640 360 -SimOnly -CastProbe "-TrialHz=$rate"
                    "$python" Tools/Motion/banking.py "$destination/lean$rate"
                    petalwake_study "leap$rate" "postrun$rate" 640 360 -SimOnly -CastProbe "-TrialHz=$rate"
                    "$python" Tools/Motion/leaps.py "$destination/leap$rate"
                done
            elif [[ "$run" == playtime ]]; then
                for rate in 30 60 120; do
                    petalwake_study "quiet$rate" "quiet$rate" 640 360 -SimOnly -CastProbe "-TrialHz=$rate"
                    "$python" Tools/Motion/playtime.py "$destination/quiet$rate"
                done
            elif [[ "$run" == grasp ]]; then
                for rate in 30 60 120; do
                    petalwake_study "release$rate" "release$rate" 640 360 -SimOnly -WeaveProbe -FitProbe -CastProbe "-TrialHz=$rate"
                    "$python" Tools/Cloth/hold.py "$destination/release$rate"
                    "$python" Tools/Cloth/spar.py "$destination/release$rate"
                done
            else
                petalwake_study steep steep 640 360 -SimOnly -TrialHz=30 -WeaveProbe -CastProbe -FitProbe -SoleProbe
                "$python" Tools/Motion/recovery.py "$destination/steep"
                "$python" Tools/Motion/settling.py "$destination/steep"
                for rate in 60 120; do
                    petalwake_study "settle$rate" "settle$rate" 640 360 -SimOnly -TrialHz="$rate" -WeaveProbe -CastProbe -FitProbe -SoleProbe
                    "$python" Tools/Motion/settling.py "$destination/settle$rate"
                done
                # Follow both ribbons through the complete get-up and brush-off.
                # The last bit of motion can still touch a bending waist.
                for action in steep settle60 settle120; do
                    "$python" Tools/Cloth/body.py "$destination/$action" --hat
                    "$python" Tools/Cloth/fit.py "$destination/$action"
                done
                "$python" Tools/Cloth/hold.py "$destination/steep"
                "$python" Tools/Cloth/footing.py "$destination/steep"
            fi
            ;;
        folds|sidefalls)
            # Extra coverage for trapped scarf ends, the bottom turn of
            # the satchel strap, and ground contacts on steep landings.
            python="${PETAL_CLOTH_PYTHON:-Saved/tools-env/bin/python}"
            [[ -x "$python" ]] || python=python3
            if [[ "$run" == sidefalls ]]; then
                petalwake_fold_check sidefalls 30
                "$python" Tools/Cloth/brim.py "$destination/sidefalls30"
                "$python" Tools/Cloth/footing.py "$destination/sidefalls30"
                "$python" Tools/Cloth/folds.py "$destination" "$destination/sidefalls30/sidefalls.json" --sidefalls
                continue
            fi
            shasum -a 256 "$exe" > "$destination/Folds.sha256"
            for rate in 120 60 30; do
                for study in slopefit silkpin; do
                    petalwake_fold_check "$study" "$rate"
                done
            done
            shasum -a 256 -c "$destination/Folds.sha256"
            "$python" Tools/Cloth/folds.py "$destination" "$destination/Folds.json"
            ;;
        pickup)
            python="${PETAL_CLOTH_PYTHON:-Saved/tools-env/bin/python}"
            [[ -x "$python" ]] || python=python3
            for rate in 30 60 120; do
                name=pickup$rate
                here="$destination/$name"
                leads=$("$python" Tools/Motion/pickup.py --rate "$rate" --leads)
                petalwake_study "$name" "$name" 640 360 -SimOnly -WeaveProbe -CastProbe -SewReport \
                    -FitProbe -SoleProbe "-TrialHz=$rate" "-StudyLeads=$leads"
                "$python" Tools/Motion/pickup.py "$here" --rate "$rate"
                "$python" Tools/Cloth/body.py "$here" --hat
                for check in fit hold spar accessories; do
                    "$python" "Tools/Cloth/$check.py" "$here"
                done
            done
            ;;
        strides)
            python="${PETAL_CLOTH_PYTHON:-Saved/tools-env/bin/python}"
            [[ -x "$python" ]] || python=python3
            "$python" -c 'import numpy, numba'
            for rate in 30 60 120 240; do
                name=strides$rate
                here="$destination/$name"
                petalwake_study "$name" "$name" 640 360 -SimOnly -WeaveProbe -SewReport \
                    -FitProbe -SoleProbe "-TrialHz=$rate"
                "$python" Tools/Motion/strides.py "$here" "$rate"
                if [[ "$rate" == "60" ]]; then
                    "$python" Tools/Motion/gallop.py "$here" --check --out "$here/gallop.json"
                fi
                "$python" Tools/Cloth/body.py "$here" --hat
                for check in fit inspect_layers inspect_silk accessories footing; do
                    "$python" "Tools/Cloth/$check.py" "$here"
                done
            done
            ;;
        weave|wardroberound|fieldweave)
            python="${PETAL_CLOTH_PYTHON:-Saved/tools-env/bin/python}"
            [[ -x "$python" ]] || python=python3
            "$python" -c 'import numpy, numba'
            subjects="weavelab30 weavelab60 weavelab120"
            if [[ "$run" == fieldweave ]]; then
                subjects="fieldweave30"
            elif [[ "$run" == wardroberound ]]; then
                subjects="postrun30 foothold"
                petalwake_study tripod tripod 640 360 -SimOnly -TrialHz=30
                python3 Tools/check_round.py "$destination/tripod"
            fi
            for name in $subjects; do
                rate=30
                if [[ "$name" == weavelab* ]]; then rate="${name#weavelab}"; fi
                subject="$name"
                if [[ "$name" == fieldweave30 ]]; then
                    subject="landingfields30"
                fi
                petalwake_study "$name" "$subject" 640 360 -SimOnly -WeaveProbe -CastProbe -FitProbe -SewReport -SoleProbe "-TrialHz=$rate"
                if [[ "$name" == fieldweave30 ]]; then
                    python3 Tools/check_round.py "$destination/$name"
                fi
                if [[ "$name" == postrun30 ]]; then
                    python3 Tools/check_round.py "$destination/$name"
                    "$python" Tools/Cloth/audit.py --route "$destination/$name"
                else
                    "$python" Tools/Cloth/audit.py "$destination/$name"
                fi
                if [[ "$name" == fieldweave30 ]]; then
                    "$python" Tools/Motion/recovery.py "$destination/$name"
                    "$python" Tools/Motion/settling.py "$destination/$name"
                    "$python" Tools/Motion/contact.py --field "$destination/$name"
                    "$python" Tools/Cloth/brim.py "$destination/$name"
                else
                    "$python" Tools/Motion/contact.py "$destination/$name"
                fi
                "$python" Tools/Cloth/body.py "$destination/$name" --hat
                "$python" Tools/Cloth/fit.py "$destination/$name"
                "$python" Tools/Cloth/accessories.py "$destination/$name"
                "$python" Tools/Cloth/spar.py "$destination/$name"
                "$python" Tools/Cloth/hold.py "$destination/$name"
                "$python" Tools/Cloth/footing.py "$destination/$name"
            done
            ;;
        silk)
            petalwake_study "atelier" atelier 1600 900 -NativeDetail -InspectEveryFrame
            petalwake_study "$run" "$run" 1248 702 -NativeDetail -InspectEveryFrame
            python3 Tools/check_tailoring.py "$destination/$run"
            python3 Tools/check_pose.py "$destination/$run"
            ;;
        harvest)
            petalwake_study breezes breezes 976 550 -NativeDetail -InspectEveryFrame
            python3 Tools/check_breeze.py "$destination/breezes"
            for subject in recut regrowth harvest; do
                petalwake_study "$subject" "$subject" 1280 720 -NativeDetail -InspectEveryFrame
            done
            python3 Tools/check_harvest.py "$destination"
            ;;
        roundlab)
            for rate in 30 60 120 240; do
                petalwake_study "roundlab$rate" "roundlab$rate" 640 360 -SimOnly "-TrialHz=$rate"
            done
            python3 Tools/check_round.py "$destination"/roundlab{30,60,120,240}
            ;;
        landingfields)
            for rate in 30 120; do
                petalwake_study "landingfields$rate" "landingfields$rate" 640 360 -SimOnly "-TrialHz=$rate"
            done
            python3 Tools/check_round.py "$destination"/landingfields{30,120}
            ;;
        walkabout)
            for rate in 30 120; do
                petalwake_study "walkabout$rate" "walkabout$rate" 640 360 -SimOnly "-TrialHz=$rate"
            done
            python3 Tools/check_round.py "$destination"/walkabout{30,120}
            ;;
        cottage)
            for rate in 30 120; do
                petalwake_study "hearthlab$rate" "hearthlab$rate" 640 360 -SimOnly "-TrialHz=$rate"
            done
            python3 Tools/check_round.py "$destination"/hearthlab{30,120}
            petalwake_study hearthwalk hearthwalk 1440 810 -NativeDetail -MixProof -InspectEveryFrame
            ;;
        faces|cast)
            if [[ "$run" = faces ]]; then
                # The village tripod sits much closer than the conversation camera.
                # Lark and Pip keep the balcony's own focus in the blink test.
                petalwake_study portraits portraits 1280 720 -NativeDetail -InspectEveryFrame -PortraitGlass
                petalwake_study whiskers whiskers 1280 720 -NativeDetail -InspectEveryFrame
                python3 Tools/check_round.py "$destination/portraits" "$destination/whiskers"
            fi
            petalwake_study cast cast 1920 1080 -NativeDetail -InspectEveryFrame -PortraitGlass
            python3 Tools/check_round.py "$destination/cast"
            ;;
        dispatch)
            for layout in "1024 768" "1920 1080" "5120 1440"; do
                read -r w h <<< "$layout"
                petalwake_study "$run-$w" "$run" "$w" "$h" -InspectEveryFrame
                python3 Tools/check_dispatch.py "$destination/$run-$w"
            done
            ;;
        pip)
            # A rotating wrist makes a poor marker for the crown. Keep
            # the two solved skeletons with each frame of the balcony.
            petalwake_study pip pip 1280 720 -MixProof -NativeDetail -InspectEveryFrame \
                -WeaveProbe -FitProbe -CastProbe -FriendProbe
            python3 Tools/check_round.py "$destination/pip"
            python="${PETAL_CLOTH_PYTHON:-Saved/tools-env/bin/python}"
            [[ -x "$python" ]] || python=python3
            if "$python" -c 'import numpy, numba' >/dev/null 2>&1; then
                "$python" Tools/Cloth/partners.py --stroke --strict "$destination/pip"
            fi
            ;;
        errands|postflight|recovery)
            subject="$run"
            if [[ "$run" = "recovery" ]]; then subject="recovery30"; fi
            petalwake_study "$run" "$subject" 1280 720 -MixProof -NativeDetail -InspectEveryFrame
            python3 Tools/check_round.py "$destination/$run"
            ;;
        footsteps)
            petalwake_study "$run" "$run" 800 450 -MixProof -NoScore
            petalwake_study quietsteps quietsteps 800 450 -MixProof -NoScore -NoFoley
            python3 Tools/check_footsteps.py "$destination"
            ;;
        canopyspeeds)
            petalwake_study "$run" "$run" 640 360 -SimOnly -TrialHz=60
            ;;
        canopyfilm)
            petalwake_study "$run" "$run" 1536 864 -FilmHz=30 -MixProof -NativeDetail -InspectEveryFrame
            ;;
        firstpost|land|balcony)
            petalwake_study "$run" "$run" 1920 1080 -MixProof -NativeDetail -InspectEveryFrame
            ;;
        wardrobe) petalwake_study "$run" "$run" 1600 900 -NativeDetail ;;
        expression|gloves) petalwake_study "$run" "$run" 1504 846 -NativeDetail ;;
        maphover)
            for rate in 30 60 120 240; do
                petalwake_study "$run$rate" "$run$rate" 640 360 -SimOnly "-TrialHz=$rate"
                python3 Tools/check_chart.py "$destination/$run$rate"
            done
            ;;
        mapflight)
            petalwake_study "$run" "$run" 1056 594 -MixProof
            python3 Tools/check_chart.py "$destination/$run"
            ;;
        charts)
            for layout in "1024 768" "1920 1080" "5120 1440"; do
                read -r w h <<< "$layout"
                petalwake_study "$run-$w" charts "$w" "$h"
                python3 Tools/check_chart.py "$destination/$run-$w"
            done
            ;;
        archlab)
            petalwake_study "$run" archlab 640 360 -SimOnly
            python3 Tools/check_arch.py "$destination/$run"
            ;;
        passage)
            petalwake_study "$run" passage 1024 576 -MixProof
            python3 Tools/check_arch.py "$destination/$run"
            ;;
        orbit)
            petalwake_study "$run" orbit 864 486
            python3 Tools/check_orbit.py "$destination/$run"
            ;;
        motion)
            petalwake_study "$run" motion 864 486
            python3 Tools/check_chase.py "$destination/$run"
            ;;
        impact)
            petalwake_study "$run" "$run" 1024 576 -MixProof
            python3 Tools/check_wake.py "$destination/$run"
            ;;
        grove)
            petalwake_study "$run" grovewind 960 540 -MixProof
            python3 Tools/check_grove.py "$destination/$run"
            ;;
        windrow)
            petalwake_study "$run" windrow 1152 648 -MixProof
            ;;
        dust)
            petalwake_study "$run" "$run" 1024 576 -MixProof -NativeDetail -InspectEveryFrame
            python3 Tools/check_dust.py "$destination/$run"
            ;;
        breakers)
            petalwake_study "$run" "$run" 1024 576 -NativeDetail -SurfSurvey -InspectEveryFrame
            python3 Tools/check_breakers.py "$destination/$run"
            ;;
        downwash)
            petalwake_study "$run" downwash 1024 576 -MixProof
            python3 Tools/check_downwash.py "$destination/$run"
            ;;
        clouds)
            petalwake_study "$run" throughcloud 960 540 -MixProof
            python3 Tools/check_clouds.py "$destination/$run"
            ;;
        visits) petalwake_study "$run" visits 1280 720 ;;
        launches)
            # A new process, Metal device, map and camera on every pass.
            # Check a real capture after each cold start, including the HUD.
            for attempt in {1..12}; do
                petalwake_study "launch-$attempt" startup 1024 576
            done
            ;;
        standard) petalwake_study "$run" display 1920 1080 ;;
        compact) petalwake_study "$run" display 1024 768 ;;
        wide) petalwake_study "$run" display 5120 1440 ;;
        ambient) petalwake_study "$run" ambient 864 486 -MixProof ;;
        score)
            petalwake_study "$run" score 960 540 -MixProof
            petalwake_study ambience ambience 960 540 -MixProof -NoScore
            petalwake_study endphrase endphrase 960 540 -MixProof -EndPhrase
            python3 Tools/check_music.py "$destination/score" "$destination/ambience" "$destination/endphrase"
            ;;
        airlight)
            petalwake_study "$run" daybeams 1344 756 -NativeDetail
            petalwake_study plain daybeams 1344 756 -NativeDetail -NoAirlight
            python3 Tools/check_airlight.py "$destination/airlight" "$destination/plain"
            ;;
        rockfall)
            # Reproduce every real impact found on the 30 Hz ridge
            # survey. Keep the actor, ground and dress probes active.
            python="${PETAL_CLOTH_PYTHON:-Saved/tools-env/bin/python}"
            [[ -x "$python" ]] || python=python3
            if [[ ! -f "$destination/ridges30/flight.csv" ]]; then
                petalwake_study ridges30 ridges30 640 360 -SimOnly -TrialHz=30
            fi
            here="$destination/rockfall"
            leads=$("$python" Tools/Motion/rockfall.py "$here" --prepare "$destination/ridges30")
            petalwake_flight_check rockfall 640 360 -Study -UseFixedTimeStep -FPS=30 -TrialHz=30 \
                -SimOnly -WeaveProbe -SewReport -CastProbe -FitProbe -SoleProbe "-StudyLeads=$leads"
            "$python" Tools/Motion/recovery.py "$here"
            "$python" Tools/Motion/settling.py "$here"
            "$python" Tools/Cloth/body.py "$here" --hat
            for check in fit accessories hold inspect_layers inspect_silk footing; do
                "$python" "Tools/Cloth/$check.py" "$here"
            done
            "$python" Tools/Cloth/spar.py "$here" --upper
            "$python" Tools/Motion/rockfall.py "$here" --fabric
            ;;
        steering|vertical|treetops|arrivals|ridges)
            for rate in 30 60 120 240; do
                petalwake_study "$run$rate" "$run$rate" 640 360 -SimOnly "-TrialHz=$rate"
            done
            if [[ "$run" == ridges ]]; then
                for rate in 48 72 90 144 165 180 216; do
                    petalwake_study "narrows$rate" "narrows$rate" 640 360 -SimOnly "-TrialHz=$rate"
                done
            fi
            python3 "Tools/check_$run.py" "$destination"
            ;;
        flowers)
            for view in petalrange baregrass; do
                petalwake_study "$view" "$view" 1536 864 -NativeDetail -InspectEveryFrame
            done
            python3 Tools/check_flowers.py "$destination"
            ;;
        flowerline)
            petalwake_study "$run" "$run" 1920 1080 -NativeDetail -InspectEveryFrame
            ;;
        trimflight)
            petalwake_study "$run" "$run" 1920 1080 -NativeDetail -InspectEveryFrame -MixProof
            ;;
        rhythm|sweep)
            rates=(30 48 60 90 120 144)
            if [[ "$run" = sweep ]]; then
                rates=()
                for ((rate=30; rate<=240; rate+=6)); do rates+=("$rate"); done
            fi
            for rate in "${rates[@]}"; do
                petalwake_study "rhythm$rate" "rhythm$rate" 640 360 -SimOnly "-TrialHz=$rate"
                python3 Tools/check_pose.py "$destination/rhythm$rate"
            done
            report=("$destination" --table "$destination/StepRates.csv")
            if [[ "$run" = sweep ]]; then report+=(--extended); fi
            python3 Tools/check_rhythm.py "${report[@]}"
            ;;
        sunpath)
            petalwake_study "$run" sunpath 1440 810 -NativeDetail -SunSurvey
            python3 Tools/check_sun.py "$destination/$run"
            ;;
        snowgarden)
            petalwake_study "$run" snowgarden 1520 856 -NativeDetail
            ;;
        aretes)
            petalwake_study "$run" aretes 1472 828 -NativeDetail -InspectEveryFrame
            ;;
        scatter)
            petalwake_study "$run" scatter 1472 828 -NativeDetail -InspectEveryFrame
            ;;
        longarm)
            petalwake_study "$run" longarm 864 486 -NativeDetail -InspectEveryFrame
            petalwake_study clearview longarm 864 486 -NativeDetail -NoPollen -InspectEveryFrame
            python3 Tools/check_sight.py "$destination/longarm" "$destination/clearview"
            ;;
        tarn)
            petalwake_study "$run" "$run" 1464 824 -NativeDetail
            ;;
        tarnflight)
            petalwake_study "$run" "$run" 1024 576 -NativeDetail -MixProof -InspectEveryFrame
            python3 Tools/check_pose.py "$destination/$run"
            ;;
        mirrors)
            petalwake_study "$run" "$run" 1440 810 -NativeDetail
            petalwake_study "survey" "$run" 1440 810 -NativeDetail -NoReflection
            python3 Tools/check_mirrors.py "$destination/$run" "$destination/survey"
            ;;
        grasscost|drawcost|ridgecost|tarncost|watercost)
            petalwake_study "$run" "$run" 1920 1080
            python3 Tools/pacing.py "$destination/$run"
            ;;
        pacing|wide1080|ultrawide)
            case "$run" in
                pacing)    petalwake_study "$run" pacing 1920 1080 -MixProof ;;
                wide1080)  petalwake_study "$run" pacing 3840 1080 -MixProof ;;
                ultrawide) petalwake_study "$run" pacing 5120 1440 -MixProof ;;
            esac
            python3 Tools/pacing.py "$destination/$run"
            ;;
        *) echo "Unknown check $run" >&2; exit 2 ;;
    esac
done
