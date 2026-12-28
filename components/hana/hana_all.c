/* SPDX-License-Identifier: MIT */
#include "hana_all.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef ESP_PLATFORM                     /* 答えの置き場所。本体では外付けの RAM */
#include "esp_heap_caps.h"
#define HANA_ALL_ALLOC(p, n) heap_caps_realloc(p, n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)
#else
#define HANA_ALL_ALLOC(p, n) realloc(p, n)
#endif

enum { FIRST_MS = 4000, LONGEST_MS = 60000, AGAIN_MS = 1500 };

static bool is01(const char *req) { return req[0] == '0'; }
static unsigned value_of(const char *req) { return (unsigned)strtoul(req, NULL, 16); }
static bool standard_page(const char *req) { return is01(req) && value_of(req) % 32 == 0; }
static const char *const DOOR[] = {"", "7E0", "18DA10F1"};            /* where the standard has the engine: hana_all_t.speed */
static uint8_t door(const char *tx, const char *req) { return strcmp(req, "010D") != 0 ? 0 : strcmp(tx, DOOR[1]) == 0 ? 1 : strcmp(tx, DOOR[2]) == 0 ? 2 : 0; }

/* A number of service 01 is asked only if the car's own list names it. The lists hang together: 0100 says whether there is a 0120, and so on */
static void add_pages(hana_all_t *a, const hana_ecu_t *e, const char *req) {
    char page[8];
    for (unsigned v = 0x0100; v < value_of(req); v += 32) { snprintf(page, sizeof(page), "%04X", v & 0xffff); hana_all_add(a, e, page); }
}
void hana_all_begin(hana_all_t *a, hana_num_t *num) {
    const hana_pack_t *p = hana_pack();
    memset(a, 0, sizeof(*a));
    a->num = num;
    a->strange = !p->proven;
    memset(num, 0, sizeof(*num) * HANA_NUMS);
    for (int i = 0; i < p->knowns; i++) {
        const hana_known_t *k = &p->known[i];
        if (is01(k->req)) add_pages(a, k->ecu, k->req);
        hana_num_t *m = hana_all_add(a, k->ecu, k->req);
        if (!m || m->map) continue;
        m->least_ms = (int32_t)(k->least_s * 1000);
        m->still = k->still;
        m->keep = k->keep;
        m->every_ms = m->still || m->least_ms > FIRST_MS ? m->least_ms : FIRST_MS;
    }
    hana_all_maps(a);
    for (int i = 0; i < a->count; i++) a->num[i].found = false;
    for (int i = 0; i < p->sigs; i++) if (p->sig[i].kind == HANA_SIG_TURNS && !a->eta) { a->eta = hana_all_find(a, p->sig[i].ecu, p->sig[i].req); a->eta_at = p->sig[i].at; }
    memset(a->minutes, 0xff, sizeof(a->minutes));
}
/* 対応表そのもの。続きの印が途切れていても、その先に別の表があることがある（リーフの 221180 → 2211C0）ので、置かれる場所は全部聞く。01 と 21 は、前の表の続きの印に従う */
void hana_all_maps(hana_all_t *a) {
    size_t n;
    const hana_ecu_t *E = hana_ecus(&n);
    for (size_t i = 0; i < n; i++) {
        if (E[i].rule == HANA_ECU_NEVER || E[i].guarded) continue;
        unsigned from, to;
        int k;
        for (const char *m = E[i].maps; m && sscanf(m, " %x-%x%n", &from, &to, &k) == 2; m += k)
            for (unsigned v = from; v <= to; v += 32) { if (v < 0x10000 && v != from) break; char req[8]; snprintf(req, sizeof(req), v > 0xffff ? "%06X" : "%04X", v & 0xffffff); hana_all_add(a, &E[i], req); }
    }
}
hana_num_t *hana_all_find(hana_all_t *a, const char *ecu, const char *req) {
    const hana_ecu_t *e = hana_ecu(ecu);
    for (int i = 0; e && i < a->count; i++) if (a->num[i].ecu == e && strcmp(a->num[i].req, req) == 0) return &a->num[i];
    return NULL;
}
hana_num_t *hana_all_add(hana_all_t *a, const hana_ecu_t *e, const char *req) {
    if (!e || !hana_req_read_only(req) || hana_raw_refuse(e->name, req, true, true)) return NULL;     /* 決して送らないものは、一覧にも入れない */
    hana_num_t *m = hana_all_find(a, e->tx, req);
    if (m) return m;
    if (a->count >= HANA_NUMS) return NULL;
    m = &a->num[a->count++];
    memset(m, 0, sizeof(*m));
    m->ecu = e;
    snprintf(m->req, sizeof(m->req), "%s", req);
    m->map = hana_pack_is_map(e, req) || standard_page(req);
    m->wait = is01(req) && value_of(req) != 0x0100;
    m->found = true;
    if (hana_all_banned(a, e->tx, req)) m->never = true, m->state = HANA_NUM_NONE;
    m->still = m->map;
    m->least_ms = a->strange ? 2000 : 4000;                           /* another car is studied: the more often a number nobody knows is read, the sooner its meaning shows */
    m->every_ms = m->map ? 24 * 3600 * 1000 : FIRST_MS;
    return m;
}

