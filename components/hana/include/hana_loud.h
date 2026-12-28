/* SPDX-License-Identifier: MIT
 * 小さなスピーカーで声を大きく聞かせる: 鳴らせない低音を切り、持ち上げ、割れる手前で抑える。ハードに依存しない。 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#define HANA_LOUD_BLOCK 32   /* 2 ms。1 つ先まで見て抑えるので、この分だけ遅れる */

typedef struct {
    float x1, x2, y1, y2;            /* 低音切り（2 次） */
    float env;                       /* 声の大きさ */
    float next[HANA_LOUD_BLOCK];     /* 次に出す 1 つ */
    float next_peak, gain;
    int fill;
    float in[HANA_LOUD_BLOCK];
    int out_n;
    int16_t out[HANA_LOUD_BLOCK];
} hana_loud_t;

void hana_loud_reset(hana_loud_t *s);
/* n 個を同じ場所で処理する。volume: 0-100（100 で最大）。 */
void hana_loud_run(hana_loud_t *s, int16_t *pcm, size_t n, int volume);
