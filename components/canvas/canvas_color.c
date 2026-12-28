/* SPDX-License-Identifier: MIT
 * CSS の色。 */
#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "canvas2d.h"

static const struct { const char *name; uint32_t rgb; } NAMES[] = {   /* 名前順 */
    {"aliceblue", 0xf0f8ff}, {"antiquewhite", 0xfaebd7}, {"aqua", 0x00ffff}, {"aquamarine", 0x7fffd4}, {"azure", 0xf0ffff}, {"beige", 0xf5f5dc},
    {"bisque", 0xffe4c4}, {"black", 0x000000}, {"blanchedalmond", 0xffebcd}, {"blue", 0x0000ff}, {"blueviolet", 0x8a2be2}, {"brown", 0xa52a2a},
    {"burlywood", 0xdeb887}, {"cadetblue", 0x5f9ea0}, {"chartreuse", 0x7fff00}, {"chocolate", 0xd2691e}, {"coral", 0xff7f50},
    {"cornflowerblue", 0x6495ed}, {"cornsilk", 0xfff8dc}, {"crimson", 0xdc143c}, {"cyan", 0x00ffff}, {"darkblue", 0x00008b}, {"darkcyan", 0x008b8b},
    {"darkgoldenrod", 0xb8860b}, {"darkgray", 0xa9a9a9}, {"darkgreen", 0x006400}, {"darkgrey", 0xa9a9a9}, {"darkkhaki", 0xbdb76b},
    {"darkmagenta", 0x8b008b}, {"darkolivegreen", 0x556b2f}, {"darkorange", 0xff8c00}, {"darkorchid", 0x9932cc}, {"darkred", 0x8b0000},
    {"darksalmon", 0xe9967a}, {"darkseagreen", 0x8fbc8f}, {"darkslateblue", 0x483d8b}, {"darkslategray", 0x2f4f4f}, {"darkslategrey", 0x2f4f4f},
    {"darkturquoise", 0x00ced1}, {"darkviolet", 0x9400d3}, {"deeppink", 0xff1493}, {"deepskyblue", 0x00bfff}, {"dimgray", 0x696969},
    {"dimgrey", 0x696969}, {"dodgerblue", 0x1e90ff}, {"firebrick", 0xb22222}, {"floralwhite", 0xfffaf0}, {"forestgreen", 0x228b22},
    {"fuchsia", 0xff00ff}, {"gainsboro", 0xdcdcdc}, {"ghostwhite", 0xf8f8ff}, {"gold", 0xffd700}, {"goldenrod", 0xdaa520}, {"gray", 0x808080},
    {"green", 0x008000}, {"greenyellow", 0xadff2f}, {"grey", 0x808080}, {"honeydew", 0xf0fff0}, {"hotpink", 0xff69b4}, {"indianred", 0xcd5c5c},
    {"indigo", 0x4b0082}, {"ivory", 0xfffff0}, {"khaki", 0xf0e68c}, {"lavender", 0xe6e6fa}, {"lavenderblush", 0xfff0f5}, {"lawngreen", 0x7cfc00},
    {"lemonchiffon", 0xfffacd}, {"lightblue", 0xadd8e6}, {"lightcoral", 0xf08080}, {"lightcyan", 0xe0ffff}, {"lightgoldenrodyellow", 0xfafad2},
    {"lightgray", 0xd3d3d3}, {"lightgreen", 0x90ee90}, {"lightgrey", 0xd3d3d3}, {"lightpink", 0xffb6c1}, {"lightsalmon", 0xffa07a},
    {"lightseagreen", 0x20b2aa}, {"lightskyblue", 0x87cefa}, {"lightslategray", 0x778899}, {"lightslategrey", 0x778899},
    {"lightsteelblue", 0xb0c4de}, {"lightyellow", 0xffffe0}, {"lime", 0x00ff00}, {"limegreen", 0x32cd32}, {"linen", 0xfaf0e6}, {"magenta", 0xff00ff},
    {"maroon", 0x800000}, {"mediumaquamarine", 0x66cdaa}, {"mediumblue", 0x0000cd}, {"mediumorchid", 0xba55d3}, {"mediumpurple", 0x9370db},
    {"mediumseagreen", 0x3cb371}, {"mediumslateblue", 0x7b68ee}, {"mediumspringgreen", 0x00fa9a}, {"mediumturquoise", 0x48d1cc},
    {"mediumvioletred", 0xc71585}, {"midnightblue", 0x191970}, {"mintcream", 0xf5fffa}, {"mistyrose", 0xffe4e1}, {"moccasin", 0xffe4b5},
    {"navajowhite", 0xffdead}, {"navy", 0x000080}, {"oldlace", 0xfdf5e6}, {"olive", 0x808000}, {"olivedrab", 0x6b8e23}, {"orange", 0xffa500},
    {"orangered", 0xff4500}, {"orchid", 0xda70d6}, {"palegoldenrod", 0xeee8aa}, {"palegreen", 0x98fb98}, {"paleturquoise", 0xafeeee},
    {"palevioletred", 0xdb7093}, {"papayawhip", 0xffefd5}, {"peachpuff", 0xffdab9}, {"peru", 0xcd853f}, {"pink", 0xffc0cb}, {"plum", 0xdda0dd},
    {"powderblue", 0xb0e0e6}, {"purple", 0x800080}, {"rebeccapurple", 0x663399}, {"red", 0xff0000}, {"rosybrown", 0xbc8f8f}, {"royalblue", 0x4169e1},
    {"saddlebrown", 0x8b4513}, {"salmon", 0xfa8072}, {"sandybrown", 0xf4a460}, {"seagreen", 0x2e8b57}, {"seashell", 0xfff5ee}, {"sienna", 0xa0522d},
    {"silver", 0xc0c0c0}, {"skyblue", 0x87ceeb}, {"slateblue", 0x6a5acd}, {"slategray", 0x708090}, {"slategrey", 0x708090}, {"snow", 0xfffafa},
    {"springgreen", 0x00ff7f}, {"steelblue", 0x4682b4}, {"tan", 0xd2b48c}, {"teal", 0x008080}, {"thistle", 0xd8bfd8}, {"tomato", 0xff6347},
    {"turquoise", 0x40e0d0}, {"violet", 0xee82ee}, {"wheat", 0xf5deb3}, {"white", 0xffffff}, {"whitesmoke", 0xf5f5f5}, {"yellow", 0xffff00},
    {"yellowgreen", 0x9acd32},
};

