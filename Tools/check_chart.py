"""Check pause/resume, starting sites, the mailing round and the rendered chart."""

from array import array
import csv
import json
import math
from pathlib import Path
import sys
import wave


STARTS = (
    (-680, -280, 15.54),
    (310, 118, 165),
    (-187, 373, 102),
    (611, 296, -24),
    (902, 366, 9.1),
    (1339, -8, -175),
    (-186, -891, 96),
    (-1320, -119, -46),
    (-71, -1096, -141),
)


def require(passed, message):
    if not passed:
        raise ValueError(message)


def check_paper(output, index):
    from PIL import Image

    with Image.open(output / f"study-{index:05d}.png") as im:
        w, h = im.size
        u = max(0.395, min(w / 1140, h / 863))

        def patch(x, y, z, t):
            rect = (
                w / 2 + (x - 546) * u,
                h / 2 + (y - 374) * u,
                w / 2 + (z - 546) * u,
                h / 2 + (t - 374) * u,
            )
            require(rect[0] >= 0 and rect[1] >= 0 and rect[2] <= w and rect[3] <= h, "Clipped chart")
            return im.crop(tuple(round(f) for f in rect))

        # Look at the actual relief, away from the needle and legend.
        land = patch(45, 482, 467, 612).convert("L")
        water = patch(688, 218, 745, 322).convert("RGB").resize((1, 1)).getpixel((0, 0))
        low, high = land.getextrema()
        require(
            low < 125 and high > 198 and water[2] > water[0] + 32,
            "Terrain or sea is missing from the chart",
        )
        for j in range(9):
            r = 275 + 45.5 * j
            levels = patch(820, r - 22, 1067, r + 23).convert("L").histogram()
            require(sum(levels[176:]) > 64 * u * u, f"Unreadable start {j + 1}")
    return w, h


def proof_mix(output):
    file = output / "wind.wav"
    if not file.exists():
        return
    with wave.open(str(file)) as stream:

        def level(first, last):
            stream.setpos(first * 1600)
            pcm = array("h", stream.readframes((last - first) * 1600))
            return math.sqrt(sum(a * a for a in pcm) / len(pcm))

        # Allow the double rustle and the low-pass transition to finish.
        before = level(75 + 10, 75 + 24)
        pause = level(75 + 45, 75 + 60)
        after = level(75 + 72, 75 + 86)
    fall = 20 * math.log10(pause / min(before, after))
    print(f"Background drops {abs(fall):.1f} dB on the chart")
    require(fall < -11, "Unducked mix on map")


