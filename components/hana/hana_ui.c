/* SPDX-License-Identifier: MIT
 * 画面（320×240）。
 *   Muse が作った画面があれば、それを順に見せ、最後に「記録係の様子」。無ければ標準: 計器 → 出力のグラフ → 記録係の様子
 *   軽く押すか横にはらうとページが変わる（Muse の画面が押したことを使うときは、はらったときだけ）
 *   Above the pages lie, from the bottom up: a notice, a talk, "is the car parked?", the approval of a phone. What only a person may do (answer the two questions, open the microphone, set the gadget
 *   up again) needs a finger on the gadget's own touch chip. Where the firmware knows none, a program can say what is touched (hw.provide), and that moves the pages and nothing else */
#include "hana.h"
#include "hana_first.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "hana_hw.h"
#include "esp_attr.h"
#include "esp_lcd_panel_ops.h"
#include "esp_log.h"
#include "esp_lvgl_port.h"
#include "src/display/lv_display_private.h"   /* flushing だけ */
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "led_status.h"
#include "canvas_port.h"
#include "hana_ble.h"
#include "hana_collect.h"
#include "hana_garage.h"
#include "hana_gps.h"
#include "hana_pack.h"
#include "hana_prog.h"

LV_FONT_DECLARE(hana_font_big);     /* 数字だけ */
LV_FONT_DECLARE(hana_font_mid);     /* 数字と英字 */
LV_FONT_DECLARE(hana_font_text);    /* Muse が書く言葉: 常用の漢字 */
LV_FONT_DECLARE(hana_font_title);   /* 承認ボタン */
LV_FONT_DECLARE(hana_font_jp);      /* 画面に出す日本語だけ */

#define T(english, japanese) HANA_T(english, japanese)
#define BG 0x0B0F12
#define FG 0xF2F5F4
#define DIM 0x8A979C
#define LINE 0x263036
#define USE 0xFFB454    /* 使っている */
#define GAIN 0x5BD6A2   /* 回生・充電 */
#define WARN 0xFF7A6B
#if CONFIG_MUSE_GADGET_BLE_STANDALONE
#define VIA T("Phone", "スマホ")
#define VIA_UP(s) ((s)->muse)
#else
#define VIA "Wi-Fi"
#define VIA_UP(s) ((s)->wifi)
#endif
#define SWIPE 60              /* 横にこれだけ動いたら、はらった */
#define TAP 14                /* これより動かなければ、軽く押した */
#define PARK_Y 156            /* the button of the question whether the car is parked begins here */
#define READ_MS 1000          /* a finger that comes down sooner after a question or a notice has appeared was meant for what was there before */

static struct {
    lv_obj_t *page[3];
    lv_obj_t *state, *clock, *net;
    lv_obj_t *big, *big_unit, *big_name, *bar_use, *bar_gain, *bar_zero;
    lv_obj_t *tile_name[3], *tile[3];
    lv_obj_t *chart, *chart_now, *chart_max;
    lv_chart_series_t *use, *gain;
    lv_obj_t *info;
    lv_obj_t *first, *first_status, *first_step, *track[4], *first_title, *first_note, *first_name;
    lv_obj_t *first_talk, *first_say, *first_default;
    lv_obj_t *ask;
    lv_obj_t *park, *park_car;          /* another car: "is it parked?" Only the driver can tell */
    lv_obj_t *alert, *alert_big, *alert_say;
    lv_obj_t *talk, *talk_big, *talk_sub, *talk_ring;
    lv_obj_t *web, *tag, *tag_text;     /* Muse の画面と、隅の小さな札 */
    lv_obj_t *say_talk, *say_power, *say_park, *say_how, *say_parked, *say_ask, *say_here, *say_wait;      /* words that stay: words() */
} u;
static lv_image_dsc_t s_web;
static volatile int s_led = -1;
static volatile bool s_tap;
static volatile uint32_t s_pressed;    /* ms, when the SDK's button was seen pressed. 0: it isn't */

void hana_ui_link_state(int led_state) { s_led = led_state; }
void hana_ui_tap(void) { s_tap = true; }
bool hana_ui_confirming(void) { return s_led == LED_STATE_PAIRING_CONFIRM_REQUIRED; }
bool hana_ui_pressed(void) { uint32_t t = s_pressed; return t && (uint32_t)(esp_timer_get_time() / 1000) - t < 500; }      /* no longer than that, should the task below ever hang */
static bool own_touch(void) { return hana_hw()->touch_at != 0; }

/* 描くタスク・仕事のタスクからの知らせ。画面のタスクが拾う */
static volatile int s_goto = -2;                     /* 見せる Muse の画面。-1: 標準、-2: 頼まれていない */
static volatile int s_step, s_bright = -1;
static volatile bool s_working;
static char s_broken[120];
static volatile bool s_broken_new;
void hana_ui_show_screen(int screen) { s_goto = screen; }
void hana_ui_step(int by) { s_step += by; }
void hana_ui_brightness(int v) { s_bright = v < 0 ? -1 : v > 100 ? 100 : v; }
void hana_ui_screen_working(bool on) { s_working = on; }
void hana_ui_screen_broken(const char *why) { snprintf(s_broken, sizeof(s_broken), "%s", why); s_broken_new = true; }
void hana_ui_screen_dirty(int x0, int y0, int x1, int y1) {
    if (!u.web || !lvgl_port_lock(200)) return;
    lv_area_t a = {x0, y0, x1 - 1, y1 - 1};
    lv_obj_invalidate_area(u.web, &a);
    lvgl_port_unlock();
}

