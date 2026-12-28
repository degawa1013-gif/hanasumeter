/* SPDX-License-Identifier: MIT
 * マイクの声から雑音（エアコン・走行音）を減らし、話し終わりを見つける。ハードに依存しない。 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define HANA_HEAR_N 256      /* 16 ms */
#define HANA_HEAR_HOP 128    /* 8 ms */
#define HANA_HEAR_BINS (HANA_HEAR_N / 2 + 1)
#define HANA_HEAR_SUBS 10

typedef enum { HANA_HEAR_MORE, HANA_HEAR_DONE, HANA_HEAR_NOTHING } hana_hear_end_t;

typedef struct {
    float in[HANA_HEAR_N], tail[HANA_HEAR_HOP];
    int fill;
    int16_t out[HANA_HEAR_HOP];
    /* 音の高さごとの、大きさ・雑音・抑え方 */
    float p[HANA_HEAR_BINS], noise[HANA_HEAR_BINS], gain[HANA_HEAR_BINS], snr[HANA_HEAR_BINS];
    float min_now[HANA_HEAR_BINS], min_sub[HANA_HEAR_SUBS][HANA_HEAR_BINS];
    int frames, sub, sub_n;
    /* 話し終わり */
    float past[256];         /* 雑音を減らしたあとの声、8 kHz で 32 ms */
    float last, cut[4];
    float score;             /* 雑音より何 dB 大きいか（表示にも使う） */
    float peak;              /* いちばん大きかった声（dB） */
    int run, voiced;         /* 声の高さ（くり返し）が、続けて・全部で、何コマ見えたか（1 コマ 8 ms） */
    int loud;                /* 高さは無いが、はっきり大きかったコマ（ささやき声など） */
    int voiced_at, loud_at;
    hana_hear_end_t end;
} hana_hear_t;
/* 声らしいものが入っているか */
bool hana_hear_speech(const hana_hear_t *s);

/* 会話を始める。雑音の見当は、前の会話のものを引き継ぐ。 */
void hana_hear_start(hana_hear_t *s);
/* 16 kHz を同じ場所で処理する（8 ms 遅れる）。 */
hana_hear_end_t hana_hear_run(hana_hear_t *s, int16_t *pcm, size_t n);
