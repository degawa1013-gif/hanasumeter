/* test_fonts.c - verifies fonts.bin with stb_truetype and draws the contact sheet.
 *   test_fonts fonts.bin coverage.bin sheet.ppm [fonts-compact.bin]   check everything, draw the contact sheet,
 *                                                    and compare the compact pack with it glyph by glyph
 *   test_fonts fonts.bin --scene scene.txt out.ppm   draw a scene: "size W H", "bg RRGGBB", "rect X Y W H RRGGBB",
 *                                                    "text X Y RRGGBB[@left|center|right] CSS-FONT | STRING"
 * Own work, MIT-0. */
/* stb's rasteriser asserts on rounding noise of nearly horizontal edges; count them instead of aborting */
static int asserts; static int assert_line;
#define STBTT_assert(x) ((x) ? (void)0 : (void)(asserts++, assert_line = __LINE__))
#define STB_TRUETYPE_IMPLEMENTATION
#include "fontpack.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec * 1e-6; }
static uint8_t *slurp(const char *f, size_t *n)
{
    FILE *h = fopen(f, "rb"); if (!h) { perror(f); exit(1); }
    fseek(h, 0, SEEK_END); *n = ftell(h); rewind(h); uint8_t *d = aligned_alloc(16, (*n + 15) & ~(size_t)15); if (fread(d, 1, *n, h) != *n) exit(1); fclose(h); return d;
}
/* outline -> 8-bit coverage through stb's rasteriser; origin at (ox, oy), y down */
static void raster(const fp_seg *s, int n, float sx, float sy, float skew, float ox, float oy, uint8_t *px, int w, int h)
{
    if (n <= 0) return;
    float K = 0; for (int i = 0; i < n; i++) { if (fabsf(s[i].x) > K) K = fabsf(s[i].x); if (fabsf(s[i].y) > K) K = fabsf(s[i].y); if (s[i].op == 'Q') { if (fabsf(s[i].cx) > K) K = fabsf(s[i].cx); if (fabsf(s[i].cy) > K) K = fabsf(s[i].cy); } }
    K = 20000 / (K * (1 + fabsf(skew)) + 1); stbtt_vertex *v = malloc(n * sizeof *v);
    for (int i = 0; i < n; i++) {
        v[i].type = s[i].op == 'M' ? STBTT_vmove : s[i].op == 'L' ? STBTT_vline : STBTT_vcurve;
        v[i].x = lrintf((s[i].x + skew * s[i].y) * K); v[i].y = lrintf(s[i].y * K); v[i].cx = lrintf((s[i].cx + skew * s[i].cy) * K); v[i].cy = lrintf(s[i].cy * K);
    }
    stbtt__bitmap b = {w, h, w, px}; stbtt_Rasterize(&b, .2f, v, n, sx / K, sy / K, ox, oy, 0, 0, 1, NULL); free(v);
}
static double area(const fp_seg *s, int n) /* signed, y up; negative = clockwise */
{
    double a = 0; float x = 0, y = 0;
    for (int i = 0; i < n; i++) {
        if (s[i].op == 'L') a += x * (double)s[i].y - s[i].x * (double)y;
        if (s[i].op == 'Q') a += (2.0 * (x * (double)s[i].cy - s[i].cx * (double)y) + 2.0 * (s[i].cx * (double)s[i].y - s[i].x * (double)s[i].cy) + (x * (double)s[i].y - s[i].x * (double)y)) / 3;
        x = s[i].x; y = s[i].y;
    }
    return a / 2;
}
static int put8(char *o, uint32_t c)
{
    if (c < 0x80) { o[0] = c; o[1] = 0; return 1; }
    if (c < 0x800) { o[0] = 0xC0 | c >> 6; o[1] = 0x80 | (c & 63); o[2] = 0; return 2; }
    if (c < 0x10000) { o[0] = 0xE0 | c >> 12; o[1] = 0x80 | (c >> 6 & 63); o[2] = 0x80 | (c & 63); o[3] = 0; return 3; }
    o[0] = 0xF0 | c >> 18; o[1] = 0x80 | (c >> 12 & 63); o[2] = 0x80 | (c >> 6 & 63); o[3] = 0x80 | (c & 63); o[4] = 0; return 4;
}
static bool blank(uint32_t c) { return c == ' ' || c == 0xA0 || c == 0x3000 || c == 0x2003; }

