/* SPDX-License-Identifier: MIT
 * エンジン（quickjs）の先頭に差し込む。IDF は -fno-builtin-memcpy などで組むので、インタープリタが命令を読むための
 * 2・4・8 バイトの memcpy まで、ひとつずつ関数の呼び出しになる。コンパイラの組み込みに戻す（大きなものは今までどおり ROM へ）。 */
#pragma once
#include <string.h>
#define memcpy(...) __builtin_memcpy(__VA_ARGS__)
#define memmove(...) __builtin_memmove(__VA_ARGS__)
#define memset(...) __builtin_memset(__VA_ARGS__)
