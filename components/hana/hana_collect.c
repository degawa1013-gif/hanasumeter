/* SPDX-License-Identifier: MIT
 * 全部読む係（hana_all.c）を本体で動かす。どの番号が何かは、車のファイル（hana_pack.h）にある。
 *   - 読むタスクの空き時間に 1 つずつ読む（hana_collect_one）。ふだんの読み取りの答えも、ここへ集まる（hana_collect_answer）
 *   - 変わった答えを、生のまま Muse の作業場所の logs/raw/ へ送る（圧縮した CSV。5 分か 60 KB ごと。1 本だけで読めるよう、頭に全部の値を入れる）
 *   - 画面のプログラムの car.get('名前') に答える
 *   - Muse の hana.car: 名前を探す・読む・故障コード・何かの前と後の違い・another car: its file, learning it, tests with the driver */
#include "hana_collect.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "cJSON.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_rom_crc.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "hana.h"
#include "hana_all.h"
#include "hana_ble.h"
#include "hana_garage.h"
#include "hana_gps.h"
#include "hana_hill.h"
#include "hana_hw.h"
#include "miniz.h"                      /* ESP32 の ROM に入っている */
#include "nvs.h"

static const char *TAG = "hana.car";
#define PART_BYTES (104 * 1024)      /* 5 分ぶん: 頭の「全部の値」25 KB と、毎秒 190 バイトほど（GPS があれば 245）。圧縮して 20 KB 前後。hana_store.c の FILE_MAX より小さく */
#define PART_MS 300000
enum { LEARN_MS = 250 };

static hana_all_t *s_all;
static SemaphoreHandle_t s_lock;
static hana_req_t s_now;                /* いま読むタスクが聞いているもの（文字は表の中を指す） */
static int s_nothing;                   /* 続けて返事が無かった数 */
static hana_num_t *s_switch;            /* 車のスイッチ（リーフでは VCM 221304 の最上位ビット。2026-12-24 に実車で確かめた）。NULL: this car's file names none */
static int64_t s_off_from;              /* それが切れたのを見た時刻。0: 入っている、まだ見ていない */
/* 走りの記録: 坂の高さ・道の形・電気の使い道を、あとから計算するためのもの（hanadata.py の route・energy）。走っている間は、いつも細かく読み、変わらなくても残す */
enum { ROAD_SPEED, ROAD_TORQUE, ROAD_RPM, ROAD_BRAKE, ROAD_LEFT, ROAD_RIGHT, ROADS };
static const struct { hana_role_t role; int every_ms; } ROAD[ROADS] = {{ROLE_SPEED, 0}, {ROLE_TORQUE, 3000}, {ROLE_RPM, 3000}, {ROLE_BRAKE, 4000}, {ROLE_WHEEL_L, 10000}, {ROLE_WHEEL_R, 0}};      /* 0: ふだんの読み取りか、続けて読む */
static hana_num_t *s_mains;             /* what the on-board charger says about the wall socket: worth asking only while charging */
static hana_num_t *s_road[ROADS];
static bool s_moving;                   /* 最後に読んだ車速が 0 でない */
static hana_num_t *s_battery, *s_load[2];       /* the battery's own counting, for the height across a gap in the readings; lamps and computers, climate */
static hana_hill_t s_hill;              /* 坂と高低差（hana_hill.c） */
static uint8_t s_road_now[6]; static int64_t s_road_ms;     /* その結果。「GADGET road」: 勾配（0.01 %）・高低差（0.1 m）・誤差（0.1 m） */
/* 差し込み口の GPS（hana_gps.c）。「GADGET gps」: 緯度・経度（1e-7 度）、標高（0.1 m、-1000 m から数えて）、速さ（0.1 km/h）、向き（0.1 度、北から右回り）、衛星の数、HDOP（0.1）。分からない所は ff */
static uint8_t s_gps_now[16]; static int64_t s_gps_ms;
/* 本体が測ったか計算した値の、いちばん新しいもの。鍵を持って呼ぶ */
static const uint8_t *own_value(const hana_sig_t *s, size_t *n, int64_t *at) {
    bool gps = s->req[0] == 'g';
    *n = gps ? sizeof(s_gps_now) : sizeof(s_road_now);
    *at = gps ? s_gps_ms : s_road_ms;
    return gps ? s_gps_now : s_road_now;
}
static int64_t s_rate_from; static uint32_t s_rate_reads; static float s_rate;

static int64_t ms(void) { return esp_timer_get_time() / 1000; }
static void lock(void) { xSemaphoreTake(s_lock, portMAX_DELAY); }
static void unlock(void) { xSemaphoreGive(s_lock); }
static void *big(size_t n) { return heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT); }

/* ================ 生の記録 ================ */

/* 入れ物は 2 つ。書いているほうがいっぱいになったら、もう片方に替えて、見張りのタスクが圧縮して置く */
static struct { char *b, *spare; size_t n; int64_t from; char trip[24]; int part; bool wrote; } R;
static struct { char *b; size_t n; char name[56]; } D;     /* 置くのを待っている 1 本 */

static size_t line(char *o, int64_t ds, const char *ecu, const char *req, const uint8_t *d, int n) {
    static const char HEX[] = "0123456789abcdef";
    size_t k = (size_t)sprintf(o, "%lld.%lld,%s,%s,", ds / 10, ds % 10, ecu, req);
    for (int i = 0; i < n; i++) { o[k++] = HEX[d[i] >> 4]; o[k++] = HEX[d[i] & 15]; }
    o[k++] = '\n';
    return k;
}
typedef struct { char *b; size_t n, cap; } out_t;
static int sink(const void *p, int n, void *a) {
    out_t *o = a;
    if (o->n + (size_t)n > o->cap) return 0;
    memcpy(o->b + o->n, p, (size_t)n);
    o->n += (size_t)n;
    return 1;
}
/* .gz にする。メモリが足りなければ false。作業場所に 164 KB の続きがいる。画面のプログラムを試している間などは、外付けの RAM が細切れで取れないことがある */
static bool squeeze(const char *in, size_t n, out_t *o) {
    tdefl_compressor *z = big(sizeof(*z));
    o->cap = n / 2 + 1024;
    o->b = big(o->cap);
    o->n = 0;
    bool ok = z && o->b;
    if (ok) {
        static const uint8_t HEAD[10] = {0x1f, 0x8b, 8, 0, 0, 0, 0, 0, 0, 255};
        sink(HEAD, 10, o);
        ok = tdefl_init(z, sink, o, 64) == TDEFL_STATUS_OKAY;
        for (size_t i = 0; ok && i < n; i += 4096) {      /* 小分けにして、ほかの仕事に譲る */
            ok = tdefl_compress_buffer(z, in + i, n - i < 4096 ? n - i : 4096, TDEFL_NO_FLUSH) == TDEFL_STATUS_OKAY;
            vTaskDelay(1);
        }
        ok = ok && tdefl_compress_buffer(z, NULL, 0, TDEFL_FINISH) == TDEFL_STATUS_DONE;
        uint32_t tail[2] = {esp_rom_crc32_le(0, (const uint8_t *)in, (uint32_t)n), (uint32_t)n};
        ok = ok && sink(tail, 8, o);
    }
    heap_caps_free(z);
    if (!ok) { heap_caps_free(o->b); o->b = NULL; }
    return ok;
}
static void part_close(void) {          /* 鍵を持って呼ぶ */
    if (R.wrote && R.n && R.spare && !D.b) {
        snprintf(D.name, sizeof(D.name), "log-raw@%s-%03d.csv", R.trip, R.part++);
        D.b = R.b;
        D.n = R.n;
        R.b = R.spare;
        R.spare = NULL;
    }
    R.n = 0;                            /* 前の 1 本をまだ置いているとき（ふつうは無い）は、捨てる */
    R.wrote = false;
}
#if HANA_BENCH
static const out_t *s_last;
void hana_collect_part_dump(void) {
    static const char B[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    size_t n = s_last ? s_last->n : 0;
    printf("@hana_part %u\n", (unsigned)n);
    for (size_t i = 0; i < n; i += 90) {
        char o[124];
        int k = 0;
        for (size_t j = i; j < i + 90 && j < n; j += 3) {
            const uint8_t *d = (const uint8_t *)s_last->b + j;
            uint32_t v = (uint32_t)d[0] << 16 | (j + 1 < n ? d[1] << 8 : 0) | (j + 2 < n ? d[2] : 0);
            o[k++] = B[v >> 18]; o[k++] = B[v >> 12 & 63]; o[k++] = j + 1 < n ? B[v >> 6 & 63] : '='; o[k++] = j + 2 < n ? B[v & 63] : '=';
        }
        o[k] = 0;
        printf("@p %s\n", o);
    }
    printf("@hana_part end\n");
    fflush(stdout);
}
#endif
static volatile bool s_hurry;                              /* 走行が終わる: 待っている 1 本を、圧縮できなくてもすぐ置く */
static void part_put(bool now) {        /* 見張りのタスクで、2 秒ごと。now: 待てない（電源を切る前） */
    static int tries;
    if (!D.b) return;
    out_t o = {0};
    int64_t t = ms();
    bool gz = squeeze(D.b, D.n, &o);
    if (!gz && !now && !s_hurry && ++tries < 30) return;                   /* いまは場所が無い: 30 秒は待ってみる（2 秒に 2 回）。だめなら、そのままの文字（4 倍の大きさ）で置く */
    if (!gz) hana_event("no memory to compress %s", D.name);
    tries = 0;
    char name[64];
    snprintf(name, sizeof(name), "%s%s", D.name, gz ? ".gz" : "");
    hana_store_put(name, gz ? o.b : D.b, gz ? o.n : D.n);      /* 練習中（偽の車）は、何も書かない */
#if HANA_BENCH                          /* 試験用: 最後の 1 本を USB から取り出す（>hana_part） */
    static out_t last;
    heap_caps_free(last.b);
    last = (out_t){.b = big(o.n), .n = o.n};
    if (last.b && gz) memcpy(last.b, o.b, o.n); else last.n = 0;
    s_last = &last;
#endif
    ESP_LOGI(TAG, "%s: %u -> %u bytes in %d ms", name, (unsigned)D.n, (unsigned)(gz ? o.n : D.n), (int)(ms() - t));
    heap_caps_free(o.b);
    lock();
    R.spare = D.b;
    D.b = NULL;
    unlock();
}
/* 新しい 1 本の頭: いま分かっている全部の値。鍵を持って呼ぶ */
static void part_begin(void) {
    R.from = ms();
    time_t at = time(NULL);
    R.wrote = false;
    struct tm tm;
    char when[32];
    localtime_r(&at, &tm);
    strftime(when, sizeof(when), "%Y-%m-%dT%H:%M:%S%z", &tm);
    R.n = (size_t)snprintf(R.b, PART_BYTES, "# hana-raw 1, start %s, trip %s, part %d. The first block (s 0.0) is every value known at the start; after that only changes. See CAR.md\n# gadget ", when, R.trip, R.part);
    hana_health(R.b + R.n, 500);
    R.n += strlen(R.b + R.n);
    R.b[R.n++] = '\n';
    R.n += hana_events(R.b + R.n, 4400);
    R.n += (size_t)sprintf(R.b + R.n, "s,ecu,request,hex\n");
    for (int i = 0; i < s_all->count; i++) {
        const hana_num_t *m = &s_all->num[i];
        if (m->state == HANA_NUM_LIVE && m->n && hana_all_doubt(s_all, m->ecu->tx)->state != HANA_LEFT_ALONE && R.n + m->n * 2u + 40 < PART_BYTES * 3 / 4) R.n += line(R.b + R.n, 0, m->ecu->tx, m->req, m->d, m->n);
    }
}
static void note(const char *ecu, const char *req, const uint8_t *d, int n) {     /* 鍵を持って呼ぶ */
    if (!R.b || !R.trip[0]) return;
    if (!R.n) part_begin();
    if (R.n + (size_t)n * 2 + 40 > PART_BYTES) return;                            /* いっぱい: 次の区切り（hana_collect_house）まで捨てる */
    R.n += line(R.b + R.n, (ms() - R.from) / 100, ecu, req, d, n);
    R.wrote = true;
}

static void put16(uint8_t *p, float x) { int v = (int)lroundf(x); v = v > 32767 ? 32767 : v < -32768 ? -32768 : v; p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)v; }
static volatile int s_still;            /* seconds without a stir */
static volatile int64_t s_still_ms = -60000;        /* right after the start nobody knows: as if it moved */
int hana_collect_still(void) { return s_still; }
int64_t hana_collect_still_ms(void) { return s_still_ms; }
/* 「GADGET motion」: 加速度 x・y・z（1/8192 g）、回転 x・y・z（1/64 度/秒）、揺れ（1/8192 g）。向きは画面の右・上・手前。
 * 止まっている間は、はじめの 20 秒だけ（回転センサーのずれを測るのに使う）。何時間もの駐車や充電では残さない */
