/* SPDX-License-Identifier: MIT AND Apache-2.0
 * hana_put() and the way answers are collected follow muse_apps_vm.c of the muse-gadget-sdk, Copyright (c) Meta Platforms, Inc. and affiliates, Apache-2.0, changed. */
#include "hana_vm.h"
#include "hana.h"

#include <inttypes.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "cJSON.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/semphr.h"
#include "freertos/stream_buffer.h"
#include "freertos/task.h"
#include "identity.h"
#if CONFIG_MUSE_GADGET_BLE_STANDALONE
#include "ble_server.h"
#include "mg_ble.h"
#endif
#include "noise_control.h"
#include "vm_file_path.h"

#define PSRAM (MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)

/* 進行中の 1 件。返事は SDK の通信タスクで届く。番号が古いものは、もう無い置き場所に書かせないため捨てる。 */
static struct {
    SemaphoreHandle_t one, lock, done;
    uint32_t gen;
    hana_call_t *r;
    int status;
    bool end, whole;
} s_v;

static SemaphoreHandle_t s_follow_turn;   /* 1 つずつ。前のものが残っていたら、終わらせてから */
static atomic_int s_follow_want;

bool hana_vm_start(void) {
    s_v.one = xSemaphoreCreateMutex();
    s_v.lock = xSemaphoreCreateMutex();
    s_v.done = xSemaphoreCreateBinary();
    s_follow_turn = xSemaphoreCreateMutex();
    return s_v.one && s_v.lock && s_v.done && s_follow_turn;
}

/* SDK は 1 切れずつ malloc で写し、4 つまで並べる。4096 バイト（CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL）以下だと、その 20 KB が貴重な内蔵の RAM から
 * 取られるので、少し大きくして外付けの RAM に置かせる。相手が受け取れる長さは、規格では 4096 から。iPhone は 32748。
 * 念のため、道が開いているのに大きい切れで 3 回続けて送れず、1 度も成功していなければ、小さいほうに戻す */
#define BIG 4352
#define SMALL 4032
static atomic_int s_big_failed;         /* -1: 大きい切れで送れたことがある */
size_t hana_vm_piece(void) {
#if CONFIG_MUSE_GADGET_BLE_STANDALONE
    size_t max = mg_ble_session_client_max();          /* 0: まだ道が開いていない */
    if (max && max < BIG + 64) return SMALL;
#endif
    return atomic_load(&s_big_failed) >= 3 ? SMALL : BIG;
}
void hana_vm_sent(size_t piece, size_t len, bool open, bool ok) {
    if (piece != BIG || len < BIG || atomic_load(&s_big_failed) < 0) return;
    if (ok) atomic_store(&s_big_failed, -1); else if (open) atomic_fetch_add(&s_big_failed, 1);
}

/* 道は開いていることになっているのに、続けて返事が来ない: 途中の知らせが 1 つ欠けると、相手しだいで、つながったまま二度と通じなくなる（PC を相手に実際に起きた）。
 * 3 回続いたら Bluetooth を 1 度切り、スマホにつなぎ直させる。サーバが遅いだけのこともあるので、10 分に 1 度まで */
void hana_vm_heard(bool open, bool answered) {
#if CONFIG_MUSE_GADGET_BLE_STANDALONE
    static atomic_int silent;
    static int64_t last;
    if (answered || !open || !noise_ctrl_is_connected()) { atomic_store(&silent, 0); return; }
    int64_t t = esp_timer_get_time();
    if (atomic_fetch_add(&silent, 1) + 1 < 3 || (last && t - last < 600 * 1000000LL)) return;
    int level;
    if (hana_talk_state(&level) != HANA_TALK_IDLE) return;      /* 会話は通じている */
    atomic_store(&silent, 0);
    last = t;
    ESP_LOGW("hana.vm", "no answer three times in a row although the session is open: dropping the link so that the phone starts afresh");
    ble_server_disconnect_client();
#else
    (void)open; (void)answered;
#endif
}

