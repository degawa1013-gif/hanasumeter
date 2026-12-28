/* SPDX-License-Identifier: MIT
 * JavaScript から canvas2d を呼ぶつなぎ。名前と約束ごとは、ブラウザの Canvas に合わせる。 */
#include "canvas_js.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "canvas_font.h"
#include "canvas_image.h"
#include "canvas_pool.h"
#include "canvas_port.h"
#include "quickjs.h"
#ifdef ESP_PLATFORM
#include "esp_random.h"
#endif

#ifdef ESP_PLATFORM                 /* prelude.js を埋め込んだもの。0 で終わる */
extern const char cjs_prelude[] asm("_binary_prelude_js_start");
extern const uint8_t s_prelude[] asm("_binary_prelude_bin_start"), e_prelude[] asm("_binary_prelude_bin_end");
#else
extern const char cjs_prelude[];
#endif

void canvas_sci(JSContext *cx, JSValue to);   /* canvas_sci.c: 数値計算の関数を足す */

#define LOAD_MS 6000                /* 読み込みにかけてよい時間 */
#define TICK_MS 2500                /* 1 コマにかけてよい時間 */
#define FILE_NAME "screen.js"
#define MAX_SHEETS 64
#define SHEET_AREA (640 * 480)       /* 1 枚の広さ。1 つのプログラムの合計は、この 2 倍まで */
#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))

typedef struct { int id; c2d_image_t *im; } pic_t;
struct cjs {
    cjs_host_t h;
    JSRuntime *rt;
    JSContext *cx;
    c2d_t *c;
    JSValue canvas;
    int64_t until;                  /* これを過ぎたら止める */
    bool timeout;
    uint64_t used;
    uint32_t used_lists;
    size_t bytes, limit;
    uint16_t *fb;
    int stride, sheets, sheet_area;
    pic_t *pics;
    int npics, cap_pics;
    int warned, font_notes;
    uint32_t said[12];              /* もう言った注意 */
    pool_t *pool;
    bool starved;
    JSAtom a_t, a_v, a_min, a_max;
    int64_t shift;                  /* Date を、この分だけずらす（試し描きで時刻を決めたとき） */
    int least;
    int lead;                       /* HTML から取り出したときに足した行（行番号のずれ） */
    char *src;                      /* 間違いの行を見せるために持っておく */
    int nan_count, nan_line;        /* 座標が数でなくて、描かれなかった回数と、はじめての行 */
    char nan_what[24];
    struct { void *promise; char text[160]; int line, column; bool bug; } lost[8];   /* 失敗したのに、まだ誰も受け取っていない Promise。bug: 書き間違い（ReferenceError など） */
};
typedef struct { cjs_t *j; c2d_t *c; bool own; } pen_t;   /* ctx の中身 */

static JSClassID k_ctx, k_grad, k_path, k_sheet;

static cjs_t *of(JSContext *cx) { return JS_GetContextOpaque(cx); }
static JSValue no_room(JSContext *cx) { of(cx)->starved = true; return JS_ThrowOutOfMemory(cx); }   /* プログラムの上限ではなく、本体の空きが足りない */
static void warn(cjs_t *j, const char *fmt, const char *what) {   /* 気づいてほしい間違い。同じことは 1 回、1 つの画面で 12 種類まで */
    char b[240];
    if (j->warned >= 12) return;
    snprintf(b, sizeof(b), fmt, what);
    c2d_whole(b);
    uint32_t h = 2166136261u;
    for (const char *p = b; *p; p++) h = (h ^ (uint8_t)*p) * 16777619u;
    for (int i = 0; i < j->warned; i++) if (j->said[i] == h) return;
    j->said[j->warned++] = h;
    j->h.log(j->h.arg, "warn", b);
}

/* Date の時計。エンジンには引数を渡せないので、JS に入る前に、いま動かすものを覚えておく */
extern int64_t (*js_hana_clock)(void);
static cjs_t *s_clock;
static int64_t clock_now(void) { return s_clock->h.wall_ms(s_clock->h.arg) + s_clock->shift; }
static void enter(cjs_t *j) { s_clock = j; js_hana_clock = j->h.wall_ms ? clock_now : NULL; }

/* ---- arguments ----
 * Reading an argument can run the program's own code: valueOf(), toString(), getters, a Proxy. That code may save, restore, reset or resize what is just being worked on, and c2d_save() moves the
 * states. So everywhere below: first read all arguments into locals, then call c2d_state(). No pointer into a canvas, a list or somebody's bytes may live across num(), nums() or any JS_To...,
 * JS_Get..., JS_Set... . test/canvas/reenter.js tries it with every method and property */

static float num(JSContext *cx, JSValueConst v) {
    double d;
    if (JS_ToFloat64(cx, &d, v)) { JS_FreeValue(cx, JS_GetException(cx)); return NAN; }
    return (float)d;
}
static int nums(JSContext *cx, int argc, JSValueConst *argv, float *out, int want) {   /* 足りない分は NaN */
    for (int i = 0; i < want; i++) out[i] = i < argc ? num(cx, argv[i]) : NAN;
    return argc < want ? argc : want;
}
/* 1 回が重い命令は、時間切れをここでも見る（エンジンが確かめるのは、くり返し 500 回ごと） */
static bool late(JSContext *cx) {
    cjs_t *j = of(cx);
    if (!j->until || j->h.real_ms(j->h.arg) < j->until) return false;
    j->timeout = true;
    JS_ThrowInternalError(cx, "interrupted");
    JSValue e = JS_GetException(cx);
    JS_SetUncatchableError(cx, e);         /* catch で握りつぶせないように */
    JS_Throw(cx, e);
    return true;
}
#define PEN() pen_t *p = JS_GetOpaque2(cx, self, k_ctx); if (!p) return JS_EXCEPTION; c2d_t *c = p->c; (void)c
#define FN(name) static JSValue name(JSContext *cx, JSValueConst self, int argc, JSValueConst *argv)
#define FM(name) static JSValue name(JSContext *cx, JSValueConst self, int argc, JSValueConst *argv, int magic)
#define UNUSED (void)self; (void)argc; (void)argv

/* ---- グラデーション・Path2D ---- */

static void grad_end(JSRuntime *rt, JSValue v) { (void)rt; c2d_grad_unref(JS_GetOpaque(v, k_grad)); }
static void path_end(JSRuntime *rt, JSValue v) { (void)rt; c2d_path_unref(JS_GetOpaque(v, k_path)); }

static JSValue wrap_grad(JSContext *cx, c2d_grad_t *g) {   /* 参照を 1 つもらい受ける */
    if (!g) return no_room(cx);
    JSValue o = JS_NewObjectClass(cx, (int)k_grad);
    if (JS_IsException(o)) { c2d_grad_unref(g); return o; }
    JS_SetOpaque(o, g);
    return o;
}
FM(ctx_gradient) {
    static const uint8_t N[] = {0, 4, 6, 3};
    float v[6] = {0};
    PEN();
    nums(cx, argc, argv, v, N[magic]);
    for (int i = 0; i < N[magic]; i++) if (!isfinite(v[i])) v[i] = 0;   /* ブラウザは例外。画面を止めないため 0 とみなす */
    return wrap_grad(cx, c2d_grad_new((c2d_kind_t)magic, v));
}
FN(grad_stop) {
    c2d_grad_t *g = JS_GetOpaque2(cx, self, k_grad);
    if (!g) return JS_EXCEPTION;
    float at = argc > 0 ? num(cx, argv[0]) : NAN;
    const char *s = argc > 1 ? JS_ToCString(cx, argv[1]) : NULL;
    uint32_t argb;
    if (argc > 1 && !s) return JS_EXCEPTION;
    if (isfinite(at) && s && c2d_color(s, &argb)) {
        at = at < 0 ? 0 : at > 1 ? 1 : at;
        if (!c2d_grad_stop(g, at, argb)) warn(of(cx), "a gradient can have at most 64 colour stops%s", "");
    } else if (s && !strstr(s, "NaN")) warn(of(cx), "addColorStop: can't read the colour \"%s\"", s);
    JS_FreeCString(cx, s);
    return JS_UNDEFINED;
}
static const JSCFunctionListEntry GRAD[] = {JS_CFUNC_DEF("addColorStop", 2, grad_stop)};

static const uint8_t VERB_ARGS[] = {0, 2, 2, 4, 6, 6, 5, 8, 4, 8, 0};
static float radius(JSContext *cx, JSValueConst v) {   /* 角の半径: 数か {x, y}（楕円の角は無いので、小さいほうの円で） */
    if (!JS_IsObject(v)) return num(cx, v);
    JSValue a = JS_GetPropertyStr(cx, v, "x"), b = JS_GetPropertyStr(cx, v, "y");
    float x = JS_IsUndefined(a) ? 0 : num(cx, a), y = JS_IsUndefined(b) ? x : num(cx, b);
    JS_FreeValue(cx, a);
    JS_FreeValue(cx, b);
    return x < y ? x : y;
}
/* 座標が数でない線や図は、ブラウザと同じで、黙って何も描かれない。回数と、はじめての行を覚えておき、試し描きが伝える */
static void read_thrown(cjs_t *j, JSValueConst x, char *text, size_t cap, int *line, int *column);
static void undrawn(JSContext *cx, const char *what, const float *v, int n) {
    cjs_t *j = of(cx);
    int i = 0;
    while (i < n && isfinite(v[i])) i++;
    if (i == n || j->nan_count++) return;
    char text[8];
    int column;
    snprintf(j->nan_what, sizeof(j->nan_what), "%s", what);
    JS_ThrowInternalError(cx, "x");
    JSValue e = JS_GetException(cx);
    read_thrown(j, e, text, sizeof(text), &j->nan_line, &column);
    JS_FreeValue(cx, e);
}
int cjs_undrawn(cjs_t *j, const char **what, int *line) { *what = j->nan_what; *line = j->nan_line; return j->nan_count; }
static const char *const VERB_NAMES[] = {"", "moveTo", "lineTo", "quadraticCurveTo", "bezierCurveTo", "arc", "arcTo", "ellipse", "rect", "roundRect", "closePath"};
/* 引数を命令の形にそろえる。false: 何もしない */
static bool verb_args(JSContext *cx, int what, int argc, JSValueConst *argv, float v[8]) {
    int n = VERB_ARGS[what];
    if (what == C2D_V_ROUND) {
        nums(cx, argc, argv, v, 4);
        float r[4] = {0, 0, 0, 0};
        int k = 1;
        if (argc > 4 && JS_IsObject(argv[4])) {   /* 角ごとの半径 [左上, 右上, 右下, 左下] */
            JSValue len = JS_GetPropertyStr(cx, argv[4], "length");
            int32_t m = 0;
            JS_ToInt32(cx, &m, len);
            JS_FreeValue(cx, len);
            k = m < 1 ? 1 : m > 4 ? 4 : m;
            for (int i = 0; i < k && i < m; i++) { JSValue e = JS_GetPropertyUint32(cx, argv[4], (uint32_t)i); r[i] = radius(cx, e); JS_FreeValue(cx, e); }
            if (m < 1) r[0] = radius(cx, argv[4]);
        } else if (argc > 4 && !JS_IsUndefined(argv[4])) r[0] = num(cx, argv[4]);
        if (k == 1) r[1] = r[2] = r[3] = r[0];
        else if (k == 2) { r[2] = r[0]; r[3] = r[1]; }
        else if (k == 3) r[3] = r[1];
        memcpy(v + 4, r, sizeof(r));
        return true;
    }
    int have = nums(cx, argc, argv, v, n);
    bool flag = argc > n - 1 && JS_ToBool(cx, argv[n - 1]) > 0;
    if (what == C2D_V_ARC || what == C2D_V_ELLIPSE) v[n - 1] = flag ? 1 : 0;
    if (what == C2D_V_ARC && v[2] < 0) { warn(of(cx), "arc: the radius is negative, nothing drawn%s", ""); return false; }
    return have >= n - (what == C2D_V_ARC || what == C2D_V_ELLIPSE);
}
FM(path_verb) {
    c2d_path_t *q = JS_GetOpaque2(cx, self, k_path);
    float v[8];
    if (!q) return JS_EXCEPTION;
    if (verb_args(cx, magic, argc, argv, v)) { undrawn(cx, VERB_NAMES[magic], v, VERB_ARGS[magic]); c2d_path_add(q, magic, v, VERB_ARGS[magic]); }
    return JS_UNDEFINED;
}
static bool read_matrix(JSContext *cx, JSValueConst o, c2d_mat_t *m) {   /* DOMMatrix のような {a,b,c,d,e,f} */
    static const char *const K[] = {"a", "b", "c", "d", "e", "f"};
    float v[6];
    if (!JS_IsObject(o)) return false;
    for (int i = 0; i < 6; i++) { JSValue e = JS_GetPropertyStr(cx, o, K[i]); v[i] = JS_IsUndefined(e) ? (i == 0 || i == 3 ? 1.0f : 0.0f) : num(cx, e); JS_FreeValue(cx, e); }
    memcpy(m, v, sizeof(v));
    return true;
}
FN(path_add) {
    c2d_path_t *q = JS_GetOpaque2(cx, self, k_path), *o = argc > 0 ? JS_GetOpaque(argv[0], k_path) : NULL;
    c2d_mat_t m;
    if (!q) return JS_EXCEPTION;
    if (!o || o == q) return JS_UNDEFINED;
    bool turned = argc > 1 && read_matrix(cx, argv[1], &m);
    if (turned) c2d_path_add(q, C2D_V_MATRIX, &m.a, 6);
    for (int i = 0; i < o->n;) { int code = (int)o->v[i]; c2d_path_add(q, code / 16, o->v + i + 1, code % 16); i += 1 + code % 16; }
    if (turned) c2d_path_add(q, C2D_V_UNMATRIX, NULL, 0);
    return JS_UNDEFINED;
}
FN(path_new) {
    (void)self;
    c2d_path_t *q = c2d_path_new();
    if (!q) return no_room(cx);
    if (argc > 0 && JS_IsString(argv[0])) {
        const char *d = JS_ToCString(cx, argv[0]);
        if (d && !c2d_path_svg(q, d)) warn(of(cx), "Path2D: the SVG path stops being readable at some point: \"%.60s\"", d);
        JS_FreeCString(cx, d);
    } else if (argc > 0) {
        const c2d_path_t *o = JS_GetOpaque(argv[0], k_path);
        for (int i = 0; o && i < o->n;) { int code = (int)o->v[i]; c2d_path_add(q, code / 16, o->v + i + 1, code % 16); i += 1 + code % 16; }
    }
    JSValue v = JS_NewObjectClass(cx, (int)k_path);
    if (JS_IsException(v)) { c2d_path_unref(q); return v; }
    JS_SetOpaque(v, q);
    return v;
}
#define VERBS(f) JS_CFUNC_MAGIC_DEF("moveTo", 2, f, C2D_V_MOVE), JS_CFUNC_MAGIC_DEF("lineTo", 2, f, C2D_V_LINE), JS_CFUNC_MAGIC_DEF("quadraticCurveTo", 4, f, C2D_V_QUAD), \
    JS_CFUNC_MAGIC_DEF("bezierCurveTo", 6, f, C2D_V_CUBIC), JS_CFUNC_MAGIC_DEF("arc", 5, f, C2D_V_ARC), JS_CFUNC_MAGIC_DEF("arcTo", 5, f, C2D_V_ARCTO),                      \
    JS_CFUNC_MAGIC_DEF("ellipse", 7, f, C2D_V_ELLIPSE), JS_CFUNC_MAGIC_DEF("rect", 4, f, C2D_V_RECT), JS_CFUNC_MAGIC_DEF("roundRect", 5, f, C2D_V_ROUND),                 \
    JS_CFUNC_MAGIC_DEF("closePath", 0, f, C2D_V_CLOSE)
