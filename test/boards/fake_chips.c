/* SPDX-License-Identifier: MIT */
#include "fake_chips.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

const fake_board_t FAKE_BOARDS[] = {
    {"core2", false, 0x03, 0x38, 30, 0x19, 0x68, false, false, false, false, true},
    {"core2-v1.1", false, 0x4A, 0x38, 20, 0x19, 0x68, false, false, false, false, true},
    {"core2-v1.3", false, 0x03, 0x38, 30, 0x24, 0x68, false, false, false, false, true},
    {"core2-aws", false, 0x03, 0x38, 5, 0x19, 0x68, false, false, true, false, true},
    {"core2-aws-v1.3", false, 0x03, 0x38, 10, 0x24, 0x68, false, false, true, false, true},
    {"tough", false, 0x03, 0x2E, 25, 0, 0, false, false, false, false, false},
    {"cores3", true, 0x4A, 0x38, 30, 0x24, 0x69, true, true, false, false, true},
    {"cores3-se", true, 0x4A, 0x38, 20, 0, 0, true, false, false, false, false},
    {"stackchan", true, 0x4A, 0x38, 20, 0x24, 0x69, true, true, false, true, true},
};
const int FAKE_COUNT = sizeof(FAKE_BOARDS) / sizeof(FAKE_BOARDS[0]);

char fake_trouble[2000];
static const fake_board_t *B;
static fake_world_t W;
static struct { uint8_t pmu[256], aw[256], es[256], imu[256], touch[256], rtc[256]; uint16_t amp[256]; } R;
static fake_state_t S;
static bool s_fed;                     /* 5 V を出していたか */
static bool s_known;                   /* 電源の部品の番号を読んだか */
static uint32_t s_rnd;
static int s_n;
static struct { uint32_t sum; int bytes; bool started; int64_t ready, fifo0; int taken; } M;
static int s_x = -1, s_y;
static float s_mg, s_hz;

static uint32_t rnd(void) { s_rnd ^= s_rnd << 13; s_rnd ^= s_rnd >> 17; s_rnd ^= s_rnd << 5; return s_rnd; }
static void trouble(const char *what, int at, int reg, int v) {
    char l[120];
    snprintf(l, sizeof(l), "%s (0x%02x: 0x%02x = 0x%02x)\n", what, at, reg, v);
    if (!strstr(fake_trouble, what) && strlen(fake_trouble) + strlen(l) < sizeof(fake_trouble)) strcat(fake_trouble, l);
}
uint8_t fake_reg(uint8_t at, uint8_t reg) { return at == 0x34 ? R.pmu[reg] : at == 0x58 ? R.aw[reg] : at == 0x40 ? R.es[reg] : at == 0x36 ? (uint8_t)R.amp[reg] : at == B->touch ? R.touch[reg] : R.imu[reg]; }
fake_state_t fake_state(void) { return S; }
bool fake_foreign(void) { return W.bus5v && (B->pmu == 0x03 ? !W.usb : B->s3 && W.usb && !B->battery); }

