/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - host test of the X6200's start in src/hw/x6200/hw_x6200.c (#53): register 32 at 0x0a, as Xiegu's
 *  firmware sets it, with the real control library on a base of the test's (see the Makefile). In order: the start
 *  (hw_control_init): the library's whole block with 0 there, then register 32 alone at 0x0a, once, after the base's
 *  host commands and the block, the library's copy of it at 0x0a and the line in the log; the keepalive's block
 *  (hw_resend_all) with 0x0a; the CW keyer's and the QSK time's registers after it (33, 34) set, and the block after
 *  that still with 0x0a; the library's init failing (the base's info not read), nothing written, and the next init
 *  writing it again after its own block. Then the base's TX outside its band table (HW_OPEN_TX, #134, #176), byte 280
 *  of the calibration block, which the base keeps in its memory and copies register 41 into once radio.c has sent it
 *  (not the library's 0): the shut before radio.c's bias (the block's as read at the start; read twice, written back
 *  whole at 0xf000 with only byte 280 changed, read back), asked again (read, nothing written); the bias sent, and the
 *  block following it; open, and shut with the start's bias still in the block; left alone with a bias neither sent
 *  nor the start's, two reads that differ, byte 280 at 2, the reads failing on every try; a read that fails once; a
 *  read-back that comes back different once (read again); a byte the base takes wrongly once (written again); a write
 *  the base does not take (twice, then in doubt), sent again; a byte taken wrongly at both writes, then put back as at
 *  the start when asked again (not "shut already"); a write taken wrongly and answered with an I2C error (in doubt,
 *  put back); a byte taken wrongly at every write (put back twice, then left alone either way), put right; a byte the
 *  base changed by itself (left alone once, taken the second time), one that changes again meanwhile; the read-back
 *  failing, then open already; byte 0 changed by the base, and byte 0 and the bias changed right after a write
 *  (neither written again); the keepalive putting the bias back. Every time the rest of the block as it was, and one
 *  line logged. Last the extended page of gdyuldin's base firmware (hw/x6200/ext_page.h: CESSB, the TX filter, the CW
 *  peak), on a base of the test's that does as that firmware does (the page closed and its own values at each start of
 *  its own, a word taken only with the page open and when it differs from the last one written, a block looked at only
 *  10 ms after it came and gone when another comes before that): Xiegu's base, not answering the info
 *  block (read three times at the start and once with each of the next ten keepalive blocks, no more) or answering it
 *  with zeros (read once): none of the three in hw_caps, the settings refused, and no write to 0x4000 or 0x4100
 *  whatever is called; gdyuldin's: the three in hw_caps, CESSB first with neither of the others ever said: nothing
 *  written by the start itself nor by the first of the two settings,
 *  then the magic and the whole block with both, later ones the block alone, the base lent (nothing written, the
 *  setting sent once it is given back), the base started again by itself or by its reset line (the magic and the word
 *  again with the keepalive's block, once), started again unnoticed with a setting sent to its closed page (the base
 *  has it once the restart is noticed), a write that fails (again with the keepalive's block); gdyuldin's base not
 *  answering the start's reads: found with a keepalive's block, and the settings kept sent then. Then the TX filter
 *  and the CW peak with it, from another start: radio.c's settings one right after the other, the GUI's defaults (the
 *  base as it started but for CESSB, and no block lost); changes, the Q kept within 1.0 to 10.0; lent, started again,
 *  a write failing, found later: all three, in one block. In every block words 3 to 7 not sent. With them whose base
 *  it is (hw_base_kind), and the start's notice of one older than the one OpenX6X00 goes with (base_notice_rule.h)
 *  asked for all along, with the version the base reports (hw_base_ver_str): Xiegu's zeros at once; no answer, looking
 *  until the tenth keepalive's block, then the notice, once; that very base and a later one, found at the start or
 *  later, never; an older one of ours and gdyuldin's own build, once; its version not read, once on Xiegu's and never
 *  on one of ours; and a base lent while it is looked for: still looked for after. Last KEY > Iambic at Ultimatic
 *  (#530): to gdyuldin's base from 1.1.0 on, also when its page is found with a keepalive's block only, or its version
 *  is not read at first, but not when A was set before that; iambic B, never a 2, and nothing of it in hw_caps, on
 *  Xiegu's base, on gdyuldin's 1.0.0, whether its page can be read (the last builds before 1.1.0) or not (the
 *  release), and on one whose version is never read. And the RX filter (#606), as radio.c sends its edges at a start
 *  and after a change of the key tone, the width, the mode or the VFO in use: to Xiegu's base as they are, the key tone
 *  in them in CW and CW-R, and by those two settings alone; to gdyuldin's around the carrier in CW and CW-R, so that
 *  what it passes is the GUI's filter, from 100 Hz up, also with its page found by a keepalive's block only, when it
 *  had Xiegu's until then.
 *
 *  Copyright (c) 2026 RF.Guru
 */

#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <linux/i2c.h>
#include <linux/i2c-dev.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include <aether_radio/x6200_control/control.h>
#include <aether_radio/x6200_control/low/flow.h>
#include <aether_radio/x6200_control/low/gpio.h>

#include "base_notice_rule.h"
#include "hw/hw.h"
#include "rds_report.h"

#define LOG         "hw_x6200_test.log"
#define FD          100             /* the bus's descriptor */
#define BASE_ADDR   0x72
#define XFER_US     1000            /* duration of one bus transfer on the test clock */
#define REG32_ADDR  (x6200_reg_32 * 4)
#define BLOCK_LEN   (2 + (x6200_last + 1) * 4)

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

/* ---- The base: what it was sent, by address; what it answers ---------------------------------------------------- */

static uint8_t  sent[0x10000];
static int      xfers;              /* writes to the base, numbered */
static int      blocks, block_at;   /* the whole register block: how many, the last one's number */
static uint32_t block_reg32;        /* register 32 in the last block */
static int      reg32s, reg32_at;   /* register 32 written alone: how many, the last one's number */
static int      host_at;            /* the last host command (0xfffe) */
static int      off_at;             /* the base's power-off command (#622) */
static int64_t  off_start_us;
static bool     reject_off;
static int      block_fails;        /* whole-block writes to fail, including the library's retry */
static const char *stock_version = "V1.0.8";
static const char *ext_version = BASE_OURS_VER;     /* the base with the extended page's (EXT_GDYULDIN) */
static int      info_fails;         /* reads of the base's info to fail: the library's init fails then */
static int      unknown;            /* transfers or files the base has nothing for */

/* The extended page (hw/x6200/ext_page.h), as gdyuldin's firmware has it (its App/app_hostlink_ext.c): the info
 * block read at 0x4008, the magic at 0x4000 opening the page, the command words at 0x4100, each taken when it differs
 * from the last one written (also one written to a closed page, which is then not applied), 0xFFFFFFFF never applied.
 * Xiegu's firmware has none of it: the read not answered, or answered with zeros */
enum { EXT_NAK, EXT_ZEROS, EXT_GDYULDIN };
static int      ext_kind;
static int      ext_info_reads;     /* reads of the info block */
static int      ext_writes;         /* writes to 0x4000-0x41ff */
static int      ext_magics, ext_magic_at;   /* the magic: how many, the last one's number */
static int      ext_blocks, ext_block_at;   /* the whole command block, 32 bytes at 0x4100 */
static int      ext_odd;            /* anything else written there, or a word of 3 to 7 in a block */
static int      ext_others;         /* blocks with the TX filter's word or the CW peak's */
static int      ext_write_fails;    /* writes there to fail */
static bool     ext_open;           /* the page */
static uint32_t ext_shadow[8];      /* the last word written, each */
static bool     ext_cessb_on;       /* CESSB as the base has it */
static unsigned ext_cessb_tenths;
static unsigned ext_tx_low, ext_tx_high;    /* the TX filter, Hz */
static bool     ext_cw_on;          /* the CW peak */
static unsigned ext_cw_tenths;
static int      ext_applied;        /* words given to one of the three, each time */

/* The test's clock: a transfer takes 1 ms, and usleep() what it is asked for */
static int64_t clock_us = 5000000;

/* What came and the base has not looked at yet, in its main loop: the magic, a command block, when that came. The next
 * block takes the block's place */
#define EXT_LOOK_US 10000
static bool     ext_rx_magic, ext_rx_block;
static uint32_t ext_rx[8];
static int64_t  ext_rx_at;

/* The base starts: by its power, its reset line, or by itself */
static void ext_base_start(void) {
    ext_open = ext_rx_magic = ext_rx_block = false;
    memset(ext_shadow, 0xFF, sizeof(ext_shadow));
    ext_cessb_on     = true;
    ext_cessb_tenths = 20;
    ext_tx_low       = 180;
    ext_tx_high      = 2900;
    ext_cw_on        = true;
    ext_cw_tenths    = 20;
}

/* The base's main loop comes round: the magic first, then the block */
static void ext_look(void) {
    ext_open     = ext_open || ext_rx_magic;
    ext_rx_magic = false;
    for (int i = 0; ext_rx_block && i < 8; i++) {
        uint32_t w = ext_rx[i];

        if (w == ext_shadow[i]) {
            continue;
        }
        ext_shadow[i] = w;
        if (!ext_open || w == 0xFFFFFFFFu) {
            continue;
        }
        ext_applied++;
        if (i == 0 && w >> 16 >= 50 && (w & 0xFFFF) <= 5900 && (w & 0xFFFF) >= (w >> 16) + 50) {
            ext_tx_low  = w >> 16;
            ext_tx_high = w & 0xFFFF;
        } else if (i == 1) {
            ext_cessb_on     = w & 1;
            ext_cessb_tenths = (w >> 8 & 0xFF) > 60 ? 60 : w >> 8 & 0xFF;
        } else if (i == 2) {
            ext_cw_on     = w & 1;
            ext_cw_tenths = w >> 8 & 0xFF;
        }
    }
    ext_rx_block = false;
}

static void ext_wrote(unsigned addr, const uint8_t *buf, unsigned len, int at) {
    if (clock_us - ext_rx_at >= EXT_LOOK_US) {
        ext_look();
    }
    ext_writes++;
    if (addr == 0x4000 && len == 8) {
        ext_magics++;
        ext_magic_at = at;
        ext_rx_magic = ext_rx_magic || !memcmp(buf, "R2RFE_FW", 8);
    } else if (addr == 0x4100 && len == 32) {
        ext_blocks++;
        ext_block_at = at;
        memcpy(ext_rx, buf, len);
        ext_rx_block = true;
        ext_rx_at    = clock_us;
        ext_others  += ext_rx[0] != 0xFFFFFFFFu || ext_rx[2] != 0xFFFFFFFFu;
        for (int i = 3; i < 8; i++) {
            ext_odd += ext_rx[i] != 0xFFFFFFFFu;
        }
    } else {
        ext_odd++;
    }
}

/* The calibration block (#134): read at 0x100, written back whole at 0xf000 (the library at its init, HW_OPEN_TX),
 * kept in the base's memory; register 41 copied into bytes 281-284 whenever it is written, alone or in the whole
 * register block, but not a 0 (ea4iln's bench: the start's bias in it until radio.c sends its own) */
#define CAL_LEN     507
#define CAL_OPEN_TX 280
#define BIAS_ADDR   (x6200_biasdrive_biasfinal * 4)
static uint8_t  cal_blk[CAL_LEN];
static int      cal_writes;         /* writes of the block */
static int      cal_reads;          /* reads of it that went through, numbered */
static bool     cal_flaky;          /* every second read with byte 100 changed: two reads differ */
static int      cal_flip_read;      /* the read of that number comes back with byte 17 wrong, without an I2C error */
static int      cal_read_fails;     /* reads of it to fail */
static bool     cal_deaf;           /* writes of the block not taken: the read back differs */
static int      cal_write_flips;    /* writes of it the base takes with byte 17 wrong, without an I2C error */
static int      cal_write_fails;    /* reads of it to fail after the next write */
static int      cal_write_eio;      /* writes of it the base takes, answered with an I2C error all the same */
static bool     cal_own;            /* right after the next write the base changes byte 0 and a byte of the bias */

static void cal_init(void) {
    for (int i = 0; i < CAL_LEN; i++) {
        cal_blk[i] = (uint8_t)(i * 7);              /* the factory calibration, the test's */
    }
    cal_blk[CAL_OPEN_TX] = 0;                       /* a cold start: shut, as Xiegu's firmware leaves it */
    cal_blk[281] = 0x20; cal_blk[282] = 0x0d;       /* the bias: 3360 */
    cal_blk[283] = 0xec; cal_blk[284] = 0x0e;       /* 3820 */
}

static void cal_bias(uint16_t drive, uint16_t final) {
    cal_blk[281] = drive & 0xff; cal_blk[282] = drive >> 8;
    cal_blk[283] = final & 0xff; cal_blk[284] = final >> 8;
}

static uint32_t reg_sent(unsigned addr) {
    uint32_t v;

    memcpy(&v, sent + addr, sizeof(v));
    return v;
}

/* KEY > Iambic as the base has it, in the keyer's register, and how often a 2 (Ultimatic) was sent there, the register
 * alone or in the whole block */
#define KEYER_ADDR  (x6200_ks_km_kimb_cwtone_cwvol_cwtrain * 4)
static int ultimatics;

static unsigned base_iambic(void) {
    return reg_sent(KEYER_ADDR) >> 10 & 3;
}

/* The RX filter's register (#606), its low and high half in Hz */
#define FILTER_ADDR (x6200_rxfilter * 4)

static int filter_low(void) {
    return (int16_t)(reg_sent(FILTER_ADDR) >> 16);
}

static int filter_high(void) {
    return (int16_t)reg_sent(FILTER_ADDR);
}

/* What gdyuldin's base makes of it in CW and CW-R (its App/app_event.c and App/SDR/sdr_cw.c): the edges are around the
 * carrier. A new key tone comes first, then the edges when they or the mode changed, each time cut to less than the key
 * tone either side; edges cut once stay so until others come. In the audio the key tone is added, in CW-R they are
 * mirrored, and edges that crossed are made 100 Hz wide. In the other modes, and on Xiegu's base in all (1.0.8, #89),
 * the register has the audio's edges */
static int      cw_tone, cw_low, cw_high;
static uint32_t cw_word, cw_mode;

static void cw_cut(void) {
    if (cw_low <= -cw_tone) cw_low = 1 - cw_tone;
    if (cw_high >= cw_tone) cw_high = cw_tone - 1;
}

static void cw_look(void) {
    uint32_t word = reg_sent(FILTER_ADDR);
    uint32_t mode = reg_sent((reg_sent(x6200_vi_vm * 4) & 0xFF ? x6200_vfob_mode : x6200_vfoa_mode) * 4);
    int      tone = reg_sent(KEYER_ADDR) >> 12 & 0x7FF;

    if (tone != cw_tone) {
        cw_tone = tone;
        cw_cut();
    }
    if (word != cw_word || mode != cw_mode) {
        bool crossed = filter_low() > filter_high();

        cw_word = word;
        cw_mode = mode;
        cw_low  = crossed ? filter_high() : filter_low();
        cw_high = crossed ? filter_low() : filter_high();
        cw_cut();
    }
}

static bool cw_around(void) {
    return ext_kind == EXT_GDYULDIN && (cw_mode == x6200_mode_cw || cw_mode == x6200_mode_cwr);
}

static int heard_low(void) {
    int low = cw_mode == x6200_mode_cwr ? cw_tone - cw_high : cw_tone + cw_low;

    return !cw_around() ? filter_low() : low < 1 ? 1 : low;
}

static int heard_high(void) {
    int high = cw_mode == x6200_mode_cwr ? cw_tone - cw_low : cw_tone + cw_high, low = heard_low();

    return !cw_around() ? filter_high() : high <= low ? low + 100 : high;
}

int __real_open(const char *path, int flags, ...);
int __real_close(int fd);

int __wrap_open(const char *path, int flags, ...) {
    va_list ap;
    int     mode;

    if (!strcmp(path, "/dev/i2c-0")) {
        return FD;
    }
    va_start(ap, flags);
    mode = va_arg(ap, int);
    va_end(ap);
    return __real_open(path, flags, mode);
}

int __wrap_close(int fd) {
    return fd == FD ? 0 : __real_close(fd);
}

static bool lend_during_wait, clock_failed;
static int  interrupt_wait;
static int  poweroffs, poweroff_at;

/* Stand in for the library here: the real power-off signals PID 1. */
void x6200_control_poweroff(void) {
    poweroff_at = xfers;
    poweroffs++;
}

int __wrap_usleep(useconds_t us) {
    if (lend_during_wait) hw_base_hold(true);
    if (interrupt_wait) {
        interrupt_wait--;
        clock_us += us / 2;
        errno = EINTR;
        return -1;
    }
    clock_us += us;
    return 0;
}

int __real_clock_gettime(clockid_t id, struct timespec *ts);

int __wrap_clock_gettime(clockid_t id, struct timespec *ts) {
    if (id != CLOCK_MONOTONIC) {
        return __real_clock_gettime(id, ts);
    }
    if (clock_failed) {
        errno = EIO;
        return -1;
    }
    *ts = (struct timespec){.tv_sec = clock_us / 1000000, .tv_nsec = clock_us % 1000000 * 1000};
    return 0;
}

static int rds_layout, rds_probes, rds_payloads;

static int base_read(unsigned addr, uint8_t *buf, unsigned len) {
    memset(buf, 0, len);
    if (addr == 0x2000 && len == 1) {
        buf[0] = 1;                                 /* ready */
    } else if (addr == 0 && len >= 0x80) {
        if (info_fails > 0) {
            info_fails--;
            errno = EIO;
            return -1;
        }
        strcpy((char *)buf + 0x41, ext_kind == EXT_GDYULDIN ? ext_version : stock_version);
    } else if (addr == 0x4008 && len == 12) {
        ext_info_reads++;
        if (ext_kind == EXT_NAK) {
            errno = EIO;
            return -1;
        }
        if (ext_kind == EXT_GDYULDIN) {
            uint32_t info[3] = {1, 24000, 64};

            memcpy(buf, info, sizeof(info));
        }
    } else if (addr == 0x4200 && len == 1) {
        rds_probes++;
        buf[0] = 1;
        if (rds_layout < 0)
            return 1;    /* short transfer: only the address went through */
        buf[0] = rds_layout;
    } else if (addr == 0x4201 && len == 27 && rds_layout == 1) {
        rds_payloads++;
        buf[0] = 2;
        memcpy(buf + 19, "Klara   ", 8);
    } else if (addr == 0x100 && len == CAL_LEN) {
        if (cal_read_fails > 0) {
            cal_read_fails--;
            errno = EIO;
            return -1;
        }
        memcpy(buf, cal_blk, CAL_LEN);
        if (++cal_reads == cal_flip_read) {
            buf[17] ^= 0x40;
        }
        if (cal_flaky && cal_reads % 2 == 0) {
            buf[100] ^= 0x10;
        }
    } else {
        unknown++;
        errno = EIO;
        return -1;
    }
    return 2;    /* I2C_RDWR completed both messages */
}

int __wrap_ioctl(int fd, unsigned long req, ...) {
    va_list                     ap;
    struct i2c_rdwr_ioctl_data *d;

    va_start(ap, req);
    d = va_arg(ap, struct i2c_rdwr_ioctl_data *);
    va_end(ap);
    if (fd != FD || req != I2C_RDWR || d->nmsgs < 1 || d->nmsgs > 2 || d->msgs[0].addr != BASE_ADDR
        || d->msgs[0].len < 2) {
        unknown++;
        errno = EINVAL;
        return -1;
    }
    struct i2c_msg *m    = d->msgs;
    unsigned        addr = (unsigned)m[0].buf[0] << 8 | m[0].buf[1];

    clock_us += XFER_US;
    if (d->nmsgs == 2) {
        return base_read(addr, m[1].buf, m[1].len);
    }
    unsigned len = m[0].len - 2;

    if (addr + len > sizeof(sent)) {
        unknown++;
        errno = EINVAL;
        return -1;
    }
    memcpy(sent + addr, m[0].buf + 2, len);
    xfers++;
    if (addr <= KEYER_ADDR && addr + len >= KEYER_ADDR + 4 && base_iambic() == radio_iambic_ultimatic) {
        ultimatics++;
    }
    if (addr <= x6200_last * 4) {
        cw_look();
    }
    if (addr == 0 && m[0].len == BLOCK_LEN) {
        if (block_fails > 0) {
            block_fails--;
            errno = EIO;
            return -1;
        }
        blocks++;
        block_at    = xfers;
        block_reg32 = reg_sent(REG32_ADDR);
    } else if (addr == REG32_ADDR && len == 4) {
        reg32s++;
        reg32_at = xfers;
    } else if (addr == 0xfffe) {
        host_at = xfers;
        if (len == 2 && sent[addr] == 0x09 && sent[addr + 1] == 0x80) {
            off_at = xfers;
            off_start_us = clock_us - XFER_US;
            if (reject_off) {
                errno = EIO;
                return -1;
            }
        }
    } else if (addr >= 0x4000 && addr < 0x4200) {
        if (ext_write_fails > 0) {
            ext_write_fails--;
            errno = EIO;
            return -1;
        }
        ext_wrote(addr, m[0].buf + 2, len, xfers);
    } else if (addr == 0xf000 && len == CAL_LEN) {
        cal_writes++;
        if (!cal_deaf) {
            memcpy(cal_blk, m[0].buf + 2, CAL_LEN);
        }
        if (cal_write_flips > 0) {
            cal_write_flips--;
            cal_blk[17] ^= 0x40;
        }
        if (cal_own) {
            cal_own = false;
            cal_blk[0] ^= 0x01;
            cal_blk[281] ^= 0x01;
        }
        cal_read_fails += cal_write_fails;
        cal_write_fails = 0;
        if (cal_write_eio > 0) {
            cal_write_eio--;
            errno = EIO;
            return -1;
        }
    }
    if (addr <= BIAS_ADDR && addr + len >= BIAS_ADDR + 4 && reg_sent(BIAS_ADDR)) {
        memcpy(cal_blk + 281, sent + BIAS_ADDR, 4);
    }
    return 0;
}

/* ---- The library's pins and packet line, which the start does not use ---------------------------------------- */

int x6200_pin_wifi, x6200_pin_usb, x6200_pin_light, x6200_pin_morse_key, x6200_pin_bb_reset;
static int stand_ins;

bool x6200_gpio_init() { stand_ins++; return false; }
void x6200_gpio_set(int pin, int value) { (void)pin; (void)value; stand_ins++; }
bool x6200_flow_init() { stand_ins++; return false; }
bool x6200_flow_restart() { stand_ins++; return false; }
bool x6200_flow_read(x6200_flow_t *pack) { (void)pack; stand_ins++; return false; }

/* ---- The log ------------------------------------------------------------------------------------------------- */

/* Lines of the log with this, whole or at their start */
static int log_lines(const char *line) {
    FILE *f = fopen(LOG, "r");
    char  buf[256];
    int   n = 0;

    if (!f) {
        return -1;
    }
    while (fgets(buf, sizeof(buf), f)) {
        buf[strcspn(buf, "\n")] = 0;
        n += !strcmp(buf, line);
    }
    fclose(f);
    return n;
}

static int log_starts(const char *start) {
    FILE *f = fopen(LOG, "r");
    char  buf[256];
    int   n = 0;

    if (!f) {
        return -1;
    }
    while (fgets(buf, sizeof(buf), f)) {
        n += !strncmp(buf, start, strlen(start));
    }
    fclose(f);
    return n;
}

#define LINE "base: register 32 = 0x0a, as Xiegu's firmware"

/* ---- The base's TX outside its band table (HW_OPEN_TX, #134, #176) ------------------------------------------- */

#define SAY "hw_x6200: TX outside the base's band table "

static uint8_t cal_snap[CAL_LEN];

/* The block as it was, but byte 0 and the bias (the base's own) and byte 280 */
static bool cal_kept(void) {
    return !memcmp(cal_blk + 1, cal_snap + 1, CAL_OPEN_TX - 1) && !memcmp(cal_blk + 285, cal_snap + 285, CAL_LEN - 285);
}

static unsigned cal_word(int at) {
    return cal_blk[at] | cal_blk[at + 1] << 8;
}

/* One HW_OPEN_TX: what hw_set_i answers, the block's writes and reads it made, byte 280 after it, the rest kept, and
 * its one line in the log */
static void open_tx(const char *what, int v, bool ok, int writes, int reads, int byte, const char *line) {
    int before = cal_writes, read = cal_reads, lines = log_lines(line), says = log_starts(SAY);

    check(hw_set_i(HW_OPEN_TX, v) == ok, "%s: hw_set_i(HW_OPEN_TX, %d) did not answer %d", what, v, ok);
    check(cal_writes - before == writes && cal_reads - read == reads && cal_blk[CAL_OPEN_TX] == byte && cal_kept(),
          "%s: %d writes, %d reads of the block, byte 280 %u, the rest %s (%d, %d, %d, kept)", what,
          cal_writes - before, cal_reads - read, cal_blk[CAL_OPEN_TX], cal_kept() ? "kept" : "changed", writes, reads,
          byte);
    check(log_lines(line) == lines + 1 && log_starts(SAY) == says + 1, "%s: \"%s\" not the one line in the log", what,
          line);
}

static void open_tx_cases(void) {
    memcpy(cal_snap, cal_blk, CAL_LEN);
    check(cal_blk[CAL_OPEN_TX] == 1, "open TX: byte 280 %u after the library's init (1)", cal_blk[CAL_OPEN_TX]);

    /* A shut before radio.c sends the bias (the library's copy of register 41 at 0 from its init): the block's bias
     * as read at the start. Asked again: read, nothing written */
    check(x6200_control_get(x6200_biasdrive_biasfinal) == 0, "open TX: the library's bias not 0 before radio.c's");
    open_tx("shut before the bias", 0, true, 1, 3, 0, SAY "shut");
    open_tx("shut again", 0, true, 0, 2, 0, SAY "shut already");

    /* radio.c's bias sent (#173): the block follows it. Open; then shut with the start's still in it, as just after */
    hw_set_i(HW_BIAS_DRIVE, 3326);
    hw_set_i(HW_BIAS_FINAL, 3843);
    check(x6200_control_get(x6200_biasdrive_biasfinal) == (3843u << 16 | 3326u) && cal_word(281) == 3326
              && cal_word(283) == 3843, "open TX: the library's bias 0x%08x, %u/%u in the block (3326/3843)",
          x6200_control_get(x6200_biasdrive_biasfinal), cal_word(281), cal_word(283));
    open_tx("open, the bias sent in the block", 1, true, 1, 3, 1, SAY "opened");
    cal_bias(3360, 3820);
    open_tx("shut, the start's bias in the block", 0, true, 1, 3, 0, SAY "shut");
    cal_bias(3326, 3843);

    /* A bias neither sent nor the start's: left alone, as long as it lasts; the bias back, it goes */
    cal_bias(1234, 3843);
    open_tx("an unknown bias", 1, false, 0, 2, 0,
            SAY "not opened: PA bias not a known one: 1234/3843 in the block, 3326/3843 sent, 3360/3820 at the start");
    open_tx("an unknown bias, again", 1, false, 0, 2, 0,
            SAY "not opened: PA bias not a known one: 1234/3843 in the block, 3326/3843 sent, 3360/3820 at the start");
    cal_bias(3326, 3843);
    open_tx("the bias back", 1, true, 1, 3, 1, SAY "opened");

    /* Two reads that differ, byte 280 neither 0 nor 1, the reads failing on every try: left alone */
    cal_flaky = true;
    open_tx("two reads differ", 0, false, 0, 2, 1, SAY "not shut: two reads differ at byte 100 (1 in all)");
    cal_flaky = false;
    cal_blk[CAL_OPEN_TX] = 2;
    open_tx("byte 280 at 2", 0, false, 0, 2, 2, SAY "not shut: byte 280 at 2, neither 0 nor 1");
    cal_blk[CAL_OPEN_TX] = 1;
    cal_read_fails = 3;
    open_tx("the reads failing", 0, false, 0, 0, 1, SAY "not shut: not read (3 tries)");

    /* A read failing once on the way: the next try reads it. A read-back that comes back different once (a bad read):
     * read again, as sent */
    cal_read_fails = 1;
    open_tx("shut, a read failing once", 0, true, 1, 3, 0, SAY "shut");
    cal_flip_read = cal_reads + 3;
    open_tx("a read-back different once", 1, true, 1, 4, 1, SAY "opened");

    /* A byte the base takes wrongly once: read back different twice, written again, as sent */
    cal_write_flips = 1;
    open_tx("a byte taken wrongly once", 0, true, 2, 5, 0,
            SAY "shut: written again, byte 17 read back 0x37 the first time (1 in all)");

    /* A write the base does not take: written twice, false, in doubt; sent again later, the block as at the start */
    cal_deaf = true;
    open_tx("a write not taken", 1, false, 2, 6, 0,
            SAY "not opened: written 2 times, not read back as sent at byte 280, 0x01 sent, 0x00 back (1 in all)");
    cal_deaf = false;
    open_tx("sent again", 1, true, 1, 3, 1, SAY "opened");

    /* A byte taken wrongly at both writes: false, in doubt, byte 280 taken. Asked again, as radio.c does 5 s on: not
     * "shut already" with the factory calibration spoilt by our write, it is put back as at the start */
    cal_write_flips = 2;
    cal_snap[17] ^= 0x40;
    open_tx("a byte taken wrongly at both writes", 0, false, 2, 6, 0,
            SAY "not shut: written 2 times, not read back as sent at byte 17, 0x77 sent, 0x37 back (1 in all)");
    cal_snap[17] ^= 0x40;
    open_tx("asked again", 0, true, 1, 3, 0,
            SAY "shut: the calibration put back as at the start, byte 17 0x77, 0x37 before (1 in all)");

    /* A write the base takes with a byte wrong but answers with an I2C error, on every try: in doubt all the same,
     * put back at the next call, not taken as the base's own */
    cal_write_flips = 3;
    cal_write_eio = 3;
    cal_snap[17] ^= 0x40;
    open_tx("a write failing, taken wrongly", 1, false, 3, 2, 1, SAY "not opened: not written (3 tries)");
    cal_snap[17] ^= 0x40;
    open_tx("after the write failing", 1, true, 1, 3, 1,
            SAY "opened: the calibration put back as at the start, byte 17 0x77, 0x37 before (1 in all)");

    /* A byte taken wrongly at every write: put back twice at most, each written twice; then left alone, either way,
     * nothing written, false; the block put right (the battery out, say), it goes */
    cal_write_flips = 1000;
    cal_snap[17] ^= 0x40;
    open_tx("a byte taken wrongly at every write", 0, false, 2, 6, 0,
            SAY "not shut: written 2 times, not read back as sent at byte 17, 0x77 sent, 0x37 back (1 in all)");
    open_tx("put back once", 0, false, 2, 6, 0,
            SAY "not shut: written 2 times, not read back as sent at byte 17, 0x77 sent, 0x37 back (1 in all)");
    open_tx("put back twice", 0, false, 2, 6, 0,
            SAY "not shut: written 2 times, not read back as sent at byte 17, 0x77 sent, 0x37 back (1 in all)");
    open_tx("then left alone", 0, false, 0, 2, 0,
            SAY "not shut: the calibration not as at the start at byte 17, 0x77 then, 0x37 now (1 in all), after a "
                "write in doubt, put back 2 times");
    open_tx("then left alone, the other way", 1, false, 0, 2, 0,
            SAY "not opened: the calibration not as at the start at byte 17, 0x77 then, 0x37 now (1 in all), after a "
                "write in doubt, put back 2 times");
    cal_write_flips = 0;
    cal_blk[17] ^= 0x40;
    cal_snap[17] ^= 0x40;
    open_tx("the block put right", 1, true, 1, 3, 1, SAY "opened");

    /* A byte the base changed by itself, no write in doubt: left alone once, and found so again taken as it is now;
     * from then on as the block's own */
    cal_blk[200] ^= 0x01;
    cal_snap[200] ^= 0x01;
    open_tx("a byte changed by the base", 0, false, 0, 2, 1,
            SAY "not shut: the calibration not as at the start at byte 200, 0x78 then, 0x79 now (1 in all)");
    open_tx("a byte changed by the base, again", 0, true, 1, 3, 0,
            SAY "shut: the calibration taken as it is now, byte 200 0x78 at the start, 0x79 now (1 in all)");
    open_tx("a byte changed by the base, taken", 1, true, 1, 3, 1, SAY "opened");

    /* One that changes again meanwhile: left alone each time, until it is found the same way twice */
    cal_blk[201] ^= 0x01;
    cal_snap[201] ^= 0x01;
    open_tx("a byte changing", 0, false, 0, 2, 1,
            SAY "not shut: the calibration not as at the start at byte 201, 0x7f then, 0x7e now (1 in all)");
    cal_blk[201] ^= 0x03;
    cal_snap[201] ^= 0x03;
    open_tx("a byte changing, again", 0, false, 0, 2, 1,
            SAY "not shut: the calibration not as at the start at byte 201, 0x7f then, 0x7d now (1 in all)");
    open_tx("a byte changing, the same twice", 0, true, 1, 3, 0,
            SAY "shut: the calibration taken as it is now, byte 201 0x7f at the start, 0x7d now (1 in all)");

    /* The read-back failing on every try, twice: false, in doubt; asked again, as asked already */
    cal_write_fails = 2 * 3;
    open_tx("the read-back failing", 1, false, 1, 2, 1, SAY "not opened: written, not read back (3 tries, twice)");
    open_tx("after the read-back failing", 1, true, 0, 2, 1, SAY "open already");

    /* Byte 0 changed by the base (#176): not the factory calibration's, written all the same. Byte 0 and the bias
     * changed by the base right after a write: as sent all the same, not written again */
    cal_blk[0] ^= 0x6e;
    open_tx("byte 0 changed by the base", 0, true, 1, 3, 0, SAY "shut");
    cal_own = true;
    open_tx("byte 0 and the bias changed after the write", 1, true, 1, 3, 1, SAY "opened");

    /* The keepalive's register block after all that: the bias in the base's block as sent */
    check(hw_resend_all() && cal_word(281) == 3326 && cal_word(283) == 3843,
          "the keepalive: bias %u/%u in the base's block (3326/3843)", cal_word(281), cal_word(283));
}

/* ---- The extended page of gdyuldin's base firmware (hw/x6200/ext_page.h) -------------------------------------- */

#define EXT_LINE "base: extended page (x6200_bb_fw), CESSB from the GUI; the base starts with it on, +2.0 dB; the TX " \
                 "filter too, from 180-2900 Hz, and the CW peak, from on, Q 2.0"

/* The base has CESSB so, the page open or not, once it has looked at what came */
static bool ext_base_has(bool on, unsigned tenths, bool open) {
    ext_look();
    return ext_cessb_on == on && ext_cessb_tenths == tenths && ext_open == open;
}

/* And the TX filter and the CW peak */
static bool ext_base_has2(unsigned low, unsigned high, bool on, unsigned tenths) {
    ext_look();
    return ext_tx_low == low && ext_tx_high == high && ext_cw_on == on && ext_cw_tenths == tenths;
}

/* The three on the page, in hw_caps */
#define EXT_CAPS (HW_CAP_CESSB | HW_CAP_TX_FILTER | HW_CAP_CW_PEAK)

/* The TX filter and the CW peak refused, each of their four settings */
static bool ext_refused2(void) {
    return !hw_set_i(HW_TX_FILTER_LOW, 160) && !hw_set_i(HW_TX_FILTER_HIGH, 3000) && !hw_set_i(HW_CW_PEAK, 0)
           && !hw_set_i(HW_CW_PEAK_Q, 40);
}

/* The start's notice asked for as base_notice.c asks, with nothing in its way: how often it came up since the start */
static base_notice_t notice;
static int           notices;

static void notice_start(void) {
    notice  = (base_notice_t){0};
    notices = 0;
}

static int notice_ask(void) {
    return notices += base_notice_due(&notice, hw_base_kind(), hw_base_ver_str(), false, true);
}

/* A start of the GUI on Xiegu's base: none of the three, and nothing written to the page by anything. reads: of the info
 * block at the start, more: with the keepalive's blocks after it, however many of those; settled as not ours with the
 * last of them */
static void ext_xiegu(int kind, const char *what, int reads, int more) {
    int before = ext_info_reads, pins = stand_ins, blocks_before = blocks;

    ext_kind = kind;
    ext_base_start();
    hw_start();
    notice_start();
    check(notice_ask() == !more && hw_base_kind() == (more ? RADIO_BASE_LOOKING : RADIO_BASE_NOT_OURS),
          "%s: after the start whose base %d, the notice %d times", what, hw_base_kind(), notices);
    check(!strcmp(hw_base_ver_str(), "V1.0.8") && !(hw_caps() & EXT_CAPS),
          "%s: base %s, hw_caps 0x%x (V1.0.8, no CESSB, TX filter or CW peak)", what, hw_base_ver_str(), hw_caps());
    check((hw_caps() & HW_CAP_CW_TONE_RISES), "%s: CW's tone falls as the dial goes up (rises, #115)", what);
    check(ext_info_reads - before == reads, "%s: the info block read %d times (%d)", what, ext_info_reads - before,
          reads);
    check(!hw_set_i(HW_CESSB, 0) && !hw_set_i(HW_CESSB, 1) && !hw_set_f(HW_CESSB_POWER_UP_F, 4.0f),
          "%s: a CESSB setting was taken", what);
    check(ext_refused2(), "%s: a TX filter or CW peak setting was taken", what);
    hw_flow_restart();
    hw_bb_reset();
    hw_pin_set(HW_PIN_BB_RESET, true);
    hw_pin_set(HW_PIN_BB_RESET, false);
    check(stand_ins - pins == 5, "%s: %d calls of the pins and the packet line (5)", what, stand_ins - pins);
    stand_ins = pins;
    for (int i = 0; i < 15; i++) {
        bool settled = i + 1 >= more;

        check(hw_resend_all(), "%s: keepalive %d failed", what, i);
        hw_flow_restart();
        check(notice_ask() == settled && hw_base_kind() == (settled ? RADIO_BASE_NOT_OURS : RADIO_BASE_LOOKING),
              "%s: after keepalive %d whose base %d, the notice %d times", what, i + 1, hw_base_kind(), notices);
    }
    stand_ins = pins;
    check(blocks - blocks_before == 15 && ext_info_reads - before == reads + more,
          "%s: %d keepalive blocks, the info block read %d times in all (15, %d)", what, blocks - blocks_before,
          ext_info_reads - before, reads + more);
    hw_base_hold(true);
    check(!hw_set_i(HW_CESSB, 0) && !hw_set_f(HW_CESSB_POWER_UP_F, 1.0f) && ext_refused2(),
          "%s: a setting of the page was taken, lent", what);
    hw_base_hold(false);
    check(hw_resend_all() && !hw_set_i(HW_CESSB, 0) && !hw_set_f(HW_CESSB_POWER_UP_F, 1.0f) && ext_refused2(),
          "%s: a setting of the page was taken after", what);
    check(ext_writes == 0 && ext_base_has(true, 20, false) && ext_base_has2(180, 2900, true, 20)
              && !(hw_caps() & EXT_CAPS),
          "%s: %d writes to the extended page (none), the base's CESSB %d, +%u.%u dB", what, ext_writes, ext_cessb_on,
          ext_cessb_tenths / 10, ext_cessb_tenths % 10);
    check(log_lines(EXT_LINE) == 0, "%s: the extended page's line in the log", what);
}

/* CESSB's word as last sent, without its count; and the count */
static uint32_t ext_word(void) {
    return reg_sent(0x4104) & 0xFF00FFFFu;
}

static unsigned ext_gen(void) {
    return reg_sent(0x4104) >> 16 & 0xFF;
}

static void ext_cases(void) {
    int      pins, magics, blks, writes, lines;
    unsigned gen;

    ext_xiegu(EXT_NAK, "Xiegu's base, the info block not answered", 3, 10);
    ext_xiegu(EXT_ZEROS, "Xiegu's base, zeros for the info block", 1, 0);

    /* gdyuldin's base: found by the read alone, nothing written until both settings have come */
    ext_kind = EXT_GDYULDIN;
    ext_base_start();
    hw_start();
    check(!strcmp(hw_base_ver_str(), ext_version) && (hw_caps() & EXT_CAPS) == EXT_CAPS, "gdyuldin's base: base %s, "
          "hw_caps 0x%x (%s, CESSB, TX filter, CW peak)", hw_base_ver_str(), hw_caps(), ext_version);
    check(!(hw_caps() & HW_CAP_CW_TONE_RISES) && (hw_caps() & HW_CAP_CW_SPECTRUM_ON_DIAL),
          "gdyuldin's base: hw_caps 0x%x (CW's tone falls as the dial goes up, #606; the spectrum on the dial)",
          hw_caps());
    check(ext_writes == 0 && log_lines(EXT_LINE) == 1, "gdyuldin's base: %d writes by the start (none), its line %d "
          "times (once)", ext_writes, log_lines(EXT_LINE));
    notice_start();
    check(hw_base_kind() == RADIO_BASE_OURS && !notice_ask(), "gdyuldin's base: whose base %d, the notice %d times",
          hw_base_kind(), notices);

    /* The settings as radio.c sends them at a start, the owner's off and +3.5 dB: nothing with the first (the base
     * never off at its own +2.0 dB), nor with a keepalive between the two; then the magic and one block with both */
    check(!hw_set_i(HW_CESSB, 0) && hw_resend_all() && ext_writes == 0 && ext_base_has(true, 20, false),
          "the first setting alone: %d writes (none)", ext_writes);
    check(hw_set_f(HW_CESSB_POWER_UP_F, 3.5f), "the second setting: not taken");
    check(ext_magics == 1 && ext_blocks == 1 && ext_magic_at < ext_block_at && ext_base_has(false, 35, true),
          "both settings: %d magic at %d, %d block at %d, the base's CESSB %d, +%u.%u dB (off, +3.5)", ext_magics,
          ext_magic_at, ext_blocks, ext_block_at, ext_cessb_on, ext_cessb_tenths / 10, ext_cessb_tenths % 10);
    check(reg_sent(0x4100) == 0xFFFFFFFFu && ext_word() == 0x00002300u && reg_sent(0x4108) == 0xFFFFFFFFu
              && reg_sent(0x411c) == 0xFFFFFFFFu, "the block: words 0x%08x 0x%08x 0x%08x .. 0x%08x", reg_sent(0x4100),
          reg_sent(0x4104), reg_sent(0x4108), reg_sent(0x411c));
    gen = ext_gen();

    /* The same again: nothing; on, and past the top: the block alone; the keepalive: nothing of the page */
    check(!hw_set_i(HW_CESSB, 0) && !hw_set_f(HW_CESSB_POWER_UP_F, 3.5f) && ext_writes == 2,
          "the same settings again: %d writes (2)", ext_writes);
    check(hw_set_i(HW_CESSB, 1) && hw_set_f(HW_CESSB_POWER_UP_F, 9.0f) && ext_base_has(true, 60, true)
              && ext_word() == 0x00003C01u && ext_gen() == gen,
          "on, 9 dB: the base's CESSB %d, +%u.%u dB, word 0x%08x (on, +6.0, the count as before)", ext_cessb_on,
          ext_cessb_tenths / 10, ext_cessb_tenths % 10, reg_sent(0x4104));
    check(hw_resend_all() && hw_resend_all() && ext_magics == 1 && ext_blocks == 3,
          "the keepalive: %d magics, %d blocks of the page (1, 3)", ext_magics, ext_blocks);

    /* The base lent to base_flash: no setting, no keepalive, nothing written. Given back (the flash refused): the
     * setting that came meanwhile goes with the keepalive's block, the magic first */
    hw_base_hold(true);
    writes = ext_writes;
    lines  = log_starts("hw_x6200: extended page:");
    check(!hw_set_i(HW_CESSB, 0) && !hw_set_f(HW_CESSB_POWER_UP_F, 1.0f) && !hw_resend_all() && ext_writes == writes
              && ext_base_has(true, 60, true), "the base lent: %d writes to the page (none)", ext_writes - writes);
    hw_base_hold(false);
    check(ext_writes == writes, "the base given back: written before the keepalive");
    check(hw_resend_all() && ext_magics == 2 && ext_magic_at < ext_block_at && ext_base_has(false, 10, true),
          "the base given back: %d magics, the base's CESSB %d, +%u.%u dB (2, off, +1.0)", ext_magics, ext_cessb_on,
          ext_cessb_tenths / 10, ext_cessb_tenths % 10);
    writes = ext_writes;
    check(hw_resend_all() && ext_writes == writes && log_starts("hw_x6200: extended page:") == lines,
          "the base given back: %d more writes with the next keepalive, %d lines in the log about it (none)",
          ext_writes - writes, log_starts("hw_x6200: extended page:") - lines);
    /* Lent, and the setting the base has already: nothing due after */
    hw_base_hold(true);
    hw_set_f(HW_CESSB_POWER_UP_F, 1.0f);
    hw_base_hold(false);
    check(hw_resend_all() && ext_writes == writes, "lent, the same setting: %d writes after (none)",
          ext_writes - writes);

    /* The base starts again by itself: on at +2.0 dB, the page closed. Its data stops, radio.c opens the stream again,
     * and the keepalive's block brings the magic and the word, once */
    pins   = stand_ins;
    magics = ext_magics;
    ext_base_start();
    hw_flow_restart();
    check(ext_base_has(true, 20, false) && ext_magics == magics, "the base started again: nothing sent before the "
          "keepalive");
    check(hw_resend_all() && ext_magics == magics + 1 && ext_magic_at < ext_block_at && ext_base_has(false, 10, true),
          "the base started again: %d magics, the base's CESSB %d, +%u.%u dB (%d, off, +1.0)", ext_magics,
          ext_cessb_on, ext_cessb_tenths / 10, ext_cessb_tenths % 10, magics + 1);
    writes = ext_writes;
    check(hw_resend_all() && ext_writes == writes, "the keepalive after it: %d more writes", ext_writes - writes);

    /* By its reset line, either way: the same */
    hw_bb_reset();
    ext_base_start();
    check(hw_resend_all() && ext_magics == magics + 2 && ext_base_has(false, 10, true), "hw_bb_reset: %d magics, the "
          "base's CESSB %d, +%u.%u dB (%d, off, +1.0)", ext_magics, ext_cessb_on, ext_cessb_tenths / 10,
          ext_cessb_tenths % 10, magics + 2);
    hw_pin_set(HW_PIN_BB_RESET, true);
    hw_pin_set(HW_PIN_BB_RESET, false);
    ext_base_start();
    /* A setting before the keepalive: the magic first all the same */
    check(hw_set_i(HW_CESSB, 1) && ext_magics == magics + 3 && ext_magic_at < ext_block_at
              && ext_base_has(true, 10, true), "the reset pin: %d magics, the base's CESSB %d, +%u.%u dB (%d, on, +1.0)",
          ext_magics, ext_cessb_on, ext_cessb_tenths / 10, ext_cessb_tenths % 10, magics + 3);

    /* The base starts again and nobody has noticed yet: a setting goes to its closed page, the block alone, which the
     * base remembers and does not apply. Its silence noticed, the keepalive's block brings the magic and the same
     * setting under another count: the base has it */
    magics = ext_magics;
    blks   = ext_blocks;
    gen    = ext_gen();
    ext_base_start();
    check(hw_set_f(HW_CESSB_POWER_UP_F, 3.0f) && ext_magics == magics && ext_blocks == blks + 1
              && ext_base_has(true, 20, false), "a restart unnoticed: the setting to the closed page, the base's "
          "CESSB %d, +%u.%u dB (on, +2.0)", ext_cessb_on, ext_cessb_tenths / 10, ext_cessb_tenths % 10);
    hw_flow_restart();
    check(hw_resend_all() && ext_magics == magics + 1 && ext_gen() != gen && ext_base_has(true, 30, true),
          "a restart unnoticed, then noticed: the base's CESSB %d, +%u.%u dB, the page %s (on, +3.0, open)",
          ext_cessb_on, ext_cessb_tenths / 10, ext_cessb_tenths % 10, ext_open ? "open" : "closed");
    hw_set_f(HW_CESSB_POWER_UP_F, 1.0f);
    check(stand_ins - pins == 6, "%d calls of the pins and the packet line (6)", stand_ins - pins);
    stand_ins = pins;

    /* A write that fails on every try: false, the base as it was; the keepalive's block sends the magic and the word */
    magics = ext_magics;
    ext_write_fails = 3;
    writes = ext_writes;
    check(!hw_set_f(HW_CESSB_POWER_UP_F, 4.2f) && ext_writes == writes && ext_base_has(true, 10, true),
          "a write failing: taken, or written");
    check(hw_resend_all() && ext_magics == magics + 1 && ext_base_has(true, 42, true),
          "after a write failing: %d magics, +%u.%u dB (%d, +4.2)", ext_magics, ext_cessb_tenths / 10,
          ext_cessb_tenths % 10, magics + 1);
    check(log_starts("hw_x6200: extended page: CESSB on, +4.2 dB: not written") == 1
              && log_lines("hw_x6200: extended page: CESSB on, +4.2 dB: written") == 1
              && log_starts("hw_x6200: extended page:") == 2, "a write failing: its two lines in the log, no others");

    /* All of it: the magic, or the whole block with only CESSB's word in it; the TX filter and the CW peak, which
     * nobody has said, the base's own */
    check(ext_odd == 0 && ext_others == 0 && ext_writes == ext_magics + ext_blocks, "%d writes to the page that are "
          "neither the magic nor the whole block, %d with another word than CESSB's, %d in all, %d magics, %d blocks",
          ext_odd, ext_others, ext_writes, ext_magics, ext_blocks);
    check(ext_base_has2(180, 2900, true, 20), "CESSB alone: the base's TX filter %u-%u Hz, CW peak %d, Q %u.%u (its "
          "own: 180-2900, on, 2.0)", ext_tx_low, ext_tx_high, ext_cw_on, ext_cw_tenths / 10, ext_cw_tenths % 10);

    /* Lent, started again, a write failed: ours all the same */
    check(hw_base_kind() == RADIO_BASE_OURS && !notice_ask(), "gdyuldin's base, after all that: whose base %d, the "
          "notice %d times", hw_base_kind(), notices);

    /* gdyuldin's base, the start's reads of the info block not answered (a bus gone wrong): no CESSB at first, the
     * settings refused but kept; found with the second keepalive's block, and they go then */
    magics = ext_magics;
    writes = ext_writes;
    ext_kind = EXT_NAK;
    stock_version = ext_version;                /* the same base: its version is read all the same */
    ext_base_start();
    hw_start();
    check(!(hw_caps() & EXT_CAPS) && !hw_set_i(HW_CESSB, 0) && !hw_set_f(HW_CESSB_POWER_UP_F, 2.5f)
              && hw_resend_all() && ext_writes == writes, "the page not found at the start: CESSB, or %d writes",
          ext_writes - writes);
    notice_start();
    check(hw_base_kind() == RADIO_BASE_LOOKING && !notice_ask(), "the page not found at the start: whose base %d, the "
          "notice %d times", hw_base_kind(), notices);
    /* Lent meanwhile: no read, and none of those left used up */
    int asked = ext_info_reads;
    hw_base_hold(true);
    for (int i = 0; i < 15; i++) {
        hw_resend_all();
    }
    hw_base_hold(false);
    check(ext_info_reads == asked && hw_base_kind() == RADIO_BASE_LOOKING && !notice_ask(), "the page not found, the "
          "base lent: %d reads, whose base %d, the notice %d times", ext_info_reads - asked, hw_base_kind(), notices);
    ext_kind = EXT_GDYULDIN;
    check(hw_resend_all() && (hw_caps() & HW_CAP_CESSB) && ext_magics == magics + 1 && ext_writes == writes + 2
              && ext_base_has(false, 25, true), "the page found later: hw_caps 0x%x, %d writes, the base's CESSB %d, "
          "+%u.%u dB (CESSB, 2, off, +2.5)", hw_caps(), ext_writes - writes, ext_cessb_on, ext_cessb_tenths / 10,
          ext_cessb_tenths % 10);
    int reads = ext_info_reads;
    check(hw_resend_all() && hw_resend_all() && ext_info_reads == reads && ext_writes == writes + 2
              && log_lines(EXT_LINE) == 2, "the page found later: %d more reads, %d writes (none, 2)",
          ext_info_reads - reads, ext_writes - writes);
    check(hw_base_kind() == RADIO_BASE_OURS && !notice_ask(), "the page found later: whose base %d, the notice %d "
          "times", hw_base_kind(), notices);
    stock_version = "V1.0.8";
}

/* The start's notice by the version the base reports, as the real hw_x6200.c reads it: on a base with the extended page
 * found at the start and with the second keepalive's block, and on Xiegu's. unread: that read fails, "?" */
static void notice_cases(void) {
    static const struct {
        int         kind;
        const char *ver;
        bool        unread;
        int         shown;
    } v[] = {
        {EXT_GDYULDIN, "1.2.4-rfg1", false, 1}, {EXT_GDYULDIN, "1.2.4-rfg0", false, 1},
        {EXT_GDYULDIN, "1.2.4", false, 1},      {EXT_GDYULDIN, "1.2.3", false, 1},
        {EXT_GDYULDIN, "1.2.4-rfg3", false, 1}, {EXT_GDYULDIN, "1.2.4-rfg4", false, 1},
        {EXT_GDYULDIN, BASE_OURS_VER, false, 0}, {EXT_GDYULDIN, BASE_OURS_VER, true, 0},
        {EXT_GDYULDIN, "1.2.4-rfg10", false, 0},
        {EXT_GDYULDIN, "1.2.5", false, 0},      {EXT_GDYULDIN, "1.2.4-rfg1", true, 0},
        {EXT_ZEROS, "1.0.8", false, 1},         {EXT_ZEROS, "1.0.8", true, 1},
    };

    for (size_t i = 0; i < 2 * sizeof(v) / sizeof(v[0]); i++) {
        const char *ver = v[i / 2].ver, *said = v[i / 2].unread ? "?" : ver;
        bool        ours = v[i / 2].kind == EXT_GDYULDIN, later = i % 2;
        int         writes = ext_writes;

        ext_kind    = later ? EXT_NAK : v[i / 2].kind;
        ext_version = stock_version = ver;
        info_fails  = v[i / 2].unread;
        ext_base_start();
        hw_start();
        notice_start();
        check(!strcmp(hw_base_ver_str(), said) && !info_fails, "the notice, %s: the base says %s", said,
              hw_base_ver_str());
        if (later) {
            check(hw_resend_all() && hw_base_kind() == RADIO_BASE_LOOKING && !notice_ask(), "the notice, %s, not told "
                  "yet: whose base %d, %d times", said, hw_base_kind(), notices);
            ext_kind = v[i / 2].kind;
            hw_resend_all();
        }
        for (int k = 0; k < 15; k++) {
            check(notice_ask() == v[i / 2].shown && hw_base_kind() == (ours ? RADIO_BASE_OURS : RADIO_BASE_NOT_OURS),
                  "the notice, %s, told %s: whose base %d, %d times (%d)", said, later ? "later" : "at the start",
                  hw_base_kind(), notices, v[i / 2].shown);
            hw_resend_all();
        }
        check(ours || ext_writes == writes, "the notice, %s on Xiegu's base: %d writes to the extended page (none)", said,
              ext_writes - writes);
    }
    stock_version = "V1.0.8";
    ext_version   = BASE_OURS_VER;
}

#define EXT_SAYS "hw_x6200: extended page: "

/* What the base has of the three, for the messages */
static const char *ext_all(void) {
    static char s[128];

    ext_look();
    snprintf(s, sizeof(s), "CESSB %d +%u.%u dB, %u-%u Hz, CW peak %d Q %u.%u, the page %s", ext_cessb_on,
             ext_cessb_tenths / 10, ext_cessb_tenths % 10, ext_tx_low, ext_tx_high, ext_cw_on, ext_cw_tenths / 10,
             ext_cw_tenths % 10, ext_open ? "open" : "closed");
    return s;
}

/* The last block's words 0 to 2, CESSB's without its count, and "not sent" in 3 to 7 */
static bool ext_last(uint32_t tx, uint32_t cessb, uint32_t cw) {
    for (unsigned a = 0x410c; a < 0x4120; a += 4) {
        if (reg_sent(a) != 0xFFFFFFFFu) return false;
    }
    return reg_sent(0x4100) == tx && reg_sent(0x4108) == cw
           && (cessb == 0xFFFFFFFFu ? reg_sent(0x4104) == cessb : ext_word() == cessb);
}

/* The TX filter and the CW peak, CESSB beside them, from a new start of the GUI and of gdyuldin's base */
static void ext_cases2(void) {
    const uint32_t none = 0xFFFFFFFFu;
    int            magics, blks, writes, applied, lines;

    ext_kind = EXT_GDYULDIN;
    ext_base_start();
    hw_start();
    magics  = ext_magics;
    blks    = ext_blocks;
    writes  = ext_writes;
    applied = ext_applied;

    /* radio.c's settings at a start, one right after the other, the GUI's defaults for the X6200
     * (cfg/settings_manager.h): the base ends as it started but for CESSB's level, none of the three blocks lost to the
     * one after it */
    check(!hw_set_i(HW_TX_FILTER_LOW, 180) && ext_writes == writes, "the low edge alone: %d writes (none)",
          ext_writes - writes);
    check(hw_set_i(HW_TX_FILTER_HIGH, 2900) && !hw_set_i(HW_CESSB, 1) && hw_set_f(HW_CESSB_POWER_UP_F, 5.0f)
              && !hw_set_i(HW_CW_PEAK, 1) && hw_set_i(HW_CW_PEAK_Q, 20), "the start: a setting not taken");
    check(ext_magics == magics + 2 && ext_blocks == blks + 3 && ext_applied + 1 == applied + 3,
          "the start: %d magics, %d blocks, %d words looked at before the last (2, 3, 2)", ext_magics - magics,
          ext_blocks - blks, ext_applied - applied);
    check(ext_base_has(true, 50, true) && ext_base_has2(180, 2900, true, 20) && ext_applied == applied + 3,
          "the start: the base has %s, after %d words (CESSB 1 +5.0 dB, 180-2900 Hz, CW peak 1 Q 2.0, 3)", ext_all(),
          ext_applied - applied);
    writes = ext_writes;
    check(hw_resend_all() && ext_writes == writes, "the keepalive after the start: %d writes to the page (none)",
          ext_writes - writes);

    /* The same again: nothing. Changes: the magic, then the word alone */
    check(!hw_set_i(HW_TX_FILTER_LOW, 180) && !hw_set_i(HW_TX_FILTER_HIGH, 2900) && !hw_set_i(HW_CW_PEAK, 1)
              && !hw_set_i(HW_CW_PEAK_Q, 20) && ext_writes == writes, "the same settings: %d writes (none)",
          ext_writes - writes);
    magics = ext_magics;
    check(hw_set_i(HW_TX_FILTER_LOW, 100) && ext_last(0x00640B54u, none, none) && ext_magics == magics + 1
              && ext_magic_at < ext_block_at && ext_base_has2(100, 2900, true, 20), "the low edge: the base has %s "
          "(100-2900 Hz)", ext_all());
    check(hw_set_i(HW_TX_FILTER_HIGH, 3500) && ext_last(0x00640DACu, none, none) && ext_base_has2(100, 3500, true, 20),
          "the high edge: the base has %s (100-3500 Hz)", ext_all());
    check(hw_set_i(HW_CW_PEAK_Q, 43) && ext_last(none, none, 0x00002B01u) && ext_base_has2(100, 3500, true, 43),
          "the Q: the base has %s (Q 4.3)", ext_all());
    check(hw_set_i(HW_CW_PEAK, 0) && ext_last(none, none, 0x00002B00u) && ext_base_has2(100, 3500, false, 43),
          "the CW peak off: the base has %s (0, Q 4.3)", ext_all());
    check(hw_set_i(HW_CW_PEAK_Q, 1) && ext_last(none, none, 0x00000A00u) && hw_set_i(HW_CW_PEAK_Q, 160)
              && ext_last(none, none, 0x00006400u) && ext_base_has2(100, 3500, false, 100),
          "an X6100's Q of 1, then 16 as tenths of ten: the base has %s (Q 1.0, then 10.0)", ext_all());
    check(ext_base_has(true, 50, true), "CESSB after them: the base has %s (1 +5.0 dB)", ext_all());
    check(hw_set_f(HW_CESSB_POWER_UP_F, 4.0f) && ext_last(none, 0x00002801u, none) && ext_magics == magics + 6
              && ext_base_has(true, 40, true) && ext_base_has2(100, 3500, false, 100), "CESSB: its word alone, no magic "
          "(%d, 6): the base has %s", ext_magics - magics, ext_all());

    /* JS8's edges, one right after the other, and the settings' again (js8_window.c) */
    check(hw_set_i(HW_TX_FILTER_LOW, 160) && hw_set_i(HW_TX_FILTER_HIGH, 3000) && ext_base_has2(160, 3000, false, 100),
          "JS8 open: the base has %s (160-3000 Hz)", ext_all());
    check(hw_set_i(HW_TX_FILTER_LOW, 100) && hw_set_i(HW_TX_FILTER_HIGH, 3500) && ext_base_has2(100, 3500, false, 100),
          "JS8 closed: the base has %s (100-3500 Hz)", ext_all());

    /* The base lent: nothing written, all kept; given back: the magic and one block with all three */
    hw_base_hold(true);
    writes = ext_writes;
    magics = ext_magics;
    lines  = log_starts(EXT_SAYS);
    check(!hw_set_i(HW_TX_FILTER_LOW, 200) && !hw_set_i(HW_TX_FILTER_HIGH, 2700) && !hw_set_i(HW_CW_PEAK, 1)
              && !hw_set_i(HW_CW_PEAK_Q, 60) && !hw_resend_all() && ext_writes == writes, "the base lent: %d writes to "
          "the page (none)", ext_writes - writes);
    hw_base_hold(false);
    check(ext_writes == writes && hw_resend_all() && ext_magics == magics + 1 && ext_writes == writes + 2
              && ext_last(0x00C80A8Cu, 0x00002801u, 0x00003C01u) && ext_base_has(true, 40, true)
              && ext_base_has2(200, 2700, true, 60), "the base given back: %d writes, the base has %s (2, 200-2700 Hz, 1 "
          "Q 6.0)", ext_writes - writes, ext_all());
    check(log_starts(EXT_SAYS) == lines, "the base lent: %d lines in the log about it (none)",
          log_starts(EXT_SAYS) - lines);

    /* The base starts again by itself, then by its reset line: all three with the keepalive's block, once */
    int pins = stand_ins;
    ext_base_start();
    hw_flow_restart();
    writes = ext_writes;
    check(hw_resend_all() && hw_resend_all() && ext_writes == writes + 2 && ext_last(0x00C80A8Cu, 0x00002801u, 0x00003C01u)
              && ext_base_has(true, 40, true) && ext_base_has2(200, 2700, true, 60), "the base started again: %d writes, "
          "it has %s", ext_writes - writes, ext_all());
    hw_bb_reset();
    ext_base_start();
    check(hw_resend_all() && ext_writes == writes + 4 && ext_base_has(true, 40, true)
              && ext_base_has2(200, 2700, true, 60), "hw_bb_reset: %d writes, the base has %s", ext_writes - writes,
          ext_all());
    /* Unnoticed: a setting of either opens the page and is applied at once; the others with the restart noticed */
    ext_base_start();
    check(hw_set_i(HW_CW_PEAK, 0) && ext_base_has2(180, 2900, false, 60) && ext_base_has(true, 20, true), "a restart "
          "unnoticed, then the CW peak: the base has %s (its own but 0 Q 6.0)", ext_all());
    hw_flow_restart();
    check(hw_resend_all() && ext_base_has2(200, 2700, false, 60) && ext_base_has(true, 40, true),
          "then noticed: the base has %s", ext_all());
    check(stand_ins - pins == 4, "%d calls of the pins and the packet line (4)", stand_ins - pins);
    stand_ins = pins;

    /* A write that fails on every try: due with the keepalive's block, said in the log with all three */
    ext_write_fails = 3;
    writes = ext_writes;
    check(!hw_set_i(HW_TX_FILTER_HIGH, 2800) && ext_writes == writes && ext_base_has2(200, 2700, false, 60),
          "a write failing: taken, or written");
    check(hw_resend_all() && ext_writes == writes + 2 && ext_base_has2(200, 2800, false, 60)
              && ext_base_has(true, 40, true), "after a write failing: %d writes, the base has %s", ext_writes - writes,
          ext_all());
    check(log_starts(EXT_SAYS "CESSB on, +4.0 dB, TX filter 200-2800 Hz, CW peak off, Q 6.0: not written") == 1
              && log_lines(EXT_SAYS "CESSB on, +4.0 dB, TX filter 200-2800 Hz, CW peak off, Q 6.0: written") == 1
              && log_starts(EXT_SAYS) == lines + 2, "a write failing: its two lines in the log, no others");

    /* Found only with a keepalive's block: the settings of the start kept, one block then */
    ext_kind = EXT_NAK;
    ext_base_start();
    hw_start();
    writes = ext_writes;
    check(!(hw_caps() & EXT_CAPS) && !hw_set_i(HW_TX_FILTER_LOW, 180) && !hw_set_i(HW_TX_FILTER_HIGH, 2600)
              && !hw_set_i(HW_CESSB, 1) && !hw_set_f(HW_CESSB_POWER_UP_F, 5.0f) && !hw_set_i(HW_CW_PEAK, 1)
              && !hw_set_i(HW_CW_PEAK_Q, 20) && hw_resend_all() && ext_writes == writes, "the page not found at the "
          "start: hw_caps 0x%x, %d writes (none)", hw_caps(), ext_writes - writes);
    ext_kind = EXT_GDYULDIN;
    check(hw_resend_all() && (hw_caps() & EXT_CAPS) == EXT_CAPS && ext_writes == writes + 2
              && ext_last(0x00B40A28u, 0x00003201u, 0x00001401u) && ext_base_has(true, 50, true)
              && ext_base_has2(180, 2600, true, 20), "the page found later: hw_caps 0x%x, %d writes, the base has %s",
          hw_caps(), ext_writes - writes, ext_all());

    check(ext_odd == 0 && ext_writes == ext_magics + ext_blocks, "%d writes to the page that are neither the magic nor "
          "the whole block, or with a word of 3 to 7, %d in all, %d magics, %d blocks", ext_odd, ext_writes, ext_magics,
          ext_blocks);
}

/* The interval starts at the return of the whole block, not when its transfer started. */
static void poweroff_after(int elapsed, int wait, const char *what) {
    int64_t start = clock_us;
    int     calls = poweroffs, writes = xfers;

    clock_us += elapsed;
    hw_poweroff();
    check(off_at == writes + 1 && xfers == off_at && poweroff_at == off_at && poweroffs == calls + 1,
          "%s: expected just ff fe 09 80 before the library power-off, writes: %d, power-offs: %d",
          what, xfers - writes, poweroffs - calls);
    if (off_at > writes) {
        int64_t waited = off_start_us - start - elapsed;
        check(waited == wait && clock_us == off_start_us + XFER_US,
              "%s: waited %lld us before the command (expected %d), %lld us after",
              what, (long long)waited, wait, (long long)(clock_us - off_start_us - XFER_US));
    }
}

static void poweroff_cases(void) {
    ext_kind = EXT_ZEROS;
    stock_version = "1.0.7";
    hw_start();
    x6200_control_cmd(x6200_sple_atue_trx, 0);
    poweroff_after(0, 0, "before first keepalive");
    hw_resend_all();
    poweroff_after(902, 99098, "short interval");
    hw_resend_all();
    poweroff_after(99999, 1, "just short");
    hw_resend_all();
    poweroff_after(100000, 0, "at the boundary");
    hw_resend_all();
    poweroff_after(214677, 0, "already spaced");
    hw_resend_all();
    clock_us += 99000;
    hw_resend_all();
    poweroff_after(902, 99098, "only the latest keepalive counts");
    hw_resend_all();
    int sent_before = blocks;
    block_fails = 1;
    hw_resend_all();
    check(blocks == sent_before + 1, "the library's retry did not deliver the block");
    poweroff_after(902, 99098, "retry delivered the keepalive");
    block_fails = 2;
    check(!hw_resend_all(), "failed keepalive reported as sent");
    poweroff_after(0, 100000, "indeterminate delivery still gets the gap");
    hw_resend_all();
    interrupt_wait = 1;
    poweroff_after(0, 100000, "interrupted sleep");
    hw_resend_all();
    interrupt_wait = 5;
    poweroff_after(0, 93750, "bounded interruptions");
    check(interrupt_wait == 1, "unexpected sleep retries: %d interrupts left", interrupt_wait);
    interrupt_wait = 0;
    hw_resend_all();
    poweroff_after(-1, 0, "clock moved backwards");
    hw_resend_all();
    clock_failed = true;
    poweroff_after(0, 0, "missing clock");
    hw_resend_all();
    clock_failed = false;
    poweroff_after(0, 0, "missing keepalive timestamp");
    hw_resend_all();
    x6200_control_cmd(x6200_sple_atue_trx, x6200_sple);
    poweroff_after(0, 0, "other flags set");
    x6200_control_cmd(x6200_sple_atue_trx, x6200_power_off);
    hw_resend_all();
    poweroff_after(0, 0, "power-off bit already set");
    x6200_control_cmd(x6200_sple_atue_trx, 0);
    hw_resend_all();
    int before = poweroffs, writes = xfers;
    lend_during_wait = true;
    hw_poweroff();
    lend_during_wait = false;
    hw_poweroff();
    check(poweroffs == before && xfers == writes, "power-off while the base was lent");
    hw_base_hold(false);
    hw_resend_all();
    writes = xfers;
    lend_during_wait = true;
    interrupt_wait = 1;
    int64_t start = clock_us;
    hw_poweroff();
    check(poweroffs == before && xfers == writes && clock_us - start == 50000, "retry after base hold");
    lend_during_wait = false;
    hw_base_hold(false);

    stock_version = "V1.0.7";
    hw_start();
    hw_resend_all();
    poweroff_after(902, 99098, "stock version with V prefix");
    stock_version = "v1.0.7 \r\n";
    hw_start();
    hw_resend_all();
    poweroff_after(902, 99098, "stock version with field padding");
    /* A fully padded 32-byte field need not end in a NUL before the date. */
    stock_version = "1.0.7                           " "20260116";
    hw_start();
    check(strlen(hw_base_ver_str()) == 32, "version crossed the date boundary: %s", hw_base_ver_str());
    hw_resend_all();
    poweroff_after(902, 99098, "full version field followed by date");
    hw_resend_all();
    info_fails = 1;
    hw_start();
    check(!strcmp(hw_base_ver_str(), "?"), "version after info read failed: %s", hw_base_ver_str());
    hw_resend_all();
    poweroff_after(0, 0, "unreadable version");
    stock_version = "1.0.7-dev";
    hw_start();
    hw_resend_all();
    poweroff_after(902, 0, "development suffix");
    stock_version = "1.0.70";
    hw_start();
    hw_resend_all();
    poweroff_after(902, 0, "version with same prefix");
    stock_version = "V1.0.8";
    hw_start();
    hw_resend_all();
    poweroff_after(902, 0, "stock 1.0.8");
    reject_off = true;
    poweroff_after(0, 0, "stock 1.0.8, host command failed");
    reject_off = false;

    /* A delayed answer from the extended page takes precedence over the version. */
    ext_kind = EXT_NAK;
    stock_version = "1.0.7";
    hw_start();
    ext_kind = EXT_GDYULDIN;
    hw_resend_all();
    check((hw_caps() & EXT_CAPS) == EXT_CAPS, "extended page not detected on retry");
    poweroff_after(0, 0, "extended page found after startup");
}

/* Ultimatic as radio.c sends it at the GUI's start, then `set`, both with the info block answered as at_start; the base
 * has `first` for it. Answered as `later` from then on: `then`, from the next keepalive's block on. The base reports
 * `ver`, not read the first `unread` times. has: its keyer has Ultimatic, and the GUI can know. hw_caps offers it from
 * the page on then, and never otherwise, nor does such a base get a 2 */
static void iambic_cases(void) {
    enum { A = radio_iambic_a, B = radio_iambic_b, U = radio_iambic_ultimatic };
    static const struct {
        const char *what;
        int         at_start, later;
        const char *ver;
        int         unread;
        unsigned    set, first, then;
        bool        has;
    } v[] = {
        {"Xiegu's base, zeros", EXT_ZEROS, EXT_ZEROS, "V1.0.8", 0, U, B, B, false},
        {"Xiegu's base, no answer", EXT_NAK, EXT_NAK, "V1.0.8", 0, U, B, B, false},
        {"Xiegu's base, a later version", EXT_ZEROS, EXT_ZEROS, "V1.2.0", 0, U, B, B, false},
        {"gdyuldin's 1.0.0 as released", EXT_ZEROS, EXT_ZEROS, "1.0.0", 0, U, B, B, false},
        {"gdyuldin's 1.0.0 with the page", EXT_GDYULDIN, EXT_GDYULDIN, "1.0.0", 0, U, B, B, false},
        {"gdyuldin's 1.0.0, the page found later", EXT_NAK, EXT_GDYULDIN, "1.0.0", 0, U, B, B, false},
        {"gdyuldin's 1.1.0", EXT_GDYULDIN, EXT_GDYULDIN, "1.1.0", 0, U, U, U, true},
        {"gdyuldin's 1.1.0, the page found later", EXT_NAK, EXT_GDYULDIN, "1.1.0", 0, U, B, U, true},
        {"a 2.0.0", EXT_GDYULDIN, EXT_GDYULDIN, "2.0.0", 0, U, U, U, true},
        {"ours", EXT_GDYULDIN, EXT_GDYULDIN, BASE_OURS_VER, 0, U, U, U, true},
        {"ours, the page found later", EXT_NAK, EXT_GDYULDIN, BASE_OURS_VER, 0, U, B, U, true},
        {"ours, A set, the page found later", EXT_NAK, EXT_GDYULDIN, BASE_OURS_VER, 0, A, A, A, true},
        {"ours, the version read at the third try", EXT_GDYULDIN, EXT_GDYULDIN, BASE_OURS_VER, 2, U, U, U, true},
        {"ours, version and page not read at first", EXT_NAK, EXT_GDYULDIN, BASE_OURS_VER, 1, U, B, U, true},
        {"ours, the version never read", EXT_GDYULDIN, EXT_GDYULDIN, BASE_OURS_VER, 1000, U, B, B, false},
    };

    for (size_t i = 0; i < sizeof(v) / sizeof(v[0]); i++) {
        ext_kind    = v[i].at_start;
        ext_version = stock_version = v[i].ver;
        info_fails  = v[i].unread;
        ultimatics  = 0;
        ext_base_start();
        hw_start();
        hw_set_i(HW_IAMBIC_MODE, radio_iambic_ultimatic);
        hw_set_i(HW_IAMBIC_MODE, v[i].set);
        for (int k = 0; k <= 15; k++) {
            unsigned want = k ? v[i].then : v[i].first;
            bool     has  = v[i].has && ext_kind == EXT_GDYULDIN;
            bool     sent_all = hw_resend_all(), offered = hw_caps() & HW_CAP_ULTIMATIC;

            check(sent_all && base_iambic() == want && offered == has, "Ultimatic, %s: the base has mode %u after "
                  "keepalive %d (%u), hw_caps %s it", v[i].what, base_iambic(), k, want,
                  offered ? "offers" : "does not offer");
            ext_kind = v[i].later;
        }
        check((ultimatics > 0) == (v[i].then == U), "Ultimatic, %s: a 2 sent %d times", v[i].what, ultimatics);
    }
    info_fails    = 0;
    stock_version = "V1.0.8";
    ext_version   = BASE_OURS_VER;
}

/* The RX filter (#606): a setting changed, then the edges the GUI has with it (cur_filter_low_compute and
 * cur_filter_high_compute of src/cfg/settings_manager.cpp: in CW its width around the key tone, from 0 up). As radio.c
 * sends them: low, then high, and only one that changed, so that with a width over twice the key tone a new key tone
 * comes alone. The four bases: Xiegu's answering zeros or nothing, gdyuldin's found at the start or by a keepalive's
 * block */
static void rx_filter_cases(void) {
    enum { MODE_A, MODE_B, VFO, TONE };
    static const struct {
        const char *what;
        int         set, v;
        int         low, high;          /* the GUI's edges, in the audio: what Xiegu's base gets */
        int         to_low, to_high;    /* what gdyuldin's gets */
        int         from, to;           /* what that one passes, in the audio */
    } v[] = {
        {"CW, 500 Hz at 700", TONE, 700, 450, 950, -250, 250, 450, 950},
        {"the key tone to 600", TONE, 600, 350, 850, -250, 250, 350, 850},
        {"CW-R", MODE_A, radio_mode_cwr, 350, 850, -250, 250, 350, 850},
        {"CW-R, 1300 Hz, from 0 in the audio", TONE, 600, 0, 1300, -700, 500, 100, 1199},
        {"CW, 1300 Hz", MODE_A, radio_mode_cw, 0, 1300, -500, 700, 100, 1199},
        {"CW, 1300 Hz, the key tone to 640", TONE, 640, 0, 1300, -540, 660, 100, 1279},
        {"CW, 1300 Hz, the key tone to 700", TONE, 700, 50, 1350, -600, 650, 100, 1350},
        {"CW, 1200 Hz", TONE, 700, 100, 1300, -600, 600, 100, 1300},
        {"CW, 100 Hz", TONE, 700, 650, 750, -50, 50, 650, 750},
        {"CW, 100 Hz, the key tone to 800", TONE, 800, 750, 850, -50, 50, 750, 850},
        {"USB", MODE_A, radio_mode_usb, 100, 2900, 100, 2900, 100, 2900},
        {"USB, the key tone to 750 and", TONE, 750, 100, 2900, 100, 2900, 100, 2900},
        {"USB, back to 800", TONE, 800, 100, 2900, 100, 2900, 100, 2900},
        {"USB, the other VFO to CW", MODE_B, radio_mode_cw, 100, 2900, 100, 2900, 100, 2900},
        {"the other VFO, CW", VFO, RADIO_VFO_B, 550, 1050, -250, 250, 550, 1050},
        {"CW, its mode USB-D for an app's transmission", MODE_B, radio_mode_usb_dig, 550, 1050, 550, 1050, 550, 1050},
        {"CW again after it", MODE_B, radio_mode_cw, 550, 1050, -250, 250, 550, 1050},
        {"CW, the first VFO to CW-R", MODE_A, radio_mode_cwr, 550, 1050, -250, 250, 550, 1050},
        {"the first VFO, CW-R", VFO, RADIO_VFO_A, 550, 1050, -250, 250, 550, 1050},
        {"LSB", MODE_A, radio_mode_lsb, 200, 2700, 200, 2700, 200, 2700},
        {"AM", MODE_A, radio_mode_am, -4000, 4000, -4000, 4000, -4000, 4000},
        {"NFM", MODE_A, radio_mode_nfm, -6000, 6000, -6000, 6000, -6000, 6000},
        {"CW after NFM", MODE_A, radio_mode_cw, 550, 1050, -250, 250, 550, 1050},
    };

    for (int b = 0; b < 4; b++) {
        bool        ours = b & 1, later = b & 2;
        const char *base = !ours ? later ? "Xiegu's base, no answer" : "Xiegu's base"
                                 : later ? "gdyuldin's base, found later" : "gdyuldin's base";
        int         low = 450, high = 950, start;

        /* The GUI's start: the modes, the VFO in use, no filter before its edges, and the key tone after them */
        hw_set_i(HW_FILTER1_LOW, 0);
        hw_set_i(HW_FILTER1_HIGH, 0);
        ext_kind = later ? EXT_NAK : ours ? EXT_GDYULDIN : EXT_ZEROS;
        ext_base_start();
        check(hw_control_init(), "the RX filter, %s: hw_control_init failed", base);
        hw_start();
        start = xfers;
        hw_vfo_set_mode(RADIO_VFO_A, radio_mode_cw);
        hw_vfo_set_mode(RADIO_VFO_B, radio_mode_lsb);
        hw_set_i(HW_VFO_CUR, RADIO_VFO_A);
        check(xfers == start + 3 && !reg_sent(FILTER_ADDR), "the RX filter, %s: %d transfers before its edges (3), %d "
              "to %d Hz", base, xfers - start, filter_low(), filter_high());
        hw_set_i(HW_FILTER1_LOW, low);
        hw_set_i(HW_FILTER1_HIGH, high);
        if (ours && later) {
            /* Taken for Xiegu's until the page is found: the key tone twice in what it passes, and the edges crossed,
             * as they came before the key tone */
            hw_set_i(HW_KEY_TONE, 700);
            ext_kind = EXT_GDYULDIN;
            check(filter_low() == 450 && filter_high() == 950 && heard_low() == 1150 && heard_high() == 1250,
                  "the RX filter, %s, before that: sent %d to %d Hz, passes %d to %d (450 to 950, 1150 to 1250)", base,
                  filter_low(), filter_high(), heard_low(), heard_high());
            check(hw_resend_all() && filter_low() == -250 && filter_high() == 250 && heard_low() == 450
                      && heard_high() == 950, "the RX filter, %s, then: sent %d to %d Hz, passes %d to %d (-250 to "
                  "250, 450 to 950)", base, filter_low(), filter_high(), heard_low(), heard_high());
        }

        for (size_t i = 0; i < sizeof(v) / sizeof(v[0]); i++) {
            int  to_low = ours ? v[i].to_low : v[i].low, to_high = ours ? v[i].to_high : v[i].high;
            int  from = ours ? v[i].from : v[i].low, to = ours ? v[i].to : v[i].high;
            int  before = xfers, edges = (v[i].low != low) + (v[i].high != high), after;
            bool again;

            switch (v[i].set) {
                case MODE_A:
                case MODE_B:    hw_vfo_set_mode(v[i].set == MODE_B ? RADIO_VFO_B : RADIO_VFO_A, v[i].v); break;
                case VFO:       hw_set_i(HW_VFO_CUR, v[i].v); break;
                case TONE:      hw_set_i(HW_KEY_TONE, v[i].v); break;
            }
            /* Xiegu's base: the setting, and for each new edge the filter's register and its mode's own */
            check(ours || (xfers == before + 1 && filter_low() == low && filter_high() == high), "the RX filter, %s, "
                  "%s: %d transfers with the setting (1), %d to %d Hz sent (%d to %d)", base, v[i].what,
                  xfers - before, filter_low(), filter_high(), low, high);
            /* gdyuldin's, before a new edge comes: the ones from before the setting already as it wants them now */
            if (ours) {
                int first = cw_around() && low < 100 ? 100 : low;
                int last  = cw_around() && high > 2 * cw_tone - 1 ? 2 * cw_tone - 1 : high;

                check(heard_low() == first && heard_high() == last, "the RX filter, %s, %s, the setting alone: sent %d "
                      "to %d Hz, passes %d to %d (%d to %d)", base, v[i].what, filter_low(), filter_high(),
                      heard_low(), heard_high(), first, last);
            }
            if (v[i].low != low) hw_set_i(HW_FILTER1_LOW, v[i].low);
            if (v[i].high != high) hw_set_i(HW_FILTER1_HIGH, v[i].high);
            low  = v[i].low;
            high = v[i].high;
            check(ours || xfers == before + 1 + 2 * edges, "the RX filter, %s, %s: %d transfers (%d)", base, v[i].what,
                  xfers - before, 1 + 2 * edges);
            check(filter_low() == to_low && filter_high() == to_high && heard_low() == from && heard_high() == to,
                  "the RX filter, %s, %s: sent %d to %d Hz, passes %d to %d (%d to %d, %d to %d)", base, v[i].what,
                  filter_low(), filter_high(), heard_low(), heard_high(), to_low, to_high, from, to);
            check(hw_get_i(HW_FILTER1_LOW) == low && hw_get_i(HW_FILTER1_HIGH) == high, "the RX filter, %s, %s: "
                  "hw_get_i %d and %d (%d, %d)", base, v[i].what, hw_get_i(HW_FILTER1_LOW),
                  hw_get_i(HW_FILTER1_HIGH), low, high);

            /* The same edges again: nothing; the keepalive's block as they were */
            after = xfers;
            again = hw_set_i(HW_FILTER1_LOW, low) || hw_set_i(HW_FILTER1_HIGH, high);
            check(!again && xfers == after && hw_resend_all() && filter_low() == to_low && filter_high() == to_high
                      && heard_low() == from && heard_high() == to, "the RX filter, %s, %s, the same again and a "
                  "keepalive: %d to %d Hz sent", base, v[i].what, filter_low(), filter_high());
        }
    }
    ext_kind = EXT_ZEROS;
}

int main(void) {
    /* The results on stdout; what the code under test prints (the library on stdout, ours on stderr) in the log */
    out = fdopen(dup(STDOUT_FILENO), "w");
    if (!out || !freopen(LOG, "w", stderr)) return 1;
    setvbuf(stderr, NULL, _IONBF, 0);
    setvbuf(stdout, NULL, _IONBF, 0);
    dup2(STDERR_FILENO, STDOUT_FILENO);

    /* The start: the library's block with 0 there, register 32 alone at 0x0a after the host commands and the block,
     * once; the library's copy at 0x0a; one line in the log */
    cal_init();
    check(hw_control_init(), "the start: hw_control_init failed");
    check(blocks == 1 && block_reg32 == 0, "the start: %d blocks, register 32 at 0x%x in the library's own (1, 0)",
          blocks, block_reg32);
    check(reg32s == 1 && reg_sent(REG32_ADDR) == 0x0a, "the start: register 32 written %d times, 0x%x (once, 0x0a)",
          reg32s, reg_sent(REG32_ADDR));
    check(host_at && host_at < block_at && block_at < reg32_at,
          "the start: host commands at transfer %d, the block at %d, register 32 at %d (in that order)", host_at,
          block_at, reg32_at);
    check(x6200_control_get(x6200_reg_32) == 0x0a, "the start: the library's copy of register 32 is 0x%x",
          x6200_control_get(x6200_reg_32));
    check(log_lines(LINE) == 1, "the start: \"%s\" in the log %d times (once)", LINE, log_lines(LINE));

    /* The keepalive's block every second: 0x0a in it */
    check(hw_resend_all(), "the keepalive: hw_resend_all failed");
    check(blocks == 2 && block_reg32 == 0x0a, "the keepalive: %d blocks, register 32 at 0x%x in the last (2, 0x0a)",
          blocks, block_reg32);

    /* The CW keyer's register (33) and the QSK time's (34) after it set: register 32 not written again,
     * and still 0x0a in the next block */
    hw_set_i(HW_KEY_TONE, 700);
    hw_set_i(HW_QSK_TIME, 50);
    check(hw_resend_all(), "the settings: hw_resend_all failed");
    check(reg32s == 1 && blocks == 3 && block_reg32 == 0x0a,
          "the settings: register 32 written %d times, %d blocks, 0x%x in the last (1, 3, 0x0a)", reg32s, blocks,
          block_reg32);
    check((reg_sent(x6200_ks_km_kimb_cwtone_cwvol_cwtrain * 4) >> 12 & 0x7ff) == 700
              && (reg_sent(x6200_qsktime_kr * 4) & 0xffff) == 50,
          "the settings: the keyer's tone %u Hz and the QSK time %u ms in the block (700, 50)",
          reg_sent(x6200_ks_km_kimb_cwtone_cwvol_cwtrain * 4) >> 12 & 0x7ff, reg_sent(x6200_qsktime_kr * 4) & 0xffff);

    /* The library's init failing (radio.c tries again): nothing written; the next one writes it after its block */
    info_fails = 1;
    int before = xfers;
    check(!hw_control_init(), "a failed init: hw_control_init succeeded");
    check(xfers == before && reg32s == 1, "a failed init: %d transfers, register 32 written %d times (0, 1)",
          xfers - before, reg32s);
    check(hw_control_init(), "the init after it: hw_control_init failed");
    check(blocks == 4 && block_reg32 == 0 && reg32s == 2 && block_at < reg32_at && reg_sent(REG32_ADDR) == 0x0a,
          "the init after it: %d blocks, 0x%x in the library's, register 32 written %d times, 0x%x after it "
          "(4, 0, 2, 0x0a)", blocks, block_reg32, reg32s, reg_sent(REG32_ADDR));
    check(hw_resend_all() && block_reg32 == 0x0a, "the init after it: 0x%x in the keepalive's block", block_reg32);
    check(log_lines(LINE) == 2, "the init after it: the line in the log %d times (twice)", log_lines(LINE));

    open_tx_cases();
    ext_cases();
    ext_cases2();
    notice_cases();
    poweroff_cases();
    iambic_cases();
    rx_filter_cases();

    rds_report_t rds;
    before = xfers;
    check(!hw_rds_report(&rds) && rds_probes == 1 && !rds_payloads, "rfg10: one byte only");
    rds_layout = -1;
    check(!hw_rds_report(&rds) && rds_probes == 2 && !rds_payloads, "short layout transfer");
    rds_layout = 1;
    check(hw_rds_report(&rds) && rds_probes == 3 && rds_payloads == 1 && !strcmp(rds.name, "Klara"),
          "RDS: probe, then one snapshot");
    hw_base_hold(true);
    check(!hw_rds_report(&rds) && rds_probes == 3 && rds_payloads == 1, "no RDS read while lent");
    hw_base_hold(false);
    check(xfers == before, "no RDS writes");

    check(!unknown && !stand_ins, "%d transfers the base has nothing for, %d calls of the pins or the packet line",
          unknown, stand_ins);
    fprintf(out, "%d checks, %d failed\n", checks, fails);
    fclose(out);
    if (!fails) remove(LOG);
    return fails != 0;
}
