"""Headless regression tests for hand registration, handedness and fallback.

No landmark network or test footage required. Generate both cameras from
known joint angles with nuisance wrist rotation, motion and input noise.
Run with the same Python used to bake the body animation.
"""

import unittest
from pathlib import Path
from tempfile import TemporaryDirectory
from types import SimpleNamespace

import numpy as np
from finger_bake import angles, consensus, fit, observe, stereo, unit
from hand_crops import rig_guides, select
from scipy.spatial.transform import Rotation


def sequence(noise=0.0):
    rng = np.random.default_rng(380)
    frames = 108
    beat = np.arange(frames) * np.pi / 27.0
    palm = np.zeros((frames, 2, 21, 3))
    thumb = np.array(
        [[5.0, 1.0, -9.0], [9.0, 2.0, -13.0], [13.0, 4.0, -17.0], [16.0, 5.0, -21.0]]
    )
    palm[:, :, 1:5] = thumb
    for f, x in enumerate([8.0, 2.0, -4.0, -10.0]):
        root = 5 + 4 * f
        palm[:, :, root] = np.array([x, 0.0, -25.0])
        axis = unit(palm[:, :, root])
        base = 0.247 + 0.085 * np.sin(beat - 0.19 * f)
        hinge = 0.289 + 0.129 * np.sin(beat + 0.14 * f)
        for j, scale in enumerate([0.0, 1.0, 1.57]):
            a = (base + scale * hinge)[:, None, None]
            palm[:, :, root + j + 1] = palm[:, :, root + j] + (10 - j * 2.0) * (
                axis * np.cos(a) + np.array([0.0, 1.0, 0.0]) * np.sin(a)
            )
    palm[:, 1, :, 1] *= -1.0
    rot = Rotation.from_euler(
        "zx", np.stack([0.72 + 0.38 * np.sin(beat), 0.24 * np.cos(beat)], axis=1)
    ).as_matrix()
    p = np.einsum("tij,tskj->tski", rot, palm)
    xy = np.zeros((frames, 2, 2, 21, 3))
    xy[:, :, 0, :, 0] = 260.0 - p[..., 1]
    xy[:, :, 1, :, 0] = 752.0 + p[..., 0]
    xy[:, :, :, :, 1] = 376.0 - p[:, :, None, :, 2]
    pred = xy[:, :, :, [0, 11], :2].copy()
    xy += rng.normal(0.0, noise, xy.shape)
    # Give both monocular depths fictitious, incompatible values. They
    # must have no influence on a calibrated orthographic reconstruction.
    xy[..., 2] = rng.normal(0.0, 271.0, xy[..., 2].shape)
    source = {
        "points": xy,
        "predicted": pred,
        "size": np.array([1024, 576]),
        "present": np.full(xy.shape[:3], 0.96),
        "owned": np.ones(xy.shape[:-1]),
        "handed": np.full(xy.shape[:3], 0.88),
        "pair": np.ones(xy.shape[:2], dtype=bool),
    }
    return source, p


class GuideTests(unittest.TestCase):
    def test_middle_joint_does_not_change_solve(self):
        motion = np.array([[0.4, 0.2, 0.6], [0.45, 0.22, 0.6]])
        wrist = motion.copy()
        x = np.array([1.0, 0.0, 0.0])
        rig = SimpleNamespace(
            role="model",
            rest={
                "wrist_L": 0 * x,
                "ftoe_L": x * 0.102,
                "wrist_R": 0 * x,
                "ftoe_R": x * 0.164,
            },
            joints={
                "wrist_L": wrist,
                "ftoe_L": wrist + x * 0.102,
                "wrist_R": wrist,
                "ftoe_R": wrist - x * 0.164,
            },
        )
        with TemporaryDirectory() as work:
            folder = Path(work)
            np.savez(
                folder / "ModelBind.npz",
                labels=["LeftHand", "LeftHandMiddle3"],
                rest=np.array([[0.0, 0.0, 0.0], [0.0, -0.179, 0.0]]),
            )
            new, meta = rig_guides(rig, (("Left", "_L"), ("Right", "_R")), folder)
        self.assertEqual(meta["left_mm"], 179)
        np.testing.assert_allclose(new["ftoe_L"], motion + x * 0.179)
        np.testing.assert_allclose(rig.joints["ftoe_L"], motion + x * 0.102)
        for key in ("wrist_L", "wrist_R", "ftoe_R"):
            np.testing.assert_array_equal(rig.joints[key], new[key])

    def test_scale_is_local_but_shared_between_mirror_passes(self):
        levels = []
        for i in range(3):
            pair = [sequence()[0], sequence()[0]]
            for j, p in enumerate(pair):
                p["world"] = np.full_like(p["points"], 2 * i + j)
            levels.append(pair)
        levels[0][1]["points"][:32, 0, 1, :, 0] += 21.0
        levels[1][0]["present"][:32, 0, 1] = 0.0
        levels[0][0]["owned"][:32, 1, 0] = 0.0
        for pair in levels:
            for p in pair:
                p["points"][65:, 0, 0] = np.nan
                p["present"][65:, 0, 0] = 0.0
        a, b = select(levels)
        self.assertTrue((a["world"][:32, 0, 1] == 4).all())
        self.assertTrue((b["world"][:32, 0, 1] == 5).all())
        self.assertTrue((a["world"][:32, 1, 0] == 2).all())
        self.assertFalse(a["world"][:64, 0, 0].any())
        np.testing.assert_array_equal(a["proposal"], b["proposal"])
        self.assertFalse(a["present"][65:, 0, 0].any())
        self.assertTrue(np.isnan(b["points"][65:, 0, 0]).all())
        levels[0][1]["predicted"][4, 1, 0, 0] += 8.0
        with self.assertRaises(ValueError):
            select(levels)