/* ------------------------------------------------------------------ 1: every glyph */
#define R 96            /* px per em */
#define BW (3 * R)      /* room for the widest glyphs */
static int check_faces(const fp_pack *p, const uint8_t *cov, size_t ncov)
{
    int bad = 0; const uint32_t *c = (const uint32_t *)cov, *end = (const uint32_t *)(cov + ncov); static uint8_t a[BW * 3 * R], b[BW * 3 * R], d[BW * 3 * R];
    printf("face            fmt  glyphs  chars  missing empty orient overlap   embolden: worst / mean error px   us/shape us/raster@20px\n");
    while (c < end) {
        int f = c[0], n = c[1]; c += 2; const fp_face_rec *r = &p->face[f]; int miss = 0, empty = 0, orient = 0, over = 0, tested = 0; double worst = 0, sum = 0, ts = 0, tr = 0; char who[8] = "", wo[8] = "";
        for (int i = 0; i < n; i++) {
            uint32_t cp = c[i]; char u[8]; put8(u, cp); fp_font one = {.chain = {f}, .n = 1, .px = R, .stretch = 1, .weight = 400}; int g;
            if (r->format) { fp_glyph q = fp_lookup(p, &one, cp, 0); g = q.face == f ? q.glyph : 0; } else g = stbtt_FindGlyphIndex(&p->tt[f], cp);
            if (!g) { miss++; if (miss < 8) printf("  no glyph %s U+%04X\n", u, cp); continue; }
            double t0 = now(); fp_seg *s; int m = fp_outline(p, f, g, &s); ts += now() - t0;
            if (!m) { if (!blank(cp) && !(r->flags & FP_SEGMENT && cp == '!')) { empty++; printf("  empty %s U+%04X\n", u, cp); } continue; }
            float k = (float)R / r->upem; double A = area(s, m) * k * k; memset(a, 0, sizeof a); raster(s, m, k, k, 0, R * .5f, 2 * R, a, BW, 3 * R);
            double ink = 0; for (size_t q = 0; q < sizeof a; q++) ink += a[q]; ink /= 255;
            if (A >= 0) { orient++; if (orient < 5) printf("  counter-clockwise %s U+%04X\n", u, cp); }
            else if (fabs(ink + A) > .03 * ink + 8) { over++; if (over < 6) printf("  %s %s U+%04X: ink %.0f, outline area %.0f\n", r->id, u, cp, ink, -A); }
            t0 = now(); static uint8_t z[40 * 60]; memset(z, 0, sizeof z); raster(s, m, 20.f / r->upem, 20.f / r->upem, 0, 10, 40, z, 40, 60); tr += now() - t0;
            /* synthetic bold against a brute-force dilation of the bitmap by the same box */
            if (!r->format && r->emb_x) {
                float wx = 4 / k, wy = 2 / k; fp_seg *e; int en = fp_embolden(s, m, wx, wy, &e); memset(b, 0, sizeof b); raster(e, en, k, k, 0, R * .5f, 2 * R, b, BW, 3 * R); free(e);
                for (int y = 0; y < 3 * R; y++) for (int x = 0; x < BW; x++) { int v = 0; for (int j = -1; j <= 1; j++) for (int l = -2; l <= 2; l++) { int X = x + l, Y = y + j; if (X >= 0 && X < BW && Y >= 0 && Y < 3 * R && a[Y * BW + X] > v) v = a[Y * BW + X]; } d[y * BW + x] = v; }
                double err = 0; for (int y = 1; y < 3 * R - 1; y++) for (int x = 1; x < BW - 1; x++) { /* only solid disagreement counts: antialiased rims differ by up to a pixel */
                    int lo = 255, hi = 0; for (int j = -1; j <= 1; j++) for (int l = -1; l <= 1; l++) { int v = d[(y + j) * BW + x + l]; if (v < lo) lo = v; if (v > hi) hi = v; }
                    int v = b[y * BW + x]; if (v < lo - 40) err += (lo - v) / 255.; else if (v > hi + 40) err += (v - hi) / 255.; }
                if (err > worst) { worst = err; strcpy(who, u); } sum += err; tested++;
            }
            free(s); (void)wo;
        }
        printf("%-15.15s %s %6d %6d %8d %5d %6d %7d   %6.1f %s / %.3f   %18.2f %10.1f\n", r->id, r->format ? "bit" : "ttf", r->glyphs, n, miss, empty, orient, over, worst, who, tested ? sum / tested : 0, 1e3 * ts / n, 1e3 * tr / n);
        if (asserts) { printf("  (stb_truetype rasteriser: %d assertions, last at line %d)\n", asserts, assert_line); asserts = 0; }
        bad += miss + empty + orient + over; c += n;
    }
    return bad;
}