static void line(bool up, int64_t *since, int *count) {
    if (up && !*since) *since = fake_now();
    if (!up && *since) { *since = 0; ++*count; }
    if (!up && !*count) *count = 1;
}
/* 番地の中身から、線の様子を計算する */
static void wires(void) {
    const uint8_t *p = R.pmu;
    if (B->pmu == 0x03) {
        bool tough = B->touch == 0x2E;
        int ldo3 = p[0x12] & 8 ? 1800 + 100 * (p[0x28] & 15) : 0, dc3 = p[0x12] & 2 ? 700 + 25 * (p[0x27] & 127) : 0;
        S.chip_mv = p[0x12] & 1 ? 700 + 25 * (p[0x26] & 127) : 0;
        S.bus_mv = S.amp_core_mv = S.chip_mv;
        S.screen_mv = p[0x12] & 4 ? 1800 + 100 * (p[0x28] >> 4) : 0;
        S.light_mv = tough ? ldo3 : dc3;
        S.motor_mv = tough ? 0 : ldo3;
        S.amp = (p[0x93] & 7) >= 6 || ((p[0x93] & 7) == 0 && (p[0x94] & 4));
        S.sockets = p[0x12] & 0x40;
        S.off = p[0x32] & 0x80;
        bool g4 = (p[0x95] & 0x8C) == 0x84 && (p[0x96] & 2), g1 = (p[0x92] & 7) == 0 ? p[0x94] & 2 : (p[0x92] & 7) >= 6;
        if ((p[0x95] & 0x8C) == 0x84) line(g4, &S.screen_up, &S.screen_resets);
        line(tough ? g1 : g4, &S.touch_up, &S.touch_resets);
    } else if (B->pmu == 0x4A) {
        bool s3 = B->s3;
        S.chip_mv = p[0x80] & 1 ? p[0x82] <= 19 ? 1500 + 100 * p[0x82] : 1 : 0;
        S.bus_mv = p[0x80] & 4 ? p[0x84] >= 88 && p[0x84] <= 106 ? 1600 + 100 * (p[0x84] - 88) : 1000 : 0;
        S.screen_mv = s3 ? S.chip_mv : p[0x90] & 8 ? 500 + 100 * p[0x95] : 0;
        S.light_mv = s3 ? p[0x90] & 0x80 ? 500 + 100 * p[0x99] : 0 : p[0x90] & 0x10 ? 500 + 100 * p[0x96] : 0;
        S.motor_mv = !s3 && (p[0x90] & 0x80) ? 500 + 100 * p[0x99] : 0;
        S.amp_core_mv = s3 && (p[0x90] & 1) ? 500 + 100 * p[0x92] : 0;
        S.off = p[0x10] & 1;
        if (!s3) {
            line(p[0x90] & 2, &S.screen_up, &S.screen_resets);
            line(p[0x90] & 2, &S.touch_up, &S.touch_resets);
            S.amp = p[0x90] & 4;
            S.sockets = p[0x90] & 0x20;
        } else {
            const uint8_t *a = R.aw;
            bool lcd = (a[0x03] & 2) && !(a[0x05] & 2) && (a[0x13] & 2), touch = (a[0x02] & 1) && !(a[0x04] & 1) && (a[0x12] & 1) && (a[0x11] & 0x10);
            line(lcd, &S.screen_up, &S.screen_resets);
            line(touch, &S.touch_up, &S.touch_resets);
            S.amp = (a[0x02] & 4) && !(a[0x04] & 4) && R.amp[4] == 0x4040;
            S.sockets = (a[0x02] & 2) && (a[0x03] & 0x80);
        }
    }
}
/* 書いた瞬間に、本体が壊れるか止まるもの */
static void judge(uint8_t reg, uint8_t v) {
    if (!s_known) trouble("the power chip was written before it was recognised", 0x34, reg, v);
    if (S.chip_mv < 3000 || S.chip_mv > 3450) trouble("the processor lost its supply", 0x34, reg, v);
    if (S.screen_mv > 3400 || (reg != 0x28 && S.light_mv > 3350) || S.motor_mv > 3350) trouble("a part gets more than 3.3 V", 0x34, reg, v);
    if (S.off) trouble("the power was switched off", 0x34, reg, v);
    if (B->pmu == 0x03) {
        static const uint8_t KNOWN[] = {0x12, 0x26, 0x27, 0x28, 0x30, 0x31, 0x32, 0x33, 0x35, 0x36, 0x82, 0x83, 0x84, 0x90, 0x91, 0x92, 0x93, 0x94, 0x95, 0x96, 0x98, 0x99, 0x9A};
        if (!memchr(KNOWN, reg, sizeof(KNOWN))) trouble("a register that only the AXP2101 has was written to an AXP192", 0x34, reg, v);
        if (reg == 0x33 && ((v & 0x60) != 0x40 || (v & 15) > 4)) trouble("the battery would be charged wrongly", 0x34, reg, v);
        if (B->touch == 0x2E && reg == 0x92 && (v & 7) == 2) trouble("the Tough's touch reset was turned into a light", 0x34, reg, v);
    } else {
        static const uint8_t KNOWN[] = {0x10, 0x12, 0x18, 0x23, 0x27, 0x30, 0x50, 0x64, 0x68, 0x69, 0x80, 0x82, 0x84, 0x90, 0x92, 0x93, 0x94, 0x95, 0x96, 0x97, 0x99};
        if (!memchr(KNOWN, reg, sizeof(KNOWN))) trouble("a register that only the AXP192 has was written to an AXP2101", 0x34, reg, v);
        if (reg == 0x64 && (v & 7) != 3) trouble("the battery would be charged wrongly", 0x34, reg, v);
        if (B->s3 && (reg == 0x96 || reg == 0x97)) trouble("the camera's supply was changed", 0x34, reg, v);
        if (B->s3 && (reg == 0x80 || reg == 0x82 || reg == 0x84 || reg == 0x12)) trouble("a supply that the CoreS3 needs was changed", 0x34, reg, v);
        if (B->s3 && reg != 0x23 && (reg != 0x90 || (v & 1)) && S.amp_core_mv > 1850 && (reg == 0x92 || reg == 0x90) && R.pmu[0x92] != 0x0D) trouble("the speaker chip gets more than 1.8 V", 0x34, reg, v);
        if (S.bus_mv && (S.bus_mv < 3200 || S.bus_mv > 3450)) trouble("the sockets' 3.3 V is wrong", 0x34, reg, v);
    }
}

