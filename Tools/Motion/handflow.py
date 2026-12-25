"""Verify and extend short hand observations with bidirectional image flow.

For each matched wrist in the front and side movies, track landmarks for
at most four neighbouring frames. Checks use both the original image and
AnyMove's pigment tag. The time window is deliberately short. Never bridge
a whole arm swing, a cut, or a period when the hand is off screen.
"""

import argparse
import json
from pathlib import Path

import cv2
import numpy as np
from digits import colour
from finger_bake import consensus, fit, length, smooth

WIDTH = 96
SCALE = 2.0
RADIUS = 4
LK = {
    "winSize": (15, 15),
    "maxLevel": 2,
    "criteria": (cv2.TERM_CRITERIA_COUNT | cv2.TERM_CRITERIA_EPS, 15, 0.025),
}


def frames(path, samples):
    """Remove the known wrist translation. Retain genuine wrist rotation."""
    capture = cv2.VideoCapture(str(path))
    positions = samples["predicted"]
    n = len(positions)
    native = WIDTH * samples["size"][1] / 576.0
    offset = positions.mean(-2)
    factor = SCALE * WIDTH / native
    edge = int(SCALE * WIDTH)
    crops = np.empty((n, 2, 2, edge, edge), np.uint8)
    tags = np.empty_like(crops)
    try:
        for i in range(n):
            ok, image = capture.read()
            if not ok:
                raise ValueError(f"Missing image {i}")
            for side in range(2):
                for view in range(2):
                    key = i, side, view
                    x, y = offset[key]
                    mat = np.array(
                        [
                            [factor, 0, edge * 0.5 - factor * x],
                            [0, factor, edge * 0.5 - factor * y],
                        ]
                    )
                    patch = cv2.warpAffine(
                        image, mat, (edge, edge), flags=cv2.INTER_LINEAR
                    )
                    b, g, r = cv2.split(patch.astype(np.float32))
                    tag = colour(patch, side == 0)
                    tags[key] = np.rint(255.0 * tag).astype("uint8")
                    # Amplify subtle shading on the fairly monochrome gloves.
                    v = (0.515 * b + 0.485 * r) if side == 0 else (0.77 * b + 0.23 * g)
                    signal = (np.clip(v - 153.0, -80.0, 64.0) * 1.48 + 147.0) * tag
                    crops[key] = np.rint(signal).astype("uint8")
    finally:
        capture.release()
    return crops, tags, offset, factor


def stepFlow(a, b, tag, pts):
    points = np.array(pts.reshape(-1, 1, 2), dtype="f4")
    end, ok, _ = cv2.calcOpticalFlowPyrLK(a, b, points, None, **LK)
    back, backOK, _ = cv2.calcOpticalFlowPyrLK(b, a, end, None, **LK)
    # Optical flow is ambiguous on the interior of a solid-colour palm.
    # Require a forward/backward round trip and the correct hand in b.
    residual = length(points - back).ravel() / SCALE
    inside = cv2.remap(tag, end, None, cv2.INTER_LINEAR).ravel() / 255.0
    value = (
        smooth(1.44, 0.19, residual)
        * (ok & backOK).ravel()
        * smooth(0.14, 0.71, inside)
    )
    return end.reshape(pts.shape), value.reshape(pts.shape[:-1])


def candidates(m):
    points = m["points"]
    size = float(m["size"][1])
    scale = 576.0 / size
    tag = m["owned"].mean(axis=-1)
    err = scale * length(points[:, :, :, [0, 11], :2] - m["predicted"])
    height = (points[:, :, 0, :, 1] - points[:, :, 1, :, 1]) * scale
    margin = np.std(height, axis=-1)
    ok = (
        (tag > 0.70)
        & (m["present"] > 0.51)
        & (err[..., 0] < 12.0)
        & (err[..., 1] < 17.0)
    )
    match = ok.all(2) & (abs(height).max(-1) < 11.0) & (margin < 3.20)
    match &= (m["handed"].mean(2) > 0.53) | (m["stable"] & (tag.min(2) > 0.81))
    match &= m["repeat"] > 0.32
    return match


