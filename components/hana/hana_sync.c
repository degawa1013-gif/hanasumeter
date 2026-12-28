/* SPDX-License-Identifier: MIT AND Apache-2.0
 * upload() and its answers follow muse_apps_vm.c of the muse-gadget-sdk, Copyright (c) Meta Platforms, Inc. and affiliates, Apache-2.0, changed.
 * 待ち行列を Muse の領域（workspace/hana-log/）へ送る。送れたものだけ本体から消す。 */
#include "hana.h"
#include "hana_garage.h"
#include "hana_vm.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "cJSON.h"
#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "identity.h"
#include "noise_control.h"
#if CONFIG_MUSE_GADGET_BLE_STANDALONE
#include "config_store.h"
#include "mg_ble.h"
#endif
#include "miniz.h"                      /* in the ESP32's ROM */
#include "nvs.h"
#include "vm_api.h"
#include "vm_file_path.h"

static const char *TAG = "hana.sync";
extern const char README_START[] asm("_binary_README_vm_md_start");
extern const char README_END[] asm("_binary_README_vm_md_end");
extern const char PROGRAMS_START[] asm("_binary_PROGRAMS_md_start");
extern const char PROGRAMS_END[] asm("_binary_PROGRAMS_md_end");
extern const char CAR_START[] asm("_binary_CAR_md_start");
extern const char CAR_END[] asm("_binary_CAR_md_end");
extern const char HARDWARE_START[] asm("_binary_HARDWARE_md_start");
extern const char HARDWARE_END[] asm("_binary_HARDWARE_md_end");
extern const char ICONS_START[] asm("_binary_ICONS_md_start");
extern const char ICONS_END[] asm("_binary_ICONS_md_end");
extern const char DATA_START[] asm("_binary_hanadata_py_start");
extern const char DATA_END[] asm("_binary_hanadata_py_end");
extern const char STUDY_START[] asm("_binary_hanacar_py_start");
extern const char STUDY_END[] asm("_binary_hanacar_py_end");
extern const char NEWCAR_START[] asm("_binary_NEWCAR_md_start");
extern const char NEWCAR_END[] asm("_binary_NEWCAR_md_end");
extern const char STANDARD_START[] asm("_binary_standard_js_start");
extern const char STANDARD_END[] asm("_binary_standard_js_end");
static bool s_short;       /* there was no memory for one of them: it still has to be sent */
/* The manuals and Muse's programs lie packed in the firmware (tools/pack.py): the length, then deflate. Free it. NULL: no memory just now */
static char *unpack(const char *z, const char *end, size_t *n) {
    uint32_t want;
    memcpy(&want, z, sizeof(want));
    char *o = heap_caps_malloc(want + 1, MALLOC_CAP_SPIRAM);
    tinfl_decompressor *t = heap_caps_malloc(sizeof(*t), MALLOC_CAP_SPIRAM);      /* 11 KB */
    bool ok = o && t;
    if (ok) {
        size_t in = (size_t)(end - z) - sizeof(want), out = want;
        tinfl_init(t);
        ok = tinfl_decompress(t, (const mz_uint8 *)z + sizeof(want), &in, (mz_uint8 *)o, (mz_uint8 *)o, &out, TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF) == TINFL_STATUS_DONE && out == want;
    }
    heap_caps_free(t);
    if (!ok) { heap_caps_free(o); s_short = true; return NULL; }
    o[want] = 0;
    *n = want;
    return o;
}
/* Muse の作業場所に置く説明書。中身が変わったら送り直す */
static const struct { const char *key, *remote, *start, *end; } DOC[] = {
    {"readme", HANA_REMOTE_DIR "/README.md", README_START, README_END},
    {"programs", HANA_REMOTE_DIR "/PROGRAMS.md", PROGRAMS_START, PROGRAMS_END},
    {"hardware", HANA_REMOTE_DIR "/HARDWARE.md", HARDWARE_START, HARDWARE_END},
    {"newcar", HANA_REMOTE_DIR "/NEWCAR.md", NEWCAR_START, NEWCAR_END},
    {"hanadata", HANA_REMOTE_DIR "/hanadata.py", DATA_START, DATA_END},
    {"hanacar", HANA_REMOTE_DIR "/hanacar.py", STUDY_START, STUDY_END},
    {"icons", HANA_REMOTE_DIR "/ICONS.md", ICONS_START, ICONS_END},
    {"standard", HANA_REMOTE_DIR "/screens/standard.js", STANDARD_START, STANDARD_END},
};

