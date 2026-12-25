"""Extract finger observations alongside the body solve in Petalwake's AnyMove pipeline.

AnyMove owns the wrists. Each camera observes the digits independently
in a rotated, wrist-centred crop. The default mode uses the colours painted
by bind.py to distinguish actors' hands during overlap in profile. Neither
camera is assumed to see all twenty-one landmarks. Keep the observations
and their quality checks separate from the body solve.
"""

import argparse
import hashlib
import json
from contextlib import contextmanager
from pathlib import Path
from zipfile import ZipFile

import cv2
import numpy as np
from bake import SIDES, Take
from hand_crops import MULTI, WIDTHS, rig_guides, select

PX = 0.00291
EDGE = 224
NATIVE = 80.0


def camera(point, view):
    # Take.joints is already in UE component axes, in metres.
    return np.column_stack(
        [
            320 + 640 * view + (point[:, 0] if view else -point[:, 1]) / PX,
            650 - point[:, 2] / PX,
        ]
    )


def colour(bgr, left):
    b, g, r = cv2.split(bgr.astype(np.float32))
    # Colour tags in AnyMove's animated reference actor
    c = (
        np.minimum(np.minimum(b - g, r - g), r - 0.84 * b)
        if left
        else b - np.maximum(g, r)
    )
    return np.clip((c - 8.0) / 27.0, 0.0, 1.0)


def normalize(patch, side):
    mask = colour(patch, side == 0)
    b, g, r = cv2.split(patch.astype(np.float32))
    luma = (
        (r * 0.45 + b * 0.43 + g * 0.12)
        if side == 0
        else (b * 0.75 + g * 0.20 + r * 0.05)
    )
    work = np.clip(luma - 144.0, -162.0, 100.0) * 1.7 + 150.0
    front = np.moveaxis(np.stack([work * 0.75, work * 0.88, work * 1.28]), 0, -1)
    falloff = mask[..., None] ** 1.44
    return np.clip(front * falloff + patch * (1 - falloff), 0, 255).astype(
        np.uint8, order="C"
    )


@contextmanager
def detector(model, mode, confidence):
    if mode == "palm":
        # Baseline. The model has to find the palm independently.
        import mediapipe as mp

        settings = mp.tasks.vision.HandLandmarkerOptions(
            base_options=mp.tasks.BaseOptions(model_asset_path=str(model)),
            num_hands=1,
            min_hand_detection_confidence=confidence,
            min_hand_presence_confidence=confidence,
        )
        with mp.tasks.vision.HandLandmarker.create_from_options(settings) as tracker:

            def read(patch):
                result = tracker.detect(
                    mp.Image(
                        image_format=mp.ImageFormat.SRGB,
                        data=cv2.cvtColor(patch, cv2.COLOR_BGR2RGB),
                    )
                )
                if not result.hand_landmarks:
                    return None
                raw = (
                    np.array([[p.x, p.y, p.z] for p in result.hand_landmarks[0]]) * EDGE
                )
                world = np.array(
                    [[p.x, p.y, p.z] for p in result.hand_world_landmarks[0]]
                )
                hand = result.handedness[0][0]
                return (
                    raw,
                    world,
                    1.0,
                    hand.score if hand.index == 1 else 1 - hand.score,
                )

            yield read
    else:
        # The arm solve already supplies an oriented ROI. Run the landmark
        # stage of the same task bundle directly, bypassing palm detection.
        from ai_edge_litert.interpreter import Interpreter

        with ZipFile(model) as archive:
            model_bin = archive.read("hand_landmarks_detector.tflite")
        net = Interpreter(model_content=model_bin, num_threads=2)
        net.allocate_tensors()
        src = net.get_input_details()[0]
        outputs = net.get_output_details()
        if tuple(src["shape"]) != (1, EDGE, EDGE, 3) or [
            tuple(q["shape"]) for q in outputs
        ] != [(1, 63), (1, 1), (1, 1), (1, 63)]:
            raise ValueError(
                "Unexpected landmark model. Use hand_landmarker float16 v1"
            )

        def read(patch):
            rgb = np.ascontiguousarray(patch[..., ::-1], dtype=np.float32) / 255.0
            net.set_tensor(src["index"], rgb[None])
            net.invoke()
            raw, confidence, hand, world = [net.get_tensor(a["index"]) for a in outputs]
            return (
                raw.reshape(21, 3),
                world.reshape(21, 3),
                float(confidence.item()),
                float(hand.item()),
            )

        yield read


