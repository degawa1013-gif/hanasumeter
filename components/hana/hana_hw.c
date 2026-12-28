/* SPDX-License-Identifier: MIT
 * 本体の部品のうち、ESP-IDF に頼る所: I2C と画面。電源と見分けは hana_chips.c、手順の出どころは docs/BOARDS.md */
#include "hana_hw.h"
#include "hana_tune.h"

#include <string.h>

#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "driver/spi_master.h"
#include "esp_lcd_ili9341.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_vendor.h"
#include "esp_log.h"
#include "esp_rom_sys.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

static const char *TAG = "hana.hw";

#if HANA_S3                           /* CoreS3 の仲間 */
#define SDA 12
#define SCL 11
#define LCD_MOSI 37
#define LCD_CLK 36
#define LCD_CS 3
#define LCD_DC 35                     /* SD カードの返事の線と共用。SD カードは使わない */
#define SD_MISO 35
#else                                 /* Core2 の仲間 */
#define SDA 21
#define SCL 22
#define LCD_MOSI 23
#define LCD_CLK 18
#define LCD_CS 5
#define LCD_DC 15
#define SD_MISO 38
#endif
#define SD_CS 4
#define LCD_SPI SPI2_HOST

static hana_hw_t s_hw = {.name = "unknown", .id = "unknown", .a = {-1, -1}, .b = {-1, -1}, .c = {-1, -1}, .touch_int = -1};
const hana_hw_t *hana_hw(void) { return &s_hw; }
void hana_wait_us(int us) { if (us >= 2000) vTaskDelay(pdMS_TO_TICKS((us + 999) / 1000) + 1); else esp_rom_delay_us((uint32_t)us); }

/* ---- I2C ---- */

#define DEVICES 12
static i2c_master_bus_handle_t s_bus[HANA_BUSES];
static struct { int bus; uint8_t address; i2c_master_dev_handle_t h; } s_dev[DEVICES];
static SemaphoreHandle_t s_lock;

