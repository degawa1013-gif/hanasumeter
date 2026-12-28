/* SPDX-License-Identifier: MIT
 * The simulated car (test/car/sim.c), but with the gadget's real link to the adapter: components/hana/hana_ble.c on top of a small stand-in for the Bluetooth host. Calls and units as in NimBLE.
 * REFUSE_BELOW=12, REFUSE_ABOVE=160: the adapter refuses intervals (in 1.25 ms) from there on. Leaves paces.txt: second, interval in ms, what happened. test_car.py: Link */
#define hana_ble_interval_ms sim_interval_ms
#define hana_ble_start sim_start
#define hana_ble_ready sim_ready
#define hana_ble_connected sim_connected
#define hana_ble_connect sim_connect
#define hana_ble_disconnect sim_disconnect
#define hana_ble_forget sim_forget
#define hana_ble_remember sim_remember
#define hana_ble_talk_drop sim_talk_drop
#define hana_ble_talking sim_talking
#define hana_ble_need sim_need
#define hana_ble_io sim_io
#include "../sim.c"
#undef hana_ble_interval_ms
#undef hana_ble_start
#undef hana_ble_ready
#undef hana_ble_connected
#undef hana_ble_connect
#undef hana_ble_disconnect
#undef hana_ble_forget
#undef hana_ble_remember
#undef hana_ble_talk_drop
#undef hana_ble_talking
#undef hana_ble_need
#undef hana_ble_io
void hana_ble_relax(hana_quiet_t q);
void hana_ble_relax_poll(void);

#include "ble_server.h"
#include "freertos/stream_buffer.h"
#include "host/ble_gap.h"
#include "host/ble_gatt.h"

struct sbuf { size_t cap, n; uint8_t *b; };
StreamBufferHandle_t xStreamBufferCreate(size_t n, size_t t) { (void)t; struct sbuf *s = calloc(1, sizeof(*s)); s->cap = n; s->b = malloc(n); return s; }
size_t xStreamBufferSend(StreamBufferHandle_t s, const void *d, size_t n, TickType_t t) {
    (void)t;
    if (n > s->cap - s->n) n = s->cap - s->n;
    memcpy(s->b + s->n, d, n);
    s->n += n;
    wake_on(s);
    return n;
}
size_t xStreamBufferReceive(StreamBufferHandle_t s, void *d, size_t cap, TickType_t t) {
    int64_t end = dl(t);
    while (!s->n) { if (sim_us >= end) return 0; block(end, s); }
    size_t k = s->n < cap ? s->n : cap;
    memcpy(d, s->b, k);
    memmove(s->b, s->b + k, s->n -= k);
    return k;
}
int xStreamBufferReset(StreamBufferHandle_t s) { s->n = 0; return 1; }

bool ble_server_is_synced(void) { return true; }
void ble_server_set_quiet(bool on) { (void)on; }
int ble_hs_id_infer_auto(int p, uint8_t *o) { (void)p; *o = 0; return 0; }
int ble_hs_adv_parse_fields(struct ble_hs_adv_fields *f, const uint8_t *d, uint8_t n) { f->name = d; f->name_len = n; return 0; }

/* what happens later, on the host's own task */
enum { CONNECTED = 1, GONE, UPDATED, FOUND, SVC, CHR, DSC, WROTE };
typedef struct { int64_t at; int what, a; } later_t;
static later_t L[64];
static int nl;
static void later(int wait_ms, int what, int a) { if (nl == 64) abort(); L[nl++] = (later_t){sim_us + (int64_t)wait_ms * 1000, what, a}; }

