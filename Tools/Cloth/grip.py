"""Fit the imported gloves to the leather wrapping with rigid finger joints.

Solve once in the tangent frame, measure again on 81 positions along the
curved handle, then write pure rotations for UE. The wrists in this rig are
asymmetric, so each hand needs its own solve. Measures in mm until export.
"""

import argparse
from pathlib import Path

import numpy as np
from numba import njit
from scipy.optimize import least_squares
from scipy.spatial.transform import Rotation

root = Path(__file__).resolve().parents[2]
bind = Path(__file__).with_name("LarkBind.npz")
output = root / "Source/Petalwake/GloveFit.inl"
centre_x = 18.0
digits = ("Thumb", "Index", "Middle", "Ring", "Pinky")


def dataset(q, side):
    name = ("Left" if side < 0 else "Right") + "Hand"
    keys = [name] + [name + tip + str(j) for tip in digits for j in range(1, 5)]
    ix = [list(q["labels"]).index(token) for token in keys]
    centre = q["rest"][ix[0]]
    # Keep the wrist rigid for the initial solve. Use the live wrist and arm
    # transforms in the second measurement, where cuff weights also matter.
    influence = q["w"][:, ix].copy()
    active = influence.sum(1) > 0.50
    w = influence[active]
    w[:, 0] += 1.0 - w.sum(1)
    rest = (q["rest"][ix] - centre) * 1000.0
    points = (q["v"][active] - centre) * 1000.0
    j = np.argsort(-w, axis=1)[:, : int((w > 0.0000001).sum(1).max())]
    weights = np.take_along_axis(w, j, 1)
    return rest, points, j, weights


@njit(cache=True)
def cross(a, b):
    return np.array(
        (
            a[1] * b[2] - a[2] * b[1],
            a[2] * b[0] - a[0] * b[2],
            a[0] * b[1] - a[1] * b[0],
        )
    )


@njit(cache=True)
def unit(v):
    return v / np.sqrt(v[0] ** 2 + v[1] ** 2 + v[2] ** 2)


@njit(cache=True)
def swing(src, dst):
    x, y, z = cross(src, dst)
    m = np.array([[0.0, -z, y], [z, 0.0, -x], [-y, x, 0.0]])
    return np.eye(3) + m + (m @ m) / (1.0 + np.dot(src, dst))


@njit(cache=True)
def palm(params, side, rest):
    # The solver works in the canonical frame of the pads. cradle()
    # aims the index along the shaft after solving the finger joints.
    forward = unit(rest[17] - rest[5])
    down = rest[9] + rest[13]
    down = unit(down - forward * np.dot(forward, down))
    T = np.vstack((forward, -side * down, -side * cross(forward, down)))
    s, c = np.sin(params[2] * side), np.cos(params[2] * side)
    a, b = np.sin(params[3]), np.cos(params[3])
    h, k = np.sin(params[4] * side), np.cos(params[4] * side)
    T = np.array([[1.0, 0.0, 0.0], [0.0, c, -s], [0.0, s, c]]) @ T
    T = np.array([[b, 0.0, a], [0.0, 1.0, 0.0], [-a, 0.0, b]]) @ T
    return np.array([[k, -h, 0.0], [h, k, 0.0], [0.0, 0.0, 1.0]]) @ T


@njit(cache=True)
def place(params, side, rest):
    # Width and height of wrist, three orientation angles, three thumb
    # rolls, 4x3 finger flexions, five spreads, two thumb swings and three
    # thumb headings. Orient fore-to-little knuckles along the broom.
    # Terminal joints are inherited from the last articulated phalanx.
    joint = np.zeros((len(rest), 3))
    rot = np.zeros((len(rest), 3, 3))
    joint[0, 1] = params[0] * 100.0
    joint[0, 2] = params[1] * 100.0
    joint[0, 1] *= side
    rot[0] = palm(params, side, rest)
    for d in range(5):
        parent = 0
        start = d * 4 + 1
        for k in range(4):
            i = start + k
            joint[i] = joint[parent] + rot[parent] @ (rest[i] - rest[parent])
            if k == 3:
                rot[i] = rot[parent]
            elif d == 0:
                s, c = np.sin(params[5 + k] * side), np.cos(params[5 + k] * side)
                t = params[20] if k == 0 else params[25 + k - 1]
                w = params[27 + k]
                a, b = np.sin(t), np.cos(t)
                h, r = np.sin(w * side), np.cos(w * side)
                n = np.array([[1.0, 0.0, 0.0], [0.0, c, -s], [0.0, s, c]]) @ rot[parent]
                n = np.array([[b, 0.0, a], [0.0, 1.0, 0.0], [-a, 0.0, b]]) @ n
                rot[i] = np.array([[r, -h, 0.0], [h, r, 0.0], [0.0, 0.0, 1.0]]) @ n
            else:
                angle = params[5 + d * 3 + k]
                yaw = params[20 + d]
                c = np.cos(yaw)
                dst = np.array(
                    [np.sin(yaw), -side * c * np.cos(angle), -c * np.sin(angle)]
                )
                src = unit(rot[parent] @ (rest[i + 1] - rest[i]))
                rot[i] = swing(src, dst) @ rot[parent]
            parent = i
    return joint, rot