static bool bus_open(int bus) {
    if (s_bus[bus]) return true;
    int sda = bus == HANA_BUS_INSIDE ? SDA : s_hw.a[0], scl = bus == HANA_BUS_INSIDE ? SCL : s_hw.a[1];
    if (sda < 0 || (bus == HANA_BUS_A && !(hana_gps_give_way(sda) && hana_gps_give_way(scl)))) return false;
    const i2c_master_bus_config_t c = {.i2c_port = bus == HANA_BUS_INSIDE ? I2C_NUM_1 : I2C_NUM_0, .sda_io_num = sda, .scl_io_num = scl, .clk_source = I2C_CLK_SRC_DEFAULT, .glitch_ignore_cnt = 7, .flags.enable_internal_pullup = bus != HANA_BUS_INSIDE};
    return i2c_new_master_bus(&c, &s_bus[bus]) == ESP_OK;
}
bool hana_i2c_is_open(int bus) { return s_bus[bus] != NULL; }
void hana_i2c_release(int bus) {
    if (!s_lock || bus == HANA_BUS_INSIDE || !s_bus[bus]) return;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    for (int i = 0; i < DEVICES; i++) if (s_dev[i].h && s_dev[i].bus == bus) { i2c_master_bus_rm_device(s_dev[i].h); s_dev[i].h = NULL; }
    i2c_del_master_bus(s_bus[bus]);
    s_bus[bus] = NULL;
    xSemaphoreGive(s_lock);
}
static i2c_master_dev_handle_t device(int bus, uint8_t address) {
    int free = -1;
    for (int i = 0; i < DEVICES; i++) { if (s_dev[i].h && s_dev[i].bus == bus && s_dev[i].address == address) return s_dev[i].h; if (!s_dev[i].h && free < 0) free = i; }
    if (free < 0) {                    /* いっぱい: 差し込み口のものを 1 つ捨てる（中の部品は、起動のときに全部並ぶ） */
        for (int i = 0; i < DEVICES && free < 0; i++) if (s_dev[i].bus != HANA_BUS_INSIDE) free = i;
        if (free < 0) return NULL;
        i2c_master_bus_rm_device(s_dev[free].h);
        s_dev[free].h = NULL;
    }
    const i2c_device_config_t c = {.device_address = address, .scl_speed_hz = bus == HANA_BUS_INSIDE ? 400000 : 100000};
    if (i2c_master_bus_add_device(s_bus[bus], &c, &s_dev[free].h) != ESP_OK) { s_dev[free].h = NULL; return NULL; }
    s_dev[free].bus = bus;
    s_dev[free].address = address;
    return s_dev[free].h;
}
bool hana_i2c(int bus, uint8_t address, const uint8_t *tx, size_t ntx, uint8_t *rx, size_t nrx) {
    if (!s_lock || bus < 0 || bus >= HANA_BUSES) return false;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    i2c_master_dev_handle_t d = bus_open(bus) ? device(bus, address) : NULL;
    esp_err_t e = !d ? ESP_FAIL : ntx && nrx ? i2c_master_transmit_receive(d, tx, ntx, rx, nrx, 50) : ntx ? i2c_master_transmit(d, tx, ntx, 50) : nrx ? i2c_master_receive(d, rx, nrx, 50) : i2c_master_probe(s_bus[bus], address, 20);
    xSemaphoreGive(s_lock);
    return e == ESP_OK;
}
int hana_i2c_scan(int bus, uint8_t *out, int cap) {
    if (!s_lock) return -1;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    bool open = bus_open(bus);
    int n = 0;
    for (int a = 0x08; open && a < 0x78 && n < cap; a++) {
        int yes = 0;                   /* 1 度だけなら、居ない番地が答えたように見えることがある（実機で確認） */
        while (yes < 3 && i2c_master_probe(s_bus[bus], (uint16_t)a, 3) == ESP_OK) yes++;
        if (yes == 3) out[n++] = (uint8_t)a;
    }
    xSemaphoreGive(s_lock);
    if (open && !n) hana_i2c_release(bus);     /* 何も挿さっていない口は、放しておく（GPS を探せるように） */
    return open ? n : bus == HANA_BUS_A && s_hw.a[0] >= 0 ? HANA_I2C_TAKEN : -1;
}
const char *hana_hw_part(uint8_t address) {
    switch (address) {
    case 0x34: return s_hw.pmu == HANA_PMU_AXP192 ? "AXP192 power" : s_hw.pmu == HANA_PMU_AXP2101 ? "AXP2101 power" : "power chip";
    case 0x51: return "BM8563 clock";
    case 0x38: return "FT6336U touch";
    case 0x2E: return "CHSC6540 touch";
    case 0x68: case 0x69: return s_hw.imu_at != address ? address == 0x68 && HANA_S3 ? "head touch (StackChan)" : "motion sensor" : s_hw.imu == HANA_IMU_BMI270 ? "BMI270 motion" : s_hw.imu == HANA_IMU_MPU6886 ? "MPU6886 motion" : "motion sensor";
    case 0x40: return HANA_S3 ? "ES7210 microphone" : "INA3221 power meter";
    case 0x36: return HANA_S3 ? "AW88298 speaker" : NULL;
    case 0x58: return HANA_S3 ? "AW9523B switches" : NULL;
    case 0x21: return HANA_S3 ? "GC0308 camera" : NULL;
    case 0x23: return HANA_S3 ? "LTR-553 light and distance" : NULL;
    case 0x10: return HANA_S3 ? "BMM150 compass (behind the motion sensor)" : NULL;
    case 0x35: return "ATECC608 secure chip";
    case 0x6F: return HANA_S3 ? "StackChan's body (motors and lights)" : NULL;
    default: return NULL;
    }
}

