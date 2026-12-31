/* SPDX-License-Identifier: MIT
 * 全体の流れ: アダプタにつなぐ → 車が ON の間は読み続けて記録 → OFF なら休む。 */
#include "hana.h"
#include "hana_first.h"

#include <sys/time.h>

#include <math.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "button.h"
#include "cJSON.h"
#include "esp_attr.h"
#include "esp_app_desc.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_rom_crc.h"
#include "esp_netif_sntp.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "canvas_js.h"
#include "hana_ble.h"
#include "hana_collect.h"
#include "hana_garage.h"
#include "hana_gps.h"
#include "hana_hw.h"
#include "hana_prog.h"
#include "hana_tune.h"
#include "hana_vm.h"
#include "hana_raw.h"
#include "hana_pack.h"
#include "led_status.h"
#include "muse_bootguard.h"
#if CONFIG_MUSE_GADGET_BLE_STANDALONE
#include "mg_ble.h"
#include "noise_control.h"
#endif
#include "nvs.h"
#include "wifi_known.h"
#include "wifi_mgr.h"

static const char *TAG = "hana";

#define SLOW_MS 60000
#define STOPPED_MS 10000       /* 停車・充電中に読む間隔 */
#define MISSES 3               /* 続けて無応答なら車 OFF とみなす */
#define MISS_WAIT_MS 5000
#define REST_MS 15000          /* 車 OFF のあいだに 12V を見る間隔（車には何も送らない） */
#define RISE_V 0.5             /* 12V がこれだけ上がったら、車が起きたかもしれない */
#define CHARGED_V 13.2         /* more than any battery has by itself: an engine or a converter is running */
#define REST_LOG_S 60
#define LOST_TRIP_MS 180000    /* アダプタが切れてこれだけたったら走行を閉じる */
#define SWITCHED_OFF_MS 60000  /* 車のスイッチが切れてこれだけたったら、答えていても離れる */
#define ASLEEP_MS 600000       /* 眠っていた車に、つなぎ直しただけでは聞かない時間 */
#define TOUCH_MIN_MS 15000     /* 触るたびに眠った車へ聞かない */
#define SHAKE_MIN_MS 120000    /* 揺れで車を確かめる間隔。空振りのたびに倍、5 分まで。本体の電気が車と切り替わらない（モバイルバッテリーなど）と、走り出したことに揺れでしか気づけないので、長くしない */
#define SHAKE_MAX_MS 300000
/* A car whose switch nobody can read (every one that isn't proven) */
#define POWER_GONE_MS 60000    /* standing, and no USB power for so long: switched off, leave it alone */
#define STOOD_MS 600000        /* standing for so long: one question a minute is enough */
#define STOOD_ASK_MS 60000
#define STOOD_LEAVE_MS 3600000 /* and after an hour it is left alone altogether, whatever its computers would still answer */
/* 画面が使っている値を読み直す間隔。1 回の読み取りに足すのは、モーターのほかに 1 組まで */
#define WANT_TEMPS_MS 10000
#define WANT_CELLS_MS 4000
#define WANT_BATT12_MS 10000
#define WANT_RANGE_MS 20000
#define WANT_CLIMATE_MS 6000
#define WANT_ENGINE_MS 10000

static SemaphoreHandle_t s_lock;
static hana_snap_t s_snap;
static hana_config_t s_cfg = {4, 180, 80, 10, 100, {"soc", "power", "speed", "temp", "range"}, 0, 2, "", 0, 0};
static SemaphoreHandle_t s_trend_lock;
static hana_trend_t *s_trend;           /* PSRAM。NULL: 足りなかった */
static volatile uint32_t s_want;        /* 画面が使っている値（HANA_HAS_*） */
static volatile int s_want_ms;          /* 画面が望む読む間隔。0: なし */
static volatile int64_t s_usb_ms;       /* 本体の USB に電気が来たのを見た時刻（起動のときに来ていれば、起動の時刻）。0: まだ来ていない */
static volatile bool s_forget;          /* Muse: another adapter from now on */
static volatile int64_t s_jolt;         /* the last time the motion sensor felt a jolt: it tells that within a fifth of a second */
static volatile int64_t s_early;        /* a car that is read more seldom because it stands: after a jolt the next round begins at this moment already. 0: at its time */
static volatile bool s_wake, s_soon, s_shake, s_cfg_dirty, s_clock_dirty;     /* s_wake: 眠っている車にも聞いてみる / s_soon: 読んでいる最中なら、次の周回をすぐ始める */
static TaskHandle_t s_task;

/* お知らせの条件。初期値は控えめに 3 つ。鍵は s_lock。 */
static hana_rule_t s_rules[HANA_RULES];
static hana_rule_state_t s_rule_state[HANA_RULES];
static volatile bool s_rules_dirty;
static QueueHandle_t s_console;
static void console_run(char *line);
static char s_mark[49];   /* 次の 1 行に付ける印 */

static int64_t now_ms(void) { return esp_timer_get_time() / 1000; }
static volatile int64_t s_restart;      /* when to start again. 0: no */
static volatile bool s_reader_done;     /* the reading task has closed the trip and asks nothing more */
void hana_restart(const char *why) {
    hana_event("starting again: %s", why);
    s_restart = now_ms() + 3000;        /* the answer to Muse has to get out first */
    if (s_task) xTaskNotifyGive(s_task);
}

/* ---- 起きたこと ---- */
static EXT_RAM_BSS_ATTR struct { time_t at; int64_t up_s; char text[72]; } s_event[32];
static unsigned s_events, s_events_out;          /* これまでに起きた数・書いた数 */
static portMUX_TYPE s_event_mux = portMUX_INITIALIZER_UNLOCKED;
#define EVENTS_FILE "events.txt"          /* 自分で電源を切るとき、まだ書いていない分を置いておく */
#define EVENTS_MAX 4400
static char *s_event_old;                /* 前の起動の分 */
void hana_event(const char *fmt, ...) {
    char t[sizeof(s_event[0].text)], clean[sizeof(t)];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(t, sizeof(t), fmt, ap);
    va_end(ap);
    hana_note_clean(clean, sizeof(clean), t);
    time_t at = time(NULL);
    int64_t up = now_ms() / 1000;
    portENTER_CRITICAL(&s_event_mux);
    s_event[s_events % 32].at = at;
    s_event[s_events % 32].up_s = up;
    memcpy(s_event[s_events % 32].text, clean, sizeof(clean));
    s_events++;
    portEXIT_CRITICAL(&s_event_mux);
}
size_t hana_events(char *out, size_t cap) {
    size_t n = 0;
    char text[sizeof(s_event[0].text)], when[40];
    if (s_event_old) { n = strlcpy(out, s_event_old, cap); if (n >= cap) n = cap - 1; free(s_event_old); s_event_old = NULL; }
    if (s_events - s_events_out > 32) { n += (size_t)snprintf(out + n, cap - n, "# event - %u older ones are lost\n", s_events - s_events_out - 32); s_events_out = s_events - 32; }
    while (s_events_out != s_events && n + 130 < cap) {
        portENTER_CRITICAL(&s_event_mux);
        time_t at = s_event[s_events_out % 32].at;
        int64_t up = s_event[s_events_out % 32].up_s;
        memcpy(text, s_event[s_events_out % 32].text, sizeof(text));
        portEXIT_CRITICAL(&s_event_mux);
        s_events_out++;
        struct tm tm;
        localtime_r(&at, &tm);
        if (hana_time_valid(at)) strftime(when, sizeof(when), "%Y-%m-%dT%H:%M:%S%z", &tm);
        else snprintf(when, sizeof(when), "+%llds", (long long)up);
        n += (size_t)snprintf(out + n, cap - n, "# event %s %s\n", when, text);
    }
    return n;
}

/* ---- プログラムから頼まれた生の読み取り ---- */
static SemaphoreHandle_t s_raw_lock;
static hana_raws_t *s_raws;            /* PSRAM */
int hana_raw_add(const char *ecu, const char *req, double every_s, void *ctx, const char **why) {
    *why = "not ready yet";
    if (!s_raws) return 0;
    if ((*why = hana_raw_refuse(ecu, req, true, true)) || (*why = hana_collect_unlisted(hana_ecu(ecu)->tx, req))) return 0;
    xSemaphoreTake(s_raw_lock, portMAX_DELAY);
    int id = hana_raws_add(s_raws, ecu, req, every_s, now_ms(), hana_prog_raw_done, ctx, why);
    xSemaphoreGive(s_raw_lock);
    if (id && s_task) xTaskNotifyGive(s_task);
    return id;
}
void hana_raw_remove(int id) { if (!s_raws) return; xSemaphoreTake(s_raw_lock, portMAX_DELAY); hana_raws_remove(s_raws, id); xSemaphoreGive(s_raw_lock); }
void hana_raw_remove_all(const void *ctx) { if (!s_raws) return; xSemaphoreTake(s_raw_lock, portMAX_DELAY); hana_raws_remove_all(s_raws, ctx); xSemaphoreGive(s_raw_lock); }

/* What a program says (hana.notify), until the screen fetches it: a few hundredths of a second */
static hana_notice_t s_said;
static bool s_said_new;
void hana_notify(const char *title, const char *text, bool sound, bool shake, float seconds) { hana_notify_from("", title, text, sound, shake, seconds); }
void hana_notify_from(const char *who, const char *title, const char *text, bool sound, bool shake, float seconds) {
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_said = (hana_notice_t){.ms = !title ? 0 : seconds >= 1 && seconds <= 600 ? (int)(seconds * 1000) : HANA_ALERT_MS, .sound = sound, .shake = shake};
    snprintf(s_said.who, sizeof(s_said.who), "%s", who);
    if (title) hana_note_clean(s_said.big, sizeof(s_said.big), title);
    if (title) hana_note_clean(s_said.say, sizeof(s_said.say), text);
    s_said_new = true;
    xSemaphoreGive(s_lock);
}
bool hana_notice_next(hana_notice_t *out) {
    xSemaphoreTake(s_lock, portMAX_DELAY);
    bool is = s_said_new;
    if (is) *out = s_said;
    s_said_new = false;
    xSemaphoreGive(s_lock);
    return is;
}
bool hana_alert_next(hana_notice_t *out) {
    int i = 0;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    for (; i < HANA_RULES; i++) {
        hana_rule_state_t *st = &s_rule_state[i];
        if (!st->tell) continue;
        const hana_field_t *f = hana_field(s_rules[i].field);      /* a speed that was too high for a moment while the driver was talking: when the talk is over that is no news any more. Its tone has come in time (alerts_check) */
        bool passing = f && (f->has & (HANA_HAS_SPEED | HANA_HAS_POWER | HANA_HAS_AMPS | HANA_HAS_RPM | HANA_HAS_TORQUE));
        if (st->tell != HANA_TELL_ALERT || !passing || st->fired || now_ms() - st->at < 15000) break;
        st->tell = HANA_TELL_NOTHING;
    }
    if (i < HANA_RULES) {
        const hana_field_t *f = hana_field(s_rules[i].field);
        int ago = (int)((now_ms() - s_rule_state[i].at) / 1000);
        *out = (hana_notice_t){.ms = HANA_ALERT_MS, .sound = true};
        if (s_rule_state[i].tell == HANA_TELL_ALERT) {
            hana_rule_text(out->big, sizeof(out->big), &s_rules[i], s_rule_state[i].x);
            if (ago > 15) {                                         /* a talk was in the way */
                char b[HANA_SAY_MAX + 32];
                snprintf(b, sizeof(b), ago < 100 ? HANA_T("%d s ago. %s", "%d 秒前。%s") : HANA_T("%d min ago. %s", "%d 分前。%s"), ago < 100 ? ago : (ago + 30) / 60, s_rules[i].say);
                hana_note_clean(out->say, sizeof(out->say), b);
            } else snprintf(out->say, sizeof(out->say), "%s", s_rules[i].say);
        } else if (f) {
            snprintf(out->big, sizeof(out->big), HANA_T("%s can't be read", "%sが読めない"), HANA_T(f->en, f->ja));
            snprintf(out->say, sizeof(out->say), "%s", HANA_T("Its alert is off until it can be read again", "また読めるようになるまで、お知らせは出ない"));
        }
        s_rule_state[i].tell = HANA_TELL_NOTHING;
    }
    xSemaphoreGive(s_lock);
    return i < HANA_RULES;
}

void hana_get(hana_snap_t *out) {
    xSemaphoreTake(s_lock, portMAX_DELAY);
    *out = s_snap;
    xSemaphoreGive(s_lock);
}
void hana_update(void (*f)(hana_snap_t *, const void *), const void *arg) {
    xSemaphoreTake(s_lock, portMAX_DELAY);
    f(&s_snap, arg);
    xSemaphoreGive(s_lock);
}
void hana_config_get(hana_config_t *out) {
    xSemaphoreTake(s_lock, portMAX_DELAY);
    *out = s_cfg;
    xSemaphoreGive(s_lock);
}
void hana_want(uint32_t has, int refresh_ms) { s_want = has; s_want_ms = refresh_ms; }
size_t hana_history(const char *key, double seconds, hana_point_t *out, size_t cap) {
    if (!s_trend) return 0;
    xSemaphoreTake(s_trend_lock, portMAX_DELAY);
    size_t n = hana_trend_get(s_trend, key, seconds, out, cap);
    xSemaphoreGive(s_trend_lock);
    return n;
}
void hana_totals(hana_totals_t *out) {
    memset(out, 0, sizeof(*out));
    if (!s_trend) return;
    xSemaphoreTake(s_trend_lock, portMAX_DELAY);
    *out = s_trend->trip;
    xSemaphoreGive(s_trend_lock);
}
void hana_wake(void) {
    s_wake = true;
    if (s_task) xTaskNotifyGive(s_task);
}
/* 頼みごと（印・計測・設定）: 次の周回をすぐ始める。眠っている車には聞かない（どうせ記録する値が無い。裏のプログラムが何度も呼ぶこともある） */
void hana_soon(void) {
    s_soon = true;
    if (s_task) xTaskNotifyGive(s_task);
}
void hana_shake(void) {
    s_shake = true;
    s_jolt = now_ms();
    if (s_task && (s_snap.link == HANA_LINK_CAR_OFF || s_early)) xTaskNotifyGive(s_task);
}
static void nap(int ms) { ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(ms)); }

static void set_link(hana_snap_t *s, const void *a) { s->link = *(const hana_link_t *)a; }
static void link_is(hana_link_t l) { hana_update(set_link, &l); }
static void set_trip(hana_snap_t *s, const void *a) { snprintf(s->trip, sizeof(s->trip), "%s", (const char *)a); }
static void set_volts(hana_snap_t *s, const void *a) { s->obd_volts = *(const double *)a; }
static void set_values(hana_snap_t *s, const void *a) {
    s->v = *(const hana_values_t *)a;
    s->read_ms = now_ms();
    s->read_at = time(NULL);
    s->state = hana_state_of(&s->v);
    s->link = HANA_LINK_READING;
}

/* The reader publishes a copy only after it has picked an adapter. Never show
 * the strongest unconfirmed advertisement or leave the last name on a retry. */
static char s_target[32];
static bool s_discovered;
static bool s_first_hide;   /* UI only */
static atomic_bool s_first_chose, s_first_dirty;
bool hana_first_pending(void) { return !atomic_load(&s_first_chose); }

void hana_adapter_target(const char *name, bool discovered) {
    xSemaphoreTake(s_lock, portMAX_DELAY);
    size_t n = 0;
    for (; name && n + 1 < sizeof(s_target) && name[n]; n++) {
        unsigned char c = name[n];
        s_target[n] = c >= 32 && c <= 126 ? (char)c : '?';
    }
    s_target[n] = 0;
    s_discovered = discovered;
    xSemaphoreGive(s_lock);
}
bool hana_first_adapter(char *name, size_t cap) {
    xSemaphoreTake(s_lock, portMAX_DELAY);
    bool known = s_target[0] != 0;
    if (cap) snprintf(name, cap, "%s", s_target);
    xSemaphoreGive(s_lock);
    return known;
}
hana_first_t hana_first(const hana_snap_t *s) {
    if (s_first_hide) return HANA_FIRST_OFF;
    bool trying = false, discovered = false;
    if (s->link == HANA_LINK_SEARCH) {
        xSemaphoreTake(s_lock, portMAX_DELAY);
        trying = s_target[0] != 0;
        discovered = s_discovered;
        xSemaphoreGive(s_lock);
    }
    bool proven = !hana_park_by_hand();
    hana_first_t step = hana_first_stage(s, now_ms(), trying, s_first_chose, proven, !proven && s->link == HANA_LINK_READING && hana_park_told());
    return step == HANA_FIRST_CONNECT && !discovered ? HANA_FIRST_RECONNECT : step;
}
void hana_first_done(void) {
    s_first_hide = true;
    if (s_first_chose || hana_rehearsal()) return;
    s_first_chose = true;
    s_first_dirty = true;
}
static void first_save(void) {
    nvs_handle_t h;
    if (hana_rehearsal() || nvs_open(HANA_NVS, NVS_READWRITE, &h) != ESP_OK) return;
    if (nvs_set_str(h, "first_version", HANA_VERSION) != ESP_OK || nvs_commit(h) != ESP_OK) ESP_LOGW(TAG, "could not save first screen choice");
    nvs_close(h);
}

