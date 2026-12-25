"""Calibrate hand guides independently of the solved wrist and choose a view.

A hand turning edge-on may occupy a very different fraction of the two
crops. Hold the wrist fixed. The same width must work for the original
and mirrored image, and all 21 joints must come from the same proposal.
Neither crop changes the number of independent views in the fit.
"""

import hashlib
from pathlib import Path

import numpy as np
from finger_bake import length, smooth

FORMS = Path(__file__).resolve().parents[1] / "Cloth" / "Forms"
# Reprocess the reviewed takes only. The source of a gesture must remain
# reproducible even when the replacement mesh has different proportions.
MULTI = {
    "anja/falls",
    "anja/tour",
    "tilda/count",
    "tilda/glad",
    "tilda/story",
    "tilda/talk",
    "tilda/seeds",
    "briony/thanks",
    "lark/rise",
    "lark/recover",
}
WIDTHS = (80, 70, 62)


def rig_guides(source, sides, forms=FORMS):
    """Recover a middle joint for the earlier rigs that only had mittens."""
    centres = source.joints.copy()
    matching = [
        (side, t)
        for side, t in sides
        if abs(length(source.rest["wrist" + t] - source.rest["ftoe" + t]) - 0.102)
        < 0.0001
    ]
    if not matching:
        return centres, {}
    path = forms / (source.role.title() + "Bind.npz")
    result = {
        "bind": path.name,
        "bind_sha256": hashlib.sha256(path.read_bytes()).hexdigest(),
    }
    with np.load(path, allow_pickle=False) as bind:
        names = bind["labels"].tolist()
        rest = bind["rest"]
        for side, tag in matching:
            start, end = "wrist" + tag, "ftoe" + tag
            old = np.linalg.norm(source.rest[end] - source.rest[start])
            new = np.linalg.norm(
                rest[names.index(side + "HandMiddle3")]
                - rest[names.index(side + "Hand")]
            )
            if not 0.105 < new < 0.30:
                raise ValueError("Unexpected length of replacement hand")
            centres[end] = centres[start] + (centres[end] - centres[start]) * (
                new / old
            )
            result[side.lower() + "_mm"] = round(1000 * float(new), 3)
    return centres, result


def select(crops):
    """Select one intact observation per time, side and camera.

    The geometric and left-right tests in finger_bake still have the final
    say. Preference goes to poses that are insensitive to scale and mirror.
    A missed detection remains a miss if all three crops miss.
    """
    proposed = np.stack(
        [np.stack([p["points"][..., :2] for p in pair]) for pair in crops]
    )
    base = crops[0][0]
    predicted = base["predicted"]
    k = 576.0 / base["size"][1]
    for pair in crops:
        for probe in pair:
            if not np.array_equal(predicted, probe["predicted"]) or not np.array_equal(
                base["size"], probe["size"]
            ):
                raise ValueError("Mismatched hand guides")

    def feature(key):
        return np.stack([np.stack([src[key] for src in pair]) for pair in crops])

    repeat = k * length(proposed[:, 0] - proposed[:, 1])
    pigment = feature("owned").min(1).mean(-1)
    trust = feature("present").min(1)
    hand = feature("handed").mean(1)
    centres = proposed.mean(1)
    anchor = k * length(centres[..., [0, 11], :] - predicted)
    score = pigment * smooth(0.3, 0.95, trust) * (0.58 + 0.42 * hand)
    score *= smooth(5.1, 0.55, repeat.mean(-1)) * smooth(11.0, 2.5, repeat.max(-1))
    score *= smooth(14.0, 3.8, anchor[..., 0]) * smooth(20.0, 7.0, anchor[..., 1])
    score = np.nan_to_num(score, nan=0.0)
    agreement = np.zeros_like(score)
    for i, pose in enumerate(centres):
        delta = k * length(pose - centres).mean(-1)
        agreement[i] = (np.nan_to_num(smooth(6.0, 1.0, delta)) * score).sum(0)
    choice = np.argmax(score * (1 + agreement * 0.36), axis=0)
    idx = np.indices(choice.shape)
    selected = []
    for variant in range(2):
        out = {
            "predicted": predicted,
            "size": base["size"],
            "proposal": choice.astype(np.uint8),
        }
        for key in ("points", "owned", "present", "handed", "world"):
            out[key] = feature(key)[:, variant][(choice, *idx)]
        selected.append(out)
    return selected
