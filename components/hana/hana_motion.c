/* SPDX-License-Identifier: MIT
 * 加速度と回転のセンサー（MPU6886 か BMI270）。どちらでも ±2 g・毎秒 ±250 度・同じ向き・同じ単位にそろえる。 */
#include "hana.h"

#include <math.h>
#include <string.h>

#include "bmi270_config.h"
#include "hana_hw.h"
#include "hana_tune.h"
#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

static const char *TAG = "hana.motion";
static bool s_ok;
static uint8_t s_at;
static bool rd(uint8_t reg, uint8_t *b, size_t n) { return hana_i2c(HANA_BUS_INSIDE, s_at, &reg, 1, b, n); }
static bool wr(uint8_t reg, uint8_t v) { return hana_i2c(HANA_BUS_INSIDE, s_at, (const uint8_t[]){reg, v}, 2, NULL, 0); }
static void wait(int ms) { vTaskDelay(pdMS_TO_TICKS(ms) + 1); }

/* ---- 部品ごと ---- */

/* SLOW: 10 Hz で均した今の値だけ / FINE: HANA_MOTION_HZ で、部品の中にためる（45 Hz まで通す）/ FAST: 点検用に、できるだけ速くためる */
typedef enum { SLOW, FINE, FAST } pace_t;
typedef struct {
    bool (*start)(void);
    void (*pace)(pace_t p);
    int (*ready)(void);                /* たまっている数。-1: 読めない */
    uint8_t now, turn, fifo, frame;    /* 今の加速度の場所 / 今の回転の場所 / ためた値の場所 / ためた値 1 つのバイト数 */
    bool big;                          /* 上の桁が先 */
    float fast_hz;
} chip_t;

static bool mpu_start(void) {
    if (!wr(0x6B, 0x80)) return false;
    wait(20);
    return wr(0x6B, 0x01) && wr(0x1C, 0x00) && wr(0x1B, 0x00) && wr(0x1A, 0x05);      /* ±2 g / 毎秒 ±250 度、10 Hz で均す */
}
static void mpu_pace(pace_t p) {
    wr(0x23, 0); wr(0x6A, 0x04);                                       /* ためるのをやめ、たまった分を捨てる */
    if (p == SLOW) { wr(0x1D, 0x05); return; }
    wr(0x19, p == FINE ? 1000 / HANA_MOTION_HZ - 1 : 0); wr(0x1D, p == FINE ? 0x03 : 0x07);
    wr(0x23, 0x08); wr(0x6A, 0x40);
}
static int mpu_ready(void) {
    uint8_t c[2];
    if (!rd(0x72, c, 2)) return -1;
    int n = (c[0] << 8 | c[1]) / 8;
    if (n > 120) { wr(0x6A, 0x44); return 0; }                         /* あふれかけ: 区切りがずれるので捨てる */
    return n;
}

static bool bmi_start(void) {
    uint8_t v = 0, b[129];
    if (!wr(0x7E, 0xB6)) return false;                                 /* はじめから */
    wait(5);
    if (!wr(0x7C, 0x00)) return false;
    wait(2);
    wr(0x59, 0x00);
    b[0] = 0x5E;
    for (int at = 0; at < (int)sizeof(BMI270_CONFIG); at += 128) {     /* 電源が切れると忘れるので、起動のたびに中身を送り込む */
        memcpy(b + 1, BMI270_CONFIG + at, 128);
        if (!hana_i2c(HANA_BUS_INSIDE, s_at, (const uint8_t[]){0x5B, (uint8_t)(at >> 1 & 15), (uint8_t)(at >> 5)}, 3, NULL, 0) || !hana_i2c(HANA_BUS_INSIDE, s_at, b, sizeof(b), NULL, 0)) return false;
    }
    wr(0x59, 0x01);
    for (int i = 0; i < 20 && (v & 15) != 1; i++) { wait(10); rd(0x21, &v, 1); }
    if ((v & 15) != 1) { ESP_LOGE(TAG, "the BMI270 didn't start (status 0x%02x)", v); return false; }
    return wr(0x7D, 0x06) && wr(0x41, 0x00) && wr(0x42, 0xA6) && wr(0x43, 0x03) && wr(0x48, 0x00);      /* 加速度と回転を動かす / ±2 g / 回転は 25 Hz、毎秒 ±250 度 / 時刻はためない */
}
static void bmi_pace(pace_t p) {
    wr(0x49, 0x00);
    wr(0x40, p == SLOW ? 0xA6 : p == FINE ? 0xA8 : 0xAC);              /* 25・100・1600 Hz */
    if (p != SLOW) wr(0x49, 0x40);                                     /* 加速度だけを、見出しなしでためる */
    wr(0x7E, 0xB0);                                                    /* たまった分を捨てる */
}
static int bmi_ready(void) { uint8_t c[2]; return rd(0x24, c, 2) ? ((c[1] & 0x3F) << 8 | c[0]) / 6 : -1; }

