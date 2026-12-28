/* SPDX-License-Identifier: MIT */
#include "hana_gps.h"

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "esp_log.h"
#include "esp_timer.h"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "hana.h"
#include "hana_collect.h"
#include "hana_csv.h"
#include "hana_hw.h"
#include "hana_prog.h"
#include "nvs.h"

static const char *TAG = "hana.gps";
#define LISTEN_MS 1300                          /* 受信機は 1 秒に 1 回まとめて話す */
#define QUIET_MS 10000                          /* これだけ黙ったら、抜かれた */
#define AGAIN_MS 30000                          /* 抜かれたあと、また探すまで */
#define FRESH_MS 5000
/* M5Stack の GPS Unit v1.1（AT6668）は 115200、前の型（AT6558）は 9600。7 ビットで話す個体があるという（The Pi Hut の商品説明） */
static const struct { int baud, bits; } TALK[] = {{115200, 8}, {9600, 8}, {115200, 7}, {38400, 8}};
enum { TALKS = sizeof(TALK) / sizeof(TALK[0]), PINS = 4 };

static volatile bool s_look, s_looking;
static bool s_found, s_had;                     /* いま挿さっている / 起動してから、挿さっていたことがある */
static int s_pin, s_baud, s_rx;                 /* いま聞いている、口の順番・速さの順番・端子 */
static int64_t s_from, s_heard, s_again;
static uint32_t s_good;
static hana_nmea_t s_nmea;
static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
static hana_fix_t s_fix;                        /* s_mux で守る。fix が false なら、受信機はあるが、まだ位置が分からない */
static int64_t s_fix_ms;

static int64_t ms(void) { return esp_timer_get_time() / 1000; }

void hana_gps_look(void) { if (!s_found) s_look = s_looking = true; }
bool hana_gps_looking(void) { return s_looking; }
bool hana_gps_found(void) { return s_found; }
bool hana_gps_now(hana_fix_t *out) {
    portENTER_CRITICAL(&s_mux);
    *out = s_fix;
    int64_t at = s_fix_ms;
    portEXIT_CRITICAL(&s_mux);
    return at && out->fix && ms() - at < FRESH_MS;
}

/* 次の口（step 1）か、同じ口の次の速さ（step 0）で聞く。もう無ければ false */
static bool listen(int step) {
    const hana_hw_t *h = hana_hw();
    const int rx[PINS] = {h->a[1], h->a[0], h->c[0], h->c[1]};          /* 受信機の送る線がどちらに来るかは、線しだい */
    if (step) { s_pin++; s_baud = 0; } else if (++s_baud >= TALKS) { s_pin++; s_baud = 0; }
    for (; s_pin < PINS; s_pin++) if (rx[s_pin] >= 0 && hana_gps_open(rx[s_pin], TALK[s_baud].baud, TALK[s_baud].bits)) {
        s_rx = rx[s_pin];
        hana_nmea_start(&s_nmea);
        s_from = ms();
        return true;
    } else s_baud = 0;
    return false;
}

void hana_gps_tick(void) {
    int64_t t = ms();
    static bool begun;
    if (!begun && t > 8000) { begun = true; hana_gps_look(); }          /* 起動したら 1 度。センサーを使うプログラムが、先に口を取れるように少し待つ */
    if (s_had && !s_found && !s_looking && !s_look && !s_again) s_again = t + AGAIN_MS;      /* 線がゆるんだだけかもしれない: 戻るまで、30 秒ごとに探す */
    if (s_again && t >= s_again) { s_again = 0; hana_gps_look(); }
    if (s_look) {                                                       /* はじめから探す */
        s_look = false;
        s_pin = -1;
        if (!listen(1)) { s_looking = false; return; }
    }
    if (!s_looking && !s_found) return;
    uint8_t b[256];
    int n;
    while ((n = hana_gps_read(b, sizeof(b))) > 0) for (int i = 0; i < n; i++) if (hana_nmea_byte(&s_nmea, (char)b[i]) && s_found) {
        portENTER_CRITICAL(&s_mux);
        s_fix = s_nmea.last;
        s_fix_ms = t;
        portEXIT_CRITICAL(&s_mux);
        if (s_nmea.last.fix) hana_collect_place(&s_nmea.last);
        if (s_nmea.last.fix && s_nmea.last.utc && !hana_time_valid(time(NULL))) hana_clock_hint((time_t)s_nmea.last.utc);      /* スマホからもらった時刻があれば、そちらを信じる */
    }
    if (s_nmea.good != s_good) { s_good = s_nmea.good; s_heard = t; }
    if (s_found) {
        if (n < 0 || t - s_heard > QUIET_MS) {
            ESP_LOGW(TAG, "the receiver went quiet");
            hana_event("the satellite receiver went quiet");
            hana_gps_close();
            s_found = false;
            portENTER_CRITICAL(&s_mux);
            s_fix_ms = 0;
            portEXIT_CRITICAL(&s_mux);
        }
    } else if (n < 0) {                                                 /* 探している間に、ほかの人がこの口を使いはじめた */
        if (!listen(1)) s_looking = false;
    } else if (s_nmea.good) {
        hana_gps_keep();
        s_found = s_had = true;
        s_looking = false;
        ESP_LOGI(TAG, "satellite receiver on pin %d, %d baud, %d bits", s_rx, TALK[s_baud].baud, TALK[s_baud].bits);
        hana_event("satellite receiver found on pin %d", s_rx);
        nvs_handle_t v;                                                 /* はじめて挿した日だけ、画面で知らせる */
        uint8_t seen = 0;
        if (!hana_soak() && nvs_open(HANA_NVS, NVS_READWRITE, &v) == ESP_OK) {
            if (nvs_get_u8(v, "gps", &seen) != ESP_OK) { hana_notify("GPS", HANA_T("Found. The position takes about a minute", "見つけた。場所が分かるまで 1 分ほど"), true, false, 12); nvs_set_u8(v, "gps", 1); nvs_commit(v); }
            nvs_close(v);
        }
    } else if (t - s_from > LISTEN_MS && !listen(s_nmea.bytes == 0)) {
        hana_gps_close();
        s_looking = false;
    }
}

