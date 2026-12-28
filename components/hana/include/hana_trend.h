/* SPDX-License-Identifier: MIT
 * 画面のための、値の履歴と走行の集計、車につないでいないときの見本の値。ハードに依存しない。 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "hana_csv.h"
#include "hana_rules.h"

#define HANA_TREND_ROWS 4096   /* 4 秒ごとで約 4 時間半 */
#define HANA_TREND_COLS 22     /* hana_fields() の数 */
#define HANA_GAP_MS 45000      /* これより長い空きは積分しない（README_vm.md と同じ） */

typedef struct { float t, v, lo, hi; } hana_point_t;   /* t: いちばん新しい記録から何秒前か（0 以下） */

/* 1 回の走行（電源 ON から OFF まで）の集計。 */
typedef struct {
    double km, used_kwh, regen_kwh, charged_kwh;
    double seconds, moving_s;
    double max_kw, min_kw, max_kmh;
    double soc_start, temp_start, temp_max;
    double started;            /* 始まった時刻（1970 年からの秒）。0: まだ走っていない。走行を見分ける印にもなる */
    bool has_soc, has_temp;
} hana_totals_t;

typedef struct {
    int cap;               /* 行の数。hana_trend_bytes(cap) だけ取って 0 にし、これを入れてから使う */
    int head, count;
    hana_totals_t trip;
    int64_t last_ms;       /* 積分の続き。0: なし */
    double last_kw, last_kmh;
    bool last_kw_ok, last_kmh_ok;
    int last_state;
    int64_t newest;        /* いちばん新しい行の時刻（ms） */
    double odo;            /* 距離計は、ここからの差で持つ */
    uint32_t room[];       /* 時刻（ms の下 32 ビット）が cap 個、そのあとに値が cap × HANA_TREND_COLS 個（16 ビット。列ごとの倍率） */
} hana_trend_t;            /* HANA_TREND_ROWS なら約 170 KB。PSRAM に置く */
static inline size_t hana_trend_bytes(int rows) { return sizeof(hana_trend_t) + (size_t)rows * (sizeof(uint32_t) + HANA_TREND_COLS * sizeof(int16_t)); }

void hana_trend_clear(hana_trend_t *t);
/* 走行が変わった: 集計だけ始めからにする（履歴は残す）。 */
void hana_trend_new_trip(hana_trend_t *t);
void hana_trend_add(hana_trend_t *t, int64_t ms, const hana_values_t *v, uint32_t fresh);
/* 直近 seconds 秒を、多くても cap 点にまとめる。古い順。数を返す。
 * 「直近」は、今ではなくいちばん新しい記録から数える（読まない間にグラフが流れて消えないように。描き直しも減る）。 */
size_t hana_trend_get(const hana_trend_t *t, const char *key, double seconds, hana_point_t *out, size_t cap);

typedef enum { HANA_DEMO_DRIVE, HANA_DEMO_CHARGE, HANA_DEMO_PARKED, HANA_DEMO_LOW, HANA_DEMO_QUICK, HANA_DEMO_COLD } hana_demo_t;
/* 見本: t 秒目の値。同じ t なら同じ値。 */
void hana_demo_values(hana_values_t *v, hana_demo_t kind, double t);
void hana_demo_engine(bool on);        /* the made-up car has an engine: revs that go through a gearbox */
/* 見本の履歴を、now_ms の前 seconds 秒ぶん作る。 */
void hana_demo_fill(hana_trend_t *t, hana_demo_t kind, int64_t now_ms, double at, double seconds, uint32_t can);     /* can: the HANA_HAS_* bits the sample car can give */
