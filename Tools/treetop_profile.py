"""Plot distance-aligned before and after flights on one scale."""

import argparse
import csv
import itertools
import json
import math
import tempfile
from pathlib import Path

from check_treetops import dip, require
from PIL import Image, ImageDraw
from studies import write
from treetop_film import CORN, EARTH, FAINT, INK, MINT, TEXT, WOOD, face
from treetops import HOLLOW, PACES


def passes(folder):
    with tempfile.TemporaryDirectory() as temp:
        write("canopyspeeds", Path(temp))
        require(
            (Path(temp) / "takes.csv").read_bytes() == (folder / "takes.csv").read_bytes(), "Inputs changed"
        )
    status = dict(s.split("=", 1) for s in (folder / "result.txt").read_text().splitlines())
    require(status.get("desktop_input_frames") == "0", "Missing input isolation")
    x0, y0, heading = HOLLOW
    dx, dy = math.cos(math.radians(heading)), math.sin(math.radians(heading))
    profiles = []
    with (folder / "takes.csv").open() as plan, (folder / "flight.csv").open() as stream:
        trace = csv.DictReader(stream)
        frame = 0
        for i, shot in enumerate(csv.DictReader(plan)):
            points = []
            for _ in range(int(shot["warmup"]) + int(shot["frames"])):
                frame += 1
                r = next(trace)
                require(int(r["take"]) == i and abs(float(r["t"]) - frame / 60) < 0.00055, "Bad flight clock")
                x, y, z, agl, cover = map(float, (r[k] for k in ("x", "y", "z", "agl", "cover")))
                d = (x - x0) * dx + (y - y0) * dy
                require(
                    abs((y - y0) * dx - (x - x0) * dy) < 0.01 and cover > 0.36, "Departed from the transect"
                )
                require(not points or points[-1][0] < d, "Broom doubled back")
                points.append((d, z, z - agl, z - cover))
            require(points[0][0] < -110 and points[-1][0] > 200, "Short run")
            profiles.append(points)
        require(len(list(trace)) == 1 and len(profiles) == 3, "Incomplete speed series")
    return profiles


def marks(records):
    # Interpolate the four metre clearance crossings between samples.
    out = []
    for a, b in itertools.pairwise(records):
        lo, hi = a[1] - a[2], b[1] - b[2]
        if (lo < 4 <= hi and b[0] < 0) or (lo >= 4 > hi and a[0] > 100):
            t = (4 - lo) / (hi - lo)
            out.append(tuple(u + t * (v - u) for u, v in zip(a, b)))
    require(len(out) == 2, "Unexpected clearance crossings")
    return out


def metrics(path):
    start, end = marks(path)
    return {
        "climb_m": round(start[0], 3),
        "descent_m": round(end[0], 3),
        "largest_dip_m": round(dip([z for d, z, *_ in path if -42 < d < 95]), 3),
    }


def plot(early, later, output):
    width, height, scale = 1800, 1140, 2
    image = Image.new("RGB", (width * scale, height * scale), INK)
    draw = ImageDraw.Draw(image)

    def text(x, y, word, size, colour=TEXT, style="medium", anchor="lm"):
        draw.text((x * scale, y * scale), word, colour, face(size * scale, style), anchor=anchor)

    def line(points, shade, weight):
        draw.line(
            [(round(scale * x), round(scale * y)) for x, y in points],
            shade,
            width=round(scale * weight),
            joint="curve",
        )

    text(58, 46, "P E T A L W A K E", 24, CORN, "heavy")
    text(56, 114, "Over the treetops", 65, style="book")
    text(1744, 47, "Three flights over the same stretch of forest", 28, FAINT, anchor="rm")
    for x, colour, words in ((1107, CORN, "Earlier build"), (1430, MINT, "With smoothing")):
        line([(x, 112), (x + 54, 112)], colour, 5)
        text(x + 72, 112, words, 28, colour, "bold")
    line([(56, 176), (1744, 176)], "#416164", 1)
    text(56, 219, "Starting speed", 24, FAINT, "bold")
    text(329, 219, "Broom height along the route", 24, FAINT, "bold")
    text(1513, 219, "Climb", 24, FAINT, "bold", "mm")
    text(1682, 219, "Return", 24, FAINT, "bold", "mm")
    stats = []
    xleft, xright = 330, 1375

    def horizontal(d):
        return xleft + (d + 105.0) / 310.0 * (xright - xleft)

    for i, pace in enumerate(("Meander", "Cruise", "Rush")):
        by = 468 + i * 242

        def vertical(z, base=by):
            return base - 4.76 * (z - 99.0)

        text(56, by - 112, pace, 42, style="book")
        text(56, by - 58, f"{round(PACES[i] * 3.6)} km/h", 29, FAINT, "bold")
        line([(305, by - 86), (305, by - 133.6)], FAINT, 1.5)
        for h in (86, 133.6):
            line([(298, by - h), (312, by - h)], FAINT, 1.5)
        text(289, by - 109, "10 m", 21, FAINT, anchor="rm")
        for d in (-100, -50, 0, 50, 100, 150, 200):
            x = horizontal(d)
            line([(x, by - 205), (x, by)], "#528080" if d == 0 else "#2c4849", 2 if d == 0 else 1)
        # Use the dense slow trace of the same ground and obstacle heights.
        for column, fill in ((3, WOOD), (2, EARTH)):
            edge = [(horizontal(p[0]), vertical(p[column])) for p in later[0] if -105 <= p[0] <= 205]
            poly = [(edge[0][0], by)] + edge + [(edge[-1][0], by)]
            draw.polygon([(round(x * scale), round(y * scale)) for x, y in poly], fill)
        for seq, color in ((early[i], CORN), (later[i], MINT)):
            line([(horizontal(d), vertical(z)) for d, z, *_ in seq if -105 <= d <= 205], color, 4.5)
        for x, (d, z, *_) in zip((1513, 1682), marks(later[i])):
            xx, yy = horizontal(d) * scale, vertical(z) * scale
            draw.ellipse((xx - 17, yy - 17, xx + 17, yy + 17), TEXT, INK, 4)
            text(x, by - 94, f"{abs(round(d))} m", 34, MINT, "bold", "mm")
            text(x, by - 54, "before" if d < 0 else "past", 24, FAINT, anchor="mm")
        stats.append(
            {"mode": pace, "initial_mps": PACES[i], "earlier": metrics(early[i]), "current": metrics(later[i])}
        )
    for d in (-100, -50, 0, 50, 100, 150, 200):
        text(horizontal(d), 984, f"{d} m" if d else "First crown", 23, TEXT if not d else FAINT, "bold", "mm")
    line([(56, 1024), (1744, 1024)], "#416164", 1)
    text(
        56,
        1082,
        "White dots mark where the new flight crosses 4 m above the ground. Distances are measured from the first crown.",
        27,
        FAINT,
    )
    image.resize((width, height), Image.Resampling.LANCZOS).save(output)
    return stats


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("before", type=Path)
    parser.add_argument("after", type=Path)
    parser.add_argument("image", type=Path)
    args = parser.parse_args()
    args.image.parent.mkdir(exist_ok=True, parents=True)
    stats = plot(passes(args.before), passes(args.after), args.image)
    result = {"rate": 60, "line": HOLLOW, "window_m": [-42, 95], "flights": stats}
    args.image.with_suffix(".json").write_text(json.dumps(result, indent=2) + "\n")
    print("Plotted", len(stats), "pairs of flights")


if __name__ == "__main__":
    main()
