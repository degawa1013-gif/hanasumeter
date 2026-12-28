/* SPDX-License-Identifier: MIT */
#include "hana_loud.h"

#include <math.h>
#include <string.h>

#define CEIL 30800.0f        /* -0.5 dBFS */
#define TARGET 60000.0f      /* 声の大きさをここへ */
#define KNEE 34000.0f        /* 丸め始めの大きさ */
#define MAX_GAIN 16.0f       /* 24 dB まで。無音や雑音を持ち上げすぎない */

void hana_loud_reset(hana_loud_t *s) {
    memset(s, 0, sizeof(*s));
    s->gain = 1;
    s->env = 2000;
}

/* 1 つぶん（s->next）を、次の 1 つ（s->in）の山も見ながら出す。 */
static void step(hana_loud_t *s) {
    float peak = 0;
    for (int i = 0; i < HANA_LOUD_BLOCK; i++) peak = fmaxf(peak, fabsf(s->in[i]));
    float top = fmaxf(peak, s->next_peak);
    float want = top > CEIL ? CEIL / top : 1;
    float from = s->gain;
    /* 今の分は from → to へまっすぐ変える。両端とも、かかる山を超えない */
    float now_max = s->next_peak > CEIL ? CEIL / s->next_peak : 1;
    float to = want < from ? want : fminf(want, from * 1.02f);   /* 戻りはゆっくり */
    if (from > now_max) from = now_max;
    for (int i = 0; i < HANA_LOUD_BLOCK; i++) {
        float v = s->next[i] * (from + (to - from) * (i + 1) / HANA_LOUD_BLOCK);
        s->out[i] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
    }
    s->gain = to;
    memcpy(s->next, s->in, sizeof(s->next));
    s->next_peak = peak;
}

void hana_loud_run(hana_loud_t *s, int16_t *pcm, size_t n, int volume) {
    /* 280 Hz の 2 次ハイパス（16 kHz、Q 0.707） */
    static const float B0 = 0.925193f, B1 = -1.850386f, B2 = 0.925193f, A1 = -1.844786f, A2 = 0.855986f;
    float vol = volume <= 0 ? 0 : powf(10, (volume - 100) * 0.4f / 20);   /* 1 刻み 0.4 dB */
    for (size_t i = 0; i < n; i++) {
        float x = pcm[i];
        float y = B0 * x + B1 * s->x1 + B2 * s->x2 - A1 * s->y1 - A2 * s->y2;
        s->x2 = s->x1; s->x1 = x; s->y2 = s->y1; s->y1 = y;
        /* 大きさは、上がるときは速く（約 10 ms）、下がるときはゆっくり（約 0.4 秒） */
        float a = fabsf(y) * 1.4f;
        s->env += (a - s->env) * (a > s->env ? 0.003f : 0.00015f);
        float g = TARGET / fmaxf(s->env, 1);
        g = g > MAX_GAIN ? MAX_GAIN : g < 1 ? 1 : g;
        int16_t o = s->out[s->fill];
        /* 山だけを丸めてつぶす。声は聞き取れたまま、平均が上がる */
        float v = y * g / KNEE;
        s->in[s->fill++] = KNEE * v / sqrtf(1 + v * v) * vol;
        if (s->fill == HANA_LOUD_BLOCK) { step(s); s->fill = 0; }
        pcm[i] = o;
    }
}
