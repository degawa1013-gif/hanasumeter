/* SPDX-License-Identifier: MIT */
#include "hana_ble.h"

#include <ctype.h>
#include <string.h>

#include "ble_server.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/stream_buffer.h"
#include "freertos/task.h"
#include "host/ble_gap.h"
#include "host/ble_gatt.h"
#include "host/ble_hs.h"
#include "host/ble_uuid.h"
#include "hana.h"
#include "nvs.h"

static const char *TAG = "hana.ble";

typedef struct {
    ble_uuid_any_t svc, rx, tx;
    const char *name;
} profile_t;

#define U16(v) {.u16 = BLE_UUID16_INIT(v)}
#define U128(...) {.u128 = BLE_UUID128_INIT(__VA_ARGS__)}
static const profile_t PROFILES[] = {
    {U16(0xFFF0), U16(0xFFF1), U16(0xFFF2), "FFF0"},
    {U16(0x18F0), U16(0x2AF0), U16(0x2AF1), "18F0"},
    {U16(0xFFE0), U16(0xFFE1), U16(0xFFE1), "FFE0"},
    /* e7810a71-73ae-499d-8c15-faa9aef0c3f2 / bef8d6c9-9c21-4c9e-b632-bd58c1009f9f */
    {U128(0xf2, 0xc3, 0xf0, 0xae, 0xa9, 0xfa, 0x15, 0x8c, 0x9d, 0x49, 0xae, 0x73, 0x71, 0x0a, 0x81, 0xe7),
     U128(0x9f, 0x9f, 0x00, 0xc1, 0x58, 0xbd, 0x32, 0xb6, 0x9e, 0x4c, 0x21, 0x9c, 0xc9, 0xd6, 0xf8, 0xbe),
     U128(0x9f, 0x9f, 0x00, 0xc1, 0x58, 0xbd, 0x32, 0xb6, 0x9e, 0x4c, 0x21, 0x9c, 0xc9, 0xd6, 0xf8, 0xbe), "Vgate"},
};
#define FAKE_NAME "FAKE-OBD"
static const char *const NAMES[] = {"obd", "vlink", "vgate", "veepeak", "carista", "viecar", "kiwi", "elm327"};

typedef struct { ble_addr_t addr; char name[32]; int8_t rssi; bool found; } peer_t;

static StreamBufferHandle_t s_rx;
static SemaphoreHandle_t s_step;   /* 進行中の手順が終わった合図 */
static volatile int s_status;
static volatile uint16_t s_conn = BLE_HS_CONN_HANDLE_NONE;
static uint16_t s_svc_start, s_svc_end, s_rx_h, s_tx_h, s_rx_end, s_cccd;
static uint8_t s_tx_props;
static peer_t s_peer;
static const profile_t *s_profile;
static volatile hana_quiet_t s_quiet;   /* 会話中か */
/* アダプタとの通信の間隔（1.25 ms 単位）。要求 1 つに 2〜3 回の順番待ちがあるので、読める数はほぼこれで決まる（偽の車で、50 ms なら毎秒 4、15 ms なら毎秒 11）。
 * 短いと切れてしまうアダプタなら、ゆっくりに戻す */
#define PACE_FAST 12
#define PACE_SLOW 40
static uint16_t s_pace = PACE_FAST;
static int64_t s_since;              /* つながった時刻（us） */
static int s_short;                  /* 続けて、つながって 1 分以内に切れたか、使い始められなかった回数 */
/* 会話の間の間隔（1.25 ms 単位）。断るアダプタには、次の短いほうを頼む。4 つとも断られたら、そのまま（会話はできる。声が途切れやすくなるだけ） */
static const uint16_t REST[] = {400, 160, 80, 40};
enum { RESTS = sizeof(REST) / sizeof(REST[0]) };
static volatile uint8_t s_rest;
static volatile uint16_t s_is;       /* the interval the adapter was asked for last, and has not refused */
static uint16_t s_was;               /* the one before it: a refusal changes nothing */
static volatile bool s_refused;
/* The slow pace is not for ever. On 26 December 2026 three short links before the start (each closed by the gadget itself) left it at half speed for the whole day. After ten quiet minutes the fast
 * pace is tried again on the same link; every time it doesn't work (the link breaks, or the adapter says no), twice as long is waited. Once it has worked for half an hour, that is forgotten */