#if CONFIG_MUSE_GADGET_BLE_STANDALONE
#define LATEST_MS 180000   /* 記録を送るついでに。スマホを起こす回数を増やさない */
#else
#define LATEST_MS 60000
#endif
#define UPLOAD_MS 45000

/* 進行中の 1 件。返事は SDK の通信タスクで届くので、古い返事は番号で見分けて捨てる。 */
static struct {
    SemaphoreHandle_t lock, done;
    uint32_t gen;
    int status;
    bool finished;
    char err[96];
    size_t err_len;
} s_r;
static TaskHandle_t s_task;

static void on_reply(void *ctx, int status, const uint8_t *data, size_t len, bool end) {
    xSemaphoreTake(s_r.lock, portMAX_DELAY);
    if ((uint32_t)(uintptr_t)ctx == s_r.gen && !s_r.finished) {
        if (status) s_r.status = status;
        if (len && s_r.status >= 300) {
            size_t n = sizeof(s_r.err) - 1 - s_r.err_len;
            if (n > len) n = len;
            memcpy(s_r.err + s_r.err_len, data, n);
            s_r.err_len += n;
            s_r.err[s_r.err_len] = 0;
        }
        if (end || status < 0) {
            s_r.finished = true;
            xSemaphoreGive(s_r.done);
        }
    }
    xSemaphoreGive(s_r.lock);
}

/* 返事に付くサーバの時刻。Wi-Fi のない版では、これで時計を合わせる。 */
static void on_header(void *ctx, const char *name, size_t nn, const char *val, size_t vn) {
    (void)ctx;
    char v[40];
    if (nn != 4 || strncasecmp(name, "date", 4) != 0 || vn >= sizeof(v)) return;
    memcpy(v, val, vn);
    v[vn] = 0;
    hana_clock_hint((time_t)vm_api_parse_http_date(v));
}

/* HTTP の番号。0: 送れない（つながっていない・混んでいる）、負: 途中で切れた・時間切れ。 */
static int upload(const char *remote, const char *data, size_t len) {
    char id[32], type[64], bound[32], head[640], tail[48];
    snprintf(id, sizeof(id), "hana-%08" PRIx32 "%08" PRIx32, esp_random(), esp_random());
    snprintf(bound, sizeof(bound), "hana-%08" PRIx32 "%08" PRIx32, esp_random(), esp_random());
    snprintf(type, sizeof(type), "multipart/form-data; boundary=%s", bound);
    int hn = snprintf(head, sizeof(head),
                      "--%s\r\nContent-Disposition: form-data; name=\"path\"\r\n\r\n%s\r\n"
                      "--%s\r\nContent-Disposition: form-data; name=\"overwrite\"\r\n\r\ntrue\r\n"
                      "--%s\r\nContent-Disposition: form-data; name=\"create_parent\"\r\n\r\ntrue\r\n"
                      "--%s\r\nContent-Disposition: form-data; name=\"file\"; filename=\"data\"\r\n"
                      "Content-Type: application/octet-stream\r\n\r\n",
                      bound, remote, bound, bound, bound);
    int tn = snprintf(tail, sizeof(tail), "\r\n--%s--\r\n", bound);
    if (hn <= 0 || hn >= (int)sizeof(head)) return 0;
    const char *const headers[] = {"x-request-id", id, "Accept", "application/json", "Content-Type", type, NULL};

    xSemaphoreTake(s_r.lock, portMAX_DELAY);
    uint32_t gen = ++s_r.gen;
    s_r.status = 0;
    s_r.finished = false;
    s_r.err_len = 0;
    s_r.err[0] = 0;
    xSemaphoreGive(s_r.lock);
    xSemaphoreTake(s_r.done, 0);

    int64_t until = esp_timer_get_time() + UPLOAD_MS * 1000LL;
    int64_t req = noise_ctrl_req_open_hdr("POST", "/fs/upload", headers, false, on_reply, on_header, (void *)(uintptr_t)gen);
    if (!req) return 0;
    bool sent = noise_ctrl_req_send(req, head, (size_t)hn, false, 5000);
    size_t piece = hana_vm_piece();
    bool open = noise_ctrl_is_connected();
    for (size_t i = 0; sent && i < len; i += piece) {
        sent = noise_ctrl_req_send(req, data + i, len - i < piece ? len - i : piece, false, 10000);
    }
    if (sent) sent = noise_ctrl_req_send(req, tail, (size_t)tn, true, 5000);
    int64_t left = (until - esp_timer_get_time()) / 1000;
    bool answered = xSemaphoreTake(s_r.done, pdMS_TO_TICKS(sent ? (left > 0 ? left : 0) : 1000)) == pdTRUE;

    xSemaphoreTake(s_r.lock, portMAX_DELAY);
    s_r.gen++;
    int status = answered ? s_r.status : -1;
    if (status >= 300) ESP_LOGW(TAG, "%s: HTTP %d %.90s", remote, status, s_r.err);
    xSemaphoreGive(s_r.lock);
    if (!answered) noise_ctrl_req_cancel(req);
    hana_vm_sent(piece, len, open, answered && status > 0);
    hana_vm_heard(open, answered && status > 0);
    return status;
}