static void none(hana_all_t *a, hana_num_t *m) { a->dirty = a->dirty || (a->awake && m->state != HANA_NUM_NONE); m->state = HANA_NUM_NONE; m->early = !a->awake; }
/* Something in this car has said a word. From now on a silence means something, and those before were not the car's sleep */
static void woken(hana_all_t *a) {
    if (a->awake) return;
    a->awake = true;
    for (int i = 0; i < a->count; i++) if (a->num[i].early) a->num[i].early = false, a->dirty = true;
}
static void slept(hana_all_t *a) {
    for (int i = 0; i < a->count; i++) if (a->num[i].early) a->num[i].early = false, a->num[i].state = HANA_NUM_NEW;
    a->awake = false;
}
void hana_all_slept(hana_all_t *a) {
    slept(a);
    memset(a->doubt, 0, sizeof(a->doubt));
    memset(a->story, 0, sizeof(a->story));
}
hana_doubt_t *hana_all_doubt(hana_all_t *a, const char *ecu) {
    size_t n;
    const hana_ecu_t *e = hana_ecu(ecu), *E = hana_ecus(&n);
    return e ? &a->doubt[e - E] : NULL;
}
const hana_num_t *hana_all_witness(const hana_all_t *a, const char *ecu, const char *not_this) {
    const hana_ecu_t *e = hana_ecu(ecu);
    const hana_num_t *best = NULL;
    for (int i = 0; e && i < a->count; i++) {
        const hana_num_t *m = &a->num[i];
        if (m->ecu != e || m->state != HANA_NUM_LIVE || !m->read_ms || strcmp(m->req, not_this) == 0) continue;
        if (!best || (best->map && !m->map) || (best->map == m->map && m->read_ms > best->read_ms)) best = m;
    }
    return best;
}
/* one address nobody knows: brakes, for all we know. It is read only while parked, but then it takes part in the round like the others, so that Muse can find out what it is */
static bool unknown(const hana_ecu_t *e) { return e->rule != HANA_ECU_NEVER && !hana_ecu_free(e) && !e->guarded; }
static bool trusted(const hana_all_t *a, const hana_num_t *m) { size_t n; return a->doubt[m->ecu - hana_ecus(&n)].state == HANA_TRUSTED; }
bool hana_all_proven(const hana_all_t *a, const hana_num_t *m) { return m->state == HANA_NUM_LIVE && (a->same || m->met == a->meets || (m->face && (m->sign || !a->strange))); }
static bool may(const hana_all_t *a, const hana_num_t *m, bool parked, int64_t now) {
    if (m->state == HANA_NUM_NONE || m->wait || !trusted(a, m)) return false;
    if (!parked && !hana_all_proven(a, m) && !hana_raw_standard(m->ecu, m->req)) return false;                       /* 初めての番号は、P で止まっているときに */
    if (!hana_ecu_free(m->ecu)) return m->ecu->rule != HANA_ECU_NEVER && parked && (m->want_until > now || unknown(m->ecu));      /* 制動・操舵・変速: P で、しかも頼まれているときだけ */
    return true;
}
static int32_t pace(const hana_num_t *m, int64_t now) { return m->want_until > now && m->want_ms < m->every_ms ? m->want_ms : m->every_ms; }
/* 全部の読み直し（hana_all_again）で、まだ読んでいないもの。動かない表・前からよく動いているものは、比べても役に立たないので入れない */
static bool again(const hana_all_t *a, const hana_num_t *m) {
    return a->full_ms && m->state == HANA_NUM_LIVE && !m->map && !m->still && (a->parked ? hana_ecu_free(m->ecu) || unknown(m->ecu) : hana_ecu_free(m->ecu) && hana_all_proven(a, m)) && (m->changes <= HANA_RESTLESS || a->full_restless) && m->read_ms < a->full_ms && !m->misses && trusted(a, m);
}
/* どれだけ待たせているか（望みの間隔の何倍か）。負: まだ */
static float late(const hana_num_t *m, int64_t now) {
    if (m->due_ms > now) return -1;                                    /* 忙しいと断られた・返事が欠けた: 決めた時刻まで待つ */
    if (!m->read_ms) return 3;
    int32_t p = pace(m, now);
    int64_t age = now - m->read_ms, long_ = 2 * (int64_t)(m->every_ms > LONGEST_MS ? m->every_ms : LONGEST_MS);
    if (age < p) return m->due_ms ? 1.5f : -1;
    /* 走行中は、動く番号だけで読み切れない。何倍待たせたかだけで比べると、いつも同じ値の番号には何分も順番が来ない。だから、長く放ってあるものを先に */
    return age > long_ ? 400 + (float)(age - long_) / 2000 : (float)(age - p) / (float)p;
}
/* 全部の読み直しの順番。人が何かしたときに変わりやすいコンピューターから */
static float first(const hana_ecu_t *e) {
    static const char *const ORDER[] = {"IPDM", "VCM", "HVAC", "METER", "BCM"};
    for (int i = 0; i < 5; i++) if (strcmp(e->name, ORDER[i]) == 0) return (float)(2 + i);
    return 1;
}
/* ---- is it the car this list belongs to? (hana_all.h) ---- */

enum { FACE_NO, FACE_OPEN, FACE_ODD, FACE_SAME, FACE_OTHER };         /* not asked yet / answered differently once: again / as it was / differently twice */
static bool open_face(const hana_all_t *a, const hana_num_t *m) { return (m->face == FACE_OPEN || m->face == FACE_ODD) && trusted(a, m); }
static uint32_t sign_of(const hana_num_t *m, const uint8_t *d, int n) {
    if (!m->map || n != 4) return n ? (uint32_t)n : 1;
    uint32_t v = (uint32_t)d[0] << 24 | (uint32_t)d[1] << 16 | (uint32_t)d[2] << 8 | d[3];
    return v ? v : 1;
}
bool hana_all_ours(hana_all_t *a, const char *ecu, const char *req, const uint8_t *d, int n) {
    const hana_num_t *m = n < 0 ? NULL : hana_all_find(a, ecu, req);
    return m && m->state == HANA_NUM_LIVE && (!m->sign || m->sign == HANA_VARIES || m->sign == sign_of(m, d, n));
}
/* How much does it say about the car? Lists of numbers that really answer say most, then long answers. But first of all: this question may well go to the wrong car, on the road. So an address that is harmless in every
 * make is better than one that nobody knows in other makes, and that better than one where another make has its brakes */
