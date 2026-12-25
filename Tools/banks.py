"""Keep the edge of a plunge pool behind its rock sill.

The river surface falls to zero under the valley sides. A wide basin
scooped out of an existing slope can uncover the underwater transition.
Check each side of the actual triangles and carry a low rim of rock along
the resulting contour. Leave the downstream gradient and bed intact.
"""

import numpy as np
from scipy import ndimage as nd


def spill(water, bed):
    """Largest visible fall along an incident edge at the wet end, in metres."""
    d = water - bed
    result = np.zeros_like(water)
    for dy, dx in ((0, 1), (1, 1), (1, 0), (0, -1), (-1, -1), (-1, 0)):
        here = np.s_[1:-1, 1:-1]
        there = np.s_[1 + dy : water.shape[0] - 1 + dy, 1 + dx : water.shape[1] - 1 + dx]
        exposed = np.clip(d[here] / np.maximum(d[here] - d[there], 0.001), 0.0, 1.0)
        result[here] = np.maximum(result[here], exposed * (water[here] - water[there]))
    return result


def seal_banks(water, bed):
    # Process the cirque, glacial run and approach to the confluence at
    # their native two-metre sampling. The two crest flights remain clear.
    window = np.s_[1210:1656, 1030:1261]
    x, y = np.arange(-500, -38, 2)[None, :], np.arange(-140, 752, 2)[:, None]
    channel = -91.0 + 65.0 * np.sin(y * 0.0072) - 0.185 * y + 19.0 * np.sin(y * 0.024)
    outside = abs(x - channel) > 8.0
    w, b = water[window], bed[window]
    # Steps and natural steep reaches are placed explicitly in watershed.
    gradient = ((y >= 276) & (y <= 302)) | ((y >= 448) & (y <= 462)) | ((y >= 538) & (y <= 642))
    edge = outside & ~gradient
    count = 0
    for _ in range(4):
        high = edge & (spill(w, b) > 0.84)
        if not high.any():
            break
        count += int(high.sum())
        # A ridge with broad shoulders, anchored at the height of the last
        # wet sample. The smoothing is confined to newly raised material.
        lip = np.where(high, w - b + 0.978, 0.0)
        top = lip.copy()
        for _ in range(6):
            top = np.maximum(top, nd.maximum_filter(top, 3) - 1.46)
        delta = nd.gaussian_filter(top, 0.821)
        b += np.maximum(delta, np.maximum(0.0, top - 0.42)) * np.clip(
            (abs(x - channel) - 5.0) / 3.0, 0.0, 1.0
        )
    if (spill(w, b)[edge] > 0.88).any():
        raise ValueError("Open water outside the river banks")
    print("Bedded rock at", count, "exposed bank samples")
