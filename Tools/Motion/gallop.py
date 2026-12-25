"""Measure the running pose against the unfiltered Gallop solve.

Accepts a strides60 capture, or just its first take on the flat balcony.
Use Lark's recorded gait for every frame, without fitting a time shift,
turn, or body scale. Only the average of the two hip errors is removed.
"""
import argparse
import json
from pathlib import Path

import numpy as np

STEP = 1.351
PERIOD = 55.15


def clocks(turns):
    # Match the filmed stationary push and first steps, then the three
    # travelling cycles. F is the game's distance clock, not elapsed time.
    f = (turns - 1.) * 27. + 6.7
    easing = np.clip(1. - f / 4.24, 0., 1.)
    start = 10.11 + (turns - 1.) * (PERIOD / 3.) - .85 * easing**2 * (3. - 2. * easing)
    loop = (4. + turns * (PERIOD / 3.)) % PERIOD
    return f, start, loop


def source_frame(gait):
    """Nearest frame of the dominant take for the two-camera film."""
    f, start, loop = clocks(gait / (2. * np.pi))
    if f <= 51.:
        return round(start)
    return round(43.85 + loop + (PERIOD if loop < 2. else 0.))


def reference(take, name, turns):
    from scipy.interpolate import CubicSpline

    def mix(a, b, x):
        s = np.clip(x, 0., 1.)
        return a + (b - a) * (s * s * (3. - 2. * s))[:, None]

    f, first, lap = clocks(turns)
    at = CubicSpline(np.arange(take.n), take.joints[name], extrapolate=False)
    cycle = mix(at(43.85 + lap), at(99. + np.minimum(lap, 4.)), 1. - lap / 4.)
    return mix(cycle, at(np.minimum(first, take.n - 1)), (58. - f) / 14.)


def prints(take, sides):
    # During stance the predicted ankle travels back beneath the hips.
    # Add the distance covered by the root, and fit one world-space X
    # per heel strike. Exclude the initial heel lift and the rolling toe.
    phase = np.linspace(-.01, .16, 11)
    marks = []
    for i in range(10):
        ankle = "hpaw" + sides[i % 2][1]
        x = reference(take, ankle, 1. + .5 * i + phase)[:, 0]
        marks.append(round(float((x + 2. * STEP * phase).mean()), 3))
    return {"opening_m": marks[:4], "cycle_m": marks[4:]}


def measure(folder):
    from tracking import HERE, Take, SIDES, JOINTS, measured

    d, actual, _ = measured(folder)
    take = Take(HERE / "Records/lark/gallop.json")
    index = np.flatnonzero((d["take"] == 0) & (d["walk"] >= 4.45))
    if len(index) < 2 or np.any(np.diff(index) != 1) or not np.all(d["deck"][index]):
        raise ValueError("Need the uninterrupted run on the balcony")
    phase = d["gait"][index] / (2. * np.pi)
    if np.any(np.diff(phase) <= 0.) or not (1. < phase[0] < 1.5 and 3. < phase[-1] < 3.5):
        raise ValueError("Unexpected first strides")
    error = {}
    for side, tag in SIDES:
        for label, name in JOINTS.items():
            predicted = reference(take, name + tag, phase)
            error[side + label] = 1000. * (actual[side + label][index] - predicted)
    anchor = .5 * (error["LeftUpLeg"] + error["RightUpLeg"])
    hz = round((len(index) - 1) / np.ptp(d["t"][index]))
    report = {
        "take": "Gallop", "rate_hz": hz, "samples": len(index),
        "first_frame": int(d["frame"][index[0]]), "last_frame": int(d["frame"][index[-1]]),
        "stamps": prints(take, SIDES),
        "pelvis_translation_mean_mm": round(float(np.linalg.norm(anchor, axis=1).mean()), 2),
        "hip_relative_error_mm": {},
    }
    for label in JOINTS:
        steps = np.stack([actual[s + label][index] for s, tag in SIDES])
        speed = hz * np.linalg.norm(np.diff(steps, axis=1), axis=2)
        err = np.stack([error[s + label] - anchor for s, tag in SIDES])
        delta = np.linalg.norm(err, axis=2)
        side, i = np.unravel_index(np.argmax(delta), delta.shape)
        report["hip_relative_error_mm"][label] = {
            "mean": round(float(delta.mean()), 2),
            "p95": round(float(np.percentile(delta, 95)), 2),
            "max": round(float(delta.max()), 2),
            "peak_side": SIDES[side][0],
            "peak_frame": int(d["frame"][index[i]]),
            "max_local_speed_m_s": round(float(speed.max()), 2),
        }
    return report