static void on_head(void *ctx, const char *name, size_t nn, const char *val, size_t vn) {
    char v[64];
    if (nn != 13 || strncasecmp(name, "content-range", 13) != 0 || vn >= sizeof(v)) return;
    memcpy(v, val, vn);
    v[vn] = 0;
    const char *all = strrchr(v, '/');   /* bytes 0-14335/20480 */
    xSemaphoreTake(s_v.lock, portMAX_DELAY);
    if ((uint32_t)(uintptr_t)ctx == s_v.gen && all) s_v.r->total = strtoul(all + 1, NULL, 10);
    xSemaphoreGive(s_v.lock);
}

static void on_body(void *ctx, int status, const uint8_t *data, size_t len, bool end) {
    xSemaphoreTake(s_v.lock, portMAX_DELAY);
    if ((uint32_t)(uintptr_t)ctx == s_v.gen && !s_v.end) {
        hana_call_t *r = s_v.r;
        if (status) s_v.status = status;
        if (len) {
            size_t n = r->cap - r->len;
            if (len > n) r->over = true;
            else n = len;
            memcpy((uint8_t *)r->to + r->len, data, n);
            r->len += n;
        }
        if (end || status < 0) {
            s_v.whole = end && status >= 0;
            s_v.end = true;
            xSemaphoreGive(s_v.done);
        }
    }
    xSemaphoreGive(s_v.lock);
}

int hana_vm_call(hana_call_t *r) {
    int64_t until = esp_timer_get_time() + r->wait_ms * 1000LL;
    if (xSemaphoreTake(s_v.one, pdMS_TO_TICKS(r->wait_ms)) != pdTRUE) return HANA_CALL_BUSY;
    xSemaphoreTake(s_v.lock, portMAX_DELAY);
    uint32_t gen = ++s_v.gen;
    r->len = r->total = 0;
    r->over = false;
    s_v.r = r;
    s_v.status = 0;
    s_v.end = s_v.whole = false;
    xSemaphoreGive(s_v.lock);
    xSemaphoreTake(s_v.done, 0);

#if CONFIG_MUSE_GADGET_BLE_STANDALONE
    mg_ble_link_action("hana request");   /* 通信の間隔を 15 ms に。最後の 5 秒後に戻る */
#endif
    int64_t id = noise_ctrl_req_open_hdr(r->verb, r->path, r->headers, !r->body, on_body, on_head, (void *)(uintptr_t)gen);
    bool sent = id != 0;
    size_t piece = hana_vm_piece();
    bool open = noise_ctrl_is_connected();
    for (size_t i = 0; sent && r->body && (i < r->body_len || !i); i += piece) {
        size_t n = r->body_len - i < piece ? r->body_len - i : piece;
        sent = noise_ctrl_req_send(id, (const char *)r->body + i, n, i + n == r->body_len, 5000);
    }
    int64_t left = (until - esp_timer_get_time()) / 1000;
    if (id) xSemaphoreTake(s_v.done, pdMS_TO_TICKS(sent && left > 0 ? left : 0));

    xSemaphoreTake(s_v.lock, portMAX_DELAY);
    s_v.gen++;                            /* ここから先に届いたものは捨てる */
    s_v.r = NULL;
    int st = !id ? HANA_CALL_BUSY : s_v.status < 0 ? s_v.status : !s_v.end ? HANA_CALL_LATE : s_v.whole ? s_v.status : HANA_CALL_CUT;
    bool whole = s_v.whole;
    xSemaphoreGive(s_v.lock);
    if (id && !whole) noise_ctrl_req_cancel(id);
    if (r->body) hana_vm_sent(piece, r->body_len, open, whole);
    if (id) hana_vm_heard(open, st > 0);
    xSemaphoreGive(s_v.one);
    return st;
}

