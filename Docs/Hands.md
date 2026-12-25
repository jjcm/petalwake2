# Tracking fingers in Petalwake

[Five residents up close](../Proof/Tests/Hands/Gestures.mp4) · [Two cameras on the source](../Proof/Tests/Hands/TwoViews.mp4) · [Lark’s walk](../Proof/Tests/Hands/LarkWalk.mp4) · [Tracking on and off](../Proof/Tests/Hands/Tracking.mp4)

In the first film, the camera on the right follows the hand. Both views show the same instant of the same pose. The grey stage uses the joint transforms recorded from the game. It isolates the gloves from the skirt, scenery and gameplay camera.

## What the cameras can tell us

This is an offline extension to Petalwake's [AnyMove](https://github.com/patch-gg/anymove) pipeline. The original whole-body detector supplies wrists and hand direction. The body solve is independent of the finger estimate. We use the landmark network in the [MediaPipe Hand Landmarker](https://ai.google.dev/edge/mediapipe/solutions/vision/hand_landmarker) task archive on oriented crops from the front and side of the same H3 movie. There is no hand model, video input or inference in the Mac game.

The source movie is 1024 × 576 for both full-body views together. A finger can be only a few pixels across. One view can hide a whole hand. A generated film can also disagree with itself about which fingers are visible. These measurements can inform a curl or thumb opening. They cannot establish an exact joint angle or reliable individual fingertip contact.

| Source gesture | Left frames with support | Right frames with support | Frames of film | Median flow error in pixels |
| --- | ---: | ---: | ---: | ---: |
| Lark walking | 8 | 14 | 124 | 1.12 |
| Rosa offering the letter | 0 | 70 | 124 | 0.33 |
| Lark offering a high five | 0 | 85 | 124 | 0.31 |
| Lark waving at the counter | 0 | 73 | 124 | 0.36 |
| Lark brushing off her skirt | 24 | 18 | 124 | 0.44 |
| Kit sheltering from the cold | 6 | 48 | 124 | 0.30 |
| Kit clapping at Snowcap | 0 | 14 | 124 | 0.50 |
| Anja telling her story | 9 | 45 | 124 | 0.48 |
| Tilda talking to Lark | 5 | 81 | 124 | 0.51 |
| Tilda counting | 39 | 32 | 124 | 0.57 |
| Lark pushing up with both hands | 30 | 79 | 124 | 0.47 |
| Lark rising from one knee | 12 | 46 | 124 | 1.17 |

Support includes short tracks propagated from a confirmed observation. The last column measures agreement on held-out image landmarks across nearby frames. It does not measure accuracy against a recorded hand. The processed tracks can affect nearby frames as their influence fades. [Clips.json](../Tools/Motion/Clips.json) records support, model, source and pose hashes for each accepted take. There are 55 gestures with independent finger tracks. Twelve of the fourteen new running, landing and recovery takes include hand tracks. The camera lost too much of the hand in Collect and Softstep, so those two use the fitted finger poses. On frames where a hand is hidden we ease the weights toward the character’s working pose. A folded arm, parcel, high five or broom can also require a specific finger shape. A speaker can borrow a recorded greeting.

## From video to glove

1. [digits.py](../Tools/Motion/digits.py) projects the wrist and the middle finger of the body solve into the known cameras. It uses the original left and right colour tags to identify the hand and align a crop. In a five-film test, the regular palm detector did not register a single hand simultaneously in front and profile. The guided crop avoids that extra detection step.
2. [handflow.py](../Tools/Motion/handflow.py) compares independent original and horizontally flipped readings in the original image coordinates. It can follow a landmark up to four frames either way. Colour identity, agreement on the return trip and the other view limit propagation.
3. [finger_bake.py](../Tools/Motion/finger_bake.py) takes lateral position from the front, depth from the side and height from both images. It ignores both estimates of monocular depth. It checks hand proportions and cross-view registration, then fits the curl and fan in the palm frame. The last two finger joints bend together. Each channel stores confidence and two values multiplied by confidence.
4. [bake.py](../Tools/Motion/bake.py) validates the solve hash, dimensions and angle ranges, then packs the channels with the body motion. Missing data fades into the animated pose. A measurement can contribute at most 78% of its channel. A grip, a supported parcel, a pointing gesture or a hand bracing against a fall takes priority.
5. [finger_fit.py](../Tools/Characters/finger_fit.py) gives the three older mitten rigs individual joints and weights. [Ensemble.cpp](../Source/Petalwake/Ensemble.cpp) applies finger rotations after the hand and elbow solve. The bind and wrist-space checks cover all ten fingers for Lark and each neighbour.

## Fitting a hand before measuring it

The body solves for Anja and Tilda date back to rigs with no middle finger. Those rigs used a 102 mm guide for the hand direction. In the finished models the middle joint is 202–205 mm from Anja’s wrist and 167–172 mm from Tilda’s. [hand_crops.py](../Tools/Motion/hand_crops.py) reads those dimensions from the skinned bind poses. It extends only the camera guide for the reviewed clips. The body solve, wrist position and playback time stay unchanged.