static int says(const hana_all_t *a, const hana_num_t *m, bool every) {
    if (m->state != HANA_NUM_LIVE || m->ecu->rule != HANA_ECU_FREE || m->sign == HANA_VARIES || is01(m->req) || (every && !m->ecu->every) || (a->strange && !m->sign)) return 0;
    int k = m->map && m->sign > 1;
    if (m->map) for (int i = 0; i < a->count; i++) k += a->num[i].ecu == m->ecu && a->num[i].state == HANA_NUM_LIVE && !a->num[i].map && strlen(a->num[i].req) == strlen(m->req) && value_of(a->num[i].req) - value_of(m->req) - 1 < 31;
    else k = m->sign > 1 ? (int)(m->sign < 400 ? m->sign : 400) : 0;
    return !k ? 0 : k + (m->map ? 500 : 0) + (a->strange && m->ecu->shared ? 0 : 1000) + (m->ecu->every ? 2000 : 0) + (m->sign ? 4000 : 0);
}
/* which questions will tell */
static void choose_faces(hana_all_t *a) {
    a->same = !a->live;                                                /* nothing to be careful with */
    a->own = false;
    bool every = false;                                                /* only addresses that are harmless in every make: they can be asked on the road, too. The others wait until nothing has stirred for a moment (hana_collect.c) */
    const hana_ecu_t *had[2] = {NULL, NULL};
    for (int i = 0; i < a->count; i++) {
        hana_num_t *m = &a->num[i];
        m->face = !a->same && m->state == HANA_NUM_LIVE && m->map && hana_raw_standard(m->ecu, m->req) ? FACE_OPEN : FACE_NO;      /* the lists of the standard: every car may be asked for them */
        every = every || says(a, m, true);
        a->own = a->own || (m->state == HANA_NUM_LIVE && m->ecu->rule == HANA_ECU_FREE && !hana_raw_standard(m->ecu, m->req));
    }
    for (int k = 0, least = 0; k < 3 && !a->same; k++) {               /* and one question to each of three computers. Two engines can have the same lists of the standard, but hardly the same numbers of their makers */
        hana_num_t *best = NULL;
        int most = least;
        for (int i = 0; i < a->count; i++) {
            const hana_ecu_t *e = a->num[i].ecu;
            int s = says(a, &a->num[i], every);
            if (s > most && e != had[0] && e != had[1] && trusted(a, &a->num[i])) { most = s; best = &a->num[i]; }
        }
        if (!best) break;
        best->face = FACE_OPEN;
        if (k < 2) had[k] = best->ecu;
        least = most / 1000 * 1000;                                    /* no second-rate one beside a good one */
    }
    for (int i = 0; i < a->count; i++) if (a->num[i].face) a->num[i].due_ms = 0, a->num[i].misses = 0;
}
void hana_all_meet(hana_all_t *a) {
    slept(a);
    a->meets++;
    a->other = a->strict = false;
    choose_faces(a);
}
bool hana_all_unsure(const hana_all_t *a) {
    bool yes = false;
    for (int i = 0; i < a->count && !a->same; i++) yes = yes || (open_face(a, &a->num[i]) && !a->num[i].misses && (a->num[i].sign || !a->strange));
    return yes;
}
/* One computer of a proven car (hana_pack_t) that has been replaced or has got a new program must not stop its driver's recording: there the majority counts. In any other car all have to agree, and the lists of the standard alone
 * prove nothing as long as there is something of the maker's own to ask for: two cars can have the same ones. If its computer is left alone just now, it is asked when it is back */
static void decide(hana_all_t *a) {
    int open = 0, yes = 0, no = 0, own = 0;
    for (int i = 0; i < a->count; i++) {
        const hana_num_t *m = &a->num[i];
        yes += m->face == FACE_SAME;
        own += m->face == FACE_SAME && !hana_raw_standard(m->ecu, m->req);
        no += m->face == FACE_OTHER;
        open += open_face(a, m) && (m->misses < 3 || a->strict);       /* one that doesn't answer isn't waited for */
    }
    if (a->strange ? no > 0 : !open && no > yes) a->other = true;
    else if (!open && (a->strict || (a->strange && a->own) ? own : yes)) a->same = true;
    else if (!open && a->strict && !a->own) a->other = true;
    else if (!open && a->own && !own) {
        for (int i = 0; i < a->count; i++) if (a->num[i].face && !hana_raw_standard(a->num[i].ecu, a->num[i].req)) return;      /* it has been asked, and hasn't answered yet */
        bool ready = false, every = false;
        for (int i = 0; i < a->count; i++) every = every || says(a, &a->num[i], true);
        for (int i = 0; i < a->count; i++) ready = ready || (says(a, &a->num[i], every) && trusted(a, &a->num[i]));
        if (ready) choose_faces(a);
    }
    for (int i = 0; i < a->count && a->same && no; i++) if (a->num[i].face == FACE_OTHER) a->num[i].sign = HANA_VARIES, a->dirty = true;      /* no witness any more */
}
/* one of these questions has been answered. now 0: refused */
static void show_face(hana_all_t *a, hana_num_t *m, uint32_t now) {
    if (!open_face(a, m)) return;
    if (!m->sign) {                                                    /* the list of a Leaf, kept by a version that didn't know this yet: taken as it is, its battery has answered like a Leaf's */
        if (a->strange || !now) return;
        m->sign = now;
        a->dirty = true;
    }
    m->face = m->sign == now ? FACE_SAME : m->face == FACE_OPEN ? FACE_ODD : FACE_OTHER;
}

