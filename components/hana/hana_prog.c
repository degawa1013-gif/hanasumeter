/* SPDX-License-Identifier: MIT
 * Muse が書いたプログラム（JavaScript）を受け取り、試し、動かし、覚えておく。
 *   仕事のタスク（hana_desk）: Muse の頼み。受け取り・保存・絵の送信・返事。通信で何十秒も待つことがある
 *   見張りのタスク（hana_house、hana_main.c）: プログラムの、すぐ済む仕事。音・記録・保存・ページの切り替え
 *   描くタスク（hana_draw）: JavaScript と塗り。作業場（スタック）が PSRAM なので、flash には触れない
 * 車の読み取り・記録・お知らせ・承認の画面は別のタスクにあり、プログラムが壊れても続く。 */
#include "hana_prog.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "canvas_bench.h"
#include "canvas_font.h"
#include "canvas_image.h"
#include "canvas_png.h"
#include "canvas_port.h"
#include "canvas_shared.h"
#include "canvas_trial.h"
#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_partition.h"
#include "esp_rom_crc.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "esp_freertos_hooks.h"
#include "hana.h"
#include "hana_all.h"
#include "hana_car.h"
#include "hana_collect.h"
#include "hana_hw.h"
#include "hana_raw.h"
#include "hana_tune.h"
#include "hana_vm.h"
#include "mbedtls/base64.h"
#if CONFIG_MUSE_GADGET_BLE_STANDALONE
#include "mg_ble.h"
#endif
#include "noise_control.h"

static const char *TAG = "hana.prog";

#define W 320
#define H 240
#define NAME 17                        /* 名前（終わりの 0 も） */
#define SCREENS 8                      /* 覚えておく画面の数 */
#define BACKS 4                        /* 裏のプログラムの数。どれも動かしたままにする */
#define CARDS (SCREENS + BACKS)
#define VERSIONS 12                    /* 1 つにつき、戻れる版の数 */
#define ALIVE_SCREENS 3                /* 同時に動かしておく画面 */
#define ALIVE (ALIVE_SCREENS + BACKS)
#define CODE_MAX (96 * 1024)
#define DATA_MAX 8192
#define JS_MEMORY (1024 * 1024)
#define DEMO_MS 90000                  /* 新しい画面を、見本の値で見せる時間 */
#define FRAME_MS 45                    /* これより速くは描かない */
#define ASSETS 8                       /* 試し描きの前に取り寄せる絵・文書 */
#define FILE_MAX_BYTES (200 * 1024)
#define DIR_SCREEN HANA_REMOTE_DIR "/screens"
#define DIR_BACK HANA_REMOTE_DIR "/programs"

static int64_t ms(void) { return esp_timer_get_time() / 1000; }
static int64_t us(void) { return esp_timer_get_time(); }
static bool s_local;                   /* USB から頼まれた仕事の間: Muse の作業場所には送らない */
static const char *put(const char *path, const void *data, size_t len, int timeout_ms) { return s_local ? "not sent: asked over USB" : hana_put(path, data, len, timeout_ms); }
static char *copy(const char *s) { if (!s) return NULL; size_t n = strlen(s) + 1; char *p = c2d_malloc(n); return p ? memcpy(p, s, n) : NULL; }

/* ---- 覚えていること（鍵は K.lock） ---- */

typedef struct { char name[NAME]; bool back, off; int version, last; } card_t;   /* last: いちばん新しい版の番号。off: 止めてある */
static EXT_RAM_BSS_ATTR struct {
    SemaphoreHandle_t lock;
    card_t card[CARDS];                /* 画面が先、裏のものが後ろ */
    int screens, backs;
    int shown;                         /* 見せている画面。-1: 標準 */
    char home[NAME];                   /* 人か Muse が最後に選んだもの（起動したら、ここから）。裏のプログラムが出したものでは変わらない。空: 標準 */
    char first[NAME];                  /* いつもここから始める画面。"standard" もあり。空: home から */
    char *data;                        /* Muse やプログラムが置いた値（JSON） */
    int64_t data_at;                   /* 0 でなければ、この時刻に保存する */
    char error[CARDS][240];            /* 動いている最中の、いちばん新しい間違い */
    char error_of[CARDS][NAME];
    char ignored[160];                 /* 断った操作の、いちばん新しいもの */
    bool ready;
} K;                                   /* 内蔵の RAM は Bluetooth と音のために空けておく */
static void lock(void) { xSemaphoreTake(K.lock, portMAX_DELAY); }
static void unlock(void) { xSemaphoreGive(K.lock); }
/* 画面・裏のものの増減と、どれを見せるかを変える間の鍵（K.lock より先に取る）。仕事のタスクと見張りのタスクの両方が変えるので。
 * 通信や試しの間は持たない */
static SemaphoreHandle_t s_pages, s_data;   /* s_data: data を読んで直して書く間 */
static void pages(bool take) { if (take) xSemaphoreTakeRecursive(s_pages, portMAX_DELAY); else xSemaphoreGiveRecursive(s_pages); }
static card_t *find(const char *name, bool back) {
    for (int i = 0; i < K.screens + K.backs; i++) if (K.card[i].back == back && strcmp(K.card[i].name, name) == 0) return &K.card[i];
    return NULL;
}
static void chose(int i) { K.shown = i; snprintf(K.home, sizeof(K.home), "%s", i >= 0 ? K.card[i].name : ""); }   /* 人か Muse が選んだ。K.lock の中で */
static void set_error(const char *name, const char *text) {   /* text NULL: 消す */
    lock();
    int at = -1;
    for (int i = 0; i < CARDS; i++) if (strcmp(K.error_of[i], name) == 0) at = i;
    for (int i = 0; i < CARDS && at < 0; i++) if (!K.error_of[i][0]) at = i;
    if (at < 0) at = 0;
    snprintf(K.error_of[at], NAME, "%s", text ? name : "");
    snprintf(K.error[at], sizeof(K.error[at]), "%s", text ? text : "");
    c2d_whole(K.error[at]);
    unlock();
}

static uint16_t *s_fb;
static volatile bool s_dark;
static volatile uint32_t s_reads = 1;  /* 車を読むたびに増える */
static volatile int64_t s_demo_until, s_touched = -100000;   /* 最後に画面に触った時刻 */
static QueueHandle_t s_desk, s_quick, s_draw;
/* 動かし始めてから 20 秒たっていない印。落ちて再起動しても残る。残っていれば、作ったものを動かさずに起動する
 * （2 回続けて落ちると SDK が 1 分間の安全モードに入り、画面も記録も止まるので、1 回目で止める） */
static RTC_NOINIT_ATTR struct { uint32_t magic, crashes; } s_trouble;
#define TROUBLE 0x1eafca12

/* ---- 仕事 ---- */

typedef enum { D_COMMAND, D_FILE, D_PUT, D_ACT, D_KEEP, D_SELECT, D_AGAIN, D_NOTHING } desk_kind_t;   /* D_ACT から後ろは、すぐ済む仕事 */
typedef struct {
    desk_kind_t kind;
    noise_ctrl_session_generation_t gen;
    char *id;                          /* Muse の頼みの番号。NULL: USB から */
    char *name;                        /* 命令・操作・プログラムの名前 */
    cJSON *args;
    char *text;                        /* 保存する中身など（PSRAM） */
    int number;
    bool image, back;
} desk_t;
typedef enum { P_TRIAL, P_LOAD, P_SHOW, P_DROP, P_TOUCH, P_DATA, P_FILE, P_RAW, P_PNG, P_BENCH } draw_kind_t;
typedef struct {
    draw_kind_t kind;
    char name[NAME];
    bool back, now, again, image;
    char *code;                        /* PSRAM。描くタスクが free する */
    size_t len;
    int kept;                          /* code の中の、localStorage の場所。0: 無い */
    int a, x, y;
    const char *with, *kept_now;       /* P_TRIAL: 差し替える値（JSON）、いま残っている localStorage、コマの数と間隔 */
    int frames, every;
    int64_t at;                        /* P_TOUCH: 触った時刻 */
    const uint16_t *px;                /* P_PNG: 絵（NULL なら trial の絵。a: 並べたほう）と、できた PNG の置き場所 */
    uint8_t **png;
    size_t *png_len;
    ctry_t *trial;
    const ctry_asset_t *assets;
    cjs_error_t *err;
    bool *ok;
    SemaphoreHandle_t done;
} draw_t;

static void desk_free(desk_t *d) { free(d->id); free(d->name); cJSON_Delete(d->args); c2d_free_mem(d->text); }
static bool desk_put(desk_t d) {
    QueueHandle_t q = d.kind < D_ACT ? s_desk : s_quick;
    if (q && xQueueSend(q, &d, 0) == pdTRUE) return true;
    desk_free(&d);
    return false;
}
/* 描くタスクに頼み、終わるまで待つ（仕事のタスクから）。描くタスクは必ず終わりを知らせるので、番人の時間は長くとる。 */
static SemaphoreHandle_t s_ask, s_done;     /* 頼むのは 1 つずつ（鍵の順: s_pages → s_ask） */
static bool draw_ask(draw_t d, int wait_ms) {
    xSemaphoreTake(s_ask, portMAX_DELAY);
    xSemaphoreTake(s_done, 0);
    d.done = s_done;
    bool ok = xQueueSend(s_draw, &d, pdMS_TO_TICKS(20000)) == pdTRUE;
    if (!ok) c2d_free_mem(d.code);
    else if (xSemaphoreTake(s_done, pdMS_TO_TICKS(wait_ms)) != pdTRUE) {
        ESP_LOGE(TAG, "the drawing task doesn't answer");
        xSemaphoreTake(s_done, portMAX_DELAY);   /* 結果の置き場所を先に消すと、あとから書かれて壊れる。待つしかない */
    }
    xSemaphoreGive(s_ask);
    return ok;
}

/* ================ 描くタスク ================ */

typedef struct live {
    char name[NAME];
    bool back, dead, drags;
    bool held, seen;                   /* 触れた・離したを、プログラムが受け取った / 1 度は見せた */
    bool sampled;                      /* 見本の値で動かした: 残した値や最高記録は本物でないので、保存せず、本番の前に読み込み直す */
    bool asked;                        /* 読み込み直しを頼んだ */
    bool data_new;                     /* hana.data has brought something since its last run */
    int refresh_ms;                    /* car.refresh。0: 決めない */
    cjs_t *j;
    char *said;                        /* console.log の、終わりのほう（鍵は K.lock） */
    char *kept;                        /* localStorage */
    int64_t kept_at, wake, fresh_at, used_at, ran_at;
    uint32_t reads, needs;
    int fails;
    float js_ms, paint_ms, fps;        /* js・paint はならした値、fps は 2 秒ごとに数えたもの */
    int64_t count_from;
    int runs;
} live_t;
static live_t s_live[ALIVE], *s_now;   /* s_now: 見せている 1 枚 */
static char s_paused[NAME];            /* 試しの間、場所を空けるために休ませた画面 */
#define RAW_BOX 40
typedef struct { void *owner; int id, n; char *d; } raw_t;   /* 生の返事。n < 0: d はだめだった理由 */
static raw_t s_raw_box[RAW_BOX];       /* 読むタスクが置き、描くタスクが取る */
static SemaphoreHandle_t s_raw_lock;
static csh_t *s_shared;
static hana_car_t s_car;
static hana_totals_t s_totals;
static hana_sample_t *s_sample;
static int64_t s_demo_from;
static char s_demo_of[NAME];            /* 見本の値で見せている画面。ほかの画面に替わったら、見本は終わり（前からある画面に、うその値を出さない） */

static bool demo_on(void) { return s_demo_until > ms(); }
static bool sample_ready(void) {
    if (!s_sample) { s_sample = c2d_calloc(1, hana_sample_bytes()); if (s_sample) s_sample->scene = -1; }
    return s_sample != NULL;
}
/* the made-up car of a rehearsal, as poor as the real one: what this car has refused is a dash there, too */
static void sample_as(int scene, int64_t at) {
    static int64_t looked;
    if (!looked || ms() - looked > 2000) {
        uint32_t no = 0;
        for (int i = 0; i < HANA_CAR_FIELD_COUNT; i++) if (HANA_CAR_FIELDS[i].kind == CJS_NUMBER && hana_collect_refused(HANA_CAR_FIELDS[i].key)) no |= hana_car_needs(1ull << i, 0);
        s_sample->without = no;
        looked = ms();
    }
    hana_sample_set(s_sample, scene, at);
}
static int sample_signal(const char *name, double max_age, double *out, int cap, const char **why) {
    const hana_sig_t *g = hana_collect_refused(name) ? hana_sig(name) : NULL;
    if (g) { out[0] = NAN; return g->count > 1 ? -2 : 0; }
    return hana_sample_signal(s_sample, name, max_age, out, cap, why);
}
static void look_at_car(void) {        /* 動かす前に、いまの車の値を写す */
    hana_snap_t *s = c2d_malloc(sizeof(*s));
    if (!s) return;
    hana_get(s);
    static const char *const STATE[] = {[HANA_LINK_SEARCH] = "searching", [HANA_LINK_WAIT] = "waiting", [HANA_LINK_CAR_OFF] = "off", [HANA_LINK_READING] = "", [HANA_LINK_UNSUPPORTED] = "unsupported"};
    s_car.v = s->v;
    s_car.live = s->link == HANA_LINK_READING && ms() - s->read_ms < 45000;
    s_car.age_s = s->read_ms ? (double)(ms() - s->read_ms) / 1000 : -1;
    s_car.state = s->link == HANA_LINK_READING ? hana_state_name(s->state) : STATE[s->link];
    s_car.demo = false;
    hana_totals(&s_totals);
    s_car.trip = &s_totals;
    c2d_free_mem(s);
    if (s_car.live) s_demo_until = 0;
    if (demo_on() && sample_ready()) sample_as(0, ms() - s_demo_from);
}
/* 見本の値で見せるのは画面だけ。裏のプログラムに見本を渡すと、うその記録や警告になる。 */
static const hana_car_t *car(const live_t *l) { return l && !l->back && demo_on() && s_sample ? &s_sample->car : &s_car; }