static const JSCFunctionListEntry PATH[] = {VERBS(path_verb), JS_CFUNC_DEF("addPath", 1, path_add)};

/* ---- ctx: 命令 ---- */

FM(ctx_verb) {
    float v[8];
    PEN();
    if (verb_args(cx, magic, argc, argv, v)) { undrawn(cx, VERB_NAMES[magic], v, VERB_ARGS[magic]); c2d_verb(c, magic, v, VERB_ARGS[magic]); }
    return JS_UNDEFINED;
}
enum { M_SAVE, M_RESTORE, M_BEGIN, M_FILL_RECT, M_STROKE_RECT, M_CLEAR_RECT, M_TRANSLATE, M_ROTATE, M_SCALE, M_TRANSFORM, M_SET, M_RESET_M, M_RESET, M_NOTHING };
FM(ctx_do) {
    float v[6];
    PEN();
    switch (magic) {
    case M_SAVE: if (!c2d_save(c)) warn(p->j, "ctx.save() is nested more than 255 deep: a restore() is probably missing%s", ""); break;
    case M_RESTORE: c2d_restore(c); break;
    case M_BEGIN: c2d_begin(c); break;
    case M_FILL_RECT: nums(cx, argc, argv, v, 4); undrawn(cx, "fillRect", v, 4); c2d_fill_rect(c, v[0], v[1], v[2], v[3]); break;
    case M_STROKE_RECT: nums(cx, argc, argv, v, 4); undrawn(cx, "strokeRect", v, 4); c2d_stroke_rect(c, v[0], v[1], v[2], v[3]); break;
    case M_CLEAR_RECT: nums(cx, argc, argv, v, 4); undrawn(cx, "clearRect", v, 4); c2d_clear_rect(c, v[0], v[1], v[2], v[3]); break;
    case M_TRANSLATE: nums(cx, argc, argv, v, 2); c2d_transform(c, &(c2d_mat_t){1, 0, 0, 1, v[0], v[1]}); break;
    case M_ROTATE: nums(cx, argc, argv, v, 1); c2d_transform(c, &(c2d_mat_t){cosf(v[0]), sinf(v[0]), -sinf(v[0]), cosf(v[0]), 0, 0}); break;
    case M_SCALE: nums(cx, argc, argv, v, 2); if (argc == 1) v[1] = v[0]; c2d_transform(c, &(c2d_mat_t){v[0], 0, 0, v[1], 0, 0}); break;
    case M_TRANSFORM: nums(cx, argc, argv, v, 6); c2d_transform(c, &(c2d_mat_t){v[0], v[1], v[2], v[3], v[4], v[5]}); break;
    case M_SET: {
        c2d_mat_t m = {1, 0, 0, 1, 0, 0};
        if (argc > 0 && JS_IsObject(argv[0])) read_matrix(cx, argv[0], &m);
        else if (argc >= 6) { nums(cx, argc, argv, v, 6); m = (c2d_mat_t){v[0], v[1], v[2], v[3], v[4], v[5]}; }
        if (isfinite(m.a + m.b + m.c + m.d + m.e + m.f)) c2d_state(c)->m = m;
        break;
    }
    case M_RESET_M: c2d_state(c)->m = (c2d_mat_t){1, 0, 0, 1, 0, 0}; break;
    case M_RESET: c2d_reset(c); c2d_clear_rect(c, 0, 0, (float)c2d_width(c), (float)c2d_height(c)); break;
    default: break;
    }
    return JS_UNDEFINED;
}
static bool is_evenodd(JSContext *cx, JSValueConst v) {
    const char *s = JS_IsString(v) ? JS_ToCString(cx, v) : NULL;
    bool b = s && strcmp(s, "evenodd") == 0;
    JS_FreeCString(cx, s);
    return b;
}
enum { D_FILL, D_STROKE, D_CLIP, D_IN_PATH, D_IN_STROKE };
FM(ctx_draw) {
    PEN();
    if (late(cx)) return JS_EXCEPTION;
    c2d_path_t *q = argc > 0 ? JS_GetOpaque(argv[0], k_path) : NULL;
    if (q) { argc--; argv++; }
    float v[2];
    switch (magic) {
    case D_FILL: c2d_fill(c, q, argc > 0 && is_evenodd(cx, argv[0])); break;
    case D_STROKE: c2d_stroke(c, q); break;
    case D_CLIP: c2d_clip(c, q, argc > 0 && is_evenodd(cx, argv[0])); break;
    default:
        nums(cx, argc, argv, v, 2);
        return JS_NewBool(cx, c2d_hit(c, q, v[0], v[1], argc > 2 && is_evenodd(cx, argv[2]), magic == D_IN_STROKE));
    }
    return JS_UNDEFINED;
}

/* まだ読めていない値は NaN。画面には「--」と出す。 */
static const char *presentable(cjs_t *j, const char *s, char *buf, size_t cap) {
    static const char *const BAD[] = {"NaN", "Infinity", "undefined"};
    if (strcmp(s, "null") == 0) return "--";
    if (!strstr(s, "NaN") && !strstr(s, "Infinity") && !strstr(s, "undefined")) return s;
    if (strstr(s, "undefined")) warn(j, "text contains \"undefined\": \"%.80s\"", s);
    size_t n = 0;
    while (*s && n + 4 < cap) {
        size_t skip = 0;
        for (int i = 0; i < 3 && !skip; i++) if (strncmp(s, BAD[i], strlen(BAD[i])) == 0) skip = strlen(BAD[i]);
        if (skip) {
            if (n && buf[n - 1] == '-') n--;   /* -Infinity */
            buf[n++] = '-'; buf[n++] = '-'; s += skip;
        } else buf[n++] = *s++;
    }
    buf[n] = 0;
    return buf;
}
FM(ctx_text) {
    float v[3];
    char buf[256];
    PEN();
    if (late(cx)) return JS_EXCEPTION;
    const char *s = argc > 0 ? JS_ToCString(cx, argv[0]) : NULL;
    if (!s) return argc > 0 ? JS_EXCEPTION : JS_UNDEFINED;
    nums(cx, argc - 1, argv + 1, v, 3);
    undrawn(cx, magic ? "strokeText" : "fillText", v, 2);
    c2d_text(c, presentable(p->j, s, buf, sizeof(buf)), v[0], v[1], argc > 3 && isfinite(v[2]) ? v[2] : 0, magic);
    JS_FreeCString(cx, s);
    return JS_UNDEFINED;
}
FN(ctx_measure) {
    char buf[256];
    c2d_metrics_t m;
    PEN();
    const char *s = argc > 0 ? JS_ToCString(cx, argv[0]) : NULL;
    if (!s) return JS_EXCEPTION;
    c2d_measure(c, presentable(p->j, s, buf, sizeof(buf)), &m);
    JS_FreeCString(cx, s);
    JSValue o = JS_NewObject(cx);
    const struct { const char *k; float v; } F[] = {{"width", m.width}, {"actualBoundingBoxLeft", m.left}, {"actualBoundingBoxRight", m.right}, {"actualBoundingBoxAscent", m.ascent},
        {"actualBoundingBoxDescent", m.descent}, {"fontBoundingBoxAscent", m.font_ascent}, {"fontBoundingBoxDescent", m.font_descent}};
    for (int i = 0; i < COUNT(F); i++) JS_SetPropertyStr(cx, o, F[i].k, JS_NewFloat64(cx, F[i].v));
    return o;
}
FN(ctx_dash_set) {
    PEN();
    int32_t n = 0;
    float d[C2D_DASHES] = {0}, sum = 0;
    if (argc > 0 && JS_IsObject(argv[0])) { JSValue len = JS_GetPropertyStr(cx, argv[0], "length"); JS_ToInt32(cx, &n, len); JS_FreeValue(cx, len); }
    if (n > C2D_DASHES) { warn(p->j, "setLineDash: only the first 16 numbers are used%s", ""); n = C2D_DASHES; }
    for (int i = 0; i < n; i++) {
        JSValue e = JS_GetPropertyUint32(cx, argv[0], (uint32_t)i);
        d[i] = num(cx, e);
        JS_FreeValue(cx, e);
        if (!(d[i] >= 0) || !isfinite(d[i])) return JS_UNDEFINED;   /* 決まり: おかしな値なら変えない */
        sum += d[i];
    }
    if (sum <= 0) n = 0;
    if (n % 2 && n * 2 <= C2D_DASHES) { memcpy(d + n, d, (size_t)n * sizeof(float)); n *= 2; }   /* 奇数なら 2 回くり返す */
    else if (n % 2) n--;
    c2d_state_t *s = c2d_state(c);
    memcpy(s->dash, d, sizeof(d));
    s->ndash = (uint8_t)n;
    return JS_UNDEFINED;
}
FN(ctx_dash_get) {
    PEN();
    (void)argc; (void)argv;
    JSValue a = JS_NewArray(cx);
    for (int i = 0; i < c2d_state(c)->ndash; i++) JS_SetPropertyUint32(cx, a, (uint32_t)i, JS_NewFloat64(cx, c2d_state(c)->dash[i]));
    return a;
}
FN(ctx_get_transform) {
    PEN();
    (void)argc; (void)argv;
    const c2d_mat_t m = c2d_state(c)->m;
    const float v[6] = {m.a, m.b, m.c, m.d, m.e, m.f};
    JSValue o = JS_NewObject(cx);
    for (int i = 0; i < 6; i++) { char k[2] = {(char)('a' + i), 0}; JS_SetPropertyStr(cx, o, k, JS_NewFloat64(cx, v[i])); }
    return o;
}
FM(ctx_missing) {
    static const char *const NAME[] = {"createPattern", "drawFocusIfNeeded"};
    UNUSED;
    warn(of(cx), "ctx.%s isn't available on this screen: ignored", NAME[magic]);
    return JS_NULL;
}

/* ---- 絵 ---- */

