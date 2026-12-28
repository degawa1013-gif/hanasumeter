/* SPDX-License-Identifier: MIT */
#include "hana_elm.h"
#include "hana_pack.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define REPLY_MS 4000
#define SETTLE_MS 600
/* So long a look at the car holds. Whoever drives off just then does 4 km/h at most. A proven car learns its numbers (the Leaf has 400) with fewer looks: those of the computers that may be asked on the road anyway */
enum { LOOK_MS = 500, LOOK_HANA_MS = 1500 };

typedef enum { SEND_OK, SEND_TIMEOUT, SEND_LOST, SEND_LATE } send_t;
typedef struct { hana_wire_t w; char rx[9]; uint32_t key; int hold; bool slow; } ask_t;         /* a question that has passed the gate. hold: only for a car that stands, and not later than so many ms after the last look at it (0: any time); slow: wait a whole second for the answer */

void hana_elm_begin(hana_elm_t *e, const hana_elm_io_t *io) {
    memset(e, 0, sizeof(*e));
    e->io = *io;
    e->need_init = true;
}

static int64_t now(hana_elm_t *e) { return e->io.now_ms(e->io.ctx); }

/* 行 s（長さ n）が語で始まるか。 */
static bool starts(const char *s, size_t n, const char *w) {
    size_t k = strlen(w);
    return n >= k && memcmp(s, w, k) == 0;
}
static bool is(const char *s, size_t n, const char *w) { return n == strlen(w) && starts(s, n, w); }

typedef bool (*line_test)(const char *s, size_t n, const char *arg);

static bool any(const char *buf, line_test test, const char *arg) {
    for (const char *p = buf; *p;) {
        size_t n = strcspn(p, "\n");
        if (n && test(p, n, arg)) return true;
        p += n + (p[n] == '\n');
    }
    return false;
}

static bool t_is(const char *s, size_t n, const char *arg) { return is(s, n, arg); }
static bool t_frame(const char *s, size_t n, const char *rx) { return hana_frame(s, n, rx) != NULL; }
static bool t_reset(const char *s, size_t n, const char *arg) {
    (void)arg;
    return starts(s, n, "ELM327") || starts(s, n, "LV RESET") || starts(s, n, "ERR94") ||
           starts(s, n, "LP ALERT") || starts(s, n, "!LP ALERT");
}
/* 車が答えない返事。 */
static bool t_silent(const char *s, size_t n, const char *arg) {
    (void)arg;
    if (is(s, n, "NO DATA") || is(s, n, "CAN ERROR") || is(s, n, "BUS ERROR") || is(s, n, "UNABLE TO CONNECT")) return true;
    if (starts(s, n, "BUS INIT") && n >= 5 && memcmp(s + n - 5, "ERROR", 5) == 0) return true;
    if (n < 4 || !starts(s, n, "ERR")) return false;
    for (size_t i = 3; i < n; i++) if (s[i] < '0' || s[i] > '9') return false;
    return true;
}
/* 溜まっている文字を捨てる。切断なら false。
 * アダプタが勝手に起動し直していたら（電圧の落ち込みなど）、その名乗りがここに溜まっている。設定は初期値に戻っていて、
 * そのまま送ると全部のコンピュータ宛て（7DF）になるので、設定からやり直させる。 */
static bool drain(hana_elm_t *e) {
    char junk[96];
    size_t have = 0;
    int n;
    while ((n = e->io.read(e->io.ctx, junk + have, sizeof(junk) - 1 - have, 0)) > 0) {
        have += (size_t)n;
        for (size_t i = have - (size_t)n; i < have; i++) if (!junk[i]) junk[i] = ' ';
        junk[have] = 0;
        if (strstr(junk, "ELM327") || strstr(junk, "LV RESET") || strstr(junk, "LP ALERT")) e->need_init = true;
        if (have > 48) { memmove(junk, junk + have - 16, 16); have = 16; }     /* 区切りをまたいだ言葉も見つける */
    }
    return n == 0;
}

