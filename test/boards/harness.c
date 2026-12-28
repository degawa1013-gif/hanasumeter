/* 全部の機種で、電源の入れ方・明かり・振動・音・電池・タッチ・加速度を、部品のまねを相手に確かめる */
#include <math.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#include "fake_chips.h"
#include "hana.h"
#include "hana_hw.h"
#include "hana_tune.h"
#include "freertos/task.h"

static int64_t s_now;
static int bad, checks;
static const char *s_what = "";
#define OK(cond, ...) do { checks++; if (!(cond)) { bad++; if (bad < 40) { printf("NG %s: ", s_what); printf(__VA_ARGS__); printf("\n"); } } } while (0)

/* hana_hw.c の代わり */
static hana_hw_t s_hw;
const hana_hw_t *hana_hw(void) { return &s_hw; }
bool hana_hw_start(void) { return hana_chips_start(&s_hw); }
int64_t fake_now(void) { return s_now; }
int64_t esp_timer_get_time(void) { return s_now; }
void vTaskDelay(TickType_t t) { s_now += t * 1000LL; }
void hana_wait_us(int us) { s_now += us; }
bool hana_i2c(int bus, uint8_t address, const uint8_t *tx, size_t ntx, uint8_t *rx, size_t nrx) { s_now += (int64_t)(ntx + nrx + 2) * 23; return bus == HANA_BUS_INSIDE && fake_i2c(address, tx, ntx, rx, nrx); }
static int s_int_low;
int gpio_get_level(int pin) { return pin == 39 ? !s_int_low : 0; }
static hana_tune_t s_t = {.sound = 1, .hear = 1, .scale = {1, 1}, .axis = {0, 1, 2}, .sign = {1, 1, 1}, .invert = true, .bgr = true, .touch_level = 22};
const hana_tune_t *hana_tune(void) { return &s_t; }
bool hana_time_valid(time_t t) { return t > 1700000000; }
void hana_test_tone(int hz, int ms) { (void)ms; fake_shake(1.7f, (float)hz); }

