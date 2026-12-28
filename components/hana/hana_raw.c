/* SPDX-License-Identifier: MIT */
#include "hana_raw.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "hana_pack.h"

#include "hana_raw_samples.inc"

/* ---- which computer is it? by address, not by name ---- */

static const struct { const char *makes; uint8_t rule; bool here; const char *at, *what; } WHO[] = {
#include "hana_who.inc"                 /* the lines of cars/who.tsv, written by tools/cars.py. makes "*": every make. here: never, but only in these makes */
};
enum { ROWS = sizeof(WHO) / sizeof(WHO[0]) };
/* is this one of the words of a list? */
static bool listed(const char *list, const char *w, size_t n) {
    for (const char *p = list; *p; p += strcspn(p, " "), p += *p == ' ') if (strcspn(p, " ") == n && memcmp(p, w, n) == 0) return true;
    return false;
}
static bool stands_in(int row, uint32_t address) {
    char t[9];
    return listed(WHO[row].at, t, (size_t)snprintf(t, sizeof(t), address > 0xFFF ? "%08X" : "%03X", (unsigned)address));
}
hana_ecu_rule_t hana_who(const char *id, uint32_t address, const char **what) {
    size_t k = strcspn(id, "-");
    int mine = -1, any = -1, other = -1;
    for (int i = 0; i < ROWS; i++) {
        if (!stands_in(i, address)) continue;
        if (WHO[i].makes[0] == '*') any = i;
        else if (listed(WHO[i].makes, id, k)) mine = i;
        else if (!WHO[i].here && (other < 0 || WHO[i].rule > WHO[other].rule)) other = i;
    }
    int at = mine >= 0 ? mine : any >= 0 ? any : other;
    if (at >= 0 && at == other && WHO[at].rule == HANA_ECU_FREE) at = -1;                                           /* harmless in another make says nothing about this one */
    if (what) *what = at >= 0 ? WHO[at].what : NULL;
    return at >= 0 ? (hana_ecu_rule_t)WHO[at].rule : HANA_ECU_PARKED;                                               /* nobody knows it: only while parked */
}
bool hana_who_else(const char *id, uint32_t address) {
    for (int i = 0; i < ROWS; i++) if (WHO[i].rule != HANA_ECU_FREE && !listed(WHO[i].makes, id, strcspn(id, "-")) && stands_in(i, address)) return true;
    return false;
}
static bool s_make_known;
void hana_make_known(bool yes) { s_make_known = yes; }
bool hana_ecu_free(const hana_ecu_t *e) { return e->rule == HANA_ECU_FREE && (!e->shared || s_make_known || hana_pack()->proven); }
static bool az(char c) { return (c >= '0' && c <= '9') || ((c | 32) >= 'a' && (c | 32) <= 'z'); }
size_t hana_other_make(const char *id, const char *words, const char **make) {
    for (int i = 0; i < ROWS; i++) {
        if (WHO[i].makes[0] == '*' || listed(WHO[i].makes, id, strcspn(id, "-"))) continue;
        size_t n;
        for (const char *m = WHO[i].makes; *m; m += n, m += *m == ' ') {
            n = strcspn(m, " ");
            bool word = memcmp(m, "seat", 4) == 0 || memcmp(m, "ram", 3) == 0;            /* also words of every day: "7 seats" would do, "7 seat" not. As makes they are written large */
            for (const char *p = words; *p; p++) if ((p == words || !az(p[-1])) && strncasecmp(p, m, n) == 0 && !az(p[n]) && !(word && *p == *m)) { *make = m; return n; }
        }
    }
    return 0;
}
static bool has(const char *text, const char *w) {                          /* w is in small letters */
    for (; *text; text++) { size_t i = 0; while (w[i] && (unsigned char)w[i] == (unsigned char)tolower((unsigned char)text[i])) i++; if (!w[i]) return true; }
    return false;
}
int hana_guarded_words(const char *text) {
    static const char *const NEVER[] = {"airbag", "air bag", "srs", "camera", "radar", "immobili", "key", "gateway", "telemat", "ecall", "restraint", "occupant", "rcm", "エアバッグ", "乗員", "カメラ", "レーダー", "キー", "イモビ"};
    static const char *const PARKED[] = {"brake", "abs", "steer", "eps", "shift", "gearbox", "gear box", "ブレーキ", "ステアリング", "操舵", "変速", "シフト"};
    for (size_t i = 0; i < sizeof(NEVER) / sizeof(NEVER[0]); i++) if (has(text, NEVER[i])) return 2;
    for (size_t i = 0; i < sizeof(PARKED) / sizeof(PARKED[0]); i++) if (has(text, PARKED[i])) return 1;
    return 0;
}