static lv_obj_t *text(lv_obj_t *parent, const lv_font_t *f, uint32_t color, lv_align_t a, int x, int y) {
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_style_text_font(l, f, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
    lv_obj_align(l, a, x, y);
    lv_label_set_text(l, "");
    return l;
}
static lv_obj_t *box(lv_obj_t *parent, uint32_t color, int x, int y, int w, int h) {
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_set_style_bg_color(o, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    return o;
}

static void build_first(lv_obj_t *s);
static void build(void) {
    lv_obj_t *s = lv_screen_active();
    lv_obj_set_style_bg_color(s, lv_color_hex(BG), 0);
    u.state = text(s, &hana_font_jp, FG, LV_ALIGN_TOP_LEFT, 10, 6);
    u.clock = text(s, &hana_font_jp, FG, LV_ALIGN_TOP_RIGHT, -10, 6);
    u.net = text(s, &hana_font_jp, DIM, LV_ALIGN_TOP_RIGHT, -64, 6);
    box(s, LINE, 10, 30, 300, 1);
    for (int i = 0; i < 3; i++) {
        u.page[i] = lv_obj_create(s);
        lv_obj_remove_style_all(u.page[i]);
        lv_obj_set_pos(u.page[i], 0, 32);
        lv_obj_set_size(u.page[i], 320, 208);
        if (i) lv_obj_set_hidden(u.page[i], true);
    }
    lv_obj_t *p = u.page[0];
    u.big_name = text(p, &hana_font_jp, DIM, LV_ALIGN_TOP_LEFT, 10, 8);
    u.big = text(p, &hana_font_big, FG, LV_ALIGN_TOP_RIGHT, -78, 12);
    u.big_unit = text(p, &hana_font_mid, DIM, LV_ALIGN_TOP_LEFT, 250, 58);
    /* 真ん中が 0、右へ使っている・左へ回生と充電。A car without a drive battery: the revs, from the left */
    box(p, LINE, 10, 106, 300, 8);
    u.bar_use = box(p, USE, 160, 106, 0, 8);
    u.bar_gain = box(p, GAIN, 160, 106, 0, 8);
    u.bar_zero = box(p, DIM, 159, 102, 2, 16);
    /* 話すボタン: 右下。画面の下の帯を触っても同じ */
    lv_obj_t *t = box(p, GAIN, 244, 126, 68, 74);
    lv_obj_set_style_radius(t, 12, 0);
    lv_obj_set_hidden(t, !own_touch());
    u.say_talk = text(t, &hana_font_text, BG, LV_ALIGN_CENTER, 0, 0);
    for (int i = 0; i < 3; i++) {
        u.tile_name[i] = text(p, &hana_font_jp, DIM, LV_ALIGN_TOP_LEFT, 10 + i * 78, 132);
        u.tile[i] = text(p, &hana_font_mid, FG, LV_ALIGN_TOP_LEFT, 10 + i * 78, 156);
    }
    p = u.page[1];
    u.say_power = text(p, &hana_font_jp, DIM, LV_ALIGN_TOP_LEFT, 10, 6);
    u.chart_now = text(p, &hana_font_mid, FG, LV_ALIGN_TOP_RIGHT, -10, 2);
    u.chart_max = text(p, &hana_font_jp, DIM, LV_ALIGN_BOTTOM_LEFT, 10, -4);
    u.chart = lv_chart_create(p);
    lv_obj_remove_style(u.chart, NULL, LV_PART_ITEMS);
    lv_obj_set_pos(u.chart, 10, 34);
    lv_obj_set_size(u.chart, 300, 142);
    lv_obj_set_style_bg_opa(u.chart, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(u.chart, 0, 0);
    lv_obj_set_style_pad_all(u.chart, 0, 0);
    lv_obj_set_style_line_color(u.chart, lv_color_hex(LINE), LV_PART_MAIN);
    lv_obj_set_style_size(u.chart, 0, 0, LV_PART_INDICATOR);
    lv_obj_set_style_line_width(u.chart, 2, LV_PART_ITEMS);
    lv_chart_set_type(u.chart, LV_CHART_TYPE_LINE);
    lv_chart_set_point_count(u.chart, 150);
    lv_chart_set_div_line_count(u.chart, 5, 0);
    u.use = lv_chart_add_series(u.chart, lv_color_hex(USE), LV_CHART_AXIS_PRIMARY_Y);
    u.gain = lv_chart_add_series(u.chart, lv_color_hex(GAIN), LV_CHART_AXIS_PRIMARY_Y);
    u.info = text(u.page[2], &hana_font_jp, FG, LV_ALIGN_TOP_LEFT, 10, 8);
    lv_obj_set_style_text_line_space(u.info, 6, 0);
    /* Muse の画面: 描くタスクが塗ったメモリを、そのまま見せる */
    s_web = (lv_image_dsc_t){.header = {.magic = LV_IMAGE_HEADER_MAGIC, .cf = LV_COLOR_FORMAT_RGB565, .w = HANA_W, .h = HANA_H, .stride = HANA_W * 2},
                             .data_size = HANA_W * HANA_H * 2, .data = (const uint8_t *)hana_prog_pixels()};
    if (s_web.data) {
        u.web = lv_image_create(s);
        lv_image_set_src(u.web, &s_web);
        lv_obj_set_pos(u.web, 0, 0);
        lv_obj_set_hidden(u.web, true);
    }
    build_first(s);
    u.tag = box(s, FG, 0, 0, 10, 20);
    lv_obj_set_size(u.tag, LV_SIZE_CONTENT, 20);
    lv_obj_set_style_pad_hor(u.tag, 8, 0);
    lv_obj_set_style_radius(u.tag, 10, 0);
    lv_obj_set_style_bg_opa(u.tag, LV_OPA_80, 0);
    u.tag_text = text(u.tag, &hana_font_jp, BG, LV_ALIGN_CENTER, 0, 0);
    lv_obj_align(u.tag, LV_ALIGN_BOTTOM_MID, 0, -3);
    lv_obj_set_hidden(u.tag, true);
    /* a notice, until it is touched or its time is over (tell) */
    u.alert = box(s, WARN, 0, 0, 320, 240);
    u.alert_big = text(u.alert, &hana_font_text, BG, LV_ALIGN_TOP_LEFT, 18, 40);
    u.alert_say = text(u.alert, &hana_font_text, BG, LV_ALIGN_TOP_LEFT, 18, 104);
    lv_obj_set_width(u.alert_say, 284);
    lv_label_set_long_mode(u.alert_say, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_hidden(u.alert, true);
    /* 会話中: 画面全体で状態を見せる。どこを触っても効く */
    u.talk = box(s, BG, 0, 0, 320, 240);
    u.talk_ring = box(u.talk, GAIN, 130, 50, 60, 60);
    lv_obj_set_style_radius(u.talk_ring, LV_RADIUS_CIRCLE, 0);
    u.talk_big = text(u.talk, &hana_font_text, FG, LV_ALIGN_TOP_MID, 0, 148);
    u.talk_sub = text(u.talk, &hana_font_jp, DIM, LV_ALIGN_TOP_MID, 0, 192);
    lv_obj_set_hidden(u.talk, true);
    /* 停車の確認: 下の大きなボタンを、車の中の人が押す。車の名前も見せる（ほかの車のファイルのまま押さないように） */
    u.park = box(s, BG, 0, 0, 320, 240);
    u.say_park = text(u.park, &hana_font_text, USE, LV_ALIGN_TOP_MID, 0, 4);
    u.park_car = text(u.park, &hana_font_text, FG, LV_ALIGN_TOP_LEFT, 14, 40);
    lv_obj_set_size(u.park_car, 292, 72);
    lv_label_set_long_mode(u.park_car, LV_LABEL_LONG_MODE_WRAP);
    u.say_how = text(u.park, &hana_font_jp, DIM, LV_ALIGN_TOP_LEFT, 14, 114);
    lv_obj_set_width(u.say_how, 292);
    lv_label_set_long_mode(u.say_how, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_t *k = box(u.park, GAIN, 16, PARK_Y, 288, 236 - PARK_Y);
    lv_obj_set_style_radius(k, 14, 0);
    u.say_parked = text(k, &hana_font_text, BG, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_hidden(u.park, true);
    /* 承認: 画面全体が 1 つのボタン */
    u.ask = box(s, BG, 0, 0, 320, 240);
    lv_obj_t *b = box(u.ask, GAIN, 16, 60, 288, 120);
    lv_obj_set_style_radius(b, 14, 0);
    u.say_ask = text(u.ask, &hana_font_jp, FG, LV_ALIGN_TOP_MID, 0, 22);
    u.say_here = text(b, &hana_font_title, BG, LV_ALIGN_CENTER, 0, 0);
    u.say_wait = text(u.ask, &hana_font_jp, DIM, LV_ALIGN_BOTTOM_MID, 0, -22);
    lv_obj_set_hidden(u.ask, true);
}

/* First connection. The same rectangles are used for drawing and for touch.
 * This layer sits below notices, conversations and the two confirmations. */
enum { FIRST_X = 14, FIRST_W = 292, TALK_Y = 114, TALK_H = 60, DEFAULT_Y = 182, DEFAULT_H = 48 };
enum { FIRST_NO_PHONE, FIRST_NO_MIC, FIRST_VOICE, FIRST_WORKING };
static hana_first_t first_shown;
static int first_voice;

/* A socket and a car, without a bitmap or an animation timer. */
static void first_icon(lv_event_t *e) {
    if (first_shown == HANA_FIRST_OFF || first_shown == HANA_FIRST_READY) return;
    static const uint8_t socket[][4] = {
        {0,2,52,2}, {52,2,46,28}, {46,28,6,28}, {6,28,0,2},
        {10,11,42,11}, {13,19,39,19}
    };
    static const uint8_t car[][4] = {
        {2,25,2,17}, {2,17,8,12}, {8,12,13,2}, {13,2,39,2}, {39,2,44,12}, {44,12,50,17}, {50,17,50,25},
        {50,25,2,25}, {8,12,44,12}, {8,19,14,19}, {38,19,44,19}, {8,26,8,30}, {44,26,44,30}
    };
    bool vehicle = first_shown == HANA_FIRST_CHECK || first_shown == HANA_FIRST_CAR_OFF;
    const uint8_t (*lines)[4] = vehicle ? car : socket;
    lv_draw_line_dsc_t d;
    lv_draw_line_dsc_init(&d);
    d.color = lv_color_hex(first_shown == HANA_FIRST_UNSUPPORTED || first_shown == HANA_FIRST_CAR_OFF ? USE : GAIN);
    d.width = 3;
    d.round_start = d.round_end = 1;
    for (size_t i = 0; i < (vehicle ? sizeof(car) : sizeof(socket)) / sizeof(*lines); i++) {
        if (!vehicle && i == 4) { d.dash_width = 2; d.dash_gap = 4; }
        d.p1 = (lv_point_precise_t){134 + lines[i][0], 49 + lines[i][1]};
        d.p2 = (lv_point_precise_t){134 + lines[i][2], 49 + lines[i][3]};
        lv_draw_line(lv_event_get_layer(e), &d);
    }
}

static void build_first(lv_obj_t *s) {
    lv_obj_t *p = u.first = box(s, BG, 0, 0, 320, 240);
    lv_obj_add_event_cb(p, first_icon, LV_EVENT_DRAW_MAIN, NULL);
    u.first_status = text(p, &hana_font_jp, GAIN, LV_ALIGN_TOP_LEFT, FIRST_X, 5);
    u.first_step = text(p, &hana_font_jp, FG, LV_ALIGN_TOP_RIGHT, -FIRST_X, 5);
    for (int i = 0; i < 4; i++) u.track[i] = box(p, LINE, FIRST_X + i * 75, 31, 67, 4);
    u.first_title = text(p, &hana_font_text, FG, LV_ALIGN_TOP_MID, 0, 86);
    u.first_note = text(p, &hana_font_jp, FG, LV_ALIGN_TOP_MID, 0, 126);
    lv_obj_set_style_text_align(u.first_note, LV_TEXT_ALIGN_CENTER, 0);
    u.first_name = text(p, &hana_font_jp, GAIN, LV_ALIGN_TOP_MID, 0, 149);
    lv_obj_set_size(u.first_name, FIRST_W, 24);
    lv_obj_set_style_text_align(u.first_name, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(u.first_name, LV_LABEL_LONG_MODE_DOTS);
    u.first_talk = box(p, GAIN, FIRST_X, TALK_Y, FIRST_W, TALK_H);
    lv_obj_set_style_radius(u.first_talk, 12, 0);
    u.first_say = text(u.first_talk, &hana_font_text, BG, LV_ALIGN_CENTER, 0, 0);
    lv_obj_t *b = box(p, LINE, FIRST_X, DEFAULT_Y, FIRST_W, DEFAULT_H);
    lv_obj_set_style_radius(b, 12, 0);
    u.first_default = text(b, &hana_font_jp, FG, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_hidden(p, true);
}

static void draw_first(hana_first_t state, const char *adapter, int voice, bool battery) {
    bool ready = state == HANA_FIRST_READY;
    bool caution = state == HANA_FIRST_CAR_OFF || state == HANA_FIRST_UNSUPPORTED;
    int step = state == HANA_FIRST_SEARCH ? 1 : state == HANA_FIRST_CONNECT || state == HANA_FIRST_RECONNECT || state == HANA_FIRST_UNSUPPORTED ? 2 : ready ? 4 : 3;
    uint32_t accent = caution ? USE : GAIN;
    first_shown = state;
    first_voice = voice;
    lv_obj_set_hidden(u.first, state == HANA_FIRST_OFF);
    if (state == HANA_FIRST_OFF) return;
    lv_obj_invalidate(u.first);
    lv_label_set_text_fmt(u.first_status, "%s  v%s", ready ? T("Car connected", "車とつながりました") : T("Car connection", "車との接続"), HANA_VERSION);
    lv_obj_set_style_text_color(u.first_status, lv_color_hex(accent), 0);
    lv_label_set_text_fmt(u.first_step, "%d / 4", step);
    for (int i = 0; i < 4; i++) lv_obj_set_style_bg_color(u.track[i], lv_color_hex(i + 1 == step ? accent : i < step ? GAIN : LINE), 0);
    const char *title = "", *note = "";
    switch (state) {
    case HANA_FIRST_SEARCH:
        title = T("Finding OBD", "OBDを探しています");
        note = T("While parked, check the adapter\nis plugged into the car.", "停車中に、OBDアダプタが車に\n差し込まれているか確認してください");
        break;
    case HANA_FIRST_CONNECT:
    case HANA_FIRST_RECONNECT:
        title = T("Connecting to OBD", "OBDに接続中");
        note = state == HANA_FIRST_RECONNECT ? T("Trying the saved adapter", "前回のアダプタに接続しています")
                                              : T("Adapter found", "アダプタが見つかりました");
        break;
    case HANA_FIRST_CHECK:
        title = T("Checking the car", "車種を確認中");
        note = T("OBD connected", "OBDにつながりました");
        break;
    case HANA_FIRST_CAR_OFF:
        title = T("Check car power", "車の電源を確認");
        note = T("Switch the car on while parked.", "停車したまま、車の電源を\nONにしてください");
        break;
    case HANA_FIRST_UNSUPPORTED:
        title = T("Incompatible OBD", "このOBDは未対応です");
        note = T("Use a supported adapter.", "対応するアダプタが必要です");
        break;
    case HANA_FIRST_READY:
        if (voice == FIRST_WORKING) {
            title = T("Trying your screen", "画面を試しています");
            note = T("Muse is testing your new screen.", "表示できるか確認しています");
        } else if (voice == FIRST_NO_PHONE) {
            title = T("Connect your phone", "スマホを接続");
            note = T("Open Muse and connect this device\nto design your first screen.", "スマホでMuseを開いて\nこの本体を接続すると、\n画面を作れます");
        } else {
            title = T("Create with Muse", "Museで画面を作ろう");
            note = voice == FIRST_NO_MIC ? T("Ask Muse on your phone to\ncreate your first screen.", "スマホのMuseに、作りたい画面を\n伝えてください")
                    : battery ? T("\"Show battery temp in big digits\"", "「電池温度を大きく表示して」")
                              : T("\"Show speed in big numbers\"", "「車速を大きく表示して」");
        }
        break;
    default: break;
    }
    lv_obj_set_y(u.first_title, ready ? 43 : 86);
    lv_obj_set_y(u.first_note, ready ? 83 : 126);
    lv_label_set_text(u.first_title, title);
    lv_label_set_text(u.first_note, note);
    lv_label_set_text(u.first_name, state == HANA_FIRST_CONNECT || state == HANA_FIRST_RECONNECT || state == HANA_FIRST_CHECK ? adapter : "");
    lv_obj_set_hidden(u.first_talk, !ready || voice != FIRST_VOICE);
    lv_label_set_text(u.first_say, T("Talk", "話す"));
    lv_label_set_text(u.first_default, T("Use the standard meter", "標準で始める"));
}

/* the chart shows the power, or the speed in a car that has no such thing */
static bool powered(void) { return hana_can() & HANA_HAS_POWER; }
/* in the language of now. Also when it changes on the way, or the car */
static void words(void) {
    static int was = -1;
    int ja = hana_taste().ja, now = ja | hana_taste().miles << 1 | powered() << 2;      /* powered: at the very first moment no car file is open yet */
    if (was == now) return;
    was = now;
    lv_label_set_text(u.say_talk, T("Talk", "話す"));
    lv_label_set_text(u.say_power, powered() ? T("Power kW", "出力 kW") : hana_taste().miles ? T("Speed mph", "車速 mph") : T("Speed km/h", "車速 km/h"));
    lv_label_set_text(u.say_park, T("Is the car parked?", "車は止まっている？"));
    lv_label_set_text(u.say_parked, T("It is parked", "P で止まっている"));
    lv_label_set_text(u.say_ask, T("A phone wants to connect", "スマホから接続の確認"));
    lv_obj_set_style_text_font(u.say_here, ja ? &hana_font_title : &hana_font_text, 0);      /* the large letters are only those of the Japanese words */
    lv_label_set_text(u.say_here, T("Tap here to approve", "ここを押して承認"));
    lv_label_set_text(u.say_wait, T("Not yours? Don't touch, just wait", "心当たりがなければ、押さずに待つ"));
}

static const char *value(char *out, size_t cap, const char *key, const hana_values_t *v) {      /* the unit that goes with it */
    const hana_field_t *f = hana_field(key);
    const char *unit = "";
    double x = 0;
    bool have = f && hana_value(v, key, &x);
    if (f) x = hana_shown(f, x, &unit);
    if (!have) snprintf(out, cap, "-");
    else snprintf(out, cap, "%.*f", strcmp(key, "temp") == 0 ? 0 : f->digits, fabs(x) < .05 ? 0.0 : x);
    return unit;
}

/* What the settings say is shown as far as this car has it, then what an engine tells. As long as nobody has chosen anything, a car with an engine shows that first: the charge of a hybrid's small battery is no news */
static void choose(const hana_config_t *c, const hana_values_t *v, const hana_field_t *out[4]) {
    static const char *const ENGINE[] = {"speed", "rpm", "coolant", "fuel", "outside", "v12", "odo"}, *const FIRST[] = {"soc", "power", "speed", "temp"};
    static uint32_t seen;                                  /* what this car has given since the start */
    for (int i = 0; i < 4; i++) out[i] = hana_field(c->show[i]);
    if (hana_pack()->proven) return;
    const char *kind = hana_pack()->kind;
    bool plug = strcmp(kind, "electric") == 0 || strcmp(kind, "plugin") == 0, asked = false;
    seen |= v->has;
    uint32_t have = seen ? seen : hana_can() & ~(uint32_t)(plug ? 0 : HANA_HAS_SOC);
    for (int i = 0; i < 4; i++) asked = asked || strcmp(c->show[i], FIRST[i]) != 0;
    const hana_field_t *want[4 + sizeof(ENGINE) / sizeof(ENGINE[0])];
    int n = 0, k = 0;
    bool engine = !asked && !plug && (have & HANA_HAS_RPM);
    for (int turn = 0; turn < 2; turn++) {
        if (engine == (turn == 1)) for (int i = 0; i < 4; i++) want[n++] = hana_field(c->show[i]);
        else for (size_t i = 0; i < sizeof(ENGINE) / sizeof(ENGINE[0]); i++) want[n++] = hana_field(ENGINE[i]);
    }
    for (int i = 0; i < n && k < 4; i++) {
        bool twice = false;
        for (int j = 0; j < k; j++) twice = twice || out[j] == want[i];
        if (!twice && (want[i]->has & have)) out[k++] = want[i];
    }
    const uint32_t may = hana_collect_could();
    for (int i = 0; i < n && k < 4; i++) {                 /* nothing better: what may still come, with a dash. What this car can't have (a battery to warm, in a petrol car) leaves its place empty */
        bool twice = !(want[i]->has & may);
        for (int j = 0; j < k; j++) twice = twice || out[j] == want[i];
        if (!twice) out[k++] = want[i];
    }
    while (k < 4) out[k++] = NULL;
}
/* A page from another car: what it wants to show and this one can't give. The four battery sensors are one value: no car has to have all of them */
static uint32_t lacks(void) {
    const uint32_t temps = HANA_HAS_TEMP1 | HANA_HAS_TEMP2 | HANA_HAS_TEMP3 | HANA_HAS_TEMP4, could = hana_collect_could();
    return hana_prog_needs() & ~(could & temps ? could | temps : could);
}

static void draw(const hana_snap_t *s, const hana_config_t *c, int page, int64_t now) {
    char b[320];
    const char *st;
    uint32_t col = FG;
    words();
    if (own_touch() && hana_ui_confirming()) { st = T("Approval needed", "承認待ち"); col = USE; }
    else if (s->link == HANA_LINK_READING) {
        static char rec[48];
        int left = (int)((s->rec_until_ms - now) / 1000);
        if (left > 0) { snprintf(rec, sizeof(rec), T("Measuring, %d:%02d left", "計測中 あと%d:%02d"), left / 60, left % 60); st = rec; col = USE; }
        else st = s->state == HANA_CHARGING ? T("Charging", "充電中") : s->state == HANA_STOPPED ? T("Parked", "停車中") : hana_pack()->proven || ((s->v.has & HANA_HAS_SPEED) && s->v.speed_kmh > 0) ? T("Driving", "走行中")
                : s->v.has & HANA_HAS_SPEED ? T("Standing", "停車中") : T("Checking the car", "車を確かめている");      /* nobody can read its lever: parked, or at a light */
        if (left <= 0) col = s->state == HANA_CHARGING ? GAIN : FG;
    } else if (s->link == HANA_LINK_CAR_OFF) { st = hana_collect_known() ? T("The car is off", "車は OFF") : hana_nobody() ? T("No answer from the car", "車が答えない") : T("Switch the car on", "車を ON にして"); col = DIM; }
    else if (s->link == HANA_LINK_WAIT) st = T("Checking the car", "車を確かめている");
    else if (s->link == HANA_LINK_UNSUPPORTED) { st = T("Wrong adapter", "このアダプタは未対応"); col = WARN; }
    else { st = T("Finding adapter", "アダプタを探している"); col = DIM; }
    lv_label_set_text(u.state, st);
    lv_obj_set_style_text_color(u.state, lv_color_hex(col), 0);

    if (s->muse) snprintf(b, sizeof(b), s->queued > 1 ? T("Muse +%d", "Muse 残り%d") : "Muse", s->queued);
    else snprintf(b, sizeof(b), s->queued ? T("offline %d", "圏外 %d") : T("offline", "圏外"), s->queued);
#if CONFIG_MUSE_GADGET_BLE_STANDALONE
    snprintf(b, sizeof(b), s->queued ? T("%s +%d", "%s 残り%d") : "%s", s->muse ? VIA : T("no phone", "未接続"), s->queued);
#endif
    lv_label_set_text(u.net, b);
    lv_obj_set_style_text_color(u.net, lv_color_hex(s->muse ? GAIN : DIM), 0);
    time_t t = time(NULL);
    struct tm tm;
    localtime_r(&t, &tm);
    if (hana_time_valid(t)) lv_label_set_text_fmt(u.clock, "%d:%02d", tm.tm_hour, tm.tm_min);
    else lv_label_set_text(u.clock, "--:--");

    /* 読めていない間は、前の値を暗くして見せる */
    bool live = s->link == HANA_LINK_READING && now - s->read_ms < 45000;
    uint32_t vc = live ? FG : DIM;
    bool power = s->v.has & HANA_HAS_POWER;
    double kw = power ? s->v.power_kw : 0;
    if (page == 0) {
        const hana_field_t *show[4];     /* 下段は 3 つまで（右は話すボタン） */
        choose(c, &s->v, show);
        for (int i = 0; i < 4; i++) {
            const hana_field_t *f = show[i];
            if (!f) {
                if (i) { lv_label_set_text(u.tile_name[i - 1], ""); lv_label_set_text(u.tile[i - 1], ""); }
                continue;
            }
            const char *unit = value(b, sizeof(b), f->key, &s->v);
            if (i == 0) {
                lv_label_set_text(u.big_name, T(f->en, f->ja));
                lv_label_set_text(u.big, b);
                lv_label_set_text(u.big_unit, unit);
                bool wide = strlen(unit) > 3;              /* km/h */
                lv_obj_set_style_text_font(u.big_unit, wide ? &hana_font_jp : &hana_font_mid, 0);
                lv_obj_set_pos(u.big_unit, 250, wide ? 70 : 58);
                lv_obj_set_style_text_color(u.big, lv_color_hex(vc), 0);
            } else {
                lv_label_set_text(u.tile_name[i - 1], T(f->en, f->ja));
                lv_label_set_text(u.tile[i - 1], b);
                lv_obj_set_style_text_color(u.tile[i - 1], lv_color_hex(vc), 0);
            }
        }
        /* 平方根の目盛り: 小さい出力も見えるように。右端 110 kW、左端 60 kW */
        double r = live ? kw : 0;
        int w1 = r > 0 ? (int)(150 * sqrt(fmin(r / 110, 1))) : 0, w2 = r < 0 ? (int)(150 * sqrt(fmin(-r / 60, 1))) : 0;
        bool turns = !powered() && !power;
        if (turns) {                                                      /* the whole width is 6,000, or the most it has done */
            static double top = 6000;
            r = live && (s->v.has & HANA_HAS_RPM) ? s->v.motor_rpm : 0;
            if (r > top) top = r;
            w1 = r > 0 ? (int)(300 * r / top) : 0;
        }
        lv_obj_set_hidden(u.bar_zero, turns);
        lv_obj_set_pos(u.bar_use, turns ? 10 : 160, 106);
        lv_obj_set_width(u.bar_use, w1);
        lv_obj_set_pos(u.bar_gain, 160 - w2, 106);
        lv_obj_set_width(u.bar_gain, w2);
    } else if (page == 1) {
        value(b, sizeof(b), powered() ? "power" : "speed", &s->v);
        lv_label_set_text(u.chart_now, b);
        lv_obj_set_style_text_color(u.chart_now, lv_color_hex(!live ? DIM : kw < 0 ? GAIN : USE), 0);
    } else {
        char sent[16], bat[16];
        snprintf(sent, sizeof(sent), "%s", T("not yet", "まだ"));
        snprintf(bat, sizeof(bat), "%s", T("unknown", "不明"));
        if (hana_time_valid(s->sent_at)) { localtime_r(&s->sent_at, &tm); snprintf(sent, sizeof(sent), "%d:%02d", tm.tm_hour, tm.tm_min); }
        if (s->battery >= 0) snprintf(bat, sizeof(bat), "%d%%", s->battery);
        hana_fix_t f;
        const char *gps = !hana_gps_found() ? "" : hana_gps_now(&f) ? T(" / GPS  yes", " / GPS  あり") : T(" / GPS  not yet", " / GPS  まだ"), *yes = T("connected", "接続中"), *no = T("no", "なし");
        snprintf(b, sizeof(b), T("Adapter  %s\n%s  %s / Muse  %s\nLast sent  %s / waiting %d\nOwn battery  %s / USB  %s\n12 V  %.1f V%s\n%s%s\nVersion  " HANA_VERSION,
                                 "アダプタ  %s\n%s  %s / Muse  %s\n最後の送信  %s / 送信待ち %d\n本体の電池  %s / USB  %s\n12V  %.1fV%s\n%s%s\n版  " HANA_VERSION),
                 hana_ble_name()[0] ? hana_ble_name() : T("not yet", "まだ"), VIA, VIA_UP(s) ? yes : no, s->muse ? yes : no, sent, s->queued,
                 bat, s->usb ? T("yes", "あり") : no, s->link == HANA_LINK_CAR_OFF ? s->obd_volts : s->v.v12, gps,
                 s->last_error[0] ? T("Sending failed  ", "送信エラー  ") : T("No sending errors", "送信エラーなし"), s->last_error);
        lv_label_set_text(u.info, b);
    }
}

static volatile bool s_shot;
void hana_ui_shot(void) { s_shot = true; }   /* 書き出しは画面のタスクで（USB のタスクは余裕がない） */
static void shot(void) {
    if (!lvgl_port_lock(2000)) return;
    lv_draw_buf_t *b = lv_snapshot_take(lv_screen_active(), LV_COLOR_FORMAT_RGB565);
    lvgl_port_unlock();
    if (!b) { printf("@hana_shot error\n"); return; }
    printf("@hana_shot %u %u\n", (unsigned)b->header.w, (unsigned)b->header.h);
    static const char H[] = "0123456789abcdef";
    static EXT_RAM_BSS_ATTR char line[HANA_W * 4 + 2];
    for (uint32_t y = 0; y < b->header.h; y++) {
        const uint8_t *p = b->data + y * b->header.stride;
        size_t n = 0;
        for (uint32_t i = 0; i < b->header.w * 2 && n + 2 < sizeof(line); i++) { line[n++] = H[p[i] >> 4]; line[n++] = H[p[i] & 15]; }
        line[n] = 0;
        printf("@px %u %s\n", (unsigned)y, line);
    }
    fflush(stdout);
    lv_draw_buf_destroy(b);
}

static void draw_talk(hana_talk_t t, int level, int64_t now) {
    static const struct { const char *big[2], *sub[2]; uint32_t col; } W[] = {
        [HANA_TALK_LISTENING] = {{"Listening", "聞いている"}, {"Sent when you pause, or touch", "黙ると送る・触るとすぐ送る"}, GAIN},
        [HANA_TALK_THINKING] = {{"Thinking", "考えている"}, {"", ""}, USE},
        [HANA_TALK_BUFFERING] = {{"Buffering", "再生準備中"}, {"Touch to stop", "触ると止まる"}, USE},
        [HANA_TALK_SPEAKING] = {{"Speaking", "話している"}, {"Touch to stop", "触ると止まる"}, GAIN},
        [HANA_TALK_NO_PHONE] = {{"No phone", "スマホと未接続"}, {"Is it near? Is Bluetooth on?", "近くにあるか、Bluetooth を確認"}, WARN},
        [HANA_TALK_ERROR] = {{"That didn't work", "うまくいかなかった"}, {"Please try again", "もう一度どうぞ"}, WARN},
        [HANA_TALK_NO_MIC] = {{"No microphone", "マイクがない機種"}, {"Talk in the Muse app", "Muse アプリから話す"}, WARN},
    };
    lv_label_set_text(u.talk_big, W[t].big[hana_taste().ja]);
    lv_label_set_text(u.talk_sub, W[t].sub[hana_taste().ja]);
    int d = t == HANA_TALK_LISTENING ? 44 + level / 2 : t == HANA_TALK_NO_PHONE || t == HANA_TALK_ERROR || t == HANA_TALK_NO_MIC ? 44
          : 56 + (int)(12 * sin(now / 260.0));   /* 考え中・話し中はゆっくり息をする */
    lv_obj_set_size(u.talk_ring, d, d);
    lv_obj_set_pos(u.talk_ring, 160 - d / 2, 84 - d / 2);
    lv_obj_set_style_bg_color(u.talk_ring, lv_color_hex(W[t].col), 0);
}

static void plot(double kw, double *hi, double *lo) {
    lv_chart_set_next_value(u.chart, u.use, kw >= 0 ? (int32_t)(kw * 10) : LV_CHART_POINT_NONE);
    lv_chart_set_next_value(u.chart, u.gain, kw <= 0 ? (int32_t)(kw * 10) : LV_CHART_POINT_NONE);
    const int32_t *a = lv_chart_get_series_y_array(u.chart, u.use), *b = lv_chart_get_series_y_array(u.chart, u.gain);
    int32_t top = 0, low = 0;
    for (int i = 0; i < 150; i++) {
        if (a[i] != LV_CHART_POINT_NONE && a[i] > top) top = a[i];
        if (b[i] != LV_CHART_POINT_NONE && b[i] < low) low = b[i];
    }
    *hi = top / 10.0;
    *lo = low / 10.0;
    lv_chart_set_range(u.chart, LV_CHART_AXIS_PRIMARY_Y, low < -100 ? low : -100, top > 200 ? top : 200);
}

/* いま見えている絵の写し。Muse の画面なら、会話などが上にかぶさっていても中身だけ。 */
static volatile int s_screen = -1;     /* 見せている Muse の画面。-1: 標準 */
static volatile int s_page;            /* 標準の画面のページ。2: 記録係の様子（Muse の画面があるときも使う） */
static volatile bool s_want_picture;
static uint16_t *volatile s_picture;
static SemaphoreHandle_t s_picture_done;
static uint16_t *picture(void) {       /* 標準の画面を描いて写す。画面のタスクから */
    uint16_t *px = c2d_malloc(HANA_W * HANA_H * 2);
    if (!px) return NULL;
    lv_draw_buf_t *b = NULL;
    if (lvgl_port_lock(2000)) { b = lv_snapshot_take(lv_screen_active(), LV_COLOR_FORMAT_RGB565); lvgl_port_unlock(); }
    if (!b) { c2d_free_mem(px); return NULL; }
    for (int y = 0; y < HANA_H; y++) memcpy(px + y * HANA_W, b->data + (uint32_t)y * b->header.stride, HANA_W * 2);
    lv_draw_buf_destroy(b);
    return px;
}
uint16_t *hana_ui_picture(void) {      /* 同時に 1 つのタスクからだけ呼ぶ */
    if (s_screen >= 0 && hana_prog_pixels()) {
        uint16_t *px = c2d_malloc(HANA_W * HANA_H * 2);
        if (px) memcpy(px, hana_prog_pixels(), HANA_W * HANA_H * 2);
        return px;
    }
    if (!s_picture_done) return NULL;
    xSemaphoreTake(s_picture_done, 0);
    c2d_free_mem(s_picture);           /* 前に間に合わなかったもの */
    s_picture = NULL;
    s_want_picture = true;
    if (xSemaphoreTake(s_picture_done, pdMS_TO_TICKS(5000)) != pdTRUE) return NULL;
    uint16_t *px = s_picture;
    s_picture = NULL;
    return px;
}

/* ページを進める・戻す: Muse の画面 → 記録係の様子 → …。標準のときは 計器 → グラフ → 様子（→ Muse の画面）。 */
bool hana_ui_on_program(void) { return s_screen >= 0; }
static void turn(int by) {
    int n = hana_prog_screens(), was = s_screen;
    bool info = s_screen < 0 && s_page == 2;
    if (s_screen >= 0) {
        int to = s_screen + by;
        if (to >= 0 && to < n) s_screen = to;
        else { s_screen = -1; s_page = 2; }
    } else if (info && n) {
        s_screen = by > 0 ? 0 : n - 1;
    } else {
        s_page = (s_page + by + 3) % 3;
    }
    if (s_screen != was) { s_bright = -1; if (s_screen >= 0) hana_prog_select(s_screen); }
}

/* ---- the two questions ---- */
enum { NO_QUESTION, PARKED, PHONE };
static int s_question;
static int64_t s_question_from;        /* since when it can be read */
static void question(int q, int64_t now) {
    if (q == s_question || !lvgl_port_lock(100)) return;
    char name[80];
    words();
    hana_garage_name(name, sizeof(name));        /* the make, large, then the file's own words */
    lv_label_set_text(u.park_car, name);
    lv_label_set_text(u.say_how, hana_collect_foreign() ? T("This is not the car of last time. Touch only if the name above is right:", "前とは別の車です。上の車の名前が合っているときだけ押す")
                                                        : T("In P (manual: neutral), parking brake on. Touch only if this is your car:", "P（MT はニュートラル）にしてサイドブレーキ。この車で合っていれば押す"));
    lv_obj_set_hidden(u.park, q != PARKED);
    lv_obj_set_hidden(u.ask, q != PHONE);
    lvgl_port_unlock();
    s_question = q;
    s_question_from = now;
}

/* ---- what has to be told, the most important first: an alert of the gadget, a screen that has stopped, what programs say ---- */
enum { ALERT, STOPPED, SAID, NOTICES = SAID + 3 };
static EXT_RAM_BSS_ATTR hana_notice_t s_notice[NOTICES];
static int s_shown = -1;               /* the one that can be seen */
static int64_t s_shown_from;
/* What nobody could see hasn't been told. While something covers it (a talk, a question) its time stands still, and it sounds only when it appears */
static void tell(bool covered, int64_t now) {
    static int64_t before;
    hana_notice_t n;
    if (!covered && s_notice[ALERT].ms <= 0 && hana_alert_next(&s_notice[ALERT]) && s_shown == ALERT) s_shown = -1;      /* not before it can be seen: its words say how long ago it was */
    if (hana_notice_next(&n)) {
        int k = SAID;
        if (n.ms) {                        /* it takes the place of one that says the same or has been read, else it waits behind the others */
            while (k < NOTICES - 1 && s_notice[k].ms > 0 && strcmp(s_notice[k].who, n.who) != 0) k++;
            s_notice[k] = n;
            if (k == s_shown) s_shown = -1;
        } else for (; k < NOTICES; k++) if ((strcmp(s_notice[k].who, HANA_SAYS) == 0) == (strcmp(n.who, HANA_SAYS) == 0)) s_notice[k].ms = 0;
    }
    int k = 0;
    while (k < NOTICES && s_notice[k].ms <= 0) k++;
    if (k == NOTICES || covered) k = -1;
    if (k >= 0 && k == s_shown) s_notice[k].ms -= (int)(now - before);
    before = now;
    if (k == s_shown || !lvgl_port_lock(200)) return;
    if (k >= 0) {
        lv_label_set_text(u.alert_big, s_notice[k].big);
        lv_label_set_text(u.alert_say, s_notice[k].say);
    }
    lv_obj_set_hidden(u.alert, k < 0);
    lvgl_port_unlock();
    s_shown = k;
    s_shown_from = now;
    if (k < 0) return;
    if (s_notice[k].sound) hana_beep();
    if (s_notice[k].shake) hana_vibrate(700);
    s_notice[k].sound = s_notice[k].shake = false;
}

static bool setup_place(int x, int y) { return y >= (hana_hw()->strip ? 240 : 208) && x >= 107 && x < 214; }      /* on the status page: the middle of the strip, or of the lower edge where there is no strip */

static int first_audio(const hana_snap_t *s) {
    if (s_working) return FIRST_WORKING;
    if (!s->muse) return FIRST_NO_PHONE;
#if CONFIG_MUSE_GADGET_BLE_STANDALONE
    if (hana_hw()->mic) return FIRST_VOICE;
#endif
    return FIRST_NO_MIC;
}

/* Get the candidate and its name before taking the display lock. The reader
 * may change adapter even if the stage has not changed. */
static bool update_first(const hana_snap_t *s, bool own, bool web) {
    static char last[32];
    static bool japanese, battery;
    hana_first_t state = own && !web ? hana_first(s) : HANA_FIRST_OFF;
    if (state && !hana_first_pending() && hana_prog_screens()) state = HANA_FIRST_OFF;
    if (!state && !first_shown) return false;
    char name[sizeof(last)] = "";
    if (state == HANA_FIRST_CONNECT || state == HANA_FIRST_RECONNECT || state == HANA_FIRST_CHECK) hana_first_adapter(name, sizeof(name));
    bool ja = hana_taste().ja, temp = (s->v.has & (HANA_HAS_TEMP1 | HANA_HAS_TEMP2 | HANA_HAS_TEMP3 | HANA_HAS_TEMP4)) != 0;
    int voice = first_audio(s);
    if (state == first_shown && ja == japanese && battery == temp && voice == first_voice && !strcmp(name, last)) return false;
    if (!lvgl_port_lock(100)) return false;
    draw_first(state, name, voice, temp);
    lvgl_port_unlock();
    japanese = ja;
    battery = temp;
    snprintf(last, sizeof(last), "%s", name);
    return true;
}

/* Reserve a pair of short physical taps before a page can consume the click
 * or the default action can turn the page. Pointer events and swipes stay live. */
enum { SHORT_MS = 350, DOUBLE_RADIUS = 42 };
typedef struct {
    int64_t at;
    int x, y, screen, page;
    hana_first_t guide;
} pending_tap_t;

static bool parked_for_talk(const hana_snap_t *s, int64_t now) {
#if CONFIG_MUSE_GADGET_BLE_STANDALONE
    if (!hana_hw()->mic || s->link != HANA_LINK_READING) return false;
    bool manual = hana_park_by_hand();
    return hana_first_stage(s, now, false, false, !manual, manual && hana_park_told()) == HANA_FIRST_READY;
#else
    return false;
#endif
}

static void single_click(const pending_tap_t *tap) {
    if (tap->guide) return;
    if (tap->screen >= 0) hana_prog_touch(3, tap->x, tap->y);
    else s_tap = true;
}

static void task(void *arg) {
    (void)arg;
    int bright = -1, x0 = 0, y0 = 0, lx = 0, ly = 0, ticks = 0;
    pending_tap_t pending = {0};
    int64_t voice_guard = 0;
    bool short_tap = false, guide_tap = false;
    bool first_edge = false;               /* a swipe from the edge can start on the standard-meter button */
    bool down = false, held = false;       /* held: 押したことを Muse の画面に渡している */
    bool yes = false, setup = false;       /* the finger that is down approves the phone / began at the place for setting up again */
    bool usb = true, custom_seen = false;   /* USB power and the first visible custom screen */
    int hint = -1;                         /* the page for which the driver has been told that this car lacks some of its values, until then */
    int64_t hint_until = 0;
    int64_t seen = esp_timer_get_time() / 1000, drawn = 0, read_ms = 0, t0 = 0;
    hana_snap_t *s = malloc(sizeof(*s));
    hana_config_t c;
    hana_touch_tune();
    hana_get(s);
    hana_config_get(&c);
    for (;; ticks++) {
        int64_t now = esp_timer_get_time() / 1000;
        int64_t dim_after = c.screen_off_min ? c.screen_off_min * 60000LL : INT64_MAX / 2;
        int x = 0, y = 0, level;
        bool touch = hana_touch(&x, &y), own = own_touch(), web = s_screen >= 0, info = !web && s_page == 2;
        hana_talk_t talk = hana_talk_state(&level);
        question(!own ? NO_QUESTION : hana_ui_confirming() ? PHONE : hana_park_asked() && talk == HANA_TALK_IDLE ? PARKED : NO_QUESTION, now);
        bool lit = now - seen <= dim_after;
        bool blocked = !lit || s_question || s_shown >= 0 || talk != HANA_TALK_IDLE ||
                       s_step || s_tap || s_goto > -2 || s_broken_new;
        if (blocked || !own) short_tap = false;
        if (pending.at) {
            bool same = pending.screen == s_screen && pending.page == s_page && pending.guide == first_shown;
            if (!same || blocked || !own) pending.at = 0;
            else if (!down && now - pending.at > HANA_TALK_DOUBLE_MS) {
                single_click(&pending);
                pending.at = 0;
            }
        }
        if (touch && !down) {
            bool there = info && lit && setup_place(x, y);
            guide_tap = false;
            short_tap = own && !blocked && y < HANA_H && !there && parked_for_talk(s, now);
            if (pending.at) {
                int dx = x - pending.x, dy = y - pending.y;
                if (!short_tap || dx * dx + dy * dy > DOUBLE_RADIUS * DOUBLE_RADIUS) {
                    if (short_tap) single_click(&pending);
                    pending.at = 0;
                }
            }
            t0 = 0;                          /* for most of what follows it is enough that a finger has come down */
            first_edge = held = yes = setup = false;
            if (s_question) {                /* nothing else reacts, and beside the button nothing happens */
                bool read = now - s_question_from > READ_MS;
                yes = read && s_question == PHONE;
                if (read && s_question == PARKED && hana_park_asked() && y >= PARK_Y && y < 240) hana_park_yes();
            } else if (own && now < voice_guard && s_shown < 0) {
                /* The second tap on Talk must not send or cancel the new recording. */
                short_tap = false;
            } else if (talk != HANA_TALK_IDLE) { if (own && talk != HANA_TALK_THINKING) hana_talk_press(); }
            else if (s_shown >= 0) s_tap = now - s_shown_from > READ_MS;
            else if (!lit) s_tap = true;
            else if (first_shown && y < HANA_H) {  /* keep the talk strip below the LCD active */
                seen = now;
                if (short_tap && first_shown == HANA_FIRST_READY && first_voice == FIRST_VOICE && y < TALK_Y) {
                    guide_tap = true;
                    t0 = now; x0 = lx = x; y0 = ly = y;
                } else if (own && !hana_hw()->strip && y >= HANA_H - 24) {
                    first_edge = true;
                    t0 = now; x0 = lx = x; y0 = ly = y;
                } else if (own && !web && x >= FIRST_X && x < FIRST_X + FIRST_W) {
                    if (y >= DEFAULT_Y && y < DEFAULT_Y + DEFAULT_H) {
                        hana_first_done();
                        s_page = 0;
                        drawn = 0;
                    } else if (first_shown == HANA_FIRST_READY && first_voice == FIRST_VOICE && y >= TALK_Y && y < TALK_Y + TALK_H) {
                        /* A parked car could have moved since the button was drawn. */
                        hana_get(s);
                        if (hana_first(s) == HANA_FIRST_READY && first_audio(s) == FIRST_VOICE) {
                            voice_guard = now + HANA_TALK_DOUBLE_MS;
                            hana_talk_press();
                        }
                    } else if (s->link == HANA_LINK_CAR_OFF) hana_wake();
                }
            }
            else if (own && ((y >= 240 && !there) || (!web && s_page == 0 && x >= 236 && y >= 150 && y < 240))) {
                voice_guard = now + HANA_TALK_DOUBLE_MS;
                hana_talk_press();
            }
            else {
                setup = own && there;
                if (y < 240) { t0 = now; x0 = lx = x; y0 = ly = y; }
                if (web) { held = true; hana_prog_touch(0, x, y); }
            }
            if (!t0 || first_edge) pending.at = 0;
        } else if (touch && t0 && own && !hana_hw()->strip && y0 >= HANA_H - 24 && y0 - y > 60 && abs(x - x0) < y0 - y) {   /* 帯の無い機種: 下の縁から上へ払う = 話す */
            pending.at = 0;
            if (held) hana_prog_touch(2, x, y);
            if (!first_edge || (first_shown && !s_question && s_shown < 0 && talk == HANA_TALK_IDLE)) hana_talk_press();
            t0 = 0;
        } else if (touch && t0) {
            if (abs(x - x0) >= TAP || abs(y - y0) >= TAP || now - t0 > SHORT_MS) {
                short_tap = false;
                pending.at = 0;
            }
            if (held && (abs(x - lx) > 2 || abs(y - ly) > 2) && y < 240) hana_prog_touch(1, x, y);
            lx = x; ly = y;
            if (held && now - t0 > 700 && abs(x - x0) < TAP && abs(y - y0) < TAP) { hana_prog_touch(4, x0, y0); t0 = now + 3600000; }   /* 長押し。離しても「軽く押した」にはしない */
        } else if (!touch && down && t0) {   /* 離した */
            int dx = lx - x0, dy = ly - y0;
            if (held) hana_prog_touch(2, lx, ly < 240 ? ly : 239);
            seen = now;
            /* なぞって使う画面では、さっとはらったときだけページを送る */
            if (first_edge) {
                /* Only a tap, never the start of Talk, opts out of the guide. */
                if (first_shown && !web && !s_question && s_shown < 0 && talk == HANA_TALK_IDLE &&
                    abs(dx) < TAP && abs(dy) < TAP && x0 >= FIRST_X && x0 < FIRST_X + FIRST_W &&
                    y0 >= DEFAULT_Y && y0 < DEFAULT_Y + DEFAULT_H) {
                    hana_first_done();
                    s_page = 0;
                    drawn = 0;
                }
            } else if (!guide_tap && abs(dx) > SWIPE && abs(dx) > abs(dy) * 2 && now >= t0 && now - t0 < (held && hana_prog_drags() ? 300 : 900)) hana_ui_step(dx < 0 ? 1 : -1);
            else if (now >= t0 && abs(dx) < TAP && abs(dy) < TAP && !blocked) {
                if (short_tap && now - t0 <= SHORT_MS) {
                    hana_get(s);  /* recheck actual car data, never a screen's sample values */
                    short_tap = parked_for_talk(s, now) && (guide_tap ?
                        first_shown == HANA_FIRST_READY && hana_first(s) == HANA_FIRST_READY &&
                        first_audio(s) == FIRST_VOICE : !first_shown && held == web);
                } else short_tap = false;
                if (short_tap && pending.at) {
                    if (now - pending.at >= 60) {
                        pending.at = 0;
                        voice_guard = now + HANA_TALK_DOUBLE_MS;
                        hana_talk_press();
                    }
                } else if (short_tap) {
                    pending = (pending_tap_t){now, x0, y0, s_screen, s_page, first_shown};
                } else if (!guide_tap && !first_shown) {
                    pending.at = 0;
                    if (held) hana_prog_touch(3, x0, y0); else s_tap = true;
                }
            }
            t0 = 0;
        }
        down = touch;
        s_pressed = touch && (s_question == PHONE ? yes : setup && !s_question && setup_place(x, y)) ? (uint32_t)now : 0;
        if (ticks % 3 == 0 && hana_moved()) hana_shake();
        hana_collect_motion(s->trip[0] && s->state == HANA_DRIVE);      /* also while the link is lost: the drive goes on */
        hana_gps_tick();
        if (ticks % 3 == 0) { hana_get(s); hana_config_get(&c); }
        if (s_broken_new) {                  /* 動いていた画面が止まった: 標準に戻し、直し方を出す */
            s_broken_new = false;
            ESP_LOGW("hana.ui", "screen stopped: %s", s_broken);
            hana_event("screen stopped: %.50s", s_broken);
            s_screen = -1; s_page = 0;
            drawn = 0;
            s_notice[STOPPED].ms = HANA_ALERT_MS;
            snprintf(s_notice[STOPPED].big, sizeof(s_notice[0].big), "%s", T("The screen stopped", "画面が止まった"));
            snprintf(s_notice[STOPPED].say, sizeof(s_notice[0].say), "%s", T("Tell Muse:\n\"Fix the screen\"", "Muse に\n「画面を直して」\nと言えば直る"));
        }
        int was = s_shown;
        if (ticks % 3 == 0) tell(s_question || talk != HANA_TALK_IDLE, now);
        if (s_shown != was && s_shown >= 0 && t0) { if (held) hana_prog_touch(2, lx, ly < 240 ? ly : 239); held = false; t0 = 0; }
        if (s_question || s->link == HANA_LINK_READING || talk != HANA_TALK_IDLE || s_working || (s_shown != was && s_shown >= 0) || (s->usb && !usb)) seen = now;      /* the socket has power again: somebody has got in, and it may take half a minute to find out which car this is */
        usb = s->usb;
        bool dark = now - seen > dim_after;
        if (s_goto > -2) {                   /* Muse か描くタスクが、見せる画面を決めた */
            int to = s_goto;
            s_goto = -2;
            s_bright = -1;
            if (to == -1 && own && first_shown) hana_first_done();  /* Muse was asked for the standard meter */
            s_screen = to < hana_prog_screens() ? to : -1;
            if (s_screen < 0) s_page = 0;
            seen = now; dark = false; drawn = 0;
            s_notice[STOPPED].ms = 0;        /* 直して見せたのなら、もう隠さない */
        }
        if (s_tap && s_shown >= 0) { s_tap = false; s_notice[s_shown].ms = 0; seen = now; }
        if (s_tap) {
            s_tap = false;
            if (s->link != HANA_LINK_READING) hana_wake();
            if (!first_shown && now - seen <= dim_after) s_step = s_step + 1;   /* 消えていたら、点けるだけ */
            seen = now;
            dark = false;
            drawn = 0;
        }
        if (s_step) { int by = s_step > 0 ? 1 : -1; s_step = 0; seen = now; dark = false; turn(by); drawn = 0; }
        web = s_screen >= 0;
        bool changed = (ticks % 3 == 0 || !drawn) && update_first(s, own, web);
        hana_prog_dark(dark || !web);
        int want = dark ? 0 : web && s_bright >= 0 ? (s_bright < 3 ? 3 : s_bright) : c.brightness;
        if (want && want < 30 && (s_question || s_shown >= 0)) want = c.brightness < 30 ? c.brightness : 30;      /* a page may dim itself almost to nothing, but not what lies over it */
        if (want != bright) { bright = want; hana_lcd_light(want); }
        static hana_talk_t shown;
        if ((talk != HANA_TALK_IDLE || shown != HANA_TALK_IDLE) && lvgl_port_lock(50)) {
            if (talk != HANA_TALK_IDLE) draw_talk(talk, level, now);
            if ((talk == HANA_TALK_IDLE) != (shown == HANA_TALK_IDLE)) lv_obj_set_hidden(u.talk, talk == HANA_TALK_IDLE);
            shown = talk;
            lvgl_port_unlock();
        }
        if (changed || !drawn || s->read_ms != read_ms || (!dark && now - drawn > 1000)) {
            if (lvgl_port_lock(100)) {
                if (s->read_ms != read_ms && (s->v.has & (powered() ? HANA_HAS_POWER : HANA_HAS_SPEED))) {
                    double hi, lo;
                    const char *unit;
                    plot(powered() ? s->v.power_kw : hana_shown(hana_field("speed"), s->v.speed_kmh, &unit), &hi, &lo);
                    if (powered()) lv_label_set_text_fmt(u.chart_max, T("most %d / regen %d", "最大 %d / 回生 %d"), (int)lround(hi), (int)lround(-lo));
                    else lv_label_set_text_fmt(u.chart_max, T("most %d", "最大 %d"), (int)lround(hi));
                }
                if (s->read_ms != read_ms) hana_prog_fresh();
                read_ms = s->read_ms;
                words();
                for (int i = 0; i < 3; i++) lv_obj_set_hidden(u.page[i], web || i != s_page);
                if (u.web) lv_obj_set_hidden(u.web, !web);
                bool demo = web && hana_prog_demo();
                if (!web) hint = -1;
                else if (hint != s_screen && s->link == HANA_LINK_READING && lacks()) { hint = s_screen; hint_until = now + 12000; }
                bool empty = web && hint == s_screen && now < hint_until;
                if (demo || s_working || empty) lv_label_set_text(u.tag_text, s_working ? T("trying a new screen", "新しい画面を試している") : demo ? T("sample values", "見本の値") : T("What this car hasn't got stays empty", "この車にない値は、空のまま"));
                lv_obj_set_hidden(u.tag, first_shown || (!demo && !s_working && !empty));
                if (!web) draw(s, &c, s_page, now);
                lvgl_port_unlock();
                if (!custom_seen && web && u.web && !dark && !s_question && s_shown < 0 && talk == HANA_TALK_IDLE) {
                    custom_seen = true;
                    hana_first_done();
                }
                drawn = now;
            }
        }
        if (s_shot) { s_shot = false; shot(); }
        if (s_want_picture) { s_want_picture = false; s_picture = picture(); xSemaphoreGive(s_picture_done); }
        vTaskDelay(pdMS_TO_TICKS(20));
    }
}

/* 画面へ送り終わるのを、LVGL は空回りして待つ作りになっている。その間は描くタスクが止まり、重い画面が続くと番犬（15 秒）にも引っかかる。眠って待たせる */
static SemaphoreHandle_t s_sent;
static bool sent(esp_lcd_panel_io_handle_t io, esp_lcd_panel_io_event_data_t *e, void *disp) {
    (void)io; (void)e;
    BaseType_t woke = pdFALSE;
    lv_display_flush_ready(disp);
    xSemaphoreGiveFromISR(s_sent, &woke);
    return woke;
}
static void sent_wait(lv_display_t *d) { while (d->flushing) xSemaphoreTake(s_sent, pdMS_TO_TICKS(50)); }

void hana_ui_start(void) {
    lvgl_port_cfg_t port = ESP_LVGL_PORT_INIT_CONFIG();
    port.task_affinity = 1;
    esp_lcd_panel_handle_t panel = NULL;
    esp_lcd_panel_io_handle_t io = NULL;
    if (lvgl_port_init(&port) != ESP_OK || !hana_lcd_new(&panel, &io, HANA_W * 10 * 2)) {
        ESP_LOGE("hana.ui", "display failed");   /* 画面がなくても記録は続ける */
        return;
    }
    esp_lcd_panel_disp_on_off(panel, true);
    const lvgl_port_display_cfg_t dc = {
        .io_handle = io, .panel_handle = panel, .buffer_size = HANA_W * 10, .double_buffer = true,
        .hres = HANA_W, .vres = HANA_H,
        .flags = {.buff_dma = true, .swap_bytes = true},
    };
    lv_display_t *disp = lvgl_port_add_disp(&dc);
    if (!disp) return;
    lvgl_port_lock(0);
    if ((s_sent = xSemaphoreCreateBinary())) {
        const esp_lcd_panel_io_callbacks_t cb = {.on_color_trans_done = sent};
        if (esp_lcd_panel_io_register_event_callbacks(io, &cb, disp) == ESP_OK) lv_display_set_flush_wait_cb(disp, sent_wait);
    }
    build();
    if (own_touch()) draw_first(HANA_FIRST_SEARCH, "", FIRST_NO_PHONE, false);
    lvgl_port_unlock();
    s_picture_done = xSemaphoreCreateBinary();
    xTaskCreatePinnedToCore(task, "hana_ui", 7168, NULL, 2, NULL, 1);
}
