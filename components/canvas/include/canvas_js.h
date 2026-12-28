/* SPDX-License-Identifier: MIT
 * プログラム（JavaScript）を動かす。1 つのプログラム = 1 つの cjs_t。別のタスクから同時に呼ばない。
 * 画面のプログラムも、裏で動くプログラムも同じ。裏のものは、描いても誰も見ないだけ。 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "canvas2d.h"

typedef enum { CJS_NUMBER, CJS_TEXT, CJS_FLAG } cjs_kind_t;
typedef struct { const char *key; cjs_kind_t kind; const char *about; } cjs_field_t;
typedef struct { float t, v, lo, hi; } cjs_point_t;

/* 本体側の口。どれも画面のタスクから呼ばれる。 */
typedef struct {
    void *arg;
    bool trial;                             /* 試し描き: 間違いを詳しく知らせる */
    bool background;                        /* 裏で動くプログラム: update() が本体から呼ばれる */
    int64_t (*now_ms)(void *arg);           /* プログラムから見える時計（試し描きでは早回し） */
    int64_t (*real_ms)(void *arg);          /* 動かし過ぎを止めるための、本当の時計 */
    int64_t (*wall_ms)(void *arg);          /* Date から見える時刻（1970 年からの ms）。NULL: 本当の時刻 */
    const char *with;                       /* 試し描きで差し替える値（JSON）。NULL 可 */
    /* car.◯◯ の一覧と値。数はまだ読めていなければ NaN */
    const cjs_field_t *fields;
    int field_count;
    double (*number)(void *arg, int field);
    const char *(*text)(void *arg, int field);
    int (*list)(void *arg, const char *key, double *out, int cap);                       /* car.temps・car.cellMv など。数を返す。-1: そんな一覧は無い */
    const char *const *lists;                                                            /* 一覧の名前。NULL で終わり */
    int (*history)(void *arg, const char *key, double seconds, cjs_point_t *out, int cap);  /* -1: そんな値は無い */
    int (*trip)(void *arg, const char *const **keys, double *out, int cap);              /* 走行の集計 */
    /* car.get('名前')。数（1 つなら 1、一覧ならその数）、0: まだ読めていない（一覧なら -2）、-1: 知らない名前（*why）。max_age_s 0: 古い値でもよい。NULL 可 */
    int (*signal)(void *arg, const char *name, double max_age_s, double *out, int cap, const char **why);
    bool (*has)(void *arg, const char *name);                                            /* car.has('名前'): この車で読める値か。NULL 可（どれも読める） */
    const char *(*info)(void *arg, int i);                                               /* car.info: 0 id, 1 words, 2 kind, 3 language (ja, en), 4 km or mi, 5 C or F。NULL 可 */
    char *(*data)(void *arg);                                                            /* Muse が置いたデータ（JSON）。c2d_free_mem する。NULL 可 */
    void (*act)(void *arg, const char *name, const char *json);                          /* hana.beep() など */
    void (*log)(void *arg, const char *level, const char *text);
    char *(*load)(void *arg);                                                            /* localStorage。c2d_free_mem する */
    void (*save)(void *arg, const char *json);
    int (*file)(void *arg, const char *name, bool image);                                /* 絵か文書を読み始める。番号（1 以上）。あとで cjs_image() か cjs_file() */
    /* 車への生の読み取り（読むだけの要求しか通さないのは本体側の責任）。every_s 0: 1 回。番号（1 以上）か、0 と理由。結果は cjs_raw() */
    int (*raw)(void *arg, const char *ecu, const char *request, double every_s, const char **why);
    void (*raw_stop)(void *arg, int id);
    /* プログラムどうしで分け合う値。kind 0: 無い / 1: 数 / 2: JSON（*text は c2d_free_mem する） */
    int (*shared_get)(void *arg, const char *key, double *num, char **text);
    bool (*shared_set)(void *arg, const char *key, int kind, double num, const char *text);   /* kind 0: 消す。いっぱいなら false */
    int (*shared_key)(void *arg, int i, char *out, int cap);                             /* i 番目の名前の長さ。0: もう無い */
    double (*device)(void *arg, const char *key);                                        /* battery usb ax ay az volume brightness uptime */
    int (*motion)(void *arg, int n, float *x, float *y, float *z, double *hz);           /* 細かい加速度。新しい n 個を古い順に。入れた数。NULL 可 */
    /* pins and parts (hw). op: info scan read write mode set get analog pwm leds open send take close give, and for a rehearsal may peek try hear (hana_prog.c, h_hw). Returns how much is in out, or -1 and why. NULL: there are no parts (a PC) */
    int (*hw)(void *arg, const char *op, int a, int b, int c, const uint8_t *in, size_t n, uint8_t *out, size_t cap, const char **why);
    bool (*page)(void *arg, int i, char *out, size_t cap);                               /* 左から i 番目の画面の名前。-1: いま見えているもの。無ければ false。NULL 可 */
} cjs_host_t;

