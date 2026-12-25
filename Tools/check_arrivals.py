"""Validate real directional bindings, approach selection and physical recovery.

Run on the output of the 'arrivals' sweep. All thresholds use game seconds,
degrees and metres. Scripted flights share the key mapping with the keyboard.
"""

import argparse
import csv
import itertools
import json
import math
from collections import namedtuple
from pathlib import Path

if __package__:
    from .arrivals import cases
    from .studies import Shot, studies
else:
    from arrivals import cases
    from studies import Shot, studies

RATES = (30, 60, 120, 240)
Sample = namedtuple(
    "Sample",
    """
    frame t take x y z yaw pitch roll up speed walk gait agl travel phase
    boarding arrival hazard precontact reach_s crashes normal_speed hit_solid
    wall_nz spills dismounts mounts cam_clear leg_error arm_error hat_rise
    return_s hat_catch hat_wear kinetic broom_gap walk_path return_angle
""",
)
CLEAN = {"step": 0, "hop": 1, "stride": 2, "braked": 1}
FALLS = {"roll": 3, "spill": 4, "gather": 4}
IMPACTS = {"dive": 5, "building": 7, "cliff": 7, "rib": 8, "bank": 6, "shoulder": 8, "ledge": 8, "outcrop": 8}
BOARD = {"porch": 0, "vault": 1, "gather": 2, "canter": 3, "braked": 1}


def insist(ok, why):
    if not ok:
        raise ValueError(why)


def captures(folder, rate):
    expected = cases(rate, Shot, studies)
    with (folder / "takes.csv").open() as stream:
        setup = list(csv.DictReader(stream))
    insist(len(setup) == len(expected), f"{rate} Hz incorrect number of takes")
    with (folder / "flight.csv").open() as stream:
        trace = csv.reader(stream)
        header = next(trace)
        indices = [header.index(k) for k in Sample._fields]
        cursor = 0
        for n, (name, shot) in enumerate(expected.items()):
            label = f"{rate} Hz {name}"
            for key, value in setup[n].items():
                insist(str(getattr(shot, key)) == value, f"{label} wrong setting for {key}")
            total = shot.warmup + shot.frames
            data = []
            for cells in itertools.islice(trace, total):
                row = Sample(*(float(cells[j]) for j in indices))
                cursor += 1
                insist(all(map(math.isfinite, row)), label + " invalid sample")
                insist(
                    row.frame == cursor and abs(row.t - cursor / rate) <= 0.00055 and row.take == n,
                    label + " wrong frame, clock or take",
                )
                data.append(row)
            insist(len(data) == total, label + " incomplete")
            yield name, data
        insist(len(list(trace)) == 1, "Missing final drain or extra frames")