/* ---- 設定 ---- */

static const char *text_of(const cJSON *p, const char *k) {
    const cJSON *x = cJSON_GetObjectItemCaseSensitive(p, k);
    return cJSON_IsString(x) ? x->valuestring : NULL;
}

static bool field_ok(const char *f) { return hana_field(f) != NULL; }

/* ---- where in the world, and in which language ---- */

enum { ZONE_JAPAN = 540, ZONE_NONE = 9999 };
static int s_zone = ZONE_NONE;         /* minutes from UTC, as the phone has told. ZONE_NONE: not yet. Then the clock goes by Japan's time, as in every version so far */
static volatile int s_zone_new = ZONE_NONE;
static bool s_since_ja;                /* this gadget was in use when it knew no language but Japanese: it stays so until somebody chooses */
static void zone_use(void) {
    int m = s_zone == ZONE_NONE ? ZONE_JAPAN : s_zone, a = m < 0 ? -m : m;
    char t[16];
    snprintf(t, sizeof(t), "LOC%s%d:%02d", m > 0 ? "-" : "", a / 60, a % 60);      /* the sign is the other way round here: east of Greenwich is minus */
    setenv("TZ", t, 1);
    tzset();
}
/* Japanese if a setting says so, or the phone does by its time zone; else English */
static void taste_now(void) {
    hana_taste_t t = {.ja = s_cfg.lang[0] ? strcmp(s_cfg.lang, "ja") == 0 : s_since_ja || s_zone == ZONE_JAPAN, .miles = s_cfg.miles, .fahrenheit = s_cfg.fahrenheit};
    hana_taste_set(t);
    if (hana_rules_words(s_rules)) s_rules_dirty = true;
}
static void place_load(nvs_handle_t h) {
    char t[12] = "";
    size_t n = sizeof(t);
    uint32_t v;
    if (nvs_get_str(h, "zone", t, &n) == ESP_OK && atoi(t) >= -720 && atoi(t) <= 840) s_zone = atoi(t);
    s_since_ja = nvs_get_u32(h, "since_ja", &v) == ESP_OK && v;
}
/* Written by a version that knew no other language: it had left its manuals' marks, settings or pages. Looked at once, at the first start of this version */
static void place_first(void) {
    nvs_handle_t h;
    uint32_t v;
    char t[16];
    uint8_t b[256];
    size_t n = sizeof(t), m = sizeof(b), k = sizeof(b);
    if (nvs_open(HANA_NVS, NVS_READWRITE, &h) != ESP_OK) return;
    if (nvs_get_u32(h, "since_ja", &v) != ESP_OK) {
        s_since_ja = nvs_get_str(h, "readme", t, &n) == ESP_OK || nvs_get_blob(h, "config", b, &m) == ESP_OK || nvs_get_blob(h, "last", b, &k) == ESP_OK;
        nvs_set_u32(h, "since_ja", s_since_ja);
        nvs_commit(h);
    }
    nvs_close(h);
}
static void zone_save(void) {
    nvs_handle_t h;
    char t[12];
    snprintf(t, sizeof(t), "%d", s_zone);
    if (nvs_open(HANA_NVS, NVS_READWRITE, &h) != ESP_OK) return;
    nvs_set_str(h, "zone", t);
    nvs_commit(h);
    nvs_close(h);
}

static void config_load(void) {
    nvs_handle_t h;
    hana_config_t c;
    size_t n = sizeof(c);
    memcpy(s_rules, HANA_RULES_FIRST, sizeof(s_rules));
    place_first();
    if (nvs_open(HANA_NVS, NVS_READONLY, &h) != ESP_OK) return;
    place_load(h);
    /* The old first_screen byte said nothing about the firmware version. */
    char chosen[sizeof(HANA_VERSION)];
    size_t len = sizeof(chosen);
    s_first_chose = nvs_get_str(h, "first_version", chosen, &len) == ESP_OK &&
                    len == sizeof(chosen) && !memcmp(chosen, HANA_VERSION, sizeof(chosen));
    c = s_cfg;                 /* 前の版が書いた短いものなら、足りない後ろは初期値のまま */
    if (nvs_get_blob(h, "config", &c, &n) == ESP_OK && n <= sizeof(c) && n >= offsetof(hana_config_t, refresh_ms)) {
        bool ok = c.refresh_ms >= 0 && c.refresh_ms <= 60000 && c.screen_off_min >= 0 && c.screen_off_min <= 1440 && c.interval_s >= 2 && c.interval_s <= 60 && c.segment_s >= 30 && c.segment_s <= 900 && c.brightness >= 5 && c.brightness <= 100 &&
                  c.battery_min >= 3 && c.battery_min <= 240 && c.volume >= 0 && c.volume <= 100;
        for (int i = 0; i < 5; i++) ok = ok && memchr(c.show[i], 0, sizeof(c.show[i])) && field_ok(c.show[i]);
        if (!memchr(c.lang, 0, sizeof(c.lang)) || (strcmp(c.lang, "ja") != 0 && strcmp(c.lang, "en") != 0)) c.lang[0] = 0;
        c.miles = c.miles == 1;
        c.fahrenheit = c.fahrenheit == 1;
        if (ok) s_cfg = c;
    }
    hana_rule_t r[HANA_RULES];
    n = sizeof(r);
    if (nvs_get_blob(h, "rules", r, &n) == ESP_OK && n == sizeof(r)) {
        bool ok = true;
        for (int i = 0; i < HANA_RULES; i++) {
            ok = ok && memchr(r[i].field, 0, sizeof(r[i].field)) && memchr(r[i].say, 0, sizeof(r[i].say)) && (!r[i].field[0] || field_ok(r[i].field));
        }
        if (ok) memcpy(s_rules, r, sizeof(r));
    }
    nvs_close(h);
}

static void rules_save(void) {
    nvs_handle_t h;
    hana_rule_t r[HANA_RULES];
    xSemaphoreTake(s_lock, portMAX_DELAY);
    memcpy(r, s_rules, sizeof(r));
    xSemaphoreGive(s_lock);
    if (nvs_open(HANA_NVS, NVS_READWRITE, &h) != ESP_OK) return;
    nvs_set_blob(h, "rules", r, sizeof(r));
    nvs_commit(h);
    nvs_close(h);
}

/* 別の車になった: 「この車で返事をもらった」をやり直す */
void hana_raw_forget(void) { hana_collect_forget(); }

static void config_save(void) {
    nvs_handle_t h;
    hana_config_t c;
    hana_config_get(&c);
    if (nvs_open(HANA_NVS, NVS_READWRITE, &h) != ESP_OK) return;
    nvs_set_blob(h, "config", &c, sizeof(c));
    nvs_commit(h);
    nvs_close(h);
}

/* 直す値だけ受け取る。1 つでもおかしければ何も変えない。 */
static const char *configure(const cJSON *p) {
    hana_config_t c;
    hana_config_get(&c);
    const struct { const char *name; int *at; int lo, hi; } num[] = {
        {"interval_s", &c.interval_s, 2, 60}, {"upload_s", &c.segment_s, 30, 900}, {"brightness", &c.brightness, 5, 100},
        {"battery_min", &c.battery_min, 3, 240}, {"volume", &c.volume, 0, 100}, {"screen_off_min", &c.screen_off_min, 0, 1440}};
    for (size_t i = 0; i < sizeof(num) / sizeof(num[0]); i++) {
        const cJSON *x = cJSON_GetObjectItemCaseSensitive(p, num[i].name);
        if (!x) continue;
        double v = cJSON_IsNumber(x) ? x->valuedouble : cJSON_IsString(x) ? atof(x->valuestring) : -1;
        if (v < num[i].lo || v > num[i].hi) return "out of range: interval_s 2-60, upload_s 30-900, brightness 5-100, battery_min 3-240, volume 0-100, screen_off_min 0-1440 (0: never)";
        *num[i].at = (int)v;
    }
    const cJSON *rf = cJSON_GetObjectItemCaseSensitive(p, "refresh_s");
    if (rf) {
        double v = cJSON_IsNumber(rf) ? rf->valuedouble : cJSON_IsString(rf) ? atof(rf->valuestring) : -1;
        if (v < 0 || v > 60) return "refresh_s must be 0-60 (0: the same as interval_s)";
        c.refresh_ms = v > 0 && v < 0.2 ? 200 : (int)(v * 1000);
    }
    const cJSON *show = cJSON_GetObjectItemCaseSensitive(p, "show");
    if (show) {
        if (!cJSON_IsString(show)) return "show must be a comma-separated string";
        char buf[80], *save = NULL;
        snprintf(buf, sizeof(buf), "%s", show->valuestring);
        int n = 0;
        for (char *f = strtok_r(buf, ", ", &save); f; f = strtok_r(NULL, ", ", &save)) {
            if (n == 5 || !field_ok(f)) return "show takes 1-5 of: soc,dash,power,speed,temp,range,v12,soh,odo,volts,amps,cells,rpm,torque,aux,ac,heater,outside,coolant,oil,fuel";
            snprintf(c.show[n++], sizeof(c.show[0]), "%s", f);
        }
        if (!n) return "show is empty";
        /* 残りは今の並びから重ならないものを詰める */
        size_t all;
        const hana_field_t *f = hana_fields(&all);
        for (size_t i = 0; n < 5 && i < all; i++) {
            bool used = false;
            for (int k = 0; k < n; k++) used = used || strcmp(c.show[k], f[i].key) == 0;
            if (!used) snprintf(c.show[n++], sizeof(c.show[0]), "%s", f[i].key);
        }
    }
    const char *lang = text_of(p, "language"), *units = text_of(p, "units");
    if (lang) {
        if (strcmp(lang, "auto") != 0 && strcmp(lang, "ja") != 0 && strcmp(lang, "en") != 0) return "language is ja, en or auto (Japanese when the phone is on Japan's time, otherwise English)";
        snprintf(c.lang, sizeof(c.lang), "%s", strcmp(lang, "auto") == 0 ? "" : lang);
    }
    if (units) {
        char buf[24], *save = NULL;
        snprintf(buf, sizeof(buf), "%s", units);
        for (char *w = strtok_r(buf, ", ", &save); w; w = strtok_r(NULL, ", ", &save)) {
            if (strcmp(w, "km") == 0 || strcmp(w, "mi") == 0) c.miles = w[0] == 'm';
            else if (strcmp(w, "C") == 0 || strcmp(w, "F") == 0) c.fahrenheit = w[0] == 'F';
            else return "units are km or mi, and C or F: for example \"mi,F\"";
        }
    }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_cfg = c;
    taste_now();
    xSemaphoreGive(s_lock);
    s_cfg_dirty = true;   /* 保存は記録のタスクで（通信のタスクを止めない） */
    hana_soon();
    return NULL;
}

/* ---- 頼まれた計測・印・お知らせ ---- */

static const struct { const char *name; hana_group_t group; } ITEMS[] = {
    {"temps", HANA_GROUP_TEMPS}, {"cells", HANA_GROUP_CELLS}, {"12v", HANA_GROUP_BATT12},
    {"range", HANA_GROUP_RANGE}, {"climate", HANA_GROUP_CLIMATE}, {"motor", HANA_GROUP_MOTOR}, {"engine", HANA_GROUP_ENGINE}, {"temps", HANA_GROUP_ENGINE},      /* coolant and oil are temperatures, too */
};
#define ITEM_COUNT (sizeof(ITEMS) / sizeof(ITEMS[0]))

/* Muse は数を文字で送ってくることもある。 */
static bool number_of(const cJSON *p, const char *k, double *out) {
    const cJSON *x = cJSON_GetObjectItemCaseSensitive(p, k);
    if (cJSON_IsNumber(x)) { *out = x->valuedouble; return true; }
    if (!cJSON_IsString(x)) return false;
    char *end;
    *out = strtod(x->valuestring, &end);
    return end != x->valuestring && !*end;
}

static void rec_stop(hana_snap_t *s, const void *a) { (void)a; s->rec_until_ms = 0; }

static const char *cmd_record(const cJSON *p) {
    double every = 5, minutes = 30;
    if (cJSON_HasObjectItem(p, "interval_s") && !number_of(p, "interval_s", &every)) return "interval_s must be a number";
    if (cJSON_HasObjectItem(p, "minutes") && !number_of(p, "minutes", &minutes)) return "minutes must be a number";
    if (minutes == 0) {   /* おしまい: すぐ送る */
        hana_update(rec_stop, NULL);
        hana_store_close();
        hana_sync_now();
        return NULL;
    }
    if (every < 2 || every > 60 || minutes < 1 || minutes > 240) return "interval_s 2-60, minutes 1-240 (0 stops)";
    const char *items = text_of(p, "items");
    char list[48] = "", buf[80], *save = NULL;
    snprintf(buf, sizeof(buf), "%s", items ? items : "temps");
    for (char *t = strtok_r(buf, ", ", &save); t; t = strtok_r(NULL, ", ", &save)) {
        size_t i = 0;
        while (i < ITEM_COUNT && strcmp(t, ITEMS[i].name) != 0) i++;
        if (i == ITEM_COUNT) return "items: temps,cells,12v,range,climate,motor,engine (charge, power, speed and gear are always recorded)";
        if (strstr(list, t)) continue;
        if (list[0]) strlcat(list, ",", sizeof(list));
        strlcat(list, t, sizeof(list));
    }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    snprintf(s_snap.rec_items, sizeof(s_snap.rec_items), "%s", list);
    hana_note_clean(s_snap.rec_label, sizeof(s_snap.rec_label), text_of(p, "label") ? text_of(p, "label") : "");
    s_snap.rec_every_s = (int)every;
    s_snap.rec_until_ms = now_ms() + (int64_t)(minutes * 60000);
    xSemaphoreGive(s_lock);
    hana_soon();
    return NULL;
}

static const char *cmd_mark(const cJSON *p) {
    const char *t = text_of(p, "text");
    if (!t || !*t) return "text is missing";
    xSemaphoreTake(s_lock, portMAX_DELAY);
    bool rows = s_snap.trip[0] != 0;                 /* 走行（充電）を記録している間だけ、印を付ける行がある。車が OFF のときに預かると、何分もあとの行に付くか、電源が切れて消える */
    if (rows) hana_note_clean(s_mark, sizeof(s_mark), t);
    xSemaphoreGive(s_lock);
    if (!rows) {
        hana_event("mark: %.50s", t);
        return "nothing is being recorded right now (the car is off), so there is no row to mark. The moment is noted among the events that hanadata.py health lists. Write it down yourself, too, or call again when the car is on";
    }
    hana_soon();
    return NULL;
}

static const char *alert(const cJSON *p, bool person) {
    const char *rm = text_of(p, "remove"), *err = NULL;
    double x;
    bool changed = true;
    const hana_field_t *q = !rm && person && text_of(p, "value") ? hana_field(text_of(p, "value")) : NULL;
    if (q && !(q->has & hana_collect_could())) return "this car doesn't give that value, so nothing was set. hana.car with text finds what it gives; a background program can watch any of those";
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (rm) {
        if (!hana_rule_remove(s_rules, s_rule_state, rm, !person)) err = person ? "no such alert" : "no program has set such an alert, and what the person has set stays";
    } else {
        const char *f = text_of(p, "value"), *ask = text_of(p, "ask_muse");
        char say[HANA_SAY_MAX];
        hana_note_clean(say, sizeof(say), text_of(p, "say") ? text_of(p, "say") : "");
        bool a = person && ((ask && strcmp(ask, "true") == 0) || cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(p, "ask_muse")));
        if (!f) err = "value is missing";
        else if (number_of(p, "above", &x)) err = hana_rule_set(s_rules, s_rule_state, f, '>', x, say, a, !person, &changed);
        else if (number_of(p, "below", &x)) err = hana_rule_set(s_rules, s_rule_state, f, '<', x, say, a, !person, &changed);
        else err = "give above or below as a number";
    }
    xSemaphoreGive(s_lock);
    if (!err && changed) s_rules_dirty = true;       /* a program may say the same every few seconds: the flash isn't written for that */
    return err;
}
static const char *cmd_alert(const cJSON *p) { return alert(p, true); }
static const char *cmd_alert_of_program(const cJSON *p) { return alert(p, false); }

