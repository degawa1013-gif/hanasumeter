/* SPDX-License-Identifier: MIT
 * HTML の Canvas 2D と同じ考え方の描画。
 * 描いた内容を一覧（リスト）にため、前のコマの一覧と比べて、変わった所だけを塗り直す。
 * 車にもハードにも JavaScript にも依存しない（PC の見本プログラムと実機で同じものが動く）。 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "fontpack.h"

#define C2D_STOPS 64
#define C2D_DASHES 16
#define C2D_BOXES 8

typedef struct { float a, b, c, d, e, f; } c2d_mat_t;            /* x' = a x + c y + e,  y' = b x + d y + f */
typedef struct { int16_t x0, y0, x1, y1; } c2d_box_t;            /* x1・y1 は含まない */
typedef struct { float x, y; } c2d_pt_t;

typedef enum { C2D_SOLID, C2D_LINEAR, C2D_RADIAL, C2D_CONIC } c2d_kind_t;
typedef enum { C2D_BUTT, C2D_ROUND, C2D_SQUARE } c2d_cap_t;
typedef enum { C2D_MITER, C2D_JOIN_ROUND, C2D_BEVEL } c2d_join_t;
typedef enum { C2D_OVER, C2D_LIGHTER, C2D_MULTIPLY, C2D_SCREEN, C2D_DARKEN, C2D_LIGHTEN, C2D_ERASE, C2D_COPY,       /* ここまでは、不透明な紙の上ならそのまま塗れる */
    C2D_IN, C2D_OUT, C2D_ATOP, C2D_UNDER, C2D_KEEP_IN, C2D_KEEP_ATOP, C2D_XOR,                                     /* 下の透け具合で変わるもの（source-in … xor） */
    C2D_OVERLAY, C2D_DODGE, C2D_BURN, C2D_HARD, C2D_SOFT, C2D_DIFFERENCE, C2D_EXCLUSION, C2D_HUE, C2D_SATURATION, C2D_COLOR, C2D_LUMINOSITY,
    C2D_PUT                                                                                                        /* putImageData: 透け具合ごと置き換える */
} c2d_blend_t;
typedef enum { C2D_ALIGN_LEFT, C2D_ALIGN_CENTER, C2D_ALIGN_RIGHT, C2D_ALIGN_START, C2D_ALIGN_END } c2d_align_t;    /* START・END は、左・右と同じに置く */
typedef enum { C2D_BASE_ALPHABETIC, C2D_BASE_TOP, C2D_BASE_HANGING, C2D_BASE_MIDDLE, C2D_BASE_BOTTOM, C2D_BASE_IDEOGRAPHIC } c2d_base_t;

/* グラデーション。refs が 0 になったら消える。 */
typedef struct {
    int refs;
    uint8_t kind, n;
    float p[6];                                 /* 線: x0 y0 x1 y1 / 円: x0 y0 r0 x1 y1 r1 / 扇: 始まりの角度 x y */
    struct { float at; uint32_t argb; } stop[C2D_STOPS];
} c2d_grad_t;
c2d_grad_t *c2d_grad_new(c2d_kind_t kind, const float p[6]);
bool c2d_grad_stop(c2d_grad_t *g, float at, uint32_t argb);      /* いっぱいなら false */
c2d_grad_t *c2d_grad_ref(c2d_grad_t *g);
void c2d_grad_unref(c2d_grad_t *g);

/* 絵。px は RGB565。alpha が NULL なら不透明。 */
typedef struct {
    int refs;
    uint32_t id;                                /* 中身が変わったら別の番号にする */
    int w, h;
    uint16_t *px;
    uint8_t *alpha;
} c2d_image_t;
c2d_image_t *c2d_image_new(int w, int h, bool alpha);
c2d_image_t *c2d_image_ref(c2d_image_t *im);
void c2d_image_solid(c2d_image_t *im);
void c2d_image_unref(c2d_image_t *im);

typedef struct { fp_font f; uint32_t id; } c2d_font_t;            /* canvas_font.h の font_parse で作る。id: 指定が同じなら同じ値 */

typedef struct {
    c2d_mat_t m;
    uint32_t fill, stroke;                      /* ARGB（掛け算していない色） */
    c2d_grad_t *fill_grad, *stroke_grad;        /* NULL: 単色 */
    float width, miter, dash[C2D_DASHES], dash_off, alpha, spacing, spacing_em;   /* spacing_em: letterSpacing が em のとき、その数 */
    uint8_t ndash, cap, join, blend, align, base;
    bool smooth;                                /* 絵の拡大をなめらかに */
    c2d_font_t font, font_set;                  /* 使うもの / ctx.font で指定されたまま */
    uint8_t digits, caps;                       /* fontVariantNumeric・fontVariantCaps */
    float stretch;                              /* fontStretch。0: ctx.font のまま */
    uint32_t shadow;
    float blur, shadow_x, shadow_y;
    c2d_box_t box;                              /* 切り抜き: 四角 */
    uint32_t clip;                              /* 切り抜き: 道の番号。0: なし */
} c2d_state_t;

/* 道の部品（Path2D）。座標は使うときの変形に従う。 */
typedef struct { int refs; float *v; int n, cap; bool bad; } c2d_path_t;
c2d_path_t *c2d_path_new(void);
c2d_path_t *c2d_path_ref(c2d_path_t *p);
void c2d_path_unref(c2d_path_t *p);
/* 部品への書き足し: 命令の番号と引数 */
enum { C2D_V_MOVE = 1, C2D_V_LINE, C2D_V_QUAD, C2D_V_CUBIC, C2D_V_ARC, C2D_V_ARCTO, C2D_V_ELLIPSE, C2D_V_RECT, C2D_V_ROUND, C2D_V_CLOSE, C2D_V_MATRIX, C2D_V_UNMATRIX };
void c2d_path_add(c2d_path_t *p, int verb, const float *args, int n);
bool c2d_path_svg(c2d_path_t *p, const char *d);                 /* SVG の d。読めた所まで。全部読めたら true */