static int64_t h_ms(void *a) { (void)a; return ms(); }
static double h_number(void *a, int f) { return hana_car_number(car(a), f); }
static const char *h_text(void *a, int f) { return hana_car_text(car(a), f); }
static int h_list(void *a, const char *k, double *o, int n) { return hana_car_list(car(a), k, o, n); }
static int h_history(void *a, const char *k, double s, cjs_point_t *o, int n) {
    if (!hana_field(k)) return csh_history(s_shared, k, s, o, n);     /* 車の値が先。同じ名前の shared に、置き換えられないように */
    if (car(a)->demo) return hana_car_history(&s_sample->trend, k, s, o, n);
    return (int)hana_history(k, s, (hana_point_t *)(void *)o, (size_t)n);
}
static int h_trip(void *a, const char *const **k, double *o, int n) { return hana_car_trip(car(a), k, o, n); }
static char *h_data(void *a) { (void)a; lock(); char *s = copy(K.data); unlock(); return s; }
static void want(void);
static void log_add(const char *json);
/* 続けて呼びすぎた操作を断る。断ったことは hana.status に出す */
static bool allowed(const live_t *l, const char *name) {
    static struct { double left; int64_t at; } had[16];
    int level, i = 0;
    int64_t t = ms();
    while (HANA_ACT_LIMITS[i].name && strcmp(HANA_ACT_LIMITS[i].name, name) != 0) i++;
    const ctry_limit_t *m = &HANA_ACT_LIMITS[i];
    if (!m->name || i >= 16) return true;
    if (strcmp(name, "talk") == 0) {
        if (hana_talk_state(&level) != HANA_TALK_IDLE) return false;   /* 聞いている・考えている間の「押した」は、話を打ち切ってしまう */
        if (t - s_touched < 5000 && !l->back && hana_hw()->touch_at) return true;      /* begun by a finger. Not where a program says what is touched (hw.provide) */
    }
    if (!had[i].at) had[i].left = m->burst;
    had[i].left += (double)(t - had[i].at) / m->every_ms;
    if (had[i].left > m->burst) had[i].left = m->burst;
    had[i].at = t;
    if (had[i].left >= 1) { had[i].left -= 1; return true; }
    lock();
    snprintf(K.ignored, sizeof(K.ignored), "%s: hana.%s was called too often (it works %d time%s, then once every %g s): the rest was ignored", l->name, name, m->burst, m->burst > 1 ? "s" : "", m->every_ms / 1000.0);
    unlock();
    return false;
}
static void h_act(void *a, const char *name, const char *json) {   /* hana.beep() など。待つものもあるので、仕事のタスクへ */
    live_t *l = a;
    if (strcmp(name, "sound") == 0) {  /* 高さを変え続けることがあるので、待たせずにここで */
        cJSON *o = cJSON_Parse(json);
        const char *t = cJSON_GetStringValue(cJSON_GetObjectItem(o, "type"));
        if (!hana_voice_set(l, (int)cJSON_GetNumberValue(cJSON_GetObjectItem(o, "id")), t, (float)cJSON_GetNumberValue(cJSON_GetObjectItem(o, "hz")), (float)cJSON_GetNumberValue(cJSON_GetObjectItem(o, "volume")), !l->back && (l != s_now || s_dark)))
            ESP_LOGW(TAG, "%s: hana.sound: at most 4 at once", l->name);
        cJSON_Delete(o);
        return;
    }
    if (strcmp(name, "refresh") == 0) {
        double s = 0;
        const char *p = strchr(json, ':');
        if (p) s = atof(p + 1);
        l->refresh_ms = s > 0 ? s < 0.2 ? 200 : s > 60 ? 60000 : (int)(s * 1000) : 0;
        want();
        return;
    }
    if (strcmp(name, "log") == 0) { log_add(json); return; }        /* 行を落とさないように、ほかの仕事の列に並ばせない */
    if (!allowed(l, name)) return;
    if (uxQueueSpacesAvailable(s_quick) < 6) { ESP_LOGW(TAG, "%s: hana.%s dropped (busy)", l->name, name); return; }   /* ページの切り替えと保存の分は空けておく */
    desk_put((desk_t){.kind = D_ACT, .name = strdup(name), .args = cJSON_Parse(json), .text = copy(l->name), .back = l->back});
}
/* console.log と注意。Muse が hana.screen・hana.program の一覧で読めるように、終わりの分だけ取っておく */
#define SAID 1600
static void h_log(void *a, const char *level, const char *s) {
    static int64_t from;
    static int lines;
    live_t *l = a;
    if (ms() - from > 1000) { from = ms(); lines = 0; }
    if (lines++ < 5) ESP_LOGI(TAG, "%s [%s] %.180s", l ? l->name : "?", level, s);   /* USB へは 1 秒に 5 行まで（1 行 10 ms 近くかかる） */
    if (!l) return;
    if (!l->said) { l->said = c2d_calloc(1, SAID); if (!l->said) return; }
    char b[230], when[10];
    time_t t = time(NULL);
    struct tm tm;
    localtime_r(&t, &tm);
    strftime(when, sizeof(when), "%H:%M:%S", &tm);
    snprintf(b, sizeof(b), "%s %s%.200s", when, strcmp(level, "log") == 0 ? "" : "[warning] ", s);
    size_t n = strlen(c2d_whole(b));
    for (size_t i = 0; i < n; i++) if (b[i] == '\n' || b[i] == '\r') b[i] = ' ';
    lock();
    size_t have = strlen(l->said);
    while (have + n + 2 > SAID) { char *e = strchr(l->said, '\n'); if (!e) { have = 0; l->said[0] = 0; break; } have -= (size_t)(e + 1 - l->said); memmove(l->said, e + 1, have + 1); }
    memcpy(l->said + have, b, n);
    l->said[have + n] = '\n';
    l->said[have + n + 1] = 0;
    unlock();
}
static char *h_load(void *a) { return copy(((live_t *)a)->kept); }
static void h_save(void *a, const char *s) {
    live_t *l = a;
    c2d_free_mem(l->kept);
    l->kept = copy(s);
    if (l->sampled) return;                      /* 見本の値から作ったものは残さない */
    if (!l->kept_at) l->kept_at = ms() + 5000;   /* 5 秒まとめてから書く（flash を傷めない） */
}
static int s_file_id;
static int h_file(void *a, const char *name, bool image) {
    live_t *l = a;
    char b[128];
    snprintf(b, sizeof(b), "%s\n%.100s", l->name, name);
    int id = ++s_file_id;
    desk_put((desk_t){.kind = D_FILE, .name = strdup(b), .number = id, .image = image, .back = l->back});
    return id;
}
static int h_raw(void *a, const char *ecu, const char *req, double every, const char **why) { return hana_raw_add(ecu, req, every, a, why); }
/* car.get('名前')。見本の値を出している間は、表の「ふつうの値」 */
static int h_signal(void *a, const char *name, double max_age, double *out, int cap, const char **why) {
    live_t *l = a;
    if (car(a)->demo) return sample_signal(name, max_age, out, cap, why);
    /* brakes and steering are read only in P. On the road the last value from there is no value, as in the rehearsal */
    const hana_sig_t *s = hana_sig(name);
    const hana_ecu_t *e = s ? hana_ecu(s->ecu) : NULL;
    if (e && e->rule == HANA_ECU_PARKED && strcmp(s_car.state, "driving") == 0 && !(max_age > 0 && max_age < 20)) max_age = 20;
    return hana_collect_signal(name, l && l->refresh_ms ? l->refresh_ms : 2000, max_age, out, cap, why);
}
static bool h_has(void *a, const char *name) { (void)a; return hana_car_has(name) && !hana_collect_refused(name); }
static const char *h_info(void *a, int i) {
    (void)a;
    const hana_pack_t *p = hana_pack();
    hana_taste_t t = hana_taste();
    return i == 0 ? p->id : i == 1 ? p->words : i == 2 ? p->kind : i == 3 ? t.ja ? "ja" : "en" : i == 4 ? t.miles ? "mi" : "km" : t.fahrenheit ? "F" : "C";
}
static void h_raw_stop(void *a, int id) { (void)a; hana_raw_remove(id); }
static int h_sget(void *a, const char *k, double *n, char **t) { (void)a; return csh_get(s_shared, k, n, t); }
static bool h_sset(void *a, const char *k, int kind, double n, const char *t) { (void)a; return csh_set(s_shared, k, kind, n, t, ms()); }
static int h_skey(void *a, int i, char *o, int c) { (void)a; return csh_key(s_shared, i, o, c); }
static double h_device(void *a, const char *k) {
    (void)a;
    if (strcmp(k, "ax") == 0 || strcmp(k, "ay") == 0 || strcmp(k, "az") == 0) { float g[3]; return hana_accel(g) ? g[k[1] - 'x'] : NAN; }
    if (strcmp(k, "uptime") == 0) return (double)(ms() / 1000);
    hana_config_t c;
    hana_config_get(&c);
    if (strcmp(k, "volume") == 0) return c.volume;
    if (strcmp(k, "brightness") == 0) return c.brightness;
    hana_snap_t *s = c2d_malloc(sizeof(*s));
    double r = NAN;
    if (s) { hana_get(s); r = strcmp(k, "battery") == 0 ? (s->battery >= 0 ? s->battery : NAN) : strcmp(k, "usb") == 0 ? s->usb : strcmp(k, "phone") == 0 ? s->muse : NAN; }
    c2d_free_mem(s);
    return r;
}
static int h_motion(void *a, int n, float *x, float *y, float *z, double *hz) { (void)a; *hz = HANA_MOTION_HZ; return hana_motion(n, x, y, z); }
/* Pins and parts (hw in prelude.js). The drawing task waits for the answer; one exchange over I2C takes about a millisecond */
static uint8_t pmu_now(uint8_t reg) { uint8_t v = 0; hana_i2c(HANA_BUS_INSIDE, 0x34, &reg, 1, &v, 1); return v; }
static int hw_info(uint8_t *out, size_t cap) {
    const hana_hw_t *h = hana_hw();
    cJSON *o = cJSON_CreateObject(), *p = cJSON_AddObjectToObject(o, "parts"), *q = cJSON_AddObjectToObject(o, "ports"), *f = cJSON_AddArrayToObject(o, "pins");
    cJSON_AddStringToObject(o, "board", h->name);
    uint8_t seen[24];
    int n = hana_i2c_scan(HANA_BUS_INSIDE, seen, sizeof(seen));
    for (int i = 0; i < n; i++) { char k[8]; const char *w = hana_hw_part(seen[i]); snprintf(k, sizeof(k), "0x%02x", seen[i]); cJSON_AddStringToObject(p, k, w ? w : "unknown"); }
    const struct { const char *name, *one, *two; const int8_t *pin; } P[] = {{"A", "sda", "scl", h->a}, {"B", "in", "out", h->b}, {"C", "rx", "tx", h->c}};
    for (int i = 0; i < 3; i++) if (P[i].pin[0] >= 0) { cJSON *x = cJSON_AddObjectToObject(q, P[i].name); cJSON_AddNumberToObject(x, P[i].one, P[i].pin[0]); cJSON_AddNumberToObject(x, P[i].two, P[i].pin[1]); }
    for (int i = 0; i < 49; i++) if (h->pins >> i & 1) cJSON_AddItemToArray(f, cJSON_CreateNumber(i));
    char *t = cJSON_PrintUnformatted(o);
    size_t len = t ? strlen(t) : 0;
    if (len > cap) len = 0;
    if (len) memcpy(out, t, len);
    cJSON_free(t);
    cJSON_Delete(o);
    return (int)len;
}
static int h_hw(void *arg_, const char *op, int a, int b, int c, const uint8_t *in, size_t n, uint8_t *out, size_t cap, const char **why) {
    (void)arg_;
    static char no[230];
    int v = 0;
    const char *bad = NULL;
#define IS(s) (strcmp(op, s) == 0)
    if (IS("info")) return hw_info(out, cap);
    if (IS("scan")) { int k = hana_i2c_scan(a, out, (int)cap); if (k >= 0) return k; *why = k == HANA_I2C_TAKEN ? "a satellite receiver is plugged into port A and read already: car.get('lat'), 'lon', 'altitude'" : "this gadget has no such socket"; return -1; }
    if (IS("read") || IS("write") || IS("may") || IS("peek")) {      /* for a rehearsal (canvas_trial.c). may: would this writing be all right, and is the part there? peek: read, but no answer is no surprise */
        bool get = IS("read") || IS("peek"), ask = IS("may");
        if (get && (c < 1 || c > 1500)) { *why = "read 1 to 1500 bytes"; return -1; }
        if (!get && !n) { *why = "nothing to write"; return -1; }
        if ((bad = hana_i2c_refuse(hana_hw()->pmu, HANA_S3, a, (uint8_t)b, in, n, pmu_now))) { *why = bad; return -1; }      /* also before a reading: read([register, value], 1) writes the value */
        if (ask ? hana_i2c(a, (uint8_t)b, NULL, 0, NULL, 0) : hana_i2c(a, (uint8_t)b, in, n, get ? out : NULL, get ? (size_t)c : 0)) return get ? c : 0;
        static int64_t looked;
        uint8_t seen[24];
        bool look = !IS("peek") && (!looked || ms() - looked > 20000);          /* find out and tell what does answer. It takes 0.4 seconds, so only now and then */
        if (look) looked = ms();
        int k = look ? hana_i2c_scan(a, seen, sizeof(seen)) : -2, at = snprintf(no, sizeof(no), "0x%02x didn't answer %s. ", b, a == HANA_BUS_A ? "at the red socket (port A)" : "inside the gadget");
        if (k == -2) {}
        else if (k == HANA_I2C_TAKEN) snprintf(no + at, sizeof(no) - (size_t)at, "A satellite receiver is plugged in there and read already: car.get('lat'), 'lon', 'altitude'");
        else if (k <= 0) snprintf(no + at, sizeof(no) - (size_t)at, "%s", a == HANA_BUS_A ? "Nothing answers there: is the sensor plugged in all the way?" : "Nothing answers there.");
        else { at += snprintf(no + at, sizeof(no) - (size_t)at, "These do:"); for (int i = 0; i < k && at < (int)sizeof(no) - 7; i++) at += snprintf(no + at, sizeof(no) - (size_t)at, " 0x%02x", seen[i]); }
        *why = no;
        return -1;
    }
    if (IS("mode")) bad = hana_pin_mode(a, b);
    else if (IS("set")) bad = hana_pin_write(a, b);
    else if (IS("get")) { if (!(bad = hana_pin_read(a, &v))) { out[0] = (uint8_t)v; return 1; } }
    else if (IS("analog")) { if (!(bad = hana_pin_analog(a, &v))) { out[0] = (uint8_t)v; out[1] = (uint8_t)(v >> 8); return 2; } }
    else if (IS("pwm")) bad = hana_pin_pwm(a, b, c);
    else if (IS("leds")) bad = hana_leds(a, in, (int)(n / 3));
    else if (IS("open")) bad = hana_serial_open(a, b, c);
    /* the same for a rehearsal: what a running program drives or has open is left alone, and the port only listens. 1: it is open, 2: somebody else has it */
    else if (IS("allowed")) { char k[12]; snprintf(k, sizeof(k), "%.*s", (int)n, in ? (const char *)in : ""); bad = in ? hana_give_refuse(k) : hana_pin_refuse(a); }      /* the same question without doing it */
    else if (IS("try")) { if (!hana_pin_driven(a)) bad = hana_pin_mode(a, b); }
    else if (IS("hear")) {
        if (b >= 0 && (!(hana_hw()->pins >> b & 1) || hana_hw()->inputs >> b & 1)) bad = "the pin for sending (tx) belongs to the gadget, or can only be read: hw.pins";
        else if (a >= 0 && hana_serial_is_open()) return 2;
        else if (a >= 0 && !(bad = hana_serial_open(a, -1, c))) return 1;
    }
    else if (IS("take")) return hana_serial_read(out, cap);
    else if (IS("send")) bad = hana_serial_write(in, n);
    else if (IS("close")) hana_serial_close();
    else if (IS("give")) { char k[12]; snprintf(k, sizeof(k), "%.*s", (int)n, in ? (const char *)in : ""); bad = hana_give(k, a, b, c); }
    else bad = "unknown operation";
#undef IS
    if (!bad) return 0;
    *why = bad;
    return -1;
}
static bool h_page(void *a, int i, char *out, size_t cap) {
    (void)a;
    lock();
    if (i < 0) { snprintf(out, cap, "%s", K.shown >= 0 && hana_ui_on_program() ? K.card[K.shown].name : "standard"); unlock(); return true; }   /* 試しの間は s_now が休んでいることがある */
    bool ok = i < K.screens;
    if (ok) snprintf(out, cap, "%s", K.card[i].name);
    unlock();
    return ok;
}
static cjs_host_t host_of(live_t *l) {
    return (cjs_host_t){.arg = l, .background = l && l->back, .now_ms = h_ms, .real_ms = h_ms, .fields = HANA_CAR_FIELDS, .field_count = HANA_CAR_FIELD_COUNT, .number = h_number, .text = h_text, .list = h_list,
                        .lists = HANA_CAR_LISTS, .history = h_history, .trip = h_trip, .signal = h_signal, .has = h_has, .info = h_info, .data = h_data, .act = h_act, .log = h_log, .load = h_load, .save = h_save, .file = h_file,
                        .raw = h_raw, .raw_stop = h_raw_stop, .shared_get = h_sget, .shared_set = h_sset, .shared_key = h_skey, .device = h_device, .motion = h_motion, .page = h_page, .hw = h_hw};
}