/* ------------------------------------------------------------------ 2: CSS font values */
static int check_css(const fp_pack *p)
{
    static const struct { const char *css, *face, *jp; float px; int w; bool it; } T[] = {
#include "css_cases.h"
    };
    int bad = 0, n = sizeof T / sizeof *T;
    for (int i = 0; i < n; i++) {
        fp_font f; bool ok = fp_css_font(p, T[i].css, &f);
        if (!T[i].face) { if (ok) { bad++; printf("  should fail: %s\n", T[i].css); } continue; }
        if (!ok) { bad++; printf("  rejected: %s\n", T[i].css); continue; }
        fp_glyph g = fp_lookup(p, &f, 0x3042, 0); const char *a = p->face[f.chain[0]].id, *j = p->face[g.face].id;
        if (strncmp(a, T[i].face, 16) || (T[i].jp && strncmp(j, T[i].jp, 16)) || fabsf(f.px - T[i].px) > .06f || f.weight != T[i].w || f.italic != T[i].it) {
            bad++; printf("  %s -> %.16s / %.16s %.1fpx %d%s, expected %s / %s %.1fpx %d\n", T[i].css, a, j, f.px, f.weight, f.italic ? " italic" : "", T[i].face, T[i].jp ? T[i].jp : "-", T[i].px, T[i].w); }
    }
    printf("css: %d cases, %d wrong\n", n, bad); return bad;
}

