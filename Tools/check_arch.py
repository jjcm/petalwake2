"""Independently measure headroom, boom clearance and through-flights."""

from pathlib import Path
from array import array
import csv
import math
import struct
import sys
import wave

from check_chase import expect, read

ROOT = Path(__file__).resolve().parents[1]


class Arch:
    def __init__(self):
        with (ROOT / "Content/Valley/Arch.pwv").open("rb") as f:
            tag, self.nu, self.nv, self.nh, points, tris, z, v, u, self.step, x, y, angle = struct.unpack(
                "<4s5I7f", f.read(52)
            )
            expect(tag == b"PWR1" and points > 1000 and tris > 1000, "Missing arch geometry")
            self.origin = (x, y)
            self.bias = (u, v, z)
            self.c = math.cos(math.radians(angle))
            self.s = math.sin(math.radians(angle))
            self.grid = f.read(self.nu * self.nv * self.nh)
            expect(len(self.grid) == self.nu * self.nv * self.nh, "Incomplete collision volume")

    def local(self, p):
        x, y, h = p
        x -= self.origin[0]
        y -= self.origin[1]
        return y * self.c - x * self.s, x * self.c + y * self.s, h

    def distance(self, q):
        a, b, h = q
        if abs(a) > 86 or abs(b) > 46 or h > 85 or h < -13:
            return 15.875
        x = (a - self.bias[0]) / self.step
        y = (b - self.bias[1]) / self.step
        z = (h - self.bias[2]) / self.step
        i, j, k = int(x), int(y), int(z)
        if i >= self.nu - 1 or j >= self.nv - 1 or k >= self.nh - 1:
            return 15.875
        dx, dy, dz = x - i, y - j, z - k
        stride = self.nu
        base = (k * self.nv + j) * stride + i
        level = stride * self.nv
        field = self.grid
        lo = hi = 0.0
        for delta, w in (
            (0, (1 - dx) * (1 - dy)),
            (1, dx * (1 - dy)),
            (stride, (1 - dx) * dy),
            (1 + stride, dx * dy),
        ):
            lo += w * field[base + delta]
            hi += w * field[base + level + delta]
        return ((1 - dz) * lo + dz * hi - 128) * 0.125


def tween(p, q, t):
    return tuple(x + (y - x) * t for x, y in zip(p, q))