void hana_collect_motion(bool driving) {
    static int64_t next, still;                                            /* still: since when it isn't being driven */
    int64_t t = ms();
    if (!s_all || t < next) return;
    next = t + 1000;
    float a[3], w[3], shake = 0, error;
    int n = hana_motion_mean(a, w, &shake);
    s_still = n >= 5 && shake < 0.010f ? s_still + 1 : 0;                  /* "under 10 mg for three seconds" was never true in 24,933 seconds above 5 km/h, and in 71 % of the time standing (26 December 2026, one car) */
    if (s_still >= 3) s_still_ms = t;
    if (driving) still = 0; else if (!still) still = t;
    if (!driving) { lock(); s_hill.gap.on = false; unlock(); }            /* the clock of the height stands still: nothing can be carried across */
    if (still && t - still > 20000) return;
    uint8_t b[14];
    for (int i = 0; i < 3 && n >= 5; i++) { put16(b + i * 2, a[i] * 8192); put16(b + 6 + i * 2, w[i] * 64); }
    put16(b + 12, shake * 8192);
    lock();
    if ((R.n || driving) && n >= 5) note("GADGET", "motion", b, 14);       /* 走っている間は、車が黙っていても（会話中など）、これが新しい 1 本を始める */
    if (driving && s_hill.on) {
        static int turn;
        if (s_still >= 3 && s_hill.v_age > 3) hana_hill_speed(&s_hill, 0);       /* nobody reads the speed, but nothing stirs: it stands, at a light in the middle of a talk */
        hana_hill_step(&s_hill, n >= 5 ? a : NULL, w);
        float h = hana_hill_height(&s_hill, &error);
        put16(s_road_now, hana_hill_slope(&s_hill) * 10000);
        put16(s_road_now + 2, h * 10);
        put16(s_road_now + 4, error * 10);
        s_road_ms = t;
        if (R.n && ++turn % 5 == 0) note("GADGET", "road", s_road_now, 6);
    }
    unlock();
}

static void put32(uint8_t *p, double x) { uint32_t v = (uint32_t)(int32_t)llround(x); for (int i = 0; i < 4; i++) p[i] = (uint8_t)(v >> (24 - i * 8)); }
static void put_u16(uint8_t *p, double x) { unsigned v = isnan(x) || x < 0 || x > 65534 ? 65535 : (unsigned)lround(x); p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)v; }
void hana_collect_place(const hana_fix_t *f) {
    static double lat, lon;                                      /* 最後に残した場所 */
    static int64_t kept, level;
    if (!s_all || !f->fix) return;
    int64_t t = ms();
    uint8_t b[16];
    put32(b, f->lat * 1e7);
    put32(b + 4, f->lon * 1e7);
    put_u16(b + 8, ((double)f->height + 1000) * 10);
    put_u16(b + 10, (double)f->kmh * 10);
    put_u16(b + 12, (double)f->heading * 10);
    b[14] = (uint8_t)(f->satellites < 255 ? f->satellites : 255);
    b[15] = isnan(f->hdop) || f->hdop > 25 ? 255 : (uint8_t)lroundf(f->hdop * 10);
    double north = (f->lat - lat) * 111200, east = (f->lon - lon) * 111200 * cos(f->lat * 0.0174533);
    bool far = north * north + east * east > 100;                /* 前に残した所から 10 m。止まっている間は、1 分に 1 つだけ */
    lock();
    memcpy(s_gps_now, b, sizeof(b));
    s_gps_ms = t;
    if ((R.n || s_moving) && t - kept > 950 && (far || t - kept > 60000)) { note("GADGET", "gps", b, sizeof(b)); kept = t; lat = f->lat; lon = f->lon; }
    /* 高さのずれを直す。GPS の高さは何分も続けて同じほうへずれるので、10 秒に 1 回、弱く効かせる */
    if (s_moving && !isnan(f->height) && f->satellites >= 6 && f->hdop < 3 && t - level > 10000) { level = t; hana_hill_level(&s_hill, f->height, 15); }
    unlock();
}

void hana_collect_trip(const char *id) {   /* 走行（充電）の始まりと、終わり（""） */
    if (!s_all) return;
    s_hurry = true;
    for (int i = 0; !id[0] && D.b && i < 60; i++) vTaskDelay(pdMS_TO_TICKS(100));      /* ここで区切ると、待っている 1 本に押し出されて消える */
    s_hurry = false;
    lock();
    if (strcmp(R.trip, id) != 0) {
        if (R.trip[0]) part_close();
        /* 前の走行の値を、新しい記録の頭に「始まりの値」として入れない。このあと読んだときに、読んだ時刻で入る */
        for (int i = 0; id[0] && i < s_all->count; i++) if (ms() - s_all->num[i].read_ms > 60000) s_all->num[i].n = 0, s_all->num[i].read_ms = 0;
        if (id[0]) { s_off_from = 0; memset(s_all->minutes, 0xff, sizeof(s_all->minutes)); hana_hill_start(&s_hill); s_road_ms = 0; }
        strlcpy(R.trip, id, sizeof(R.trip));
        R.part = 0;
        R.n = 0;
        R.wrote = false;
    }
    unlock();
}
static volatile bool s_save, s_close;   /* 番号の一覧を、待たずに保存する / いまの 1 本を、待たずに区切る */
void hana_collect_close(void) { s_close = true; }
float hana_collect_rate(void) { return s_all && ms() - s_rate_from < 30000 ? s_rate : 0; }
static void never_save(void);
static bool s_foreign;                  /* the list in the storage is that of another car than the one in memory */
void hana_collect_house(bool now) {
    if (!s_all) return;
    part_put(now);
    lock();
    if (!D.b) {                                                /* 前の 1 本がまだ置けていない間は、区切らずに書き足していく */
        if (R.n && (now || s_close || ms() - R.from > PART_MS || R.n > PART_BYTES * 9 / 10)) part_close();
        s_close = false;
    }
    unlock();
    part_put(now);
    if (s_all->never_new) never_save();
    static int64_t next;
    if (!s_all->dirty || s_all->hold || hana_rehearsal() || (!now && !s_save && ms() < next)) return;
    next = ms() + 20000;
    s_save = false;
    char *t = big(HANA_NUMS * HANA_SAVED), f[32];
    if (!t) return;
    lock();
    int n = hana_all_save(s_all, t, HANA_NUMS * HANA_SAVED);
    s_all->dirty = false;
    unlock();
    if (s_foreign) {                                           /* two cars take turns with the gadget: the list of the other one is kept, too */
        size_t k;
        hana_garage_numbers(f, false);
        char *old = hana_file_read(f, &k);
        hana_garage_numbers(f, true);
        if (old) hana_file_write(f, old, k);
        free(old);
        s_foreign = false;
    }
    hana_garage_numbers(f, false);
    hana_file_write(f, t, (size_t)n);
    ESP_LOGI(TAG, "%d values answer, %d listed", s_all->live, s_all->count);
    heap_caps_free(t);
}

/* ================ 読む ================ */

static hana_num_t *number_of(hana_all_t *a, hana_role_t r) { const hana_sig_t *s = hana_pack()->role[r]; return s ? hana_all_find(a, s->ecu, s->req) : NULL; }
/* The computers that are left alone until the car has slept. Also a restart of the gadget doesn't end that. But nobody sees a car sleep whose only computer is left alone, or while the gadget itself has no power: after
 * two hours they get another chance in any case, or such a car would never be read again */
