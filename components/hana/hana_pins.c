/* SPDX-License-Identifier: MIT
 * プログラムが使う端子（hw.pin・hw.leds・hw.serial）と、差し込み口の GPS（hana_gps.c）の線。使ってよい端子は機種ごとに hana_hw() の pins が決める。
 * 画面・音・外付けの RAM・USB の端子は、そこに入っていないので触れない。 */
#include "hana_hw.h"

#include <stdio.h>
#include <string.h>

#include "driver/gpio.h"
#include "driver/ledc.h"
#include "driver/rmt_encoder.h"
#include "driver/rmt_tx.h"
#include "driver/uart.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#define SERIAL UART_NUM_1
#define GPS UART_NUM_2                          /* プログラムの hw.serial とは別の口 */
#define PWMS 4
static int s_pwm[PWMS] = {-1, -1, -1, -1};     /* 明るさを変えて出している端子 */
static uint64_t s_out;                          /* 出力にしてある端子 */
static uint64_t s_plain, s_down;                /* 引き上げ無しで読んでいる端子（'in'・'down'）、そのうち引き下げているもの。GPS を探したあとで、元に戻す */
static int s_rx = -1, s_tx = -1;
static char s_why[110];

/* ---- GPS の線。探している間は、プログラムや I2C が欲しがったら譲る。見つけたら（hana_gps_keep）譲らない ---- */
static SemaphoreHandle_t s_gps_lock;
static int s_gps = -1;
static bool s_gps_kept;
#if HANA_BENCH
static bool s_gps_echo;
#endif
static void gps_end(void) {
    const hana_hw_t *h = hana_hw();
    if (s_gps >= 0) uart_driver_delete(GPS);
    if (s_gps >= 0 && !((s_gps == h->a[0] || s_gps == h->a[1]) && hana_i2c_is_open(HANA_BUS_A))) {      /* 同時に I2C が始まっていたら、その端子を壊さない */
        gpio_reset_pin((gpio_num_t)s_gps);
        if (s_plain >> s_gps & 1) gpio_set_pull_mode((gpio_num_t)s_gps, s_down >> s_gps & 1 ? GPIO_PULLDOWN_ONLY : GPIO_FLOATING);
    }
    s_gps = -1;
    s_gps_kept = false;
}
bool hana_gps_open(int rx, int baud, int bits) {
    if (!s_gps_lock) s_gps_lock = xSemaphoreCreateMutex();
    if (!s_gps_lock) return false;
    const hana_hw_t *h = hana_hw();
    if (rx < 0 || !(h->pins >> rx & 1) || rx == s_rx || rx == s_tx || (s_out >> rx & 1) || ((rx == h->a[0] || rx == h->a[1]) && hana_i2c_is_open(HANA_BUS_A))) return false;
    xSemaphoreTake(s_gps_lock, portMAX_DELAY);
    gps_end();
    const uart_config_t c = {.baud_rate = baud, .data_bits = bits == 7 ? UART_DATA_7_BITS : UART_DATA_8_BITS, .parity = UART_PARITY_DISABLE, .stop_bits = UART_STOP_BITS_1, .source_clk = UART_SCLK_DEFAULT};
    bool ok = uart_driver_install(GPS, 1280, 0, 0, NULL, 0) == ESP_OK;
    if (ok && (uart_param_config(GPS, &c) != ESP_OK || uart_set_pin(GPS, UART_PIN_NO_CHANGE, rx, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE) != ESP_OK)) { uart_driver_delete(GPS); ok = false; }
    if (ok) s_gps = rx;
#if HANA_BENCH
    if (ok && s_gps_echo) uart_set_loop_back(GPS, true);
#endif
    xSemaphoreGive(s_gps_lock);
    return ok;
}
#if HANA_BENCH                                              /* 受信機のまね: 自分の送る線を、本物の部品の中で受ける線につなぐ（>hana_gps=1） */
void hana_gps_say(const char *text) {
    s_gps_echo = text != NULL;
    if (!s_gps_lock || !text) return;
    xSemaphoreTake(s_gps_lock, portMAX_DELAY);
    if (s_gps >= 0) { uart_set_loop_back(GPS, true); uart_write_bytes(GPS, text, strlen(text)); }
    xSemaphoreGive(s_gps_lock);
}
#endif
void hana_gps_keep(void) { s_gps_kept = true; }
void hana_gps_close(void) {
    if (!s_gps_lock) return;
    xSemaphoreTake(s_gps_lock, portMAX_DELAY);
    gps_end();
    xSemaphoreGive(s_gps_lock);
}
int hana_gps_read(uint8_t *out, size_t cap) {               /* -1: 線はもう無い（譲った） */
    if (!s_gps_lock) return -1;
    xSemaphoreTake(s_gps_lock, portMAX_DELAY);
    int n = s_gps < 0 ? -1 : uart_read_bytes(GPS, out, (uint32_t)cap, 0);
    xSemaphoreGive(s_gps_lock);
    return n;
}
bool hana_gps_give_way(int pin) {
    if (s_gps != pin) return true;
    if (s_gps_kept) return false;
    hana_gps_close();
    return true;
}