/* ---- how old is each value? ---- */

/* A round carries on what it hasn't read: the temperatures come once a minute, the battery's health once a drive. But what doesn't come any more (its computer is left alone, or nobody wants it read) has to
 * go after a while. Otherwise everybody takes it for new: the driver, programs, Muse */
#define OLD_MS 20000                    /* read in every round, and missing for three rounds and so long */
#define OLD_SLOW_MS 210000              /* read once a minute: that is three times, too */
#define OLD_RANGE_MS 900000             /* the Leaf's meter often has no number for the range, for minutes. The last one is still about right then */
static struct {                         /* of this drive; s_lock */
    uint32_t seen, gone, told;          /* HANA_HAS_*: read at all / not any more / the driver knows that its alert is blind */
    uint8_t missed[32];
    int64_t at[32];                     /* read last */
} s_age;
static uint32_t s_idle;                 /* HANA_HAS_*: nobody wants it now, so it isn't asked for */
static uint32_t grown_old(uint32_t got, bool drives) {
    static const uint32_t OFTEN = HANA_HAS_SOC | HANA_HAS_SHIFT | HANA_HAS_POWER | HANA_HAS_SPEED | HANA_HAS_RPM | HANA_HAS_TORQUE, STANDING = HANA_HAS_PLUG | HANA_HAS_CHARGE_MODE | HANA_HAS_OBC, ONCE = HANA_HAS_SOH | HANA_HAS_QC | HANA_HAS_AC;
    int64_t t = now_ms();
    uint32_t gone = 0;
    for (int i = 0; i < 32; i++) {
        uint32_t b = 1u << i;
        if (got & b) { s_age.at[i] = t; s_age.missed[i] = 0; continue; }
        if (!(s_age.seen & b) || (b & ONCE) || (drives && (b & STANDING))) continue;      /* these aren't asked for now */
        if (s_age.missed[i] < 255) s_age.missed[i]++;
        if (s_age.missed[i] >= 3 && t - s_age.at[i] >= (b & (OFTEN | STANDING) ? OLD_MS : b == HANA_HAS_RANGE ? OLD_RANGE_MS : OLD_SLOW_MS)) gone |= b;
    }
    s_age.seen |= got;
    s_age.gone = gone & ~s_idle;
    return gone;
}

/* 今回読んだ値で条件を見る。当てはまれば画面と音（hana_alert_next）、頼まれていれば Muse にも。 */
static void alerts_check(const hana_values_t *v, uint32_t fresh) {
    hana_rule_t r;
    char what[48];
    xSemaphoreTake(s_lock, portMAX_DELAY);
    int i = hana_rule_check(s_rules, s_rule_state, v, fresh);
    if (i >= 0) {
        s_rule_state[i].at = now_ms();
        r = s_rules[i];
        hana_rule_text(what, sizeof(what), &r, s_rule_state[i].x);
        /* 記録にも残す（印と同じ列） */
        if (!s_mark[0]) { char n[80]; snprintf(n, sizeof(n), HANA_T("Alert: %s", "お知らせ: %s"), what); hana_note_clean(s_mark, sizeof(s_mark), n); }
    }
    /* An alert that can't watch its value any more: on the road the driver is told, once for each value */
    for (int k = 0; k < HANA_RULES && hana_state_of(v) == HANA_DRIVE; k++) {
        const hana_field_t *f = hana_field(s_rules[k].field);
        if (!f || !(s_age.gone & f->has) || (v->has & f->has) || (s_age.told & f->has) || s_rule_state[k].tell) continue;
        s_age.told |= f->has;
        s_rule_state[k].tell = HANA_TELL_BLIND;
        hana_event("alert on %s: its value isn't read any more", f->key);
    }
    xSemaphoreGive(s_lock);
    if (i < 0) return;
    ESP_LOGI(TAG, "alert: %s %c %.1f", r.field, r.op, r.limit);
    hana_event("alert: %s %c %.1f", r.field, r.op, r.limit);
    int level;
    if (hana_talk_state(&level) == HANA_TALK_THINKING) hana_beep();          /* nobody speaks right now: at least the tone comes in time. The words come when the talk is over (hana_alert_next) */
    if (r.ask) {
        char t[256];
        if (hana_taste().ja) snprintf(t, sizeof(t), "車のハナスメーター（車載の機器）からの自動のお知らせ: %s。%s%s 運転中なので、短く一言で教えて。", what, r.say, r.say[0] ? "。" : "");
        else snprintf(t, sizeof(t), "Automatic notice from Hanasumeter, the gadget in my car: %s. %s%s I'm driving, so tell me in one short sentence.", what, r.say, r.say[0] ? "." : "");
        hana_sync_ask(t);
    }
}

/* ---- Muse に返す JSON ---- */

static void num(cJSON *o, const char *k, double v, double unit) { cJSON_AddNumberToObject(o, k, round(v / unit) * unit); }

/* what came earlier in this drive and doesn't any more: how many seconds ago it came last */
static void not_read(cJSON *to) {
    static const struct { uint32_t has; const char *name; } MORE[] = {{HANA_HAS_SHIFT, "gear"}, {HANA_HAS_PLUG, "plug"}, {HANA_HAS_CHARGE_MODE, "charge_mode"}, {HANA_HAS_OBC, "obc_kw"}};
    int age[32];
    size_t n;
    const hana_field_t *f = hana_fields(&n);
    xSemaphoreTake(s_lock, portMAX_DELAY);
    uint32_t gone = s_age.gone, has = s_snap.v.has;
    for (int i = 0; i < 32; i++) age[i] = (int)((now_ms() - s_age.at[i]) / 1000);
    xSemaphoreGive(s_lock);
    cJSON *o = NULL;
    for (size_t i = 0; i < n + sizeof(MORE) / sizeof(MORE[0]); i++) {
        uint32_t b = i < n ? f[i].has : MORE[i - n].has;
        if (!(gone & b) || (has & b)) continue;
        if (!o) o = cJSON_AddObjectToObject(to, "not_read_any_more");
        cJSON_AddNumberToObject(o, i < n ? f[i].key : MORE[i - n].name, age[__builtin_ctz(gone & b)]);
        gone &= ~b;                      /* volts and amps go with the power: named once */
    }
}

static char s_refuses[44];           /* the last setting the adapter didn't take, and what it said instead (hana_elm_t.refused) */
static cJSON *status_object(void) {
    hana_rule_t *rules = malloc(sizeof(s_rules));
    hana_snap_t *s = malloc(sizeof(*s));
    cJSON *o = cJSON_CreateObject();
    if (!s || !o || !rules) { free(s); free(rules); cJSON_Delete(o); return NULL; }
    hana_get(s);
    xSemaphoreTake(s_lock, portMAX_DELAY);
    memcpy(rules, s_rules, sizeof(s_rules));
    xSemaphoreGive(s_lock);
    hana_config_t c;
    hana_config_get(&c);
    char iso[32];
    static const char *const LINK[] = {"searching_adapter", "waiting_for_car", "car_off", "reading", "adapter_unsupported"};
    cJSON_AddStringToObject(o, "recorder", LINK[s->link]);
    cJSON_AddStringToObject(o, "car", hana_pack()->words);
    if (s->link == HANA_LINK_READING) cJSON_AddStringToObject(o, "car_state", hana_state_name(s->state));
    else if (hana_nobody()) cJSON_AddStringToObject(o, "next", "nothing in this car has answered yet: call hana.car");
    if (s->link != HANA_LINK_READING && s_refuses[0]) cJSON_AddStringToObject(o, "adapter_refuses", s_refuses);      /* another adapter than the author's: this is what a report has to say */
    if (s->read_ms) {
        cJSON *v = cJSON_AddObjectToObject(o, "last_values");
        const hana_values_t *x = &s->v;
        hana_time_iso(iso, sizeof(iso), s->read_at);
        cJSON_AddStringToObject(v, "time", iso);
        num(v, "age_s", (now_ms() - s->read_ms) / 1000.0, 1);
        if (x->has & HANA_HAS_SOC) num(v, "soc_pct", x->soc, .01);
        if (x->has & HANA_HAS_DASH) num(v, "soc_dash_pct", x->soc_dash, 1);
        if (x->has & HANA_HAS_POWER) { num(v, "power_kw", x->power_kw, .01); num(v, "pack_v", x->pack_v, .1); num(v, "current_a", x->current_a, .01); }
        if (x->has & HANA_HAS_SPEED) num(v, "speed_kmh", x->speed_kmh, .1);
        if (x->has & HANA_HAS_SHIFT) { char g[2] = {x->shift, 0}; cJSON_AddStringToObject(v, "gear", g); }
        if (x->has & HANA_HAS_TEMP1) num(v, "bat_t1_c", x->temp_c[0], .1);
        if (x->has & HANA_HAS_TEMP2) num(v, "bat_t2_c", x->temp_c[1], .1);
        if (x->has & HANA_HAS_TEMP4) num(v, "bat_t4_c", x->temp_c[3], .1);
        if (x->has & HANA_HAS_V12) num(v, "v12", x->v12, .01);
        if (x->has & HANA_HAS_CELLS) { num(v, "cell_min_mv", x->cell_min_mv, 1); num(v, "cell_max_mv", x->cell_max_mv, 1); }
        if (x->has & HANA_HAS_SOH) num(v, "soh_pct", x->soh, .01);
        if (x->has & HANA_HAS_ODO) num(v, "odo_km", x->odo_km, 1);
        if (x->has & HANA_HAS_RANGE) num(v, "range_km", x->range_km, 1);
        if (x->has & HANA_HAS_PLUG) num(v, "plug", x->plug, 1);
        if (x->has & HANA_HAS_CHARGE_MODE) num(v, "charge_mode", x->charge_mode, 1);
        if (x->has & HANA_HAS_OBC) num(v, "obc_kw", x->obc_kw, .1);
        if (x->has & HANA_HAS_RPM) num(v, "motor_rpm", x->motor_rpm, 1);
        if (x->has & HANA_HAS_TORQUE) num(v, "motor_nm", x->motor_nm, .1);
        if (x->has & HANA_HAS_AUX) num(v, "aux_kw", x->aux_kw, .1);
        if (x->has & HANA_HAS_AC_KW) num(v, "ac_kw", x->ac_kw, .01);
        if (x->has & HANA_HAS_HEATER) num(v, "heater_kw", x->heater_kw, .01);
        if (x->has & HANA_HAS_OUTSIDE) num(v, "outside_c", x->outside_c, .1);
        if (x->has & HANA_HAS_COOLANT) num(v, "coolant_c", x->coolant_c, 1);
        if (x->has & HANA_HAS_OIL) num(v, "oil_c", x->oil_c, 1);
        if (x->has & HANA_HAS_FUEL) num(v, "fuel_pct", x->fuel_pct, .1);
        if (x->has & HANA_HAS_QC) num(v, "quick_charges", x->qc_count, 1);
        if (x->has & HANA_HAS_AC) num(v, "normal_charges", x->ac_count, 1);
        not_read(v);
    }
    hana_fix_t f;
    if (hana_gps_now(&f)) {                          /* 差し込み口に GPS があるときだけ */
        cJSON *q = cJSON_AddObjectToObject(o, "place");
        num(q, "lat", f.lat, .000001);
        num(q, "lon", f.lon, .000001);
        if (!isnan(f.height)) num(q, "height_m", f.height, 1);
        if (!isnan(f.heading)) num(q, "heading", f.heading, 1);
        num(q, "satellites", f.satellites, 1);
    }
    if (s->trip[0]) cJSON_AddStringToObject(o, "trip", s->trip);
    if (s->rec_until_ms > now_ms()) {
        cJSON *q = cJSON_AddObjectToObject(o, "measuring");
        cJSON_AddStringToObject(q, "items", s->rec_items);
        cJSON_AddStringToObject(q, "label", s->rec_label);
        cJSON_AddNumberToObject(q, "interval_s", s->rec_every_s);
        num(q, "minutes_left", (s->rec_until_ms - now_ms()) / 60000.0, .1);
    }
    cJSON *al = cJSON_AddArrayToObject(o, "alerts");
    const uint32_t could = hana_collect_could();
    for (int i = 0; i < HANA_RULES; i++) {
        if (!rules[i].field[0]) continue;
        cJSON *a = cJSON_CreateObject();
        cJSON_AddStringToObject(a, "value", rules[i].field);
        cJSON_AddNumberToObject(a, rules[i].op == '>' ? "above" : "below", rules[i].limit);
        if (rules[i].say[0]) cJSON_AddStringToObject(a, "say", rules[i].say);
        if (rules[i].ask) cJSON_AddBoolToObject(a, "ask_muse", true);
        if (rules[i].by == HANA_BY_PROGRAM) cJSON_AddBoolToObject(a, "set_by_a_program", true);
        const hana_field_t *q = hana_field(rules[i].field);
        if (q && !(q->has & could)) cJSON_AddBoolToObject(a, "not_in_this_car", true);
        cJSON_AddItemToArray(al, a);
    }
    if (s->link == HANA_LINK_CAR_OFF) num(o, "adapter_12v", s->obd_volts, .1);
    cJSON_AddNumberToObject(o, "files_waiting", s->queued);
    hana_time_iso(iso, sizeof(iso), s->sent_at);
    if (iso[0]) cJSON_AddStringToObject(o, "last_upload", iso);
    cJSON_AddBoolToObject(o, "usb_power", s->usb);
    if (s->battery >= 0) cJSON_AddNumberToObject(o, "recorder_battery_pct", s->battery);
    cJSON *g = cJSON_AddObjectToObject(o, "settings");
    cJSON_AddNumberToObject(g, "interval_s", c.interval_s);
    cJSON_AddNumberToObject(g, "refresh_s", c.refresh_ms / 1000.0);
    cJSON_AddNumberToObject(g, "upload_s", c.segment_s);
    cJSON_AddNumberToObject(g, "brightness", c.brightness);
    cJSON_AddNumberToObject(g, "battery_min", c.battery_min);
    cJSON_AddNumberToObject(g, "volume", c.volume);
    cJSON_AddNumberToObject(g, "screen_off_min", c.screen_off_min);
    cJSON_AddStringToObject(g, "language", c.lang[0] ? c.lang : hana_taste().ja ? "ja (auto)" : "en (auto)");
    cJSON_AddStringToObject(g, "units", c.miles ? c.fahrenheit ? "mi,F" : "mi,C" : c.fahrenheit ? "km,F" : "km,C");
    char show[64] = "";
    for (int i = 0; i < 5; i++) { if (i) strlcat(show, ",", sizeof(show)); strlcat(show, c.show[i], sizeof(show)); }
    cJSON_AddStringToObject(g, "show", show);
    hana_prog_status(o);
    cJSON_AddStringToObject(o, "data_folder", HANA_REMOTE_DIR);
    cJSON_AddStringToObject(o, "read_first", HANA_REMOTE_DIR "/README.md");
    cJSON_AddStringToObject(o, "firmware", HANA_VERSION);
    if (hana_rehearsal()) cJSON_AddStringToObject(o, "rehearsal", "these values come from a fake car on a PC, not from the real one");
    free(s);
    free(rules);
    return o;
}

static char *print(cJSON *o) {
    char *t = o ? cJSON_PrintUnformatted(o) : NULL;
    cJSON_Delete(o);
    return t;
}
char *hana_status_json(void) { return print(status_object()); }