def observations(
    path, model, mode="tagged", confidence=0.6, mirror=False, width=NATIVE, guides=None
):
    source = Take(path.with_suffix(".json"))
    if guides is None:
        guides = source.joints
    cap = cv2.VideoCapture(str(path))
    w, h = [
        int(cap.get(q)) for q in (cv2.CAP_PROP_FRAME_WIDTH, cv2.CAP_PROP_FRAME_HEIGHT)
    ]
    if (
        w * 9 != 16 * h
        or source.fps != cap.get(cv2.CAP_PROP_FPS)
        or source.role == "pip"
        or int(cap.get(cv2.CAP_PROP_FRAME_COUNT)) != source.n
    ):
        raise ValueError("Expected the corresponding human front/profile take")
    scale = h / 720.0
    shape = (source.n, 2, 2)
    fingers = np.full(shape + (21, 3), np.nan)
    local = np.full_like(fingers, np.nan)
    predicted = np.zeros(shape + (2, 2))
    for side, (_, tag) in enumerate(SIDES):
        for view in range(2):
            for k, point in enumerate(("wrist", "ftoe")):
                predicted[:, side, view, k] = camera(guides[point + tag], view) * scale
    quality = np.zeros(shape)
    handed = np.zeros(shape)
    owned = np.zeros(shape + (21,)) if mode == "tagged" else np.ones(shape + (21,))
    # Canonical span in units of a 1024 x 576 take. Match the actual
    # aspect ratio of the solve when processing higher resolution movies.
    span = (104.0 if mode == "palm" else width) * h / 576.0
    with detector(model, mode, confidence) as read:
        for i in range(source.n):
            ok, image = cap.read()
            if not ok:
                raise ValueError(f"Missing frame {i}")
            for side in range(2):
                for view in range(2):
                    key = (i, side, view)
                    wrist, tip = predicted[key]
                    delta = tip - wrist
                    center = wrist + 0.47 * delta
                    rotation = np.degrees(np.arctan2(delta[1], delta[0])) + 90.0
                    warp = cv2.getRotationMatrix2D(tuple(center), rotation, EDGE / span)
                    warp[:, 2] += EDGE / 2 - center
                    patch = cv2.warpAffine(
                        image, warp, (EDGE, EDGE), flags=cv2.INTER_CUBIC
                    )
                    roi = normalize(patch, side) if mode == "tagged" else patch
                    result = read(cv2.flip(roi, 1) if mirror else roi)
                    if result is None:
                        continue
                    hand, world, present, right = result
                    if mirror:
                        hand[:, 0] = EDGE - 1 - hand[:, 0]
                        world[:, 0] *= -1
                        right = 1.0 - right
                    if mode == "tagged":
                        col = colour(patch, side == 0)
                        owned[key] = cv2.remap(
                            col, np.float32(hand[None, :, :2]), None, cv2.INTER_LINEAR
                        )[0]
                    inv = cv2.invertAffineTransform(warp)
                    hand[:, :2] = np.c_[hand[:, :2], np.ones(21)] @ inv.T
                    hand[:, 2] *= span / EDGE
                    fingers[key] = hand
                    world[:, :2] = world[:, :2] @ inv[:, :2].T * EDGE / span
                    local[key] = world
                    quality[key] = present
                    handed[key] = right if side == 1 else 1 - right
    cap.release()
    return {
        "predicted": predicted,
        "points": fingers,
        "world": local,
        "present": quality,
        "handed": handed,
        "owned": owned,
        "size": np.array([w, h]),
    }


