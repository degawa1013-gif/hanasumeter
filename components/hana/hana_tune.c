/* SPDX-License-Identifier: MIT
 * hana.hardware: Muse が、この本体の部品を調べ、点検し、直す。
 * 直し（色・向き・明るさ・タッチ・マイク・スピーカー・加速度の向き・電池）は、試して 60 秒のうちに keep が来なければ、ひとりでに元へ戻る。
 * 画面が見えなくなる直しをしても、待てば戻る。電源を切っても、keep していないものは残らない。 */
#include "hana_tune.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_attr.h"
#include "esp_flash.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_psram.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "hana.h"
#include "hana_hw.h"
#include "hana_gps.h"
#include "hana_prog.h"

#define FILE_NAME "hardware.json"
#define TRY_MS 60000
static const char *TAG = "hana.tune";
static SemaphoreHandle_t s_lock;
static cJSON *s_kept, *s_now;          /* 残してある直しと、いま効いている直し */
static int64_t s_until;                /* 0 でなければ、この時刻に戻す */
static bool s_reverted;                /* 時間切れで戻した（次に聞かれたときに伝える） */

/* ---- 効かせる ---- */

static hana_tune_t s_t = {.sound = 1, .hear = 1, .scale = {1, 1}, .axis = {0, 1, 2}, .sign = {1, 1, 1}, .invert = true, .bgr = true, .touch_level = 22};
const hana_tune_t *hana_tune(void) { return &s_t; }
static const cJSON *at(const cJSON *o, const char *a, const char *b) { return cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(o, a), b); }
static bool yes(const cJSON *o, const char *a, const char *b, bool usual) { const cJSON *x = at(o, a, b); return cJSON_IsBool(x) ? cJSON_IsTrue(x) : usual; }
static double num(const cJSON *o, const char *a, const char *b, double usual, double lo, double hi) { const cJSON *x = at(o, a, b); double v = cJSON_IsNumber(x) ? x->valuedouble : usual; return v < lo ? lo : v > hi ? hi : v; }
static uint8_t pmu_now(uint8_t reg) { uint8_t v = 0; hana_i2c(HANA_BUS_INSIDE, 0x34, &reg, 1, &v, 1); return v; }

