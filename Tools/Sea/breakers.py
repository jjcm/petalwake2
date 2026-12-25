"""Prepare a half-metre coastal bathymetry and pack the time-harmonic response.

The coordinate frame and coastal mask are the same as Littoral.pwv. Green
contains the distance to the islands and to solid feet of the arch. The
air under the arch must remain an open channel in the wave calculation.
"""

from pathlib import Path
import argparse
import sys

import numpy as np
from scipy import ndimage as nd

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "Tools"))
from littoral import survey, extent, origin

VALLEY = ROOT / "Content/Valley"
CACHE = ROOT / "Saved/Sea"


def prepare(out):
    data = np.memmap(VALLEY / "Spring.pwv", mode="r", dtype="<u2", shape=(2561, 2561, 4))
    bed = data[:, :, 0].astype("f") * 0.025 - 96
    z = survey(bed, *origin, *extent[::-1], 0.5)
    shore = np.fromfile(VALLEY / "Littoral.pwv", "u1").reshape(*extent, 4)
    water = (-z).clip(0, 65)
    water[shore[:, :, 1] < 1] = 0.0
    # Test the middle of the channel and the two stone footings.
    for x, y, wet in [(1110, -29, True), (1110, -86, False), (1110, 24, False)]:
        h = water[int(2 * (y - origin[1])), int(2 * (x - origin[0]))]
        if bool(h > 0.0) != wet:
            raise ValueError(f"Arch mask at {x},{y}: depth {h}")
    out.parent.mkdir(parents=True, exist_ok=True)
    water.astype("<f4").tofile(out)
    print(f"Wetted {np.mean(water > 0.0):.1%}, mean depth {water[water > 0.0].mean():.2f} m")
    print(out)


def pack(path, output):
    values = np.fromfile(path, "<f4").reshape(*extent, 4)
    wet = np.fromfile(CACHE / "Depth.raw", "<f4").reshape(extent) > 0.0
    if not np.isfinite(values).all():
        raise ValueError("Unstable field")
    if np.any(values[~wet] != 0.0):
        raise ValueError("Volume behind solid terrain")
    for field in range(2):
        pair = values[:, :, 2 * field : 2 * field + 2]
        amplitude = np.hypot(pair[:, :, 0], pair[:, :, 1])
        print(
            "Field", field, "envelope", np.percentile(amplitude[wet], [5, 25, 50, 75, 95, 99, 100]).round(4)
        )
        for x, y in [(1110, -29), (1211, -26), (1570, 0), (977, -196), (1295, 489)]:
            u, v = int(2 * (x - origin[0])), int(2 * (y - origin[1]))
            print(f"{x},{y}: {amplitude[v - 6 : v + 6, u - 6 : u + 6].mean():.3f}")
        if amplitude.max() > 12.0 or amplitude[wet].mean() < 0.09:
            raise ValueError("Unphysical amplitude")
    # Downsample to one metre. Damp the largest focal caustics before
    # quantizing. Averages right on the waterline ignore dry samples.
    area = wet.reshape(extent[0] // 2, 2, extent[1] // 2, 2).sum((1, 3))
    plane = values.reshape(extent[0] // 2, 2, extent[1] // 2, 2, 4).sum((1, 3))
    plane /= np.maximum(area, 1)[..., None]
    # Give the foam at a displaced shoreline the phase of the nearest
    # water column, including stones protruding through the surface.
    distance, indices = nd.distance_transform_edt(area == 0, return_indices=True)
    plane = plane[tuple(indices)]
    plane[distance > 9] = 0.0
    packed = np.rint(np.clip(plane * 53.0 + 128.0, 0, 255)).astype("u1")
    if packed.nbytes != 8388608:
        raise ValueError("Expected a 1 m, two-frequency atlas")
    audit(packed)
    output.parent.mkdir(parents=True, exist_ok=True)
    packed.tofile(output)
    print(output)


def audit(packed):
    # Recover the offshore wave vectors from the compressed atlas,
    # independently of elapsed simulation time and the pump phase.
    # Reflections bias a mean phase gradient, so measure the dominant
    # two-dimensional Fourier peak in the incoming band.
    shape = (2048, 2048)
    for index, (omega, bearing) in enumerate(((2.173, 0.372), (1.532, -0.472))):
        sample = (packed[400:1648, 820:976, index * 2 : index * 2 + 2].astype("f") - 128.0) / 53.0
        signal = sample[:, :, 0] + 1.0j * sample[:, :, 1]
        win = np.hanning(signal.shape[0])[:, None] * np.hanning(signal.shape[1])[None, :]
        power = np.abs(np.fft.fft2(signal * win, s=shape, axes=(0, 1)))
        iy, ix = np.unravel_index(power.argmax(), power.shape)
        kx, ky = -np.fft.fftfreq(shape[0])[[ix, iy]] * 2 * np.pi
        k = np.hypot(kx, ky)
        target = omega**2 / 9.81
        if kx <= 0.0 or abs(k / target - 1.0) > 0.012 or abs(ky / k - bearing) > 0.009:
            raise ValueError(f"Outside incident band at {omega}: {kx:.5f},{ky:.5f}")
        print(
            f"{omega} rad/s, wavelength {2 * np.pi / k:.3f} m, expected {2 * np.pi / target:.3f} m, bearing sine {ky / k:.4f}"
        )


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--resolve", type=Path)
    p.add_argument("--output", type=Path, default=VALLEY / "Surf.pwv")
    args = p.parse_args()
    if args.resolve:
        pack(args.resolve, args.output)
    else:
        prepare(CACHE / "Depth.raw")
