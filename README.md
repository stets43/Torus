# TORUS

**Generative just-intonation firmware for the M-VAVE FM-1, in development.**

TORUS is a sibling of [MANIFOLD](https://github.com/stets43/Manifold). MANIFOLD treats sound as a tuned wall: many
notes at once, each cheap, and the scale and the motion decide which partials sound. TORUS goes the other way: a few
rich voices, each fully shaped over time, driven by a generative rhythm section and kept in just intonation.

It starts from MANIFOLD 1.0.9's code (its history is kept here) and will move away from it: a new voice, generators
that phrase for a few voices instead of filling a field, and drums of their own.

## Status

Nothing to install yet. The code builds and plays as MANIFOLD 1.0.9 does, under TORUS's own identity:

- package identity `FM-1_64` (MANIFOLD is `FM-1_63`), so the two never install over each other as an update;
- its own settings (`TRF1`) and patch format (`TRP1`). A MANIFOLD patch left on the FM-1 shows as Empty in TORUS and
  is not erased, so it is still there in MANIFOLD unless TORUS saves over that slot.

## Building

TORUS builds with [fm1-base](https://github.com/charlesvestal/fm1-base)'s `tools/build.py`, as MANIFOLD does:

```
python3 tools/build.py /path/to/torus --host          # the host simulator, then: build/host/torus_host tests/basic.txt build/host
python3 tools/build.py /path/to/torus --release X.Y.Z # the firmware (the JieLi toolchain and the AC79 SDK)
```

MANIFOLD's documents (`docs/MANUAL.md`, the site and the browser build) are still MANIFOLD's until TORUS has its own.

## Licence

MPL-2.0, as MANIFOLD. Built on fm1-base by Charles Vestal (MPL-2.0).
