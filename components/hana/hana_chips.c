/* SPDX-License-Identifier: MIT
 * 機種ごとの部品の見分けと、電源の入れ方。電源の部品に書くのは、ここだけ。
 * ESP-IDF を使わないので、PC で部品のまねを相手に、全部の機種を試せる（test/test_boards.py）。
 * 手順の出どころ: M5Stack の M5GFX・M5Unified 0.3.2（MIT）と Espressif の m5stack_core_2（Apache-2.0）。docs/BOARDS.md */
#include "hana_hw.h"

#include <string.h>

enum { PMU = 0x34, AW = 0x58, TOUCH = 0x38, TOUCH_TOUGH = 0x2E, RTC = 0x51, AMP = 0x36, ADC = 0x40 };
#define PINS(...) pins_of((const int8_t[]){__VA_ARGS__, -1})
static uint64_t pins_of(const int8_t *p) { uint64_t m = 0; while (*p >= 0) m |= 1ULL << *p++; return m; }

/* ---- 読み書き ---- */

static hana_pmu_t s_pmu;                /* 見分けるまでは NONE。NONE の間は、電源の部品に書かない */
static bool read_some(uint8_t at, uint8_t reg, uint8_t *v, size_t n) {
    for (int i = 0; i < 3; i++) { if (hana_i2c(HANA_BUS_INSIDE, at, &reg, 1, v, n)) return true; hana_wait_us(1000); }
    return false;
}
static bool get(uint8_t at, uint8_t reg, uint8_t *v) { return read_some(at, reg, v, 1); }
static bool put(uint8_t at, uint8_t reg, uint8_t v) {
    if (at == PMU) {
        if (s_pmu == HANA_PMU_NONE) return false;
        if (reg == (s_pmu == HANA_PMU_AXP192 ? 0x12 : 0x80)) v |= 1;      /* DCDC1 = この本体そのものの電源。読み違えても、これだけは切らない */
    }
    for (int i = 0; i < 3; i++) { if (hana_i2c(HANA_BUS_INSIDE, at, (const uint8_t[]){reg, v}, 2, NULL, 0)) return true; hana_wait_us(1000); }
    return false;
}
/* 一部のビットだけ変える。読めなければ書かない（0 と読み違えて、ほかの電源まで切らないように） */
static bool change(uint8_t at, uint8_t reg, uint8_t mask, uint8_t to) { uint8_t v; return get(at, reg, &v) && put(at, reg, (uint8_t)((v & ~mask) | (to & mask))); }
static bool here(uint8_t at) { for (int i = 0; i < 3; i++) if (hana_i2c(HANA_BUS_INSIDE, at, NULL, 0, NULL, 0)) return true; return false; }

typedef struct { uint8_t at, reg, mask, to; } step_t;   /* mask 0xff: そのまま書く / ほか: そのビットだけ変える / at 0: to ミリ秒待つ */
static bool run(const step_t *s, size_t n) {
    bool ok = true;
    for (; n--; s++) {
        if (!s->at) hana_wait_us(s->to * 1000);
        else ok = (s->mask == 0xff ? put(s->at, s->reg, s->to) : change(s->at, s->reg, s->mask, s->to)) && ok;
    }
    return ok;
}
#define RUN(list) run(list, sizeof(list) / sizeof((list)[0]))

/* ---- 機種ごとの手順。電圧を決めてから入れる。明かりは切ったままにし、最初の絵ができてから画面の仕事が点ける ---- */