static int64_t s_slow_until, s_fast; /* us: until then / since the last change to the fast pace */
static int s_slow_min = 10;
static volatile int s_noes;          /* how often in a row it has refused the fast pace */
static void slower(const char *why) {
    s_pace = PACE_SLOW;
    s_slow_until = esp_timer_get_time() + s_slow_min * 60000000LL;
    if (s_slow_min < 160) s_slow_min *= 2;
    ESP_LOGW(TAG, "%s: going slower", why);
    hana_event("%s: going slower", why);
}
static void broke(void) { if (++s_short >= 3 && s_pace != PACE_SLOW) slower("the adapter link keeps breaking"); }
static volatile int s_need;          /* requests of Muse that wait for an answer of the car */
static volatile int64_t s_lost;      /* us: when the last link that was in use ended. 0: there was none yet */
/* アダプタとの通信を控えるか。控えるのは、声が流れている間だけ。Muse が考えている間（声はもう送り終え、返事はまだ）は、電波は空いているので読み続ける（2026-12-26 の旅では、
 * 会話のために 451 分のうち 80 分読めず、その 3 分の 1 ほどが、考えているのを待つ時間だった）。声で頼まれた診断も、この間に進む */
static bool relaxed(void) { return s_quiet == HANA_QUIET_SOUND; }

static void step(int status) { s_status = status; xSemaphoreGive(s_step); }
static int wait_step(int ms) { return xSemaphoreTake(s_step, pdMS_TO_TICKS(ms)) == pdTRUE ? s_status : BLE_HS_ETIMEOUT; }

bool hana_ble_start(void) {
    s_rx = xStreamBufferCreate(4096, 1);
    s_step = xSemaphoreCreateBinary();
    return s_rx && s_step;
}
bool hana_ble_ready(void) { return ble_server_is_synced(); }
bool hana_ble_connected(void) { return s_conn != BLE_HS_CONN_HANDLE_NONE; }
int hana_ble_interval_ms(void) { struct ble_gap_conn_desc d; return hana_ble_connected() && ble_gap_conn_find(s_conn, &d) == 0 ? d.conn_itvl * 5 / 4 : 0; }
const char *hana_ble_name(void) { return s_peer.name; }

static bool saved_peer(peer_t *p) {
    if (hana_rehearsal()) return false;
    nvs_handle_t h;
    if (nvs_open(HANA_NVS, NVS_READONLY, &h) != ESP_OK) return false;
    size_t n = sizeof(p->addr), m = sizeof(p->name);
    bool ok = nvs_get_blob(h, "obd_addr", &p->addr, &n) == ESP_OK && n == sizeof(p->addr);
    if (ok && nvs_get_str(h, "obd_name", p->name, &m) != ESP_OK) strcpy(p->name, "OBD");
    nvs_close(h);
    return ok;
}

void hana_ble_remember(void) {
    if (hana_rehearsal()) return;
    peer_t old = {0};
    if (saved_peer(&old) && ble_addr_cmp(&old.addr, &s_peer.addr) == 0) return;      /* another one says nothing about the car: that shows itself after every connection (hana_all_meet) */
    nvs_handle_t h;
    if (nvs_open(HANA_NVS, NVS_READWRITE, &h) != ESP_OK) return;
    nvs_set_blob(h, "obd_addr", &s_peer.addr, sizeof(s_peer.addr));
    nvs_set_str(h, "obd_name", s_peer.name);
    nvs_commit(h);
    nvs_close(h);
}

void hana_ble_forget(void) {
    if (hana_rehearsal()) return;
    nvs_handle_t h;
    if (nvs_open(HANA_NVS, NVS_READWRITE, &h) != ESP_OK) return;
    nvs_erase_key(h, "obd_addr");
    nvs_commit(h);
    nvs_close(h);
}

static bool looks_like_obd(const char *name) {
    bool fake = strcmp(name, FAKE_NAME) == 0;
    if (fake || hana_rehearsal()) return fake && hana_rehearsal();
    char low[32];
    size_t i = 0;
    for (; name[i] && i < sizeof(low) - 1; i++) low[i] = (char)tolower((unsigned char)name[i]);
    low[i] = 0;
    for (size_t k = 0; k < sizeof(NAMES) / sizeof(NAMES[0]); k++) if (strstr(low, NAMES[k])) return true;
    return false;
}

