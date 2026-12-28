/* SPDX-License-Identifier: MIT
 * 雑音の見積もりは最小値の追跡（minimum statistics）、抑え方はウィーナーフィルタ。どちらも教科書どおりの方法。 */
#include "hana_hear.h"

#include <math.h>
#include <string.h>

#define N HANA_HEAR_N
#define HOP HANA_HEAR_HOP
#define BINS HANA_HEAR_BINS
#define SUB_FRAMES 16        /* 128 ms × 10 = 1.3 秒の最小値を雑音とみなす */
#define FLOOR_GAIN 0.20f     /* -14 dB。消しすぎると声まで崩れる */
#define LO 5                 /* 声の判定に使う範囲: 310〜3400 Hz */
#define HI 54
#define MS(ms) ((ms) / 8)

static float s_win[N], s_cos[N / 2], s_sin[N / 2];

static void tables(void) {
    if (s_win[N / 2] != 0) return;
    for (int i = 0; i < N; i++) s_win[i] = sinf((float)M_PI * (i + 0.5f) / N);
    for (int i = 0; i < N / 2; i++) { s_cos[i] = cosf(2 * (float)M_PI * i / N); s_sin[i] = sinf(2 * (float)M_PI * i / N); }
}

static void fft(float *re, float *im, bool inverse) {
    for (int i = 1, j = 0; i < N; i++) {
        int b = N >> 1;
        for (; j & b; b >>= 1) j ^= b;
        j |= b;
        if (i < j) { float t = re[i]; re[i] = re[j]; re[j] = t; t = im[i]; im[i] = im[j]; im[j] = t; }
    }
    for (int len = 2; len <= N; len <<= 1) {
        int half = len / 2, st = N / len;
        for (int k = 0; k < half; k++) {
            float c = s_cos[k * st], s = inverse ? s_sin[k * st] : -s_sin[k * st];
            for (int i = k; i < N; i += len) {
                int j = i + half;
                float xr = re[j] * c - im[j] * s, xi = re[j] * s + im[j] * c;
                re[j] = re[i] - xr; im[j] = im[i] - xi;
                re[i] += xr; im[i] += xi;
            }
        }
    }
}

void hana_hear_start(hana_hear_t *s) {
    tables();
    float keep[BINS];
    bool have = s->noise[LO] > 0;
    memcpy(keep, s->noise, sizeof(keep));
    memset(s, 0, sizeof(*s));
    if (have) memcpy(s->noise, keep, sizeof(keep));
    s->peak = -100;
    for (int k = 0; k < BINS; k++) {
        s->gain[k] = 1;
        s->min_now[k] = 1e20f;
        /* 前の会話の見当は、はじめの 0.4 秒だけ使う。長く残すと、前より騒がしくなったとき、雑音が 1.3 秒も声に見える */
        for (int j = 0; j < HANA_HEAR_SUBS; j++) s->min_sub[j][k] = have && j < 3 ? keep[k] / 1.8f : 1e20f;
    }
}

/* 声の高さがあるか: 80〜400 Hz のくり返しの強さ（正規化した自己相関）。雑音には無い。*level: その 20 ms の大きさ（dB） */
static bool pitched(const float *x, float *level) {
    float e0 = 1;
    for (int i = 0; i < 156; i++) e0 += x[i] * x[i];
    float e = 1;
    for (int i = 20; i < 176; i++) e += x[i] * x[i];
    float best = 0;
    for (int lag = 20; lag < 100; lag++) {
        float c = 0;
        for (int i = 0; i < 156; i++) c += x[i] * x[i + lag];
        if (c > 0) { float r = c * fabsf(c) / (e0 * e); if (r > best) best = r; }
        e += x[156 + lag] * x[156 + lag] - x[lag] * x[lag];
    }
    *level = 10 * log10f(e0);
    return best > 0.42f;   /* 相関 0.65 */
}

bool hana_hear_speech(const hana_hear_t *s) { return s->voiced >= MS(100) || s->loud >= MS(600); }

/* 話し終わり。手がかりは声の高さ: 大きさだけでは、エアコンや走行音の中の声と、雑音の揺れを分けられない（実機のマイクで録った 40 通りで確かめた）。
 * 高さは雑音にもたまに 1〜2 コマ見えるので、4 コマ（32 ms）続いたものだけを数える。離れた人の声や音楽は、話している人より 18 dB 小さければ数えない */