enum { RX = 12, TX = 15 };
static uint16_t H = BLE_HS_CONN_HANDLE_NONE, itvl, next_itvl;
static bool updating, there;
static ble_gap_event_fn *gap, *scan;
static void *scan_arg, *svc_cb, *chr_cb, *dsc_cb, *wr_cb, *svc_arg, *chr_arg, *dsc_arg;
static int limit(const char *k) { const char *v = getenv(k); return v ? atoi(v) : 0; }
static void log_pace(double interval, const char *what) {
    static FILE *f;
    if (!f) f = fopen("paces.txt", "w");
    fprintf(f, "%.2f %.1f %s\n", sim_us / 1e6, interval, what);
    fflush(f);
}
static void pace_is(uint16_t u, const char *why) { itvl = u; lat_ms = (int)(u * 1.25 * 2.5); log_pace(u * 1.25, why); }
static void gone(int why) {
    if (H == BLE_HS_CONN_HANDLE_NONE) return;
    H = BLE_HS_CONN_HANDLE_NONE;
    conn = updating = false;
    log_pace(0, "gone");
    struct ble_gap_event e = {.type = BLE_GAP_EVENT_DISCONNECT};
    e.disconnect.reason = why;
    gap(&e, NULL);
}
static void happens(later_t l) {
    struct ble_gap_event e = {0};
    const struct ble_gatt_error ok = {0}, done = {.status = BLE_HS_EDONE};
    switch (l.what) {
    case CONNECTED:
        e.type = BLE_GAP_EVENT_CONNECT;
        e.connect.status = link_up && there ? 0 : BLE_HS_ETIMEOUT;
        e.connect.conn_handle = 1;
        if (link_up && there) { H = 1; conn = true; qn = qh = inn = 0; pace_is((uint16_t)l.a, "connected"); }
        gap(&e, NULL);
        break;
    case GONE: gone(l.a); break;
    case UPDATED:
        if (H == BLE_HS_CONN_HANDLE_NONE) break;
        updating = false;
        e.type = BLE_GAP_EVENT_CONN_UPDATE;
        e.conn_update.conn_handle = 1;
        if (next_itvl <= limit("REFUSE_BELOW") || (limit("REFUSE_ABOVE") && next_itvl >= limit("REFUSE_ABOVE"))) { e.conn_update.status = 0x23b; log_pace(next_itvl * 1.25, "refused"); }
        else pace_is(next_itvl, "updated");
        gap(&e, NULL);
        break;
    case FOUND:
        if (link_up) {
            static const char NAME[] = "OBDII";
            e.type = BLE_GAP_EVENT_DISC;
            e.disc.addr = (ble_addr_t){0, {1, 2, 3, 4, 5, (uint8_t)adapter_id[0]}};
            e.disc.rssi = -60;
            e.disc.data = (const uint8_t *)NAME;
            e.disc.length_data = 5;
            scan(&e, scan_arg);
        }
        e.type = BLE_GAP_EVENT_DISC_COMPLETE;
        scan(&e, scan_arg);
        break;
    case SVC:
        if (l.a) ((ble_gatt_disc_svc_fn *)svc_cb)(1, &ok, &(struct ble_gatt_svc){.start_handle = 10, .end_handle = 20}, svc_arg);
        ((ble_gatt_disc_svc_fn *)svc_cb)(1, &done, NULL, svc_arg);
        break;
    case CHR:
        ((ble_gatt_chr_fn *)chr_cb)(1, &ok, &(struct ble_gatt_chr){.def_handle = RX - 1, .val_handle = RX, .properties = 0x10, .uuid.u16 = BLE_UUID16_INIT(0xFFF1)}, chr_arg);
        ((ble_gatt_chr_fn *)chr_cb)(1, &ok, &(struct ble_gatt_chr){.def_handle = TX - 1, .val_handle = TX, .properties = 0x04, .uuid.u16 = BLE_UUID16_INIT(0xFFF2)}, chr_arg);
        ((ble_gatt_chr_fn *)chr_cb)(1, &done, NULL, chr_arg);
        break;
    case DSC:
        ((ble_gatt_dsc_fn *)dsc_cb)(1, &ok, RX, &(struct ble_gatt_dsc){.handle = RX + 1, .uuid.u16 = BLE_UUID16_INIT(0x2902)}, dsc_arg);
        ((ble_gatt_dsc_fn *)dsc_cb)(1, &done, RX, NULL, dsc_arg);
        break;
    case WROTE: ((ble_gatt_attr_fn *)wr_cb)(1, &ok, NULL, NULL); break;
    }
}
static void nimble(void *x) {
    (void)x;
    int64_t down = 0;
    for (;; vTaskDelay(5)) {
        for (int i = 0; i < nl; i++) if (L[i].at <= sim_us) { later_t l = L[i]; L[i--] = L[--nl]; happens(l); }
        bool on = H != BLE_HS_CONN_HANDLE_NONE;
        if (!on || link_up) down = 0;
        else if (!down) down = sim_us;
        else if (sim_us - down > 4000000) { gone(0x208); down = 0; }        /* the supervision timeout */
        if (on && link_up && qh < qn && Q[qh].at <= sim_us) {
            chunk_t *c = &Q[qh++];
            struct os_mbuf m = {.om_data = (uint8_t *)c->b, .om_len = (uint16_t)c->n};
            struct ble_gap_event e = {.type = BLE_GAP_EVENT_NOTIFY_RX};
            e.notify_rx.om = &m;
            e.notify_rx.attr_handle = RX;
            e.notify_rx.conn_handle = 1;
            gap(&e, NULL);
        }
    }
}