const char *hana_fetch(const char *path, size_t max, int timeout_ms, char **out, size_t *len) {
    static char why[64];
    *out = NULL;
    *len = 0;
    int64_t until = esp_timer_get_time() + timeout_ms * 1000LL;
    size_t step = noise_ctrl_req_max_body(), have = 0, total = 0;   /* 1 回の返事はこれまで。超えると道ごと切れる */
    if (step > max + 1) step = max + 1;
    size_t cap = step;                    /* まず 1 回ぶん。全体の長さが分かったら、ちょうどの大きさに取り直す（絵の上限 200 KB をいつも取ると、空きが細切れのとき読めない） */
    char *url = vm_file_request_path(path);
    char *buf = heap_caps_malloc(cap + 1, PSRAM);
    const char *err = url && buf ? NULL : "the gadget is out of memory for a file this large";
    for (int tries = 0; !err;) {
        size_t want = max + 1 - have < step ? max + 1 - have : step;   /* 1 バイト余計に頼み、長すぎるファイルを見分ける */
        if (have + want > cap) {
            size_t whole = total > have ? total : have + want;
            if (whole < have + 1) whole = have + 1;
            char *more = heap_caps_realloc(buf, whole + 1, PSRAM);
            if (!more) { err = "the gadget is out of memory for a file this large"; break; }
            buf = more;
            cap = whole;
            if (want > cap - have) want = cap - have;
        }
        char range[48];
        snprintf(range, sizeof(range), "bytes=%u-%u", (unsigned)have, (unsigned)(have + want - 1));
        const char *const headers[] = {"Range", range, NULL};
        int64_t left = (until - esp_timer_get_time()) / 1000;
        if (left <= 0) { err = "timed out"; break; }
        hana_call_t r = {.verb = "GET", .path = url, .headers = headers, .to = buf + have, .cap = want, .wait_ms = left < 15000 ? (int)left : 15000};
        int st = hana_vm_call(&r);
        if (st <= 0 && st != HANA_CALL_TOO_LARGE && ++tries < 4) { vTaskDelay(pdMS_TO_TICKS(300)); continue; }   /* 読むだけなので、同じ所からやり直せる */
        if (st == 416) break;                                          /* ちょうど終わり */
        if (st == 404) err = "no such file on the VM";
        else if (st != 206 && !(st == 200 && !have)) { snprintf(why, sizeof(why), st > 0 ? "the VM answered HTTP %d" : "the connection to the VM failed (%d)", st); err = why; }
        else if (have + r.len > max || r.over || r.total > max) { snprintf(why, sizeof(why), "larger than %u bytes", (unsigned)max); err = why; }
        else if (total && r.total != total) err = "the file changed while it was read: call again";
        else {
            tries = 0;
            total = r.total;
            have += r.len;
            if (st == 200 || r.len < want || have == total) break;
        }
    }
    free(url);
    if (!err && !have) err = "the file is empty";
    if (err) { heap_caps_free(buf); return err; }
    buf[have] = 0;
    char *fit = heap_caps_realloc(buf, have + 1, PSRAM);
    *out = fit ? fit : buf;
    *len = have;
    return NULL;
}

