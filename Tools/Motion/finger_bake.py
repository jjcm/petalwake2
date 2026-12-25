"""Fit a small, confidence-weighted hand performance to two-view observations.

This stage is downstream of AnyMove. It cannot move the solved wrist. The
depth estimated by either single-image hand model is deliberately ignored.
Only registered views of the same colour tag can contribute. A view with a
doubtful handedness classification needs corroboration from the other
camera, the glove colour, hand geometry and neighbouring frames.

All input sample axes are [frame, anatomical side, camera, ...]. The
baked data use [frame, side, channel, component]. Bend channels are
(confidence * base angle, confidence * hinge angle, confidence). The fan
uses (thumb abduction, finger spread) with the same premultiplication.
Zero weight is exactly the existing in-game hand performance.
"""

import argparse
import hashlib
import json
from pathlib import Path

import numpy as np
from scipy.ndimage import gaussian_filter1d, maximum_filter1d, uniform_filter1d

ROOT = Path(__file__).resolve().parent
CHANNELS = ("ThumbFold", "IndexFold", "MiddleFold", "RingFold", "LittleFold", "Fan")
VERSION = 1
FORMAT = "Petalwake hands v1"


def dot(a, b):
    return np.sum(a * b, axis=-1)


def length(a):
    return np.linalg.norm(a, axis=-1)


def unit(a):
    return a / np.maximum(1.0e-8, length(a)[..., None])


def smooth(a, b, x):
    t = np.clip((x - a) / (b - a), 0.0, 1.0)
    return (3.0 - 2.0 * t) * t * t


def stereo(points):
    # Orthographic cameras. The profile sees travel, the front sees
    # lateral displacement. Reconcile shared height at each joint.
    uv = points[..., :2]
    delta = uv - uv[:, :, :, :1]
    return np.stack(
        [
            delta[:, :, 1, :, 0],
            -delta[:, :, 0, :, 0],
            -0.5 * (delta[:, :, 0, :, 1] + delta[:, :, 1, :, 1]),
        ],
        axis=-1,
    )


def consensus(original, reflected):
    """A horizontal reflection is a sensitivity check, never an extra camera.

    Predictions in the reflected file are already un-mirrored. Reject an
    absent view in either pass. Downweight disagreement per fingertip
    before it can affect any of the other digits.
    """
    if not np.array_equal(original["size"], reflected["size"]) or not np.array_equal(
        original["predicted"], reflected["predicted"]
    ):
        raise ValueError("Different wrist timelines")
    points = original["points"]
    other = reflected["points"]
    error = length(points[..., :2] - other[..., :2]) * 576.0 / original["size"][1]
    registered = np.max(error.mean(-1), axis=-1)
    consistent = np.all((error.max(-1) < 5.5) & (error.mean(-1) < 2.45), axis=2)
    samples = {
        "predicted": original["predicted"],
        "size": original["size"],
        "pair": original["pair"] & reflected["pair"],
        "points": 0.5 * (points + other),
        "owned": np.minimum(original["owned"], reflected["owned"])
        * smooth(6.5, 2.6, error),
        "handed": 0.5 * (original["handed"] + reflected["handed"]),
        "present": np.minimum(original["present"], reflected["present"]),
        "stable": consistent,
        "repeat": smooth(4.0, 1.66, registered),
    }
    return samples


