/* SPDX-License-Identifier: MIT
 * 本体フラッシュ（files 領域 4 MB）の待ち行列。
 *   /hana/q/<走行>-<番号>.csv  送るのを待っている
 *   /hana/q/<走行>-<番号>.tmp  書いている途中（電源が切れても、次の起動で送れる状態に直す）
 *   /hana/s/…                  画面のプログラムと絵（hana_file_*。記録があふれても消さない） */
#include "hana.h"

#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "esp_heap_caps.h"
#include "esp_littlefs.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "nvs.h"

static const char *TAG = "hana.store";
#ifndef ROOT                    /* 試験（test/test_store.py）では別の場所 */
#define ROOT "/hana"
#endif
#define DIR_Q ROOT "/q"
#define DIR_S ROOT "/s"
#define PART "files"
#define KEEP_FREE (256 * 1024)
#define FILE_MAX (128 * 1024)     /* 圧縮できなかった生の記録（hana_collect.c の PART_BYTES）も送れるように */

static SemaphoreHandle_t s_lock;
static FILE *s_file;
static char s_base[40];    /* 書いている 1 本（拡張子なし） */
static char s_trip[24];
static int s_no;

static bool ends(const char *s, const char *e) {
    size_t n = strlen(s), k = strlen(e);
    return n > k && strcmp(s + n - k, e) == 0;
}

/* 名前順でいちばん古い 1 本と、数。 */
static int scan(char *oldest, size_t cap) {
    DIR *d = opendir(DIR_Q);
    if (!d) return 0;
    int n = 0;
    if (oldest) oldest[0] = 0;
    for (struct dirent *e; (e = readdir(d));) {
        if (e->d_name[0] == '.' || ends(e->d_name, ".tmp")) continue;
        n++;
        if (oldest && (!oldest[0] || strcmp(e->d_name, oldest) < 0)) snprintf(oldest, cap, "%s", e->d_name);
    }
    closedir(d);
    return n;
}

static bool mount(void) {
    esp_vfs_littlefs_conf_t c = {.base_path = ROOT, .partition_label = PART, .format_if_mount_failed = true};
    return esp_vfs_littlefs_register(&c) == ESP_OK;
}

/* ペアリングの相手が変わると、SDK がこの領域を丸ごと消す（前の持ち主の記録を渡さないため）。
 * 開いたままだと壊れて見えるので、作り直す。鍵を持って呼ぶ。 */
static void check_locked(void) {
    DIR *d = opendir(DIR_Q);
    if (d) { closedir(d); return; }
    ESP_LOGW(TAG, "storage was erased, making it again");
    if (s_file) { fclose(s_file); s_file = NULL; }
    esp_vfs_littlefs_unregister(PART);
    if (mount()) { mkdir(DIR_Q, 0775); mkdir(DIR_S, 0775); }
}

/* 新しい持ち主になった直後の 30 秒ほどは、SDK が裏で前の持ち主の分を消している。その間に書いたものは一緒に消えるので、終わるまで待つ */
void hana_store_settle(void) {
    for (int i = 0; i < 160; i++) {
        nvs_handle_t h;
        uint8_t on = 0;
        if (nvs_open("muse_apps", NVS_READONLY, &h) != ESP_OK) return;
        bool wiping = nvs_get_u8(h, "forget", &on) == ESP_OK && on;      /* SDK の owner_data.c が付ける印 */
        nvs_close(h);
        if (!wiping) return;
        vTaskDelay(pdMS_TO_TICKS(250));
    }
}

