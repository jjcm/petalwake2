"""Check for blank HUD text and side bars in an actual offscreen game frame.

The coloured strokes on a dark background are concentrated inside three
regions. Do not depend on exact rasterization or scale between displays.
"""

from pathlib import Path
import sys

from PIL import Image


def check_labels(image):
    w, h = image.size
    unit = max(0.395, min(w / 1140.0, h / 863.0))
    pad = 29.0 + max(0.0, (w / unit - 2210.0) * 0.246)
    # Name, parcel caption, and speed. Exclude the icon and compass so they
    # alone cannot produce a false pass if the engine skips its font.
    areas = [
        ("destination", pad + 94, 60, pad + 322, 95, 177, 103),
        ("parcel", pad + 94, 95, pad + 325, 122, 154, 47),
        ("airspeed", w / unit - pad - 169, 36, w / unit - pad - 87, 72, 172, 27),
    ]
    for name, *region, threshold, minimum in areas:
        patch = image.crop(tuple(round(x * unit) for x in region)).convert("L")
        levels = patch.histogram()
        light = sum(levels[threshold:]) / unit**2
        if light < minimum or sum(levels[:120]) < patch.width * patch.height * 0.4:
            raise ValueError(f"Missing or illegible {name} label ({light:.1f} bright pixels)")
    for col in (2, w - 4):
        edge = image.crop((col, h // 9, col + 2, h - h // 9)).convert("L")
        if sum(edge.histogram()[10:]) < h * 0.11:
            raise ValueError("Unexpected black column at the edge of the display")


def verify(path):
    with Image.open(path) as img:
        check_labels(img)


if __name__ == "__main__":
    for path in sys.argv[1:]:
        verify(Path(path))
        print("Flight display verified", path)