static void keep(live_t *l) {          /* localStorage を書いてもらう */
    if (!l->kept_at) return;
    l->kept_at = l->kept && !desk_put((desk_t){.kind = D_KEEP, .name = strdup(l->name), .text = copy(l->kept), .back = l->back}) ? ms() + 2000 : 0;   /* 混んでいたら、あとでもう一度 */
}
static void want(void) {               /* 動いているプログラムが使う値を、車から優先して読んでもらう */
    uint32_t n = 0;
    int fast = 0;
    for (int i = 0; i < ALIVE; i++) if (s_live[i].j && !s_live[i].dead && (s_live[i].back || (&s_live[i] == s_now && !s_dark))) {
        n |= s_live[i].needs;
        if (s_live[i].refresh_ms && (!fast || s_live[i].refresh_ms < fast)) fast = s_live[i].refresh_ms;
    }
    hana_want(n, fast);
}
static void drop(live_t *l) {
    keep(l);
    hana_voice_drop(l);
    hana_raw_remove_all(l);
    cjs_free(l->j);
    c2d_free_mem(l->kept);
    if (s_now == l) s_now = NULL;
    lock();
    c2d_free_mem(l->said);
    memset(l, 0, sizeof(*l));
    unlock();
    want();
}
static live_t *alive(const char *name, bool back) { for (int i = 0; i < ALIVE; i++) if (s_live[i].j && s_live[i].back == back && strcmp(s_live[i].name, name) == 0) return &s_live[i]; return NULL; }
static bool is_live(const void *p) { for (int i = 0; i < ALIVE; i++) if (&s_live[i] == p && s_live[i].j) return true; return false; }

static void explain(char *out, size_t cap, const cjs_error_t *e) {
    int n = snprintf(out, cap, "%s", e->text);
    if (e->line && n > 0 && n < (int)cap) snprintf(out + n, cap - (size_t)n, " — line %d, column %d: %s", e->line, e->column, e->code);
    c2d_whole(out);
}
static void trouble(live_t *l, const cjs_error_t *e) {   /* 動いている最中の間違い */
    char b[240];
    explain(b, sizeof(b), e);
    ESP_LOGW(TAG, "%s: %s", l->name, b);
    set_error(l->name, b);
    if (++l->fails < 4 && !e->timeout && !e->memory) return;   /* たまたまの 1 回では止めない */
    l->dead = true;
    hana_voice_drop(l);
    hana_raw_remove_all(l);
    want();
    if (!l->back) hana_ui_screen_broken(b);
}

static void paint(live_t *l) {         /* 変わった所だけ塗り、画面に知らせる */
    c2d_box_t b[C2D_BOXES];
    int n = c2d_commit(cjs_canvas(l->j), b);
    if (l != s_now) return;
    for (int i = 0; i < n; i++) {
        c2d_paint(cjs_canvas(l->j), b[i], s_fb, W);
        hana_ui_screen_dirty(b[i].x0, b[i].y0, b[i].x1, b[i].y1);
    }
}

static int64_t s_calm;                 /* これを過ぎても落ちていなければ、プログラムのせいではない。0: まだ何も動かしていない */
static void risk(void) { s_trouble.crashes = 1; s_calm = ms() + 20000; }

/* 画面用のメモリ（s_fb）は 1 枚を使い回す。見せるもの（か、これから見せるもの）だけに貸す */
static void lend(live_t *l) { cjs_screen(l->j, s_fb, W); c2d_dirty(cjs_canvas(l->j)); }
static void take_back(live_t *l) { cjs_screen(l->j, NULL, 0); }

/* 続いた want バイトが取れるまで、見えていない画面を、長く見ていないものからやめる（送ったときに読み込み直せる） */
static bool room(size_t want) {
    while (heap_caps_get_largest_free_block(C2D_BIG) < want) {
        live_t *old = NULL;
        for (int i = 0; i < ALIVE_SCREENS; i++) if (s_live[i].j && &s_live[i] != s_now && (!old || s_live[i].used_at < old->used_at)) old = &s_live[i];
        if (!old) return false;
        drop(old);
    }
    return true;
}
/* 読み込んで動かし始める。kept は中で持つ。 */
static bool start(const char *name, bool back, const char *code, size_t len, char *kept, cjs_error_t *e) {
    live_t *l = alive(name, back);
    if (l) { if (!l->sampled) { c2d_free_mem(kept); kept = copy(l->kept); } drop(l); l = NULL; }   /* 動いていたものの続きの値を使う（見本の値で動いていたなら、保存してあるもの） */
    int from = back ? ALIVE_SCREENS : 0, to = back ? ALIVE : ALIVE_SCREENS;
    for (int i = from; i < to && !l; i++) if (!s_live[i].j) l = &s_live[i];
    if (!l) {                          /* いちばん見ていない画面をやめる */
        l = &s_live[from];
        for (int i = from + 1; i < to; i++) if (s_live[i].used_at < l->used_at) l = &s_live[i];
        drop(l);
    }
    snprintf(l->name, sizeof(l->name), "%s", name);
    l->back = back;
    l->kept = kept;
    l->used_at = ms();
    l->sampled = !back && demo_on();
    look_at_car();
    room(500 * 1024);
    cjs_host_t h = host_of(l);
    l->j = cjs_new(&h, W, H, JS_MEMORY);
    if (!l->j) { memset(e, 0, sizeof(*e)); snprintf(e->text, sizeof(e->text), "out of memory"); drop(l); return false; }
    if (!back) { if (s_now) take_back(s_now); lend(l); }
    risk();
    if (!cjs_load(l->j, code, len, e)) {
        l->kept_at = 0;                /* 始められなかったものが書きかけた値は残さない */
        drop(l);
        if (!back && s_now) { lend(s_now); s_now->fresh_at = 0; }
        return false;
    }
    l->drags = cjs_wants_drag(l->j);
    l->reads = s_reads;
    l->fresh_at = ms() + 1000;
    return true;
}
static void show(live_t *l) {
    cjs_error_t e;
    bool back = l && l != s_now && l->seen;        /* 前に見せていた画面に戻る */
    if (s_now && s_now != l) { if (!s_now->dead) cjs_event(s_now->j, "hide", &e); keep(s_now); hana_voice_mute(s_now, true); take_back(s_now); }
    if (demo_on() && (!l || strcmp(l->name, s_demo_of) != 0)) s_demo_until = 0;
    s_now = l;
    if (l) {
        l->used_at = ms();
        l->wake = l->fresh_at = 0;
        l->held = false;
        l->seen = true;
        hana_voice_mute(l, s_dark);
        lend(l);                       /* 前の画面の絵が残っているので、全部塗り直す */
        if (back && !l->dead) cjs_event(l->j, "show", &e);
    }
    want();
}

/* 描くタスクが休みなく動くと、見張り役（IDLE1）が動けず、15 秒で本体ごと再起動になる。しばらく動けていなければ、長めに休む */
static volatile uint32_t s_idle_at, s_idle_gap;      /* 最後に動けた時刻と、いちばん長く動けなかった時間（ms） */
static bool idle_seen(void) {
    uint32_t t = (uint32_t)ms(), gap = t - s_idle_at;
    if (gap > s_idle_gap) s_idle_gap = gap;
    s_idle_at = t;
    return true;
}
static int nap(void) { return (uint32_t)ms() - s_idle_at > 2000 ? 20 : 1; }   /* 休む長さ（ms） */

/* ---- 試し ---- */

static int64_t live_step(int64_t until);
static void raws_deliver(void);
static void sample_scene(void *a, int scene, int64_t at) {
    static int64_t last;
    (void)a;
    vTaskDelay(pdMS_TO_TICKS(nap()));
    sample_as(scene, at);
    if (ms() - last < 250 || demo_on()) return;   /* 試している間も、いまの画面と裏のものを止めない（見本の値を使っているときは、値の置き場所が同じなので休む） */
    raws_deliver();
    live_step(ms());
    last = ms();
}
static double t_number(void *a, int f) { (void)a; return hana_car_number(&s_sample->car, f); }
static const char *t_text(void *a, int f) { (void)a; return hana_car_text(&s_sample->car, f); }
static int t_list(void *a, const char *k, double *o, int n) { (void)a; return hana_car_list(&s_sample->car, k, o, n); }
static int t_history(void *a, const char *k, double s, cjs_point_t *o, int n) { (void)a; return hana_car_history(&s_sample->trend, k, s, o, n); }
static int t_trip(void *a, const char *const **k, double *o, int n) { (void)a; return hana_car_trip(&s_sample->car, k, o, n); }
static int t_signal(void *a, const char *k, double age, double *o, int n, const char **why) { (void)a; return sample_signal(k, age, o, n, why); }
static int t_raw(void *a, const char *ecu, const char *req, uint8_t *out, int cap, const char **why) {
    (void)a;
    *why = hana_raw_refuse(ecu, req, true, true);
    if (!*why) *why = hana_collect_unlisted(hana_ecu(ecu)->tx, req);
    return *why ? -2 : hana_raw_sample(ecu, req, out, cap);
}
static c2d_image_t *decode(const uint8_t *d, size_t n) { return canvas_decode(d, n, W * 2, H * 2); }

static int64_t scene_wall(void *a, int scene) { (void)a; return hana_scene_wall(scene); }
/* a 0: すべての場面で試す。1〜: その場面だけ */
static void trial(const draw_t *d) {
    const char *one[2] = {d->a ? HANA_SCENES[d->a - 1] : NULL, NULL};
    ctry_t *out = d->trial;
    memset(out, 0, sizeof(*out));
    for (int i = 0; i < ALIVE_SCREENS; i++) if (s_live[i].j && &s_live[i] != s_now) drop(&s_live[i]);   /* 見えていない画面は、送ったときに読み込み直せる */
    int64_t t0 = ms();
    size_t before = heap_caps_get_free_size(C2D_BIG);
    s_paused[0] = 0;
    if (s_now && !d->back && (before < 1300 * 1024 || !room(500 * 1024))) {      /* 新しい画面といまの画面を同時に置く場所が無い: いまの画面は、絵を残したまま休ませる（resume() で続きから） */
        snprintf(s_paused, sizeof(s_paused), "%s", s_now->name);
        drop(s_now);
    }
    if (!sample_ready()) { snprintf(out->err.text, sizeof(out->err.text), "out of memory"); return; }
    s_sample->scene = -1;
    cjs_host_t h = host_of(NULL);
    h.number = t_number; h.text = t_text; h.list = t_list; h.history = t_history; h.trip = t_trip; h.signal = t_signal;
    ctry_in_t in = {.host = h, .scene = sample_scene, .scenes = d->a ? one : HANA_SCENES, .first = d->a ? d->a - 1 : 0, .raw = t_raw, .decode = decode, .assets = d->assets, .asset_count = d->x,
                    .background = d->back, .memory = JS_MEMORY, .run_ms = d->y, .wall = scene_wall, .with = d->with, .kept = d->kept_now, .shared = s_shared, .all = !d->a, .frames = d->frames, .every_ms = d->every, .limits = HANA_ACT_LIMITS, .us = us};
    ctry_run(&in, d->code, d->len, W, H, out);
    ESP_LOGI(TAG, "rehearsal: %d ms, %u KB of PSRAM free before, %u KB at its end, %u KB in one piece", (int)(ms() - t0), (unsigned)(before / 1024), (unsigned)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024), (unsigned)(heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM) / 1024));
    if (demo_on()) s_sample->scene = -1; else { c2d_free_mem(s_sample); s_sample = NULL; }
}

static void breathe(void) { vTaskDelay(1); }
static void draw_handle(draw_t *d) {
    cjs_error_t e;
    live_t *l;
    switch (d->kind) {
    case P_TRIAL: trial(d); break;
    case P_BENCH: canvas_bench(us, breathe); break;
    case P_PNG: *d->png = d->px ? canvas_png(d->px, W, H, W, d->png_len, c2d_realloc) : ctry_png(d->trial, d->a, d->png_len, c2d_realloc); break;   /* 圧縮は作業場を 6 KB 近く使うので、広いこちらで */
    case P_LOAD:
        memset(&e, 0, sizeof(e));
        l = alive(d->name, d->back);
        *d->ok = (!d->again && l && !l->dead && !(l->sampled && !demo_on())) || start(d->name, d->back, d->code, d->len, d->kept ? copy(d->code + d->kept) : NULL, &e);
        if (!*d->ok && d->err) *d->err = e;
        if (*d->ok && d->now) show(alive(d->name, false));
        break;
    case P_SHOW: show(d->name[0] ? alive(d->name, false) : NULL); break;
    case P_DROP: if ((l = alive(d->name, d->back))) { if (d->again) l->kept_at = 0; drop(l); } break;   /* again: 消すので、残す値も要らない */
    case P_DATA:
        for (int i = 0; i < ALIVE; i++) {
            if (!s_live[i].j || s_live[i].dead) continue;
            s_live[i].data_new = true;                             /* run() sends the event */
            int64_t soon = s_live[i].ran_at + 100;                 /* not at once: a program that puts another value in every update(), or whenever this event comes, would never rest */
            if (soon < s_live[i].fresh_at) s_live[i].fresh_at = soon;
        }
        break;
    case P_TOUCH:
        if (ms() - d->at > 1500) break;       /* 試し描きなどで待たされていた間の指。まとめて効くと、思わぬ所が押される */
        if (s_now && !s_now->dead) {
            static const char *const KIND[] = {"down", "move", "up", "tap", "hold"};
            bool taken = false;
            if (!cjs_touch(s_now->j, KIND[d->a], d->x, d->y, &taken, &e)) trouble(s_now, &e);
            else if (d->a == 3 && !taken && !s_now->held) hana_ui_step(1);   /* 使われなかったタップは、ページ送り。触れた・離したを受け取る画面なら、使われた */
            if (d->a == 0) s_now->held = taken; else if (d->a == 2 && taken) s_now->held = true;
            s_now->wake = 0;
            if (taken) s_now->fresh_at = 0;
        } else if (d->a == 3) hana_ui_step(1);
        break;
    case P_FILE:
        l = alive(d->name, d->back);
        if (l && !l->dead) {
            bool ok;
            if (d->image) { c2d_image_t *im = d->code && d->len ? decode((const uint8_t *)d->code, d->len) : NULL; ok = cjs_image(l->j, d->a, im, &e); c2d_image_unref(im); }
            else ok = cjs_file(l->j, d->a, d->len ? d->code : NULL, d->len, d->code, &e);   /* len 0: code はだめだった理由 */
            if (!ok) trouble(l, &e);
            l->fresh_at = l->wake = 0;
        }
        break;
    case P_RAW: break;                 /* 起こされただけ。生の返事は raws_deliver() が渡す */
    }
    c2d_free_mem(d->code);
    if (d->done) xSemaphoreGive(d->done);
}