def observe(samples):
    """Return geometry, registration quality and cross-view residual."""
    points = samples["points"]
    h = float(samples["size"][1])
    predicted = samples["predicted"]
    fit = length(points[:, :, :, [0, 11], :2] - predicted) * 576.0 / h
    # The absolute registration is less precise than relative knuckle
    # positions. Check both instead of aligning the views by translation.
    height = (points[:, :, 0, :, 1] - points[:, :, 1, :, 1]) * 576.0 / h
    spread = np.std(height, axis=-1)
    peak = np.max(abs(height), axis=-1)
    score = samples["present"]
    hand = samples["handed"]
    cover = samples["owned"]
    tag = cover.mean(axis=-1)
    eyes = (score >= 0.5) & (fit[..., 0] < 12.0) & (fit[..., 1] < 18.0) & (tag > 0.72)
    # A reliable pigment identity can rescue uncertain handedness in
    # a side-on view. Conflicting hand IDs have lower authority.
    colour = tag.min(2)
    side = np.mean(hand, axis=2)
    certain = (hand.min(2) > 0.6) | ((colour > 0.83) & (side > 0.40))
    if "stable" in samples:
        certain |= samples["stable"] & (colour > 0.87)
    agree = eyes.all(2) & certain & (spread < 3.45) & (peak < 11.0)
    xyz = stereo(points) * 576.0 / h
    palm = xyz[:, :, 1:].reshape(len(points), 2, 5, 4, 3)
    # The relative 3-D finger lengths catch mirrored tip associations.
    span = length(palm[:, :, 1, 0] - palm[:, :, 4, 0])
    long = length(palm[:, :, 2, 0])
    middle = length(np.diff(palm[:, :, 2], axis=-2)).sum(-1)
    ratio = span / np.maximum(long, 0.001)
    shape = (
        (long > 13.0)
        & (long < 43.0)
        & (ratio > 0.28)
        & (ratio < 1.04)
        & (middle > 0.37 * long)
        & (middle < 1.51 * long)
    )
    agree &= shape
    # No interpolation into long occlusion. Require repeated measurements
    # inside a 5-frame window or a strong, independently checked pair.
    neighbours = uniform_filter1d(agree.astype(float), 5, axis=0, mode="constant") * 5.0
    confirmed = np.asarray(samples["pair"], dtype=bool) & agree
    enough = (neighbours > 1.5) & (
        maximum_filter1d(confirmed, 7, axis=0, mode="constant") | (neighbours > 2.5)
    )
    pose = agree & enough
    value = (0.32 + 0.68 * smooth(0.45, 0.94, score.min(2))) * (
        0.45 + 0.55 * smooth(0.28, 0.90, side)
    )
    value *= smooth(3.65, 1.3, spread) * (0.37 + 0.63 * smooth(0.7, 0.97, colour))
    confidence = np.where(pose, value * samples.get("repeat", 1.0), 0.0)
    return palm, confidence, pose, spread


def angles(palm):
    """Measure flexion in each observed hand's own palm frame, in radians."""
    span = length(palm[:, :, 1, 0] - palm[:, :, 4, 0])
    across = unit(palm[:, :, 1, 0] - palm[:, :, 4, 0])
    axis = unit(palm[:, :, 2, 0])
    sign = np.array([1.0, -1.0])[None, :, None]
    inward = sign * unit(np.cross(across, axis))
    forward = unit(palm[:, :, 1:, 0])
    seg = unit(np.diff(palm[:, :, 1:], axis=-2))
    angle = np.arctan2(
        dot(seg, inward[:, :, None, None]), dot(seg, forward[:, :, :, None])
    )
    # Project the noisy three absolute directions onto a coupled DIP/PIP
    # hinge. The distal and middle joints bend together on a relaxed hand.
    # The fit preserves independent bend at the knuckle.
    mat = np.array([[1.0, 0.0], [1.0, 1.0], [1.0, 1.57]])
    projection = angle @ np.linalg.pinv(mat).T
    residual = np.sqrt(np.mean((projection @ mat.T - angle) ** 2, axis=-1))
    base, hinge = projection[..., 0], projection[..., 1]
    physical = (
        (base > -0.41)
        & (hinge > -0.39)
        & (base < 1.47)
        & (hinge < 1.75)
        & (residual < 0.33)
    )
    # Couple the thumb's opposition and IP bend. The direction of the
    # source thumb is expressed relative to the palm, not the camera.
    thumb = unit(np.diff(palm[:, :, 0], axis=-2))
    oppose = np.arcsin(np.clip(dot(thumb[:, :, 1], inward), -1.0, 1.0))
    flex = np.arccos(np.clip(dot(thumb[:, :, 2], thumb[:, :, 1]), -1.0, 1.0))
    thumb_ok = (oppose > -0.37) & (oppose < 1.37) & (flex < 1.23)
    thumb_fold = np.clip(0.32 * oppose + 0.115 * flex, 0.015, 0.37)
    thumb_hinge = np.clip(0.25 * flex + 0.046, 0.014, 0.37)
    scale = np.maximum(span, 1.0)
    # Use the spread relative to the measured line of knuckles. Camera
    # roll is immaterial, and a fist cannot turn into a starfish.
    fan = (dot(palm[:, :, 1, 3] - palm[:, :, 4, 3], across) / scale - 1.0) * 2.6
    splay = np.clip(fan, 0.0, 0.94)
    extension = dot(palm[:, :, 0, 3] - palm[:, :, 1, 0], across) / scale
    out = np.clip(0.18 - 0.49 * extension, -0.226, 0.219)
    # Index in a first pass, thumb in slot zero, fan in the last slot.
    result = np.stack(
        [
            np.concatenate(
                [thumb_fold[..., None], np.clip(base, 0.0, 0.56), out[..., None]],
                axis=-1,
            ),
            np.concatenate(
                [thumb_hinge[..., None], np.clip(hinge, 0.0, 0.872), splay[..., None]],
                axis=-1,
            ),
        ],
        axis=-1,
    )
    quality = np.concatenate(
        [
            thumb_ok[..., None] * 0.83,
            physical * smooth(0.33, 0.079, residual),
            thumb_ok[..., None] * 0.714,
        ],
        axis=-1,
    )
    return result, quality


