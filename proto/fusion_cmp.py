"""Fusion three ways against MANIFOLD's exact per-note fusion: (a) baked per table level (the level's centre pitch),
(b) a per-voice key-tracked peaking EQ (one biquad, its centre, width and depth set from the note), (c) both: the
table carries a light part, the EQ the rest. Error = dB off the exact gain, weighted by a saw's harmonic energy."""
import numpy as np
from scipy.optimize import least_squares
H = 128; h = np.arange(1, H + 1)
sst = lambda u: np.clip(u, 0, 1) ** 2 * (3 - 2 * np.clip(u, 0, 1))
def fus(f0, hh=h):
    fk = f0 * hh; r = f0 / (24.7 * (4.37 * fk / 1000 + 1))
    w = 1 - .645 * sst((r - .6) / .8) * sst(np.log2(fk / 800) / 1.3) * (1 - sst(np.log2(fk / 8000))) * np.where(hh == 2, .5, 1)
    return np.where(hh < 2, 1.0, w)
edges = [27.5 * 2 ** i for i in range(4)] + [220 * 2 ** (k / 2) for k in range(1, 14)]
def level(f0):
    for i in range(len(edges) - 1):
        if f0 < edges[i + 1]: return i
    return len(edges) - 2
def peq(f, fc, q, gdb, fs=44100):
    """an RBJ peaking EQ's gain at f (linear)"""
    A = 10 ** (gdb / 40); w0 = 2 * np.pi * fc / fs; al = np.sin(w0) / (2 * q)
    b = np.array([1 + al * A, -2 * np.cos(w0), 1 - al * A]); a = np.array([1 + al / A, -2 * np.cos(w0), 1 - al / A])
    z = np.exp(-1j * 2 * np.pi * f / fs)
    return np.abs((b[0] + b[1] * z + b[2] * z * z) / (a[0] + a[1] * z + a[2] * z * z))
def report(f0):
    ok = h * f0 < 16000; wgt = (1 / h[ok]) ** 2; wgt /= wgt.sum()
    ex = 20 * np.log10(fus(f0)[ok])
    fc = np.sqrt(edges[level(f0)] * edges[level(f0) + 1])
    ba = 20 * np.log10(fus(fc)[ok])                                     # (a) baked: harmonic h shaped for the level's centre
    fit = least_squares(lambda p: (20 * np.log10(peq(h[ok] * f0, np.exp(p[0]), np.exp(p[1]), p[2])) - ex) * np.sqrt(wgt),
                        [np.log(2500), np.log(.7), -4], bounds=([np.log(400), np.log(.2), -12], [np.log(12000), np.log(4), 0]))
    eq = 20 * np.log10(peq(h[ok] * f0, np.exp(fit.x[0]), np.exp(fit.x[1]), fit.x[2]))
    err = lambda m: np.sqrt((wgt * (m - ex) ** 2).sum())
    return err(ba), err(eq), fit.x, np.abs(ex).max()
print(" note Hz | max fusion dB | baked err dB | EQ err dB | EQ centre Hz  Q   depth dB")
P = []
for f0 in [65, 98, 131, 175, 220, 262, 311, 392, 440, 523, 660, 784, 880, 1047, 1319, 1568, 1760, 2093]:
    a, b, x, mx = report(f0); P.append((f0, x))
    print(f"{f0:7.0f}  | {mx:6.1f}        | {a:6.2f}       | {b:6.2f}    | {np.exp(x[0]):7.0f}  {np.exp(x[1]):4.2f} {x[2]:6.1f}")
