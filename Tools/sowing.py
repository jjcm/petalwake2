"""Integrate meadow islands into a filtered coverage field for long views.

R and G are independent distributions of small flower clusters. B carries
the leafy undersides and A holds the lightness of individual petals.
The field wraps in both axes. The two sets use different rotations and
scales on the hillside and are coloured by the actual colony field.
"""

from pathlib import Path
import math
import random

from PIL import Image, ImageDraw

EDGE = 2048
SUPER = 3
PERIOD = 48.0
SCALE = EDGE * SUPER / PERIOD


def meadow():
    rng = random.Random(130915)
    roll = rng.uniform
    n = EDGE * SUPER
    layers = [Image.new("L", (n, n)) for _ in range(4)]
    masks = [ImageDraw.Draw(field) for field in layers]

    def head(layer, cx, cy, rad, value, lobes):
        # Draw a tilted, scalloped rosette and its own stamp of shade.
        phi = roll(0, math.tau)
        ax, ay = math.cos(phi), math.sin(phi)
        angle = roll(0.57, 1.04)
        points = []
        for k in range(2 * lobes):
            a = k * math.pi / lobes
            length = rad * (1.0 if k % 2 else roll(0.56, 0.92))
            x = math.cos(a) * length
            y = math.sin(a) * length * angle
            points.append((ax * x - ay * y, ax * y + ay * x))
        left, right = (cx - rad * 2.2) % PERIOD, (cy - rad * 2.2) % PERIOD
        for i in range(1 + (left + rad * 4.4 >= PERIOD)):
            for j in range(1 + (right + rad * 4.4 >= PERIOD)):
                x = (left + rad * 2.2 - i * PERIOD) * SCALE
                y = (right + rad * 2.2 - j * PERIOD) * SCALE
                stamp = [(x + u * SCALE, y + v * SCALE) for u, v in points]
                masks[layer].polygon(stamp, value)
                if not layer:
                    masks[3].polygon(stamp, rng.randint(86, 255))
                    masks[2].polygon(
                        [
                            (x + (1.37 * u - 0.45 * rad) * SCALE, y + (1.37 * v + 0.5 * rad) * SCALE)
                            for u, v in points
                        ],
                        rng.randint(137, 255),
                    )

    for layer, density in enumerate((1.57, 1.31)):
        for _ in range(round(PERIOD**2 * density)):
            ox, oy = roll(0, PERIOD), roll(0, PERIOD)
            count = rng.choice((1, 2, 2, 3, 3, 3, 4, 5))
            radius = roll(0.046, 0.107) if not layer else roll(0.037, 0.091)
            first = roll(0, math.tau)
            for k in range(count):
                turn = first + 2.39996 * k
                radius2 = radius * math.sqrt(k) * roll(1.15, 2.79)
                head(
                    layer,
                    ox + radius2 * math.cos(turn),
                    oy + radius2 * math.sin(turn),
                    radius * roll(0.77, 1.29),
                    rng.randint(201, 255),
                    rng.randint(5, 9),
                )
    result = [layer.resize((EDGE, EDGE), Image.Resampling.LANCZOS) for layer in layers]
    return Image.merge("RGBA", result)


if __name__ == "__main__":
    meadow().save(Path(__file__).parent / "Scans/Sowing.png", compress_level=4)
