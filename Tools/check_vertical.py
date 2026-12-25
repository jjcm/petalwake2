"""Check vertical trim, reversals and sustained climbs in actual game traces."""

import argparse
import csv
import itertools
import json
import math
from pathlib import Path

RATES = (30, 60, 120, 240)
HOLD = (1, 2, 3, 5, 9, 15, 30, 60)
PACE = ("hover", "cruise", "rush")


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def captures(folder, hz):
    with (folder / "takes.csv").open() as f:
        shots = list(csv.DictReader(f))
    require(len(shots) == 66, "Missing vertical input cases")
    with (folder / "flight.csv").open() as f:
        trace = csv.reader(f)
        cols = next(trace)
        read = [cols.index(name) for name in ("frame", "t", "take", "z", "up", "pitch", "cam_pitch", "agl")]
        counter = 0
        for i, shot in enumerate(shots):
            label = f"{hz} Hz flight {i}"
            require(int(shot["warmup"]) == hz, "No run-in on " + label)
            count = hz + int(shot["frames"])
            rows = []
            for raw in itertools.islice(trace, count):
                frame, t, take, z, lift, pitch, camera, agl = (float(raw[c]) for c in read)
                counter += 1
                require(take == i and frame == counter and abs(t - frame/hz) < .00055, "Bad clock in " + label)
                require(all(map(math.isfinite, (z, lift, pitch, camera, agl))), "Bad trace in " + label)
                rows.append((z, lift, pitch, camera, agl))
            require(len(rows) == count, "Short take in " + label)
            yield i, shot, list(zip(*rows))
        require(len(list(trace)) == 1, "Expected one final sample")


def trials(folder, hz, enforce=True):
    out = []
    for i, shot, (z, up, pitch, cam, agl) in captures(folder, hz):
        label = f"{hz} Hz flight {i}"
        change = shot["inputs"].split("|")[0 if 48 <= i < 54 else 1]
        key = "U" if "U" in change else "Q"
        require(int(change.split(":")[0]) == hz and key in change, "Missing tap in " + label)
        direction = 1 if key == "U" else -1
        height = [(v - z[hz-1]) * direction for v in z]
        span = height[-1]
        angle = max(map(abs, pitch))
        peak = max(height)
        d = {
            "take": i, "key": "S" if direction > 0 else "W", "delta_m": round(direction * span, 3),
            "peak_m": round(peak, 3), "pitch_deg": angle,
            "camera_deg": round(max(abs(v - cam[hz-1]) for v in cam[hz-1:]), 3),
            "speed_mps": round(max(map(abs, up)), 3),
        }
        if enforce and (i < 48 or i >= 54):
            release = hz + (HOLD[i%8] * hz//30 if i < 48 else hz//10)
            decay = [direction * p for p in pitch[release-1:]]
            require(min(decay) >= -.05 and all(b <= a+.025 for a,b in itertools.pairwise(decay)),
                    "Broom pitch rebounded on release in " + label)
        if i < 48:
            ticks = HOLD[i%8]
            end = hz + ticks * hz//30 - 1
            d.update(speed=PACE[i//16], ms=round(1000*ticks/30, 2),
                     at_release_m=round(height[end], 3))
            if enforce:
                require(span > .01 and all(a <= b+.001 for a,b in itertools.pairwise(height)),
                        "Missed tap or spring back in " + label)
                require(abs(up[-1]) < .015, "Still changing altitude in " + label)
                if ticks == 3:
                    require(.08 < span < .62 and angle < 4, "Coarse altitude trim in " + label)
                    require(.03 < height[end] < .35, "Delayed response to tap in " + label)
                    require(abs(span-height[end+hz//3]) < .025, "Drift after release in " + label)
                if ticks == 60:
                    require(span > (18, 46, 91)[i//16], "Lost full climb or dive in " + label)
                    series = [abs(v["delta_m"]) for v in out[-7:]] + [span]
                    require(all(b>a for a,b in itertools.pairwise(series)), "Uneven hold ramp in " + label)
        elif i < 54:
            d.update(pattern=("three taps","reverse","hold then tap")[i%3])
            if enforce:
                if i % 3 == 0:
                    base = abs(out[18 if key=="U" else 26]["delta_m"])
                    require(abs(span-3*base) < .06, "Pressure carried between taps in " + label)
                elif i % 3 == 1:
                    peak_at = (height.index(peak)+1)/hz
                    require(2 < peak_at < 2.39 and peak-span > 8., "Unresponsive reversal in " + label)
                else:
                    extra = span-abs(out[22 if key=="U" else 30]["delta_m"])
                    require(-.6 < extra < 1.5, "Pressure survived release in " + label)
        else:
            d.update(speed=PACE[(i-54)//4], water_m=agl[hz-1])
            if enforce:
                require(min(agl) > .62, "Unsafe water entry in " + label)
                require(.018 < span < .78 and angle < 5.0, "Excessive correction over water in " + label)
                require(peak-span < .095, "Pullback after trim in " + label)
        out.append(d)
    return out


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path)
    parser.add_argument("--before", type=Path)
    args = parser.parse_args()
    study = {hz: trials(args.root / f"vertical{hz}", hz) for hz in RATES}
    spread = max(max(s)-min(s) for s in zip(*([r["delta_m"] for r in t] for t in study.values())))
    tap_spread = max(max(s)-min(s) for s in zip(*([r["delta_m"] for r in t if r.get("ms")==100]
                                                 for t in study.values())))
    require(spread < .55 and tap_spread < .01, "Frame rate changes the control")
    report = {
        "rates": RATES, "trials": sum(map(len, study.values())),
        "max_delta_spread_m": round(spread, 3), "tap_spread_m": round(tap_spread, 3), "runs": study,
    }
    if args.before:
        for hz in RATES:
            name = f"vertical{hz}"
            require((args.before/name/"takes.csv").read_bytes() == (args.root/name/"takes.csv").read_bytes(),
                    "Different input timing")
        report["before"] = {hz: trials(args.before/f"vertical{hz}",hz,False) for hz in RATES}
    (args.root/"Vertical.json").write_text(json.dumps(report, indent=2)+"\n")
    print("100 ms, S / W at hover, cruise and rush")
    for hz, runs in study.items():
        print(hz, [s["delta_m"] for s in runs if s.get("ms")==100])
    print("Verified",report["trials"],"climbs, dives and reversals. Tap spread",round(tap_spread*1000,1),"mm")


if __name__ == "__main__":
    main()
