/* SPDX-License-Identifier: MIT
 * Reads a car file. It may come from a stranger: every field of every line is checked, and the whole file is refused at the first thing that can't be right.
 * hanadata.py (car check) and the community site check the same things; test/test_carfile.py runs the same files through all of them. */
#include "hana_pack.h"

#include <ctype.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef ESP_PLATFORM                     /* the tables live in the external RAM */
#include "esp_heap_caps.h"
static void *room(size_t n) { return heap_caps_calloc(1, n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT); }
#else
static void *room(size_t n) { return calloc(1, n); }
#endif

#include "hana_cars.inc"                /* CAR_LEAF, CAR_STANDARD, CAR_STANDARD_29, GADGET (the gadget's own values, part of every car). tools/cars.py makes it from cars/ */

enum { KNOWNS = 640, SIGS = 700, CODES = 48, FIELDS_MAX = 17 };
static const char *const ROLE[ROLES] = {"soc", "hx", "ahr", "amps", "volts", "gear", "speed", "temp1", "temp2", "temp3", "temp4", "cells", "v12", "a12", "odo", "range", "dash", "soh", "quickCharges", "normalCharges", "plug", "chargeKind",
                                        "chargeKw", "aux", "ac", "heater", "outside", "torque", "rpm", "on", "brake", "wheelLeft", "wheelRight", "coolant", "oil", "fuel"};
static const char *const KIND[] = {"electric", "plugin", "hybrid", "petrol", "diesel", "other"};

/* ---- small checks ---- */