/* だめな所があれば、その理由（英語）。よければ NULL で、out に入る */
static const char *read_tune(const cJSON *o, hana_tune_t *t) {
    static char why[260];
    static const char *const KNOWN[][9] = {{"screen", "invert", "swap_colors", "upside_down", "dimmest", NULL}, {"touch", "flip_x", "flip_y", "swap", "offset", "scale", "sensitivity", NULL}, {"microphone", "gain", NULL}, {"speaker", "gain", NULL},
                                          {"motion", "axes", NULL}, {"battery", "full", "empty", NULL}};
    const cJSON *x, *y;
    cJSON_ArrayForEach(x, o) {
        if (strcmp(x->string, "boot") == 0) continue;
        int k = 0;
        while (k < 6 && strcmp(KNOWN[k][0], x->string) != 0) k++;
        if (k == 6 || !cJSON_IsObject(x)) { snprintf(why, sizeof(why), "\"%.20s\" can't be set. These can: screen, touch, microphone, speaker, motion, battery, boot", x->string); return why; }
        cJSON_ArrayForEach(y, x) {
            int i = 1;
            while (KNOWN[k][i] && strcmp(KNOWN[k][i], y->string) != 0) i++;
            if (KNOWN[k][i]) continue;
            int n = snprintf(why, sizeof(why), "%s has no \"%.20s\", only:", x->string, y->string);
            for (i = 1; KNOWN[k][i]; i++) n += snprintf(why + n, sizeof(why) - (size_t)n, " %s", KNOWN[k][i]);
            return why;
        }
    }
    *t = (hana_tune_t){.invert = !yes(o, "screen", "invert", false), .bgr = !yes(o, "screen", "swap_colors", false), .turned = yes(o, "screen", "upside_down", false), .dimmest = (int)num(o, "screen", "dimmest", 0, 0, 100),
                       .flip_x = yes(o, "touch", "flip_x", false), .flip_y = yes(o, "touch", "flip_y", false), .swap = yes(o, "touch", "swap", false), .touch_level = (int)num(o, "touch", "sensitivity", 22, 4, 80),
                       .hear = (float)num(o, "microphone", "gain", 1, 0.1, 8), .sound = (float)num(o, "speaker", "gain", 1, 0.1, 2), .full = (float)num(o, "battery", "full", 0, 0, 4.4), .empty = (float)num(o, "battery", "empty", 0, 0, 4.4),
                       .scale = {1, 1}, .axis = {0, 1, 2}, .sign = {1, 1, 1}};
    for (int k = 0; k < 2; k++) {
        const cJSON *a = at(o, "touch", k ? "scale" : "offset");
        if (!a) continue;
        const cJSON *p = cJSON_GetArrayItem(a, 0), *q = cJSON_GetArrayItem(a, 1);
        if (!cJSON_IsNumber(p) || !cJSON_IsNumber(q)) { snprintf(why, sizeof(why), "touch.%s must be two numbers, [x, y]", k ? "scale" : "offset"); return why; }
        double u = p->valuedouble, v = q->valuedouble;
        if (k ? u < 0.5 || u > 2 || v < 0.5 || v > 2 : fabs(u) > 80 || fabs(v) > 80) return k ? "touch.scale must be 0.5 to 2" : "touch.offset must be within 80 pixels";
        if (k) { t->scale[0] = (float)u; t->scale[1] = (float)v; } else { t->offset[0] = (int)u; t->offset[1] = (int)v; }
    }
    if ((x = at(o, "motion", "axes"))) {
        int seen = 0;
        for (int i = 0; i < 3; i++) {
            const char *s = cJSON_GetStringValue(cJSON_GetArrayItem(x, i));
            bool minus = s && *s == '-';
            s = s ? s + (minus || *s == '+') : "";
            if (*s < 'x' || *s > 'z' || s[1]) return "motion.axes must be like [\"x\", \"-z\", \"y\"]: which of the sensor's axes points right, up and out of the screen";
            t->axis[i] = *s - 'x';
            t->sign[i] = minus ? -1 : 1;
            seen |= 1 << t->axis[i];
        }
        if (seen != 7) return "motion.axes must name x, y and z once each";
    }
    if (t->full || t->empty) if (t->full < 3.6f || t->empty < 2.8f || t->full - t->empty < 0.3f) return "battery needs both full (3.6 to 4.4 V) and empty (from 2.8 V), at least 0.3 V apart";
    x = cJSON_GetObjectItemCaseSensitive(o, "boot");
    if (x && (!cJSON_IsArray(x) || cJSON_GetArraySize(x) > 24)) return "boot must be a list of at most 24 writes, [[address, register, value, ...], ...]";
    cJSON_ArrayForEach(y, x) {
        uint8_t b[17];
        int n = cJSON_GetArraySize(y);
        if (n < 3 || n > 17) return "each boot write must be [address, register, value, ...]";
        for (int i = 0; i < n; i++) { const cJSON *z = cJSON_GetArrayItem(y, i); if (!cJSON_IsNumber(z) || z->valuedouble < 0 || z->valuedouble > 255) return "boot writes are numbers from 0 to 255 (write 0x34 as 52)"; b[i] = (uint8_t)z->valuedouble; }
        const char *no = hana_i2c_refuse(hana_hw()->pmu, HANA_S3, HANA_BUS_INSIDE, b[0], b + 1, (size_t)n - 1, pmu_now);
        if (no) return no;
    }
    return NULL;
}
static void apply(const cJSON *o) {
    hana_tune_t t;
    if (read_tune(o, &t)) return;
    s_t = t;
    hana_lcd_look(t.invert, t.bgr, t.turned);
    hana_touch_tune();
    const cJSON *y;
    cJSON_ArrayForEach(y, cJSON_GetObjectItemCaseSensitive(o, "boot")) {
        uint8_t b[17];
        int n = cJSON_GetArraySize(y);
        for (int i = 0; i < n; i++) b[i] = (uint8_t)cJSON_GetArrayItem(y, i)->valuedouble;
        if (!hana_i2c(HANA_BUS_INSIDE, b[0], b + 1, (size_t)n - 1, NULL, 0)) ESP_LOGW(TAG, "boot write to 0x%02x wasn't answered", b[0]);
    }
}
void hana_tune_start(void) {
    s_lock = xSemaphoreCreateMutex();
    char *t = hana_file_read(FILE_NAME, NULL);
    s_kept = t ? cJSON_Parse(t) : NULL;
    free(t);
    if (!cJSON_IsObject(s_kept)) { cJSON_Delete(s_kept); s_kept = cJSON_CreateObject(); }
    s_now = cJSON_Duplicate(s_kept, true);
    if (s_now && s_now->child) { apply(s_now); ESP_LOGI(TAG, "hardware corrections are in use"); }
}
static void back(void) {               /* 鍵の中で: 残してあるものに戻す */
    cJSON_Delete(s_now);
    s_now = cJSON_Duplicate(s_kept, true);
    s_until = 0;
    apply(s_now);
}
void hana_tune_tick(void) {
    if (!s_until || esp_timer_get_time() / 1000 < s_until) return;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (s_until) { ESP_LOGW(TAG, "nobody kept the new hardware settings: taking them back"); back(); s_reverted = true; }
    xSemaphoreGive(s_lock);
}