/* ---- Muse の会話への一言 ---- */
#define ASK_MAX 2048
static EXT_RAM_BSS_ATTR char s_ask[ASK_MAX];
static int64_t s_ask_until;
static bool s_ask_parked;               /* for a car that stands: not while it rolls, and there is no hurry */
static uint32_t s_ask_no, s_told_no;    /* the number of the one in s_ask / of the last one Muse has taken */
static int s_ask_mute;                  /* so often it has gone out whole, and nothing has come back */

static uint32_t ask(const char *text, bool parked) {
    if (hana_rehearsal()) { ESP_LOGI(TAG, "not sent in a rehearsal: %.100s", text); return 0; }
    uint32_t no = 0;
    xSemaphoreTake(s_r.lock, portMAX_DELAY);
    if (!parked || !s_ask[0]) {          /* one that has time pushes no other aside */
        size_t n = strlen(text);
        if (n >= ASK_MAX) for (n = ASK_MAX - 1; n && ((unsigned char)text[n] & 0xc0) == 0x80; n--) {}   /* 文字の途中で切らない */
        memcpy(s_ask, text, n);
        s_ask[n] = 0;
        s_ask_parked = parked;
        s_ask_until = parked ? INT64_MAX : esp_timer_get_time() + 600 * 1000000LL;
        s_ask_mute = 0;
        no = ++s_ask_no;
    }
    xSemaphoreGive(s_r.lock);
    if (no) hana_sync_now();
    return no;
}
void hana_sync_ask(const char *text) { ask(text, false); }
uint32_t hana_sync_ask_parked(const char *text) { return ask(text, true); }
int hana_sync_told(uint32_t no) {
    xSemaphoreTake(s_r.lock, portMAX_DELAY);
    int how = no == s_told_no ? 1 : no == s_ask_no && s_ask[0] ? 0 : -1;
    xSemaphoreGive(s_r.lock);
    return how;
}