#if !HANA_S3
/* AXP192（Core2 v1.0・v1.3・for AWS・Tough）。Core2 か Tough かは、タッチが起きるまで分からないので、ここまでは同じ */
static const step_t START_192[] = {
    {PMU, 0x12, 0x0A, 0x00},                                                     /* Core2: DCDC3 = 明かり、LDO3 = 振動 / Tough: LDO3 = 明かり */
    {PMU, 0x26, 0xff, 0x6A},                                                     /* DCDC1 = 本体 3.35 V */
    {PMU, 0x95, 0x8D, 0x84}, {PMU, 0x28, 0xF0, 0xF0}, {PMU, 0x12, 0x04, 0x04},   /* GPIO4 = 画面のリセットの線 / LDO2 = 画面と SD 3.3 V */
    {PMU, 0x92, 0x07, 0x00}, {PMU, 0x96, 0x02, 0x02}, {PMU, 0x94, 0x02, 0x02}, {0, 0, 0, 20},
    {PMU, 0x96, 0x02, 0x00}, {PMU, 0x94, 0x02, 0x00}, {0, 0, 0, 5}, {PMU, 0x96, 0x02, 0x02}, {PMU, 0x94, 0x02, 0x02},   /* 画面とタッチを起こし直す（GPIO1 は、Tough のタッチのリセット） */
    {PMU, 0x30, 0xff, 0x02}, {PMU, 0x31, 0xff, 0x04}, {PMU, 0x32, 0xff, 0x42}, {PMU, 0x33, 0xff, 0xC0}, {PMU, 0x35, 0xff, 0xA2}, {PMU, 0x36, 0xff, 0x0C},
    {PMU, 0x82, 0xff, 0xFF}, {PMU, 0x83, 0xff, 0x80}, {PMU, 0x84, 0xff, 0x32}, {PMU, 0x91, 0xff, 0xA0}, {PMU, 0x93, 0xff, 0x05},   /* 測る・アンプは切っておく */
};
static const step_t CORE2_192[] = {{PMU, 0x9A, 0xff, 0xFF}, {PMU, 0x92, 0xff, 0x02}, {PMU, 0x33, 0xff, 0xC3}};   /* 緑の光を消す / 充電 360 mA */
static const step_t TOUGH_192[] = {{TOUCH_TOUGH, 0x5A, 0xff, 0x5A}};             /* 触れている間だけ、知らせの線を下げさせる */

/* AXP2101（Core2 v1.1） */
static const step_t CORE2_2101[] = {
    {PMU, 0x23, 0x1F, 0x00},                                                     /* 電圧が一瞬下がっただけで電源ごと切れ、ボタンを押すまで戻らなくなるのを防ぐ */
    {PMU, 0x90, 0x90, 0x00},                                                     /* BLDO1 = 明かり、DLDO1 = 振動 */
    {PMU, 0x82, 0xff, 0x12}, {PMU, 0x84, 0xff, 0x6A}, {PMU, 0x80, 0x05, 0x05},   /* DCDC1 = 本体 3.3 V / DCDC3 = 差し込み口とアンプ 3.4 V */
    {PMU, 0x95, 0xff, 0x1C}, {PMU, 0x94, 0xff, 0x1C}, {PMU, 0x97, 0xff, 0x1C},   /* ALDO4 = 画面・タッチ・SD / ALDO3 = アンプ / BLDO2 = 差し込み口の 5 V。どれも 3.3 V */
    {PMU, 0x90, 0x2F, 0x2D}, {0, 0, 0, 20}, {PMU, 0x90, 0x02, 0x02},             /* ALDO2 = 画面とタッチのリセットの線 */
    {PMU, 0x27, 0xff, 0x00}, {PMU, 0x10, 0xff, 0x30}, {PMU, 0x12, 0xff, 0x00}, {PMU, 0x68, 0xff, 0x01}, {PMU, 0x69, 0xff, 0x13}, {PMU, 0x99, 0xff, 0x00}, {PMU, 0x30, 0xff, 0x0F},
    {PMU, 0x64, 0xff, 0x03}, {PMU, 0x50, 0x10, 0x10},                            /* 充電は 4.2 V まで / 温度計の線は、つながっていないので見ない（見ると充電しないことがある） */
};
#else
/* AXP2101 と AW9523B（CoreS3・CoreS3 SE・CoreS3 Lite・StackChan）。Core2 v1.1 と同じ AXP2101 でも、つなぎ方が違う。BLDO1・BLDO2 はカメラなので書かない */
static const step_t CORES3[] = {
    {PMU, 0x23, 0x1F, 0x00},
    {PMU, 0x90, 0x80, 0x00},                                                     /* DLDO1 = 明かり */
    {PMU, 0x92, 0xff, 0x0D}, {PMU, 0x93, 0xff, 0x1C}, {PMU, 0x94, 0xff, 0x1C}, {PMU, 0x95, 0xff, 0x1C},   /* ALDO1 = アンプの中身 1.8 V（2 V を超えると壊れる）/ マイク / カメラ / SD */
    {PMU, 0x90, 0x3F, 0x3F},
    {AW, 0x02, 0x05, 0x01}, {AW, 0x03, 0x03, 0x03}, {AW, 0x04, 0xff, 0x18}, {AW, 0x05, 0xff, 0x0C}, {AW, 0x11, 0xff, 0x10}, {AW, 0x12, 0xff, 0xFF}, {AW, 0x13, 0xff, 0xFF},
    {0, 0, 0, 10}, {AW, 0x02, 0x01, 0x00}, {AW, 0x03, 0x02, 0x00}, {0, 0, 0, 5}, {AW, 0x02, 0x01, 0x01}, {AW, 0x03, 0x02, 0x02},   /* P0_0 = タッチ、P1_1 = 画面のリセット */
    {PMU, 0x27, 0xff, 0x00}, {PMU, 0x69, 0xff, 0x11}, {PMU, 0x10, 0xff, 0x30}, {PMU, 0x30, 0xff, 0x0F}, {PMU, 0x64, 0xff, 0x03}, {PMU, 0x50, 0x10, 0x10},
};
#endif