static int on_gap(struct ble_gap_event *ev, void *arg) {
    switch (ev->type) {
    case BLE_GAP_EVENT_DISC: {
        peer_t *best = arg;
        struct ble_hs_adv_fields f;
        if (ble_hs_adv_parse_fields(&f, ev->disc.data, ev->disc.length_data) != 0 || !f.name) return 0;
        char name[32];
        size_t n = f.name_len < sizeof(name) - 1 ? f.name_len : sizeof(name) - 1;
        memcpy(name, f.name, n);
        name[n] = 0;
        if (!looks_like_obd(name) || (best->found && best->rssi >= ev->disc.rssi)) return 0;
        best->addr = ev->disc.addr;
        best->rssi = ev->disc.rssi;
        best->found = true;
        memcpy(best->name, name, sizeof(name));
        return 0;
    }
    case BLE_GAP_EVENT_DISC_COMPLETE:
        step(0);
        return 0;
    case BLE_GAP_EVENT_CONNECT:
        if (ev->connect.status == 0) { s_rest = 0; s_refused = false; s_is = s_pace; s_conn = ev->connect.conn_handle; }
        step(ev->connect.status);
        return 0;
    case BLE_GAP_EVENT_CONN_UPDATE: {
        struct ble_gap_conn_desc d;
        if (ble_gap_conn_find(ev->conn_update.conn_handle, &d) == 0) ESP_LOGI(TAG, "adapter interval %d ms (%d)", d.conn_itvl * 5 / 4, ev->conn_update.status);
        if (ev->conn_update.status) s_refused = true; else s_noes = 0;
        return 0;
    }
    case BLE_GAP_EVENT_DISCONNECT:
        ESP_LOGI(TAG, "disconnected (0x%x)", ev->disconnect.reason);
        if (s_since) hana_event("adapter link lost (0x%x) after %d s", ev->disconnect.reason, (int)((esp_timer_get_time() - s_since) / 1000000));
        else hana_event("the adapter link broke while connecting (0x%x)", ev->disconnect.reason);
        if (s_since) { s_lost = esp_timer_get_time(); if (s_lost - s_since > 60000000) s_short = 0; else broke(); }
        s_since = 0;
        s_conn = BLE_HS_CONN_HANDLE_NONE;
        step(BLE_HS_ENOTCONN);
        return 0;
    case BLE_GAP_EVENT_NOTIFY_RX:
        if (ev->notify_rx.conn_handle == s_conn && ev->notify_rx.attr_handle == s_rx_h) {
            for (struct os_mbuf *m = ev->notify_rx.om; m; m = SLIST_NEXT(m, om_next)) xStreamBufferSend(s_rx, m->om_data, m->om_len, 0);
        }
        return 0;
    default:
        return 0;
    }
}

static int on_svc(uint16_t conn, const struct ble_gatt_error *e, const struct ble_gatt_svc *svc, void *arg) {
    (void)conn; (void)arg;
    if (e->status == 0) { s_svc_start = svc->start_handle; s_svc_end = svc->end_handle; }
    else step(e->status == BLE_HS_EDONE ? 0 : e->status);
    return 0;
}

static int on_chr(uint16_t conn, const struct ble_gatt_error *e, const struct ble_gatt_chr *chr, void *arg) {
    (void)conn;
    const profile_t *p = arg;
    if (e->status != 0) { step(e->status == BLE_HS_EDONE ? 0 : e->status); return 0; }
    if (s_rx_h && chr->def_handle > s_rx_h && chr->def_handle - 1 < s_rx_end) s_rx_end = chr->def_handle - 1;
    if (ble_uuid_cmp(&chr->uuid.u, &p->rx.u) == 0) { s_rx_h = chr->val_handle; s_rx_end = s_svc_end; }
    if (ble_uuid_cmp(&chr->uuid.u, &p->tx.u) == 0) { s_tx_h = chr->val_handle; s_tx_props = chr->properties; }
    return 0;
}