static const chip_t MPU = {mpu_start, mpu_pace, mpu_ready, 0x3B, 0x43, 0x74, 8, true, 1000}, BMI = {bmi_start, bmi_pace, bmi_ready, 0x0C, 0x12, 0x26, 6, false, 1600};
static const chip_t *s_chip;

static int16_t axis_of(const uint8_t *p) { return (int16_t)(s_chip->big ? p[0] << 8 | p[1] : p[1] << 8 | p[0]); }
/* ためた分を、古い順に取り出す。取れた数（-1: 読めない） */
static int take(int16_t (*out)[3], int max) {
    static uint8_t b[256];
    int n = s_chip->ready(), most = (int)sizeof(b) / s_chip->frame;
    if (n > most) n = most;
    if (n > max) n = max;
    if (n < 1) return n;
    if (!rd(s_chip->fifo, b, (size_t)n * s_chip->frame)) return -1;
    for (int i = 0; i < n; i++) for (int k = 0; k < 3; k++) out[i][k] = axis_of(b + i * s_chip->frame + k * 2);
    return n;
}

bool hana_motion_start(void) {
    const hana_hw_t *h = hana_hw();
    s_chip = h->imu == HANA_IMU_MPU6886 ? &MPU : h->imu == HANA_IMU_BMI270 ? &BMI : NULL;
    s_at = h->imu_at;
    if (!s_chip) return false;
    if (!s_chip->start()) { wait(50); s_ok = s_chip->start(); } else s_ok = true;
    if (s_ok) s_chip->pace(SLOW);
    return s_ok;
}

/* ---- 細かい加速度: 測る間隔は部品の時計に任せ、部品の中にためたものを 60 ms ごとに引き取る ---- */

static volatile bool s_testing;        /* 点検（hana_feel_tone）が加速度センサーを使っている間 */
static volatile float s_g[3];
static volatile bool s_g_ok;

#define MOTION 512
static struct { SemaphoreHandle_t lock; int16_t (*g)[3]; int head, count; volatile int64_t until; bool on; } s_m;
int hana_motion(int n, float *x, float *y, float *z) {
    if (!s_ok) return 0;
    if (!s_m.lock) s_m.lock = xSemaphoreCreateMutex();
    if (!s_m.g) s_m.g = heap_caps_calloc(MOTION, sizeof(*s_m.g), MALLOC_CAP_SPIRAM);
    if (!s_m.lock || !s_m.g) return 0;
    s_m.until = esp_timer_get_time() + 10 * 1000000LL;
    xSemaphoreTake(s_m.lock, portMAX_DELAY);
    if (n > s_m.count) n = s_m.count;
    const hana_tune_t *t = hana_tune();
    float *to[3] = {x, y, z};
    for (int i = 0; i < n; i++) {
        const int16_t *p = s_m.g[(s_m.head - n + i + MOTION) % MOTION];
        for (int k = 0; k < 3; k++) to[k][i] = (float)(p[t->axis[k]] * t->sign[k]) / 16384.0f;
    }
    xSemaphoreGive(s_m.lock);
    return n;
}
/* 引き取った分の平均を a に。引き取るものが無ければ false */
static bool motion_step(float a[3]) {
    static int16_t g[42][3];
    bool want = s_m.until > esp_timer_get_time();
    if (want != s_m.on) {
        s_chip->pace(want ? FINE : SLOW);
        s_m.on = want;
        s_m.count = 0;
        return false;
    }
    int n = s_m.on ? take(g, 42) : 0;
    if (n < 1) return false;
    float sum[3] = {0};
    xSemaphoreTake(s_m.lock, portMAX_DELAY);
    for (int i = 0; i < n; i++) {
        for (int k = 0; k < 3; k++) { s_m.g[s_m.head][k] = g[i][k]; sum[k] += g[i][k]; }
        s_m.head = (s_m.head + 1) % MOTION;
        if (s_m.count < MOTION) s_m.count++;
    }
    xSemaphoreGive(s_m.lock);
    for (int k = 0; k < 3; k++) a[k] = sum[k] / (float)n / 16384.0f;
    return true;
}
bool hana_accel(float g[3]) {
    const hana_tune_t *t = hana_tune();
    bool own = !hana_given(HANA_GIVE_ACCEL);
    for (int i = 0; i < 3; i++) g[i] = own ? s_g[t->axis[i]] * (float)t->sign[i] : s_g[i];
    return s_g_ok;
}

/* ---- 1 秒ごとの平均。道の形・坂・運転の荒さを、あとから計算するために記録する（hana_collect.c） ---- */