/* 差し込み口の 5 V（センサーの電源）。外から 5 V が来ているときは、ぶつかるので出さない */
static void feed_sockets(void) {
#if HANA_S3
    enum { BUS_OUT = 0x02, BOOST = 0x80 };
    uint8_t st, off, v = 0, ts[2];
    if (!get(PMU, 0x00, &st) || !get(AW, 0x02, &off)) return;
    bool alone = !(st & 0x08) && (st & 0x20);                                    /* 電池が無く、USB で動いている */
    if (off & BUS_OUT) {
        if (!alone || (get(AW, 0x03, &v) && (v & BOOST))) { change(AW, 0x03, BOOST, BOOST); return; }   /* 起動し直しただけ: もうつながっている */
        v = 0;
        if (!put(AW, 0x02, off &= (uint8_t)~BUS_OUT)) return;                    /* つないであるのに出していない: 切ってから、はじめから */
    }
    if (alone) {                                                                 /* 差し込み口の電圧（TS の線）を見てから */
        hana_wait_us(700000);
        if (!read_some(PMU, 0x36, ts, 2)) return;
        int raw = (ts[0] & 0x3F) << 8 | ts[1];                                   /* 0.5 mV ずつ */
        if (raw >= 0x3FDF || raw > 4000) return;
    }
    if (!change(AW, 0x03, BOOST, BOOST)) return;
    /* いきなりつなぐと、流れ込みで電源が落ちることがある。だんだん長くつないで、先にためる */
    for (int i = 0; i < 8; i++) {
        if (!put(AW, 0x02, off | BUS_OUT)) break;
        hana_wait_us(230 + i * 16);
        if (!put(AW, 0x02, off)) break;
        hana_wait_us(1000);
    }
    for (int i = 0; i < 3 && !(v & BUS_OUT); i++) if (put(AW, 0x02, off | BUS_OUT)) get(AW, 0x02, &v);
#else
    uint8_t st, on;
    if (s_pmu != HANA_PMU_AXP192 || !get(PMU, 0x00, &st) || !get(PMU, 0x12, &on)) return;   /* AXP2101 のは、もう入れてある（BLDO2） */
    bool foreign = (st & 0x20) && !(st & 0x80) && !(on & 0x40);                  /* USB が無いのに、差し込み口の側から 5 V が来ている */
    if (put(PMU, 0x90, foreign ? 0x07 : 0x02) && !foreign) change(PMU, 0x12, 0x40, 0x40);
#endif
}

