/* SPDX-License-Identifier: MIT */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
/* RGB565 の絵を PNG にする。stride は 1 行の画素数。re は realloc（PSRAM から取るもの）。使い終わったら free。失敗なら NULL。 */
uint8_t *canvas_png(const uint16_t *px, int w, int h, int stride, size_t *len, void *(*re)(void *, size_t));
/* 同じく、1 行ずつもらいながら */
uint8_t *canvas_png_rows(void (*row)(const void *arg, int y, uint16_t *out), const void *arg, int w, int h, size_t *len, void *(*re)(void *, size_t));

/* 絵を詰めてしまっておく（ふつうの画面なら 1/10 くらい。いくら細かくても、元より 1% 増えるだけ）。1 つのかたまりなので c2d_free_mem で捨てる */
typedef struct { int w, h; uint32_t at[]; } cpic_t;
cpic_t *cpic_new(const uint16_t *px, int w, int h, int stride);
void cpic_row(const cpic_t *p, int y, uint16_t *out);