For the ten gestures listed in `MULTI`, `hands.sh` tests three crop widths at the same wrist. Each camera can choose its own width. The original and reflected readings share a width. Each reading keeps all 21 landmarks from that crop. The picker uses tag coverage, handedness, detector scores, reflection error and agreement with the other crop sizes. The subsequent stereo and temporal tests are unchanged. The saved observations include the chosen index. The motion inventory includes the crop sizes, selection counts and, where appropriate, the bind mesh checksum.

For Tilda’s main conversation, right-hand support increased from 23 to 81 source frames. The number of frames with a channel weighted above 10% went from 27 to 89. The median held-out flow error dropped from 0.60 to 0.51 pixels. Lark’s stroll kept its original fit. The three crops found more landmarks there, but its 90th percentile error grew from 3.31 to 5.61 pixels. Nils’s beard and several foreshortened gestures still obscure the hands.

## Reproduce a take

The tracked data in `Tools/Motion/Fingers` is sufficient to build the game. The following commands are only needed when revisiting the videos. Run them from the project root. The model archive stays under `Saved`. The helper verifies the SHA-256 digest before inference.

```bash
base=Saved/Review/Stage/Digits
mkdir -p "$base"
uv venv --python 3.12 "$base/python"
uv pip install --python "$base/python/bin/python" ai-edge-litert==2.4.1 opencv-contrib-python==5.1.0.95 numpy==2.5.5 scipy==1.18.1 pillow==13.0.0
curl -fL https://storage.googleapis.com/mediapipe-models/hand_landmarker/hand_landmarker/float16/1/hand_landmarker.task -o "$base/hand_landmarker.task"
bash Tools/Motion/hands.sh lark/stroll rosa/letter lark/greeting tilda/talk lark/rise
```

The last command leaves a fresh `pass.*` directory under the working folder. Review `report.json` and the two views before applying a take. Set `PETAL_DIGITS_PYTHON` and `PETAL_HAND_MODEL` to reuse an existing environment. The optional `--mode palm` diagnostic in `digits.py` also uses the mediapipe Python package. The guided pipeline reads the task archive directly.

```bash
# Replace only these accepted takes, rebuild and verify the motion bank
bash Tools/Motion/hands.sh --apply lark/stroll rosa/letter
Saved/tools-env/bin/python Tools/Motion/test_fingers.py
Saved/tools-env/bin/python Tools/Motion/bake.py --check
bash Tools/build.sh editor
```

Running `hands.sh` with no take names processes all existing tracks in a new review directory. The regular build never regenerates them. Generate the overlay movie with `hand_review.py` using the path to a pass's `Tracked` subfolder and a fresh output folder. Include all three gestures from the first example.

## Checking the hands against clothing

Kit’s hands overlap in the [clapping take](../Tools/Motion/Records/kit/snowsun.mp4). Only 14 of 124 frames carry optical finger evidence, all on the right. The glove shapes near contact come from the fitted pose. Body motion comes from the paired film.

In the original rig each forearm also controlled some nearby pocket vertices. [Watch the same overhead movement with both sets of weights](../Proof/Tests/KitCoat.mp4). The [coat correction](../Tools/Characters/coat_fit.py) traces the connected garment from the waist, joins coincident vertices across UV seams and removes unwanted arm influence gradually below the armpits. It runs during character preparation and when building the reference skin for tests. [test_coat.py](../Tools/Characters/test_coat.py) checks all seven residents. [pockets.py](../Tools/Characters/pockets.py) replays a single recorded skeleton with each set of weights. On frame 80 of the archived overhead cheer, the largest upward shift among 292 points around the pockets fell from 109.13 mm to 3.37 mm relative to the pelvis. The [measurements for the full take](../Proof/Tests/KitCoat.json) include other poses where Kit bends at the waist.

Using the [new applause with both sets of weights](../Proof/Tests/Snowcap/KitPockets.json) separates the effect of the new rig from the lower hand position. At 30 Hz the largest lift between the first and last claps fell from 48.08 to 6.75 mm. This includes every frame between contacts. The waist still follows Kit when she leans.

The [three-way comparison](../Proof/Tests/Snowcap/Kit.mp4) uses one lens for all three takes. The left and middle panels show the same overhead gesture. The right panel has the new movement and provides the sound. Each plot shows how far the highest rising point in the pocket area moved, with a common scale of 0–120 mm. On [frame 93](../Proof/Tests/Snowcap/Kit.jpg), the original weights lifted that patch by 107.33 mm. The refit lifted it by 2.70 mm at the same moment. The right panel shows 3.71 mm as Kit brings the gloves together for the third clap.

