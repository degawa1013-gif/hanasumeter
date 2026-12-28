/* SPDX-License-Identifier: MIT
 * 届いたプログラムを、本番に出す前に試す。いろいろな場面（走行・充電・値なし…）で動かし、間違いと読みにくさを探す。
 * 試しの間、操作（音・記録・話しかけるなど）は本当には行わず、何をしようとしたかだけを書き残す。 */
#pragma once
#include "canvas_js.h"
#include "canvas_png.h"
#include "canvas_shared.h"

typedef struct { const char *name; int burst, every_ms; } ctry_limit_t;   /* 操作の歩合: 続けて burst 回まで。そのあとは every_ms ごとに 1 回ぶん戻る */
typedef struct { const char *name; const uint8_t *data; size_t len; const char *why; } ctry_asset_t;   /* data が NULL: 読めなかった（why） */

typedef struct {
    cjs_host_t host;                                        /* car などは本番と同じ口。時計・保存・操作・読み取りは、中で差し替える */
    void (*scene)(void *arg, int scene, int64_t ms);        /* 場面と、その中の時刻（ms）にする */
    const char *const *scenes;                              /* 名前。1 つ目が絵になる。NULL で終わり */
    int first;                                              /* scenes[0] を何番の場面として呼ぶか */
    /* 生の読み取りの見本。バイト数、-1: 見本が無い、-2: 許されていない（*why） */
    int (*raw)(void *arg, const char *ecu, const char *request, uint8_t *out, int cap, const char **why);
    c2d_image_t *(*decode)(const uint8_t *d, size_t len);
    const ctry_asset_t *assets; int asset_count;            /* 先に取り寄せた絵や文書 */
    bool background;                                        /* 裏のプログラム: 絵の点検はしない */
    size_t memory;
    int run_ms;                                             /* 1 つ目の場面を動かす時間（早回しの時計で）。0: おまかせ（with の操作が済むまで） */
    int64_t (*wall)(void *arg, int scene);                  /* その場面の始まりの時刻（1970 年からの ms）。NULL か 0: いま */
    const char *with;                                       /* 差し替える値（JSON）。prelude.js を見る */
    const char *kept;                                       /* 1 つ目の場面で使う localStorage（いま残っているもの）。ほかの場面は空から。NULL 可 */
    const csh_t *shared;                                    /* shared の始めの中身。NULL 可 */
    bool all;                                               /* すべての場面の絵を、小さくして 1 枚に並べる（ctry_png の sheet） */
    int frames, every_ms;                                   /* または、1 つ目の場面をこの間隔で何枚か並べる */
    const ctry_limit_t *limits;                             /* 本体が断る操作の回数。name が NULL で終わり。NULL 可 */
    int64_t (*us)(void);                                    /* 本体なら、細かい時計。1 コマの時間と、その内訳を speed に書く。NULL 可 */
} ctry_in_t;

typedef struct {
    bool ok;
    cjs_error_t err;
    const char *scene;          /* 間違いが出た場面 */
    char *notes;                /* 気づいたこと。1 行に 1 つ（英語） */
    char *said;                 /* console.log の中身 */
    char *did;                  /* しようとした操作。1 行に 1 つ */
    char *wanted;               /* 欲しがった絵や文書。1 行に 1 つ */
    char *shared;               /* 1 つ目の場面のあとの shared（1 行に 1 つ: 名前 = 値） */
    uint64_t used; uint32_t lists;
    int moves, draw_ms, paint_ms, ops;
    size_t bytes;
    bool touch;
    char speed[300];            /* 1 コマに何がどれだけかかるか。自分で動き続ける画面のときだけ */
    float text_min, text_max;   /* 見えている文字の大きさ（画素）。0: 文字なし */
    cpic_t *picture;            /* 1 つ目の場面の、終わりの絵。すぐ png にして捨てる（場所が無くてできなければ、残す） */
    uint8_t *png; size_t png_len;
    cpic_t **cell; int cells, columns;       /* 並べた絵の 1 コマずつ。NULL: なし */
} ctry_t;

void ctry_run(const ctry_in_t *in, const char *src, size_t len, int w, int h, ctry_t *out);
/* 絵（sheet: 並べたほう）を PNG に。無いか、場所が足りなければ NULL。全画面の絵は 1 度だけ渡せる */
uint8_t *ctry_png(ctry_t *t, bool sheet, size_t *len, void *(*re)(void *, size_t));
void ctry_free(ctry_t *t);
