"""Skin Lark with the unedited AnyMove FK. Use studio.py to see the result.

All coordinates in metres. bind.py groups the courier's skin onto a 20-bone
skeleton (which has no individual finger tracks) after two arm adjustments.
Undo the change of basis and put back exactly that bind. No IK, limits,
filtering, contact passes, foot-height edits, speed changes or control offsets.
"""

import argparse
import sys
from pathlib import Path

import numpy as np
from bake import AXES, HERE, SIDES, Take
from scipy.spatial.transform import Rotation

sys.path.insert(0, str(HERE.parent / "Cloth"))
from body import BIND, skin


def raw_pose(take, mesh):
    labels = list(mesh["labels"])
    pivot = dict(zip(labels, mesh["rest"]))
    parent = {
        "Hips": ("pelvis", "pelvis"),
        "Spine": ("pelvis", "pelvis"),
        "Spine1": ("spine", "waist"),
        "Spine2": ("torso", "chest"),
        "Neck": ("nape", "neck"),
    }
    identity = np.eye(3)
    relax = {}
    for side, tag in SIDES:
        sign = 1 if side == "Left" else -1
        a = Rotation.from_euler("x", 6, degrees=True) * Rotation.from_euler(
            "y", 12 * sign, degrees=True
        )
        f = Rotation.from_euler("x", -10, degrees=True) * a
        relax["upperarm" + tag] = AXES @ a.as_matrix() @ AXES.T
        relax["forearm" + tag] = relax["hand" + tag] = AXES @ f.as_matrix() @ AXES.T
        for key, bone, joint in [
            ("Shoulder", "clavicle", "scap"),
            ("Arm", "upperarm", "shoulder"),
            ("ForeArm", "forearm", "elbow"),
            ("Hand", "hand", "wrist"),
            ("UpLeg", "thigh", "hip"),
            ("Leg", "shin", "knee"),
            ("Foot", "hpaw", "hpaw"),
        ]:
            parent[side + key] = (bone + tag, joint + tag)
    transforms = np.empty((take.n, len(labels), 4, 3))
    for j, label in enumerate(labels):
        key = label
        for side, tag in SIDES:
            if label.startswith(side + "Hand"):
                key = side + "Hand"
            if label.startswith(side + "Toe"):
                key = side + "Foot"
        # The split face groups are carried by the skull in the solve.
        if key not in parent:
            key = "Head"
            parent[key] = ("skull", "head")
        bone, joint = parent[key]
        turn = take.rotations[bone] @ relax.get(bone, identity)
        transforms[:, j, :3] = turn.transpose(0, 2, 1)
        transforms[:, j, 3] = take.joints[joint] - turn @ pivot[key]
    errors = {}
    for side, tag in SIDES:
        for key, child, joint in [
            ("UpLeg", "Leg", "knee"),
            ("Leg", "Foot", "hpaw"),
            ("Foot", "ToeBase", "htoe"),
            ("Arm", "ForeArm", "elbow"),
            ("ForeArm", "Hand", "wrist"),
            ("Hand", "HandMiddle3", "ftoe"),
        ]:
            p = transforms[:, labels.index(side + key)]
            tip = np.r_[pivot[side + child], 1.0] @ p
            errors[side + child] = float(
                np.max(np.linalg.norm(tip - take.joints[joint + tag], axis=-1))
            )
    if max(errors.values()) > 0.00018:
        raise ValueError(f"Bind did not reproduce solved joints {errors}")
    print(f"Max downstream joint error {max(errors.values()) * 1000:.4f} mm")
    return transforms


def export(out, name):
    take = Take(HERE / "Records" / "lark" / (name + ".json"))
    mesh = np.load(BIND)
    transforms = raw_pose(take, mesh)
    w = mesh["w"]
    joints = np.argsort(-w, axis=1)[:, : (w > 0).sum(axis=1).max()].copy()
    values = np.take_along_axis(w, joints, axis=1)
    out.mkdir(parents=True, exist_ok=True)
    xyz = np.lib.format.open_memmap(
        out / "walk.npy", mode="w+", dtype="<f4", shape=(take.n, len(w), 3)
    )
    for i, pose in enumerate(transforms):
        xyz[i] = skin(mesh["v"], joints, values, pose)
    xyz.flush()
    np.save(out / "transforms.npy", transforms)
    print("Height limits", xyz[:, :, 2].min(), xyz[:, :, 2].max())
    print("Reprojection (px)", take.reprojection)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("out", type=Path)
    parser.add_argument("--clip", default="stroll")
    args = parser.parse_args()
    export(args.out, args.clip)