typedef struct c2d c2d_t;
c2d_t *c2d_new(int w, int h);
void c2d_free(c2d_t *c);
int c2d_width(const c2d_t *c);
int c2d_height(const c2d_t *c);
void c2d_resize(c2d_t *c, int w, int h);                         /* 別紙だけ。中身は消える */
c2d_state_t *c2d_state(c2d_t *c);
bool c2d_save(c2d_t *c);                                         /* 深すぎて覚えられなければ false */
void c2d_restore(c2d_t *c);
void c2d_reset(c2d_t *c);                                        /* 状態を始めに戻す */

void c2d_transform(c2d_t *c, const c2d_mat_t *m);                /* 今の変形に掛ける */
c2d_mat_t c2d_mul(const c2d_mat_t *l, const c2d_mat_t *r);       /* 先に r、次に l */
bool c2d_invert(const c2d_mat_t *m, c2d_mat_t *out);

void c2d_begin(c2d_t *c);
void c2d_verb(c2d_t *c, int verb, const float *args, int n);     /* 今の道に足す（C2D_V_*） */
void c2d_fill(c2d_t *c, const c2d_path_t *p, bool evenodd);      /* p が NULL なら今の道 */
void c2d_stroke(c2d_t *c, const c2d_path_t *p);
void c2d_clip(c2d_t *c, const c2d_path_t *p, bool evenodd);
bool c2d_hit(c2d_t *c, const c2d_path_t *p, float x, float y, bool evenodd, bool stroke);
void c2d_fill_rect(c2d_t *c, float x, float y, float w, float h);
void c2d_stroke_rect(c2d_t *c, float x, float y, float w, float h);
void c2d_clear_rect(c2d_t *c, float x, float y, float w, float h);

typedef struct { float width, left, right, ascent, descent, font_ascent, font_descent; } c2d_metrics_t;
void c2d_measure(c2d_t *c, const char *utf8, c2d_metrics_t *out);
void c2d_text(c2d_t *c, const char *utf8, float x, float y, float max_width, bool stroke);   /* max_width <= 0: 制限なし */

void c2d_image(c2d_t *c, c2d_image_t *im, const float src[4], const float dst[4]);           /* x y w h */
/* 別紙（OffscreenCanvas）に描いてあるものを貼る。自分自身でもよい。 */
void c2d_sheet(c2d_t *c, c2d_t *sheet, const float src[4], const float dst[4]);
c2d_image_t *c2d_sheet_picture(c2d_t *sheet);                    /* 別紙の今の絵。参照は増やさない。NULL: 作れなかった */
/* 用紙に、画面用のメモリを教える（NULL: もう使えない）。教えておくと、描き足しが続くとき、ここにじかに重ねていける */
void c2d_screen(c2d_t *c, uint16_t *fb, int stride);
void c2d_keep(c2d_t *c);                                         /* 画面用のメモリを、ほかの用紙に貸す前に。戻ったら c2d_dirty() */
/* 用紙の今の絵の写し。先に commit して fb に塗っておく。unref する */
/* 用紙の透け具合（1 画素 8 ビット。commit のあとに）。NULL: どこも透けていない。*own は、呼んだ側が c2d_free_mem する */
const uint8_t *c2d_alpha_plane(c2d_t *c, uint8_t **own);
c2d_image_t *c2d_screen_picture(c2d_t *c);
bool c2d_scroll(c2d_t *c, int dx, int dy);                       /* 今の画面を、そのままずらす（自分に自分を貼る近道）。先に commit して塗っておく */
void c2d_touched(c2d_t *c, c2d_box_t b);                         /* fb に塗ったので、次の commit で知らせてほしい範囲 */
void c2d_as_sheet(c2d_t *c);                                     /* 別紙として使う（作ってすぐ呼ぶ） */

/* コマの終わり。前のコマと比べ、塗り直す四角を返す（多くて C2D_BOXES 個）。 */
int c2d_commit(c2d_t *c, c2d_box_t out[C2D_BOXES]);
/* 直前の commit の内容で、box の中だけを fb（RGB565、1 行 stride 画素）に塗る。 */
void c2d_paint(c2d_t *c, c2d_box_t box, uint16_t *fb, int stride);
/* 次の commit で、何も描いていなくても全部塗り直す（fb の中身を信じない）。 */
void c2d_dirty(c2d_t *c);
size_t c2d_bytes(const c2d_t *c);                                /* 一覧の大きさ */
int c2d_ops(const c2d_t *c);
/* 塗るのに何がどれだけかかったか。us を渡すと 0 から数え始め、NULL でやめる。say: 「stroke 98 ms (5), …」と、多い順に書く（frames コマの平均） */
void c2d_cost(int64_t (*us)(void));
void c2d_cost_say(int frames, char *out, size_t cap);
int c2d_overflow(c2d_t *c);                                      /* 捨てたものがある（呼ぶと戻る）。1: 描く量が多すぎた、2: メモリが足りなかった */

/* 点検（canvas_trial.c）: 一覧に、描いた文字の覚え書きも入れる。 */
void c2d_notes(c2d_t *c, bool on);

/* "#rgb" "#rrggbbaa" "rgb()" "rgba()" "hsl()" "hsla()" 名前。読めなければ false。 */
bool c2d_color(const char *css, uint32_t *argb);
