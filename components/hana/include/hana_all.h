/* SPDX-License-Identifier: MIT
 * 全部読む係。車のコンピューターが答える番号を、空き時間に全部まわし読みして、最後の答えを持っておく。
 *   - 番号は、車のファイル（hana_pack.h）と、車自身が持つ対応表（2100・2120…、221100・221120… の 32 ビット）から。標準の OBD（01xx）は、対応表に載っているものだけを聞く
 *   - よく動く番号ほど細かく、動かない番号はまれに読む。画面が使っている番号は、望みの間隔で読む
 *   - 意味の分からない番号も、生のまま残す。あとで意味が分かれば、過去の記録にも使える
 *   - 何を送ってよいかは hana_raw_refuse が決める（読むだけ、制動などは P のときだけ、初めての番号は P で）
 * ハードに依存しない（test/test_all.py）。鍵は呼ぶ側。 */
#pragma once

#include "hana_raw.h"

#define HANA_NUMS 720                   /* 番号の数の上限。この車（ZE1 40 kWh）では約 450 */
#define HANA_NEVERS 24                  /* numbers this gadget never asks again, at most */
#define HANA_VARIES 0xFFFFFFFFu

typedef enum { HANA_NUM_NEW, HANA_NUM_LIVE, HANA_NUM_NONE } hana_num_state_t;   /* まだ聞いていない / 答える / この車には無い */
typedef struct {
    const hana_ecu_t *ecu;
    char req[8];
    uint8_t state, misses;
    bool map;                           /* 対応表 */
    bool still;                         /* 間隔を変えない（長い履歴の表など） */
    bool wait;                          /* a standard number: not asked before the car's own list has named it */
    bool found;                         /* not in the car file: a list of the car named it */
    bool keep;                          /* it says "nothing" now and then in between (the Leaf's range): keep the last value */
    bool never;                         /* this gadget never asks it again: hana_all_never() */
    bool early;                         /* HANA_NUM_NONE because of a silence, before anything in this car had said a word: the car may have been off (hana_all_slept) */
    uint8_t face;                       /* one of the few by which the car shows that it is the same as last time (hana_all_meet) */
    uint16_t met;                       /* the connection in which it was answered last */
    uint32_t sign;                      /* how the car answers it, kept with the list. A list of numbers: that list; anything else: the length. HANA_VARIES: now this, now that. 0: not known */
    uint16_t n, cap;                    /* 最後の答えの長さと、入れ物の大きさ */
    uint8_t *d;
    uint32_t changes;                   /* 変わった回数 */
    int64_t read_ms, changed_ms, due_ms, want_until;
    int32_t least_ms, every_ms, want_ms;
} hana_num_t;

typedef struct {
    hana_num_t *num;
    int count, live;
    bool dirty;                         /* 答える・無い、が新しく分かった（保存する） */
    int64_t full_ms;                    /* 全部を読み直し始めた時刻（hana_all_again）。0: していない */
    bool full_restless;                 /* that includes the numbers that move all the time: a switch may stand beside a counter */
    uint32_t reads, moved;
    uint8_t turn;                       /* 次に読む列を決める数（hana_all_due） */
    const hana_num_t *eta;              /* 充電の残り時間（リーフの 79B 210B）。1 回の答えに 1 つずつ、行き先を変えながら入っているので、行き先ごとに覚える */
    uint16_t eta_at;                    /* the byte with the number of the destination; the minutes are in the next two */
    uint16_t minutes[16];               /* 0xffff: まだ */
    const hana_ecu_t *last;
    bool strange;                       /* not a proven car: a new number is asked once, not four times, and a list is believed only if its numbers really answer */
    bool parked;                        /* as hana_all_due() was told last */
    bool awake;                         /* since the last connection, or since it has slept, something in this car has answered or refused */
    bool same;                          /* since the last connection this car has shown that the list is its own */
    bool other;                         /* ... that it isn't: hana_all_forget() is due */
    bool own;                           /* the list holds numbers of the maker's own, that may be asked on the road: then the official lists aren't enough to know the car by */
    bool strict;                        /* set after hana_all_meet(): this list is only being tried. Every question has to be answered as it was, and one of them has to be the maker's own */
    bool hold;                          /* what the other car has answered stays in the storage until this one has answered something while parked */
    uint16_t meets;                     /* connections so far */
    bool never_new;                     /* never[] has changed (save it) */
    struct { char tx[9], req[8], why; } never[HANA_NEVERS];           /* why: '!' it made its computer go wrong, '?' perhaps, once; '#' it holds a chassis number. 0: free */
    struct { char last[8], bad[8], before[8]; bool last_new, bad_new, before_new, there; } story[HANA_ECUS];      /* the last question each computer answered as it should; the first one it didn't, and the one before that. there: it has said something, if only "busy" */
    uint8_t speed;                      /* this car has given its speed by the standard (010D): 1 at 7E0, 2 at 18DA10F1. 0: never. Saved with the list, also when no file names that computer */
    hana_doubt_t doubt[HANA_ECUS];      /* in the order of hana_ecus() */
} hana_all_t;