/* one letter of UTF-8: how many bytes. 0: broken */
static int letter(const unsigned char *s) {
    int k = s[0] < 0x80 ? 1 : s[0] >= 0xC2 && s[0] < 0xE0 ? 2 : (s[0] & 0xF0) == 0xE0 ? 3 : s[0] >= 0xF0 && s[0] < 0xF5 ? 4 : 0;
    for (int i = 1; i < k; i++) if ((s[i] & 0xC0) != 0x80) return 0;
    return k == 3 && ((s[0] == 0xE0 && s[1] < 0xA0) || (s[0] == 0xED && s[1] > 0x9F)) ? 0 : k;
}
static HANA_FAR char s_why[200];
static const char *no(int line, const char *fmt, ...) {
    int n = line ? snprintf(s_why, sizeof(s_why), "line %d: ", line) : 0;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(s_why + n, sizeof(s_why) - (size_t)n, fmt, ap);
    va_end(ap);
    char *to = s_why;                                   /* a word may have been cut in the middle of a letter: that would spoil the JSON it goes into */
    for (const char *p = s_why; *p;) { int k = letter((const unsigned char *)p); for (int i = 0; i < k; i++) *to++ = p[i]; p += k ? k : 1; }
    *to = 0;
    return s_why;
}
static bool capital(char c) { return (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'); }
/* a whole number from lo to hi, digits only */
static bool whole(const char *s, long lo, long hi, long *v) {
    size_t n = strspn(s, "0123456789");
    if (!n || n > 9 || s[n]) return false;
    *v = strtol(s, NULL, 10);
    return *v >= lo && *v <= hi;
}
/* 12, -0.5, .25, 1e-3: nothing else that strtod() would take (hex, nan, inf) */
static bool number(const char *s, double *v) {
    const char *p = s + (*s == '-' || *s == '+');
    size_t a = strspn(p, "0123456789"), b = 0;
    p += a;
    if (*p == '.') { p++; b = strspn(p, "0123456789"); p += b; }
    if (!a && !b) return false;
    if (*p == 'e' || *p == 'E') { p++; p += *p == '-' || *p == '+'; size_t e = strspn(p, "0123456789"); if (!e) return false; p += e; }
    *v = strtod(s, NULL);
    return !*p && isfinite(*v);
}
/* cuts after so many letters */
static void cut(char *s, int most) { while (*s && most--) s += letter((unsigned char *)s) > 0 ? letter((unsigned char *)s) : 1; *s = 0; }
/* the blanks people type: also the wide one of Japanese keyboards */
static char *trim(char *s) {
    for (;;) { if (*s == ' ') s++; else if (!memcmp(s, "\xC2\xA0", 2)) s += 2; else if (!strncmp(s, "\xE3\x80\x80", 3) || !strncmp(s, "\xEF\xBB\xBF", 3)) s += 3; else break; }
    for (size_t n = strlen(s); n;) {
        if (s[n - 1] == ' ') s[--n] = 0;
        else if (n > 1 && !memcmp(s + n - 2, "\xC2\xA0", 2)) s[n -= 2] = 0;
        else if (n > 2 && (!memcmp(s + n - 3, "\xE3\x80\x80", 3) || !memcmp(s + n - 3, "\xEF\xBB\xBF", 3))) s[n -= 3] = 0;
        else break;
    }
    return s;
}
static bool word_at(const char *s, const char *w) { while (*w) if (tolower((unsigned char)*s++) != *w++) return false; return true; }
/* a file is meant for a gadget and for an assistant: nothing in it may lead somewhere */
static bool leads_away(const char *s) {
    for (; *s; s++) if (word_at(s, "http:") || word_at(s, "https:") || word_at(s, "www.") || word_at(s, "javascript:") || (s[0] == '&' && s[1] == '#') || (s[0] == '<' && (isalnum((unsigned char)s[1]) || s[1] == '_'))) return true;
    return false;
}
/* 17 capitals and digits without I, O, Q, with a letter among them (0.39215686274509803 is a factor), or the Japanese form: ZE1-123456 */
static bool chassis_number(const char *s) {
    for (const char *p = s; *p; p++) {
        if (p > s && capital(p[-1])) continue;
        int k = 0, d = 0;
        bool letters = false;
        while (capital(p[k]) && p[k] != 'I' && p[k] != 'O' && p[k] != 'Q') letters |= p[k++] >= 'A';
        if (k == 17 && letters && !capital(p[17])) return true;
        for (k = 0; capital(p[k]); k++) {}
        if (k < 2 || k > 6 || p[k] != '-') continue;
        while (isdigit((unsigned char)p[k + 1 + d])) d++;
        if (d == 6 || d == 7) return true;
    }
    return false;
}

/* ---- the lines ---- */

typedef struct {
    hana_pack_t *p;
    int line, ecu_line[HANA_ECUS];
    int ecus, nums, sigs, codes;                        /* there is room for so many */
    bool own;                                           /* reading the gadget's own values */
    uint8_t asked[HANA_ECUS];                           /* the rule as the file has it */
} read_t;

static const hana_ecu_t *ecu_of(const hana_pack_t *p, const char *tx) { for (int i = 0; i < p->ecus; i++) if (strcmp(p->ecu[i].tx, tx) == 0) return &p->ecu[i]; return NULL; }
static bool car_id(const char *s) {
    size_t n = strlen(s);
    if (n < 3 || n > 40 || strspn(s, "abcdefghijklmnopqrstuvwxyz0123456789-") != n) return false;
    return s[0] != '-' && s[n - 1] != '-';
}
static bool ecu_name(const char *s) {
    size_t n = strlen(s);
    return n >= 2 && n <= 12 && s[0] >= 'A' && s[0] <= 'Z' && strspn(s, "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789") == n;
}
/* one entry of the lists column, "2100-2160": pages of 32 numbers of one service, in the open part of it. NULL: that's how it is */
static const char *page(const char *s, unsigned *from, unsigned *to, size_t *used) {
    size_t a = strspn(s, "0123456789ABCDEF"), b = s[a] == '-' ? strspn(s + a + 1, "0123456789ABCDEF") : 0;
    char x[7], y[7];
    if ((a != 4 && a != 6) || a != b || (s[a + 1 + b] && s[a + 1 + b] != ' ')) return "ecu: lists look like 2100-2160 221100-2213E0, or - for none";
    snprintf(x, sizeof(x), "%.*s", (int)a, s);
    snprintf(y, sizeof(y), "%.*s", (int)b, s + a + 1);
    *from = (unsigned)strtoul(x, NULL, 16);
    *to = (unsigned)strtoul(y, NULL, 16);
    *used = a + 1 + b;
    if (!hana_req_read_only(x) || !hana_req_read_only(y) || *from % 32 || *to % 32 || *to < *from) return "ecu: a list stands every 20 (hex) numbers: 2100, 2120 ... 2160";
    if ((a == 4 && *from >> 8 == 0x21 && *to > 0x2160) || (a == 6 && (*to > 0x22EFE0 || *to - *from > 0x3E0))) return "ecu: lists only from 2100 to 2160 (01: to 01E0), and at most 32 of them in service 22";      /* above that are identification and the suppliers' own numbers */
    return NULL;
}
static const char *ecu_line(read_t *r, char **f, int n) {
    hana_pack_t *p = r->p;
    hana_wire_t w;
    if (n < 8) return no(r->line, "ecu: name, address, answer address, free/parked/never, gap, lists, words");
    if (!ecu_name(f[1])) return no(r->line, "ecu: a name of capital letters and digits");
    if (!hana_address(f[2], f[3], &w)) return no(r->line, "ecu: addresses like 79B and 7BB (700 to 7FF, never 7DF, which is all computers at once) or 18DA10F1 and 18DAF110");
    hana_ecu_rule_t rule = strcmp(f[4], "free") == 0 ? HANA_ECU_FREE : strcmp(f[4], "parked") == 0 ? HANA_ECU_PARKED : strcmp(f[4], "never") == 0 ? HANA_ECU_NEVER : (hana_ecu_rule_t)9;
    if (rule == 9) return no(r->line, "ecu: free, parked or never");
    if (ecu_of(p, f[2])) return no(r->line, "ecu: this address is there twice");
    if (p->ecus >= r->ecus) return no(r->line, "too many computers");
    int guarded = hana_guarded_words(f[1]) > hana_guarded_words(f[7]) ? hana_guarded_words(f[1]) : hana_guarded_words(f[7]);
    if (guarded && rule == HANA_ECU_FREE) return no(r->line, "brakes, steering, shifter, airbags, cameras and keys may be \"parked\" or \"never\", not \"free\"");
    if (strcmp(f[6], "-") == 0) f[6] = "";
    for (const char *m = f[6]; *m;) { unsigned a, b; size_t k; const char *why = page(m, &a, &b, &k); if (why) return no(r->line, "%s", why); m += k; m += strspn(m, " "); }
    long gap = 5;
    if (!whole(f[5], 0, 127, &gap)) gap = 5;
    r->ecu_line[p->ecus] = r->line;
    r->asked[p->ecus] = (uint8_t)rule;
    p->ecu[p->ecus++] = (hana_ecu_t){.name = f[1], .tx = f[2], .rx = f[3], .rule = guarded == 2 ? HANA_ECU_NEVER : rule, .about = f[7], .maps = f[6], .gap = (uint8_t)gap, .guarded = guarded > 0};
    return NULL;
}
/* may this number stand in a file at all? */
static const char *number_ok(read_t *r, const char *what, const char *tx, const char *req, const hana_ecu_t **e) {
    *e = ecu_of(r->p, tx);
    if (!*e) return no(r->line, "%s: an address that has an ecu line above, then requests", what);
    if (r->asked[*e - r->p->ecu] == HANA_ECU_NEVER) return no(r->line, "%s: this computer is marked \"never\"", what);
    if (!hana_req_read_only(req)) return no(r->line, "%s: \"%.20s\" is not a read request (01xx, 21xx or 22xxxx)", what, req);
    const char *why = hana_closed((uint32_t)strtoul(tx, NULL, 16), (uint32_t)strtoul(req, NULL, 16), (int)strlen(req));
    return why ? no(r->line, "%s: %s", req, why) : NULL;
}
static const char *num_line(read_t *r, char **f, int n) {        /* 2101/1 2102/5 2161/60! 220E2E~ */
    hana_pack_t *p = r->p;
    if (n < 3 || !*f[2]) return no(r->line, "num: an address that has an ecu line above, then requests");
    for (char *w = f[2], *next; w; w = next) {
        if ((next = strchr(w, ' '))) { *next++ = 0; next += strspn(next, " "); }
        hana_known_t x = {.req = w};
        char *e = w + strspn(w, "0123456789ABCDEF"), whole_[21];
        snprintf(whole_, sizeof(whole_), "%s", w);
        if (*e == '/') {
            char *q = e + 1;
            size_t k = strspn(q, "0123456789");
            if (!k || k > 5) return no(r->line, "num: \"%s\" is not a read request (01xx, 21xx or 22xxxx) with a pause in seconds", whole_);
            *e = 0;
            x.least_s = (uint32_t)strtoul(q, NULL, 10);
            e = q + k;
        }
        for (; *e == '!' || *e == '~'; *e++ = 0) if (*e == '!') x.still = true; else x.keep = true;
        if (*e) return no(r->line, "num: \"%s\" is not a read request (01xx, 21xx or 22xxxx)", whole_);
        const char *why = number_ok(r, "num", f[1], w, &x.ecu);
        if (why) return why;
        if (p->knowns >= r->nums) return no(r->line, "too many requests: at most %d", KNOWNS);
        p->known[p->knowns++] = x;
    }
    return NULL;
}
static const hana_sig_t *sig_of(const hana_pack_t *p, const char *name) { for (int i = 0; i < p->sigs; i++) if (strcmp(p->sig[i].name, name) == 0) return &p->sig[i]; return NULL; }
static bool gadgets_own(const char *name) {               /* a name the gadget itself gives to every car: lat, slope ... */
    size_t k = strlen(name);
    for (const char *l = GADGET; (l = strstr(l, "\nsig\t")); l++) if (strncmp(l + 5, name, k) == 0 && l[5 + k] == '\t') return true;
    return false;
}
static const char *sig_line(read_t *r, char **f, int n) {
    hana_pack_t *p = r->p;
    if (n < 15) return no(r->line, "sig: 15 columns after the word sig (the last is the meaning in Japanese)");
    hana_sig_t s = {.name = f[1], .ecu = f[2], .req = f[3], .unit = f[8], .about = f[14], .ja = n > 15 ? f[15] : "", .pivot = NAN};
    size_t k = strlen(s.name);
    if (k < 2 || k > 24 || !(s.name[0] >= 'a' && s.name[0] <= 'z') || strspn(s.name, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789") != k) return no(r->line, "sig: a name of 2 to 24 letters and digits that begins with a small letter");
    if (sig_of(p, s.name)) return no(r->line, "sig: the name %s is there twice", s.name);
    long at, count, step, bit = 0;
    if (!r->own) {
        const hana_ecu_t *e;
        const char *why = strcmp(s.ecu, "GADGET") == 0 || gadgets_own(s.name) ? no(r->line, "sig: %s is one of the gadget's own values, which every car has: leave it out", s.name) : number_ok(r, "sig", s.ecu, s.req, &e);
        if (why) return why;
        s.ecu = e->tx;
    }
    const char *t = f[5];
    size_t tn = strlen(t);
    s.little = tn > 3 && t[tn - 1] == 'l';
    int bits = strcmp(t, "u8") == 0 || strcmp(t, "s8") == 0 ? 8 : strncmp(t + 1, "16", 2) == 0 ? 16 : strncmp(t + 1, "24", 2) == 0 ? 24 : strncmp(t + 1, "32", 2) == 0 ? 32 : 0;
    if ((t[0] == 'u' || t[0] == 's') && bits && tn == (bits == 8 ? 2u : 3u + s.little)) { s.kind = t[0] == 's' ? HANA_SIG_S : HANA_SIG_U; s.len = (uint8_t)(bits / 8); }
    else if (strcmp(t, "u7") == 0) { s.kind = HANA_SIG_LOW7; s.len = 1; }
    else if ((strncmp(t, "bit", 3) == 0 || strncmp(t, "not", 3) == 0) && whole(t + 3, 0, 7, &bit) && tn == 4) { s.kind = t[0] == 'b' ? HANA_SIG_BIT : HANA_SIG_NOT; s.len = (uint8_t)bit; }
    else if (strcmp(t, "turns") == 0) { s.kind = HANA_SIG_TURNS; s.len = 3; }
    else if (strcmp(t, "therm") == 0) { s.kind = HANA_SIG_THERM; s.len = 2; }
    else return no(r->line, "sig: byte, type, count or step can't be right");
    if (!whole(f[4], 0, 1200, &at) || !whole(f[9], 1, 160, &count) || !whole(f[10], 0, 400, &step)) return no(r->line, "sig: byte, type, count or step can't be right");
    s.at = (uint16_t)at; s.count = (uint16_t)count; s.step = (uint16_t)step;
    double typical = 0;
    if (!number(f[6], &s.mul) || s.mul == 0 || (*f[7] && !number(f[7], &s.add))) return no(r->line, "sig: factor, offset or \"none\" can't be right");
    for (char *q = f[11]; *q;) {                        /* 0,2047: raw values that mean "nothing" */
        size_t d = strspn(q, "0123456789");
        unsigned long long v = d && d < 11 ? strtoull(q, NULL, 10) : 1ull << 40;
        if (v > 0xFFFFFFFFull || s.nones == HANA_NONES || (q[d] && (q[d] != ',' || !q[d + 1]))) return no(r->line, "sig: factor, offset or \"none\" can't be right");
        s.none[s.nones++] = (uint32_t)v;
        q += d + (q[d] == ',');
    }
    if (strlen(f[13]) != 1 || f[13][0] < '0' || f[13][0] > '2') return no(r->line, "sig: sure is 2, 1 or 0");
    s.sure = (uint8_t)(f[13][0] - '0');
    s.typical = number(f[12], &typical) && fabs(typical) < 1e9 ? (float)typical : 0;
    double turn = 1 / s.mul, zero = -s.add / s.mul;     /* clean decimals: see hana_sig_t */
    if (fabs(turn) >= 1.5 && fabs(turn) < 1e9 && fabs(turn - round(turn)) < 1e-9 * fabs(turn)) s.div = round(turn);
    if (s.add != 0 && fabs(zero) < 1e9 && fabs(zero - round(zero)) < 1e-9) s.pivot = round(zero);
    cut(f[8], 12);
    cut(f[14], 500);
    if (n > 15) cut(f[15], 160);
    if (p->sigs >= r->sigs) return no(r->line, "too many names");
    p->sig[p->sigs++] = s;
    return NULL;
}
static const char *one_line(read_t *r, char **f, int n) {
    hana_pack_t *p = r->p;
    const char *k = f[0];
    if (strcmp(k, "sig") == 0) return sig_line(r, f, n);
    if (strcmp(k, "num") == 0) return num_line(r, f, n);
    if (strcmp(k, "ecu") == 0) return ecu_line(r, f, n);
    if (strcmp(k, "car") == 0) {
        if (n < 3 || !car_id(f[1])) return no(r->line, "car: an id of small letters, digits and hyphens, a tab, then words");
        if (p->id) return no(r->line, "car: only once");
        p->id = f[1];
        cut(f[2], 120);
        p->words = f[2];
        const char *make;
        size_t k = hana_other_make(p->id, p->words, &make);
        if (k) return no(r->line, "car: the words name \"%.*s\", the id begins with \"%.*s\". Who may be asked goes by the make: make them agree", (int)k, make, (int)strcspn(p->id, "-"), p->id);
        p->kind = "other";
        for (size_t i = 0; n > 3 && i < sizeof(KIND) / sizeof(KIND[0]); i++) if (strcmp(f[3], KIND[i]) == 0) p->kind = KIND[i];
        return NULL;
    }
    if (strcmp(k, "bus") == 0) {
        if (n < 2 || (strcmp(f[1], "11") != 0 && strcmp(f[1], "29") != 0) || (n > 2 && *f[2] && strcmp(f[2], "500") != 0 && strcmp(f[2], "250") != 0)) return no(r->line, "bus: 11 or 29, then 500 or 250");
        p->kbit = n > 2 && strcmp(f[2], "250") == 0 ? 250 : 500;
        return NULL;
    }
    if (strcmp(k, "role") == 0) {
        int i = 0;
        while (n > 1 && i < ROLES && strcmp(ROLE[i], f[1]) != 0) i++;
        if (n < 2 || i == ROLES) return no(r->line, "role: there is no role \"%.24s\"", n > 1 ? f[1] : "");
        const hana_sig_t *s = n > 2 ? sig_of(p, f[2]) : NULL;
        if (!s) return no(r->line, "role: no name \"%.24s\" above this line", n > 2 ? f[2] : "");
        p->role[i] = s;
        if (i == ROLE_GEAR) p->gears = n > 3 ? f[3] : "";
        return NULL;
    }
    if (strcmp(k, "codes") == 0) {
        hana_wire_t w;
        if (n < 4 || !hana_address(f[1], f[2], &w) || p->code_count >= r->codes) return no(r->line, "codes: address, answer address, words");
        cut(f[3], 60);
        p->codes[p->code_count++] = (hana_codes_t){f[1], f[2], f[3]};
        return NULL;
    }
    if (strcmp(k, "const") == 0) {
        const struct { const char *name; double *at, lo, hi; } C[] = {{"mass", &p->mass, 300, 5000}, {"air", &p->air, .05, 3}, {"tyres", &p->tyres, .001, .1}, {"motor", &p->motor, .2, 500}, {"rpm_kmh", &p->rpm_kmh, .5, 500}, {"full_volts", &p->full_volts, 5, 1200},
                                                                        {"ohms", &p->ohms, .001, 10}, {"idle", &p->idle, 1, 20000}, {"road", &p->road, .8, 1.25}, {"odo", &p->odo, .8, 1.25}};
        for (size_t i = 0; n > 2 && i < sizeof(C) / sizeof(C[0]); i++) {
            double x;
            if (strcmp(f[1], C[i].name) != 0) continue;
            if (!number(f[2], &x)) break;
            *C[i].at = x >= C[i].lo && x <= C[i].hi ? x : 0;       /* a weight of 5 grams would only spoil the slope: as if it weren't there */
            return NULL;
        }
        return no(r->line, "const: mass, air, tyres, motor, rpm_kmh, full_volts, ohms, idle, road or odo, and a number");
    }
    return no(r->line, "\"%.20s\": a line begins with car, bus, ecu, num, sig, role, codes or const, and columns are separated by tabs", k);
}
static const char *read_text(read_t *r, char *t) {
    char *f[FIELDS_MAX], *next;
    r->line = 0;
    for (; t; t = next) {
        r->line++;
        if ((next = strchr(t, '\n'))) *next++ = 0;
        size_t units = 0;                               /* the site counts as JavaScript does: a letter outside the first 65,536 is two */
        for (const unsigned char *s = (const unsigned char *)t; *s;) {
            int k = letter(s);
            if (!k) return no(r->line, "this is not text (UTF-8)");
            if ((*s < 0x20 && *s != '\t') || *s == 0x7f) return no(r->line, "a control character");
            units += k == 4 ? 2 : 1;
            s += k;
        }
        bool blank = true;
        for (const char *s = t; *s && blank; s++) blank = *s == ' ' || *s == '\t';
        if (blank || *t == '#') {
            long v;
            if (units > 400) return no(r->line, "a line of remarks is too long");
            if (strncmp(t, "# car file ", 11) == 0 && whole(trim(t + 11), 0, 999999, &v) && v != 1) return no(r->line, "this is car file format %ld; this gadget knows format 1", v);
            continue;
        }
        int n = 0;
        char *s = t;
        while (n < FIELDS_MAX && s) { char *tab = strchr(s, '\t'); if (tab) *tab++ = 0; f[n++] = trim(s); s = tab; }
        if (s && leads_away(s)) return no(r->line, "no links and no markup in a car file");             /* columns nobody needs */
        if (s && chassis_number(s)) return no(r->line, "this looks like a chassis number: take it out");
        for (int i = 0; i < n; i++) {
            if (leads_away(f[i])) return no(r->line, "no links and no markup in a car file");
            if (chassis_number(f[i]) && !(i == 6 && strcmp(f[0], "ecu") == 0)) return no(r->line, "this looks like a chassis number: take it out");      /* column 6 of ecu: 221100-221300 */
        }
        const char *why = one_line(r, f, n);
        if (why) return why;
    }
    return NULL;
}
static int by_name(const void *a, const void *b) { return strcmp(((const hana_sig_t *)a)->name, ((const hana_sig_t *)b)->name); }
/* how much room is needed: lines of a kind, and words in the num lines */
static int count_lines(const char *t, const char *key, bool words) {
    int n = 0;
    for (size_t k = strlen(key); t && *t; t = strchr(t, '\n') ? strchr(t, '\n') + 1 : NULL) {
        while (*t && (*t == ' ' || (*t & 0x80))) t++;   /* trim() takes wide blanks, too */
        if (strncmp(t, key, k) != 0) continue;
        n++;
        for (const char *s = t; words && *s && *s != '\n'; s++) n += *s == ' ';
    }
    return n;
}
void hana_pack_free(hana_pack_t *p) { free(p); }        /* everything is in one piece */
static hana_pack_t *read_car(const char *text, size_t n, const char **why) {
    const size_t g = strlen(GADGET);
    char *copy = room(n + g + 3);                       /* with plain line ends: also a lone carriage return ends a line, so nothing can hide behind one */
    *why = "out of memory";
    if (!copy) return NULL;
    size_t m = 0;
    for (size_t i = n >= 3 && memcmp(text, "\xEF\xBB\xBF", 3) == 0 ? 3 : 0; i < n; i++) {
        if (!text[i]) { int line = 1; for (size_t k = 0; k < m; k++) line += copy[k] == '\n'; free(copy); *why = no(line, "a control character"); return NULL; }
        copy[m++] = text[i] == '\r' ? '\n' : text[i];
        if (text[i] == '\r' && i + 1 < n && text[i + 1] == '\n') i++;
    }
    copy[m] = 0;
    memcpy(copy + m + 1, GADGET, g + 1);
    int own = count_lines(GADGET, "sig", false), ecus = count_lines(copy, "ecu", false), nums = count_lines(copy, "num", true), sigs = count_lines(copy, "sig", false), codes = count_lines(copy, "codes", false);
    if (ecus > HANA_ECUS) ecus = HANA_ECUS;
    if (nums > KNOWNS) nums = KNOWNS;
    if (sigs > SIGS) sigs = SIGS;
    if (codes > CODES) codes = CODES;
    size_t head = (sizeof(hana_pack_t) + 15) & ~(size_t)15, bytes = head + sizeof(hana_sig_t) * (size_t)(sigs + own) + sizeof(hana_known_t) * (size_t)(nums + 1) + sizeof(hana_ecu_t) * (size_t)(ecus + 1) + sizeof(hana_codes_t) * (size_t)(codes + 1) + m + g + 3;
    hana_pack_t *p = room(bytes);
    read_t *r = room(sizeof(*r));
    if (!p || !r) { free(copy); free(p); free(r); return NULL; }
    p->bytes = bytes;
    p->kbit = 500;
    p->sig = (hana_sig_t *)(void *)((char *)p + head);
    p->known = (hana_known_t *)(p->sig + sigs + own);
    p->ecu = (hana_ecu_t *)(p->known + nums + 1);
    p->codes = (hana_codes_t *)(p->ecu + ecus + 1);
    char *t = (char *)(p->codes + codes + 1);
    memcpy(t, copy, m + g + 2);
    free(copy);
    r->p = p;
    r->ecus = ecus; r->nums = nums; r->sigs = sigs; r->codes = codes;
    *why = read_text(r, t);
    if (!*why && !p->id) *why = no(0, "the line \"car\" is missing");
    if (!*why && !p->ecus) *why = no(0, "no computer (ecu) in it");
    for (int i = 0; !*why && i < p->ecus; i++) {        /* what the gadget's own table says about these addresses. It has the last word */
        hana_ecu_t *e = &p->ecu[i];
        const char *what;
        const uint32_t address = (uint32_t)strtoul(e->tx, NULL, 16);
        hana_ecu_rule_t rule = hana_who(p->id, address, &what);
        if (rule == HANA_ECU_NEVER && r->asked[i] != HANA_ECU_NEVER) *why = no(r->ecu_line[i], "ecu: %s is the address of %s: \"never\"", e->tx, what);
        else if (rule == HANA_ECU_PARKED && what && r->asked[i] == HANA_ECU_FREE) *why = no(r->ecu_line[i], "ecu: %s is the address of %s: \"parked\" or \"never\"", e->tx, what);
        e->guarded |= what && rule != HANA_ECU_FREE;
        if (rule > e->rule) e->rule = rule;             /* also: "free" for an address nobody knows */
        e->shared = rule == HANA_ECU_FREE && hana_who_else(p->id, address);
        e->every = hana_who("", address, NULL) == HANA_ECU_FREE;
    }
    if (*why) { free(p); free(r); return NULL; }
    r->own = true;
    const char *names[ROLES] = {0};
    for (int i = 0; i < ROLES; i++) if (p->role[i]) names[i] = p->role[i]->name;
    p->named = p->sigs;
    r->sigs += own;
    *why = read_text(r, t + m + 1);
    free(r);
    if (*why) { free(p); return NULL; }
    qsort(p->sig, (size_t)p->sigs, sizeof(p->sig[0]), by_name);
    for (int i = 0; i < ROLES; i++) if (names[i]) p->role[i] = bsearch(&(hana_sig_t){.name = names[i]}, p->sig, (size_t)p->sigs, sizeof(p->sig[0]), by_name);
    for (int i = 0; i < p->knowns; i++) {               /* no pause given: what has a name every second, the rest every four */
        hana_known_t *x = &p->known[i];
        if (x->least_s) continue;
        x->least_s = 4;
        for (int k = 0; k < p->sigs && x->least_s == 4; k++) if (strcmp(p->sig[k].req, x->req) == 0 && strcmp(p->sig[k].ecu, x->ecu->tx) == 0) x->least_s = 1;
    }
    return p;
}
hana_pack_t *hana_pack_read(const char *text, size_t n, const char **why) {
    if (n > HANA_PACK_BYTES) { *why = no(0, "a car file has at most 96 KB"); return NULL; }
    return read_car(text, n, why);
}

/* ---- the car in use ---- */

static const char *const BUILT[HANA_BUILTS] = {CAR_LEAF, CAR_STANDARD, CAR_STANDARD_29};
const char *hana_pack_built_text(hana_built_t which) { return BUILT[which]; }
hana_pack_t *hana_pack_built(hana_built_t which) {
    const char *why;
    hana_pack_t *p = hana_pack_read(BUILT[which], strlen(BUILT[which]), &why);
    if (!p) { fprintf(stderr, "built-in car %d: %s\n", which, why); return NULL; }
    p->proven = which == HANA_BUILT_LEAF;
    p->standard = !p->proven;
    return p;
}
static hana_pack_t *volatile s_pack;
void hana_pack_use(hana_pack_t *p) { s_pack = p; }
#ifdef ESP_PLATFORM
/* The screen is on before hana_garage_start() has opened the car file, and asks from the other core. It must not load one by itself: that takes a tenth of a second, could end after the garage has put the right one in place, and
 * everything that points into that one would then be compared with another table. So for these moments there is an empty file, and hana_can() says yes to everything */
static const hana_pack_t NOTHING_YET = {.id = "", .words = "", .kind = "electric", .gears = "", .proven = true, .kbit = 500};
const hana_pack_t *hana_pack(void) { const hana_pack_t *p = s_pack; return p ? p : &NOTHING_YET; }
#else
const hana_pack_t *hana_pack(void) {                    /* tests and the simulator: the file with the most in it, unless they say otherwise */
    if (!s_pack && !(s_pack = hana_pack_built(HANA_BUILT_LEAF))) abort();
    return s_pack;
}
#endif

bool hana_pack_is_map(const hana_ecu_t *e, const char *req) {
    unsigned v = (unsigned)strtoul(req, NULL, 16), a, b;
    size_t k;
    if (v % 32 || !e->maps) return false;
    for (const char *m = e->maps; *m && !page(m, &a, &b, &k); m += k, m += strspn(m, " ")) if (v >= a && v <= b) return true;
    return false;
}
bool hana_pack_fits(const hana_req_t *q, int n) {
    if (!hana_pack()->proven || strcmp(q->tx, "79B") != 0) return true;
    return strcmp(q->req, "2101") == 0 ? n == 51 : strcmp(q->req, "2102") == 0 ? n == 196 : true;      /* ZE1 は 51 バイト */
}
char hana_pack_gear(const hana_pack_t *p, double code) {
    for (const char *g = p->gears; g && *g;) {
        char *e;
        long k = strtol(g, &e, 10);
        if (e == g || !isalpha((unsigned char)*e)) break;
        if ((double)k == code) return *e;
        g = e + 1;
    }
    return '?';
}

/* ---- names ---- */

/* All names of the built-in files, as numbers: a screen asks for a name in every frame. The lowest bit: it is a list there */
int hana_pack_elsewhere(const char *name) {
    static uint32_t *known;
    static int knowns;
    if (!known) {                                       /* the first call comes from hana_garage_start(), before the tasks */
        int n = 0;
        for (int i = 0; i < HANA_BUILT_STANDARD_29; i++) n += count_lines(BUILT[i], "sig", false);
        if (!(known = room(sizeof(*known) * (size_t)(n + 1)))) return 0;
        for (int i = 0; i < HANA_BUILT_STANDARD_29; i++) for (const char *l = BUILT[i]; (l = strstr(l, "\nsig\t")) && knowns < n;) {
            uint32_t h = 2166136261u;
            for (l += 5; *l != '\t'; l++) h = (h ^ (uint8_t)*l) * 16777619u;
            const char *f = l;
            for (int k = 0; k < 7 && f; k++) f = strchr(f + 1, '\t');       /* name | address request byte type factor offset unit | count */
            known[knowns++] = (h & ~1u) | (f && strtol(f + 1, NULL, 10) > 1);
        }
    }
    uint32_t h = 2166136261u;
    for (; *name; name++) h = (h ^ (uint8_t)*name) * 16777619u;
    for (int i = 0; i < knowns; i++) if ((known[i] & ~1u) == (h & ~1u)) return known[i] & 1 ? 2 : 1;
    return 0;
}
const hana_sig_t *hana_pack_role(const hana_pack_t *p, const char *name) { for (int r = 0; r < ROLES; r++) if (strcmp(ROLE[r], name) == 0) return p->role[r]; return NULL; }
int hana_pack_has(const hana_pack_t *p, const char *f) {
    static const struct { const char *name; uint8_t role[4]; } F[] = {       /* power needs both; temp any of them */
        {"soc", {ROLE_SOC}}, {"dash", {ROLE_DASH}}, {"power", {ROLE_VOLTS, ROLE_AMPS}}, {"volts", {ROLE_VOLTS, ROLE_AMPS}}, {"amps", {ROLE_VOLTS, ROLE_AMPS}}, {"speed", {ROLE_SPEED}}, {"range", {ROLE_RANGE}}, {"v12", {ROLE_V12}}, {"soh", {ROLE_SOH}},
        {"odo", {ROLE_ODO}}, {"cells", {ROLE_CELLS}}, {"cellMin", {ROLE_CELLS}}, {"cellMax", {ROLE_CELLS}}, {"cellMv", {ROLE_CELLS}}, {"rpm", {ROLE_RPM}}, {"torque", {ROLE_TORQUE}}, {"aux", {ROLE_AUX}}, {"ac", {ROLE_AC}}, {"heater", {ROLE_HEATER}},
        {"outside", {ROLE_OUTSIDE}}, {"a12", {ROLE_A12}}, {"hx", {ROLE_HX}}, {"ahr", {ROLE_AHR}}, {"plug", {ROLE_PLUG}}, {"chargeKw", {ROLE_CHARGE_KW}}, {"quickCharges", {ROLE_QC}}, {"normalCharges", {ROLE_NC}}, {"gear", {ROLE_GEAR}},
        {"coolant", {ROLE_COOLANT}}, {"oil", {ROLE_OIL}}, {"fuel", {ROLE_FUEL}}};
    if (strcmp(f, "temp") == 0 || strcmp(f, "temps") == 0) return p->role[ROLE_TEMP1] || p->role[ROLE_TEMP2] || p->role[ROLE_TEMP3] || p->role[ROLE_TEMP4];
    for (size_t i = 0; i < sizeof(F) / sizeof(F[0]); i++) {
        if (strcmp(F[i].name, f) != 0) continue;
        bool yes = p->role[F[i].role[0]] != NULL;
        for (int k = 1; k < 4 && F[i].role[k]; k++) yes = yes && p->role[F[i].role[k]];
        return yes;
    }
    return -1;
}
size_t hana_pack_words(const hana_pack_t *p, char *out, size_t cap) {
    static const char *const MARK[] = {" ?", " ~", ""};
    size_t n = 0;
#define ADD(...) do { int k_ = snprintf(out ? out + (n < cap ? n : cap) : NULL, out && n < cap ? cap - n : 0, __VA_ARGS__); n += k_ > 0 ? (size_t)k_ : 0; } while (0)
    for (int i = 0; i <= p->ecus; i++) {
        const hana_ecu_t *e = i < p->ecus ? &p->ecu[i] : NULL;
        const char *tx = e ? e->tx : "GADGET";
        bool any = false;
        for (int k = 0; k < p->sigs; k++) {
            const hana_sig_t *s = &p->sig[k];
            if (strcmp(s->ecu, tx) != 0) continue;
            if (!any) ADD("%s**%s**%s\n", n ? "\n" : "", e ? e->name : "GADGET", !e ? " (this gadget's own sensors, no request)" : e->rule == HANA_ECU_PARKED ? " (only while parked)" : "");
            any = true;
            ADD("- `%s`%s: %s%s%s", s->name, MARK[s->sure], s->about, s->unit[0] ? ", " : "", s->unit);
            if (s->count > 1) ADD(", list of %d", s->count);
            ADD("\n");
        }
    }
#undef ADD
    return n;
}
