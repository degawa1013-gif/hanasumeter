/* SPDX-License-Identifier: MIT
 * お知らせの条件。Core2 だけで判断する（圏外でも、iPhone がロック中でも遅れない）。ハードに依存しない。 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "hana_decode.h"

#define HANA_RULES 8
#define HANA_SAY_MAX 72
#define HANA_BY_PROGRAM 0x50

typedef struct {
    char field[12];          /* 空: 使っていない */
    char op;                 /* '<' か '>' */
    bool ask;                /* Muse にも伝えて、返事をもらう */
    uint8_t by;              /* HANA_BY_PROGRAM, or anything else: a person. (This byte was a gap in what older versions have stored) */
    double limit;
    char say[HANA_SAY_MAX];  /* 画面に出す言葉。空なら値から作る */
} hana_rule_t;

/* What the screen still has to say about an alert: that it has fired, or that its value can't be read any more. It stays here until somebody can really see it (hana_ui.c) */
enum { HANA_TELL_NOTHING, HANA_TELL_ALERT, HANA_TELL_BLIND };
typedef struct { bool fired; uint8_t run, tell; double x; int64_t at; } hana_rule_state_t;       /* x: the value that made it fire; at: when (whoever checks fills that in) */

/* 名前で値を取る。画面・条件・Muse の命令で共通。知らない名前は hana_field() が NULL。 */
typedef struct { const char *key, *ja, *en, *unit; uint32_t has; int digits; } hana_field_t;
const hana_field_t *hana_field(const char *key);
const hana_field_t *hana_fields(size_t *count);
bool hana_value(const hana_values_t *v, const char *key, double *out);

/* Language and units of everything the gadget itself shows. Values inside, in programs and on the VM stay km/h, km and °C: only what a person reads is turned */
typedef struct { bool ja, miles, fahrenheit; } hana_taste_t;
void hana_taste_set(hana_taste_t t);
hana_taste_t hana_taste(void);
#define HANA_T(english, japanese) (hana_taste().ja ? (japanese) : (english))
double hana_shown(const hana_field_t *f, double x, const char **unit);       /* the number and the unit to show */

/* One alert for each value and direction, for the person and for programs each: a new one takes the place of the old. What a person has set no program can change or take away; if all places are
 * taken, a person's alert gets that of a program's. Whatever is wrong with it is returned, NULL: nothing. *changed: it wasn't there like this before.
 * The other alerts notice nothing of it, and with the same limit this one, too, remembers what it has told: a program may set its alert again and again */
const char *hana_rule_set(hana_rule_t rules[HANA_RULES], hana_rule_state_t st[HANA_RULES], const char *field, char op, double limit, const char *say, bool ask, bool program, bool *changed);
/* takes away the alerts for this value, or "all"; a program only those of programs. How many */
int hana_rule_remove(hana_rule_t rules[HANA_RULES], hana_rule_state_t st[HANA_RULES], const char *field, bool program);
/* 今回読んだ値（fresh）で確かめる。新しく当てはまった番号、なければ -1。
 * 1 度知らせたら、値が十分に戻るまで黙る。出力・車速・電流は一瞬の跳ねを避けて 2 回続いたら。 */
int hana_rule_check(const hana_rule_t rules[HANA_RULES], hana_rule_state_t st[HANA_RULES], const hana_values_t *v, uint32_t fresh);
void hana_rule_text(char *out, size_t cap, const hana_rule_t *r, double x);        /* "Charge 19.8 %" */
extern const hana_rule_t HANA_RULES_FIRST[HANA_RULES];                        /* the alerts a new gadget has */
/* the words of these alerts in the language of now, as long as nobody has written others. true: something has changed */
bool hana_rules_words(hana_rule_t rules[HANA_RULES]);