@njit(cache=True)
def pose(params, side, rest, points, joints, weights):
    centre, mat = place(params, side, rest)
    out = np.zeros_like(points)
    for i in range(len(points)):
        for k in range(joints.shape[1]):
            w = weights[i, k]
            if w < 1.0e-8:
                break
            ix = joints[i, k]
            for n in range(3):
                value = centre[ix, n]
                for a in range(3):
                    value += mat[ix, n, a] * (points[i, a] - rest[ix, a])
                out[i, n] += w * value
    return out, centre


def initial(side):
    return np.array(
        [
            (0.889 if side < 0.0 else 0.765),
            0.929,
            0.468,
            0.062,
            0.24,
            1.71,
            0.129,
            -0.56,
            1.04,
            1.54,
            2.02,
            1.15,
            1.69,
            2.17,
            1.12,
            1.63,
            2.15,
            1.12,
            1.59,
            2.1,
            -0.01,
            -0.047,
            -0.015,
            0.023,
            0.111,
            0.0,
            0.0,
            0.0,
            0.0,
            0.0,
        ]
    )


@njit(cache=True)
def residual(params, base, side, rest, points, joints, weights):
    q, c = pose(params, side, rest, points, joints, weights)
    loss = np.zeros(len(q) + 30 + 15 + 6 + 15 + 14)
    # Keep the facing against the handle, retain bend across the row
    # and oppose the thumb. The pad lies beyond the last joint in this
    # rig. Score both the pad and the whole skinned surface.
    thumb = np.zeros(3)
    counts = 0
    amin = np.full(6, 100.0)
    vmin = np.full(15, 100.0)
    pad = np.zeros(3)
    padcount = 0
    # Soft hinge for the whole glove, including the web at the thumb.
    for i in range(len(q)):
        y = q[i, 1]
        z = q[i, 2]
        depth = np.sqrt(y * y + z * z) - 37.0
        loss[i] = min(0.0, depth - 1.38) * 2.82
        j = joints[i, 0]
        if j == 3:
            thumb += q[i]
            counts += 1
            if points[i, 2] < rest[4, 2] - 19.0:
                pad += q[i]
                padcount += 1
        g = (j + 3) // 4
        amin[g] = min(amin[g], depth)
        if j:
            k = (g - 1) * 3 + min((j - 1) % 4, 2)
            vmin[k] = min(vmin[k], depth)
    n = len(q)
    for k in range(30):
        loss[n + k] = (params[k] - base[k]) * (
            54.0
            if k == 4
            else 36.0
            if k == 2
            else 15.0
            if k < 5
            else 5.3
            if k < 20
            else (11.0 if k == 20 else 17.0)
        )
    n += 30
    for d in range(1, 5):
        j = d * 3 + 5
        loss[n + d * 3] = (params[j + 1] - params[j] - 0.47) * 3.5
        loss[n + d * 3 + 1] = (params[j + 2] - params[j + 1] - 0.414) * 4.5
        loss[n + d * 3 + 2] = (params[j] - params[8]) * 4.3 if d > 1 else 0.0
    n += 15
    for g in range(6):
        loss[n + g] = (amin[g] - 1.0) * (2.85 if amin[g] < 1.0 else 1.3)
    n += 6
    for k in range(15):
        loss[n + k] = max(0.0, vmin[k] - (2.0 if k >= 2 else 9.0)) * (
            0.24 if k % 3 != 2 else 0.71
        )
    n += 15
    loss[n] = min(0.0, side * c[1, 1] - 39.0) * 0.37
    loss[n + 1] = (side * c[4, 1] - 55.0) * 0.391
    thumb /= counts
    loss[n + 2] = max(0.0, c[4, 2] - 24.0) * 0.41
    loss[n + 7] = (thumb[0] + 54.0) * 0.168
    loss[n + 8] = (side * thumb[1] - 54.0) * 0.576
    loss[n + 9] = (thumb[2] - 21.0) * 0.372
    if padcount:
        pad /= padcount
        loss[n + 11] = (side * pad[1] - 46.6) * 0.901
        loss[n + 12] = (pad[2] + 10.0) * 0.582
        loss[n + 13] = (pad[0] + 59.0) * 0.239
    loss[n + 10] = max(0.0, params[5] - 1.73) * 13.0
    for f in range(4):
        loss[n + f + 3] = max(0.0, c[8 + 4 * f, 2] + 5.0) * 0.27
    return loss


