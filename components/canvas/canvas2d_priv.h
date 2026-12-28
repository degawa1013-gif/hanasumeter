/* SPDX-License-Identifier: MIT */
#pragma once
#include "canvas2d.h"
#include "canvas_port.h"

/* 一覧の 1 つ: 見出し 6 語 ＋ 中身。
 *   0 中身の印（hash） / 1 語数・種類 / 2,3 触る範囲 / 4 切り抜きの道 / 5 透け具合・重ね方・印 */
#define C2D_HEAD 6
#define C2D_CLIPS 64
#define C2D_GLYPH_MAX 150   /* これより大きい字は型を作らず、輪郭から塗る */
enum { C2D_OP_RECT = 1, C2D_OP_CLEAR, C2D_OP_PATH, C2D_OP_TEXT, C2D_OP_IMAGE, C2D_OP_SHADOW, C2D_OP_CLIP, C2D_OP_NOTE };
/* NOTE の中身: 字の大きさ（float）・色・切り抜く前の四角 2 語・（文字のバイト数 << 1 | 無い字がある）・文字 */
enum { C2D_F_KIND = 3, C2D_F_GRAD = 4, C2D_F_COVER = 8, C2D_F_LINE = 16, C2D_F_WORD = 32 };   /* LINE: 線（stroke）、WORD: 輪郭から塗る字。どちらも c2d_cost の名前のため */

typedef struct { uint32_t n : 31, closed : 1; } c2d_run_t;
typedef struct { c2d_pt_t *p; int n, cap; c2d_run_t *len; int lines, len_cap; bool bad; } c2d_poly_t;   /* 折れ線の束 */
typedef struct {
    uint32_t *w; uint32_t n; int cap;
    uint32_t *at; int count, at_cap;                       /* 描く順の場所（切り抜きの道は含まない） */
    struct { uint32_t hash, at; } clip[C2D_CLIPS]; int clips;
    c2d_image_t **image; int images, image_cap;            /* 使っている絵 */
} c2d_list_t;

struct c2d {
    int w, h;
    c2d_state_t *st;
    int depth, st_cap, lost_saves;
    c2d_poly_t path, out, tmp;
    c2d_list_t now, shown;
    bool whole;            /* shown だけから、今の絵を作り直せる */
    bool fb_ok;            /* 画面用のメモリに、今の絵が入っている */
    bool base_fb;          /* shown は、画面用のメモリにある絵への描き足し */
    uint8_t overflow;      /* 捨てたものがある。1: 量が多すぎた、2: メモリが足りなかった */
    uint32_t serial, baked_serial;
    c2d_image_t *baked;    /* 別紙を絵にしたもの */
    bool notes, sheet;     /* sheet: 別紙 */
    /* 描き足しが長く続くと、一覧が長くなって重くなる。そのときは一覧をやめて、それまでの絵の上にじかに重ねていく。
     *   用紙: 絵は fb（画面用のメモリ）そのもの。low に、16 ビット色で落ちる分を 1 画素 8 ビットで持つ（薄い色を何度も重ねても濁らない）
     *   別紙: deep。上の 8 ビットが透け具合、下はそれを掛けた 24 ビット色 */
    uint16_t *fb; int stride;
    uint8_t *low;          /* NULL: 一覧だけで足りている */
    uint8_t *veil;         /* low がある間の、1 画素 8 ビットの透け具合。NULL: どこも透けていない（たいていはこれ） */
    uint16_t *saved;       /* fb をほかの用紙に貸している間の、fb の写し */
    uint32_t *deep;
    int left; bool behind; /* commit で返した四角のうち、まだ塗られていない数 / 塗られないまま次のコマになった */
    c2d_box_t spill;       /* もう fb に塗ってあって、次の commit で知らせる範囲 */
    uint8_t mark;          /* 次の形に付ける印（C2D_F_LINE・C2D_F_WORD） */
    bool rebase;           /* 次の commit で一覧をやめる（今の画面の写しを使ったので、一覧に写しがたまらないように） */
};
#define C2D_DITHER 0x01000000u

/* canvas_paint.c */
/* 一覧を、under（deep の形。NULL: 何も無い）の上に塗る。out: 透け具合つきの絵、deep: deep の形（under と同じ場所でよい）。どちらか NULL 可 */
bool c2d_bake(const c2d_list_t *l, int w, int h, const uint32_t *under, c2d_image_t *out, uint32_t *deep);
bool c2d_bake_solid(const c2d_list_t *l, c2d_image_t *out);   /* どこも透けない一覧を、透け具合の表の無い絵に。速い */
/* 用紙の fb と low（と、あれば veil）に、じかに重ねる。*thin: 塗った範囲に、まだ透けた所がある */
bool c2d_render(const c2d_list_t *l, int w, int h, c2d_box_t box, uint16_t *fb, int stride, uint8_t *low, uint8_t *veil, bool *thin);
bool c2d_veil(const c2d_list_t *l, int w, int h, uint8_t *out);   /* まっさらな紙に一覧を描いたときの透け具合。どこも透けないなら false */
void c2d_poly_mask(const c2d_poly_t *q, c2d_box_t box, uint8_t *out);   /* 折れ線の束の濃さを box の紙に */
void c2d_paint_drop_cache(void);

/* canvas2d.c: 字 1 つの型。c2d_free_mem する。何も描かない字なら NULL で box が空 */
uint8_t *c2d_glyph_mask(uint32_t id, uint32_t look, float px, float shift, c2d_box_t *box);
