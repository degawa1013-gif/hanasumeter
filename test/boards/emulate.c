/* SPDX-License-Identifier: MIT
 * 本体のファームを、エミュレーター（Espressif の QEMU）でそのまま動かすための代役。HANA_EMULATE=1 で組んだときだけ入る（test/device には入れない）。
 * 差し替えるのは、エミュレーターに無い部品との境目だけ: I2C・画面の SPI・I2S・Bluetooth（リンクの --wrap）。hana_*.c はどれも本物のまま。
 * どの機種になるかは、prod_data の区画の頭に書いてある id で決まる（emulate.py が書く）。UART1 に 1 行ずつ: touch x y / up / swipe x y x y ms / shake mg hz / state
 * and "obd 1" plugs an OBD adapter in: what the gadget writes to it goes out on the same line, and "obd=..." is what it answers (| for a line end). The car behind it is played by emulate.py */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "driver/i2c_master.h"
#include "driver/i2s_pdm.h"
#include "driver/i2s_std.h"
#include "driver/spi_master.h"
#include "driver/uart.h"
#include "esp_lcd_io_spi.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_interface.h"
#include "esp_lcd_panel_io_interface.h"
#include "esp_log.h"
#include "esp_partition.h"
#include "esp_timer.h"
#include "fake_chips.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/stream_buffer.h"
#include "freertos/task.h"
#include "hana_ble.h"

static const char *TAG = "emulate";
int64_t fake_now(void) { return esp_timer_get_time(); }

/* ---- 機種 ---- */
static unsigned s_commands, s_bands;   /* 画面に届いた命令と、絵の帯の数 */
static SemaphoreHandle_t s_lock;
static fake_world_t s_world = {.usb = true};
static const fake_board_t *s_board;
static StreamBufferHandle_t s_obd;
static volatile bool s_plugged, s_linked;
static void hand(void *arg) {
    (void)arg;
    static char l[400];
    int n = 0;
    uart_driver_install(UART_NUM_1, 2048, 0, 0, NULL, 0);
    for (uint8_t c;;) {
        if (uart_read_bytes(UART_NUM_1, &c, 1, portMAX_DELAY) != 1) continue;
        if (c != '\n') { if (n < (int)sizeof(l) - 1) l[n++] = (char)c; continue; }
        l[n] = 0; n = 0;
        int x, y, x1, y1, ms;
        float mg, hz;
        if (strncmp(l, "obd=", 4) == 0) {
            for (char *p = l + 4; *p; p++) if (*p == '|') *p = '\r';
            xStreamBufferSend(s_obd, l + 4, strlen(l + 4), pdMS_TO_TICKS(1000));
            continue;
        }
        if (sscanf(l, "obd %d", &x) == 1) { s_plugged = x; if (!x) s_linked = false; continue; }
        if (sscanf(l, "swipe %d %d %d %d %d", &x, &y, &x1, &y1, &ms) == 5) {      /* 指をすべらせて離す。同じ場所なら、押して離す */
            for (int at = 0; at <= ms; at += 20) { xSemaphoreTake(s_lock, portMAX_DELAY); fake_touch(x + (x1 - x) * at / ms, y + (y1 - y) * at / ms); xSemaphoreGive(s_lock); vTaskDelay(pdMS_TO_TICKS(20)); }
            strcpy(l, "up");
        }
        xSemaphoreTake(s_lock, portMAX_DELAY);
        if (sscanf(l, "touch %d %d", &x, &y) == 2) fake_touch(x, y);
        else if (strcmp(l, "up") == 0) fake_touch(-1, 0);
        else if (sscanf(l, "shake %f %f", &mg, &hz) == 2) fake_shake(mg, hz);
        else if (strcmp(l, "state") == 0) {
            fake_state_t s = fake_state();
            printf("@emu light=%d motor=%d amp=%d sockets=%d screen=%d off=%d bands=%u\n", s.light_mv, s.motor_mv, s.amp, s.sockets, s.screen_mv, s.off, s_bands);
            fflush(stdout);
        }
        xSemaphoreGive(s_lock);
    }
}
static void begin(void) {
    char id[24] = "";
    const esp_partition_t *p = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, 0x40, "prod_data");
    if (p) esp_partition_read(p, 0, id, sizeof(id) - 1);
    for (int i = 0; i < FAKE_COUNT; i++) if (strcmp(FAKE_BOARDS[i].id, id) == 0) s_board = &FAKE_BOARDS[i];
    if (!s_board) { ESP_LOGE(TAG, "no board called %s", id); abort(); }
    s_lock = xSemaphoreCreateMutex();
    s_obd = xStreamBufferCreate(4096, 1);
    fake_start(s_board, s_world);
    ESP_LOGI(TAG, "pretending to be %s", id);
    xTaskCreate(hand, "emu_hand", 4096, NULL, 5, NULL);
}