static char *command(const char *name, const char *params, bool person) {
    const char *err = NULL, *adapter = NULL;
    static const struct { const char *name; const char *(*run)(const cJSON *p); } CMD[] = {
        {"hana.configure", configure}, {"hana.record", cmd_record}, {"hana.mark", cmd_mark}, {"hana.alert", cmd_alert}};
    const char *(*run)(const cJSON *) = NULL;
    for (size_t i = 0; i < sizeof(CMD) / sizeof(CMD[0]); i++) if (strcmp(name, CMD[i].name) == 0) run = CMD[i].run;
    if (run == cmd_alert && !person) run = cmd_alert_of_program;
    if (run) {
        cJSON *p = params ? cJSON_Parse(params) : NULL;
        if (run == configure && cJSON_HasObjectItem(p, "adapter")) {      /* not for programs: a page could cut the link again and again */
            const char *w = text_of(p, "adapter");
            if (!person || !w || strcmp(w, "forget") != 0) err = "adapter: forget, and only from Muse. The gadget then takes the next OBD adapter it finds";
            else adapter = "forgotten: the gadget takes the next OBD adapter it finds, so the old one has to be out of the car. Nothing else has been changed: records, screens, settings and what is known about the car stay";
        }
        double x;
        if (run == configure && !person && ((number_of(p, "volume", &x) && x < 20) || (number_of(p, "brightness", &x) && x < 30)))
            err = "a program can't set the volume below 20 or the brightness below 30: the driver's alerts need both. For its own screen there is hana.brightness(), and beep, sound and notify can be quiet by themselves";
        if (!err) err = cJSON_IsObject(p) ? run(p) : "no parameters";
        cJSON_Delete(p);
        if (!err && adapter) s_forget = true;
    } else if (strcmp(name, "hana.sync") == 0) {
        hana_store_close();
        hana_collect_close();
        hana_sync_now();
    }
    /* Muse に届くのは ok・payload・error.message だけ。ほかの所に書いたものは SDK が捨てる（2026-12-24 まで、値も理由も届いていなかった） */
    cJSON *o = cJSON_CreateObject();
    if (!o) return NULL;
    cJSON_AddBoolToObject(o, "ok", !err);
    if (err) cJSON_AddStringToObject(cJSON_AddObjectToObject(o, "error"), "message", err);
    else {
        cJSON *s = status_object();
        if (adapter) cJSON_AddStringToObject(s, "adapter", adapter);
        cJSON_AddItemToObject(o, "payload", s);
    }
    return print(o);
}
char *hana_command(const char *name, const char *params) { return command(name, params, false); }
char *hana_command_of_muse(const char *name, const char *params) {
    if (strcmp(name, "hana.status") != 0 && strcmp(name, "hana.sync") != 0) hana_someone();      /* these two want nothing from the car */
    return command(name, params, true);
}

/* ---- 走行 ---- */

static volatile bool s_rehearsal;
bool hana_rehearsal(void) { return s_rehearsal; }
#if HANA_BENCH
static volatile bool s_soak;
bool hana_soak(void) { return s_soak; }
#endif

static struct {
    char id[24];           /* 空: 走行していない */
    int64_t start_ms, seg_ms, slow_ms, ok_ms, row_ms;
    int64_t want_ms[6];    /* 画面のために読み足した時刻 */
    uint32_t got;          /* 前の 1 行のあとに読めた値 */
    hana_values_t v;
    bool fresh, soc_late;  /* the first trip since the gadget started / its first round had no charge: whether somebody has charged it meanwhile shows as soon as there is one */
} s_trip;

/* A proven car's stand where they always have. Any other has a place of its own, with its name: a charge is only between two moments of the same car */
typedef struct { char car[24]; hana_last_t l; } last_other_t;
static void last_put(nvs_handle_t h, const hana_last_t *l) {
    if (hana_pack()->proven) { nvs_set_blob(h, "last", l, sizeof(*l)); return; }
    last_other_t o = {.l = *l};
    snprintf(o.car, sizeof(o.car), "%s", hana_pack()->id);
    nvs_set_blob(h, "last2", &o, sizeof(o));
}
static bool last_get(nvs_handle_t h, hana_last_t *l) {
    size_t n = sizeof(*l);
    if (hana_pack()->proven) return nvs_get_blob(h, "last", l, &n) == ESP_OK && n == sizeof(*l);
    last_other_t o;
    char id[sizeof(o.car)];
    n = sizeof(o);
    snprintf(id, sizeof(id), "%s", hana_pack()->id);
    if (nvs_get_blob(h, "last2", &o, &n) != ESP_OK || n != sizeof(o) || memcmp(o.car, id, strlen(id) + 1) != 0) return false;
    *l = o.l;
    return true;
}
bool hana_odo_goes_on(void) {
    nvs_handle_t h;
    hana_last_t l = {0};
    if (!(s_trip.v.has & HANA_HAS_ODO) || nvs_open(HANA_NVS, NVS_READONLY, &h) != ESP_OK) return false;
    bool have = last_get(h, &l);
    nvs_close(h);
    return have && l.odo_km > 0 && s_trip.v.odo_km >= l.odo_km && s_trip.v.odo_km - l.odo_km <= 200;
}
static void last_save(void) {
    if (!(s_trip.v.has & HANA_HAS_SOC) || hana_rehearsal()) return;
    hana_last_t l = {.at = time(NULL), .soc = s_trip.v.soc, .odo_km = s_trip.v.odo_km, .qc_count = s_trip.v.qc_count, .ac_count = s_trip.v.ac_count};
    if (!hana_time_valid((time_t)l.at)) l.at = 0;
    nvs_handle_t h;
    if (nvs_open(HANA_NVS, NVS_READWRITE, &h) != ESP_OK) return;
    last_put(h, &l);
    nvs_commit(h);
    nvs_close(h);
}

/* 前に降りてから電池が増えていれば、その間の充電として 1 件残す（車 OFF の充電中は読めないので）。 */
static void charge_check(void) {
    static bool later;
    if (!s_trip.soc_late) s_trip.fresh = !later;     /* 起動してから、はじめての走行 */
    later = true;
    s_trip.soc_late = false;
    if (hana_rehearsal()) return;
    nvs_handle_t h;
    hana_last_t l = {0};
    if (nvs_open(HANA_NVS, NVS_READONLY, &h) != ESP_OK) return;
    bool have = last_get(h, &l);
    nvs_close(h);
    if (have && (s_trip.v.has & HANA_HAS_ODO) && l.odo_km > s_trip.v.odo_km) {   /* 走行距離が減った = 別の車 */
        ESP_LOGW(TAG, "another car: %d km after %d km", s_trip.v.odo_km, l.odo_km);
        hana_event("another car: %d km after %d km", s_trip.v.odo_km, l.odo_km);
        hana_raw_forget();
        return;
    }
    s_trip.soc_late = !(s_trip.v.has & HANA_HAS_SOC);
    double kwh;
    const char *kind;
    /* 10 分以内なら、走行の途中で再起動したか、電波が切れていただけかもしれない（下り坂の回生で残量は増える）。ただし、起動したままで、距離も動いていないなら、充電。
     * 車を切って急速充電をしている間に、10 分以内にドアを開けると、その分がまるごと消えていた */
    if ((s_trip.fresh || s_trip.v.odo_km > l.odo_km + 1) && have && l.at && hana_time_valid(time(NULL)) && time(NULL) - l.at < 600) return;
    if (!have || s_trip.v.own_charge || !hana_charge_between(&l, &s_trip.v, hana_pack()->full_volts, &kwh, &kind)) return;
    char a[32], b[32], est[16] = "null", name[64], json[420];
    hana_time_iso(a, sizeof(a), (time_t)l.at);
    hana_time_iso(b, sizeof(b), time(NULL));
    if (kwh > 0) snprintf(est, sizeof(est), "%.2f", kwh);   /* 0: how much fits into this battery isn't known */
    int k = snprintf(json, sizeof(json),
                     "{\"parked_at\":\"%s\",\"found_at\":\"%s\",\"soc_from_pct\":%.2f,\"soc_to_pct\":%.2f,"
                     "\"kwh_into_battery_estimate\":%s,\"kind\":\"%s\",\"odo_from_km\":%d,\"odo_to_km\":%d,"
                     "\"note\":\"inferred from the values before and after; the actual start, end and power are unknown\"}\n",
                     a, b, l.soc, s_trip.v.soc, est, kind, l.odo_km, s_trip.v.odo_km);
    snprintf(name, sizeof(name), "charge-%s.json", s_trip.id);
    if (k > 0 && k < (int)sizeof(json)) hana_store_put(name, json, (size_t)k);
    ESP_LOGI(TAG, "charge while parked: %.1f%% -> %.1f%%", l.soc, s_trip.v.soc);
}

static void trip_begin(void) {
    memset(&s_trip, 0, sizeof(s_trip));
    xSemaphoreTake(s_lock, portMAX_DELAY);
    memset(&s_age, 0, sizeof(s_age));
    xSemaphoreGive(s_lock);
    time_t t = time(NULL);
    if (hana_time_valid(t)) {
        struct tm tm;
        localtime_r(&t, &tm);
        strftime(s_trip.id, sizeof(s_trip.id), hana_soak() ? "x%Y%m%d-%H%M%S" : "%Y%m%d-%H%M%S", &tm);
    } else {   /* 時計がまだ合っていない */
        nvs_handle_t h;
        uint32_t n = 0;
        if (nvs_open(HANA_NVS, NVS_READWRITE, &h) == ESP_OK) {
            nvs_get_u32(h, "trip_no", &n);
            nvs_set_u32(h, "trip_no", ++n);
            nvs_commit(h);
            nvs_close(h);
        }
        snprintf(s_trip.id, sizeof(s_trip.id), "noclock-%06lu", (unsigned long)n);
    }
    s_trip.start_ms = s_trip.seg_ms = now_ms();
    if (s_trend) {
        xSemaphoreTake(s_trend_lock, portMAX_DELAY);
        hana_trend_new_trip(s_trend);
        xSemaphoreGive(s_trend_lock);
    }
    hana_update(set_trip, s_trip.id);
    hana_collect_trip(s_trip.id);
    hana_gps_look();                                 /* 起動のあとで挿されたかもしれない */
    ESP_LOGI(TAG, "trip %s", s_trip.id);
}

static void trip_end(const char *why) {
    if (!s_trip.id[0]) return;
    ESP_LOGI(TAG, "trip %s ended (%s)", s_trip.id, why);
    char mark[sizeof(s_mark)];                       /* まだ行に付いていない印: 次の走行の行に付けない */
    xSemaphoreTake(s_lock, portMAX_DELAY);
    memcpy(mark, s_mark, sizeof(mark));
    s_mark[0] = 0;
    s_snap.trip[0] = 0;
    xSemaphoreGive(s_lock);
    if (mark[0]) hana_event("mark: %s", mark);
    hana_event("trip %s ended: %s", s_trip.id, why);
    last_save();
    hana_clock_save();
    hana_store_close();
    s_trip.id[0] = 0;
    hana_update(set_trip, "");
    hana_collect_trip("");
    hana_sync_now();
}

/* 画面が使っている値を読み足す。切れたら false。 */
static bool read_wanted(hana_elm_t *e, hana_values_t *v) {
    static const struct { uint32_t has; hana_group_t group; int every_ms; } W[] = {
        {HANA_HAS_TEMP1 | HANA_HAS_TEMP2 | HANA_HAS_TEMP3 | HANA_HAS_TEMP4, HANA_GROUP_TEMPS, WANT_TEMPS_MS},
        {HANA_HAS_CELLS, HANA_GROUP_CELLS, WANT_CELLS_MS},
        {HANA_HAS_V12 | HANA_HAS_A12, HANA_GROUP_BATT12, WANT_BATT12_MS},
        {HANA_HAS_RANGE | HANA_HAS_DASH, HANA_GROUP_RANGE, WANT_RANGE_MS},
        {HANA_HAS_AUX | HANA_HAS_AC_KW | HANA_HAS_HEATER | HANA_HAS_OUTSIDE, HANA_GROUP_CLIMATE, WANT_CLIMATE_MS},
        {HANA_HAS_COOLANT | HANA_HAS_OIL | HANA_HAS_FUEL, HANA_GROUP_ENGINE, WANT_ENGINE_MS},
    };
    uint32_t want = s_want;
    xSemaphoreTake(s_lock, portMAX_DELAY);           /* nothing else reads the motor in every round: an alert on it needs that, too. And an engine can boil within a minute */
    for (int i = 0; i < HANA_RULES; i++) { const hana_field_t *f = hana_field(s_rules[i].field); if (f) want |= f->has & (HANA_HAS_RPM | HANA_HAS_TORQUE | HANA_HAS_COOLANT | HANA_HAS_OIL) & ~v->has; }
    xSemaphoreGive(s_lock);
    want &= hana_can();                              /* what this car's file doesn't have takes no turn from the rest: every new gadget has an alert on a hot engine */
    s_idle = hana_pack()->proven && !(want & (HANA_HAS_RPM | HANA_HAS_TORQUE)) ? HANA_HAS_RPM | HANA_HAS_TORQUE : 0;
    if ((want & (HANA_HAS_RPM | HANA_HAS_TORQUE)) && hana_elm_poll(e, HANA_GROUP_MOTOR, false, v).last == HANA_ELM_LOST) return false;
    int due = -1;
    int64_t t = now_ms(), late = 0;
    for (int i = 0; i < (int)(sizeof(W) / sizeof(W[0])); i++) {   /* いちばん待たせている 1 組 */
        int64_t over = t - s_trip.want_ms[i] - W[i].every_ms;
        if ((want & W[i].has) && !(v->has & W[i].has) && over >= 0 && (due < 0 || over > late)) { due = i; late = over; }
    }
    if (due < 0) return true;
    s_trip.want_ms[due] = t;
    return hana_elm_poll(e, W[due].group, false, v).last != HANA_ELM_LOST;
}

/* ---- every car that isn't proven ---- */

/* What such a car file calls the speed and the gear is only a claim: with the brake switch named as the gear and the accelerator as the speed, a draft of this gadget asked the brakes at 67 km/h
 * (simulated). So whether the car stands is told by three witnesses no file can touch: the speed by the standard, the gadget's own motion sensor, and the driver's finger on the gadget */
static struct {
    volatile int64_t told, ask_until;      /* the driver touched "parked" (0: no) / the question stays on the screen until then */
    volatile int64_t busy;                 /* Muse and the driver are doing something with the car */
    volatile int64_t moved;                /* the last time a speed said that it moves. 0: not since the gadget was started or the car was off */
    int64_t speed_ms, stood, usb_ms;       /* the standard speed was read / the car has been standing since (0: it moves) / there was USB power */
    double kmh;
    unsigned tries, nobody;                /* so many silences since something has stirred (stirred) / a fresh gadget has asked everything a car can be known by, so often */
    int gives, no;                         /* does this car give the standard speed? 0: not known yet, 1: yes, -1: no / how often it didn't answer */
    bool wide;                             /* ... at the long address */
    bool mine, home, looked, asked;        /* since the adapter was connected: a car of this file has answered / ... and it is known whether it is that of a loaded file / looked whether it is another kind of car / asked the driver */
    double volts;                          /* ... the 12 V line, measured while the car is silent */
    double rest_v;                         /* the same, while the car stands for long and is asked only once a minute. 0: not yet */
    bool strange;                          /* the driver has been told that this may be a car nobody has a file for */
} S;
bool hana_park_by_hand(void) { return !hana_pack()->proven; }
static void moves(void) { S.told = 0; S.moved = now_ms(); }
/* Why there is no point in asking the driver right now. NULL: there is. The question is for a car that stands: at 95 km/h it would only cover the screen, and whatever is answered to it ends with the first movement */
const char *hana_park_useless(void) {
    int64_t t = now_ms();
    hana_fix_t f;
    if (hana_hw()->imu == HANA_IMU_NONE) return "this gadget has no motion sensor, so it can't tell whether a car stands: only the official numbers can be read";
    if ((!S.moved || t - S.moved > 5000) && t - hana_collect_still_ms() < 8000 && !(hana_gps_now(&f) && f.kmh > 3)) return NULL;
    return "the car is moving, or something shakes the gadget. Ask again when it stands: in P (a manual gearbox: neutral), engine off, ignition on, hands off the gadget";
}
void hana_park_ask(int seconds) { int64_t u = now_ms() + seconds * 1000LL; if (u > S.ask_until) S.ask_until = u; S.busy = now_ms(); }
void hana_park_yes(void) { S.told = now_ms(); S.ask_until = 0; S.busy = now_ms(); hana_event("the driver says the car is parked"); if (s_task) xTaskNotifyGive(s_task); }
/* It ends when the car moves: by the speed (standard_speed), a satellite receiver, or eight seconds without three quiet ones among them. A slammed door is over sooner */
bool hana_park_told(void) {
    int64_t t = now_ms(), told = S.told, quiet = hana_collect_still_ms();
    if (!told) return false;
    hana_fix_t f;
    if (t - (quiet > told ? quiet : told) > 8000 || (hana_gps_now(&f) && f.kmh > 3)) { S.told = 0; return false; }
    return true;
}
bool hana_park_asked(void) { return S.ask_until > now_ms() && !hana_park_told() && !hana_park_useless(); }
/* a new connection, or the car has slept: nothing is known about it. Only that it gives its official speed is remembered with the list of its numbers: such a car never counts as one that has none */
static void standing_anew(void) {
    size_t n;
    const hana_ecu_t *E = hana_ecus(&n);
    int known = hana_collect_speed(0);
    bool narrow = false;
    for (size_t i = 0; i < n; i++) narrow = narrow || strlen(E[i].tx) == 3;
    S.wide = known ? known == 2 : hana_ecu("18DA10F1") || !narrow;
    S.gives = known ? 1 : 0;
    S.told = S.stood = S.no = 0;
}
/* 010D at the engine's address, the short one or the long one. true: S.kmh is new. "This car has none" needs three real refusals at both doors: a question that wasn't sent, because that computer is left alone, says
 * nothing about the car */
