/* SPDX-License-Identifier: MIT
 * プログラムどうしで分け合う値（shared.◯◯）。数は履歴も残す。 */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "canvas_js.h"
typedef struct csh csh_t;
csh_t *csh_new(void);
void csh_free(csh_t *s);
int csh_get(const csh_t *s, const char *key, double *num, char **text);                              /* 0: 無い / 1: 数 / 2: JSON（*text は c2d_free_mem） */
bool csh_set(csh_t *s, const char *key, int kind, double num, const char *text, int64_t now_ms);     /* kind 0: 消す */
int csh_key(const csh_t *s, int i, char *out, int cap);                                              /* i 番目の名前の長さ。0: もう無い */
int csh_history(const csh_t *s, const char *key, double seconds, cjs_point_t *out, int cap);   /* -1: 数として置かれたことがない */