/* ---- I2C ---- */
typedef struct { int port; uint8_t at; } dev_t_;
esp_err_t __wrap_i2c_new_master_bus(const i2c_master_bus_config_t *c, i2c_master_bus_handle_t *out) { if (!s_board) begin(); *out = (i2c_master_bus_handle_t)(intptr_t)(c->i2c_port + 1); return ESP_OK; }
esp_err_t __wrap_i2c_del_master_bus(i2c_master_bus_handle_t b) { (void)b; return ESP_OK; }
esp_err_t __wrap_i2c_master_bus_add_device(i2c_master_bus_handle_t b, const i2c_device_config_t *c, i2c_master_dev_handle_t *out) { dev_t_ *d = malloc(sizeof(*d)); d->port = (int)(intptr_t)b - 1; d->at = (uint8_t)c->device_address; *out = (i2c_master_dev_handle_t)d; return ESP_OK; }
esp_err_t __wrap_i2c_master_bus_rm_device(i2c_master_dev_handle_t h) { free(h); return ESP_OK; }
static esp_err_t talk(int port, uint8_t at, const uint8_t *tx, size_t ntx, uint8_t *rx, size_t nrx) {
    if (port != I2C_NUM_1) return ESP_ERR_NOT_FOUND;          /* 差し込み口には何も無い */
    xSemaphoreTake(s_lock, portMAX_DELAY);
    bool ok = fake_i2c(at, tx, ntx, rx, nrx);
    if (fake_trouble[0]) { ESP_LOGE(TAG, "TROUBLE %s", fake_trouble); fake_trouble[0] = 0; }
    xSemaphoreGive(s_lock);
    return ok ? ESP_OK : ESP_ERR_NOT_FOUND;
}
esp_err_t __wrap_i2c_master_transmit(i2c_master_dev_handle_t h, const uint8_t *tx, size_t n, int ms) { (void)ms; return talk(((dev_t_ *)h)->port, ((dev_t_ *)h)->at, tx, n, NULL, 0); }
esp_err_t __wrap_i2c_master_receive(i2c_master_dev_handle_t h, uint8_t *rx, size_t n, int ms) { (void)ms; return talk(((dev_t_ *)h)->port, ((dev_t_ *)h)->at, NULL, 0, rx, n); }
esp_err_t __wrap_i2c_master_transmit_receive(i2c_master_dev_handle_t h, const uint8_t *tx, size_t ntx, uint8_t *rx, size_t nrx, int ms) { (void)ms; return talk(((dev_t_ *)h)->port, ((dev_t_ *)h)->at, tx, ntx, rx, nrx); }
esp_err_t __wrap_i2c_master_probe(i2c_master_bus_handle_t b, uint16_t at, int ms) { (void)ms; return talk((int)(intptr_t)b - 1, (uint8_t)at, NULL, 0, NULL, 0); }