const char *hana_put(const char *path, const void *data, size_t len, int timeout_ms) {
    static char why[64];
    char b[32], type[72], head[640], reply[256];
    snprintf(b, sizeof(b), "hana-%08" PRIx32 "%08" PRIx32, esp_random(), esp_random());
    snprintf(type, sizeof(type), "multipart/form-data; boundary=%s", b);
    int hn = snprintf(head, sizeof(head),
                      "--%s\r\nContent-Disposition: form-data; name=\"path\"\r\n\r\n%s\r\n"
                      "--%s\r\nContent-Disposition: form-data; name=\"overwrite\"\r\n\r\ntrue\r\n"
                      "--%s\r\nContent-Disposition: form-data; name=\"create_parent\"\r\n\r\ntrue\r\n"
                      "--%s\r\nContent-Disposition: form-data; name=\"file\"; filename=\"data\"\r\nContent-Type: application/octet-stream\r\n\r\n",
                      b, path, b, b, b);
    if (hn <= 0 || hn >= (int)sizeof(head)) return "the path is too long";
    size_t cap = (size_t)hn + len + sizeof(b) + 8;
    char *body = heap_caps_malloc(cap, PSRAM);
    if (!body) return "out of memory";
    memcpy(body, head, (size_t)hn);
    memcpy(body + hn, data, len);
    size_t n = (size_t)hn + len;
    n += (size_t)snprintf(body + n, cap - n, "\r\n--%s--\r\n", b);
    const char *const headers[] = {"Accept", "application/json", "Content-Type", type, NULL};
    hana_call_t r = {.verb = "POST", .path = "/fs/upload", .headers = headers, .body = body, .body_len = n, .to = reply, .cap = sizeof(reply), .wait_ms = timeout_ms};
    int st = hana_vm_call(&r);
    heap_caps_free(body);
    if (st >= 200 && st < 300) return NULL;
    snprintf(why, sizeof(why), st > 0 ? "the VM answered HTTP %d" : "the connection to the VM failed (%d)", st);
    return why;
}

/* ---- 文字で頼む（PC からの試験用） ---- */

static const char *str(const cJSON *o, const char *k) {
    const char *s = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, k));
    return s ? s : "";
}
static void line(const char *what, const char *text) {   /* 1 行の JSON にして出す。改行や引用符があっても PC が読める */
    cJSON *j = cJSON_CreateStringReference(text);
    char *t = cJSON_PrintUnformatted(j);
    printf("@muse %s %s\n", what, t ? t : "\"\"");
    fflush(stdout);
    cJSON_free(t);
    cJSON_Delete(j);
}

/* いちばん新しい 1 件。返りは cJSON_Delete する。*row は中の 1 件 */
static cJSON *newest(char *buf, size_t cap, const cJSON **row) {
    static const char *const headers[] = {"Accept", "application/json", NULL};
    hana_call_t r = {.verb = "GET", .path = "/chat/history?limit=1", .headers = headers, .to = buf, .cap = cap, .wait_ms = 15000};
    int st = hana_vm_call(&r);
    cJSON *o = st == 200 && !r.over ? cJSON_ParseWithLength(buf, r.len) : NULL;
    if (!o) { char e[32]; snprintf(e, sizeof(e), "history %d%s", st, r.over ? " too long" : ""); line("error", e); }
    const cJSON *ev = cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(o, "result"), "chat_events");
    *row = cJSON_GetArrayItem(ev, cJSON_GetArraySize(ev) - 1);
    return o;
}

