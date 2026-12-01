/* TORUS: the wavetable voice (the first test build). Each layer plays its notes through a wavetable oscillator with
 * unison, in place of MANIFOLD's additive voice: layer 1 an 8-frame table, layer 2 a 4-frame one (the design's
 * oscillators A and B), both from the library in the flash (wt_lib.h, made by proto/gen_tables.py).
 *
 * A table is built, when it is chosen, into a pyramid of levels: an octave each up to 220 Hz, half an octave above.
 * A level holds the harmonics that stay under 27 kHz at the top of its range (what folds over lands above 17 kHz) and
 * is shaped for the pitch at its centre by MANIFOLD's fusion; the two lowest levels are one. 16-bit samples, read
 * linearly; at least 128 a level, 2x the harmonics where they are 64 or more, 4x below. Frames crossfade, the pair
 * fixed for a block. The test: the Load page's Voices (each layer's cap) and Unison set the cost, Table picks layer
 * 1's table, and the time a table took to build is shown there. proto/ has the host prototype and the measures. */
#include "synth.h"
#include "wt_lib.h"

#ifdef TORUS_WT
#define WL_LEVELS  17
#define WL_H       128
#define WL_STRIDE  4240                     /* one frame's samples over every level (proto: the same layout) */
#define WL_UNI     8
static int16_t WT_A[WL_STRIDE * 8] DSP_POOL;   /* layer 1: 8 frames (66 KB) */
static int16_t WT_B[WL_STRIDE * 4] DSP_POOL;   /* layer 2: 4 frames (33 KB) */
static float SINT[1024] DSP_POOL;             /* (the build's sine, a cycle) */

typedef struct { int16_t *d; int frames, off[WL_LEVELS], bits[WL_LEVELS]; float edge[WL_LEVELS + 1], gain; } WlTab;
static WlTab g_tab[NUM_LAYERS];
static uint32_t g_ph[NUM_LAYERS][MAX_NODES][WL_UNI];
static float g_pos[NUM_LAYERS];
volatile uint8_t wt_busy[NUM_LAYERS];         /* (a table being rebuilt: the layer is silent meanwhile) */
int wt_unison = 3, wt_table[NUM_LAYERS] = {0, 12};

static float wl_fusion(int h, float f)        /* MANIFOLD 1.0.9's note_keys: harmonic h of a note at f */
{
    if (h < 2) return 1.f;
    float fk = f * (float)h, r = f / (24.7f * (4.37f * fk * .001f + 1.f));
    float u = (r - .6f) / .8f, a = flog2(fk / 800.f) / 1.3f, b = flog2(fk / 8000.f);
    u = u < 0.f ? 0.f : u > 1.f ? 1.f : u; a = a < 0.f ? 0.f : a > 1.f ? 1.f : a; b = b < 0.f ? 0.f : b > 1.f ? 1.f : b;
    float res = u * u * (3.f - 2.f * u), keen = a * a * (3.f - 2.f * a) * (1.f - b * b * (3.f - 2.f * b));
    return 1.f - .645f * res * keen * (h == 2 ? .5f : 1.f);
}

/* build table `idx` of the library into layer l's pyramid (its first `frames` frames, spread over the 8: 4 takes
   0, 2, 5, 7). Runs from the flash, in the main loop; the layer is silent while it does */