/* 1 つ送って、行の頭の > までの行を buf に入れる。q: the question to the car that this is; NULL: a setting of the adapter */
static send_t send_out(hana_elm_t *e, const char *cmd, int ms, const ask_t *q) {
    if (e->timed_out_at) {   /* 遅れて届く前の応答を、次の応答と取り違えない */
        int64_t since = now(e) - e->timed_out_at;
        if (since < SETTLE_MS) e->io.sleep_ms(e->io.ctx, (int)(SETTLE_MS - since));
        e->timed_out_at = 0;
    }
    if (!drain(e)) return SEND_LOST;
    if (q && e->need_init) { e->buf[0] = 0; return SEND_OK; }                      /* it has just said that it started afresh. Now it would ask all computers at once; the caller sees need_init */
    int64_t before = q && q->hold ? e->looked + q->hold : 0;
    if (before && (!e->looked || now(e) >= before)) return SEND_LATE;              /* compared right before it goes out. The radio compares once more, should it have to wait */
    char out[16];
    int len = snprintf(out, sizeof(out), "%s\r", cmd), sent = len <= 0 || len >= (int)sizeof(out) ? -1 : e->io.write(e->io.ctx, out, (size_t)len, before);
    if (sent < 1) return sent ? SEND_LOST : SEND_LATE;

    int64_t until = now(e) + ms;
    size_t n = 0;         /* buf に入れた数 */
    size_t line = 0;      /* 今の行の頭 */
    for (;;) {
        int64_t left = until - now(e);
        if (left <= 0) {
            e->timed_out_at = now(e);
            e->buf[0] = 0;
            return SEND_TIMEOUT;
        }
        char in[128];
        int got = e->io.read(e->io.ctx, in, sizeof(in), (int)left);
        if (got < 0) return SEND_LOST;
        for (int i = 0; i < got; i++) {
            char c = in[i];
            if (c == '\r' || c == '\n') {
                while (n > line && e->buf[n - 1] == ' ') n--;
                bool alert = is(e->buf + line, n - line, "ACT ALERT") || is(e->buf + line, n - line, "!ACT ALERT");
                if (alert) n = line;
                if (n > line && n + 2 < sizeof(e->buf)) e->buf[n++] = '\n';
                line = n;
            } else if (c == '>' && n == line) {
                e->buf[n] = 0;
                if (any(e->buf, t_reset, NULL)) e->need_init = true;
                size_t first = strcspn(e->buf, "\n");
                if (is(e->buf, first, cmd)) e->need_init = true;   /* 送った文字がそのまま返る = ATE0 が消えている */
                return SEND_OK;
            } else if (c >= 0x20 && c < 0x7f) {   /* NUL や化けた文字は捨てる */
                if (c == ' ' && n == line) continue;
                if (n + 2 < sizeof(e->buf)) e->buf[n++] = c;
            }
        }
    }
}

static send_t send_cmd(hana_elm_t *e, const char *cmd, int ms) { return send_out(e, cmd, ms, NULL); }

