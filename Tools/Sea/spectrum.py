"""A periodic gravity/capillary spectrum, in metres, for the Petalwake coast.

This writes the Hermitian spectrum read by Swell.cu. Each mode advances an
integer number of cycles over eight seconds, with the sign set by the wind.
No input texture or game code needs to be on the build GPU.
"""

import argparse
from pathlib import Path
import numpy as np

PATCH = 28.0
LOOP = 8.0
FRAMES = 128
CELLS = 240
BORDER = 8
LENS = 1.47
WIND_ANGLE = 2.89
CHOP = 1.38


def space(n):
    k = np.fft.fftfreq(n, PATCH / n) * (2.0 * np.pi)
    return k[None, :], k[:, None]


def spectrum(n):
    rng = np.random.default_rng(2938201)
    x, y = space(n)
    k = np.hypot(x, y)
    k[0, 0] = 1.0
    along = (x * np.cos(WIND_ANGLE) + y * np.sin(WIND_ANGLE)) / k
    # Wind waves from the east and a smaller crossing sea from the north.
    across = (0.53 * x + 0.848 * y) / k
    peak = 2.0 * np.pi / 5.41
    energy = (0.034 + 0.893 * along**6 + 0.178 * across**8) * np.exp(-1.25 * (peak / k) ** 2) / k**4
    energy *= np.exp(-0.62 * (k / 36.0) ** 2)
    h = np.fft.fft2(rng.standard_normal((n, n))) * np.sqrt(energy)
    h[n // 2, :] = 0
    h[:, n // 2] = 0
    h[0, 0] = 0
    h *= 0.144 / np.sqrt(np.sum(np.square(k * np.abs(h))))
    cycles = np.maximum(1.0, np.rint(LOOP / (2.0 * np.pi) * np.sqrt(9.81 * k + 0.000074 * k**3)))
    cycles = np.minimum(22.0, cycles) * np.sign(along)
    packed = np.stack([h.real, h.imag, cycles], axis=2)
    print(
        f"{n}x{n} modes. Height RMS {np.linalg.norm(h):.5f} m. Significant height {4 * np.linalg.norm(h):.4f} m."
    )
    return packed.astype("<f4")


def verify(a):
    # Conjugate symmetry makes both the height and its derivatives real.
    idx = (-np.arange(a.shape[0])) % a.shape[0]
    b = a[idx][:, idx]
    assert np.max(np.abs(a[..., 0] - b[..., 0])) < 1.0e-7
    assert np.max(np.abs(a[..., 1] + b[..., 1])) < 1.0e-7
    assert np.max(np.abs(a[..., 2] + b[..., 2])[a[..., 0] != 0]) == 0
    assert np.all(np.rint(a[..., 2]) == a[..., 2])


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("output", type=Path)
    ap.add_argument("--size", type=int, default=2048)
    args = ap.parse_args()
    if args.size not in (512, 1024, 2048):
        ap.error("Choose 512, 1024 or 2048 modes per side.")
    a = spectrum(args.size)
    verify(a)
    a.tofile(args.output)
