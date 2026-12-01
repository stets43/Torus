/* TORUS prototype: the wavetable oscillator (host only, for measuring). A table is a few spectral keyframes; at load it
 * becomes a pyramid of band-limited levels, one per octave of the note, each shaped for the pitches it plays. */
#ifndef TORUS_WT_H
#define TORUS_WT_H
#include <stdint.h>

#define WT_H        128                    /* harmonics in a keyframe at most */
#define WT_FRAMES   8                      /* keyframes per table */
#define WT_LEVELS   17                     /* levels: an octave each up to 220 Hz (the harmonics capped there anyway), then half an
                                              octave each, so a note never loses more than its partials over 19 kHz at a step */
#define WT_LO       27.5f                  /* (A0) */
#ifndef WT_TOP
#define WT_TOP      27000.0f               /* a level's partials up to this at the top of its range: what folds over lands above 17 kHz */
#endif
#define WT_SR       44100.0f
#ifndef WT_MINBITS
#define WT_MINBITS  8                      /* a level's table: 256 samples at least */
#endif
#define WT_UNI      8                      /* unison copies at most */

typedef struct { float amp[WT_H], ph[WT_H]; } WtKey;           /* a keyframe: each harmonic's amplitude and phase */
typedef struct {
    float edge[WT_LEVELS + 1];             /* level L plays f0 in [edge[L], edge[L+1]) */
    int nframes, len[WT_LEVELS], bits[WT_LEVELS], off[WT_LEVELS];   /* a level's length (2^bits) and its offset in a frame block */
    int stride;                            /* one frame's samples over every level (each level len + 1 guard) */
    float *data;                           /* frame f, level L: data + f*stride + off[L] */
} Wt;

typedef float (*WtShape)(int h, float f0);  /* the pitch-aware shaping: harmonic h's gain at a level whose centre is f0 */

void wt_build(Wt *t, const WtKey *keys, int nframes, int oversample, WtShape shape);
void wt_free(Wt *t);

typedef struct {
    uint32_t ph[WT_UNI], inc[WT_UNI];
    float gl[WT_UNI], gr[WT_UNI];
    int nuni, lev;
    float lev_w;                            /* the next level's weight (blend mode) */
    float pos, pos_t;                       /* frame position 0..nframes-1, and its target (glides over a block) */
} WtVoice;

void wt_note(const Wt *t, WtVoice *v, float f0, int nuni, float cents, float width, uint32_t seed, int blend);
/* add n samples of the voice into l, r; blend: read the next level too, weighted by pitch (no steps at the octaves) */
void wt_render(const Wt *t, WtVoice *v, float *l, float *r, int n, int blend);
#endif