/* ---- 画面 ---- */
static esp_lcd_panel_io_callbacks_t s_cb;
static void *s_ctx;
static esp_err_t io_tx(esp_lcd_panel_io_t *io, int cmd, const void *p, size_t n) { (void)io; (void)cmd; (void)p; (void)n; s_commands++; return ESP_OK; }
static esp_err_t io_rx(esp_lcd_panel_io_t *io, int cmd, void *p, size_t n) { (void)io; (void)cmd; memset(p, 0, n); return ESP_OK; }
static esp_err_t io_colour(esp_lcd_panel_io_t *io, int cmd, const void *p, size_t n) { (void)cmd; (void)p; (void)n; if (++s_bands == 24) ESP_LOGI(TAG, "first picture, after %u commands", s_commands); if (s_cb.on_color_trans_done) s_cb.on_color_trans_done(io, NULL, s_ctx); return ESP_OK; }
static esp_err_t io_cb(esp_lcd_panel_io_t *io, const esp_lcd_panel_io_callbacks_t *cb, void *ctx) { (void)io; s_cb = *cb; s_ctx = ctx; return ESP_OK; }
esp_err_t __wrap_spi_bus_initialize(spi_host_device_t host, const spi_bus_config_t *c, spi_dma_chan_t dma) { (void)host; (void)c; (void)dma; return ESP_OK; }
esp_err_t __wrap_esp_lcd_new_panel_io_spi(esp_lcd_spi_bus_handle_t bus, const esp_lcd_panel_io_spi_config_t *c, esp_lcd_panel_io_handle_t *out) {
    (void)bus; (void)c;
    static esp_lcd_panel_io_t io = {.rx_param = io_rx, .tx_param = io_tx, .tx_color = io_colour, .register_event_callbacks = io_cb};
    *out = &io;
    return ESP_OK;                                            /* 画面の部品のドライバ（esp_lcd_ili9341）は、本物のまま */
}

/* ---- 音: 鳴らす速さと、ための深さだけまねる ---- */
typedef struct { bool in, on; int rate, slices, frames; int64_t end; } chan_t;
esp_err_t __wrap_i2s_new_channel(const i2s_chan_config_t *c, i2s_chan_handle_t *tx, i2s_chan_handle_t *rx) {
    chan_t *h = calloc(1, sizeof(*h));
    h->in = rx != NULL; h->rate = 16000; h->slices = (int)c->dma_desc_num; h->frames = (int)c->dma_frame_num;
    *(tx ? tx : rx) = (i2s_chan_handle_t)h;
    return ESP_OK;
}
esp_err_t __wrap_i2s_channel_init_std_mode(i2s_chan_handle_t h, const i2s_std_config_t *c) { ((chan_t *)h)->rate = (int)c->clk_cfg.sample_rate_hz; return ESP_OK; }
esp_err_t __wrap_i2s_channel_init_pdm_rx_mode(i2s_chan_handle_t h, const void *c) { (void)h; (void)c; return ESP_OK; }
esp_err_t __wrap_i2s_channel_register_event_callback(i2s_chan_handle_t h, const i2s_event_callbacks_t *cb, void *ctx) { (void)h; (void)cb; (void)ctx; return ESP_OK; }
esp_err_t __wrap_i2s_channel_enable(i2s_chan_handle_t h) { chan_t *c = (chan_t *)h; c->on = true; c->end = esp_timer_get_time(); return ESP_OK; }
esp_err_t __wrap_i2s_channel_disable(i2s_chan_handle_t h) { ((chan_t *)h)->on = false; return ESP_OK; }
esp_err_t __wrap_i2s_del_channel(i2s_chan_handle_t h) { free(h); return ESP_OK; }
static void until(int64_t t) { int64_t left = t - esp_timer_get_time(); if (left > 0) vTaskDelay(pdMS_TO_TICKS(left / 1000) + 1); }
esp_err_t __wrap_i2s_channel_write(i2s_chan_handle_t h, const void *p, size_t n, size_t *wrote, uint32_t ms) {
    (void)ms;
    chan_t *c = (chan_t *)h;
    /* アンプが入っていれば、鳴らした高さで加速度センサーを揺らす */
    const int16_t *v = p;
    int cross = 0, from = 0, to = 0, top = 0, was = 0;
    for (int i = 0; i < (int)(n / 2); i++) {
#if CONFIG_IDF_TARGET_ESP32
        int s = v[i ^ 1];                                     /* ESP32 の 16 ビット・モノラルは、2 つずつ逆の順 */
#else
        int s = v[i];
#endif
        if (abs(s) > top) top = abs(s);
        if (i && (was < 0) != (s < 0)) { if (!cross++) from = i; to = i; }
        was = s;
    }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (top > 3000 && cross > 2 && fake_state().amp) fake_shake(1.7f, (float)(cross - 1) / 2 * (float)c->rate / (float)(to - from)); else if (top == 0) fake_shake(0, 0);
    xSemaphoreGive(s_lock);
    int64_t now = esp_timer_get_time();
    if (c->end < now) c->end = now;
    c->end += (int64_t)n / 2 * 1000000 / c->rate;
    until(c->end - (int64_t)c->slices * c->frames * 1000000 / c->rate);
    *wrote = n;
    return ESP_OK;
}
esp_err_t __wrap_i2s_channel_read(i2s_chan_handle_t h, void *p, size_t n, size_t *got, uint32_t ms) {
    (void)ms;
    chan_t *c = (chan_t *)h;
    c->end += (int64_t)n / 4 * 1000000 / c->rate;
    until(c->end);
    for (size_t i = 0; i < n / 2; i++) ((int16_t *)p)[i] = (int16_t)(rand() % 200 - 100);
    *got = n;
    return ESP_OK;
}