/* ---- what is never asked again (hana_all.h) ---- */

static int never_at(const hana_all_t *a, const char *ecu, const char *req) {
    for (int i = 0; i < HANA_NEVERS; i++) if (a->never[i].why && strcmp(a->never[i].req, req) == 0 && strcmp(a->never[i].tx, ecu) == 0) return i;
    return -1;
}
bool hana_all_banned(const hana_all_t *a, const char *ecu, const char *req) { int i = never_at(a, ecu, req); return i >= 0 && a->never[i].why != '?'; }
int hana_all_never(hana_all_t *a, const char *ecu, const char *req, char why) {
    int at = never_at(a, ecu, req);
    for (int i = 0; i < HANA_NEVERS && at < 0; i++) if (!a->never[i].why) at = i;
    for (int i = 0; i < HANA_NEVERS && at < 0; i++) if (a->never[i].why == '?') a->never[i].why = 0, at = i;
    if (at >= 0) {                                                     /* no room for more: then at least not again with this list */
        if (why == '?' && a->never[at].why) why = a->never[at].why == '?' ? '!' : a->never[at].why;      /* the second time is no accident */
        snprintf(a->never[at].tx, sizeof(a->never[at].tx), "%s", ecu);
        snprintf(a->never[at].req, sizeof(a->never[at].req), "%s", req);
        a->never[at].why = why;
        a->never_new = true;
    }
    hana_num_t *m = why == '?' ? NULL : hana_all_find(a, ecu, req);
    if (m) {
        a->live -= m->state == HANA_NUM_LIVE;
        m->never = true;
        m->n = 0;
        none(a, m);
        m->early = false;
    }
    return at;
}
/* What the recorder itself reads all the time, and the questions of the standard, are never to blame: they have been asked for hundreds of hours. Without them there would be no recording. Trouble codes (1902FF, 03, 07) are
 * another matter */
static bool usual(const char *ecu, const char *req) { const hana_ecu_t *e = hana_ecu(ecu); return e && strcmp(req, "1902FF") != 0 && strlen(req) > 2 && hana_raw_usual(e, req); }
void hana_all_heard(hana_all_t *a, const char *ecu, const char *req, hana_said_t said) {
    const hana_ecu_t *e = hana_ecu(ecu);
    if (said != HANA_SAID_SILENT) woken(a);
    if (!e) return;
    size_t n;
    const hana_num_t *m = hana_all_find(a, ecu, req);
    bool fresh = !usual(ecu, req) && (!m || m->state == HANA_NUM_NEW);
    __typeof__(&a->story[0]) s = &a->story[e - hana_ecus(&n)];
    s->there = s->there || said != HANA_SAID_SILENT;
    if (said == HANA_SAID_ANSWER || said == HANA_SAID_NO) {
        int i = s->last[0] ? never_at(a, ecu, s->last) : -1;           /* the question before this one was a suspect, and the computer has gone on answering after it: it was an accident */
        if (i >= 0 && a->never[i].why == '?') a->never[i].why = 0, a->never_new = true;
        snprintf(s->last, sizeof(s->last), "%s", req); s->last_new = fresh; s->bad[0] = 0; return;
    }
    if (s->bad[0]) return;                                             /* it was odd already */
    snprintf(s->bad, sizeof(s->bad), "%s", req);
    memcpy(s->before, s->last, sizeof(s->before));
    s->bad_new = fresh;
    s->before_new = s->last_new;
}
bool hana_all_there(const hana_all_t *a, const char *ecu) {
    size_t n;
    const hana_ecu_t *e = hana_ecu(ecu);
    bool yes = e && a->story[e - hana_ecus(&n)].there;
    for (int i = 0; e && i < a->count && !yes; i++) yes = a->num[i].ecu == e && a->num[i].state == HANA_NUM_LIVE;
    return yes;
}
void hana_all_asleep(hana_all_t *a) {                                  /* whoever sees warning lights come on switches the car off */
    size_t n;
    const hana_ecu_t *E = hana_ecus(&n);
    for (size_t i = 0; i < n; i++) if (a->story[i].bad[0] && a->story[i].bad_new && hana_all_there(a, E[i].tx)) hana_all_never(a, E[i].tx, a->story[i].bad, '?');
    memset(a->story, 0, sizeof(a->story));
}
int hana_all_blame(hana_all_t *a, const char *ecu) {
    const hana_ecu_t *e = hana_ecu(ecu);
    size_t n;
    __typeof__(&a->story[0]) s = e ? &a->story[e - hana_ecus(&n)] : NULL;
    if (!s || !s->bad[0]) return -1;
    int at = -1, k;
    /* a question asked for the first time ever is the one. Two that had been all right are only suspects, until it happens again after one of them. So are 03 and 07: every engine is made for them, nobody notes whether this one
     * has answered them before, and what is never asked again at that address isn't asked in any other car either */
    if (!usual(ecu, s->bad)) { k = hana_all_never(a, ecu, s->bad, s->bad_new && strlen(s->bad) > 2 ? '!' : '?'); if (k >= 0 && a->never[k].why != '?') at = k; }
    if (s->before[0] && strcmp(s->before, s->bad) != 0 && !usual(ecu, s->before)) { k = hana_all_never(a, ecu, s->before, s->before_new && !s->bad_new ? '!' : '?'); if (at < 0 && k >= 0 && a->never[k].why != '?') at = k; }
    memset(s, 0, sizeof(*s));
    return at;
}