enum { ALONE_S = 7200 };
static int64_t s_alone_ms;              /* since when. 0: none */
static void alone_save(void) {
    size_t n;
    const hana_ecu_t *E = hana_ecus(&n);
    char t[200] = "";
    if (hana_time_valid(time(NULL))) snprintf(t, sizeof(t), "%lld ", (long long)time(NULL));
    for (size_t i = 0; i < n; i++) if (s_all->doubt[i].state == HANA_LEFT_ALONE && strlen(t) + 10 < sizeof(t)) { strlcat(t, E[i].tx, sizeof(t)); strlcat(t, " ", sizeof(t)); }
    nvs_handle_t h;
    if (hana_rehearsal() || nvs_open(HANA_NVS, NVS_READWRITE, &h) != ESP_OK) return;
    nvs_set_str(h, "alone", t);
    nvs_commit(h);
    nvs_close(h);
}
static void alone_load(hana_all_t *a) {
    char t[200] = "", *save = NULL;
    size_t n = sizeof(t);
    nvs_handle_t h;
    if (nvs_open(HANA_NVS, NVS_READONLY, &h) != ESP_OK) return;
    if (nvs_get_str(h, "alone", t, &n) != ESP_OK) t[0] = 0;
    nvs_close(h);
    long long at = strtoll(t, NULL, 10);                /* longer than any address: 0.6.0 didn't write it */
    if (hana_time_valid(at) && hana_time_valid(time(NULL)) && llabs(time(NULL) - at) > ALONE_S) return;
    for (char *w = strtok_r(t, " ", &save); w; w = strtok_r(NULL, " ", &save)) { hana_doubt_t *d = hana_all_doubt(a, w); if (d) { d->state = HANA_LEFT_ALONE; s_alone_ms = ms(); } }
}
/* What is never asked again belongs to the gadget, not to a list of one car file: another file for the same car must not try it once more */
static void never_save(void) {
    char t[HANA_NEVERS * 19 + 1] = "";
    nvs_handle_t h;
    lock();                                             /* until it is written: two tasks come here, and an older list must not be the last one */
    for (int i = 0; i < HANA_NEVERS; i++) if (s_all->never[i].why) { size_t n = strlen(t); snprintf(t + n, sizeof(t) - n, "%s:%s%c ", s_all->never[i].tx, s_all->never[i].req, s_all->never[i].why); }
    s_all->never_new = false;
    if (!hana_rehearsal() && nvs_open(HANA_NVS, NVS_READWRITE, &h) == ESP_OK) {
        nvs_set_str(h, "never", t);
        nvs_commit(h);
        nvs_close(h);
    }
    unlock();
}
static void never_load(hana_all_t *a) {
    char t[HANA_NEVERS * 19 + 1] = "", *save = NULL, tx[9], req[8], why;
    size_t n = sizeof(t);
    nvs_handle_t h;
    if (nvs_open(HANA_NVS, NVS_READONLY, &h) != ESP_OK) return;
    if (nvs_get_str(h, "never", t, &n) != ESP_OK) t[0] = 0;
    nvs_close(h);
    for (char *w = strtok_r(t, " ", &save); w; w = strtok_r(NULL, " ", &save)) if (sscanf(w, "%8[0-9A-F]:%7[0-9A-F]%c", tx, req, &why) == 3 && strchr("!?#", why)) hana_all_never(a, tx, req, why);
    a->never_new = false;
}
void hana_collect_start(void) {
    s_lock = xSemaphoreCreateMutex();
    hana_all_t *a = big(sizeof(*a));
    hana_num_t *num = big(sizeof(*num) * HANA_NUMS);
    R.b = big(PART_BYTES);
    R.spare = big(PART_BYTES);
    if (!s_lock || !a || !num) { ESP_LOGE(TAG, "no memory"); return; }
    hana_all_begin(a, num);
    size_t n;
    char f[32];
    hana_garage_numbers(f, false);
    char *t = hana_file_read(f, &n);
    never_load(a);
    if (t) hana_all_load(a, t);
    free(t);
    alone_load(a);
    s_switch = number_of(a, ROLE_ON);
    const hana_sig_t *mains = hana_sig("mainsVolts");
    s_mains = mains ? hana_all_find(a, mains->ecu, mains->req) : NULL;
    for (int i = 0; i < ROADS; i++) s_road[i] = number_of(a, ROAD[i].role);
    /* it helps only if charge, capacity, volts and amps come in one answer, and the charge in fine steps */
    const hana_sig_t *soc = hana_pack()->role[ROLE_SOC];
    s_battery = soc && fabs(soc->mul) <= 0.001 ? number_of(a, ROLE_SOC) : NULL;
    if (s_battery && (number_of(a, ROLE_AHR) != s_battery || number_of(a, ROLE_VOLTS) != s_battery || number_of(a, ROLE_AMPS) != s_battery)) s_battery = NULL;
    s_load[0] = number_of(a, ROLE_AUX);
    s_load[1] = number_of(a, ROLE_AC);
    s_all = a;
    ESP_LOGI(TAG, "%d values known, %d answered before", a->count, a->live);
}
void hana_collect_forget(void) { if (s_all) { char f[32]; hana_garage_numbers(f, false); lock(); hana_all_forget(s_all); unlock(); hana_file_remove(f); } }
/* この車が答えると分かっている番号を、PC から教える（>hana_learn=797:221101=1,…。tools/learn.py。空なら、教え終わり: すぐ保存する）。P で止まって 1 つずつ確かめる手間を省く */
void hana_collect_learn(char *list) {
    if (!s_all) return;
    if (!hana_pack()->proven) { printf("@hana_learn 0 other car\n"); fflush(stdout); return; }      /* only for the one car whose list is known to be right. Any other has to be asked */
    for (char *c = list; *c; c++) if (*c == ',') *c = '\n';
    lock();
    hana_all_load(s_all, list);
    s_all->dirty = true;
    int live = s_all->live;
    unlock();
    s_save = !list[0];
    printf("@hana_learn %d%s\n", live, hana_rehearsal() ? " practice" : "");       /* 練習中は、保存しない */
    fflush(stdout);
}
bool hana_collect_proven(const char *ecu, const char *req) {
    if (!s_all) return false;
    lock();
    const hana_num_t *m = hana_all_find(s_all, ecu, req);
    bool ok = m && hana_all_proven(s_all, m);
    unlock();
    return ok;
}
bool hana_collect_unsure(void) {
    if (!s_all || s_all->same) return false;
    lock();
    bool yes = hana_all_unsure(s_all);
    unlock();
    return yes;
}
const char *hana_collect_unlisted(const char *ecu, const char *req) {
    if (!s_all) return NULL;
    lock();
    const hana_num_t *m = hana_all_find(s_all, ecu, req);
    bool none = m && m->state == HANA_NUM_NONE, listed = m && !m->wait, never = m && m->never;
    unlock();
    return never ? "this gadget never asks for this number again: after it the computer was silent or busy until the car had slept, or it holds a chassis number" : none ? "this car has refused this request" : listed ? NULL : "neither the car file nor a list of the car's computers names this request, and programs can't try numbers. hanadata.py raw lists what can be asked";
}
bool hana_collect_foreign(void) { return s_foreign; }
bool hana_collect_known(void) { return s_all && s_all->live > 0; }
uint32_t hana_collect_face(char *names, size_t cap, int *values) {
    static const char *const FIRST[] = {"speed", "rpm", "coolantTemp", "oilTemp", "fuelLevel", "soc", "outside", "intakeTemp", "fuelRate", "odo"};
    uint32_t face = 0;
    int said = 0;
    *values = 0;
    names[0] = 0;
    if (!s_all) return 0;
    bool ja = hana_taste().ja;
    lock();
    bool all = s_all->same && s_all->live > 0;
    for (int i = 0; i < s_all->count && all; i++) all = s_all->num[i].state != HANA_NUM_NEW || s_all->num[i].wait;      /* also what can't be asked just now, because its computer is left alone for a minute (hana_all_new leaves that out) */
    for (int i = 0; i < s_all->count && all; i++) {
        const hana_num_t *m = &s_all->num[i];
        if (!m->map || m->state != HANA_NUM_LIVE || !m->sign || m->sign == HANA_VARIES) continue;
        face = esp_rom_crc32_le(face, (const uint8_t *)m->ecu->tx, strlen(m->ecu->tx));
        face = esp_rom_crc32_le(face, (const uint8_t *)m->req, strlen(m->req));
        face = esp_rom_crc32_le(face, (const uint8_t *)&m->sign, sizeof(m->sign));
    }
    for (int i = 0; i < HANA_SIGNAL_COUNT && face; i++) {                 /* the gadget's own values are among them, in the order of their names. No computer has those */
        const hana_num_t *m = hana_all_find(s_all, HANA_SIGNALS[i].ecu, HANA_SIGNALS[i].req);
        *values += m && m->state == HANA_NUM_LIVE;
    }
    for (size_t i = 0; i < sizeof(FIRST) / sizeof(FIRST[0]) && face && said < 6; i++) {
        const hana_sig_t *s = hana_sig(FIRST[i]);
        const hana_num_t *m = s ? hana_all_find(s_all, s->ecu, s->req) : NULL;
        if (!m || m->state != HANA_NUM_LIVE) continue;
        const char *w = ja && s->ja[0] ? s->ja : s->about;
        size_t at = strlen(names), n = strcspn(w, "(;:,"), wide = ja && strstr(w, "（") ? (size_t)(strstr(w, "（") - w) : n;
        if (wide < n) n = wide;
        snprintf(names + at, cap - at, "%s%.*s", said++ ? ja ? "、" : ", " : "", (int)n, w);
    }
    unlock();
    return face;
}
bool hana_collect_ours(const hana_req_t *q, const uint8_t *d, int n) {
    if (!s_all) return false;
    lock();
    bool yes = hana_all_ours(s_all, q->tx, q->req, d, n);
    unlock();
    return yes;
}
bool hana_collect_home(hana_home_t *h) {
    const hana_num_t *best = NULL;
    memset(h, 0, sizeof(*h));
    if (!s_all || hana_pack()->kbit == 250) return false;                         /* it couldn't be asked at the speed of another car's bus */
    lock();
    for (int i = 0; i < s_all->count && s_all->same; i++) {
        const hana_num_t *m = &s_all->num[i];
        if (m->state != HANA_NUM_LIVE || !m->ecu->every || !m->n || m->n > 64 || m->never || (m->map ? m->sign == HANA_VARIES : hana_raw_standard(m->ecu, m->req))) continue;      /* the revs have two bytes in every car */
        bool law = strcmp(m->req, "0100") == 0;
        if (!best || law || (m->map && !best->map)) best = m;
        if (law) break;
    }
    if (best) {
        snprintf(h->tx, sizeof(h->tx), "%s", best->ecu->tx);
        snprintf(h->rx, sizeof(h->rx), "%s", best->ecu->rx);
        snprintf(h->req, sizeof(h->req), "%s", best->req);
        h->n = (uint8_t)best->n;
        if (best->map) h->sum = esp_rom_crc32_le(0, best->d, best->n) | 1;
    }
    unlock();
    return best != NULL;
}
int hana_collect_is(const hana_home_t *h) {
    int is = -1;
    if (!s_all) return is;
    lock();
    const hana_num_t *m = s_all->same ? hana_all_find(s_all, h->tx, h->req) : NULL;
    if (m && m->state == HANA_NUM_LIVE && m->n) is = m->n == h->n && (!h->sum || h->sum == (esp_rom_crc32_le(0, m->d, m->n) | 1));
    unlock();
    return is;
}
bool hana_collect_new(void) {
    if (!s_all) return false;
    lock();
    bool yes = hana_all_new(s_all, true) > 0;
    unlock();
    return yes;
}

int hana_collect_speed(int given) {
    if (!s_all) return 0;
    lock();
    if (given && s_all->speed != given) { s_all->speed = (uint8_t)given; s_all->dirty = true; }
    given = s_all->speed;
    unlock();
    return given;
}

/* ---- a computer that behaves oddly (hana_raw.h) ---- */

static int64_t s_check_ms[HANA_ECUS];  /* when a computer was left alone: try_again() a minute later */
static bool s_quiet;                    /* the question before this one wasn't answered either: perhaps the whole car has fallen asleep. One control question is enough then */
static void never_again(const char *tx, const char *req, char why) {
    const hana_ecu_t *e = hana_ecu(tx);
    hana_event("never again: %.12s %s %s %s", e ? e->name : "", tx, req, why == '#' ? "holds a chassis number" : "made its computer go wrong");
    never_save();
}
/* A computer has gone wrong, and the car is awake: which question was it? */
static void blame(const char *tx) {
    char req[8] = "";
    lock();
    int i = hana_all_blame(s_all, tx);
    if (i >= 0) memcpy(req, s_all->never[i].req, sizeof(req));
    unlock();
    if (req[0]) never_again(tx, req, '!');              /* a mere suspect is saved by hana_collect_house() */
}
static void left_alone(const char *tx, int why) {       /* tell: in the record, and in hana.car */
    const hana_ecu_t *e = hana_ecu(tx);
    hana_event("%.12s %s is left alone until the car has slept", e ? e->name : tx, why == HANA_SAID_BUSY ? "keeps saying busy and" : "has gone silent and");
    s_alone_ms = ms();
    alone_save();
    size_t n;
    if (e) s_check_ms[e - hana_ecus(&n)] = ms();
}
/* A minute later it is asked for something it has answered before. If it does: it had lost its power for a moment (the car being switched off, the engine started, a weak 12 V battery), and no question is to blame. If the car
 * falls asleep in that minute, nobody is to blame either. If it hasn't answered anything yet since this list was taken up (the gadget has just come into this car), one of the numbers it is known to answer will do */
static int try_again(hana_elm_t *e) {
    size_t n;
    const hana_ecu_t *E = hana_ecus(&n);
    for (size_t i = 0; i < n; i++) {
        if (!s_check_ms[i] || ms() - s_check_ms[i] < 60000) continue;
        s_check_ms[i] = 0;
        lock();
        hana_doubt_t *d = &s_all->doubt[i];
        const hana_num_t *m = d->state == HANA_LEFT_ALONE ? hana_all_witness(s_all, E[i].tx, s_all->story[i].bad) : NULL;
        for (int k = 0; k < s_all->count && !m && d->state == HANA_LEFT_ALONE && s_all->strange && s_all->same; k++) {
            const hana_num_t *x = &s_all->num[k];
            if (x->ecu == &E[i] && x->state == HANA_NUM_LIVE && !x->map && hana_ecu_free(x->ecu) && strcmp(x->req, s_all->story[i].bad) != 0) m = x;
        }
        static char req[8];
        if (m) { snprintf(req, sizeof(req), "%s", m->req); d->state = HANA_TRUSTED; }
        bool alone = d->state == HANA_LEFT_ALONE;
        unlock();
        hana_elm_result_t r = HANA_ELM_SILENT;
        if (m) {
            const hana_req_t q = {E[i].tx, E[i].rx, req};
            e->asking = true;
            r = hana_elm_ask(e, &q);
            e->asking = false;
        }
        hana_said_t now = r == HANA_ELM_OK ? hana_said(hana_elm_refusal(e, E[i].rx), false) : HANA_SAID_SILENT;
        if (m && (now == HANA_SAID_ANSWER || now == HANA_SAID_NO)) {
            lock(); hana_all_heard(s_all, E[i].tx, req, now); unlock();
            hana_event("%.12s answers again", E[i].name);
            alone_save();
        } else if (m || alone) {
            lock(); d->state = HANA_LEFT_ALONE; unlock();
            if (r == HANA_ELM_LOST || r == HANA_ELM_KEPT) s_check_ms[i] = ms(); else blame(E[i].tx);      /* it couldn't be asked: a minute later */
        }
        return r == HANA_ELM_LOST || r == HANA_ELM_UNSUPPORTED ? -1 : 1;
    }
    return 0;
}
/* an answer that holds a chassis number has been thrown away */
static void chassis_number(const hana_req_t *q) {
    lock();
    hana_all_never(s_all, q->tx, q->req, '#');
    unlock();
    never_again(q->tx, q->req, '#');
}
/* The car has shown that it isn't the one of the list. Perhaps it is the one from before that: two cars of a family take turns. If it isn't that one, either, everything begins anew. What lies in the storage stays there until
 * this car has shown itself or has answered something while parked, for the day the gadget goes back */
