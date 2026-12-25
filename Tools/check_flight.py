"""Smoke test verifier, also checks rendered frames and uninterrupted flight."""

import csv
import math
from operator import itemgetter
from pathlib import Path
import re
import struct
import sys


def samples_for_check(path, simulated_study):
    # The long 240 Hz cliff run records over 800,000 frames. Validate
    # every value as it arrives, then retain just the columns needed
    # for the continuity, clearance, view and input checks below.
    with path.open(newline="") as stream:
        source = csv.reader(stream)
        fields = next(source)
        keep = fields
        if simulated_study:
            keep = ("frame x y z agl cover cam_clear cam_pitch aim_offset edge target "
                    "chart launch native scale step_ms").split()
        select = itemgetter(*(fields.index(k) for k in keep))
        for frame, raw in enumerate(source, 1):
            if len(raw) != len(fields):
                sys.exit(f"Incomplete telemetry on frame {frame}")
            if not all(map(math.isfinite, map(float, raw))):
                sys.exit(f"Non-finite sample on frame {frame}")
            yield dict(zip(keep, select(raw)))


def motion_pairs(samples, inputs=""):
    """The map jump is a camera cut. Both endpoints must still be clear."""
    selections = {
        int(frame): digit
        for frame, digit in re.findall(r"(?:^|\|)(\d+):[A-Z]*([1-9])[A-Z]*(?=\||$)", inputs)
    }
    for frame, (a, b) in enumerate(zip(samples, samples[1:]), 1):
        if (
            frame in selections
            and a["chart"] == "1"
            and b["chart"] == "0"
            and b["launch"] == selections[frame]
        ):
            continue
        yield a, b


def check_view(samples, description, inputs=""):
    if not samples:
        sys.exit(f"No flight samples in {description}")
    if any(not math.isfinite(float(value)) for row in samples for value in row.values()):
        sys.exit(f"Non-finite flight data in {description}")
    eye = min(float(r["cam_clear"]) for r in samples)
    pitch = max(
        (abs(float(a["cam_pitch"]) - float(b["cam_pitch"])) for a, b in motion_pairs(samples, inputs)),
        default=0,
    )
    offset = max(abs(float(r["aim_offset"])) for r in samples)
    if eye < 0.21 or pitch > 6 or offset > 13:
        sys.exit(
            f"Camera clearance or framing failed in {description} (eye {eye:.2f} m, pitch step {pitch:.2f}°, aim offset {offset:.2f}°)"
        )
    return eye, pitch


def check_controls(samples):
    # These are the states after real input processing, including the
    # safety behavior of Tab when the HUD is hidden.
    for frame, key, expected in [
        (390, "cruise", 0),
        (391, "cruise", 1),
        (392, "cruise", 0),
        (393, "hide", 1),
        (394, "hide", 0),
        (394, "legend", 1),
        (395, "legend", 0),
        (396, "zoom", 1),
        (397, "zoom", 2.18),
        (398, "guide", 0),
        (399, "guide", 1),
        (405, "target", 6),
        (408, "target", 6),
        (408, "x", -680),
        (408, "y", -280),
        (408, "speed", 0),
        (408, "cruise", 0),
    ]:
        actual = float(samples[frame - 1][key])
        if abs(actual - expected) > 0.025:
            sys.exit(f"Control failure on frame {frame}, {key} was {actual} instead of {expected}")
    first = int(samples[389]["native"])
    baseline = float(samples[389]["scale"])
    for frame in range(391, 401):
        enabled = first ^ (frame < 399)
        current = samples[frame - 1]
        scale = float(current["scale"])
        if (
            int(current["native"]) != enabled
            or (enabled and scale != 100.0)
            or (first == enabled and scale != baseline)
        ):
            sys.exit(f"Frame {frame} failed to switch or restore native detail at {scale}%")
    print("Cruise, brake, HUD, help, chase distance, native detail, terrain guide and home passed")