/* ------------------------------------------------------------------ 3: strings */
static bool glyph_in(const fp_pack *p, int face, uint32_t cp) { fp_font f = {.chain = {face}, .n = 1, .px = 10, .stretch = 1, .weight = 400}; fp_glyph g = fp_lookup(p, &f, cp, 0); return g.face == face && g.glyph; }
static int check_strings(const fp_pack *p)
{
    static const char *const S[] = {"電池残量78%、航続距離 210km", "外気温 23.5℃ → 室内 25°C ±0.5", "警告: タイヤ空気圧が低下しています！", "μ=0.35 σ²=1.2 Ω ∑ Δt ≤ 5µs", "①②③ ▲▼■□●○◆★☆ ※〒", "ｶﾀｶﾅ ＡＢＣ１２３", "🚗💨 充電🔋⚡️ 100% ☀️🌧️❄️", "(´；ω；`) ヽ(´ー｀)ノ (゜Д゜)", "CO₂ m/s² ½ ¼ 10⁻³", "髙橋さん 﨑 凛 鬱 薔薇 檸檬 麒麟", "▁▂▃▅▇█ ░▒▓ ┌─┐│└┘", "café Zürich naïve", "“Hello” — it’s … €5 ¥100 £3", "👍🏽 👨‍👩‍👧 🇯🇵 1️⃣"};
    static const char *const FT[] = {"16px sans-serif", "16px 'Zen Maru Gothic'", "16px 'Noto Serif JP'", "16px 'DotGothic16'", "16px 'PixelMplus12'", "16px 'Orbitron', sans-serif", "16px 'Press Start 2P', cursive", "16px Georgia, serif", "16px monospace"};
    int bad = 0;
    for (size_t k = 0; k < sizeof FT / sizeof *FT; k++) {
        fp_font f; if (!fp_css_font(p, FT[k], &f)) { bad++; continue; }
        printf("%-32s", FT[k]); int hist[FP_MAX_FACES] = {0};
        for (size_t i = 0; i < sizeof S / sizeof *S; i++) for (const char *s = S[i]; *s;) {
            const char *c = s; uint32_t cp = fp_utf8(&s); const char *q = s; uint32_t nx = *q ? fp_utf8(&q) : 0; fp_glyph g = fp_lookup(p, &f, cp, nx);
            if (g.face >= 0 && !g.glyph) { bad++; printf(" [no glyph %.*s U+%04X]", (int)(s - c), c, cp); } else if (g.face >= 0) hist[g.face]++;
        }
        for (int i = 0; i < p->faces; i++) if (hist[i]) printf(" %.16s:%d", p->face[i].id, hist[i]);
        printf("\n");
    }
    static const char *const I[] = {"bolt", "battery_5_bar", "ev_station", "thermostat", "speed", "home", "wifi", "fa-bolt", "EV Station", "nonsense_icon"};
    for (int i = 0; i < p->faces; i++) { fp_font f = {.chain = {i}, .n = 1, .px = 100, .stretch = 1, .weight = p->face[i].weight, .tabular = true}; float w = fp_lookup(p, &f, '0', 0).advance; if (p->face[i].digit_w && glyph_in(p, i, '0')) for (int d = '1'; d <= '9'; d++) if (fabsf(fp_lookup(p, &f, d, 0).advance - w) > .01f) { bad++; printf("  digits not tabular: %.16s\n", p->face[i].id); break; } }
    printf("icons:"); for (size_t i = 0; i < sizeof I / sizeof *I; i++) { int g = fp_icon(p, I[i], strlen(I[i])); printf(" %s=%d", I[i], g); if (!g != (i == 9)) bad++; }
    printf("\ntints: 🔋 %06X ❤ %06X ☀ %06X 🔴 %06X 🟢 %06X\n", fp_tint(p, 0x1F50B), fp_tint(p, 0x2764), fp_tint(p, 0x2600), fp_tint(p, 0x1F534), fp_tint(p, 0x1F7E2));
    return bad;
}

/* ------------------------------------------------------------------ 4: the compact pack must give the same result */
static int check_compact(const fp_pack *a, const fp_pack *b, const uint8_t *cov, size_t ncov)
{
    double ta = 0, tb = 0; int bad = 0, glyphs = 0, pairs = 0; const uint32_t *c = (const uint32_t *)cov, *end = (const uint32_t *)(cov + ncov);
    if (a->faces != b->faces) return 1;
    for (; c < end; c += 2 + c[1]) {
        int f = c[0]; fp_font one = {.chain = {f}, .n = 1, .px = 100, .stretch = 1, .weight = a->face[f].weight};
        for (uint32_t i = 0; i < c[1]; i++) {
            uint32_t cp = c[2 + i]; fp_glyph x = fp_lookup(a, &one, cp, 0), y = fp_lookup(b, &one, cp, 0); fp_seg *s, *t; double t0 = now(); int n = fp_outline(a, x.face, x.glyph, &s); double t1 = now(); int m = fp_outline(b, y.face, y.glyph, &t); ta += t1 - t0; tb += now() - t1; int same = n == m && x.face == y.face && x.advance == y.advance;
            for (int k = 0; same && k < n; k++) if (s[k].op != t[k].op || fabsf(s[k].x - t[k].x) > .5f || fabsf(s[k].y - t[k].y) > .5f || (s[k].op == 'Q' && (s[k].cx != t[k].cx || s[k].cy != t[k].cy))) same = 0;   /* stb rounds implied points down to whole units */
            if (!same && bad++ < 5) printf("  compact differs: face %.16s U+%04X (%d/%d segments, advance %.2f/%.2f)\n", a->face[f].id, cp, n, m, x.advance, y.advance);
            free(s); free(t); glyphs++;
        }
        if (a->face[f].format == 0) for (int l = 33; l < 127; l++) for (int r = 33; r < 127; r++) { float u = fp_kern(a, &one, fp_lookup(a, &one, l, 0), l, fp_lookup(a, &one, r, 0), r), v = fp_kern(b, &one, fp_lookup(b, &one, l, 0), l, fp_lookup(b, &one, r, 0), r); pairs += u != 0; if (u != v && bad++ < 5) printf("  kerning differs: %.16s %c%c %.2f %.2f\n", a->face[f].id, l, r, u, v); }
    }
    printf("compact pack: %u bytes, %d characters and %d kerning pairs compared, %d differ; outline decoding %.2f us TrueType, %.2f us compact\n", b->head->size, glyphs, pairs, bad, 1e3 * ta / glyphs, 1e3 * tb / glyphs); return bad;
}