/* 置き場所は呼ぶ側（PSRAM）。num は HANA_NUMS 個。 */
void hana_all_begin(hana_all_t *a, hana_num_t *num);
void hana_all_maps(hana_all_t *a);      /* 車が持つ対応表の番号を足す（hana_all_begin が呼ぶ） */
hana_num_t *hana_all_find(hana_all_t *a, const char *ecu, const char *req);
/* the car this list belongs to answers that question, too, and like this as far as it is known */
bool hana_all_ours(hana_all_t *a, const char *ecu, const char *req, const uint8_t *d, int n);
hana_num_t *hana_all_add(hana_all_t *a, const hana_ecu_t *e, const char *req);
/* 次に読む 1 つ。無ければ NULL と、次までの時間 *wait_ms（-1: 無い）。parked: いま P で止まっている */
hana_num_t *hana_all_due(hana_all_t *a, int64_t now_ms, bool parked, int *wait_ms);
int hana_all_new(const hana_all_t *a, bool parked_only);       /* numbers nobody has tried yet. parked_only: without the standard ones, which don't have to wait until the car is parked */
static inline bool hana_all_learning(const hana_all_t *a) { return hana_all_new(a, false) > 0; }
hana_doubt_t *hana_all_doubt(hana_all_t *a, const char *ecu);
/* a question this computer has answered before, for the control: the one answered last. NULL: it has never answered */
const hana_num_t *hana_all_witness(const hana_all_t *a, const char *ecu, const char *not_this);
typedef enum { HANA_GOT, HANA_REFUSED, HANA_BUSY, HANA_NOTHING, HANA_SILENT } hana_got_t;    /* 答えた / 知らないと断られた / 今は忙しい / 返事が欠けた / the car said nothing at all */
/* 結果を入れる。true: 前と違う答え（記録する） */
bool hana_all_got(hana_all_t *a, hana_num_t *m, hana_got_t how, const uint8_t *d, int n, int64_t now_ms);
/* この番号を、しばらくの間 every_ms ごとに読んでほしい */
void hana_all_want(hana_num_t *m, int every_ms, int64_t now_ms);
/* いま答える番号を、急いで全部読み直す（何かの前と後を比べるため）。0: やめる。left: まだの数 */
#define HANA_RESTLESS 12                /* これより多く変わった番号は、もとからよく動くもの。読み直しにも、比べるのにも入れない */
void hana_all_again(hana_all_t *a, int64_t now_ms);
int hana_all_left(const hana_all_t *a);
void hana_all_forget(hana_all_t *a);    /* 別の車: はじめから。What is never asked again stays so */
void hana_all_slept(hana_all_t *a);     /* the car has slept, or it was off all the time: every computer gets a new chance, and what was silent while nothing at all answered is as good as new */
void hana_all_retry(hana_all_t *a);     /* what the car refused or didn't answer may be asked once more, also computers that seemed not to be there (Muse: learn again) */

/* ---- is it the car this list belongs to? ----
 * What a car has answered is worth something in that car only: in another one the same address may be the brakes. Gadget and adapter move from car to car, and nobody thinks of the file. So after every connection the car
 * shows itself first: how its own lists look (0100 ..., 2100 ...), or where it has none, how long a few answers are, has to be as it was. Until then only what may be asked of every car goes out on the road, and what
 * the recorder itself needs to begin; everything else waits for the car to be parked, as if it were new. A car that answers differently is another one: a->other */
