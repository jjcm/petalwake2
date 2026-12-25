# Petalwake

Begin the morning on Lark’s balcony with Pip, her calico cat. Pick up a packet of seeds, hop on your broom and follow the spring meadow down to Bellflower Farm. Four conversations and six deliveries take you from there to a chalet above the snowline. There is no timer.

[Open the Mac app](Builds/Mac/Petalwake.app) · [Flight practice · 41 seconds](Proof/Tests/FlightPractice.mp4) · [Controls](#controls) · [Films and stills](#films-and-stills)

## Fly on Mac

Open [Petalwake.app](Builds/Mac/Petalwake.app) on Apple Silicon with macOS 14 or later. It has the game data inside the app and runs without the Unreal editor. This build uses local ad hoc signing. Distribution signing and notarization are still open.

### Your first parcel

1. Press **P** beside Pip to give her a scratch. Wait for **High five** and press **P** again to offer a hand. Walk forward with **W** to Tilda at the balcony post. Press **E** to talk, then **E** again to take the seeds. **Esc** lets you come back later.
2. Stand by your broom and press **Space**. Pip climbs onto the cushion. Hold **Space** or tap **F** to fly down the meadow. A pass within **29 m** of the gold marker tosses the parcel to the mailbox.
3. Brake with **Q**, level out and hold **E** over open ground near Briony. Watch the approach gauge. Release **E** before the hop to cancel. At walking speed Lark can step off, run out her momentum and keep her broom close.
4. Walk up to Briony and talk to collect honey for Anja and mittens for Oren. Land again at Fir Hollow to collect mail and bread from Oren. At Saltwind Isle, Rosa has a letter for Kit on Snowcap. You can also hand over a parcel on foot within 4 m of the recipient.

**Back home**  Press **R** to return with your progress intact. Through the open doors behind the balcony, the top shelf by the fire holds a keepsake from each delivery. Pip follows you in. You can pet her by the hearth and listen to the fire with the music off (**N**).

### Controls

Hold **Space** for forward thrust. **A** and **D** turn left and right. Pull back with **S** to climb or push forward with **W** to dive. Tap for a small correction. Hold for about 1.2 seconds to reach full tilt. Release and the broom gradually levels out, with a longer glide after a steep climb or dive. **Q** brakes and cuts that glide short.

With **G** on, skim toward the treeline and watch the broom ease over the crowns. At full speed it starts climbing farther out and travels farther as it settles back toward the grass. A short tap over a roof trims the height you’ll keep on the far side. Hold **E** to start an approach for landing. [How terrain following works](Docs/Flight.md)

Approach slowly for a step, hop or running landing. Come in a little too fast and Lark tries to roll over her shoulder. She can lose her hat and call it back into her hand as she gets up. Steep dives into the ground and fast, direct hits against a cliff or building can overpower the broom’s lift. If you lose the broom, follow the marker and the little bell, walk within **2.2 m** of the broom and press **Space**. You have to retrieve it before returning home or using map shortcuts.

| Key | Action |
| --- | --- |
| W / A / S / D | Walk on foot. Hold Shift to run |
| Z / X or ← / → on foot | Turn the view |
| P | Pet Pip when she’s close. Press again when she offers a high five |
| E on foot | Talk, accept a parcel or mount beside an unattended broom |
| Space on foot | Mount, even near a villager |
| Space in flight | Fly forward |
| Q in flight | Brake and cancel cruise |
| Hold E in flight | Descend and dismount when low over suitable ground |
| A / D or ← / → in flight | Bank. Tap for a small correction or hold for a tighter turn |
| S or ↑ in flight | Tilt up |
| W, left Control or ↓ in flight | Tilt down |
| Shift | Rush forward |
| F | Toggle cruise |
| G | Toggle terrain following. A hard impact can overpower the assist |
| C | Switch between close and wide chase |
| N | Turn the music off or on. Wind, birds and delivery bells stay audible |
| V | Toggle native resolution for finer detail. Switch back to automatic for smoother motion on large displays |
| Hold Z / X | Look out to either side without steering |
| Hold right mouse button and drag | Orbit the courier and tilt the view. Release to ease back into chase |
| H | Hide or show flight information |
| Tab | Show or close the controls guide |
| R | Return to the balcony, keeping your parcels and completed deliveries |
| Return | Restart the route after all six deliveries |
| M | Pause on the flight map. Press M or Esc to resume in place |
| 1–9 on the map | Move to a scenic starting point. The broom waits in a hover and your delivery progress stays intact |
| Esc | Close a conversation or the map. Otherwise quit |

On a 32∶9 display, try a [3840 × 1080 window](Proof/Verification.md#frame-times) for fast flights. To start that way, run `open Builds/Mac/Petalwake.app --args -windowed -ResX=3840 -ResY=1080` from this folder with the game closed.

For a lighter rendering load over water, launch with `-NoReflection`. This keeps the terrain and sky reflections and omits the additional camera for nearby trees, buildings and the courier.

The original music, **First Post**, follows the broom. Listen for the harp in the meadow, the flute and strings on a climb and the struck glass over water. Press **N** to listen to the valley on its own. To start with music off, run `open Builds/Mac/Petalwake.app --args -NoScore`.

### Flights to try

Press **M** to open the [flight map](Proof/Map.png), then choose a number. You can explore between deliveries or fly straight back to the gold marker.

At a gentle pace the grass rustles and the flowers keep their heads. The two wake spirals begin at 100 km/h and reach full strength around 148 km/h. Stay low to catch the blooms. Pip lowers herself against the wind as Lark leans forward. In a bank, watch her shift her weight on the cushion, her tail curling a beat behind. The outside of the hat brim lifts and the two tips of the scarf separate.

Near [Kingfisher Lodge](Proof/Tests/Kingfisher.jpg), look for the wooden skiff. A low pass splits up the ducklings. Circle back and watch them catch up with the hen. At [Snowcap](Proof/Tests/Snowcap.jpg), land short of the chalet and walk the rest of the way. Turn around to see Pip’s four paw prints between your boot tracks.

For a quick flight like the one in the film, take **M → 4** and hold **Shift** low through the flowers. Look back at the two spirals of petals. Circle around while the stems are bare, then watch the colour return over the next few seconds. Try **M → 5** to dive off the cliffs. Press **H** for a clear view and **H** again to bring the instruments back.

| On the map | Try this |
| --- | --- |
| 1 · Bellflower Meadow | Tap F and bank low through the first wildflowers |
| 2 · Kingfisher Lake | Skim the glassy water to the lodge |
| 3 · Rainbow Falls | Hold Space into the spray and pull back with S to climb along the stream |
| 4 · Anemone Cape | Hold Shift and bank right toward the lighthouse |
| 5 · Gull Point Cliffs | Rush over the lip, then hold W for the dive |
| 6 · Sea Arch | Hold Space and fly through the opening at water level |
| 7 · Snowmelt Ridge | Ease forward over the gentians or rush down into the glacier valley |
| 8 · Above the Clouds | Follow the peaks out to sea, then descend through a cloud bank |
| 9 · Mirror Tarn | Hold Shift to skim through the narrows between the two hollows. Pull up over the far bank with S |

You can reach these same places from the meadow without using the map.

- **Bellflower.** Stay low on the starting slope. Bank across the flower beds and over the orchard on the edge of the farm. Compare the still air under the trees with a quick pass across their crowns.
- **Glacier stream.** From the starting view, turn about 30° right. Fly toward the tiered falls, then follow the stream uphill to the long drop and the high lake.
- **The sea arch.** Follow the main river downstream past the lake. Aim for the gap in the rock at the mouth of the river and skim straight out to sea. Turn around for a view of the snowy peaks framed by the arch.
- **Gull Point.** At the lighthouse, aim out to sea. Hold W over the lip and ease off early enough to level out. Hold Z or X to watch the wake spread, then pull up through the spray with S.

## Films and stills

### Flight and landing

[Fly with the new controls](Proof/Tests/FlightKeys.mp4) · [One approach, three landings](Proof/Tests/LandingAtSpeed.mp4) · [High Pass · dives and crashes](Proof/Tests/HighPass.mp4)

[Four ways to mount](Proof/Tests/TakingFlight.mp4) · [Meadow landings and hat recall](Proof/Tests/MeadowLandings.mp4) · [Four impacts in slow motion](Proof/Tests/Bracing.mp4) · [How the run changed](Proof/Tests/RunningStride.mp4)

### Around the valley

[First Light · 64 seconds of gameplay](Proof/Tests/Snowcap/FirstLight.mp4) · [Under 25 MB](Proof/Tests/Snowcap/FirstLight-Share.mp4) · [High five](Proof/Tests/HighFive.mp4) · [Pip and the butterfly](Proof/Tests/Butterfly.mp4) · [The ducklings](Proof/Tests/Ducklings.mp4)

[Balcony and first pickup](Proof/Tests/Balcony.mp4) · [A full delivery round](Proof/Tests/Snowcap/MorningRound.mp4) ([under 25 MB](Proof/Tests/Snowcap/MorningRound-Share.mp4)) · [Tumble, recovery and remount](Proof/Tests/BackAboard.mp4) · [Meet the neighbours](Proof/Neighbors.jpg)

[Six flights over trees and rooftops](Proof/Tests/TerrainAssist.mp4) · [Earlier treetop comparison](Proof/Tests/Treetops.mp4) ([under 25 MB](Proof/Tests/Treetops-Share.mp4)) · [The chase camera at four seconds](Proof/Tests/Riverside.mp4) · [Three speeds through the same forest](Proof/Tests/Treetops.png) · [The new riverbank](Proof/Tests/Riverbanks.jpg) · [Tilda’s tea table](Proof/Tests/Teatime.jpg) · [Tracks in the grass](Proof/Tests/WheelTracks.jpg) · [Walking in snow](Proof/Tests/Footprints.mp4)

### Character animation

[Kit and Anja from two angles](Proof/Tests/Snowcap/TwoViews.mp4) · [Kit’s coat and applause](Proof/Tests/Snowcap/Kit.mp4) · [Kit’s jacket](Proof/Tests/KitCoat.mp4) · [Briony’s bow](Proof/Tests/Snowcap/InFocus.mp4)

[Four matched falls](Proof/Tests/Snowcap/FourLandings.mp4) · [Hands in conversation](Proof/Tests/Hands/Gestures.mp4) · [The walk from two angles](Proof/Tests/Walk/Final/Starting.mp4) · [Finger tracking up close](Proof/Tests/Hands/Tracking.mp4)

### Gallery

[Watch the 64-second flight](Proof/Petalwake-Flight.mp4) · [Before and after](Proof/Comparison.jpg) · [4K gallery](Proof/Verification.md#4k-stills) · [Ultrawide gallery](Proof/Verification.md#ultrawide-stills) · [Build checks](Proof/Verification.md) · [Developer handoff](HANDOFF.md)

[![The courier leaves the wildflower slope above Gull Point and dives toward the sea.](Proof/4K/GullPoint.png)](Proof/Petalwake-Flight.mp4)

## Build and test

Open `Petalwake.uproject` with Unreal Engine 5.9 on Apple Silicon and press Play. The Entry map starts empty. The game builds its landscape and effects and poses the imported cast at runtime. The skeletal meshes, materials, baked landscape and texture sources are included. For the scripts, use Python 3.12 with Pillow for image checks and ImageMagick for the optional gallery.

From this directory, with Xcode and the Metal toolchain configured and Unreal installed at `/Users/Shared/Epic Games/UE_5.9`, run the following commands in sequence.

```sh
bash Tools/build.sh editor
bash Tools/build.sh shipping
codesign --verify --verbose=2 Builds/Mac/Petalwake.app
bash Tools/verify.sh
```

The last command runs the packaged game offscreen and silently. It creates a fresh results folder under `Saved/Tests`. It uses an input-driven flight from start to finish as well as a separate six-stop smoke test, simulation trials and display checks. Offscreen runs ignore desktop input and use a virtual cursor. Each check verifies that the test window stayed clear of the system mouse. The optional `-MixProof` flag records the game's own stereo mix into a WAV without playing it through the speakers.

To record **First Light** again, install FFmpeg with ffprobe and run `bash Tools/reel.sh --firstlight` for 60 fps. For the continuous flight music and aerial views at 30 fps use `bash Tools/reel.sh`. Both films use scripted inputs and camera cuts, native detail and the game’s own stereo mix. The fixed simulation rate lets the Mac take its time rendering each frame.

For a smaller copy, run `bash Tools/share_reel.sh path/to/FirstLight.mp4`. This keeps all 64 seconds and the stereo mix at 720p, 30 fps. The script writes a separate `FirstLight-Share.mp4` and checks the decoded video, sound and file size. Use `PETAL_FILM_DIR` to send a fresh recording to a separate folder.

For the detailed motion and outfit checks, use a Python environment with NumPy, Numba and SciPy. The [motion guide](Docs/Movement.md) covers rebuilding the performances. [Finger tracking](Docs/Hands.md) shows where both cameras see the hand and where Lark relies on the contact pose. [Clothing](Docs/Cloth.md) covers the solver, attribution and testing against the skinned mesh.

```sh
Saved/tools-env/bin/python Tools/Motion/bake.py --check
bash Tools/verify.sh Saved/Tests/Outfits "weave wardroberound fieldweave silk falls friends people applause vertical"
bash Tools/Motion/reel.sh
```

Only run `bash Tools/build.sh assets` if changing the generated material graphs. This step regenerates them from `Tools/materials.py` and `Tools/Shaders/`. See [HANDOFF.md](HANDOFF.md) for texture reimport, profiling and survey rebuilds.

## Sources and credits

The nine characters use original [concept art and prompts](Tools/Characters/Concepts) made with OpenAI image generation and [rigged models](Tools/Characters/Rigs) generated in Meshy. Our offline motion pipeline uses MiniMax H3 with [pi-H3](https://huggingface.co/Lakonik/pi-H3) and [AnyMove](https://github.com/patch-gg/anymove) for two-view pose tracking. The game blends those recorded movements with controls and contact targets. All source films, measurements and cue sheets are in [Tools/Motion](Tools/Motion).

The skirt, hat and scarf run a native Apple Silicon port of the [NeDO learned update](https://github.com/zhojyu/nedo) with the game’s own fabric, wind and collision code. The [attribution and Apache 2.0 license](Content/Credits/NeDO.txt) ship in the Mac app.

The 56 [woodland and household models](Docs/Understory.md) include mossy rocks, fallen logs, dry-stone walls, alpine plants and the tea set. The [source models and baked maps](Tools/Understory/Sources) can be reused offline. See the guide for the TRELLIS.2 reconstruction, material processing and placement checks.

The six parcels, field satchel, postbox, flower cart and bakery door use [Hunyuan3D v3.6](https://fal.ai/models/hunyuan-3d/v3.6/image-to-3d). The other village doors, barrels and shuttered windows use [TRELLIS.2](https://huggingface.co/microsoft/TRELLIS.2-4B) with [Nano Banana 3](https://fal.ai/models/google/nano-banana-3/edit) texture passes. The [joinery sources](Tools/Joinery) include both versions of the [cart](Proof/Tests/CartComparison.jpg) and [door](Proof/Tests/DoorComparison.jpg). Existing assets and motion clips are included for offline builds and play.

Petalwake is a fictional valley. It combines adapted Swiss relief and aerial colour with original rivers, cliffs, meadows, roads and offshore islands. The sea and the delivery sites have no geographic counterpart.

**© swisstopo** · [swissALTI3D](https://www.swisstopo.admin.ch/en/height-model-swissalti3d) and SWISSIMAGE · [Conditions of use](https://www.swisstopo.admin.ch/en/faq-free-geodata). The tile manifest is in `Tools/Scans/bernese.json`.

Surface scans and lighting panoramas from [Poly Haven under CC0](https://polyhaven.com/license) include the following.

- [Cliff Side](https://polyhaven.com/a/cliff_side), [Marble Cliff 01](https://polyhaven.com/a/marble_cliff_01), [Rock Face 03](https://polyhaven.com/a/rock_face_03), [Rocky Terrain 02](https://polyhaven.com/a/rocky_terrain_02) and [River Small Rocks](https://polyhaven.com/a/river_small_rocks)
- [Aerial Grass Rock](https://polyhaven.com/a/aerial_grass_rock), [Leafy Grass](https://polyhaven.com/a/leafy_grass), [Pine Bark](https://polyhaven.com/a/pine_bark) and [Snow 02](https://polyhaven.com/a/snow_02)
- [Wood Planks](https://polyhaven.com/a/wood_planks), [Roof Slates 02](https://polyhaven.com/a/roof_slates_02) and [Stone Wall 05](https://polyhaven.com/a/stone_wall_05)
- [Rough Wood](https://polyhaven.com/a/rough_wood), [Worn Mossy Plasterwall](https://polyhaven.com/a/worn_mossy_plasterwall), [Grassy Cobblestone](https://polyhaven.com/a/grassy_cobblestone), [Mossy Rock](https://polyhaven.com/a/mossy_rock) and [Mossy Sandstone](https://polyhaven.com/a/mossy_sandstone)
- [Weathered Brown Planks](https://polyhaven.com/a/weathered_brown_planks), [Dry Ground Rocks](https://polyhaven.com/a/dry_ground_rocks) and [Grass Path 2](https://polyhaven.com/a/grass_path_2)
- [Kloppenheim 06](https://polyhaven.com/a/kloppenheim_06) and [Kloofendal 48d Partly Cloudy Pure Sky](https://polyhaven.com/a/kloofendal_48d_partly_cloudy_puresky)

## Clone from GitHub

Install Git LFS before cloning so Git can fetch the Unreal assets and source GLBs. Use the Mac build steps in [HANDOFF.md](HANDOFF.md#rebuild). The repository includes source, project configuration, game content and asset tooling. Packaged builds, local caches, gameplay recordings in Proof and the supplied reference video stay in the original workspace.