/* ------------------------------------------------------------------ 5: contact sheet */
static uint8_t *img; static int W, H;
static float text(const fp_pack *p, float x, float y, const char *css, const char *s, uint32_t rgb)
{
    fp_font f; if (!fp_css_font(p, css, &f)) { fprintf(stderr, "bad css %s\n", css); return x; }
    fp_glyph last = {-1, 0, 0, 0}; uint32_t lc = 0;
    while (*s) {
        uint32_t cp = fp_utf8(&s); const char *q = s; uint32_t nx = *q ? fp_utf8(&q) : 0; fp_glyph g = fp_lookup(p, &f, cp, nx); if (g.face < 0) continue;
        x += fp_kern(p, &f, last, lc, g, cp); last = g; lc = cp;
        const fp_face_rec *r = &p->face[g.face]; fp_seg *o, *e = NULL; int n = fp_outline(p, g.face, g.glyph, &o); float wx, wy, k = f.px / r->upem; int css_w = f.weight; if (g.face != f.chain[0] && f.chain[0] != p->jp_main && r->weight == 700) css_w = 700;
        fp_weight_offset(r, css_w, f.px, cp, &wx, &wy); if (wx || wy) { int m = fp_embolden(o, n, wx, wy, &e); free(o); o = e; n = m; }
        /* pixel type at a whole multiple of its grid: start on a whole pixel so that every dot stays sharp */
        if (r->grid && fabsf(f.px / r->grid - rintf(f.px / r->grid)) < .01f) x = rintf(x);
        int lead = (int)(f.px * .5f) + 2, bw = (int)(f.px * 2.6f) + 8, bh = (int)(f.px * 2.4f) + 8, by = (int)(f.px * 1.5f) + 4, X0 = (int)floorf(x) - lead, Y0 = (int)y - by; uint8_t *b = calloc(bw, bh);
        raster(o, n, k * f.stretch, k, f.italic ? .21f : 0, x + g.shift - X0, by, b, bw, bh); free(o);
        uint32_t col = r->flags & FP_EMOJI ? fp_tint(p, cp) : 0; if (!col) col = rgb;
        for (int j = 0; j < bh; j++) for (int i = 0; i < bw; i++) { int X = X0 + i, Y = Y0 + j, a = b[j * bw + i]; if (a && X >= 0 && X < W && Y >= 0 && Y < H) for (int c = 0; c < 3; c++) { uint8_t *d = &img[(Y * W + X) * 3 + c]; *d += ((int)(col >> (16 - 8 * c) & 255) - *d) * a / 255; } }
        free(b); x += g.advance;
    }
    return x;
}
static void sheet(const fp_pack *p, const char *file)
{
    static const struct { const char *css, *s; } L[] = {
#include "sheet_lines.h"
    };
    int n = sizeof L / sizeof *L, y = 0; W = 1360; H = 0; for (int i = 0; i < n; i++) { fp_font f; fp_css_font(p, L[i].css, &f); H += (int)(f.px * 1.5f) + 6; } H += 20;
    img = malloc(W * H * 3); for (int i = 0; i < W * H; i++) { img[3 * i] = 16; img[3 * i + 1] = 20; img[3 * i + 2] = 26; }
    for (int i = 0; i < n; i++) { fp_font f; fp_css_font(p, L[i].css, &f); int h = (int)(f.px * 1.5f) + 6; char lab[128]; snprintf(lab, sizeof lab, "%.16s", p->face[f.chain[0]].id); float m = y + h * .5f; text(p, 6, m + (h > 34 ? -2 : 4), "600 12px ui", lab, 0x6FB4E8); text(p, h > 34 ? 6 : 96, m + (h > 34 ? 11 : 4), "10px ui", L[i].css, 0x7D8B99); text(p, 196, y + h * .72f, L[i].css, L[i].s, 0xF2F5F7); y += h; }
    FILE *o = fopen(file, "wb"); fprintf(o, "P6 %d %d 255\n", W, H); fwrite(img, 3, W * H, o); fclose(o); printf("sheet %dx%d\n", W, H);
}
static float measure(const fp_pack *p, const char *css, const char *s)
{
    fp_font f; float w = 0; if (!fp_css_font(p, css, &f)) return 0;
    fp_glyph last = {-1, 0, 0, 0}; uint32_t lc = 0;
    while (*s) { uint32_t cp = fp_utf8(&s); const char *q = s; uint32_t nx = *q ? fp_utf8(&q) : 0; fp_glyph g = fp_lookup(p, &f, cp, nx); if (g.face >= 0) { w += fp_kern(p, &f, last, lc, g, cp) + g.advance; last = g; lc = cp; } }
    return w;
}
static int scene(const fp_pack *p, const char *in, const char *file)
{
    FILE *h = fopen(in, "r"); if (!h) return 1;
    char l[1024]; W = 320; H = 240; img = calloc(W * H, 3); float x, y; int w, z; unsigned rgb;
    while (fgets(l, sizeof l, h)) {
        l[strcspn(l, "\n")] = 0; char al[16] = "left";
        if (sscanf(l, "size %d %d", &w, &z) == 2) { W = w; H = z; free(img); img = calloc(W * H, 3); }
        else if (sscanf(l, "bg %x", &rgb) == 1) for (int i = 0; i < W * H * 3; i++) img[i] = rgb >> (16 - 8 * (i % 3));
        else if (sscanf(l, "rect %f %f %d %d %x", &x, &y, &w, &z, &rgb) == 5) { for (int j = 0; j < z; j++) for (int i = 0; i < w; i++) { int X = x + i, Y = y + j; if (X >= 0 && X < W && Y >= 0 && Y < H) for (int c = 0; c < 3; c++) img[(Y * W + X) * 3 + c] = rgb >> (16 - 8 * c); } }
        else if (!strncmp(l, "text ", 5)) {
            char *bar = strstr(l, " | "); if (!bar) continue;
            *bar = 0; int k = 0; if (sscanf(l, "text %f %f %x%n", &x, &y, &rgb, &k) < 3) continue;
            char *q = l + k; if (*q == '@') { sscanf(q, "@%15s%n", al, &k); q += k; } while (*q == ' ') q++;
            float wd = measure(p, q, bar + 3); if (*al == 'c') x -= wd / 2; else if (*al == 'r') x -= wd;
            text(p, x, y, q, bar + 3, rgb);
        }
    }
    fclose(h); FILE *o = fopen(file, "wb"); fprintf(o, "P6 %d %d 255\n", W, H); fwrite(img, 3, W * H, o); fclose(o); return 0;
}
int main(int c, char **v)
{
    if (c < 4) return 2;
    if (c == 5 && !strcmp(v[2], "--scene")) { size_t n; uint8_t *d = slurp(v[1], &n); static fp_pack p; int r = !fp_open(&p, d, n, true) || scene(&p, v[3], v[4]); free(d); free(img); return r; }
    size_t n, m; uint8_t *d = slurp(v[1], &n), *cov = slurp(v[2], &m); static fp_pack p; double t = now(); bool ok = fp_open(&p, d, n, true);
    printf("open %s in %.2f ms: %zu bytes, %d faces, %d aliases\n", ok ? "ok" : "FAILED", now() - t, n, p.faces, p.aliases); if (!ok) return 1;
    int bad = check_faces(&p, cov, m) + check_css(&p) + check_strings(&p); sheet(&p, v[3]);
    if (c > 4) { size_t k; uint8_t *e = slurp(v[4], &k); static fp_pack q; if (!fp_open(&q, e, k, true)) { printf("compact pack does not open\n"); bad++; } else bad += check_compact(&p, &q, cov, m); free(e); } printf("%s: %d problems\n", bad ? "FAIL" : "PASS", bad); free(d); free(cov); free(img); return bad != 0;
}
