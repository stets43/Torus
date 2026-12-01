"""Alias and interpolation noise of a rendered note: the energy away from the note's harmonics, dB under the harmonics,
and the loudest stray peak (dB under the loudest harmonic). Usage: alias.py KEYS OVERSAMPLE BLEND [cents nuni]"""
import numpy as np, subprocess, sys, os
keys, os_, bl = sys.argv[1], sys.argv[2], sys.argv[3]
SR = 44100
def measure(f0):
    subprocess.run(['./render', keys, str(f0), os.environ.get('POS','0'), '1', '0', bl, os_, '1.5', '/tmp/al.raw'], check=True)
    x = np.fromfile('/tmp/al.raw', np.float32)[SR // 4:SR // 4 + SR]
    import scipy.signal as ss; w = ss.windows.blackmanharris(len(x)); X = np.abs(np.fft.rfft(x * w)) ** 2; fr = np.fft.rfftfreq(len(x), 1 / SR)
    harm = np.zeros(len(X), bool)
    k = f0
    while k < SR / 2: harm |= np.abs(fr - k) < 6; k += f0
    band = (fr > 20) & (fr < 16000)
    eh, en = X[harm & band].sum(), X[~harm & band].sum()
    return 10 * np.log10(en / eh), 10 * np.log10(X[~harm & band].max() / X[harm].max())
notes = [31.0, 55.0, 97.3, 146.8, 220.0, 293.3, 440.0, 660.0, 880.0, 1320.0, 1760.0, 2640.0, 3520.0]
for f0 in notes:
    n, p = measure(f0)
    print(f"{f0:7.1f} Hz  noise {n:6.1f} dB  worst stray {p:6.1f} dB")