typedef struct { hana_num_t *best, *near; float most, here; } pick_t;  /* いちばん待たせているもの / 宛先を替えずに済むもののうちで */
static void offer(pick_t *p, hana_num_t *m, float l, bool near) {
    if (l > p->most) { p->most = l; p->best = m; }
    if (near && l > p->here) { p->here = l; p->near = m; }
}
/* 読むものは 3 つの列に分け、順番に回す。1 つの列がいくら混んでも、ほかの列は止まらない:
 *   頼まれたもの（画面が使っている、Muse が読みたい）: 2 回に 1 回
 *   急ぐもの（まだ 1 度も読んでいない番号。何かの前と後を比べるための、全部の読み直し）: 残りの 4 回に 3 回
 *   ふだんの見回り: その残り */
hana_num_t *hana_all_due(hana_all_t *a, int64_t now, bool parked, int *wait) {
    pick_t old = {.most = -1, .here = -1}, asked = old, fresh = old, full = old;
    int64_t next = -1;
    a->parked = parked;
    if (!a->same) {
        *wait = 0;
        for (int i = 0; i < a->count; i++) if (open_face(a, &a->num[i]) && a->num[i].due_ms <= now && may(a, &a->num[i], parked, now)) return &a->num[i];
        decide(a);
        /* Nobody can tell, because the computer that would know doesn't answer. The car stands, and the driver has said so: then this car is learnt anew. Otherwise what it answers now would be mixed with the list of
         * another one. That list isn't lost (hana_collect.c) */
        if (a->strange && parked && !a->same) a->other = true;
        if (a->other) return NULL;
    }
    for (int i = 0; i < a->count; i++) {
        hana_num_t *m = &a->num[i];
        if (!may(a, m, parked, now)) continue;
        bool redo = again(a, m) && m->due_ms <= now;
        float l = redo ? first(m->ecu) : late(m, now);
        if (l < 0) {
            int64_t t = m->due_ms > now ? m->due_ms : m->read_ms + pace(m, now);
            if (next < 0 || t < next) next = t;
            continue;
        }
        bool near = m->ecu == a->last;
        if (m->want_until > now) offer(&asked, m, m->read_ms ? late(m, now) : 1000, near);     /* 読み直しの途中でも、頼まれた間隔で */
        if (redo) offer(&full, m, l, near);
        else if (!m->read_ms) offer(&fresh, m, l, near);
        else if (m->want_until <= now) offer(&old, m, l, near);
    }
    const pick_t *rush = full.best ? &full : &fresh, *p = &asked;
    bool a_turn = full.best ? a->turn & 3 : a->turn & 1, r_turn = (a->turn >> 1 & 3) != 3;      /* 全部の読み直しの間は、頼まれたものは 4 回に 1 回 */
    if (!asked.best || (a_turn && (rush->best || old.best))) p = rush->best && (r_turn || !old.best) ? rush : old.best ? &old : &asked;
    *wait = p->best ? 0 : next < 0 ? -1 : (int)(next > now ? next - now : 1);
    /* 宛先の切り替えにも 1 往復かかるので、いまの宛先の分をなるべく続ける。ほかがひどく待っていれば、切り替える */
    return p != &full && p->near && p->most < 400 && p->here > p->most * 0.25f - 0.5f ? p->near : p->best;
}
int hana_all_new(const hana_all_t *a, bool parked_only) {
    int k = 0;
    for (int i = 0; i < a->count; i++) {
        const hana_num_t *m = &a->num[i];
        k += m->state == HANA_NUM_NEW && !m->wait && (hana_ecu_free(m->ecu) || unknown(m->ecu)) && trusted(a, m) && !(parked_only && hana_raw_standard(m->ecu, m->req));
    }
    return k;
}

