"""Cut a coastline through resistant beds in a two-metre DEM.

The four different rock horizons have a common dip but break along
different joints. Wave-cut platforms terminate at headlands. Inland of
the shelf the caprock sits on more deeply eroded shale. Beyond the fishing
grounds the escarpments carry much broader aprons of fallen stone.
"""

import numpy as np
from scipy import ndimage as nd


def sm(a, b, z):
    f = np.clip((z - a) / (b - a), 0.0, 1.0)
    return f * f * (3.0 - 2.0 * f)


def mix(a, b, f):
    return a + (b - a) * f


def benches(terrain, shore, bank, x, y, rough, mottle, fissure, ridgelets, crimp, pocks):
    # Work in a strip. The blend vanishes inside the strip at both ends.
    window = np.s_[:, 1518:1944]
    coast = shore[window]
    x = x[:, window[1]]
    summit = terrain[window]
    broad, fold, joint, rib, grain, chips = (
        q[window] for q in (rough, mottle, fissure, ridgelets, crimp, pocks)
    )
    remote = sm(601.0, 1563.0, abs(y))
    apron = sm(940.0, 1930.0, abs(y))
    guard = sm(51.0, 89.0, np.hypot(x - 826.0, y - 308.0))
    strength = sm(1.5, 10.0, summit) * sm(71.0, 133.0, bank[window])
    strength *= sm(571.0, 747.0, x) * sm(1250.0, 1167.0, x) * guard

    # Keep water and channels on their original datum. A signed distance
    # field measures retreat in metres even where an inlet turns sharply
    # and the gradient of the noise contour is extremely high.
    mask = coast > 0.0
    d = (nd.distance_transform_edt(mask) - nd.distance_transform_edt(~mask)).astype("f") * 2.0
    d += np.clip(coast * 0.247, -1.0, 1.0) + np.where(mask, -1.0, 1.0)
    close = nd.gaussian_filter(d, 1.0)
    broad_d = nd.gaussian_filter(d, 4.7)
    strike = mix(close, broad_d, 0.16 + 0.65 * remote)
    shear = 0.026 * y - 0.011 * (x - 877.0) + 0.83 * np.sin(0.013 * x - 0.017 * y)
    shift = np.tanh(3.8 * joint + 0.64 * grain)
    dip = 12.7 * np.sin(shear * 0.413) + 7.6 * fold + 3.75 * rib + 5.77 * shift
    fracture = 1.22 * grain + 0.943 * shift + 0.28 * chips + 1.01 * rib

    # Long and short cuts in different beds leave quite different ledges.
    # Maintain vertical support. Smooth the *setback*, not the final wall.
    def strip(q):
        return sm(-0.41, 0.46, nd.gaussian_filter(q, 3.9))

    toe = strip(0.83 * fold + 0.22 * joint + 0.23 * grain - 0.29 * rib - 0.077)
    mid = strip(0.74 * broad - 0.71 * rib - 0.39 * fold + 0.276 * np.sin(shear))
    last = strip(0.69 * joint + 0.42 * fold + 0.36 * broad - 0.347 * np.sin(0.36 * shear))
    rock = strip(0.91 * rib - 0.31 * joint + 0.638 * broad + 0.17)
    a = 1.5 + remote * 4.7 + toe * 3.6 + 7.3 * apron
    b = a + 3.83 + 10.9 * toe + 7.34 * remote + 6.8 * apron
    c = b + 4.79 + 16.6 * mid + 8.13 * remote + 9.1 * apron
    e = c + 5.82 + 14.8 * last + 8.71 * remote + 14.4 * apron
    p = strike + fracture + 1.72 * fold + (0.67 + 0.93 * remote) * shift
    q = strike + 0.71 * fracture - 1.76 * fold + 0.82 * grain
    r = strike + 0.51 * fracture - 1.41 * rib - 1.64 * shift
    s = strike + 1.4 * grain + 1.22 * joint + 1.7 * rib + 0.183 * chips
    # Offset the strata along strike. The amount of material lost above
    # each layer varies between coves. On resistant promontories the beds
    # merge into a single stepped scarp.
    lower = 9.0 + 14.1 * toe + 0.33 * dip + 2.21 * joint
    middle = 27.0 + 0.048 * abs(y) + 22.21 * rock + 0.73 * dip + 3.35 * rib
    crown = 69.0 + 0.067 * abs(y) + 24.71 * mid + 0.87 * dip + 12.4 * broad
    climb = 0.52 * chips + 0.94 * grain + 1.38 * rib
    span1 = 2.0 + 3.1 * remote + 3.7 * apron
    span2 = 2.22 + 1.68 * (1.0 - rock) + 4.83 * remote + 5.78 * apron
    span3 = 2.37 + 2.1 * rock + 4.9 * remote + 7.81 * apron
    span4 = 3.61 + 2.6 * mid + 6.1 * remote + 7.9 * apron
    shelf = mix(2.7 + 0.77 * d, lower + 0.292 * d, sm(-2.1, a + span1, p))
    shelf = mix(shelf, np.maximum(lower + 3.1, middle + 0.37 * (d - b)), sm(b - span2, b + span2, q))
    shelf = mix(shelf, np.maximum(middle + 3.1, crown + 0.29 * (d - c)), sm(c - span3, c + span3, r))
    shelf = mix(shelf + climb, summit, sm(e - span4, e + span4, s))
    # Detached blocks cannot support a 280 m sheer wall. Progressively
    # reduce their height according to the width of the supporting mass.
    cap = np.minimum(summit, nd.grey_closing(shelf, size=5))
    for width, relief in [(5, 6.0), (11, 21.0), (19, 46.0), (33, 106.0)]:
        bench = nd.grey_opening(cap, size=width)
        loss = np.maximum(0.0, cap - bench - relief)
        cap -= loss * (0.94 - 0.09 * remote)
    cap = mix(cap, nd.gaussian_filter(cap, 0.823), 0.389)
    cap = mix(cap, nd.gaussian_filter(cap, 2.81), 0.84 * apron)
    terrain[window] = mix(summit, np.minimum(summit, cap), strength)