static const char *refuse(int pin, bool drive) {
    const hana_hw_t *h = hana_hw();
    if (pin < 0 || pin > 48 || !(h->pins >> pin & 1)) {
        int n = snprintf(s_why, sizeof(s_why), "pin %d belongs to the gadget itself. Free ones:", pin);
        for (int i = 0; i < 49 && n < (int)sizeof(s_why) - 5; i++) if (h->pins >> i & 1) n += snprintf(s_why + n, sizeof(s_why) - (size_t)n, " %d", i);
        return s_why;
    }
    if (drive && (h->inputs >> pin & 1)) { snprintf(s_why, sizeof(s_why), "pin %d can only be read, not driven", pin); return s_why; }
    if (pin == s_rx || pin == s_tx) { snprintf(s_why, sizeof(s_why), "pin %d is in use by hw.serial: close that first", pin); return s_why; }
    if (!hana_gps_give_way(pin)) { snprintf(s_why, sizeof(s_why), "a satellite receiver is on pin %d and read already: car.get('lat'), 'lon', 'altitude'", pin); return s_why; }
    return NULL;
}
const char *hana_pin_refuse(int pin) { return refuse(pin, true); }
static void pwm_end(int pin) {
    for (int i = 0; i < PWMS; i++) if (s_pwm[i] == pin) { ledc_stop(LEDC_LOW_SPEED_MODE, (ledc_channel_t)(LEDC_CHANNEL_2 + i), 0); s_pwm[i] = -1; }
}
const char *hana_pin_mode(int pin, int mode) {
    const char *no = refuse(pin, mode == 3 || mode == 4);
    if (no) return no;
    const hana_hw_t *h = hana_hw();
    if (pin == h->a[0] || pin == h->a[1]) hana_i2c_release(HANA_BUS_A);
    pwm_end(pin);
    gpio_reset_pin((gpio_num_t)pin);
    s_out &= ~(1ULL << pin);
    s_plain &= ~(1ULL << pin);
    s_down &= ~(1ULL << pin);
    if (mode < 0) return NULL;
    if ((mode == 1 || mode == 2) && (h->inputs >> pin & 1)) { snprintf(s_why, sizeof(s_why), "pin %d has no pull-up or pull-down inside", pin); return s_why; }
    const gpio_config_t c = {.pin_bit_mask = 1ULL << pin, .mode = mode == 3 ? GPIO_MODE_INPUT_OUTPUT : mode == 4 ? GPIO_MODE_INPUT_OUTPUT_OD : GPIO_MODE_INPUT,
                             .pull_up_en = mode == 1 || mode == 4 ? GPIO_PULLUP_ENABLE : GPIO_PULLUP_DISABLE, .pull_down_en = mode == 2 ? GPIO_PULLDOWN_ENABLE : GPIO_PULLDOWN_DISABLE};
    if (gpio_config(&c) != ESP_OK) return "the pin couldn't be set up";
    if (mode == 3 || mode == 4) s_out |= 1ULL << pin;
    if (mode == 0 || mode == 2) s_plain |= 1ULL << pin;
    if (mode == 2) s_down |= 1ULL << pin;
    return NULL;
}
bool hana_pin_driven(int pin) { return pin >= 0 && pin < 64 && (s_out >> pin & 1); }
const char *hana_pin_write(int pin, int level) {
    const char *no = refuse(pin, true);
    if (no) return no;
    if (!(s_out >> pin & 1) && (no = hana_pin_mode(pin, 3))) return no;
    return gpio_set_level((gpio_num_t)pin, level != 0) == ESP_OK ? NULL : "the pin couldn't be driven";
}
const char *hana_pin_read(int pin, int *level) {
    const char *no = refuse(pin, false);
    if (no) return no;
    gpio_input_enable((gpio_num_t)pin);
    *level = gpio_get_level((gpio_num_t)pin);
    return NULL;
}
const char *hana_pin_analog(int pin, int *mv) {
    const char *no = refuse(pin, false);
    if (no) return no;
    adc_unit_t unit;
    adc_channel_t ch;
    if (adc_oneshot_io_to_channel(pin, &unit, &ch) != ESP_OK) { snprintf(s_why, sizeof(s_why), "pin %d can't measure a voltage", pin); return s_why; }
    adc_oneshot_unit_handle_t u;
    if (adc_oneshot_new_unit(&(adc_oneshot_unit_init_cfg_t){.unit_id = unit}, &u) != ESP_OK) return "the voltmeter is busy";
    const adc_oneshot_chan_cfg_t c = {.atten = ADC_ATTEN_DB_12, .bitwidth = ADC_BITWIDTH_DEFAULT};
    adc_cali_handle_t k = NULL;
    int sum = 0, raw = 0, got = 0;
    bool ok = adc_oneshot_config_channel(u, ch, &c) == ESP_OK;
    for (int i = 0; ok && i < 8; i++) if (adc_oneshot_read(u, ch, &raw) == ESP_OK) { sum += raw; got++; }
#if ADC_CALI_SCHEME_CURVE_FITTING_SUPPORTED
    adc_cali_create_scheme_curve_fitting(&(adc_cali_curve_fitting_config_t){.unit_id = unit, .chan = ch, .atten = c.atten, .bitwidth = c.bitwidth}, &k);
#else
    adc_cali_create_scheme_line_fitting(&(adc_cali_line_fitting_config_t){.unit_id = unit, .atten = c.atten, .bitwidth = c.bitwidth}, &k);
#endif
    if (got && (!k || adc_cali_raw_to_voltage(k, sum / got, mv) != ESP_OK)) *mv = sum / got * 3100 / 4095;
#if ADC_CALI_SCHEME_CURVE_FITTING_SUPPORTED
    if (k) adc_cali_delete_scheme_curve_fitting(k);
#else
    if (k) adc_cali_delete_scheme_line_fitting(k);
#endif
    adc_oneshot_del_unit(u);
    return got ? NULL : "the voltage couldn't be measured (the radio may be using that voltmeter: try another pin)";
}
const char *hana_pin_pwm(int pin, int hz, int per_mille) {
    const char *no = refuse(pin, true);
    if (no) return no;
    if (hz < 1 || hz > 40000) return "the frequency must be 1 to 40000 Hz";
    int at = -1;
    for (int i = 0; i < PWMS; i++) if (s_pwm[i] == pin) at = i;
    for (int i = 0; i < PWMS && at < 0; i++) if (s_pwm[i] < 0) at = i;
    if (at < 0) return "four pins at most can have pwm";
    const ledc_timer_config_t t = {.speed_mode = LEDC_LOW_SPEED_MODE, .duty_resolution = hz > 10000 ? LEDC_TIMER_10_BIT : LEDC_TIMER_12_BIT, .timer_num = (ledc_timer_t)at, .freq_hz = (uint32_t)hz, .clk_cfg = LEDC_AUTO_CLK};
    const uint32_t full = hz > 10000 ? 1023 : 4095;
    const ledc_channel_config_t c = {.gpio_num = pin, .speed_mode = LEDC_LOW_SPEED_MODE, .channel = (ledc_channel_t)(LEDC_CHANNEL_2 + at), .timer_sel = (ledc_timer_t)at, .duty = full * (uint32_t)per_mille / 1000};
    if (ledc_timer_config(&t) != ESP_OK || ledc_channel_config(&c) != ESP_OK) return "that frequency isn't possible";
    s_pwm[at] = pin;
    s_out |= 1ULL << pin;
    return NULL;
}