/* ---- 加速度センサー ---- */
static float sample(int64_t us, int axis) {
    float s = (float)(us % 1000000) / 1e6f;
    return (axis == 2 ? 1000.0f : axis ? 20.0f : -10.0f) + s_mg * sinf(6.2831853f * s_hz * s + (float)axis) + (S.motor_mv > 2000 ? 200 * sinf(6.2831853f * 183 * s + (float)axis) : 0);   /* 振動のモーター */
}
static float rate(void) {
    if (B->imu == 0x19) return (R.imu[0x6A] & 0x40) && (R.imu[0x23] & 8) ? 1000.0f / (1 + R.imu[0x19]) : 0;
    static const float HZ[16] = {0, .78f, 1.56f, 3.125f, 6.25f, 12.5f, 25, 50, 100, 200, 400, 800, 1600, 0, 0, 0};
    return (R.imu[0x49] & 0x40) && (R.imu[0x7D] & 4) ? HZ[R.imu[0x40] & 15] : 0;
}
static int fifo_count(void) {
    int n = rate() > 0 ? (int)((double)(fake_now() - M.fifo0) / 1e6 * rate()) - M.taken : 0, cap = B->imu == 0x19 ? 128 : 341;
    if (n > cap) { M.taken += n - cap; n = cap; }
    return n;
}
static void put16(uint8_t *p, float mg) { int v = (int)(mg * 16.384f); if (B->imu == 0x19) { p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)v; } else { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); } }
static void imu_read(uint8_t reg, uint8_t *rx, size_t n) {
    bool mpu = B->imu == 0x19;
    for (size_t i = 0; i < n; i++) rx[i] = R.imu[(uint8_t)(reg + i)];
    if (reg == (mpu ? 0x75 : 0x00)) rx[0] = B->imu;
    if (!mpu && reg == 0x21) rx[0] = M.ready && fake_now() > M.ready ? 1 : 0;
    if (reg == (mpu ? 0x3B : 0x0C)) for (size_t i = 0; i + 1 < n && i < 6; i += 2) put16(rx + i, (mpu ? !(R.imu[0x6B] & 0x40) : M.ready && (R.imu[0x7D] & 4)) ? sample(fake_now(), (int)i / 2) : 0);
    int frame = mpu ? 8 : 6, have = fifo_count();
    if (reg == (mpu ? 0x72 : 0x24) && n >= 2) { int b = have * frame; rx[mpu ? 1 : 0] = (uint8_t)b; rx[mpu ? 0 : 1] = (uint8_t)(b >> 8); }
    if (reg == (mpu ? 0x74 : 0x26)) for (size_t i = 0; i < n; i++) {
        int k = (int)i / frame, at = (int)i % frame;
        uint8_t two[2] = {0x80, 0};
        if (k < have && at < 6) put16(two, sample(M.fifo0 + (int64_t)((double)(M.taken + k) / rate() * 1e6), at / 2));
        rx[i] = two[at & 1];
        if (i + 1 == n) M.taken += k + 1 < have ? k + 1 : have;
    }
}
static void imu_write(uint8_t reg, const uint8_t *v, size_t n) {
    bool mpu = B->imu == 0x19;
    if (!mpu && reg == 0x5E) { for (size_t i = 0; i < n; i++) M.sum = M.sum * 31 + v[i]; M.bytes += (int)n; return; }
    for (size_t i = 0; i < n; i++) R.imu[(uint8_t)(reg + i)] = v[i];
    if (mpu ? reg == 0x6B && (v[0] & 0x80) : reg == 0x7E && v[0] == 0xB6) { memset(R.imu, 0, sizeof(R.imu)); if (mpu) R.imu[0x6B] = 0x40; M.bytes = 0; M.sum = 0; M.ready = 0; }
    if (!mpu && reg == 0x59 && v[0] == 1) { if (M.bytes == 8192 && !R.imu[0x7C]) M.ready = fake_now() + 20000; else trouble("the BMI270 got only part of its program", B->imu_at, reg, v[0]); }
    if (mpu ? reg == 0x6A || reg == 0x23 : reg == 0x7E || reg == 0x49) { M.fifo0 = fake_now(); M.taken = 0; }
}

