/* SPDX-License-Identifier: MIT
 * ELM327 互換アダプタとのやりとり。文字の送り受けは hana_elm_io_t に任せる（実機は BLE、試験は偽のアダプタ）。
 * What goes to the adapter is either one of the fixed AT commands in hana_elm.c or a question that hana_wire() has let through, written out from its numbers. */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "hana_raw.h"

typedef struct {
    /* sends. before: a moment of now_ms() after which it must not go out any more, however long the radio has made it wait (0: no matter when). 1: sent, 0: it was too late, -1: the link is gone */
    int (*write)(void *ctx, const char *data, size_t len, int64_t before);
    int (*read)(void *ctx, char *buf, size_t cap, int wait_ms); /* 読めた数、時間切れ 0、切断 -1 */
    int64_t (*now_ms)(void *ctx);
    void (*sleep_ms)(void *ctx, int ms);
    void (*yield)(void *ctx);   /* 次の要求の前に呼ぶ。会話中は待たせる。NULL 可 */
    void *ctx;
} hana_elm_io_t;

typedef enum {
    HANA_ELM_OK,
    HANA_ELM_SILENT,       /* 車が答えない（OFF など） */
    HANA_ELM_TROUBLE,      /* アダプタとのやりとりの乱れ。その要求だけあきらめる */
    HANA_ELM_LOST,         /* 切断・ずれたまま。つなぎ直す */
    HANA_ELM_UNSUPPORTED,  /* このアダプタでは読めない */
    HANA_ELM_KEPT,         /* not sent: it isn't a question this gadget asks, or not now */
    HANA_ELM_LATE,         /* only inside hana_elm.c: not sent, the look at the car is too old by now */
} hana_elm_result_t;

typedef enum { HANA_ASK_OTHER, HANA_ASK_ROUND, HANA_ASK_BEAT } hana_ask_t;      /* anything / the recorder's own round / the question that tells whether the car is awake */
typedef enum { HANA_MAY_NOT, HANA_MAY, HANA_MAY_PARKED } hana_may_t;            /* not at all, or not now / yes / only a car that stands: brakes, steering, an unknown computer, a number this car has never answered */
typedef struct hana_elm hana_elm_t;
struct hana_elm {
    hana_elm_io_t io;
    void (*answer)(void *ctx, const hana_req_t *q, const uint8_t *d, int n);   /* hana_elm_poll が答えをもらうたびに呼ぶ。NULL 可 */
    /* those below NULL: everything the gate lets through is asked, and nobody watches (tests) */
    hana_may_t (*may)(void *ctx, const hana_req_t *q, hana_ask_t how);         /* may this be asked now? */
    /* asks the car whether it stands (gear and speed, the driver's word ...). Called right before a question for HANA_MAY_PARKED, and again when that couldn't go out in time. false: it doesn't, or *r says why nobody
     * knows. NULL: such questions are never asked */
    bool (*stands)(hana_elm_t *e, hana_elm_result_t *r);
    int64_t looked;         /* when it last said that it does. 0: never. Compared directly before such a question goes out */
    void (*said)(void *ctx, hana_elm_t *e, const hana_req_t *q, hana_said_t said);      /* after every question. It may ask another one (the control question) */
    void (*beat)(void *ctx, bool awake);                                       /* the car answered the question that tells whether it is awake, or didn't */
    bool (*spare)(void *ctx, hana_req_t *q);                                   /* a question for that, when nothing in the recorder's own round can be asked */
    void (*deaf)(void *ctx);                                                   /* the first question since the connection went out at 250 kbit/s, and the bus answered with an error: perhaps another car */
    bool heard;             /* something in this car has answered since the connection */
    bool once;              /* hana_elm_poll: one answer is enough, to see that the car is still awake */
    bool strange;           /* not a proven car: one silent computer doesn't mean that the car is off */
    bool awake;             /* the round before this one was answered */
    int kbit;               /* the speed of the car's bus. 0: 500 */
    bool slow_bus;          /* the adapter is set up for 250 */
    bool need_init;
    bool slow;              /* 返事を待つ時間を延ばしてある（故障コード）。次に聞く前に戻す */
    uint32_t target;        /* いまの宛先（ATSH）。0: 決めていない */
    bool narrow;            /* 受け取る範囲を広げられないアダプタ: 宛先のたびに ATCRA で決める */
    uint32_t flow;          /* 長い答えの続きを求める宛先（ATFCSH と ATFCSD） */
    bool wide;              /* set up for 29-bit addresses */
    bool plain;             /* an adapter that can't be told where to ask for the rest of a long answer from a 29-bit address: it finds out by itself */
    bool asking;            /* inside said(): its own questions aren't watched */
    uint8_t odd;            /* answers in a row that made no sense */
    char refused[44];       /* the first setting that wasn't answered with OK, and what came instead: for the list of events, which empties it */
    int64_t timed_out_at;   /* 0: なし */
    char id[32];            /* ATI の返事 */
    uint8_t count;          /* 答えの枠の数を付けて聞けるか。0: まだ試していない / 1: 聞ける / 2: 聞けない（hana_elm.c の「枠の数」） */
#define HANA_ELM_SEEN 2048
    uint32_t seen[HANA_ELM_SEEN];   /* 前の答えの枠の数。要求の見出し 24 ビット + 数 8 ビット。約 400 の番号がぶつからない大きさ（だから、この構造体は外付けの RAM に置く） */
    char buf[2560];         /* 最後の応答。改行区切りの行だけ */
};

void hana_elm_begin(hana_elm_t *e, const hana_elm_io_t *io);
/* 読み取りの要求を 1 つ送る。OK なら e->buf に応答の行。 */
hana_elm_result_t hana_elm_ask(hana_elm_t *e, const hana_req_t *q);
/* 故障コードを読む（19 02 FF。読むだけで、消さない。いつも、車が止まっているのを確かめてから）。答えは hana_payload("1902", …) で取り出す: 印 1 バイト + [コード 3・様子 1] のくり返し */
hana_elm_result_t hana_elm_codes(hana_elm_t *e, const char *tx, const char *rx, uint32_t how);      /* how: HANA_CODES, or one of the official two (hana_payload("03", ...): how many, then 2 bytes each) */
bool hana_elm_official(const char *tx, const char *rx);       /* one of the addresses the law has given to the engine's computers */
/* 車が断った番号（7F ○○ の後ろ）。断っていなければ 0 */
int hana_elm_refusal(const hana_elm_t *e, const char *rx);
/* 12V の電圧（ATRV）。車には何も送らない。 */
hana_elm_result_t hana_elm_voltage(hana_elm_t *e, double *volts);

typedef struct {
    int answered;
    bool silent;              /* 車が答えなかった */
    bool idle;                /* there was nothing that may be asked (a new car file, and nobody has said yet that the car is parked) */
    hana_elm_result_t last;   /* LOST・UNSUPPORTED なら読むのをやめた */
} hana_poll_t;

/* 組をまとめて読み、値に足す。最初の要求（probe）に車が答えなければ、残りは送らない（前の周回に答えていたら、ほかのコンピューターにもう 1 つだけ聞く）。 */
hana_poll_t hana_elm_poll(hana_elm_t *e, hana_group_t group, bool probe, hana_values_t *v);