static bool on_page(const hana_num_t *m, const hana_ecu_t *e, unsigned base) { unsigned v = value_of(m->req); return m->ecu == e && v > base && v <= base + 32; }
/* a list of service 01 that isn't there: nothing behind it either, since every list tells whether there is a next one */
static void no_page(hana_all_t *a, const hana_ecu_t *e, unsigned base) { for (int i = 0; i < a->count; i++) if (a->num[i].ecu == e && a->num[i].wait && is01(a->num[i].req) && value_of(a->num[i].req) > base) none(a, &a->num[i]); }
static void learn_map(hana_all_t *a, const hana_num_t *m) {           /* 対応表: いちばん上のビットが次の番号。最後のビットは、次の表がある印 */
    if (m->n != 4) return;
    const hana_ecu_t *e = m->ecu;                                     /* hana_all_add() moves nothing, but m may be anywhere in the table */
    unsigned base = value_of(m->req);
    bool standard = is01(m->req), six = strlen(m->req) == 6;
    uint32_t bits = (uint32_t)m->d[0] << 24 | (uint32_t)m->d[1] << 16 | (uint32_t)m->d[2] << 8 | m->d[3];
    for (int i = 0; i < 32; i++) {
        char req[8];
        snprintf(req, sizeof(req), six ? "%06X" : "%04X", (base + 1 + (unsigned)i) & 0xffffff);
        bool listed = bits >> (31 - i) & 1;
        hana_num_t *x = listed ? hana_all_add(a, e, req) : standard ? hana_all_find(a, e->tx, req) : NULL;
        if (!x) continue;
        if (listed) x->wait = false; else if (standard && x->wait) { none(a, x); if (x->map) no_page(a, e, value_of(req)); }
    }
}
/* a list that isn't one: a value of the car at a place where other cars keep a list. The first numbers it "names" are refused; the others are not asked at all */
static void doubt_page(hana_all_t *a, const hana_num_t *m) {
    unsigned base = (value_of(m->req) - 1) / 32 * 32;
    int refused = 0, live = 0;
    for (int i = 0; i < a->count; i++) if (a->num[i].found && on_page(&a->num[i], m->ecu, base)) { refused += a->num[i].state == HANA_NUM_NONE; live += a->num[i].state == HANA_NUM_LIVE; }
    if (refused < 3 || live) return;
    for (int i = 0; i < a->count; i++) if (a->num[i].found && !a->num[i].map && a->num[i].state == HANA_NUM_NEW && on_page(&a->num[i], m->ecu, base)) none(a, &a->num[i]);
}
/* is every named value of this answer marked "nothing"? */
static bool says_nothing(const hana_num_t *m, const uint8_t *d, int n) {
    int have = 0;
    for (int i = 0; i < HANA_SIGNAL_COUNT; i++) {
        const hana_sig_t *s = &HANA_SIGNALS[i];
        double x;
        if (strcmp(s->req, m->req) != 0 || strcmp(s->ecu, m->ecu->tx) != 0) continue;
        if (hana_sig_decode(s, d, n, &x, 1) && !isnan(x)) return false;
        have++;
    }
    return have > 0;
}
bool hana_all_got(hana_all_t *a, hana_num_t *m, hana_got_t how, const uint8_t *d, int n, int64_t now) {
    a->last = m->ecu;
    a->reads++;
    a->turn++;
    m->due_ms = 0;
    if (how == HANA_GOT || how == HANA_REFUSED) woken(a);
    /* In a strange car one silence is enough to know that it has no such number. But not if its computer has fallen silent altogether (the driver has just started the engine), nor for what stands on the car's own official
     * list: that is asked twice more. Otherwise a second without power, on the first day, would cost a whole page of values for ever */
    const bool dumb = how == HANA_SILENT && a->strange && m->state == HANA_NUM_NEW && trusted(a, m) && !(is01(m->req) && a->awake && m->misses < 2);
    if (how == HANA_REFUSED || dumb) {
        if (how == HANA_REFUSED && m->map) show_face(a, m, 0);
        if (m->state == HANA_NUM_NEW) {
            none(a, m);
            if (standard_page(m->req)) no_page(a, m->ecu, value_of(m->req));
            else if (a->strange && m->found) doubt_page(a, m);
        }
        else if (++m->misses >= 5) m->due_ms = now + 300000;          /* 前は答えたのに断る: 今の車の様子では無い値。ときどき聞き直す */
        else m->due_ms = m->face == FACE_ODD ? 0 : now + 10000;
        return false;
    }
    if (how == HANA_BUSY || how == HANA_NOTHING || how == HANA_SILENT) {
        m->due_ms = now + (how == HANA_BUSY ? 30000 : AGAIN_MS << (m->misses < 6 ? m->misses : 6));
        if (m->misses < 200) m->misses++;
        if (how != HANA_BUSY && m->state == HANA_NUM_NEW && m->misses >= 4) none(a, m);
        return false;
    }
    int suspect = m->state != HANA_NUM_LIVE ? never_at(a, m->ecu->tx, m->req) : -1;
    if (suspect >= 0) a->never[suspect].why = 0, a->never_new = true;    /* it does no harm after all */
    if (m->state != HANA_NUM_LIVE) { m->state = HANA_NUM_LIVE; a->live++; a->dirty = true; if (a->parked && !hana_raw_standard(m->ecu, m->req)) a->hold = false; }
    const uint32_t sign = sign_of(m, d, n);
    if (!a->same) show_face(a, m, sign);
    m->met = a->meets;
    if (a->same && m->sign != sign && m->sign != HANA_VARIES) {
        bool doubt = a->strange && m->map && m->sign;                  /* a computer's list of numbers has changed. Has the gadget gone into another car, and nobody has noticed? What the others say decides */
        m->sign = m->sign ? HANA_VARIES : sign;
        a->dirty = true;
        if (doubt) { choose_faces(a); return false; }
    }
    if (door(m->ecu->tx, m->req)) a->speed = door(m->ecu->tx, m->req);
    m->misses = 0;
    m->read_ms = now;
    if (m->keep && says_nothing(m, d, n)) {                           /* リーフのメーターは、ときどき航続可能距離だけ「無い」と答える。前の値を残す */
        bool zero = true;
        for (int i = 0; i < n; i++) zero = zero && !d[i];
        if (m->n || !zero) return false;
    }
    if (m == a->eta && n >= a->eta_at + 3 && d[a->eta_at] >= 1 && d[a->eta_at] <= 16) a->minutes[d[a->eta_at] - 1] = (uint16_t)(d[a->eta_at + 1] << 8 | d[a->eta_at + 2]);
    bool first = !m->changed_ms || !m->n, moved = first || m->n != n || memcmp(m->d, d, (size_t)n) != 0;
    if (!moved) {
        int32_t longest = !a->strange || a->live * 150 > LONGEST_MS ? LONGEST_MS : a->live * 150 < 10000 ? 10000 : a->live * 150;       /* another car: as often as there is time for, or a short turn of the lever into R is never seen */
        if (!m->still) m->every_ms = m->every_ms * 7 / 5 < longest ? m->every_ms * 7 / 5 : longest;
        return false;
    }
    if (m->cap < n) {
        uint8_t *p = HANA_ALL_ALLOC(m->d, (size_t)n);
        if (!p) return false;
        m->d = p;
        m->cap = (uint16_t)n;
    }
    memcpy(m->d, d, (size_t)n);
    m->n = (uint16_t)n;
    m->changed_ms = now;
    if (first) { if (m->map) learn_map(a, m); return true; }
    m->changes++;
    a->moved++;
    if (!m->still) m->every_ms = m->every_ms / 2 > m->least_ms ? m->every_ms / 2 : m->least_ms;
    return true;
}
void hana_all_want(hana_num_t *m, int every_ms, int64_t now) {
    if (m->want_until > now && m->want_ms < every_ms) return;            /* ほかの誰かが、もっと細かく欲しがっている */
    m->want_ms = every_ms < 200 ? 200 : every_ms;
    m->want_until = now + (every_ms > 10000 ? every_ms * 3 : 30000);
}
void hana_all_again(hana_all_t *a, int64_t now) { a->full_ms = now; }
int hana_all_left(const hana_all_t *a) {
    int k = 0;
    for (int i = 0; i < a->count; i++) k += again(a, &a->num[i]);
    return k;
}
void hana_all_forget(hana_all_t *a) {
    for (int i = 0; i < a->count; i++) {
        hana_num_t *m = &a->num[i];
        m->state = m->never ? HANA_NUM_NONE : HANA_NUM_NEW;
        m->early = false;
        m->misses = 0;
        m->n = 0;
        m->read_ms = m->changed_ms = m->due_ms = m->want_until = 0;
        m->changes = 0;
        m->sign = 0;
        m->face = FACE_NO;
        m->wait = (is01(m->req) && value_of(m->req) != 0x0100) || (m->found && !m->map && !m->never);      /* what only a list of the other car has named waits for a list of this one */
    }
    memset(a->doubt, 0, sizeof(a->doubt));
    memset(a->story, 0, sizeof(a->story));
    a->live = 0;
    a->same = true;
    a->other = false;
    a->speed = 0;
    memset(a->minutes, 0xff, sizeof(a->minutes));
    a->dirty = true;
}
void hana_all_retry(hana_all_t *a) {
    for (int i = 0; i < HANA_ECUS; i++) if (a->doubt[i].state == HANA_ABSENT) memset(&a->doubt[i], 0, sizeof(a->doubt[i]));      /* perhaps it was only asleep, in the accessory position */
    for (int i = 0; i < a->count; i++) if (a->num[i].state == HANA_NUM_NONE && !a->num[i].never && !is01(a->num[i].req)) { a->num[i].state = HANA_NUM_NEW; a->num[i].early = false; a->num[i].misses = 0; a->num[i].due_ms = 0; a->dirty = true; }
}
int hana_all_save(const hana_all_t *a, char *out, size_t cap) {
    size_t n = 0;
    for (int i = 0; i < a->count && n + HANA_SAVED < cap; i++) {
        const hana_num_t *m = &a->num[i];
        if (m->state == HANA_NUM_NEW || m->early) continue;
        n += (size_t)snprintf(out + n, cap - n, "%s:%s=%d", m->ecu->tx, m->req, m->state == HANA_NUM_LIVE);
        n += (size_t)snprintf(out + n, cap - n, m->state == HANA_NUM_LIVE && m->sign ? " %X\n" : "\n", (unsigned)m->sign);
    }
    if (a->speed && !hana_ecu(DOOR[a->speed]) && n + HANA_SAVED < cap) n += (size_t)snprintf(out + n, cap - n, "%s:010D=1\n", DOOR[a->speed]);
    if (cap) out[n < cap ? n : cap - 1] = 0;
    return (int)n;
}
void hana_all_load(hana_all_t *a, const char *t) {
    while (t && *t) {
        char ecu[9], req[8];
        int k, end = 0;
        if (sscanf(t, "%8[0-9A-F]:%7[0-9A-F]=%d%n", ecu, req, &k, &end) == 3) {
            if (k && door(ecu, req)) a->speed = door(ecu, req);
            hana_num_t *m = hana_all_add(a, hana_ecu(ecu), req);
            if (m && !m->never && (m->state == HANA_NUM_NEW || (k && m->state == HANA_NUM_NONE))) {      /* 「無い」と覚えた番号も、答えると教われば直す */
                m->state = k ? HANA_NUM_LIVE : HANA_NUM_NONE;
                m->sign = t[end] == ' ' ? (uint32_t)strtoul(t + end, NULL, 16) : 0;
                m->misses = 0;
                m->wait = false;
                if (k) a->live++;
            }
        }
        t = strchr(t, '\n');
        if (t) t++;
    }
    a->dirty = false;
}