static struct { float a[3], w[3], aa; int n, turns; } s_mean;
static void mean_add(const float a[3]) {                /* 60 ms ごと。a: 部品の向きのまま（g） */
    uint8_t b[6];
    for (int i = 0; i < 3; i++) { s_mean.a[i] += a[i]; s_mean.aa += a[i] * a[i]; }
    s_mean.n++;
    if (!rd(s_chip->turn, b, 6)) return;
    for (int i = 0; i < 3; i++) s_mean.w[i] += axis_of(b + i * 2) / 131.072f;
    s_mean.turns++;
}
int hana_motion_mean(float a[3], float w[3], float *shake) {
    int n = s_mean.turns < s_mean.n ? s_mean.turns : s_mean.n;
    float sq = 0;
    if (n > 0) {
        const hana_tune_t *t = hana_tune();
        /* 回転の向きは、加速度の向きの替え方が鏡写しなら逆になる（ふつうは、なっていない） */
        int hand = t->sign[0] * t->sign[1] * t->sign[2] * ((t->axis[1] - t->axis[0] + 3) % 3 == 1 ? 1 : -1);
        for (int k = 0; k < 3; k++) {
            a[k] = s_mean.a[t->axis[k]] / (float)s_mean.n * (float)t->sign[k];
            w[k] = s_mean.w[t->axis[k]] / (float)s_mean.turns * (float)(t->sign[k] * hand);
            sq += a[k] * a[k];
        }
        sq = s_mean.aa / (float)s_mean.n - sq;
        *shake = sq > 0 ? sqrtf(sq) : 0;
    }
    memset(&s_mean, 0, sizeof(s_mean));
    return n;
}

/* 重力の向きをゆっくり追い、そこからの速い外れを揺れとみなす。1 回の雑音で反応しないよう 2 回続いたら。 */
bool hana_moved(void) {
    static float base[3];
    static int settle = 30, over;
    uint8_t b[6];
    const int *given = hana_given(HANA_GIVE_ACCEL);
    if (given) { for (int i = 0; i < 3; i++) s_g[i] = (float)given[i] / 1000; s_g_ok = true; return false; }
    if (!s_ok || s_testing) return false;
    float off = 0, mean[3];
    bool fine = motion_step(mean);
    if (!fine && !rd(s_chip->now, b, 6)) return false;
    for (int i = 0; i < 3 && !fine; i++) mean[i] = axis_of(b + i * 2) / 16384.0f;
    mean_add(mean);
    for (int i = 0; i < 3; i++) {
        float a = mean[i], d = a - base[i];
        s_g[i] = a;
        if (settle > 25) base[i] = a;
        off += d * d;
        base[i] += (a - base[i]) * 0.02f;
    }
    s_g_ok = true;
    if (settle > 0) { settle--; return false; }
    over = off > 0.025f * 0.025f ? over + 1 : 0;
    return over == 2;
}

/* ---- 点検: 音を鳴らし、その高さの震えを測る。マイクと同時に使えない機種でも、スピーカーが鳴ったか分かる ---- */

static float feel(int hz) {
    static EXT_RAM_BSS_ATTR int16_t g[360][3];
    int n = 0;
    s_chip->pace(FAST);
    for (int turn = 0; turn < 200 && n < 360; turn++) {
        int k = take(g + n, 360 - n);
        if (k < 0) return 0;
        n += k;
        if (k < 20) vTaskDelay(pdMS_TO_TICKS(8));
    }
    float all = 0, w = 2 * cosf(6.2831853f * (float)hz / s_chip->fast_hz);
    for (int j = 0; j < 3 && n == 360; j++) {                          /* その高さだけの大きさ（Goertzel、窓つき）。mg */
        float mean = 0, s1 = 0, s2 = 0;
        for (int i = 0; i < n; i++) mean += (float)g[i][j] / 16.384f / (float)n;
        for (int i = 0; i < n; i++) { float s0 = ((float)g[i][j] / 16.384f - mean) * (0.5f - 0.5f * cosf(6.2831853f * (float)i / (float)n)) + w * s1 - s2; s2 = s1; s1 = s0; }
        all += (s1 * s1 + s2 * s2 - w * s1 * s2) * 16 / ((float)n * (float)n);
    }
    return sqrtf(all);
}
/* 置き方しだいで、ある高さだけ伝わらないことがある（実機で 0.3〜3 mg）。感じるまで、高さを変えて 3 回まで */
bool hana_feel_tone(float *still, float *tone, int *hz) {
    static const int HZ[] = {370, 290, 430};
    if (!s_ok) return false;
    s_testing = true;
    vTaskDelay(pdMS_TO_TICKS(120));
    *still = *tone = 0;
    bool felt = false;
    for (int k = 0; k < 3 && !felt; k++) {
        float calm = feel(HZ[k]);
        hana_test_tone(HZ[k], 900);
        vTaskDelay(pdMS_TO_TICKS(350));
        float loud = feel(HZ[k]);
        felt = loud > calm * 2.5f + 0.4f;
        if (felt || loud - calm > *tone - *still) { *still = calm; *tone = loud; *hz = HZ[k]; }
        if (!felt) vTaskDelay(pdMS_TO_TICKS(600));                     /* 鳴り終わるのを待つ */
    }
    s_chip->pace(SLOW);
    s_m.on = false;                    /* 細かい加速度は、使っていれば次に入れ直される */
    s_testing = false;
    return true;
}