const hana_ecu_t *hana_ecus(size_t *count) { *count = (size_t)hana_pack()->ecus; return hana_pack()->ecu; }
static bool same(const char *a, const char *b) { while (*a && *b) if (toupper((unsigned char)*a++) != toupper((unsigned char)*b++)) return false; return !*a && !*b; }
const hana_ecu_t *hana_ecu(const char *name) {
    size_t n;
    const hana_ecu_t *E = hana_ecus(&n);
    for (size_t i = 0; i < n; i++) {
        char both[20];
        if (same(name, E[i].name) || same(name, E[i].tx)) return &E[i];
        if (!strchr(name, '/')) continue;
        snprintf(both, sizeof(both), "%s/%s", E[i].tx, E[i].rx);
        if (same(name, both)) return &E[i];
    }
    return NULL;
}

/* ---- may this be asked? ---- */

bool hana_raw_standard(const hana_ecu_t *e, const char *req) {
    hana_wire_t w;
    return req[0] == '0' && hana_address(e->tx, e->rx, &w) && (w.wide ? w.tx == 0x18DA10F1 : w.tx >= 0x7E0 && w.tx <= 0x7E7);
}
bool hana_standard_speed(const hana_req_t *q) { return strcmp(q->req, "010D") == 0 && ((strcmp(q->tx, "7E0") == 0 && strcmp(q->rx, "7E8") == 0) || (strcmp(q->tx, "18DA10F1") == 0 && strcmp(q->rx, "18DAF110") == 0)); }
bool hana_raw_usual(const hana_ecu_t *e, const char *req) {
    if (hana_raw_standard(e, req)) return true;
    if (!hana_pack()->proven) return false;
    for (int g = HANA_GROUP_FAST; g <= HANA_GROUP_MOTOR; g++) {
        size_t n;
        const hana_req_t *q = hana_group((hana_group_t)g, &n);
        for (size_t i = 0; i < n; i++) if (strcmp(q[i].tx, e->tx) == 0 && strcmp(q[i].req, req) == 0) return true;
    }
    return false;
}
const char *hana_raw_refuse(const char *name, const char *req, bool parked, bool proven) {
    static HANA_FAR char no[220];
    const hana_ecu_t *e = hana_ecu(name);
    if (!e) {
        size_t n, k = (size_t)snprintf(no, sizeof(no), "unknown computer. Use one of:");
        const hana_ecu_t *E = hana_ecus(&n);
        for (size_t i = 0; i < n && k + 24 < sizeof(no); i++) if (E[i].rule != HANA_ECU_NEVER) k += (size_t)snprintf(no + k, sizeof(no) - k, " %.12s", E[i].name);
        return no;
    }
    if (e->rule == HANA_ECU_NEVER) return hana_pack()->proven ? "this gadget reads only the trouble codes of the airbag and driver-assistance computers, while parked in P: hana.car {\"action\": \"codes\"}" : "airbag, cameras, keys, gateways and telematics are never asked";
    if (!hana_req_read_only(req)) return "only read requests are allowed: 21xx or 22xxxx in upper-case hex, for example 2104 or 22121A";
    hana_wire_t w;
    if (!hana_address(e->tx, e->rx, &w)) return "this address can't be asked";
    const char *closed = hana_closed(w.tx, (uint32_t)strtoul(req, NULL, 16), (int)strlen(req));
    if (closed) return closed;
    if (!hana_ecu_free(e) && !parked) return hana_pack()->proven ? "the brake, steering and shifter computers are read only while parked in P" : "this computer is read only while the car is parked: brakes, steering, shifter, or an address nobody knows";
    if (!parked && !proven && !hana_raw_usual(e, req)) return "this request has never been answered by this car: it must succeed once while parked in P before it can be used on the road";
    return NULL;
}

/* ---- a computer that behaves oddly ---- */