static void raws_deliver(void) {       /* 届いている生の返事を、頼んだプログラムへ */
    cjs_error_t e;
    for (int i = 0; i < RAW_BOX; i++) {
        if (!s_raw_box[i].d) continue;
        xSemaphoreTake(s_raw_lock, portMAX_DELAY);
        raw_t r = s_raw_box[i];
        s_raw_box[i].d = NULL;
        xSemaphoreGive(s_raw_lock);
        if (r.d && is_live(r.owner)) {
            live_t *l = r.owner;
            if (!l->dead && !cjs_raw(l->j, r.id, (const uint8_t *)r.d, r.n, r.n < 0 ? r.d : NULL, &e)) trouble(l, &e);
            l->wake = 0;
        }
        c2d_free_mem(r.d);
    }
}

static bool s_prof;                    /* 試験用（>hana_prof=1）: 見えている画面で、何に時間がかかっているかを 20 コマごとに出す */
static void prof(float js, float paint) {
    static int n;
    static float a, b;
    a += js; b += paint;
    if (++n < 20) return;
    char say[300];
    c2d_cost_say(n, say, sizeof(say));
    printf("@hana_prof js %.1f paint %.1f: %s\n", (double)(a / (float)n), (double)(b / (float)n), say);
    fflush(stdout);
    n = 0; a = b = 0;
    c2d_cost(us);
}
/* 1 つを 1 回動かす。次に起こす時刻は l->wake。 */
static void run(live_t *l) {
    int64_t t = ms();
    bool fresh = l->reads != s_reads || t >= l->fresh_at;
    cjs_error_t e;
    int next = -1;
    if (demo_on() && !l->back) l->sampled = true;
    l->reads = s_reads;
    l->ran_at = t;
    int64_t t0 = esp_timer_get_time(), t1;
    bool ok = !l->data_new || cjs_event(l->j, "data", &e);
    l->data_new = false;
    ok = ok && cjs_tick(l->j, fresh, &next, &e);
    t1 = esp_timer_get_time();
    if (ok) { if (fresh && l->fails) l->fails--; paint(l); }
    else trouble(l, &e);
    float a = (float)(t1 - t0) / 1000, b = (float)(esp_timer_get_time() - t1) / 1000;
    if (s_prof && l == s_now) prof(a, b);
    l->js_ms += (a - l->js_ms) * 0.1f;
    l->paint_ms += (b - l->paint_ms) * 0.1f;
    l->runs++;
    if (!l->count_from || t - l->count_from > 10000) { l->count_from = t; l->runs = 0; }       /* 始めと、休んだあと */
    else if (t - l->count_from >= 2000) { l->fps = (float)l->runs * 1000 / (float)(t - l->count_from); l->count_from = t; l->runs = 0; }
    int least = l->back ? 100 : FRAME_MS;
    l->wake = next < 0 ? INT64_MAX : t + (next < least ? least : next);
    if (fresh) l->fresh_at = t + 1000; /* update()・draw() は、新しい値が来たときと 1 秒ごと */
    uint32_t lists, was = l->needs;
    uint64_t used = cjs_used(l->j, &lists);
    l->needs |= hana_car_needs(used, lists);
    if (l->needs != was) want();
}

/* 時の来ているものを 1 つ、1 回だけ動かす。返りは、次に誰かの時が来る時刻（until まで）。動かしたら 0 */
static int64_t live_step(int64_t until) {
    static bool dark;
    int64_t t = ms(), due = until;
    if (dark != s_dark) { dark = s_dark; want(); if (s_now) hana_voice_mute(s_now, dark); }
    int level;
    bool talking = hana_talk_state(&level) != HANA_TALK_IDLE;   /* 会話中は、声のために画面を休む */
    live_t *next = NULL;
    for (int i = 0; i < ALIVE; i++) {
        live_t *l = &s_live[i];
        if (!l->j || l->dead) continue;
        if (l->kept_at && t > l->kept_at) keep(l);
        if (!l->back && (l != s_now || dark || talking)) continue;
        int64_t at = l->reads != s_reads ? t : l->wake < l->fresh_at ? l->wake : l->fresh_at;
        if (talking && at < l->used_at + 1000) at = l->used_at + 1000;
        if (at < due || (!next && at <= due)) { due = at; next = l; }
    }
    if (!next || t < due) return due;
    look_at_car();
    if (next->back) next->used_at = ms();
    run(next);
    return 0;
}
static void draw_task(void *arg) {
    (void)arg;
    for (;;) {
        if (s_calm && ms() > s_calm) { s_trouble.crashes = 0; s_calm = 0; }
        raws_deliver();
        if (!demo_on()) {              /* 見本の時間が終わった */
            if (s_sample) { c2d_free_mem(s_sample); s_sample = NULL; if (s_now) s_now->fresh_at = 0; }
            if (s_now && s_now->sampled && !s_now->dead && !s_now->asked) s_now->asked = desk_put((desk_t){.kind = D_AGAIN, .name = strdup(s_now->name)});
        }
        int64_t t = ms(), due = uxQueueMessagesWaiting(s_draw) ? t + 1 : live_step(t + 500);
        if (!due) font_frame();
        int wait = due > t ? (int)(due - t) : 0;
        draw_t d;
        if (xQueueReceive(s_draw, &d, pdMS_TO_TICKS(wait < 10 ? nap() : wait)) == pdTRUE) draw_handle(&d);
    }
}

/* ================ 仕事のタスク ================ */

/* 画面の置き場を広げすぎない（同じ領域に、送るのを待つ記録がある）。取り直せる控え → 古い版 の順に、古いものから消す */
#define COPIES_MAX (700 * 1024)        /* 取り寄せた絵・文書の控え */
#define KEEP_MAX (2400 * 1024)         /* 控え・版・残した値の、ぜんぶ */
static void path_of(char *out, size_t cap, const char *name, bool back, int version);
static void tidy(void) {
    char old[64], file[48];
    while (hana_file_total("f-", old, sizeof(old)) > COPIES_MAX && old[0] && hana_file_remove(old)) {}
    while (hana_file_total("", NULL, 0) > KEEP_MAX) {
        if (hana_file_total("f-", old, sizeof(old)) && old[0]) { if (hana_file_remove(old)) continue; break; }
        old[0] = 0;
        for (int i = 0, most = 0; i < CARDS; i++) {   /* 古い版をいちばん多く持つものの、いちばん古い 1 つ */
            lock();
            card_t c = i < K.screens + K.backs ? K.card[i] : (card_t){0};
            unlock();
            int have = 0, first = 0;
            for (int v = c.last - VERSIONS + 1; v <= c.last; v++) {
                if (v < 1 || v == c.version) continue;
                path_of(file, sizeof(file), c.name, c.back, v);
                if (hana_file_size(file) < 0) continue;
                have++;
                if (!first) first = v;
            }
            if (have > most) { most = have; path_of(old, sizeof(old), c.name, c.back, first); }
        }
        if (!old[0] || !hana_file_remove(old)) break;
    }
}

static void path_of(char *out, size_t cap, const char *name, bool back, int version) { snprintf(out, cap, "%s%s@%d.js", back ? "+" : "", name, version); }
static void store_of(char *out, size_t cap, const char *name, bool back) { snprintf(out, cap, "%s%s.store", back ? "+" : "", name); }

static void save_index(void) {
    cJSON *o = cJSON_CreateObject(), *a = cJSON_AddArrayToObject(o, "cards");
    lock();
    cJSON_AddStringToObject(o, "screen_firmware", HANA_VERSION);
    cJSON_AddStringToObject(o, "home", K.home);
    if (K.first[0]) cJSON_AddStringToObject(o, "first", K.first);
    for (int i = 0; i < K.screens + K.backs; i++) {
        cJSON *c = cJSON_CreateObject();
        cJSON_AddStringToObject(c, "name", K.card[i].name);
        cJSON_AddNumberToObject(c, "v", K.card[i].version);
        cJSON_AddNumberToObject(c, "last", K.card[i].last);
        if (K.card[i].back) cJSON_AddBoolToObject(c, "back", true);
        if (K.card[i].off) cJSON_AddBoolToObject(c, "off", true);
        cJSON_AddItemToArray(a, c);
    }
    unlock();
    char *t = cJSON_PrintUnformatted(o);
    if (t) hana_file_write("index.json", t, strlen(t));
    cJSON_free(t);
    cJSON_Delete(o);
}
static void load_index(void) {
    char *t = hana_file_read("index.json", NULL);
    cJSON *o = t ? cJSON_Parse(t) : NULL;
    const cJSON *c;
    lock();
    for (int back = 0; back < 2; back++) cJSON_ArrayForEach(c, cJSON_GetObjectItem(o, "cards")) {
        const char *n = cJSON_GetStringValue(cJSON_GetObjectItem(c, "name"));
        if (!n || !n[0] || strlen(n) >= NAME || cJSON_IsTrue(cJSON_GetObjectItem(c, "back")) != (back == 1) || (back ? K.backs >= BACKS : K.screens >= SCREENS)) continue;
        card_t *k = &K.card[K.screens + K.backs];
        *k = (card_t){.back = back, .off = cJSON_IsTrue(cJSON_GetObjectItem(c, "off")), .version = (int)cJSON_GetNumberValue(cJSON_GetObjectItem(c, "v")), .last = (int)cJSON_GetNumberValue(cJSON_GetObjectItem(c, "last"))};
        snprintf(k->name, sizeof(k->name), "%s", n);
        if (back) K.backs++; else K.screens++;
    }
    /* Keep every design. Only resume a selection made on this firmware.
     * Without native touch the guide isn't available, so retain the old startup policy. */
    const char *version = cJSON_GetStringValue(cJSON_GetObjectItem(o, "screen_firmware"));
    if (!hana_hw()->touch_at || (version && !strcmp(version, HANA_VERSION))) {
        const cJSON *s = cJSON_GetObjectItem(o, "shown");      /* 前の版の書き方 */
        if (cJSON_IsNumber(s) && s->valueint >= 0 && s->valueint < K.screens) chose(s->valueint);
        for (int k = 0; k < 2; k++) {
            const char *n = cJSON_GetStringValue(cJSON_GetObjectItem(o, k ? "first" : "home"));
            const card_t *p = n ? find(n, false) : NULL;
            if (k && n && (p || strcmp(n, "standard") == 0)) { snprintf(K.first, sizeof(K.first), "%s", n); K.shown = p ? (int)(p - K.card) : -1; }
            else if (!k && p) chose((int)(p - K.card));
        }
    }
    K.data = hana_file_read("data.json", NULL);
    unlock();
    cJSON_Delete(o);
    free(t);
}

/* 保存してあるものを動かす。now: 見せる / again: 動いていても読み込み直す */
static bool open_card(const char *name, bool back, bool now, bool again, cjs_error_t *e) {
    char path[48];
    size_t n = 0, k = 0;
    lock();
    const card_t *c = find(name, back);
    if (c) path_of(path, sizeof(path), name, back, c->version);
    unlock();
    memset(e, 0, sizeof(*e));
    char *code = c ? hana_file_read(path, &n) : NULL;
    if (!code) { snprintf(e->text, sizeof(e->text), "the saved program is missing"); return false; }
    store_of(path, sizeof(path), name, back);
    char *kept = hana_file_read(path, &k), *both = c2d_malloc(n + k + 2);
    bool ok = both != NULL;
    if (ok) {
        memcpy(both, code, n + 1);
        if (kept) memcpy(both + n + 1, kept, k + 1);
        draw_t d = {.kind = P_LOAD, .code = both, .len = n, .kept = kept ? (int)n + 1 : 0, .back = back, .now = now, .again = again, .err = e, .ok = &ok};
        snprintf(d.name, sizeof(d.name), "%s", name);
        if (!draw_ask(d, 60000)) { ok = false; snprintf(e->text, sizeof(e->text), "the gadget is too busy"); }
    } else snprintf(e->text, sizeof(e->text), "out of memory");
    free(code);
    free(kept);
    return ok;
}
static void show_none(void) { draw_t d = {.kind = P_SHOW}; xQueueSend(s_draw, &d, pdMS_TO_TICKS(3000)); }

/* ---- Muse への返事 ---- */