def check_echo(out, takes):
    with wave.open(str(out / "wind.wav"), "rb") as f:
        hz = f.getframerate()
        expect(hz == 48000 and f.getnchannels() == 2, "Wrong passage mix format")
        signal = array("h", f.readframes(f.getnframes()))
    # Measure a delayed copy of the sound in the actual PCM. The first
    # shot has an asymmetric path under the roof. The second flies back
    # through in the other direction. Both walls should switch ears.
    start = 0
    for i, (shot, u) in enumerate(zip(takes, (-3, 1))):
        for wall, width in enumerate((22.6 + u - 1.0, 24.1 - u + 1.0)):
            delay = round(2.0 * width * hz / 343.0)
            ear = wall ^ i
            track = signal[ear::2]

            def correlation(at):
                a = start + int(at * hz) - 8700
                b = a + 17400
                x = track[a:b]
                y = track[a - delay : b - delay]
                return sum(l * r for l, r in zip(x, y)) / max(
                    1, math.sqrt(sum(l * l for l in x) * sum(r * r for r in y))
                )

            room = correlation(2.0)
            approach = correlation(0.8)
            print(
                f"Pass {i} ear {ear}, {1000 * delay / hz:.1f} ms echo correlation {room:.3f}, open air {approach:.3f}"
            )
            expect(room > 0.12 and room > approach + 0.084, "Missing delay in sea arch")
        start += int(shot["frames"]) * (hz // 30)


def check(out):
    arch = Arch()
    takes = read(out / "takes.csv")
    calibrated = len(takes) == 318
    expect(calibrated or len(takes) == 6, "Missing arch trials")
    hero = eye = boom = stroke = 100.0
    high = low = 0
    grazes = longest = 0
    roll = 0.0
    count = 0
    with (out / "flight.csv").open() as f:
        rows = csv.DictReader(f)
        for i, case in enumerate(takes):
            first = last = None
            min_gate = 1.0e4
            approached = False
            previous = None
            samples = int(case["warmup"]) + int(case["frames"])
            peak = 0.0
            slow = 0
            for frame in range(samples):
                r = next(rows)
                center = arch.local(tuple(float(r[k]) for k in ("x", "y", "z")))
                lens = arch.local(tuple(float(r[k]) for k in ("cam_x", "cam_y", "cam_z")))
                if first is None:
                    first = center
                last = center
                if abs(center[1]) < min_gate:
                    min_gate = abs(center[1])
                    crossing = center
                c = arch.distance(center)
                e = arch.distance(lens)
                approached |= c < 4.12
                if float(r["forward_speed"]) > 28.0 and float(r["speed"]) < 5.0:
                    slow += 1
                    longest = max(longest, slow)
                else:
                    slow = 0
                if calibrated and i < 30:
                    roll = max(roll, abs(float(r["cam_roll"])))
                hero = min(hero, c)
                eye = min(eye, e)
                count += 1
                if previous is not None:
                    # The rendered frames straddle four physics substeps.
                    # Include their straight chord as a second contact check.
                    if min(c, arch.distance(previous)) < 6.0:
                        stroke = min(
                            stroke, *(arch.distance(tween(previous, center, t)) for t in (0.25, 0.5, 0.75))
                        )
                    peak = max(peak, math.dist(previous, center))
                previous = center
                # This line is traced back to the *saddle*, independently
                # of the camera's adjustable focus above the broom.
                if min(c, e) < 14.0:
                    n = max(2, math.ceil(math.dist(lens, center) / 0.53))
                    boom = min(boom, *(arch.distance(tween(lens, center, j / n)) for j in range(1, n)))
                expect(min(e, c) > 0.30, f"Stone contact in trial {i}, frame {frame}: {c:.2f}, {e:.2f}")
            if approached:
                grazes += 1
            if calibrated and i < 30:
                expect(
                    first[1] * last[1] < 0 and min_gate < 2.4 and abs(last[1]) > 69.0,
                    f"Trial {i} did not pass through the arch",
                )
                expect(abs(crossing[0] - first[0]) < 1.3, f"Drift in trial {i}")
                if i % 5 == 4:
                    high += 1
                    expect(crossing[2] > 73.0, f"Missed overflight {i}")
                else:
                    low += 1
                    expect(abs(crossing[2] - float(case["z"])) < 2.0, f"Unexpected lift in trial {i}")
            if not calibrated:
                print(
                    "Pass",
                    i,
                    "at",
                    tuple(round(x, 1) for x in crossing),
                    "m, last altitude",
                    round(last[2], 1),
                )
                if i < 3:
                    expect(
                        first[1] * last[1] < 0 and min_gate < 2.8 and crossing[2] < 21.0,
                        f"Missed opening on pass {i}",
                    )
            expect(peak < 5.61, f"Discontinuity on flight {i}")
    print(f"Arch clearance over {count} samples, {grazes} close approaches")
    print(
        f"Minimum rider {hero:.3f} m, swept chord {stroke:.3f} m, camera {eye:.3f} m, sightline {boom:.3f} m"
    )
    if calibrated:
        print(
            f"{low} traversals and {high} overflights on course, {len(takes) - high - low} variable approaches"
        )
        print(
            f"Peak camera roll on straight approaches {roll:.3f} degrees, longest stall {longest / 30.0:.2f} s"
        )
        expect(roll < 0.1, "Camera followed submerged rocks")
        expect(longest < 9, "Pilot trapped on a buttress")
        expect(grazes > 12, "Insufficient near contacts")
    elif (out / "wind.wav").exists():
        check_echo(out, takes)
    expect(hero > 2.58 and stroke > 2.36, "Broom too near overhang")
    expect(eye > 0.62 and boom > 0.17, "Obstructed view at arch")


if __name__ == "__main__":
    check(Path(sys.argv[1]))