void wt_build(int l, int idx)
{
    WlTab *t = &g_tab[l];
    const unsigned char *src = WT_LIB + (uint32_t)(idx % WT_LIB_N) * WT_LIB_SZ;
    int frames = l == 0 ? 8 : 4, L, f, h, i, off = 0;
    static const uint8_t PICK4[4] = {0, 2, 5, 7};
    float amp[WL_H], ph[WL_H], peak = 0.f;
    wt_busy[l] = 1;
    t->d = l == 0 ? WT_A : WT_B; t->frames = frames;
    if (SINT[256] == 0.f) for (i = 0; i < 1024; i++) SINT[i] = fsin((float)i * (1.f / 1024.f));
    for (L = 0; L <= WL_LEVELS; L++) t->edge[L] = L <= 3 ? 27.5f * (float)(1 << L) : 220.f * fexp2((float)(L - 3) * .5f);
    for (L = 1; L < WL_LEVELS; L++) {
        int hm = (int)(27000.f / t->edge[L + 1]), b = 7, os;
        if (hm > WL_H) hm = WL_H;
        if (hm < 1) hm = 1;
        os = hm >= 64 ? 2 : 4;
        while ((1 << b) < os * 2 * hm) b++;
        t->bits[L] = b; t->off[L] = off; off += (1 << b) + 1;
    }
    t->bits[0] = t->bits[1]; t->off[0] = t->off[1];   /* (the two lowest are one: fusion does nothing there) */
    uint32_t x = 7u;                                     /* the phase law (proto/tables.py) */
    for (h = 0; h < WL_H; h++) {
        float k = (float)(h + 1);
        if (src[0] == 1) { float c = .5f * k * (k - 1.f) / (float)WL_H; ph[h] = c - (float)(int)c; }   /* (cycles) */
        else if (src[0] == 2) { x = x * 1664525u + 1013904223u; ph[h] = (float)(x >> 8) * (1.f / 16777216.f); }
        else ph[h] = 0.f;
    }
    for (f = 0; f < frames; f++) {
        int sf = frames == 8 ? f : PICK4[f];
        const unsigned char *q = src + 9 + sf * WL_H;
        float fl = fexp2(-(float)src[1 + sf] * .375f / 20.f * 3.321928f);
        for (h = 0; h < WL_H; h++) amp[h] = q[h] >= 255 ? 0.f : fl * fexp2(-(float)q[h] * .375f / 20.f * 3.321928f);
        for (L = 1; L < WL_LEVELS; L++) {
            int n = 1 << t->bits[L], hm = (int)(27000.f / t->edge[L + 1]), step = 1024 / n;
            float fc = t->edge[L] * t->edge[L + 1], a[WL_H]; int po[WL_H];
            int16_t *d = t->d + f * WL_STRIDE + t->off[L];
            if (hm > WL_H) hm = WL_H;
            fc = fc * frsqrt(fc);
            for (h = 0; h < hm; h++) { a[h] = amp[h] * wl_fusion(h + 1, fc); po[h] = (int)(ph[h] * 1024.f); }
            for (i = 0; i < n; i++) {
                float s = 0.f;
                for (h = 0; h < hm; h++) if (a[h] != 0.f) s += a[h] * SINT[((h + 1) * i * step + po[h]) & 1023];
                if (s > peak) peak = s; else if (-s > peak) peak = -s;
            }
            (void)d;
        }
    }
    /* second pass: the same sums, now to 16 bits against the peak (the first pass only found it: no float scratch the
       size of the table fits beside it) */
    float k16 = peak > 0.f ? 32000.f / peak : 1.f;
    for (f = 0; f < frames; f++) {
        int sf = frames == 8 ? f : PICK4[f];
        const unsigned char *q = src + 9 + sf * WL_H;
        float fl = fexp2(-(float)src[1 + sf] * .375f / 20.f * 3.321928f);
        for (h = 0; h < WL_H; h++) amp[h] = q[h] >= 255 ? 0.f : fl * fexp2(-(float)q[h] * .375f / 20.f * 3.321928f);
        for (L = 1; L < WL_LEVELS; L++) {
            int n = 1 << t->bits[L], hm = (int)(27000.f / t->edge[L + 1]), step = 1024 / n;
            float fc = t->edge[L] * t->edge[L + 1], a[WL_H]; int po[WL_H];
            int16_t *d = t->d + f * WL_STRIDE + t->off[L];
            if (hm > WL_H) hm = WL_H;
            fc = fc * frsqrt(fc);
            for (h = 0; h < hm; h++) { a[h] = amp[h] * wl_fusion(h + 1, fc) * k16; po[h] = (int)(ph[h] * 1024.f); }
            for (i = 0; i < n; i++) {
                float s = 0.f;
                for (h = 0; h < hm; h++) if (a[h] != 0.f) s += a[h] * SINT[((h + 1) * i * step + po[h]) & 1023];
                d[i] = (int16_t)(s > 32767.f ? 32767.f : s < -32767.f ? -32767.f : s);
            }
            d[n] = d[0];
        }
    }
    t->gain = 1.f / k16;
    wt_table[l] = idx % WT_LIB_N;
    wt_busy[l] = 0;
}

const char *wt_name(int idx) { return WT_LIB_NAME[(idx % WT_LIB_N + WT_LIB_N) % WT_LIB_N]; }

static const float DET0[WL_UNI][WL_UNI] = {   /* each copy's pitch (x), 8 cents across: -1 .. 1 */
    {1.f}, {.99769f, 1.00231f}, {.99769f, 1.f, 1.00231f}, {.99769f, .99923f, 1.00077f, 1.00231f},
    {.99769f, .99885f, 1.f, 1.00116f, 1.00231f}, {.99769f, .99861f, .99954f, 1.00046f, 1.00139f, 1.00231f},
    {.99769f, .99846f, .99923f, 1.f, 1.00077f, 1.00154f, 1.00231f},
    {.99769f, .99835f, .99901f, .99967f, 1.00033f, 1.00099f, 1.00165f, 1.00231f}};
static const float UG0[WL_UNI] = {1.f, .7071f, .5774f, .5f, .4472f, .4082f, .378f, .3536f};   /* 1 / sqrt(U) */
static float DET[WL_UNI][WL_UNI] DSP_POOL, UG[WL_UNI] DSP_POOL;   /* (their copies in RAM: the render reads no flash) */

void wt_init(void)
{
    for (int i = 0; i < WL_UNI; i++) { UG[i] = UG0[i]; for (int j = 0; j < WL_UNI; j++) DET[i][j] = DET0[i][j]; }
    uint32_t x = 12345u;
    for (int l = 0; l < NUM_LAYERS; l++)
        for (int i = 0; i < MAX_NODES; i++)
            for (int u = 0; u < WL_UNI; u++) { x = x * 1664525u + 1013904223u; g_ph[l][i][u] = x; }
    wt_build(0, wt_table[0]);
    wt_build(1, wt_table[1]);
}