/* ---- Bluetooth: 無い。SDK は、始められなかったものとして進む ---- */
esp_err_t __wrap_nimble_port_init(void) { ESP_LOGW(TAG, "no Bluetooth in the emulator"); return ESP_FAIL; }
/* the OBD adapter, on the serial line instead */
bool __wrap_hana_ble_ready(void) { return s_plugged; }
bool __wrap_hana_ble_connected(void) { return s_linked; }
bool __wrap_hana_ble_connect(void) {
    if (!s_plugged) { vTaskDelay(pdMS_TO_TICKS(500)); return false; }
    xStreamBufferReset(s_obd);
    return s_linked = true;
}
void __wrap_hana_ble_disconnect(void) { s_linked = false; }
void __wrap_hana_ble_remember(void) {}
void __wrap_hana_ble_forget(void) {}
const char *__wrap_hana_ble_name(void) { return s_linked ? "EMULATED" : ""; }
int __wrap_hana_ble_interval_ms(void) { return s_linked ? 15 : 0; }
static int obd_write(void *ctx, const char *p, size_t n, int64_t before) { (void)ctx; (void)before; return s_linked && uart_write_bytes(UART_NUM_1, p, n) == (int)n ? 1 : -1; }
static int obd_read(void *ctx, char *p, size_t cap, int ms) {
    (void)ctx;
    int64_t to = esp_timer_get_time() + ms * 1000LL;
    do {
        size_t n = xStreamBufferReceive(s_obd, p, cap, pdMS_TO_TICKS(ms < 100 ? ms : 100));
        if (n) return (int)n;
        if (!s_linked) return -1;
    } while (esp_timer_get_time() < to);
    return 0;
}
static int64_t obd_now(void *ctx) { (void)ctx; return esp_timer_get_time() / 1000; }
static void obd_sleep(void *ctx, int ms) { (void)ctx; vTaskDelay(pdMS_TO_TICKS(ms)); }
hana_elm_io_t __wrap_hana_ble_io(void) { return (hana_elm_io_t){.write = obd_write, .read = obd_read, .now_ms = obd_now, .sleep_ms = obd_sleep}; }
/* 「名乗れていないので起動し直す」という SDK の見張りも、ここでは切る */
void __wrap_muse_bootguard_set_still_reachable(bool (*f)(void)) { (void)f; }
void __wrap_muse_bootguard_set_reachable(bool (*f)(void)) { (void)f; }
/* 電圧計の校正は、エミュレーターに無い部品の返事を待ち続ける */
void __wrap_adc_calc_hw_calibration_code(int unit, int atten) { (void)unit; (void)atten; }