static enum { TRY_NONE, TRY_FIRST, TRY_SECOND } s_try;      /* which list is being tried */
static char *list_of(bool before) { char f[32]; hana_garage_numbers(f, before); return hana_file_read(f, NULL); }
static void try_list(const char *list, int which) {    /* 鍵を持って呼ぶ */
    hana_all_forget(s_all);
    s_try = list ? which : TRY_NONE;
    if (list) { hana_all_load(s_all, list); hana_all_meet(s_all); s_all->strict = true; }
    s_all->hold = list || !hana_pack()->standard;
}
static void another_car(const char *before) {           /* 鍵を持って呼ぶ */
    try_list(before, TRY_SECOND);
    s_foreign = true;
    s_off_from = 0;
    hana_make_known(false);
}
static int64_t s_word_ms;               /* something in the car has answered. 0: not since the gadget was started */
bool hana_collect_bus_open(void) { return hana_pack()->kbit == 250 && (!s_word_ms || ms() - s_word_ms > 600000); }
static void deaf(void *ctx) { (void)ctx; s_word_ms = 0; }
/* When a question may go out, whoever wants it: a page, Muse, the background round, the control question. Nobody can forget to look first: hana_elm.c does that, for whatever is HANA_MAY_PARKED here */
static hana_may_t may(void *ctx, const hana_req_t *q, hana_ask_t how) {
    (void)ctx;
    const hana_ecu_t *e = hana_ecu(q->tx);
    const bool open = hana_collect_bus_open();
    if (!e || !s_all) return hana_standard_speed(q) && !open ? HANA_MAY : HANA_MAY_NOT;      /* the one question that needs no line in a car file */
    if (e->rule == HANA_ECU_NEVER) return HANA_MAY_NOT;
    lock();
    const hana_doubt_t *d = hana_all_doubt(s_all, q->tx);
    const hana_num_t *m = hana_all_find(s_all, q->tx, q->req);
    bool ok = (d->state == HANA_TRUSTED || (d->state == HANA_DOUBTED && how == HANA_ASK_BEAT) || (d->state == HANA_ABSENT && hana_standard_speed(q))) && !(m && m->never), proven = m && hana_all_proven(s_all, m);      /* does this car have an official speed? Nobody knows before it has really been asked */
    if (how != HANA_ASK_OTHER && s_all->strange) ok = ok && (proven || (m && hana_raw_standard(e, q->req) && (m->state == HANA_NUM_LIVE || (m->state == HANA_NUM_NEW && strcmp(q->req, "0100") == 0))));      /* the recorder's own round: only what this car has answered, the standard ones it had answered before, or the first of these */
    /* By this answer the car is to show that it is the same as last time. In another one nobody knows who is there, unless the address is harmless in every make: so not while anything moves */
    if (m && m->face && !s_all->same && s_all->strange && !e->every && !hana_raw_standard(e, q->req) && s_still < 3) ok = false;
    unlock();
    return !ok ? HANA_MAY_NOT : open ? HANA_MAY_PARKED : hana_ecu_free(e) && (proven || hana_raw_usual(e, q->req)) ? HANA_MAY : how == HANA_ASK_OTHER ? HANA_MAY_PARKED : HANA_MAY_NOT;
}
static void said(void *ctx, hana_elm_t *e, const hana_req_t *q, hana_said_t what) {
    (void)ctx;
    if (what != HANA_SAID_SILENT) s_word_ms = ms();
    if (!s_all) return;
    bool both = what == HANA_SAID_SILENT && s_quiet, gone = false;
    s_quiet = what == HANA_SAID_SILENT;
    hana_req_t control = {0};
    static char req[8];                                 /* only the reading task gets here */
    lock();
    hana_doubt_t *d = hana_all_doubt(s_all, q->tx);
    hana_all_heard(s_all, q->tx, q->req, what);
    if (d && hana_doubt_heard(d, what, false)) {
        const hana_num_t *m = hana_all_witness(s_all, q->tx, q->req);
        if (!m) gone = s_all->strange && hana_doubt_no_witness(d, hana_all_there(s_all, q->tx));
        else if (both) d->state = HANA_DOUBTED;
        else { snprintf(req, sizeof(req), "%s", m->req); control = (hana_req_t){m->ecu->tx, m->ecu->rx, req}; }
    }
    /* nobody is there, although others in this car answer: what hasn't been tried yet counts as refused, until Muse says "learn again". Otherwise the driver is asked every day whether the car is parked */
    if (d && d->state == HANA_ABSENT && s_all->awake) for (int i = 0; i < s_all->count; i++) if (s_all->num[i].ecu == hana_ecu(q->tx) && s_all->num[i].state == HANA_NUM_NEW) s_all->num[i].state = HANA_NUM_NONE, s_all->dirty = true;
    unlock();
    if (gone) left_alone(q->tx, what);
    if (!control.tx) return;
    hana_elm_result_t r = hana_elm_ask(e, &control);
    if (r != HANA_ELM_OK && r != HANA_ELM_SILENT) return;
    hana_said_t now = hana_said(r == HANA_ELM_OK ? hana_elm_refusal(e, control.rx) : 0, r == HANA_ELM_SILENT);
    lock();
    hana_doubt_heard(d, now, true);
    if (now == HANA_SAID_ANSWER || now == HANA_SAID_NO) hana_all_heard(s_all, q->tx, control.req, now);      /* a passing mood */
    gone = d->state == HANA_LEFT_ALONE;
    unlock();
    s_quiet = now == HANA_SAID_SILENT;
    ESP_LOGW(TAG, "%s %s: %s; then %s: %s", q->tx, q->req, what == HANA_SAID_BUSY ? "busy" : "silent", control.req, now == HANA_SAID_BUSY ? "busy, too" : now == HANA_SAID_SILENT ? "silent, too" : "fine");
    if (gone) left_alone(q->tx, now);
}
static void beat(void *ctx, bool awake) {
    (void)ctx;
    if (!s_all) return;
    size_t n;
    const hana_ecu_t *E = hana_ecus(&n);
    uint8_t was[HANA_ECUS];
    lock();
    for (size_t i = 0; i < n; i++) was[i] = s_all->doubt[i].state;
    int gone = hana_doubt_car(s_all->doubt, (int)n, awake);
    if (!awake) hana_all_asleep(s_all);
    unlock();
    s_quiet = !awake;
    for (size_t i = 0; gone && i < n; i++) if (was[i] == HANA_DOUBTED) left_alone(E[i].tx, HANA_SAID_SILENT);
}
/* the question that tells whether a car is awake, when nothing of the recorder's own round can be asked yet */
static bool spare(void *ctx, hana_req_t *q) {
    (void)ctx;
    if (!s_all || !s_all->strange) return false;
    const hana_num_t *best = NULL;
    lock();
    for (int i = 0; i < s_all->count; i++) {
        const hana_num_t *m = &s_all->num[i];
        if (!hana_ecu_free(m->ecu) || hana_all_doubt(s_all, m->ecu->tx)->state >= HANA_LEFT_ALONE) continue;
        bool first = strcmp(m->req, "0100") == 0 && hana_raw_standard(m->ecu, m->req) && m->state != HANA_NUM_NONE;      /* what every such car answers */
        if (!hana_all_proven(s_all, m) && !first) continue;
        if (!best || (m->state == HANA_NUM_LIVE && (best->state != HANA_NUM_LIVE || best->map > m->map || (best->map == m->map && m->read_ms > best->read_ms)))) best = m;
    }
    if (best) *q = (hana_req_t){best->ecu->tx, best->ecu->rx, best->req};
    unlock();
    return best != NULL;
}
void hana_collect_watch(hana_elm_t *e) {
    e->answer = hana_collect_answer;
    e->may = may;
    e->said = said;
    e->beat = beat;
    e->spare = spare;
    e->deaf = deaf;
    e->strange = s_all && s_all->strange;
    e->kbit = hana_pack()->kbit;
    if (!s_all) return;
    char *t = s_foreign && s_all->hold ? list_of(false) : NULL;      /* in the other car nothing has been learnt: perhaps this is the first one again */
    lock();
    if (t) try_list(t, TRY_FIRST); else hana_all_meet(s_all);
    if (!t && s_try) s_all->strict = true;                           /* the link was lost in the middle of it */
    unlock();
    free(t);
}
void hana_collect_slept(void) {
    if (!s_all) return;
    bool any = false;
    lock();
    for (int i = 0; i < HANA_ECUS; i++) any = any || s_all->doubt[i].state == HANA_LEFT_ALONE;
    hana_all_slept(s_all);
    memset(s_check_ms, 0, sizeof(s_check_ms));
    s_alone_ms = 0;
    unlock();
    if (any) alone_save();
}