def check_hud(paths):
    if not paths:
        return
    try:
        from verify_display import verify
    except ModuleNotFoundError as exc:
        if exc.name != "PIL":
            raise
        print("Install Pillow to check HUD rasterization. Skipping label checks.")
        return
    for path in paths:
        try:
            verify(path)
        except ValueError as problem:
            sys.exit(f"{path.name} failed the HUD check. {problem}")
    print(f"Checked three text regions and both edges in {len(paths)} HUD frames.")


def check_coverage(paths):
    """An unready colour pass can leave black silhouettes despite a valid PNG."""
    try:
        from PIL import Image
    except ModuleNotFoundError:
        print("Pillow unavailable, skipping pixel coverage check")
        return
    for path in paths:
        with Image.open(path) as im:
            w, h = im.size
            # Ignore the alpha channel. Some Unreal readbacks have invalid
            # alpha even when every RGB pixel has been shaded correctly.
            hist = im.convert("L").histogram()
            dark = (hist[0] + hist[1]) / (w * h)
            if dark > 0.004:
                sys.exit(f"{path.name} has {dark:.2%} unshaded pixels. Inspect the first material pass.")
    print(f"Checked pixel coverage in {len(paths)} frames.")


out, log = map(Path, sys.argv[1:3])
text = log.read_text(errors="replace")
route = "-RouteFlight" in sys.argv
study = "-Study" in sys.argv
errors = [
    line
    for line in text.splitlines()
    if re.search(
        r"\b(?:Fatal error|Error:|Failed to compile Material|Default Material will be used|Ensure condition failed|Missing cached shadermap for .* in cooked|Assertion failed)",
        line,
        re.I,
    )
]
if errors:
    sys.exit("Unreal errors\n" + "\n".join(errors[:12]))
receipt = out / "result.txt"
status = {}
if receipt.is_file():
    status = dict(line.split("=", 1) for line in receipt.read_text().splitlines())
    if status.get("desktop_input_frames") != "0":
        sys.exit("Offscreen input isolation was missing or lost during this run")
    if status.get("build") not in ("Development", "Shipping"):
        sys.exit("Unrecognised flight result format")
    maps = {k[9:]: v for k, v in status.items() if k.startswith("material.")}
    deferred = {k[9:] for k, v in status.items() if k.startswith("deferred.") and v == "1"}
    if deferred:
        if status.get("editor") != "1" or status.get("build") != "Development" or len(maps) < 6:
            sys.exit("Unexpected deferred material compilation")
        print(
            "Editor on-demand materials with no permutations in this study: " + ", ".join(sorted(deferred))
        )
    missing = {"Tide", "Ground", "Breeze", "Verdure", "Firmament", "Canopy"} - set(maps) - deferred
    missing.update(k for k, v in maps.items() if v != "1")
    if missing:
        sys.exit("Missing or incomplete shader maps: " + ", ".join(sorted(missing)))
    print(f"{status['build']} {status['platform']}, {len(maps)} material maps ready")
    goal = "study" if study else "route" if route else "deliveries"
    if goal not in status or (not study and status[goal] != ("1" if route else "6")):
        sys.exit("Flight completion check failed for " + goal)
    if route and "-SimOnly" not in sys.argv and status.get("arrivals") != "63":
        sys.exit("One or more parcels missed a mailbox in the continuous flight")
shipping = status.get("build") == "Shipping"
for level in ("sm5", "sm6"):
    if f"-{level}" in sys.argv:
        actual = re.search(r'shaderplatform="([^"]+)"', text)
        name = actual[1] if actual else status.get("platform")
        if name != "METAL_" + level.upper() or (status and status.get("platform") != name):
            sys.exit(f"Could not verify an explicit {level} run on this Mac")
        print(f"Checked Metal shader path {name}")
expected = "Study complete" if study else "Continuous route PASS" if route else "Proof deliveries 6 of 6"
if not shipping and expected not in text:
    sys.exit("Missing flight completion marker " + expected)
data = out / "flight.csv"
if not data.exists():
    sys.exit("Missing flight telemetry")