hana_said_t hana_said(int refusal, bool silent) {
    if (silent) return HANA_SAID_SILENT;
    return !refusal ? HANA_SAID_ANSWER : refusal == 0x21 || refusal == 0x23 || refusal == 0x78 ? HANA_SAID_BUSY : HANA_SAID_NO;
}
bool hana_doubt_heard(hana_doubt_t *d, hana_said_t said, bool witness) {
    if (d->state == HANA_LEFT_ALONE) return false;
    if (said == HANA_SAID_ANSWER || said == HANA_SAID_NO) { d->state = HANA_TRUSTED; d->mute = 0; return false; }
    d->why = (uint8_t)said;
    if (!witness) return d->state == HANA_TRUSTED;
    d->state = said == HANA_SAID_BUSY ? HANA_LEFT_ALONE : HANA_DOUBTED;    /* "busy": the car is awake, so it is the computer. Silent: the whole car may have been switched off */
    return false;
}
bool hana_doubt_no_witness(hana_doubt_t *d, bool there) {
    if (d->state != HANA_LEFT_ALONE && ++d->mute >= 2) d->state = there ? HANA_LEFT_ALONE : HANA_ABSENT;
    return d->state == HANA_LEFT_ALONE;
}
int hana_doubt_car(hana_doubt_t *d, int count, bool awake) {
    int n = 0;
    for (int i = 0; i < count; i++) if (d[i].state == HANA_DOUBTED) { d[i].state = awake ? HANA_LEFT_ALONE : HANA_TRUSTED; n += awake; }
    return n;
}
int hana_raw_sample(const char *name, const char *req, uint8_t *out, int cap) {
    const hana_ecu_t *e = hana_pack()->proven ? hana_ecu(name) : NULL;       /* the samples are the Leaf's */
    for (size_t i = 0; e && i < sizeof(SAMPLE) / sizeof(SAMPLE[0]); i++) {
        if (strcmp(SAMPLE[i].tx, e->tx) != 0 || strcmp(SAMPLE[i].req, req) != 0) continue;
        int n = SAMPLE[i].n < cap ? SAMPLE[i].n : cap;
        memcpy(out, SAMPLE[i].d, (size_t)n);
        return n;
    }
    return -1;
}

/* ---- 頼まれている読み取り ---- */

int hana_raws_add(hana_raws_t *r, const char *ecu, const char *req, double every_s, int64_t now, hana_raw_cb_t cb, void *ctx, const char **why) {
    /* 今は走っていても、あとで止まれば読める。形のおかしいものと、決して送らないものだけをここで断る */
    *why = hana_raw_refuse(ecu, req, true, true);
    if (*why) return 0;
    for (int i = 0; i < HANA_RAWS; i++) {
        if (r->job[i].id) continue;
        r->job[i] = (hana_raw_t){.id = ++r->seq, .ecu = hana_ecu(ecu), .next_ms = now, .every_ms = every_s > 0 ? (int64_t)(every_s * 1000) : 0, .cb = cb, .ctx = ctx};
        snprintf(r->job[i].req, sizeof(r->job[i].req), "%s", req);
        return r->job[i].id;
    }
    *why = "too many raw reads at the same time: 32 at most";
    return 0;
}
static void drop(hana_raw_t *j) { if (j->busy) j->gone = true; else memset(j, 0, sizeof(*j)); }
void hana_raws_remove(hana_raws_t *r, int id) { for (int i = 0; i < HANA_RAWS; i++) if (r->job[i].id == id && id) drop(&r->job[i]); }
void hana_raws_remove_all(hana_raws_t *r, const void *ctx) { for (int i = 0; i < HANA_RAWS; i++) if (r->job[i].id && r->job[i].ctx == ctx) drop(&r->job[i]); }
hana_raw_t *hana_raws_due(hana_raws_t *r, int64_t now, int *wait) {
    hana_raw_t *best = NULL;
    *wait = -1;
    for (int i = 0; i < HANA_RAWS; i++) {
        hana_raw_t *j = &r->job[i];
        if (!j->id || j->busy) continue;
        int64_t left = j->next_ms - now;
        if (left <= 0) { if (!best || j->next_ms < best->next_ms) best = j; left = 0; }   /* いちばん待たせているもの */
        if (*wait < 0 || left < *wait) *wait = (int)left;
    }
    if (best) best->busy = true;
    return best;
}
void hana_raws_done(hana_raw_t *j, bool refused, int64_t now) {
    j->busy = false;
    if (j->gone || !j->every_ms) { memset(j, 0, sizeof(*j)); return; }
    j->next_ms += j->every_ms;
    if (refused && j->next_ms < now + 2000) j->next_ms = now + 2000;   /* 今は送れないもの: 急いで何度も断らない */
    if (j->next_ms <= now) j->next_ms = now + (j->every_ms < 50 ? j->every_ms : 50);   /* 間に合わなければ、ためずに詰める */
}