To compare cameras at 60 Hz, run `bash Tools/Motion/applause.sh Saved/Tests/Claps` with a fresh folder. [Both angles](../Proof/Tests/Snowcap/TwoViews.mp4) come from the Mac game. The script compares the actors’ joint matrices before putting the views together and keeps the front camera’s sound. A third pass mutes the glove sounds to measure their timing.

[forms.py](../Tools/Cloth/forms.py) measures a set of directional sections through each neighbour’s skin in the bind pose. [DressForms.h](../Source/Petalwake/DressForms.h) uses the moving sections to guide a wrist or elbow around a collar, apron or opposing sleeve. The active hand can then fold over a coat or open towards a visitor. A close action such as clapping also has a target for the other hand.

Run `python3 Tools/Cloth/forms.py --check` and `python3 Tools/Cloth/fur.py --check` with NumPy after a topology change. With the packaged game, `bash Tools/verify.sh Saved/Tests/HandsAndPaws "people friends applause"` records the moving bones. [sleeves.py](../Tools/Cloth/sleeves.py) reconstructs the final hand and body triangles independently of the live constraints. It excludes shared wrist seams. This measures contact on those performances. A different prop, gesture or interruption still needs testing.

To film the [five residents](../Proof/Tests/Hands/Gestures.mp4), run an editor study with `-FittingRoom`. [detail_pose.py](../Tools/Motion/detail_pose.py) exports the final joint matrices and a camera target for each `speaker-*.bin` file. [close_camera.py](../Tools/Motion/close_camera.py) replays them on the measured FBX in Blender. The wrist camera is smoothed separately. Use `python Tools/Motion/close_review.py --plan` to see the exact camera settings and frame ranges, then pass the render directory to the same script. The 30 Hz edit keeps every frame in each selected range. Its [shot list and hashes](../Proof/Tests/Hands/Gestures.json) describe the source plates.

The balcony test initially measured an offset from Lark’s wrist to a point on Pip’s head. It missed the fingers as the wrist rotated past an ear. [The new check](../Tools/check_petting.py) replays fitted points from the glove and head in the same frame. With NumPy and Numba available, [partners.py](../Tools/Cloth/partners.py) also checks both full meshes. In the recorded stroke the distance from glove to fur was 4.44 mm at the median and 13.85 mm at its widest over 37 frames. No triangle crossings were found on any of the four passes, including the interrupted stroke.

## Check the result in Unreal

Use an editor game for the A/B test. `-NoOpticalHands` is excluded from Shipping. The same fixed timestep, take, walk speed and stride phase are required for each pair.

```bash
root=$(mktemp -d "$PWD/Saved/Tests/hands.XXXXXXXX")
for cut in studio60 players; do
    for variant in played control; do
        dest="$root/$variant/$cut"
        python3 Tools/studies.py "$cut" "$dest"
        flags=(-Study -UseFixedTimeStep -FPS=30 -FingerProbe)
        if [[ $cut == studio60 ]]; then
            flags+=(-TrialHz=60 -SimOnly -FitProbe -CastProbe -WeaveProbe -SoleProbe)
        else
            flags+=(-NativeDetail -InspectEveryFrame)
        fi
        if [[ $variant == control ]]; then flags+=(-NoOpticalHands); fi
        WIDTH=832 HEIGHT=468 PROOF_DIR="$dest" bash Tools/test.sh "" "${flags[@]}"
    done
    mode=()
    if [[ $cut == players ]]; then mode=(--cast); fi
    Saved/tools-env/bin/python Tools/Motion/handprint.py "$root/played/$cut" --control "$root/control/$cut" "${mode[@]}"
done
```

[Walk measurements](../Proof/Tests/Hands/Walk.json) and [cast measurements](../Proof/Tests/Hands/Cast.json) record each fingertip relative to its own wrist. A moving arm alone cannot pass the test. The A/B delta measures the contribution of image tracking on top of the underlying animation. In Lark's steady walk, 43 of 230 samples differed by over 0.5 mm, with a maximum difference of 13.99 mm. These figures describe how much tracking changed the character's pose.

[The paired close-up](../Proof/Tests/Hands/Tracking.mp4) follows the right glove from the first frame through the stop, then repeats the backswing and stop at quarter speed. Both panes use the same crop from the base camera. The readout shows the largest of the five fingertip differences in wrist space. The last few frames include the return to idle, where the effect peaks at 24.32 mm. When the input view loses the fingers the game relies more heavily on the underlying hand motion.

To recut it, render the two studio60 captures using [walkprint.py](../Tools/Motion/walkprint.py) and [studio.py](../Tools/Motion/studio.py) with `STAGE_HAND=86` and full HD plates. Place the base plates in `Bare` and the game plates in `Walk`. Run [hand_review.py](../Tools/Motion/hand_review.py) with the parent of those folders, the parent of the two replay folders (`control` and `played`), and an MP4 destination. The film uses the captured skins directly. Only the shared camera motion is smoothed.