static int64_t s_up;                   /* 画面の部品を起こした時刻 */
bool hana_hw_start(void) {
    if (!s_lock) s_lock = xSemaphoreCreateMutex();
#if HANA_BENCH                          /* 試験用の本体だけ: 書く前の、電源の部品の中身（冷えた状態からの起動かどうかが分かる） */
    for (int r = 0; r < 0xA0; r++) { uint8_t reg = (uint8_t)r, v = 0; bool got = hana_i2c(HANA_BUS_INSIDE, 0x34, &reg, 1, &v, 1); if (r % 16 == 0) printf("%s@hana_was %02x:", r ? "\n" : "", r); printf(got ? " %02x" : " --", v); }
    printf("\n@hana_was end\n");
#endif
    bool ok = hana_chips_start(&s_hw);
    s_up = esp_timer_get_time();
    if (s_hw.pmu == HANA_PMU_NONE) { ESP_LOGE(TAG, "unknown power chip (id 0x%02x): nothing was written to it", s_hw.pmu_id); return false; }
    if (!ok) ESP_LOGW(TAG, "some parts didn't take their settings");
    ESP_LOGI(TAG, "%s (%s): power chip 0x%02x, motion %d at 0x%02x, touch 0x%02x, clock %d, microphone %d", s_hw.name, s_hw.id, s_hw.pmu_id, s_hw.imu, s_hw.imu_at, s_hw.touch_at, s_hw.rtc, s_hw.mic);
    return true;
}
void hana_lcd_light(int percent) {
    percent = percent < 0 ? 0 : percent > 100 ? 100 : percent;
    int least = hana_tune()->dimmest;
    hana_chips_light(&s_hw, percent ? least + percent * (100 - least) / 100 : 0);
}
void hana_hw_vibrate(bool on) { hana_chips_shake(&s_hw, on); }
void hana_hw_sound(hana_sound_t what) { if (!hana_chips_sound(&s_hw, what)) ESP_LOGW(TAG, "the sound chips didn't take their settings"); }

/* ---- 画面 ---- */

