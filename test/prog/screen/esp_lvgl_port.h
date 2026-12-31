/* SPDX-License-Identifier: MIT
 * A stand-in for the screen library (LVGL and its port), as much as hana_ui.c needs. Nothing is drawn: every object only remembers whether it is hidden, its words and its colours, so that a test can
 * tell what a person would see (whole.c, sees) */
#pragma once
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- the panel ---- */
typedef struct esp_lcd_panel_t *esp_lcd_panel_handle_t;
typedef struct esp_lcd_panel_io_t *esp_lcd_panel_io_handle_t;
typedef struct { int x; } esp_lcd_panel_io_event_data_t;
typedef struct { bool (*on_color_trans_done)(esp_lcd_panel_io_handle_t, esp_lcd_panel_io_event_data_t *, void *); } esp_lcd_panel_io_callbacks_t;
#ifndef ESP_OK
#define ESP_OK 0
#endif
#define esp_lcd_panel_disp_on_off(p, on) ((void)(p))
#define esp_lcd_panel_io_register_event_callbacks(io, c, d) ((void)(io), (void)(c), (void)(d), ESP_OK)

/* ---- objects ---- */
typedef struct lv_obj { struct lv_obj *parent; bool hidden; char text[400]; uint32_t color; int x, y, w, h; } lv_obj_t;
typedef struct { uint32_t c; } lv_color_t;
typedef struct { int n; } lv_font_t;
typedef int lv_align_t;
typedef struct { int32_t x1, y1, x2, y2; } lv_area_t;
#define LV_FONT_DECLARE(f) extern const lv_font_t f
enum { LV_ALIGN_TOP_LEFT, LV_ALIGN_TOP_RIGHT, LV_ALIGN_TOP_MID, LV_ALIGN_CENTER, LV_ALIGN_BOTTOM_LEFT, LV_ALIGN_BOTTOM_MID, LV_PART_ITEMS, LV_PART_MAIN, LV_PART_INDICATOR, LV_OPA_TRANSP, LV_OPA_80, LV_OPA_COVER,
       LV_LABEL_LONG_MODE_WRAP, LV_LABEL_LONG_MODE_DOTS, LV_CHART_TYPE_LINE, LV_CHART_AXIS_PRIMARY_Y, LV_COLOR_FORMAT_RGB565, LV_IMAGE_HEADER_MAGIC, LV_SIZE_CONTENT, LV_RADIUS_CIRCLE,
       LV_EVENT_DRAW_MAIN, LV_TEXT_ALIGN_CENTER };
static inline lv_obj_t *lv_obj_create(lv_obj_t *p) { lv_obj_t *o = calloc(1, sizeof(*o)); o->parent = p; return o; }
#define lv_label_create lv_obj_create
#define lv_image_create lv_obj_create
#define lv_chart_create lv_obj_create
static inline lv_obj_t *lv_screen_active(void) { static lv_obj_t s; return &s; }
static inline lv_color_t lv_color_hex(uint32_t c) { return (lv_color_t){c}; }
static inline void lv_obj_set_pos(lv_obj_t *o, int x, int y) { o->x = x; o->y = y; }
static inline void lv_obj_set_y(lv_obj_t *o, int y) { o->y = y; }
static inline void lv_obj_set_size(lv_obj_t *o, int w, int h) { o->w = w; o->h = h; }
static inline void lv_obj_set_width(lv_obj_t *o, int w) { o->w = w; }
static inline void lv_obj_set_hidden(lv_obj_t *o, bool on) { o->hidden = on; }
static inline void lv_obj_set_style_text_color(lv_obj_t *o, lv_color_t c, int s) { (void)s; o->color = c.c; }
static inline void lv_label_set_text(lv_obj_t *o, const char *t) { snprintf(o->text, sizeof(o->text), "%s", t); }
static inline void __attribute__((format(printf, 2, 3))) lv_label_set_text_fmt(lv_obj_t *o, const char *f, ...) { va_list a; va_start(a, f); vsnprintf(o->text, sizeof(o->text), f, a); va_end(a); }
/* looks: a person would notice, the tests don't */
typedef struct lv_event lv_event_t;
typedef struct { int x, y; } lv_point_precise_t;
typedef struct { lv_point_precise_t p1, p2; lv_color_t color; int width, dash_width, dash_gap; bool round_start, round_end; } lv_draw_line_dsc_t;
#define lv_obj_add_event_cb(o, cb, event, arg) ((void)(o), (void)(cb), (void)(event), (void)(arg))
#define lv_draw_line_dsc_init(d) memset((d), 0, sizeof(*(d)))
#define lv_event_get_layer(e) ((void)(e), NULL)
#define lv_draw_line(layer, d) ((void)(layer), (void)(d))
#define lv_obj_invalidate(o) ((void)(o))
#define lv_obj_set_style_text_align(o, a, s) ((void)(o), (void)(a))
#define lv_obj_remove_style_all(o) ((void)(o))
#define lv_obj_remove_style(o, ...) ((void)(o))
#define lv_obj_align(o, ...) ((void)(o))
#define lv_obj_set_style_bg_color(o, c, s) ((void)(o), (void)(c))
#define lv_obj_set_style_bg_opa(o, ...) ((void)(o))
#define lv_obj_set_style_text_font(o, f, s) ((void)(o), (void)(f))
#define lv_obj_set_style_text_line_space(o, ...) ((void)(o))
#define lv_obj_set_style_radius(o, ...) ((void)(o))
#define lv_obj_set_style_pad_hor(o, ...) ((void)(o))
#define lv_obj_set_style_pad_all(o, ...) ((void)(o))
#define lv_obj_set_style_border_width(o, ...) ((void)(o))
#define lv_obj_set_style_line_color(o, ...) ((void)(o))
#define lv_obj_set_style_line_width(o, ...) ((void)(o))
#define lv_obj_set_style_size(o, ...) ((void)(o))
#define lv_label_set_long_mode(o, m) ((void)(o))
#define lv_obj_invalidate_area(o, a) ((void)(a))

