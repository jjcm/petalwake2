"""Measure actual approach and delivery reactions, from the posed skeletons.

Run with a 30 Hz hellos or receipts study and -NeighbourProbe. The probe
includes the first tick when a camera moves to a new address. Its incoming
actor is initially dormant and has not yet seen the visitor.
"""
from pathlib import Path
import argparse
import json
import numpy as np

NAMES = "Briony Anja Oren Nils Rosa Kit Tilda".split()
DIGITS = "thumb index middle ring little".split()


def require(condition, problem):
    if not condition:
        raise ValueError(problem)


def length(v):
    return np.linalg.norm(v, axis=-1)


def measure(folder):
    d = np.genfromtxt(folder / "neighbours.csv", names=True, delimiter=",")
    require(np.isfinite(d.view(np.float64)).all(), "Invalid skeleton values")
    view, = np.unique(d["view"])
    require(view in (25, 26), "Use the approach or catch camera")
    catch = view == 26
    cast = NAMES[:-1] if catch else NAMES
    require(np.array_equal(np.unique(d["actor"]), np.arange(len(cast))), "Incomplete cast")
    require(np.all(np.diff(d["frame"]) == 1), "Skipped a probe sample")
    result = {}
    for index, name in enumerate(cast):
        a = d[(d["actor"] == index) & (d["approach"] < 9.9)]
        require(len(a) >= (170 if catch else 135), name + " cut off")
        require(np.allclose(np.diff(a["approach"]), 1/30, atol=.00001),
                name + " approach clock stalled")
        def joint(key):
            return np.stack([a[key + "_" + k] for k in "xyz"], axis=-1)

        def pair(key):
            return np.stack([joint(s + "_" + key) for s in "lr"], axis=1)

        active = a["receipt"] < 6 if catch else a["approach"] < 4.
        if catch:
            t = a["receipt"][active]
            require(len(t) > 108 and t[0] < .05 and t[-1] >= 3.69, name + " incomplete catch")
            require(np.allclose(np.diff(t), 1/30, atol=.00001), name + " reaction froze")
        else:
            require(np.all(a["receipt"] >= 9.), name + " spurious delivery")
        hand = pair("wrist")
        local = hand - pair("shoulder")
        ankle = pair("boot")
        fingers = np.stack([pair(key) for key in DIGITS], axis=2)
        # Distances to the wrist are independent of the wrist rotation.
        flex = np.ptp(length(fingers - hand[:, :, None]), axis=0)
        slip = length(ankle - ankle[0]).max()
        speed = length(np.diff(hand, axis=0)).max() * 30.
        extent = length(local[active] - local[-1]).max()
        face = length(fingers - joint("head")[:, None, None]).min()
        require(slip < .003, name + " loses footing")
        require(speed < 4.85 and extent > .24, name + " frozen arm or hand jump")
        require(np.all(local[-4:, :, 2] < -.263), name + " hand left raised")
        require(flex[:, 1:].max() > .004, name + " rigid fingers")
        require(face > .134, name + " fingers through face")
        metrics = dict(frames=len(a), wrist_mps=round(float(speed), 3),
                       reach_m=round(float(extent), 4), face_clearance_m=round(float(face), 4),
                       sole_drift_mm=round(float(1000*slip), 2),
                       finger_range_mm=round(float(1000*flex.max()), 2))
        if catch:
            metrics["reaction_seconds"] = round(float(t[-1]), 4)
        if name in ("Anja", "Kit") and catch:
            # Compare the actual middle fingertip separation on the line
            # between the wrists. A negative gap means the hands crossed.
            span = hand[active, 1] - hand[active, 0]
            normal = span / np.maximum(.001, length(span))[:, None]
            tips = fingers[active, 1, 2] - fingers[active, 0, 2]
            gap = (normal*tips).sum(axis=-1)
            # Kit's Snowsun starts on frame six, with a wider first
            # opening and four rebounds of different heights. Measure
            # the live skeleton against the original film's contacts.
            if name == "Kit":
                filmed = 6. + t * 26.25
                beats = np.array([34, 44, 53, 62.5, 72])
            else:
                filmed = t * 24.
                beats = np.array([12, 18, 24, 30, 37, 43])
            sample = np.abs(filmed[:, None] - beats).argmin(axis=0)
            require(np.all((gap[sample] < .049) & (gap[sample] > .003)), "Missed clap")
            opens = [gap[i:j].max() for i, j in zip(sample, sample[1:])]
            require(min(opens) > .09, "Joined palms between claps")
            require(gap[sample[0]:sample[-1]].min() > .0, "Hands crossed in the applause")
            metrics["claps"] = len(sample)
            metrics["tip_gaps_mm"] = np.round(1000. * gap[sample], 2).tolist()
            metrics["openings_mm"] = np.round(1000. * np.asarray(opens), 2).tolist()
            metrics["closest_tip_gap_mm"] = round(float(gap[sample].min()*1000), 2)
        result[name] = metrics
    return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folders", type=Path, nargs="+")
    for path in parser.parse_args().folders:
        report = measure(path)
        (path / "neighbours.json").write_text(json.dumps(report, indent=2, allow_nan=False)+"\n")
        print(f"{path.name} verified {len(report)} reactions, "
              f"worst sole drift {max(r['sole_drift_mm'] for r in report.values()):.2f} mm")
