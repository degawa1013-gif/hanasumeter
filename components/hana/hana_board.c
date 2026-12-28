/* SPDX-License-Identifier: MIT
 * 電池・時計（BM8563）・タッチ（FT6336U、Tough は CHSC6540）。部品を見分けるのと電源は hana_chips.c、加速度は hana_motion.c */
#include "hana.h"

#include <string.h>
#include <sys/time.h>

#include "hana_hw.h"
#include "hana_tune.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_timer.h"

static const char *TAG = "hana.board";
enum { RTC = 0x51 };

static bool rd(uint8_t address, uint8_t reg, uint8_t *b, size_t n) { return hana_i2c(HANA_BUS_INSIDE, address, &reg, 1, b, n); }
static bool wr(uint8_t address, uint8_t reg, uint8_t v) { const uint8_t b[2] = {reg, v}; return hana_i2c(HANA_BUS_INSIDE, address, b, 2, NULL, 0); }

bool hana_board_init(void) {
    if (!hana_hw_start()) return false;
    if (hana_hw()->touch_int >= 0) gpio_config(&(gpio_config_t){.pin_bit_mask = 1ULL << hana_hw()->touch_int, .mode = GPIO_MODE_INPUT});
    hana_motion_start();
    return true;
}

/* Values that a program hands over in place of a part (hw.provide). When it stops, they are over a moment later. Only for a part the gadget doesn't know: by its own touch chip and motion sensor it
 * tells whether somebody touches it and whether the car stands, and no program may answer that for them */
static struct { int v[3]; int64_t until; } s_given[HANA_GIVES];
static const struct { const char *name; int keep_ms; } K[HANA_GIVES] = {{"battery", 60000}, {"accel", 1000}, {"touch", 400}};
const char *hana_give_refuse(const char *kind) {
    const hana_hw_t *h = hana_hw();
    if (strcmp(kind, "touch") == 0 && h->touch_at) return "this gadget has a touch chip of its own, and only a finger on that counts. A program can provide touches where the gadget knows none";
    if (strcmp(kind, "accel") == 0 && h->imu != HANA_IMU_NONE) return "this gadget has a motion sensor of its own, and only that counts. A program can stand in where the gadget knows none";
    for (int i = 0; i < HANA_GIVES; i++) if (strcmp(kind, K[i].name) == 0) return NULL;
    return "that value can't be provided";
}
const char *hana_give(const char *kind, int a, int b, int c) {
    const char *no = hana_give_refuse(kind);
    if (no) return no;
    for (int i = 0; i < HANA_GIVES; i++) if (strcmp(kind, K[i].name) == 0) {
        s_given[i].v[0] = a; s_given[i].v[1] = b; s_given[i].v[2] = c;
        s_given[i].until = esp_timer_get_time() + K[i].keep_ms * 1000LL;
    }
    return NULL;
}
const int *hana_given(hana_give_t kind) { return s_given[kind].until > esp_timer_get_time() ? s_given[kind].v : NULL; }

int hana_hw_battery_mv(void) { return hana_chips_battery_mv(hana_hw()); }
void hana_board_power(bool *usb, int *battery) {
    if (!hana_chips_power(hana_hw(), usb, battery)) return;   /* 読めないときは前のまま */
    const hana_tune_t *t = hana_tune();
    int volts = t->full > 0 && *battery >= 0 ? hana_hw_battery_mv() : 0;
    if (volts > 2500) { float k = ((float)volts / 1000 - t->empty) / (t->full - t->empty) * 100; *battery = k < 0 ? 0 : k > 100 ? 100 : (int)k; }
    const int *g = hana_given(HANA_GIVE_BATTERY);
    if (g) *battery = g[0] / 10;
}
void hana_board_off(void) { hana_chips_off(hana_hw()); }

static int bcd(uint8_t v) { return (v >> 4) * 10 + (v & 0x0f); }
static uint8_t to_bcd(int v) { return (uint8_t)((v / 10) << 4 | v % 10); }

static int64_t days(int y, int m, int d) {   /* 1970-01-01 からの日数 */
    y -= m <= 2;
    int era = y / 400, yoe = y - era * 400;
    int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    return era * 146097LL + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
}