static void flush_screen(cjs_t *j) {   /* 描きかけを画面に出す（getImageData や drawImage(canvas) のため） */
    c2d_box_t b[C2D_BOXES];
    if (!j->fb) return;
    int n = c2d_commit(j->c, b);
    while (n--) { c2d_paint(j->c, b[n], j->fb, j->stride); c2d_touched(j->c, b[n]); }   /* 塗った所は、コマの終わりにもう一度知らせる（画面に映してもらうため） */
}
static c2d_image_t *pic(cjs_t *j, int id) { for (int i = 0; i < j->npics; i++) if (j->pics[i].id == id) return j->pics[i].im; return NULL; }
FN(ctx_image) {
    PEN();
    if (late(cx)) return JS_EXCEPTION;
    float v[8], w, h;
    if (argc < 3 || !JS_IsObject(argv[0])) return JS_ThrowTypeError(cx, "drawImage(image, x, y[, w, h]) needs an Image or an OffscreenCanvas");
    pen_t *t = JS_GetOpaque(argv[0], k_sheet);
    c2d_image_t *im = NULL, *own = NULL;
    if (t) { w = (float)c2d_width(t->c); h = (float)c2d_height(t->c); }
    else if (JS_VALUE_GET_PTR(argv[0]) == JS_VALUE_GET_PTR(p->j->canvas)) {   /* 画面そのもの: いま見えているものの写し */
        if (!p->j->fb) return JS_UNDEFINED;
        float x = num(cx, argv[1]), y = num(cx, argv[2]);
        flush_screen(p->j);
        const c2d_state_t *s = c2d_state(c);
        x += s->m.e; y += s->m.f;
        if (c == p->j->c && argc == 3 && s->m.a == 1 && s->m.d == 1 && s->m.b == 0 && s->m.c == 0 && x == floorf(x) && y == floorf(y) && fabsf(x) < 2000 && fabsf(y) < 2000 && s->alpha >= 1 && s->blend == C2D_OVER && !s->clip &&
            !(s->shadow >> 24) && s->box.x0 <= 0 && s->box.y0 <= 0 && s->box.x1 >= c2d_width(c) && s->box.y1 >= c2d_height(c) && c2d_scroll(c, (int)x, (int)y)) return JS_UNDEFINED;   /* ずらすだけ（滝のような図・帯のグラフ）: 写しを作らない */
        im = own = c2d_screen_picture(p->j->c);
        if (!im) return no_room(cx);
        w = (float)im->w; h = (float)im->h;
    } else {
        JSValue id = JS_GetPropertyStr(cx, argv[0], "__id");
        int32_t n = 0;
        if (JS_IsUndefined(id)) return JS_ThrowTypeError(cx, "drawImage: the first argument must be an Image or an OffscreenCanvas");
        JS_ToInt32(cx, &n, id);
        JS_FreeValue(cx, id);
        im = pic(p->j, n);
        if (!im) return JS_UNDEFINED;   /* まだ届いていない */
        w = (float)im->w; h = (float)im->h;
    }
    int n = nums(cx, argc - 1, argv + 1, v, 8);
    float src[4] = {0, 0, w, h}, dst[4] = {v[0], v[1], w, h};
    if (n >= 8) { memcpy(src, v, 16); memcpy(dst, v + 4, 16); }
    else if (n >= 4) { dst[2] = v[2]; dst[3] = v[3]; }
    if (t) c2d_sheet(c, t->c, src, dst); else c2d_image(c, im, src, dst);
    int lost = t ? c2d_overflow(t->c) : 0;
    if (lost) {
        char b[200];
        snprintf(b, sizeof(b), "%s %dx%d OffscreenCanvas: part of it is missing. %s", lost == 2 ? "the gadget ran out of memory for a" : "too much is drawn on a", c2d_width(t->c), c2d_height(t->c),
                 lost == 2 ? "Use fewer or smaller ones: a full-screen one takes 150 KB, and as much again each time it is redrawn" : "One path can have at most 24,000 points");
        warn(p->j, "%s", b);
    }
    c2d_image_unref(own);
    return JS_UNDEFINED;
}
/* An ImageData, all transparent. *px: its bytes, to be filled at once (a second copy of a whole screen, 307 KB, may find no room). The array is the engine's own, whatever the program has put into the
 * place of Uint8ClampedArray, and width, height and data are defined, not set: a setter in Object.prototype would run, and could give the bytes away before they are written */
static JSValue image_data(JSContext *cx, int w, int h, uint8_t **px) {
    size_t len;
    JSValue n = JS_NewInt32(cx, w * h * 4), arr = JS_NewTypedArray(cx, 1, &n, JS_TYPED_ARRAY_UINT8C);
    if (JS_IsException(arr)) return arr;
    JSValue o = JS_NewObject(cx);
    JS_DefinePropertyValueStr(cx, o, "width", JS_NewInt32(cx, w), JS_PROP_C_W_E);
    JS_DefinePropertyValueStr(cx, o, "height", JS_NewInt32(cx, h), JS_PROP_C_W_E);
    if (px && !(*px = JS_GetUint8Array(cx, &len, arr))) { JS_FreeValue(cx, arr); JS_FreeValue(cx, o); return JS_ThrowOutOfMemory(cx); }
    JS_DefinePropertyValueStr(cx, o, "data", arr, JS_PROP_C_W_E);
    return o;
}
FN(ctx_new_data) {
    (void)self;
    float v[2];
    nums(cx, argc, argv, v, 2);
    if (argc > 0 && JS_IsObject(argv[0])) {
        JSValue a = JS_GetPropertyStr(cx, argv[0], "width"), b = JS_GetPropertyStr(cx, argv[0], "height");
        v[0] = num(cx, a); v[1] = num(cx, b);
        JS_FreeValue(cx, a); JS_FreeValue(cx, b);
    }
    const c2d_t *s = ((cjs_t *)JS_GetContextOpaque(cx))->c;            /* 画面 1 枚ぶんまで */
    if (!(v[0] >= 1) || !(v[1] >= 1) || v[0] * v[1] > (float)(c2d_width(s) * c2d_height(s))) return JS_ThrowRangeError(cx, "ImageData can be at most %dx%d", c2d_width(s), c2d_height(s));
    return image_data(cx, (int)v[0], (int)v[1], NULL);
}
FN(ctx_get_data) {
    float v[4];
    PEN();
    if (late(cx)) return JS_EXCEPTION;
    cjs_t *j = p->j;
    nums(cx, argc, argv, v, 4);
    if (!(v[2] >= 1) || !(v[3] >= 1) || v[2] * v[3] > (float)(c2d_width(j->c) * c2d_height(j->c)) || !isfinite(v[0] + v[1])) return JS_ThrowRangeError(cx, "getImageData: the area must be 1x1 to %dx%d", c2d_width(j->c), c2d_height(j->c));
    int x0 = (int)floorf(fmaxf(-1e6f, fminf(1e6f, v[0]))), y0 = (int)floorf(fmaxf(-1e6f, fminf(1e6f, v[1]))), w = (int)v[2], h = (int)v[3];
    uint8_t *px;
    JSValue made = image_data(cx, w, h, &px);
    if (JS_IsException(made)) return made;
    if (c == j->c && j->fb) {
        flush_screen(j);
        uint8_t *own;
        const uint8_t *al = c2d_alpha_plane(c, &own);      /* 何も描いていない所は、ブラウザと同じく透明（字の形を点の集まりにする、などで使う） */
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
            int X = x0 + x, Y = y0 + y;
            if (X < 0 || Y < 0 || X >= c2d_width(c) || Y >= c2d_height(c)) continue;
            uint32_t q = j->fb[Y * j->stride + X], r = q >> 11, g = q >> 5 & 63, b = q & 31, a = al ? al[Y * c2d_width(c) + X] : 255;
            uint8_t *o = px + (y * w + x) * 4;
            if (!(o[3] = (uint8_t)a)) continue;
            o[0] = (uint8_t)(r << 3 | r >> 2); o[1] = (uint8_t)(g << 2 | g >> 4); o[2] = (uint8_t)(b << 3 | b >> 2);
            if (a < 255) for (int k = 0; k < 3; k++) { uint32_t v = o[k] * 255u / a; o[k] = v > 255 ? 255 : (uint8_t)v; }   /* 画面の色は、透け具合を掛けてある */
        }
        c2d_free_mem(own);
    } else if (c != j->c) {            /* 別紙 */
        const c2d_image_t *im = c2d_sheet_picture(c);
        for (int y = 0; im && y < h; y++) for (int x = 0; x < w; x++) {
            int X = x0 + x, Y = y0 + y;
            if (X < 0 || Y < 0 || X >= im->w || Y >= im->h) continue;
            uint32_t q = im->px[Y * im->w + X], r = q >> 11, g = q >> 5 & 63, b = q & 31;
            uint8_t *o = px + (y * w + x) * 4;
            o[3] = im->alpha ? im->alpha[Y * im->w + X] : 255;
            if (o[3]) { o[0] = (uint8_t)(r << 3 | r >> 2); o[1] = (uint8_t)(g << 2 | g >> 4); o[2] = (uint8_t)(b << 3 | b >> 2); }
        }
    }
    return made;
}
FN(ctx_put_data) {
    float v[2], dirty[4];
    PEN();
    if (late(cx)) return JS_EXCEPTION;
    if (argc < 3 || !JS_IsObject(argv[0])) return JS_ThrowTypeError(cx, "putImageData(imageData, x, y)");
    nums(cx, argc - 1, argv + 1, v, 2);
    JSValue a = JS_GetPropertyStr(cx, argv[0], "width"), b = JS_GetPropertyStr(cx, argv[0], "height"), d = JS_GetPropertyStr(cx, argv[0], "data");
    float wide = num(cx, a), high = num(cx, b);
    bool size = wide >= 1 && high >= 1 && wide <= 2048 && high <= 2048;      /* before it is multiplied: 40000 x 26844 x 4 is a small number in 32 bits */
    int w = size ? (int)wide : 0, h = size ? (int)high : 0;
    size_t off = 0, len = 0, each = 0, total = 0;
    JSValue ab = JS_GetTypedArrayBuffer(cx, d, &off, &len, &each);
    const uint8_t *px = JS_IsException(ab) ? NULL : JS_GetArrayBuffer(cx, &total, ab);
    JSValue r = JS_UNDEFINED;
    if (!px || each != 1 || !size || len < (size_t)w * (size_t)h * 4) r = JS_ThrowTypeError(cx, "putImageData: not an ImageData");
    else if (isfinite(v[0]) && isfinite(v[1])) {
        bool clear = false;
        px += off;
        for (int i = 0; i < w * h && !clear; i++) clear = px[i * 4 + 3] != 255;
        c2d_image_t *im = c2d_image_new(w, h, clear);
        if (!im) r = no_room(cx);
        else {
            for (int i = 0; i < w * h; i++) {
                im->px[i] = (uint16_t)((px[i * 4] * 249u + 1014) >> 11 << 11 | (px[i * 4 + 1] * 253u + 505) >> 10 << 5 | (px[i * 4 + 2] * 249u + 1014) >> 11);
                if (clear) im->alpha[i] = px[i * 4 + 3];
            }
            float x = 0, y = 0, dw = (float)w, dh = (float)h;
            if (argc >= 7 && nums(cx, argc - 3, argv + 3, dirty, 4) == 4 && isfinite(dirty[0] + dirty[1] + dirty[2] + dirty[3])) {   /* 一部だけ置く */
                if (dirty[2] < 0) { dirty[0] += dirty[2]; dirty[2] = -dirty[2]; }
                if (dirty[3] < 0) { dirty[1] += dirty[3]; dirty[3] = -dirty[3]; }
                x = fmaxf(0, dirty[0]); y = fmaxf(0, dirty[1]);
                dw = fminf((float)w, dirty[0] + dirty[2]) - x; dh = fminf((float)h, dirty[1] + dirty[3]) - y;
            }
            /* 変形・透け具合・切り抜き・影に関係なく、透け具合ごと置き換える */
            c2d_state_t *s = c2d_state(c), keep = *s;
            s->m = (c2d_mat_t){1, 0, 0, 1, 0, 0};
            s->alpha = 1; s->blend = C2D_PUT; s->smooth = false; s->clip = 0; s->shadow = 0;
            s->box = (c2d_box_t){0, 0, (int16_t)c2d_width(c), (int16_t)c2d_height(c)};
            if (dw > 0 && dh > 0) c2d_image(c, im, (float[]){x, y, dw, dh}, (float[]){floorf(v[0]) + x, floorf(v[1]) + y, dw, dh});
            s = c2d_state(c);
            uint32_t clip = keep.clip;
            *s = keep;
            s->clip = clip;
            c2d_image_unref(im);
        }
    }
    JS_FreeValue(cx, a); JS_FreeValue(cx, b); JS_FreeValue(cx, d); JS_FreeValue(cx, ab);
    return r;
}

/* ---- ctx: 性質 ---- */

enum { P_FILL, P_STROKE, P_WIDTH, P_CAP, P_JOIN, P_MITER, P_DASH_OFF, P_ALPHA, P_BLEND, P_FONT, P_ALIGN, P_BASE, P_SPACING, P_SHADOW, P_BLUR, P_SX, P_SY, P_SMOOTH, P_CANVAS, P_IGNORE, P_FILTER, P_DIGITS, P_CAPS, P_STRETCH, P_DIRECTION, P_WORDS };
static const char *const CAPS[] = {"butt", "round", "square"}, *const JOINS[] = {"miter", "round", "bevel"};
static const char *const ALIGNS[] = {"left", "center", "right", "start", "end"};
static const char *const BASES[] = {"alphabetic", "top", "hanging", "middle", "bottom", "ideographic"};
static const char *const BLENDS[] = {"source-over", "lighter", "multiply", "screen", "darken", "lighten", "destination-out", "copy",
    "source-in", "source-out", "source-atop", "destination-over", "destination-in", "destination-atop", "xor",
    "overlay", "color-dodge", "color-burn", "hard-light", "soft-light", "difference", "exclusion", "hue", "saturation", "color", "luminosity"};
static int pick(const char *s, const char *const *list, int n) { for (int i = 0; i < n; i++) if (strcmp(s, list[i]) == 0) return i; return -1; }

