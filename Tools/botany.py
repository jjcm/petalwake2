"""Original procedural foliage masks. Build a texture atlas from branching
systems at three scales. Each frond is rooted at bottom centre. The far LODs
preserve the same taper, branch levels, palette and negative space."""

from math import pi, sin, cos
from pathlib import Path
import random

import numpy as np
from PIL import Image, ImageDraw
from scipy.ndimage import distance_transform_edt

N = 1024
rng = random.Random(22188)
r = rng.uniform


def polar(a, l):
    return complex(sin(a) * l, -cos(a) * l)


def xy(z):
    return (int(z.real + 0.5), int(z.imag + 0.5))


def shade(rgb, k):
    return tuple(min(255, max(0, int(a * k))) for a in rgb) + (255,)


def twig(a, b, w, c):
    d.line([xy(a), xy(b)], fill=c, width=max(1, round(w)))


def leaf(a, v, w, color):
    right = v * 1j * w
    light = r(0.66, 1.12)
    edge = a + v * r(0.36, 0.69)
    d.polygon(
        [xy(z) for z in (a, edge + right, a + v * 0.76 + right * 0.71, a + v, edge)], shade(color, light)
    )
    d.polygon(
        [xy(z) for z in (a, edge - right, a + v * 0.78 - right * 0.52, a + v, edge)],
        shade(color, light * r(0.66, 1.23)),
    )
    if abs(v) > 22:
        twig(a, a + v * 0.79, 1, shade(color, 1.29 * light))


def fir(a, axis, l, w, depth, k, kind=0):
    b = a + polar(axis, l)
    pine = [(87, 137, 88), (156, 176, 74), (80, 127, 99)][kind]
    twig(a, b, w, shade((120, 93, 60), k))
    if depth == 0:
        for i in range(36):
            f = (i + r(0, 1)) / 36
            v = a + (b - a) * f
            size = r(0.09, 0.31) * l * (1.0 - 0.41 * f)
            twig(
                v,
                v + polar(axis + (-1 if i % 2 else 1) * r(0.21, 1.52), size),
                w * r(0.43, 1.3),
                shade(pine, k * r(0.71, 1.35) * (0.61 + f * 0.69)),
            )
        return
    n = 29 if depth > 1 else 17
    for i in range(n):
        f = (i + r(0.15, 0.85)) / n
        sign = 1 if i % 2 else -1
        side = axis + r(0.42, 1.4) * sign * (1 - f * 0.39)
        h = l * r(0.15, 0.41) * (0.48 + 0.52 * sin(pi * (0.17 + f * 0.8))) * (1 - 0.55 * f)
        fir(
            a + (b - a) * f,
            side,
            h,
            max(1, w * 0.47),
            depth - 1,
            k * (0.71 + 0.46 * f) * r(0.87, 1.17),
            kind,
        )
    if depth == 1:
        for i in range(25):
            f = r(0.2, 1)
            twig(
                a + (b - a) * f,
                a + (b - a) * f + polar(axis + r(-0.86, 0.86), r(0.05, 0.15) * l),
                w * 0.46,
                shade(pine, k * r(0.81, 1.21)),
            )


def petals(o, size, k, far=False):
    pink = (252, 181, 183) if r(0, 1) > 0.4 else (254, 211, 197)
    z = r(0, 2 * pi)
    for j in range(5 if not far else 3):
        v = o + polar(j * 2.4 + z, size * 0.53)
        radius = size * r(0.38, 0.67)
        d.ellipse(
            (v.real - radius, v.imag - radius, v.real + radius, v.imag + radius),
            shade(pink, k * r(0.83, 1.16)),
        )
    if size > 3:
        a = size * 0.27
        d.ellipse((o.real - a, o.imag - a, o.real + a, o.imag + a), shade((235, 144, 79), k))


