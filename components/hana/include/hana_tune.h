/* SPDX-License-Identifier: MIT */
#pragma once

#include <stdbool.h>

#include "cJSON.h"

/* いま効いている直し。どの部品のコードも、ここを見る */
typedef struct {
    bool invert, bgr, turned;         /* 画面: 反転の命令を出すか・青が先か・上下逆 */
    int dimmest;                       /* 明るさ 1% のときの、実際の明るさ（%） */
    bool flip_x, flip_y, swap;         /* タッチ */
    int offset[2], touch_level;
    float scale[2];
    float hear, sound;                 /* マイクとスピーカーの大きさ（倍） */
    int axis[3], sign[3];              /* 加速度: 画面の右・上・手前が、センサーのどの軸か */
    float full, empty;                 /* 電池の電圧（V）。0: 部品の数える残量を使う */
} hana_tune_t;
const hana_tune_t *hana_tune(void);
void hana_tune_start(void);            /* 残してある直しを効かせる。画面と保存の用意ができてから */
void hana_tune_tick(void);             /* 1 秒に何度か: 時間切れなら戻す */
cJSON *hana_hardware(const cJSON *a);  /* 命令 hana.hardware。点検は 6 秒ほどかかるので、待ってよいタスクから */

/* 点検のための、部品ごとの調べ方 */
bool hana_feel_tone(float *still, float *tone, int *hz);            /* 音を鳴らし、加速度センサーで感じる大きさ（mg） */
bool hana_mic_check(int ms, int *rms, int *peak, int *dc);
int hana_touch_last(int *x, int *y);                                /* 最後に触れた場所と、何秒前か。-1: まだ */
