/* SPDX-License-Identifier: MIT
 * 全部読む係（hana_all.c）を、実車で答えた番号（標準入力）を持つ偽の車と、早回しの時計で動かす。使い方: all <場面> [1 件の時間 ms]。最後に JSON */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "hana_all.h"

typedef struct { char ecu[4], req[8]; uint8_t d[700]; int n; long asked; int64_t last, worst; } ans_t;
static ans_t A[700];
static int an;
static ans_t *ans(const char *e, const char *q) { for (int i = 0; i < an; i++) if (!strcmp(A[i].ecu, e) && !strcmp(A[i].req, q)) return &A[i]; return NULL; }
static hana_num_t N[HANA_NUMS];
static hana_all_t a;

int main(int argc, char **argv) {
    const char *mode = argc > 1 ? argv[1] : "drive";
    int step = argc > 2 ? atoi(argv[2]) : 70;
    char l[1600];
    while (fgets(l, sizeof(l), stdin)) {
        ans_t *x = &A[an];
        char h[1500];
        if (sscanf(l, "%3s %7s %1499s", x->ecu, x->req, h) != 3) continue;
        for (x->n = 0; h[x->n * 2]; x->n++) { unsigned b; sscanf(h + x->n * 2, "%2x", &b); x->d[x->n] = (uint8_t)b; }
        an++;
    }
    hana_all_begin(&a, N);
    int listed = a.count, open = 0;                                        /* open: いつでも読んでよい番号のうち、車が答えるもの */
    for (int i = 0; i < an; i++) { const hana_ecu_t *e = hana_ecu(A[i].ecu); open += e && e->rule == HANA_ECU_FREE; }
    if (!strcmp(mode, "decode")) {                     /* 名前の値を全部 */
        for (int i = 0; i < an; i++) { hana_num_t *m = hana_all_find(&a, A[i].ecu, A[i].req); if (m) hana_all_got(&a, m, HANA_GOT, A[i].d, A[i].n, 1000); }
        printf("{");
        for (int i = 0; i < HANA_SIGNAL_COUNT; i++) {
            const hana_sig_t *s = &HANA_SIGNALS[i];
            hana_num_t *m = hana_all_find(&a, s->ecu, s->req);
            double v[128];
            int n = m && m->n ? hana_all_value(&a, s, m, v, 128) : 0;
            printf("%s\"%s\": [", i ? ", " : "", s->name);
            for (int k = 0; k < n; k++) { if (isnan(v[k])) printf("%snull", k ? "," : ""); else printf("%s%.7g", k ? "," : "", v[k]); }
            printf("]");
        }
        printf("}\n");
        return 0;
    }
    if (!strcmp(mode, "other")) { a.count = 0; hana_all_maps(&a); }     /* 別の年式: 一覧が無く、対応表の場所だけを知っている */
    int64_t t = 1000;
    long reads = 0, wrong = 0, unproven = 0, switches = 0, idle = 0, never = 0, maps = 0;
    bool parked = strcmp(mode, "drive") != 0 && strcmp(mode, "busy") != 0;
    const hana_ecu_t *last = NULL;
    int64_t learned = 0, end = 1000 + (int64_t)3600 * 1000;
    /* busy: 走行中で、番号の 3 つに 1 つが見るたびに変わる（実車の走行で約 110）。画面が 4 つの値を細かく欲しがっている */
    static const char *const WANT[4] = {"221305", "221121", "221126", "221103"};
    const char *of[4] = {"797", "784", "784", "797"};
    int64_t w_last[4] = {0}, w_worst = 0; long w_n = 0;
    if (!parked) { for (int i = 0; i < an; i++) { hana_num_t *m = hana_all_find(&a, A[i].ecu, A[i].req); if (m && i % 40) { m->state = HANA_NUM_LIVE; a.live++; } } }   /* 前に P で答えたもの。40 に 1 つは未確認 */
    unsigned r = 1;
    int64_t redo = 0, redone = 0;                                          /* 何かの前と後を比べるための、全部の読み直し */
    int left = 0;
    long busy = 0;
    while (t < end) {
        if (!redo && t > 1800000) { redo = t; hana_all_again(&a, t); left = hana_all_left(&a); }
        if (redo && !redone && !hana_all_left(&a)) { redone = t; hana_all_again(&a, 0); }
        if (!strcmp(mode, "shift") && t > 40000) parked = false;           /* 学んでいる途中で走り出す */
        int wait;
        hana_num_t *w = hana_all_find(&a, "740", "221208");                /* 画面がハンドルの角度を欲しがっている */
        if (w) hana_all_want(w, 1000, t);
        for (int i = 0; i < 4 && !strcmp(mode, "busy"); i++) { hana_num_t *q = hana_all_find(&a, of[i], WANT[i]); if (q) hana_all_want(q, 500, t); }
        hana_num_t *m = hana_all_due(&a, t, parked, &wait);
        if (!m) { idle += wait > 0 ? wait : 100; t += wait > 0 ? wait : 100; continue; }
        if (m->ecu->rule == HANA_ECU_PARKED && !parked) wrong++;
        if (m->ecu->rule == HANA_ECU_NEVER) never++;
        if (m->state == HANA_NUM_NEW && !parked) unproven++;
        if (m->map) maps++;
        if (redo && !redone && !strcmp(m->req, "22121A")) busy++;          /* その間も、画面の値は読む */
        if (m->ecu != last) { switches++; t += step; last = m->ecu; }
        t += step;
        reads++;
        ans_t *x = ans(m->ecu->tx, m->req);
        if (!x) { hana_all_got(&a, m, HANA_REFUSED, NULL, 0, t); continue; }
        r = r * 1103515245 + 12345;
        if (r >> 16 & 63) {                                                /* 64 回に 1 回は返事が欠ける */
            if ((!strcmp(x->ecu, "797") && (!strcmp(x->req, "22121A") || !strcmp(x->req, "221254") || !strcmp(x->req, "221255"))) || !strcmp(x->req, "2101")) x->d[x->n - 1]++;     /* よく動くもの */
            else if (!strcmp(mode, "busy") && (x - A) % 3 == 0 && !m->still) x->d[x->n - 1]++;
            for (int i = 0; i < 4 && !strcmp(mode, "busy"); i++) if (!strcmp(x->ecu, of[i]) && !strcmp(x->req, WANT[i])) { if (w_last[i] && t - w_last[i] > w_worst) w_worst = t - w_last[i]; w_last[i] = t; w_n++; }
            hana_all_got(&a, m, HANA_GOT, x->d, x->n, t);
            if (x->asked && t > end / 4 && t - x->last > x->worst) x->worst = t - x->last;
            x->asked++;
            x->last = t;
        } else hana_all_got(&a, m, HANA_NOTHING, NULL, 0, t);
        if (!learned && a.live >= open * 98 / 100) learned = t;
    }
    /* 保存して読み込み直す */
    static char save[HANA_NUMS * HANA_SAVED];
    int len = hana_all_save(&a, save, sizeof(save)), live = a.live, count = a.count;
    static hana_num_t N2[HANA_NUMS];
    hana_all_t b;
    hana_all_begin(&b, N2);
    hana_all_load(&b, save);
    long quiet = 0, missing = 0;
    int64_t worst = 0;
    const char *who = "";
    for (int i = 0; i < an; i++) {
        hana_num_t *m = hana_all_find(&a, A[i].ecu, A[i].req);
        if (!m || m->ecu->rule != HANA_ECU_FREE || m->map) continue;
        if (!A[i].asked) missing++;
        if (m->still || m->least_ms > 60000) continue;                     /* 何分かに 1 回でよいと決めたもの */
        if (A[i].worst > 150000) quiet++;
        if (A[i].worst > worst) { worst = A[i].worst; who = A[i].req; }
    }
    ans_t *sp = ans("797", "22121A"), *b1 = ans("79B", "2101"), *st = ans("740", "221208");
    printf("{\"listed\": %d, \"count\": %d, \"live\": %d, \"live_again\": %d, \"save\": %d, \"reads\": %ld, \"idle_s\": %.0f, \"wrong\": %ld, \"never\": %ld, \"unproven\": %ld, \"maps\": %ld, \"switches\": %ld, \"learned_s\": %.0f, "
           "\"speed_every_s\": %.2f, \"battery_every_s\": %.2f, \"steering\": %ld, \"missing\": %ld, \"rare\": %ld, \"worst_s\": %.0f, \"worst\": \"%s\", \"redo\": %d, \"redo_s\": %.1f, \"meanwhile\": %ld, \"asked_every_s\": %.2f, \"asked_worst_s\": %.1f}\n",
           listed, count, live, b.live, len, reads, idle / 1000.0, wrong, never, unproven, maps, switches, learned / 1000.0, sp && sp->asked ? 3600.0 / sp->asked : -1, b1 && b1->asked ? 3600.0 / b1->asked : -1, st ? st->asked : 0, missing, quiet, worst / 1000.0, who, left, redone ? (redone - redo) / 1000.0 : -1, busy, w_n ? 4 * 3600.0 / (double)w_n : -1, w_worst / 1000.0);
    return 0;
}
