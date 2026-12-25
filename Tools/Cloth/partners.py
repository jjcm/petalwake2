"""Check the high five with both FBX skins placed in the same moving frame.

The softest part of the pad is some distance from the foot joint. A wrist
to joint measurement would also miss a palm facing the wrong way.
"""

import argparse
import json
from pathlib import Path

import numpy as np
from body import BIND, scan, skin, source, tree
from numba import njit, prange
from sleeves import load, prepare


@njit(cache=True)
def surface_gap(p, points, triangles, faces, limit):
    # Two edges can meet in the interiors of two triangles. Use the
    # full BVH test for intersections. This additional distance is a
    # conservative upper bound on the min separation of the surfaces.
    best = limit * limit
    for group in faces:
        corners = triangles[group]
        u, a, b = corners[0], corners[1] - corners[0], corners[2] - corners[0]
        aa, ab, bb = a @ a, a @ b, b @ b
        det = aa * bb - ab * ab
        if det < 1.0e-20:
            continue
        radius = (np.sqrt(best) + np.sqrt(max(aa, bb))) ** 2
        for i in points:
            dx, dy, dz = p[i, 0] - u[0], p[i, 1] - u[1], p[i, 2] - u[2]
            if dx * dx + dy * dy + dz * dz > radius:
                continue
            x, y = dx * a[0] + dy * a[1] + dz * a[2], dx * b[0] + dy * b[1] + dz * b[2]
            s, r = (bb * x - ab * y) / det, (aa * y - ab * x) / det
            if s >= 0 and r >= 0 and s + r <= 1:
                best = min(
                    best,
                    (dx - s * a[0] - r * b[0]) ** 2
                    + (dy - s * a[1] - r * b[1]) ** 2
                    + (dz - s * a[2] - r * b[2]) ** 2,
                )
            else:
                for k in range(3):
                    origin = corners[k]
                    edge = corners[(k + 1) % 3] - origin
                    ray = p[i] - origin
                    along = max(0.0, min(1.0, (edge @ ray) / max(1.0e-15, edge @ edge)))
                    delta = ray - along * edge
                    best = min(best, delta @ delta)
    return np.sqrt(best)


@njit(cache=True, parallel=True)
def replay(
    v, j, w, t, gloves, hand, other, l, a, pose, fur, cuts, tip, palm_faces, paw_faces
):
    hits = np.empty((len(t), len(gloves)), np.int32)
    nearest = np.empty((len(t), 6))
    for i in prange(len(t)):
        glove = skin(v, j, w, t[i])
        cat = skin(other, l, a, pose[i])
        hits[i] = scan(glove, gloves, cat, fur, cuts)
        dist = 1.0e5
        palm, toe = -1, -1
        for point in tip:
            for finger in hand:
                x = glove[finger, 0] - cat[point, 0]
                y = glove[finger, 1] - cat[point, 1]
                z = glove[finger, 2] - cat[point, 2]
                d = x * x + y * y + z * z
                if d < dist:
                    dist = d
                    palm, toe = finger, point
        nearest[i, 0] = np.sqrt(dist)
        nearest[i, 1] = palm
        nearest[i, 2:5] = cat[toe] - glove[palm]
        gap = np.sqrt(dist)
        if gap < 0.026:
            gap = surface_gap(cat, tip, glove, palm_faces, gap)
            gap = surface_gap(glove, hand, cat, paw_faces, gap)
        nearest[i, 5] = gap
    return hits, nearest