def hover(output, shots, parts):
    hz = int(output.name.removeprefix("maphover"))
    require(hz in (30, 60, 120, 240) and len(parts) == 18, "Expected 18 map starts")
    drift, speed = 0., 0.
    for i, (shot, case) in enumerate(zip(shots, parts)):
        number = 1 + i % 9
        require(len(case) == 6 * hz and int(shot["frames"]) == 6 * hz - 1, "Short map test")
        require(sum(int(r["chart"]) for r in case[:hz]) == hz // 2, "Map failed to open")
        label = f"Start {number} at {hz} Hz"
        start = case[hz]
        anchor = tuple(float(start[k]) for k in ("x", "y", "z"))
        actual = (anchor[0], anchor[1], float(start["yaw"]))
        require(math.dist(actual, STARTS[number - 1]) < .015, f"{label} missed the launch site")
        for row in case[hz:]:
            require(int(row["story"]) == i // 9 and int(row["target"]) == int(shot["target"]), label)
            require(int(row["launch"]) == number and row["chart"] == row["cruise"] == "0", label)
            require(float(row["cover"]) > .36 and float(row["toe_room"]) >= 0, label)
            position = tuple(float(row[k]) for k in ("x", "y", "z"))
            drift = max(drift, math.dist(anchor, position))
            speed = max(speed, float(row["speed"]))
            require(drift < .005 and speed < .1, f"{label} drifted {drift:.3f} m at {speed:.3f} m/s")
    stats = dict(rate_hz=hz, launches=len(parts), seconds_each=5, drift_m=drift, peak_mps=speed)
    (output / "hover.json").write_text(json.dumps(stats, indent=2, allow_nan=False) + "\n")
    print(stats)


def verify(output):
    with (output / "takes.csv").open() as f:
        shots = list(csv.DictReader(f))
    with (output / "flight.csv").open() as f:
        data = list(csv.DictReader(f))
    parts = []
    frames = []
    index = start = 0
    for shot in shots:
        n = int(shot["frames"])
        count = n + int(shot["warmup"])
        parts.append(data[start : start + count])
        frames.append(index)
        index += n
        start += count
    if output.name.startswith("maphover"):
        return hover(output, shots, parts)
    if len(shots) == 7:
        for i, part in enumerate(parts):
            require(part[-1]["chart"] == "1" and int(part[-1]["target"]) == i, "Chart missed an address")
            w, h = check_paper(output, frames[i])
        print(f"All seven progress states with relief, water and nine labels at {w} by {h}")
        return
    require(len(parts) == 12, "Expected 12 map flights")
    paused = 0
    fixed = (
        "t x y z speed yaw pitch roll up cam_pitch cam_yaw cam_z cam_x cam_y "
        "target cruise guide hide legend zoom native scale salute left_thigh r_elbow_y"
    )
    for k, part in enumerate(parts):
        for a, b in zip(part, part[1:]):
            if b["chart"] == "1":
                paused += 1
                for axis in fixed.split():
                    require(a[axis] == b[axis], f"{axis} changed during pause on take {k} at {b['frame']}")
    fly, stop = parts[:2]
    same = "x y z yaw pitch roll course up target zoom native hide guide cruise speed forward_speed"
    resumed = [r for r in stop if r["chart"] == "0"]
    require(len(resumed) == len(fly), "Wrong number of active frames")
    for a, b in zip(fly, resumed):
        for col in same.split():
            require(a[col] == b[col], f"Resumed {col} differed on frame {b['frame']}: {a[col]} vs {b[col]}")
    print(f"{paused} frozen frames. All {len(fly)} active samples match the uninterrupted turn.")
    proof_mix(output)
    check_paper(output, frames[1] + 37)
    addresses = [(-360, -191), (126, 245), (477, 426), (826, 308), (1226, -213), (-684, -876)]
    near = 1e6
    for j, (case, expected) in enumerate(zip(parts[2:11], STARTS), 1):
        require(all(int(r["launch"]) == 0 for r in case[:38]), "Number outside map changed flight")
        require(sum(int(r["chart"]) for r in case[:39]) == 21, "Incorrect launch pause")
        for r in case[38:55]:
            actual = tuple(float(r[k]) for k in ("x", "y", "yaw"))
            require(math.dist(actual, expected) < 0.015, f"Start {j}: {actual} != {expected}")
            require(
                int(r["launch"]) == j and int(r["target"]) == int(case[0]["target"]),
                f"Lost progress on {j}",
            )
            require(
                r["cruise"] == "0" and r["chart"] == "0" and float(r["speed"]) < 0.1,
                f"Start {j} moved at {r['speed']} m/s before takeoff",
            )
            require(float(r["toe_room"]) >= 0.0, f"Boot contact on start {j}")
            near = min(near, min(math.dist(actual[:2], addr) for addr in addresses))
        check_paper(output, frames[j + 1] + 18)
    require(near > 60.0, "A scenic start is too close to an address")
    print(f"Nine safe hovers, nearest mailbox {near:.1f} m away")
    arch = parts[7]
    inside = [r for r in arch if abs(float(r["x"]) - 1110) < 12]
    require(
        len(inside) > 7 and max(float(r["z"]) for r in inside) < 20.0, "Failed arch passage from start 6"
    )
    home = parts[9][-1]
    require(
        (float(home["x"]), float(home["y"]), int(home["launch"])) == (-680.0, -280.0, 1),
        "Failed R from chart",
    )
    tarn = parts[10]
    require(
        all(r["wet"] == "1" and float(r["z"]) > 524.25 for r in tarn[38:111]),
        "Left Mirror Tarn before reaching the channel",
    )
    last = parts[-1]
    require(last[21]["target"] == "1" and last[-1]["target"] == "1", "First delivery changed during pause")
    require(max(float(r["salute"]) for r in last[48:]) > 0.98, "Missing delivery wave after resume")
    receipt = dict(r.split("=", 1) for r in (output / "result.txt").read_text().splitlines())
    require(int(receipt["arrivals"]) & 1, "Parcel did not reach the farm")
    print("Verified Mirror Tarn, the sea arch, R shortcut and a pause during parcel flight to the farm.")


if __name__ == "__main__":
    for directory in sys.argv[1:]:
        verify(Path(directory))
