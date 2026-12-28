/* SPDX-License-Identifier: MIT */
#pragma once
#include <stdint.h>
void canvas_bench(int64_t (*us)(void), void (*breathe)(void));   /* 結果は @bench で標準出力へ */
