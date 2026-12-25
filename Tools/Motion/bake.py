"""Resample the two-view solves into a little-endian, random-access motion bank.

The original animation is recorded at 24 Hz. Leave the timing intact. The
game samples at fractional frame numbers, re-times each gesture at contact
and blends multiple clips while keeping the broom, hands and soles attached.
No Python, skeleton reader or motion model is needed by the packaged game.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import struct
import zlib
from pathlib import Path

import numpy as np
from finger_bake import CHANNELS, VERSION
from hand_crops import FORMS, WIDTHS
from scipy.ndimage import gaussian_filter1d
from scipy.spatial.transform import Rotation

HERE = Path(__file__).resolve().parent
PROJECT = HERE.parents[1]
OUTPUT = PROJECT / "Content/Valley/Acting.pwv"
INCLUDE = PROJECT / "Source/Petalwake/ActingData.inl"
INVENTORY = HERE / "Clips.json"
# Coordinates after FBX import with the same front-axis conversion as
# Tools/Characters/prepare.py. This change of basis includes a reflection.
AXES = np.array([[0.0, -1.0, 0.0], [-1.0, 0.0, 0.0], [0.0, 0.0, 1.0]])
SCALE = 8192
SIDES = (("Left", "_L"), ("Right", "_R"))


def unit(v):
    return v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1.0e-8)


def apply(r, v):
    return (r @ v[..., None]).squeeze(-1)


def delta_angles(rotation):
    # Only the torso, head and shoes use log rotations. Long chains like
    # the tail stay in component space to avoid wrapping at a half turn.
    return Rotation.from_matrix(rotation).as_rotvec()


def sleeve_basis(side):
    # bind.py relaxes the source actor's arm and then the forearm, both
    # around world axes. Bring the component rotations back to the game
    # bind as well as the joint positions. This preserves twist even on
    # nearly straight limbs, where a bend pole alone is ambiguous.
    sign = 1 if side == "Left" else -1
    arm = Rotation.from_euler("x", 6, degrees=True) * Rotation.from_euler(
        "y", 12 * sign, degrees=True
    )
    fore = Rotation.from_euler("x", -10, degrees=True) * arm
    return AXES @ arm.as_matrix() @ AXES.T, AXES @ fore.as_matrix() @ AXES.T


class Take:
    def __init__(self, path):
        self.path = path
        self.role = path.parent.name
        self.name = self.role.title() + path.stem.title()
        bind = json.loads((HERE / "Rigs" / self.role / "bind.json").read_text())
        rig = json.loads((HERE / "Rigs" / self.role / "rig_info.json").read_text())
        source = json.loads(path.read_text())
        self.fps = int(source["fps"])
        self.reprojection = source["reproj_px"]
        self.disparity = source["sync"]["mean_height_gap_px"]
        assert self.fps == source["fps"] == 24
        assert source["bones"] == [b["name"] for b in rig["bones"]]
        assert source["joint_names"] == [k["name"] for k in rig["keypoints"]]
        scale = bind["scale"]
        self.rest = {k: AXES @ np.array(v) / scale for k, v in bind["joints"].items()}
        positions = np.array(source["joints"]) @ AXES.T / scale
        self.n = len(positions)
        self.joints = dict(zip(source["joint_names"], positions.transpose(1, 0, 2)))

        # Rebuild the actual FK before dropping the Blender-local axes.
        # The root quaternion is local to the root bone, not to the stage.
        q = Rotation.from_quat(source["root_quat"], scalar_first=True).as_matrix()
        eulers = np.asarray(source["euler"])
        bones = rig["bones"]
        self.rotations = {}
        shifts = {}
        for j, b in enumerate(bones):
            basis = np.array(b["matrix_local"])[:3, :3]
            parent = b["parent"]
            assert parent < j
            spin = (
                q
                if parent < 0
                else Rotation.from_euler("xyz", eulers[:, j]).as_matrix()
            )
            change = AXES @ basis @ spin @ basis.T @ AXES.T
            if parent < 0:
                offset = np.array(source["trans"]) @ AXES.T / scale
            else:
                k = bones[parent]["name"]
                pivot = self.rest[b["head_joint"]]
                offset = shifts[k] + apply(self.rotations[k] - np.eye(3), pivot)
                change = self.rotations[k] @ change
            self.rotations[b["name"]] = change
            shifts[b["name"]] = offset - apply(
                change - np.eye(3), self.rest[b["head_joint"]]
            )
        residuals = []
        for entry in rig["keypoints"]:
            name = entry["name"]
            index = bones[entry["bone"]]["name"]
            pred = shifts[index] + apply(self.rotations[index], self.rest[name])
            residuals.append(np.linalg.norm(pred - self.joints[name], axis=1))
        self.fk_error = float(np.max(residuals))
        if self.fk_error > 0.00018:
            raise ValueError(
                f"{path} joint reconstruction disagrees by {self.fk_error} m"
            )

    def fingertips(self):
        # Landmark fitting is an offline, opt-in extension. Missing takes
        # and obscured digits retain the full existing gameplay pose.
        shape = (self.n, 2, len(CHANNELS), 3)
        path = HERE / "Fingers" / self.role / (self.path.stem + ".npz")
        if not path.exists():
            return np.zeros(shape)
        with np.load(path, allow_pickle=False) as clip:
            data = clip["tracks"]
            meta = json.loads(str(clip["metadata"]))
            signature = hashlib.sha256(self.path.read_bytes()).hexdigest()
            crop = meta.get("crop")
            if crop:
                if (
                    tuple(crop["widths"]) != WIDTHS
                    or sum(crop["choice_count"]) != 4 * self.n
                ):
                    raise ValueError(f"Invalid hand proposals for {path}")
                if "bind" in crop:
                    bind = FORMS / (self.role.title() + "Bind.npz")
                    if (
                        crop["bind"] != bind.name
                        or hashlib.sha256(bind.read_bytes()).hexdigest()
                        != crop["bind_sha256"]
                    ):
                        raise ValueError(f"Recalibrate hand length for {path}")
            if (
                int(clip["version"]) != VERSION
                or tuple(clip["channels"]) != CHANNELS
                or data.shape != shape
                or meta["solve"] != signature
                or not np.isfinite(data).all()
                or np.any(data[..., 2] < 0.0)
                or np.any(data[..., 2] > 0.781)
                or np.any(abs(data[..., :2]) > data[..., 2:3] + 1.0e-6)
            ):
                raise ValueError(f"{path} needs a new two-view fit")
        self.finger_report = dict(
            file=str(path.relative_to(HERE)),
            sha256=hashlib.sha256(path.read_bytes()).hexdigest(),
            **meta,
        )
        return data

    def human(self):
        p = self.joints
        r = self.rest
        rot = self.rotations
        # Hips and shoulders are the two attachment frames used by the
        # deforming collarbones and pack. Preserve offsets specific to each
        # actor. The importer uses the midpoint between femoral heads.
        centre = (p["hip_L"] + p["hip_R"]) * 0.5
        start = (r["hip_L"] + r["hip_R"]) * 0.5
        tracks = {
            "Shift": (centre - start) / start[2],
            "Pelvis": delta_angles(rot["pelvis"]),
            "Abdomen": delta_angles(rot["spine"]),
            "Trunk": delta_angles(rot["torso"]),
            "Look": delta_angles(rot["skull"]),
            "Neck": delta_angles(rot["nape"]),
            "Lean": (p["neck"] - centre - (r["neck"] - start)) / start[2],
        }
        fingers = self.fingertips()
        for i, (side, suffix) in enumerate(SIDES):

            def point(name, suffix=suffix):
                return p[name + suffix]

            def length(a, b, suffix=suffix):
                return np.linalg.norm(r[a + suffix] - r[b + suffix])

            upper, lower = sleeve_basis(side)
            reach = length("shoulder", "elbow") + length("elbow", "wrist")
            stride = length("hip", "knee") + length("knee", "hpaw")
            # Directions (bend poles) and reach ratios work on all seven
            # villagers. Retarget wrists and soles using measured proportions.
            collar = (
                point("shoulder")
                - p["neck"]
                - apply(rot["torso"], r["shoulder" + suffix] - r["neck"])
            )
            tracks.update(
                {
                    side + "Shoulder": collar / reach,
                    side + "Elbow": (point("elbow") - point("shoulder")) / reach,
                    side + "Wrist": (point("wrist") - point("shoulder")) / reach,
                    side + "Fingers": unit(point("ftoe") - point("wrist")),
                    side + "Knee": (point("knee") - point("hip")) / stride,
                    side + "Ankle": (point("hpaw") - point("hip")) / stride,
                    side + "Foot": delta_angles(rot["hpaw" + suffix]),
                    side + "Toe": (point("htoe") - point("hip")) / stride,
                    side + "ArmTurn": delta_angles(rot["upperarm" + suffix] @ upper),
                    side + "ElbowTurn": delta_angles(rot["forearm" + suffix] @ lower),
                    side + "HandTurn": delta_angles(rot["hand" + suffix] @ lower),
                    side + "ThighTurn": delta_angles(rot["thigh" + suffix]),
                    side + "ShinTurn": delta_angles(rot["shin" + suffix]),
                }
            )
            for k, key in enumerate(CHANNELS):
                tracks[side + key] = fingers[:, i, k]
        return tracks

    def kitten(self):
        # Centre Pip over the four resting paws. The fitted toe tips can
        # slip on a featureless studio floor. Keep their relative timing
        # but constrain actual contacts to the saddle or floor at runtime.
        p = self.joints
        r = self.rest
        centre = sum([r[k + s] for _, s in SIDES for k in ("fpaw", "hpaw")]) * 0.25
        centre[2] = 0.0
        tracks = {}
        for key in ["pelvis", "back", "chest", "neck", "head", "nose"] + [
            f"t{i}" for i in range(6)
        ]:
            tracks[key.title()] = p[key] - centre
        for key in ["pelvis", "spine", "cervical", "skull"]:
            tracks[key.title() + "Turn"] = delta_angles(self.rotations[key])
        for side, s in SIDES:
            for key in [
                "shoulder",
                "elbow",
                "wrist",
                "fpaw",
                "hip",
                "knee",
                "hock",
                "hpaw",
            ]:
                tracks[side + key.title()] = p[key + s] - centre
        return tracks

    def encode(self):
        tracks = self.kitten() if self.role == "pip" else self.human()
        values = np.stack(list(tracks.values()), axis=1)
        self.keys = list(tracks)
        assert values.shape == (self.n, len(tracks), 3) and np.isfinite(values).all()
        # Suppress sub-pixel reader jitter without adding lag between
        # opposite limbs. Keep short running strides and ear flicks crisp.
        sigma = (
            0.77
            if self.path.stem in ("run", "jog", "dash", "trot", "spring", "alight")
            else 1.053
        )
        # This solve is already smooth. A second low-pass filter pulls
        # extended knees and elbows back in, shortening the stride.
        out = (
            values
            if self.name in ("LarkStroll", "LarkGallop")
            else gaussian_filter1d(values, sigma, mode="nearest", axis=0)
        )
        # The confidence envelope has already been filtered with
        # visibility weights. Preserve zeros adjacent to an occlusion.
        if self.role != "pip":
            for j, key in enumerate(self.keys):
                if key.endswith(CHANNELS):
                    out[:, j] = values[:, j]
        if np.max(abs(out)) >= 3.999:
            raise ValueError(f"{self.name} exceeds signed 16-bit range")
        codes = np.rint(out * SCALE).astype("<i2")
        assert np.max(abs(out - codes.astype(np.float64) / SCALE)) <= 0.501 / SCALE
        return codes.tobytes()


# These first attempts drifted in the side view. Keep the films and
# measurements with the project so the selection remains reproducible.
REJECTED = {"LarkRun", "LarkStoop", "LarkVault", "PipSettle"}


def encode():
    frames = bytearray()
    assets = []
    keys = {}
    rows = []
    for path in sorted(HERE.glob("Records/*/*.json")):
        take = Take(path)
        if take.name in REJECTED:
            continue
        if (
            take.reprojection["side"] > 13
            or take.disparity > 12
            or take.reprojection["front_x_only"] > 6
        ):
            raise ValueError(f"{take.name} needs review of the registration")
        kind = "Kitten" if take.role == "pip" else "Human"
        payload = take.encode()
        assert keys.setdefault(kind, take.keys) == take.keys
        rows.append((take.name, kind, len(frames) // 2, take.n, take.fps))
        frames.extend(payload)
        assets.append(
            {
                "cue": take.name,
                "frames": take.n,
                "rate": take.fps,
                "role": take.role,
                "source": str(path.relative_to(HERE)),
                **(
                    {"fingers": take.finger_report}
                    if hasattr(take, "finger_report")
                    else {}
                ),
                "sha256": hashlib.sha256(path.read_bytes()).hexdigest(),
                "reprojection_px": take.reprojection,
                "height_gap_px": take.disparity,
                "fk_error_mm": round(take.fk_error * 1000, 5),
            }
        )
    # Bind the channel map and the binary together so a cooked app won't
    # play bytes for the wrong take if only one file is ever updated.
    schema = json.dumps([rows, keys], sort_keys=True).encode()
    data = (
        b"ACT1"
        + struct.pack("<III", zlib.crc32(schema), len(frames), zlib.crc32(frames))
        + frames
    )
    manifest = {
        "schema": 1,
        "bytes": len(data),
        "sha256": hashlib.sha256(data).hexdigest(),
        "clips": assets,
    }
    head = [
        "// Generated by Tools/Motion/bake.py. Edit the source solves and re-bake together.",
        "namespace Acting",
        "{",
        f"inline constexpr uint32 Schema = 0x{zlib.crc32(schema):08x}u;",
        f"inline constexpr double Precision = 1. / {SCALE}.;",
    ]

    def enum(name, entries):
        head.extend(
            [
                f"enum class {name} : uint8",
                "{",
                *[f"    {k}," for k in entries],
                "    Count",
                "};",
            ]
        )

    enum("Cue", [r[0] for r in rows])
    for kind in ["Human", "Kitten"]:
        enum(kind, keys[kind])
    head.extend(
        [
            "struct Take",
            "{",
            "    int32 Offset, Frames, Rate, Tracks;",
            "    bool Feline;",
            "};",
            "inline constexpr Take Library[] = {",
        ]
    )
    for cue, kind, offset, count, fps in rows:
        cat = "true" if kind == "Kitten" else "false"
        head.append(
            f"    {{{offset}, {count}, {fps}, int({kind}::Count), {cat}}}, // {cue}"
        )
    head.extend(
        [
            "};",
            "static_assert(UE_ARRAY_COUNT(Library) == int(Cue::Count));",
            "} // namespace Acting",
            "",
        ]
    )
    return {
        OUTPUT: bytes(data),
        INCLUDE: "\n".join(head).encode(),
        INVENTORY: (json.dumps(manifest, indent=2) + "\n").encode(),
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--check",
        action="store_true",
        help="check the built files without changing them",
    )
    args = parser.parse_args()
    for path, data in encode().items():
        if path.is_file() and path.read_bytes() == data:
            status = "Verified"
        elif args.check:
            raise RuntimeError(f"Baked motion is stale: {path}")
        else:
            path.write_bytes(data)
            status = "Baked"
        print(f"{status} {path.relative_to(PROJECT)} ({len(data)} bytes)")


if __name__ == "__main__":
    main()