def combine(values, quality, confidence, owned):
    """Denoise on the original timeline. Never smooth a missing value as zero."""
    cover = owned[:, :, :, 1:].reshape(len(owned), 2, 2, 5, 4)
    finger = smooth(0.37, 0.91, cover.mean(-1).min(2))
    support = np.concatenate([finger, finger.mean(-1, keepdims=True)], axis=-1)
    valid = np.isfinite(values).all(-1) & np.isfinite(quality)
    weight = np.where(valid, quality * support * confidence[..., None], 0.0)
    x = np.where(valid[..., None], values, 0.0)

    # Fit twice with a bounded influence function. An isolated bad
    # landmark should not twitch the finger on either side of that frame.
    def blur(a):
        return gaussian_filter1d(a, 1.65, truncate=2.75, axis=0, mode="nearest")

    w = weight.copy()
    for i in range(2):
        xw = blur(x * w[..., None])
        density = blur(w)
        mean = xw / np.maximum(0.0001, density[..., None])
        deviation = length(x - mean)
        w = weight * smooth(0.39, 0.088, deviation)
    # Even a well-supported estimate has limited authority. The remaining
    # animation preserves finger sequencing and the character's gestures.
    alpha = 0.78 * smooth(0.026, 0.65, density)
    tracks = np.concatenate([mean * alpha[..., None], alpha[..., None]], axis=-1)
    if not np.isfinite(tracks).all():
        raise ValueError("Unbounded finger curve")
    return tracks


def fit(samples):
    palm, confidence, used, spread = observe(samples)
    values, quality = angles(palm)
    track = combine(values, quality, confidence, samples["owned"])
    # Also keep the observation mask so a review can distinguish a
    # direct measurement from a few frames of interpolation around it.
    return track, used, confidence, spread


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def encode(sample_dir, out=None, reflected=None):
    src = sample_dir / "digit_samples.npz"
    metadata = json.loads((sample_dir / "detections.json").read_text())
    movie = Path(metadata["source"])
    rig = movie.with_suffix(".json")
    if metadata["mode"] != "tagged":
        raise ValueError("Use colour-tagged solves for the game")
    with np.load(src, allow_pickle=False) as raw:
        samples = dict(raw)
        strict = raw.get("original_pair", raw["pair"])
    if reflected is not None:
        here = reflected / movie.parent.name / movie.stem
        check = json.loads((here / "detections.json").read_text())
        if (
            not check["mirror"]
            or check.get("crop") != metadata.get("crop")
            or any(
                check[k] != metadata[k]
                for k in ("source", "mode", "confidence", "model_sha256")
            )
        ):
            raise ValueError("Mismatched reflection")
        with np.load(here / "digit_samples.npz", allow_pickle=False) as mirror:
            samples = consensus(samples, dict(mirror))
    track, used, confidence, spread = fit(samples)
    peak = track[:, :, :, 2].max(2)
    if len(track) != metadata["frames"]:
        raise ValueError("Wrong frame count")
    evidence = used.sum(0)
    active = (peak > 0.10).sum(0)
    code = movie.parent.name + "/" + movie.stem
    stats = {
        "source": code,
        "format": FORMAT,
        "solve": digest(rig),
        "movie": digest(movie),
        "model": metadata["model_sha256"],
        "frames": len(track),
        "reflected": reflected is not None or "flow" in metadata,
        "optical_flow": metadata.get("flow"),
        "strict": strict.sum(0).tolist(),
        "supported": evidence.tolist(),
        "active": active.tolist(),
        "maximum": np.round(peak.max(0), 3).tolist(),
        "median_height_deviation_px": round(float(np.median(spread[used])), 2)
        if used.any()
        else None,
    }
    if "crop" in metadata:
        stats["crop"] = metadata["crop"]
    print(
        code,
        stats["strict"],
        stats["supported"],
        stats["active"],
        stats["maximum"],
        flush=True,
    )
    if out is not None:
        if not np.any(active):
            raise ValueError("No supported gesture to bake")
        target = out / (code + ".npz")
        target.parent.mkdir(exist_ok=True, parents=True)
        np.savez_compressed(
            target,
            version=VERSION,
            channels=CHANNELS,
            tracks=track.astype("<f4"),
            observed=used,
            reliability=confidence.astype("<f4"),
            metadata=json.dumps(stats, sort_keys=True),
        )
    return stats


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("samples", type=Path, nargs="+")
    parser.add_argument("--export", type=Path)
    parser.add_argument("--report", type=Path)
    parser.add_argument("--reflected", type=Path)
    args = parser.parse_args()
    report = [encode(path, args.export, args.reflected) for path in args.samples]
    if args.report is not None:
        args.report.write_text(json.dumps(report, indent=2) + "\n")