/* ---- 線の上のやりとり ---- */
void fake_start(const fake_board_t *b, fake_world_t w) {
    B = b; W = w;
    memset(&R, 0, sizeof(R)); memset(&S, 0, sizeof(S)); memset(&M, 0, sizeof(M));
    fake_trouble[0] = 0;
    s_known = false; s_n = 0; s_x = -1;
    s_rnd = w.seed * 2654435761u + 1;
    if (w.seed) {                      /* 前のファームが何を残していても */
        for (int i = 0; i < 256; i++) { R.pmu[i] = (uint8_t)rnd(); R.aw[i] = (uint8_t)rnd(); R.touch[i] = (uint8_t)rnd(); }
        R.pmu[0x32] &= 0x7F; R.pmu[0x10] &= 0xFE;
        if (b->pmu == 0x4A) { R.pmu[0x92] = 0x0D; R.pmu[0x84] = (uint8_t)(105 + rnd() % 2); R.pmu[0x64] = 3; for (int i = 0x93; i < 0x9A; i++) R.pmu[i] = (uint8_t)(rnd() % 29); }
        else { R.pmu[0x27] = (uint8_t)(rnd() % 105); }
    } else if (b->pmu == 0x4A) { static const uint8_t V[] = {0x90, 0x00, 0x92, 0x0D, 0x93, 0x1C, 0x94, 0x1C, 0x95, 0x1C, 0x96, 0x1C, 0x97, 0x1C, 0x99, 0x1C, 0x84, 0x69, 0x64, 0x03}; for (size_t i = 0; i < sizeof(V); i += 2) R.pmu[V[i]] = V[i + 1]; }
    else { R.pmu[0x12] = 0x4F; R.pmu[0x27] = 0x68; R.pmu[0x28] = 0xCF; R.pmu[0x33] = 0xC8; }
    if (b->pmu == 0x4A) { R.pmu[0x80] = (uint8_t)(R.pmu[0x80] | 5); R.pmu[0x82] = 0x12; } else { R.pmu[0x12] |= 1; R.pmu[0x26] = 0x68; }
    R.pmu[0x03] = b->pmu; R.aw[0x10] = 0x23;
    if (b->imu == 0x19) R.imu[0x6B] = 0x40;
    wires();
    S.screen_resets = S.touch_resets = 0;
    s_fed = S.sockets;
}
void fake_touch(int x, int y) { s_x = x; s_y = y; }
void fake_shake(float mg, float hz) { s_mg = mg; s_hz = hz; }