static int on_dsc(uint16_t conn, const struct ble_gatt_error *e, uint16_t chr, const struct ble_gatt_dsc *dsc, void *arg) {
    (void)conn; (void)chr; (void)arg;
    if (e->status != 0) { step(e->status == BLE_HS_EDONE ? 0 : e->status); return 0; }
    if (ble_uuid_u16(&dsc->uuid.u) == 0x2902 && !s_cccd) s_cccd = dsc->handle;
    return 0;
}

static int on_write(uint16_t conn, const struct ble_gatt_error *e, struct ble_gatt_attr *attr, void *arg) {
    (void)conn; (void)attr; (void)arg;
    step(e->status);
    return 0;
}

void hana_ble_disconnect(void) {
    uint16_t c = s_conn;
    if (c == BLE_HS_CONN_HANDLE_NONE) return;
    xSemaphoreTake(s_step, 0);
    if (ble_gap_terminate(c, BLE_ERR_REM_USER_CONN_TERM) == 0) {
        for (int i = 0; i < 30 && hana_ble_connected(); i++) vTaskDelay(pdMS_TO_TICKS(100));
    }
    s_conn = BLE_HS_CONN_HANDLE_NONE;
}

static bool open_profile(void) {
    for (size_t i = 0; i < sizeof(PROFILES) / sizeof(PROFILES[0]) && hana_ble_connected(); i++) {
        const profile_t *p = &PROFILES[i];
        s_svc_start = s_svc_end = s_rx_h = s_tx_h = s_cccd = 0;
        xSemaphoreTake(s_step, 0);
        if (ble_gattc_disc_svc_by_uuid(s_conn, &p->svc.u, on_svc, NULL) != 0 || wait_step(10000) != 0) return false;
        if (!s_svc_start) continue;
        if (ble_gattc_disc_all_chrs(s_conn, s_svc_start, s_svc_end, on_chr, (void *)p) != 0 || wait_step(10000) != 0) return false;
        if (!s_rx_h || !s_tx_h) continue;
        if (s_rx_end > s_rx_h) {
            if (ble_gattc_disc_all_dscs(s_conn, s_rx_h, s_rx_end, on_dsc, NULL) != 0 || wait_step(10000) != 0) return false;
        }
        const uint8_t on[2] = {1, 0};
        uint16_t cccd = s_cccd ? s_cccd : s_rx_h + 1;
        if (ble_gattc_write_flat(s_conn, cccd, on, sizeof(on), on_write, NULL) != 0 || wait_step(5000) != 0) return false;
        s_profile = p;
        return true;
    }
    return false;
}

static bool try_peer(const peer_t *p, int ms) {
    uint8_t own;
    if (ble_hs_id_infer_auto(0, &own) != 0) return false;
    s_peer = *p;
    hana_adapter_target(p->name, p->found);
    xStreamBufferReset(s_rx);
    xSemaphoreTake(s_step, 0);
    /* 探す電波は 3 割だけ（残りはスマホや Wi-Fi に回す） */
    const struct ble_gap_conn_params cp = {
        .scan_itvl = 160, .scan_window = 48, .itvl_min = s_pace, .itvl_max = s_pace, .latency = 0, .supervision_timeout = 400,
    };
    int rc = ble_gap_connect(own, &p->addr, ms, &cp, on_gap, NULL);
    if (rc != 0) {
        ESP_LOGW(TAG, "connect: %d", rc);
        return false;
    }
    if (wait_step(ms + 2000) != 0 || !hana_ble_connected()) return false;
    if (!open_profile()) {
        ESP_LOGW(TAG, "%s: no usable service", p->name);
        broke();
        hana_ble_disconnect();
        return false;
    }
    struct ble_gap_conn_desc d = {0};
    ble_gap_conn_find(s_conn, &d);
    s_since = esp_timer_get_time();
    ESP_LOGI(TAG, "connected: %s, service %s, interval %d ms", p->name, s_profile->name, d.conn_itvl * 5 / 4);
    hana_event("adapter connected, every %d ms, %d dBm", d.conn_itvl * 5 / 4, p->rssi);
    return true;
}

