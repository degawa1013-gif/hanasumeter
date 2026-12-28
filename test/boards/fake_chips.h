/* SPDX-License-Identifier: MIT
 * M5Stack の部品のまね。書かれた値から、電源・リセット・明かりがどうなるかを計算し、本体が壊れるか止まる書き方を見つける。
 * PC の試験（test_boards.py）と、エミュレーターで動かす本体（HANA_EMULATE、docs/BOARDS.md）の両方が使う。 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    const char *id;                    /* 見分けたあとに名乗るはずの id */
    bool s3;
    uint8_t pmu;                       /* 電源の部品の番号。0x03 = AXP192、0x4A = AXP2101、ほか = 知らない部品、0 = 居ない */
    uint8_t touch, touch_ms;           /* 番地 / リセットのあと答えるまでの時間（10 ms ずつ） */
    uint8_t imu, imu_at;               /* 0x19 = MPU6886、0x24 = BMI270 */
    bool aw, camera, key, head, battery;
} fake_board_t;
extern const fake_board_t FAKE_BOARDS[];
extern const int FAKE_COUNT;

typedef struct { bool usb, bus5v; unsigned seed; int nack; } fake_world_t;   /* USB があるか / 差し込み口に外から 5 V が来ているか / でたらめの種（0: 出荷のときの値）/ この回数に 1 回、返事をしない */
void fake_start(const fake_board_t *b, fake_world_t w);
bool fake_i2c(uint8_t at, const uint8_t *tx, size_t ntx, uint8_t *rx, size_t nrx);
int64_t fake_now(void);                /* マイクロ秒。使う側が用意する */
void fake_touch(int x, int y);         /* 指を置く。x < 0: 離す */
void fake_shake(float mg, float hz);   /* 揺らす */

typedef struct {
    int chip_mv, screen_mv, light_mv, motor_mv, amp_core_mv, bus_mv;   /* 0: 切れている */
    bool amp, sockets, off;            /* スピーカーのアンプ / 差し込み口の 5 V / 電源を切った */
    int64_t screen_up, touch_up;       /* リセットを解いた時刻。0: まだ（解いたあと、下げられていない） */
    int screen_resets, touch_resets;
} fake_state_t;
fake_state_t fake_state(void);
bool fake_foreign(void);               /* 差し込み口に 5 V を出すと、外からの 5 V とぶつかる */
extern char fake_trouble[2000];        /* 起きてはいけなかったこと（1 行ずつ） */
uint8_t fake_reg(uint8_t at, uint8_t reg);
