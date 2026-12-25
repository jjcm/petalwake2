"""Render the three parts of First Post, an original air for Petalwake.

6/8, 60 dotted quarters per minute. Periodic room response lets a note ring
through the end of a phrase or through the repeat. Rebuild with Python 3.12,
NumPy and SciPy. No instrument samples, MIDI or external tracks are required.
"""

import argparse
from pathlib import Path
import struct

import numpy as np
from scipy import signal
from scipy.io import wavfile

ROOT = Path(__file__).resolve().parents[2]
RATE = 24000
BARS = 72
N = BARS * 2 * RATE
TAU = np.pi * 2
EIGHTH = 1 / 3
rng = np.random.default_rng(83726)


def envelope(t, attack, release):
    def ease(x):
        x = np.clip(x, 0.0, 1.0)
        return x * x * (3.0 - 2.0 * x)

    return ease(t / attack) * ease((t[-1] - t) / release)


def hz(key):
    return 440.0 * 2.0 ** ((key - 69) / 12.0)


def filter_noise(t, frequencies, order=2):
    sections = signal.butter(order, frequencies, btype="bandpass", fs=RATE, output="sos")
    return signal.sosfilt(sections, rng.normal(size=t.size))


def wire(key, position, glass=False):
    # The launch displacement is approximately triangular along the
    # string. A bridge suppresses the low partials of the short strings.
    # Each mode rings a little sharp. The higher modes decay first.
    base = hz(key + rng.normal(0, 0.017))
    size = np.clip((key - 35.0) / 49.0, 0.0, 1.0)
    lifetime = (2.63 if glass else 3.84) - 1.39 * size
    t = np.arange(round(lifetime * RATE)) / RATE
    angle = rng.uniform(0.14, 0.29)
    stiffness = 0.000049 if glass else 0.000013
    amp = position * (0.854 if glass else 1.0)
    y = np.zeros_like(t)
    for j in range(1, 15):
        f = base * j * np.sqrt(1.0 + stiffness * j * j)
        if f > 9200:
            break
        colour = np.sin(angle * np.pi * j) / np.sin(angle * np.pi)
        fall = 1.67 + size * 1.12 + 0.136 * j**1.61
        overtone = colour / (j**1.38)
        phase = TAU * f * t + 0.033 * np.exp(-t * 37.0)
        body = 0.84 * np.sin(phase) + 0.16 * np.sin(phase * (1.00113 + 0.00038 * size) + 0.67)
        y += overtone * np.exp(-t * fall) * body
    if glass:
        for partial, strength in [(2.703, 0.221), (5.314, 0.111), (7.07, 0.093)]:
            if partial * base < 9420:
                y += strength * np.sin(TAU * base * partial * t) * np.exp(-partial * 2.1 * t)
    y += 0.021 * filter_noise(t, (720, 5700)) * np.exp(-49 * t)
    body = 0.087 * np.sin(TAU * t * 231 + 0.853) * np.exp(-25 * t)
    y += body * (1.0 - 0.66 * size)
    return amp * y * envelope(t, 0.009 if glass else 0.0038, 0.237)


def reed(key, beats, weight):
    # Soft edge tone. Keep a breath of noise through the release and
    # delay the pitch vibrato until the player has settled into the note.
    t = np.arange(round((beats * EIGHTH + 0.198) * RATE)) / RATE
    vibrato = (1.0 - np.exp(-3.4 * t)) * 0.0027 * np.sin(TAU * rng.uniform(4.64, 5.37) * t)
    breath = 1.036 * filter_noise(t, (0.781, 5.2))
    frequency = hz(key + rng.normal(0, 0.024)) * (1.0 - 0.011 * np.exp(-27 * t) + vibrato + 0.042 * breath)
    p = TAU * np.cumsum(frequency) / RATE
    air = 0.035 * filter_noise(t, (584.0, 4314.0))
    note = np.sin(p) + 0.154 * np.sin(2 * p + 0.4) + 0.112 * np.sin(3 * p - 0.47) + 0.042 * np.sin(4 * p)
    note += np.exp(-11.0 * t) * (0.134 * np.sin(2 * p) + 0.173 * air)
    note = note * (1.0 + breath + 0.033 * np.sin(31.0 * t) + 0.087 * np.sin(6.37 * t)) + air
    return weight * note * envelope(t, min(0.122, beats * 0.074), min(0.391, 0.17 * beats + 0.049))