/* for the list of events: the first setting that wasn't answered with OK, and what came instead */
static void refused(hana_elm_t *e, const char *cmd, send_t s) {
    const char *t = s == SEND_TIMEOUT ? "no answer" : e->buf;
    if (!e->refused[0]) snprintf(e->refused, sizeof(e->refused), "%s: %.*s", cmd, (int)strcspn(t, "\n") < 24 ? (int)strcspn(t, "\n") : 24, t);
}
static hana_elm_result_t init(hana_elm_t *e) {
    e->target = e->flow = 0;
    e->wide = e->plain = e->slow_bus = false;
    /* 寝ていれば最初の 1 文字で起きる（約 1 秒。そのあいだの文字は捨てられることがある） */
    if (e->io.write(e->io.ctx, " ", 1, 0) < 1) return HANA_ELM_LOST;
    int64_t t0 = now(e), heard = 0;
    while (now(e) - t0 < 4200) {
        char junk[64];
        int n = e->io.read(e->io.ctx, junk, sizeof(junk), 100);
        if (n < 0) return HANA_ELM_LOST;
        if (n > 0) heard = now(e);
        if (now(e) - t0 >= 1200 && now(e) - heard >= 300) break;
    }
    if (send_cmd(e, "ATWS", 4000) == SEND_LOST) return HANA_ELM_LOST;   /* 起動の表示を返さない機種もある */
    bool ok = false;
    send_t s = SEND_OK;
    for (int i = 0; i < 3 && !ok; i++) {
        s = send_cmd(e, "ATE0", 3000);
        if (s == SEND_LOST) return HANA_ELM_LOST;
        ok = s == SEND_OK && any(e->buf, t_is, "OK");
    }
    if (!ok) { refused(e, "ATE0", s); return HANA_ELM_LOST; }
    if (!e->id[0]) {
        if (send_cmd(e, "ATI", REPLY_MS) == SEND_LOST) return HANA_ELM_LOST;
        snprintf(e->id, sizeof(e->id), "%.*s", (int)strcspn(e->buf, "\n"), e->buf);
    }
    /* ATFCSM1 は、先に ATFCSH と ATFCSD を決めていないと ? で断られる（実機で確認） */
    static const char *const SETUP[] = {"ATH1", "ATS1", "ATCAF1", "ATCM700", "ATCF700", "ATFCSH79B", "ATFCSD300000", "ATFCSM1"};
    for (size_t i = 0; i < sizeof(SETUP) / sizeof(SETUP[0]); i++) {
        s = send_cmd(e, SETUP[i], REPLY_MS);
        if (s == SEND_LOST) return HANA_ELM_LOST;
        if (s == SEND_OK && any(e->buf, t_is, "OK")) continue;
        bool no = s == SEND_OK && any(e->buf, t_is, "?");
        if (no && strncmp(SETUP[i], "ATC", 3) == 0 && SETUP[i][4] == '7') { e->narrow = true; continue; }
        refused(e, SETUP[i], s);
        return no ? HANA_ELM_UNSUPPORTED : HANA_ELM_LOST;
    }
    /* 通信方式 6（11 bits, 500 kbit/s。ほかは bus() が、要求を送る直前に）。ATSP はアダプタの記憶に毎回書き込むので、違うときだけ送る */
    if (send_cmd(e, "ATDPN", REPLY_MS) != SEND_OK) return HANA_ELM_LOST;
    if (!any(e->buf, t_is, "6") && !any(e->buf, t_is, "A6")) {
        s = send_cmd(e, "ATSP6", REPLY_MS);
        if (s != SEND_OK || !any(e->buf, t_is, "OK")) { if (s != SEND_LOST) refused(e, "ATSP6", s); return HANA_ELM_LOST; }
    }
    e->need_init = false;
    return HANA_ELM_OK;
}

/* ---- 枠の数 ----
 * ELM327 は、要求の後ろに「答えは何枠」と 1 桁付けると、その数が来たところで返事を終える。付けないと「もう来ないか」をしばらく待つので、
 * 1 枠の答えなら倍の時間がかかる（この車で実測 60 → 31 ms）。前の答えの枠の数を覚えておいて使う。
 * この書き方を知らないアダプタは、1 桁を要求の続きとして車に送るかもしれない。だから、つなぐたびに 1 度だけ試す: 長い（2 枠以上の）と分かっている
 * 22 の要求に「1 枠」と付けて、1 枠めだけで返ってきたら、知っている。それ以外（断る・黙る・全部返す・?）なら、もう付けない。
 * 22 の要求なら、後ろに余分が付いて車に届いても、長さがおかしいと断られるだけで害が無い。 */
