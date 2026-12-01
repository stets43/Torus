/* render KEYS F0 POS NUNI CENTS BLEND OVERSAMPLE SECONDS OUT.raw: one note, mono (left), float32 */
#include "wt.h"
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
static float sst(float u) { u = u < 0.f ? 0.f : u > 1.f ? 1.f : u; return u * u * (3.f - 2.f * u); }
static float fusion(int h, float f)            /* MANIFOLD 1.0.9's note_keys, for a harmonic h of a note at f */
{
    if (h < 2) return 1.f;
    float fk = f * h, erb = 24.7f * (4.37f * fk * .001f + 1.f), r = f / erb;
    float res = sst((r - .6f) / .8f), keen = sst(log2f(fk / 800.f) / 1.3f) * (1.f - sst(log2f(fk / 8000.f)));
    return 1.f - .645f * res * keen * (h == 2 ? .5f : 1.f);
}
int main(int c, char **v)
{
    static WtKey k[WT_FRAMES]; static float in[WT_FRAMES][2][WT_H];
    FILE *f = fopen(v[1], "rb"); if (!f || fread(in, sizeof in, 1, f) != 1) return 1; fclose(f);
    for (int i = 0; i < WT_FRAMES; i++) for (int h = 0; h < WT_H; h++) { k[i].amp[h] = in[i][0][h]; k[i].ph[h] = in[i][1][h]; }
    float f0 = atof(v[2]), pos = atof(v[3]), cents = atof(v[5]), sec = atof(v[8]);
    int nuni = atoi(v[4]), blend = atoi(v[6]), os = atoi(v[7]);
    Wt t; wt_build(&t, k, WT_FRAMES, os, getenv("FUSE") ? fusion : 0);
    WtVoice vo; wt_note(&t, &vo, f0, nuni, cents, 0.f, 12345u, blend); vo.pos = vo.pos_t = pos;
    int n = (int)(sec * WT_SR) / 64 * 64; float *L = calloc(n, 4), *R = calloc(n, 4);
    for (int i = 0; i < n; i += 64) wt_render(&t, &vo, L + i, R + i, 64, blend);
    FILE *o = fopen(v[9], "wb"); fwrite(L, 4, n, o); fclose(o); return 0;
}