void hana_say(const char *text, const char *side) {
    size_t cap = noise_ctrl_req_max_body();
    char *buf = heap_caps_malloc(cap, PSRAM);
    const char *node = identity_paired_node_id();
    cJSON *o = cJSON_CreateObject();
    cJSON_AddStringToObject(o, "node_id", node ? node : "");
    cJSON_AddStringToObject(o, "message", text);
    cJSON_AddStringToObject(o, "output_modality", "text");
    if (side) cJSON_AddStringToObject(o, "session_id", side);
    char *body = cJSON_PrintUnformatted(o);
    cJSON_Delete(o);
    char seen[96] = "", mine[96] = "";
    if (!buf || !body || !node || !node[0]) { line("error", "not paired, or out of memory"); goto end; }
    const cJSON *row;
    if (!side) {   /* 前の返事を、今度の返事と取り違えない */
        cJSON *h = newest(buf, cap, &row);
        snprintf(seen, sizeof(seen), "%s", str(row, "message_id"));
        cJSON_Delete(h);
    }
    static const char *const headers[] = {"Content-Type", "application/json", "Accept", "application/json", NULL};
    hana_call_t r = {.verb = "POST", .path = "/chat/stream", .headers = headers, .body = body, .body_len = strlen(body), .to = buf, .cap = cap, .wait_ms = 30000};
    int st = hana_vm_call(&r);
    cJSON *ack = st == 200 ? cJSON_ParseWithLength(buf, r.len) : NULL;
    const cJSON *res = cJSON_GetObjectItemCaseSensitive(ack, "result");
    snprintf(mine, sizeof(mine), "%s", str(res ? res : ack, "message_id"));
    cJSON_Delete(ack);
    printf("@muse sent %d %s\n", st, mine);
    fflush(stdout);
    if (st != 200 || side) goto end;       /* 別の会話の履歴の読み方は、SDK に書かれていない */
    /* 返事は /chat/stream では来ない。いちばん新しい 1 件を見に行く。Muse は途中の一言と最後の返事を分けて書くことがある */
    char last[512] = "";
    int64_t start = esp_timer_get_time(), changed = start;
    bool answered = false;
    while (esp_timer_get_time() - start < 300 * 1000000LL && !(answered && esp_timer_get_time() - changed > 20 * 1000000LL)) {
        noise_ctrl_user_action();          /* 待つ間、道を開けておく */
        vTaskDelay(pdMS_TO_TICKS(2500));
        cJSON *h = newest(buf, cap, &row);
        const char *id = str(row, "message_id"), *t = str(row, "display_text");
        bool ready = !cJSON_IsFalse(cJSON_GetObjectItemCaseSensitive(row, "display_text_ready"));
        if (strcmp(str(row, "role"), "assistant") == 0 && strcmp(id, seen) != 0 && strcmp(id, mine) != 0 && ready && t[0]) {
            char now[512];
            snprintf(now, sizeof(now), "%.95s %.400s", id, t);
            if (strcmp(now, last) != 0) { line("text", t); memcpy(last, now, sizeof(last)); changed = esp_timer_get_time(); answered = true; }
        }
        cJSON_Delete(h);
    }
    line("done", answered ? "" : "no answer in 5 minutes");
end:
    cJSON_free(body);
    heap_caps_free(buf);
}

/* ---- 会話の出来事を流す（/chat/subscribe。1 行 1 件の JSON が、返事の途中から届き続ける） ---- */

#define EVENT_MAX (64 * 1024)
static struct { StreamBufferHandle_t in; uint32_t gen; int status; bool end; } s_sub;   /* 鍵は s_v.lock */

static void on_event(void *ctx, int status, const uint8_t *data, size_t len, bool end) {
    xSemaphoreTake(s_v.lock, portMAX_DELAY);
    if ((uint32_t)(uintptr_t)ctx == s_sub.gen && !s_sub.end) {
        if (status) s_sub.status = status;
        if (len && s_sub.status == 200) xStreamBufferSend(s_sub.in, data, len, 0);   /* 入りきらなければその行だけ壊れ、下で捨てる */
        s_sub.end = end || status < 0;
    }
    xSemaphoreGive(s_v.lock);
}

static void show(const char *l, size_t n) {
    static const char *const WANT[] = {"message.user", "message.assistant", "delta.message_start", "delta.text_append", "delta.message_done", "agent.status", "task.status"};
    cJSON *o = cJSON_ParseWithLength(l, n);
    const char *ev = str(o, "event");
    for (size_t i = 0; i < sizeof(WANT) / sizeof(WANT[0]); i++) if (strcmp(ev, WANT[i]) == 0) printf("@muse %.*s\n", (int)n, l);
    fflush(stdout);
    cJSON_Delete(o);
}

