# Over the treetops

[Fly over the woods, rooftops and a single pine](../Proof/Tests/TerrainAssist.mp4). These six uncut passes use the current steering and lift limits. At four seconds in the first pass the broom is still climbing as the chase camera levels out.

For the earlier terrain work, [watch five matched flights](../Proof/Tests/Treetops.mp4) or [compare three speeds over the same trees](../Proof/Tests/Treetops.png). The two halves of the comparison play at real speed. Each marker follows the recorded height and horizontal position of its own broom. Climbing costs speed, so the markers can arrive at a tree a little apart.

## Try it

[Watch an uncut pass](../Proof/Tests/FlightKeys.mp4) with the keys, speed and measured pitch below the chase view. The first press of **S** lasts 100 ms. The longer climb and dive each show how the broom levels out before the next input. The graph follows the visible broom angle in degrees. The [input and flight record](../Proof/Tests/FlightKeys.json) lists the timing of each press.

From the map, choose **4** for Anemone Cape. Bank right toward the lighthouse in low flight. Let go of the height keys and keep **Space** down. Try the same run with **Shift**. Look at where Lark starts climbing, the time she stays nearly level and where she returns to the grass.

- **G** toggles terrain following. Below about ten metres the broom follows the ground at your chosen clearance. A fast approach spreads the climb and descent over more ground. Braking short of a tree lets the broom settle without flying up the trunk.
- Pull back with **S** or push forward with **W**. The requested angle builds over 1.19 seconds. After a long hold, give yourself about a second of room to level out. **Q** brakes, cancels cruise and cuts the glide short. While the broom carries you over the trees, a tap adjusts the height you will keep on the far side. A sustained climb or dive takes over from the glide.
- A level flight above the low band can skim a taller crown and return to its entry altitude. A tree already below the flight path should leave it alone.
- Hold **E** on a delivery approach to request a descent. You still choose your speed and bank. The sea arch uses its own clearance checks so it remains possible to fly through the opening.

## How it works

[Stone.cpp](../Source/Petalwake/Stone.cpp) looks up trees, rocks and buildings in the valley’s existing 32 m cells. It projects their footprints onto a straight or curving flight path. That catches a narrow pine even between two samples. A roof stays broad up to its eaves. A tree tapers toward the outer branches. A house in the next street should have little influence.

[Flight.cpp](../Source/Petalwake/Flight.cpp) uses the remaining distance to a crown to choose a climb that levels near the top. The next crown can contribute before the first one has passed. Over small gaps the follower holds the previous height briefly, then increases the descent rate and eases off near the chosen clearance. A receding ridge cannot pull the broom back up after it starts a dive. A second check looks for the far bank before treating a narrow hollow as a cliff.

At low speed, Lark can quickly skim a doorstep. Above 26 m/s the automatic pull-up eases into the slower response used for a long rush. There is a limit to automatic lift. When Lark is already rushing, a rise in the ground can add up to about 36 m/s of climb. Holding **S** can take her beyond that. The broom estimates the time to get above a crown from its present vertical speed and available lift. If a brushing pass would need more time than that, it starts losing forward speed on approach. A direct hit at speed takes precedence.

The controller builds the climb or dive angle as you hold the key. On release, it uses the angle already reached and the part of the command the broom could actually follow. The release path gets shorter with a shorter press. A tap under 177 ms has no extra glide. On key release the shaft starts easing back while the remaining lift carries Lark a little farther. On a low pass, that last bit of travel contributes to the target clearance so the broom doesn’t dip back toward the height at release. An opposite command first slows the vertical motion. A quick trim over a roof feeds into the target height for the far side.

## What can cause a crash

[Impacts.cpp](../Source/Petalwake/Impacts.cpp) projects the current course against the heightfield and obstacle footprints. It checks up to 0.93 seconds ahead for terrain and 1.86 seconds for a direct approach to a building or trunk. The sweep uses the inner part of a tree, leaving room to brush over a canopy. The sea arch and open water keep their own steering and splash rules.

The last part of a fast approach can cover more than half a metre in one physics step. Above 47 cm per step the active flight splits that interval in two for collision and motion. This keeps Lark from clearing a narrow ledge between samples. If a low shore rock lies between the boots and a much taller face, the broom can still rise a little to skim it. Losing all forward travel on the first small stone used to make the broom climb straight up the cliff behind it.

