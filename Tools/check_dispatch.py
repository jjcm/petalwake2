"""Read the in-game panels of the playable story at three aspect ratios."""

import math
import sys
from pathlib import Path

from check_round import FALL, FLY, RISE, WALK, require, takes
from PIL import Image


def hint_alpha(frames):
    # Counter.cpp moves the landing panel into the space left by
    # the flight key strip. Replay its fade at the 30 Hz study rate.
    alpha, idle = 1.0, 10.0
    for row in frames:
        idle = idle + 1 / 30 if row["speed"] < 1.5 else 0.0
        showing = idle > 0.854
        alpha += (float(showing) - alpha) * (1.0 - math.exp(-(6.6 if showing else 4.0) / 30))
    return alpha


def inspect(shot, idx, snapshot, hints=1.0):
    checked = 0
    w, h = shot.size
    u = max(0.395, min(w / 1140, h / 863))
    cx, bottom = w / (2 * u), h / u
    pad = 29 + max(0, (w / u - 2210) * 0.246)

    def panel(x1, y1, x2, y2, title, *, gold=False, mint=False):
        nonlocal checked
        box = tuple(round(n * u) for n in (x1, y1, x2, y2))
        context = f"{idx}, {w} x {h}, {title}"
        require(
            box[0] >= 0 and box[1] >= 0 and box[2] <= w and box[3] <= h,
            "Clipped region on shot " + context,
        )
        region = shot.crop(box).convert("RGB")
        pixels = list(
            region.get_flattened_data() if hasattr(region, "get_flattened_data") else region.getdata()
        )
        dark = sum(r < 92 and g < 127 and b < 140 for r, g, b in pixels)
        if gold:
            bright = sum(r > 182 and g > 129 and b < r - 39 for r, g, b in pixels)
        elif mint:
            bright = sum(g > 171 and b > 122 and r < g - 22 for r, g, b in pixels)
        else:
            bright = sum(max(r, g, b) > 167 and min(r, g, b) > 125 for r, g, b in pixels)
        require(
            dark > 0.49 * len(pixels) and bright > max(9, 0.013 * len(pixels)),
            f"Unreadable {context}, {dark} dark and {bright} bright of {len(pixels)}",
        )
        checked += 1

    if idx in (0, 1, 2, 4, 8, 9, 10):
        panel(pad + 94, 61, pad + 322, 91, "objective")
        panel(pad + 94, 93, pad + 312, 118, "address")
    if idx == 0:
        panel(cx - 341, bottom - 80, cx - 249, bottom - 48, "walk", gold=True)
        panel(cx + 213, bottom - 80, cx + 255, bottom - 48, "pet", mint=True)
    if idx == 1:
        panel(cx - 326, bottom - 167, cx + 326, bottom - 106, "controls")
    if idx in (2, 4):
        panel(cx - 42, bottom - 139, cx + 109, bottom - 106, "interaction")
    if idx in (3, 5, 6, 7):
        expected = {3: 6, 5: 0, 6: 2, 7: 4}[idx]
        require(snapshot["speaker"] == expected, "Different person at the counter")
        panel(cx - 322, bottom - 188, cx - 222, bottom - 160, "speaker", gold=True)
        for line in (138, 112):
            panel(cx - 322, bottom - line - 12, cx + 209, bottom - line + 12, "conversation")
        panel(cx - 284, bottom - 83, cx + 100, bottom - 58, "accept", mint=True)
        panel(cx + 174, bottom - 84, cx + 309, bottom - 58, "later")
    if idx in (8, 9):
        centre = bottom - 77 - 78 * hints
        panel(cx - 173, centre - 24, cx + 174, centre + 24, "land")
    return checked


def cleared(folder):
    # The opening shot places the objective over dark firs at 32:9
    # and pale sky at 16:9. Test the disappearance of known icon,
    # type and panel pixels directly, independent of the background.
    with Image.open(folder / "study-00000.png") as shown, Image.open(folder / "study-00012.png") as hidden:
        require(shown.size == hidden.size, "HUD toggle changed resolution")
        w, h = shown.size
        u = max(0.395, min(w / 1140, h / 863))
        pad = 29 + max(0, (w / u - 2210) * 0.246)
        cx, bottom = w / (2 * u), h / u
        for label, bounds, panel_change, type_change in [
            ("objective", (pad + 34, 48, pad + 218, 115), 0.16, 0.24),
            ("controls", (cx - 341, bottom - 80, cx + 255, bottom - 48), 0.52, 0.84),
        ]:
            box = tuple(round(x * u) for x in bounds)
            source, dest = (img.crop(box).convert("RGB") for img in (shown, hidden))
            pixels = source.width * source.height
            foreground = missing = changed = 0
            for y in range(source.height):
                for x in range(source.width):
                    a, b = source.getpixel((x, y)), dest.getpixel((x, y))
                    delta = sum(abs(f - g) for f, g in zip(a, b))
                    changed += delta > 105
                    if min(a) > 137 or (a[0] > 182 and a[1] > 129 and a[2] < a[0] - 39):
                        foreground += 1
                        missing += delta > 142
            require(changed > panel_change * pixels, f"{label} panel still visible")
            require(foreground > pixels * 0.04 and missing > type_change * foreground, f"{label} still visible")


def check(folder, verbose=True):
    trials = list(takes(folder))
    shots = [rows[-1] for rows in trials]
    require(len(shots) == 13, "Missing HUD capture")
    require(
        shots[0]["travel"] == WALK and shots[0]["deck"] and not shots[0]["available"], "Expected the balcony"
    )
    require(shots[2]["nearest"] == 6 and shots[4]["available"] == 1, "Missing first pickup")
    require(
        shots[8]["travel"] == FLY and 0 < shots[8]["hold"] < 0.38 and shots[8]["danger"] < 1,
        "Missing quiet approach",
    )
    require(shots[9]["danger"] > 1 and shots[9]["hold"] > 0.0, "Missing fast approach")
    tumble = [r["travel"] for r in trials[10]]
    require(FALL in tumble and RISE in tumble and tumble.index(FALL) < tumble.index(RISE)
            and tumble[-6:] == [WALK] * 6, "Expected a complete tumble and rise before the marker check")
    require(
        shots[10]["travel"] == WALK and shots[10]["separate"] and shots[10]["broom_gap"] > 8,
        "Broom marker unavailable",
    )
    require(shots[11]["chart"], "Map did not open on foot")
    require(not shots[0]["hide"] and shots[12]["hide"], "H did not change HUD state")
    cleared(folder)

    checked = 0
    for idx in range(len(shots)):
        with Image.open(folder / f"study-{idx:05d}.png") as shot:
            checked += inspect(shot, idx, shots[idx], hint_alpha(trials[idx]))
            w, h = shot.size
    if verbose:
        print(f"Checked {checked} text and control regions at {w} x {h}, four senders, landing and recovery")
    return checked


if __name__ == "__main__":
    for item in sys.argv[1:]:
        check(Path(item))