/* ---- the picture of a program, the chart, the display ---- */
typedef struct { struct { int magic, cf, w, h, stride; } header; unsigned data_size; const uint8_t *data; } lv_image_dsc_t;
#define lv_image_set_src(o, s) ((void)(s))
typedef struct { int32_t y[150]; } lv_chart_series_t;
#define LV_CHART_POINT_NONE INT32_MAX
#define lv_chart_set_type(o, t) ((void)(o))
#define lv_chart_set_point_count(o, n) ((void)(o))
#define lv_chart_set_div_line_count(o, a, b) ((void)(o))
#define lv_chart_set_range(o, ...) ((void)(o))
static inline lv_chart_series_t *lv_chart_add_series(lv_obj_t *o, lv_color_t c, int axis) { (void)o; (void)c; (void)axis; lv_chart_series_t *s = calloc(1, sizeof(*s)); for (int i = 0; i < 150; i++) s->y[i] = LV_CHART_POINT_NONE; return s; }
static inline void lv_chart_set_next_value(lv_obj_t *o, lv_chart_series_t *s, int32_t v) { (void)o; memmove(s->y, s->y + 1, sizeof(s->y) - sizeof(s->y[0])); s->y[149] = v; }
static inline int32_t *lv_chart_get_series_y_array(lv_obj_t *o, lv_chart_series_t *s) { (void)o; return s->y; }
typedef struct { struct { uint32_t w, h, stride; } header; uint8_t *data; } lv_draw_buf_t;
#define lv_snapshot_take(o, cf) ((void)(o), (lv_draw_buf_t *)NULL)
#define lv_draw_buf_destroy(b) ((void)(b))
typedef struct { bool flushing; } lv_display_t;
#define lv_display_flush_ready(d) (((lv_display_t *)(d))->flushing = false)
#define lv_display_set_flush_wait_cb(d, f) ((void)(d), (void)(f))
#define lvgl_port_lock(ms) ((void)(ms), true)
#define lvgl_port_unlock() ((void)0)
typedef struct { int task_affinity; } lvgl_port_cfg_t;
#define ESP_LVGL_PORT_INIT_CONFIG() {0}
#define lvgl_port_init(c) ((void)(c), ESP_OK)
typedef struct { void *io_handle, *panel_handle; int buffer_size; bool double_buffer; int hres, vres; struct { bool buff_dma, swap_bytes; } flags; } lvgl_port_display_cfg_t;
static inline lv_display_t *lvgl_port_add_disp(const lvgl_port_display_cfg_t *c) { (void)c; static lv_display_t d; return &d; }