def leafSpray(a, axis, l, w, dep, k, bloom=False, small=False):
    v = polar(axis, l)
    twig(a, a + v, w, shade((102, 79, 49), k))
    if dep:
        for j in range(8 if dep > 1 else 6):
            f = (j + r(0.2, 0.93)) / (8 if dep > 1 else 6)
            t = axis + r(0.28, 1.34) * (1 if j % 2 else -1)
            leafSpray(
                a + f * v,
                t,
                l * r(0.35, 0.56) * (1 - 0.38 * f),
                max(w * 0.42, 1),
                dep - 1,
                k * r(0.76, 1.18) * (0.74 + 0.42 * f),
                bloom,
                small,
            )
    else:
        for j in range(13):
            f = (j + r(0.1, 0.96)) / 13
            tip = a + v * f
            u = polar(axis + r(0.22, 1.84) * (1 if j % 2 else -1), l * r(0.2, 0.59))
            color = shade((132, 172, 74), k * r(0.64, 1.36))[:3]
            leaf(tip, u, r(0.18, 0.4), color)
            if bloom and r(0, 1) < 0.69:
                for m in range(3):
                    petals(tip + u * r(0.13, 1.3), abs(u) * r(0.19, 0.56), k * r(0.83, 1.21), small)


def pineTree(variant):
    origin = complex(509, 1005)
    twig(origin, origin - 958j, 22, shade((68, 54, 39), 1))
    for i in range(102):
        f = (i + r(0, 1)) / 102
        a = origin - (100 + f * 838) * 1j + complex(r(-9, 9), r(-12, 14))
        sign = 1 if i % 2 else -1
        limb = (1 - f) ** 0.69 * r(0.47, 1.12) * 374 + 14
        if variant == 1 and f < 0.25:
            limb *= 0.53 + f * 1.7
        axis = (r(1.44, 2.21) - f * 0.31) * sign
        k = r(0.55, 1.21) * (0.53 + 0.62 * f) * (0.84 if i % 3 else 1.14)
        v = polar(axis, limb)
        twig(a, a + v, 3, shade((69, 59, 41), k))
        for j in range(16):
            g = (j + r(0.04, 0.95)) / 16
            b = a + v * g + sin(g * pi) * limb * 0.154j
            length = limb * r(0.15, 0.43) * (1 - 0.61 * g) + 5
            ang = axis + r(-1.93, 1.0) * sign
            fir(b, ang, length, 2.85, 0, k * r(0.74, 1.33) * (0.63 + g * 0.68), variant)
            leaf(
                b,
                polar(ang, length * 0.94),
                r(0.14, 0.47),
                shade((73, 125, 78) if not variant else (138, 170, 69), k)[:3],
            )
    fir(origin - 904j, 0.02, 75, 3, 1, 0.86, variant)


def crown(bloom):
    trunk = complex(512, 1008)
    fork = trunk - 408j
    twig(trunk, fork, 31, shade((71, 54, 45), 1))
    for i in range(20):
        a = fork + r(-130, 167) * 1j
        angle = (r(0.14, 1.53)) * (1 if i % 2 else -1)
        b = a + polar(angle, r(84, 264))
        twig(a, b, r(4, 17), shade((83, 58, 43), 1))
        for j in range(6):
            f = (j + r(0.1, 0.84)) / 6
            c = a + (b - a) * f
            v = polar(angle * r(0.2, 1.37), r(36, 168))
            twig(c, c + v, 3, shade((94, 63, 42), 0.82))
            k = r(0.81, 1.36) * (1.10 - (c.imag + v.imag) / 1430)
            leafSpray(c + v, r(-1.54, 1.54), r(40, 111), 3, 2, k, bloom, True)
    for j in range(8):
        leafSpray(
            fork - 261j + complex(r(-75, 92), r(-20, 42)),
            r(-0.91, 0.94),
            r(110, 156),
            4,
            2,
            0.93,
            bloom,
            True,
        )


def painted_leaf(a, v, wide, col, light):
    """A folded blade with asymmetric teeth, veins and a pale rib."""
    bow = r(-0.062, 0.118)

    def point(t, f):
        return a + v * t + v * 1j * (bow * t * (1.0 - t) * 4 + f * wide * max(0.0, sin(t * pi)) ** 0.756)

    for sign in (-1, 1):
        gloss = r(0.728, 0.968) if sign < 0 else r(1.027, 1.216)
        tooth = [point(j / 34.0, sign * r(0.83, 0.947) if j % 2 else sign) for j in range(35)]
        curve = [point(j / 10.0, -0.01 * sign) for j in range(10, -1, -1)]
        d.polygon([xy(z) for z in tooth + curve], fill=shade(col, light * gloss))
        for j in range(1, 7):
            f = 0.031 + j * 0.113
            twig(point(f, 0), point(f + 0.19, sign * 0.79), 1.47, shade(col, light * gloss * 1.173))
    d.line([xy(point(j / 23.0, 0)) for j in range(21)], fill=shade((207, 221, 115), light * 0.937), width=2)