/* 答えを入れる。鍵を持って呼ぶ */
static void take(hana_num_t *m, hana_got_t how, const uint8_t *d, int n) {
    bool moved = hana_all_got(s_all, m, how, d, n, ms()), road = false;
    for (int i = 0; i < ROADS && s_moving && how == HANA_GOT; i++) road = road || m == s_road[i];
    if (moved || road) note(m->ecu->tx, m->req, d, n);
    if (how != HANA_GOT) return;
    const hana_pack_t *p = hana_pack();
    double x;
    for (int i = 0; i < ROADS; i++) {
        if (m != s_road[i] || !hana_sig_decode(p->role[ROAD[i].role], d, n, &x, 1) || isnan(x)) continue;
        if (i == ROAD_SPEED) { s_moving = x > 0; hana_hill_speed(&s_hill, (float)x); }
        else if (i == ROAD_RPM && p->rpm_kmh > 0) hana_hill_speed(&s_hill, (float)x / (float)p->rpm_kmh);      /* 後退は、こちらだけに出る */
        else if (i == ROAD_TORQUE) hana_hill_torque(&s_hill, (float)x);
        else if (i == ROAD_BRAKE) hana_hill_brake(&s_hill, (float)x);
    }
    if (m == s_battery) {
        static const hana_role_t B[] = {ROLE_SOC, ROLE_AHR, ROLE_VOLTS, ROLE_AMPS};
        double b[4];
        int k = 0;
        while (k < 4 && hana_sig_decode(p->role[B[k]], d, n, &b[k], 1) && !isnan(b[k])) k++;
        if (k == 4) hana_hill_battery(&s_hill, (float)(b[0] * b[1] / 100), (float)b[2], (float)b[3]);
    }
    for (int i = 0; i < 2; i++) {
        static float load[2];
        if (m != s_load[i] || !hana_sig_decode(p->role[i ? ROLE_AC : ROLE_AUX], d, n, &x, 1) || isnan(x)) continue;
        load[i] = (float)x * 1000;
        hana_hill_load(&s_hill, load[0] + load[1]);
    }
    if (m == s_switch && hana_sig_decode(p->role[ROLE_ON], d, n, &x, 1) && !isnan(x)) s_off_from = x > 0 ? 0 : s_off_from ? s_off_from : ms();
}
/* スイッチが切れて、しばらくたったか。最後に見たのが古ければ、分からない（0） */
int hana_collect_off_ms(void) {
    if (!s_all || !s_switch) return 0;
    lock();
    int64_t off = s_off_from && ms() - s_switch->read_ms < 15000 ? ms() - s_off_from : 0;
    unlock();
    return (int)off;
}
bool hana_collect_switch(void) {                    /* can the car's switch be read? */
    if (!s_all || !s_switch) return false;
    lock();
    bool yes = s_switch->state == HANA_NUM_LIVE && hana_all_doubt(s_all, s_switch->ecu->tx)->state != HANA_LEFT_ALONE;
    unlock();
    return yes;
}
/* ふだんの読み取りと、プログラムの car.read・car.watch の答え */
void hana_collect_answer(void *ctx, const hana_req_t *q, const uint8_t *d, int n) {
    (void)ctx;
    if (s_all && n == HANA_PRIVATE) chassis_number(q);
    if (!s_all || n < 0) return;
    lock();
    hana_num_t *m = hana_all_find(s_all, q->tx, q->req);
    if (!m) m = hana_all_add(s_all, hana_ecu(q->tx), q->req);
    if (m) {
        uint32_t reads = s_all->reads;
        const hana_ecu_t *last = s_all->last;
        take(m, HANA_GOT, d, n);
        s_all->reads = reads + 1;
        s_all->last = last ? hana_ecu(q->tx) : NULL;
    }
    s_nothing = 0;
    unlock();
}
bool hana_collect_hurry(bool parked) {
    if (!s_all || s_nothing >= 4) return false;
    lock();
    bool yes = s_all->full_ms || (parked && hana_all_learning(s_all));      /* 全部の読み直しを待っている（before・after）か、覚えている最中 */
    unlock();
    return yes;
}
/* 1 つ聞いて、結果を入れる。1: 聞いた / 0: 今は聞けない（メモリが無い）/ -1: 切れた / 2: the car doesn't stand, so it wasn't asked */
static int ask_number(hana_elm_t *e, hana_num_t *m) {
    uint8_t *d = big(1200);
    if (!d) return 0;
    lock();
    s_now = (hana_req_t){m->ecu->tx, m->ecu->rx, m->req};
    unlock();
    hana_elm_result_t r = hana_elm_ask(e, &s_now);
    if (r != HANA_ELM_OK && r != HANA_ELM_SILENT && r != HANA_ELM_KEPT) {
        char b[90];
        size_t k = 0;
        for (const char *p = e->buf; *p && k < sizeof(b) - 1; p++) b[k++] = *p == '\n' ? '|' : *p;
        b[k] = 0;
        ESP_LOGW(TAG, "%s %s: result %d, count %d, narrow %d, to %X flow %X, answer \"%s\"", s_now.tx, s_now.req, r, e->count, e->narrow, (unsigned)e->target, (unsigned)e->flow, b);
    }
    int n = r == HANA_ELM_OK ? hana_payload(s_now.req, s_now.rx, e->buf, d, 1200) : -1, why = r == HANA_ELM_OK && n < 0 ? hana_elm_refusal(e, s_now.rx) : 0;
    if (n == HANA_PRIVATE) { heap_caps_free(d); chassis_number(&s_now); return 1; }
    hana_got_t how = n >= 0 ? HANA_GOT : r == HANA_ELM_KEPT || why == 0x21 || why == 0x22 || why == 0x23 || why == 0x78 ? HANA_BUSY : why ? HANA_REFUSED : r == HANA_ELM_SILENT ? HANA_SILENT : HANA_NOTHING;
    lock();
    take(m, how, d, n);
    if (r == HANA_ELM_KEPT && hana_ecu_free(m->ecu)) m->due_ms = ms() + 3000;      /* not busy: as soon as it stands again */
    s_nothing = r == HANA_ELM_SILENT ? s_nothing + 1 : 0;
    if (ms() - s_rate_from > 10000) { s_rate = (float)(s_all->reads - s_rate_reads) * 1000 / (float)(ms() - s_rate_from); s_rate_from = ms(); s_rate_reads = s_all->reads; }
    unlock();
    heap_caps_free(d);
    return r == HANA_ELM_LOST || r == HANA_ELM_UNSUPPORTED ? -1 : r == HANA_ELM_KEPT ? 2 : 1;
}
int hana_collect_one(hana_elm_t *e, bool parked, bool charging, int *wait) {
    static int64_t away_until, tried;                /* P ではなかったので、しばらく P のときだけの番号に手を出さない / another car: a new number was tried */
    *wait = -1;
    if (!s_all || s_nothing >= 4) return 0;          /* 車が答えなくなった: 確かめるのは、ふだんの読み取りに任せる */
    if (s_alone_ms && ms() - s_alone_ms > ALONE_S * 1000LL) hana_collect_slept();
    int again = try_again(e);
    if (again) return again;
    lock();
    int64_t t = ms();
    hana_num_t *m;
    bool slowly = s_all->strange && t - tried < LEARN_MS;                      /* another car is asked new things at a walking pace: four a second */
    if (s_off_from && s_switch && !charging) {       /* 車のスイッチが切れている: 眠るのを邪魔しない。入ったかどうかだけを、5 秒ごとに見る */
        bool odd = hana_all_doubt(s_all, s_switch->ecu->tx)->state != HANA_TRUSTED;
        m = t - s_switch->read_ms >= 5000 && !odd ? s_switch : NULL;
        if (!m) *wait = odd ? 5000 : (int)(s_switch->read_ms + 5000 - t);
    } else {
        if (parked && s_switch) hana_all_want(s_switch, 5000, t);
        if (charging && s_mains) hana_all_want(s_mains, 30000, t);
        for (int i = 0; i < ROADS && s_moving; i++) if (s_road[i] && ROAD[i].every_ms) hana_all_want(s_road[i], ROAD[i].every_ms, t);
        m = hana_all_due(s_all, t, parked && t >= away_until && !slowly, wait);
        if (s_all->other && hana_pack()->proven && hana_odo_goes_on()) {      /* the odometer stands where it stood: the same car, and a workshop has given two of its computers new programs */
            for (int i = 0; i < s_all->count; i++) if (s_all->num[i].face) s_all->num[i].sign = HANA_VARIES;      /* they are signed afresh below: the next connection takes others, or these with their new answers */
            s_all->other = false;
            s_all->same = s_all->dirty = true;
            unlock();
            hana_event("some computers of this car answer in a new way: a workshop?");
            return 1;
        }
        if (s_all->other) {
            bool second = s_try == TRY_SECOND, first = s_try == TRY_NONE;
            unlock();
            char *t = second ? NULL : list_of(true);
            lock();
            another_car(t);
            unlock();
            free(t);
            if (first) hana_event("another car: its computers don't answer like the one of this list");
            return 1;
        }
        if (s_try && s_all->same) {
            if (s_try == TRY_FIRST) s_foreign = false; else s_all->dirty = true;      /* the second list changes places with the first when it is saved */
            s_try = TRY_NONE;
            s_all->hold = false;
            hana_garage_make_back();
            unlock();
            hana_event("it is the car that had the gadget before");
            return 1;
        }
        if (!m && parked && slowly && (*wait < 0 || *wait > tried + LEARN_MS - t)) *wait = (int)(tried + LEARN_MS - t);
    }
    unlock();
    if (!m) return 0;
    if (e->io.yield) e->io.yield(e->io.ctx);         /* 会話中は、最長 90 秒待つことがある。制動・操舵・変速と、初めての番号は、このあと hana_elm.c が、送る直前に車に聞いて確かめる */
    if (!hana_all_proven(s_all, m) && !hana_raw_standard(m->ecu, m->req)) tried = ms();
    int k = ask_number(e, m);
    if (k == 2) { away_until = ms() + 3000; return 1; }
    if (k < 1) return k;
    /* 左右の前輪の速さは、左・右・左と続けて読む。速さの差から曲がり方が分かり、回転センサーのずれ（毎秒 0.1 度でも、10 分で 60 度になる）を直せる */
    if (m == s_road[ROAD_LEFT] && s_moving && m->state == HANA_NUM_LIVE && s_road[ROAD_RIGHT] && s_road[ROAD_RIGHT]->state == HANA_NUM_LIVE)
        for (int i = 0; i < 2; i++) if (ask_number(e, s_road[i ? ROAD_LEFT : ROAD_RIGHT]) < 0) return -1;
    return 1;
}
void hana_collect_awake(void) { s_nothing = 0; }

/* ================ 名前で読む ================ */

/* What it said last isn't true any more: its computer is left alone, or didn't answer this the last three times. It isn't given for a new value */
static bool stale(const hana_num_t *m) { return ms() - m->read_ms > 20000 && (m->misses >= 3 || hana_all_doubt(s_all, m->ecu->tx)->state == HANA_LEFT_ALONE); }
/* 数（1 つなら 1）。0: まだ読めていない / -1: 知らない名前（*why に似た名前） */
int hana_collect_signal(const char *name, int every_ms, double max_age_s, double *out, int cap, const char **why) {
    const hana_sig_t *s = hana_sig(name);
    out[0] = NAN;
    if (!s) {                                        /* a name of another built-in file that this car doesn't have: empty, no error, so that screens can travel */
        int other = hana_pack_elsewhere(name);
        *why = hana_sig_unknown(name);
        return other == 2 ? -2 : other ? 0 : -1;
    }
    if (!s_all) return s->count > 1 ? -2 : 0;
    lock();
    if (s->ecu[0] == 'G') {                          /* 本体が計算した値 */
        for (int i = 0; i < 4 && every_ms > 0 && s->req[0] == 'r'; i++) if (s_road[i]) hana_all_want(s_road[i], 1000, ms());      /* 見ている間は、もとになる値を細かく */
        size_t n;
        int64_t at;
        const uint8_t *d = own_value(s, &n, &at);
        int k = at && (max_age_s <= 0 || ms() - at < max_age_s * 1000) ? hana_sig_decode(s, d, n, out, cap) : 0;
        unlock();
        return k;
    }
    hana_num_t *m = hana_all_find(s_all, s->ecu, s->req);
    if (!m) m = hana_all_add(s_all, hana_ecu(s->ecu), s->req);
    int k = 0;
    if (m) {
        if (every_ms > 0) hana_all_want(m, every_ms, ms());
        if (m->n && !stale(m) && (max_age_s <= 0 || ms() - m->read_ms < max_age_s * 1000)) k = hana_all_value(s_all, s, m, out, cap);
    }
    unlock();
    return k || s->count < 2 ? k : -2;
}

bool hana_collect_refused(const char *name) {
    const hana_sig_t *s = hana_sig(name);
    if (!s) s = hana_pack_role(hana_pack(), name);                                /* car.coolant is what the file calls coolantTemp */
    if (!s || !s_all) return false;
    if (s->ecu[0] == 'G') return s->req[0] == 'g' && !hana_gps_found();           /* no satellite receiver */
    lock();
    const hana_num_t *m = hana_all_find(s_all, s->ecu, s->req);
    bool no = m && m->state == HANA_NUM_NONE;
    unlock();
    return no;
}
uint32_t hana_collect_could(void) {
    uint32_t can = hana_can();
    size_t n;
    const hana_field_t *f = hana_fields(&n);
    for (size_t i = 0; i < n && !hana_pack()->proven; i++) if (hana_collect_refused(f[i].key)) can &= ~f[i].has;
    return can;
}

/* ================ 故障コード ================ */

static struct { volatile bool want; SemaphoreHandle_t done; uint8_t *d; int n; char why[130]; } C;   /* d: 1 台ごとに [長さ 2 バイト][答え] を ECUS の順に */
#define ECUS (hana_pack()->codes)
#define ECU_COUNT (hana_pack()->code_count)

