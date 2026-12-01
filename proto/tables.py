"""TORUS: the wavetable families, designed as spectra (keyframes), not drawn as waves.

Rules every table keeps (why they sound good, not like garbage):
- One phase per harmonic for the whole table: a frame-to-frame crossfade is then a crossfade of each harmonic's
  amplitude, never two copies of a harmonic cancelling half-way (the hollow dip of naive morphing).
- The phases are chosen per family: sine phase (peaky, punchy: basses, plucks) or a low-crest phase law (smooth,
  even: pads), never left to chance.
- Frames are spaced so each step sounds about the same size: the family's parameter is re-spaced along an auditory
  distance (energy in ERB bands, in dB, at a reference pitch), so the position knob is even to the ear.
- Every frame is normalised to the same loudness (ERB-band energy), so scanning never jumps in level.
- No DC, and the band-limiting and the ear's shaping (fusion) are done later, per level, by the oscillator.
Writes NAME.keys (8 x 128 amplitude, phase) for the prototype oscillator."""
import numpy as np
H, F = 128, 8
h = np.arange(1, H + 1)
REF = 220.0                                            # the pitch the auditory distance is judged at

def erb_spectrum(amp, f0=REF):
    """energy per ERB band (dB), a crude auditory spectrum of a harmonic spectrum at f0"""
    f = h * f0; ok = f < 16000
    e = 21.4 * np.log10(4.37e-3 * f[ok] + 1)          # ERB-rate of each harmonic
    bands = np.zeros(40)
    np.add.at(bands, np.minimum(e.astype(int), 39), amp[ok] ** 2)
    return 10 * np.log10(bands + 1e-9)

def loud_norm(amp):
    b = erb_spectrum(amp)
    return amp / np.sqrt((10 ** (b / 10)).sum())

def even_steps(make, lo, hi, n=F, fine=200):
    """n parameter values in [lo, hi] at equal auditory steps"""
    xs = np.linspace(lo, hi, fine)
    sp = [erb_spectrum(loud_norm(make(x))) for x in xs]
    d = np.concatenate([[0], np.cumsum([np.sqrt(((np.maximum(a, -60) - np.maximum(b, -60)) ** 2).mean()) for a, b in zip(sp, sp[1:])])])
    return np.interp(np.linspace(0, d[-1], n), d, xs)

def sine_phase(): return np.zeros(H)
def low_crest(): return np.pi * h * (h - 1) / H        # Newman/Schroeder: a flat envelope
def fixed_random(seed):
    """seeded phases, the same LCG the FM-1 runs (dsp/wtl.c): x = x * 1664525 + 1013904223, phase = top 24 bits"""
    x, out = seed & 0xFFFFFFFF, []
    for _ in range(H):
        x = (x * 1664525 + 1013904223) & 0xFFFFFFFF; out.append((x >> 8) / 16777216.0 * 2 * np.pi)
    return np.array(out)

def peak(centre_h, q, gain_db):
    """a resonance on the harmonic axis (log): what a resonant filter does to a saw"""
    x = np.log2(h / centre_h)
    return 10 ** (gain_db / 20 * np.exp(-0.5 * (x * q) ** 2))

FAMILIES = {}
def family(name, phases):
    def deco(fn): FAMILIES[name] = (fn, phases); return fn
    return deco

@family('warm', sine_phase)          # dark to bright: the spectral slope, -12 to -4.5 dB an octave
def warm(x): return h ** (-x / 6.02)
WARM = (12.0, 4.5)

@family('hollow', sine_phase)        # square to saw to octave: the odd and even balance
def hollow(x):
    odd = (h % 2 == 1)
    return np.where(odd, 1.0, np.clip(x, 0, 2) if x <= 1 else 1.0) / h * np.where(odd, 1.0 if x <= 1 else 2 - x + 0.15, 1.0)
HOLLOW = (0.0, 2.0)

@family('reso', sine_phase)          # a saw through a resonant peak sweeping up: the classic filter sweep, in the table
def reso(x): return (1 / h) * peak(x, 3.0, 14) * np.where(h > x * 2.5, (x * 2.5 / h) ** 2, 1)
RESO = (1.5, 24.0)

@family('vowel', low_crest)          # three formants gliding through a, o, u, e, i (judged at 130 Hz, a low voice)
def vowel(x):
    V = [(730, 1090, 2440), (570, 840, 2410), (300, 870, 2240), (530, 1840, 2480), (270, 2290, 3010)]
    i = min(int(x), 3); t = x - i
    fm = [(1 - t) * a + t * b for a, b in zip(V[i], V[i + 1])]
    s = h ** -0.8
    for k, (f, g) in enumerate(zip(fm, (0, -4, -10))):
        s = s * 10 ** ((g + 18) / 20 * np.exp(-0.5 * (np.log2(h * 130.8 / f) * 5.0) ** 2))   # (+18 dB at F1, +14 F2, +8 F3)
    return s
VOWEL = (0.0, 4.0)

@family('pulse', sine_phase)         # pulse width 50% to 6%: hollow to nasal to thin
def pulse(x): return np.abs(np.sin(np.pi * h * x)) / h
PULSE = (0.5, 0.06)

@family('sync', sine_phase)          # a hard-synced saw, the slave 1 to 5 times the master
def sync(x):
    n = 4096; t = np.arange(n) / n
    w = 2 * ((t * x) % 1.0) - 1
    S = np.fft.rfft(w) / n * 2
    return np.abs(S[1:H + 1])
SYNC = (1.0, 4.5)

@family('fm', sine_phase)            # 2-op FM, ratio 1:1, index 0 to 5 (Bessel spectra: from sine to brass and bells' bite)
def fm(x):
    from scipy.special import jv
    a = np.zeros(H)
    for n in range(-60, 61):
        k = 1 + n
        if 1 <= k <= H: a[k - 1] += jv(n, x)
        if k < 0 and -k <= H: a[-k - 1] -= jv(n, x)     # (negative frequencies fold back, inverted)
    return np.abs(a) + 1e-6
FM = (0.0, 5.0)

@family('organ', sine_phase)         # drawbars: flute to full (8', 4', 2 2/3', 2', 1 3/5', 1 1/3', 1')
def organ(x):
    a = np.zeros(H)
    bars = [(1, 1.0), (2, .8), (3, .6), (4, .5), (5, .35), (6, .3), (8, .25)]
    for i, (k, g) in enumerate(bars):
        a[k - 1] += g * np.clip(x - i * 0.8, 0, 1)
    a[0] = max(a[0], 1.0)
    return a + 1e-6
ORGAN = (0.0, 6.0)

RANGES = {'warm': WARM, 'hollow': HOLLOW, 'reso': RESO, 'vowel': VOWEL, 'pulse': PULSE, 'sync': SYNC, 'fm': FM, 'organ': ORGAN}

def build(name):
    fn, ph = FAMILIES[name]
    lo, hi = RANGES[name]
    xs = even_steps(fn, lo, hi)
    amps = np.array([loud_norm(fn(x)) for x in xs])
    amps /= np.abs(amps).max() * 4                       # headroom for the sum of the harmonics
    phs = np.tile(ph(), (F, 1))
    return xs, amps, phs

if __name__ == '__main__':
    for name in FAMILIES:
        xs, a, p = build(name)
        np.stack([a, p], 1).astype(np.float32).tofile(name + '.keys')
        print(f"{name:7s} frames at {np.round(xs, 2)}")