bool hana_store_init(void) {
    s_lock = xSemaphoreCreateMutex();
    if (!s_lock || !mount()) {
        ESP_LOGE(TAG, "storage unavailable");
        return false;
    }
    mkdir(DIR_Q, 0775);
    mkdir(DIR_S, 0775);
    for (bool again = true; again;) {   /* 途中で電源が切れた分。1 本直すたびに見直す */
        again = false;
        DIR *d = opendir(DIR_Q);
        if (!d) break;
        char name[64] = "";
        for (struct dirent *e; (e = readdir(d));) {
            if (ends(e->d_name, ".tmp")) { snprintf(name, sizeof(name), "%s", e->d_name); break; }
        }
        closedir(d);
        if (!name[0]) break;
        char from[96], to[96];
        snprintf(from, sizeof(from), DIR_Q "/%s", name);
        snprintf(to, sizeof(to), DIR_Q "/%.*s.csv", (int)(strlen(name) - 4), name);
        again = rename(from, to) == 0;
    }
#if !HANA_BENCH
    for (bool more = true; more;) {     /* 偽の車での長い試験（>hana_fake=2）が残したもの。本番の本体は、送らずに捨てる */
        more = false;
        DIR *d = opendir(DIR_Q);
        char path[600] = "";
        for (struct dirent *e; d && (e = readdir(d));) if (strncmp(e->d_name, "x20", 3) == 0 || strstr(e->d_name, "@x20") || strncmp(e->d_name, "charge-x20", 10) == 0) { snprintf(path, sizeof(path), DIR_Q "/%s", e->d_name); break; }
        if (d) closedir(d);
        if (path[0]) more = unlink(path) == 0;
    }
#endif
    size_t total = 0, used = 0;
    esp_littlefs_info(PART, &total, &used);
    ESP_LOGI(TAG, "storage %u/%u KB, %d waiting", (unsigned)(used / 1024), (unsigned)(total / 1024), scan(NULL, 0));
    return true;
}

/* 捨てる順でいちばん先の 1 本。プログラムの記録（log-<名前>@<時刻>-<番号>.csv）が先で、その中は古い順。走行の記録は、それが無くなってから。 */
static bool least_needed(char *out, size_t cap) {
    DIR *d = opendir(DIR_Q);
    bool log = false;
    out[0] = 0;
    for (struct dirent *e; d && (e = readdir(d));) {
        if (e->d_name[0] == '.' || ends(e->d_name, ".tmp")) continue;
        const char *at = strncmp(e->d_name, "log-", 4) == 0 ? strchr(e->d_name, '@') : NULL, *was = log ? strchr(out, '@') : out;
        if (log && !at) continue;
        if ((at && !log) || !out[0] || strcmp(at ? at : e->d_name, was) < 0) { strlcpy(out, e->d_name, cap); log = at != NULL; }
    }
    if (d) closedir(d);
    return out[0] != 0;
}

/* 空きが少なければ捨てる（新しい記録を優先）。 */
static void make_room(void) {
    size_t total, used;
    char old[64], path[96];
    while (esp_littlefs_info(PART, &total, &used) == ESP_OK && total - used < KEEP_FREE && least_needed(old, sizeof(old))) {
        ESP_LOGW(TAG, "full: dropping %s", old);
        hana_event("storage full: %s was dropped", old);
        snprintf(path, sizeof(path), DIR_Q "/%s", old);
        if (unlink(path) != 0) break;
    }
}

static void close_locked(void) {
    if (!s_file) return;
    fclose(s_file);
    s_file = NULL;
    char from[96], to[96];
    snprintf(from, sizeof(from), DIR_Q "/%s.tmp", s_base);
    snprintf(to, sizeof(to), DIR_Q "/%s.csv", s_base);
    if (rename(from, to) != 0) ESP_LOGE(TAG, "rename: %d", errno);
}

