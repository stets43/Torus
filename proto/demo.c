/* demo KEYS OUT.raw: a table heard three ways (stereo float32): a slow scan of the frames on a held C3 (3 copies,
 * 7 cents, wide), a just chord (1 5/4 3/2 15/8 on C3) at the middle frame, then A1 scanning back down. */
#include "wt.h"
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
static float sst(float u) { u = u < 0.f ? 0.f : u > 1.f ? 1.f : u; return u * u * (3.f - 2.f * u); }
static float fusion(int h, float f)
{
    if (h < 2) return 1.f;
    float fk = f * h, erb = 24.7f * (4.37f * fk * .001f + 1.f), r = f / erb;
    float res = sst((r - .6f) / .8f), keen = sst(log2f(fk / 800.f) / 1.3f) * (1.f - sst(log2f(fk / 8000.f)));
    return 1.f - .645f * res * keen * (h == 2 ? .5f : 1.f);
}
static WtKey k[WT_FRAMES]; static float in[WT_FRAMES][2][WT_H];
static float *L, *R; static int N;
static void seg(const Wt *t, int at, float sec, const float *fs, int nf, float p0, float p1, int nuni)
{
    static WtVoice v[8]; int n = (int)(sec * WT_SR) / 64 * 64, i, j;
    for (j = 0; j < nf; j++) { wt_note(t, &v[j], fs[j], nuni, 7.f, .7f, 99u + j, 0); v[j].pos = v[j].pos_t = p0; }
    float bl[64], br[64];
    for (i = 0; i < n && at + i + 64 <= N; i += 64) {
        float x = (float)i / n, e = fminf(1.f, i / (.02f * WT_SR)) * fminf(1.f, (n - i) / (.25f * WT_SR));
        for (j = 0; j < 64; j++) bl[j] = br[j] = 0;
        for (j = 0; j < nf; j++) { v[j].pos_t = p0 + (p1 - p0) * x; wt_render(t, &v[j], bl, br, 64, 0); }
        for (j = 0; j < 64; j++) { L[at + i + j] += e * bl[j] * .5f; R[at + i + j] += e * br[j] * .5f; }
    }
}
int main(int c, char **v)
{
    FILE *f = fopen(v[1], "rb"); if (!f || fread(in, sizeof in, 1, f) != 1) return 1; fclose(f);
    for (int i = 0; i < WT_FRAMES; i++) for (int h = 0; h < WT_H; h++) { k[i].amp[h] = in[i][0][h]; k[i].ph[h] = in[i][1][h]; }
    Wt t; wt_build(&t, k, WT_FRAMES, 0, fusion);
    N = (int)(14.5f * WT_SR); L = calloc(N, 4); R = calloc(N, 4);
    float c3 = 130.81f, one[1] = {c3}, ch[4] = {c3, c3 * 1.25f, c3 * 1.5f, c3 * 1.875f}, a1[1] = {55.f};
    seg(&t, 0, 6.f, one, 1, 0.f, 7.f, 3);
    seg(&t, (int)(6.3f * WT_SR), 3.5f, ch, 4, 3.5f, 3.5f, 2);
    seg(&t, (int)(10.f * WT_SR), 4.4f, a1, 1, 7.f, 0.f, 3);
    FILE *o = fopen(v[2], "wb");
    for (int i = 0; i < N; i++) { fwrite(&L[i], 4, 1, o); fwrite(&R[i], 4, 1, o); }
    fclose(o); return 0;
}