typedef struct {
    char text[240];
    int line, column;       /* 0: 分からない */
    char code[120];         /* その行 */
    bool timeout, memory;
} cjs_error_t;

/* 起動のはじめに 1 度: JavaScript の値を置く所を取っておく（canvas_pool.c） */
void canvas_reserve(size_t bytes);
void canvas_reserved(size_t *spare, size_t *largest);   /* そのうち空いている分 */
void *canvas_borrow(size_t n);                          /* そこから、ひととき借りる。足りなければふつうの所から */
void canvas_return(void *p);

typedef struct cjs cjs_t;
cjs_t *cjs_new(const cjs_host_t *host, int w, int h, size_t memory);
void cjs_free(cjs_t *j);
/* 読み込んで 1 回描く。HTML なら <script> の中身だけを使う。 */
bool cjs_load(cjs_t *j, const char *src, size_t len, cjs_error_t *err);
/* 時間を進める。fresh: 値が変わった（draw() を呼ぶ）。next_ms: 次に呼んでほしいまでの時間（-1: 用なし）。 */
bool cjs_tick(cjs_t *j, bool fresh, int *next_ms, cjs_error_t *err);
/* 触った。kind: "down" "move" "up" "tap"。taken: プログラムが受け取った。 */
bool cjs_touch(cjs_t *j, const char *kind, int x, int y, bool *taken, cjs_error_t *err);
bool cjs_event(cjs_t *j, const char *type, cjs_error_t *err);        /* "data" */
bool cjs_raw(cjs_t *j, int id, const uint8_t *d, int n, const char *why, cjs_error_t *err);   /* 生の返事。n < 0: だめだった理由 why */
bool cjs_file(cjs_t *j, int id, const char *text, size_t len, const char *why, cjs_error_t *err);
bool cjs_image(cjs_t *j, int id, c2d_image_t *im, cjs_error_t *err); /* 絵が届いた（im は中で参照を持つ）。NULL: 読めなかった */
int cjs_least(cjs_t *j);        /* 試し描き: 予定の操作（with の taps など）が済むまでの ms */
bool cjs_wants_touch(cjs_t *j);
bool cjs_wants_drag(cjs_t *j);  /* 指の動き（pointermove など）を受け取る */
int cjs_moves(cjs_t *j);        /* 何で動き続けるか。0: もう動かない / 1: draw()・update() / 2: requestAnimationFrame / 3: タイマー / 4: 合図・生の読み取り */
int cjs_undrawn(cjs_t *j, const char **what, int *line);             /* 座標が数でなくて描かれなかった回数。はじめての命令と行 */
c2d_t *cjs_canvas(cjs_t *j);
void cjs_screen(cjs_t *j, uint16_t *fb, int stride);                 /* 今の画面。ほかのプログラムに渡す前に NULL にする。返してもらったら c2d_dirty() も */
/* 使った値の印（fields の番号のビット）と、一覧（lists の番号のビット）。読むと消える。 */
uint64_t cjs_used(cjs_t *j, uint32_t *lists);
size_t cjs_memory(cjs_t *j);