static bool standard_speed(hana_elm_t *e, hana_elm_result_t *r) {
    static const hana_req_t Q[2] = {{"7E0", "7E8", "010D"}, {"18DA10F1", "18DAF110", "010D"}};
    bool kept = false;
    for (int i = 0; i < (S.gives > 0 ? 1 : 2); i++) {
        const hana_req_t *q = &Q[S.wide ^ i];
        uint8_t d[8];
        *r = hana_elm_ask(e, q);
        if (*r == HANA_ELM_OK && hana_payload(q->req, q->rx, e->buf, d, sizeof(d)) == 1) {
            S.wide ^= i;
            S.gives = 1;
            S.kmh = d[0];
            S.speed_ms = now_ms();
            hana_collect_speed(S.wide ? 2 : 1);
            if (d[0]) moves();
            return true;
        }
        if (*r != HANA_ELM_OK && *r != HANA_ELM_SILENT && *r != HANA_ELM_KEPT) return false;
        kept = kept || *r == HANA_ELM_KEPT;
    }
    if (!S.gives && !kept && ++S.no >= 3) S.gives = -1;
    return false;
}
/* The witnesses that cost nothing first, then the car's own word, always a fresh one: right after it the question goes out.
 * A car that doesn't give the standard speed (most electric ones) has two witnesses only: the finger, and the motion sensor for longer. Below 10 mg for three seconds was never seen above 5 km/h */
static bool stands(hana_elm_t *e, hana_elm_result_t *r) {
    const bool blindly = S.gives < 0 || hana_collect_bus_open();       /* there is no official speed, or it can't even be asked for yet */
    *r = HANA_ELM_OK;
    if (hana_collect_bus_open() && strstr(e->buf, "CAN ERROR")) { S.told = 0; e->buf[0] = 0; }      /* the answer to the last question: this speed is the wrong one, or the car sleeps. Not one more before the next touch */
    if (!hana_park_told() || hana_collect_still() < (blindly ? 10 : 3) || now_ms() - s_jolt < 2000) return false;      /* still: whole seconds, the last one may have ended a moment ago */
    return blindly || (standard_speed(e, r) && !S.kmh);
}
/* whether this car is switched off can't be read: it isn't proven, or its computer that says so is left alone */
static bool blind(void) { return !hana_pack()->proven || !hana_collect_switch(); }
/* after the recorder's round: does it stand, is its battery charged by its own engine? */
static void strange_car(hana_values_t *v) {
    if (!blind()) return;
    int64_t t = now_ms();
    bool speed = v->has & HANA_HAS_SPEED;
    if (!speed && S.gives > 0 && t - S.speed_ms < 5000) { v->speed_kmh = S.kmh; v->has |= HANA_HAS_SPEED; speed = true; }
    if (speed && v->speed_kmh > 0) moves();
    bool rolls = speed ? v->speed_kmh > 0 : hana_collect_still() < 3 && t - hana_collect_still_ms() > 8000;
    if (rolls) S.stood = 0; else if (!S.stood) S.stood = t;
    v->standing = !rolls && (hana_park_told() || (!S.moved && (speed || !s_trip.id[0])) || t - S.stood > 120000);       /* it hasn't moved since it was switched on / two minutes: longer than a red light */
    v->own_charge = strcmp(hana_pack()->kind, "electric") != 0 && strcmp(hana_pack()->kind, "plugin") != 0;
    if ((v->has & HANA_HAS_POWER) && v->power_kw < -0.8 && !v->own_charge) S.busy = t;       /* it is charging: that is to be recorded to its end, although nobody moves */
    if (v->own_charge && (v->has & HANA_HAS_RPM) && v->motor_rpm > 400) S.busy = t;          /* the engine runs: the time after which such a car is spared begins when it stops */
}
bool hana_rolls(void) { return s_snap.link == HANA_LINK_READING && blind() && !S.stood; }
/* for how long nobody has moved it or done anything with it (ms). A program on the gadget is nobody, and the driver's "it is parked" is a moment, too, not a reason to read on all night */
static int64_t stood(void) { int64_t from = S.stood > S.busy ? S.stood : S.busy; return blind() && S.stood ? now_ms() - from : 0; }
void hana_someone(void) { S.busy = now_ms(); if (s_task) xTaskNotifyGive(s_task); }
/* An engine that runs charges its battery, and somebody sits there: such a car needn't be spared, however long it stands. Revs that stood still would look broken */
static bool engine_runs(void) { return s_trip.id[0] && s_trip.v.own_charge && (s_trip.v.has & HANA_HAS_RPM) && s_trip.v.motor_rpm > 400; }
/* one question a minute is enough, unless it has begun to shake: then somebody may be driving off */
static bool drowsy(void) { return stood() > STOOD_MS && now_ms() - hana_collect_still_ms() < 5000 && !engine_runs(); }
/* An engine that is started then charges the battery. The adapter sees that, and the car isn't asked anything. Not every one shakes the gadget, and not every socket loses its power while the starter turns */
static bool engine_starts(hana_elm_t *e) {
    static int64_t next;
    double v, was = S.rest_v;
    if (!s_trip.v.own_charge || now_ms() < next || hana_elm_voltage(e, &v) != HANA_ELM_OK) return false;
    next = now_ms() + 5000;
    S.rest_v = v;
    return was > 0 && was < CHARGED_V && v >= CHARGED_V;
}
/* What the gadget itself writes large over the page. It is taken back as soon as it isn't true any more, or the car drives off, and nothing of what programs say goes with it (hana_ui.c) */
static struct { int64_t until; bool silence; } s_large;                /* until when it stands there (0: nothing does) / it is about a car that doesn't answer */
static void large(const char *title, const char *text, int seconds, bool silence) { hana_notify_from(HANA_SAYS, title, text, false, false, (float)seconds); s_large.until = now_ms() + seconds * 1000LL; s_large.silence = silence; }
static void large_check(void) {        /* the car has answered */
    if (!s_large.until || (S.stood && !s_large.silence)) return;
    if (s_large.until > now_ms()) hana_notify_from(HANA_SAYS, NULL, NULL, false, false, 0);
    s_large.until = 0;
}
/* Something has happened that may have switched a car on: the engine charges the battery, the USB power has come, somebody has touched the screen, or it shakes */
static void stirred(void) { S.tries = 0; }
static bool in_use(hana_built_t which) {
    const char *id = strstr(hana_pack_built_text(which), "\ncar\t");
    size_t n = id ? strcspn(id += 5, "\t") : 0;
    return n && strlen(hana_pack()->id) == n && strncmp(id, hana_pack()->id, n) == 0;
}
/* the car of a loaded file has answered like that before: the gadget goes on with it */
static bool at_home(const hana_req_t *q, const uint8_t *d, int n) {
    hana_home_t h;
    for (int i = 0; i < 2 && n > 0; i++)
        if (hana_garage_home(i, &h) && strcmp(h.tx, q->tx) == 0 && strcmp(h.req, q->req) == 0 && n == h.n && (!h.sum || h.sum == (esp_rom_crc32_le(0, d, (uint32_t)n) | 1)) && hana_garage_home_again(i)) return true;
    return false;
}
/* The car has answered. The loaded file in use remembers its first car by that. Is this the car of a loaded file that isn't in use? Then the gadget goes on with that one: the official numbers answer in every petrol car, also in
 * one somebody has loaded a file for, so nobody would notice otherwise. The file in use gives way only if its own car would have answered differently */
static bool whose_car(void) {
    hana_home_t own, now;
    const bool loaded = hana_garage_loaded();
    if (S.home || !(loaded || (hana_garage_auto() && hana_pack()->standard))) return false;
    const bool known = loaded && hana_garage_home(-1, &own);
    const int is = known ? hana_collect_is(&own) : 0;
    if (is < 0 || (!is && !hana_collect_home(&now))) return false;      /* it hasn't been asked yet */
    S.home = true;
    if (is) return false;
    if (loaded && !known) { hana_garage_home_is(&now); return false; }
    for (int i = 0; i < 2; i++) if (hana_garage_home(i, &own) && hana_collect_is(&own) > 0 && hana_garage_home_again(i)) return true;
    return false;
}
/* No computer of this car file answers. Before a car is taken for asleep: is it another kind of car? First the official numbers, in both ways of writing addresses: they may be asked anywhere. Then, for each car that is
 * built in, the one question it is known by; before that the cars of the loaded files, each with its own question. Only while nobody has chosen a file, or when the car of the chosen one has answered before (not with a file
 * that has the bus at 250 kbit/s: a question at the wrong speed disturbs every computer there): at the first silence after something has stirred, then at every fourth, that is every 20 seconds as long as the gadget goes on
 * asking by itself (rest). A gadget that knows its car believes that it sleeps, unless something says that a car is on here: its USB power, 20 seconds long (the computers of the right car need some, too), or a 12 V line that
 * is being charged. Once its car has answered, one look is enough for as long as the adapter is connected.
 * The right car may well wake up between two questions, fall asleep one computer after the other, or have its engine started just now. An answer that it gives, too, says nothing about another one: the loaded file stays */
static bool another_kind(hana_elm_t *e, bool usb) {
    static const struct { hana_built_t which; hana_req_t q; int n; } K[] = {{HANA_BUILT_STANDARD, {"7E0", "7E8", "0100"}, 4}, {HANA_BUILT_STANDARD_29, {"18DA10F1", "18DAF110", "0100"}, 4}, {HANA_BUILT_LEAF, {"79B", "7BB", "2101"}, 51}};
    const bool on = usb && s_usb_ms && now_ms() - s_usb_ms > 20000, known = hana_collect_known();
    if (!(hana_garage_auto() || (known && hana_pack()->kbit != 250)) || (S.mine ? S.looked || !on : (known && !on && S.volts < CHARGED_V) || S.tries++ % 4)) return false;
    S.looked = true;
    hana_built_t found = HANA_BUILTS;
    hana_may_t (*may)(void *, const hana_req_t *, hana_ask_t) = e->may;
    void (*said)(void *, hana_elm_t *, const hana_req_t *, hana_said_t) = e->said;
    e->may = NULL;                                  /* these computers stand in another car file. The gate (hana_wire) stays shut for everything else */
    e->said = NULL;
    bool home = false, ours = false;                /* the car of a loaded file, which comes first because it gives official numbers, too / it is the car of the file in use after all */
    for (size_t i = 0; i < 2 + sizeof(K) / sizeof(K[0]) && found == HANA_BUILTS && !home && !ours; i++) {
        const size_t k = i - 2;
        hana_home_t h;
        uint8_t d[64];
        if (i < 2 ? !hana_garage_home((int)i, &h) : in_use(K[k].which)) continue;
        const hana_req_t q = i < 2 ? (hana_req_t){h.tx, h.rx, h.req} : K[k].q;
        int n = hana_elm_ask(e, &q) == HANA_ELM_OK ? hana_payload(q.req, q.rx, e->buf, d, sizeof(d)) : -1;
        ours = hana_collect_ours(&q, d, n);
        home = !ours && at_home(&q, d, n);
        if (!ours && !home && i >= 2 && n == K[k].n) found = K[k].which;
    }
    e->may = may;
    e->said = said;
    if (home) return true;
    if (found != HANA_BUILTS) hana_garage_found(found);
    else if (!known) S.nobody++;
    if (hana_nobody() && on && !S.strange) {
        S.strange = true;
        nvs_handle_t h;                                    /* at two starts of the gadget, two mornings as a rule: whoever goes on with a clock in a car without a file isn't told every day. The line at the top says it anyway */
        uint8_t told = 0;
        if (nvs_open(HANA_NVS, NVS_READWRITE, &h) == ESP_OK) {
            if (nvs_get_u8(h, "strange", &told) != ESP_OK) told = 0;
            if (told < 2) { nvs_set_u8(h, "strange", told + 1); nvs_commit(h); }
            nvs_close(h);
        }
        if (told >= 2) return false;
        large(HANA_T("No answer from the car", "車が答えない"), HANA_T("Is it on? Then I don't know it yet. Tell Muse its make and model", "ON なら、まだ知らない車。Muse に車種を話して"), 60, true);
    }
    return found != HANA_BUILTS;
}
/* A new gadget, and nothing in this car has answered twice: switched off, or, like most electric cars, without the official numbers and without a file. From outside the two look the same */
bool hana_nobody(void) { return S.nobody >= 2 && !hana_collect_known(); }
/* A car that gives official numbers and has no file of its own, met for the first time. Everything of its own is still nameless, and only somebody who asks its driver can change that: so Muse is told, once for each car,
 * when all its lists have been read, it stands and the phone is there. The driver reads the same on the screen, and Muse's question comes in the app.
 * On the way to Muse such a message may well get lost: the phone sleeps, the car is switched off, something else has to be said. So it counts as told when Muse has taken it, and until then it is sent again, also after a
 * restart. The screen says it only once */
#define MET 8                          /* so many cars are remembered */
#define MET_ROW 4                      /* so many new ones one after the other are announced. If the fifth is new again, it is rather one car whose lists look different every time */
static struct { uint32_t face[MET], untold, row; } M;    /* how their own lists look, the newest first / the one Muse doesn't know of yet (0: none) / new ones since a known car was met */
static bool met_save(void) {
    nvs_handle_t h;
    if (nvs_open(HANA_NVS, NVS_READWRITE, &h) != ESP_OK) return false;
    bool ok = nvs_set_blob(h, "met", &M, sizeof(M)) == ESP_OK && nvs_commit(h) == ESP_OK;
    nvs_close(h);
    return ok;
}
static void first_meeting(void) {
    static bool loaded;
    static uint32_t waits, here;                         /* the number of the message that is on its way (hana_sync.c). 0: none / the car that was new since the gadget has been on */
    static int64_t next;
    if (!hana_pack()->standard || !hana_garage_auto() || hana_rehearsal() || now_ms() < next) return;
    next = now_ms() + 3000;
    if (waits) {
        int told = hana_sync_told(waits);
        if (!told) return;
        waits = 0;
        if (told > 0) { M.untold = 0; met_save(); return; }
    }
    if (!S.stood) return;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    bool phone = s_snap.muse;
    xSemaphoreGive(s_lock);
    int level, n = 0;
    static EXT_RAM_BSS_ATTR char names[200], t[1000];
    uint32_t face = phone && hana_talk_state(&level) == HANA_TALK_IDLE ? hana_collect_face(names, sizeof(names), &n) : 0;
    if (!face) return;
    if (!loaded) {
        nvs_handle_t h;
        size_t k = sizeof(M);
        if (nvs_open(HANA_NVS, NVS_READONLY, &h) != ESP_OK) return;
        if (nvs_get_blob(h, "met", &M, &k) != ESP_OK || k != sizeof(M)) memset(&M, 0, sizeof(M));
        nvs_close(h);
        loaded = true;
    }
    bool old = false, ja = hana_taste().ja;
    for (int i = 0; i < MET; i++) old = old || M.face[i] == face;
    if (old && M.untold != face) {                       /* it has been looked at: from now on only another car is news */
        next = now_ms() + 60000;
        if (M.row && face != here) { M.row = 0; met_save(); }
        return;
    }
    if (!old) {
        memmove(M.face + 1, M.face, sizeof(M.face) - sizeof(M.face[0]));
        M.face[0] = here = face;
        M.untold = ++M.row > MET_ROW ? 0 : face;
        if (!met_save()) M.untold = 0;                    /* what can't be remembered would be said every time */
        if (!M.untold) return;
        hana_event("a car this gadget hasn't met before: %d values with official names", n);
        char say[HANA_SAY_MAX];
        snprintf(say, sizeof(say), ja ? "値が %d 個読める。Muse に車種を話すと増やせる" : "%d values so far. Tell Muse make and model: there may be more", n);
        large(ja ? "はじめての車" : "A new car", say, 30, false);
    }
    if (ja) snprintf(t, sizeof(t), "車のハナスメーター（車載の機器）からの自動のお知らせ: はじめての車につながった。法律で決まっている公式の番号で、%d 個の値（%s）を名前つきで記録し始めた。その車だけの番号も記録できるが、意味はまだ分からない。"
                                   "車はいま止まっている。メーカーと車種と年式を聞いて、workspace/hana-log/NEWCAR.md を読み、この車でこれから何ができるかを短く教えて。", n, names);
    else snprintf(t, sizeof(t), "Automatic notice from Hanasumeter, the gadget in my car: it is in a car it hasn't met before. It has begun to record %d values that have official names (%s). It can record the car's own numbers, too, but nobody has told it yet what they mean. "
                                "The car is standing. Ask me for make, model and year, read workspace/hana-log/NEWCAR.md, and tell me in a few words what we can do with this car.", n, names);
    waits = hana_sync_ask_parked(t);
}