def bow(key, beats, weight):
    # Quiet doubled viola or bass. Narrow body resonances colour each
    # partial according to its frequency, independently of pitch.
    f = hz(key)
    t = np.arange(round((beats * EIGHTH + 0.953) * RATE)) / RATE
    a = envelope(t, min(0.816, 0.144 * beats), 1.22)
    y = np.zeros_like(t)
    for shift in (-0.036, 0.043):
        rate = rng.uniform(4.57, 5.12)
        wander = 0.00267 * np.sin(TAU * rate * t + 2.0 * rng.uniform(-1, 1)) + 0.0019 * np.sin(
            TAU * 0.49 * t + rng.uniform(0, TAU)
        )
        phase = TAU * np.cumsum(hz(key + shift) * (1.0 + wander * a - 0.003 * np.exp(-t * 8.0))) / RATE
        for j in range(1, 11):
            p = f * j
            amp = (
                0.74
                + 0.42 * np.exp(-(((p - 262.0) / 66.0) ** 2))
                + 0.62 * np.exp(-(((p - 459.0) / 73.0) ** 2))
            )
            amp *= np.exp(-p / 1846.0) * j ** (-1.131)
            texture = 1.0 + 0.044 * j**0.54 * np.cos(TAU * t * (0.477 + 0.12 * j) + 2.49 * j)
            y += 0.5 * amp * texture * np.sin(phase * j + rng.uniform(0, TAU))
    y += 0.026 * filter_noise(t, (163.0, 3117.0))
    return weight * y * a * (0.91 + 0.09 * np.cos(TAU * t * 0.849))


# Bass and the tones, ordered by finger position on the harp. The upper
# strings can change against a sustained pedal in the bass.
VOICINGS = {
    "D": (38, 50, 57, 62, 66, 69, 76),
    "DA": (45, 50, 57, 62, 66, 69, 74),
    "DF": (42, 50, 57, 62, 64, 69, 74),
    "D9": (38, 50, 57, 64, 66, 69, 73),
    "Bm": (35, 47, 54, 62, 66, 71, 73),
    "B7": (35, 47, 54, 61, 66, 69, 74),
    "G": (43, 50, 55, 59, 62, 69, 74),
    "GD": (38, 50, 55, 59, 62, 66, 71),
    "G6": (43, 50, 55, 59, 64, 69, 74),
    "Em": (40, 47, 55, 59, 62, 66, 71),
    "F#m": (42, 49, 57, 61, 64, 69, 73),
    "E": (40, 52, 56, 59, 64, 71, 74),
    "As": (45, 52, 57, 62, 64, 69, 71),
    "A": (45, 52, 57, 61, 64, 69, 71),
    "AC": (37, 49, 57, 61, 64, 69, 76),
    "AG": (43, 52, 57, 61, 64, 69, 73),
}
CHANGES = [
    "D GD D9 A Bm DF G6 As",
    "D AC Bm F#m G DF Em A",
    "D9 DA G E Bm G6 As A",
    "Bm F#m G D Em DF G As",
    "G A Bm D9 G DF Em A",
    "D GD DA As Bm F#m G6 A",
    "G DF Em DA G6 E As A",
    "D9 AC Bm DA G DF Em A",
    "G G6 D9 B7 Em As D GD",
]
# (eighth-note offset, MIDI note, length, strength) by four-bar phrase.
THEME = [
    (2, 69, 1, 0.77),
    (3, 76, 2.43, 1.0),
    (5.5, 74, 0.47, 0.63),
    (6, 71, 3.71, 0.94),
    (10, 69, 1, 0.81),
    (11, 66, 1.07, 0.69),
    (12, 69, 3.78, 0.9),
    (16, 62, 1.69, 0.63),
    (19, 64, 2.67, 0.72),
    (22, 66, 0.93, 0.62),
    (23, 64, 0.63, 0.49),
]
ANSWER = [
    (0, 62, 2.9, 0.87),
    (3, 66, 1.72, 0.73),
    (5, 69, 0.92, 0.69),
    (6, 73, 2.17, 0.79),
    (8.5, 71, 0.49, 0.61),
    (9, 69, 2.29, 0.68),
    (12, 67, 1.86, 0.73),
    (14, 66, 0.92, 0.66),
    (15, 64, 2.21, 0.59),
    (18, 69, 3.84, 0.71),
]
LIFT = [
    (0, 71, 2.84, 0.89),
    (3, 74, 2.0, 0.74),
    (5, 78, 0.86, 0.81),
    (6, 76, 2.4, 0.92),
    (9, 73, 1.18, 0.77),
    (10.5, 69, 0.84, 0.64),
    (12, 71, 3.84, 0.92),
    (16, 67, 0.92, 0.71),
    (17, 69, 0.91, 0.68),
    (18, 66, 4.87, 0.85),
]
DESCENT = [
    (0, 79, 2.47, 0.87),
    (3, 78, 1.85, 0.81),
    (5, 76, 0.8, 0.73),
    (6, 74, 2.71, 0.9),
    (10, 69, 1.01, 0.62),
    (11, 66, 0.89, 0.57),
    (12, 67, 1.92, 0.77),
    (14, 66, 1.01, 0.68),
    (15, 64, 2.02, 0.66),
    (18, 69, 1.69, 0.68),
    (20, 64, 0.89, 0.53),
    (21, 61, 2.14, 0.64),
]