def check(folder, rate):
    scale = rate // 30
    definitions = cases(rate, Shot, studies)
    info = {}
    for name, d in captures(folder, rate):

        def test(ok, message, name=name):
            insist(ok, f"{rate} Hz {name} {message}")

        def at(tick, d=d):
            return d[tick * scale]

        phases = [int(k) for k, _ in itertools.groupby(r.travel for r in d)]
        stats = {"phases": phases}
        info[name] = stats
        test(min(r.cam_clear for r in d) > 0.09, "camera inside terrain")
        test(max(max(r.leg_error, r.arm_error) for r in d) < 0.006, "bone length drift")
        test(d[-1].crashes == (name in IMPACTS), "unexpected crash count")
        test(d[-1].spills == (name in IMPACTS or name in FALLS), "unexpected spill count")
        test(d[-1].mounts == (name in BOARD), "unexpected mount count")
        test(
            d[-1].dismounts == (name in CLEAN or name in FALLS or name in IMPACTS), "unexpected dismount count"
        )
        if name == "forward":
            test(at(72).speed > 24.5 and d[-1].speed < 0.09, "Space drive or Q priority")
            test(max(abs(r.z - d[0].z) for r in d) < 0.05, "brake changed altitude")
        if name.startswith("yaw"):
            sign = -1 if name == "yawA" else 1
            test(sign * d[-1].yaw > 42 and max(sign * r.roll for r in d) > 22, "wrong turn")
            test(max(abs(r.pitch) for r in d) < 0.5, "turn also pitched")
        if name == "cancel":
            test(max(abs(r.pitch) + abs(r.yaw) for r in d) < 0.01, "opposing keys did not cancel")
        if name.startswith("release-"):
            sign = -1 if name[-1] == "W" else 1
            last = int(definitions[name].inputs.split("|")[-1].split(":")[0])
            turn = [sign * r.pitch for r in d[last - 1 :]]
            travel = [sign * (r.z - d[0].z) for r in d]
            stats.update(peak=turn[0], travel=travel[-1], rebound=max(travel) - travel[-1])
            test(phases == [0] and turn[0] > 0.5 and travel[-1] > 0.1, "missing pitch correction")
            test(all(b <= a + 0.025 for a, b in itertools.pairwise(turn)), "angle grew after release")
            test(min(turn) >= -0.05 and abs(turn[-1]) < 0.1, "crossed level after trim")
            test(stats["rebound"] < 0.025, "reversed altitude after release")
        if name.startswith(("tap", "trim", "hold")):
            sign = -1 if name[-1] == "W" else 1
            angle = [sign * r.pitch for r in d]
            stats.update(peak=max(angle), travel=sign * (d[-1].z - d[0].z))
            test(min(angle) >= -0.05 and stats["travel"] > 0, "pitch changed sign")
            test(abs(angle[-1]) < 0.4 and abs(d[-1].up) < 0.5, "failed to return to level")
            if name.startswith("tap"):
                test(0.01 < stats["peak"] < 1.0 and stats["travel"] < 0.21, "tap too large")
                decay = angle[16 * scale - 1 :]
                test(all(b <= a + 0.025 for a, b in itertools.pairwise(decay)), "tap grew after release")
            elif name.startswith("trim"):
                test(1.0 < stats["peak"] < 8.0, "trim not distinct from a tap or hold")
            else:
                ramp = [sign * at(t).pitch for t in (16, 24, 33, 42, 51, 66)]
                test(all(a < b for a, b in itertools.pairwise(ramp)), "non-progressive hold")
                test(ramp[1] < 8.0 and ramp[3] < 45.0 and ramp[-1] > 46.0, "pitch ramp out of range")
                decay = angle[69 * scale :]
                test(
                    decay[6 * scale] > 0.85 * stats["peak"]
                    and 0.29 * stats["peak"] < decay[18 * scale] < 0.79 * stats["peak"],
                    "hard snap or stall on release",
                )
                test(all(b <= a + 0.025 for a, b in itertools.pairwise(decay)), "pitch rebounds after release")
                test(max(a - b for a, b in itertools.pairwise(decay)) * rate < 100.0, "release rate too high")
                test(sign * at(70).return_angle > 30, "missed the easing state")
        if name == "ground":
            test(
                phases == [5] and at(49).x - d[0].x > 1.2 and at(72).x - d[-1].x > 1.2,
                "W/S no longer walk forward/back",
            )
        if name == "run":
            test(phases == [5] and max(r.walk for r in d) > 4.6 and at(135).walk < 1.41, "run to walk")
            test(all(a.gait <= b.gait + 0.001 for a, b in itertools.pairwise(d)), "stride reversal")
        if name in BOARD:
            boarding = [r for r in d if r.travel == 6]
            test(boarding and all(r.boarding == BOARD[name] for r in boarding), "wrong takeoff")
            test(phases[-2:] == [6, 0], "mount never completed")
            if name == "canter":
                test(boarding[0].walk > 3.0 and boarding[-1].x - boarding[0].x > 1.25, "lost forward momentum")
                test(boarding[3 * scale].x - boarding[0].x > 0.25, "running mount froze before takeoff")
        if name in CLEAN:
            test(phases[:4] == [0, 1, 2, 5], "missed the runout")
            test(all(r.arrival == CLEAN[name] for r in d if r.travel in (1, 2)), "wrong clean approach")
            test(max(r.hat_rise for r in d) < 0.05, "lost hat on clean landing")
            test(max(r.broom_gap for r in d if r.travel == 5) < 2.22, "lost the broom")
        if name in ("pull-up", "shallow", "stop-short", "drift"):
            test(phases == [0] and min(r.agl for r in d) > 0.5, "avoidable impact or unintended dismount")
        if name in IMPACTS or name in FALLS:
            kind = IMPACTS.get(name, FALLS.get(name))
            test(phases[:5] == [0, 1, 3, 4, 5], "missing release, tumble, rise or control")
            test(all(r.arrival == kind for r in d if r.travel in (1, 3, 4)), "wrong reaction")
            tumbling = [r for r in d if r.travel == 3]
            test(tumbling[-1].kinetic < 0.29 * max(r.kinetic for r in tumbling), "rose in mid-tumble")
            hat = [r for r in d if r.return_s >= 0]
            test(hat and max(r.hat_rise for r in tumbling) > 0.9, "hat never left the head")
            test(
                sum(r.hat_catch > 0.995 and r.hat_wear < 0.005 for r in hat) >= 0.1 * rate,
                "hat skipped the palm",
            )
            test(all(r.hat_wear < 0.001 or r.hat_catch >= 0.999 for r in d), "hat seated before catch")
            test(hat[-1].hat_wear > 0.999 and hat[-1].return_s > 1.55, "incomplete hat return")
            test(
                all(
                    a.hat_catch <= b.hat_catch and a.hat_wear <= b.hat_wear for a, b in itertools.pairwise(hat)
                ),
                "hat catch out of order",
            )
            stats.update(tumble=round(len(tumbling) / rate, 3), catch=round(len(hat) / rate, 3))
        if name in IMPACTS:
            first = next(j for j, r in enumerate(d) if r.crashes)
            event = d[first]
            warning = [r for r in d[:first] if r.precontact > 0.10 and r.hazard == IMPACTS[name]]
            test(event.normal_speed > 15 and event.hit_solid == (name == "building"), "impact identity")
            if name in ("outcrop", "rib"):
                test(first / rate < 0.1 and warning, "missed immediate collision")
            else:
                test(
                    len(warning) >= rate * 0.08 and max(r.precontact for r in warning) > 0.5,
                    "no advance brace",
                )
            test(d[-1].walk_path and d[-1].broom_gap < 20.0, "unreachable broom")
            stats.update(
                hit=round(first / rate, 4),
                lead=round(len(warning) / rate, 4),
                normal_speed=event.normal_speed,
                wall_nz=event.wall_nz,
            )
    return info


def sweep(root):
    report = {hz: check(root / f"arrivals{hz}", hz) for hz in RATES}
    for key in ("tapW", "tapS", "trimW", "trimS", "holdW", "holdS"):
        peaks = [cases[key]["peak"] for cases in report.values()]
        insist(max(peaks) - min(peaks) < 1.0, key + " pitch differs across frame rates")
    for key in IMPACTS:
        times = [cases[key]["hit"] for cases in report.values()]
        insist(max(times) - min(times) < 0.15, key + " missed the impact window")
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path)
    args = parser.parse_args()
    report = sweep(args.root)
    (args.root / "arrivals.json").write_text(json.dumps(report, indent=2) + "\n")
    print(f"Passed {sum(map(len, report.values()))} input, arrival and recovery cases at {RATES} Hz")


if __name__ == "__main__":
    main()