static void follow(const char *side, int seconds, int me) {
    static const char *const headers[] = {"Content-Type", "application/json", "Accept", "application/x-ndjson", NULL};
    char body[128] = "{}", *l = heap_caps_malloc(EVENT_MAX, PSRAM);
    if (side) snprintf(body, sizeof(body), "{\"session_id\":\"%.80s\"}", side);
    s_sub.in = xStreamBufferCreateWithCaps(EVENT_MAX, 1, PSRAM);
    if (!l || !s_sub.in) { heap_caps_free(l); if (s_sub.in) vStreamBufferDeleteWithCaps(s_sub.in); return; }
    xSemaphoreTake(s_v.lock, portMAX_DELAY);
    uint32_t gen = ++s_sub.gen;
    s_sub.status = 0;
    s_sub.end = false;
    xSemaphoreGive(s_v.lock);
    int64_t until = esp_timer_get_time() + seconds * 1000000LL;
    int64_t id = noise_ctrl_req_open("POST", "/chat/subscribe", headers, false, on_event, (void *)(uintptr_t)gen);
    bool end = !id || !noise_ctrl_req_send(id, body, strlen(body), true, 5000), skip = false;
    size_t n = 0;
    while (esp_timer_get_time() < until && atomic_load(&s_follow_want) == me) {
        char c[512];
        size_t got = xStreamBufferReceive(s_sub.in, c, sizeof(c), pdMS_TO_TICKS(500));
        if (!got && end) break;
        for (size_t i = 0; i < got; i++) {
            if (c[i] != '\n') { if (n < EVENT_MAX) l[n++] = c[i]; else skip = true; continue; }
            if (n && !skip) show(l, n);
            n = 0;
            skip = false;
        }
        noise_ctrl_user_action();   /* 待つ間、道を開けておく */
        xSemaphoreTake(s_v.lock, portMAX_DELAY);
        end = end || s_sub.end;
        xSemaphoreGive(s_v.lock);
    }
    xSemaphoreTake(s_v.lock, portMAX_DELAY);
    int st = s_sub.status;
    bool whole = s_sub.end;
    s_sub.gen++;
    xSemaphoreGive(s_v.lock);
    if (id && !whole) noise_ctrl_req_cancel(id);
    printf("@muse follow over %d\n", st);
    fflush(stdout);
    vStreamBufferDeleteWithCaps(s_sub.in);
    heap_caps_free(l);
}

void hana_follow(const char *side, int seconds) {
    int me = atomic_fetch_add(&s_follow_want, 1) + 1;
    xSemaphoreTake(s_follow_turn, portMAX_DELAY);
    follow(side, seconds, me);
    xSemaphoreGive(s_follow_turn);
}

typedef struct { char side[40]; int seconds; char text[]; } chat_t;
static void chat_task(void *arg) {      /* どちらも待つので、使うときだけタスクを作る */
    chat_t *c = arg;
    const char *side = strcmp(c->side, "-") == 0 ? NULL : c->side;
    if (c->seconds) hana_follow(side, c->seconds); else hana_say(c->text, side);
    heap_caps_free(c);
    vTaskDelete(NULL);
}
bool hana_vm_usb(const char *line) {
    bool say = strncmp(line, "hana_say ", 9) == 0, follow = strncmp(line, "hana_follow ", 12) == 0;
    if (!say && !follow) return false;
    line += say ? 9 : 12;
    const char *rest = strchr(line, ' ');
    chat_t *c = heap_caps_calloc(1, sizeof(*c) + strlen(line) + 1, PSRAM);
    if (c && rest && rest[1]) {
        snprintf(c->side, sizeof(c->side), "%.*s", (int)(rest - line), line);
        if (follow) c->seconds = atoi(rest + 1) > 0 ? atoi(rest + 1) : 60; else strcpy(c->text, rest + 1);
        if (xTaskCreate(chat_task, "hana_chat", 5120, c, 3, NULL) == pdPASS) return true;
    }
    heap_caps_free(c);
    printf("@muse error \"hana_say <conversation or -> <text>, hana_follow <conversation or -> <seconds>\"\n");
    fflush(stdout);
    return true;
}