/* ---- 点検 ---- */

static cJSON *line(cJSON *o, const char *part, bool ok, const char *fmt, ...) __attribute__((format(printf, 4, 5)));
static cJSON *line(cJSON *o, const char *part, bool ok, const char *fmt, ...) {
    char b[240];
    int n = snprintf(b, sizeof(b), "%s", ok ? "ok: " : "PROBLEM: ");
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b + n, sizeof(b) - (size_t)n, fmt, ap);
    va_end(ap);
    return cJSON_AddStringToObject(o, part, b);
}
static float spread(void) {            /* 直近 0.5 秒の、加速度のばらつき（mg） */
    static EXT_RAM_BSS_ATTR float a[3][50];
    float worst = 0;
    int n = hana_motion(50, a[0], a[1], a[2]);
    for (int k = 0; k < 3; k++) {
        float m = 0, s = 0;
        for (int i = 0; i < n; i++) m += a[k][i] / (float)n;
        for (int i = 0; i < n; i++) s += (a[k][i] - m) * (a[k][i] - m);
        s = n ? sqrtf(s / (float)n) * 1000 : 0;
        if (s > worst) worst = s;
    }
    return worst;
}
static void wait(int ms) { vTaskDelay(pdMS_TO_TICKS(ms)); }

static cJSON *check(void) {
    cJSON *o = cJSON_CreateObject();
    const hana_hw_t *h = hana_hw();
    uint32_t flash = 0;
    esp_flash_get_size(NULL, &flash);
    size_t ps = esp_psram_get_size();
    line(o, "memory", ps >= 4 * 1024 * 1024 && flash >= 16 * 1024 * 1024, "%u MB flash, %u MB PSRAM, %u KB of it free", (unsigned)(flash >> 20), (unsigned)(ps >> 20), (unsigned)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024));
    bool usb = false;
    int pct = -1, mv = hana_hw_battery_mv();
    hana_board_power(&usb, &pct);
    line(o, "power", h->pmu != HANA_PMU_NONE, "%s, %s, battery %d mV (%d%%)", hana_hw_part(0x34), usb ? "on USB power" : "on battery", mv, pct);
    if (h->rtc) {
        uint8_t reg = 2, a = 0, b = 0;
        hana_i2c(HANA_BUS_INSIDE, 0x51, &reg, 1, &a, 1);
        wait(1150);
        hana_i2c(HANA_BUS_INSIDE, 0x51, &reg, 1, &b, 1);
        line(o, "clock", ((a ^ b) & 0x7f) != 0 && !(b & 0x80), b & 0x80 ? "it lost its power and doesn't know the time" : (a ^ b) & 0x7f ? "it runs" : "it stands still");
    } else line(o, "clock", false, "no clock chip answers at 0x51: the time comes from the phone only");
    const char *panel = hana_lcd_name();
    if (panel) line(o, "screen", true, "the panel answered at start-up (%s). Whether the picture looks right only a person can tell", panel);
    else cJSON_AddStringToObject(o, "screen", "not known: the panel didn't answer at start-up, though many still show a picture. Ask the user whether it looks right");
    if (h->touch_at) {
        uint8_t reg = 0xA3, id = 0;
        bool ok = hana_i2c(HANA_BUS_INSIDE, h->touch_at, &reg, 1, &id, 1);
        line(o, "touch", ok, ok ? "chip 0x%02x answers. To test it, ask the user to touch the four corners and read hana.hardware's last_touch" : "it stopped answering (0x%02x)", id);
    } else line(o, "touch", false, "no touch chip answers. Without one a program can stand in: hw.provide('touch', ...)");
    float g[3] = {0}, calm = 0;
    if (h->imu == HANA_IMU_NONE) line(o, "motion", false, "no motion sensor was recognised. If the scan shows one, a program can read it: hw.provide('accel', ...)");
    else {
        for (int i = 0; i < 12; i++) { spread(); wait(100); }       /* 使い始めは空なので、ためる */
        calm = spread();
        hana_accel(g);
        float all = sqrtf(g[0] * g[0] + g[1] * g[1] + g[2] * g[2]);
        line(o, "motion", all > 0.8f && all < 1.2f, "%.2f g in all (x %.2f, y %.2f, z %.2f; should be 1), trembling %.1f mg", (double)all, (double)g[0], (double)g[1], (double)g[2], (double)calm);
        if (h->vibration) {
            hana_vibrate(900);
            wait(750);
            float shake = spread();
            wait(500);
            line(o, "vibration", shake > calm * 5 + 10, "the motion sensor feels the motor: %.0f mg against %.1f at rest", (double)shake, (double)calm);
        }
        float tone, still;
        int hz = 0;
        if (hana_feel_tone(&still, &tone, &hz)) line(o, "speaker", tone > still * 2.5f + 0.4f, "the motion sensor feels a %d Hz tone: %.1f mg against %.1f at rest%s", hz, (double)tone, (double)still, tone > still * 2.5f + 0.4f ? "" : ". Something soft under the gadget can hide it: ask the user whether they heard a beep");
    }
    int rms = 0, peak = 0, dc = 0;
    if (!h->mic) cJSON_AddStringToObject(o, "microphone", "none in this model: the user can't talk to it");
    else if (!hana_mic_check(700, &rms, &peak, &dc)) line(o, "microphone", false, "it couldn't be opened (is the user talking to you right now?)");
    else line(o, "microphone", rms > 0 && peak < 32000, rms ? "it hears the room: level %d, loudest %d of 32767" : "only silence: %d %d", rms, peak);
    uint8_t seen[24];
    int n = hana_i2c_scan(HANA_BUS_A, seen, sizeof(seen));
    char b[200] = "nothing plugged in that answers";
    if (n == HANA_I2C_TAKEN) strlcpy(b, "a satellite receiver is plugged in and working: see satellite_receiver in hana.hardware without parameters", sizeof(b));
    for (int i = 0, k = 0; i < n && k < (int)sizeof(b) - 8; i++) k += snprintf(b + k, sizeof(b) - (size_t)k, "%s0x%02x", i ? ", " : "answers at ", seen[i]);
    cJSON_AddStringToObject(o, "red_socket_port_A", b);
    return o;
}