static bool answers(uint8_t at) {
    if (at == 0x34) return B->pmu;
    if (at == 0x58) return B->aw;
    if (at == B->touch) return S.touch_up && fake_now() - S.touch_up >= B->touch_ms * 10000LL;
    if (at == B->imu_at && B->imu) return true;
    return at == 0x51 || (at == 0x35 && B->key) || (at == 0x40 && (B->s3 || B->pmu == 0x4A)) || (at == 0x36 && B->s3) || (at == 0x21 && B->camera) || ((at == 0x6F || at == 0x68) && B->head);
}
static void pmu_read(uint8_t reg, uint8_t *rx, size_t n) {
    bool usb = W.usb, old = B->pmu == 0x03;
    for (size_t i = 0; i < n; i++) {
        uint8_t r = (uint8_t)(reg + i), v = R.pmu[r];
        if (r == 0x03) { s_known = true; v = B->pmu; }
        if (old) {
            if (r == 0x00) v = (uint8_t)((usb ? 0xC0 : 0) | (W.bus5v || S.sockets ? 0x30 : 0) | (usb && B->battery ? 4 : 0));
            if (r == 0x01) v = B->battery ? 0x20 : 0;
            if (r == 0x78) v = B->battery ? 3850 * 10 / 11 >> 4 : 0;
            if (r == 0x79) v = B->battery ? 3850 * 10 / 11 & 15 : 0;
        } else {
            if (r == 0x00) v = (uint8_t)((usb ? 0x20 : 0) | (B->battery ? 0x08 : 0));
            if (r == 0x34) v = B->battery ? 3850 >> 8 : 0;
            if (r == 0x35) v = B->battery ? (uint8_t)3850 : 0;
            if (r == 0x36) v = W.bus5v || S.sockets ? 6000 >> 8 : 0;
            if (r == 0x37) v = W.bus5v || S.sockets ? (uint8_t)6000 : 40;
            if (r == 0xA4) v = B->battery ? 72 : 0;
        }
        rx[i] = v;
    }
}
bool fake_i2c(uint8_t at, const uint8_t *tx, size_t ntx, uint8_t *rx, size_t nrx) {
    if (!B || !answers(at)) return false;
    if (W.nack && ++s_n % W.nack == 0) return false;
    uint8_t reg = ntx ? tx[0] : 0;
    if (ntx > 1) {
        const uint8_t *v = tx + 1;
        size_t n = ntx - 1;
        if (at == 0x34) for (size_t i = 0; i < n; i++) { R.pmu[(uint8_t)(reg + i)] = v[i]; wires(); judge((uint8_t)(reg + i), v[i]); if ((v[i] & 1) && B->pmu == 0x4A && reg == 0x10) S.off = true; }
        else if (at == 0x58) { for (size_t i = 0; i < n; i++) R.aw[(uint8_t)(reg + i)] = v[i]; wires(); }
        else if (at == 0x36) { if (n == 2) R.amp[reg] = (uint16_t)(v[0] << 8 | v[1]); if (!((R.aw[2] & 4) && !(R.aw[4] & 4)) && v[0] != 0x40) trouble("the speaker chip was set up while held in reset", at, reg, v[0]); wires(); }
        else if (at == 0x40) { if (B->s3) R.es[reg] = v[0]; else trouble("the power meter was written", at, reg, v[0]); }
        else if (at == B->imu_at && B->imu) imu_write(reg, v, n);
        else if (at == 0x51) for (size_t i = 0; i < n; i++) R.rtc[(uint8_t)(reg + i)] = v[i];
        else if (at == B->touch) R.touch[reg] = v[0];
    }
    if (ntx > 1 && fake_foreign() && S.sockets && !s_fed) trouble("5 V was switched on while someone else feeds the bus", at, reg, tx[1]);
    s_fed = S.sockets;
    if (!nrx) return true;
    memset(rx, 0, nrx);
    if (at == 0x34) pmu_read(reg, rx, nrx);
    else if (at == 0x58) for (size_t i = 0; i < nrx; i++) rx[i] = R.aw[(uint8_t)(reg + i)];
    else if (at == B->imu_at && B->imu) imu_read(reg, rx, nrx);
    else if (at == B->touch) {
        for (size_t i = 0; i < nrx; i++) rx[i] = R.touch[(uint8_t)(reg + i)];
        if (reg == 0x02 && nrx >= 5) { rx[0] = s_x >= 0; rx[1] = (uint8_t)(0x80 | (s_x >> 8 & 15)); rx[2] = (uint8_t)s_x; rx[3] = (uint8_t)(s_y >> 8 & 15); rx[4] = (uint8_t)s_y; }
        if (reg == 0xA3) rx[0] = 0x64;
    } else if (at == 0x51) {
        for (size_t i = 0; i < nrx; i++) rx[i] = R.rtc[(uint8_t)(reg + i)];
        int s = (int)(fake_now() / 1000000) % 60;
        if (reg == 2) rx[0] = (uint8_t)((s / 10) << 4 | s % 10);
    } else if (at == 0x21) rx[0] = 0x9B;
    else if (at == 0x68 && B->head) rx[0] = 0x0F;
    else if (at == 0x6F) rx[0] = 4;
    return true;
}