static ask_t question(const hana_wire_t *w) {
    ask_t q = {.w = *w, .key = 2166136261u};
    snprintf(q.rx, sizeof(q.rx), w->wide ? "%08X" : "%03X", (unsigned)w->rx);
    char t[20];
    snprintf(t, sizeof(t), w->wide ? "%08X%0*X" : "%03X%0*X", (unsigned)w->tx, w->digits, (unsigned)w->number);
    for (const char *s = t; *s; s++) q.key = (q.key ^ (uint8_t)*s) * 16777619u;
    return q;
}
static int known_frames(const hana_elm_t *e, const ask_t *q) {   /* 0: 分からない */
    uint32_t v = e->seen[q->key & (HANA_ELM_SEEN - 1)];
    return v >> 8 == q->key >> 8 ? (int)(v & 255) : 0;
}
static int frames(const hana_elm_t *e, const char *rx) {
    int k = 0;
    for (const char *p = e->buf; *p;) {
        size_t n = strcspn(p, "\n");
        if (t_frame(p, n, rx)) k++;
        p += n + (p[n] == '\n');
    }
    return k;
}
int hana_elm_refusal(const hana_elm_t *e, const char *rx) {      /* "79A 03 7F 22 12"。0x78（待って）は、そのあとに答えが来なかったときだけ */
    int why = 0;
    for (const char *p = e->buf; *p;) {
        size_t n = strcspn(p, "\n");
        unsigned len, bad, service, code;
        const char *d = hana_frame(p, n, rx);
        if (d) why = sscanf(d, "%2x %2x %2x %2x", &len, &bad, &service, &code) == 4 && len == 3 && bad == 0x7f ? (int)code : 0;
        p += n + (p[n] == '\n');
    }
    return why;
}
/* 答えは全部で何枠か。先頭の枠に書いてある長さから分かる（途中の枠が落ちていても）。0: 枠が無い、「待って」（7F ○○ 78）だけ */
static int promised(const hana_elm_t *e, const char *rx) {
    for (const char *p = e->buf; *p; p += strcspn(p, "\n"), p += *p == '\n') {
        unsigned a, b, s, c;
        const char *d = hana_frame(p, strcspn(p, "\n"), rx);
        if (!d) continue;
        if (sscanf(d, "%2x %2x", &a, &b) != 2) return 0;
        if (a >> 4 == 1) return (int)(((a & 15) << 8 | b) / 7 + 1);        /* 1 枠めに 6 バイト、あとは 7 バイトずつ */
        if (a >> 4) return 0;
        if (a == 3 && b == 0x7f && sscanf(d + 6, "%2x %2x", &s, &c) == 2 && c == 0x78) continue;
        return 1;
    }
    return 0;
}
static bool cut_short(const hana_elm_t *e, const char *rx, int asked) { int k = promised(e, rx); return !k || k > asked; }

/* A setting must be answered with OK. Anything else (rubbish left over from a long answer, "?") is no reason to give up the link: it is sent again, and if that doesn't help, the adapter is set up
 * afresh. On 26 December 2026 one odd line after the charger's long answer had cut the link 151 times */