/* 画面の部品は、受け取る線（MOSI）をそのまま使って返事をするので、速い SPI では聞けない。起動のときに 1 度だけ、線を手で動かして種類を聞く（M5GFX と同じやり方） */
static void clock_out(uint8_t v) {
    for (int i = 7; i >= 0; i--) { gpio_set_level(LCD_MOSI, v >> i & 1); esp_rom_delay_us(1); gpio_set_level(LCD_CLK, 1); esp_rom_delay_us(1); gpio_set_level(LCD_CLK, 0); }
}
static uint8_t clock_in(void) {
    uint8_t v = 0;
    for (int i = 0; i < 8; i++) { esp_rom_delay_us(1); v = (uint8_t)(v << 1 | gpio_get_level(LCD_MOSI)); gpio_set_level(LCD_CLK, 1); esp_rom_delay_us(1); gpio_set_level(LCD_CLK, 0); }
    return v;
}
static void lcd_say(uint8_t cmd, const uint8_t *data, int n) {
    gpio_set_level(LCD_CS, 0); gpio_set_level(LCD_DC, 0); clock_out(cmd);
    gpio_set_level(LCD_DC, 1); for (int i = 0; i < n; i++) clock_out(data[i]);
    gpio_set_level(LCD_DC, 0); clock_out(0); gpio_set_level(LCD_CS, 1);
}
static uint8_t lcd_hear(uint8_t cmd, uint8_t index) {          /* index 番目のパラメータ（下の 7 ビット） */
    lcd_say(0xD9, (const uint8_t[]){0x10 | index}, 1);
    gpio_set_level(LCD_CS, 0); gpio_set_level(LCD_DC, 0); clock_out(cmd);
    gpio_set_level(LCD_DC, 1);
    gpio_set_direction(LCD_MOSI, GPIO_MODE_INPUT);
    esp_rom_delay_us(1); gpio_set_level(LCD_CLK, 1); esp_rom_delay_us(1); gpio_set_level(LCD_CLK, 0);   /* 1 ビットは空 */
    uint8_t v = clock_in();
    gpio_set_level(LCD_CS, 1);
    gpio_set_level(LCD_MOSI, 0);
    gpio_set_direction(LCD_MOSI, GPIO_MODE_INPUT_OUTPUT);
    gpio_set_level(LCD_DC, 0); clock_out(0);
    return v >> 1 & 0x7F;
}
static char s_kind;                    /* 'C' か 'E'。0: 名乗らなかった */
static uint8_t s_key[4];
static void lcd_ask(void) {
    const gpio_config_t out = {.pin_bit_mask = 1ULL << LCD_MOSI | 1ULL << LCD_CLK | 1ULL << LCD_CS | 1ULL << LCD_DC | 1ULL << SD_CS, .mode = GPIO_MODE_INPUT_OUTPUT};
    gpio_set_level(LCD_CS, 1); gpio_set_level(SD_CS, 1); gpio_set_level(LCD_CLK, 0);
    gpio_config(&out);
    /* 差してある SD カードを、SPI のつなぎ方にしておく。しないと、画面あての信号に答えて、じゃまをすることがある */
    for (int i = 0; i < 10; i++) clock_out(0xFF);
    gpio_set_level(SD_CS, 0);
    for (int i = 0; i < 8; i++) clock_out((const uint8_t[]){0x40, 0, 0, 0, 0, 0x95, 0xFF, 0xFF}[i]);
    gpio_set_level(SD_CS, 1);
    clock_out(0xFF);
    for (int turn = 0; turn < 12 && !s_kind; turn++) {
        lcd_say(0xD9, (const uint8_t[]){0}, 1); lcd_say(0xDD, (const uint8_t[]){1}, 1); lcd_say(0xCB, (const uint8_t[]){0x1C}, 1);
        s_key[0] = lcd_hear(0xDD, 1); s_key[1] = lcd_hear(0xCB, 1);
        lcd_say(0xD9, (const uint8_t[]){0}, 1);
        if (s_key[0] == 0x01 && s_key[1] == 0x1C) { s_kind = 'E'; break; }
        lcd_say(0xC8, (const uint8_t[]){0xFF, 0x93, 0x42}, 3);
        s_key[2] = lcd_hear(0xD3, 2); s_key[3] = lcd_hear(0xD3, 3);
        lcd_say(0xD9, (const uint8_t[]){0}, 1);
        if (s_key[2] == 0x13 && s_key[3] == 0x42) s_kind = 'C';
        else vTaskDelay(pdMS_TO_TICKS(10));
    }
    ESP_LOGI(TAG, "panel: %s (%02x %02x %02x %02x)", hana_lcd_name() ? hana_lcd_name() : "didn't say its name, taken for an ILI9342C", s_key[0], s_key[1], s_key[2], s_key[3]);
    const int pins[] = {LCD_MOSI, LCD_CLK, LCD_CS, LCD_DC};
    for (int i = 0; i < 4; i++) gpio_reset_pin((gpio_num_t)pins[i]);
}
const char *hana_lcd_name(void) { return s_kind == 'C' ? "ILI9342C" : s_kind == 'E' ? "ILI9342E" : NULL; }