static void endpoint(hana_hear_t *s, float score) {
    s->score += (score - s->score) * (score > s->score ? 0.5f : 0.18f);
    float level;
    s->run = pitched(s->past, &level) ? s->run + 1 : 0;
    s->peak -= 0.01f;
    if (s->run >= 4 && level > s->peak - 18) {
        s->voiced += s->run == 4 ? 4 : 1;
        s->voiced_at = s->frames;
        if (level > s->peak) s->peak = level;
    }
    if (s->score > 8 && s->frames > MS(500)) { s->loud++; s->loud_at = s->frames; }
    if (s->end != HANA_HEAR_MORE) return;
    if (s->voiced >= MS(100)) { if (s->frames - s->voiced_at >= MS(1150)) s->end = HANA_HEAR_DONE; }
    else if (s->loud >= MS(600)) { if (s->frames - s->loud_at >= MS(1300)) s->end = HANA_HEAR_DONE; }
    else if (s->frames > MS(6000)) s->end = HANA_HEAR_NOTHING;
}

static void frame(hana_hear_t *s) {
    static float re[N], im[N];   /* 会話は同時に 1 つだけ */
    for (int i = 0; i < N; i++) { re[i] = s->in[i] * s_win[i]; im[i] = 0; }
    fft(re, im, false);
    s->frames++;
    float score = 0;
    if (++s->sub_n >= SUB_FRAMES) {
        s->sub_n = 0;
        memcpy(s->min_sub[s->sub], s->min_now, sizeof(s->min_now));
        s->sub = (s->sub + 1) % HANA_HEAR_SUBS;
        for (int k = 0; k < BINS; k++) s->min_now[k] = 1e20f;
    }
    for (int k = 0; k < BINS; k++) {
        float e = re[k] * re[k] + im[k] * im[k] + 1;
        s->p[k] = s->frames == 1 ? e : s->p[k] * 0.8f + e * 0.2f;
        if (s->frames > 4 && s->p[k] < s->min_now[k]) s->min_now[k] = s->p[k];
        float m = s->min_now[k];
        for (int j = 0; j < HANA_HEAR_SUBS; j++) if (s->min_sub[j][k] < m) m = s->min_sub[j][k];
        if (m < 1e19f) {
            m *= 1.8f;   /* 最小値は平均より小さいので、その分を戻す */
            s->noise[k] = s->noise[k] > 0 ? s->noise[k] * 0.9f + m * 0.1f : m;
        } else if (s->noise[k] <= 0) {
            s->noise[k] = s->p[k];
        }
        float post = e / s->noise[k];
        float xi = 0.92f * s->gain[k] * s->gain[k] * s->snr[k] + 0.08f * fmaxf(post - 1, 0);   /* decision-directed */
        s->snr[k] = post;
        float g = xi / (1 + xi);
        s->gain[k] = g < FLOOR_GAIN ? FLOOR_GAIN : g;
        if (k >= LO && k <= HI) {
            float d = 10 * log10f(s->p[k] / s->noise[k]);
            score += d < 0 ? 0 : d > 24 ? 24 : d;
        }
        re[k] *= s->gain[k];
        im[k] *= s->gain[k];
        if (k && k < N / 2) { re[N - k] = re[k]; im[N - k] = -im[k]; }
    }
    endpoint(s, score / (HI - LO + 1));
    fft(re, im, true);
    for (int i = 0; i < HOP; i++) {
        float v = s->tail[i] + re[i] * s_win[i] / N;
        s->out[i] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
        s->tail[i] = re[HOP + i] * s_win[HOP + i] / N;
    }
    memmove(s->past, s->past + HOP / 2, (256 - HOP / 2) * sizeof(float));
    for (int i = 0; i < HOP / 2; i++) {
        /* 走行のうなりのような低い雑音が残ると、くり返しに見える。差を取って高さの偏りをならし、300 Hz より下も切る（2 次ハイパス、8 kHz） */
        float v = (s->out[2 * i] + s->out[2 * i + 1]) * 0.5f, x = v - 0.9f * s->last, *h = s->cut;
        float y = 0.846441f * (x + h[1]) - 1.692882f * h[0] + 1.669167f * h[2] - 0.716597f * h[3];
        h[1] = h[0]; h[0] = x; h[3] = h[2]; h[2] = y;
        s->past[256 - HOP / 2 + i] = y;
        s->last = v;
    }
}

hana_hear_end_t hana_hear_run(hana_hear_t *s, int16_t *pcm, size_t n) {
    for (size_t i = 0; i < n; i++) {
        int16_t o = s->out[s->fill];
        s->in[HOP + s->fill++] = pcm[i];
        if (s->fill == HOP) {
            frame(s);
            memmove(s->in, s->in + HOP, HOP * sizeof(float));
            s->fill = 0;
        }
        pcm[i] = o;
    }
    return s->end;
}
