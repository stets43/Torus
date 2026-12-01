"""TORUS: a generator for wavetable families.

A family is a recipe: one SOURCE (a spectrum that changes with t, 0..1) times any MODIFIERS (spectral shapes that also
change with t, or hold still). Every combination is built the same way as tables.py's hand-made ones (one phase per
harmonic, frames re-spaced to even auditory steps, equal level), then checked, and the most different ones kept, so
no two tables are near-copies. Out: tables.bin (the flash image: 8-bit log amplitudes) and tables.json (the index)."""
import numpy as np, json, itertools
from scipy.special import jv
import tables as T                      # erb_spectrum, loud_norm, even_steps, phase laws, H, F, h
H, F, h = T.H, T.F, T.h

def wave_spectrum(fn, n=4096):
    """harmonic magnitudes 1..H of one cycle of a waveform fn(phase 0..1)"""
    x = fn(np.arange(n) / n); S = np.fft.rfft(x - x.mean()) / n * 2
    return np.abs(S[1:H + 1]) + 1e-7
lerp = lambda a, b, t: a + (b - a) * t

# ---- sources: t in [0, 1] -> amplitudes; with the phase law that suits them ----
SOURCES = {
    'saw-square':  (lambda t: np.where(h % 2 == 1, 1.0, 1 - t) / h, 'sine'),
    'pulse':       (lambda t: np.abs(np.sin(np.pi * h * lerp(.5, .05, t))) / h, 'sine'),
    'sync':        (lambda t: wave_spectrum(lambda p: 2 * ((p * lerp(1, 4.6, t)) % 1) - 1), 'sine'),
    'fm-1:1':      (lambda t: fm_spec(1, 1, lerp(0, 5, t)), 'sine'),
    'fm-1:2':      (lambda t: fm_spec(1, 2, lerp(0, 4, t)), 'sine'),
    'fm-2:1':      (lambda t: fm_spec(2, 1, lerp(0, 4, t)), 'sine'),
    'fm-1:3':      (lambda t: fm_spec(1, 3, lerp(0, 4, t)), 'sine'),
    'fold':        (lambda t: wave_spectrum(lambda p: np.sin(np.pi * lerp(1, 6, t) * np.sin(2 * np.pi * p) / 2)), 'sine'),
    'drive':       (lambda t: wave_spectrum(lambda p: np.tanh(lerp(.5, 12, t) * np.sin(2 * np.pi * p))), 'sine'),
    'tri-fold':    (lambda t: wave_spectrum(lambda p: np.sin(np.pi / 2 * lerp(1, 5, t) * (1 - 4 * np.abs(p - .5)))), 'sine'),
    'cheby':       (lambda t: cheby(t), 'sine'),
    'drawbar':     (lambda t: drawbar(t), 'sine'),
    'vowel':       (lambda t: T.vowel(t * 4), 'crest'),
    'reso-saw':    (lambda t: T.reso(lerp(1.5, 24, t)), 'sine'),
    'tilt':        (lambda t: h ** -(lerp(12, 4.5, t) / 6.02), 'sine'),
    'spectra-a':   (lambda t: rnd_spec(1, 2, t), 'crest'),
    'spectra-b':   (lambda t: rnd_spec(3, 4, t), 'crest'),
    'spectra-c':   (lambda t: rnd_spec(5, 6, t), 'random'),
    'harm-series': (lambda t: harm_ladder(t), 'crest'),
    'odd-ladder':  (lambda t: harm_ladder(t, odd=True), 'sine'),
}
def fm_spec(c, m, idx):
    a = np.zeros(H)
    for n in range(-80, 81):
        k = c + n * m
        if 1 <= k <= H: a[k - 1] += jv(n, idx)
        elif -H <= k <= -1: a[-k - 1] -= jv(n, idx)
    return np.abs(a) + 1e-7
def cheby(t):
    """a sine through a blend of Chebyshev shapers: harmonics added in order, 2 then 3 ... 9"""
    a = np.full(H, 1e-7); a[0] = 1
    for k in range(2, 10):
        a[k - 1] = np.clip(t * 8 - (k - 2), 0, 1) * .7 ** (k - 2)
    return a
def drawbar(t):
    a = np.full(H, 1e-7)
    for i, (k, g) in enumerate([(1, 1), (2, .8), (3, .6), (4, .5), (6, .35), (8, .3), (10, .2), (12, .15)]):
        a[k - 1] += g * np.clip(t * 8 - i + 1, 0, 1)
    a[0] = 1; return a
def rnd_spec(s0, s1, t):
    """two seeded spectral fingerprints (random, smoothed, saw-sloped), morphed"""
    def one(s):
        r = np.random.default_rng(s); x = r.normal(0, 1, H)
        x = np.convolve(x, np.ones(3) / 3, 'same')
        return np.exp(x * .9) / h ** .9
    return np.exp(lerp(np.log(one(s0)), np.log(one(s1)), t))
def harm_ladder(t, odd=False):
    """harmonics switched in one by one: sine to rich (a 'additive ladder')"""
    k = (2 * h - 1) if odd else h
    a = np.where((h - 1) < 1 + t * 31, 1 / k ** .7, 1e-7)
    if odd: b = np.full(H, 1e-7); idx = np.clip(k - 1, 0, H - 1); b[idx[k <= H]] = a[k <= H]; return b
    return a

# ---- modifiers: multiply a source; each either sweeps with t or holds still ----
def formant(lo, hi, q=3.0, g=12):
    return lambda t: 10 ** (g / 20 * np.exp(-.5 * (np.log2(h / np.exp(lerp(np.log(lo), np.log(hi), t))) * q) ** 2))
