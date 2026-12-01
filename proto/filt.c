/* TORUS prototype filters, for cost (callgrind) and behaviour. filt TYPE SECONDS: a saw through a swept filter.
 * 0 TPT SVF (Zavalishin/Simper), stereo, low-pass out
 * 1 ZDF 4-pole ladder, one soft clip at the feedback junction (solved linear, then clipped), stereo
 * 2 4-pole ladder, a soft clip in every stage (Huovilainen-style), 2x oversampled, stereo
 * 3 TPT SVF, mono (a drum voice's noise filter) */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#define SR 44100.f
static inline float sclip(float x) { float x2 = x * x; return x * (27.f + x2) / (27.f + 9.f * x2); }   /* tanh-like, |x|<3 */
typedef struct { float ic1, ic2; } Svf;
static inline float svf_lp(Svf *s, float v0, float g, float k)
{
    float a1 = 1.f / (1.f + g * (g + k)), a2 = g * a1, a3 = g * a2;
    float v3 = v0 - s->ic2, v1 = a1 * s->ic1 + a2 * v3, v2 = s->ic2 + a2 * s->ic1 + a3 * v3;
    s->ic1 = 2.f * v1 - s->ic1; s->ic2 = 2.f * v2 - s->ic2; return v2;
}
typedef struct { float s[4]; } Lad;
static inline float ladder_zdf(Lad *l, float x, float g, float k)
{
    float G = g / (1.f + g), S = 0.f, Gp = 1.f; int i;
    for (i = 3; i >= 0; i--) { S += Gp * l->s[i] / (1.f + g); Gp *= G; }        /* the cascade: y4 = G^4 u + S */
    float u = sclip((x - k * S) / (1.f + k * Gp)), y = u;                       /* the feedback junction, soft-clipped */
    for (i = 0; i < 4; i++) { float v = (y - l->s[i]) * G, o = v + l->s[i]; l->s[i] = o + v; y = o; }
    return y * (1.f + k * .5f);                                                  /* (gain lost to resonance, made up) */
}
static inline float ladder_nl(Lad *l, float x, float g, float k)
{
    float y4 = l->s[3], u = sclip(x - k * y4), a = sclip(u); int i;
    for (i = 0; i < 4; i++) { float t = sclip(l->s[i]); l->s[i] += g * (a - t); a = sclip(l->s[i]); }
    return l->s[3] * (1.f + k * .5f);
}
int main(int c, char **v)
{
    int type = atoi(v[1]), n = (int)(atof(v[2]) * SR), i; float ph = 0, acc = 0;
    Svf sl = {0}, sr = {0}; Lad ll = {{0}}, lr = {{0}};
    for (i = 0; i < n; i++) {
        float x = 2.f * ph - 1.f; ph += 110.f / SR; if (ph >= 1.f) ph -= 1.f;
        float fc = 200.f * powf(2.f, 6.f * (.5f + .5f * sinf(i * 6.2832f * .3f / SR)));   /* sweep 200 Hz - 12.8 kHz */
        float g = tanf(3.14159265f * fc / SR), yl, yr;
        if (type == 0) { yl = svf_lp(&sl, x, g, .3f); yr = svf_lp(&sr, -x, g, .3f); }
        else if (type == 1) { yl = ladder_zdf(&ll, x, g, 3.2f); yr = ladder_zdf(&lr, -x, g, 3.2f); }
        else if (type == 2) { float g2 = 1.f - expf(-6.2832f * fc / (2 * SR)); yl = ladder_nl(&ll, x, g2, 3.2f); yl = ladder_nl(&ll, x, g2, 3.2f); yr = ladder_nl(&lr, -x, g2, 3.2f); yr = ladder_nl(&lr, -x, g2, 3.2f); }
        else if (type == 3) { yl = svf_lp(&sl, x, g, .7f); yr = 0; }
        else { yl = x; yr = 0; }
        acc += yl + yr;
    }
    printf("%f\n", acc); return 0;
}