static const char *arg(const cJSON *a, const char *k) { const char *s = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(a, k)); return s && *s ? s : NULL; }
static cJSON *failure(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static cJSON *failure(const char *fmt, ...) {   /* 届くのは message だけ */
    char *b = c2d_malloc(3000);
    cJSON *r = cJSON_CreateObject();
    cJSON_AddBoolToObject(r, "ok", false);
    if (b) {
        va_list ap;
        va_start(ap, fmt);
        vsnprintf(b, 3000, fmt, ap);
        va_end(ap);
        c2d_whole(b);
    }
    cJSON_AddStringToObject(cJSON_AddObjectToObject(r, "error"), "message", b ? b : "out of memory");
    c2d_free_mem(b);
    return r;
}
static cJSON *success(cJSON *payload) {
    cJSON *r = cJSON_CreateObject();
    cJSON_AddBoolToObject(r, "ok", true);
    cJSON_AddItemToObject(r, "payload", payload);
    return r;
}
static void lines_to(cJSON *o, const char *key, const char *s) {   /* 1 行 1 つの文を JSON の配列に */
    if (!s || !*s) return;
    cJSON *a = cJSON_AddArrayToObject(o, key);
    while (*s) {
        size_t n = strcspn(s, "\n");
        char b[440];
        snprintf(b, sizeof(b), "%.*s", (int)(n < sizeof(b) - 1 ? n : sizeof(b) - 1), s);
        cJSON_AddItemToArray(a, cJSON_CreateString(c2d_whole(b)));
        s += n;
        if (*s) s++;
    }
}
static void picture_to(cJSON *o, const char *key, const uint16_t *px, ctry_t *t, bool sheet, const char *file) {   /* 絵（px か、試しの絵）を Muse の作業場所に置き、その場所を書く */
    size_t n = 0;
    char path[96];
    uint8_t *png = NULL;
    snprintf(path, sizeof(path), DIR_SCREEN "/%s", file);
    if (!s_local && (px || t)) draw_ask((draw_t){.kind = P_PNG, .px = px, .trial = t, .a = sheet, .png = &png, .png_len = &n}, 20000);
    const char *err = s_local ? "not sent: asked over USB" : png ? put(path, png, n, 40000) : "out of memory";
    c2d_free_mem(png);
    if (err) cJSON_AddStringToObject(o, "picture_error", err); else cJSON_AddStringToObject(o, key, path);
}
static void now_picture(cJSON *o) {    /* いま見えているもの。プログラムの画面なら、描くタスクが PNG にする間は変わらないので、写さずにそのまま */
    bool live = s_fb && hana_ui_on_program();
    uint16_t *own = live ? NULL : hana_ui_picture();
    picture_to(o, "picture", live ? s_fb : own, NULL, false, "now.png");
    c2d_free_mem(own);
}
void hana_prog_status(cJSON *o) {
    if (!K.lock) return;
    lock();
    cJSON *a = cJSON_AddArrayToObject(o, "screens"), *b = cJSON_AddArrayToObject(o, "programs");
    for (int i = 0; i < K.screens; i++) cJSON_AddItemToArray(a, cJSON_CreateString(K.card[i].name));
    for (int i = K.screens; i < K.screens + K.backs; i++) { char t[40]; snprintf(t, sizeof(t), "%s%s", K.card[i].name, K.card[i].off ? " (stopped)" : ""); cJSON_AddItemToArray(b, cJSON_CreateString(t)); }
    cJSON_AddStringToObject(o, "showing", K.shown >= 0 && hana_ui_on_program() ? K.card[K.shown].name : "standard");
    for (int i = 0; i < ALIVE; i++) if (s_live[i].j && (&s_live[i] == s_now || s_live[i].back)) {   /* ほかのタスクが書いている最中でも、数が少しずれるだけ */
        char k[32], v[96];
        snprintf(k, sizeof(k), "speed_of_%.16s", s_live[i].name);
        snprintf(v, sizeof(v), "%.0f runs/s, %.0f ms of JavaScript and %.0f ms of painting each", (double)s_live[i].fps, (double)s_live[i].js_ms, (double)s_live[i].paint_ms);
        cJSON_AddStringToObject(o, k, v);
    }
    if (K.first[0]) cJSON_AddStringToObject(o, "starts_with", K.first);
    if (K.ignored[0]) cJSON_AddStringToObject(o, "ignored_calls", K.ignored);
    cJSON *e = NULL;
    for (int i = 0; i < CARDS; i++) if (K.error_of[i][0]) { if (!e) e = cJSON_AddObjectToObject(o, "program_errors"); cJSON_AddStringToObject(e, K.error_of[i], K.error[i]); }
    unlock();
}

static bool name_ok(const char *s, size_t cap) {
    size_t n = strlen(s);
    if (!n || n >= cap || strcmp(s, "standard") == 0) return false;
    for (; *s; s++) if (!((*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z') || (*s >= '0' && *s <= '9') || *s == '-' || *s == '_')) return false;
    return true;
}
/* Up to 0.5.0 the gadget's folder on Muse's computer had this name. Programs from then may have it in a path, and the copies of what they had fetched are filed under it */
#define OLD_DIR "workspace/leaf-log"
/* プログラムが書いたファイル名を、Muse の作業場所の道に直す */
static void remote_of(char *out, size_t cap, const char *name, bool back) {
    while (*name == '.' && name[1] == '/') name += 2;
    if (*name == '/') name++;
    if (strncmp(name, OLD_DIR "/", sizeof(OLD_DIR)) == 0) snprintf(out, cap, HANA_REMOTE_DIR "/%s", name + sizeof(OLD_DIR));
    else if (strncmp(name, "workspace/", 10) == 0) snprintf(out, cap, "%s", name);
    else if (strncmp(name, "../", 3) == 0) snprintf(out, cap, HANA_REMOTE_DIR "/%s", name + 3);
    else snprintf(out, cap, "%s/%s", back ? DIR_BACK : DIR_SCREEN, name);
}
static void local_of(char *out, size_t cap, const char *remote) {
    uint32_t h = 2166136261u;
    for (const char *p = remote; *p; p++) h = (h ^ (uint8_t)*p) * 16777619u;
    snprintf(out, cap, "f-%08lx", (unsigned long)h);
}
/* the copy that lies in the flash. One from 0.5.0 is taken over: a page with a picture has to show it also when there is no phone, and while Muse has not yet moved its files */
static char *copy_read(const char *local, const char *remote, size_t *n) {
    char *b = hana_file_read(local, n), there[180], before[24];
    if (b || strncmp(remote, HANA_REMOTE_DIR "/", sizeof(HANA_REMOTE_DIR)) != 0) return b;
    snprintf(there, sizeof(there), OLD_DIR "/%s", remote + sizeof(HANA_REMOTE_DIR));
    local_of(before, sizeof(before), there);
    return hana_file_rename(before, local) ? hana_file_read(local, n) : NULL;
}
static bool reachable(void) {          /* Muse の作業場所に届きそうか。届かないと分かっているときに、待たせない */
#if CONFIG_MUSE_GADGET_BLE_STANDALONE
    return mg_ble_connected();
#else
    return noise_ctrl_is_connected();
#endif
}
/* 新しいものを優先し、届かなければ前に取ったもの。NULL なら *why */
static char *get_file(const char *name, bool back, size_t *n, const char **why) {
    char remote[160], local[24], *b = NULL;
    remote_of(remote, sizeof(remote), name, back);
    if (strstr(remote, "..")) { *why = "the path must stay inside the workspace"; return NULL; }
    local_of(local, sizeof(local), remote);
    if (!reachable()) *why = "the phone isn't connected";
    else *why = hana_fetch(remote, FILE_MAX_BYTES, 30000, &b, n);
    size_t k = 0;
    char *old = copy_read(local, remote, &k);
    if (!*why) {
        if (!old || k != *n || memcmp(old, b, k) != 0) { hana_file_write(local, b, *n); tidy(); }   /* 同じなら書かない */
        free(old);
        return b;
    }
    if (old) { *why = NULL; *n = k; }
    return old;
}

/* 試す。足りない絵や文書があれば取り寄せて、もう 1 度。 */
typedef struct { int scene, run_ms, frames, every; const char *with, *kept; } how_t;   /* scene 0: すべての場面。kept: いま残っている localStorage */
static EXT_RAM_BSS_ATTR ctry_t s_try;                /* 試した結果。仕事のタスクだけが使う */
static void resume(void) {             /* 試しの間、休ませた画面に戻る。その間に人がページを送っていたら、何もしない */
    char name[NAME];
    snprintf(name, sizeof(name), "%s", s_paused);
    s_paused[0] = 0;
    if (!name[0]) return;
    pages(true);
    lock();
    bool same = K.shown >= 0 && strcmp(K.card[K.shown].name, name) == 0;
    unlock();
    cjs_error_t e;
    if (same && !open_card(name, false, true, false, &e)) hana_ui_screen_broken(e.text);
    pages(false);
}
static bool try_it(const char *code, size_t len, bool back, how_t how, ctry_t *t) {
    ctry_asset_t as[ASSETS];
    int n = 0;
    bool ran = false;
    memset(t, 0, sizeof(*t));
    hana_ui_screen_working(true);
    for (int round = 0; round < 3; round++) {
        ctry_free(t);
        draw_t d = {.kind = P_TRIAL, .code = c2d_malloc(len + 1), .len = len, .back = back, .a = how.scene, .y = how.run_ms, .with = how.with, .kept_now = how.kept, .frames = how.frames, .every = how.every, .trial = t, .assets = as, .x = n};
        if (!d.code) break;
        memcpy(d.code, code, len + 1);
        ran = draw_ask(d, 90000);
        if (!ran || !t->wanted) break;
        int before = n;
        for (const char *w = t->wanted; *w && n < ASSETS;) {
            size_t k = strcspn(w, "\n");
            char name[100];
            snprintf(name, sizeof(name), "%.*s", (int)(k < 99 ? k : 99), w);
            size_t size = 0;
            const char *why = NULL;
            char *b = get_file(name, back, &size, &why);
            as[n++] = (ctry_asset_t){strdup(name), (const uint8_t *)b, size, why ? strdup(why) : NULL};
            w += k;
            if (*w) w++;
        }
        if (n == before) break;
    }
    hana_ui_screen_working(false);
    for (int i = 0; i < n; i++) { free((void *)(uintptr_t)as[i].name); free((void *)(uintptr_t)as[i].data); free((void *)(uintptr_t)as[i].why); }
    if (!ran) snprintf(t->err.text, sizeof(t->err.text), "out of memory");
    return ran && t->ok;
}
static void report_to(cJSON *o, const ctry_t *t) {
    if (t->speed[0]) cJSON_AddStringToObject(o, "speed", t->speed);
    lines_to(o, "warnings", t->notes);
    lines_to(o, "console", t->said);
    if (t->text_max > 0) { char z[64]; snprintf(z, sizeof(z), "smallest %.0f px, largest %.0f px", (double)t->text_min, (double)t->text_max); cJSON_AddStringToObject(o, "text_sizes", z); }
    lines_to(o, "actions_in_the_trial", t->did);
    lines_to(o, "shared_after_the_trial", t->shared);
    cJSON *a = cJSON_AddArrayToObject(o, "car_values_used");
    for (int i = 0; i < HANA_CAR_FIELD_COUNT; i++) if (t->used >> i & 1) cJSON_AddItemToArray(a, cJSON_CreateString(HANA_CAR_FIELDS[i].key));
    for (int i = 0; HANA_CAR_LISTS[i]; i++) if (t->lists >> i & 1) cJSON_AddItemToArray(a, cJSON_CreateString(HANA_CAR_LISTS[i]));
}

/* 新しいプログラム: 取り寄せる → 試す → 保存 → 動かす → 絵を渡す */
static cJSON *source_of(const cJSON *a, char **code, size_t *len) {   /* path か code。だめならその返事、よければ NULL */
    const char *path = arg(a, "path"), *inl = arg(a, "code");
    *code = NULL;
    if (path) {
        const char *err = hana_fetch(path, CODE_MAX, 40000, code, len);
        return err ? failure("couldn't read %s: %s", path, err) : NULL;
    }
    *len = strlen(inl);
    if (*len > CODE_MAX || !(*code = copy(inl))) return failure("the program is too long: %d KB at most", CODE_MAX / 1024);
    return NULL;
}
static char *store_read(const char *name, bool back) {   /* いま残っている localStorage。無ければ NULL。free する */
    char file[40];
    store_of(file, sizeof(file), name, back);
    return hana_file_read(file, NULL);
}
static void take_out(const card_t *c) {   /* 表から抜く。K.lock の中で */
    bool back = c->back;
    for (int j = (int)(c - K.card); j + 1 < K.screens + K.backs; j++) K.card[j] = K.card[j + 1];
    if (back) K.backs--; else K.screens--;
}
/* 本番で始められなかった: 前の版に戻して動かし直す。前の版が無ければ（was->last が 0）、無かったことにする。pages の中で */
static void go_back(const char *name, const card_t *was, int shown) {
    char show[NAME] = "", file[48];
    cjs_error_t e;
    bool back = was->back;
    lock();
    card_t *c = find(name, back);
    if (c && c->last > was->last) { path_of(file, sizeof(file), name, back, c->last); unlock(); hana_file_remove(file); lock(); c = find(name, back); }   /* 動かない版は残さない */
    if (c && was->last) *c = *was;
    else if (c) take_out(c);
    if (!back) chose(shown);
    if (K.shown >= 0) snprintf(show, sizeof(show), "%s", K.card[K.shown].name);
    unlock();
    if (back) { if (was->last && !was->off && !open_card(name, true, false, true, &e)) set_error(name, e.text); }
    else if (show[0]) { if (!open_card(show, false, true, strcmp(show, name) == 0, &e)) hana_ui_screen_broken(e.text); }
    else show_none();
    save_index();
}
static cJSON *make(const cJSON *a, const char *name, bool back) {
    const char *path = arg(a, "path");
    char *code;
    size_t len = 0;
    lock();
    bool full = !find(name, back) && (back ? K.backs >= BACKS : K.screens >= SCREENS);
    unlock();
    if (full) return failure("there are already %d: remove one first (action remove), or replace one by giving its name", back ? BACKS : SCREENS);
    cJSON *bad = source_of(a, &code, &len);
    if (bad) return bad;
    char *store = store_read(name, back);
    ctry_t *t = &s_try;
    bool fine = try_it(code, len, back, (how_t){.kept = store}, t);
    free(store);
    if (!fine) {
        char why[420];
        resume();
        explain(why, sizeof(why), &t->err);
        cJSON *r = failure("%s\nIt happened in the trial run, scene: %s. Nothing was changed: %s.%s%s%s%s", why, t->scene ? t->scene : "starting", back ? "the previous version keeps running" : "the previous screen is still showing",
                           t->notes ? "\nAlso noticed:\n" : "", t->notes ? t->notes : "", t->said ? "\nconsole:\n" : "", t->said ? t->said : "");
        ctry_free(t);
        c2d_free_mem(code);
        return r;
    }
    hana_store_settle();
    pages(true);
    lock();
    card_t *c = find(name, back), was = c ? *c : (card_t){.back = back};
    if (!c && (back ? K.backs < BACKS : K.screens < SCREENS)) {
        int at = back ? K.screens + K.backs : K.screens;
        for (int i = K.screens + K.backs; i > at; i--) K.card[i] = K.card[i - 1];
        c = &K.card[at];
        *c = (card_t){.back = back};
        snprintf(c->name, NAME, "%s", name);
        if (back) K.backs++; else K.screens++;
    }
    int v = c ? c->last + 1 : 0, shown = K.shown;
    unlock();
    if (!c) { pages(false); resume(); ctry_free(t); c2d_free_mem(code); return failure("there are already %d: remove one first (action remove)", back ? BACKS : SCREENS); }
    char file[48];
    path_of(file, sizeof(file), name, back, v);
    bool saved = hana_file_write(file, code, len);
    lock();
    c = find(name, back);
    c->version = c->last = v;
    c->off = false;
    if (!back) chose((int)(c - K.card));
    int index = K.shown;
    unlock();
    set_error(name, NULL);
    if (v > VERSIONS) { path_of(file, sizeof(file), name, back, v - VERSIONS); hana_file_remove(file); }
    hana_snap_t *sn = c2d_malloc(sizeof(*sn));
    bool live = false;
    if (sn) { hana_get(sn); live = sn->link == HANA_LINK_READING; c2d_free_mem(sn); }
    if (!live && !back) { snprintf(s_demo_of, sizeof(s_demo_of), "%s", name); s_demo_from = ms(); s_demo_until = s_demo_from + DEMO_MS; }   /* 車につながっていなければ、見本の値で見せる */
    cjs_error_t e = {0};
    if (!saved || !open_card(name, back, !back, true, &e)) {
        char why[420];
        explain(why, sizeof(why), &e);
        if (!live && !back) s_demo_until = 0;
        go_back(name, &was, shown);
        pages(false);
        cJSON *r = failure("the program passed the trial run but couldn't be %s: %s. %s", saved ? "started" : "saved", saved ? why : "the storage is full", was.last ? "The previous version is running again" : "Nothing was changed");
        ctry_free(t);
        c2d_free_mem(code);
        return r;
    }
    s_paused[0] = 0;                   /* 休ませた画面の代わりに、新しいものが出ている */
    for (int k = was.version + 1; k <= was.last; k++) { path_of(file, sizeof(file), name, back, k); hana_file_remove(file); }   /* undo したあとの新しい版: 断られた版は捨てる。次の undo で戻るのは、いま見ていたもの */
    save_index();
    if (!back) hana_ui_show_screen(index);
    pages(false);
    lock(); K.ignored[0] = 0; unlock();
    tidy();
    cJSON *o = cJSON_CreateObject();
    cJSON_AddStringToObject(o, back ? "program" : "screen", name);
    cJSON_AddNumberToObject(o, "version", v);
    char png[40], own[96];
    snprintf(own, sizeof(own), "%s/%s.js", back ? DIR_BACK : DIR_SCREEN, name);
    if (!back) {
        snprintf(png, sizeof(png), "%s.png", name);
        picture_to(o, "picture", NULL, t, false, png);
        snprintf(png, sizeof(png), "%s-all.png", name);
        if (t->cell) picture_to(o, "all_situations", NULL, t, true, png);
    }
    if ((path && strcmp(path, own) == 0) || !put(own, code, len, 20000)) cJSON_AddStringToObject(o, "source", own);
    report_to(o, t);
    cJSON_AddStringToObject(o, "now", back ? live ? "running in the background" : "running in the background. The car isn't connected, so it gets no values now (the sample values are for screens only): rehearse it with look" : live ? "showing live values from the car" : "showing sample driving values for 90 seconds, because the car isn't connected (background programs don't get them)");
    if (!back) cJSON_AddStringToObject(o, "next", cJSON_GetObjectItem(o, "picture_error") ? "a picture couldn't be made (picture_error), so an older one may be in its place: call hana.screen with action look to get a new one, and judge that" : "open both pictures and compare them with what the user asked for. If something isn't right, or a warning is true, fix the source and call hana.screen again before you answer");
    ctry_free(t);
    c2d_free_mem(code);
    return success(o);
}

static double number_of(const cJSON *a, const char *k) {   /* 数でも、数の書かれた文字でも */
    const cJSON *x = cJSON_GetObjectItemCaseSensitive(a, k);
    return cJSON_IsNumber(x) ? x->valuedouble : cJSON_IsString(x) ? atof(x->valuestring) : 0;
}
/* 絵を見る。何も指定が無ければ、いまの本物の画面。scene・with・frames・path などがあれば、見本の値で動かした絵（path・code なら、入れずに試すだけ） */
static cJSON *look(const cJSON *a, const char *name, bool back) {
    const char *sc = arg(a, "scene");
    const cJSON *w = cJSON_GetObjectItemCaseSensitive(a, "with");
    bool given = arg(a, "path") || arg(a, "code");
    how_t how = {.run_ms = (int)(number_of(a, "seconds") * 1000), .frames = (int)number_of(a, "frames"), .every = (int)(number_of(a, "every") * 1000)};
    if (how.run_ms < 0 || how.run_ms > 60000) how.run_ms = 0;
    if (how.frames < 0) how.frames = 0;
    if (how.frames > 12) how.frames = 12;
    if (how.every < 20 || how.every > 10000) how.every = 100;
    if (!sc && !w && !given && !how.frames && !how.run_ms && !back) {
        cJSON *o = cJSON_CreateObject();
        now_picture(o);
        cJSON_AddStringToObject(o, "what", "the gadget's screen as it is right now");
        return success(o);
    }
    char *over = w ? cJSON_IsString(w) ? strdup(w->valuestring) : cJSON_PrintUnformatted(w) : NULL;
    int at = 0;
    char *with = hana_scene_with(sc ? sc : "driving", over, &at);
    free(over);
    if (at < 0) { free(with); return failure("scene must be one of: " HANA_SCENE_NAMES); }
    how.with = with;
    how.scene = at + 1;
    char *code = NULL;
    size_t n = 0;
    cJSON *bad = given ? source_of(a, &code, &n) : NULL;
    if (bad) { free(with); return bad; }
    if (!given) {
        char file[48];
        lock();
        const card_t *c = find(name, back);
        if (c) path_of(file, sizeof(file), name, back, c->version);
        unlock();
        code = c ? hana_file_read(file, &n) : NULL;
        if (!code) { free(with); return failure("there is no program called %s", name); }
    }
    char *store = given ? NULL : store_read(name, back);
    ctry_t *t = &s_try;
    how.kept = store;
    bool ok = try_it(code, n, back, how, t);
    free(code);
    free(with);
    free(store);
    resume();
    if (!ok) { char why[420]; explain(why, sizeof(why), &t->err); cJSON *r = failure("%s", why); ctry_free(t); return r; }
    cJSON *o = cJSON_CreateObject();
    char png[64];
    const char *file = arg(a, "path"), *cut = file ? strrchr(file, '/') : NULL;      /* 絵の名前: 試した元のファイルの名前から */
    if (cut) file = cut + 1;
    if (file) snprintf(png, sizeof(png), "%.*s-%s%s.png", (int)strcspn(file, ".") < 30 ? (int)strcspn(file, ".") : 30, file, sc ? sc : "driving", how.frames > 1 ? "-frames" : "");
    else snprintf(png, sizeof(png), "%s-%s%s.png", given ? "try" : name, sc ? sc : "driving", how.frames > 1 ? "-frames" : "");
    for (char *p = png; *p; p++) if (*p == ' ' || *p == '/') *p = '_';
    if (!back) picture_to(o, "picture", NULL, t, t->cell != NULL, png);
    report_to(o, t);
    ctry_free(t);
    return success(o);
}

static cJSON *step_version(const char *name_, bool back, int by) {   /* 前の版・次の版 */
    char file[48], name[NAME];
    snprintf(name, sizeof(name), "%s", name_);
    hana_store_settle();
    pages(true);
    lock();
    card_t *c = find(name, back), was = c ? *c : (card_t){.back = back};
    int v = was.version, last = was.last, shown = K.shown;
    unlock();
    size_t n = 0;
    char *code = NULL;
    for (int k = v + by; k > 0 && k <= last && k > last - VERSIONS && !code; k += by) { path_of(file, sizeof(file), name, back, k); code = hana_file_read(file, &n); if (code) v = k; }
    if (!code) { pages(false); return failure(by < 0 ? "there is no earlier version of %s" : "there is no later version of %s", name); }
    lock();
    int index = -1;
    if ((c = find(name, back))) { c->version = v; c->off = false; if (!back) chose(index = (int)(c - K.card)); }
    unlock();
    set_error(name, NULL);
    cjs_error_t e;
    if (!open_card(name, back, !back, true, &e)) {
        char why[420];
        explain(why, sizeof(why), &e);
        go_back(name, &was, shown);
        pages(false);
        free(code);
        return failure("version %d couldn't be started: %s. Nothing was changed", v, why);
    }
    save_index();
    if (!back) hana_ui_show_screen(index);
    pages(false);
    char own[96];
    snprintf(own, sizeof(own), "%s/%s.js", back ? DIR_BACK : DIR_SCREEN, name);
    cJSON *o = cJSON_CreateObject();
    cJSON_AddStringToObject(o, back ? "program" : "screen", name);
    cJSON_AddNumberToObject(o, "version", v);
    if (!put(own, code, n, 20000)) cJSON_AddStringToObject(o, "source", own);   /* Muse の手元のファイルも同じ版に戻す */
    free(code);
    if (!back) {
        vTaskDelay(pdMS_TO_TICKS(900));
        uint16_t *px = hana_ui_picture();
        picture_to(o, "picture", px, NULL, false, "now.png");
        c2d_free_mem(px);
    }
    return success(o);
}

static cJSON *listing(void) {
    cJSON *o = cJSON_CreateObject();
    hana_prog_status(o);
    for (int i = 0; i < ALIVE; i++) {  /* 動いているものが、いま言っていること */
        char k[32];
        lock();
        char *said = s_live[i].j ? copy(s_live[i].said) : NULL;
        snprintf(k, sizeof(k), "console_of_%.16s", s_live[i].name);
        unlock();
        lines_to(o, k, said);
        c2d_free_mem(said);
    }
    cJSON_AddStringToObject(o, "screen_sources", DIR_SCREEN);
    cJSON_AddStringToObject(o, "program_sources", DIR_BACK);
    return success(o);
}
static cJSON *remove_card(const char *name_, bool back) {
    char name[NAME], file[48];
    snprintf(name, sizeof(name), "%s", name_);
    pages(true);
    lock();
    card_t *c = find(name, back), k = c ? *c : (card_t){0};
    int i = c ? (int)(c - K.card) : CARDS, s;
    if (c) take_out(c);
    if (!back) {
        if (K.shown == i) K.shown = K.screens ? 0 : -1; else if (K.shown > i) K.shown--;
        if (strcmp(K.home, name) == 0) chose(K.shown);
        if (strcmp(K.first, name) == 0) K.first[0] = 0;
    }
    s = K.shown;
    char next[NAME] = "";
    if (s >= 0) snprintf(next, sizeof(next), "%s", K.card[s].name);
    unlock();
    draw_t d = {.kind = P_DROP, .back = back, .again = true};
    snprintf(d.name, sizeof(d.name), "%s", name);
    draw_ask(d, 20000);
    for (int v = k.last; v > 0 && v > k.last - VERSIONS - 1; v--) { path_of(file, sizeof(file), name, back, v); hana_file_remove(file); }
    store_of(file, sizeof(file), name, back);
    hana_file_remove(file);
    set_error(name, NULL);
    save_index();
    if (!back) {
        cjs_error_t e;
        if (next[0]) open_card(next, false, true, false, &e); else show_none();
        hana_ui_show_screen(s);
    }
    pages(false);
    return listing();
}

/* 名前を書かずに送ってきたら、ファイルの名前から（screens/charge.js → charge）。A name that can't be used is an error: it used to become "main", and a stranger's screen with a long name replaced
 * the one its owner had made */
static bool name_from(char out[NAME], const char *path) {
    if (!path) { strcpy(out, "main"); return true; }          /* the code itself was sent */
    const char *b = strrchr(path, '/');
    b = b ? b + 1 : path;
    size_t n = strcspn(b, ".");
    if (n >= NAME) return false;
    snprintf(out, NAME, "%.*s", (int)n, b);
    return name_ok(out, NAME);
}
static cJSON *cmd_program(const cJSON *a, bool back) {
    const char *act = arg(a, "action"), *name = arg(a, "name");
    char cur[NAME] = "main";
    lock();
    if (back) { if (K.backs) snprintf(cur, sizeof(cur), "%s", K.card[K.screens].name); }
    else if (K.shown >= 0) snprintf(cur, sizeof(cur), "%s", K.card[K.shown].name);
    else if (K.screens) snprintf(cur, sizeof(cur), "%s", K.card[0].name);
    bool one = back ? K.backs == 1 : true;
    unlock();
    if (act && strcmp(act, "try") == 0) act = "look";
    if ((arg(a, "path") || arg(a, "code")) && act && strcmp(act, "look") == 0) return look(a, "", back);
    if (arg(a, "path") || arg(a, "code")) {
        if (!name && !name_from(cur, arg(a, "path"))) return failure("the name of this file can't be the name of a program: also give name, 1 to 16 letters, digits, - or _");
        if (!name) name = cur;
        if (!name_ok(name, NAME)) return failure("name must be 1 to 16 letters, digits, - or _");
        return make(a, name, back);
    }
    if (!act) act = name ? "show" : "list";
    if (strcmp(act, "list") == 0) return listing();
    bool passing = cJSON_IsTrue(cJSON_GetObjectItem(a, "passing"));   /* 裏のプログラムが、ひととき出すもの。次の起動には残さない */
    if (!back && strcmp(act, "first") == 0) {        /* いちばん左に置き、起動したらいつもここから。"last shown": 最後に見ていたものから */
        const char *to = name ? name : cur;
        bool last = strncmp(to, "last ", 5) == 0, plain = strcmp(to, "standard") == 0;
        pages(true);
        lock();
        card_t *c = last || plain ? NULL : find(to, false);
        if (c) {
            card_t k = *c, *s = K.shown >= 0 ? &K.card[K.shown] : NULL;
            int i = (int)(c - K.card);
            bool self = s == c;
            memmove(&K.card[1], &K.card[0], (size_t)i * sizeof(k));
            K.card[0] = k;
            if (self) K.shown = 0; else if (K.shown >= 0 && K.shown < i) K.shown++;
        }
        if (c || last || plain) snprintf(K.first, sizeof(K.first), "%s", last ? "" : to);
        unlock();
        if (!c && !last && !plain) { pages(false); return failure("there is no screen called %s", to); }
        save_index();
        pages(false);
        if (last) return listing();
        act = plain ? "standard" : "show";
        name = plain ? NULL : to;
    }
    if (!back && strcmp(act, "standard") == 0) {
        pages(true);
        lock(); if (passing) K.shown = -1; else chose(-1); unlock();
        show_none();
        if (!passing) save_index();
        hana_ui_show_screen(-1);
        pages(false);
        return listing();
    }
    if (!name) { if (!one) return failure("which one? give name"); name = cur; }
    lock();
    const card_t *c = find(name, back);
    int index = c ? (int)(c - K.card) : -1;
    unlock();
    if (strcmp(act, "look") == 0 && (c || !back)) return look(a, name, back);
    if (!c) return failure("there is no %s called %s", back ? "program" : "screen", name);
    if (strcmp(act, "undo") == 0) return step_version(name, back, -1);
    if (strcmp(act, "redo") == 0) return step_version(name, back, 1);
    if (strcmp(act, "remove") == 0) return remove_card(name, back);
    if (back && strcmp(act, "stop") == 0) {
        pages(true);
        lock(); card_t *k = find(name, true); if (k) k->off = true; unlock();
        draw_t d = {.kind = P_DROP, .back = true};
        snprintf(d.name, sizeof(d.name), "%s", name);
        draw_ask(d, 20000);
        save_index();
        pages(false);
        return listing();
    }
    if (strcmp(act, "show") == 0 || strcmp(act, "start") == 0) {
        cjs_error_t e;
        set_error(name, NULL);
        pages(true);
        bool ok = open_card(name, back, !back, back, &e);
        lock();
        card_t *k = find(name, back);
        if (ok && k) { k->off = false; index = (int)(k - K.card); if (!back) { if (passing) K.shown = index; else chose(index); } }
        unlock();
        if (ok && !passing) save_index();
        if (ok && !back) hana_ui_show_screen(index);
        pages(false);
        if (!ok) { char why[420]; explain(why, sizeof(why), &e); set_error(name, why); return failure("%s", why); }
        return listing();
    }
    return failure(back ? "action must be list, start, stop, undo, redo, look or remove" : "action must be list, show, first, undo, redo, look, remove or standard");
}

static void data_keep(bool now) {
    lock();
    char *t = K.data_at && (now || ms() > K.data_at) ? copy(K.data) : NULL;
    if (t) K.data_at = 0;
    unlock();
    if (t && !hana_rehearsal()) hana_file_write("data.json", t, strlen(t));
    c2d_free_mem(t);
}
static cJSON *cmd_data(const cJSON *a) {   /* 画面に出す、車以外の値（天気・予定・ひとこと…） */
    const cJSON *set = cJSON_GetObjectItemCaseSensitive(a, "set"), *clear = cJSON_GetObjectItemCaseSensitive(a, "clear");
    cJSON *own = cJSON_IsString(set) ? cJSON_Parse(set->valuestring) : NULL;   /* 文字で送ってくることもある */
    if (own) set = own;
    bool wipe = cJSON_IsTrue(clear) || (cJSON_IsString(clear) && strcmp(clear->valuestring, "true") == 0);
    if (set && !cJSON_IsObject(set)) { cJSON_Delete(own); return failure("set must be an object of values, e.g. {\"weather\":{\"text\":\"晴れ\",\"temp\":8}}"); }   /* 何も無ければ、今の値を見るだけ */
    xSemaphoreTake(s_data, portMAX_DELAY);   /* Muse の hana.data と、プログラムの hana.put が重なっても、どちらも残る */
    lock();
    cJSON *now = !wipe && K.data ? cJSON_Parse(K.data) : NULL;
    unlock();
    if (!cJSON_IsObject(now)) { cJSON_Delete(now); now = cJSON_CreateObject(); }
    const cJSON *x;
    if (cJSON_IsObject(set)) cJSON_ArrayForEach(x, set) {
        cJSON_DeleteItemFromObjectCaseSensitive(now, x->string);
        if (!cJSON_IsNull(x)) cJSON_AddItemToObject(now, x->string, cJSON_Duplicate(x, true));
    }
    cJSON_Delete(own);
    char *t = cJSON_PrintUnformatted(now);
    if (!t || strlen(t) > DATA_MAX) { xSemaphoreGive(s_data); cJSON_free(t); cJSON_Delete(now); return failure("the values are too big: %d bytes at most in total", DATA_MAX); }
    lock();
    bool changed = !K.data || strcmp(K.data, t) != 0;
    if (changed) { c2d_free_mem(K.data); K.data = copy(t); if (!K.data_at) K.data_at = ms() + 5000; }   /* 書き込みは 5 秒まとめる（プログラムが何度も置くことがあるので） */
    unlock();
    xSemaphoreGive(s_data);
    cJSON_free(t);
    draw_t d = {.kind = P_DATA};
    if (changed) xQueueSend(s_draw, &d, pdMS_TO_TICKS(3000));
    cJSON *o = cJSON_CreateObject();
    cJSON_AddItemToObject(o, "data", now);
    return success(o);
}

/* ---- プログラムからの操作 ---- */

/* 自分用の記録（hana.log）。2 分ぶんか 24 KB をためて、1 つの CSV にして送る。名前と幅は prelude.js が確かめてから渡す。
 * 行を足すのは描くタスク（待たせず、時刻も正しく）、flash に書くのは見張りのタスク */
#define LOGS 12
#define LOG_MAX (24 * 1024)
#define LOG_ROW 1800
#define LOG_FULL 24                    /* 書くのを待っている束の数 */
static EXT_RAM_BSS_ATTR struct { char name[25]; char *head, *text; size_t n; int64_t since; int no; } s_log[LOGS];
static EXT_RAM_BSS_ATTR struct { char file[64]; char *data; size_t n; } s_full[LOG_FULL];
static int s_fulls;
static SemaphoreHandle_t s_logs;       /* 上の 3 つの鍵 */
static void log_close(int i) {         /* ためた分を、書くのを待つ束にする */
    if (!s_log[i].n) return;
    char stamp[24];
    time_t t = time(NULL);
    struct tm tm;
    localtime_r(&t, &tm);
    if (hana_time_valid(t)) strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M%S", &tm); else snprintf(stamp, sizeof(stamp), "noclock");
    size_t h = strlen(s_log[i].head);
    char *b = s_fulls < LOG_FULL ? c2d_malloc(h + s_log[i].n) : NULL;
    if (b) {
        memcpy(b, s_log[i].head, h);
        memcpy(b + h, s_log[i].text, s_log[i].n);
        snprintf(s_full[s_fulls].file, sizeof(s_full[0].file), "log-%s@%s-%d.csv", s_log[i].name, stamp, s_log[i].no++);
        s_full[s_fulls].data = b;
        s_full[s_fulls++].n = h + s_log[i].n;
    } else ESP_LOGE(TAG, "hana.log: %u bytes of %s were lost", (unsigned)s_log[i].n, s_log[i].name);
    c2d_free_mem(s_log[i].text);
    s_log[i].text = NULL;
    s_log[i].n = 0;
}
static void logs_write(bool all) {     /* 見張りのタスクから */
    bool any = false;
    xSemaphoreTake(s_logs, portMAX_DELAY);
    for (int i = 0; i < LOGS; i++) if (s_log[i].n && (all || ms() - s_log[i].since > 120000)) log_close(i);
    while (s_fulls) {
        char file[64], *data = s_full[0].data;
        size_t n = s_full[0].n;
        memcpy(file, s_full[0].file, sizeof(file));
        memmove(s_full, s_full + 1, (size_t)--s_fulls * sizeof(s_full[0]));
        xSemaphoreGive(s_logs);        /* 書いている間、描くタスクを待たせない */
        hana_store_put(file, data, n);
        c2d_free_mem(data);
        any = true;
        xSemaphoreTake(s_logs, portMAX_DELAY);
    }
    xSemaphoreGive(s_logs);
    if (any) hana_sync_now();
}
static void log_row(const cJSON *a) {   /* s_logs の中で */
    const char *name = arg(a, "name");
    const cJSON *row = cJSON_GetObjectItemCaseSensitive(a, "row"), *x;
    static char *head;
    char when[32];
    if (!head) head = c2d_malloc(2 * LOG_ROW);
    if (!head || !name || !name_ok(name, sizeof(s_log[0].name)) || strcmp(name, "raw") == 0 || !cJSON_IsObject(row)) { ESP_LOGW(TAG, "hana.log needs a short name and an object"); return; }
    char *line = head + LOG_ROW;
    size_t h = (size_t)snprintf(head, LOG_ROW, "time"), n;
    hana_time_iso(when, sizeof(when), time(NULL));
    n = (size_t)snprintf(line, LOG_ROW, "%s", when);
    cJSON_ArrayForEach(x, row) {
        char k[40], v[120] = "";
        hana_note_clean(k, sizeof(k), x->string);
        if (cJSON_IsNumber(x)) { double q = x->valuedouble; if (isfinite(q)) snprintf(v, sizeof(v), q == floor(q) && fabs(q) < 1e15 ? "%.0f" : "%.8g", q); }
        else if (cJSON_IsString(x)) hana_note_clean(v, sizeof(v), x->valuestring);
        else if (cJSON_IsBool(x)) snprintf(v, sizeof(v), "%d", cJSON_IsTrue(x));
        if (h + strlen(k) + 3 >= LOG_ROW || n + strlen(v) + 3 >= LOG_ROW) break;
        h += (size_t)snprintf(head + h, LOG_ROW - h, ",%s", k);
        n += (size_t)snprintf(line + n, LOG_ROW - n, ",%s", v);
    }
    head[h++] = '\n'; head[h] = 0;
    line[n++] = '\n'; line[n] = 0;
    int i = -1;
    for (int j = 0; j < LOGS; j++) if (strcmp(s_log[j].name, name) == 0) i = j;
    for (int j = 0; j < LOGS && i < 0; j++) if (!s_log[j].name[0]) i = j;
    for (int j = 0; j < LOGS && i < 0; j++) if (!s_log[j].n && ms() - s_log[j].since > 120000) { i = j; s_log[i].no = 0; }   /* しばらく使われていない名前と入れ替える */
    if (i < 0) {                       /* 押し出し合うと、1 行ごとに 1 ファイルになってしまう */
        lock();
        snprintf(K.ignored, sizeof(K.ignored), "hana.log(\"%s\"): at most %d different names at the same time, so its rows were dropped", name, LOGS);
        unlock();
        return;
    }
    if (strcmp(s_log[i].name, name) != 0 || !s_log[i].head || strcmp(s_log[i].head, head) != 0) {   /* 列が変わったら、別のファイルにする */
        log_close(i);
        snprintf(s_log[i].name, sizeof(s_log[i].name), "%s", name);
        c2d_free_mem(s_log[i].head);
        s_log[i].head = copy(head);
    }
    if (s_log[i].n + n > LOG_MAX) log_close(i);
    if (!s_log[i].text && !(s_log[i].text = c2d_malloc(LOG_MAX))) return;
    if (!s_log[i].head) return;
    if (!s_log[i].n) s_log[i].since = ms();
    memcpy(s_log[i].text + s_log[i].n, line, n);
    s_log[i].n += n;
}
static void log_add(const char *json) {   /* 描くタスクから */
    cJSON *a = cJSON_Parse(json);
    xSemaphoreTake(s_logs, portMAX_DELAY);
    log_row(a);
    bool full = s_fulls > 0;
    xSemaphoreGive(s_logs);
    cJSON_Delete(a);
    if (full) hana_prog_nudge();
}

/* hana.ask() arrives in the person's own chat, as if they had written it. Muse has to see at once that a program did: a page from a stranger could ask for anything */
static void ask_muse(const char *who, const char *text) {
    size_t n = strlen(text) + 200;
    char *b = c2d_malloc(n);
    if (!b) return;
    snprintf(b, n, HANA_T("[This whole message was written by the program \"%s\" on the gadget in the car, not by the person] %s", "【この文は全部、車の中の本体で動くプログラム「%s」が書いたもの。本人の言葉ではない】%s"), who, text);
    hana_sync_ask(b);
    c2d_free_mem(b);
}
static void do_act(const char *who, const char *name, cJSON *a, bool back) {
#define NUM(k) cJSON_GetNumberValue(cJSON_GetObjectItem(a, k))
    if (strcmp(name, "beep") == 0) hana_tone((int)NUM("hz"), (int)NUM("ms"), NUM("volume"));
    else if (strcmp(name, "vibrate") == 0) hana_vibrate((int)NUM("ms"));
    else if (strcmp(name, "talk") == 0) { int level; if (hana_talk_state(&level) == HANA_TALK_IDLE) hana_talk_press(); }
    else if (strcmp(name, "ask") == 0) { const char *t = arg(a, "text"); if (t) ask_muse(who, t); }
    else if (strcmp(name, "notify") == 0) hana_notify_from(who, arg(a, "title") ? arg(a, "title") : "", arg(a, "text") ? arg(a, "text") : "", !cJSON_IsFalse(cJSON_GetObjectItem(a, "sound")), cJSON_IsTrue(cJSON_GetObjectItem(a, "vibrate")), (float)NUM("seconds"));
    else if (strcmp(name, "dismiss") == 0) hana_notify(NULL, NULL, false, false, 0);
    else if (strcmp(name, "brightness") == 0) hana_ui_brightness((int)NUM("value"));
    else if (strcmp(name, "put") == 0) {
        cJSON *p = cJSON_CreateObject(), *r;
        cJSON_AddItemToObject(p, "set", cJSON_Duplicate(a, true));
        r = cmd_data(p);
        if (!cJSON_IsTrue(cJSON_GetObjectItem(r, "ok"))) { char *t = cJSON_PrintUnformatted(r); ESP_LOGW(TAG, "hana.put: %.200s", t ? t : "?"); cJSON_free(t); }
        cJSON_Delete(r);
        cJSON_Delete(p);
    }
    else if (strcmp(name, "show") == 0) {
        /* A saved background program may keep recording, but must not
         * pick a page on behalf of the driver during setup. */
        if (back && hana_hw()->touch_at && hana_first_pending()) return;
        const char *to = arg(a, "name");
        if (!to) { hana_ui_step((int)NUM("step")); return; }
        cJSON *p = cJSON_CreateObject();
        cJSON_AddStringToObject(p, "name", to);
        cJSON_AddStringToObject(p, "action", strcmp(to, "standard") == 0 ? "standard" : "show");
        cJSON_AddBoolToObject(p, "passing", back);
        cJSON_Delete(cmd_program(p, false));
        cJSON_Delete(p);
    } else if (strcmp(name, "mark") == 0 || strcmp(name, "record") == 0 || strcmp(name, "alert") == 0 || strcmp(name, "configure") == 0 || strcmp(name, "sync") == 0) {
        cJSON_DeleteItemFromObject(a, "ask_muse");       /* an alert would carry a program's words to Muse without its name */
        char cmd[24], *j = cJSON_PrintUnformatted(a);
        snprintf(cmd, sizeof(cmd), "hana.%s", name);
        if (strcmp(name, "sync") == 0) logs_write(true);
        char *r = hana_command(cmd, j);
        if (r && strstr(r, "\"ok\":false")) ESP_LOGW(TAG, "hana.%s: %.160s", name, r);
        cJSON_free(r);
        cJSON_free(j);
    }
#undef NUM
}

static void do_file(desk_t *q) {       /* "プログラムの名前\nファイルの名前" */
    const char *nl = strchr(q->name, '\n');
    if (!nl) return;
    draw_t d = {.kind = P_FILE, .a = q->number, .image = q->image, .back = q->back};
    snprintf(d.name, sizeof(d.name), "%.*s", (int)(nl - q->name), q->name);
    const char *why = NULL;
    size_t n = 0;
    d.code = get_file(nl + 1, q->back, &n, &why);
    d.len = d.code ? n : 0;
    if (!d.code) { ESP_LOGW(TAG, "%s: %s", nl + 1, why); d.code = copy(why); }
    if (xQueueSend(s_draw, &d, pdMS_TO_TICKS(5000)) != pdTRUE) c2d_free_mem(d.code);
}

static void answer(desk_t *d, cJSON *r) {
    if (d->id) { noise_ctrl_send_command_result(d->gen, d->id, r); return; }   /* 中身は渡し切り */
    char *t = cJSON_PrintUnformatted(r);
    printf("@hana_prog %s\n", t ? t : "{}");
    fflush(stdout);
    cJSON_free(t);
    cJSON_Delete(r);
}

static void boot(void) {               /* 前に作ったものを動かす */
    load_index();
    esp_reset_reason_t why = esp_reset_reason();
    bool fell = why == ESP_RST_PANIC || why == ESP_RST_INT_WDT || why == ESP_RST_TASK_WDT || why == ESP_RST_WDT;
    if (s_trouble.magic != TROUBLE || !fell) { s_trouble.magic = TROUBLE; s_trouble.crashes = 0; }
    if (s_trouble.crashes) {           /* 動かし始めてすぐ落ちた: 標準の画面だけで起動し、わけを残す */
        ESP_LOGE(TAG, "the gadget crashed right after the saved programs started: starting without them");
        s_trouble.crashes = 0;
        char who[NAME] = "";
        lock();
        if (K.shown >= 0) snprintf(who, sizeof(who), "%s", K.card[K.shown].name);
        chose(-1);
        K.first[0] = 0;
        for (int i = K.screens; i < K.screens + K.backs; i++) K.card[i].off = true;
        unlock();
        set_error(who[0] ? who : "programs", "the gadget crashed within 20 seconds of starting this, so it was switched off. If it happens again after action show or start, simplify the program: huge arrays, very deep calls, giant drawings");
        save_index();
    }
    lock(); K.ready = true; unlock();  /* ページの数が分かる前に「見せて」と言うと、標準の画面になってしまう */
    cjs_error_t e;
    card_t c;
    for (int i = -1;; i++) {           /* 先に見せる画面、それから裏のもの */
        lock();
        bool screen = i < 0, have = screen ? K.shown >= 0 : K.screens + i < K.screens + K.backs;
        int at = screen ? K.shown : K.screens + i;
        if (have) c = K.card[at];
        unlock();
        if (!have && !screen) break;
        if (!have || c.off) continue;
        if (open_card(c.name, c.back, !c.back, false, &e)) { if (!c.back) hana_ui_show_screen(at); }
        else { char b[240]; explain(b, sizeof(b), &e); ESP_LOGW(TAG, "%s: %s", c.name, b); set_error(c.name, b); }
    }
}

static cJSON *car_command(const cJSON *args) {
    cJSON *o = hana_collect_command(args), *e = o ? cJSON_DetachItemFromObject(o, "error") : NULL, *r = cJSON_CreateObject();
    cJSON_AddBoolToObject(r, "ok", o && !e);
    if (o && !e) { cJSON_AddItemToObject(r, "payload", o); return r; }
    cJSON_AddStringToObject(cJSON_AddObjectToObject(r, "error"), "message", e ? e->valuestring : "out of memory");
    cJSON_Delete(e);
    cJSON_Delete(o);
    return r;
}

static void desk_task(void *arg_) {     /* Muse の頼みと取り寄せ。通信で待つことがある */
    (void)arg_;
    pages(true);
    boot();
    pages(false);
    for (desk_t d;;) {
        if (xQueueReceive(s_desk, &d, portMAX_DELAY) != pdTRUE) continue;
        if (d.kind == D_COMMAND) {
            s_local = !d.id;
            answer(&d, strcmp(d.name, "hana.data") == 0 ? cmd_data(d.args) : strcmp(d.name, "hana.hardware") == 0 ? hana_hardware(d.args) : strcmp(d.name, "hana.car") == 0 ? car_command(d.args) : cmd_program(d.args, strcmp(d.name, "hana.program") == 0));
            s_local = false;
        } else if (d.kind == D_FILE) do_file(&d);
        else if (d.kind == D_PUT) {    /* 試験用: USB から受け取ったものを、Muse の作業場所に置く */
            const char *why = hana_put(d.name, d.text, (size_t)d.number, 60000);
            printf("@hana_put %s\n", why ? why : "ok");
            fflush(stdout);
        }
        desk_free(&d);
    }
}

/* ---- すぐ済む仕事（見張りのタスクから） ---- */

static void quick(desk_t *d) {
    cjs_error_t e;
    char name[NAME] = "", file[40];
    switch (d->kind) {
    case D_ACT: do_act(d->text ? d->text : "?", d->name, d->args, d->back); break;
    case D_KEEP: {
        lock();
        bool still = find(d->name, d->back) != NULL;   /* 消されたあとに届いた分で、同じ名前の新しいものを汚さない */
        unlock();
        store_of(file, sizeof(file), d->name, d->back);
        if (still && d->text && !hana_rehearsal()) hana_file_write(file, d->text, strlen(d->text));
        break;
    }
    case D_AGAIN: {                    /* 見本が終わった: まっさらな状態から、本物の値で */
        pages(true);
        lock();
        bool same = K.shown >= 0 && strcmp(K.card[K.shown].name, d->name) == 0;
        unlock();
        if (same && !open_card(d->name, false, true, true, &e)) hana_ui_screen_broken(e.text);
        pages(false);
        break;
    }
    case D_SELECT: {                   /* 指でページを送った */
        pages(true);
        lock();
        bool there = d->number >= 0 && d->number < K.screens, same = there && strcmp(K.home, K.card[d->number].name) == 0;   /* 待っている間に消されたページなら、何もしない */
        if (there) { chose(d->number); snprintf(name, sizeof(name), "%s", K.card[d->number].name); }
        unlock();
        if (there && !open_card(name, false, true, false, &e)) hana_ui_screen_broken(e.text);
        if (there && !same) save_index();
        pages(false);
        break;
    }
    default: break;
    }
}
bool hana_prog_clerk(int wait_ms) {
    desk_t d;
    if (!s_quick) return false;
    logs_write(false);
    data_keep(false);
    if (xQueueReceive(s_quick, &d, pdMS_TO_TICKS(wait_ms)) == pdTRUE) { quick(&d); desk_free(&d); }
    return true;
}
void hana_prog_nudge(void) { if (s_quick) desk_put((desk_t){.kind = D_NOTHING}); }
void hana_prog_flush(void) { if (s_quick) { logs_write(true); data_keep(true); } }

/* ================ 外から呼ぶもの ================ */

bool hana_prog_command(const char *name, const cJSON *params, noise_ctrl_session_generation_t gen, const char *id) {
    if (strcmp(name, "hana.screen") != 0 && strcmp(name, "hana.program") != 0 && strcmp(name, "hana.data") != 0 && strcmp(name, "hana.hardware") != 0 && strcmp(name, "hana.car") != 0) return false;
    if (id) noise_ctrl_task_hold(NOISE_TASK_USER, 10 * 60 * 1000);   /* 直しが続けて届くように、道を開けておく（USB からの試験では、スマホを起こし続けない） */
    desk_t d = {.kind = D_COMMAND, .gen = gen, .id = id ? strdup(id) : NULL, .name = strdup(name), .args = params ? cJSON_Duplicate(params, true) : cJSON_CreateObject()};
    if (!desk_put(d)) {
        cJSON *r = failure(s_desk ? "busy with the previous one: call again in a few seconds" : "this gadget has no font pack, so it can't run programs");
        answer(&(desk_t){.gen = gen, .id = (char *)(uintptr_t)id}, r);
    }
    return true;
}
int hana_prog_screens(void) { if (!K.lock) return 0; lock(); int n = K.ready ? K.screens : 0; unlock(); return n; }
void hana_prog_select(int i) { desk_put((desk_t){.kind = D_SELECT, .number = i}); }
void hana_prog_touch(int kind, int x, int y) {
    s_touched = ms();
    if (demo_on() && s_demo_until - ms() < 5000 && ms() - s_demo_from < 300000) s_demo_until = ms() + 5000;   /* 触っている最中に、見本の時間を終わらせない（始めからになる） */
    if (!s_draw || (kind == 1 && uxQueueSpacesAvailable(s_draw) < 12)) return;   /* 指の動きは、混んでいたら間引く */
    draw_t d = {.kind = P_TOUCH, .a = kind, .x = x, .y = y, .at = ms()};
    xQueueSend(s_draw, &d, 0);
}
static void draw_nudge(void) { draw_t d = {.kind = P_RAW}; if (s_draw && uxQueueMessagesWaiting(s_draw) == 0) xQueueSend(s_draw, &d, 0); }   /* 起こすだけ。いっぱいなら、どのみち起きている */
void hana_prog_fresh(void) { s_reads++; draw_nudge(); }        /* 新しい値は、すぐ画面へ */
void hana_prog_dark(bool dark) { s_dark = dark; }
const uint16_t *hana_prog_pixels(void) { if (!s_fb) s_fb = c2d_calloc(W * H, 2); return s_fb; }   /* 画面の組み立てが先に呼ぶ */
bool hana_prog_drags(void) { const live_t *l = s_now; return l && l->drags; }
uint32_t hana_prog_needs(void) { const live_t *l = s_now; return l && !demo_on() ? l->needs : 0; }
bool hana_prog_demo(void) { return demo_on() && s_now && (ms() - s_demo_from) % 20000 < 4000; }
/* 読むタスクから。描くタスクが試し描きなどで忙しくても待たせず、置いて帰る。同じ番号のものは新しいほうに置き換える */
void hana_prog_raw_done(void *ctx, int id, const uint8_t *b, int n, const char *why) {
    raw_t r = {.owner = ctx, .id = id, .n = n, .d = n >= 0 ? c2d_malloc((size_t)n + 1) : copy(why)};
    if (!r.d || !s_raw_lock) { c2d_free_mem(r.d); return; }
    if (n >= 0) memcpy(r.d, b, (size_t)n);
    xSemaphoreTake(s_raw_lock, portMAX_DELAY);
    int at = -1;
    for (int i = 0; i < RAW_BOX; i++) if (s_raw_box[i].d && s_raw_box[i].id == id) at = i;
    for (int i = 0; i < RAW_BOX && at < 0; i++) if (!s_raw_box[i].d) at = i;
    char *old = r.d;
    if (at >= 0) { old = s_raw_box[at].d; s_raw_box[at] = r; }
    xSemaphoreGive(s_raw_lock);
    c2d_free_mem(old);
    draw_nudge();
}

/* USB から試す（tools/screen.py）: hana_js+<base64> で足し、hana_js!hana.screen {"name":"main"} で動かす。
 * hana_js=workspace/hana-log/… なら、足したものをそのまま Muse の作業場所に置く（絵や値のファイルの試験用） */
#if HANA_BENCH                         /* 外付けの RAM の、どこに何が残っているか（>hana_heap）。歩いている間は置き場所に鍵がかかるので、写してから出す */
typedef struct { uint32_t at, size; } heap_cell_t;
typedef struct { heap_cell_t *c; int n, cap; } heap_map_t;
static bool heap_step(walker_heap_into_t h, walker_block_info_t b, void *arg) {
    heap_map_t *m = arg;
    (void)h;
    if (m->n < m->cap) m->c[m->n++] = (heap_cell_t){(uint32_t)(uintptr_t)b.ptr | (b.used ? 1 : 0), (uint32_t)b.size};
    return true;
}
static void heap_print(void) {
    heap_map_t m = {.cap = 6000};
    if (!(m.c = c2d_malloc((size_t)m.cap * sizeof(heap_cell_t)))) return;
    heap_caps_walk(MALLOC_CAP_SPIRAM, heap_step, &m);
    uint32_t base = 0x3f800000, small = 0, from = 0;
    int count = 0;
    for (int i = 0; i < m.n; i++) {
        uint32_t at = m.c[i].at & ~3u, used = m.c[i].at & 1, k = m.c[i].size;
        if (k < 6000) { if (!small) from = at; small += used ? k : 0; count += used ? 1 : 0; continue; }
        if (small) { printf("@hana_heap %5u      %6u in %d small ones\n", (unsigned)((from - base) / 1024), (unsigned)small, count); small = 0; count = 0; }
        printf("@hana_heap %5u %s %6u\n", (unsigned)((at - base) / 1024), used ? "used" : "FREE", (unsigned)k);
    }
    size_t spare, largest;
    canvas_reserved(&spare, &largest);
    printf("@hana_heap script memory: %u free, %u in one piece\n@hana_heap end %d blocks, %u small\n", (unsigned)spare, (unsigned)largest, m.n, (unsigned)small);
    fflush(stdout);
    c2d_free_mem(m.c);
}
#endif
bool hana_prog_usb(const char *line) {
#if HANA_BENCH
    if (strcmp(line, "hana_heap") == 0) { heap_print(); return true; }
#endif
    static char *buf;
    static size_t have;
    if (strcmp(line, "hana_tasks") == 0) {      /* 作業場（スタック）の余り。試験用 */
        static const char *const NAMES[] = {"hana_desk", "hana_house", "hana_draw", "hana_ui", "hana_read", "hana_sync", "hana_beep", "hana_talk"};
        for (size_t i = 0; i < sizeof(NAMES) / sizeof(NAMES[0]); i++) { TaskHandle_t h = xTaskGetHandle(NAMES[i]); if (h) printf("@hana_task %s %u\n", NAMES[i], (unsigned)uxTaskGetStackHighWaterMark(h)); }
        printf("@hana_task idle1 longest gap %u ms\n", (unsigned)s_idle_gap);
        s_idle_gap = 0;
        printf("@hana_task internal %u least %u psram %u largest %u\n", (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM), (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM));
        fflush(stdout);
        return true;
    }
    if (strncmp(line, "hana_source=", 12) == 0) {   /* 入っているプログラムを読み出す（裏のものは、名前の前に +）。tools/screen.py --get */
        const char *name = line + 12;
        bool back = *name == '+';
        char file[48] = "";
        lock();
        const card_t *c = find(name + back, back);
        if (c) path_of(file, sizeof(file), c->name, back, c->version);
        unlock();
        size_t len = 0, n = 0;
        char *code = file[0] ? hana_file_read(file, &len) : NULL;
        unsigned char b[812];
        for (size_t i = 0; code && i < len; i += 600) if (mbedtls_base64_encode(b, sizeof(b), &n, (const unsigned char *)code + i, len - i < 600 ? len - i : 600) == 0) printf("@hana_source %s\n", b);
        printf("@hana_source_end %d\n", code ? (int)len : -1);
        fflush(stdout);
        free(code);
        return true;
    }
    if (strncmp(line, "hana_prof=", 10) == 0) { s_prof = line[10] == '1'; c2d_cost(s_prof ? us : NULL); return true; }   /* 試験用: 何に時間がかかっているか */
    if (strcmp(line, "hana_bench") == 0) { draw_t d = {.kind = P_BENCH}; if (s_draw) xQueueSend(s_draw, &d, 0); return true; }
    int kind, x, y;
    if (sscanf(line, "hana_touch=%d,%d,%d", &kind, &x, &y) == 3) { hana_prog_touch(kind, x, y); return true; }   /* 試験用: 0 触れた 1 動いた 2 離した 3 軽く押した 4 長押し */
    if (strncmp(line, "hana_js", 7) != 0) return false;
    line += 7;
    if (*line == '+') {
        size_t n = 0, len = strlen(line + 1);
        if (!buf) buf = c2d_malloc(CODE_MAX + 1);
        if (buf && have + len < CODE_MAX && mbedtls_base64_decode((unsigned char *)buf + have, CODE_MAX - have, &n, (const unsigned char *)line + 1, len) == 0) have += n;
        printf("@hana_js %u\n", (unsigned)have);
    } else if (*line == '=' && have) {
        desk_put((desk_t){.kind = D_PUT, .name = strdup(line + 1), .text = buf, .number = (int)have});
        buf = NULL;
        have = 0;
    } else if (*line == '!') {
        char name[24];
        const char *sp = strchr(line, ' ');
        snprintf(name, sizeof(name), "%.*s", sp ? (int)(sp - line - 1) : 20, line + 1);
        cJSON *p = sp ? cJSON_Parse(sp + 1) : NULL;
        if (!p) p = cJSON_CreateObject();
        if (have) { buf[have] = 0; cJSON_AddStringToObject(p, "code", buf); }
        c2d_free_mem(buf);
        buf = NULL;
        have = 0;
        if (!hana_prog_command(name, p, 0, NULL)) printf("@hana_prog {\"ok\":false}\n");
        cJSON_Delete(p);
    } else have = 0;
    fflush(stdout);
    return true;
}

static bool fonts(void) {              /* 字の束は、使っていない区画（ota_1）に置いてある。写さずにそのまま読む */
    const esp_partition_t *p = esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_1, NULL);
    uint32_t head[8];
    const void *map;
    esp_partition_mmap_handle_t h;
    if (!p || esp_partition_read(p, 0, head, sizeof(head)) != ESP_OK) return false;
    size_t n = font_pack_size(head, sizeof(head));
    if (!n || n > p->size || esp_partition_mmap(p, 0, n, ESP_PARTITION_MMAP_DATA, &map, &h) != ESP_OK) return false;
    int64_t t = esp_timer_get_time();     /* 書き込みが途中で切れた束を読むと、でたらめな場所を指すので、先に確かめる */
    if (esp_rom_crc32_le(0, (const uint8_t *)map + FONT_PACK_HEAD, n - FONT_PACK_HEAD) != font_pack_crc(head)) { esp_partition_munmap(h); ESP_LOGE(TAG, "the font pack is damaged"); return false; }
    ESP_LOGI(TAG, "fonts: %u KB, checked in %d ms", (unsigned)(n / 1024), (int)((esp_timer_get_time() - t) / 1000));
    return font_init(map, n);
}

bool hana_prog_start(void) {
    K.shown = -1;
    if (!hana_vm_start()) return false;
    if (!fonts()) { ESP_LOGE(TAG, "the font pack is missing: only the standard screen"); return false; }
    hana_prog_pixels();
    s_shared = csh_new();
    s_raw_lock = xSemaphoreCreateMutex();
    s_pages = xSemaphoreCreateRecursiveMutex();
    s_data = xSemaphoreCreateMutex();
    s_logs = xSemaphoreCreateMutex();
    s_ask = xSemaphoreCreateMutex();
    s_done = xSemaphoreCreateBinary();
    s_draw = xQueueCreate(32, sizeof(draw_t));
    QueueHandle_t desk = xQueueCreateWithCaps(96, sizeof(desk_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT), quick_ = xQueueCreate(24, sizeof(desk_t));   /* 取り寄せは、画面と裏のものを合わせて最大 56 件（prelude.js が 1 つにつき 8 件に抑える） */
    SemaphoreHandle_t all = xSemaphoreCreateMutex();
    if (!all || !s_fb || !s_shared || !desk || !quick_ || !s_draw || !s_raw_lock || !s_pages || !s_data || !s_logs || !s_ask || !s_done) return false;
    K.lock = all;
    s_desk = desk;
    s_quick = quick_;
    s_idle_at = (uint32_t)ms();
    esp_register_freertos_idle_hook_for_cpu(idle_seen, 1);
    return xTaskCreatePinnedToCoreWithCaps(draw_task, "hana_draw", 64 * 1024, NULL, 1, NULL, 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) == pdPASS &&
           xTaskCreatePinnedToCore(desk_task, "hana_desk", 7168, NULL, 3, NULL, 1) == pdPASS;
}