/* 送れたか、あきらめたら true。返事の中身は読まない（Muse アプリに出る）。 */
static bool send_ask(void) {
    static EXT_RAM_BSS_ATTR char text[ASK_MAX];
    const bool rolls = hana_rolls();
    xSemaphoreTake(s_r.lock, portMAX_DELAY);
    if (rolls && s_ask_parked) { xSemaphoreGive(s_r.lock); return true; }
    bool late = esp_timer_get_time() > s_ask_until;
    uint32_t no = s_ask_no;
    strcpy(text, s_ask);
    if (late) s_ask[0] = 0;
    uint32_t gen = ++s_r.gen;
    s_r.status = 0;
    s_r.finished = false;
    s_r.err_len = 0;
    s_r.err[0] = 0;
    xSemaphoreGive(s_r.lock);
    if (late || !text[0]) return true;
    const char *node = identity_paired_node_id();
    cJSON *o = cJSON_CreateObject();
    cJSON_AddStringToObject(o, "node_id", node ? node : "");
    cJSON_AddStringToObject(o, "message", text);
    cJSON_AddStringToObject(o, "output_modality", "text");
    char *body = cJSON_PrintUnformatted(o);
    cJSON_Delete(o);
    static const char *const headers[] = {"Content-Type", "application/json", NULL};
    int64_t id = body && node && node[0] ? noise_ctrl_req_open("POST", "/chat/stream", headers, false, on_reply, (void *)(uintptr_t)gen) : 0;
    bool sent = id && noise_ctrl_req_send(id, body, strlen(body), true, 5000);
    cJSON_free(body);
    int status = 0;
    for (int i = 0; sent && i < 200 && !status; i++) {   /* 受け取られたかだけ見る */
        vTaskDelay(pdMS_TO_TICKS(100));
        xSemaphoreTake(s_r.lock, portMAX_DELAY);
        status = s_r.status;
        xSemaphoreGive(s_r.lock);
    }
    ESP_LOGI(TAG, "told Muse: HTTP %d", status);
    if (id && !status) noise_ctrl_req_cancel(id);        /* the session has room for three requests only */
    bool mute = sent && !status && ++s_ask_mute >= 3;    /* no answer in 20 seconds: once more, and then again. After that Muse has it, as far as anybody can tell, and it must not stand in the chat a fourth time */
    if (mute) hana_event("a message to Muse went out three times without an answer");
    if (!mute && (status < 200 || status >= 300)) return false;
    xSemaphoreTake(s_r.lock, portMAX_DELAY);
    if (no == s_ask_no) s_ask[0] = 0;
    s_told_no = no;
    xSemaphoreGive(s_r.lock);
    return true;
}

static bool good(int status) { return status >= 200 && status < 300; }

/* 20261222-081503-0003.csv → data/2026-12-22/…、charge-20261222-….json → charges/…、log-名前@20261222-081503-1.csv → logs/名前/2026-12-22/… */
static void remote_path(char *out, size_t cap, const char *name) {
#if HANA_BENCH
    static unsigned no;
    if (strstr(name, "x20")) { snprintf(out, cap, HANA_REMOTE_DIR "/reports/_test/soak/%02u.%s", no++ % 40, strstr(name, ".gz") ? "csv.gz" : "csv"); return; }
#endif
    const char *at = strncmp(name, "log-", 4) == 0 ? strchr(name, '@') : NULL;
    if (at) {
        if (strncmp(at + 1, "20", 2) == 0) snprintf(out, cap, HANA_REMOTE_DIR "/logs/%.*s/%.4s-%.2s-%.2s/%s", (int)(at - name - 4), name + 4, at + 1, at + 5, at + 7, at + 1);
        else snprintf(out, cap, HANA_REMOTE_DIR "/logs/%.*s/no-date/%s", (int)(at - name - 4), name + 4, at + 1);
        return;
    }
    if (strncmp(name, "charge-", 7) == 0) snprintf(out, cap, HANA_REMOTE_DIR "/charges/%s", name + 7);
    else if (strncmp(name, "20", 2) == 0) snprintf(out, cap, HANA_REMOTE_DIR "/data/%.4s-%.2s-%.2s/%s", name, name + 4, name + 6, name);
    else snprintf(out, cap, HANA_REMOTE_DIR "/data/no-date/%s", name);
}

char *hana_status_json(void);   /* hana_main.c */

static void set_sent(hana_snap_t *s, const void *arg) {
    (void)arg;
    s->sent_at = time(NULL);
    s->last_error[0] = 0;
}
static void set_error(hana_snap_t *s, const void *arg) { snprintf(s->last_error, sizeof(s->last_error), "HTTP %d", *(const int *)arg); }
static void set_link(hana_snap_t *s, const void *arg) {
    const int *a = arg;
    s->muse = a[0];
    s->queued = a[1];
}

static bool send_text(const char *key, const char *remote, const char *text, size_t len) {
    nvs_handle_t h;
    char have[16] = "", want[16];
    size_t n = sizeof(have);
    uint32_t hash = 2166136261u;
    for (const char *p = remote; *p; p++) hash = (hash ^ (uint8_t)*p) * 16777619u;      /* where it lies counts, too: ICONS.md has not changed since 0.5.0, but that had put it into another folder */
    for (size_t k = 0; k < len; k++) hash = (hash ^ (uint8_t)text[k]) * 16777619u;
    snprintf(want, sizeof(want), "%08" PRIx32, hash);
    if (nvs_open(HANA_NVS, NVS_READWRITE, &h) != ESP_OK) return true;
    bool ok = nvs_get_str(h, key, have, &n) == ESP_OK && strcmp(have, want) == 0;
    if (!ok && good(upload(remote, text, len))) {
        nvs_set_str(h, key, want);
        nvs_commit(h);
        ESP_LOGI(TAG, "%s sent", remote);
        ok = true;
    }
    nvs_close(h);
    return ok;
}
/* A loaded car file came from the workspace. What stands there under its id may be the driver's own, with names found since then, while a stranger's file for the same model is being tried: it is never written over, only
 * put where there is none, because hanadata.py reads the record with it. false: no answer, once more later */