The important speed is the component into the slope. Skimming a bank at speed leaves the lift available. A fast, direct approach reduces the lift and Lark starts to brace. Turn away, brake or pull out before contact to unwind the gesture. [Flight.cpp](../Source/Petalwake/Flight.cpp) checks the actual movement of the saddle and boots before triggering a crash. Near a steep face, a second pass refines the predicted contact to within about 2.5 cm along the sampled path. This keeps a short simulation step from missing the reach of the nose.

The last few centimetres matter when stone meets wood. A glancing lip in front of a steep face can appear first in the prediction. The sweep keeps sampling for another 72 ms along the flight path to find a harder contact. A rebound off a trunk can carry Lark sideways into the rock before her limbs go loose. Her sideways motion deflects away from the stone so that the ground cannot lift her by several metres in one step.

A downhill dive, a rising bank, a frontal wall and a glancing shoulder hit each have a different motion. The local normal and incoming velocity pick the motion and its mirror. The rebound carries some speed along the face into the ragdoll. A steep wall can leave no standing room below the impact. In that case the recovery searches for a nearby shelf for Lark, Pip and the broom. Walk back to the broom and press **Space**.

The [ridge replay](../Tools/check_ridges.py) follows the courier for 13 seconds after launching each of 256 approaches at 30, 60, 120 and 240 Hz. It checks contact timing, Lark’s reaction, her return to walking, the hat catch, Pip, the camera and a walkable path to the fallen broom. Eight approaches also run at seven intermediate rates. The check compares contact times and reactions and measures the highest uncommanded climb on every flight, including the ones that miss the rock. To repeat these and the control checks, run `bash Tools/verify.sh Saved/Tests/RidgeReview "arrivals ridges"` with a fresh output folder.

To replay the strikes with the full wardrobe and skinned limbs, run `bash Tools/verify.sh Saved/Tests/RidgeReview rockfall` in the same folder. The [replay tool](../Tools/Motion/rockfall.py) restores the simulation clock for each strike, adds seven directed impacts and measures recovery on the actual ground. [LandingShelf.h](../Source/Petalwake/LandingShelf.h) checks slope and the shape of the surface across a body-length patch. A point that can support one boot may still leave the other leg hanging over the edge. The fall solver looks for a wider patch and tests the ground between it and the impact.

After a strike, [the loose broom](../Source/Petalwake/Doorstep.cpp) stays on the side it left from until it passes Lark’s shoulders. On a bank, it can slip downhill earlier if it has already cleared her back. The solver checks Pip’s front paws against the curve of the hazel handle. Its tip rises almost 20 cm above the centre line. This matters on steep ground where Pip may be running downhill by the time the broom settles. The [replay checks](../Tools/Cloth/spar.py) also sample Lark’s torso, head and arms during the fall and recovery, leaving the gloves free to touch the grip.

We flew the [same 256 courses](../Proof/Tests/ApproachChoices.json) in both packages at 30 Hz. Each started at 63 m/s with Shift held for 3.1 seconds, followed by braking. No one pulled up. The previous broom climbed faster than 40 m/s on 117 courses. Its fastest automatic climb reached 88.8 m/s. With the new assist, the fastest was 35.7 m/s. Lark cleared 172 approaches and hit the rock or another obstacle on 84. The four main rates agreed on all the strikes and the reaction in each case. The largest difference in impact time was 29.2 ms.

The fifteen strikes that gave the pilot the longest lead time were repeated at 60 Hz. Pulling up immediately cleared all fifteen. Starting the pull at 0.83 s left three strikes. Braking at 0.92 s avoided all fifteen. The two ways out take different paths. Braking can keep the broom short of a face that a late climb cannot clear.

Starting from the map sets the initial hover clearance from the surface under the rider. At Rainbow Falls the start is above the edge of a treetop. If we used the riverbed alone to set that clearance, the broom would climb again without a key press.

## Camera over the trees

