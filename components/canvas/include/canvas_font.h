/* SPDX-License-Identifier: MIT
 * 文字。字の束（fonts/build_fonts.py が作る。読むのは fontpack.c）の輪郭から、好きな大きさ・太さで作る。型（濃さの絵）は作り置きする。 */
#pragma once
#include "canvas2d.h"

typedef struct { int16_t x, y; uint16_t w, h; const uint8_t *a; } font_mask_t;   /* x・y: 基準の点から見た左上 */
/* id: 字の番号・書体（<< 16）・漢字か（<< 22）。tint: 絵文字の色（0: 文字の色で） */
typedef struct { uint32_t id, tint; float x; bool missing; } font_glyph_t;
typedef struct { const char *p; const c2d_font_t *f; float x, spacing; fp_glyph last; uint32_t last_cp; bool first, icons; } font_run_t;

#define FONT_PACK_HEAD 32
size_t font_pack_size(const void *head, size_t len);             /* 先頭 32 バイトから、束の大きさ。違うものなら 0 */
uint32_t font_pack_crc(const void *head);                        /* 33 バイト目から後ろの CRC32 */
bool font_init(const uint8_t *pack, size_t len);                 /* flash に置いたまま使う */
bool font_ready(void);
/* "bold 24px 'Orbitron', sans-serif"。note: 知らない書体だったときなどに、直し方（要らなければ NULL） */
bool font_parse(const char *css, c2d_font_t *out, char *note, size_t note_len);
const char *font_family_name(const c2d_font_t *f);
/* base に、数字の幅をそろえる・小型の大文字・横幅（0: そのまま）を足す */
void font_adjust(c2d_font_t *f, const c2d_font_t *base, bool tabular, bool caps, float stretch);

void font_measure(const c2d_font_t *f, const char *utf8, float spacing, c2d_metrics_t *out);
float font_baseline(const c2d_font_t *f, int base);              /* その揃え方のとき、y に足す量 */
void font_run_begin(font_run_t *r, const c2d_font_t *f, const char *utf8, float spacing);
bool font_run_next(font_run_t *r, font_glyph_t *k);

/* 字の見た目のうち、輪郭に効くものだけを 1 語にしたもの（太さ・斜め・横幅） */
uint32_t font_look(const c2d_font_t *f);
bool font_grid(const c2d_font_t *f);                             /* ドットの書体か（画素にそろえて置く） */
bool font_box(uint32_t id, uint32_t look, float px, c2d_box_t *out);
/* 作り置きの型。sub: 横に sub/4 画素ずらしたもの。次に呼ぶまで有効。 */
const font_mask_t *font_mask(uint32_t id, uint32_t look, float px, int sub);
typedef void (*font_verb_t)(void *arg, int verb, const float *v);
void font_outline(uint32_t id, uint32_t look, float px, font_verb_t cb, void *arg);
void font_frame(void);                                           /* コマごとに呼ぶ: 使っていない型から捨てるため */
size_t font_cache_bytes(void);
