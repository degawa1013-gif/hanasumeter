/* strlcpy came to glibc with 2.38 */
#pragma once
#include <stdio.h>
#include <string.h>
#if !(defined(__GLIBC__) && (__GLIBC__ > 2 || __GLIBC_MINOR__ >= 38))
#define strlcpy(d, s, n) snprintf(d, n, "%s", s)
#endif