int ble_gap_conn_find(uint16_t h, struct ble_gap_conn_desc *d) { if (h != H || H == BLE_HS_CONN_HANDLE_NONE) return BLE_HS_ENOTCONN; d->conn_itvl = itvl; return 0; }
int ble_gap_connect(uint8_t own, const ble_addr_t *a, int32_t wait, const struct ble_gap_conn_params *p, ble_gap_event_fn *cb, void *arg) {
    (void)own; (void)arg;
    gap = cb;
    there = a->val[5] == (uint8_t)adapter_id[0];             /* the one that was remembered may lie in a drawer */
    if (H != BLE_HS_CONN_HANDLE_NONE) return BLE_HS_EALREADY;
    log_pace(p->itvl_max * 1.25, "looks for it");
    later(link_up && there ? 600 : wait, CONNECTED, p->itvl_max);
    return 0;
}
int ble_gap_terminate(uint16_t h, uint8_t why) { (void)why; if (h != H) return BLE_HS_ENOTCONN; later(100, GONE, 0x216); return 0; }
int ble_gap_update_params(uint16_t h, const struct ble_gap_upd_params *p) {
    if (h != H) return BLE_HS_ENOTCONN;
    if (updating) return BLE_HS_EALREADY;
    updating = true;
    next_itvl = p->itvl_max;
    log_pace(p->itvl_max * 1.25, "asked");
    later((int)(itvl * 1.25 * 8), UPDATED, 0);              /* a change takes effect a few intervals later */
    return 0;
}
int ble_gap_disc(uint8_t own, int32_t wait, const struct ble_gap_disc_params *p, ble_gap_event_fn *cb, void *arg) { (void)own; (void)p; scan = cb; scan_arg = arg; later(wait, FOUND, 0); return 0; }
int ble_gap_disc_cancel(void) { return 0; }
int ble_gattc_disc_svc_by_uuid(uint16_t c, const ble_uuid_t *u, ble_gatt_disc_svc_fn *cb, void *arg) { if (c != H) return BLE_HS_ENOTCONN; svc_cb = cb; svc_arg = arg; later(150, SVC, ble_uuid_u16(u) == 0xFFF0); return 0; }
int ble_gattc_disc_all_chrs(uint16_t c, uint16_t a, uint16_t b, ble_gatt_chr_fn *cb, void *arg) { (void)a; (void)b; if (c != H) return BLE_HS_ENOTCONN; chr_cb = cb; chr_arg = arg; later(150, CHR, 0); return 0; }
int ble_gattc_disc_all_dscs(uint16_t c, uint16_t a, uint16_t b, ble_gatt_dsc_fn *cb, void *arg) { (void)a; (void)b; if (c != H) return BLE_HS_ENOTCONN; dsc_cb = cb; dsc_arg = arg; later(100, DSC, 0); return 0; }
int ble_gattc_write_flat(uint16_t c, uint16_t h, const void *d, uint16_t n, ble_gatt_attr_fn *cb, void *arg) { (void)h; (void)d; (void)n; (void)arg; if (c != H) return BLE_HS_ENOTCONN; wr_cb = cb; later(60, WROTE, 0); return 0; }
int ble_gattc_write_no_rsp_flat(uint16_t c, uint16_t h, const void *d, uint16_t n) { (void)h; if (c != H) return BLE_HS_ENOTCONN; if (radio_full_ms > 0) { radio_full_ms -= 5; return BLE_HS_ENOMEM; } return !link_up || io_write(NULL, d, n, 0) > 0 ? 0 : BLE_HS_ENOTCONN; }

/* hana_voice.c: the task of the talks asks 17 times a second */
static void voice(void *x) { (void)x; for (;; vTaskDelay(60)) { hana_ble_relax(!talking ? HANA_QUIET_NO : thinking ? HANA_QUIET_THINKING : HANA_QUIET_SOUND); hana_ble_relax_poll(); } }
__attribute__((constructor)) static void begin(void) { sim_spawn(nimble, "nimble", NULL, 21); sim_spawn(voice, "voice", NULL, 6); }