def read(directory, stroke_only=False):
    forms = Path(__file__).with_name("Forms")
    _, bones, cat, l, a, pose, _ = load(directory / "friend.bin", forms)
    with np.load(forms / "PipBind.npz") as kitten:
        other = kitten["faces"]
        mask = np.isin(bones[l[:, 0]], ["frontFoot_R", "frontToe_R"])
        tip = np.flatnonzero(mask)
        owner = kitten["w"][other].sum(1).argmax(1)
    sequence, _, _, _, _, _, _, _ = source(directory, BIND)
    _, labels, v, j, w, masks = prepare(BIND)
    gloves = np.concatenate([masks[side][0] for side in ("Left", "Right")])
    hand = np.unique(masks["Right"][0])
    order, cuts = tree(cat, other)
    paws = np.genfromtxt(directory / "paws.csv", names=True, delimiter=",")
    takes = np.genfromtxt(
        directory / "flight.csv",
        names=True,
        delimiter=",",
        usecols=("take", "frame", "petting"),
    )
    if (
        len(sequence) != len(takes)
        or len(pose) != len(sequence)
        or not np.array_equal(takes["frame"], paws["tick"])
    ):
        raise ValueError("Mismatched frames for the two characters")
    # The first interaction strokes the crown, where an upright ear
    # can pierce the wrist despite clearance over the skull. Include
    # both ears in the distance probe and test all fur for overlaps.
    first = np.flatnonzero((paws["pat"] > 0) & (paws["high_five"] == 0))
    if not len(first):
        raise ValueError("Missing first interaction")
    names = bones[l[:, 0]]
    crown = (
        np.char.startswith(names, "head")
        | np.char.startswith(names, "Flick")
        | np.isin(names, ["neck2", "SoftLid"])
    )
    touched, head = replay(
        v,
        j,
        w,
        sequence[first],
        gloves,
        hand,
        cat,
        l,
        a,
        pose[first],
        other[order],
        cuts,
        np.flatnonzero(crown),
        masks["Right"][0],
        other[crown[other].any(1)],
    )
    if stroke_only:
        # Same windows as the rendered balcony test. Include the lead-in
        # and the deliberately interrupted pat when testing for clipping.
        out = {}
        for part in np.unique(takes["take"][first]).astype(int):
            on = first[takes["take"][first] == part]
            local = np.searchsorted(first, on)
            contact = takes["petting"][on] > 0.995
            indices = local[contact]
            out[str(part)] = {
                "samples": len(on),
                "frames": takes["frame"][on[contact]].astype(int).tolist(),
                "pierced": takes["frame"][on[(touched[local] >= 0).any(1)]]
                .astype(int)
                .tolist(),
                "gap_mm": np.round(1000.0 * head[indices, 5], 3).tolist(),
            }
        (directory / "stroke.json").write_text(json.dumps(out, indent=2) + "\n")
        return out
    use = np.flatnonzero((paws["high_five"] > 0) & (paws["pat"] > 0))
    if not len(use):
        raise ValueError("Missing second interaction")
    hits, near = replay(
        v,
        j,
        w,
        sequence[use],
        gloves,
        hand,
        cat,
        l,
        a,
        pose[use],
        other[order],
        cuts,
        tip,
        masks["Right"][0],
        other[mask[other].any(1)],
    )
    out = {}
    for part in np.unique(takes["take"][use]).astype(int):
        chosen = takes["take"][use] == part
        ix = use[chosen]
        p = paws[ix]
        data = near[chosen]
        it, ih = np.nonzero(hits[chosen] >= 0)
        names = bones[owner[order[hits[chosen][it, ih]]]]
        report = {}
        for key in np.unique(names):
            moments = np.unique(it[names == key])
            report[str(key)] = {
                "frames": ix[moments].tolist(),
                "contacts": int(np.sum(names == key)),
            }
        support = np.stack([p[x + "_stance"] for x in ("lf", "lh", "rh")], 1)
        hold = np.flatnonzero((p["pet_time"] >= 1.155) & (p["pet_time"] <= 1.495))
        d = data[:, 5] * 1000.0
        drift = 0.0
        if len(hold):
            for side in ("lf", "lh", "rh"):
                pts = np.column_stack([p[side + "_" + xyz] for xyz in "xyz"])[hold]
                drift = max(drift, np.linalg.norm(pts - pts[0], axis=1).max() * 1000.0)
        check = takes["take"][first] == part
        pat = paws["pet_time"][first]
        contact = check & (pat > 0.742) & (pat < 1.98)
        if not contact.any():
            raise ValueError(f"Take {part} lost the first pat")
        stroke = {
            "frames": int(check.sum()),
            "pierced": first[check & (touched >= 0).any(1)].tolist(),
            "median_mm": round(float(np.median(head[contact, 5]) * 1000), 2),
        }
        out[str(part)] = {
            "frames": len(ix),
            "stroke": stroke,
            "contact_frames": len(hold),
            "pierced": report,
            "gap_mm": np.round(d[hold], 2).tolist(),
            "closest_mm": round(float(d.min()), 2),
            "nearest": str(labels[j[int(data[d.argmin(), 1]), 0]]),
            "drift_mm": round(float(drift), 2),
            "supports": int(support[hold].min(0).sum()) if len(hold) else 0,
            "step_height_m": round(float(p["rf_height"].max()), 4),
        }
        print(
            part,
            round(float(d.min()), 2),
            np.round(d[hold][:: max(1, len(hold) // 4)], 1),
            out[str(part)]["nearest"],
            out[str(part)]["drift_mm"],
            " ".join(k + "#" + str(len(a["frames"])) for k, a in report.items()),
        )
    (directory / "partners.json").write_text(json.dumps(out, indent=2) + "\n")
    return out


def verify(report):
    if set(report) != set(map(str, range(7))):
        raise ValueError("Incomplete high five and interruption sweep")
    for index, result in report.items():
        if result["stroke"]["pierced"] or result["stroke"]["median_mm"] > 8.0:
            raise ValueError(
                f"Take {index} lost contact with the crown or crossed the fur"
            )
        if result["pierced"]:
            raise ValueError(f"Take {index}: glove intersects Pip")
        if result["gap_mm"] and max(result["gap_mm"]) > 3.0:
            raise ValueError(f"Take {index}: hovering over the pad")
    for index in ("0", "5", "6"):
        full = report[index]
        if (
            full["contact_frames"] < 9
            or full["drift_mm"] > 1.0
            or full["supports"] != 3
            or full["step_height_m"] < 0.19
            or full["step_height_m"] > 0.33
            or full["nearest"] != "RightHand"
        ):
            raise ValueError(f"Take {index}: lost the pad or a planted paw")
    for index in ("1", "2"):
        if report[index]["contact_frames"]:
            raise ValueError("Could not cancel the gesture by walking")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    parser.add_argument("--strict", action="store_true")
    parser.add_argument("--stroke", action="store_true")
    args = parser.parse_args()
    report = read(args.directory, args.stroke)
    if args.stroke:
        for label, item in report.items():
            gap = item["gap_mm"]
            print(
                label,
                item["samples"],
                "samples",
                len(item["pierced"]),
                "pierced",
                "distance range (mm)",
                (min(gap), np.median(gap), max(gap)) if gap else "interrupted",
            )
            if args.strict and item["pierced"]:
                raise ValueError("Glove intersects Pip during a stroke")
        reach = report["0"]["gap_mm"]
        if args.strict and (
            len(reach) < 33 or max(reach) >= 20.0 or np.median(reach) > 8.0
        ):
            raise ValueError("Missed Pip during the filmed stroke")
    elif args.strict:
        verify(report)
