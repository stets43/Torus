"""Brightness across a level boundary: each note's spectral centroid (in harmonics), rendered (blend 0 or 1) against
the exact per-note shaping. Usage: steps.py KEYS POS"""
import numpy as np, subprocess, sys, os
SR = 44100; keys, pos = sys.argv[1], sys.argv[2]
a = np.fromfile(keys, np.float32).reshape(8, 2, 128)[int(float(pos)), 0]
def fus(h, f):
    sst = lambda u: np.clip(u, 0, 1) ** 2 * (3 - 2 * np.clip(u, 0, 1))
    fk = f * h; erb = 24.7 * (4.37 * fk / 1000 + 1); r = f / erb
    w = 1 - .645 * sst((r - .6) / .8) * sst(np.log2(fk / 800) / 1.3) * (1 - sst(np.log2(fk / 8000))) * np.where(h == 2, .5, 1)
    return np.where(h < 2, 1, w)
def centroid(f0, bl):
    subprocess.run(['./render', keys, str(f0), pos, '1', '0', str(bl), '0', '0.6', '/tmp/st.raw'], check=True, env=dict(os.environ, FUSE='1'))
    x = np.fromfile('/tmp/st.raw', np.float32)[SR // 10:SR // 10 + 16384]
    X = np.abs(np.fft.rfft(x * np.hanning(len(x)))); fr = np.fft.rfftfreq(len(x), 1 / SR)
    m = fr < 16000
    return (fr[m] * X[m] ** 2).sum() / (X[m] ** 2).sum() / f0
def exact(f0):
    h = np.arange(1, 129); amp = a * fus(h, f0); amp[h * f0 > 16000] = 0
    return (h * amp ** 2).sum() / (amp ** 2).sum()
for f0 in [180, 200, 210, 215, 219, 221, 225, 240, 280, 311, 440, 880, 1700, 1750, 1770]:
    print(f"{f0:5d} Hz  exact {exact(f0):6.2f}  steps {centroid(f0,0):6.2f}  blend {centroid(f0,1):6.2f}")