static void one(const fake_board_t *b, fake_world_t w, bool deep) {
    char what[120];
    snprintf(what, sizeof(what), "%s usb=%d bus=%d seed=%u nack=%d", b->id, w.usb, w.bus5v, w.seed, w.nack);
    s_what = what;
    s_now += 5000000;
    fake_start(b, w);
    int64_t t0 = s_now;
    bool fed = fake_state().sockets, foreign = fake_foreign();
    bool ok = hana_board_init();
    fake_state_t s = fake_state();
    OK(!fake_trouble[0], "%s", fake_trouble);
    OK(ok, "start failed");
    OK(strcmp(s_hw.id, b->id) == 0, "taken for %s", s_hw.id);
    OK(s_now - t0 < 2500000, "%d ms to start", (int)((s_now - t0) / 1000));
    OK(s.chip_mv >= 3300 && s.chip_mv <= 3400, "chip %d mV", s.chip_mv);
    OK(s.screen_mv >= 3200 && s.screen_mv <= 3400, "screen %d mV", s.screen_mv);
    OK(s.bus_mv >= 3300 && s.bus_mv <= 3400, "3.3 V for the sockets: %d mV", s.bus_mv);
    OK(s.screen_up && s.screen_resets >= 1, "the screen wasn't restarted");
    OK(s.touch_up && s.touch_resets >= 1, "the touch chip wasn't restarted");
    OK(s.light_mv == 0, "the light is on before the first picture");
    OK(s.motor_mv == 0, "the motor runs");
    OK(!b->s3 || s.amp_core_mv == 1800, "speaker chip %d mV", s.amp_core_mv);
    OK(s_hw.touch_at == b->touch, "touch 0x%02x", s_hw.touch_at);
    OK(s_hw.imu_at == b->imu_at, "motion at 0x%02x", s_hw.imu_at);
    OK(s_hw.mic == (b->touch != 0x2E) && s_hw.strip == (!b->s3 && b->touch == 0x38) && s_hw.vibration == (!b->s3 && b->touch == 0x38), "mic %d strip %d motor %d", s_hw.mic, s_hw.strip, s_hw.vibration);
    OK(s.sockets == (fed || !foreign), "5 V on the sockets: %d, before %d", s.sockets, fed);
    OK(!b->s3 || ((fake_reg(0x58, 4) & 0x18) == 0x18 && (fake_reg(0x58, 5) & 0x0C) == 0x0C), "an input of the port chip is driven");
    if (!deep) return;

    int last = 0;
    for (int p = 1; p <= 100; p++) { hana_chips_light(&s_hw, p); int mv = fake_state().light_mv; OK(mv >= 2450 && mv <= 3300 && mv >= last, "light %d%% = %d mV after %d", p, mv, last); last = mv; OK(fake_state().motor_mv == 0, "the light moved the motor"); }
    OK(last >= 3200, "full light is %d mV", last);
    hana_chips_shake(&s_hw, true);
    OK((fake_state().motor_mv >= 3000) == s_hw.vibration && fake_state().light_mv == last, "motor %d mV, light %d", fake_state().motor_mv, fake_state().light_mv);
    hana_chips_shake(&s_hw, false);
    OK(fake_state().motor_mv == 0 && fake_state().light_mv == last, "motor off: %d mV, light %d", fake_state().motor_mv, fake_state().light_mv);
    hana_chips_light(&s_hw, 0);
    OK(fake_state().light_mv == 0, "light off: %d mV", fake_state().light_mv);

    OK(hana_chips_sound(&s_hw, HANA_SOUND_SPEAKER) && fake_state().amp, "speaker on");
    if (b->s3) OK(fake_reg(0x36, 0x06) == 0xC3 && fake_reg(0x36, 0x0C) == 0x64, "speaker chip settings");
    OK(hana_chips_sound(&s_hw, HANA_SOUND_MIC) && !fake_state().amp, "speaker off for the microphone");
    if (b->s3) OK(fake_reg(0x40, 0x43) == 0x1B && fake_reg(0x40, 0x01) == 0x14 && fake_reg(0x40, 0x00) == 0x41, "microphone chip settings");
    hana_chips_sound(&s_hw, HANA_SOUND_OFF);
    if (b->s3) OK(fake_reg(0x40, 0x00) == 0xFF, "microphone chip off");

    bool usb = !w.usb;
    int pct = -2;
    hana_board_power(&usb, &pct);
    bool power = w.usb || (b->pmu == 0x03 && foreign && !s.sockets);
    OK(usb == power, "usb %d", usb);
    OK(b->battery ? pct == (b->pmu == 0x4A ? 72 : 65) && abs(hana_hw_battery_mv() - 3850) < 3 : pct == -1, "battery %d%% %d mV", pct, hana_hw_battery_mv());

    int x = -1, y = -1;
    hana_touch_tune();
    s_int_low = 0;
    OK(!hana_touch(&x, &y), "touched by nobody");
    fake_touch(123, 45); s_int_low = 1;
    OK(hana_touch(&x, &y) && x == 123 && y == 45, "touch %d,%d", x, y);
    fake_touch(300, 262);
    OK(hana_touch(&x, &y) && x == 300 && y == (s_hw.strip ? 262 : 239), "touch below the screen %d,%d", x, y);
    if (b->touch == 0x2E) { s_int_low = 0; OK(!hana_touch(&x, &y), "Tough: the line says nobody touches"); }
    fake_touch(-1, 0); s_int_low = 0;
    /* a program stands in for a part only where the gadget knows none */
    OK(hana_give("touch", 160, 200, 1) && !hana_touch(&x, &y) && !hana_finger(&x, &y), "a program can touch a gadget that has a touch chip");
    OK(!hana_give("accel", 0, 0, 1000) == !b->imu, "a program can stand in for the motion sensor");
    s_now += 2000000;
    s_hw.touch_at = 0;
    OK(!hana_give("touch", 160, 200, 1) && hana_touch(&x, &y) && x == 160 && y == 200 && !hana_finger(&x, &y), "a touch chip nobody knows: a program says where, but it is no finger");
    OK(!hana_give("touch", 160, 262, 1) && hana_touch(&x, &y) && y == 239, "and never on the strip: %d", y);
    OK(!hana_give("touch", 0, 0, 0) && !hana_touch(&x, &y), "nobody touches");
    s_now += 2000000;
    s_hw.touch_at = b->touch;
    OK(hana_give("usb", 1, 0, 0) != NULL && !hana_give("battery", 420, 0, 0), "USB power is known, a battery percentage may be put right");
    hana_board_power(&usb, &pct);
    OK(pct == 42, "battery %d%%", pct);
    s_now += 61000000;

    float g[3], a[3][64], still = -1, tone = -1;
    int hz = 0;
    fake_shake(0, 0);
    bool moved = false;
    for (int i = 0; i < 60; i++) { s_now += 60000; moved |= hana_moved(); }
    if (!b->imu) { OK(hana_motion(64, a[0], a[1], a[2]) == 0 && !moved && !hana_feel_tone(&still, &tone, &hz), "motion without a sensor"); }
    else {
        OK(hana_accel(g) && fabsf(g[2] - 1) < 0.02f && fabsf(g[0]) < 0.03f && !moved, "gravity %.3f %.3f %.3f moved %d", g[0], g[1], g[2], moved);
        fake_shake(300, 3);
        for (int i = 0; i < 20; i++) { s_now += 60000; moved |= hana_moved(); }
        OK(moved, "a shake wasn't noticed");
        fake_shake(200, 5);
        hana_motion(64, a[0], a[1], a[2]);
        for (int i = 0; i < 40; i++) { s_now += 60000; hana_moved(); }
        int n = hana_motion(64, a[0], a[1], a[2]), turns = 0;
        for (int i = 1; i < n; i++) turns += (a[2][i - 1] < 1) != (a[2][i] < 1);
        OK(n == 64 && turns >= 5 && turns <= 8, "5 Hz seen as %.1f Hz (%d values)", turns / 2.0 / 0.64, n);
        fake_shake(0, 0);
        OK(hana_feel_tone(&still, &tone, &hz) && still < 0.2f && fabsf(tone - 1.7f * 1.73f) < 0.5f, "tone %.2f mg against %.2f", tone, still);
        fake_shake(0, 0);
        for (int i = 0; i < 60; i++) { s_now += 60000; hana_moved(); }
        OK(hana_accel(g) && fabsf(g[2] - 1) < 0.02f, "gravity after the self-test %.3f", g[2]);
    }
    OK(!fake_trouble[0], "later: %s", fake_trouble);
    hana_board_off();
    OK(fake_state().off, "it doesn't switch itself off");
}

