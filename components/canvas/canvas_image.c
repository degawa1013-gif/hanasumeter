/* SPDX-License-Identifier: MIT */
#include "canvas_image.h"

#include "canvas_port.h"

#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#define STBI_NO_LINEAR
#define STBI_NO_HDR
#define STBI_NO_THREAD_LOCALS
#define STBI_NO_SIMD
#define STBI_MAX_DIMENSIONS 2048
#define STBI_ASSERT(x) ((void)0)
#define STBI_MALLOC(n) c2d_malloc(n)
#define STBI_REALLOC(p, n) c2d_realloc(p, n)
#define STBI_FREE(p) c2d_free_mem(p)
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#include "third_party/stb_image.h"
#pragma GCC diagnostic pop

c2d_image_t *canvas_decode(const uint8_t *d, size_t len, int max_w, int max_h) {
    int w, h, k;
    if (!d || !len || !stbi_info_from_memory(d, (int)len, &w, &h, &k) || w > max_w || h > max_h) return NULL;
    bool alpha = k == 2 || k == 4;
    uint8_t *px = stbi_load_from_memory(d, (int)len, &w, &h, &k, alpha ? 4 : 3);
    c2d_image_t *im = px ? c2d_image_new(w, h, alpha) : NULL;
    if (im) {
        const uint8_t *s = px;
        for (int i = 0; i < w * h; i++) {
            im->px[i] = (uint16_t)((s[0] * 249u + 1014) >> 11 << 11 | (s[1] * 253u + 505) >> 10 << 5 | (s[2] * 249u + 1014) >> 11);
            if (alpha) im->alpha[i] = s[3];
            s += alpha ? 4 : 3;
        }
        c2d_image_solid(im);
    }
    c2d_free_mem(px);
    return im;
}