/* ---- 名前のついた値 ---- */

const hana_sig_t *hana_sig(const char *name) {                       /* 名前の順に並べてある */
    int lo = 0, hi = HANA_SIGNAL_COUNT - 1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2, c = strcmp(name, HANA_SIGNALS[mid].name);
        if (!c) return &HANA_SIGNALS[mid];
        if (c < 0) hi = mid - 1; else lo = mid + 1;
    }
    return NULL;
}
int hana_all_value(const hana_all_t *a, const hana_sig_t *s, const hana_num_t *m, double *out, int cap) {
    if (s->kind != HANA_SIG_TURNS) return hana_sig_decode(s, m->d, m->n, out, cap);
    int k = s->count < cap ? s->count : cap, have = 0;
    for (int i = 0; i < k; i++) { out[i] = i < 16 && a->minutes[i] != 0xffff ? a->minutes[i] : NAN; have += !isnan(out[i]); }
    return have ? k : 0;
}
/* therm: a battery sensor of the Leaf. Two bytes of resistance, then the car's own whole degrees, cut off, not rounded. The table gives the tenths and agrees with the car's degrees over all of the
 * 553 km of 26 December 2026 (4 to 47 degrees); the car has the last word, also where the table ends. The straight line used up to 0.5.0 was 1.4 degrees low at 40 and 3.2 at 47 */