static JSValue color_text(JSContext *cx, uint32_t argb) {
    char b[40];
    uint32_t a = argb >> 24;
    if (a == 255) snprintf(b, sizeof(b), "#%06x", (unsigned)(argb & 0xffffff));
    else {                             /* 2 桁で足りるなら 2 桁（0.5 が 0.502 にならないように。ブラウザと同じ） */
        double two = round(a / 2.55) / 100;
        snprintf(b, sizeof(b), "rgba(%u, %u, %u, %.3g)", (unsigned)(argb >> 16 & 255), (unsigned)(argb >> 8 & 255), (unsigned)(argb & 255), (uint32_t)lround(two * 255) == a ? two : a / 255.0);
    }
    return JS_NewString(cx, b);
}
static JSValue ctx_get(JSContext *cx, JSValueConst self, int magic) {
    PEN();
    const c2d_state_t *s = c2d_state(c);
    char b[64];
    switch (magic) {
    case P_FILL: return s->fill_grad ? wrap_grad(cx, c2d_grad_ref(s->fill_grad)) : color_text(cx, s->fill);
    case P_STROKE: return s->stroke_grad ? wrap_grad(cx, c2d_grad_ref(s->stroke_grad)) : color_text(cx, s->stroke);
    case P_WIDTH: return JS_NewFloat64(cx, s->width);
    case P_CAP: return JS_NewString(cx, CAPS[s->cap]);
    case P_JOIN: return JS_NewString(cx, JOINS[s->join]);
    case P_MITER: return JS_NewFloat64(cx, s->miter);
    case P_DASH_OFF: return JS_NewFloat64(cx, s->dash_off);
    case P_ALPHA: return JS_NewFloat64(cx, s->alpha);
    case P_BLEND: return JS_NewString(cx, BLENDS[s->blend]);
    case P_FONT:
    {   /* ブラウザと同じ: ふつうの太さは書かない（parseInt(ctx.font) で大きさを読む人がいる） */
        unsigned w = (unsigned)s->font.f.weight;
        char heavy[8] = "";
        if (w == 700) strcpy(heavy, "bold "); else if (w != 400) snprintf(heavy, sizeof(heavy), "%u ", w % 1000);
        snprintf(b, sizeof(b), "%s%s%gpx \"%s\"", s->font.f.italic ? "italic " : "", heavy, (double)s->font.f.px, font_family_name(&s->font));
        return JS_NewString(cx, b);
    }
    case P_ALIGN: return JS_NewString(cx, ALIGNS[s->align]);
    case P_BASE: return JS_NewString(cx, BASES[s->base]);
    case P_FILTER: return JS_NewString(cx, "none");
    case P_SPACING: if (s->spacing_em != 0) snprintf(b, sizeof(b), "%gem", (double)s->spacing_em); else snprintf(b, sizeof(b), "%gpx", (double)s->spacing); return JS_NewString(cx, b);
    case P_DIGITS: return JS_NewString(cx, s->digits ? "tabular-nums" : "normal");
    case P_CAPS: return JS_NewString(cx, s->caps ? "small-caps" : "normal");
    case P_STRETCH: if (!(s->stretch > 0)) return JS_NewString(cx, "normal"); snprintf(b, sizeof(b), "%g%%", (double)s->stretch * 100); return JS_NewString(cx, b);
    case P_SHADOW: return color_text(cx, s->shadow);
    case P_BLUR: return JS_NewFloat64(cx, s->blur);
    case P_SX: return JS_NewFloat64(cx, s->shadow_x);
    case P_SY: return JS_NewFloat64(cx, s->shadow_y);
    case P_SMOOTH: return JS_NewBool(cx, s->smooth);
    case P_CANVAS:
        if (c != p->j->c) { JSValue own = JS_GetPropertyStr(cx, self, "__sheet"); if (JS_IsObject(own)) return own; JS_FreeValue(cx, own); }
        return JS_DupValue(cx, p->j->canvas);
    case P_DIRECTION: return JS_NewString(cx, "ltr");
    case P_WORDS: return JS_NewString(cx, "0px");
    default: return JS_NewString(cx, "auto");
    }
}
static void set_color(JSContext *cx, pen_t *p, JSValueConst v, int magic) {      /* fillStyle, strokeStyle, shadowColor */
    c2d_grad_t *g = magic != P_SHADOW && JS_IsObject(v) ? JS_GetOpaque(v, k_grad) : NULL;
    uint32_t argb = 0;
    if (!g) {
        const char *t = JS_ToCString(cx, v);
        if (!t) { JS_FreeValue(cx, JS_GetException(cx)); return; }
        bool ok = c2d_color(t, &argb);
        if (!ok && !strstr(t, "NaN")) { char b[120]; snprintf(b, sizeof(b), "%s: can't read the colour \"%.60s\"", magic == P_FILL ? "fillStyle" : magic == P_STROKE ? "strokeStyle" : "shadowColor", t); warn(p->j, "%s", b); }
        JS_FreeCString(cx, t);
        if (!ok) return;
    }
    c2d_state_t *s = c2d_state(p->c);
    if (magic == P_SHADOW) { s->shadow = argb; return; }
    c2d_grad_t **at = magic == P_FILL ? &s->fill_grad : &s->stroke_grad;
    c2d_grad_ref(g);
    c2d_grad_unref(*at);
    *at = g;
    if (!g) *(magic == P_FILL ? &s->fill : &s->stroke) = argb;
}
static void fit_font(c2d_state_t *s) {
    if (s->digits || s->caps || s->stretch > 0) font_adjust(&s->font, &s->font_set, s->digits, s->caps, s->stretch); else s->font = s->font_set;
    if (s->spacing_em != 0) s->spacing = s->spacing_em * s->font.f.px;
}
static JSValue ctx_set(JSContext *cx, JSValueConst self, JSValueConst v, int magic) {
    PEN();
    float x = NAN;
    const char *t = NULL;
    int i;
    switch (magic) {                     /* first what it is, then where it goes */
    case P_FILL: case P_STROKE: case P_SHADOW: set_color(cx, p, v, magic); return JS_UNDEFINED;
    case P_SMOOTH: c2d_state(c)->smooth = JS_ToBool(cx, v) > 0; return JS_UNDEFINED;
    case P_CANVAS: case P_IGNORE: return JS_UNDEFINED;
    case P_WIDTH: case P_MITER: case P_DASH_OFF: case P_ALPHA: case P_BLUR: case P_SX: case P_SY: x = num(cx, v); if (!isfinite(x)) return JS_UNDEFINED; break;
    default: t = JS_ToCString(cx, v); if (!t) return JS_EXCEPTION; break;
    }
    c2d_state_t *s = c2d_state(c);
    switch (magic) {
    case P_WIDTH: if (x > 0) s->width = x; break;
    case P_MITER: if (x > 0) s->miter = x; break;
    case P_DASH_OFF: s->dash_off = x; break;
    case P_ALPHA: if (x >= 0 && x <= 1) s->alpha = x; break;
    case P_BLUR: if (x >= 0) s->blur = x; break;
    case P_SX: s->shadow_x = x; break;
    case P_SY: s->shadow_y = x; break;
    case P_CAP: if ((i = pick(t, CAPS, 3)) >= 0) s->cap = (uint8_t)i; break;
    case P_JOIN: if ((i = pick(t, JOINS, 3)) >= 0) s->join = (uint8_t)i; break;
    case P_ALIGN: if ((i = pick(t, ALIGNS, 5)) >= 0) s->align = (uint8_t)i; break;
    case P_BASE: if ((i = pick(t, BASES, 6)) >= 0) s->base = (uint8_t)i; break;
    case P_BLEND: if ((i = pick(t, BLENDS, COUNT(BLENDS))) >= 0) s->blend = (uint8_t)i; else warn(p->j, "globalCompositeOperation \"%s\" isn't available", t); break;
    case P_SPACING: {
        char *end;
        x = strtof(t, &end);
        if (end == t || !isfinite(x)) break;
        s->spacing_em = strncmp(end, "em", 2) == 0 ? x : 0;
        s->spacing = strncmp(end, "em", 2) == 0 ? x * s->font.f.px : strncmp(end, "rem", 3) == 0 ? x * 16 : strncmp(end, "pt", 2) == 0 ? x * 4 / 3 : x;
        break;
    }
    case P_FILTER: if (t[0] && strcmp(t, "none") != 0) warn(p->j, "ctx.filter isn't available (\"%s\" is ignored); shadowBlur is", t); break;
    case P_FONT: {
        char note[180] = "";
        if (!font_parse(t, &s->font_set, p->j->font_notes < 40 ? note : NULL, sizeof(note)) && !strstr(t, "NaN")) warn(p->j, "font: can't read \"%s\" (write it like: bold 24px sans-serif)", t);
        if (note[0]) { p->j->font_notes++; warn(p->j, "%s", note); }
        fit_font(s);
        break;
    }
    case P_DIRECTION: if (strcmp(t, "rtl") == 0) warn(p->j, "ctx.direction \"rtl\" isn't available: use textAlign%s", ""); break;
    case P_WORDS: if (strtof(t, NULL) != 0) warn(p->j, "ctx.wordSpacing isn't available%s: use letterSpacing, or draw the words one by one", ""); break;
    case P_DIGITS: s->digits = strstr(t, "tabular") != NULL; fit_font(s); break;
    case P_CAPS: s->caps = strstr(t, "small-caps") || strstr(t, "petite"); fit_font(s); break;
    case P_STRETCH: {
        static const struct { const char *w; float v; } W[] = {{"ultra-condensed", .5f}, {"extra-condensed", .625f}, {"semi-condensed", .875f}, {"condensed", .75f}, {"semi-expanded", 1.125f}, {"extra-expanded", 1.5f}, {"ultra-expanded", 2}, {"expanded", 1.25f}, {"normal", 0}};
        for (size_t k = 0; k < sizeof(W) / sizeof(W[0]); k++) if (strcmp(t, W[k].w) == 0) s->stretch = W[k].v;
        if (strchr(t, '%')) s->stretch = strtof(t, NULL) / 100;
        fit_font(s);
        break;
    }
    default: break;
    }
    JS_FreeCString(cx, t);
    return JS_UNDEFINED;
}

static const JSCFunctionListEntry CTX[] = {
    VERBS(ctx_verb),
#define DO(n, a, m) JS_CFUNC_MAGIC_DEF(n, a, ctx_do, m)
    DO("save", 0, M_SAVE), DO("restore", 0, M_RESTORE), DO("beginPath", 0, M_BEGIN), DO("fillRect", 4, M_FILL_RECT), DO("strokeRect", 4, M_STROKE_RECT),
    DO("clearRect", 4, M_CLEAR_RECT), DO("translate", 2, M_TRANSLATE), DO("rotate", 1, M_ROTATE), DO("scale", 2, M_SCALE), DO("transform", 6, M_TRANSFORM),
    DO("setTransform", 6, M_SET), DO("resetTransform", 0, M_RESET_M), DO("reset", 0, M_RESET), DO("scrollPathIntoView", 0, M_NOTHING),
    JS_CFUNC_MAGIC_DEF("fill", 0, ctx_draw, D_FILL), JS_CFUNC_MAGIC_DEF("stroke", 0, ctx_draw, D_STROKE), JS_CFUNC_MAGIC_DEF("clip", 0, ctx_draw, D_CLIP),
    JS_CFUNC_MAGIC_DEF("isPointInPath", 2, ctx_draw, D_IN_PATH), JS_CFUNC_MAGIC_DEF("isPointInStroke", 2, ctx_draw, D_IN_STROKE),
    JS_CFUNC_MAGIC_DEF("fillText", 3, ctx_text, 0), JS_CFUNC_MAGIC_DEF("strokeText", 3, ctx_text, 1), JS_CFUNC_DEF("measureText", 1, ctx_measure),
    JS_CFUNC_DEF("setLineDash", 1, ctx_dash_set), JS_CFUNC_DEF("getLineDash", 0, ctx_dash_get), JS_CFUNC_DEF("getTransform", 0, ctx_get_transform),
    JS_CFUNC_MAGIC_DEF("createLinearGradient", 4, ctx_gradient, C2D_LINEAR), JS_CFUNC_MAGIC_DEF("createRadialGradient", 6, ctx_gradient, C2D_RADIAL),
    JS_CFUNC_MAGIC_DEF("createConicGradient", 3, ctx_gradient, C2D_CONIC),
    JS_CFUNC_MAGIC_DEF("createPattern", 2, ctx_missing, 0), JS_CFUNC_MAGIC_DEF("drawFocusIfNeeded", 1, ctx_missing, 1),
    JS_CFUNC_DEF("drawImage", 3, ctx_image), JS_CFUNC_DEF("createImageData", 2, ctx_new_data), JS_CFUNC_DEF("getImageData", 4, ctx_get_data), JS_CFUNC_DEF("putImageData", 3, ctx_put_data),
#define PR(n, m) JS_CGETSET_MAGIC_DEF(n, ctx_get, ctx_set, m)
    PR("fillStyle", P_FILL), PR("strokeStyle", P_STROKE), PR("lineWidth", P_WIDTH), PR("lineCap", P_CAP), PR("lineJoin", P_JOIN), PR("miterLimit", P_MITER),
    PR("lineDashOffset", P_DASH_OFF), PR("globalAlpha", P_ALPHA), PR("globalCompositeOperation", P_BLEND), PR("font", P_FONT), PR("textAlign", P_ALIGN), PR("textBaseline", P_BASE),
    PR("letterSpacing", P_SPACING), PR("shadowColor", P_SHADOW), PR("shadowBlur", P_BLUR), PR("shadowOffsetX", P_SX), PR("shadowOffsetY", P_SY), PR("imageSmoothingEnabled", P_SMOOTH),
    PR("canvas", P_CANVAS), PR("imageSmoothingQuality", P_IGNORE), PR("filter", P_FILTER), PR("direction", P_DIRECTION), PR("fontKerning", P_IGNORE), PR("textRendering", P_IGNORE),
    PR("wordSpacing", P_WORDS), PR("fontStretch", P_STRETCH), PR("fontVariantCaps", P_CAPS), PR("fontVariantNumeric", P_DIGITS),
};