/* ---- 命令 ---- */

static cJSON *answer(bool ok, cJSON *p, const char *why) {
    cJSON *r = cJSON_CreateObject();
    cJSON_AddBoolToObject(r, "ok", ok);
    if (ok) cJSON_AddItemToObject(r, "payload", p); else cJSON_AddStringToObject(cJSON_AddObjectToObject(r, "error"), "message", why);
    return r;
}
static void state_to(cJSON *o) {
    cJSON_AddItemToObject(o, "settings", cJSON_Duplicate(s_now, true));
    if (s_until) { cJSON_AddNumberToObject(o, "goes_back_in_s", (int)((s_until - esp_timer_get_time() / 1000) / 1000)); cJSON_AddItemToObject(o, "kept_before", cJSON_Duplicate(s_kept, true)); }
    if (s_reverted) { cJSON_AddStringToObject(o, "note", "the last change was taken back after 60 seconds, because nobody called action keep"); s_reverted = false; }
}
cJSON *hana_hardware(const cJSON *a) {
    const char *act = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(a, "action"));
    const cJSON *set = cJSON_GetObjectItemCaseSensitive(a, "set");
    cJSON *own = cJSON_IsString(set) ? cJSON_Parse(set->valuestring) : NULL, *o;   /* 文字で送ってくることもある */
    if (own) set = own;
    if (act && strcmp(act, "test") == 0) { cJSON_Delete(own); return answer(true, check(), NULL); }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    cJSON *r = NULL;
    if (set || (act && strcmp(act, "reset") == 0)) {
        cJSON *next = set ? cJSON_Duplicate(s_now, true) : cJSON_CreateObject();
        const cJSON *x, *y;
        if (set && !cJSON_IsObject(set)) r = answer(false, NULL, "set must be an object, e.g. {\"screen\": {\"swap_colors\": true}}");
        else if (set) cJSON_ArrayForEach(x, set) {       /* 書いてある所だけ変える。null で元の値に */
            if (cJSON_IsNull(x) || !cJSON_IsObject(x)) { cJSON_DeleteItemFromObjectCaseSensitive(next, x->string); if (!cJSON_IsNull(x)) cJSON_AddItemToObject(next, x->string, cJSON_Duplicate(x, true)); continue; }
            cJSON *in = cJSON_GetObjectItemCaseSensitive(next, x->string);
            if (!cJSON_IsObject(in)) { cJSON_DeleteItemFromObjectCaseSensitive(next, x->string); in = cJSON_AddObjectToObject(next, x->string); }
            cJSON_ArrayForEach(y, x) { cJSON_DeleteItemFromObjectCaseSensitive(in, y->string); if (!cJSON_IsNull(y)) cJSON_AddItemToObject(in, y->string, cJSON_Duplicate(y, true)); }
        }
        hana_tune_t t;
        const char *bad = r ? NULL : read_tune(next, &t);
        if (bad) r = answer(false, NULL, bad);
        if (r) cJSON_Delete(next);
        else {
            cJSON_Delete(s_now);
            s_now = next;
            s_until = esp_timer_get_time() / 1000 + TRY_MS;
            s_reverted = false;
            apply(s_now);
            state_to(o = cJSON_CreateObject());
            cJSON_AddStringToObject(o, "next", "it is on now, for 60 seconds. Ask the user whether it is right; then call action keep. Without that everything goes back by itself, so a change that spoils the screen does no harm");
            r = answer(true, o, NULL);
        }
    } else if (act && strcmp(act, "keep") == 0) {
        char *t = cJSON_PrintUnformatted(s_now);
        if (!s_until) r = answer(false, NULL, s_reverted ? "too late: the change was already taken back after 60 seconds. Set it again, then keep" : "there is nothing on trial");
        else if (!t || !hana_file_write(FILE_NAME, t, strlen(t))) r = answer(false, NULL, "the storage is full");
        else { cJSON_Delete(s_kept); s_kept = cJSON_Duplicate(s_now, true); s_until = 0; state_to(o = cJSON_CreateObject()); r = answer(true, o, NULL); }
        cJSON_free(t);
    } else if (act && strcmp(act, "undo") == 0) { back(); state_to(o = cJSON_CreateObject()); r = answer(true, o, NULL); }
    else if (act && *act && strcmp(act, "info") != 0) r = answer(false, NULL, "action must be test, keep, undo or reset; or give set; or nothing, to see what there is");
    else {
        const hana_hw_t *h = hana_hw();
        o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "board", h->name);
        uint8_t seen[24];
        int n = hana_i2c_scan(HANA_BUS_INSIDE, seen, sizeof(seen));
        cJSON *p = cJSON_AddObjectToObject(o, "parts");
        for (int i = 0; i < n; i++) { char k[8]; const char *w = hana_hw_part(seen[i]); snprintf(k, sizeof(k), "0x%02x", seen[i]); cJSON_AddStringToObject(p, k, w ? w : "unknown: look it up"); }
        n = hana_i2c_scan(HANA_BUS_A, seen, sizeof(seen));
        p = cJSON_AddArrayToObject(o, "plugged_into_port_A");
        for (int i = 0; i < n; i++) { char k[8]; snprintf(k, sizeof(k), "0x%02x", seen[i]); cJSON_AddItemToArray(p, cJSON_CreateString(k)); }
        char gps[230];
        hana_gps_look();
        hana_fix_t f;
        for (int i = 0; i < 60 && hana_gps_looking(); i++) vTaskDelay(pdMS_TO_TICKS(250));
        for (int i = 0; i < 10 && hana_gps_found() && !hana_gps_now(&f); i++) vTaskDelay(pdMS_TO_TICKS(250));      /* 見つけたばかり: 次の 1 秒の報告を待つ */
        hana_gps_words(gps, sizeof(gps));
        cJSON_AddStringToObject(o, "satellite_receiver", gps);
        int x, y, ago = hana_touch_last(&x, &y);
        if (ago >= 0) { p = cJSON_AddObjectToObject(o, "last_touch"); cJSON_AddNumberToObject(p, "x", x); cJSON_AddNumberToObject(p, "y", y); cJSON_AddNumberToObject(p, "seconds_ago", ago); }
        state_to(o);
        cJSON_AddStringToObject(o, "read_first", "workspace/hana-log/HARDWARE.md");
        r = answer(true, o, NULL);
    }
    xSemaphoreGive(s_lock);
    cJSON_Delete(own);
    return r;
}