def follow(path, m):
    crops, tags, offset, factor = frames(path, m)
    pts = m["points"][..., :2]
    native = 576.0 / m["size"][1]
    n = len(pts)
    local = (pts - offset[:, :, :, None]) * factor + WIDTH * SCALE * 0.5
    key = candidates(m)
    # Each column comes from an independent observation on a different
    # frame. No recursive confidence propagation or new guessed seeds.
    shape = (2 * RADIUS + 1,) + pts.shape
    tracks = np.zeros(shape)
    weights = np.zeros(shape[:-1])
    tracks[RADIUS] = local
    weights[RADIUS] = key[..., None, None]
    for side in range(2):
        for view in range(2):
            for step in [1, -1]:
                for i in range(n - 1) if step > 0 else range(n - 1, 0, -1):
                    src = (i, side, view)
                    dst = (i + step, side, view)
                    slots = RADIUS + step * np.arange(RADIUS)
                    slots = slots[np.any(weights[slots, *src] > 0.01, axis=-1)]
                    if not len(slots):
                        continue
                    end, v = stepFlow(
                        crops[src], crops[dst], tags[dst], tracks[slots, *src]
                    )
                    tracks[slots + step, *dst] = end
                    weights[slots + step, *dst] = weights[slots, *src] * v
    # Scale back to native pixels before the two-view reconstruction.
    disp = (tracks - WIDTH * SCALE * 0.5) / factor + offset[None, :, :, :, None, :]
    # Set aside each current frame and test against neighbours before
    # including its direct landmarks in the final weighted average.
    val = weights.copy()
    val[RADIUS] = 0.0
    val *= np.exp(-0.31 * np.abs(np.arange(-RADIUS, RADIUS + 1)))[
        :, None, None, None, None
    ]
    evidence = val.sum(0)
    predicted = (disp * val[..., None]).sum(0) / np.maximum(0.001, evidence[..., None])
    diff = length(predicted - pts) * native
    test = key[..., None, None] & (evidence > 0.55)
    residual = diff[test]
    # A local displacement is only usable if its endpoints have valid
    # colours and the independent optical flow estimates agree.
    repeatError = length(disp - predicted) * native
    val *= smooth(5.2, 1.6, repeatError)
    val[RADIUS] = weights[RADIUS] * 1.08
    total = val.sum(0)
    traced = (val[..., None] * disp).sum(0) / np.maximum(0.001, total[..., None])
    # Do not synthesise a missing digit from a different finger. Keep
    # the detector point for the geometric check but give it zero weight.
    traced = np.where((total > 0.12)[..., None], traced, pts)
    out = {k: q.copy() for k, q in m.items()}
    out["points"][..., :2] = traced
    support = smooth(0.06, 0.54, total)
    # Even a single-frame anchor needs independent support in both views.
    temporal = smooth(0.16, 0.69, evidence).mean(-1)
    repeat = np.minimum(temporal[:, :, 0], temporal[:, :, 1])
    ok = key | ((repeat > 0.42) & (m["repeat"] > 0.22))
    agrees = smooth(6.0, 2.0, length(traced - pts) * native)
    validTag = np.empty_like(total)
    for i, s, v in np.ndindex(n, 2, 2):
        ix = (i, s, v)
        patch = (traced[ix] - offset[ix]) * factor + WIDTH * SCALE * 0.5
        validTag[ix] = (
            cv2.remap(tags[ix], np.float32(patch[None, ...]), None, cv2.INTER_LINEAR)[0]
            / 255.0
        )
    out["owned"] = validTag * support * (0.72 + 0.28 * agrees)
    out["stable"] = ok & (m["stable"] | (repeat > 0.6))
    out["present"] = np.where(
        ok[..., None], np.maximum(m["present"], 0.82 * temporal), 0.0
    )
    # The more the views disagree, the less authority remains. Near the
    # end of a short track let control fall back to the animation layer.
    out["repeat"] = np.where(key, m["repeat"], 0.73 * repeat * np.sqrt(m["repeat"]))
    out["flow_support"] = evidence
    stats = {
        "anchors": key.sum(0).tolist(),
        "validation_landmarks": len(residual),
        "holdout_error_px": np.percentile(residual, [50, 90]).round(2).tolist()
        if len(residual)
        else [],
    }
    return out, stats


def reconcile(base, code, destination):
    raw = base / "Guided" / code
    flip = base / "Reflected" / code
    meta = json.loads((raw / "detections.json").read_text())
    check = json.loads((flip / "detections.json").read_text())
    if (
        meta.get("mirror")
        or not check.get("mirror")
        or meta.get("crop") != check.get("crop")
        or any(
            meta[k] != check[k]
            for k in ("source", "mode", "confidence", "model_sha256")
        )
    ):
        raise ValueError("Need original and unmirrored observations from the same clip")
    with (
        np.load(raw / "digit_samples.npz") as a,
        np.load(flip / "digit_samples.npz") as b,
    ):
        merged = consensus(a, b)
        # Preserve the independent, single-pass count for documentation.
        merged["original_pair"] = a["pair"]
    out, stats = follow(Path(meta["source"]), merged)
    track, used, _confidence, _spread = fit(out)
    active = (track[:, :, :, 2].max(-1) > 0.10).sum(0)
    stats.update(supported=used.sum(0).tolist(), active=active.tolist())
    print(code, stats, flush=True)
    if destination:
        folder = destination / code
        folder.mkdir(exist_ok=True, parents=True)
        meta.update(flow=stats)
        (folder / "detections.json").write_text(json.dumps(meta, indent=2) + "\n")
        np.savez_compressed(folder / "digit_samples.npz", **out)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("base", type=Path)
    parser.add_argument("clips", nargs="+")
    parser.add_argument("--export", type=Path)
    args = parser.parse_args()
    cv2.setNumThreads(1)
    for code in args.clips:
        reconcile(args.base, code, args.export)