static int hex(char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }
static uint32_t byte(float v) { return (uint32_t)(v <= 0 ? 0 : v >= 255 ? 255 : v + 0.5f); }
static float hue(float p, float q, float t) {
    t -= floorf(t);
    return t < 1 / 6.0f ? p + (q - p) * 6 * t : t < 0.5f ? q : t < 2 / 3.0f ? p + (q - p) * (2 / 3.0f - t) * 6 : p;
}

bool c2d_color(const char *s, uint32_t *out) {
    char t[72];
    size_t n = 0;
    while (*s == ' ') s++;
    for (; *s && n + 1 < sizeof(t); s++) t[n++] = (char)tolower((unsigned char)*s);
    while (n && t[n - 1] == ' ') n--;
    t[n] = 0;
    if (!n || *s) return false;
    if (t[0] == '#') {
        int v[8] = {0};
        n--;
        if (n != 3 && n != 4 && n != 6 && n != 8) return false;
        for (size_t i = 0; i < n; i++) if ((v[i] = hex(t[i + 1])) < 0) return false;
        uint32_t c = 0, a = 255;
        if (n < 6) { c = (uint32_t)(v[0] * 17) << 16 | (uint32_t)(v[1] * 17) << 8 | (uint32_t)(v[2] * 17); if (n == 4) a = (uint32_t)v[3] * 17; }
        else { for (int i = 0; i < 6; i++) c = c << 4 | (uint32_t)v[i]; if (n == 8) a = (uint32_t)(v[6] * 16 + v[7]); }
        *out = a << 24 | c;
        return true;
    }
    bool rgb = strncmp(t, "rgb", 3) == 0, hsl = strncmp(t, "hsl", 3) == 0, hwb = strncmp(t, "hwb", 3) == 0, lab = strncmp(t, "oklab", 5) == 0, lch = strncmp(t, "oklch", 5) == 0;
    char *p = strchr(t, '(');
    if ((rgb || hsl || hwb || lab || lch) && p) {
        float v[4] = {0, 0, 0, 1};
        bool pct[4] = {0};
        int k = 0;
        for (p++; *p && *p != ')' && k < 4;) {
            while (*p == ' ' || *p == ',' || *p == '/') p++;
            if (*p == ')' || !*p) break;
            char *end;
            v[k] = strncmp(p, "none", 4) == 0 ? end = p + 4, 0 : strtof(p, &end);
            if (end == p) return false;      /* NaN・var() など */
            if (*end == '%') { pct[k] = true; end++; }
            else if (strncmp(end, "deg", 3) == 0) end += 3;
            else if (strncmp(end, "turn", 4) == 0) { v[k] *= 360; end += 4; }
            else if (strncmp(end, "rad", 3) == 0) { v[k] *= 57.29578f; end += 3; }
            if (!isfinite(v[k])) return false;
            k++;
            p = end;
        }
        if (k < 3) return false;
        float a = pct[3] ? v[3] / 100 : v[3];
        uint32_t c;
        if (rgb) {
            for (int i = 0; i < 3; i++) if (pct[i]) v[i] *= 2.55f;
            c = byte(v[0]) << 16 | byte(v[1]) << 8 | byte(v[2]);
        } else if (lab || lch) {             /* OKLab（明るさ 0〜1）→ sRGB */
            float L = pct[0] ? v[0] / 100 : v[0], A = pct[1] ? v[1] * 0.004f : v[1], C = pct[2] && lab ? v[2] * 0.004f : v[2];
            if (lch) { float r = A, q = v[2] * 0.0174532925f; A = r * cosf(q); C = r * sinf(q); }
            float l = L + 0.3963377774f * A + 0.2158037573f * C, m = L - 0.1055613458f * A - 0.0638541728f * C, n3 = L - 0.0894841775f * A - 1.2914855480f * C, o[3];
            l = l * l * l; m = m * m * m; n3 = n3 * n3 * n3;
            o[0] = 4.0767416621f * l - 3.3077115913f * m + 0.2309699292f * n3;
            o[1] = -1.2684380046f * l + 2.6097574011f * m - 0.3413193965f * n3;
            o[2] = -0.0041960863f * l - 0.7034186147f * m + 1.7076147010f * n3;
            for (int i = 0; i < 3; i++) o[i] = (o[i] <= 0.0031308f ? 12.92f * o[i] : 1.055f * powf(o[i], 1 / 2.4f) - 0.055f) * 255;
            c = byte(o[0]) << 16 | byte(o[1]) << 8 | byte(o[2]);
        } else if (hwb) {
            float h = v[0] / 360, W = fmaxf(v[1] / 100, 0), K = fmaxf(v[2] / 100, 0), s2 = W + K;
            if (s2 > 1) { W /= s2; K /= s2; }
            const float at[3] = {h + 1 / 3.0f, h, h - 1 / 3.0f};
            c = 0;
            for (int i = 0; i < 3; i++) c = c << 8 | byte((hue(0, 1, at[i]) * (1 - W - K) + W) * 255);
        } else {
            float h = v[0] / 360, S = fminf(fmaxf(v[1] / 100, 0), 1), l = fminf(fmaxf(v[2] / 100, 0), 1);
            float q = l < 0.5f ? l * (1 + S) : l + S - l * S, r = 2 * l - q;
            c = byte(hue(r, q, h + 1 / 3.0f) * 255) << 16 | byte(hue(r, q, h) * 255) << 8 | byte(hue(r, q, h - 1 / 3.0f) * 255);
        }
        *out = byte(a * 255) << 24 | c;
        return true;
    }
    if (strcmp(t, "transparent") == 0) { *out = 0; return true; }
    int lo = 0, hi = (int)(sizeof(NAMES) / sizeof(NAMES[0])) - 1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2, d = strcmp(t, NAMES[mid].name);
        if (!d) { *out = 0xff000000u | NAMES[mid].rgb; return true; }
        if (d < 0) hi = mid - 1; else lo = mid + 1;
    }
    return false;
}