def orchard_blossom(centre, span, k):
    """Five cleft petals, rosy heart, pollen and fine radiating stamens."""
    spin = r(0, 2 * pi)
    pink = r(0.0, 1.0)
    for j in range(5):
        o = spin + j * (2.0 * pi / 5.0)
        a = polar(o + r(-0.074, 0.082), r(0.867, 1.123) * span)
        b = a * 1j * r(0.47, 0.624)
        tone = k * r(0.86, 1.16)
        origin = (241, 88 + pink * 38, 126 + pink * 37)
        margin = (255, 218 + pink * 35, 208 + pink * 42)
        for q in range(9):
            f = q / 8.0
            col = tuple(p + (h - p) * f for p, h in zip(margin, origin))
            petal = [
                (0.0, 0.0),
                (0.436, -0.871),
                (0.763, -0.896),
                (0.956, -0.764),
                (1.063, -0.369),
                (0.919, 0.0),
                (1.053, 0.312),
                (0.93, 0.731),
                (0.631, 0.97),
                (0.32, 0.74),
            ]
            points = [xy(centre + (a * x + b * y) * (1.0 - 0.1 * q)) for x, y in petal]
            d.polygon(points, fill=shade(col, tone))
        for sign in [-1, 1]:
            twig(centre + a * 0.17, centre + a * 0.66 + b * sign * 0.327, 1, shade((250, 192, 191), tone))
    for j in range(12):
        p = centre + polar(j * 2.4014 + spin, r(0.16, 0.382) * span)
        twig(centre, p, 1.5, shade((255, 244, 173), k))
        w = max(1.625, span * 0.047)
        d.ellipse((p.real - w, p.imag - w, p.real + w, p.imag + w), shade((245, 175, 38), k))


def orchard_spray(base, pink):
    # A 50–85 cm final shoot. Draw the axis first so the overshooting
    # florets and leaves can sit on either side of the wood.
    spine = []

    def paint(points, w, co):
        d.line([xy(z) for z in points], fill=co, width=round(w), joint="curve")

    for j in range(11):
        t = j / 10
        a = base + complex(47 * sin(t * 6.8) - 91 * t, -839 * t)
        if j:
            width = 13.0 - j * 0.913
            paint([spine[-1], a], width, shade((115, 72, 49), 0.861 + 0.05 * j))
            paint([spine[-1] - width * 0.176, a - width * 0.176], width * 0.27, shade((164, 118, 71), 1.0))
        spine.append(a)
    ends = []
    blooms = []
    for j in [1, 2, 3, 5, 6, 7, 8, 9, 10]:
        sign = 1 if j % 2 else -1
        t = j / 10
        angle = sign * (r(0.74, 1.55) * (1.0 - 0.317 * t))
        start = spine[j]
        vec = polar(angle, r(235, 298) * (1.0 - 0.47 * t))
        end = start + vec
        twig(start, end, 4.3, shade((125, 79, 48), 1.14))
        for q in range(4):
            f = (q + 0.64) / 4
            pole = angle + (1 if q % 2 else -1) * r(0.81, 1.531)
            a = start + vec * f
            v = polar(pole, r(99, 179) if pink else r(134, 216))
            stem = a + v * 0.183
            twig(a, stem, 2.7, shade((116, 108, 52), 1.0))
            green = (131, 161, 64) if pink else (113, 163, 65)
            ends.append((stem, v, r(0.183, 0.337), green, r(0.531, 1.28) * (0.73 + 0.372 * t)))
        if pink:
            for k in range(3 if j % 3 else 4):
                stem = start + vec * r(0.39, 0.87)
                a = stem + polar(angle + r(-1.4, 1.4), r(71, 158))
                twig(stem, a, 2.6, shade((178, 86, 64), r(0.76, 1.14)))
                blooms.append((a, r(36, 68), r(0.82, 1.18) * (0.846 + 0.207 * t)))
    rng.shuffle(ends)
    for args in ends:
        painted_leaf(*args)
    for args in blooms:
        orchard_blossom(*args)


