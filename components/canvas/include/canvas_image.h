/* SPDX-License-Identifier: MIT */
#pragma once
#include "canvas2d.h"
/* PNG・JPEG を絵にする。だめなら（大きすぎる・壊れている）NULL。 */
c2d_image_t *canvas_decode(const uint8_t *d, size_t len, int max_w, int max_h);