rows = list(samples_for_check(data, study and "-SimOnly" in sys.argv and not route))
if status and int(status["frames"]) != len(rows):
    sys.exit("Flight result does not match telemetry")
if not rows or (not study and not route and len(rows) != 415):
    sys.exit("Incomplete flight")
if any(int(row["frame"]) != j + 1 for j, row in enumerate(rows)):
    sys.exit("Missing sample in the middle of the flight")
for row in rows:
    if min(float(row["cover"]), float(row["agl"])) < 0.36 or float(row["cam_clear"]) < 0.21:
        sys.exit(
            f"Clearance failure on frame {row['frame']} including warmup. Ground {row['agl']} m, "
            f"obstacle {row['cover']} m, lens {row['cam_clear']} m"
        )
print(
    f"Minimum clearance {min(float(r['cover']) for r in rows):.2f} m at the rider, "
    f"{min(float(r['cam_clear']) for r in rows):.2f} m at the lens"
)
if study:
    with (out / "takes.csv").open() as f:
        takes = list(csv.DictReader(f))
    if "-NativeDetail" in sys.argv:
        if not all(r.get("native") == "1" and float(r["scale"]) == 100 for r in rows):
            sys.exit("Native resolution was requested but did not stay active")
        print("Native resolution active throughout the study")
    # One final telemetry frame drains the asynchronous screenshot request.
    expected_samples = 1 + sum(int(t["warmup"]) + int(t["frames"]) for t in takes)
    if len(rows) != expected_samples:
        sys.exit(f"Incomplete study. Recorded {len(rows)} of {expected_samples} samples")
    if any(int(t.get("target", 0)) > 0 for t in takes):
        elapsed = 0
        for j, t in enumerate(takes):
            count = int(t["warmup"]) + int(t["frames"])
            goal = int(t["target"])
            if not goal <= int(rows[elapsed]["target"]) <= goal + 1:
                sys.exit(f"Incorrect address on take {j}")
            elapsed += count
    # Both the six-delivery study and the longer site study finish with
    # six separate playable approaches. Require each actual handoff.
    if (
        len(takes) >= 6
        and [int(t.get("target", 0)) for t in takes[-6:]] == list(range(6))
        and all(int(t["ui"]) == 1 for t in takes[-6:])
    ):
        end = expected_samples - 1
        for goal, t in reversed(list(enumerate(takes[-6:]))):
            if int(rows[end - 1]["target"]) != goal + 1:
                sys.exit(f"No handoff on approach {goal + 1}")
            end -= int(t["warmup"]) + int(t["frames"])
        print("Six approach and handoff checks passed")
if route:
    legs = []
    gap = 0.0
    last = None
    for row in rows:
        if not legs or legs[-1] != int(row["target"]):
            legs.append(int(row["target"]))
        p = tuple(float(row[axis]) for axis in "xyz")
        if last:
            gap = max(gap, math.dist(p, last))
        last = p
        if float(row["agl"]) < 0.36:
            sys.exit("Ground contact in continuous flight at " + row["t"])
    if legs != [0, 1, 2, 3, 4, 5, 6, 0] or gap > 5.0:
        sys.exit(f"Route discontinuity (deliveries {legs}, maximum step {gap:.2f} m)")
    print(f"All 6 stops reached in sequence, Return restarted, maximum frame travel {gap:.2f} m")
    eye, pitch = check_view(rows, "route")
    print(f"Minimum camera clearance {eye:.2f} m, maximum pitch step {pitch:.2f}°")
    if "-SimOnly" not in sys.argv:
        check_coverage(sorted(out.glob("route-*.png")))
        check_hud([out / "route-0057-0.png", out / "route-0103-0.png"])
    for frame, key, expected in [
        (4, "cruise", 1),
        (11, "guide", 0),
        (17, "hide", 1),
        (18, "guide", 1),
        (56, "hide", 0),
        (59, "zoom", 2.18),
        (137, "zoom", 1),
    ]:
        if not math.isclose(float(rows[frame - 1][key]), expected, abs_tol=0.001):
            sys.exit(f"Route input {key} was not applied on frame {frame}")