int main(void) {
    /* 知らない電源の部品には、何も書かない */
    static const uint8_t ODD[] = {0x00, 0xFF, 0x47, 0x4B, 0x0C};
    for (int i = 0; i < 5; i++) { fake_board_t b = FAKE_BOARDS[0]; b.pmu = ODD[i]; b.s3 = HANA_S3; b.id = "stranger"; b.imu = b.imu_at = 0; s_what = "stranger"; fake_start(&b, (fake_world_t){.usb = true}); OK(!hana_chips_start(&s_hw) && !fake_trouble[0] && s_hw.pmu == HANA_PMU_NONE, "id 0x%02x was accepted: %s", ODD[i], fake_trouble); }
    int boards = 0;
    for (int k = 0; k < FAKE_COUNT; k++) {
        const fake_board_t *b = &FAKE_BOARDS[k];
        if (b->s3 != HANA_S3) continue;
        boards++;
        for (int m = 0; m < 4; m++) one(b, (fake_world_t){.usb = m & 1, .bus5v = m & 2}, true);
        for (unsigned seed = 1; seed <= 3000; seed++) one(b, (fake_world_t){.usb = seed & 1, .bus5v = seed & 2, .seed = seed}, seed % 100 == 0);
        for (unsigned seed = 1; seed <= 600; seed++) one(b, (fake_world_t){.usb = true, .seed = seed, .nack = 5 + (int)(seed % 40)}, false);   /* ときどき返事をしない */
        printf("%s: %s\n", b->id, bad ? "NG" : "ok");
    }
#if HANA_S3
    { fake_board_t b = FAKE_BOARDS[6]; b.aw = false; b.id = "another-s3"; s_what = b.id; fake_start(&b, (fake_world_t){.usb = true}); OK(!hana_chips_start(&s_hw) && !fake_trouble[0], "an ESP32-S3 board without the port chip was written to: %s", fake_trouble); }
#endif
    printf("%d boards, %d checks, bad %d\n", boards, checks, bad);
    return bad != 0;
}