static bool set(hana_elm_t *e, const char *cmd) {
    for (int i = 0; i < 4; i++) {
        send_t s = send_cmd(e, cmd, REPLY_MS);
        if (s == SEND_LOST || e->need_init) return false;
        if (s == SEND_OK && any(e->buf, t_is, "OK")) return true;
        refused(e, cmd, s);
        if (s == SEND_TIMEOUT && i) break;
        e->io.sleep_ms(e->io.ctx, 80 << i);
    }
    e->need_init = true;
    return false;
}
/* 11-bit and 29-bit addresses are two protocols for the adapter. Some cars have both (Nissan). A bus of 250 kbit/s, which only a loaded file can claim, is two more: they are set right before a question that may go out */
static bool bus(hana_elm_t *e, bool wide) {
    const bool slow = e->kbit == 250;
    if (e->wide == wide && e->slow_bus == slow) return true;
    e->target = e->flow = 0;
    /* some adapters refuse a header of 8 digits: ATCP takes the first two, ATSH the rest */
    static const char *const NARROW[] = {"ATCM700", "ATCF700", NULL}, *const WIDE[] = {"ATCP18", "ATCM1FFFFF00", "ATCF18DAF100", NULL};
    if (!set(e, wide ? slow ? "ATSP9" : "ATSP7" : slow ? "ATSP8" : "ATSP6")) return false;
    for (const char *const *c = wide ? WIDE : NARROW; *c; c++) {
        if (e->narrow && strncmp(*c, "ATCP", 4) != 0) continue;
        if (!set(e, *c)) return false;
    }
    e->wide = wide;
    e->slow_bus = slow;
    return true;
}
static bool address(hana_elm_t *e, const ask_t *q) {
    char cmd[16];
    if (!bus(e, q->w.wide)) return false;
    if (e->target != q->w.tx) {
        e->target = 0;
        snprintf(cmd, sizeof(cmd), q->w.wide ? "ATSH%06X" : "ATSH%03X", (unsigned)(q->w.tx & 0xFFFFFF));
        if (!set(e, cmd)) return false;
        if (e->narrow) { snprintf(cmd, sizeof(cmd), "ATCRA%s", q->rx); if (!set(e, cmd)) return false; }
        e->target = q->w.tx;
    }
    if (e->flow != q->w.tx && known_frames(e, q) != 1 && !(q->w.wide && e->plain)) {
        /* 電池のほかは、枠を 5 ms ずつ空けて送ってもらう。続けざまだとアダプタが取りこぼす（エアコンの 8 枠で、10 回中 2 回しか揃わなかった → 10 回とも揃う） */
        char tx[9];
        snprintf(tx, sizeof(tx), q->w.wide ? "%08X" : "%03X", (unsigned)q->w.tx);
        const hana_ecu_t *who = hana_ecu(tx);
        e->flow = 0;
        snprintf(cmd, sizeof(cmd), "ATFCSH%s", tx);
        if (q->w.wide) {                                    /* the same adapters may refuse these 8 digits, too. In its own mode 0 it swaps the two addresses by itself */
            if (send_cmd(e, cmd, REPLY_MS) != SEND_OK) return false;
            if (any(e->buf, t_is, "?")) { e->plain = true; return set(e, "ATFCSM0"); }
            if (!any(e->buf, t_is, "OK") && !set(e, cmd)) return false;
        } else if (!set(e, cmd)) return false;
        snprintf(cmd, sizeof(cmd), "ATFCSD3000%02X", (unsigned)(who ? who->gap : 5));
        if (!set(e, cmd)) return false;
        e->flow = q->w.tx;
    }
    return true;
}