#if HANA_BENCH
#include <stdlib.h>
#include "freertos/task.h"
void hana_gps_say(const char *text);
static int say(char *o, const char *body) { unsigned c = 0; for (const char *p = body; *p; p++) c ^= (unsigned char)*p; return sprintf(o, "$%s*%02X\r\n", body, c); }
/* 受信機のまね。1: 走りながら、2: まだ位置が分からない、0: 抜く */
static volatile int s_play;
static void play(void *a) {
    (void)a;
    static char b[120], o[260];
    for (double way = 0; s_play; vTaskDelay(pdMS_TO_TICKS(1000))) {
        time_t t = time(NULL);
        struct tm u;
        gmtime_r(&t, &u);
        way += 17;                                                      /* 1 周 6 km の輪を、時速 61 km で */
        double lat = 35.685 + 0.0086 * sin(way / 955), lon = 139.753 + 0.0106 * cos(way / 955), h = 120 + 40 * sin(way / 955);
        int n;
        if (s_play == 2) { n = say(o, "GNRMC,,V,,,,,,,,,,N"); n += say(o + n, "GNGGA,,,,,,0,00,25.5,,,,,,"); }
        else {
            snprintf(b, sizeof(b), "GNRMC,%02d%02d%02d.000,A,%02d%08.5f,N,%03d%08.5f,E,33.045,%.1f,%02d%02d%02d,,,A", u.tm_hour, u.tm_min, u.tm_sec, (int)lat, (lat - (int)lat) * 60, (int)lon, (lon - (int)lon) * 60, fmod(way / 955 * -57.3 + 36000, 360), u.tm_mday, u.tm_mon + 1, u.tm_year % 100);
            n = say(o, b);
            snprintf(b, sizeof(b), "GNGGA,%02d%02d%02d.000,%02d%08.5f,N,%03d%08.5f,E,1,12,0.9,%.1f,M,38.2,M,,", u.tm_hour, u.tm_min, u.tm_sec, (int)lat, (lat - (int)lat) * 60, (int)lon, (lon - (int)lon) * 60, h);
            n += say(o + n, b);
        }
        hana_gps_say(o);
    }
    hana_gps_say(NULL);
    vTaskDelete(NULL);
}
void hana_gps_play(int how) {
    bool on = s_play;
    s_play = how;
    if (how && !on) { hana_gps_say(""); xTaskCreatePinnedToCoreWithCaps(play, "hana_play", 4096, NULL, 2, NULL, 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT); }
    if (how) hana_gps_look();
    char w[230];
    hana_gps_words(w, sizeof(w));
    hana_fix_t f;
    printf("@hana_gps %d %s", how, w);
    if (hana_gps_now(&f)) printf(" | %.6f %.6f %.1f m %.1f km/h %.0f deg", f.lat, f.lon, (double)f.height, (double)f.kmh, (double)f.heading);
    printf("\n");
}
#endif

void hana_gps_words(char *out, size_t cap) {
    hana_fix_t f;
    bool now = hana_gps_now(&f);
    if (!s_found) snprintf(out, cap, s_looking ? "looking for one" : "none plugged in (a receiver with NMEA on port A or C is found by itself: M5Stack GPS unit or similar)");
    else if (now) snprintf(out, cap, "pin %d, %d baud: position known, %d satellites", s_rx, TALK[s_baud].baud, f.satellites);
    else snprintf(out, cap, "pin %d, %d baud: it talks but doesn't know the position yet. The first time takes a minute or more under open sky; near the windscreen it works best", s_rx, TALK[s_baud].baud);
}
