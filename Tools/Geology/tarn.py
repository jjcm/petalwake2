"""A spring tarn in the two low hollows below the glacial moraine.

The main pool and its shallower lobe have a common level. Project the
shelving edge back onto the original outcrops, leaving narrow points and
some of the submerged ridges visible from above. The water plane ends
*inside* dry land. See the independent lip test in validate_valley.py.
"""

from __future__ import annotations
import numpy as np
from scipy import ndimage as nd

LEVEL = 524.25
WINDOW = np.s_[575:841, 1046:1399]


def sm(a, b, z):
    f = np.clip((z - a) / (b - a), 0.0, 1.0)
    return f * f * (3.0 - 2.0 * f)


def mix(a, b, f):
    return a + (b - a) * f


def tarn(survey, water, mottle, rough, crimp, pocks):
    sy, sx = WINDOW
    x = (np.arange(sx.start, sx.stop, dtype="f")[None, :] - 1280.0) * 2.0
    y = (np.arange(sy.start, sy.stop, dtype="f")[:, None] - 1280.0) * 2.0
    z = survey[WINDOW]
    m, h, c, r = [a[WINDOW] for a in (mottle, rough, crimp, pocks)]
    # The scoured trough lies along the old direction of the ice.
    # Below the lip a gentler valley has formed in the fine sediment.
    u = 0.831 * (x + 120.0) + 0.556 * (y + 1144.0)
    v = 0.831 * (y + 1144.0) - 0.556 * (x + 120.0)
    slide = nd.gaussian_filter(z, (3.4, 4.2))
    glade = sm(-391.0, -224.0, x) * sm(408.0, 270.0, x) * sm(-1410.0, -1302.0, y) * sm(-913.0, -994.0, y)
    slope = np.hypot(*np.gradient(slide, 2.0))
    talus = glade * sm(1.28, 0.394, slope)
    z[:] = mix(z, slide + 0.18 * (z - slide), talus * 0.722)

    # The hollows overlap at a constriction on the eastern side. Do
    # not disturb the pass immediately to the west or the final chalet.
    def basin(a, b, ll, w, dip):
        t = u - a
        wavy = v - b + t * dip + 4.6 * np.sin(t * 0.081) + 2.41 * m
        return w * (np.hypot(t / ll, wavy / w) - 1.0)

    inlet = basin(-34.0, 5.0, 73.0, 36.0, -0.18)
    lower = basin(59.0, 0.0, 48.0, 31.0, 0.261)
    fan = basin(-3.0, 31.0, 54.0, 20.0, 0.083)
    lake = np.minimum(np.minimum(inlet, lower), fan)
    strike = 0.062 * u + 0.217 * v + 0.00113 * u * v + 0.238 * m
    plane = np.sin(strike + 0.83 * c)
    channel = np.cos(2.16 * strike + 0.35 * m + 0.36 * c)
    ledge = 2.31 * plane + 0.669 * channel + 4.66 * m + 3.67 * h + 3.48 * c + 1.31 * r
    distance = nd.gaussian_filter(lake + ledge, 0.791)
    sill = nd.gaussian_filter(lake, 0.837)
    residual = z - nd.gaussian_filter(z, 8.1)
    ripple = 0.19 * c + 0.09 * r + 0.082 * plane
    # A shallow shelf shades into green gravel, dropping to a deep blue
    # centre. Let the measured ridges and the two headlands cross the lip.
    profile = distance * (0.216 + 0.071 * sm(-0.4, 0.49, h)) - 0.71 * sm(-1.0, -4.0, distance)
    ridge = 1.77 * sm(8.0, -2.0, abs(v + 7.0 + 0.214 * u)) * sm(0.0, -21.0, u)
    depth = np.maximum(profile, -8.73 + 0.382 * residual + 1.74 * m + 2.13 * h)
    lift = sm(-12.0, 6.0, distance)
    proposed = (
        LEVEL + depth + 0.34 * residual + ripple + ridge + lift * sm(3.0, 23.0, sill) * 0.38 * (z - LEVEL)
    )
    bank = sm(59.0, 3.0, sill)
    floor = mix(z, proposed, bank)
    # Keep a buried margin to the drawn edge, using a smooth max at
    # the outside of the rim. A wet vertex never touches the ramp.
    extrude = sm(33.0, 16.0, sill) * sm(2.8, 12.0, sill)
    minimum = LEVEL + 1.46 + ripple + 0.63 * m
    floor += extrude * np.maximum(0.0, minimum - floor)
    z[:] = floor
    water[WINDOW] = np.maximum(water[WINDOW], LEVEL * sm(27.0, 18.0, sill))
    return sill


def level_tarn(survey, water):
    # The erosion pass drops an occasional single boulder-sized pit
    # outside the lake. Pack just those holes with shore gravel.
    b = survey[WINDOW]
    w = water[WINDOW]
    label, n = nd.label(w > b - 0.0125, np.ones((3, 3)))
    main = int(np.argmax(np.bincount(label.ravel())[1:])) + 1
    small = (label > 0) & (label != main)
    if np.count_nonzero(small) > 52:
        raise ValueError("Isolated melt ponds")
    b[small] = np.maximum(b[small], w[small] + 0.19)