static hana_elm_result_t ask(hana_elm_t *e, const ask_t *q, bool again) {
    if (!drain(e)) return HANA_ELM_LOST;
    if (e->need_init) {
        hana_elm_result_t r = init(e);
        if (r != HANA_ELM_OK) return r;
        e->slow = false;
    }
    if (e->slow != q->slow && !(e->slow && e->count == 1 && known_frames(e, q))) {      /* 待つ時間を延ばす・元に戻す。枠の数を付けて聞けるなら、延びたままでも待たされない（止まっているかを確かめる問いで、2 往復むだにしない） */
        if (send_cmd(e, q->slow ? "ATAT0" : "ATST32", REPLY_MS) != SEND_OK || send_cmd(e, q->slow ? "ATSTFF" : "ATAT1", REPLY_MS) != SEND_OK) return HANA_ELM_LOST;
        e->slow = q->slow;
    }
    /* 受け取るほうは 7xx を全部通しておき（init）、別の装置の返事は枠の頭で見分ける。だから、切り替えは宛先の 1 命令で済む。
     * 長い答えの続きを求める宛先は、1 枠で済むと分かっている要求では変えない */
    if (!address(e, q)) return e->need_init && !again ? ask(e, q, true) : HANA_ELM_LOST;
    for (int attempt = 0;; attempt++) {
        char cmd[12];
        int known = attempt ? 0 : known_frames(e, q), want = e->count == 1 ? known : 0;
        bool trial = !e->count && known > 1 && q->w.digits == 6 && q->w.number >> 16 == 0x22;
        if (trial) want = 1;
        int n = snprintf(cmd, sizeof(cmd), "%0*X", q->w.digits, (unsigned)q->w.number);       /* the only place where a question to a car is written */
        if (want) snprintf(cmd + n, sizeof(cmd) - (size_t)n, "%X", (unsigned)want);
        send_t s = send_out(e, cmd, REPLY_MS, q);
        if (s == SEND_LATE) return HANA_ELM_LATE;
        if (s == SEND_OK && e->need_init) return again ? HANA_ELM_LOST : ask(e, q, true);   /* 設定が初期値に戻った */
        if (trial) {                                      /* この書き方を知っているか */
            if (s == SEND_LOST) return HANA_ELM_LOST;
            e->count = s == SEND_OK && frames(e, q->rx) == 1 && !hana_elm_refusal(e, q->rx) && cut_short(e, q->rx, 1) ? 1 : 2;
            e->io.sleep_ms(e->io.ctx, 120);               /* 残りの枠が流れ終わるのを待って、ふつうに聞き直す */
            continue;
        }
        if (s == SEND_OK) {
            bool here = any(e->buf, t_frame, q->rx), asked = e->flow == q->w.tx || (q->w.wide && e->plain);      /* asked: the adapter knows where to ask for the rest */
            if (want ? !here || cut_short(e, q->rx, want) : here && !again && !asked && cut_short(e, q->rx, frames(e, q->rx))) {
                /* 答えが前と違う長さ。枠の数を忘れて聞き直す（続きを求める宛先も、そろえ直される） */
                if (want && any(e->buf, t_is, "?")) e->count = 2;
                bool silent = any(e->buf, t_silent, NULL);
                if (here) e->io.sleep_ms(e->io.ctx, 120);
                if (!silent) {
                    e->seen[q->key & (HANA_ELM_SEEN - 1)] = 0;
                    return again ? HANA_ELM_TROUBLE : ask(e, q, true);
                }
            }
        }
        /* 電波が混んで返事の一部が落ちると、終わりの > が来ない。1 回だけ聞き直す（遅れた分は send_cmd が捨てる） */
        if (s == SEND_TIMEOUT && attempt == 0) continue;
        if (s != SEND_OK) return HANA_ELM_LOST;
        if (any(e->buf, t_frame, q->rx)) {
            int k = promised(e, q->rx);
            if (!hana_elm_refusal(e, q->rx)) e->seen[q->key & (HANA_ELM_SEEN - 1)] = (q->key & ~255u) | (k < 16 ? (uint32_t)k : 0);
            e->odd = 0;
            e->heard = true;
            return HANA_ELM_OK;
        }
        if (any(e->buf, t_silent, NULL)) { e->odd = 0; e->looked = 0; if (e->slow_bus && !e->heard && e->deaf && any(e->buf, t_is, "CAN ERROR")) e->deaf(e->io.ctx); return HANA_ELM_SILENT; }      /* silent: whatever the last look at the car has shown may be over */
        if (attempt == 0) {
            e->io.sleep_ms(e->io.ctx, 300);
            continue;
        }
        if (++e->odd % 4 == 0) e->need_init = true;        /* it keeps talking nonsense: set it up afresh before the next question, and give it up after three times */
        return e->odd < 12 ? HANA_ELM_TROUBLE : HANA_ELM_LOST;
    }
}

/* Brakes, steering, a number nobody has tried, trouble codes: first the car is asked whether it stands, then the question has to be out a moment later. Much can come in between: an answer that gets lost, an adapter
 * that takes an address only the fifth time or has to be set up afresh. That takes seconds, and the driver leaves meanwhile. Then the question isn't sent, and the car is asked again.
 * For a computer that may be asked on the road, a look that still holds is enough; for the others there is one right before every question */
