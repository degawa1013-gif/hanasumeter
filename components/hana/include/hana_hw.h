/* SPDX-License-Identifier: MIT
 * 本体の部品。機種ごとの違いは、ここから下（hana_chips.c の手順と表、hana_hw.c の画面と I2C、hana_motion.c の加速度）だけにある。
 * 電源の部品は、見分けてから書く: 同じ番地でも、機種によって別の部品（AXP192 と AXP2101）で、書く場所の意味が違う。 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#if CONFIG_IDF_TARGET_ESP32S3         /* CoreS3 の仲間。ほかは Core2 の仲間（ESP32） */
#define HANA_S3 true
#else
#define HANA_S3 false
#endif
#define HANA_W 320                    /* 画面。どの機種も今は同じ */
#define HANA_H 240

enum { HANA_BUS_INSIDE, HANA_BUS_A, HANA_BUSES };   /* 本体の中の I2C / 赤い差し込み口（ポート A）の I2C */
typedef enum { HANA_PMU_NONE, HANA_PMU_AXP192, HANA_PMU_AXP2101 } hana_pmu_t;
typedef enum { HANA_IMU_NONE, HANA_IMU_MPU6886, HANA_IMU_BMI270 } hana_imu_t;
typedef enum { HANA_SOUND_OFF, HANA_SOUND_SPEAKER, HANA_SOUND_MIC } hana_sound_t;
typedef struct { uint8_t reg, mask, lo, hi, on, bit; } hana_rail_t;   /* 電圧の場所・ビット・下と上の値 / 入り切りの場所・ビット。on が 0: 無い */

typedef struct {
    const char *name;                 /* "M5Stack Core2 v1.1" */
    const char *id;                   /* "core2-v1.1" */
    hana_pmu_t pmu;
    hana_imu_t imu;
    uint8_t pmu_id, imu_at, touch_at; /* 電源の部品が名乗った番号 / I2C の番地（0: 無い） */
    int8_t touch_int;                 /* 触れている間だけ下がる線。-1: 見なくてよい */
    bool rtc, vibration, mic;
    bool strip;                       /* 画面の下に、触れる帯がある（y 240 から）。無ければ、下の縁から上へ払うのを代わりにする */
    int8_t a[2], b[2], c[2];          /* 差し込み口: A = SDA, SCL / B = 入力, 出力 / C = 受信, 送信。-1: 無い */
    uint64_t pins, inputs;            /* プログラムが使ってよい端子 / そのうち、入力しかできないもの */
    hana_rail_t light, shake;
} hana_hw_t;

/* 部品を見分け、画面・タッチ・音の電源を入れる。false: 知らない電源の部品か、返事が無い（何も書き換えていない）か、途中で書けなくなった */
bool hana_hw_start(void);
const hana_hw_t *hana_hw(void);
const char *hana_hw_part(uint8_t address);                         /* 本体の中の番地 → 部品の名前。知らなければ NULL */

/* hana_chips.c（ESP-IDF を使わない）と、それが使うもの */
bool hana_chips_start(hana_hw_t *h);
void hana_chips_light(const hana_hw_t *h, int percent);
void hana_chips_shake(const hana_hw_t *h, bool on);
bool hana_chips_sound(const hana_hw_t *h, hana_sound_t what);
int hana_chips_battery_mv(const hana_hw_t *h);
bool hana_chips_power(const hana_hw_t *h, bool *usb, int *battery);   /* battery: %。-1: 電池が無い */
void hana_chips_off(const hana_hw_t *h);
void hana_wait_us(int us);

/* I2C の 1 往復: ntx バイト書き、続けて nrx バイト読む（どちらか 0 でよい） */
bool hana_i2c(int bus, uint8_t address, const uint8_t *tx, size_t ntx, uint8_t *rx, size_t nrx);
#define HANA_I2C_TAKEN (-3)                                        /* hana_i2c_scan: その口には GPS が挿さっている */
int hana_i2c_scan(int bus, uint8_t *out, int cap);                 /* 答えた番地。口が無いか開けなければ -1 */
void hana_i2c_release(int bus);
bool hana_i2c_is_open(int bus);

/* Why a program may not send this to a part (tx: everything that is sent, also in front of a reading). NULL: it may. Of the power chip only light, vibration and measuring can be written: another voltage or
 * another way of charging destroys the gadget. The motion sensor and the touch chip can only be read: by them the gadget knows that the car stands and that a finger is on the glass */
const char *hana_i2c_refuse(hana_pmu_t pmu, bool s3, int bus, uint8_t address, const uint8_t *tx, size_t n, uint8_t (*now)(uint8_t reg));

/* 画面 */
typedef struct esp_lcd_panel_t *hana_panel_t;
typedef struct esp_lcd_panel_io_t *hana_panel_io_t;
bool hana_lcd_new(hana_panel_t *panel, hana_panel_io_t *io, size_t max_bytes);
void hana_lcd_light(int percent);                                  /* 0: 消す */
void hana_lcd_look(bool invert, bool bgr, bool turned);            /* 色の反転・赤と青の入れ替え・上下逆 */
const char *hana_lcd_name(void);                                   /* 画面の部品が起動のときに名乗った名前。NULL: 名乗らなかった */

void hana_hw_vibrate(bool on);
void hana_hw_sound(hana_sound_t what);                             /* スピーカーかマイクの電源と設定 */
int hana_hw_battery_mv(void);                                      /* 0: 電池が無いか、読めない */

/* 加速度（hana_motion.c） */
bool hana_motion_start(void);

/* プログラムが使う端子（hw.pin・hw.serial・hw.leds）。だめなら理由 */
const char *hana_pin_mode(int pin, int mode);                      /* 0 入力 / 1 引き上げ / 2 引き下げ / 3 出力 / 4 引くだけの出力 / -1 やめる */
const char *hana_pin_write(int pin, int level);
const char *hana_pin_read(int pin, int *level);
const char *hana_pin_analog(int pin, int *mv);
const char *hana_pin_pwm(int pin, int hz, int per_mille);
const char *hana_leds(int pin, const uint8_t *rgb, int count);
const char *hana_serial_open(int rx, int tx, int baud);
int hana_serial_read(uint8_t *out, size_t cap);
const char *hana_serial_write(const uint8_t *b, size_t n);
void hana_serial_close(void);
const char *hana_pin_refuse(int pin);                              /* why a program may not drive it. NULL: it may */
bool hana_pin_driven(int pin);                                     /* a running program drives it / has the port open: a rehearsal leaves that alone */
bool hana_serial_is_open(void);

/* 差し込み口の GPS の線（受けるだけ）。hana_gps.c が使う。give_way: ほかの人が、この端子を使いたい。false: GPS が挿さっているので、だめ */
bool hana_gps_open(int rx, int baud, int bits);
void hana_gps_keep(void);
int hana_gps_read(uint8_t *out, size_t cap);
void hana_gps_close(void);
bool hana_gps_give_way(int pin);

/* A program stands in for a part the gadget doesn't know (hw.provide). kind: "battery" (% x 10), "accel" (mg, three of them), "touch" (x, y, whether somebody touches). NULL: taken; else why not */
typedef enum { HANA_GIVE_BATTERY, HANA_GIVE_ACCEL, HANA_GIVE_TOUCH, HANA_GIVES } hana_give_t;
const char *hana_give(const char *kind, int a, int b, int c);
const char *hana_give_refuse(const char *kind);                    /* the same without doing it */
const int *hana_given(hana_give_t kind);                           /* what is being provided now. NULL: nothing, the part itself counts */
