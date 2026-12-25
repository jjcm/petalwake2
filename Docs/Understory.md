# Ground and water in Petalwake

A log changes what can grow underneath it. A loose stone has a different line of contact with dry soil, a drift of snow and a moving river. Those boundaries are the most useful places to look when judging a new piece in the game.

## A short tour

| Stop | What to look for |
| --- | --- |
| [Bellflower Farm](../Proof/Tests/Bellflower.jpg) | Look along the back fence for a windfall, fungus on old wood and fern fronds on the shaded side. |
| [Kingfisher Lodge](../Proof/Tests/Kingfisher.jpg) | The boards dip at the worn centre of the steps. Iron pins and grain follow the edges. The two mooring ropes slacken independently as the skiff turns. Fly low beside it to see [the brood scatter and regroup](../Proof/Tests/Ducklings.mp4). |
| [Fir Hollow](../Proof/Tests/FirHollow.jpg) | Saw cuts, split billets and old bark sit at different heights. A stump shelters a patch of mushrooms. |
| [Gull Point](../Proof/Tests/GullPoint.jpg) | Follow the stone wall up the hill. The courses adjust to the incline, with small stones and plants at the foot of the wall. |
| [Saltwind Isle](../Proof/Tests/SaltwindYard.jpg) | Follow [the wheel marks](../Proof/Tests/WheelTracks.jpg) into the yard. Check that grass comes up near the hub and leaves the track itself clear. |
| [Snowcap Lodge](../Proof/Tests/Snowcap.jpg) | The sledge runner grooves turn out towards the gate. Walk near the rose hips, stop and look behind for [two different sets of prints](../Proof/Tests/Footprints.mp4). |
| [Home](../Proof/Tests/Teatime.jpg) | The steam, saucer, spoon and trivet belong to Tilda’s counter. Pip’s basket sits on the bench beside a ball of yarn. |

## How the pieces fit

The [field book](../Tools/Understory/fieldbook.py) sets dimensions in metres for 56 selected meshes. There are 43 landscape pieces, six at the pier, two swimming birds, two pieces of winter equipment and three things in the cottage. The last thirteen have individual placements or motion. The landscape census counts the first 43.

We made isolated [concepts](../Tools/Understory/Concepts) for each subject and reconstructed them with TRELLIS.2 on Sabin. Each concept has an accompanying text prompt. The accepted [meshes](../Tools/Understory/Sources/Bake) include their seeds, sampling options and original face counts. The [relief bake](../Tools/Understory/relief.py) projects the dense surface onto the lighter mesh before export. Each selected piece has a 4096-pixel relief and visibility bake with 128 rays. The original dense geometry stays out of the app. Unreal imports paint, surface data, relief and light maps with per-object resolution caps. The [importer](../Tools/Understory/import_floor.py) sets five mesh detail levels and dithered transitions.

[Blender preparation](../Tools/Understory/prepare_floor.py) measures vertical sections through the actual mesh. [Woodland.cpp](../Source/Petalwake/Woodland.cpp) seats these on uneven terrain and rejects poor fits. A fallen trunk can bridge a dent in the ground if it has support near both ends. A rose can sit on a thin stem even where the sampling grid only caught its leaves. Meadow suppression follows the supports. It leaves room for grass beneath raised roots. The yard landmarks have hand-set coordinates in the axes of each house. Scattering farther afield uses separate random streams so an edit to one population leaves others alone.

At [the river](../Proof/Tests/Riverbanks.jpg), twelve types of stone and driftwood have additional low-detail geometry in [Streams.pwv](../Content/Valley/Streams.pwv). [Waterline.cpp](../Source/Petalwake/Waterline.cpp) intersects their triangles with the mean water level at load time, including loose pebbles. It allocates texture pages only along a measured boundary, with a shared row of samples across page edges. The shader follows the wave above that line. The resulting foam and wet marks approximate contact. There is no fluid simulation around individual stones. [Harbor.cpp](../Source/Petalwake/Harbor.cpp) handles the boardwalk, skiff and lines. [Paddling.cpp](../Source/Petalwake/Paddling.cpp) drives a hen and four ducklings. They use moving materials for the head and body, with separate wakes on the water.

[Tracks.cpp](../Source/Petalwake/Tracks.cpp) looks up the same triangles used to draw the chalet garden. Lark stamps a heel, welt and tread during weight transfer. Pip stamps the pad and toes on paw contact. The 32 m square is sampled every 7.8 mm and updated in small patches. The runner furrows have broad relief in [Snow.cpp](../Source/Petalwake/Snow.cpp). The finer prints change the rendered surface. They stay local to the chalet and last for the session.

## Rebuilds

The Mac app runs from cooked content. A normal build needs neither Sabin nor Blender. Check that the archived sources and measurements agree with the game from the project root.

```sh
python3 Tools/Understory/sources.py
```

This checks 448 files for the accepted 56 pieces. It compares the glTF triangle counts, seed, map sizes, survey dimensions and SHA-256 checksums. Two earlier duckling ideas remain in the concept folder for comparison. They are outside this selection.

For an art change, start with a copy of [Sources](../Tools/Understory/Sources). The Blender script reads it directly unless `PETAL_GROVE_SOURCE` points to a different directory containing `Bake` and `Dense`. To reconstruct a new mesh on Sabin, stage [carve.sh](../Tools/Understory/carve.sh) beside the Concepts folder and [sculpt.py](../Tools/Joinery/sculpt.py). Keep the dense surface with `--master` for the relief bake. Use the original seed options and concept file name. Each accepted GLB and each pair of maps live together with their own metadata in the two source directories.

For a single re-export, set the Blender executable and run the following on the Mac.

```sh
blender="/Applications/Blender.app/Contents/MacOS/Blender"
"$blender" -b --factory-startup --python Tools/Understory/prepare_floor.py -- Gneiss
PETAL_GROVE=Gneiss bash Tools/build.sh wilds
```

The import cache lives in `Saved/Review/Understory/Import`. The importer reuses existing content by default. Set `PETAL_REIMPORT_MESHES` with the names of the assets that actually changed. See [import_props.py](../Tools/Joinery/import_props.py) for the selection logic. With all accepted pieces exported, regenerate the pin tables with `python3 Tools/Understory/profiles.py`. For a waterline piece, also run the Blender command with `Tools/Understory/shoreline.py` to rebuild the auxiliary stream mesh. Copy the new surveys into `Sources/Survey` and run `sources.py --record` after accepting changes. Recook the project together with the new binary.

## Verification

```sh
out="Saved/Tests/Field-$(date +%Y%m%d-%H%M%S)"
bash Tools/verify.sh "$out" "forest flurry"
```

These checks measure mesh counts, ground contact, unobstructed approaches, map availability and river atlas seams. They test the ducklings during a low pass and sample snow, walking and grooming at 30, 60 and 120 Hz. Use [compare.py](../Tools/Understory/compare.py) to make a before and after board from matching offscreen cameras. It rejects differences between the two shot lists.