[Watch the camera comparison](../Proof/Tests/Riverside.mp4) at four seconds. In the earlier glide, Lark was still climbing as the view tilted sharply downward. The chase camera had allowed for an immediate dive of almost five metres in a quarter of a second. To clear a tree during that predicted dive, it swung up and looked down at the rider.

During a glide the camera now estimates how far the broom can descend using a speed-dependent acceleration. The prediction returns to its wider range during sharp turns and dives. Looking sideways during a fast climb moves the lens through the trees much faster than the saddle. In that case the camera samples the swept arc at 10 ms intervals and starts drawing in before a branch blocks the frame. On a crest the wide chase camera looks farther ahead. The final collision test checks the entire line from Lark to the lens.

The [Riverside measurements](../Proof/Tests/Riverside.json) compare the same 273 frames. The shaded interval is 3.90–4.10 seconds. The camera tilted down 11.49° in the earlier pass and 1.63° with the new prediction. Lark gained 39 cm on both passes.

The [earlier camera survey](../Proof/Tests/ChaseSurvey.json) repeats 118 approaches with both camera distances at 30, 60, 120 and 240 Hz. It checks every 0.2-second interval where Lark stays within a one-metre height band and the broom’s pitch stays within a five-degree range. The camera dipped more than 10° in at least one such interval on 240 of 944 passes with the earlier camera. The revised camera stayed below that threshold on every pass. The [current survey](../Proof/Tests/ChaseNow.json) repeats the same inputs with the new lift limits, which change the path of the broom.

The same test also catches dips that recover before the end of the interval. At each frame it measures the fall from the highest earlier camera angle and the rise to the highest later angle. The smaller angle is how far the camera dipped and returned. A steady pan scores zero here. A 6° drop followed by a 4° recovery counts as a 4° bounce.

| Simulation rate | Tilt before | Tilt after camera change | Tilt now | Bounce before | Bounce after camera change | Bounce now |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 30 Hz | 16.264° | 6.307° | 6.235° | 5.783° | 0.358° | 0.519° |
| 60 Hz | 16.458° | 5.956° | 6.670° | 5.318° | 0.413° | 0.472° |
| 120 Hz | 16.395° | 6.047° | 6.933° | 5.070° | 0.443° | 0.475° |
| 240 Hz | 16.967° | 6.102° | 7.060° | 5.096° | 0.448° | 0.485° |

Each column shows the largest angle at that simulation rate across both camera distances. The first change kept the broom path identical. The current build also limits automatic lift. The test flags a downward tilt over 8° or a bounce over 1° in a steady interval.

These measurements isolate camera dips during steady flight. The view can still move quickly during steep dives or over a sharp ridge.

## Repeat the checks

Run from the project directory. The default app is the packaged Mac game. Set `PETAL_APP` to select a separate Shipping candidate.

```sh
out="Saved/Tests/Glide-$(date +%Y%m%d-%H%M%S)"
bash Tools/verify.sh "$out" "treetops steering vertical arrivals roundlab landingfields maphover mapflight canopyfilm"
python3 Tools/check_plunge.py "$out-ridge"
```

To reproduce the lift comparison, use a saved copy of the December 13 app for the first flight. The project keeps the original input vocabulary in that recording. It used S for the brake. The later app reads the physical Q key. The sixty-hertz tests reset the world clock for each pass so the weather matches.

```sh
# Set EARLIER_APP to the original Petalwake.app before running this comparison.
out="$PWD/Saved/Tests/Uplift-$(date +%Y%m%d-%H%M%S)"
app="${PETAL_APP:-$PWD/Builds/Mac/Petalwake.app}"
bash Tools/verify.sh "$out/current" ridges
python3 Tools/compare_lift.py --prepare previous "$out/previous"
PROOF_DIR="$out/previous" WIDTH=640 HEIGHT=360 bash Tools/test.sh \
    "${EARLIER_APP:?}/Contents/MacOS/Petalwake-Mac-Shipping" -Study -SimOnly -UseFixedTimeStep -FPS=30 -TrialHz=30
leads=$(python3 Tools/compare_lift.py --prepare choices "$out/choices")
PROOF_DIR="$out/choices" WIDTH=640 HEIGHT=360 bash Tools/test.sh \
    "$app/Contents/MacOS/Petalwake-Mac-Shipping" -Study -SimOnly -UseFixedTimeStep -FPS=30 -TrialHz=60 "$leads"
python3 Tools/compare_lift.py --compare "$out/previous" "$out/current/ridges30" "$out/choices" "$out/ApproachChoices.json"
```