/* The trouble codes of the airbag, the cameras and the like are read only in a proven car, where that has been tried. In any other these computers get no question at all, whatever its file says */
static bool closed(const hana_codes_t *c) {
    if (hana_pack()->proven) return false;
    const hana_ecu_t *k = hana_ecu(c->tx);
    return (k && k->rule == HANA_ECU_NEVER) || hana_all_banned(s_all, c->tx, "1902FF") || hana_guarded_words(c->name) == 2 || hana_who(hana_pack()->id, (uint32_t)strtoul(c->tx, NULL, 16), NULL) == HANA_ECU_NEVER;
}
/* 読むタスクから。全部で 20〜30 秒かかり、会話で止まることもある。その間に走り出すかもしれないので、hana_elm_codes() は、送るたびに P かどうかを確かめる */
bool hana_collect_codes_due(void) { return C.want; }
/* left alone; or it has just fallen silent, and in a car that isn't proven the next look (stands) would be for nothing, because such a car has one computer that gives the speed */
static bool left_out(const char *tx) { lock(); const hana_doubt_t *d = hana_all_doubt(s_all, tx); bool yes = d && (d->state == HANA_LEFT_ALONE || (d->state == HANA_DOUBTED && !hana_pack()->proven)); unlock(); return yes; }
/* The answer to 03 and 07, brought into the form the law has for it: how many, then two bytes each. Behind that there may be filling. A computer that leaves the number out sends pairs only, an even count of bytes, and its first
 * byte, read as the number, hardly ever fits what follows; one that says 43 and nothing more has nothing to tell. Returns the length, -1: neither. (A single code without the number, filled up with 00, can't be told from the
 * right form) */
static int in_order(uint8_t *d, int n) {
    if (n < 1) { d[0] = 0; return n ? -1 : 1; }
    const int k = 1 + 2 * d[0];
    bool fits = n >= k;
    for (int i = k; i < n && fits && n % 2 == 0; i++) fits = d[i] == d[k] && strchr("\x55\xAA\xCC\xFF", d[i]);      /* also 00, the end of that text */
    if (fits) return k;
    if (n % 2 || n > 400) return -1;
    memmove(d + 1, d, (size_t)n);
    d[0] = (uint8_t)(n / 2);
    return n + 1;
}
/* one computer, one of the ways to ask it. The length of what stands in out then, or -1 and *why it said no. *r: HANA_ELM_LOST and HANA_ELM_KEPT end the whole reading */
static int codes_of(hana_elm_t *e, const hana_codes_t *c, uint32_t how, uint8_t *out, size_t cap, int *why, hana_elm_result_t *r) {
    const char *req = how == HANA_CODES ? "1902FF" : how == HANA_CODES_LAW ? "03" : "07";
    int n = -1;
    *why = 0;
    for (int k = 0; k < 2 && n < 0 && !left_out(c->tx); k++) {
        *r = hana_elm_codes(e, c->tx, c->rx, how);
        if (*r == HANA_ELM_KEPT) *r = hana_elm_codes(e, c->tx, c->rx, how);      /* 返事が欠けただけかもしれないので、もう 1 度 */
        if (*r == HANA_ELM_LOST || *r == HANA_ELM_UNSUPPORTED || *r == HANA_ELM_KEPT) return -1;
        n = *r == HANA_ELM_OK ? hana_payload(how == HANA_CODES ? "1902" : req, c->rx, e->buf, out, cap) : -1;
        *why = *r == HANA_ELM_OK && n < 0 ? hana_elm_refusal(e, c->rx) : 0;
        if (*r == HANA_ELM_OK || *r == HANA_ELM_SILENT) {                /* the fuse is for this question, too: is it still all right? */
            const hana_req_t q = {c->tx, c->rx, req};
            e->asking = true;
            said(NULL, e, &q, hana_said(*why, *r == HANA_ELM_SILENT));
            e->asking = false;
        }
        if (*why && *why != 0x21 && *why != 0x78) break;
    }
    return n;
}
#define BY_LAW 0x4000                                        /* in the length: [how many confirmed][2 bytes each][how many pending][2 bytes each] */
enum { NOT_READ = 0xFF };                                    /* ... in the place of how many are pending */
bool hana_collect_speechless(void) { int at = hana_pack()->proven ? 0 : hana_collect_speed(0); return at && left_out(at == 2 ? "18DA10F1" : "7E0"); }
bool hana_collect_codes(hana_elm_t *e) {
    C.n = 0;
    C.why[0] = 0;
    bool ok = true;
    for (int i = 0; i < ECU_COUNT && ok; i++) {
        if (e->io.yield) e->io.yield(e->io.ctx);
        if (!C.want) return true;                          /* 待っていた Muse は、もうあきらめた */
        const hana_codes_t *c = &ECUS[i];
        if (closed(c)) { C.d[C.n++] = 0x81; C.d[C.n++] = 0; continue; }
        hana_elm_result_t r = HANA_ELM_TROUBLE;
        uint8_t *out = C.d + C.n + 2;
        int n = -1, why = 0, law = 0;
        /* An engine is asked in the way the law has for it: every car with the official numbers knows that, few older ones the newer way */
        if (hana_elm_official(c->tx, c->rx) && !hana_all_banned(s_all, c->tx, "03")) {
            n = in_order(out, codes_of(e, c, HANA_CODES_LAW, out, 512, &why, &r));
            if (n > 0) {
                law = BY_LAW;
                int more = hana_all_banned(s_all, c->tx, "07") ? -1 : in_order(out + n, codes_of(e, c, HANA_CODES_SOON, out + n, 508, &why, &r));
                if (more > 0) n += more; else out[n++] = NOT_READ;
            }
        }
        if (!law && r != HANA_ELM_LOST && r != HANA_ELM_UNSUPPORTED && r != HANA_ELM_KEPT) n = codes_of(e, c, HANA_CODES, out, 1024, &why, &r);
        if (r == HANA_ELM_LOST || r == HANA_ELM_UNSUPPORTED) ok = false;
        if (r == HANA_ELM_KEPT) { hana_collect_codes_refuse(hana_collect_speechless() ? "nothing more was asked: the computer that tells the speed is silent just now. Is the ignition on? Wait a minute, then call again" : "the car left P while the codes were being read, so the reading was stopped. Call again when it is parked"); return true; }
        int say = n >= 0 ? n | law : 0x8000 | why;
        C.d[C.n] = (uint8_t)(say >> 8);
        C.d[C.n + 1] = (uint8_t)say;
        C.n += 2 + (n > 0 ? n : 0);
    }
    if (!ok) hana_collect_codes_refuse("the adapter was lost while reading: call again");
    else if (C.want) { C.want = false; xSemaphoreGive(C.done); }
    return ok;
}
void hana_collect_codes_refuse(const char *why) { if (C.want) { strlcpy(C.why, why, sizeof(C.why)); C.want = false; xSemaphoreGive(C.done); } }

static void code_text(char out[12], const uint8_t *d, bool kind) {      /* kind: a third byte says what sort of fault */
    size_t n = (size_t)snprintf(out, 12, "%c%X%X%02X", "PCBU"[d[0] >> 6], d[0] >> 4 & 3, d[0] & 15, d[1]);
    if (kind) snprintf(out + n, 12 - n, "-%02X", d[2]);
}
static void code_put(cJSON *to, const char *code, const char *computer) {
    cJSON *x = cJSON_CreateObject();
    cJSON_AddStringToObject(x, "code", code);
    cJSON_AddStringToObject(x, "computer", computer);
    cJSON_AddItemToArray(to, x);
}
static cJSON *failed(const char *why) { cJSON *o = cJSON_CreateObject(); cJSON_AddStringToObject(o, "error", why); return o; }
/* In a car that isn't proven only the driver can say that it is parked, and only on the gadget itself. NULL: they have */
static const char *drivers_word(void) {
    if (!hana_park_by_hand()) return NULL;
    if (!hana_hw()->touch_at) return "in this car a person has to touch the gadget to say that it is parked, and the firmware doesn't know this gadget's touch chip (HARDWARE.md)";
    for (int i = 0; i < 240 && !hana_park_told(); i++) {
        const char *why = hana_park_useless();
        if (why) return why;
        hana_park_ask(3);
        vTaskDelay(pdMS_TO_TICKS(250));
    }
    return hana_park_told() ? NULL : "nobody has confirmed on the gadget that the car is parked. Its screen shows a big button for that: ask the driver to stop, put it in P (a manual gearbox: neutral), pull the parking brake and touch the button. Then call again";
}
static cJSON *codes(void) {
    static StaticSemaphore_t box;
    if (!ECU_COUNT) return failed("this car's file names no computers to ask for trouble codes");
    if (!C.done) C.done = xSemaphoreCreateBinaryStatic(&box);
    if (!C.d) C.d = big((size_t)ECU_COUNT * 1026);
    if (!C.d) return NULL;
    const char *no = drivers_word();
    if (no) return failed(no);
    xSemaphoreTake(C.done, 0);
    C.why[0] = 0;
    C.n = 0;
    C.want = true;
    hana_soon();
    if (xSemaphoreTake(C.done, pdMS_TO_TICKS(100000)) != pdTRUE) {        /* 命令そのものの制限は 120 秒 */
        C.want = false;
        strlcpy(C.why, C.n || hana_ble_talking() ? "not finished: the car isn't read while the user talks with the gadget. Call again" : "the car isn't being read right now. It must be on, in P", sizeof(C.why));
    }
    cJSON *o = cJSON_CreateObject();
    if (C.why[0]) { cJSON_AddStringToObject(o, "error", C.why); return o; }
    cJSON *now = cJSON_AddArrayToObject(o, "failing_now"), *past = cJSON_AddArrayToObject(o, "stored_from_the_past"), *none = cJSON_AddArrayToObject(o, "no_codes"), *quiet = cJSON_AddArrayToObject(o, "could_not_read"), *shut = NULL, *confirmed = NULL, *pending = NULL;
    bool law = false, half = false;
    const uint8_t *p = C.d;
    for (int i = 0; i < ECU_COUNT; i++) {
        int n = p[0] << 8 | p[1], hits = 0;
        p += 2;
        if (n == 0x8100) {
            if (!shut) shut = cJSON_AddArrayToObject(o, "never_asked_in_this_car");
            cJSON_AddItemToArray(shut, cJSON_CreateString(ECUS[i].name));
            continue;
        }
        if (n & 0x8000) { cJSON_AddItemToArray(quiet, cJSON_CreateString(ECUS[i].name)); continue; }
        if (n & BY_LAW) {
            for (int part = 0; part < 2; part++) {
                int many = *p++;
                if (part && many == NOT_READ) { half = true; break; }
                for (int k = 0; k < many; k++, p += 2) {
                    if (!p[0] && !p[1]) continue;             /* only filled up */
                    cJSON **to = part ? &pending : &confirmed;
                    if (!*to) *to = cJSON_AddArrayToObject(o, part ? "pending" : "confirmed");
                    char c[12];
                    code_text(c, p, false);
                    code_put(*to, c, ECUS[i].name);
                    hits++;
                }
            }
            if (!hits) cJSON_AddItemToArray(none, cJSON_CreateString(ECUS[i].name));
            law = true;
            continue;
        }
        for (int k = 1; k + 3 < n; k += 4) {
            int st = p[k + 3];
            if (!(st & 0x09)) continue;                       /* 1: いま故障 / 8: 確定した記録。ほかは「まだ点検していない」など */
            char c[12];
            code_text(c, p + k, true);
            code_put(st & 1 ? now : past, c, ECUS[i].name);
            hits++;
        }
        if (!hits) cJSON_AddItemToArray(none, cJSON_CreateString(ECUS[i].name));
        p += n;
    }
    char note_[460];
    snprintf(note_, sizeof(note_), "%s%sRead only: nothing was erased. Codes from the past often come from a low 12 V battery, dirt or snow, and mean nothing by themselves. Look each code up for a %.60s before you explain it; don't guess", law ? "Confirmed: the engine's lamp is usually lit for these. Pending: seen, but not confirmed yet. " : "", half ? "The pending ones could not be read. " : "", hana_pack()->proven ? "Leaf ZE1 (2018 and later)" : hana_pack()->standard ? "car of this make and model" : hana_pack()->words);
    cJSON_AddStringToObject(o, "note", note_);
    return o;
}