/* 1 回ぶん読む。 */
static hana_poll_t read_once(hana_elm_t *e) {
    hana_values_t v = s_trip.id[0] ? s_trip.v : (hana_values_t){0};
    v.has &= ~(uint32_t)(HANA_HAS_POWER | HANA_HAS_VOLTS | HANA_HAS_AMPS | HANA_HAS_SPEED);   /* 古い出力・車速を今の値に見せない */
    uint32_t keep = v.has;
    hana_values_t fresh = v;
    fresh.has = 0;
    e->once = drowsy();
    if (!e->once) S.rest_v = 0;
    hana_poll_t p = hana_elm_poll(e, HANA_GROUP_FAST, true, &fresh);
    if (e->once) { if ((fresh.has & HANA_HAS_SPEED) && fresh.speed_kmh > 0) S.stood = 0; return p; }      /* it drives, although nothing has shaken */
    time_t at = time(NULL);   /* 出力・残量を読んだ時刻。ほかの値はこのあと数秒かけて読む */
    if (p.last == HANA_ELM_LOST || p.last == HANA_ELM_UNSUPPORTED || !p.answered) return p;
    strange_car(&fresh);

    bool first = !s_trip.id[0];
    if (first) trip_begin();
    int64_t t = now_ms();
    bool ok = true;
    if (first || t - s_trip.slow_ms >= (!hana_pack()->proven && t - s_trip.start_ms < 90000 ? 15000 : SLOW_MS)) {      /* another car: at the very first start its numbers become known one by one */
        s_trip.slow_ms = t;
        ok = hana_elm_poll(e, HANA_GROUP_SLOW, false, &fresh).last != HANA_ELM_LOST;
        if (ok) ok = hana_elm_poll(e, HANA_GROUP_CLIMATE, false, &fresh).last != HANA_ELM_LOST;
        if (ok && first) ok = hana_elm_poll(e, HANA_GROUP_ONCE, false, &fresh).last != HANA_ELM_LOST;
    }
    if (ok && hana_state_of(&fresh) != HANA_DRIVE) ok = hana_elm_poll(e, HANA_GROUP_CHARGE, false, &fresh).last != HANA_ELM_LOST;
    if (ok) ok = read_wanted(e, &fresh);
    /* 頼まれた計測 */
    hana_snap_t *sn = malloc(sizeof(*sn));
    char note[104] = "";
    if (sn) {
        hana_get(sn);
        bool on = sn->rec_until_ms > now_ms();
        for (size_t i = 0; ok && on && i < ITEM_COUNT; i++) {
            if (strstr(sn->rec_items, ITEMS[i].name)) ok = hana_elm_poll(e, ITEMS[i].group, false, &fresh).last != HANA_ELM_LOST;
        }
        if (on) snprintf(note, sizeof(note), "%s", sn->rec_label);
        if (sn->rec_until_ms && !on) {   /* 時間が来た */
            hana_update(rec_stop, NULL);
            s_trip.seg_ms = 0;           /* 下で区切って、すぐ送る */
        }
        free(sn);
    }
    s_trip.ok_ms = now_ms();
    uint32_t got = fresh.has;
    fresh.has |= keep;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    { uint32_t old = grown_old(got, hana_state_of(&fresh) == HANA_DRIVE); if (hana_collect_off_ms() > 0) s_age.gone = 0; else fresh.has &= ~old; }
    xSemaphoreGive(s_lock);
    s_trip.v = fresh;
    hana_update(set_values, &s_trip.v);
    if (s_trend) {
        xSemaphoreTake(s_trend_lock, portMAX_DELAY);
        hana_trend_add(s_trend, s_trip.ok_ms, &s_trip.v, got);
        xSemaphoreGive(s_trend_lock);
    }
    if (first || (s_trip.soc_late && (got & HANA_HAS_SOC) && t - s_trip.start_ms < 180000)) charge_check();

    alerts_check(&s_trip.v, got);
    xSemaphoreTake(s_lock, portMAX_DELAY);
    bool marked = s_mark[0];
    if (marked) {
        if (note[0]) strlcat(note, " / ", sizeof(note));
        strlcat(note, s_mark, sizeof(note));
        s_mark[0] = 0;
    }
    xSemaphoreGive(s_lock);
#if CONFIG_MUSE_GADGET_BLE_STANDALONE
    /* 乗っている間は、Muse の頼みがすぐ届くように道を開けておく（2 分で切れるので、読むたびに延ばす） */
    if (mg_ble_connected() && (!hana_rehearsal() || hana_soak())) noise_ctrl_task_hold(NOISE_TASK_USER, NOISE_CTRL_USER_TASK_MS);
#endif
    hana_config_t c;
    hana_config_get(&c);
    /* 画面のために細かく読んでいるときも、記録は決めた間隔で。間に読めた値は次の行に入れる */
    s_trip.got |= got;
    int row_every = c.interval_s * 1000;
    hana_snap_t *now = malloc(sizeof(*now));
    if (now) {
        hana_get(now);
        if (now->rec_until_ms > now_ms()) row_every = now->rec_every_s * 1000;
        free(now);
    }
    if (first || marked || t - s_trip.row_ms >= row_every - 300) {
        char row[560];
        hana_fix_t f;
        if (hana_gps_now(&f)) { s_trip.v.lat = f.lat; s_trip.v.lon = f.lon; s_trip.v.height_m = f.height; s_trip.v.has |= HANA_HAS_PLACE; s_trip.got |= HANA_HAS_PLACE; }
        int n = hana_csv_row(row, sizeof(row), at, s_trip.id, (uint32_t)((t - s_trip.start_ms) / 1000), &s_trip.v, s_trip.got, note);
        hana_store_append(s_trip.id, row, (size_t)n);
        s_trip.row_ms = t;
        s_trip.got = 0;
    }
    if (now_ms() - s_trip.seg_ms >= c.segment_s * 1000LL) {
        s_trip.seg_ms = now_ms();
        hana_store_close();
        last_save();        /* 急に電源が切れても、充電の見つけ方が狂わないように */
        hana_sync_now();
    }
    return p;
}

/* 今は読めない: 待っている生の読み取りに、わけを返す。 */
static void raw_fail(const char *why) {
    for (int k = 0, wait; s_raws && k < HANA_RAWS; k++) {
        xSemaphoreTake(s_raw_lock, portMAX_DELAY);
        hana_raw_t *j = hana_raws_due(s_raws, now_ms(), &wait);
        xSemaphoreGive(s_raw_lock);
        if (!j) return;
        if (!j->gone) j->cb(j->ctx, j->id, NULL, -1, why);
        xSemaphoreTake(s_raw_lock, portMAX_DELAY);
        hana_raws_done(j, true, now_ms());
        xSemaphoreGive(s_raw_lock);
    }
}

/* 車が眠っていると分かったこと。つなぎ直しても忘れない（忘れると、電波が届いたり切れたりする所で、つながるたびに車へ聞いてしまう） */
static struct { int64_t at; double low; int shake_ms; int64_t from; bool again; int64_t rise_ms; } s_sleep = {0, 99, SHAKE_MIN_MS, 0, false, 0};   /* 最後に、聞いて答えが無かった時刻（0: 起きている、まだ聞いていない）、そのあとのいちばん低い 12V */

/* 車が答えないあいだ: 12V だけ見て待つ。車が起きたらしければ戻る。切断なら false。 */
static bool rest(hana_elm_t *e) {
    hana_snap_t s;
    hana_get(&s);
    bool usb = s.usb;
    link_is(HANA_LINK_CAR_OFF);
    int64_t since = now_ms();
    s_wake = s_shake = false;
    if (!s_sleep.again) s_sleep.from = since;        /* 揺れを数えはじめる時刻。USB に電気が来て聞き直しているだけなら、はじめから数え直さない（ナビを触ってから走り出すと、2 分気づけなかった） */
    s_sleep.again = false;
    if (s_usb_ms > s_sleep.at) { s_sleep.at = now_ms(); stirred(); return true; }      /* 眠っていると分かったあとで、USB に電気が来ていた（つなぎ直している間など） */
    for (;;) {
        double v;
        hana_elm_result_t r = hana_elm_voltage(e, &v);
        if (r == HANA_ELM_LOST || r == HANA_ELM_UNSUPPORTED) return false;
        if (r == HANA_ELM_OK) {
            hana_update(set_volts, &v);
            if (v < s_sleep.low) s_sleep.low = v;
            bool charged = v >= CHARGED_V && S.volts < CHARGED_V && !S.mine;      /* and nobody of this file answers: seen for the first time since the connection */
            S.volts = v;
            if (v >= s_sleep.low + RISE_V || charged) { s_sleep.low = v; s_sleep.rise_ms = now_ms(); stirred(); return true; }      /* a rise counts once: a car that stays silent isn't asked without a pause as long as its battery is charged */
        }
        raw_fail("the car is off");
        hana_collect_codes_refuse("the car is off: trouble codes are read while it is on and parked in P");
        /* USB に電気が来ても、車のコンピューターが起きるのは少しあと。1 回聞いて返事が無くても、2 分は 5 秒ごとに聞く。The same after a rise of the 12 V line. Then every minute and a half, until ten minutes are over: in
         * many cars the socket has power as soon as the start button has been pressed once, and nothing tells when it is pressed again and the computers wake up */
        bool rose = s_sleep.rise_ms && now_ms() - s_sleep.rise_ms < 120000, fresh = rose || (s_usb_ms && now_ms() - s_usb_ms < 120000), late = !fresh && !S.mine && s_usb_ms && now_ms() - s_usb_ms < 600000;      /* not a car that has answered: that one has been switched off, and may sleep */
        int64_t left = since + 5000 - now_ms();
        nap(!fresh ? REST_MS : left > 100 ? (int)left : left > -4900 ? 100 : 5000);      /* a jolt ends the nap: only what is left of the five seconds, not five new ones */
        if (s_forget) return false;
        if (hana_park_by_hand() && hana_park_told()) return true;      /* it had been forgotten when the car fell silent: somebody has touched the button just now */
        s_soon = false;
        if (s_wake && now_ms() - since >= TOUCH_MIN_MS) { s_wake = false; s_sleep.shake_ms = SHAKE_MIN_MS; stirred(); return true; }
        if (s_shake) {
            s_shake = false;
            if (now_ms() - s_sleep.from >= s_sleep.shake_ms) {   /* 眠っている車に聞くとリレーが鳴るので、控えめに */
                s_sleep.shake_ms = s_sleep.shake_ms * 2 < SHAKE_MAX_MS ? s_sleep.shake_ms * 2 : SHAKE_MAX_MS;
                vTaskDelay(pdMS_TO_TICKS(1500));   /* ドアの音から車が起きるまで */
                stirred();
                return true;
            }
        }
        hana_get(&s);
        if (s.usb && !usb) stirred();
        if (s.usb && late && now_ms() - since >= 90000) { stirred(); s_sleep.again = true; return true; }
        if ((s.usb && !usb) || ((s.usb || rose) && fresh && now_ms() - since >= 5000)) { s_sleep.again = usb || rose; return true; }   /* 車の USB に電気が来た。揺れに起こされて、続けざまには聞かない */
        usb = s.usb;
    }
}

/* P で止まっているか、いま車に聞いて確かめる。前に読んだ値は、そのあと走り出しているかもしれないので使わない。 */
static bool parked_now(hana_elm_t *e, hana_elm_result_t *r) {
    if (!hana_pack()->proven) return stands(e, r);
    static const hana_role_t Q[] = {ROLE_SPEED, ROLE_GEAR};       /* a proven car: tried on a real one. The lever last: a car that has just left P stands for another moment */
    hana_values_t v = {0};
    for (int i = 0; i < 2; i++) {
        const hana_sig_t *s = hana_pack()->role[Q[i]];
        const hana_req_t q = {s->ecu, hana_ecu(s->ecu)->rx, s->req};
        uint8_t d[32];
        *r = hana_elm_ask(e, &q);
        int n = *r == HANA_ELM_OK ? hana_payload(q.req, q.rx, e->buf, d, sizeof(d)) : -1;
        if (n < 0) return false;
        hana_decode(&v, &q, d, (size_t)n);
    }
    return (v.has & HANA_HAS_SHIFT) && v.shift == 'P' && (v.has & HANA_HAS_SPEED) && v.speed_kmh == 0;
}

/* the same, with patience: in another car the motion sensor may want its three quiet seconds first (an engine that idles). When the car really moves, the driver's word ends by itself */
static bool parked_soon(hana_elm_t *e, hana_elm_result_t *r) {
    for (int i = 0; i < 30; i++) {
        if (parked_now(e, r)) return true;
        if (*r == HANA_ELM_LOST || *r == HANA_ELM_UNSUPPORTED || !hana_park_by_hand() || !hana_park_told() || hana_collect_speechless()) return false;
        nap(400);
    }
    return false;
}

/* 次の周回までの間に、頼まれている生の読み取りを順に送り、残りの時間で全部読む係（hana_collect.c）が 1 つずつ読む。切れたら false。
 * 画面のために周回を詰めているときは時間が余らない。それでも、頼まれた分は 0.6 秒ぶん送り、全部読む係には、この周回の読み取り（begun から）に使った時間の
 * 半分を回す（番号を覚えている最中や、Muse が全部の読み直しを待っているときは 3 倍）。どちらも、順番がずっと来ないのを防ぐため。 */
