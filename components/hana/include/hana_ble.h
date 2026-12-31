/* SPDX-License-Identifier: MIT
 * OBD アダプタへの BLE 接続（SDK と同じ NimBLE に中央側として相乗りする）。 */
#pragma once

#include <stdbool.h>
#include <stddef.h>

#include "hana_elm.h"

void hana_adapter_target(const char *name, bool discovered); /* current attempt, NULL when no candidate */
bool hana_ble_start(void);   /* 1 回だけ。NimBLE が起きる前でもよい */
bool hana_ble_ready(void);   /* NimBLE が使えるか */
/* アダプタを探してつなぐ（前に使えたものを先に試す）。つながれば true。 */
bool hana_ble_connect(void);
bool hana_ble_connected(void);
int hana_ble_interval_ms(void);              /* アダプタと何 ms ごとに話しているか。0: つながっていない */
void hana_ble_disconnect(void);
/* 読めたアダプタを覚える。 */
void hana_ble_remember(void);
void hana_ble_forget(void);
const char *hana_ble_name(void);
hana_elm_io_t hana_ble_io(void);
/* 会話の間: アダプタとの通信を最小にして、電波を声に回す */
typedef enum { HANA_QUIET_NO, HANA_QUIET_THINKING, HANA_QUIET_SOUND } hana_quiet_t;      /* 会話していない / Muse が考え中 / 声を送っているか、返事を鳴らしている */
void hana_ble_relax(hana_quiet_t q);
void hana_ble_relax_poll(void);
bool hana_ble_talking(void);
void hana_ble_need(bool on);         /* Muse の頼みが車の答えを待つ間だけ true（必ず false と対にする）。考え中でも、切れたアダプタを探しに行く */
void hana_ble_talk_drop(bool on);   /* 試験用: 最小にする代わりに切り離す */
int hana_ble_pace(int units);       /* 試験用（HANA_BENCH だけ）: 通信の間隔を変えてみる */