class StereoTests(unittest.TestCase):
    def test_basis_and_joints(self):
        source, truth = sequence()
        np.testing.assert_allclose(stereo(source["points"]), truth, atol=1.0e-9)
        palm, reliability, paired, spread = observe(source)
        self.assertTrue(np.all(paired))
        self.assertGreater(reliability.min(), 0.9)
        self.assertLess(spread.max(), 1.0e-10)
        f, _ = angles(palm)
        t = np.arange(len(f)) * np.pi / 27.0
        for side in [0, 1]:
            np.testing.assert_allclose(
                f[:, side, 1, 0], 0.247 + 0.085 * np.sin(t), atol=1.0e-9
            )
            np.testing.assert_allclose(
                f[:, side, 1, 1], 0.289 + 0.129 * np.sin(t), atol=1.0e-9
            )

    def test_reflection(self):
        first, _ = sequence()
        other, _ = sequence()
        # The two passes are registered before merging. Moving just
        # the pinky on one camera should silence only that digit.
        other["points"][:, 0, 1, 17:, 0] += 9.0
        other["present"][:, 1, 1] = 0.0
        combined = consensus(first, other)
        self.assertFalse(combined["stable"][:, 0].any())
        curves, *_ = fit(combined)
        self.assertFalse(curves[:, 0, 4].any())
        self.assertGreater(curves[:, 0, 1, 2].mean(), 0.35)
        self.assertFalse(curves[:, 1].any())
        # A one-frame offset invalidates the whole comparison.
        other["predicted"] = np.roll(other["predicted"], 1, axis=0)
        with self.assertRaisesRegex(ValueError, "wrist timelines"):
            consensus(first, other)

    def test_conflicting_or_missing(self):
        source, _ = sequence()
        source["points"][:34, 0, 0, :, 1] += 18.0
        source["owned"][34:70, 0, 1] = 0.1
        source["present"][70:, 0, 1] = 0.05
        source["points"][:20, 1, 0] = np.nan
        baked, used, _, _ = fit(source)
        self.assertFalse(used[:, 0].any())
        self.assertFalse(baked[:, 0].any())
        self.assertFalse(baked[:14, 1].any())
        self.assertTrue(np.isfinite(baked).all())
        self.assertGreater(baked[-1, 1, 1, 2], 0.65)

    def test_singleton_and_lost_digit(self):
        source, _ = sequence()
        source["owned"][:, 1, 1, 17:] = 0.0
        source["present"][:, 0] = 0.0
        source["present"][7, 0] = 0.98
        curves, *_ = fit(source)
        self.assertFalse(curves[:, 0].any())
        self.assertFalse(curves[:, 1, 4].any())
        self.assertGreater(curves[:, 1, 2, 2].mean(), 0.5)

    def test_noise_and_drift(self):
        source, _ = sequence(noise=0.48)
        curves, *_ = fit(source)
        for side in [0, 1]:
            f = curves[5:-5, side, 1]
            self.assertGreater(f[:, 2].mean(), 0.43)
            expected = 0.247 + 0.085 * np.sin(
                np.arange(5, len(curves) - 5) * np.pi / 27.0
            )
            self.assertLess(abs(f[:, 0] / f[:, 2] - expected).mean(), 0.060)
        # Different wrist, same camera and pigment.
        source["points"][:, :, 0, :, 0] += 23.0
        self.assertFalse(fit(source)[0].any())


if __name__ == "__main__":
    unittest.main()