elif study and "-SimOnly" in sys.argv:
    first = 0
    for j, case in enumerate(takes):
        count = int(case["warmup"]) + int(case["frames"])
        part = rows[first : first + count]
        if len(part) != count:
            sys.exit(f"Incomplete trial {j}")
        first += count
        clearance = min(float(r["cover"]) for r in part)
        peak = max(
            math.dist(tuple(float(a[k]) for k in "xyz"), tuple(float(b[k]) for k in "xyz"))
            for a, b in motion_pairs(part, case.get("inputs", ""))
        )
        edge = max(float(r["edge"]) for r in part)
        eye, pitch = check_view(part, f"trial {j}", case.get("inputs", ""))
        print(
            f"Trial {j} had {clearance:.2f} m minimum clearance, {peak:.2f} m maximum travel, boundary response {edge:.2f}, camera {eye:.2f} m and {pitch:.2f}° pitch step"
        )
        if clearance < 0.36 or peak > 5.6:
            sys.exit(f"Trial {j} discontinuity or ground contact")
else:
    if study:
        frames = sum(int(t["frames"]) for t in takes)
        if status and int(status["study"]) != frames:
            sys.exit("The engine did not capture every study image")
        names = [f"study-{i:05d}.png" for i in range(frames)]
        hud = []
        opening = []
        first = 0
        for take in takes:
            # Only the two in-flight HUD presets have all three of these
            # regions. Walking, dialogue and clean story shots have their
            # own composition and separate controls.
            if int(take["ui"]) in (1, 2):
                hud.append(out / names[first])
            opening.append(out / names[first])
            first += int(take["frames"])

    else:
        check_controls(rows)
        names = [f"flight-{i}.png" for i in [85, 145, 210, 270, 330, 390]]
        hud = [out / name for name in names]
        opening = hud
    for name in names:
        file = out / name
        with file.open("rb") as f:
            head = f.read(24)
        if not head.startswith(b"\x89PNG\r\n\x1a\n") or file.stat().st_size < 20000:
            sys.exit(f"Invalid or empty flight screenshot {file}")
        w, h = struct.unpack(">II", head[16:])
        if w < 480 or h < 270:
            sys.exit(f"Unusable screenshot size {w} x {h}")
    print(f"{len(names)} flight images {w} x {h}" + ("" if study else ", delivered 6 of 6"))
    check_coverage([out / name for name in names] if "-InspectEveryFrame" in sys.argv else opening)
    check_hud(hud)
print(f"Verified {len(rows)} samples with no reported material failures.")
if "-MixProof" in sys.argv:
    from array import array
    import wave

    with wave.open(str(out / "wind.wav"), "rb") as mix:
        frames = mix.getnframes()
        packet = 1600
        if study:
            rate = next((int(arg.split("=", 1)[1]) for arg in sys.argv if arg.lower().startswith("-filmhz=")), 30)
            if rate < 30 or rate > 120 or 48000 % rate:
                sys.exit("Unsupported film rate")
            if any(abs(float(r["step_ms"]) * rate - 1000.0) > 0.07 for r in rows):
                sys.exit("Simulation cadence does not match capture rate")
            packet = 48000 // rate
        expected = packet * len(names) if study else (1600 if route else 800) * len(rows)
        if (mix.getframerate(), mix.getnchannels(), mix.getsampwidth()) != (48000, 2, 2):
            sys.exit("Expected stereo 48 kHz PCM")
        if frames != expected:
            sys.exit(f"Audio/video length mismatch {frames} vs {expected} samples")
        samples = array("h", mix.readframes(frames))
        peak = max(max(samples), -min(samples))
        if peak > 31700 or peak < 90:
            sys.exit(f"Clipped or silent mix, peak {peak}")
        if samples[::2] == samples[1::2]:
            sys.exit("No stereo separation")
        print(
            f"Flight mix {frames / 48000:.2f} s, 48 kHz stereo, peak {20 * math.log10(peak / 32768):.1f} dBFS"
        )