void hana_all_meet(hana_all_t *a);
bool hana_all_unsure(const hana_all_t *a);                                  /* it is about to show itself */
bool hana_all_proven(const hana_all_t *a, const hana_num_t *m);             /* this very car has answered it (or it is one of the questions by which the car shows itself) */

/* ---- what is never asked again ----
 * One question to the author's charger (2191) made it say "busy" to everything until the car had slept. hana_doubt_t leaves such a computer alone for the day. That is the other half: which question it was.
 * heard: after every question, before hana_all_got() */
void hana_all_heard(hana_all_t *a, const char *ecu, const char *req, hana_said_t said);
bool hana_all_there(const hana_all_t *a, const char *ecu);                  /* this computer has said something, today or on the day the list was made */
void hana_all_asleep(hana_all_t *a);                                        /* the whole car has fallen silent: nobody is to blame. Only a number asked for the first time ever right before that is a suspect: one more time */
int hana_all_blame(hana_all_t *a, const char *ecu);                         /* this computer has gone wrong: the question before that is never asked again. Its place in a->never, -1: nobody knows which */
int hana_all_never(hana_all_t *a, const char *ecu, const char *req, char why);                 /* its place in a->never */
bool hana_all_banned(const hana_all_t *a, const char *ecu, const char *req);

/* 答えた番号の一覧の保存と読み込み（1 行に 1 つ、797:221254=1、how it was answered behind it）。書いた長さ */
#define HANA_SAVED 28                   /* bytes of one line, at most */
int hana_all_save(const hana_all_t *a, char *out, size_t cap);
void hana_all_load(hana_all_t *a, const char *text);

/* ---- 名前のついた値（車のファイルの sig の行） ---- */
typedef enum { HANA_SIG_U, HANA_SIG_S, HANA_SIG_BIT, HANA_SIG_NOT, HANA_SIG_LOW7, HANA_SIG_TURNS, HANA_SIG_THERM } hana_sig_kind_t;   /* 符号なし / 符号つき / ビット / 反転したビット / 1 バイトの下 7 ビット / 車が 1 つずつ順番に答える一覧 */
#define HANA_NONES 4
typedef struct {
    const char *name, *ecu, *req, *unit, *about, *ja;     /* ecu "GADGET": 車ではなく、本体が計算した値（hana_collect.c の s_road_now） */
    uint16_t at;                        /* 何バイト目から（返事の頭の番号を除いて 0 から） */
    uint8_t len, kind;                  /* HANA_SIG_BIT のとき len は、いちばん下を 0 とするビットの番号（at の 1 バイトの中） */
    uint16_t count, step;               /* 並んでいる数（1: ただの値）と、次までのバイト数 */
    bool little;                        /* the lowest byte comes first */
    uint8_t nones, sure;                /* sure 2: 確かめた / 1: たぶん / 0: 推測 */
    uint32_t none[HANA_NONES];          /* 「無い」を表す生の値 */
    double mul, add;                    /* value = raw * mul + add */
    double div, pivot;                  /* the same as (raw - pivot) / div where that is exact: 453 / 10 is 45.3, but 453 * 0.1 is 45.300000000000004. div 0, pivot NaN: not used */
    float typical;                      /* 試し描きのときの値 */
} hana_sig_t;
#define HANA_SIGNALS (hana_pack()->sig)
#define HANA_SIGNAL_COUNT (hana_pack()->sigs)
const hana_sig_t *hana_sig(const char *name);
/* 答えから値を取り出す。書いた数（1 つなら 1）。答えが短い・「無い」の印なら NaN を入れる。一覧が全部「無い」なら 0 */
int hana_sig_decode(const hana_sig_t *s, const uint8_t *d, int n, double *out, int cap);
int hana_all_value(const hana_all_t *a, const hana_sig_t *s, const hana_num_t *m, double *out, int cap);     /* 覚えている最後の答えから（順番に答えるものも、そろえて） */
/* 知らない名前を聞かれたときの言葉（似た名前つき）。次に呼ぶまで使える */
const char *hana_sig_unknown(const char *name);

#include "hana_pack.h"
