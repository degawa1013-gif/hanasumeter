/* SPDX-License-Identifier: MIT
 * What may be asked of a car, and when. Hardware-free.
 *   - only requests that read, and never a private or a dangerous number (hana_wire() and hana_closed() in hana_decode.c)
 *   - brakes, steering and shifter only while the car is parked; airbag, cameras, keys, telematics not at all (except for their trouble codes in a proven car: hana_collect.c). Which computer is which is
 *     decided by its address and the make (cars/who.tsv), never by the name or the class a car file gives it. An address nobody knows counts as "only while parked"
 *   - a request this car has never answered is tried for the first time while it is parked. Only the standard ones (service 01 at the engine's address) were made for the road
 *   - after any silence, "busy" or "not finished" a computer must first answer a question it has answered before; if it doesn't, it is left alone until the car has slept (hana_doubt_t) */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "hana_decode.h"

typedef enum { HANA_ECU_FREE, HANA_ECU_PARKED, HANA_ECU_NEVER } hana_ecu_rule_t;
typedef struct {
    const char *name, *tx, *rx;
    hana_ecu_rule_t rule;
    const char *about;
    const char *maps;                                       /* where it keeps lists of the numbers it answers, "2100-2160 221100-2213E0" */
    uint8_t gap;                                            /* ms between two frames of a long answer */
    bool guarded;                                           /* brakes, steering, shifter and the like: known by its address, or the file says so. Otherwise "parked" only means that nobody knows this address */
    bool shared;                                            /* free in this make, but something to be careful with in another one: see hana_ecu_free() */
    bool every;                                             /* harmless in every make: where the standard has the engine and its helpers */
} hana_ecu_t;
#define HANA_ECUS 48                                        /* computers in one car file, at most */
/* the rule for an address. id: of the car file, its first word is the make. *what (NULL allowed): what the table says it is, NULL when nobody knows */
hana_ecu_rule_t hana_who(const char *id, uint32_t address, const char **what);
/* is it something to be careful with (brakes, an airbag, a radar ...) in any other make? What is the climate control in a Toyota is the brakes in a Volkswagen */
bool hana_who_else(const char *id, uint32_t address);
/* the words of a file name another make than its id does ("VW Golf" in toyota-golf-2019), one with other rules: its name and length. 0: they agree, or nobody knows */
size_t hana_other_make(const char *id, const char *words, const char **make);
/* does a name or a description speak of brakes, steering ... (1) or of airbag, restraints, camera, keys, telematics ... (2)? 0: neither. It can only make the rule stricter */
int hana_guarded_words(const char *text);
/* May it be asked on the road? A loaded file says itself of which make the car is. Until the driver has confirmed that on the gadget's screen, the strictest rule of all makes holds */
bool hana_ecu_free(const hana_ecu_t *e);
void hana_make_known(bool yes);                             /* he has / this turns out to be another car (hana_garage.c) */
const hana_ecu_t *hana_ecu(const char *name);               /* "BMS" か "79B" か "79B/7BB"。知らなければ NULL */
const hana_ecu_t *hana_ecus(size_t *count);
bool hana_raw_standard(const hana_ecu_t *e, const char *req);        /* service 01 at an address the standard gives to it: made to be read on the road, in every car */
bool hana_standard_speed(const hana_req_t *q);              /* the speed by the standard, at the engine's address. The gadget itself asks for it to see whether the car stands, whatever the car file says */
/* a request that may be asked on the road although this car has never answered it: a standard one, or what the recorder reads all the time in a proven car */
bool hana_raw_usual(const hana_ecu_t *e, const char *req);
/* 送れない理由。NULL: 送ってよい。proven: この車で返事をもらったことがある。Whether the car lists the number at all is the caller's question (hana_collect_listed) */
const char *hana_raw_refuse(const char *ecu, const char *req, bool parked, bool proven);
/* ---- a computer that behaves oddly ---- */
typedef enum { HANA_SAID_ANSWER, HANA_SAID_NO, HANA_SAID_BUSY, HANA_SAID_SILENT } hana_said_t;      /* an answer / a plain refusal / "busy" (21), "started, not finished" (23), "wait" and nothing after it (78) / nothing */
hana_said_t hana_said(int refusal, bool silent);            /* refusal: the number behind 7F, 0: none */
typedef struct { uint8_t state, why, mute; } hana_doubt_t;                 /* one per computer. All 0 to begin with. why: a hana_said_t. mute: odd answers in a row from a computer that has never answered anything */
/* HANA_DOUBTED: silent, and nobody knows yet whether the whole car has gone to sleep. HANA_ABSENT: silent, and it has never said a word: probably this car has no such computer. Nothing has gone wrong there */
enum { HANA_TRUSTED, HANA_DOUBTED, HANA_LEFT_ALONE, HANA_ABSENT };
/* What to do after an answer. witness: it was the control question, one this computer has answered before. true: now ask the control question */
bool hana_doubt_heard(hana_doubt_t *d, hana_said_t said, bool witness);
bool hana_doubt_no_witness(hana_doubt_t *d, bool there);                   /* there is nothing that it could be asked for a control: after two odd answers it is left alone. there: it has said something before. true: left alone now */
int hana_doubt_car(hana_doubt_t *d, int count, bool awake);                /* the car's heartbeat: awake: a silent computer really is odd. Not awake: it was only the car falling asleep. How many are left alone from now on */

/* 試し描きのための、実車（2026-12、ON・P）で採った返事。バイト数、-1: 無い */
int hana_raw_sample(const char *ecu, const char *req, uint8_t *out, int cap);

/* ---- 頼まれている読み取り ---- */
#define HANA_RAWS 32
typedef void (*hana_raw_cb_t)(void *ctx, int id, const uint8_t *d, int n, const char *why);   /* n < 0: だめだった理由。読むタスクから呼ぶ */
typedef struct {
    int id;
    const hana_ecu_t *ecu;
    char req[8];
    int64_t next_ms, every_ms;     /* every_ms 0: 1 回だけ */
    hana_raw_cb_t cb;
    void *ctx;
    bool busy, gone;
} hana_raw_t;
typedef struct { hana_raw_t job[HANA_RAWS]; int seq; } hana_raws_t;   /* 鍵は呼ぶ側 */
int hana_raws_add(hana_raws_t *r, const char *ecu, const char *req, double every_s, int64_t now_ms, hana_raw_cb_t cb, void *ctx, const char **why);
void hana_raws_remove(hana_raws_t *r, int id);
void hana_raws_remove_all(hana_raws_t *r, const void *ctx);
/* 今すぐ読むべき 1 つ。無ければ NULL。次までの時間を *wait_ms（-1: 何も無い） */
hana_raw_t *hana_raws_due(hana_raws_t *r, int64_t now_ms, int *wait_ms);
/* 終わった（次の時刻を決めるか、消す）。refused: 送らなかった */
void hana_raws_done(hana_raw_t *j, bool refused, int64_t now_ms);