/* ---- canvas と別紙 ---- */

static void pen_end(JSRuntime *rt, JSValue v) { (void)rt; pen_t *p = JS_GetOpaque(v, k_ctx); c2d_free_mem(p); }
static void sheet_end(JSRuntime *rt, JSValue v) {
    (void)rt;
    pen_t *p = JS_GetOpaque(v, k_sheet);
    if (p) { p->j->sheets--; p->j->sheet_area -= c2d_width(p->c) * c2d_height(p->c); c2d_free(p->c); c2d_free_mem(p); }
}
static JSValue make_ctx(JSContext *cx, cjs_t *j, c2d_t *c) {
    pen_t *p = c2d_calloc(1, sizeof(*p));
    if (!p) return no_room(cx);
    *p = (pen_t){j, c, false};
    JSValue v = JS_NewObjectClass(cx, (int)k_ctx);
    if (JS_IsException(v)) c2d_free_mem(p); else JS_SetOpaque(v, p);
    return v;
}
FN(sheet_ctx) {
    (void)argc; (void)argv;
    pen_t *p = JS_GetOpaque2(cx, self, k_sheet);
    if (!p) return JS_EXCEPTION;
    JSValue v = JS_GetPropertyStr(cx, self, "__ctx");   /* 1 枚に 1 つ */
    if (JS_IsObject(v)) return v;
    JS_FreeValue(cx, v);
    v = make_ctx(cx, p->j, p->c);
    if (JS_IsException(v)) return v;
    JS_DefinePropertyValueStr(cx, v, "__sheet", JS_DupValue(cx, self), 0);   /* 使っている間、紙が消えないように */
    return v;
}
static bool sheet_fits(JSContext *cx, cjs_t *j, int w, int h, int had) {   /* had: 今の広さ（大きさを変えるとき） */
    if (w <= 2048 && h <= 2048 && w * h <= SHEET_AREA && j->sheet_area - had + w * h <= 2 * SHEET_AREA) return true;
    if (w > 2048 || h > 2048 || w * h > SHEET_AREA) JS_ThrowRangeError(cx, "an offscreen canvas can be at most 2048 wide or tall, and 640x480 pixels in area (asked for %dx%d)", w, h);
    else JS_ThrowRangeError(cx, "the offscreen canvases together are too big: at most two of 640x480 pixels in total. Create them once, outside draw(), and only as big as needed");
    return false;
}
FN(sheet_new) {
    (void)self;
    cjs_t *j = of(cx);
    float v[2];
    nums(cx, argc, argv, v, 2);
    int w = v[0] >= 1 ? (int)v[0] : isfinite(v[0]) ? 1 : 300, h = v[1] >= 1 ? (int)v[1] : isfinite(v[1]) ? 1 : 150;
    if (j->sheets >= MAX_SHEETS) return JS_ThrowRangeError(cx, "too many canvases: 64 at most. Create them once, outside draw()");
    if (!sheet_fits(cx, j, w, h, 0)) return JS_EXCEPTION;
    pen_t *p = c2d_calloc(1, sizeof(*p));
    if (!p || !(p->c = c2d_new(w, h))) { c2d_free_mem(p); return no_room(cx); }
    p->j = j;
    c2d_as_sheet(p->c);
    JSValue o = JS_NewObjectClass(cx, (int)k_sheet);
    if (JS_IsException(o)) { c2d_free(p->c); c2d_free_mem(p); return o; }
    JS_SetOpaque(o, p);
    j->sheets++;
    j->sheet_area += w * h;
    return o;
}
static JSValue sheet_get(JSContext *cx, JSValueConst self, int magic) {
    pen_t *p = JS_GetOpaque2(cx, self, k_sheet);
    if (!p) return JS_EXCEPTION;
    return JS_NewInt32(cx, magic ? c2d_height(p->c) : c2d_width(p->c));
}
static JSValue sheet_set(JSContext *cx, JSValueConst self, JSValueConst v, int magic) {
    pen_t *p = JS_GetOpaque2(cx, self, k_sheet);
    if (!p) return JS_EXCEPTION;
    float x = num(cx, v);
    int w = c2d_width(p->c), h = c2d_height(p->c), had = w * h;
    if (!isfinite(x)) return JS_UNDEFINED;
    *(magic ? &h : &w) = x >= 1 ? x > 30000 ? 30000 : (int)x : 1;
    if (!sheet_fits(cx, p->j, w, h, had)) return JS_EXCEPTION;
    c2d_resize(p->c, w, h);
    p->j->sheet_area += w * h - had;
    return JS_UNDEFINED;
}
FN(sheet_self) { (void)argc; (void)argv; return JS_DupValue(cx, self); }
static const JSCFunctionListEntry SHEET[] = {JS_CFUNC_DEF("getContext", 1, sheet_ctx), JS_CFUNC_DEF("transferToImageBitmap", 0, sheet_self),
    JS_CGETSET_MAGIC_DEF("width", sheet_get, sheet_set, 0), JS_CGETSET_MAGIC_DEF("height", sheet_get, sheet_set, 1)};

static JSValue main_size_get(JSContext *cx, JSValueConst self, int magic) { (void)self; cjs_t *j = of(cx); return JS_NewInt32(cx, magic ? c2d_height(j->c) : c2d_width(j->c)); }
static JSValue main_size_set(JSContext *cx, JSValueConst self, JSValueConst v, int magic) {   /* 大きさは変えられない。決まりどおり、中身と状態は消える */
    (void)self;
    cjs_t *j = of(cx);
    float x = num(cx, v);
    int now = magic ? c2d_height(j->c) : c2d_width(j->c);
    if (isfinite(x) && (int)x != now) { char b[80]; snprintf(b, sizeof(b), "canvas.%s stays %d", magic ? "height" : "width", now); warn(j, "%s", b); }
    c2d_reset(j->c);
    c2d_clear_rect(j->c, 0, 0, (float)c2d_width(j->c), (float)c2d_height(j->c));
    return JS_UNDEFINED;
}
FN(main_ctx) { UNUSED; JSValue G = JS_GetGlobalObject(cx), v = JS_GetPropertyStr(cx, G, "__ctx"); JS_FreeValue(cx, G); return v; }
static const JSCFunctionListEntry MAIN[] = {JS_CFUNC_DEF("getContext", 1, main_ctx), JS_CGETSET_MAGIC_DEF("width", main_size_get, main_size_set, 0), JS_CGETSET_MAGIC_DEF("height", main_size_get, main_size_set, 1)};

/* ---- car ---- */

static JSValue car_get(JSContext *cx, JSValueConst self, int magic) {
    (void)self;
    cjs_t *j = of(cx);
    j->used |= 1ull << magic;
    if (j->h.fields[magic].kind == CJS_TEXT) return JS_NewString(cx, j->h.text(j->h.arg, magic));
    double v = j->h.number(j->h.arg, magic);
    return j->h.fields[magic].kind == CJS_FLAG ? JS_NewBool(cx, v > 0) : JS_NewFloat64(cx, v);
}
static JSValue car_list(JSContext *cx, JSValueConst self, int magic) {
    (void)self;
    cjs_t *j = of(cx);
    double v[128];
    j->used_lists |= 1u << magic;
    int n = j->h.list(j->h.arg, j->h.lists[magic], v, COUNT(v));
    JSValue a = JS_NewArray(cx);
    for (int i = 0; i < n; i++) JS_SetPropertyUint32(cx, a, (uint32_t)i, JS_NewFloat64(cx, v[i]));
    return a;
}
static JSValue car_trip(JSContext *cx, JSValueConst self, int magic) {
    (void)self; (void)magic;
    cjs_t *j = of(cx);
    const char *const *k;
    double v[32];
    int n = j->h.trip(j->h.arg, &k, v, COUNT(v));
    JSValue o = JS_NewObject(cx);
    for (int i = 0; i < n; i++) JS_SetPropertyStr(cx, o, k[i], JS_NewFloat64(cx, v[i]));
    return o;
}
FN(car_history) {
    (void)self;
    if (late(cx)) return JS_EXCEPTION;
    cjs_t *j = of(cx);
    const char *k = argc > 0 ? JS_ToCString(cx, argv[0]) : NULL;
    if (!k) return JS_ThrowTypeError(cx, "car.history(name, seconds, points): the name is missing");
    float sec = argc > 1 ? num(cx, argv[1]) : 600, pts = argc > 2 ? num(cx, argv[2]) : 160;
    if (!(sec > 0)) sec = 600;
    int cap = pts >= 2 ? pts > 400 ? 400 : (int)pts : 160;
    for (int i = 0; i < j->h.field_count; i++) if (strcmp(j->h.fields[i].key, k) == 0) j->used |= 1ull << i;
    cjs_point_t *p = c2d_malloc((size_t)cap * sizeof(*p));
    int n = p ? j->h.history(j->h.arg, k, sec, p, cap) : 0;
    if (n < 0) warn(j, "car.history: there is no history for \"%s\"", k);
    JS_FreeCString(cx, k);
    JSValue a = JS_NewArray(cx);
    for (int i = 0; i < n; i++) {
        JSValue o = JS_NewObject(cx);
        JS_DefinePropertyValue(cx, o, j->a_t, JS_NewFloat64(cx, p[i].t), JS_PROP_C_W_E);
        JS_DefinePropertyValue(cx, o, j->a_v, JS_NewFloat64(cx, p[i].v), JS_PROP_C_W_E);
        JS_DefinePropertyValue(cx, o, j->a_min, JS_NewFloat64(cx, p[i].lo), JS_PROP_C_W_E);
        JS_DefinePropertyValue(cx, o, j->a_max, JS_NewFloat64(cx, p[i].hi), JS_PROP_C_W_E);
        JS_SetPropertyUint32(cx, a, (uint32_t)i, o);
    }
    c2d_free_mem(p);
    return a;
}

/* ---- 本体の関数（prelude.js だけが使う __n） ---- */