The [treetops study](../Tools/treetops.py) replays 27 flights at 30, 60, 120 and 240 Hz. [The checker](../Tools/check_treetops.py) compares position at matching times, measures camera and broom pitch changes, and rejects clipping or late climbs. It also checks a route beside the lighthouse, an aborted approach, two banks, a launch, low and high cruise, and short pitch corrections in both directions. On the 15 direct passes per rate it also checks the fastest camera tilt between consecutive frames and the change in average tilt speed between adjacent 100 ms windows. A short downward swing followed by a fast recovery can pass a check on total pitch travel alone. The separate `sweep` study covers 36 frame rates on ten other paths.

To repeat the [camera survey](../Tools/check_glide_camera.py), run `python3 Tools/check_glide_camera.py "$out-camera"`. This uses both chase distances on the [same 118 approaches](../Tools/glide_lines.csv) at 60 Hz. It runs the game simulation offscreen without rendering. Use `--rate 30`, `--rate 120` or `--rate 240` in fresh output folders to check the other rates. Use `--app` to choose another package. To compare two camera changes with the same broom motion, run the earlier package with `--baseline` and pass the resulting `Lens.json` to the second run with `--previous`. The script checks the inputs and a digest of the recorded flight before comparing the cameras.

To keep all six passes from one build, run `python3 Tools/overflight.py "$out/canopyfilm" "$out/TerrainAssist.mp4"` after `canopyfilm`. [The encoder](../Tools/overflight.py) keeps the full frame and stereo mix, adds chapter marks and checks for blocked views.

For a before and after comparison, collect the same studies in two folders. One recording must already exist from the earlier build. The following commands use the default app for the second recording.

```sh
bash Tools/verify.sh "$out" "canopyspeeds"
python3 Tools/treetop_film.py "$earlier/canopyfilm" "$out/canopyfilm" "$out/Treetops.mp4"
python3 Tools/treetop_profile.py "$earlier/canopyspeeds" "$out/canopyspeeds" "$out/Treetops.png"
python3 Tools/check_treetops.py "$out" --before "$earlier/treetops60"
bash Tools/share_reel.sh "$out/Treetops.mp4" "$out/Treetops-Share.mp4" --treetops
```

To isolate the camera change, use the intermediate recording from the build with the glide and the earlier camera. The first command compares the filmed pass. The second checks all 27 paths at each of the four rates. Both reject mismatched flight paths.

```sh
python3 Tools/treetop_film.py "$glide/canopyfilm" "$out/canopyfilm" "$out/Riverside.mp4" --camera
python3 Tools/check_treetops.py "$out" --before "$earlier/treetops60" --previous-glide "$glide"
```

The film uses the game’s own stereo mix from the second run. The recording includes a sixth take at Bellflower Farm. The comparison uses the five views with the clearest sightlines. The plot uses separate 60 Hz runs over one stretch of forest. The speeds at the left are the initial speeds. The traces use horizontal distance, with the origin by the first tree. The white dots mark four metres above the local terrain. The dip measure records the greatest loss of height followed by a climb in the interval from 42 m before the origin to 95 m beyond it. It excludes the final descent into the clearing.

## Background runs on Mac

Use [Tools/test.sh](../Tools/test.sh) or its wrapper [Tools/verify.sh](../Tools/verify.sh) for tests while someone is using the computer. `-RenderOffscreen` keeps the image off the desktop. [Main.cpp](../Source/Petalwake/Main.cpp) sets the test process to no capture, no mouse lock and a virtual cursor before the first viewport starts. Native events cannot switch the test user back to a hardware mouse. Foreground play uses normal Unreal input.

[The recorder](../Source/Petalwake/Observations.cpp) checks input isolation at every sample. [The flight checker](../Tools/check_flight.py) and [build report](../Tools/build_record.py) require `desktop_input_frames=0`. This checks the state of the test process. It does not read the player’s keystrokes or record desktop pointer coordinates.