/* 本体の時計は UTC で持つ。自分で合わせた印を、時計チップの使っていない番地（切ってあるアラームの分。最上位ビットが「切」）に残す。
 * 時計と一緒に電池で保たれるので、ペアリングのやり直しで設定が消えても、合っているかが分かる。 */
#define RTC_MARK_REG 0x09
#define RTC_MARK 0xD9

void hana_clock_load(void) {
    uint8_t mark = 0, b[7];
    if (!rd(RTC, RTC_MARK_REG, &mark, 1) || mark != RTC_MARK || !rd(RTC, 0x02, b, 7) || (b[0] & 0x80)) return;   /* 0x80: 電池切れで狂った印 */
    time_t t = days(2000 + bcd(b[6]), bcd(b[5] & 0x1f), bcd(b[3] & 0x3f)) * 86400 + bcd(b[2] & 0x3f) * 3600 +
               bcd(b[1] & 0x7f) * 60 + bcd(b[0] & 0x7f);
    if (!hana_time_valid(t)) return;
    struct timeval tv = {.tv_sec = t};
    settimeofday(&tv, NULL);
    ESP_LOGI(TAG, "clock from RTC: %lld", (long long)t);
}

void hana_clock_save(void) {
    time_t t = time(NULL);
    if (!hana_time_valid(t)) return;
    struct tm tm;
    gmtime_r(&t, &tm);
    const uint8_t b[8] = {0x02, to_bcd(tm.tm_sec), to_bcd(tm.tm_min), to_bcd(tm.tm_hour), to_bcd(tm.tm_mday),
                          (uint8_t)tm.tm_wday, to_bcd(tm.tm_mon + 1), to_bcd(tm.tm_year % 100)};
    if (!hana_hw()->rtc || !hana_i2c(HANA_BUS_INSIDE, RTC, b, sizeof(b), NULL, 0)) return;
    wr(RTC, RTC_MARK_REG, RTC_MARK);
}

/* 前のファームが感度を下げたままのことがある。FT6336U の初期値に戻す（下の帯が反応しなくなるため）。 */
void hana_touch_tune(void) {
    if (hana_hw()->touch_at != 0x38) return;
    wr(0x38, 0x80, (uint8_t)hana_tune()->touch_level);
    wr(0x38, 0xA4, 0);
}

static int s_last[2];
static int64_t s_last_at;
int hana_touch_last(int *x, int *y) { *x = s_last[0]; *y = s_last[1]; return s_last_at ? (int)((esp_timer_get_time() - s_last_at) / 1000000) : -1; }
bool hana_finger(int *x, int *y) {
    uint8_t b[5];
    const hana_hw_t *h = hana_hw();
    if (!h->touch_at || (h->touch_int >= 0 && gpio_get_level(h->touch_int)) || !rd(h->touch_at, 0x02, b, 5)) return false;
    int n = b[0] & 0x0f;
    if (n < 1 || n > 2) return false;
    int px = (b[1] & 0x0f) << 8 | b[2], py = (b[3] & 0x0f) << 8 | b[4];
    const hana_tune_t *t = hana_tune();
    if (t->swap) { int k = px; px = py * HANA_W / HANA_H; py = k * HANA_H / HANA_W; }
    if (t->flip_x != t->turned) px = HANA_W - 1 - px;
    if (t->flip_y != t->turned && py < HANA_H) py = HANA_H - 1 - py;      /* 画面の下の帯は、そのまま帯 */
    px = (int)((float)px * t->scale[0]) + t->offset[0];
    py = (int)((float)py * t->scale[1]) + t->offset[1];
    *x = px < 0 ? 0 : px >= HANA_W ? HANA_W - 1 : px;
    *y = py < 0 ? 0 : !h->strip && py >= HANA_H ? HANA_H - 1 : py;
    return true;
}
bool hana_touch(int *x, int *y) {
    const int *g = hana_hw()->touch_at ? NULL : hana_given(HANA_GIVE_TOUCH);
    if (g ? !g[2] : !hana_finger(x, y)) return false;
    if (g) { *x = g[0] < 0 ? 0 : g[0] >= HANA_W ? HANA_W - 1 : g[0]; *y = g[1] < 0 ? 0 : g[1] >= HANA_H ? HANA_H - 1 : g[1]; }      /* on the pages, never on the strip below them */
    s_last[0] = *x; s_last[1] = *y;
    s_last_at = esp_timer_get_time();
    return true;
}