static int64_t s_owed;                               /* 全部読む係に回す時間の残り（ms） */
static bool between(hana_elm_t *e, int64_t begun, int64_t until) {
    while (drowsy() && now_ms() < until) { if (s_wake || s_restart || !hana_ble_connected()) break; if (engine_starts(e)) { S.busy = now_ms(); break; } nap(1000); }
    if (e->once) { if (s_wake) S.busy = now_ms(); s_wake = s_soon = false; return true; }      /* s_soon may come from a program, once a second all night */
    int64_t least = now_ms() + 600;
    if (hana_park_by_hand() && hana_park_told()) hana_garage_make_sure();      /* the button stood under the name of the make */
    bool p = hana_park_by_hand() ? hana_park_told() : s_trip.id[0] && (s_trip.v.has & HANA_HAS_SHIFT) && s_trip.v.shift == 'P' && (s_trip.v.has & HANA_HAS_SPEED) && s_trip.v.speed_kmh == 0;   /* この周回で読んだ値 */
    bool charging = s_trip.id[0] && hana_state_of(&s_trip.v) == HANA_CHARGING;
    int row = 0;                                     /* 頼まれた分を続けて送った数 */
    s_owed += (now_ms() - begun) * (hana_collect_hurry(p) ? 6 : 1) / 2;
    if (s_owed > 2500) s_owed = 2500;
    if (hana_collect_codes_due()) {
        hana_elm_result_t r = HANA_ELM_OK;
        bool linked = true;
        e->stands = parked_soon;
        if (!parked_soon(e, &r)) hana_collect_codes_refuse(!hana_park_by_hand() ? "trouble codes are read only while the car is on and parked in P" : hana_collect_speechless() ? "nothing was asked: the computer that tells the speed is silent just now. Is the ignition on? Wait a minute, then call again"
                                                           : "the gadget felt the car move, so nothing was asked. Engine off, ignition on, hands off the gadget; then call again");
        else linked = hana_collect_codes(e);
        e->stands = parked_now;
        if (!linked || r == HANA_ELM_LOST || r == HANA_ELM_UNSUPPORTED) return false;
    }
    int looked = 0;                                  /* numbers of the background round asked this time */
    for (bool sent = false;;) {
        int64_t t = now_ms();
        if (s_early && s_jolt > begun && until > s_early) until = s_early;      /* perhaps somebody leaves: the first speed doesn't have to wait */
        bool over = t >= until;
        if (s_restart || s_forget) return true;
        if (hana_park_by_hand() && !p && hana_park_told()) { p = true; s_owed = 2500; if (until > t + 2000) until = t + 2000; hana_garage_make_sure(); }      /* the driver has just said so */
        if (s_wake || s_soon) { s_wake = s_soon = false; return true; }   /* 触った・印・新しい設定: 待たせずに、次の周回へ */
        if (over && s_owed <= 0 && !hana_collect_unsure() && (sent ? t >= least : t >= until + 600)) return true;   /* 断るばかりで何も送らないときも、必ず戻る（記録が止まる） */
        /* A long round (dense recording of the cells) leaves no time, but one number of the background round gets its turn all the same. Without it that round needed 8 hours instead of minutes
         * (26 December 2026, evening) */
        if (t >= until + 3000 && (looked || s_owed <= 0)) return true;
        int wait = -1, idle = -1;
        hana_raw_t *j = NULL;
        bool proven;
        const bool unsure = hana_collect_unsure();   /* first of all it shows that it is the same car: that takes no more than three or four questions */
        if (row < 4 && !unsure) {                    /* 頼まれた分が 4 つ続いたら、1 つ譲る */
            xSemaphoreTake(s_raw_lock, portMAX_DELAY);
            j = s_raws ? hana_raws_due(s_raws, t, &wait) : NULL;
            xSemaphoreGive(s_raw_lock);
        }
        if (!j) {
            if (over && s_owed <= 0 && row < 4 && !unsure) return true;
            int k = hana_collect_one(e, p, charging, &idle);
            if (k < 0) return false;
            looked += k > 0;
            if (!k) s_owed = 0;
            else if (over && (s_owed -= now_ms() - t) < -2500) s_owed = -2500;     /* 余っていた時間に読んだ分は、数えない。会話で待たされた時間（最長 90 秒）まで借りにすると、そのあと同じだけ順番が来ない */
            if (k || row >= 4) { row = 0; continue; }
            if (over) return true;
            if (idle >= 0 && (wait < 0 || idle < wait)) wait = idle;
            int64_t left = until - t;
            nap(wait >= 0 && wait < left ? wait + 1 : (int)left);
            continue;
        }
        row++;
        if (e->io.yield) e->io.yield(e->io.ctx);   /* 会話中は、最長 90 秒待つことがある。だから判断は、必ずこのあと */
        uint8_t d[640];
        int n = -1;
        hana_elm_result_t r = HANA_ELM_OK;
        proven = hana_collect_proven(j->ecu->tx, j->req);
        const char *why = hana_raw_refuse(j->ecu->name, j->req, false, proven), *road = why;
        /* P でなら許されるもの: この周回で読んだ値が P なら、頼んでみる。止まっているかは、hana_elm.c が送る直前に確かめる（走行中に、頼まれるたびに確かめていたら、読む時間がなくなる） */
        if (why && !hana_raw_refuse(j->ecu->name, j->req, true, proven) && (hana_park_by_hand() ? hana_park_told() : s_trip.id[0] && (s_trip.v.has & HANA_HAS_SHIFT) && s_trip.v.shift == 'P')) why = NULL;
        if (!why) why = hana_collect_unlisted(j->ecu->tx, j->req);
        bool refused = why != NULL;
        if (!why) {
            sent = true;
            hana_req_t q = {j->ecu->tx, j->ecu->rx, j->req};
            r = hana_elm_ask(e, &q);
            n = r == HANA_ELM_OK ? hana_payload(j->req, j->ecu->rx, e->buf, d, sizeof(d)) : -1;
            why = n >= 0 ? NULL : r == HANA_ELM_KEPT ? road ? road : "this computer went silent or kept saying busy, and is left alone until the car has slept" : r == HANA_ELM_SILENT ? "no answer: this computer doesn't know the request, or the car is off" : r == HANA_ELM_OK ? "the car refused the request" : "the adapter lost the answer: it will be asked again";
            if (n >= 0 || n == HANA_PRIVATE) hana_collect_answer(NULL, &q, d, n);
            if (n == HANA_PRIVATE) why = "this number holds a chassis number: thrown away, and never asked again";
        }
        if (!j->gone) j->cb(j->ctx, j->id, d, n, why);
        xSemaphoreTake(s_raw_lock, portMAX_DELAY);
        hana_raws_done(j, refused || r == HANA_ELM_KEPT, now_ms());
        xSemaphoreGive(s_raw_lock);
        if (r == HANA_ELM_LOST || r == HANA_ELM_UNSUPPORTED) return false;
    }
}

/* what this adapter stumbles over: once in ten minutes is enough to see it */
static void refused(hana_elm_t *e) {
    static int64_t told;
    if (!e->refused[0]) return;
    if (!told || now_ms() - told > 600000) { hana_event("the adapter did not take %s", e->refused); told = now_ms(); }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    memcpy(s_refuses, e->refused, sizeof(s_refuses));
    xSemaphoreGive(s_lock);
    e->refused[0] = 0;
}
static void session(void) {
    hana_elm_t *e = heap_caps_calloc(1, sizeof(*e), MALLOC_CAP_SPIRAM);      /* 約 11 KB */
    if (!e) return;
    hana_elm_io_t io = hana_ble_io();
    hana_elm_begin(e, &io);
    hana_collect_watch(e);
    e->stands = parked_now;
    standing_anew();
    S.mine = S.home = S.looked = S.asked = false;
    S.volts = 0;
    stirred();
    int misses = 0;
    link_is(HANA_LINK_WAIT);
    while (!s_restart && !s_forget) {
        s_early = 0;
        if (s_sleep.at && !misses) {       /* つなぎ直したが、さっき眠っていた: しばらくは 12V だけを見る */
            misses = MISSES - 1;
            if (now_ms() - s_sleep.at < ASLEEP_MS) { if (!rest(e)) break; link_is(HANA_LINK_WAIT); }
        }
        int64_t t = now_ms();
        hana_poll_t p = read_once(e);
        if (p.last == HANA_ELM_UNSUPPORTED) {
            ESP_LOGE(TAG, "adapter can't read the car (%s)", e->id);
            hana_event("the adapter can't read the car: %.30s", e->id);
            link_is(HANA_LINK_UNSUPPORTED);
            hana_ble_forget();
            hana_ble_disconnect();
            nap(60000);
            break;
        }
        if (p.last == HANA_ELM_LOST && !hana_ble_connected()) break;
        if (!e->need_init) hana_ble_remember();   /* 設定まで通った = 本物のアダプタ */
        refused(e);
        if (p.last == HANA_ELM_LOST) break;
        /* A new car file: before the driver has said that the car is parked, there is nothing it may be asked. Or only the official numbers, and those are silent: most electric cars have none, so that doesn't mean that
         * the car is off. It is, if nobody has answered after the driver's word, either. Until the touch one question in ten seconds is enough */
        bool first = hana_park_by_hand() && !hana_collect_known(), more = hana_collect_new(), open = hana_collect_bus_open(), useless = hana_park_useless() != NULL;
        if (open && useless) S.asked = false;                      /* such a car can't be read at all before the touch: the question comes back at every stop */
        bool ask = (more || open) && !S.asked && !useless;
        if (first ? more && (p.idle || (p.silent && (ask || hana_park_asked() || hana_park_told()))) : p.idle) {
            if (ask) { S.asked = true; hana_park_ask(120); }
            hana_collect_awake();
            if (!between(e, t, t + (p.idle || hana_park_told() ? 2000 : 10000))) break;
            continue;
        }
        if (p.silent || p.idle) {
            ESP_LOGI(TAG, "no answer from the car (%d/%d)", misses + 1, MISSES);
            if (another_kind(e, s_snap.usb)) break;
            if (s_trip.id[0]) hana_event("no answer from the car");
            /* 停車中は、眠りかけの車に何度も聞かない */
            if (++misses < (s_trip.id[0] && hana_state_of(&s_trip.v) != HANA_DRIVE ? 2 : MISSES)) { nap(MISS_WAIT_MS); continue; }
            trip_end("car off");
            hana_collect_slept();
            misses = MISSES - 1;   /* 起きたかもしれないときは 1 回だけ確かめる */
            if (!s_sleep.at) s_sleep.low = 99;
            s_sleep.at = now_ms();
            standing_anew();                 /* awake again, it may well give its speed */
            S.moved = 0;
            if (!rest(e)) break;
            link_is(HANA_LINK_WAIT);
            continue;
        }
        misses = 0;
        large_check();
        S.mine = true;
        if (whose_car()) break;
        hana_collect_awake();
        first_meeting();
        s_sleep.at = 0;
        s_sleep.shake_ms = SHAKE_MIN_MS;
        s_sleep.again = false;
        hana_config_t c;
        hana_config_get(&c);
        bool spared = s_trip.id[0] && hana_state_of(&s_trip.v) != HANA_DRIVE && (!engine_runs() || hana_park_told());      /* the driver has said that it is parked: then the time belongs to what may be asked only now */
        int every = spared ? STOPPED_MS : c.interval_s * 1000;
        xSemaphoreTake(s_lock, portMAX_DELAY);
        if (s_snap.rec_until_ms > now_ms()) every = s_snap.rec_every_s * 1000;
        xSemaphoreGive(s_lock);
        int fast = s_want_ms && (!c.refresh_ms || s_want_ms < c.refresh_ms) ? s_want_ms : c.refresh_ms;   /* 設定と、見せている画面の望みの、速いほう */
        if (fast && fast < every && !spared) every = fast;
        if (e->once) every = STOOD_ASK_MS;
        else if (spared && blind() && !hana_park_told()) s_early = t + c.interval_s * 1000LL;
        /* numbers of a loaded file that this car has never been asked: when it stands, the driver may say so */
        if (hana_park_by_hand() && !S.asked && S.stood && hana_collect_still() >= 3 && hana_collect_new()) { S.asked = true; hana_park_ask(60); }
        if (!between(e, t, t + every)) break;
        /* 車のスイッチが切れて 1 分たち、充電もしていない: コンピューターはまだ答えるが、聞き続けると眠れないかもしれないので、離れる */
        bool off = s_trip.id[0] && hana_state_of(&s_trip.v) == HANA_STOPPED && hana_collect_off_ms() > SWITCHED_OFF_MS;
        /* no switch can be read: the car's USB power went away a minute ago and it stands, or nobody has touched it for an hour */
        if (s_snap.usb) S.usb_ms = now_ms();
        bool left = blind() && s_trip.id[0] && S.stood && !engine_runs() && ((S.usb_ms && now_ms() - S.usb_ms > POWER_GONE_MS) || stood() > STOOD_LEAVE_MS);
        if ((off || left) && (!s_usb_ms || now_ms() - s_usb_ms > 15000)) {
            ESP_LOGI(TAG, "the car has been switched off: leaving it alone so that it can sleep");
            trip_end("car off");
            misses = MISSES - 1;
            s_sleep.at = now_ms();
            s_sleep.low = 99;
            standing_anew();
            S.moved = S.usb_ms = 0;
            if (!rest(e)) break;
            if (now_ms() - s_sleep.at > 120000) hana_collect_slept();
            link_is(HANA_LINK_WAIT);
        }
    }
    s_early = 0;
    refused(e);                            /* the setting that has just cost the link */
    heap_caps_free(e);
}

static int s_links;                    /* 起動してから、アダプタにつながった回数 */
/* 本体の調子。長く走ったあとで、止まらずに記録できていたかを見る（hanadata.py health） */
void hana_health(char *out, size_t cap) {
    static const char *const WHY[] = {[ESP_RST_POWERON] = "power-on", [ESP_RST_SW] = "restart", [ESP_RST_PANIC] = "crash", [ESP_RST_INT_WDT] = "stuck", [ESP_RST_TASK_WDT] = "stuck", [ESP_RST_WDT] = "stuck", [ESP_RST_BROWNOUT] = "low voltage"};
    unsigned r = esp_reset_reason();
    hana_snap_t *s = heap_caps_malloc(sizeof(*s), MALLOC_CAP_SPIRAM);
    if (!s) { snprintf(out, cap, "{}"); return; }
    hana_get(s);
    snprintf(out, cap, "{\"version\":\"%s\",\"car\":\"%s\",\"uptime_s\":%lld,\"started_by\":\"%s\",\"internal\":%u,\"internal_min\":%u,\"psram\":%u,\"psram_largest\":%u,\"battery\":%d,\"usb\":%d,\"phone\":%d,\"queued\":%d,\"adapter_links\":%d,\"link_ms\":%d,\"reads_per_s\":%.1f}",
             HANA_VERSION, hana_pack()->id, (long long)(now_ms() / 1000), r < sizeof(WHY) / sizeof(WHY[0]) && WHY[r] ? WHY[r] : "other", (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM), (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM), s->battery, s->usb, s->muse, s->queued, s_links, hana_ble_interval_ms(), (double)hana_collect_rate());
    heap_caps_free(s);
}

static void reader(void *arg) {
    (void)arg;
    int fails = 0;
    while (!hana_ble_ready()) vTaskDelay(pdMS_TO_TICKS(500));
#if CONFIG_MUSE_GADGET_BLE_STANDALONE
    /* 起動直後は iPhone がすぐつなぎに来る。先にそちらを済ませる（いなければ 6 秒で進む） */
    for (int i = 0; i < 12 && !mg_ble_connected(); i++) vTaskDelay(pdMS_TO_TICKS(500));
    vTaskDelay(pdMS_TO_TICKS(1000));
#endif
    for (;;) {
        if (s_restart) { trip_end("starting again"); hana_ble_disconnect(); s_reader_done = true; for (;;) nap(1000); }
        if (s_forget) {
            s_forget = false;
            hana_ble_forget();
            fails = 0;
            hana_event("the adapter has been forgotten: the next one found is taken");
        }
        if (hana_ble_connect()) {
            fails = 0;
            s_links++;
            session();
            hana_ble_disconnect();
        } else if (fails < 5) {
            fails++;
        }
        if (s_trip.id[0] && now_ms() - s_trip.ok_ms > LOST_TRIP_MS) trip_end("adapter lost");
        hana_adapter_target(NULL, false);
        link_is(HANA_LINK_SEARCH);
        raw_fail("the OBD adapter isn't connected");
        nap(fails < 2 ? 2000 : fails < 5 ? 5000 : 12000);
    }
}

/* ---- 見張り: 電源・時計・設定の保存 ---- */

static __attribute__((unused)) void on_time(struct timeval *tv) { (void)tv; s_clock_dirty = true; }

void hana_clock_hint(time_t t) {
    time_t now = time(NULL);
    if (!hana_time_valid(t) || (hana_time_valid(now) && llabs((long long)(t - now)) < 5)) return;
    struct timeval tv = {.tv_sec = t};
    settimeofday(&tv, NULL);
    s_clock_dirty = true;
    ESP_LOGI(TAG, "clock set (%+lld s)", hana_time_valid(now) ? (long long)(t - now) : 0);
}

static void set_power(hana_snap_t *s, const void *a) {
    const int *p = a;
    s->usb = p[0];
    s->battery = p[1];
    s->wifi = p[2];
}