static bool connect_any(void) {
    peer_t p = {0};
    if (saved_peer(&p)) return try_peer(&p, 6000);

    uint8_t own;
    if (ble_hs_id_infer_auto(0, &own) != 0) return false;
    /* 1/3 だけ聞く（残りは Wi-Fi に回す）。 */
    struct ble_gap_disc_params d = {.itvl = 0xF0, .window = 0x50, .passive = 0, .filter_duplicates = 0};
    xSemaphoreTake(s_step, 0);
    if (ble_gap_disc(own, 6000, &d, on_gap, &p) != 0) return false;
    if (wait_step(8000) != 0) ble_gap_disc_cancel();
    if (!p.found) return false;
    ESP_LOGI(TAG, "found: %s (%d dBm)", p.name, p.rssi);
    return try_peer(&p, 8000);
}

/* つなぎに行くのと、iPhone がつなぎに来るのが重なると、ESP32 の BLE 部品が落ちる（r_llc_start の assert）。
 * 自分が動く間は、来るほうの受け付けを止める。すでにある接続はそのまま。 */
bool hana_ble_connect(void) {
    if (hana_ble_connected()) hana_ble_disconnect();
    /* 声が流れている間は探さない。Muse が考えている間に探すのは、会話の途中で切れたばかりのリンクと、Muse の頼みが車を待っているときだけ。
     * ずっと居ないアダプタ（家の中など）を探すと、探す電波（6 秒、3 割）が返事の声に重なる */
    if (relaxed() || (s_quiet == HANA_QUIET_THINKING && s_need <= 0 && !(s_lost && esp_timer_get_time() - s_lost < 120000000))) return false;
    ble_server_set_quiet(true);
    vTaskDelay(pdMS_TO_TICKS(300));   /* 始まりかけの接続が済むのを待つ */
    bool ok = connect_any();
    ble_server_set_quiet(false);
    return ok;
}

/* iPhone への送信と重なると、BLE の部品の入れ物（mbuf）が一時的に足りなくなり、書き込みが断られる（実車で 2026-12-25）。
 * 切れたわけではないので、少し待って書き直す。 */
static int io_write(void *ctx, const char *data, size_t len, int64_t before) {
    (void)ctx;
    for (size_t i = 0; i < len; i += 20) {   /* BLE の既定の大きさ */
        uint16_t n = len - i < 20 ? len - i : 20;
        bool answer = s_tx_props & BLE_GATT_CHR_PROP_WRITE;
        int rc = 0, waited = 0;
        for (;; waited += 5) {                 /* 記録をスマホへ送っている間は、送信の入れ物を取り合う（長い送信の最中で 0.4 秒、最長 2 秒）。こまめに聞いて、空いたらすぐ取る。
                                                * スマホとの道が詰まっても、切れたと決めるのは 8 秒待ってから（つなぎ直すと 10〜20 秒読めない） */
            if (!hana_ble_connected()) return -1;
            if (before && esp_timer_get_time() / 1000 >= before) return 0;      /* a question to the brakes may not wait here until the driver has left (one is shorter than a piece: nothing of it is out yet) */
            if (answer) { xSemaphoreTake(s_step, 0); rc = ble_gattc_write_flat(s_conn, s_tx_h, data + i, n, on_write, NULL); }
            else rc = ble_gattc_write_no_rsp_flat(s_conn, s_tx_h, data + i, n);
            if ((rc != BLE_HS_ENOMEM && rc != BLE_HS_EBUSY && rc != BLE_HS_ESTALLED && rc != BLE_HS_EAGAIN) || waited >= 8000) break;
            vTaskDelay(pdMS_TO_TICKS(5));
        }
        int done = rc == 0 && answer ? wait_step(4000) : 0;
        if (waited >= 200) ESP_LOGW(TAG, "waited %d ms to write", waited);
        if (rc || done) { ESP_LOGW(TAG, "write failed: %d, %d", rc, done); hana_event("writing to the adapter failed: %d %d", rc, done); return -1; }
    }
    return 1;
}
static int io_read(void *ctx, char *buf, size_t cap, int ms) {
    (void)ctx;
    /* 切断に早く気づくよう、短く区切って待つ */
    for (;;) {
        int slice = ms > 200 ? 200 : ms;
        size_t n = xStreamBufferReceive(s_rx, buf, cap, pdMS_TO_TICKS(slice));
        if (n) return (int)n;
        if (!hana_ble_connected()) return -1;
        ms -= slice;
        if (ms <= 0) return 0;
    }
}
static int64_t io_now(void *ctx) { (void)ctx; return esp_timer_get_time() / 1000; }
static void io_sleep(void *ctx, int ms) { (void)ctx; vTaskDelay(pdMS_TO_TICKS(ms)); }