/* is this file at Muse? What the question for its first byte says: 404 if it isn't */
static int there(const char *remote) {
    static const char *const headers[] = {"Range", "bytes=0-0", NULL};
    char one[4], *url = vm_file_request_path(remote);
    hana_call_t r = {.verb = "GET", .path = url, .headers = headers, .to = one, .cap = sizeof(one), .wait_ms = 15000};
    int st = url ? hana_vm_call(&r) : 0;
    free(url);
    return st;
}
static bool send_if_missing(const char *remote, const char *text, size_t len) {
    int st = there(remote);
    return st == 404 ? good(upload(remote, text, len)) : st > 0;
}
/* what depends on the car: its manual, its file (hanadata.py reads the record with it), and the standard one, from which a first file for another car is made */
static bool send_car(void) {
    size_t n;
    char remote[96], *doc = unpack(CAR_START, CAR_END, &n), *t = doc ? hana_garage_manual(doc, &n) : NULL;
    heap_caps_free(doc);
    s_short |= !t;
    bool ok = !t || send_text("car", HANA_REMOTE_DIR "/CAR.md", t, n);
    heap_caps_free(t);
    if (!ok) return false;
    const char *standard = hana_pack_built_text(HANA_BUILT_STANDARD);
    if (!send_text("car_std", HANA_REMOTE_DIR "/cars/standard-obd.car.tsv", standard, strlen(standard))) return false;
    t = hana_garage_text(&n);
    snprintf(remote, sizeof(remote), HANA_REMOTE_DIR "/cars/%.40s.car.tsv", hana_pack()->id);
    ok = !t || (hana_garage_loaded() ? send_if_missing(remote, t, n) : send_text("car_file", remote, t, n));
    free(t);
    return ok;
}
static bool s_all;             /* 1 度そろえば、起動中はもう見ない */
static uint32_t s_done;        /* which of them: they needn't be unpacked again */
static int64_t s_again;
static bool send_readme(void) {
    if (s_all || esp_timer_get_time() < s_again) return true;
    s_short = false;
    for (int i = 0; i < (int)(sizeof(DOC) / sizeof(DOC[0])); i++) {
        if (s_done >> i & 1) continue;
        size_t n = 0;
        char *t = unpack(DOC[i].start, DOC[i].end, &n);
        if (!t) continue;      /* the recordings don't wait for it */
        bool ok = send_text(DOC[i].key, DOC[i].remote, t, n);
        heap_caps_free(t);
        if (!ok) return false;
        s_done |= 1u << i;
    }
    if (!send_car()) return false;
    s_all = !s_short;
    s_again = esp_timer_get_time() + 60 * 1000000LL;
    return true;
}
/* Whoever wants to be rid of their drives deletes the folder at Muse (README). If they go on using the gadget, Muse needs the manuals again, and the gadget only remembers that it has sent them. Asked once after every
 * start, when something has just gone through. Once a day at most, in case Muse's computer ever says 404 without meaning it: they are 300 KB */
static void folder_deleted(void) {
    static bool asked;
    if (asked || !s_all) return;
    int st = there(HANA_REMOTE_DIR "/README.md");
    asked = st > 0;
    nvs_handle_t h;
    if (st != 404 || nvs_open(HANA_NVS, NVS_READWRITE, &h) != ESP_OK) return;
    uint32_t day = 0, today = (uint32_t)(time(NULL) / 86400);
    if (nvs_get_u32(h, "docs_day", &day) != ESP_OK || day != today) {
        for (int i = 0; i < (int)(sizeof(DOC) / sizeof(DOC[0])); i++) nvs_erase_key(h, DOC[i].key);
        nvs_erase_key(h, "car"); nvs_erase_key(h, "car_std"); nvs_erase_key(h, "car_file");
        nvs_set_u32(h, "docs_day", today);
        nvs_commit(h);
        s_all = false, s_done = 0, s_again = 0;
        ESP_LOGI(TAG, "Muse's folder has no manuals: once more");
    }
    nvs_close(h);
}