/* toFixed の速い道。エンジンのものは正確だが、この CPU では 1 回 0.5 ms かかる。読めていない値は「--」 */
FN(n_fix) {
    (void)self;
    double x = NAN;
    int32_t d = 0;
    char b[40];
    if (argc > 0 && JS_ToFloat64(cx, &x, argv[0])) return JS_EXCEPTION;
    if (argc > 1 && !JS_IsUndefined(argv[1]) && JS_ToInt32(cx, &d, argv[1])) return JS_EXCEPTION;
    if (!isfinite(x)) return JS_NewString(cx, "--");
    static const double P[] = {1, 10, 100, 1000, 10000, 100000, 1000000};
    if (d < 0 || d > 6 || fabs(x) >= 2e9) return JS_UNDEFINED;   /* あとはエンジンに任せる */
    uint64_t v = (uint64_t)(fabs(x) * P[d] + 0.5);
    uint32_t part = (uint32_t)(v % 1000000000u), high = (uint32_t)(v / 1000000000u);
    char g[24];                            /* 下の桁から */
    int m = 0, k = 0;
    if (high) { for (int i = 0; i < 9; i++) { g[m++] = (char)('0' + part % 10); part /= 10; } part = high; }
    do { g[m++] = (char)('0' + part % 10); part /= 10; } while (part);
    while (m <= d) g[m++] = '0';
    if (x < 0 && v) b[k++] = '-';
    while (m) { b[k++] = g[--m]; if (m == d && d) b[k++] = '.'; }
    b[k] = 0;
    return JS_NewString(cx, b);
}
FN(n_now) { UNUSED; cjs_t *j = of(cx); return JS_NewInt64(cx, j->h.now_ms(j->h.arg)); }
enum { N_LOG, N_SAVE, N_ACT, N_MISS };
FM(n_text) {
    (void)self;
    cjs_t *j = of(cx);
    const char *a = argc > 0 ? JS_ToCString(cx, argv[0]) : NULL, *b = argc > 1 ? JS_ToCString(cx, argv[1]) : NULL;
    if (a && magic == N_LOG) j->h.log(j->h.arg, a, b ? b : "");
    else if (a && magic == N_SAVE) { if (strlen(a) <= 16384) j->h.save(j->h.arg, a); else warn(j, "localStorage holds at most 16 KB: not saved%s", ""); }
    else if (a && magic == N_ACT) j->h.act(j->h.arg, a, b ? b : "{}");
    else if (a && magic == N_MISS) warn(j, "car.%s doesn't exist. See the list of car values in PROGRAMS.md", a);
    JS_FreeCString(cx, a);
    JS_FreeCString(cx, b);
    return JS_UNDEFINED;
}
FM(n_load) {
    UNUSED;
    cjs_t *j = of(cx);
    char *s = magic ? j->h.data(j->h.arg) : j->h.load(j->h.arg);
    JSValue v = s ? JS_NewString(cx, s) : JS_NULL;
    c2d_free_mem(s);
    return v;
}
FM(n_file) {
    (void)self;
    cjs_t *j = of(cx);
    const char *s = argc > 0 ? JS_ToCString(cx, argv[0]) : NULL;
    int id = s ? j->h.file(j->h.arg, s, magic) : 0;
    JS_FreeCString(cx, s);
    return JS_NewInt32(cx, id);
}
static bool pic_add(cjs_t *j, int id, c2d_image_t *im) {   /* im は中で参照を持つ */
    if (j->npics >= j->cap_pics) {
        pic_t *p = c2d_realloc(j->pics, (size_t)(j->cap_pics + 8) * sizeof(*p));
        if (!p) return false;
        j->pics = p;
        j->cap_pics += 8;
    }
    j->pics[j->npics++] = (pic_t){id, c2d_image_ref(im)};
    return true;
}
FN(n_picture) {                        /* base64 の PNG・JPEG → [番号, 幅, 高さ]。読めなければ null */
    (void)self;
    cjs_t *j = of(cx);
    size_t len = 0, n = 0;
    const char *s = argc > 0 ? JS_ToCStringLen(cx, &len, argv[0]) : NULL;
    uint8_t *d = s ? c2d_malloc(len + 4) : NULL;
    uint32_t v = 0;
    int bits = 0;
    for (size_t i = 0; d && i < len && s[i] != '='; i++) {
        int c = s[i], k = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' || c == '-' ? 62 : c == '/' || c == '_' ? 63 : -1;
        if (k < 0) continue;           /* 改行など */
        v = v << 6 | (uint32_t)k;
        if ((bits += 6) >= 8) d[n++] = (uint8_t)(v >> (bits -= 8));
    }
    c2d_image_t *im = d ? canvas_decode(d, n, 640, 480) : NULL;
    int id = -1 - j->npics;            /* 取り寄せた絵の番号（1 以上）と重ならないように、負の数 */
    JSValue r = JS_NULL;
    if (im && pic_add(j, id, im)) {
        r = JS_NewArray(cx);
        JS_SetPropertyUint32(cx, r, 0, JS_NewInt32(cx, id));
        JS_SetPropertyUint32(cx, r, 1, JS_NewInt32(cx, im->w));
        JS_SetPropertyUint32(cx, r, 2, JS_NewInt32(cx, im->h));
    }
    c2d_image_unref(im);
    c2d_free_mem(d);
    JS_FreeCString(cx, s);
    return r;
}
FN(n_raw) {                            /* (ecu, request, seconds) → 番号。だめなら理由（文字） */
    (void)self;
    cjs_t *j = of(cx);
    const char *e = argc > 0 ? JS_ToCString(cx, argv[0]) : NULL, *q = argc > 1 ? JS_ToCString(cx, argv[1]) : NULL, *why = "no reason given";
    float every = argc > 2 ? num(cx, argv[2]) : 0;
    int id = e && q ? j->h.raw(j->h.arg, e, q, isfinite(every) && every > 0 ? every : 0, &why) : 0;
    JSValue r = id > 0 ? JS_NewInt32(cx, id) : JS_NewString(cx, why);
    JS_FreeCString(cx, e);
    JS_FreeCString(cx, q);
    return r;
}
FN(n_signal) {                         /* (名前, 何秒前までなら使うか) → 数・数の一覧・だめな理由（文字） */
    (void)self;
    cjs_t *j = of(cx);
    enum { MOST = 400 };
    const char *k = argc > 0 ? JS_ToCString(cx, argv[0]) : NULL, *why = "car.get isn't available here";
    float age = argc > 1 ? num(cx, argv[1]) : 0;
    double one[4] = {NAN}, *v = one;
    int n = k && j->h.signal ? j->h.signal(j->h.arg, k, isfinite(age) ? age : 0, one, 4, &why) : -1;
    if (n == 4) {                      /* 一覧らしい: 広い所で読み直す */
        double *all = c2d_malloc(sizeof(double) * MOST);
        if (all) { v = all; n = j->h.signal(j->h.arg, k, isfinite(age) ? age : 0, all, MOST, &why); }
    }
    JSValue r;
    if (n == -2) r = JS_NewArray(cx);                 /* まだ読めていない一覧 */
    else if (n < 0) r = JS_NewString(cx, why);
    else if (n < 2) r = JS_NewFloat64(cx, n ? v[0] : NAN);
    else { r = JS_NewArray(cx); for (int i = 0; i < n; i++) JS_SetPropertyUint32(cx, r, (uint32_t)i, JS_NewFloat64(cx, v[i])); }
    if (v != one) c2d_free_mem(v);
    JS_FreeCString(cx, k);
    return r;
}
FN(n_has) {
    (void)self;
    cjs_t *j = of(cx);
    const char *k = argc > 0 ? JS_ToCString(cx, argv[0]) : NULL;
    bool yes = k && (!j->h.has || j->h.has(j->h.arg, k));
    JS_FreeCString(cx, k);
    return JS_NewBool(cx, yes);
}
FN(n_info) {
    (void)self;
    cjs_t *j = of(cx);
    int32_t i = 0;
    if (argc > 0) JS_ToInt32(cx, &i, argv[0]);
    const char *s = j->h.info ? j->h.info(j->h.arg, i) : NULL;
    return JS_NewString(cx, s ? s : "");
}
FN(n_raw_stop) { (void)self; cjs_t *j = of(cx); int32_t id = 0; if (argc > 0) JS_ToInt32(cx, &id, argv[0]); j->h.raw_stop(j->h.arg, id); return JS_UNDEFINED; }
FN(n_shared_get) {
    (void)self;
    cjs_t *j = of(cx);
    double v = 0;
    char *t = NULL;
    const char *k = argc > 0 ? JS_ToCString(cx, argv[0]) : NULL;
    int kind = k ? j->h.shared_get(j->h.arg, k, &v, &t) : 0;
    JS_FreeCString(cx, k);
    JSValue r = kind == 1 ? JS_NewFloat64(cx, v) : kind == 2 && t ? JS_ParseJSON(cx, t, strlen(t), "shared") : JS_UNDEFINED;
    c2d_free_mem(t);
    return r;
}
FN(n_shared_set) {
    (void)self;
    cjs_t *j = of(cx);
    const char *k = argc > 0 ? JS_ToCString(cx, argv[0]) : NULL;
    bool ok = true;
    if (!k) return JS_EXCEPTION;
    if (argc < 2 || JS_IsUndefined(argv[1])) j->h.shared_set(j->h.arg, k, 0, 0, NULL);
    else if (JS_IsNumber(argv[1])) {
        for (int i = 0; i < j->h.field_count; i++) if (strcmp(j->h.fields[i].key, k) == 0) warn(j, "shared.%s has the name of a car value, so car.history gives the car's own numbers: use another name", k);
        double d = 0; JS_ToFloat64(cx, &d, argv[1]); ok = j->h.shared_set(j->h.arg, k, 1, d, NULL); }
    else {
        JSValue s = JS_JSONStringify(cx, argv[1], JS_UNDEFINED, JS_UNDEFINED);
        const char *t = JS_IsString(s) ? JS_ToCString(cx, s) : NULL;
        ok = t && strlen(t) <= 4096 && j->h.shared_set(j->h.arg, k, 2, 0, t);
        JS_FreeCString(cx, t);
        JS_FreeValue(cx, s);
    }
    if (!ok) warn(j, "shared.%s wasn't stored: at most 48 names, 4 KB each", k);
    JS_FreeCString(cx, k);
    return JS_UNDEFINED;
}
FN(n_shared_keys) {
    UNUSED;
    cjs_t *j = of(cx);
    char b[48];
    JSValue a = JS_NewArray(cx);
    for (int i = 0; j->h.shared_key(j->h.arg, i, b, sizeof(b)) > 0; i++) JS_SetPropertyUint32(cx, a, (uint32_t)i, JS_NewString(cx, b));
    return a;
}
/* 試し描きの時計を合わせる（1970 年からの ms）と、少なくとも何 ms 動かすか */
FM(n_trial) {
    (void)self;
    cjs_t *j = of(cx);
    double v = 0;
    if (argc < 1 || JS_ToFloat64(cx, &v, argv[0]) || !isfinite(v) || !j->h.trial) return JS_UNDEFINED;
    if (magic) j->least = v > 0 && v < 60000 ? (int)v : j->least; else if (j->h.wall_ms) j->shift = (int64_t)v - j->h.wall_ms(j->h.arg);
    return JS_NewInt64(cx, j->shift);
}
FN(n_device) { (void)self; cjs_t *j = of(cx); const char *k = argc > 0 ? JS_ToCString(cx, argv[0]) : NULL; double v = k ? j->h.device(j->h.arg, k) : NAN; JS_FreeCString(cx, k); return JS_NewFloat64(cx, v); }
FN(n_hw) {                             /* (op, a, b, c, bytes) → Uint8Array。だめなら理由（文字） */
    (void)self;
    cjs_t *j = of(cx);
    int32_t v[3] = {0};
    const char *op = argc > 0 ? JS_ToCString(cx, argv[0]) : NULL, *why = "there are no parts here: this is a stand-in on a PC. Pretend their answers with \"with\": {\"i2c\": {\"0x44\": {\"0xfd\": [1, 2, 3], \"receive\": [1, 2, 3]}}} (0xfd: what read(0xfd, 3) gives; receive: what receive(3) gives)";
    for (int i = 0; i < 3 && i + 1 < argc; i++) JS_ToInt32(cx, &v[i], argv[i + 1]);
    size_t n = 0, off = 0, each = 0, all = 0;
    const uint8_t *in = NULL;
    JSValue ab = argc > 4 && JS_IsObject(argv[4]) ? JS_GetTypedArrayBuffer(cx, argv[4], &off, &n, &each) : JS_UNDEFINED;
    if (JS_IsException(ab)) { JS_FreeCString(cx, op); return ab; }
    if (JS_IsObject(ab)) { in = JS_GetArrayBuffer(cx, &all, ab); if (in) in += off; else n = 0; }
    enum { CAP = 1600 };
    uint8_t *out = c2d_malloc(CAP);
    int got = op && out && j->h.hw ? j->h.hw(j->h.arg, op, v[0], v[1], v[2], in, in ? n : 0, out, CAP, &why) : -1;
    JS_FreeValue(cx, ab);
    JS_FreeCString(cx, op);
    JSValue r;
    if (got < 0) r = JS_NewString(cx, why); else r = JS_NewUint8ArrayCopy(cx, out, (size_t)got);
    c2d_free_mem(out);
    return r;
}
FN(n_page) { (void)self; cjs_t *j = of(cx); char b[40]; float i = argc > 0 ? num(cx, argv[0]) : -1; return j->h.page && j->h.page(j->h.arg, (int)i, b, sizeof(b)) ? JS_NewString(cx, b) : JS_UNDEFINED; }
FN(n_motion) {                         /* (数) → {hz, x, y, z}。x・y・z は Float32Array */
    (void)self;
    cjs_t *j = of(cx);
    float want = argc > 0 ? num(cx, argv[0]) : 256;
    int n = want >= 2 ? want > 512 ? 512 : (int)want : 256;
    float *a = c2d_malloc((size_t)n * 3 * sizeof(float));
    double hz = 0;
    int got = a && j->h.motion ? j->h.motion(j->h.arg, n, a, a + n, a + 2 * n, &hz) : 0;
    JSValue o = JS_NewObject(cx);
    JS_SetPropertyStr(cx, o, "hz", JS_NewFloat64(cx, hz));
    for (int k = 0; k < 3; k++) {
        JSValue b = JS_NewArrayBufferCopy(cx, (const uint8_t *)(a ? a + k * n : (float[]){0}), (size_t)got * sizeof(float));
        JS_SetPropertyStr(cx, o, (const char *[]){"x", "y", "z"}[k], JS_NewTypedArray(cx, 1, &b, JS_TYPED_ARRAY_FLOAT32));
        JS_FreeValue(cx, b);
    }
    c2d_free_mem(a);
    return o;
}
static const JSCFunctionListEntry NATIVE[] = {JS_CFUNC_DEF("motion", 1, n_motion), JS_CFUNC_DEF("now", 0, n_now), JS_CFUNC_DEF("fix", 2, n_fix), JS_CFUNC_MAGIC_DEF("log", 2, n_text, N_LOG), JS_CFUNC_MAGIC_DEF("save", 1, n_text, N_SAVE),
    JS_CFUNC_MAGIC_DEF("act", 2, n_text, N_ACT), JS_CFUNC_MAGIC_DEF("miss", 1, n_text, N_MISS), JS_CFUNC_MAGIC_DEF("load", 0, n_load, 0), JS_CFUNC_MAGIC_DEF("data", 0, n_load, 1),
    JS_CFUNC_DEF("picture", 1, n_picture), JS_CFUNC_MAGIC_DEF("file", 1, n_file, 0), JS_CFUNC_MAGIC_DEF("image", 1, n_file, 1), JS_CFUNC_DEF("signal", 2, n_signal), JS_CFUNC_DEF("has", 1, n_has), JS_CFUNC_DEF("info", 1, n_info), JS_CFUNC_DEF("raw", 3, n_raw), JS_CFUNC_DEF("unraw", 1, n_raw_stop),
    JS_CFUNC_DEF("sget", 1, n_shared_get), JS_CFUNC_DEF("sset", 2, n_shared_set), JS_CFUNC_DEF("skeys", 0, n_shared_keys), JS_CFUNC_DEF("dev", 1, n_device), JS_CFUNC_DEF("page", 1, n_page), JS_CFUNC_DEF("hw", 5, n_hw),
    JS_CFUNC_MAGIC_DEF("clock", 1, n_trial, 0), JS_CFUNC_MAGIC_DEF("until", 1, n_trial, 1)};

/* ---- 動かす ---- */