/* ================ 何かの前と後 ================ */

static struct { uint8_t *d; uint32_t *changes; int count; int64_t at; } B;       /* 前の値（番号ごとに [長さ 2][中身]）と、変わった回数 */

/* 全部を読み直して待つ（長くて 50 秒）。間に合わなかった数。残ったまま同じことをもう一度頼まれたら、続きから */
static bool reading(void) {
    hana_snap_t *s = big(sizeof(*s));
    if (!s) return true;
    hana_get(s);
    bool yes = s->link == HANA_LINK_READING;
    heap_caps_free(s);
    return yes;
}
static cJSON *not_now(void) {
    cJSON *o = cJSON_CreateObject();
    cJSON_AddStringToObject(o, "error", "the car isn't being read right now. It must be on, and the gadget in it");
    return o;
}
static int full_read(const char *act) {              /* act NULL: always from the beginning, and really everything */
    static const char *last;
    static int64_t from, until;
    int left = 1;
    if (!act || last != act || ms() > until) from = ms();
    lock();
    hana_all_again(s_all, from);
    s_all->full_restless = !act;
    unlock();
    for (int i = 0; i < 200 && left; i++) {
        vTaskDelay(pdMS_TO_TICKS(250));
        lock();
        left = hana_all_left(s_all);
        unlock();
    }
    lock();
    hana_all_again(s_all, 0);
    unlock();
    last = left ? act : NULL;
    until = ms() + 60000;
    return left;
}
static cJSON *before(void) {
    if (!reading()) return not_now();
    int left = full_read("before");
    lock();
    size_t size = 0;
    for (int i = 0; i < s_all->count; i++) size += s_all->num[i].n + 2u;
    heap_caps_free(B.d);
    heap_caps_free(B.changes);
    B.d = big(size);
    B.changes = big(sizeof(uint32_t) * HANA_NUMS);
    B.count = B.d && B.changes ? s_all->count : 0;
    uint8_t *p = B.d;
    for (int i = 0; i < B.count; i++) {
        const hana_num_t *m = &s_all->num[i];
        *p++ = (uint8_t)(m->n >> 8);
        *p++ = (uint8_t)m->n;
        if (m->n) memcpy(p, m->d, m->n);
        p += m->n;
        B.changes[i] = m->changes;
    }
    B.at = ms();
    unlock();
    cJSON *o = cJSON_CreateObject();
    cJSON_AddNumberToObject(o, "values_remembered", s_all->live);
    if (left) cJSON_AddNumberToObject(o, "not_read_in_time", left);
    cJSON_AddStringToObject(o, "next", left ? "Not everything was read. Call before again now (nothing may change meanwhile): it goes on where it stopped. Or go on without those: ask the user to do the one thing, then call after"
                                            : "Now ask the user to do the one thing (and keep doing it), then call action after. Do it twice, on and off, to be sure");
    return o;
}
static cJSON *after(void) {
    if (!reading()) return not_now();
    if (!B.count) { cJSON *o = cJSON_CreateObject(); cJSON_AddStringToObject(o, "error", "call action before first"); return o; }
    int left = full_read("after");
    cJSON *o = cJSON_CreateObject(), *l = cJSON_AddArrayToObject(o, "changed"), *restless = cJSON_AddArrayToObject(o, "changed_but_moves_anyway");
    lock();
    const uint8_t *p = B.d;
    int shown = 0, more = 0;
    for (int i = 0; i < B.count; i++) {
        const hana_num_t *m = &s_all->num[i];
        int n = p[0] << 8 | p[1];
        const uint8_t *was = p + 2;
        p += 2 + n;
        if (!n || m->n != n || memcmp(was, m->d, (size_t)n) == 0) continue;
        char b[200], id[16];
        snprintf(id, sizeof(id), "%s %s", m->ecu->name, m->req);
        bool moves = B.changes[i] > HANA_RESTLESS;                  /* 前からよく動いていたもの。それでも中身は見せる（走ったあとは、ドアやランプの入った番号もここに入る） */
        if (shown >= 80) { more++; continue; }
        size_t k = (size_t)snprintf(b, sizeof(b), "%s:", id);
        for (int j = 0; j < n && k < sizeof(b) - 40; j++) if (was[j] != m->d[j]) k += (size_t)snprintf(b + k, sizeof(b) - k, " byte %d %02x>%02x", j, was[j], m->d[j]);
        for (int q = 0; q < HANA_SIGNAL_COUNT && k < sizeof(b) - 40; q++) {   /* 名前の分かっているもの */
            const hana_sig_t *s = &HANA_SIGNALS[q];
            if (strcmp(s->ecu, m->ecu->tx) != 0 || strcmp(s->req, m->req) != 0 || s->count > 1) continue;
            double x, y;
            hana_sig_decode(s, was, n, &x, 1);
            hana_sig_decode(s, m->d, n, &y, 1);
            if (x != y && !(isnan(x) && isnan(y))) k += (size_t)snprintf(b + k, sizeof(b) - k, " [%s %g>%g]", s->name, x, y);
        }
        cJSON_AddItemToArray(moves ? restless : l, cJSON_CreateString(b));
        shown++;
    }
    unlock();
    if (more) cJSON_AddNumberToObject(o, "more_not_listed", more);
    if (left) { cJSON_AddNumberToObject(o, "not_read_in_time", left); cJSON_AddStringToObject(o, "next", "Call after again to read the rest, while the user keeps doing it"); }
    cJSON_AddStringToObject(o, "how_to_read", "One byte that flips a single bit is a switch; two bytes together are often one number. A value that comes back when the user stops is the one you are looking for");
    return o;
}

/* ================ another car ================ */

/* learn: the candidates of the car file and the car's own lists, each asked once, four a second, while the car is parked. The reading task does it (hana_collect_one); this only asks the driver, waits and tells */
static cJSON *learn(const char *text) {
    if (!hana_ble_connected()) return failed("the gadget isn't connected to the OBD adapter. The car must be on and the adapter plugged in");
    if (text && strcasecmp(text, "again") == 0) { lock(); hana_all_retry(s_all); unlock(); }
    const char *no = drivers_word();
    if (no) return failed(no);
    hana_soon();
    int left = 0, idle = 0, own = 0, mute = 0;
    bool nobody = false;
    for (int i = 0; i < 170 && idle < 8; i++) {      /* the command itself may take 120 seconds, and the driver had up to 60 of them */
        vTaskDelay(pdMS_TO_TICKS(250));
        lock();
        left = hana_all_new(s_all, false);
        nobody = !s_all->awake;
        unlock();
        idle = left ? 0 : idle + 1;
        if (hana_park_by_hand() && !hana_park_told()) break;
    }
    cJSON *o = cJSON_CreateObject(), *l = cJSON_AddObjectToObject(o, "computers"), *alone = NULL;
    size_t n;
    const hana_ecu_t *E = hana_ecus(&n);
    if (nobody) left = 0;
    lock();
    for (size_t i = 0; i < n; i++) {
        int live = 0, none = 0, wait = 0, lists = 0;
        for (int k = 0; k < s_all->count; k++) {
            const hana_num_t *m = &s_all->num[k];
            if (m->ecu != &E[i]) continue;
            bool open = m->state == HANA_NUM_NEW || m->early;
            left += nobody && open;
            const bool mine = m->state == HANA_NUM_LIVE && !hana_raw_standard(m->ecu, m->req);      /* a number, or a list of numbers, that isn't an official one */
            own += mine;
            if (m->map) lists += mine; else { live += m->state == HANA_NUM_LIVE; none += m->state == HANA_NUM_NONE && !open; wait += open; }
        }
        char b[120];
        snprintf(b, sizeof(b), "%d answer, %d don't%s%.0d%s", live, none, wait ? ", not asked: " : "", wait, E[i].rule == HANA_ECU_NEVER ? ": never asked" : hana_ecu_free(&E[i]) ? "" : E[i].guarded ? ": only while parked and wanted" : ": only while parked, nobody knows this address");
        if (lists) snprintf(b + strlen(b), sizeof(b) - strlen(b), "; %d own lists", lists);
        if (s_all->doubt[i].state == HANA_ABSENT && !nobody) strlcat(b, "; silent: this car seems to have no such computer", sizeof(b));
        cJSON_AddStringToObject(l, E[i].name, b);
        mute += s_all->doubt[i].state != HANA_TRUSTED || s_all->doubt[i].mute;      /* silent so far. Asked for its list only, it has had one question, and isn't HANA_ABSENT yet */
        if (s_all->doubt[i].state != HANA_LEFT_ALONE) continue;
        if (!alone) alone = cJSON_AddArrayToObject(o, "left_alone");
        cJSON_AddItemToArray(alone, cJSON_CreateString(E[i].name));
    }
    unlock();
    cJSON_AddNumberToObject(o, "still_to_ask", left);
    if (alone) cJSON_AddStringToObject(o, "why_left_alone", "it went silent or kept saying busy, also to a question it had answered before. It is asked again after the car has slept. Tell the driver, and note the last request before that (logs/raw, event)");
    cJSON_AddStringToObject(o, "next", nobody && hana_pack()->kbit == 250 ? "Nothing in this car has answered. Is it on (READY, or the ignition without the engine)? Then call learn again. If it is on, the file is wrong: it says that the bus runs at 250 kbit/s, and in nearly every car it is 500"
                                     : nobody ? "Nothing in this car has answered. Is it on (READY, or the ignition without the engine)? Then call learn again. If it is on, it keeps no lists of its own numbers, as most newer cars don't, or these are not its addresses. Either way a public list that knows this model helps: NEWCAR.md, step 4"
                                     : left && hana_park_by_hand() && !hana_park_told() ? "The car or the gadget moved, so the driver's word no longer holds. Call learn again; the gadget asks them once more"
                                     : left ? "Call learn again now: it goes on where it stopped"
                                     : !own && mute ? "Nothing but official numbers has answered, but not every computer has said anything: it may be asleep. Switch the car on (READY, or the ignition without the engine) and call learn with text again, once. If it stays like this, the car keeps no lists of its own numbers, as most newer cars don't: put candidates from a public list that knows this model into the file (NEWCAR.md, steps 2 and 3), load it, and call learn again"
                                     : !own ? "Everything has been asked, and nothing but official numbers has answered. Most newer cars keep no lists of their own numbers: only what the file names can be found in them. Put candidates from a public list that knows this model into the file (NEWCAR.md, steps 2 and 3), load it, and call learn again"
                                     : "Everything has been asked. What answers is recorded raw from now on. Next: NEWCAR.md, step 5");
    return o;
}
/* test: "lights on", "odometer=48210 km". What the driver does or reads aloud goes into the raw record, and everything is read once more, so that hanadata.py can see what followed */
static cJSON *test(const char *text) {
    if (!text || !*text || strlen(text) > 60) return failed("say what is happening, at most 60 characters, for example: lights on, lights off, odometer=48210 km");
    if (!reading()) return not_now();
    int64_t from = ms();
    lock();
    note("GADGET", "said", (const uint8_t *)text, (int)strlen(text));
    unlock();
    int left = full_read(NULL), changed = 0;
    lock();
    for (int i = 0; i < s_all->count; i++) changed += s_all->num[i].changed_ms >= from;
    const uint8_t b[2] = {(uint8_t)(left >> 8), (uint8_t)left};
    note("GADGET", "done", b, 2);
    unlock();
    cJSON *o = cJSON_CreateObject();
    cJSON_AddStringToObject(o, "noted", text);
    cJSON_AddNumberToObject(o, "numbers_that_changed", changed);
    if (left) cJSON_AddNumberToObject(o, "not_read_in_time", left);
    cJSON_AddStringToObject(o, "next", "The next step may begin. A switch needs three times on and three times off; then python3 hanadata.py car study");
    return o;
}

