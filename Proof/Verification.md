# Petalwake · Mac playtest

December 14, 2026 · Unreal Engine 5.9 · Apple M2 Ultra, 64 GB · macOS 27.0.1

[Open the app](../Builds/Mac/Petalwake.app) · [Watch 41 seconds of play](Tests/FlightPractice.mp4) · [Fly the new controls](Tests/FlightKeys.mp4) · [Compare the landings](Tests/LandingAtSpeed.mp4) · [Try the delivery route](../README.md#your-first-parcel)

**Passed all 87 [release checks](../HANDOFF.md#headless-testing) and all 22 checks repeated after installation.** The [installed game](InstalledChecks.json) completed all six deliveries and restarted. The [crash replays](Tests/ImpactRecovery.json) covered 91 recoveries. Brief contact with the ground can still leave a small part of the rider or hat below the surface during a tumble.

## On the broom and on foot

In the [uncut flight](Tests/FlightKeys.mp4), each key lights as it is pressed. Space moves forward and Q brakes. A and D bank. Pull back with S or push forward with W. The [input trace](Tests/FlightKeys.json) follows the angle of the shaft as it returns to level. One test at cruising speed held S for 100 ms and changed the eventual height by 25.3 cm. At that speed a 100 ms tap to turn changed the heading by 1.8°.

The [key binding check](Tests/FlightBindings.json) replayed 128 flights at each of 30, 60, 120 and 240 Hz. One pass supplied flight commands. The other passed key states through the same mapping as the keyboard. The recorded positions, speeds, angles and camera measurements matched at all 213,300 sample times. In all 32 braking tests, Q overrode Space. After a second on both keys, the highest recorded speed was 0.13 m/s. This check runs inside the game and sends no system keystrokes.

[Running](Tests/RunningStride.mp4) compares the previous and current builds using the same inputs. In the second half, the two reference views and the AnyMove prediction are synchronized to the recorded stride phase. The studio render uses the skinned body from the Mac app with the outer clothing and scenery removed. The [hill test](Tests/RunningContacts.json) followed the supporting boot on the ground for identical runs of 27.12 m. The average sliding speed of a planted sole point fell from 84.4 to 5.7 cm/s downhill and from 27.0 to 5.0 cm/s uphill. All 47,181 vertices in the studio render matched a separate gameplay recording across 137 running frames.

The [joint comparison](Tests/RunningPose.json) lines up the game with the raw solve by stride phase. The supporting heel or toe stays over its footprint while the knee bends. Across the first 65 poses at speed, the ankles averaged 32.6 mm from the predicted joints after subtracting pelvis travel. When you release forward input with a boot in the air, the leg finishes its swing. The largest change in boot velocity in the release frame was 1.83 m/s in 20 stops at 60 Hz. The [installed stride check](Tests/InstalledMotion.json) repeated 12 takes at four simulation rates. All 72 joint transforms, the scarf and skirt positions matched the staged build across 20,672 frames.

[Four launches](Tests/TakingFlight.mp4) cover the balcony, an open meadow, a running start and collecting a fallen broom. In [Meadow landings](Tests/MeadowLandings.mp4) watch the first boot to reach the ground, the shoulder tuck and the glove under the brim. [The motion notes](../Docs/Movement.md#running-mounting-and-dismounting) link the original videos to the poses used at each stage.

### Three choices on the same approach

[Watch at half speed](Tests/LandingAtSpeed.mp4) or see the [input and speed record](Tests/LandingAtSpeed.json). Just before the cue, Lark is flying at 84.9 km/h. The game checks the next 23 simulation steps before she lets go. All three departures happen on the same frame.

| Hold at the cue | Horizontal speed at release | Landing |
| --- | ---: | --- |
| Q and E | 8.1 km/h | Hop down and keep the broom close |
| E alone | 48.6 km/h | Tuck into a shoulder roll |
| Space and E | 88.9 km/h | Fall hard and slide |

These speeds apply to this meadow. The approach gauge also responds to descent, bank, sideways motion and the grade of the ground. In the film the recovery plays at normal speed. Both hats leave the rider, reach the ground, come back to her right glove and return to her head. The [capture script](../Tools/Motion/braking_review.py) compares the position, rotation and horizontal speed on every step before the cue. A second run added the terrain survey. The bone transforms matched the filmed poses.

### Where the assist gives way

[High Pass](Tests/HighPass.mp4) includes a pull-up, a dive, a steep bank and oblique and head-on impacts. [Bracing](Tests/Bracing.mp4) aligns four approaches at contact and plays them at one fifth speed. The [frame record](Tests/Bracing.json) shows when the first brace, contact and tumble occurred. A filmed response leads into a simulated fall. The recovery uses the resting pose and local slope.

In [256 matched approaches](Tests/ApproachChoices.json) without a climb command, the fastest automatic climb fell from 88.8 to 35.7 m/s. The old assist cleared all 256. This build cleared 172. Of the remaining 84, Lark braced for a rising bank 40 times, turned a shoulder 35 times and took a direct hit 9 times. These are deliberately difficult approaches. They do not estimate how often a player will crash.

- The [ridge test](../Tools/check_ridges.py) repeated all 256 at 30, 60, 120 and 240 Hz. The same approaches triggered each reaction. The largest spread in the contact time was 29.2 ms. Eight close calls ran at another seven rates between 48 and 216 Hz.
- The [full replay](Tests/ImpactRecovery.json) follows all 84 strikes and seven directed impacts with both characters and the clothing solver enabled. In 91 of 91 cases Lark recovered her hat, Pip landed and a walkable path led back to the broom. The check measured 29,932 frames, including 14,887 frames of upper-body clearance through the leap, fall and rise. The fitted volumes and sampled garment surfaces passed. The tip of Pip’s tail, wisps of fur and loose broom fibres are outside the measured shapes. In a separate set of 144 field approaches, the broom cleared Lark’s upper body in all 6,827 frames of separation, tumble and recovery.
- The [high-rate check](Tests/FastImpacts.json) repeated the opening seconds of 17 strikes at 60 Hz, seven at 120 Hz and four at 240 Hz. The hands, clothing and Pip cleared their measured contacts with the broom. At 60 Hz all 4,302 samples were clear. At 120 Hz all 3,158 samples were clear. At 240 Hz all 2,609 samples were clear.
- In [five more bank replays](Tests/BankArc.json) at 240 Hz, the new release arc cleared the rider in all 4,281 samples. In the deepest fold, the largest change in the left thigh direction between consecutive frames fell from 123.1° to 40.6°. The outfit also cleared the rider in every sample.
- [Back aboard](Tests/BackAboard.mp4) follows a failed landing all the way through remounting. The broom slid as far as 18.5 m from Lark. She covered 17.0 m on foot before resuming flight. Both copies of the app returned the same measurements.
- The [ground check](../Tools/Cloth/footing.py) uses a surface sampled every 10 cm. The deepest dip was 4.1 cm at the thigh in a field tumble. The thigh dipped more than 1 cm into that surface in 2 of 5,790 field tumble and recovery frames. In the ridge replays, the hat dipped more than 1 cm into the surface in 11 of 10,797 measured frames, reaching 3.2 cm. Small, brief intersections with the ground are still possible.
- Lark could walk again within 9.90 s of the start of every approach that led to a strike. At the end of those trials, the furthest broom was 14.56 m away with a walkable route back. Pip was within 2.05 m when each test ended.
- The [pilot override test](../Tools/compare_lift.py) replayed the 15 routes with the longest time before impact. Pulling up immediately cleared every obstacle. Starting the pull 0.83 s later resulted in three collisions. Braking 0.92 s into the approach prevented all 15.
- In [18 difficult pickups](../Tools/Motion/pickup.py) after a separate set of falls, the broom swung through 141° to 166° as Lark lifted it. The broom and clothing cleared the measured points on Pip. The check samples the relative movement of the broom and Pip at 16 subdivisions per tick.

## Over the treetops

[Watch six flights in the current app](Tests/TerrainAssist.mp4) with no cut during each pass. The first goes over the riverside woods. At the [four-second mark](Tests/ChaseNow.json), Lark rose 42.2 cm while the camera tilted down 1.675° over 0.20 seconds. The new lift limits changed the flight path slightly from the earlier camera test below. The next five fly over the high forest, Bellflower Farm, Gull Point, a lone pine and Fir Hollow.

The [current flight record](Tests/TreetopsNow.json) follows 27 flights each at 30, 60, 120 and 240 Hz. The furthest Lark moved from the 30 Hz path at common sample times was 0.302 m. At Fir Hollow the broom still starts its climb earlier and takes longer to settle when flying faster. The table uses 60 Hz samples. Climb and return show where Lark crossed four metres above the ground, measured from the first crown. Dip is the greatest loss of height between two rises in that forest.

| Starting speed | Climb before | Return beyond | Dip |
| --- | ---: | ---: | ---: |
| Meander · 37 km/h | 24 m | 121 m | 0.06 m |
| Cruise · 94 km/h | 35 m | 154 m | 0.00 m |
| Rush · 227 km/h | 84 m | 181 m | 0.00 m |

The [chase camera survey](Tests/ChaseNow.json) followed 118 approaches at two camera distances and four simulation rates. It measured 0.2-second intervals where the broom stayed within a metre of height and five degrees of pitch. Across 944 passes, the largest drop in camera pitch in those intervals was 7.06°. The largest dip that recovered within the same interval was 0.52°.

### Earlier camera work

The [five matched flights](Tests/Treetops.mp4), [small copy](Tests/Treetops-Share.mp4), [three speeds](Tests/Treetops.png) and [measurements](Tests/TreetopChecks.json) document the initial terrain smoothing pass. In the [Riverside replay](Tests/Riverside.mp4) both brooms climb 39 cm from 3.90 to 4.10 seconds. Limiting the camera’s predicted downward acceleration reduced the tilt from 11.49° to 1.63° in that interval. The [readings](Tests/Riverside.json) cover all 273 frames. The [earlier survey](Tests/ChaseSurvey.json) also covered 944 chase camera passes. It checked that the camera correction left the same flight paths and outcomes intact.

All nine scenic starts were tested in free flight and during a delivery. In 72 map jumps across four frame rates, maximum drift over five seconds was 0.0 mm. At Rainbow Falls the first hover now takes the nearby branches into account.

For background tests the game uses a virtual pointer and ignores hardware input. The two test records found zero frames using desktop input in 5,784,155 samples. In a separate macOS check the game stayed in the background through 1,309 observations of a launch. The pointer was moving during this test. The event comparison could not match 32 of the 276 changes to a mouse or drag event, so it cannot show whether the game moved the pointer. The next launch stayed in the background for 1,008 observations. All 83 changes coincided with mouse or drag events. With the mouse idle, a launch of the installed app left the pointer and frontmost app unchanged across 1,035 observations. Normal play keeps mouse orbit and keyboard controls.

## At Snowcap

[Kit’s coat and applause](Tests/Snowcap/Kit.mp4) shows the old cheer, the very same movement with the repaired coat and the new applause. The plots measure the greatest rise relative to the pelvis among 292 points on the pocket flaps and the fabric around them. The five dots mark glove contacts. Sound comes from the new performance.

The [front and side comparison](Tests/Snowcap/TwoViews.mp4) uses the same poses at 60 Hz from two camera positions. Each actor uses her own rhythm. The body movements came from the paired reference films. Kit’s gloves hide most of the individual fingers, so a fitted hand pose completes each clap. The regular 30 Hz check found 5 impacts for Kit. Each sound peaked within 36.4 ms of hand contact. [The original overhead cheer](Tests/SnowClaps.mp4) never brought the palms together.

Kit's forearms pulled on her pockets because some vertices in the lower jacket carried arm weights. [Replay the original overhead pose](Tests/KitCoat.mp4) to see the jacket on its own. In the [new clapping sequence](Tests/Snowcap/KitPockets.json), the greatest upward movement among the 292 sampled points during the five claps fell from 48.08 to 6.75 mm. Both measurements use the same poses relative to the pelvis.

[Briony’s bow](Tests/Snowcap/InFocus.mp4) shows the change to skeletal motion history and the cast’s colour maps. The [close-up test](../Tools/Motion/first_frame.py) resolved Briony's scarf and bib on the first frame. The test checks this particular view and lets distant normal maps continue to stream.

## A continuous delivery run

[Morning Round](Tests/Snowcap/MorningRound.mp4) follows Lark and Pip from the balcony. The full movie and the [24.12 MB copy](Tests/Snowcap/MorningRound-Share.mp4) have chapter markers for each stop. The scripted route covers **4.960 km** with four conversations, three clean dismounts and six deliveries. It uses the same movement and delivery controls as normal play. We also repeated it at 30, 60, 120 and 240 Hz.

A second flight starts with the satchel full. It exercises the fast drop at all six mailboxes without landing. On the installed app it covered **4.858 km**. Return restarted the route at 84.433 s. [View all six handoffs](Handoffs.jpg).

| Stop | Morning Round | Continuous flight |
| --- | ---: | ---: |
| Bellflower Farm | 16.667 s | 6.367 s |
| Kingfisher Lodge | 38.700 s | 17.400 s |
| Fir Hollow | 46.400 s | 24.867 s |
| Gull Point | 64.767 s | 32.133 s |
| Saltwind Isle | 77.600 s | 43.767 s |
| Snowcap Chalet | 126.600 s | 81.133 s |

On the faster route, the rider reference point cleared the surface by at least 0.794 m and the camera by 0.808 m. The maximum speed including descent was 103.03 m/s.

[Before and after installation](Tests/InstalledRoute.json), all 175 recorded fields outside the performance counters matched in all 2,535 samples. The stereo recordings were byte-for-byte identical. There were small pixel differences. Across the ten screenshot pairs the largest mean absolute difference was 0.144 on a scale from 0 to 255.

## Checks on the packaged game

The [build record](BuildChecks.json) covers **227 offscreen runs** with 3,642,641 samples, 29,104 images and 28 stereo mixes. Image checks inspected 16,893 of the captures. The [installed copy](InstalledChecks.json) passed 61 follow-up runs with 2,141,514 samples, including Metal SM5, Metal SM6 and the continuous flight. The app and its game data have the same SHA-256 hashes in both reports. Neither test suite sent keyboard or mouse events to the desktop.

The executable’s SHA-256 begins with `e060a00f13d26dc6`. To repeat the 22 checks against the installed app, run these commands from the project folder using the [test environment](../HANDOFF.md#headless-testing). A single check can contain several runs at different simulation rates or resolutions.

```sh
out="Saved/Tests/Installed-$(date +%Y%m%d-%H%M%S)"
bash Tools/verify.sh "$out" "pacing route people sm5 sm6 charts smoke dispatch pip recovery applause mapflight treetops vertical cast steering dust arrivals strides ridges pickup maphover" && python3 Tools/build_record.py "$out" > "$out/InstalledChecks.json"
```

- **Landing and clothing.** In a separate test at 30 Hz, 54 approaches stayed in flight, 48 landed cleanly and 42 produced falls. The test checked 34,561 frames for visible body crossings with the scarf, skirt, straps and hat. There were none under the fit test. The test allows the waistband and the roots of the hair to sit inside the clothing. A separate [set of 48 steep recoveries](Tests/Snowcap/Folds.json) checked 26,886 more samples for bends in the silk, the hat and the lower satchel strap. The [earlier survey of Space and Q](Tests/Snowcap/Approaches.json) reports the arm and boot positions at rest.
- **Steep side rolls.** In 2,881 frames across [twelve downhill dismounts](../Docs/Movement.md#on-a-steep-bank), neither edge of the skirt crossed itself or a ribbon. The loose hat came back on every run. Its shortest sustained contact with the hillside was 1.00 s. The ground probe found 2 of 1,639 tumble and recovery frames where the hem reached more than 1 cm into the sampled ground. The deepest point was 2.1 cm.
- **Flight.** [S and W](Tests/FlightKeys.mp4) tilt the broom up and down. The height check replayed 264 taps, holds and reversals over four rates. [The rate sweep](StepRates.csv) compared 36 simulation rates spanning 30–240 Hz. At common sample times, the largest position difference from 30 Hz was 0.451 m.
- **Grass and petals.** The grass still parts when the smoother descent carries Lark over a hollow. On the downhill rush, peak stem pressure reached 0.91 on a scale where 1 is full compression. At a meander it reached 0.04. Across [five meadow studies](../Tools/field_reports.py), there were 1,605 samples with measured speed below 100 km/h. None stripped the flowers. In the 1,490 samples with time for an earlier wake to fade, there was no vortex trail.
- **Pip’s jumps.** Four mounts and three jumps down at each of four rates gave 28 jumps. [The leap check](../Tools/Motion/leaps.py) sampled 31,740 points in time, including linear interpolation between poses. The head, body and four paws cleared the shaft and straw. The feet can sink into the cushion during contact.
- **Ridge clearance.** [Sixty dives in this build](Tests/RidgeNow.json) used the same steering, dive and release times as [two earlier builds](Tests/Snowcap/Ridge.json). At the six simulation rates, the largest deviation from the 30 Hz path was 0.78 m, compared with 7.53 m and 0.66 m previously. The game checks the full span of both boots before reaching the ridge.
- **Animation.** [Four matched hills](Tests/Snowcap/FourLandings.mp4) shows Lark’s arms and boots settling before she pushes up. [The walk study](Tests/Walk/Final/MatchedProfile.mp4) compares H3, AnyMove and game playback. [Finger tracking](Tests/Hands/Tracking.mp4) isolates what the hand pass contributes. These are studio replays of recorded poses.
- **Portraits.** The [cast gallery](Neighbors.jpg) uses nine 1920 × 1080 stills from the installed app. The close-up lens focuses at the tripod’s distance from each actor. The [performance checks](../Tools/check_round.py) verify that the actors blink in motion and have open eyes in the selected stills. The [gallery script](../Tools/cast.sh) checks detail near the eyes before cropping the original frames. The conversation camera in the game keeps its own focus.
- **On screen.** The map and dispatch checks include 1024 × 768, 1920 × 1080 and 5120 × 1440. The [First Light film](Tests/Snowcap/FirstLight.mp4) combines the game’s own stereo mix with frames captured on a fixed 60 Hz clock. The [share copy](Tests/Snowcap/FirstLight-Share.mp4) keeps every shot at 720p and 30 fps in 24.18 MB.

The yellow hat and the leather satchel used to turn white when Lark hovered above Snowcap. Compare the [earlier lighting](Tests/ChaletBefore.png) and [this build](Tests/ChaletAfter.png) at the same point in the flight. With the softer falloff in the air, the number of [near-white pixels](Tests/SnowLight.json) in a 95 × 139 pixel rectangle around her hat and pack fell from 964 to 0. The check counts pixels where all three channels are at least 240 out of 255.

## Frame times

The same ten segments ran at three window sizes with automatic resolution. The table shows elapsed milliseconds between offscreen frames on this M2 Ultra. It excludes the first 24 frames of each segment and the screenshot boundary. For each scene, 95% of frames took at most the time in the P95 column. These measurements exclude display latency.

| Scene | 1920 × 1080 median | P95 | 3840 × 1080 median | P95 | 5120 × 1440 median | P95 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Hover | 18.23 | 20.97 | 23.84 | 25.05 | 27.00 | 28.65 |
| Wildflowers | 18.31 | 19.67 | 23.75 | 25.18 | 27.43 | 28.67 |
| Orchard | 16.02 | 17.28 | 20.53 | 22.40 | 24.11 | 24.93 |
| Tributary | 16.81 | 19.05 | 20.70 | 23.86 | 24.31 | 27.04 |
| Headland | 15.06 | 21.81 | 18.76 | 20.11 | 22.08 | 24.59 |
| Cliff dive | 12.55 | 15.16 | 16.13 | 18.42 | 19.55 | 21.98 |
| Sea skim | 18.92 | 20.15 | 21.47 | 22.25 | 25.15 | 25.90 |
| High air | 11.63 | 12.42 | 13.94 | 14.87 | 17.37 | 19.87 |
| Saddle | 10.17 | 12.52 | 13.35 | 15.60 | 16.81 | 19.12 |
| Waterfall | 12.59 | 13.55 | 16.61 | 17.74 | 20.21 | 21.20 |

For 32∶9, launch a 3840 × 1080 window for extra headroom. V toggles native detail.

```sh
open Builds/Mac/Petalwake.app --args -windowed -ResX=3840 -ResY=1080
```

## Earlier flight film and stills

The [earlier flight film](Petalwake-Flight.mp4) follows 19 flights in the Mac game. Use the [map](Map.png) to try the same areas. Press M and then a number. H hides the instruments.

| Film | In the game | What to watch |
| --- | --- | --- |
| 0–12 s | 1 · Bellflower Meadow | Petals climb into the wake. At the farm, the seeds leave the satchel and the courier waves. |
| 12–25 s | 2 · Kingfisher Lake, 3 · Rainbow Falls, 9 · Mirror Tarn | The reflection moves with the bank angle. The wake opens behind the broom as the boots approach the water. |
| 25–40 s | 4 · Anemone Cape, 5 · Gull Point Cliffs, 6 · Sea Arch | The scarf trails the turn, the camera tips over the drop and the sound changes under the arch. |
| 40–52 s | 7 · Snowmelt Ridge | A steep descent from blue gentians to the gorge, followed by a bank along the snow line. |
| 52–64 s | 8 · Above the Clouds | A cloud bank rolls past the courier and opens onto bright peaks above the glacier. |

An earlier Mac build rendered 1,920 images at 1920 × 1080 with native detail. Seventeen shots use the player camera. Two use a separate moving camera to show the courier from the front and side. The game supplied the 48 kHz stereo mix, including *First Post*. The music continues across cuts. FFmpeg encoded the video at 30 frames per second and faded the last 0.75 s of sound. The fixed clock makes this a visual record of gameplay. See [frame times](#frame-times) for measurements of the current build.

[Six matched views](Comparison.jpg) show the starting build and a later development build. Both used the same sequence of six 1280 × 720 captures. The geography, camera, flight model and interface have changed. [Current game views](view.jpg) show the six updated positions at the default display settings.

### 4K stills

An earlier Mac build rendered [these eight views](Postcards.jpg) at 3840 × 2160. Each link opens a full-resolution PNG.

[Bellflower](4K/Bellflower.png) · [A wave at the farm](4K/TheWave.png) · [Mirror Tarn](4K/MirrorTarn.png) · [Anemone Cape](4K/Anemones.png) · [Gull Point](4K/GullPoint.png) · [The sea arch](4K/TheArch.png) · [Snowmelt](4K/Snowmelt.png) · [Above the clouds](4K/Skylight.png)

### Ultrawide stills

An earlier Mac build rendered [these six panoramas](Panoramas.jpg) at 5120 × 1440 with native detail. The camera keeps the same vertical field of view as the 4K version, revealing more of the valley on either side. Both captures used the same inputs. The recorded flight and camera positions matched in all 798 samples.

[Bellflower](Ultrawide/Bellflower.png) · [Mirror Tarn](Ultrawide/MirrorTarn.png) · [Gull Point](Ultrawide/GullPoint.png) · [Open sea](Ultrawide/OpenSea.png) · [Over the valley](Ultrawide/Valley.png) · [Above the clouds](Ultrawide/Skylight.png)

## Scope

This is a locally signed arm64 Shipping app for macOS 14 or later. It is not notarized. I tested the game offscreen on this Mac with scripted input. The results do not cover live keyboard latency, audio hardware or another Mac. The [developer handoff](../HANDOFF.md#headless-testing) explains how to repeat the tests.

The courier and residents are stylized, with animation driven by flight and wind. Branches and steep rock faces can reveal detail transitions. Reflections blend to a terrain approximation at a distance. Individual waves can touch a boot. Delivery progress lasts for the current play session.