/* ---- 見分ける ---- */

static const char *parts_name(hana_hw_t *h) {
#if HANA_S3
    uint8_t v = 0;
    bool camera = get(0x21, 0x00, &v) && v == 0x9B;
    if (here(0x6F)) { h->id = "stackchan"; return "M5Stack StackChan"; }
    if (!camera && !h->imu) { h->id = "cores3-se"; return "M5Stack CoreS3 SE"; }
    h->id = "cores3";
    return "M5Stack CoreS3";
#else
    bool aws = here(0x35);                                                       /* 鍵の部品（ATECC608） */
    if (h->touch_at == TOUCH_TOUGH) { h->id = "tough"; return "M5Stack Tough"; }
    if (h->imu == HANA_IMU_BMI270) { h->id = aws ? "core2-aws-v1.3" : "core2-v1.3"; return aws ? "M5Stack Core2 for AWS v1.3" : "M5Stack Core2 v1.3"; }
    if (h->pmu == HANA_PMU_AXP2101) { h->id = "core2-v1.1"; return "M5Stack Core2 v1.1"; }
    h->id = aws ? "core2-aws" : "core2";
    return aws ? "M5Stack Core2 for AWS" : "M5Stack Core2";
#endif
}

bool hana_chips_start(hana_hw_t *h) {
    uint8_t id = 0, again = 0, v = 0;
    s_pmu = HANA_PMU_NONE;
    *h = (hana_hw_t){.name = "unknown", .id = "unknown", .a = {-1, -1}, .b = {-1, -1}, .c = {-1, -1}};
    for (int i = 0; i < 10 && !(get(PMU, 0x03, &id) && get(PMU, 0x03, &again) && id == again); i++) hana_wait_us(20000);
    h->pmu_id = id;
    if (id != again) return false;
    h->pmu = id == 0x03 ? HANA_PMU_AXP192 : id == 0x4A ? HANA_PMU_AXP2101 : HANA_PMU_NONE;
#if HANA_S3
    if (h->pmu != HANA_PMU_AXP2101 || !get(AW, 0x10, &v) || v != 0x23) { h->pmu = HANA_PMU_NONE; return false; }   /* 同じ AXP2101 でも、よその機種はつなぎ方が違う */
#endif
    if (h->pmu == HANA_PMU_NONE) return false;
    s_pmu = h->pmu;
#if HANA_S3
    bool ok = RUN(CORES3);
    h->a[0] = 2; h->a[1] = 1; h->b[0] = 8; h->b[1] = 9; h->c[0] = 18; h->c[1] = 17;
    h->pins = PINS(1, 2, 5, 6, 7, 8, 9, 10, 17, 18, 43, 44);
    h->light = (hana_rail_t){0x99, 0xff, 20, 28, 0x90, 0x80};                     /* 2.5〜3.3 V。これより下は点かない */
    h->mic = true;
#else
    bool ok = h->pmu == HANA_PMU_AXP192 ? RUN(START_192) : RUN(CORE2_2101);
    h->a[0] = 32; h->a[1] = 33; h->b[0] = 36; h->b[1] = 26; h->c[0] = 13; h->c[1] = 14;
    h->pins = PINS(13, 14, 19, 25, 26, 27, 32, 33, 35, 36);
    h->inputs = PINS(35, 36);
    h->mic = h->strip = true;
#endif
    /* タッチは、起こしてから 0.3 秒ほどたたないと答えないことがある */
    for (int i = 0; i < 50 && !h->touch_at; i++) {
        h->touch_at = here(TOUCH) ? TOUCH : !HANA_S3 && h->pmu == HANA_PMU_AXP192 && here(TOUCH_TOUGH) ? TOUCH_TOUGH : 0;
        if (!h->touch_at) hana_wait_us(10000);
    }
    h->touch_int = -1;
#if !HANA_S3
    if (h->pmu == HANA_PMU_AXP2101) {
        h->light = (hana_rail_t){0x96, 0xff, 20, 28, 0x90, 0x10};
        h->shake = (hana_rail_t){0x99, 0xff, 28, 28, 0x90, 0x80};
    } else if (h->touch_at == TOUCH_TOUGH) {                                      /* 防水の箱に入った機種: 振動・マイク・加速度・画面の下の帯は無い */
        ok = RUN(TOUGH_192) && ok;
        h->light = (hana_rail_t){0x28, 0x0F, 7, 15, 0x12, 0x08};
        h->touch_int = 39;
        h->mic = h->strip = false;
    } else {
        ok = RUN(CORE2_192) && ok;
        h->light = (hana_rail_t){0x27, 0xff, 72, 103, 0x12, 0x02};
        if (h->touch_at) h->shake = (hana_rail_t){0x28, 0x0F, 15, 15, 0x12, 0x08};   /* タッチが答えなければ Tough かもしれず、これは明かりになる */
    }
    h->vibration = h->shake.on != 0;
#endif
    feed_sockets();
    h->rtc = here(RTC);
    for (int i = 0; i < 2 && !h->imu; i++) {
        uint8_t at = (uint8_t)(0x68 + i);
        h->imu = get(at, 0x75, &v) && v == 0x19 ? HANA_IMU_MPU6886 : get(at, 0x00, &v) && v == 0x24 ? HANA_IMU_BMI270 : HANA_IMU_NONE;
        if (h->imu) h->imu_at = at;
    }
    h->name = parts_name(h);
    return ok;
}