def tuft(style):
    for i in range(118):
        offset = r(-399, 399)
        o = complex(512 + offset, 1000 + r(-38, 19))
        up = (1.0 - 0.44 * abs(offset / 440)) * r(234, 940)
        bend = r(-134, 134) + 0.37 * offset
        hue = (166, 183, 79) if style != 1 else (118, 162, 75)
        lum = r(0.47, 1.19)
        width = r(4.5, 16)
        last = o
        for j in range(6):
            f = (j + 1) / 6
            c = o + complex(bend * f * f, -up * f)
            twig(last, c, width * (1 - 0.82 * f), shade(hue, lum * (0.46 + 0.62 * f)))
            last = c
        if style == 2 and i % 2 == 0:
            for j in range(9):
                g = 0.80 + 0.022 * j
                v = o + complex(bend * g * g, -up * g)
                leaf(v, polar(r(-0.44, 0.44), r(13, 58)), 0.17, (208, 190, 121))
        if style == 3 and i % 3 == 0:
            color = rng.choice([(255, 241, 195), (249, 186, 35), (246, 104, 116), (172, 156, 248)])
            for j in range(7):
                leaf(c, polar(j * 0.898, r(23, 54)), 0.39, color)


def fern():
    for i in range(9):
        u = polar((i - 4) * 0.26, r(432, 632) * (1 - 0.081 * abs(i - 4)))
        o = complex(512, 997)
        for k in range(22):
            f = (k + 1) / 22
            a = o + u * f - 0.35j * abs(u) * sin(f * 2.0)
            twig(o, a, 2, shade((123, 151, 77), 0.73))
            for t in (-1, 1):
                v = (u / abs(u)) * polar((i - 4) * 0.1 + t * 1.16, (1 - f) * 118 + 22) * 1j
                leaf(a, v, 0.154, shade((114, 163, 76), r(0.61, 1.23))[:3])


if __name__ == "__main__":
    atlas = Image.new("RGBA", (4 * N, 4 * N))
    for slot in range(16):
        field = Image.new("RGBA", (N, N))
        d = ImageDraw.Draw(field)
        base = complex(512, 991)
        if slot < 2:
            fir(base, 0, 887, 21, 2, 1.06, slot)
        elif slot < 4:
            leafSpray(base, 0, 578, 19, 3, 1.1, slot == 3)
        elif slot < 6:
            for j in range(37):
                o = base + complex(r(-170, 170), r(-713, -321))
                twig(base, o, 3, shade((82, 58, 35), 0.7))
                leafSpray(o, r(-1.6, 1.6), r(96, 261), 6, 2, r(0.69, 1.14), slot == 5)
        elif slot <= 7:
            pineTree(slot - 6)
        elif slot <= 9:
            crown(slot == 9)
        elif slot == 10:
            for i in range(14):
                fir(
                    base + complex(r(-80, 80), -r(36, 444)),
                    r(-0.86, 0.86),
                    r(245, 500),
                    6,
                    1,
                    r(0.67, 1.12),
                    2,
                )
        elif slot == 11:
            fern()
        else:
            tuft(slot - 12)
        if slot in (10, 15):
            # Preserve the other species when refining the near branches.
            state = rng.getstate()
            rng.seed(15812 + slot * 889)
            field = Image.new("RGBA", (N + 512, N + 512))
            d = ImageDraw.Draw(field)
            orchard_spray(base + complex(256, 256), slot == 15)
            bounds = field.getbbox()
            assert min(bounds[:2]) > 0 and max(bounds[2:]) < field.width, bounds
            rng.setstate(state)
        # Fit generated species to their UV envelopes, leave a gutter for mipmaps.
        tile = Image.new("RGBA", (N, N))
        tile.paste(field.crop(field.getbbox()).resize((N - 44, N - 44), Image.Resampling.LANCZOS), (22, 22))
        rgba = np.array(tile)
        indices = distance_transform_edt(rgba[:, :, 3] < 128, return_distances=False, return_indices=True)
        rgba[:, :, :3] = rgba[indices[0], indices[1], :3]
        atlas.paste(Image.fromarray(rgba), (N * (slot % 4), N * (slot // 4)))
    atlas.save(Path(__file__).parent / "Scans/Botany.png", compress_level=3)
