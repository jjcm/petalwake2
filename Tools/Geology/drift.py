"""Pack wind scour and the small-scale relief of the thawing snow.

The 2 m survey and the melted mass from frost.py are the only inputs.
Positive relief and a long upwind fetch expose rock. Snow recedes in
streaks along the actual fall line. Track both directions of the stream
for the fine grooves, only uphill to locate runout below exposed crags.
"""

from pathlib import Path
from PIL import Image
from scipy import ndimage as nd
import numpy as np

ROOT = Path(__file__).resolve().parents[2]
SCANS = ROOT / "Tools/Scans"
SIDE = 2561


def smooth(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def stream(z, signals, side, steps):
    # Trace points on the high ground only, with a gradient sampled
    # at the current point every two metres.
    y, x = np.nonzero(z > 422)
    where = np.array([y, x], dtype="f")
    dy, dx = np.gradient(nd.gaussian_filter(z, 1.46), 2.0)
    inv = side / np.sqrt(dx * dx + dy * dy + 0.035)
    u, v = dy * inv, dx * inv
    total = np.zeros((len(signals), len(y)), dtype="f")

    def sample(field):
        return nd.map_coordinates(field, where, order=1, mode="nearest")

    for k in range(steps):
        where += np.array([sample(u), sample(v)])
        weight = 1.0 - k / steps
        for band, layer in zip(total, signals):
            band += sample(layer) * weight
    out = np.zeros((len(signals), *z.shape), dtype="f")
    out[:, y, x] = total * (2.0 / (steps + 1))
    return out


def carve(z, crust):
    blur = nd.gaussian_filter
    rng = np.random.default_rng(715)
    fine = blur(z, 0.87)
    bed = blur(z, 2.3)
    shoulder = blur(z, 6.8)
    y, x = np.gradient(bed, 2.0)
    grade = np.hypot(x, y)
    convex = bed - shoulder
    micro = fine - bed
    # Project upwind over three distances. A wall or shoulder casting
    # a sheltering wake slows erosion on the side behind it.
    ledge = 0.0
    for length in (3.4, 9.0, 24.0):
        upwind = nd.shift(fine, (0.556 * length, 0.831 * length), order=1, mode="nearest")
        ledge = np.maximum(ledge, (upwind - fine) / (2.0 * length))
    leeward = smooth(0.09, 0.78, ledge)
    ridge = smooth(0.5, 9.0, convex)
    outcrop = smooth(0.13, 2.7, micro)
    aspect = (0.831 * x + 0.556 * y) / np.sqrt(grade * grade + 0.13)
    fetch = (1.0 - leeward) * (0.5 + 0.5 * aspect)
    steep = smooth(0.426, 1.51, grade)
    crag = smooth(0.5, 0.093, crust) * smooth(0.733, 1.81, grade)
    wash = rng.standard_normal(z.shape, dtype="f")
    upstream, rock = stream(z, (wash, crag), 1.0, 15)
    (downstream,) = stream(z, (wash,), -1.0, 8)
    rill = 0.37 * wash + 1.44 * upstream + 0.933 * downstream
    broad = blur(rng.standard_normal(z.shape, dtype="f"), 2.85) * 9.31
    ribs = rill * 0.639 + 0.496 * broad
    # Let small seats accumulate snow under the highest walls, but
    # leave fingers of slate where the ribs meet a windswept ridge.
    pocket = smooth(-0.32, -3.83, convex)
    air = 0.071 + 0.397 * ridge + 0.303 * outcrop + 0.282 * fetch + 0.174 * steep
    air *= 1.0 - 0.41 * leeward
    air += 0.359 * rock - 0.147 * pocket
    exposed = np.clip(air + (0.078 + 0.207 * air) * ribs, 0, 1)
    # A height perturbation in metres, differentiable at rill margins.
    cut = smooth(0.36, 0.953, exposed)
    h = (
        0.268
        - 0.422 * steep
        - 0.624 * cut
        + 0.153 * pocket
        - 0.164 * rock
        - 0.183 * np.tanh(rill * 1.42)
        - 0.177 * broad
    )
    h += 0.136 * np.tanh(-micro * 0.862)
    gy, gx = np.gradient(blur(h, 0.597), 2.0)
    till = np.clip(
        0.37 * cut
        + 0.41 * rock
        + 0.296 * smooth(0.096, 1.02, ribs) * steep
        + 0.119 * smooth(0.0, 1.7, rill),
        0,
        1,
    )
    gain = smooth(443.0, 565.0, z)
    atlas = np.stack([0.5 - 1.97 * gx * gain, 0.5 - 1.97 * gy * gain, exposed * gain, till * gain])
    if not np.isfinite(atlas).all():
        raise ValueError("Nonfinite snow relief")
    for level in (550, 720, 840):
        cover = (z > level) & (crust > 0.64)
        print(
            "Snow above",
            level,
            "m, exposure and sediment percentiles",
            *(np.round(np.percentile(channel[cover], [10, 50, 90]), 3) for channel in atlas[2:]),
        )
    layers = [
        Image.fromarray(np.rint(np.clip(layer, 0, 1) * 255).astype("u1")).resize(
            (4096, 4096), Image.Resampling.BICUBIC
        )
        for layer in atlas
    ]
    return Image.merge("RGBA", layers)


def build():
    land = ROOT / "Content/Valley/Spring.pwv"
    z = np.memmap(land, dtype="<u2", mode="r", shape=(SIDE, SIDE, 4))[:, :, 0].astype("f") * 0.025 - 96
    with Image.open(SCANS / "Crust.png") as img:
        crust = np.asarray(img.getchannel("R").resize((SIDE, SIDE)), dtype="f") / 255
    carve(z, crust).save(SCANS / "Drift.png", compress_level=2)


if __name__ == "__main__":
    build()
