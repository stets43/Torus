"""TORUS prototype: keyframe spectra for the oscillator tests (writes NAME.keys: WT_FRAMES x WT_H amplitude, phase)."""
import numpy as np, sys
H, F = 128, 8
h = np.arange(1, H + 1)
def save(name, amps, phs):
    a = np.zeros((F, H), np.float32); p = np.zeros((F, H), np.float32)
    a[:len(amps)] = amps; p[:len(phs)] = phs
    np.stack([a, p], 1).astype(np.float32).tofile(name + '.keys')
saw = 1.0 / h
# a saw in every frame (aliasing test), sine phase
save('saw', [saw] * F, [np.zeros(H)] * F)
# a tilt scan: -12 dB/oct (dark) .. -3 dB/oct (bright)
save('tilt', [h ** -(s / 6.02) for s in np.linspace(12, 3, F)], [np.zeros(H)] * F)