bool hana_store_append(const char *trip, const char *row, size_t len) {
    if (hana_rehearsal() && !hana_soak()) return true;
    if (!s_lock) return false;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    bool ok = false;
    if (s_file && strcmp(trip, s_trip) != 0) close_locked();
    if (!s_file) {
        make_room();
        if (strcmp(trip, s_trip) != 0) s_no = 0;
        snprintf(s_trip, sizeof(s_trip), "%s", trip);
        snprintf(s_base, sizeof(s_base), "%s-%04d", trip, s_no++);
        char path[96];
        snprintf(path, sizeof(path), DIR_Q "/%s.tmp", s_base);
        s_file = fopen(path, "w");
        if (s_file) fputs(HANA_CSV_HEADER, s_file);
    }
    if (s_file) ok = fwrite(row, 1, len, s_file) == len && fflush(s_file) == 0 && fsync(fileno(s_file)) == 0;
    if (!ok) {
        ESP_LOGE(TAG, "write failed: %d", errno);
        hana_event("writing to the storage failed: %d", errno);
        if (s_file) close_locked();
        check_locked();
    }
    xSemaphoreGive(s_lock);
    return ok;
}

void hana_store_close(void) {
    if (!s_lock) return;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    close_locked();
    xSemaphoreGive(s_lock);
}

int hana_store_count(void) {
    if (!s_lock) return 0;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    check_locked();
    int n = scan(NULL, 0);
    xSemaphoreGive(s_lock);
    return n;
}

char *hana_store_newest(void) {
    char last[64] = "", path[96], *buf = NULL;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    DIR *d = opendir(DIR_Q);
    for (struct dirent *e; d && (e = readdir(d));) {
        if (e->d_name[0] != '.' && strcmp(e->d_name, last) > 0) strlcpy(last, e->d_name, sizeof(last));
    }
    if (d) closedir(d);
    snprintf(path, sizeof(path), DIR_Q "/%s", last);
    FILE *f = last[0] ? fopen(path, "r") : NULL;
    if (f && (buf = heap_caps_calloc(1, FILE_MAX + 1, MALLOC_CAP_SPIRAM)) != NULL) buf[fread(buf, 1, FILE_MAX, f)] = 0;
    if (f) fclose(f);
    xSemaphoreGive(s_lock);
    return buf;
}

bool hana_store_put(const char *name, const char *data, size_t len) {
    if (hana_rehearsal() && !hana_soak()) return true;
    if (!s_lock) return false;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    make_room();
    char tmp[96], path[96];
    snprintf(tmp, sizeof(tmp), DIR_Q "/.put");
    snprintf(path, sizeof(path), DIR_Q "/%s", name);
    FILE *f = fopen(tmp, "w");
    bool ok = f && fwrite(data, 1, len, f) == len;
    if (f && fclose(f) != 0) ok = false;
    ok = ok && rename(tmp, path) == 0;
    xSemaphoreGive(s_lock);
    if (!ok) hana_event("%s could not be written", name);
    return ok;
}

