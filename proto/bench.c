/* bench KEYS NVOICES NUNI BLEND SECONDS: instructions per voice-sample via callgrind (render only) */
#include "wt.h"
#include <stdio.h>
#include <stdlib.h>
int main(int c, char **v)
{
    static WtKey k[WT_FRAMES]; static float in[WT_FRAMES][2][WT_H];
    FILE *f = fopen(v[1], "rb"); if (!f || fread(in, sizeof in, 1, f) != 1) return 1; fclose(f);
    for (int i = 0; i < WT_FRAMES; i++) for (int h = 0; h < WT_H; h++) { k[i].amp[h] = in[i][0][h]; k[i].ph[h] = in[i][1][h]; }
    int nv = atoi(v[2]), nu = atoi(v[3]), bl = atoi(v[4]); float sec = atof(v[5]);
    Wt t; wt_build(&t, k, WT_FRAMES, 2, 0);
    static WtVoice vo[16]; static float L[64], R[64];
    for (int i = 0; i < nv; i++) { wt_note(&t, &vo[i], 110.f * (1 + i * .37f), nu, 12.f, .8f, 7u + i, bl); vo[i].pos = vo[i].pos_t = 2.3f; }
    int nb = (int)(sec * WT_SR) / 64; float acc = 0;
    for (int b = 0; b < nb; b++) {
        for (int i = 0; i < nv; i++) { vo[i].pos_t = 2.3f + 1.5f * (float)(b % 400) / 400.f; wt_render(&t, &vo[i], L, R, 64, bl); }
        acc += L[3];
    }
    printf("%f\n", acc); return 0;
}