/* everything that is still in memory goes to the flash */
static void put_away(void) {
    hana_prog_flush();
    hana_collect_house(true);
    char *t = heap_caps_malloc(EVENTS_MAX, MALLOC_CAP_SPIRAM);
    size_t n = t && !hana_rehearsal() ? hana_events(t, EVENTS_MAX) : 0;
    if (n) hana_file_write(EVENTS_FILE, t, n);
    free(t);
    hana_store_close();
    hana_clock_save();
    vTaskDelay(pdMS_TO_TICKS(200));
}
static void house(void *arg) {
    (void)arg;
    bool sntp = false, usb = true;
    int battery = -1;
    int64_t idle_since = now_ms(), next = 0;
    for (;;) {
        char *line;
        int left = (int)(next - now_ms());
        if (left > 0) {
            hana_tune_tick();
            bool clerk = hana_prog_clerk(left);      /* プログラムの、すぐ済む仕事（記録・音・保存・ページの切り替え）を 1 つ。無ければ待つ */
            while (xQueueReceive(s_console, &line, clerk ? 0 : pdMS_TO_TICKS(left)) == pdTRUE) {
                console_run(line);
                memset(line, 0, strlen(line));       /* Wi-Fi のパスワードが入ることがある */
                free(line);
            }
            continue;
        }
        next = now_ms() + 2000;
        bool before = usb;
        hana_board_power(&usb, &battery);
        bool wifi = wifi_mgr_is_connected();
        hana_update(set_power, (int[]){usb, battery, wifi});
        if (usb != before) hana_event(usb ? "USB power came" : "USB power went");      /* 車の電源の入り切り。車が答えるまで何秒かかるかも、これで分かる */
        if (usb && (!before || !s_usb_ms)) { s_usb_ms = now_ms(); hana_wake(); }
        else if (!usb && !s_usb_ms) s_usb_ms = 1;       /* 電池で起動した: 次に来たら、そのとき */
        if (s_clock_dirty) { s_clock_dirty = false; hana_clock_save(); }
        int zone = s_zone_new;
        if (zone != ZONE_NONE && zone != s_zone) {      /* another country, or summer time has begun */
            s_zone = zone;
            zone_use();
            zone_save();
            xSemaphoreTake(s_lock, portMAX_DELAY);
            taste_now();
            xSemaphoreGive(s_lock);
            hana_event("time zone: UTC%+d min", zone);
        }
#if CONFIG_MUSE_GADGET_BLE_STANDALONE
        (void)sntp;   /* 時刻はスマホからもらう（clock_set） */
#else
        if (wifi && !sntp) {
            esp_sntp_config_t c = ESP_NETIF_SNTP_DEFAULT_CONFIG("ntp.nict.jp");
            c.sync_cb = on_time;
            sntp = esp_netif_sntp_init(&c) == ESP_OK;
        }
        hana_ble_relax_poll();               /* the pace of the adapter's link. In the Bluetooth build the task of the talks looks after it */
#endif
        if (atomic_exchange(&s_first_dirty, false)) first_save();
        if (s_cfg_dirty) { s_cfg_dirty = false; config_save(); }
        if (s_rules_dirty) { s_rules_dirty = false; rules_save(); }
        hana_collect_house(false);
        hana_snap_t s;
        hana_get(&s);
        if (usb || s.link == HANA_LINK_READING || s_trip.id[0]) idle_since = now_ms();
        hana_config_t c;
        hana_config_get(&c);
        int64_t limit = c.battery_min * 60000LL + (s.queued && s.muse ? 180000 : 0);   /* 送っている途中なら少し待つ */
        if (now_ms() - idle_since > limit) {
            ESP_LOGI(TAG, "no USB power and the car is off: powering down");
            put_away();
            hana_board_off();
        }
        int level;
        if (s_restart && now_ms() > s_restart && (hana_talk_state(&level) == HANA_TALK_IDLE || now_ms() > s_restart + 60000) && (s_reader_done || now_ms() > s_restart + 10000)) {
            put_away();
            esp_restart();
        }
    }
}

#if HANA_BENCH                         /* 試験用の本体だけ（HANA_BENCH=1 ./build.sh）: 登録の承認を、USB から押したことにする（>hana_confirm） */
static volatile int64_t s_press_until;
#endif
static bool setup_button(bool *pressed) {              /* what the SDK takes for its one button */
#if HANA_BENCH
    if (now_ms() < s_press_until && hana_ui_confirming()) { *pressed = true; return true; }
#endif
    *pressed = hana_ui_pressed();
    return true;
}

/* JSON の部品は小さいものが何百個も要る。内蔵 RAM は Bluetooth と音に残しておく */
static void *json_malloc(size_t n) { return heap_caps_malloc_prefer(n, 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT, MALLOC_CAP_8BIT); }

void hana_start(void) {
    cJSON_InitHooks(&(cJSON_Hooks){json_malloc, free});
    canvas_reserve(1280 * 1024);        /* ほかの大きなものより先に、PSRAM の下半分から */
    if (!s_lock) s_lock = xSemaphoreCreateMutex();
    s_console = xQueueCreate(16, sizeof(char *));
    s_raw_lock = xSemaphoreCreateMutex();
    s_raws = heap_caps_calloc(1, sizeof(*s_raws), MALLOC_CAP_SPIRAM);
    s_trend_lock = xSemaphoreCreateMutex();
    if ((s_trend = heap_caps_calloc(1, hana_trend_bytes(HANA_TREND_ROWS), MALLOC_CAP_SPIRAM))) s_trend->cap = HANA_TREND_ROWS;
    s_snap.battery = -1;
    s_snap.usb = true;
    config_load();
    zone_use();
    taste_now();
    button_set_reader(setup_button);
    if (!hana_board_init()) { ESP_LOGE(TAG, "board init failed"); return; }
    hana_clock_load();
    hana_ui_start();
    hana_voice_start();
    if (!hana_store_init()) return;
    hana_garage_start();
    if ((s_event_old = hana_file_read(EVENTS_FILE, NULL))) hana_file_remove(EVENTS_FILE);
    hana_tune_start();
    hana_collect_start();
    if (!hana_prog_start()) ESP_LOGE(TAG, "programs are not available");   /* 無くても記録は続ける */
    if (!hana_ble_start()) return;
    hana_sync_start();
    xTaskCreatePinnedToCore(house, "hana_house", 10240, NULL, 3, NULL, 1);   /* 生の記録の圧縮（ROM の miniz）が 6.5 KB 使う */
    xTaskCreatePinnedToCore(reader, "hana_read", 7168, NULL, 5, &s_task, 1);
    ESP_LOGI(TAG, "recorder %s started", HANA_VERSION);
}

/* ---- SDK への相乗り（リンク時の差し替え。CMakeLists.txt） ---- */

/* 起動の途中で SDK が状態の明かりを用意する所。NVS と本体の名前はもう使える。 */
bool __real_muse_bootguard_console_word(const char *line, char *out, size_t cap);
/* 2 回落ちると SDK は安全モード（記録しない）に入ったままになる。車では誰も直せないので、1 分たったら戻す。 */
static void leave_safe(void *arg) {
    (void)arg;
    char out[64];
    vTaskDelay(pdMS_TO_TICKS(60000));
    __real_muse_bootguard_console_word("safe=0", out, sizeof(out));
    vTaskDelete(NULL);
}
bool __wrap_led_status_init(void) {
    if (muse_bootguard_mode() == MUSE_BOOT_SAFE) {
        xTaskCreate(leave_safe, "hana_safe", 4096, NULL, 3, NULL);
        return true;
    }
    hana_start();
    return true;
}
void __wrap_led_status_set_state(led_state_t state) { hana_ui_link_state(state); }
void __wrap_led_status_set_title(const char *title) { (void)title; }

#if CONFIG_MUSE_GADGET_BLE_STANDALONE
/* Bluetooth 版: 記録はスマホの Muse アプリが中継する。画面つきの SDK だけが渡す口（時計・電池）を足す。 */
static const char *phone_model(void) { return "Hanasumeter"; }
static int phone_battery(void) {
    hana_snap_t s;
    hana_get(&s);
    return s.battery;
}
static void phone_clock_set(int64_t ms, bool has_offset, int16_t offset, bool has_flags, uint8_t flags, bool store) {
    (void)has_flags; (void)flags;
    if (!store || !hana_time_valid((time_t)(ms / 1000))) return;   /* store は確かめ済みの相手だけ */
    if (has_offset && offset >= -720 && offset <= 840) s_zone_new = offset;      /* the task that keeps house does the rest */
    struct timeval tv = {.tv_sec = (time_t)(ms / 1000), .tv_usec = (suseconds_t)(ms % 1000 * 1000)};
    settimeofday(&tv, NULL);
    s_clock_dirty = true;   /* 本体の時計へは見張りのタスクで */
}
static void phone_clock_get(int64_t *ms, int16_t *offset, uint8_t *flags) {
    time_t t = time(NULL);
    *ms = hana_time_valid(t) ? (int64_t)t * 1000 : INT64_MIN;
    *offset = (int16_t)(s_zone == ZONE_NONE ? ZONE_JAPAN : s_zone);
    *flags = 1;
}
static int phone_volume(void) {
    hana_config_t c;
    hana_config_get(&c);
    return c.volume;
}
static void phone_set_volume(uint8_t v) {   /* アプリ側で変えたとき */
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_cfg.volume = v > 100 ? 100 : v;
    xSemaphoreGive(s_lock);
    s_cfg_dirty = true;
}
void __real_mg_ble_init(const mg_ble_platform_t *p);
void __wrap_mg_ble_init(const mg_ble_platform_t *p) {   /* p は SDK の static。hana_start より先に呼ばれる */
    if (!s_lock) s_lock = xSemaphoreCreateMutex();
    mg_ble_platform_t *w = (mg_ble_platform_t *)p;
    w->model = phone_model;
    w->battery_pct = phone_battery;
    w->clock_set = phone_clock_set;
    w->clock_get = phone_clock_get;
    w->speaker_write = hana_voice_speaker;
    w->speaker_depth_us = hana_voice_depth_us;
    w->speaker_volume = phone_volume;
    w->set_speaker_volume = phone_set_volume;
    w->assistant_state = hana_voice_assistant;
    __real_mg_ble_init(w);
}
#endif

/* USB から Wi-Fi を足す: >hana_wifi={"ssid":"…","password":"…"}（tools/add_wifi.py が送る）。 */
static void console_run(char *line);
/* USB の命令。SDK の受け取り側は作業場（スタック）が狭いので、見張りのタスクに渡して処理する。 */
bool __wrap_muse_bootguard_console_word(const char *line, char *out, size_t cap) {   /* SDK が知らない行はここへ来る */
    if (strncmp(line, "hana_", 5) != 0) return __real_muse_bootguard_console_word(line, out, cap);
    if (cap) out[0] = 0;
    char *copy = s_console ? strdup(line) : NULL;     /* SDK の安全モードでは、記録係は動いていない */
    if (copy && xQueueSend(s_console, &copy, 0) != pdTRUE) free(copy);
    hana_prog_nudge();
    if (!s_console) printf("the recorder isn't running (safe mode)\n");
    return true;
}

static void console_run(char *line) {
    static const char KEY[] = "hana_wifi=";
    if (strcmp(line, "hana_status") == 0) {
        char *j = hana_status_json();
        printf("@hana_status %s\n", j ? j : "{}");
        fflush(stdout);
        cJSON_free(j);
        return;
    }
    if (hana_prog_usb(line) || hana_vm_usb(line)) return;
    if (strncmp(line, "hana_quiet=", 11) == 0) { hana_quiet(line[11] == '1'); printf("@hana_quiet %c\n", line[11]); fflush(stdout); return; }
    if (strncmp(line, "hana_fake=", 10) == 0) {
#if HANA_BENCH
        s_soak = line[10] == '2';
#endif
        if (line[10] == '1' || hana_soak()) { s_rehearsal = true; hana_ble_disconnect(); printf("@hana_fake %c\n", line[10]); }
        else if (s_rehearsal) { printf("@hana_fake 0, restarting\n"); fflush(stdout); vTaskDelay(pdMS_TO_TICKS(200)); esp_restart(); }
        fflush(stdout);
        return;
    }
    if (strcmp(line, "hana_crash") == 0) abort();   /* 試験用: 落ちたあとの立ち直りを見る */
    if (strncmp(line, "hana_do=", 8) == 0) {   /* Muse の命令を USB から試す: >hana_do=hana.mark {"text":"…"} */
        char name[24];
        const char *sp = strchr(line + 8, ' ');
        snprintf(name, sizeof(name), "%.*s", sp ? (int)(sp - line - 8) : 23, line + 8);
        cJSON *q = sp ? cJSON_Parse(sp + 1) : NULL;
        bool later = hana_prog_command(name, q, 0, NULL);
        cJSON_Delete(q);
        if (later) return;        /* 答えは @hana_prog で出る */
        char *j = hana_command_of_muse(name, sp ? sp + 1 : NULL);
        printf("@hana_do %s\n", j ? j : "error");
        fflush(stdout);
        cJSON_free(j);
        return;
    }
    if (strncmp(line, "hana_time=", 10) == 0) {   /* PC から時刻を合わせる（UTC の秒） */
        hana_clock_hint((time_t)atoll(line + 10));
        printf("@hana_time ok\n");
        fflush(stdout);
        return;
    }
    if (strcmp(line, "hana_cat") == 0) {
        char *t = hana_store_newest();
        printf("@hana_cat begin\n%s@hana_cat end\n", t ? t : "");
        fflush(stdout);
        free(t);
        return;
    }
    if (strncmp(line, "hana_set=", 9) == 0) {   /* 設定を USB から: >hana_set={"interval_s":4} */
        char *j = hana_command_of_muse("hana.configure", line + 9);
        printf("@hana_set %s\n", j ? j : "error");
        fflush(stdout);
        cJSON_free(j);
        return;
    }
#if CONFIG_MUSE_GADGET_BLE_STANDALONE
    if (hana_voice_usb(line)) return;
    if (strncmp(line, "hana_pcm=", 9) == 0) { hana_talk_test_audio(line + 9); return; }
    if (strncmp(line, "hana_drop=", 10) == 0) { hana_ble_talk_drop(line[10] == '1'); return; }
#endif
    if (strncmp(line, "hana_learn=", 11) == 0) { hana_collect_learn(line + 11); return; }
    if (strcmp(line, "hana_talk") == 0) { hana_talk_press(); return; }
#if HANA_BENCH
    if (strcmp(line, "hana_pmu") == 0 || strcmp(line, "hana_cold") == 0) {      /* 電源の部品の中身を出す / 電源の部品ごと入れ直す（抜き差しと同じ、冷えた状態からの起動を試す） */
        uint8_t v = 0;
        for (int r = 0; r < 0xA0; r++) { uint8_t reg = (uint8_t)r; hana_i2c(HANA_BUS_INSIDE, 0x34, &reg, 1, &v, 1); if (r % 16 == 0) printf("%s@hana_pmu %02x:", r ? "\n" : "", r); printf(" %02x", v); }
        printf("\n@hana_pmu end\n"); fflush(stdout);
        if (line[5] == 'c' && hana_hw()->pmu == HANA_PMU_AXP2101 && hana_i2c(HANA_BUS_INSIDE, 0x34, (const uint8_t[]){0x10}, 1, &v, 1)) { vTaskDelay(pdMS_TO_TICKS(100)); hana_i2c(HANA_BUS_INSIDE, 0x34, (const uint8_t[]){0x10, (uint8_t)(v | 2)}, 2, NULL, 0); }
        return;
    }
    if (strcmp(line, "hana_part") == 0) { hana_collect_part_dump(); return; }
    if (strncmp(line, "hana_gps=", 9) == 0) { void hana_gps_play(int how); hana_gps_play(atoi(line + 9)); fflush(stdout); return; }
    if (strncmp(line, "hana_pace=", 10) == 0) { printf("@hana_pace %d\n", hana_ble_pace(atoi(line + 10))); fflush(stdout); return; }
    if (strcmp(line, "hana_confirm") == 0) { s_press_until = now_ms() + 300; printf("@hana_confirm %d\n", hana_ui_confirming()); fflush(stdout); return; }
#endif
    if (strcmp(line, "hana_shot") == 0 || strcmp(line, "hana_tap") == 0) {   /* 画面を PC で確かめる（tools/screenshot.py） */
        if (line[5] == 's') hana_ui_shot(); else hana_ui_tap();
        return;
    }
    if (strncmp(line, KEY, sizeof(KEY) - 1) != 0) return;
    cJSON *o = cJSON_Parse(line + sizeof(KEY) - 1);
    const cJSON *ssid = cJSON_GetObjectItemCaseSensitive(o, "ssid"), *pw = cJSON_GetObjectItemCaseSensitive(o, "password");
    bool ok = cJSON_IsString(ssid) && ssid->valuestring[0] && strlen(ssid->valuestring) <= 32 && cJSON_IsString(pw) &&
              strlen(pw->valuestring) >= 8 && strlen(pw->valuestring) <= 63;
    /* iPhone のテザリングは一覧に出ないことが多いので、名前を指定して探す（hidden） */
    ok = ok && wifi_known_remember(ssid->valuestring, pw->valuestring, WIFI_KNOWN_AUTH_PSK, 1);
    if (cJSON_IsString(pw)) memset(pw->valuestring, 0, strlen(pw->valuestring));
    cJSON_Delete(o);
    printf("@hana_wifi %s\n", ok ? "ok" : "error");
    fflush(stdout);
    return;
}