bool hana_store_oldest(char *name, size_t cap, char **data, size_t *len) {
    if (!s_lock) return false;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    bool ok = false;
    *data = NULL;
    struct stat st;
    char path[96];
    if (scan(name, cap) > 0) {
        snprintf(path, sizeof(path), DIR_Q "/%s", name);
        if (stat(path, &st) == 0 && st.st_size > 0 && st.st_size <= FILE_MAX) {
            FILE *f = fopen(path, "r");
            *data = heap_caps_malloc((size_t)st.st_size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
            ok = f && *data && fread(*data, 1, (size_t)st.st_size, f) == (size_t)st.st_size;
            *len = (size_t)st.st_size;
            if (f) fclose(f);
        } else {
            hana_event("%s was empty or too big and was dropped", name);
            unlink(path);   /* 空か壊れた 1 本で、後ろを止めない */
        }
    }
    if (!ok) { free(*data); *data = NULL; }
    xSemaphoreGive(s_lock);
    return ok;
}

void hana_store_done(const char *name) {
    char path[96];
    snprintf(path, sizeof(path), DIR_Q "/%s", name);
    xSemaphoreTake(s_lock, portMAX_DELAY);
    unlink(path);
    xSemaphoreGive(s_lock);
}

/* ---- 小さなファイル ---- */

/* 途中で電源が切れても、前の中身か新しい中身のどちらかが残る。 */
bool hana_file_write(const char *name, const void *data, size_t len) {
    if (!s_lock) return false;
    char path[96];
    snprintf(path, sizeof(path), DIR_S "/%s", name);
    xSemaphoreTake(s_lock, portMAX_DELAY);
    check_locked();
    make_room();
    FILE *f = fopen(DIR_S "/.new", "w");
    bool ok = f && fwrite(data, 1, len, f) == len;
    if (f && fclose(f) != 0) ok = false;
    ok = ok && rename(DIR_S "/.new", path) == 0;
    xSemaphoreGive(s_lock);
    if (!ok) ESP_LOGE(TAG, "%s: write failed: %d", name, errno);
    return ok;
}

/* PSRAM に読む。終わりに 0 を付ける。無ければ NULL。free する。 */
char *hana_file_read(const char *name, size_t *len) {
    if (!s_lock) return NULL;
    char path[96], *buf = NULL;
    struct stat st;
    snprintf(path, sizeof(path), DIR_S "/%s", name);
    xSemaphoreTake(s_lock, portMAX_DELAY);
    FILE *f = stat(path, &st) == 0 ? fopen(path, "r") : NULL;
    if (f) {
        size_t n = (size_t)st.st_size;
        buf = heap_caps_malloc(n + 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (buf && fread(buf, 1, n, f) == n) { buf[n] = 0; if (len) *len = n; }
        else { free(buf); buf = NULL; }
        fclose(f);
    }
    xSemaphoreGive(s_lock);
    return buf;
}

bool hana_file_remove(const char *name) {
    if (!s_lock) return false;
    char path[96];
    snprintf(path, sizeof(path), DIR_S "/%s", name);
    xSemaphoreTake(s_lock, portMAX_DELAY);
    bool ok = unlink(path) == 0;
    xSemaphoreGive(s_lock);
    return ok;
}

long hana_file_size(const char *name) {
    struct stat st;
    char path[96];
    if (!s_lock) return -1;
    snprintf(path, sizeof(path), DIR_S "/%s", name);
    xSemaphoreTake(s_lock, portMAX_DELAY);
    long n = stat(path, &st) == 0 ? (long)st.st_size : -1;
    xSemaphoreGive(s_lock);
    return n;
}
/* 名前が prefix で始まるものの大きさの合計（4 KB の区切りで数える）。old: その中で、いちばん前に書いたもの */
size_t hana_file_total(const char *prefix, char *old, size_t cap) {
    size_t sum = 0;
    time_t first = 0;
    if (cap) old[0] = 0;
    if (!s_lock) return 0;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    DIR *d = opendir(DIR_S);
    for (struct dirent *e; d && (e = readdir(d));) {
        struct stat st;
        char path[96];
        if (e->d_name[0] == '.' || (prefix[0] && (strncmp(e->d_name, prefix, strlen(prefix)) != 0 || strchr(e->d_name, '.')))) continue;
        snprintf(path, sizeof(path), DIR_S "/%.80s", e->d_name);
        if (stat(path, &st) != 0) continue;
        sum += ((size_t)st.st_size + 4095) / 4096 * 4096;
        if (cap && (!old[0] || st.st_mtime < first)) { strlcpy(old, e->d_name, cap); first = st.st_mtime; }
    }
    if (d) closedir(d);
    xSemaphoreGive(s_lock);
    return sum;
}

bool hana_file_rename(const char *from, const char *to) {
    if (!s_lock) return false;
    char a[96], b[96];
    snprintf(a, sizeof(a), DIR_S "/%s", from);
    snprintf(b, sizeof(b), DIR_S "/%s", to);
    xSemaphoreTake(s_lock, portMAX_DELAY);
    bool ok = rename(a, b) == 0;
    xSemaphoreGive(s_lock);
    return ok;
}
