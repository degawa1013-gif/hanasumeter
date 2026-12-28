/* SPDX-License-Identifier: MIT
 * 画面のプログラムから見える車（car.◯◯）。実車の値でも見本の値でも同じ形。ハードに依存しない。 */
#pragma once

#include "canvas_js.h"
#include "canvas_trial.h"
#include "hana_trend.h"

typedef struct {
    hana_values_t v;
    const char *state;      /* searching waiting off unsupported driving stopped charging */
    double age_s;           /* 最後に読んでからの秒。負: まだ読めていない */
    bool live;              /* 今まさに読めている */
    bool demo;              /* 見本の値 */
    const hana_totals_t *trip;
} hana_car_t;

extern const cjs_field_t HANA_CAR_FIELDS[];
extern const int HANA_CAR_FIELD_COUNT;
extern const char *const HANA_CAR_LISTS[];
bool hana_car_has(const char *name);                          /* car.has(): can the car in use give this value, as far as its file knows? A name of car.<name> or of car.get() */
double hana_car_number(const hana_car_t *c, int field);        /* 分からなければ NaN */
const char *hana_car_text(const hana_car_t *c, int field);
int hana_car_list(const hana_car_t *c, const char *key, double *out, int cap);
int hana_car_trip(const hana_car_t *c, const char *const **keys, double *out, int cap);
/* hana.◯◯() の歩合。描くたびに呼ぶ間違いで、Muse に話しかけ続けたり、記録を細切れにしたりしないように */
extern const ctry_limit_t HANA_ACT_LIMITS[];
/* 画面が使った値 → 車から読む必要のある値（HANA_HAS_*） */
uint32_t hana_car_needs(uint64_t used, uint32_t lists);

/* 見本の車: 画面の試しと、車につないでいないときの表示に使う。 */
typedef struct {
    hana_car_t car;
    int scene;              /* 履歴を作った場面。-1: まだ */
    int64_t ms;             /* 履歴に足した、いちばん新しい時刻（場面の中の ms） */
    uint32_t without;       /* HANA_HAS_*: what this very car has refused. A rehearsal is to show the same dash as the road */
    hana_trend_t trend;     /* いちばん後ろに（行の置き場所が続く） */
} hana_sample_t;
#define HANA_SAMPLE_ROWS 700    /* 30 分の履歴 460 行と、試しの間の 0.5 秒ごと */
static inline size_t hana_sample_bytes(void) { return offsetof(hana_sample_t, trend) + hana_trend_bytes(HANA_SAMPLE_ROWS); }   /* 約 60 KB。0 にしてから使う */
#define HANA_SAMPLE_EPOCH 100000000LL                           /* 見本の履歴の中の「今」（ms = 0 のとき） */
#define HANA_SCENE_COUNT 12
extern const char *const HANA_SCENES[];                         /* 画面に書く名前。NULL で終わり。12 個目は、今と反対の時刻（昼なら夜） */
void hana_sample_set(hana_sample_t *s, int scene, int64_t ms);  /* 場面と時刻を変える */
/* car.get('名前', max_age_s) の見本。場面に合わせた値、無ければ表の「ふつうの値」。数、0: まだ（一覧なら -2）、-1: 知らない名前 */
int hana_sample_signal(const hana_sample_t *s, const char *name, double max_age_s, double *out, int cap, const char **why);
int hana_scene(const char *name);                               /* 短い名前から: driving none charging parked low quick cold power regen light off。知らなければ -1 */
#define HANA_SCENE_NAMES "driving, power (full throttle), regen (braking), light (waiting at a red light), charging, quick (fast charging), parked, low (nearly empty), cold, off, none (nothing read yet), night, day"
int64_t hana_scene_wall(int scene);                             /* その場面の時刻（1970 年からの ms）。0: いま */
/* 場面の名前と with（JSON。NULL 可）から、試しに渡す with を作る（night・day は時刻に直す）。free する。*scene は番号か、知らなければ -1 */
char *hana_scene_with(const char *name, const char *with, int *scene);
int hana_car_history(const hana_trend_t *t, const char *key, double seconds, cjs_point_t *out, int cap);