/* ---- 動いている間 ---- */

static void rail(const hana_rail_t *r, int percent) {
    if (!r->on) return;
    if (percent > 0) change(PMU, r->reg, r->mask, (uint8_t)(r->lo + (r->hi - r->lo) * percent / 100));
    change(PMU, r->on, r->bit, percent > 0 ? r->bit : 0);
}
void hana_chips_light(const hana_hw_t *h, int percent) { rail(&h->light, percent > 100 ? 100 : percent); }
void hana_chips_shake(const hana_hw_t *h, bool on) { rail(&h->shake, on ? 100 : 0); }

bool hana_chips_sound(const hana_hw_t *h, hana_sound_t what) {
#if HANA_S3
    (void)h;
    static const uint16_t ON[][2] = {{0x61, 0x0673}, {0x04, 0x4040}, {0x05, 0x0008}, {0x06, 0x14C3}, {0x0C, 0x0064}};   /* AW88298: 16 kHz、16 ビット × 2 */
    static const uint8_t HEAR[][2] = {                                                                                  /* ES7210: マイク 1・2 */
        {0x00, 0xFF}, {0x00, 0x41}, {0x01, 0x1F}, {0x06, 0x00}, {0x07, 0x20}, {0x08, 0x10}, {0x09, 0x30}, {0x0A, 0x30}, {0x20, 0x0A}, {0x21, 0x2A}, {0x22, 0x0A}, {0x23, 0x2A}, {0x02, 0xC1}, {0x04, 0x01}, {0x05, 0x00},
        {0x11, 0x60}, {0x40, 0x42}, {0x41, 0x70}, {0x42, 0x70}, {0x43, 0x1B}, {0x44, 0x1B}, {0x45, 0x00}, {0x46, 0x00}, {0x47, 0x00}, {0x48, 0x00}, {0x49, 0x00}, {0x4A, 0x00}, {0x4B, 0x00}, {0x4C, 0xFF}, {0x01, 0x14}};
    bool ok = true;
    if (what == HANA_SOUND_SPEAKER) {
        ok = change(AW, 0x02, 0x04, 0x04);
        for (size_t i = 0; i < sizeof(ON) / sizeof(ON[0]); i++) { const uint8_t b[3] = {(uint8_t)ON[i][0], (uint8_t)(ON[i][1] >> 8), (uint8_t)ON[i][1]}; ok = hana_i2c(HANA_BUS_INSIDE, AMP, b, 3, NULL, 0) && ok; }
    } else {
        hana_i2c(HANA_BUS_INSIDE, AMP, (const uint8_t[]){0x04, 0x40, 0x00}, 3, NULL, 0);
        ok = change(AW, 0x02, 0x04, 0x00);
    }
    if (what == HANA_SOUND_MIC) for (size_t i = 0; i < sizeof(HEAR) / sizeof(HEAR[0]); i++) ok = put(ADC, HEAR[i][0], HEAR[i][1]) && ok;
    else put(ADC, 0x00, 0xFF);
    return ok;
#else
    bool amp = what == HANA_SOUND_SPEAKER;
    if (h->pmu == HANA_PMU_AXP2101) return change(PMU, 0x90, 0x04, amp ? 0x04 : 0);      /* 電圧だけ下げると、つながったままで雑音が出る */
    return h->pmu == HANA_PMU_AXP192 && put(PMU, 0x93, amp ? 0x06 : 0x05);
#endif
}