static hana_elm_result_t standing(hana_elm_t *e, ask_t *q) {
    char tx[9];
    snprintf(tx, sizeof(tx), q->w.wide ? "%08X" : "%03X", (unsigned)q->w.tx);
    const hana_ecu_t *who = hana_ecu(tx);
    bool road = who && hana_ecu_free(who);
    q->hold = road && !e->strange ? LOOK_HANA_MS : LOOK_MS;
    for (int i = 0; i < 3; i++) {
        hana_elm_result_t r = HANA_ELM_OK;
        if (i || !road || !e->looked || now(e) >= e->looked + q->hold) {
            e->looked = 0;
            if (!e->stands || !e->stands(e, &r)) return r == HANA_ELM_LOST || r == HANA_ELM_UNSUPPORTED ? r : HANA_ELM_KEPT;
            e->looked = now(e);
        }
        r = ask(e, q, false);
        if (r != HANA_ELM_LATE) return r;
    }
    return HANA_ELM_TROUBLE;
}
/* every question comes through here: the gate (what), then may() (when) */
static hana_elm_result_t watched(hana_elm_t *e, const hana_req_t *q, hana_ask_t how) {
    hana_wire_t w;
    hana_may_t may = !hana_wire(q, &w) ? HANA_MAY_NOT : e->may ? e->may(e->io.ctx, q, how) : HANA_MAY;
    if (may == HANA_MAY_NOT) return HANA_ELM_KEPT;
    ask_t a = question(&w);
    hana_elm_result_t r = may == HANA_MAY_PARKED ? standing(e, &a) : ask(e, &a, false);
    if (!e->said || e->asking || (r != HANA_ELM_OK && r != HANA_ELM_SILENT)) return r;
    hana_said_t said = hana_said(r == HANA_ELM_OK ? hana_elm_refusal(e, a.rx) : 0, r == HANA_ELM_SILENT);
    if (how == HANA_ASK_BEAT && said == HANA_SAID_SILENT) return r;      /* the car may be off: beat() */
    if (said == HANA_SAID_ANSWER || said == HANA_SAID_NO) { e->said(e->io.ctx, e, q, said); return r; }
    char keep[160];                                         /* the caller still wants to read why. A control question would overwrite it */
    snprintf(keep, sizeof(keep), "%.*s", (int)sizeof(keep) - 1, e->buf);
    e->asking = true;
    e->said(e->io.ctx, e, q, said);
    e->asking = false;
    strcpy(e->buf, keep);
    return r;
}
hana_elm_result_t hana_elm_ask(hana_elm_t *e, const hana_req_t *q) { return watched(e, q, HANA_ASK_OTHER); }
bool hana_elm_official(const char *tx, const char *rx) {
    hana_wire_t w;
    return hana_address(tx, rx, &w) && (w.wide ? w.tx == 0x18DA10F1 : w.tx >= 0x7E0 && w.tx <= 0x7E7);
}
hana_elm_result_t hana_elm_codes(hana_elm_t *e, const char *tx, const char *rx, uint32_t how) {
    hana_wire_t w;
    if (!hana_address(tx, rx, &w) || (how != HANA_CODES && !((how == HANA_CODES_LAW || how == HANA_CODES_SOON) && hana_elm_official(tx, rx)))) return HANA_ELM_KEPT;
    w.number = how;                                         /* これだけは決まった文字。消す命令（14・04）を送る所は、どこにも無い */
    w.digits = how == HANA_CODES ? 6 : 2;
    ask_t q = question(&w);
    hana_elm_result_t r = standing(e, &q);
    if (r != HANA_ELM_OK || hana_elm_refusal(e, q.rx) != 0x78) return r;
    q.slow = true;                                          /* 「待って」とだけ答えて、本当の答えが遅れる装置がある（エアバッグで 1.7 秒）。待つ時間を 1 秒に延ばして、もう 1 度 */
    return standing(e, &q);
}

