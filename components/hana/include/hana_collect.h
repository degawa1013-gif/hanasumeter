/* SPDX-License-Identifier: MIT
 * 全部読む係を本体で動かす（hana_collect.c）。読むタスクと、名前で値を使う側の境目。 */
#pragma once

#include <stdbool.h>

#include "hana_nmea.h"
#include "hana_elm.h"
#include "hana_garage.h"

typedef struct cJSON cJSON;

void hana_collect_start(void);
void hana_collect_learn(char *list);             /* "797:221101=1,…"（書き換える）: この車が答える番号を、USB から教える */
void hana_collect_forget(void);                  /* 別の車 */
void hana_collect_trip(const char *id);          /* 走行（充電）の始まり。""（終わり） */
/* ためた分を送る列に置く・番号の一覧を残す（見張りのタスクから）。now: 電源を切る前に、いまある分も */
void hana_collect_house(bool now);
void hana_collect_motion(bool driving);          /* 本体の揺れと回転の 1 秒の平均を、記録に足す（画面のタスクから、何度でも） */
void hana_collect_place(const hana_fix_t *f);    /* 差し込み口の GPS の、新しい位置（画面のタスクから） */
float hana_collect_rate(void);                   /* 1 秒に読めている数（この 10 秒ほどの平均） */
void hana_collect_close(void);                   /* hana.sync: いま書いている 1 本も、すぐ送る */
/* 読むタスクから */
void hana_collect_watch(hana_elm_t *e);          /* every question passes by here: may it be asked now, and did the computer behave oddly? */
/* 1 つ読む。1: 読んだ / 0: 今は無い（*wait_ms: 次まで。-1: 無い）/ -1: 切れた */
int hana_collect_one(hana_elm_t *e, bool parked, bool charging, int *wait_ms);
int hana_collect_off_ms(void);                   /* 車のスイッチが切れてからの時間（ms）。0: 入っている、分からない */
bool hana_collect_switch(void);                  /* can the car's switch be read at all? */
bool hana_collect_hurry(bool parked);            /* 番号を覚えている最中か、Muse が全部の読み直しを待っている */
void hana_collect_answer(void *ctx, const hana_req_t *q, const uint8_t *d, int n);      /* ふだんの読み取りの答え */
void hana_collect_awake(void);                   /* 車が答えた */
void hana_collect_slept(void);                   /* the car has been asleep: computers that were left alone may be asked again */
bool hana_collect_proven(const char *ecu, const char *req);
/* A loaded file may say that the car's bus runs at 250 kbit/s. One question at the wrong speed disturbs every computer on it. So while nobody has answered at that speed in the last ten minutes (a file that is wrong, another car),
 * every question is one for a car that stands and whose driver has said so */
bool hana_collect_bus_open(void);
bool hana_collect_unsure(void);                  /* just connected: is it still the same car? It is about to show that, which takes a second */
/* why a program may not ask for this number: neither the car file nor a list of the car names it, or the car has refused it. NULL: it may. Without this, a page could try every number of the steering computer */
const char *hana_collect_unlisted(const char *ecu, const char *req);
bool hana_collect_refused(const char *name);     /* the car has refused the number behind this name */
uint32_t hana_collect_could(void);               /* HANA_HAS_*: what this car can give, as far as anybody knows. Its file names the charge, for hybrids, but its own list may not */
int hana_collect_still(void);                    /* for how many seconds the motion sensor has felt nothing (under 10 mg). 0: it moves, or there is no sensor */
int64_t hana_collect_still_ms(void);             /* when it had last been still for three seconds. 0: never */
bool hana_collect_known(void);                   /* this car has answered something of its car file before */
bool hana_collect_ours(const hana_req_t *q, const uint8_t *d, int n);      /* the car of the file in use answers this question like that, too */
bool hana_collect_home(hana_home_t *h);          /* the question this car can be known by later (hana_garage.h). false: it has shown nothing yet that any car may be asked for */
int hana_collect_is(const hana_home_t *h);       /* is it this car? 1: it has answered that question so, 0: differently, -1: it hasn't been asked since it is here, or it never answers it */
uint32_t hana_collect_face(char *names, size_t cap, int *values);        /* what stands for this very car: how its own lists look. 0: not everything on them has been asked yet. values: how many named values it gives; names: a few of them, in the gadget's language */
bool hana_collect_new(void);                     /* there are numbers waiting for the car to be parked */
bool hana_collect_foreign(void);                 /* this isn't the car of last time, and nothing has been learnt about it yet */
bool hana_collect_speechless(void);              /* the computer that gives the official speed doesn't answer just now, or is left alone: nobody can tell whether the car stands */
int hana_collect_speed(int given);               /* has this car ever given its speed by the standard? 0: no, 1: at 7E0, 2: at 18DA10F1. given: it has just done so there (0: only asking) */
bool hana_collect_codes_due(void);               /* 故障コードを頼まれている */
bool hana_collect_codes(hana_elm_t *e);          /* reads them, one computer after the other, as long as the car stands (e->stands). false: 切れた */
void hana_collect_codes_refuse(const char *why);
/* 名前の値。数（1 つなら 1）、0: まだ / -1: 知らない名前（*why）。every_ms: この間隔で読んでほしい。0: 頼まない */
int hana_collect_signal(const char *name, int every_ms, double max_age_s, double *out, int cap, const char **why);
void hana_collect_part_dump(void);               /* 試験用の本体だけ: 最後の 1 本を USB へ */
cJSON *hana_collect_command(const cJSON *args);  /* 命令 hana.car。60 秒ほど待つことがある */
