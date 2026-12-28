/* SPDX-License-Identifier: MIT
 * For starve.py: from the FAIL_AT-th time on, memory can't be had FAIL_FOR times. With FAIL_COUNT the number of times is printed at the end */
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
static long s_n, s_at = -1, s_for = 1;
__attribute__((constructor)) static void begin(void) { const char *a = getenv("FAIL_AT"), *b = getenv("FAIL_FOR"); if (a) s_at = atol(a); if (b) s_for = atol(b); }
__attribute__((destructor)) static void end(void) { if (getenv("FAIL_COUNT")) fprintf(stderr, "allocations %ld\n", s_n); }
bool c2d_fail(void) { s_n++; return s_at >= 0 && s_n >= s_at && s_n < s_at + s_for; }