/* ================ Muse の hana.car ================ */

static void put_value(cJSON *o, const hana_sig_t *s) {
    double v[160];
    const char *why;
    int n = hana_collect_signal(s->name, 5000, 0, v, 160, &why);
    char k[64];
    snprintf(k, sizeof(k), s->unit[0] ? "%s (%s)" : "%s", s->name, s->unit);
    if (n <= 0 || (n == 1 && isnan(v[0]))) { cJSON_AddNullToObject(o, k); return; }
    double fine = s->mul < 1e-6 && s->ecu[0] == 'G' ? 1e6 : 1000;      /* 緯度・経度は 10 cm まで */
    if (n == 1) { cJSON_AddNumberToObject(o, k, round(v[0] * fine) / fine); return; }
    cJSON *a = cJSON_AddArrayToObject(o, k);
    for (int i = 0; i < n; i++) cJSON_AddItemToArray(a, isnan(v[i]) ? cJSON_CreateNull() : cJSON_CreateNumber(round(v[i] * 100) / 100));
}
/* 言葉が全部、名前・単位・説明のどれかにあるか。区切りの無い日本語（モーター温度）は、そのままでも、2 つに分けても探す */
static bool has_word(const hana_sig_t *s, const char *w) { return strcasestr(s->name, w) || strcasestr(s->about, w) || strcasestr(s->ja, w) || strcasecmp(s->unit, w) == 0; }
static bool fits(const hana_sig_t *s, const char *text) {
    char b[120], *save = NULL;
    strlcpy(b, text, sizeof(b));
    for (char *p; (p = strstr(b, "　"));) memset(p, ' ', 3);                         /* 全角の空白 */
    for (char *w = strtok_r(b, " ,\t", &save); w; w = strtok_r(NULL, " ,\t", &save)) {
        if (has_word(s, w)) continue;
        bool two = false;
        for (size_t k = 3, n = strlen(w); (w[0] & 0x80) && k + 3 <= n && !two; k++) {
            if ((w[k] & 0xC0) == 0x80) continue;                                 /* 字の途中では切らない */
            char head[120];
            snprintf(head, sizeof(head), "%.*s", (int)k, w);
            two = strstr(s->ja, head) && strstr(s->ja, w + k);
        }
        if (!two) return false;
    }
    return true;
}
static cJSON *find(const char *text) {
    cJSON *o = cJSON_CreateObject(), *l = cJSON_AddObjectToObject(o, "found");
    int n = 0, more = 0;
    for (int i = 0; i < HANA_SIGNAL_COUNT; i++) {
        const hana_sig_t *s = &HANA_SIGNALS[i];
        if (text && !fits(s, text)) continue;
        if (n >= 60) { more++; continue; }
        size_t room = strlen(s->about) + strlen(s->ja) + strlen(s->unit) + 24;      /* 途中で切ると、字の途中で終わって JSON が壊れる */
        char *b = big(room);
        if (!b) break;
        snprintf(b, room, "%s%s%s%s%s%s%s", s->about, s->ja[0] ? " / " : "", s->ja, s->unit[0] ? ", " : "", s->unit, s->count > 1 ? ", a list" : "", s->sure == 2 ? "" : s->sure ? " ~" : " ?");
        cJSON_AddStringToObject(l, s->name, b);
        heap_caps_free(b);
        n++;
    }
    if (more) cJSON_AddNumberToObject(o, "more", more);
    if (n) cJSON_AddStringToObject(o, "marks", "~ probably: a source says so and it fits, or one test; ? a guess; no mark: checked on a car, perhaps not on this one");
    if (!n) cJSON_AddStringToObject(o, "note", "nothing fits. Try one word, in English or Japanese, or read CAR.md: it lists every name");
    return o;
}
static cJSON *read_names(const char *names) {
    cJSON *o = cJSON_CreateObject(), *l = cJSON_AddObjectToObject(o, "values");
    size_t size = strlen(names) + 1;
    char *b = big(size), *save = NULL;
    if (!b) return o;
    int64_t from = ms();
    int waiting = 1;
    for (int turn = 0; turn < 40 && waiting; turn++) {     /* 「読んでほしい」と頼み、全部が新しくなるまで（長くて 10 秒）待つ */
        if (turn) vTaskDelay(pdMS_TO_TICKS(250));
        waiting = 0;
        memcpy(b, names, size);
        lock();
        for (char *w = strtok_r(b, ", ", &save); w; w = strtok_r(NULL, ", ", &save)) {
            const hana_sig_t *s = hana_sig(w);
            hana_num_t *m = s ? hana_all_find(s_all, s->ecu, s->req) : NULL;
            if (!m || m->state == HANA_NUM_NONE) continue;
            hana_all_want(m, 500, ms());
            if (m->read_ms < from) waiting++;
        }
        unlock();
    }
    memcpy(b, names, size);
    cJSON *old = NULL;
    for (char *w = strtok_r(b, ", ", &save); w; w = strtok_r(NULL, ", ", &save)) {
        const hana_sig_t *s = hana_sig(w);
        if (s) put_value(l, s);
        else cJSON_AddStringToObject(l, w, hana_pack_elsewhere(w) ? "this car doesn't have it, as far as its file knows" : hana_sig_unknown(w));
        lock();
        hana_num_t *m = s ? hana_all_find(s_all, s->ecu, s->req) : NULL;
        bool own = s && s->ecu[0] == 'G';                        /* 本体の値: 頼まなくても 1 秒ごとに新しくなる */
        int64_t at = m ? m->read_ms : 0;
        size_t n;
        if (own) own_value(s, &n, &at);
        unlock();
        if (!s || at >= from || (own && at && ms() - at < 5000)) continue;      /* いま読めなかったもの: いつの値かを添える */
        if (!old) old = cJSON_AddObjectToObject(o, "not_read_just_now");
        char age[60];
        if (at) snprintf(age, sizeof(age), "%d s old%s", (int)((ms() - at) / 1000), m && !hana_ecu_free(m->ecu) ? ": read only while parked in P" : "");
        cJSON_AddStringToObject(old, w, at ? age : own ? s->req[0] == 'g' ? "no satellite receiver is plugged in, or it doesn't know the position yet: see hana.hardware" : "only while driving"
                                         : !m || m->state == HANA_NUM_NONE ? "this car doesn't have it" : "never read yet");
    }
    heap_caps_free(b);
    if (!reading()) cJSON_AddStringToObject(o, "note", "the car isn't being read right now: these are the last known values");
    return o;
}
static cJSON *summary(void) {
    cJSON *o = cJSON_CreateObject();
    hana_garage_tell(o);
    cJSON *l = cJSON_AddObjectToObject(o, "values_by_computer"), *alone = NULL;
    size_t n;
    const hana_ecu_t *E = hana_ecus(&n);
    lock();
    for (size_t i = 0; i < n; i++) {
        int live = 0;
        for (int k = 0; k < s_all->count; k++) if (s_all->num[k].ecu == &E[i] && s_all->num[k].state == HANA_NUM_LIVE && !s_all->num[k].map) live++;
        if (live) cJSON_AddNumberToObject(l, E[i].name, live);
        if (s_all->doubt[i].state != HANA_LEFT_ALONE) continue;
        if (!alone) alone = cJSON_AddArrayToObject(o, "left_alone_until_the_car_has_slept");
        cJSON_AddItemToArray(alone, cJSON_CreateString(E[i].name));
    }
    int listed = 0, answers = 0, waiting = hana_all_new(s_all, s_all->strange);
    for (int k = 0; k < hana_pack()->knowns; k++) { const hana_num_t *m = hana_all_find(s_all, hana_pack()->known[k].ecu->tx, hana_pack()->known[k].req); if (m && !m->map) { listed++; answers += m->state == HANA_NUM_LIVE; } }
    cJSON_AddNumberToObject(o, "answering", s_all->live);
    cJSON_AddNumberToObject(o, "readings_per_second", round(s_rate * 10) / 10);
    unlock();
    char b[60];
    snprintf(b, sizeof(b), "%d of %d numbers answer", answers, listed);
    cJSON_AddStringToObject(cJSON_GetObjectItem(o, "car"), "fits", b);
    if (waiting) cJSON_AddNumberToObject(o, "waiting_until_the_car_is_parked", waiting);
    cJSON *never = NULL;
    for (int i = 0; i < HANA_NEVERS; i++) {
        if (!s_all->never[i].why || s_all->never[i].why == '?') continue;
        const hana_ecu_t *e = hana_ecu(s_all->never[i].tx);
        char w[120];
        snprintf(w, sizeof(w), "%.12s %s: %s", e ? e->name : s_all->never[i].tx, s_all->never[i].req, s_all->never[i].why == '#' ? "holds a chassis number" : "after it the computer was silent or busy until the car had slept");
        if (!never) never = cJSON_AddArrayToObject(o, "never_asked_again");
        cJSON_AddItemToArray(never, cJSON_CreateString(w));
    }
    cJSON_AddNumberToObject(o, "with_a_name", HANA_SIGNAL_COUNT);
    cJSON_AddStringToObject(o, "recorded", "all of them, raw, in workspace/hana-log/logs/raw/ (how to read them: CAR.md)");
    cJSON_AddStringToObject(o, "actions", "find {text}, read {names}, codes, before, after; a car file (NEWCAR.md): load {text}, back, learn, test {text}");
    if (hana_nobody()) cJSON_AddStringToObject(o, "next", "Nothing in this car has answered yet. Is it on (READY, or the ignition)? If so, the gadget doesn't know this car yet, like most electric ones: ask the driver for make, model and year, and go on with NEWCAR.md");
    return o;
}
static cJSON *run(const cJSON *args) {
    const cJSON *a = cJSON_GetObjectItem(args, "action"), *t = cJSON_GetObjectItem(args, "text"), *names = cJSON_GetObjectItem(args, "names");
    const char *act = cJSON_IsString(a) ? a->valuestring : cJSON_IsString(names) ? "read" : cJSON_IsString(t) ? "find" : "";
    if (strcmp(act, "find") == 0) return find(cJSON_IsString(t) ? t->valuestring : cJSON_IsString(names) ? names->valuestring : NULL);
    if (strcmp(act, "read") == 0) return read_names(cJSON_IsString(names) ? names->valuestring : cJSON_IsString(t) ? t->valuestring : "");
    if (strcmp(act, "codes") == 0) return codes();
    if (strcmp(act, "before") == 0) return before();
    if (strcmp(act, "after") == 0) return after();
    const char *text = cJSON_IsString(t) ? t->valuestring : cJSON_IsString(names) ? names->valuestring : NULL;
    if (strcmp(act, "learn") == 0) return learn(text);
    if (strcmp(act, "test") == 0) return test(text);
    if (strcmp(act, "load") == 0 || strcmp(act, "back") == 0) {
        hana_home_t own;
        const bool here = hana_garage_home(-1, &own) && hana_collect_is(&own) > 0;       /* in the car of the loaded file that is in use */
        const char *why = act[0] == 'l' ? hana_garage_load(text) : hana_garage_back();
        if (why) return failed(why);
        if (here && (act[0] == 'b' || strcmp(text, "auto") == 0 || strcmp(text, "standard") == 0)) hana_garage_home_off();      /* that file isn't wanted here. (Another one for the same car comes first anyway) */
        cJSON *o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "next", "The file is all right. The gadget starts again with it now: wait 20 seconds, then call hana.car without parameters to see how much of it this car answers. Action back returns to the file before");
        return o;
    }
    if (act[0] && strcmp(act, "car") != 0) return failed("there is no such action: find, read, codes, before, after, load, back, learn, test");
    return summary();
}
cJSON *hana_collect_command(const cJSON *args) {
    if (!s_all) return NULL;
    hana_someone();                                  /* it comes from Muse only */
    hana_ble_need(true);
    cJSON *o = run(args);
    hana_ble_need(false);
    return o;
}