def solve(side, pack, verbose=True):
    init = initial(side)
    low = np.array(
        [0.275, 0.6, 0.11, -0.29, -0.32, 0.82, -0.811, -1.21]
        + [0.68, 1.12, 1.49] * 4
        + [-0.73]
        + [-0.28] * 4
        + [-0.36, -0.36, -0.64, -0.38, -0.33]
    )
    high = np.array(
        [1.02, 1.18, 0.79, 0.26, 0.41, 2.04, 0.91, 0.27]
        + [1.72, 2.45, 2.998] * 4
        + [0.66]
        + [0.28] * 4
        + [0.38, 0.38, 0.64, 0.38, 0.33]
    )
    r = least_squares(
        residual,
        init,
        args=(init, side, *pack),
        bounds=(low, high),
        max_nfev=96,
        ftol=1e-7,
        xtol=1e-7,
        diff_step=2.0e-4,
    )
    q, links = pose(r.x, side, *pack)
    signed = np.linalg.norm(q[:, 1:], axis=1) - 37
    group = (pack[2][:, 0] + 3) // 4
    if verbose:
        print(side, "iterations", r.nfev, "cost", round(r.cost, 3), r.message)
        print(np.round(r.x, 3))
        print("min 1% 10% 50% 95% / inside")
        for g, label in enumerate(("palm",) + digits):
            ds = signed[group == g]
            print(
                label,
                np.round(np.percentile(ds, [0, 1, 10, 50, 95]), 2),
                len(ds[ds < 0]),
            )
        print("joints", np.rint(links).astype(int).tolist())
    return r.x


def smooth(a):
    a = a.clip(0, 1)
    return a * a * (3 - 2 * a)


def shaft(x):
    return np.stack(
        [
            x,
            0.012 * np.sin(x * 4),
            0.011 * np.cos(6 * x) + 0.113 * smooth((x - 0.014) / 0.326),
        ],
        -1,
    )


def gap(q):
    t = q[..., 0].copy()
    for k in range(2):
        D = (shaft(t + 0.0001) - shaft(t - 0.0001)) / 0.0002
        t += np.sum((q - shaft(t)) * D, axis=-1) / np.sum(D * D, -1)
    return np.linalg.norm(q - shaft(t), axis=-1) - 0.037


def frame(x):
    x = np.asarray(x)
    t = shaft(x + 0.029) - shaft(x - 0.029)
    t = t / np.linalg.norm(t, axis=-1, keepdims=True)
    u = np.cross([0.0, 0.0, 1.0], t)
    u /= np.linalg.norm(u, axis=-1, keepdims=True)
    return np.stack([t, u, np.cross(t, u)], -2)