/* a layer's notes, as voices (the loudest up to the layer's cap), each `wt_unison` copies 8 cents apart and spread
   across the stereo field; the frame position from the layer's Tone (on the Timbre knob), gliding across the block */
DSP_RAM void wt_layer_render(Synth *s, int l, float *Lo, float *Ro, int n)
{
    Layer *Ly = &s->layer[l]; GenSt *g = &Ly->g; Engine *e = &s->eng; const WlTab *t = &g_tab[l];
    if (wt_busy[l] || !t->d) { Ly->n_voices = 0; Ly->n_osc = 0; return; }
    int N = e->n_nodes < g->n ? e->n_nodes : g->n, U = wt_unison < 1 ? 1 : wt_unison > WL_UNI ? WL_UNI : wt_unison;
    int cap = l == 0 ? s->cap_nodes : s->cap_pad_voices;
    float oct = fexp2((float)(pint(s, LP(l, P_V1_REG)) - 1)), lg = Ly->level_g;
    /* the frame position */
    float pa = g_pos[l], pb = pval(s, LP(l, P_V1_TONE)) * (float)(t->frames - 1);
    g_pos[l] = pb;
    int f0 = (int)(pa < pb ? pa : pb); if (f0 > t->frames - 2) f0 = t->frames - 2; if (f0 < 0) f0 = 0;
    float fa = pa - (float)f0, fb = pb - (float)f0, dfp = (fb - fa) / (float)n;
    /* the loudest notes up to the cap; a note joining or leaving fades over 8 ms (MANIFOLD's crossfade) */
    uint8_t in[MAX_NODES]; float lvs[MAX_NODES]; int cand = 0;
    for (int i = 0; i < MAX_NODES; i++) in[i] = 0;
    for (int i = 0; i < N; i++) { float lv = g->a[i] > Ly->vs[i].a ? g->a[i] : Ly->vs[i].a; lvs[i] = lv; if (lv > 1e-4f) { in[i] = 1; cand++; } }
    if (cap < 1) cap = 1; if (cap > MAX_VOICES) cap = MAX_VOICES;
    if (cand > cap) {
        int top[MAX_VOICES], nt = 0;
        for (int i = 0; i < N; i++) {
            in[i] = 0; float lv = lvs[i]; if (!(lv > 1e-4f)) continue;
            if (nt == cap && !(lv > lvs[top[nt - 1]])) continue;
            int p = nt < cap ? nt++ : nt - 1;
            while (p > 0 && lv > lvs[top[p - 1]]) { top[p] = top[p - 1]; p--; }
            top[p] = i;
        }
        for (int c = 0; c < nt; c++) in[top[c]] = 1;
    }
    float gstep = (float)n / (SR * .008f);
    float ug = UG[U - 1] * t->gain * .5f;            /* (back to the table's own scale: its loudest harmonic 1) */
    int nv = 0;
    for (int i = 0; i < N; i++) {
        VoiceSt *v = &Ly->vs[i];
        float v0 = v->gv, v1 = in[i] ? v0 + gstep : v0 - gstep; v1 = v1 < 0.f ? 0.f : v1 > 1.f ? 1.f : v1; v->gv = v1;
        float a0 = v->a * v0, a1 = g->a[i] * v1; v->a = g->a[i];
        if (v0 <= 0.f && v1 <= 0.f) continue;
        nv++;
        float f = e->node[i].freq * oct, fmax = f * 1.00231f;
        int L = 0; while (L < WL_LEVELS - 1 && fmax >= t->edge[L + 1]) L++;
        const int16_t *A = t->d + f0 * WL_STRIDE + t->off[L], *B = A + WL_STRIDE;
        int bits = t->bits[L], sh = 32 - bits;
        float g0 = a0 * lg * ug, dg = (a1 - a0) * lg * ug / (float)n;
        for (int u = 0; u < U; u++) {
            uint32_t ph = g_ph[l][i][u], inc = (uint32_t)(f * DET[U - 1][u] * (4294967296.f / SR));
            float x = U > 1 ? 2.f * (float)u / (float)(U - 1) - 1.f : 0.f, gl = .7071f * (1.f - .7f * x), gr = .7071f * (1.f + .7f * x);
            float fp = fa, gg = g0;
            for (int k = 0; k < n; k++) {
                uint32_t j = ph >> sh; float fr = (float)(ph << bits >> 8) * (1.f / 16777216.f);
                float sa = (float)A[j] + fr * (float)(A[j + 1] - A[j]), sb = (float)B[j] + fr * (float)(B[j + 1] - B[j]);
                float y = (sa + fp * (sb - sa)) * gg;
                Lo[k] += gl * y; Ro[k] += gr * y;
                ph += inc; fp += dfp; gg += dg;
            }
            g_ph[l][i][u] = ph;
        }
    }
    Ly->n_voices = nv; Ly->n_osc = nv * U;
}
#endif