/* ILI9342E（2026 年から混じっている）は、起こし方が違う。出どころ: Espressif の m5stack_core_s3（Apache-2.0） */
#define D(...) (const uint8_t[]){__VA_ARGS__}, sizeof((const uint8_t[]){__VA_ARGS__})
static const ili9341_lcd_init_cmd_t START_E[] = {
    {0xCF, D(0x00, 0xAA, 0xE0), 0}, {0xED, D(0x67, 0x03, 0x12, 0x81), 0}, {0xE8, D(0x8A, 0x01, 0x78), 0}, {0xCB, D(0x39, 0x2C, 0x00, 0x34, 0x02), 0}, {0xF7, D(0x20), 0}, {0xF7, D(0x20), 0}, {0xEA, D(0x00, 0x00), 0},
    {0xC0, D(0x23), 0}, {0xC1, D(0x11), 0}, {0xC5, D(0x43, 0x4C), 0}, {0xC7, D(0xA0), 0}, {0xB1, D(0x00, 0x1B), 0}, {0xF2, D(0x00), 0}, {0x26, D(0x01), 0},
    {0xE0, D(0x1F, 0x36, 0x36, 0x3A, 0x0C, 0x05, 0x4F, 0x87, 0x3C, 0x08, 0x11, 0x35, 0x19, 0x13, 0x00), 0}, {0xE1, D(0x00, 0x09, 0x09, 0x05, 0x13, 0x0A, 0x30, 0x78, 0x43, 0x07, 0x0E, 0x0A, 0x26, 0x2C, 0x1F), 0},
    {0xB7, D(0x07), 0}, {0xB6, D(0x08, 0x82, 0x27), 0},
    {0xDD, D(0x01), 0}, {0x3A, D(0x55), 0}, {0x21, NULL, 0, 0}, {0x36, D(0x08), 0}, {0xD5, D(0x00), 0}, {0xB1, D(0x22), 0}, {0xC8, D(0x38), 0}, {0xCB, D(0x1C), 0}, {0xC9, D(0x1A), 0}, {0xCA, D(0x1A), 0}, {0xB7, D(0x5A, 0x41, 0x11, 0x19), 0},
    {0xE4, D(0x04, 0x08, 0x11, 0x06, 0x12, 0x07, 0x3A, 0x76, 0x47, 0x07, 0x0F, 0x0A, 0x11, 0x19, 0x05), 0}, {0xE5, D(0x02, 0x03, 0x07, 0x06, 0x12, 0x07, 0x36, 0x5F, 0x48, 0x06, 0x10, 0x0C, 0x16, 0x14, 0x09), 0},
    {0x11, NULL, 0, 120}, {0x29, NULL, 0, 120},
};

static esp_lcd_panel_handle_t s_panel;
static esp_lcd_panel_io_handle_t s_io;
bool hana_lcd_new(hana_panel_t *panel, hana_panel_io_t *io, size_t max_bytes) {
    while (esp_timer_get_time() - s_up < 130000) vTaskDelay(pdMS_TO_TICKS(10));      /* 起こして 0.12 秒より早く話しかけると、映らないことがある */
    lcd_ask();
    const ili9341_vendor_config_t e = {.init_cmds = START_E, .init_cmds_size = sizeof(START_E) / sizeof(START_E[0])};
    const spi_bus_config_t bus = {.sclk_io_num = LCD_CLK, .mosi_io_num = LCD_MOSI, .miso_io_num = -1, .quadwp_io_num = -1, .quadhd_io_num = -1, .max_transfer_sz = (int)max_bytes};
    const esp_lcd_panel_io_spi_config_t c = {.dc_gpio_num = LCD_DC, .cs_gpio_num = LCD_CS, .pclk_hz = 40000000, .lcd_cmd_bits = 8, .lcd_param_bits = 8, .trans_queue_depth = 10};
    const esp_lcd_panel_dev_config_t p = {.reset_gpio_num = -1, .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_BGR, .bits_per_pixel = 16, .vendor_config = s_kind == 'E' ? (void *)&e : NULL};
    if (spi_bus_initialize(LCD_SPI, &bus, SPI_DMA_CH_AUTO) != ESP_OK) return false;
    if (esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)LCD_SPI, &c, io) != ESP_OK || esp_lcd_new_panel_ili9341(*io, &p, panel) != ESP_OK) return false;
    s_panel = *panel;
    s_io = *io;
    esp_lcd_panel_reset(*panel);
    esp_lcd_panel_init(*panel);
    esp_lcd_panel_invert_color(*panel, true);
    return true;
}
void hana_lcd_look(bool invert, bool bgr, bool turned) {
    if (!s_panel) return;
    esp_lcd_panel_invert_color(s_panel, invert);
    esp_lcd_panel_io_tx_param(s_io, 0x36, (const uint8_t[]){(uint8_t)((bgr ? 0x08 : 0) | (turned ? 0xC0 : 0))}, 1);   /* 並び順（MADCTL） */
}