static bool s_drop;
void hana_ble_talk_drop(bool on) { s_drop = on; }
void hana_ble_relax(hana_quiet_t q) { s_quiet = q; }
bool hana_ble_talking(void) { return s_quiet != HANA_QUIET_NO; }
void hana_ble_need(bool on) { __atomic_add_fetch(&s_need, on ? 1 : -1, __ATOMIC_SEQ_CST); }

/* 望みと実際が違えば合わせる。断られることがあるので、通るまで呼び続ける（Bluetooth 版は会話のタスクから、Wi-Fi 版は hana_house から） */
void hana_ble_relax_poll(void) {
    static int64_t next;
    int64_t t = esp_timer_get_time();
    uint16_t c = s_conn;
    if (c == BLE_HS_CONN_HANDLE_NONE) return;
    bool on = relaxed();
    if (s_refused) {                         /* 何も変わっていない: 休みなら次に短い間隔を、いつもの間隔なら同じものを、もう一度頼む */
        s_refused = false;
        bool rest = s_is != PACE_FAST && s_is != s_pace;
        s_is = s_was;
        if (rest) s_rest += s_rest < RESTS;
        else if (s_pace == PACE_FAST && ++s_noes >= 2) { s_noes = 0; slower("the adapter refuses the fast pace"); }
        next = t + (on ? 100000 : 1000000);
    }
    if (s_drop && on) { ble_gap_terminate(c, BLE_ERR_REM_USER_CONN_TERM); return; }
    if (!on && s_since && t - s_since > 60000000) {
        if (s_pace == PACE_SLOW && t > s_slow_until) { s_pace = PACE_FAST; s_fast = t; s_short = s_noes = 0; hana_event("the adapter link has been quiet: trying the fast pace again"); }
        else if (s_pace == PACE_FAST && t - s_since > 1800000000 && t - s_fast > 1800000000) s_slow_min = 10;
    }
    uint16_t want = !on ? s_pace : s_rest < RESTS ? REST[s_rest] : s_is;
    if (want == s_is || t < next) return;
    next = t + 150000;
    const struct ble_gap_upd_params p = {   /* 会話中は 0.5 秒に 1 回だけ、つながっている合図をする */
        .itvl_min = on ? want - 16 : want, .itvl_max = want, .latency = 0, .supervision_timeout = on ? 600 : 400,
    };
    uint16_t is = s_is;
    s_is = want;                             /* 先に書く: 断りは、すぐ別のタスクから届く */
    s_was = is;
    int rc = ble_gap_update_params(c, &p);
    if (rc) s_is = is;                       /* EALREADY: 前の頼みがまだ途中。次の回に、もう一度 */
    ESP_LOGI(TAG, "adapter link %s (%d ms): %d", on ? "quiet" : "normal", want * 5 / 4, rc);
}
/* 会話が終わるまで、車への次の要求を待つ（長くても 90 秒）。 */
static void io_yield(void *ctx) {
    (void)ctx;
    for (int i = 0; relaxed() && i < 900 && hana_ble_connected(); i++) vTaskDelay(pdMS_TO_TICKS(100));
}

#if HANA_BENCH
int hana_ble_pace(int units) {          /* 試験用: アダプタとの通信の間隔（1.25 ms 単位）を変えてみる */
    const struct ble_gap_upd_params p = {.itvl_min = (uint16_t)units, .itvl_max = (uint16_t)units, .latency = 0, .supervision_timeout = 400};
    return ble_gap_update_params(s_conn, &p);
}
#endif

hana_elm_io_t hana_ble_io(void) {
    return (hana_elm_io_t){.write = io_write, .read = io_read, .now_ms = io_now, .sleep_ms = io_sleep, .yield = io_yield};
}