#ifdef CJS_NG
#define JS_BOOL bool
static int too_long(JSContext *cx, void *arg) {
    (void)cx;
#else
static int too_long(JSRuntime *rt, void *arg) {
    (void)rt;
#endif
    cjs_t *j = arg;
    if (!j->until || j->h.real_ms(j->h.arg) < j->until) return 0;
    j->timeout = true;
    return 1;
}

static void keep_line(cjs_t *j, cjs_error_t *e) {   /* 間違いのあった行を写す */
    const char *s = j->src;
    for (int i = 1; s && i < e->line; i++) { s = strchr(s, '\n'); if (s) s++; }
    if (!s || e->line < 1) return;
    while (*s == ' ' || *s == '\t') s++;
    snprintf(e->code, sizeof(e->code), "%.*s", (int)strcspn(s, "\r\n"), s);
    c2d_whole(e->code);
}
/* 投げられたものから、文と場所を読む。中でプログラムの toString() や stack の口が動くことがあるので、時間を切っておく */
static void read_thrown(cjs_t *j, JSValueConst x, char *text, size_t cap, int *line, int *column) {
    JSContext *cx = j->cx;
    int64_t keep = j->until;
    bool late = j->timeout;
    j->until = j->h.real_ms(j->h.arg) + 200;
    const char *s = JS_ToCString(cx, x);
    if (!s) JS_FreeValue(cx, JS_GetException(cx));
    snprintf(text, cap, "%s", s ? s : "an error whose text can't be read");
    c2d_whole(text);
    JS_FreeCString(cx, s);
    *line = *column = 0;
    if (JS_IsObject(x)) {
        JSValue st = JS_GetPropertyStr(cx, x, "stack");
        if (JS_IsException(st)) JS_FreeValue(cx, JS_GetException(cx));
        const char *t = JS_IsString(st) ? JS_ToCString(cx, st) : NULL;
        for (const char *p = t; p && (p = strstr(p, FILE_NAME ":")); p++) if (sscanf(p + sizeof(FILE_NAME), "%d:%d", line, column) >= 1) break;   /* 自分のファイルで、いちばん内側 */
        JS_FreeCString(cx, t);
        JS_FreeValue(cx, st);
    }
    j->until = keep;
    j->timeout = late;
}
static void hint(cjs_error_t *e) {   /* 書き方がこの機器に合わないせいの間違いには、直し方を足す */
    if (strncmp(e->text, "SyntaxError", 11) != 0) return;
    static const struct { const char *word, *say; } W[] = {
        {"import ", "import isn't available: this is one plain script, and canvas, ctx, car, sci, hana are already there"},
        {"import(", "import isn't available: this is one plain script, and canvas, ctx, car, sci, hana are already there"},
        {"interface ", "TypeScript isn't available: write plain JavaScript, without types"},
        {"enum ", "TypeScript isn't available: write plain JavaScript, without types"},
        {": number", "TypeScript isn't available: write plain JavaScript, without types"},
        {": string", "TypeScript isn't available: write plain JavaScript, without types"},
        {": any", "TypeScript isn't available: write plain JavaScript, without types"},
        {" as ", "TypeScript isn't available: write plain JavaScript, without types"},
        {"<div", "JSX and HTML inside the script aren't available: draw with ctx"},
    };
    for (int i = 0; i < COUNT(W); i++) if (strstr(e->code, W[i].word)) { size_t n = strlen(e->text); snprintf(e->text + n, sizeof(e->text) - n, " (%s)", W[i].say); return; }
}
static bool failed(cjs_t *j, cjs_error_t *e) {   /* 今の例外を読む。いつも false を返す */
    memset(e, 0, sizeof(*e));
    JSValue x = JS_GetException(j->cx);
    e->timeout = j->timeout;
    j->timeout = false;
    read_thrown(j, x, e->text, sizeof(e->text), &e->line, &e->column);
    if (e->timeout) snprintf(e->text, sizeof(e->text), "stopped: it ran too long (an endless loop, or too much work in one frame)");
    e->memory = !e->timeout && (strstr(e->text, "InternalError: out of memory") != NULL || JS_IsNull(x));   /* 足りないと、間違いの説明すら作れず null が飛んでくる */
    bool starved = pool_starved(j->pool) || j->starved;
    j->starved = false;
    if (e->memory && starved) snprintf(e->text, sizeof(e->text), "out of memory: the gadget has no free piece that large left. This program uses %u KB; pictures, offscreen canvases and the background programs share the rest: make them smaller or stop a program", (unsigned)(cjs_memory(j) / 1024));
    else if (e->memory) snprintf(e->text, sizeof(e->text), "out of memory: the program uses more than %u KB. Keep fewer objects: a typed array (Float32Array) needs a fraction of what an array of objects does", (unsigned)(j->limit / 1024));
    if (strstr(e->text, "stack overflow")) snprintf(e->text, sizeof(e->text), "stack overflow: a function calls itself too deeply");
    JS_FreeValue(j->cx, x);
    keep_line(j, e);
    hint(e);
    return false;
}

static bool jobs(cjs_t *j, cjs_error_t *e) {   /* 待っている Promise の続き */
    for (int i = 0; i < 500; i++) {
        JSContext *c;
        int r = JS_ExecutePendingJob(j->rt, &c);
        if (r < 0) return failed(j, e);
        if (r == 0) break;
    }
    bool ok = true;
    for (int i = 0; i < COUNT(j->lost); i++) {
        if (!j->lost[i].promise) continue;
        j->lost[i].promise = NULL;
        if (j->lost[i].bug && ok) {        /* async の中の書き間違い: ふつうの間違いと同じに扱う（黙って止まったままにしない） */
            memset(e, 0, sizeof(*e));
            snprintf(e->text, sizeof(e->text), "%s", j->lost[i].text);
            e->line = j->lost[i].line; e->column = j->lost[i].column;
            keep_line(j, e);
            ok = false;
        } else warn(j, "a Promise failed and nothing catches it: %.120s", j->lost[i].text);
    }
    return ok;
}
static bool call(cjs_t *j, const char *name, int argc, JSValueConst *argv, JSValue *out, int limit_ms, cjs_error_t *e) {
    JSContext *cx = j->cx;
    enter(j);
    j->until = j->h.real_ms(j->h.arg) + limit_ms;
    j->timeout = false;
    JSValue G = JS_GetGlobalObject(cx), f = JS_GetPropertyStr(cx, G, name), r = JS_Call(cx, f, G, argc, argv);
    JS_FreeValue(cx, f);
    JS_FreeValue(cx, G);
    bool ok = !JS_IsException(r);
    if (!ok) failed(j, e);
    else ok = jobs(j, e);
    if (out && ok) *out = r; else JS_FreeValue(cx, r);
    j->until = 0;
    return ok;
}

/* Muse が ``` や HTML ごと送ってきても動くように、プログラムの部分だけ残す（行番号が変わらないよう、ほかは空白にする）。 */
static bool only_script(char *s) {     /* 返りは: 動かせない「onload="…"」の書き方があった */
    char *p = s;
    while (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t') p++;
    if (strncmp(p, "```", 3) == 0) {
        while (*p && *p != '\n') *p++ = ' ';
        char *q = NULL;
        for (char *r = p; (r = strstr(r, "```")); r += 3) q = r;
        if (q) while (*q) { if (*q != '\n') *q = ' '; q++; }
        p = s;
        while (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t') p++;
    }
    if (*p != '<') return false;
    bool in = false, inline_ = false, tag = false;
    for (char *q = s; *q;) {
        if (!in && strncasecmp(q, "<script", 7) == 0) {
            char *e = strchr(q, '>');
            if (!e) return inline_;
            char *src = strstr(q, "src=");
            in = !(src && src < e);
            while (q <= e) { if (*q != '\n') *q = ' '; q++; }
        } else if (in && strncasecmp(q, "</script", 8) == 0) in = false;
        else {
            if (!in) {
                if (*q == '<') tag = true; else if (*q == '>') tag = false;
                if (tag && *q == ' ' && strncasecmp(q + 1, "on", 2) == 0) { const char *k = q + 3; while ((*k >= 'a' && *k <= 'z') || (*k >= 'A' && *k <= 'Z')) k++; inline_ |= *k == '=' && k > q + 5; }
                if (*q != '\n') *q = ' ';
            }
            q++;
        }
    }
    return inline_;
}

static void *m_malloc(void *o, size_t n) { return pool_malloc(o, n); }
static void *m_calloc(void *o, size_t n, size_t k) { void *p = pool_malloc(o, n * k); if (p) memset(p, 0, n * k); return p; }
static void m_free(void *o, void *p) { (void)o; pool_release(p); }
static void *m_realloc(void *o, void *p, size_t n) { return pool_realloc(o, p, n); }
static const JSMallocFunctions MEM = {m_calloc, m_malloc, m_free, m_realloc, pool_size};
/* 乱数の種。エンジンは OS の乱数を求め、無ければ動かない（ESP32 には /dev/urandom が無い）。PC では毎回同じにして、絵を比べられるようにする */
static int entropy(void *o, uint8_t *b, size_t n) {
    (void)o;
#ifdef ESP_PLATFORM
    esp_fill_random(b, n);
#else
    for (size_t i = 0; i < n; i++) b[i] = (uint8_t)(i * 37 + 11);
#endif
    return 0;
}

/* 失敗した Promise。あとから catch が付くことがあるので、ひと区切りつくまで待ってから知らせる。 */
static void rejected(JSContext *cx, JSValueConst promise, JSValueConst reason, JS_BOOL handled, void *arg) {
    cjs_t *j = of(cx);
    void *p = JS_VALUE_GET_PTR(promise);
    (void)arg;
    for (int i = 0; i < COUNT(j->lost); i++) if (j->lost[i].promise == p) j->lost[i].promise = NULL;
    if (handled) return;
    for (int i = 0; i < COUNT(j->lost); i++) {
        if (j->lost[i].promise) continue;
        static const char *const BUG[] = {"ReferenceError", "TypeError", "SyntaxError", "RangeError", "InternalError"};
        char *t = j->lost[i].text;
        read_thrown(j, reason, t, sizeof(j->lost[i].text), &j->lost[i].line, &j->lost[i].column);
        j->lost[i].bug = false;
        for (int k = 0; k < COUNT(BUG); k++) if (strncmp(t, BUG[k], strlen(BUG[k])) == 0) j->lost[i].bug = true;
        j->lost[i].promise = p;
        return;
    }
}

static bool class_of(JSContext *cx, JSClassID *id, const char *name, void (*end)(JSRuntime *, JSValue), const JSCFunctionListEntry *f, int n, JSCFunction *make) {
    JSRuntime *rt = JS_GetRuntime(cx);
#ifdef CJS_NG
    JS_NewClassID(rt, id);
#else
    JS_NewClassID(id);
#endif
    JSClassDef d = {.class_name = name, .finalizer = end};
    if (!JS_IsRegisteredClass(rt, *id) && JS_NewClass(rt, *id, &d) < 0) return false;
    JSValue proto = JS_NewObject(cx);
    JS_SetPropertyFunctionList(cx, proto, f, n);
    if (make) {
        JSValue c = JS_NewCFunction2(cx, make, name, 2, JS_CFUNC_constructor, 0), G = JS_GetGlobalObject(cx);
        JS_SetConstructor(cx, c, proto);
        JS_DefinePropertyValueStr(cx, G, name, c, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        JS_FreeValue(cx, G);
    }
    JS_SetClassProto(cx, *id, proto);
    return true;
}

static void global(JSContext *cx, const char *name, JSValue v) {   /* 同じ名前を const で作り直せるように、変えられる形で置く */
    JSValue G = JS_GetGlobalObject(cx);
    JS_DefinePropertyValueStr(cx, G, name, v, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    JS_FreeValue(cx, G);
}

cjs_t *cjs_new(const cjs_host_t *host, int w, int h, size_t memory) {
    cjs_t *j = c2d_calloc(1, sizeof(*j));
    if (!j) return NULL;
    j->h = *host;
    j->limit = memory;
    j->canvas = JS_UNDEFINED;
    j->c = c2d_new(w, h);
    j->pool = pool_new();
    JSRuntimeOptions ro = {.version = JS_RUNTIME_OPTIONS_VERSION, .malloc_functions = &MEM, .malloc_opaque = j->pool, .random_bytes = entropy};
    j->rt = j->c && j->pool ? JS_NewRuntime3(&ro) : NULL;
    if (!j->rt) { c2d_free(j->c); pool_free(j->pool); c2d_free_mem(j); return NULL; }
    JS_SetMemoryLimit(j->rt, memory);
    JS_SetMaxStackSize(j->rt, CJS_STACK);
    JS_SetInterruptHandler(j->rt, too_long, j);
    JS_SetHostPromiseRejectionTracker(j->rt, rejected, NULL);
    JSContext *cx = j->cx = JS_NewContextRaw(j->rt);
    if (!cx) { cjs_free(j); return NULL; }
    JS_SetContextOpaque(cx, j);
    j->a_t = JS_NewAtom(cx, "t"); j->a_v = JS_NewAtom(cx, "v"); j->a_min = JS_NewAtom(cx, "min"); j->a_max = JS_NewAtom(cx, "max");
    static int (*const PARTS[])(JSContext *) = {JS_AddIntrinsicBaseObjects, JS_AddIntrinsicDate, JS_AddIntrinsicEval, JS_AddIntrinsicRegExp, JS_AddIntrinsicJSON, JS_AddIntrinsicProxy, JS_AddIntrinsicMapSet, JS_AddIntrinsicTypedArrays,
                                                JS_AddIntrinsicPromise, JS_AddIntrinsicDOMException, JS_AddIntrinsicAToB};
    bool ok = !pool_starved(j->pool);
    for (int i = 0; ok && i < COUNT(PARTS); i++) ok = PARTS[i](cx) >= 0 && !pool_starved(j->pool);     /* 作りかけのものを使うと落ちるので、足りなければそこでやめる */
    ok = ok && class_of(cx, &k_ctx, "CanvasRenderingContext2D", pen_end, CTX, COUNT(CTX), NULL) && class_of(cx, &k_grad, "CanvasGradient", grad_end, GRAD, COUNT(GRAD), NULL) &&
         class_of(cx, &k_path, "Path2D", path_end, PATH, COUNT(PATH), path_new) && class_of(cx, &k_sheet, "OffscreenCanvas", sheet_end, SHEET, COUNT(SHEET), sheet_new) && !pool_starved(j->pool);
    if (!ok) { cjs_free(j); return NULL; }
    JSValue canvas = JS_NewObject(cx), ctx = make_ctx(cx, j, j->c), car = JS_NewObject(cx), n = JS_NewObject(cx);
    JS_SetPropertyFunctionList(cx, canvas, MAIN, COUNT(MAIN));
    j->canvas = JS_DupValue(cx, canvas);
    global(cx, "canvas", canvas);
    global(cx, "__ctx", JS_DupValue(cx, ctx));
    global(cx, "ctx", ctx);
    for (int i = 0; i < j->h.field_count && i < 64; i++) {
        JSAtom a = JS_NewAtom(cx, j->h.fields[i].key);
        JSValue f = JS_NewCFunction2(cx, (JSCFunction *)(void *)car_get, j->h.fields[i].key, 0, JS_CFUNC_getter_magic, i);
        JS_DefinePropertyGetSet(cx, car, a, f, JS_UNDEFINED, JS_PROP_ENUMERABLE | JS_PROP_CONFIGURABLE);
        JS_FreeAtom(cx, a);
    }
    for (int i = 0; j->h.lists && j->h.lists[i]; i++) {
        JSAtom a = JS_NewAtom(cx, j->h.lists[i]);
        JS_DefinePropertyGetSet(cx, car, a, JS_NewCFunction2(cx, (JSCFunction *)(void *)car_list, j->h.lists[i], 0, JS_CFUNC_getter_magic, i), JS_UNDEFINED, JS_PROP_ENUMERABLE | JS_PROP_CONFIGURABLE);
        JS_FreeAtom(cx, a);
    }
    JSAtom a = JS_NewAtom(cx, "trip");
    JS_DefinePropertyGetSet(cx, car, a, JS_NewCFunction2(cx, (JSCFunction *)(void *)car_trip, "trip", 0, JS_CFUNC_getter_magic, 0), JS_UNDEFINED, JS_PROP_ENUMERABLE | JS_PROP_CONFIGURABLE);
    JS_FreeAtom(cx, a);
    JS_SetPropertyStr(cx, car, "history", JS_NewCFunction(cx, car_history, "history", 3));
    global(cx, "car", car);
    JS_SetPropertyFunctionList(cx, n, NATIVE, COUNT(NATIVE));
    JS_SetPropertyStr(cx, n, "trial", JS_NewBool(cx, j->h.trial));
    JS_SetPropertyStr(cx, n, "background", JS_NewBool(cx, j->h.background));
    if (j->h.with) JS_SetPropertyStr(cx, n, "with", JS_NewString(cx, j->h.with));
    enter(j);
    canvas_sci(cx, n);
    global(cx, "__n", n);
    if (pool_starved(j->pool)) { cjs_free(j); return NULL; }
    j->until = j->h.real_ms(j->h.arg) + LOAD_MS;
    JSValue r = JS_EXCEPTION;
#ifdef ESP_PLATFORM                 /* 前もって訳しておいたもの（CMakeLists.txt）。エンジンの版が合わなければ、下で元の文から */
    if (e_prelude - s_prelude > 16) {
        r = JS_ReadObject(cx, s_prelude, (size_t)(e_prelude - s_prelude), JS_READ_OBJ_BYTECODE);
        if (JS_IsException(r)) JS_FreeValue(cx, JS_GetException(cx)); else { r = JS_EvalFunction(cx, r); if (JS_IsException(r)) j->until = 0; }
    }
    if (JS_IsException(r) && !JS_HasException(cx))
#endif
    r = JS_Eval(cx, cjs_prelude, strlen(cjs_prelude), "prelude.js", JS_EVAL_TYPE_GLOBAL);
    j->until = 0;
    if (JS_IsException(r)) {
        cjs_error_t e;
        failed(j, &e);
        j->h.log(j->h.arg, "error", e.text);
        cjs_free(j);
        return NULL;
    }
    JS_FreeValue(cx, r);
    c2d_dirty(j->c);
    return j;
}

void cjs_free(cjs_t *j) {
    if (!j) return;
    if (j->cx) {
        const JSAtom A[] = {j->a_t, j->a_v, j->a_min, j->a_max};
        for (int i = 0; i < COUNT(A); i++) if (A[i]) JS_FreeAtom(j->cx, A[i]);
        JS_FreeValue(j->cx, j->canvas);
        JS_FreeContext(j->cx);
    }
    if (j->rt) JS_FreeRuntime(j->rt);
    pool_free(j->pool);
    c2d_free(j->c);
    for (int i = 0; i < j->npics; i++) c2d_image_unref(j->pics[i].im);
    c2d_free_mem(j->pics);
    c2d_free_mem(j->src);
    c2d_free_mem(j);
}

static bool draw(cjs_t *j, cjs_error_t *e) {   /* update() と draw() */
    JSValue t = JS_NewInt64(j->cx, j->h.now_ms(j->h.arg));
    return call(j, "__fresh", 1, &t, NULL, TICK_MS, e);
}

bool cjs_load(cjs_t *j, const char *src, size_t len, cjs_error_t *e) {
    c2d_free_mem(j->src);
    j->src = c2d_malloc(len + 1);
    if (!j->src) { memset(e, 0, sizeof(*e)); snprintf(e->text, sizeof(e->text), "out of memory"); e->memory = true; return false; }
    memcpy(j->src, src, len);
    j->src[len] = 0;
    if (only_script(j->src)) warn(j, "handlers written inside HTML tags (onload=\"...\", onclick=\"...\") don't run here: call the function at the end of the script, or use addEventListener%s", "");
    enter(j);
    j->until = j->h.real_ms(j->h.arg) + LOAD_MS;
    j->timeout = false;
    JSValue r = JS_Eval(j->cx, j->src, len, FILE_NAME, JS_EVAL_TYPE_GLOBAL);
    if (JS_IsException(r) && !j->timeout && (strstr(j->src, "await") || strstr(j->src, "export "))) {   /* 1 行も動く前の間違いなら: いちばん外の await と、export を許して読み直す */
        JSValue x = JS_GetException(j->cx);
        char text[80];
        int line, column;
        read_thrown(j, x, text, sizeof(text), &line, &column);
        if (strncmp(text, "SyntaxError", 11) == 0) {
            for (char *p = j->src; (p = strstr(p, "export ")); p += 6) {      /* 行の頭の export だけを空白に */
                const char *q = p;
                while (q > j->src && (q[-1] == ' ' || q[-1] == '\t')) q--;
                if (q > j->src && q[-1] != '\n' && q[-1] != ';') continue;
                memset(p, ' ', strncmp(p + 7, "default ", 8) == 0 ? 15 : 7);
            }
            r = JS_Eval(j->cx, j->src, len, FILE_NAME, JS_EVAL_TYPE_GLOBAL | JS_EVAL_FLAG_ASYNC);
            if (JS_IsException(r)) { JS_FreeValue(j->cx, JS_GetException(j->cx)); JS_Throw(j->cx, x); }
            else {                             /* 終わるまで、draw() や update() は呼ばずに待つ（prelude.js） */
                JS_FreeValue(j->cx, x);
                JSValue G = JS_GetGlobalObject(j->cx), f = JS_GetPropertyStr(j->cx, G, "__main"), was = r;
                r = JS_Call(j->cx, f, G, 1, &was);
                JS_FreeValue(j->cx, was);
                JS_FreeValue(j->cx, f);
                JS_FreeValue(j->cx, G);
            }
        } else JS_Throw(j->cx, x);
    }
    bool ok = !JS_IsException(r);
    if (!ok) failed(j, e);
    JS_FreeValue(j->cx, r);
    ok = ok && jobs(j, e);
    j->until = 0;
    return ok && call(j, "__ready", 0, NULL, NULL, LOAD_MS, e) && draw(j, e);
}

bool cjs_tick(cjs_t *j, bool fresh, int *next_ms, cjs_error_t *e) {
    JSValue t = JS_NewInt64(j->cx, j->h.now_ms(j->h.arg)), r = JS_UNDEFINED;
    if (fresh && !draw(j, e)) return false;
    if (!call(j, "__tick", 1, &t, &r, TICK_MS, e)) return false;
    int32_t n = -1;
    if (JS_IsNumber(r)) JS_ToInt32(j->cx, &n, r);      /* an object (somebody has replaced __tick) would run its valueOf() here, where no time limit holds any more */
    JS_FreeValue(j->cx, r);
    if (next_ms) *next_ms = n;
    return true;
}
bool cjs_touch(cjs_t *j, const char *kind, int x, int y, bool *taken, cjs_error_t *e) {
    JSValue v[3] = {JS_NewString(j->cx, kind), JS_NewInt32(j->cx, x), JS_NewInt32(j->cx, y)}, r = JS_UNDEFINED;
    bool ok = call(j, "__touch", 3, v, &r, TICK_MS, e);
    if (taken) *taken = ok && JS_ToBool(j->cx, r) > 0;
    JS_FreeValue(j->cx, r);
    JS_FreeValue(j->cx, v[0]);
    return ok;
}
bool cjs_event(cjs_t *j, const char *type, cjs_error_t *e) {
    JSValue v = JS_NewString(j->cx, type);
    bool ok = call(j, "__event", 1, &v, NULL, TICK_MS, e);
    JS_FreeValue(j->cx, v);
    return ok;
}
bool cjs_image(cjs_t *j, int id, c2d_image_t *im, cjs_error_t *e) {
    if (im && !pic_add(j, id, im)) im = NULL;
    JSValue v[3] = {JS_NewInt32(j->cx, id), JS_NewInt32(j->cx, im ? im->w : 0), JS_NewInt32(j->cx, im ? im->h : 0)};
    return call(j, "__image", 3, v, NULL, TICK_MS, e);
}
bool cjs_raw(cjs_t *j, int id, const uint8_t *d, int n, const char *why, cjs_error_t *e) {
    JSValue v[3] = {JS_NewInt32(j->cx, id), JS_NULL, JS_NULL};
    if (n >= 0) {
        v[1] = JS_NewArray(j->cx);
        for (int i = 0; i < n; i++) JS_DefinePropertyValueUint32(j->cx, v[1], (uint32_t)i, JS_NewInt32(j->cx, d[i]), JS_PROP_C_W_E);      /* not set: no time limit holds here, and Array.prototype may have a setter */
    } else v[2] = JS_NewString(j->cx, why ? why : "failed");
    bool ok = call(j, "__raw", 3, v, NULL, TICK_MS, e);
    JS_FreeValue(j->cx, v[1]);
    JS_FreeValue(j->cx, v[2]);
    return ok;
}
bool cjs_file(cjs_t *j, int id, const char *text, size_t len, const char *why, cjs_error_t *e) {
    JSValue v[3] = {JS_NewInt32(j->cx, id), text ? JS_NewStringLen(j->cx, text, len) : JS_NULL, text ? JS_NULL : JS_NewString(j->cx, why ? why : "not found")};
    bool ok = call(j, "__file", 3, v, NULL, TICK_MS, e);
    JS_FreeValue(j->cx, v[1]);
    JS_FreeValue(j->cx, v[2]);
    return ok;
}
static int ask_int(cjs_t *j, const char *name) {
    cjs_error_t e;
    JSValue r = JS_UNDEFINED;
    int32_t n = 0;
    if (!call(j, name, 0, NULL, &r, TICK_MS, &e)) return 0;
    if (JS_IsBool(r)) n = JS_ToBool(j->cx, r); else if (JS_IsNumber(r)) JS_ToInt32(j->cx, &n, r);
    JS_FreeValue(j->cx, r);
    return n;
}
int cjs_least(cjs_t *j) { return j->least; }
bool cjs_wants_touch(cjs_t *j) { return ask_int(j, "__wants") > 0; }
bool cjs_wants_drag(cjs_t *j) { return ask_int(j, "__drags") > 0; }
int cjs_moves(cjs_t *j) { return ask_int(j, "__moves"); }
c2d_t *cjs_canvas(cjs_t *j) { return j->c; }
void cjs_screen(cjs_t *j, uint16_t *fb, int stride) { if (!fb) c2d_keep(j->c); j->fb = fb; j->stride = stride; c2d_screen(j->c, fb, stride); }
uint64_t cjs_used(cjs_t *j, uint32_t *lists) { uint64_t u = j->used; if (lists) *lists = j->used_lists; j->used = 0; j->used_lists = 0; return u; }
size_t cjs_memory(cjs_t *j) { JSMemoryUsage m; JS_ComputeMemoryUsage(j->rt, &m); return (size_t)m.malloc_size; }
