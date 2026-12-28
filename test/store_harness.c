/* SPDX-License-Identifier: MIT
 * hana_store.c を PC のフォルダで動かす。大きさは 4 MB（1 ファイルは 4 KB の区切り）とみなす。test_store.py が使う。 */
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "esp_littlefs.h"
#include "hana.h"

bool hana_rehearsal(void) { return false; }
void hana_event(const char *fmt, ...) { (void)fmt; }
static size_t folder(const char *d) {
    size_t b = 0;
    struct stat s;
    DIR *x = opendir(d);
    for (struct dirent *e; x && (e = readdir(x));) {
        char f[600];
        snprintf(f, sizeof(f), "%s/%s", d, e->d_name);
        if (e->d_name[0] != '.' && !stat(f, &s)) b += ((size_t)s.st_size + 4095) / 4096 * 4096;
    }
    if (x) closedir(x);
    return b;
}
int esp_littlefs_info(const char *p, size_t *t, size_t *u) { (void)p; *t = 4 << 20; *u = folder(ROOT "/q") + folder(ROOT "/s"); return 0; }

int main(int argc, char **argv) {
    const char *m = argc > 1 ? argv[1] : "";
    if (!hana_store_init()) return 2;
    if (strcmp(m, "drive") == 0) {             /* drive <時間> <記録するプログラムの数>: 4 秒ごとの行、3 分で 1 ファイル。スマホには届かない */
        int hours = atoi(argv[2]), logs = atoi(argv[3]);
        char row[151], trip[24], name[64], *log = malloc(12600);
        memset(row, '1', 149); row[149] = '\n'; row[150] = 0;
        memset(log, 'x', 12600);
        for (int t = 0; t < hours * 3600; t++) {
            snprintf(trip, sizeof(trip), "20261224-%02d0000", t / 3600);
            if (t % 4 == 0) hana_store_append(trip, row, 150);
            if (t % 180 == 179) hana_store_close();
            for (int k = 0; t % 120 == 60 && k < logs; k++) { snprintf(name, sizeof(name), "log-p%d@20261224-%02d%02d%02d-%d.csv", k, t / 3600, t / 60 % 60, t % 60, t / 120); hana_store_put(name, log, 12600); }
        }
        hana_store_close();
        free(log);
    } else if (strcmp(m, "big") == 0) {        /* 圧縮できなかった生の記録（hana_collect.c の PART_BYTES まで）も、送る番が来る */
        size_t n = (size_t)atoi(argv[2]), len = 0;
        char *b = calloc(1, n), name[64], *data = NULL;
        printf("%d ", hana_store_put("log-raw@20261226-160000-000.csv", b, n));
        printf("%d ", hana_store_oldest(name, sizeof(name), &data, &len));
        printf("%zu\n", len);
        free(data); free(b);
    } else if (strcmp(m, "files") == 0) {      /* 小さなファイルの大きさと、いちばん古いもの */
        char old[64];
        static char b[9000];
        hana_file_write("f-1", b, 9000);
        hana_file_write("f-2", b, 100);
        hana_file_write("main@1.js", b, 5000);
        size_t f = hana_file_total("f-", old, sizeof(old)), all = hana_file_total("", NULL, 0);
        printf("%zu %zu %s %ld %ld\n", f, all, old, hana_file_size("main@1.js"), hana_file_size("none"));
    }
    return 0;
}