/* 光の粒: 1 ビット 1.2 us（0 = 高 0.3、1 = 高 0.9）。色は 緑・赤・青 の順 */
const char *hana_leds(int pin, const uint8_t *rgb, int count) {
    const char *no = refuse(pin, true);
    if (no) return no;
    if (count < 1 || count > 300) return "1 to 300 lights";
    uint8_t *b = heap_caps_malloc((size_t)count * 3, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (!b) return "out of memory";
    for (int i = 0; i < count; i++) { b[i * 3] = rgb[i * 3 + 1]; b[i * 3 + 1] = rgb[i * 3]; b[i * 3 + 2] = rgb[i * 3 + 2]; }
    rmt_channel_handle_t ch = NULL;
    rmt_encoder_handle_t e = NULL;
    const rmt_tx_channel_config_t c = {.gpio_num = (gpio_num_t)pin, .clk_src = RMT_CLK_SRC_DEFAULT, .resolution_hz = 10000000, .mem_block_symbols = 64, .trans_queue_depth = 1};
    const rmt_bytes_encoder_config_t k = {.bit0 = {.duration0 = 3, .level0 = 1, .duration1 = 9, .level1 = 0}, .bit1 = {.duration0 = 9, .level0 = 1, .duration1 = 3, .level1 = 0}, .flags.msb_first = 1};
    const rmt_transmit_config_t once = {.loop_count = 0};
    bool ok = rmt_new_tx_channel(&c, &ch) == ESP_OK && rmt_new_bytes_encoder(&k, &e) == ESP_OK && rmt_enable(ch) == ESP_OK;
    ok = ok && rmt_transmit(ch, e, b, (size_t)count * 3, &once) == ESP_OK && rmt_tx_wait_all_done(ch, 100) == ESP_OK;
    if (ch) { rmt_disable(ch); rmt_del_channel(ch); }
    if (e) rmt_del_encoder(e);
    heap_caps_free(b);
    s_out &= ~(1ULL << pin);
    return ok ? NULL : "the lights couldn't be driven";
}

void hana_serial_close(void) {
    if (s_rx < 0 && s_tx < 0) return;
    uart_driver_delete(SERIAL);
    s_rx = s_tx = -1;
}
const char *hana_serial_open(int rx, int tx, int baud) {
    hana_serial_close();
    const char *no = rx >= 0 ? refuse(rx, false) : NULL;
    if (!no && tx >= 0) no = refuse(tx, true);
    if (no) return no;
    if (rx < 0 && tx < 0) return "this gadget has no serial socket: give rx and tx pins";
    if (baud < 300 || baud > 921600) return "the speed must be 300 to 921600 baud";
    const uart_config_t c = {.baud_rate = baud, .data_bits = UART_DATA_8_BITS, .parity = UART_PARITY_DISABLE, .stop_bits = UART_STOP_BITS_1, .source_clk = UART_SCLK_DEFAULT};
    if (uart_driver_install(SERIAL, 4096, 0, 0, NULL, 0) != ESP_OK) return "the serial port is busy";
    if (uart_param_config(SERIAL, &c) != ESP_OK || uart_set_pin(SERIAL, tx >= 0 ? tx : UART_PIN_NO_CHANGE, rx >= 0 ? rx : UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE) != ESP_OK) { uart_driver_delete(SERIAL); return "the serial port couldn't be set up"; }
    s_rx = rx;
    s_tx = tx;
    return NULL;
}
bool hana_serial_is_open(void) { return s_rx >= 0 || s_tx >= 0; }
int hana_serial_read(uint8_t *out, size_t cap) { return s_rx < 0 ? 0 : uart_read_bytes(SERIAL, out, (uint32_t)cap, 0); }
const char *hana_serial_write(const uint8_t *b, size_t n) {
    if (s_tx < 0) return "hw.serial isn't open, or has no tx pin";
    return uart_write_bytes(SERIAL, b, n) == (int)n ? NULL : "not everything was sent";
}