def cradle(points, group, side):
    """Turn the closed fist palm up, then seat it along the curved grip.

    This is a proper rotation, preserving chirality and thumb opposition.
    Roll around the handle just enough that the wrist can leave the
    underside on the rider's side, with the fingers curling up the far side.
    Then optimise small lateral, vertical and angular corrections against
    the actual bend, using a separate, denser validation sweep in bake().
    """
    lift = Rotation.from_rotvec([side * 0.936, 0.0, 0.0]).as_matrix()
    turn = lift @ np.diag([-1.0, 1.0, -1.0])
    samples = 0.347 + side * 0.052 - np.linspace(-0.054, 0.045, 13)
    frames, path = frame(samples), shaft(samples)[:, None, :]
    inside = np.linalg.norm(points[:, 1:], axis=1) < 48.0
    pads = points[inside] @ turn.T
    contact = [group[inside] == k for k in range(6)]

    def adjust(x):
        roll = Rotation.from_rotvec([0.0, x[2] * 0.01, x[3] * 0.01]).as_matrix()
        return roll, np.array([0.0, x[0], x[1]])

    def score(x):
        tilt, shift = adjust(x)
        posed = (pads @ tilt.T + shift) * 0.001
        clear = gap(posed @ frames + path) * 1000.0
        patch = np.stack([np.min(clear[:, mask], axis=1) for mask in contact])
        return np.r_[
            np.minimum(0.0, patch - 0.38).ravel() * 5.0,
            np.maximum(0.0, patch - 3.62).ravel() * 3.0,
            (patch.mean(1) - 1.59) * 0.7,
            x[:2] * 0.135,
            x[2:] * 0.07,
        ]

    correction = least_squares(
        score,
        [0.01, -1.0, 0.47, 0.3],
        bounds=([-6.0, -6.0, -8.0, -8.0], [6.0, 6.0, 8.0, 8.0]),
        max_nfev=28,
        ftol=1.0e-6,
    )
    tilt, offset = adjust(correction.x)
    return tilt @ turn, offset


def bake(fbx, side, verbose):
    pack = dataset(fbx, side)
    params = solve(side, pack, verbose=verbose)
    centres, rotations = place(params, side, pack[0])
    points, _ = pose(params, side, *pack)
    points[:, 0] += centre_x
    centres[:, 0] += centre_x
    group = (pack[2][:, 0] + 3) // 4
    turn, shift = cradle(points, group, side)
    points = points @ turn.T + shift
    centres = centres @ turn.T + shift
    rotations = turn @ rotations
    back = -side * np.cross(centres[9] - centres[0], centres[5] - centres[17])
    if (
        back[2] > -0.80 * np.linalg.norm(back)
        or centres[9, 2] > -48.0
        or centres[5, 0] < centres[17, 0]
    ):
        raise ValueError("Palm must support from below with the thumb forward")
    x = 0.347 + side * 0.052 - np.linspace(-0.054, 0.045, 81)
    wrapped = points * 0.001 @ frame(x) + shaft(x)[:, None, :]
    clear = gap(wrapped) * 1.0e3
    patch = np.stack([np.min(clear[:, group == g], axis=1) for g in range(6)])
    print(
        ("Left" if side < 0.0 else "Right"),
        len(points),
        "samples on 81 bends. Palm and thumb to pinky, closest to furthest grip (mm)",
    )
    print(np.round(np.stack([patch.min(1), patch.max(1)]), 2))
    if np.min(patch) < 0.0 or np.max(patch) > 4.0:
        raise ValueError("Grip fit out of tolerance")
    selected = [0] + [1 + d * 4 + k for d in range(5) for k in range(3)]
    turns = Rotation.from_matrix(rotations[selected]).as_quat()
    turns[turns[:, 3] < 0] *= -1.0

    def vec(v):
        return "{" + ", ".join(f"{c:.10f}" for c in v) + "}"

    rows = ["    {", "        " + vec(centres[0] * 0.001) + ",", "        {"]
    for i, q in enumerate(turns):
        line = "            " + vec(q) + ","
        if i == 0:
            line += " // wrist"
        elif (i - 1) % 3 == 0:
            line += " // " + digits[(i - 1) // 3]
        rows.append(line)
    return rows + ["        },", "    },"]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true")
    parser.add_argument("--verbose", action="store_true")
    args = parser.parse_args()
    fbx = np.load(bind)
    lines = [
        "// Underhand. Generated by Tools/Cloth/grip.py. Metres and component-space XYZW rotations.",
        "inline const Grasp Gloves[2] = {",
    ]
    for sign in (-1.0, 1.0):
        lines.extend(bake(fbx, sign, args.verbose))
    lines += ["};", ""]
    data = "\n".join(lines)
    if args.check:
        if output.read_text() != data:
            raise SystemExit(f"Stale glove pattern in {output}")
    else:
        output.write_text(data)


if __name__ == "__main__":
    main()