static void task(void *arg) {
    (void)arg;
    int fails = 0;
    int64_t stuck = 0;                       /* 送れなくなった時刻（us） */
    int64_t latest_at = 0, latest_read = -1;
    for (;;) {
#if CONFIG_MUSE_GADGET_BLE_STANDALONE
        /* Muse までの道は、送るものがあるときに SDK がスマホへ頼んで開く */
        bool up = mg_ble_connected() && config_key_lookup("mg_proof_k") == CONFIG_KEY_FOUND;   /* ペアリング済みだけ */
#else
        bool up = noise_ctrl_is_connected();
#endif
        int link[2] = {up, hana_store_count()};
        hana_update(set_link, link);
        int wait_ms = 5000;
        if (up && (!hana_rehearsal() || hana_soak())) {
            int st = 200;
            bool readme = send_readme();
            if (readme && s_ask[0]) send_ask();
            char name[80];
            char *data;
            size_t len;
            hana_snap_t s;
            hana_get(&s);
            int64_t now = esp_timer_get_time() / 1000;
            if (readme && !hana_rehearsal() && s.read_ms != latest_read && (now - latest_at > LATEST_MS || latest_at == 0 || s.link != HANA_LINK_READING)) {
                char *json = hana_status_json();
                if (json) {
                    st = upload(HANA_REMOTE_DIR "/latest.json", json, strlen(json));
                    if (good(st)) { latest_at = now; latest_read = s.read_ms; folder_deleted(); }
                    cJSON_free(json);
                }
            }
            if (!readme) {
                st = -1;
            } else if (good(st) && hana_store_oldest(name, sizeof(name), &data, &len)) {
                char remote[128];
                remote_path(remote, sizeof(remote), name);
                st = upload(remote, data, len);
                free(data);
                if (good(st)) {
                    hana_store_done(name);
                    hana_update(set_sent, NULL);
                    ESP_LOGI(TAG, "sent %s (%u bytes)", name, (unsigned)len);
                    if (stuck) hana_event("sending works again after %d min", (int)((esp_timer_get_time() - stuck) / 60000000));
                    stuck = 0;
                    wait_ms = 200;   /* 溜まっていれば続けて送る */
                }
            }
            if (good(st)) {
                fails = 0;
            } else {
                hana_update(set_error, &st);
                if (fails < 6) fails++;
#if CONFIG_MUSE_GADGET_BLE_STANDALONE
                if (fails > 4) fails = 4;   /* 80 秒まで。頼み続けないと道が開かない */
#endif
                wait_ms = 5000 << fails;   /* 10 秒〜約 5 分 */
                ESP_LOGW(TAG, "upload failed (%d), retry in %d s", st, wait_ms / 1000);
                if (!stuck) { stuck = esp_timer_get_time(); hana_event("sending to Muse stopped (%d)", st); }
            }
        }
#if CONFIG_MUSE_GADGET_BLE_STANDALONE
        /* iPhone がロック中だと、道は頼んでから遅れて短く開くことがある。開いたら、休んでいてもすぐ送る。
         * 失敗の直後に同じ道で空回りしないよう、5 秒は空ける */
        for (int64_t t0 = esp_timer_get_time() / 1000, gone = 0; gone < wait_ms; gone = esp_timer_get_time() / 1000 - t0) {
            if (ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(wait_ms - gone < 500 ? wait_ms - gone : 500))) break;
            if (fails && gone >= 5000 && noise_ctrl_is_connected()) break;
        }
#else
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(wait_ms));
#endif
    }
}

void hana_sync_start(void) {
    s_r.lock = xSemaphoreCreateMutex();
    s_r.done = xSemaphoreCreateBinary();
    if (s_r.lock && s_r.done) xTaskCreatePinnedToCore(task, "hana_sync", 7168, NULL, 4, &s_task, 1);
}
void hana_sync_now(void) { if (s_task) xTaskNotifyGive(s_task); }
