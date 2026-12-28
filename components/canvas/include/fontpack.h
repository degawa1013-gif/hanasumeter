/* fontpack.h - reader for fonts.bin: directory, CSS font matching, glyph lookup with fallback, outlines, synthetic weight.
 *
 * The pack is read in place (memory-mapped flash); nothing is copied except the outline that is asked for.
 * Three kinds of face data give the same kind of outline: TrueType (through stb_truetype), packed outlines (the same
 * shapes in 20 % less flash) and 1-bit cells (pixel type, traced). fonts.bin uses 0 and 1, fonts-compact.bin 2 and 1;
 * define FP_NO_TTF to leave stb_truetype out when only the compact pack is used.
 * Own work, MIT-0. Plain C99.
 */
#ifndef FONTPACK_H
#define FONTPACK_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#ifndef FP_NO_TTF
#include "stb_truetype.h"
#endif

/* fp_face_rec.flags */
enum { FP_JP = 1, FP_MONO = 2, FP_CAPS = 4, FP_PIXEL = 8, FP_EMOJI = 16, FP_ICONS = 32, FP_SYMBOLS = 64, FP_SERIF = 128, FP_ROUND = 256, FP_HAND = 512, FP_SEGMENT = 1024 };

typedef struct {            /* 32 bytes, little endian like everything in the pack */
    char     magic[4];      /* "LFP1" */
    uint16_t version, faces;
    uint32_t size, face_off, alias_off, aliases, crc32; /* crc32 (zlib) of everything after this header */
    uint32_t reserved;
} fp_head;

typedef struct {            /* 64 bytes */
    char     id[16];        /* "jp-gothic", zero padded */
    uint32_t off, len;      /* face data, from the start of the pack */
    uint8_t  format;        /* 0 = TrueType, 1 = 1-bit cells, 2 = packed outlines */
    uint8_t  jp;            /* companion face for characters this one lacks */
    uint8_t  bold;          /* real bold face, 255 = make one from this face */
    uint8_t  reserved0;
    uint16_t flags, weight, upem;
    int16_t  ascent, descent, cap, xheight; /* units of upem */
    uint16_t digit_w;       /* widest digit, for tabular numbers */
    uint8_t  grid;          /* pixel faces: sharp at multiples of this many px, else 0 */
    uint8_t  emb_y;         /* vertical share of synthetic weight for kanji, percent of the horizontal one (kana and Latin of Japanese faces get more, see fp_weight_offset) */
    uint16_t emb_x;         /* synthetic weight: 1/10000 em per 100 units of CSS weight; 0 = never */
    uint16_t stem;          /* vertical stem, units of upem (limit for thinning) */
    uint16_t glyphs;
    uint32_t extra;         /* emoji: tint table, icons: name table; offset from the start of the pack, 0 = none */
    uint32_t reserved1[2];
} fp_face_rec;

typedef struct { uint16_t name; uint8_t face, weight; } fp_alias; /* name = offset in the string pool, weight in hundreds or 0 */

#define FP_MAX_FACES 64
#define FP_CHAIN 14

typedef struct {
    const uint8_t *data;
    const fp_head *head;
    const fp_face_rec *face;
    const fp_alias *alias;
    const char *pool;
    int faces, aliases;
    int jp_main, symbols, emoji, icons, ui, mono, seg7, serif, jp_serif, jp_round, hand, pixel, cond;
#ifndef FP_NO_TTF
    stbtt_fontinfo tt[FP_MAX_FACES];   /* 136 bytes each on the ESP32; set for TrueType faces */
#endif
} fp_pack;

typedef struct {            /* a parsed CSS font value */
    uint8_t chain[FP_CHAIN], n; /* faces to try for a glyph, best first */
    uint8_t families;       /* how many of them came from the CSS list itself */
    uint16_t weight;        /* 100..900 */
    bool italic, small_caps;
    bool tabular;           /* not part of the CSS value: set it to give all digits one width (font-variant-numeric: tabular-nums) */
    float px;
    float stretch;          /* 1 = normal */
} fp_font;

typedef struct { int face; int glyph; float advance; float shift; } fp_glyph; /* px; face < 0: nothing to draw (joiner, variation selector). shift: move the outline right (synthetic weight) */

typedef struct { float x, y, cx, cy; uint8_t op; } fp_seg; /* op: 'M' 'L' 'Q' (control cx,cy); em units * upem, y up */

bool     fp_open(fp_pack *p, const void *data, size_t len, bool check_crc);
int      fp_family(const fp_pack *p, const char *name, size_t len, int *weight);          /* exact or alias; -1 = unknown */
int      fp_family_guess(const fp_pack *p, const char *name, size_t len);                  /* never fails */
bool     fp_css_font(const fp_pack *p, const char *css, fp_font *out);                     /* false = keep the old font, like ctx.font */
fp_glyph fp_lookup(const fp_pack *p, const fp_font *f, uint32_t cp, uint32_t next);        /* next = following code point (U+FE0F asks for emoji) */
float    fp_kern(const fp_pack *p, const fp_font *f, fp_glyph a, uint32_t ca, fp_glyph b, uint32_t cb); /* px to add between two neighbours */
int      fp_icon(const fp_pack *p, const char *name, size_t len);                          /* glyph of an icon name, 0 = unknown */
uint32_t fp_tint(const fp_pack *p, uint32_t cp);                                           /* 0xRRGGBB for an emoji, 0 = use the text colour */
int      fp_outline(const fp_pack *p, int face, int glyph, fp_seg **out);                  /* malloc'ed closed contours; free() it */
void     fp_weight_offset(const fp_face_rec *r, int css_weight, float px, uint32_t cp, float *wx, float *wy); /* units of upem; negative = thinner */
int      fp_embolden(const fp_seg *in, int n, float wx, float wy, fp_seg **out);           /* exact dilation by a wx * wy box */
uint32_t fp_utf8(const char **s);                                                          /* next code point, 0 at the end */
#endif