hana_elm_result_t hana_elm_voltage(hana_elm_t *e, double *volts) {
    if (e->need_init) {
        hana_elm_result_t r = init(e);
        if (r != HANA_ELM_OK) return r;
    }
    if (send_cmd(e, "ATRV", REPLY_MS) != SEND_OK) return HANA_ELM_LOST;
    char *end;
    double v = strtod(e->buf, &end);
    if (end == e->buf || *end != 'V' || v < 6 || v > 18) return HANA_ELM_TROUBLE;
    *volts = v;
    return HANA_ELM_OK;
}

hana_poll_t hana_elm_poll(hana_elm_t *e, hana_group_t group, bool probe, hana_values_t *v) {
    hana_poll_t out = {0};
    size_t count;
    const hana_req_t *q = hana_group(group, &count);
    const hana_sig_t *far = hana_pack()->role[ROLE_RANGE];
    hana_req_t spare;
    const char *mute = NULL;            /* a proven car: the computer that was silent when the car was asked whether it is awake */
    int asked = 0, quiet = 0;
    for (size_t i = 0; i <= count && !(e->once && out.answered); i++) {
        uint8_t d[400];   /* いちばん長い 2161 が 331 */
        int n = -1;
        /* nothing of the round could be asked: is the car awake at all? */
        if (i == count && (!probe || asked || !e->spare || !e->spare(e->io.ctx, &spare))) break;
        const hana_req_t *x = i < count ? &q[i] : &spare;
        bool range = far && strcmp(x->req, far->req) == 0 && strcmp(x->tx, far->ecu) == 0, beat = probe && !out.answered;
        hana_ask_t how = beat ? HANA_ASK_BEAT : HANA_ASK_ROUND;
        if (beat && mute && strcmp(x->tx, mute) == 0) continue;
        /* before a wait that would be for nothing. watched() looks again. The round never asks what needs a car that stands, but for its first question at a bus speed that nobody has understood yet */
        hana_may_t may = e->may ? e->may(e->io.ctx, x, how) : HANA_MAY;
        if (may != HANA_MAY && !(beat && may == HANA_MAY_PARKED)) continue;
        hana_elm_result_t before = out.last;
        /* 枠が欠けたら 1 回だけ読み直す。航続可能距離はときどき 0 が返るので 2 回まで */
        for (int tries = 0; tries < (range ? 3 : 2); tries++) {
            if (e->io.yield) e->io.yield(e->io.ctx);
            out.last = watched(e, x, how);
            if (out.last == HANA_ELM_LOST || out.last == HANA_ELM_UNSUPPORTED) return out;
            if (out.last != HANA_ELM_OK) break;
            n = hana_payload(x->req, x->rx, e->buf, d, sizeof(d));
            if ((n > 0 && !(range && n >= 2 && !d[0] && !d[1])) || n == HANA_PRIVATE) break;
        }
        if (n == HANA_PRIVATE && e->answer) e->answer(e->io.ctx, x, NULL, n);
        if (out.last == HANA_ELM_KEPT) { out.last = before; continue; }
        asked++;
        if (beat && out.last == HANA_ELM_SILENT) {            /* OFF の車を何度も起こさない */
            quiet++;
            if (e->strange) continue;                         /* another car: perhaps only this computer is silent */
            if (!e->awake || mute) break;
            mute = x->tx;                                     /* a proven car, too, if it has just been awake: then one more question goes to another computer, or a drive would end because the battery's has fallen ill */
            continue;
        }
        if (beat && out.last == HANA_ELM_OK && e->beat) e->beat(e->io.ctx, true);
        if (n > 0) {
            hana_decode(v, x, d, (size_t)n);
            if (e->answer) e->answer(e->io.ctx, x, d, n);
            out.answered++;
        }
    }
    out.silent = probe && !out.answered && quiet;
    out.idle = probe && !asked;
    if (probe) e->awake = out.answered > 0;
    if (out.silent && e->beat) e->beat(e->io.ctx, false);
    return out;
}