def transitions(folder, rate):
    """Check midair stops from sprinting, including changes of mind."""
    import strides

    d, root, hip, sole, gaps = strides.load(folder, rate)
    # Track the middle of the boot prints in world space. Rotating a
    # boot to land on its toe should not count as its centre stopping.
    step = np.diff(sole.mean(axis=2), axis=0) * rate
    changes = np.linalg.norm(np.diff(step, axis=0), axis=2)
    speed = np.linalg.norm(step, axis=2)
    rows = []
    for index, shot in enumerate(strides.running_steps(rate)):
        inputs = shot.inputs.split("|")
        first = np.flatnonzero(d["take"] == index)[0]
        for key, last in zip(inputs[1:], inputs):
            tick, pressed = key.split(":")
            if pressed != "@" or "B" not in last:
                continue
            t = first + int(tick)
            if d["walk"][t-1] < 1.1:
                continue
            window = slice(t-2, t-2+round(.2*rate))
            for i in range(2):
                room = float(gaps[t-1, i].min())
                if room < .025:
                    continue
                rows.append({
                    "take": index, "tick": int(tick), "boot": "LR"[i],
                    "gap_mm": round(room*1000., 1),
                    "before_m_s": round(float(speed[t-2, i]), 3),
                    "after_m_s": round(float(speed[t-1, i]), 3),
                    "delta_m_s": round(float(changes[t-2, i]), 3),
                    "peak_200ms_m_s": round(float(changes[window, i].max()), 3),
                })
    if not rows:
        raise ValueError("No stops with an airborne boot")
    return {
        "airborne": len(rows),
        "mean_velocity_change_m_s": round(float(np.mean([r["delta_m_s"] for r in rows])), 3),
        "peak_velocity_change_m_s": max(r["delta_m_s"] for r in rows),
        "max_during_next_200ms_m_s": max(r["peak_200ms_m_s"] for r in rows),
        "events": rows,
    }


def check_report(report):
    """Guard against a frozen free foot or losing the filmed opening steps."""
    if report["take"] != "Gallop" or report["rate_hz"] != 60:
        raise ValueError("Expected a 60 Hz Gallop run")
    count = report["last_frame"] - report["first_frame"] + 1
    if report["samples"] != count or count < 60:
        raise ValueError("Missing part of the opening strides")
    ankle = report["hip_relative_error_mm"]["Foot"]
    # The boots need room to roll through each locked print. A free
    # ankle displaced by a boot length signals a missed contact phase.
    if not (0. <= ankle["mean"] <= 45. and ankle["mean"] <= ankle["max"] <= 165.):
        raise ValueError("Review ankle reach against the filmed steps")
    brake = report["braking"]
    rows = brake["events"]
    keys = {(v["take"], v["tick"], v["boot"]) for v in rows}
    if len(keys) != len(rows) or len(keys) != brake["airborne"] or len(keys) < 16:
        raise ValueError("Missing or repeated airborne stop samples")
    peak = max(v["delta_m_s"] for v in rows)
    # Measure velocity vectors. Losing the entire horizontal running
    # speed in a single frame is visible even if the foot keeps moving.
    if (peak != brake["peak_velocity_change_m_s"] or
            not all(0. <= v["delta_m_s"] <= 3.5 and v["gap_mm"] >= 25. for v in rows)):
        raise ValueError("Review boot momentum on release")


if __name__ == "__main__":
    arg = argparse.ArgumentParser(description=__doc__)
    arg.add_argument("folder", type=Path)
    arg.add_argument("--out", type=Path)
    arg.add_argument("--stops", action="store_true", help="also measure lifts at key release on the full strides test")
    arg.add_argument("--check", action="store_true", help="check the complete strides60 replay including stops")
    opts = arg.parse_args()
    result = measure(opts.folder)
    if opts.stops or opts.check:
        result["braking"] = transitions(opts.folder, result["rate_hz"])
    if opts.check:
        check_report(result)
    data = json.dumps(result, indent=2, allow_nan=False) + "\n"
    if opts.out:
        opts.out.write_text(data)
    else:
        print(data, end="")
