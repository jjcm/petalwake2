# Rebuilding terrain and sky

The Mac project includes the generated textures, survey files and cooked material sources. These steps are for changing the landscape or weather. Playing, packaging and running flight tests on Mac have no CUDA or remote dependency.

## Mountain relief

Use the project root and an environment with the dependencies in `Tools/requirements.txt`. The height and aerial colour mosaic is adapted from **© swisstopo**. [Credits and source datasets](../README.md#sources-and-credits).

```sh
python3 Tools/fetch_alps.py
python3 Tools/watershed.py
python3 Tools/foothills.py
python3 Tools/Geology/cirque.py
python3 Tools/Geology/drift.py
python3 Tools/littoral.py
python3 Tools/validate_valley.py
```

The downloads are only needed if the local survey cache is missing. The two terrain builders compile `Tools/Geology/Weather.cu` with the host C++17 compiler and use identical numerical stencils on CPU and GPU. Intermediates go under `Saved/Geology`. The inner flight surface is sampled every two metres, then decimated in the outer tiles. The second range starts at the perimeter of the first, using sixteen-metre cells. Run the builders in order because the outer range reads the inner data along and inside the join.

The chalet approach has a one-metre grid over a 512 m square. The cirque.py builder reads Spring.pwv, the spring snow depth in Crust.png and the two surface casts in Limestone.pwv. It rounds the snow over the lee edge while the exposed rock keeps its cut profile. Recreate Limestone.pwv with Tools/stonecuts.py if needed. The level cabin footing and the four outer edges are constrained to their original dimensions.

The erosion pass displaces tilted beds, cuts channels by accumulating runoff in two passes, and moves loose material downslope. A separate lighting pass measures the visible fraction of the sky above each local tangent and the obstruction of the afternoon sun. The snow pass moves unstable snow from steeper cells to gentler slopes, checks that mass is conserved, then applies spring melt. `Tools/Scans/Crust.png` carries remaining depth, supporting terrain, runoff and shelter. The flight floor follows `Spring.pwv` and the finer `Cirque.pwv` on the pass.

`Tools/Geology/drift.py` follows the local fall line over the high ground, traces the uphill source of sediment and checks upwind shelter at three distances. The red and green channels of `Drift.png` encode the small changes in surface orientation. Blue records the amount of wind scour and alpha the mineral stain. They share the survey coordinates of `Crust.png`. After running the bakes, import both maps with the other terrain inputs. To rebuild only the mountain snow material, run the following command.

```sh
PETAL_MATERIALS=Ground PETAL_REIMPORT="Crust Drift" bash Tools/build.sh assets
```

On shoulders above 723 m in the one-metre sector, `Strata.h` subdivides the edges of gently sloping terrain twice. It interpolates each new height from the surrounding 16 survey samples. The additional vertices stay between 11.3 cm below and 3.6 cm above the flight surface. Use the `aretes` study to see how this affects shadows at grazing angles. The rendered angles and local sunlight also matter for the snowline. A white area in the source photograph alone does not put snow on bare vertical walls.

To run weathering on a CUDA machine, build the single source file there with `nvcc -O3 -std=c++17 -arch=native Weather.cu -o weather`. Use the following sequence. Only the raw heightfield and the resulting data file need to move between machines. Preserve the matching SHA-256 files on the Mac. The reader checks the recorded input against the full survey.

| Step | Command | Host |
| --- | --- | --- |
| Prepare inner terrain | `PETAL_PREPARE=1 python3 Tools/watershed.py` | Mac |
| Process Inner.raw | `./weather Inner.raw Inner.dat 2` | GPU |
| Return Inner.dat under Saved/Geology | `PETAL_GEOLOGY=external python3 Tools/watershed.py` | Mac |
| Prepare outer terrain | `PETAL_PREPARE=1 python3 Tools/foothills.py` | Mac |
| Process Outer.raw | `./weather Outer.raw Outer.dat 16` | GPU |
| Return Outer.dat under Saved/Geology | `PETAL_GEOLOGY=external python3 Tools/foothills.py` | Mac |

Run Geology/cirque.py, littoral.py and validate_valley.py after completing both surfaces. Reimport the matching atlases before packaging.

```sh
PETAL_MATERIALS='Ground Tide' PETAL_REIMPORT='Relief Hydrology Shoals Crust' bash Tools/build.sh assets
```

## The sea arch

The wave-cut terraces in `Tools/Geology/coast.py` are part of the valley heightfield. A separate solid models the overhang at the river mouth. The solid, signed distances for flight and camera movement, reflection atlas and shadow on the water come from one bake. The game ships with that bake.

To change the arch, edit `Tools/Geology/arch.py`. Keep the bearing and origin in `Tools/studies.py` aligned when moving it. Run the following sequence on the Mac.

```sh
python3 Tools/Geology/arch.py
python3 Tools/littoral.py
PETAL_MATERIALS=Tide PETAL_REIMPORT=ArchStone bash Tools/build.sh assets
```

This needs the same Python environment as the terrain, including scikit-image. The extractor checks that the surface stays inside the volume, the passage remains open and vertex positions agree with the clearance field. It writes `Content/Valley/Arch.pwv`, `Tools/Scans/ArchLight.npz` and `Tools/Scans/ArchStone.png`. Keep ArchLight with the source assets. The littoral builder folds this patch into the coastal water map when terrain changes.

An optional GPU step can replace the C++ light solve. Start with `python3 Tools/Geology/arch.py --prepare`, transfer `Saved/Geology/Arch.raw` and `Tools/Geology/ArchLight.cu` to a scratch directory on the CUDA host and run these commands.

```sh
nvcc -O3 -std=c++17 -arch=native ArchLight.cu -o archlight
./archlight Arch.raw ArchLight.raw
```

Return ArchLight.raw to Saved/Geology and run `python3 Tools/Geology/arch.py --resolve Saved/Geology/ArchLight.raw`. Then run the littoral and material steps above. After packaging, use both `archlab` and `passage` in Tools/verify.sh. The independent clearance check reads the local Arch.pwv, so keep it matched to the package under test.

## Prelit cloud fields

The sun is at elevation 24° and azimuth −53.4°. The local banks drift through the playable airspace. Two separate distant rings turn past one another with altitude and are reflected by the water. The included prelit fields were made with the following commands in a scratch directory containing the CUDA sources and headers from `Tools/Atmosphere`.

```sh
nvcc -O3 -std=c++17 --use_fast_math -arch=native Cloudscape.cu -o cloudscape
nvcc -O3 -std=c++17 --use_fast_math -arch=native Summit.cu -o summit
./cloudscape Horizon.raw 8192 2048 8
./summit Summit.raw
```

The production horizon solver estimates up to 14.7 GiB of available device memory is needed at these settings. Use `./cloudscape Test.raw 2048 512 2` for quick iterations. To use the production results on the Mac, put the two raw files in Saved/Atmosphere and run the following from the project root.

```sh
python3 Tools/Atmosphere/prepare.py Saved/Atmosphere/Horizon.raw
python3 Tools/Atmosphere/resolve.py Saved/Atmosphere/Summit.raw
python3 Tools/Atmosphere/shadows.py
python3 Tools/Atmosphere/penumbra.py
bash Tools/build.sh editor
PETAL_MATERIALS='Firmament Tide Cumulus Daylight Airlight' PETAL_REIMPORT='Horizon Summit Eddy CloudShadow Penumbra' bash Tools/build.sh assets
```

The horizon packer checks the longitude join and top and bottom boundaries. The volume packer creates both the visual atlas and lower-resolution `Content/Valley/Skywater.pwv` density samples for wind, moisture and the broom wake. To place or reshape the existing banks, edit `Tools/Atmosphere/clouds.csv` then run `shadows.py`. It rebuilds the C++ layout and projects each density field into the same four altitude bands for the light function and water. Rebuild the C++ and refresh CloudShadow in Tide and Daylight after moving a bank.

The two distant cloud layers use a projection of the sun through the same cylinders as the sky shader. Regenerate `Penumbra.png` after changing `Horizon.png`, either radius, the elevation mapping or the sun direction. The map stores three degrees of softness. The sky, ground, water and air use one moving offset. The air pass traces the visible segment of each forward ray against the terrain and cloud maps. Launch with `-NoAirlight` to compare with the height fog alone.

## Wind waves and underwater light

`Tools/Sea` builds the animated part of the short sea. The spectrum has two wind directions and resolves 2,048 samples on each side of a 28 m square. Gravity and surface tension set the speeds. Rounding each frequency to a whole number of cycles in eight seconds closes the loop. The GPU solver computes horizontal displacement, slope, compression and the refraction of sunlight through each moving surface patch. The light field assumes a representative depth of 1.47 m.

The packed texture has 128 time slices. Each slice has an eight-pixel wrapped border to protect its neighbours when filtering. The two slope components occupy red and green. Blue records the concentration of light on the bed and alpha records crest compression. The game combines these with travelling ripples and long swells. The moving wake and its impact rings are generated separately at play time.

To bake on a Mac with NumPy and Pillow, use the following command. For previews, add `--size 512` to reduce the number of spectral modes. The atlas dimensions stay the same.

```sh
python3 Tools/Sea/resolve.py Tools/Scans/CrossSea.png
```

The faster path uses NumPy and NVIDIA cuFFT. Copy only `spectrum.py` and `Swell.cu` to a scratch directory on the build GPU and run these commands there.

```sh
python3 spectrum.py sea-spec.raw
nvcc -O3 -std=c++17 -arch=native Swell.cu -lcufft -o swell
./swell 2048 sea-spec.raw CrossSea.raw
```

Bring the raw atlas back to `Saved/Sea/CrossSea.raw` on the Mac. The optional check recomputes frame 59 with independent NumPy transforms. The packer also checks both spatial joins and the loop between frames 127 and 0.

```sh
python3 Tools/Sea/resolve.py Tools/Scans/CrossSea.png --gpu Saved/Sea/CrossSea.raw --check
```

After either bake, reimport the texture with `PETAL_MATERIALS=Tide PETAL_REIMPORT=CrossSea bash Tools/build.sh assets`. The compiled Mac game uses Metal alone.

After changing generated assets, follow [the package and test guide](../HANDOFF.md#headless-testing). In particular check both Metal paths, the six-stop route, the cameras at the saddle and the four cloud crossings with the clear-air control.

## The courier's fabrics

The four surface profiles in `Tools/Tailor/Spindle.cu` model twill, brushed felt, leather and hair. The program samples each pattern on a periodic grid. `finish.py` converts relief in millimetres to slopes, adds dye and roughness, and tests the wrapped borders. Rebuild on the Mac from the project root with these commands.

```sh
c++ -O3 -std=c++17 -pthread -x c++ Tools/Tailor/Spindle.cu -o Saved/spindle
Saved/spindle Saved/spindle.raw 960 6
Saved/tools-env/bin/python Tools/Tailor/finish.py Saved/spindle.raw Tools/Scans/Spindle.png
PETAL_MATERIALS='Tailor Drape Millinery Thatch' PETAL_REIMPORT=Spindle bash Tools/build.sh assets
```

The same program can be built offline with `nvcc -std=c++17 -O3 -arch=native Spindle.cu -o spindle`. Run with identical arguments on both hosts and pass `--compare first.raw second.raw` to the packing step for a numerical check. The texture is included in the project. Playing or packaging the game requires no remote connection.

## Dust and spray

The shipped `Spindrift.png` is sufficient to build the game on a Mac. The optional offline bake uses CUDA and cuFFT. Run the following two commands on the GPU machine in a scratch directory with `Tools/Atmosphere/Spindrift.cu`. Use the architecture appropriate for the bake machine.

```sh
nvcc -O3 -std=c++17 -arch=sm_120 Spindrift.cu -lcufft -o spindrift
./spindrift Powder.raw
```

The solver projects an impulse into a divergence-free wind field on a periodic grid of 192³ cells. It moves the density with a limited MacCormack scheme. Two perpendicular integrations record the amount of light absorbed and the direct light scattered towards each camera. The simulation runs twice per texture frame. It produces 64 frames in one 9 MiB file.

Copy `Powder.raw` back to `Saved/Atmosphere` on the Mac and run these commands at the project root.

```sh
Saved/tools-env/bin/python Tools/Atmosphere/spindrift.py Saved/Atmosphere/Powder.raw
PETAL_MATERIALS=Pollen PETAL_REIMPORT=Spindrift bash Tools/build.sh assets
```

The packer tests the frame boundaries and opacity before writing a linear texture. Red and green encode the first view, blue and inverted alpha the second. Inverting the last channel protects the first view against PNG importers that replace the colour of fully transparent texels. `Source/Petalwake/Spindrift.cpp` advects each small plume with the valley wind after the broom passes. The shader blends adjacent frames as the plume rolls out. Thin streamers in the high air use the same data, attached to spatial cells drifting with the local cloud bank. The Pollen graph receives the sightline to the courier in metres. That lets the camera see through the densest part of a wide trail. `longarm` compares the actual pictures with and without this layer.

## Breakers around the islands

The game and the Mac build use the included `Content/Valley/Surf.pwv`. Rebuild it after changing the shore, islands or sea arch. Prepare `Spring.pwv` and `Littoral.pwv` first, including the lighting and mask for the two stone piers. The dry mask must leave the passage through the arch open.

```sh
Saved/tools-env/bin/python Tools/Sea/breakers.py
```

This writes the 0.5 m water depths to `Saved/Sea/Depth.raw`. Copy the file and `Tools/Sea/Breakers.cu` to the same working directory on a CUDA machine. Select its GPU architecture when compiling.

```sh
nvcc -O3 -std=c++17 -arch=sm_120 Breakers.cu -o breakers
./breakers Depth.raw Surf.raw
```

Two oblique wave trains enter the coast from offshore. Each uses its own depth-dependent phase velocity and an absorbing rim. The solver records the last eight periods of each wave as two coefficients per cell. They describe a linear response to the incident waves, including their reflections, refraction and interference. Foam and collision spray are artistic approximations.

Copy the result back to `Saved/Sea/Surf.raw` on the Mac. From the project root, pack the new coefficients and check the incident directions and wavelengths.

```sh
Saved/tools-env/bin/python Tools/Sea/breakers.py --resolve Saved/Sea/Surf.raw
```

The result is an 8 MiB atlas with a one-metre pitch. The game loads it directly. Package again to embed a changed atlas. Rebuild the Tide material only when changing shader code or inputs. The material and the spray share a clock that pauses while the player reads the map. To test a new package, run `bash Tools/verify.sh Saved/Tests/Coast "breakers mirrors watercost"` with a fresh output folder.

## Foam between the waves

`Tools/Sea/Whitewater.cu` follows floating tracers in a periodic 8 m patch. The current includes both rotating and converging motion at seven scales. The 11,059,200 tracers have staggered lifetimes. After a warm-up, the solver integrates the density and the fraction of newly arrived bubbles. It repeats the first frame at the end and checks for a closed loop.

```sh
nvcc -O3 -std=c++17 -arch=sm_120 Whitewater.cu -o whitewater
./whitewater Bubbles.raw
```

Copy the result to `Saved/Sea/Bubbles.raw`. These commands check the mass budget of both populations and import a linear texture. The near shore and the broom's wake share this asset.

```sh
Saved/tools-env/bin/python Tools/Sea/whitewater.py Saved/Sea/Bubbles.raw
PETAL_MATERIALS=Tide PETAL_REIMPORT=Bubbles bash Tools/build.sh assets
```

## First Post

The original score lasts 72 bars in 6/8. The harp, strings and flute, and glass each have a stereo pair. The score uses a sum of damped string modes, harmonics, breath and filtered noise. A circular convolution carries the end of the hall reverberation back under the first bar. All synthesis uses the fixed seed in `Tools/Music/air.py` and the NumPy and SciPy versions in `Tools/requirements.txt`.

```sh
mkdir -p Saved/Score
python3 Tools/Music/air.py --preview Saved/Score/FirstPost.wav
```

The command writes both a reference mix and `Content/Valley/Letter.pwv`. The latter ships as data with the other valley files. The 16-byte header consists of `PW01`, sample rate, stereo frame count and part count. Each frame contains six little-endian signed 16-bit samples in part order, left then right. Each header integer is unsigned little-endian 32-bit. Music.cpp interpolates from 24 to 48 kHz, smooths speed, altitude and water gains, and advances one cursor across all parts. Sound.cpp mixes environmental audio, attenuates music during the delivery tones and lowers the whole bed during a map pause. For a multi-shot capture only recorded samples advance the score. No audio device or external service is required to synthesize or check it.