static double therm(int r, int whole) {
    static const int AT[] = {670, 620, 569, 517, 467, 419, 374, 332, 294, 260};           /* at 5, 10 ... 50 degrees */
    int i = 0;
    while (i < 8 && r < AT[i + 1]) i++;
    int over = 500 * (AT[i] - r), step = AT[i] - AT[i + 1], t = 500 + 500 * i + (over >= 0 ? over / step : -((step - 1 - over) / step));
    return (t < whole * 100 ? whole * 100 : t > whole * 100 + 90 ? whole * 100 + 90 : t) / 100.0;
}
int hana_sig_decode(const hana_sig_t *s, const uint8_t *d, int n, double *out, int cap) {
    int k = s->count < cap ? s->count : cap, have = 0;
    if (s->kind == HANA_SIG_TURNS) return 0;
    for (int i = 0; i < k; i++) {
        int at = s->at + i * s->step;
        out[i] = NAN;
        if (s->kind == HANA_SIG_BIT || s->kind == HANA_SIG_NOT) {
            if (at < n) { out[i] = (d[at] >> s->len & 1) ^ (s->kind == HANA_SIG_NOT); have++; }
            continue;
        }
        if (at + s->len > n) continue;
        uint32_t v = 0;
        for (int j = 0; j < s->len; j++) v = v << 8 | d[s->little ? at + s->len - 1 - j : at + j];
        if (s->kind == HANA_SIG_LOW7) v &= 127;
        bool nothing = false;
        for (int j = 0; j < s->nones; j++) nothing = nothing || v == s->none[j];
        if (nothing) continue;
        if (s->kind == HANA_SIG_THERM) { if (at + 2 < n) { out[i] = therm((int)v, (int8_t)d[at + 2]); have++; } continue; }
        double x = v;
        if (s->kind == HANA_SIG_S && s->len < 5 && v >> (s->len * 8 - 1) & 1) x -= s->len == 4 ? 4294967296.0 : (double)(1u << s->len * 8);
        bool turned = !isnan(s->pivot);
        if (turned) x -= s->pivot;
        x = s->div != 0 ? x / s->div : x * s->mul;
        out[i] = turned ? x : x + s->add;
        have++;
    }
    return k == 1 || have ? k : 0;
}
/* つづりの違い（何文字直せば同じになるか）。大文字と小文字は見ない */
static int apart(const char *a, const char *b) {
    int row[26], n = (int)strlen(b);
    if (n > 25) n = 25;
    for (int j = 0; j <= n; j++) row[j] = j;
    for (int i = 1; *a; a++, i++) {
        int corner = row[0];
        row[0] = i;
        for (int j = 1; j <= n; j++) {
            int up = row[j], best = corner + (tolower((unsigned char)*a) != tolower((unsigned char)b[j - 1]));
            if (up + 1 < best) best = up + 1;
            if (row[j - 1] + 1 < best) best = row[j - 1] + 1;
            corner = up;
            row[j] = best;
        }
    }
    return row[n];
}
static bool within(const char *a, const char *b) {                   /* a が b の中にあるか */
    for (; *b; b++) { int k = 0; while (a[k] && tolower((unsigned char)a[k]) == tolower((unsigned char)b[k])) k++; if (!a[k]) return true; }
    return false;
}
static int like(const char *name, char *out, size_t cap) {
    size_t n = 0;
    if (cap) out[0] = 0;
    char cut[25];
    snprintf(cut, sizeof(cut), "%s", name);
    int len = (int)strlen(cut), shown = 0;
    for (int far = 0; far <= (len / 2 + 1 > 3 ? len / 2 + 1 : 3) && shown < 6; far++) {
        for (int i = 0; i < HANA_SIGNAL_COUNT && shown < 6 && n + 28 < cap; i++) {
            const char *s = HANA_SIGNALS[i].name;
            int d = apart(cut, s);
            if (len >= 4 && d > 2 && (within(cut, s) || within(s, cut))) d = 2;      /* "temp" → "motorTemp" など */
            if (len >= 4 && d > 3 && within(cut, HANA_SIGNALS[i].about)) d = 3;       /* 説明の中の言葉: "temperature" */
            if (d != far) continue;
            n += (size_t)snprintf(out + n, cap - n, "%s%s", n ? ", " : "", s);
            shown++;
        }
    }
    return (int)n;
}
const char *hana_sig_unknown(const char *name) {
    static char no[260];
    char near[180];
    int k = (int)strnlen(name, 24);
    while (k > 0 && (name[k] & 0xC0) == 0x80) k--;                       /* 字の途中で切らない */
    int n = snprintf(no, sizeof(no), "car.get('%.*s'): no such value. ", k, name);
    if (like(name, near, sizeof(near))) snprintf(no + n, sizeof(no) - (size_t)n, "Similar: %s", near);
    else snprintf(no + n, sizeof(no) - (size_t)n, "All names are in workspace/hana-log/CAR.md");
    return no;
}
