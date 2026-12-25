"""Periodic slope spectra and cellular surf data for the two water scales."""

from pathlib import Path
import numpy as np
from scipy.spatial import cKDTree
from scipy.ndimage import gaussian_filter
from PIL import Image

rng = np.random.default_rng(28881)
n = 1024


def octaves(scales, falloff):
    field = np.zeros((n, n))
    for i, sigma in enumerate(scales):
        a = gaussian_filter(rng.normal(size=(n, n)), sigma, mode="wrap")
        field += a / a.std() * falloff**i
    return (field - field.mean()) / field.std()


def norm(a):
    return 0.5 + 0.175 * (a - a.mean()) / a.std()


height = octaves([50, 29, 17, 9, 5, 2.8, 1.65, 0.92], 0.645)
dx = np.roll(height, -1, 1) - np.roll(height, 1, 1)
dy = np.roll(height, -1, 0) - np.roll(height, 1, 0)
patches = octaves([74, 42, 20, 9, 4, 2, 1], 0.81)
# Difference between nearest and next-nearest seed makes an irregular network
# of Plateau borders. The shader warps these by the moving slopes.
pts = rng.uniform(0, n, (1900, 2))
y, x = np.indices((n, n), dtype=float)
dist, _ = cKDTree(pts, boxsize=n).query(np.stack([x, y], axis=-1), 2)
foam = np.clip(1 - (dist[..., 1] - dist[..., 0]) * 0.16, 0, 1)
data = np.stack([norm(dx), norm(dy), norm(patches), foam], axis=2)
Image.fromarray((np.clip(data, 0, 1) * 255).astype("uint8")).save(
    Path(__file__).parent / "Scans/Wavefield.png"
)


# Directional fetch. Store one set of metre-scale slopes, a shorter
# travelling train and its crest height. Filtering in the frequency
# domain keeps every channel continuous when the sampler wraps.
def sea_spectrum(samples=1024):
    random = np.random.default_rng(785491)
    v = np.fft.fftfreq(samples) * samples
    k, h = np.meshgrid(v, v)

    def train(period, spread):
        white = np.fft.fft2(random.standard_normal((samples, samples)))
        length = np.maximum(0.01, np.hypot(k, h))
        roll = np.exp(-0.74 * (period / length) ** 4 - 0.41 * (length / (6.7 * period)) ** 2)
        weight = np.power(np.abs(k) / length, spread) * roll / length**2
        weight[0, 0] = 0
        waves = white * weight
        waves[:, samples // 2] = waves[samples // 2, :] = 0

        def normal(field):
            a = np.fft.ifft2(field).real
            return a / a.std()

        return normal(waves), normal(waves * 1j * k), normal(waves * 1j * h)

    crest, u, v = train(18.4, 6.2)
    chop, x, y = train(62.3, 2.61)
    # Sharper windward faces and a flatter trough.
    h = 0.68 * crest + 0.32 * chop
    bias = 1.0 + np.clip(0.147 * h, -0.37, 0.498)
    vector = np.stack([u * bias, v * 0.647 * bias, x * 0.897 + y * 0.196, h], axis=-1)
    pixel = np.rint(np.clip(0.5 + 0.164 * vector, 0, 1) * 255).astype("uint8")
    Image.fromarray(pixel).save(Path(__file__).parent / "Scans/Fetch.png")


sea_spectrum()