def gates(samples, threshold):
    w, h = samples["size"]
    pos = samples["points"]
    # The reference tip is Middle3, the joint just short of the tip.
    error = np.linalg.norm(pos[:, :, :, [0, 11], :2] - samples["predicted"], axis=-1)
    width = np.linalg.norm(pos[:, :, :, 5, :2] - pos[:, :, :, 17, :2], axis=-1)
    agrees = (
        (error[..., 0] < 0.011 * w) & (error[..., 1] < 0.016 * w) & (width > 0.004 * w)
    )
    valid = (
        agrees
        & (samples["owned"].mean(-1) > 0.78)
        & (samples["handed"] > 0.6)
        & (samples["present"] >= threshold)
    )
    # Check both relative and absolute height. A mismatch is often the
    # other hand, or the same glove partly hidden by the skirt.
    height = pos[:, :, 0, :, 1] - pos[:, :, 1, :, 1]
    paired = (
        valid.all(2)
        & (abs(height).max(-1) < 0.017 * h)
        & (np.std(height, axis=-1) < 0.006 * h)
    )
    return valid, paired


def measure(path, out, model, confidence=0.6, mode="tagged", mirror=False):
    samples = observations(path, model, mode, confidence, mirror)
    save(path, out, model, confidence, mode, mirror, samples)


def measure_pair(path, out, flip, model, confidence):
    """Follow the approved per-take crop recipe for the paired camera pass."""
    if path.parent.name + "/" + path.stem not in MULTI:
        measure(path, out, model, confidence)
        measure(path, flip, model, confidence, mirror=True)
        return
    source = Take(path.with_suffix(".json"))
    guides, fit = rig_guides(source, SIDES)
    crops = [
        [
            observations(path, model, "tagged", confidence, mirror, width, guides)
            for mirror in (False, True)
        ]
        for width in WIDTHS
    ]
    result = select(crops)
    fit["widths"] = list(WIDTHS)
    fit["choice_count"] = np.bincount(
        result[0]["proposal"].ravel(), minlength=len(WIDTHS)
    ).tolist()
    for i, folder in enumerate((out, flip)):
        save(path, folder, model, confidence, "tagged", bool(i), result[i], fit)


def save(path, out, model, confidence, mode, mirror, samples, crop=None):
    out.mkdir(exist_ok=True, parents=True)
    good, pair = gates(samples, confidence)
    summary = {
        "source": str(path),
        "frames": len(good),
        "mode": mode,
        "mirror": mirror,
        "confidence": confidence,
        "native_size": samples["size"].tolist(),
        "model_sha256": hashlib.sha256(model.read_bytes()).hexdigest(),
        "any_detection": (samples["present"] >= confidence).sum(0).tolist(),
        "registered": good.sum(0).tolist(),
        "paired_same_height": pair.sum(0).tolist(),
    }
    if crop:
        summary["crop"] = crop
    print(
        path, summary["registered"], "pairs", summary["paired_same_height"], flush=True
    )
    np.savez_compressed(out / "digit_samples.npz", **samples, good=good, pair=pair)
    (out / "detections.json").write_text(json.dumps(summary, indent=2) + "\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("movie", type=Path)
    parser.add_argument("out", type=Path)
    parser.add_argument("--model", type=Path, required=True)
    parser.add_argument("--confidence", type=float, default=0.6)
    parser.add_argument(
        "--mode", choices=["tagged", "neutral", "palm"], default="tagged"
    )
    parser.add_argument(
        "--mirror",
        action="store_true",
        help="Run a horizontal reflection consistency test",
    )
    parser.add_argument(
        "--pair",
        type=Path,
        help="Process both readings and save reflected measurements here",
    )
    args = parser.parse_args()
    if args.pair:
        if (
            args.mirror
            or args.mode != "tagged"
            or args.pair.resolve() == args.out.resolve()
        ):
            parser.error("--pair needs a separate output and tagged, original input")
        cv2.setNumThreads(1)
        measure_pair(args.movie, args.out, args.pair, args.model, args.confidence)
    else:
        measure(
            args.movie, args.out, args.model, args.confidence, args.mode, args.mirror
        )
