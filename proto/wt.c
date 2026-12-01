#include "wt.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>


void wt_build(Wt *t, const WtKey *keys, int nframes, int oversample, WtShape shape)
{
    int L, f, h, i, off = 0;
    memset(t, 0, sizeof *t);
    t->nframes = nframes;
    for (L = 0; L <= WT_LEVELS; L++)
        t->edge[L] = L <= 3 ? WT_LO * (float)(1 << L) : WT_LO * 8.f * powf(2.f, (float)(L - 3) * .5f);
    for (L = 0; L < WT_LEVELS; L++) {
        float ftop = t->edge[L + 1];
        int hmax = (int)(WT_TOP / ftop), bits = WT_MINBITS;
        if (hmax > WT_H) hmax = WT_H;
        if (hmax < 1) hmax = 1;
        while ((1 << bits) < (oversample > 0 ? oversample : hmax >= 64 ? 2 : 4) * 2 * hmax) bits++;   /* 0: 2x for the big levels, 4x the rest */
        t->bits[L] = bits; t->len[L] = 1 << bits; t->off[L] = off + 1; off += t->len[L] + 3;
    }
    t->stride = off;
    t->data = calloc((size_t)nframes * (size_t)off, sizeof(float));
    for (f = 0; f < nframes; f++)
        for (L = 0; L < WT_LEVELS; L++) {
            float *d = t->data + (size_t)f * off + t->off[L], fc = sqrtf(t->edge[L] * t->edge[L + 1]), ftop = t->edge[L + 1];
            int n = t->len[L], hmax = (int)(WT_TOP / ftop);
            if (hmax > WT_H) hmax = WT_H;
            if (hmax < 1) hmax = 1;
            for (i = 0; i < n; i++) {
                double s = 0, x = 2.0 * M_PI * i / n;
                for (h = 1; h <= hmax; h++) {
                    float a = keys[f].amp[h - 1];
                    if (a == 0.f) continue;
                    if (shape) a *= shape(h, fc);
                    s += a * sin(h * x + keys[f].ph[h - 1]);
                }
                d[i] = (float)s;
            }
            d[n] = d[0]; d[n + 1] = d[1]; d[-1] = d[n - 1];
        }
}

void wt_free(Wt *t) { free(t->data); t->data = 0; }

void wt_note(const Wt *t, WtVoice *v, float f0, int nuni, float cents, float width, uint32_t seed, int blend)
{
    int u;
    float lg;
    memset(v, 0, sizeof *v);
    if (nuni < 1) nuni = 1;
    if (nuni > WT_UNI) nuni = WT_UNI;
    v->nuni = nuni;
    for (v->lev = 0; v->lev < WT_LEVELS - 1 && f0 * powf(2.f, cents / 1200.f) >= t->edge[v->lev + 1]; v->lev++) ;   /* (the sharpest copy decides) */
    lg = log2f(f0 / t->edge[v->lev]) / log2f(t->edge[v->lev + 1] / t->edge[v->lev]);
    v->lev_w = blend ? lg : 0.f;
    if (v->lev_w < 0.f) v->lev_w = 0.f;
    if (v->lev == WT_LEVELS - 1) v->lev_w = 0.f;
    for (u = 0; u < nuni; u++) {
        float x = nuni > 1 ? 2.f * u / (nuni - 1) - 1.f : 0.f;   /* -1 .. 1 across the copies */
        float f = f0 * powf(2.f, x * cents / 1200.f), p = .5f + .5f * x * width, g = 1.f / sqrtf((float)nuni);
        v->inc[u] = (uint32_t)(f / WT_SR * 4294967296.0);
        seed = seed * 1664525u + 1013904223u;
        v->ph[u] = nuni > 1 ? seed : 0u;                           /* unison: every copy from its own phase */
        v->gl[u] = g * sqrtf(1.f - p); v->gr[u] = g * sqrtf(p);
    }
}

#ifdef WT_CUBIC
static inline float rd(const float *d, uint32_t ph, int bits)   /* 4-point Hermite: d[-1] .. d[n+1] valid (guards) */
{
    uint32_t i = ph >> (32 - bits);
    float x = (float)(ph << bits >> 8) * (1.f / 16777216.f);
    const float *q = d + i; float y0 = q[-1], y1 = q[0], y2 = q[1], y3 = q[2];
    float c1 = .5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.f * y2 - .5f * y3, c3 = .5f * (y3 - y0) + 1.5f * (y1 - y2);
    return ((c3 * x + c2) * x + c1) * x + y1;
}
#else
static inline float rd(const float *d, uint32_t ph, int bits)
{
    uint32_t i = ph >> (32 - bits);
    float fr = (float)(ph << bits >> 8) * (1.f / 16777216.f);
    return d[i] + fr * (d[i + 1] - d[i]);
}
#endif

void wt_render(const Wt *t, WtVoice *v, float *l, float *r, int n, int blend)
{
    int u, i, L = v->lev, f0;
    float pa = v->pos, pb = v->pos_t;
    f0 = (int)(pa < pb ? pa : pb);                                 /* one pair of frames a block (a glide crosses at most one) */
    if (f0 > t->nframes - 2) f0 = t->nframes - 2;
    if (f0 < 0) f0 = 0;
    float fa = pa - (float)f0, fb = pb - (float)f0, dfp = (fb - fa) / (float)n;
    const float *A = t->data + (size_t)f0 * t->stride + t->off[L], *B = A + t->stride;
    int bits = t->bits[L], bl = blend && v->lev_w > 0.f;
    const float *C = bl ? A - t->off[L] + t->off[L + 1] : A, *D = C + t->stride;
    int bits2 = bl ? t->bits[L + 1] : bits;
    float w = v->lev_w;
    for (u = 0; u < v->nuni; u++) {
        uint32_t ph = v->ph[u], inc = v->inc[u];
        float gl = v->gl[u], gr = v->gr[u], fp = fa;
        if (!bl)
            for (i = 0; i < n; i++) {
                float a = rd(A, ph, bits), b = rd(B, ph, bits), s = a + fp * (b - a);
                l[i] += gl * s; r[i] += gr * s;
                ph += inc; fp += dfp;
            }
        else
            for (i = 0; i < n; i++) {
                float a = rd(A, ph, bits), b = rd(B, ph, bits), s = a + fp * (b - a);
                float c = rd(C, ph, bits2), e = rd(D, ph, bits2), s2 = c + fp * (e - c);
                s += w * (s2 - s);
                l[i] += gl * s; r[i] += gr * s;
                ph += inc; fp += dfp;
            }
        v->ph[u] = ph;
    }
    v->pos = v->pos_t;
}
