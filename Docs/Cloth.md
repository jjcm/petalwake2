# Clothing in Petalwake

The [Neural Deformable Optimizer paper and video](https://ankachan.github.io/Projects/NeDO/) describe a learned step for a physics solver. Petalwake uses the published [NeDO model and inference code](https://github.com/zhojyu/nedo/tree/50b39c715a5ccbe2599a58eaea6a425e58de780c). The authors tested their standalone example with CUDA on Linux. The packaged Mac game evaluates the same pretrained network locally in C++ with Apple Accelerate. It needs no Python, NVIDIA hardware, network connection or background service.

## Which features run in the game

Each iteration starts with a gradient of a garment's incremental energy. The network reads that gradient, the preceding gradient and the preceding displacement, normalizes by the free nodes and exchanges features over the actual material edges. It predicts a three-axis step and scale. Petalwake limits the proposed motion, enforces seams and contact, and returns the accepted change to that garment's history. The three surfaces have separate state and share one read-only block of weights.

| Surface | Graph | Constraint and rendering work |
| --- | --- | --- |
| Silk | 96 nodes across two connected strips that share a collar knot | Different warp, weft and diagonal stiffnesses. Segment contact between the tails and non-adjacent parts of each tail, with the changing shape of the shoulder, sleeve, head, bag, legs and skirt. Cubic interpolation, forked tips and gold edging. |
| Felt | 48 nodes in two components | The base of the crown and inner brim are pinned. Head rotation, acceleration, gusts and bank affect the rest. Circular modes carry the flex of the edge through the upper and lower fabric and its stitching. The tip can bend independently. |
| Riding skirt | 105 nodes over a 41 by 9 mesh | The network resolves large folds and bias tension. The finer mesh preserves individual gathers, deals with the legs and saddle and drives an 81 by 23 shaded surface. Daisies and the double border follow that same surface. |

The skirt contacts the lighter silk in one direction. The scarf is too light to drag the skirt with it. A small set of support planes is fitted to the rendered skirt including its trim. Both cloth components and the hat supply previous-frame displacement for motion vectors. A fresh take or a warp resets history.

The shipped model is `Content/Valley/Thread.pwv`. Its 113,574 parameters are little-endian float32. The loader checks the tag, width, byte count and CRC before first use. The archive carries [the source revision, weight fingerprint and license](../Content/Credits/NeDO.txt). The original checkpoint is unchanged. The inference path lives in `Source/Petalwake/NeDO`. The surrounding energy functions, placement, wind model, collision approximations and integration are specific to Petalwake. NVIDIA Warp, the training loop and the research code's full contact system are outside this port.

## Reproducing the math check

Normal game builds use the checked-in binary. To regenerate it or repeat the independent comparison, start at the project root on an Apple Silicon Mac with Xcode installed. The reference test also needs Python 3.12, NumPy and CPU PyTorch.

```sh
root=Saved/Review/Cloth
mkdir -p "$root"
git clone https://github.com/zhojyu/nedo.git "$root/nedo"
git -C "$root/nedo" checkout --detach 50b39c715a5ccbe2599a58eaea6a425e58de780c
python3.12 -m venv "$root/.venv"
"$root/.venv/bin/python" -m pip install torch numpy
bash Tools/Cloth/check.sh
```

Use `"$root/.venv/bin/python" Tools/Cloth/convert.py` to regenerate the asset and attribution. It verifies the upstream revision, source files and SHA-256 and loads tensors in weights-only mode. The test-only command keeps project content untouched. The comparison uses the authors' PyTorch forward pass and the same C++ file that Unreal compiles. It exercises the three graph layouts, attachment masks, random gradients, update histories, a zero-gradient case and multiple scales. Agreement on these model outputs does not imply identical physics trajectories across solvers.

## Diagnostics

* `-SewReport` with a proof folder writes `silk.csv`, `millinery.csv` and `pleats.csv`. Timings include integration and constraint work. Compare runs at equal rates on the same hardware.
* `-SilkProbe` records both interpolated scarf surfaces in metres. `-WeaveProbe` also records the skirt's shaded surface and the unforced cut and collision frame. Use these flags only on short proof runs. Raw vertices are retained until exit.
* `-SimOnly -WeaveProbe` exercises the live pose and cloth without drawing the environment or recording audio. Ordinary simulation sweeps skip costume work.
* `-StringScarf` selects the lighter numerical fallback for all garments. `-PlainHem` isolates the fine-grid skirt for comparison. Neither is needed during play.

* `-FitProbe` records the moving skin transforms, leather panels, hat cut and deformation coefficients. `-CastProbe` adds the kitten and the basis of the moving broom. These probes are off during ordinary play.

The live solver uses fitted contact shapes. Independent offline checks reconstruct the shaded surfaces in the same local frame. They test sampled poses. Sub-frame contacts, a different combination of controls, GPU weight packing or trim beyond the tested geometry could still produce a brief overlap.

For the residents, `-SleeveProbe` records the fitted transforms used by the speaking and greeting system. With an editor build, `-FittingRoom` can run all 29 rehearsals without travelling to each house. `-FriendProbe` includes the courier and Pip in a shared frame so that contact can be measured on the fur and glove.

## Running the wardrobe checks

After packaging, run from the project root with NumPy and Numba available. The game is silent, rendered offscreen and does not take keyboard focus.

```sh
PETAL_CLOTH_PYTHON="$PWD/Saved/tools-env/bin/python" bash Tools/verify.sh Saved/Tests/Garments "weave wardroberound fieldweave silk falls friends people grasp"
```

Choose a new output directory. The `weave` test replays the same control changes at 30, 60 and 120 Hz. It checks conversation, walking, boarding, braking, bank reversals, level flight, a fast tumble, getting up, finding the broom and mounting again. The `wardroberound` test follows four pickups, six waves and all six deliveries with normal controls. It also tries 39 shorter sequences including a high-pitch wave, interrupted petting and landing at different speeds. It checks that switching between the chase and two side cameras preserves the rider’s path and heading. The `silk` test captures additional images and measures hand contact and skirt lift. `Tools/Cloth/audit.py` checks for non-finite values, missing histories, excessive extension or contact, a rigid brim or skirt, and crossings of the triangulated panels in every sample. The measurements remain in `tailoring.json` inside each run. The CPU timings exclude rendering and skinning.

In a bend, the knot slides along the shoulder to avoid the hair. The facing is reinforced for the first few centimetres. The two notched ends have extra coverage for their corners. The front bindings of the skirt resist twisting more than the trailing edge. A rolled or prone rider gathers cloth over the hips so the open panels can slide over a bent knee. These details matter most under braking and when recovering from a tumble.

## When Lark falls

The hand needs space to slide past the scarf during the roll. Keeping that same allowance at rest left the palm hanging above the hill. In [GroundPose.cpp](../Source/Petalwake/GroundPose.cpp), the moving support leaves 52 mm for a fold. As weight transfers and the body goes still, the allowance shrinks towards 4 mm, with up to 19 mm extra where a fold remains. These are distances in a contact model. The [settling test](../Tools/Motion/settling.py) separately measures the visible arm and boot surfaces over the recorded hillside.

During a tumble the scarf, satchel and broom can each get between Lark and the ground.

* When Lark throws an arm forward or across her chest, [Ribbons.cpp](../Source/Petalwake/Ribbons.cpp) widens the contact surface over the moving shoulder blade. The loose tip rides up the jacket as she rolls onto her side.
* If the forked end folds back through itself, [Silk.cpp](../Source/Petalwake/Silk.cpp) checks the triangles on the shaded surface. A stubborn fold at the tip can survive smoothing along the ribbon because both corners are held. The solver then opens the last three rows across their width, preserving the depth of the notch. The [scarf test](../Tools/Cloth/inspect_silk.py) checks the same triangle diagonals as the game.
* A ribbon can reach the other tail when it slips out from under a cuff. During a fall [Ride.cpp](../Source/Petalwake/Ride.cpp) checks the two tails after adjusting the buckles and sleeves. Where they overlap, the solver separates them and relaxes the creases in each ribbon. It stops as soon as the tails are apart or after three rounds. The [high-rate replays](../Tools/Motion/fast_impact.py) track crossings within each piece and between pieces separately. If a fold stays trapped against the knot, the solver carries the last clear stitches with the collar for one frame. The effect fades along the tail. It checks the triangles again before accepting that shape.
* When the opposite edges of neighbouring scarf sections close to within 18 mm, [Silk.cpp](../Source/Petalwake/Silk.cpp) can open a pinched twist about the local tangent. This addresses one crossing found in a 34,561-frame field test. The rest of the tail retains its motion.
* If a thread stays tight after drawing slack from its neighbours, the solver searches for a short slide around the cuff, brim or buckle. Each candidate must clear the obstacle and lower the strain across the connected threads. During a roll, if a thread still stretches past 150% of its rest length, the solver can retry that frame with shorter steps. It restores the starting velocities, knot and NeDO history and keeps the result with the lower peak strain. The final mesh checks the middle of each stitch near the lower satchel strap. It lifts the binding and adjacent stitches together if the two ends fall on opposite sides of the leather.
* The saddle can rise as the brush meets the hillside. [Boarding.cpp](../Source/Petalwake/Boarding.cpp) and [GroundPose.cpp](../Source/Petalwake/GroundPose.cpp) share the path of the departing broom. The near foot tucks up as the saddle rises above that path and relaxes after the rear edge passes.
* After a twist, an edge of the scarf may briefly run backwards over the stitches next to it. The trim shares the width and direction of five nearby rows only at a tight fold. The two points at the end keep their V-shaped cut. A second check tests the middle of the long stitches against the turned edge of the skirt, since the ends can both clear a corner while the diagonal crosses it.
* When Lark bends forward to brush off her skirt, the waistband can travel away from its neutral position. [Ride.cpp](../Source/Petalwake/Ride.cpp) places a guard on the moving belt. It eases in over 95–159 mm of displacement and spreads the correction across the neighbouring rows of silk.

`fieldweave` drives 144 approaches. In the treetop flight tests, 32 of them led to tumbles. `falls` replays 14 hillside falls at three rates, including the 13,441-frame 120 Hz sequence where the waistband issue first showed up. The `fit` test includes the return of the hat and the point where the two sleeves leave the ground. `grasp` checks finger contact with the broom on both sides of the handoff.

The `sidefalls` test covers twelve [steep banks](Movement.md#on-a-steep-bank), where one hand can be trapped between the lower satchel strap and the ground. The strap responds to the elbow and forearm. [Ride.cpp](../Source/Petalwake/Ride.cpp) checks the long edges of the ribbon as well as individual stitches. When the brim or a cuff pins a ribbon against the turf, the ribbon gives up some of its usual air gap. The ground check uses a sampled height field. A small part of the skirt can still settle into the turf.

For extra coverage, run `bash Tools/verify.sh Saved/Tests/Folds folds` in a fresh folder. At each of 30, 60 and 120 Hz, `silkpin` and `slopefit` replay 16 falls, including three approaches repeated at different wind phases. The [report](../Proof/Tests/Snowcap/Folds.json) includes the peak thread extension, the measured contact depth, visible crossings, support gaps and the executable hash. [The check](../Tools/Cloth/folds.py) uses the same 52% extension and 1 mm contact limits as the full drape test.

## What counts as a crossing

| Check | Comparison | Evidence |
| --- | --- | --- |
| [audit.py](../Tools/Cloth/audit.py) | Triangle pairs within and between the two scarf tails and the skirt, including the cubic interpolation, actual diagonal splits and notches | `tailoring.json` |
| [body.py](../Tools/Cloth/body.py) and [fit.py](../Tools/Cloth/fit.py) | Both tails, the skirt, satchel straps and flexed hat against a CPU reconstruction of Lark’s 47,181 vertices and 68,500 triangles from 71 joints | `outfit.json` |
| [brim.py](../Tools/Cloth/brim.py) | The closest distance between vertices of the right glove and the moving brim during the catch and lift | `brim.json` |
| [accessories.py](../Tools/Cloth/accessories.py) | The skirt and each tail against the 21,076 triangles of the moving hat and 704 leather triangles | `accessories.json` |
| [contact.py](../Tools/Motion/contact.py) | The same moving cloth against eight fitted volumes for Pip. Checks the cushion, shaft and straw separately | `passenger.json` |
| [sleeves.py](../Tools/Cloth/sleeves.py) | Hands of each neighbour against their own skin, clothes and opposite hand, excluding the wrist seam | `sleeves.json` |
| [partners.py](../Tools/Cloth/partners.py) | The two moving skins during the high five, including ears, palm and paw | `partners.json` |

[Felt.cpp](../Source/Petalwake/Felt.cpp) uses 242 points from Lark’s glove to support the returning hat. The highest contact changes as she cups her hand, turns her wrist, and lowers the brim over her curls. Once the band is in place her wrist follows the felt until her fingers slide free. The separate measurement checks all 1,772 vertices of that hand against 4,819 on the outer brim between 604 and 1,266 ms into the return. The closest pair gives an upper bound on the surface gap. The body check still rejects glove intersections.

Two seams intentionally overlap. The first two rows of the skirt tuck under the coat at the hips. The roots of the hair sit inside the hat lining. The body test separates those joins from exposed contacts and checks that both joins actually exist. Trim such as the satchel buckles, sleeve piping, individual threads and daisies is outside the main panel tests. The hat check reconstructs the moving surface from the same coefficients as the vertex shader. It includes the plume and stitching.

[Harness.h](../Source/Petalwake/Harness.h) attaches the satchel to the shoulders at a set of barycentric points on the actual jacket. [harness.py](../Tools/Cloth/harness.py) generates the table in `SatchelFit.inl`. A skin change requires rebuilding both the test bind file and these attachment points. First prepare and import the new FBX, then run the following from the project root.

```sh
blender -b --factory-startup --python-exit-code 1 -P Tools/Cloth/bind.py -- Lark
cp Saved/Review/Atelier/LarkBind.npz Tools/Cloth/LarkBind.npz
Saved/tools-env/bin/python Tools/Cloth/harness.py
Saved/tools-env/bin/python Tools/Cloth/palm.py
```

Review the new seam and joint names before accepting a topology change. `Tools/Cloth/fit.py` deliberately fails on a different hat cut or garment subdivision so an old exemption cannot cover an unrelated piece of cloth.
