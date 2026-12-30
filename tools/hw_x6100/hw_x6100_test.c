/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - host test of FM at the X6100's base (#727, #734): src/hw/x6100/hw_x6100.c with the real control library, on
 *  a base of the test's that keeps what it is sent by register (see the Makefile).
 *  - By the base's own version text: which one needs NFM's LO off the dial (HW_CAP_FM_ZERO_HZ, Xiegu's from 1.1.9 on,
 *    never one without an IF shift) and which one mutes FM itself (HW_CAP_FM_SQL, the patched ones from rev 2 on)
 *  - What radio.c sends for NFM (tools/radio_wr12's fm_test.c) as the base gets it: register 35 with the centre mode
 *    off and the shift, the VFO's own with the LO; before, and after, the centre mode on and the LO on the dial. In the
 *    centre mode the receiver's 0 Hz is in the middle of the filter (registers 44-47), out of it outside
 *  - SQL is bits 8 to 15 of register 21 and nothing else: the base has no other one for FM. The receiver's volume, which
 *    mutes FM for it, is register 14 alone: not the TX monitor's
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */

#define _GNU_SOURCE
#include <linux/i2c.h>
#include <linux/i2c-dev.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include <aether_radio/x6100_control/low/control.h>
#include <aether_radio/x6100_control/low/flow.h>
#include <aether_radio/x6100_control/low/gpio.h>

#include "cfg/fm_shift.h"
#include "hw/hw.h"
#include "hw/x6100/test_base.h"

#define FD      100         /* the bus's descriptor */
#define REGS    (x6100_last + 1)
#define DIAL    27415000    /* #734's */
#define WIDE    6000        /* NFM's widest filter, either side of the dial */

static FILE *out;
static int   fails, checks;

static void check(bool ok, const char *fmt, ...) {
    va_list ap;

    checks++;
    if (!ok) {
        fails++;
        fprintf(out, "FAIL ");
        va_start(ap, fmt);
        vfprintf(out, fmt, ap);
        va_end(ap);
        fprintf(out, "\n");
    }
}

/* ---- The base ---------------------------------------------------------------------------------------------------- */

static const char *version;
static uint32_t    reg[REGS];
static int         unknown;     /* transfers and files it has nothing for */

int __wrap_open(const char *path, int flags, ...) {
    (void)flags;
    unknown += strcmp(path, "/dev/i2c-0") != 0;
    return FD;
}

int __wrap_close(int fd) {
    unknown += fd != FD;
    return 0;
}

int __wrap_ioctl(int fd, unsigned long req, ...) {
    struct i2c_rdwr_ioctl_data *d;
    va_list                     ap;

    va_start(ap, req);
    d = va_arg(ap, struct i2c_rdwr_ioctl_data *);
    va_end(ap);
    if (fd != FD || req != I2C_RDWR || d->msgs[0].addr != 0x72) {
        unknown++;
        return -1;
    }

    const struct i2c_msg *m    = d->msgs;
    unsigned              addr = m[0].buf[0] << 8 | m[0].buf[1];

    if (d->nmsgs == 2 && addr == 0) {       /* its version's text */
        memset(m[1].buf, 0, m[1].len);
        memcpy(m[1].buf, version, strlen(version));
    } else if (d->nmsgs == 1 && addr % 4 == 0 && addr + m[0].len - 2 <= sizeof(reg)) {
        memcpy((uint8_t *)reg + addr, m[0].buf + 2, m[0].len - 2);
    } else {
        unknown++;
    }
    return d->nmsgs;
}

int x6100_pin_wifi, x6100_pin_usb, x6100_pin_light, x6100_pin_morse_key, x6100_pin_bb_reset;

bool x6100_gpio_init() { return true; }
void x6100_gpio_set(int pin, int value) { (void)pin; (void)value; }
bool x6100_flow_init() { return true; }
bool x6100_flow_restart() { return true; }
bool x6100_flow_read(x6100_flow_t *pack) { (void)pack; return false; }

void base_guard_write_failed(int r, bool ok) { check(false, "register %d: a write failed (%d)", r, ok); }
void base_guard_unkeyed(void) {}

/* ---- The cases --------------------------------------------------------------------------------------------------- */

static void base(const char *ver) {
    static bool again;

    if (again) {
        x6100_control_get_fw_version_str()[0] = '\0';       /* the library reads it once in a run */
    }
    again   = true;
    version = ver;
    check(hw_control_init(), "%s: not started", ver);
    hw_start();
}

static void by_version(void) {
    static const struct {
        const char *ver;
        bool        zero_hz, sql;
    } bases[] = {
        {"V1.1.6 Nov 29 2023,10:11:12", false, false},
        {"V1.1.8 Sep 15 2024,15:22:37", false, false},
        {"V1.1.9 Nov 27 2025,10:31:57", true, false},       /* #734's */
        {"V1.1.10 Jan 05 2027,10:11:12", true, false},      /* a later one of Xiegu's */
        {"V1.2.0 Jan 05 2027,10:11:12", true, false},
        {TEST_BASE_ID, true, false},                        /* RF.Guru's test base: Xiegu's 1.1.9 */
        {"V1.1.6 Nov 29 2023,r1", false, false},            /* the patched ones */
        {"V1.1.6 Nov 29 2023,r2", false, true},
        {"V1.1.6 Nov 29 2023,r7", false, true},
        {"V1.1.6 Nov 29 2023,r8", false, true},
        {"V1.1.6 Nov 29 2023,r13", false, true},
        {"V1.1.9 Nov 27 2025,r13", false, true},
    };

    for (size_t i = 0; i < sizeof(bases) / sizeof(bases[0]); i++) {
        base(bases[i].ver);

        uint32_t caps = hw_caps();

        check(!!(caps & HW_CAP_FM_ZERO_HZ) == bases[i].zero_hz, "%s: the LO off the dial in NFM: %d", bases[i].ver,
              !!(caps & HW_CAP_FM_ZERO_HZ));
        check(!!(caps & HW_CAP_FM_SQL) == bases[i].sql, "%s: mutes FM itself: %d", bases[i].ver,
              !!(caps & HW_CAP_FM_SQL));
        check(!(caps & HW_CAP_FM_ZERO_HZ) || (caps & HW_CAP_IF_SHIFT), "%s: the LO off the dial and no IF shift",
              bases[i].ver);
    }
}

/* The receiver's 0 Hz from the middle of the filter, as the base's registers have it: the shift, or 0 in the centre mode */
static int32_t from_zero(void) {
    int32_t shift = (int32_t)(reg[x6100_if_shift] << 8) >> 8;       /* 24 bits, signed */

    return reg[x6100_if_shift] >> 24 ? 0 : shift;
}

static uint32_t was[REGS];

/* No register but r changed since the last look */
static void only(const char *what, int r) {
    for (int i = 0; i < REGS; i++) {
        check(i == r || reg[i] == was[i], "%s: register %d too, %08x and %08x", what, i, was[i], reg[i]);
    }
    memcpy(was, reg, sizeof(was));
}

static void shift(void) {
    base("V1.1.9 Nov 27 2025,10:31:57");
    hw_vfo_set_mode(RADIO_VFO_A, radio_mode_nfm);
    hw_set_i(HW_FILTER1_LOW, -WIDE);
    hw_set_i(HW_FILTER1_HIGH, WIDE);

    /* until now: the centre mode, the LO on the dial */
    hw_vfo_set_freq(RADIO_VFO_A, DIAL);
    hw_set_i(HW_IF_SHIFT_ON, false);
    check(reg[x6100_vfoa_mode] == 7 && reg[x6100_vfoa_freq] == DIAL && reg[x6100_if_shift] >> 24 == 1,
          "the centre mode: mode %u, %u Hz, register 35 %08x", reg[x6100_vfoa_mode], reg[x6100_vfoa_freq],
          reg[x6100_if_shift]);
    check(from_zero() == 0, "the centre mode: 0 Hz %d Hz from the middle of the filter", (int)from_zero());

    for (int side = 1; side >= -1; side -= 2) {
        const int32_t hz = side * FM_SHIFT;

        hw_set_i(HW_IF_SHIFT_HZ, hz);
        hw_set_i(HW_IF_SHIFT_ON, true);
        hw_vfo_set_freq(RADIO_VFO_A, DIAL - hz);
        check(reg[x6100_if_shift] == ((uint32_t)hz & 0xFFFFFF), "NFM %d: register 35 %08x", (int)hz, reg[x6100_if_shift]);
        check((int32_t)reg[x6100_vfoa_freq] + from_zero() == DIAL, "NFM %d: listens on %d", (int)hz,
              (int)reg[x6100_vfoa_freq] + (int)from_zero());
        check((int32_t)reg[x6100_filter1_low] == -WIDE && reg[x6100_filter1_high] == WIDE,
              "NFM %d: the filter %d to %d", (int)hz, (int)reg[x6100_filter1_low], (int)reg[x6100_filter1_high]);
        check(from_zero() * side > WIDE, "NFM %d: 0 Hz in the filter, %d Hz from its middle", (int)hz, (int)from_zero());
    }

    /* the keepalive's whole block the same, and out of NFM the centre mode again */
    memcpy(was, reg, sizeof(was));
    memset(reg, 0xA5, sizeof(reg));
    hw_resend_all();
    only("the keepalive's block", -1);
    hw_set_i(HW_IF_SHIFT_ON, false);
    check(reg[x6100_if_shift] >> 24 == 1 && from_zero() == 0, "out of NFM: register 35 %08x", reg[x6100_if_shift]);
}

static void squelch(void) {
    base("V1.1.9 Nov 27 2025,10:31:57");
    hw_vfo_set_mode(RADIO_VFO_A, radio_mode_nfm);
    hw_set_i(HW_RXVOL, 20);
    hw_set_i(HW_MONI, 30);
    memcpy(was, reg, sizeof(was));
    for (int sql = 0; sql <= 100; sql += 4) {
        hw_set_i(HW_SQL, sql);
        check(reg[21] == ((was[21] & ~0xFF00u) | (uint32_t)sql << 8), "SQL %d: register 21 %08x", sql, reg[21]);
        only("SQL", 21);
    }
    hw_set_i(HW_RXVOL, 0);
    check(reg[14] == 0, "closed: register 14 %08x", reg[14]);
    only("closed", 14);
    hw_set_i(HW_RXVOL, 20);
    check(reg[14] == 20, "open: register 14 %08x", reg[14]);
    only("open", 14);
}

int main(void) {
    out = fdopen(dup(STDOUT_FILENO), "w");      /* the library prints on stdout */
    if (!out || !freopen("/dev/null", "w", stdout) || !freopen("/dev/null", "w", stderr)) {
        return 2;
    }
    by_version();
    shift();
    squelch();
    check(!unknown, "%d transfers or files the base has nothing for", unknown);
    fprintf(out, "FM at the X6100's base: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
