/* SPDX-License-Identifier: MIT
 * 差し込み口に挿した GPS（NMEA を送ってくる受信機。M5Stack の GPS Unit など）。挿せば、本体が自分で見つけて読む。無くてもよい。 */
#pragma once

#include <stdbool.h>
#include <stddef.h>

#include "hana_nmea.h"

void hana_gps_look(void);                       /* 裏で探しはじめる（約 5 秒。何か話しているが読めないときは、長くて 20 秒）。もう見つかっていれば何もしない。起動のとき・走行の始まり・hana.hardware */
bool hana_gps_looking(void);
bool hana_gps_found(void);                      /* 挿さっている（位置は、まだ分からないかもしれない） */
void hana_gps_tick(void);                       /* 画面の仕事が、いつも呼ぶ */
bool hana_gps_now(hana_fix_t *out);             /* いまの位置（5 秒より古ければ false） */
void hana_gps_words(char *out, size_t cap);     /* 様子（Muse への説明） */