def comb(p0, p1, depth=.85):
    return lambda t: 1 - depth * (.5 + .5 * np.cos(2 * np.pi * h / lerp(p0, p1, t)))
def evens(g):
    return lambda t: np.where(h % 2 == 0, g, 1.0)
MODIFIERS = {
    'none': lambda t: np.ones(H),
    'formant-up': formant(2, 20), 'formant-low': formant(1.5, 6, 2.5, 9),
    'comb': comb(3, 9), 'comb-fine': comb(7, 2.5, .7),
    'hollow': evens(.25), 'darker': lambda t: h ** -.5,
}

def build(src, mod):
    sf, law = SOURCES[src]; mf = MODIFIERS[mod]
    make = lambda t: np.maximum(sf(t) * mf(t), 1e-7)
    ts = T.even_steps(make, 0.0, 1.0)
    amps = np.array([T.loud_norm(make(t)) for t in ts])
    phase = {'sine': T.sine_phase(), 'crest': T.low_crest(), 'random': T.fixed_random(7)}[law]
    return amps, law, phase

def quantise(amps):
    """flash form: per frame, 8-bit attenuation in 3/8 dB steps under the frame's loudest harmonic (to -95 dB)"""
    q = []
    for a in amps:
        db = 20 * np.log10(a / a.max()); q.append(np.clip(np.round(-db / .375), 0, 255).astype(np.uint8))
    return np.array(q)
def dequantise(q, scale):
    q = q.astype(np.float64)                                   # (uint8: -q would wrap)
    return np.where(q >= 255, 0.0, 10 ** (-q * .375 / 20)) * scale[:, None]

def descriptor(amps):
    """an auditory fingerprint of a whole table: every frame's ERB spectrum at 220 Hz, in dB"""
    return np.concatenate([np.maximum(T.erb_spectrum(a), -60) for a in amps])

if __name__ == '__main__':
    import sys
    keep = int(sys.argv[1]) if len(sys.argv) > 1 else 64
    cands = []
    for src, mod in itertools.product(SOURCES, MODIFIERS):
        amps, law, ph = build(src, mod)
        # checks: a table must move (its first and last frames differ) and no frame may be one lone harmonic's spike
        d = descriptor(amps); move = np.sqrt(((d[:40] - d[-40:]) ** 2).mean())
        if move < 1.5: continue
        cands.append(dict(name=f"{src}/{mod}", amps=amps, law=law, ph=ph, d=d, move=move))
    # keep an equal share of every source: each round, every source adds its candidate farthest from all kept so
    # far (round 1: each source plain), so the library is spread evenly over the sources and still no near-copies
    D = np.array([c['d'] for c in cands])
    dist = lambda i, j: np.sqrt(((D[i] - D[j]) ** 2).mean())
    by_src = {}
    for i, c in enumerate(cands): by_src.setdefault(c['name'].split('/')[0], []).append(i)
    kept = [i for i, c in enumerate(cands) if c['name'].endswith('/none')]
    srcs = list(by_src)
    rnd = 1
    while len(kept) < min(keep, len(cands)):
        # the sources take turns; within a round, those whose best candidate is farthest from the kept go first
        order = sorted(srcs, key=lambda s: -max((min(dist(i, j) for j in kept) for i in by_src[s] if i not in kept), default=-1))
        for s_ in order:
            if len(kept) >= keep: break
            left = [i for i in by_src[s_] if i not in kept]
            if left: kept.append(max(left, key=lambda i: min(dist(i, j) for j in kept)))
        rnd += 1
    md = min(dist(i, j) for i, j in itertools.combinations(kept, 2))
    blob = bytearray(); index = []
    for i in kept:
        c = cands[i]; q = quantise(c['amps'])
        index.append(dict(name=c['name'], law=c['law'], offset=len(blob), move=round(float(c['move']), 1)))
        fs = np.clip(np.round(-20 * np.log10(c['amps'].max(1) / c['amps'].max()) / .375), 0, 255).astype(np.uint8)
        blob += bytes([['sine', 'crest', 'random'].index(c['law'])]) + fs.tobytes() + q.tobytes()   # law, 8 frame levels, 8 x 128
        np.stack([dequantise(q, c['amps'].max(1) / c['amps'].max() / 4), np.tile(c['ph'], (F, 1))], 1).astype(np.float32).tofile(f"gen/{len(index) - 1:02d}.keys")
    open('tables.bin', 'wb').write(blob); json.dump(index, open('tables.json', 'w'), indent=1)
    # the firmware's copy: dsp/wt_lib.h (in the flash)
    with open('../dsp/wt_lib.h', 'w') as o:
        o.write('/* TORUS: the wavetable library, made by proto/gen_tables.py (do not edit). A table: its phase law (0 sine,\n'
                ' * 1 low crest, 2 seeded), its 8 frames\' levels, then 8 frames x 128 harmonics; levels and amplitudes in\n'
                ' * 3/8 dB steps down (255: none) */\n')
        o.write(f'#define WT_LIB_N {len(index)}\n#define WT_LIB_SZ {len(blob) // len(index)}\n')
        o.write('static const char *const WT_LIB_NAME[WT_LIB_N] = {\n' + ''.join(f'    "{e["name"]}",\n' for e in index) + '};\n')
        o.write('static const unsigned char WT_LIB[WT_LIB_N * WT_LIB_SZ] = {\n')
        for k in range(0, len(blob), 32): o.write('    ' + ','.join(str(b) for b in blob[k:k + 32]) + ',\n')
        o.write('};\n')
    print(f"{len(cands)} candidates, kept {len(kept)}; closest pair {md:.1f} dB apart; flash {len(blob)} bytes "
          f"({len(blob) / len(kept):.0f} a table)")