def room(parts):
    # Circular convolution returns the very end of the hall to the
    # opening bar. Each ear gets its own early and late reflections.
    dry = parts.copy()
    for ear in range(2):
        t = np.arange(4 * RATE) / RATE
        impulse = filter_noise(t, (122.0, 6193.0)) * np.exp(-t * 3.37)
        impulse *= envelope(t, 0.113, 0.284)
        impulse *= 0.364 / np.sqrt(np.sum(impulse**2))
        for delay, gain in [
            (0.031, 0.214),
            (0.053, -0.106),
            (0.074, 0.13),
            (0.108, 0.122),
            (0.141, -0.088),
        ]:
            k = int((delay + rng.uniform(-0.007, 0.007)) * RATE)
            impulse[k] += 0.81 * gain
        kernel = np.fft.rfft(impulse, n=N)
        for staff, part in enumerate(dry):
            send = part[:, ear] * 0.76 + part[:, 1 - ear] * 0.46
            returned = np.fft.irfft(np.fft.rfft(send) * kernel, n=N)
            parts[staff, :, ear] += returned * (0.883 if staff == 0 else 1.047)


def arrange():
    parts = np.zeros((3, N, 2), "f")

    # Balanced right and left hands, with a slight delay to the far ear.
    def play(staff, at, tone, pan):
        shift = round((at * EIGHTH + rng.uniform(-0.013, 0.013)) * RATE)
        for ch, sign in enumerate((-1.0, 1.0)):
            pos = (shift + round(-sign * pan * 8.2)) % N
            gain = np.sqrt(1.0 + sign * pan)
            first = min(N - pos, len(tone))
            parts[staff, pos : pos + first, ch] += tone[:first] * gain
            if first < len(tone):
                parts[staff, : len(tone) - first, ch] += tone[first:] * gain

    patterns = [
        [(0, 0), (1, 2), (2, 3), (3.06, 5), (5, 4)],
        [(0, 1), (1.02, 3), (2, 5), (3, 4), (4, 2)],
        [(0, 0), (2.01, 2), (3, 3), (3.51, 4), (5, 2)],
        [(0, 1), (1, 2), (2.04, 4), (3, 3), (4, 2), (5, 4)],
        [(0, 0), (1, 3), (3.01, 4), (4.04, 2), (5, 3)],
        [(0, 0), (1, 2), (2, 3), (3.01, 5), (4.52, 3), (5.03, 4)],
    ]
    # Thin out the accompaniment at the start and leave a full bar
    # of room tone before the strings return to the tonic.
    for section, sequence in enumerate(CHANGES):
        for bar, name in enumerate(sequence.split()):
            n = section * 8 + bar
            start = 6 * n
            root, *upper = VOICINGS[name]
            dynamics = [0.77, 0.893, 0.784, 0.94, 1.0, 0.669, 0.867, 0.921, 0.744][section]
            if n == 71:
                continue
            chord = (root, *upper)
            pattern = patterns[(n + section * 2 + (n // 3)) % len(patterns)]
            if section == 5 or n in (0, 3, 15, 23, 55, 69, 70):
                pattern = pattern[::2]
            if n == 70:
                pattern = [(0, 0), (0.092, 2), (0.196, 4), (0.329, 5)]
            for beat, slot in pattern:
                key = chord[slot]
                amp = [1.0, 0.71, 0.62, 0.714, 0.586, 0.513][slot]
                amp *= dynamics * rng.uniform(0.871, 1.061) * (0.949 + 0.072 * np.cos(beat * TAU / 3.0))
                pan = -0.314 + (key - 43) * 0.0157
                sway = 0.033 * np.sin(beat * TAU / 3.0) + 0.037 * np.sin(n * TAU / 4.0)
                play(0, start + beat + sway, wire(key, amp), pan)
            if n % 4 == 0 or bar == 7:
                play(0, start + 0.023, wire(upper[0], 0.32 * dynamics), -0.21)
            if n > 2 and n < 70:
                play(1, start - 0.336, bow(root, 5.79, 0.51 * dynamics), -0.237)
                slot = 2 if n % 4 in (0, 1) else 1
                play(1, start - 0.49, bow(upper[slot], 5.559, 0.312 * dynamics), 0.361)
            # Small answers in glass. They sound like the same workshop
            # bell as the route chime but never repeat its arpeggio.
            if bar % 4 in (0, 2) and n < 68:
                for delay, i, amp in [(1.51, 4, 0.166), (4.50, 5, 0.141), (6.5, 3, 0.177)]:
                    play(2, start + delay, wire(upper[i] + 12, dynamics * amp, True), 0.33 - 0.064 * delay)
            if bar in (3, 7) and section in (1, 3, 4, 6, 7):
                for j, k in enumerate([1, 2, 3, 4]):
                    play(
                        2,
                        start + 4.17 + 0.434 * j,
                        wire(upper[k] + 12, 0.121 + 0.042 * j),
                        -0.42 + 0.24 * j,
                    )

    def tune(bar, phrase, level, flute=True, grace=False):
        for j, (offset, key, length, volume) in enumerate(phrase):
            beat = bar * 6 + offset
            amp = level * volume
            if flute:
                play(1, beat, reed(key, length, amp * 0.687), 0.102)
                if grace and j % 3 == 1:
                    play(0, beat + 0.059, wire(key - 12, amp * 0.41), -0.341)
            if not flute or j % 3 == 0:
                play(0, beat, wire(key, amp * (0.54 if flute else 0.941)), 0.147)
            if j % 4 == 2 and length > 1.3:
                play(2, beat + 0.09, wire(key + 12, amp * 0.264, True), -0.182)

    tune(0, THEME, 1.03, False)
    tune(4, ANSWER, 0.91, False)
    tune(8, THEME, 0.82, True)
    tune(12, DESCENT, 0.758, True)
    tune(16, THEME[:-3], 0.864, False)
    tune(24, LIFT, 0.906, True, True)
    tune(28, DESCENT, 0.87, False)
    tune(32, LIFT, 0.951, True)
    tune(36, DESCENT, 1.0, True, True)
    tune(40, THEME[:6], 0.762, False)
    tune(44, ANSWER[:-2], 0.793, False)
    tune(48, DESCENT, 0.917, True)
    tune(56, THEME, 0.944, True, True)
    tune(60, DESCENT, 0.811, False)
    tune(
        64,
        [
            (0, 71, 2.74, 0.8),
            (3, 69, 2.24, 0.7),
            (6, 67, 4.17, 0.67),
            (12, 66, 2.8, 0.71),
            (15, 64, 1.71, 0.67),
            (18, 62, 3.91, 0.69),
        ],
        0.71,
        True,
    )
    tune(
        68,
        [
            (0, 64, 2.74, 0.788),
            (3, 67, 2.54, 0.74),
            (6, 69, 1.64, 0.72),
            (8, 64, 1.94, 0.551),
            (12, 62, 5.0, 0.77),
        ],
        0.976,
        False,
    )
    room(parts)
    return parts


def measure(parts):
    return np.sqrt(np.mean(np.square(parts, dtype="f8"), axis=(1, 2)))


def render(output, preview):
    parts = arrange()
    if not np.isfinite(parts).all():
        raise ValueError("Non-finite signal")
    # Keep gain changes in the live mixer. These reference levels leave
    # headroom for a chord and a handoff to sound at the same time.
    gains = np.array([0.143, 0.142, 0.086]) / measure(parts)
    peaks = np.max(np.abs(parts), axis=(1, 2))
    gains = np.minimum(gains, 0.912 / peaks)
    parts *= gains[:, None, None]
    print("stem RMS", measure(parts).round(4), "peaks", np.max(np.abs(parts), axis=(1, 2)).round(4))
    mix = np.array([0.71, 0.681, 0.348]) @ parts.reshape(3, -1)
    mix = mix.reshape(-1, 2)
    levels = np.max(np.abs(mix))
    norm = mix * (0.893 / levels)
    if preview:
        preview.parent.mkdir(exist_ok=True, parents=True)
        wavfile.write(preview, RATE, np.rint(norm * 32767.0).astype("<i2"))
        print(preview)
    if output:
        header = struct.pack("<4sIII", b"PW01", RATE, N, 3)
        pcm = np.rint(parts.transpose(1, 0, 2) * 32767).astype("<i2")
        with output.open("wb") as f:
            f.write(header)
            f.write(pcm.tobytes())
        print(output)


if __name__ == "__main__":
    arg = argparse.ArgumentParser(description=__doc__)
    arg.add_argument("--output", type=Path, default=ROOT / "Content/Valley/Letter.pwv")
    arg.add_argument("--preview", type=Path)
    options = arg.parse_args()
    render(options.output, options.preview)