int hana_chips_battery_mv(const hana_hw_t *h) {
    uint8_t st = 0, b[2];
    bool old = h->pmu == HANA_PMU_AXP192;
    if (h->pmu == HANA_PMU_NONE || !get(PMU, old ? 0x01 : 0x00, &st) || !(st & (old ? 0x20 : 0x08)) || !read_some(PMU, old ? 0x78 : 0x34, b, 2)) return 0;
    return old ? (b[0] << 4 | (b[1] & 15)) * 11 / 10 : (b[0] & 0x3F) << 8 | b[1];
}
static int percent_of(int mv) {        /* 残量を数えない部品（AXP192）: 1 セルのリチウム電池の電圧から */
    static const int T[][2] = {{3300, 0}, {3500, 5}, {3600, 12}, {3700, 35}, {3760, 50}, {3850, 65}, {3950, 78}, {4050, 90}, {4150, 100}};
    if (mv <= T[0][0]) return 0;
    for (size_t i = 1; i < sizeof(T) / sizeof(T[0]); i++) if (mv < T[i][0]) return T[i - 1][1] + (mv - T[i - 1][0]) * (T[i][1] - T[i - 1][1]) / (T[i][0] - T[i - 1][0]);
    return 100;
}
bool hana_chips_power(const hana_hw_t *h, bool *usb, int *battery) {
    uint8_t st = 0, on = 0, pct = 0;
    if (h->pmu == HANA_PMU_NONE || !get(PMU, 0x00, &st)) return false;
    if (h->pmu == HANA_PMU_AXP2101) {
        *usb = st & 0x20;
        *battery = (st & 0x08) && get(PMU, 0xA4, &pct) && pct <= 100 ? pct : -1;
        return true;
    }
    /* 0x80: USB。0x20: 差し込み口の 5 V。自分で出している 5 V も 0x20 に見えるので、出していないときだけ信じる */
    *usb = (st & 0x80) || ((st & 0x20) && get(PMU, 0x12, &on) && !(on & 0x40));
    int mv = hana_chips_battery_mv(h);
    *battery = mv > 2500 ? percent_of(mv) : -1;
    return true;
}
void hana_chips_off(const hana_hw_t *h) {
    hana_chips_light(h, 0);
    if (h->pmu == HANA_PMU_AXP192) change(PMU, 0x32, 0x80, 0x80);
    else if (h->pmu == HANA_PMU_AXP2101) change(PMU, 0x10, 0x01, 0x01);
}
