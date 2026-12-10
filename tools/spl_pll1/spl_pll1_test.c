/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - host test of how the X6200's boot loader changes the processor's PLL (buildroot/x6200/uboot, #47):
 *  U-Boot's own clock_set_pll1() and clock_init_safe() with our patches, on a clock unit of the test's (see the
 *  Makefile). Both of the SPL's calls: 408 MHz from clock_init_safe() at its start, and 1008 MHz on a processor the
 *  first call left on the PLL. In order, for each:
 *  - the lock bit comes with the first look at it, 255 us after the PLL was switched on (the manual's lock time), and
 *    with the last look: the register writes, the waits and the factors are those that started the radio of #450, in
 *    their order, and the processor ends up on the PLL at the asked rate;
 *  - the lock bit comes one look too late, or never: after 100000 looks the SPL says so and stops, with the processor
 *    on the 24 MHz oscillator, and nothing is written any more (not the PLL6, bus and memory bus clocks that
 *    clock_init_safe() sets up next either);
 *  - the lock bit still up from the PLL's last setting, which the A33's manual does not rule out: it is taken for the
 *    new one, and sdelay(4000) is all the PLL is sure to get. That is how it is, not how it should be.
 *  Whatever comes: the PLL is never changed under a processor that runs from it, and the processor is not put on it
 *  before a look since it was switched on showed the lock bit.
 *
 *  Copyright (c) 2026 RF.Guru
 */

#include <setjmp.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* U-Boot's */
void clock_set_pll1(unsigned int clk);
void clock_init_safe(void);

/* The A33's manual (release 1.1), 3.3: the clock unit's registers, not U-Boot's structure of them */
#define CCU         0x01c20000u
#define PLL_CPUX    (CCU + 0x000)
#define PLL_PERIPH  (CCU + 0x028)
#define CPU_AXI     (CCU + 0x050)
#define AHB1_APB1   (CCU + 0x054)
#define MBUS        (CCU + 0x15c)
#define PRCM        0x01f01400u
#define EN          (1u << 31)
#define LOCK        (1u << 28)

/* The processor's clock source, with the dividers U-Boot writes along: AXI / 3, APB / 2 */
#define ON_OSC24M   0x00010102u
#define ON_PLL1     0x00020102u

#define LOOKS       100000

/* What the function did, in order. Looks at one register in a row are one entry, n of them */
enum { WRITE, LOOK, DELAY, SAY, STOP };
static const char *const ev_name[] = {"write", "look", "sdelay", "puts", "hang"};

struct ev {
    int           what;
    uint32_t      reg, val;
    unsigned long n;
};

static struct ev ev[64];
static int       evs;
static char      said[128];

/* The clock unit. When the lock bit comes: with the look number at_look since the PLL was switched on, or after_us
 * after it; stale: it is up all the time. A look counts as 1 us, a turn of sdelay() as one clock of the processor */
static struct {
    long   at_look;
    double after_us;
    bool   stale;
} lock;

static uint32_t    ccu[0x400 / 4], prcm[0x400 / 4];
static double      now_us, on_us;
static long        looks;
static bool        lock_seen;
static const char *broken;
static jmp_buf     stopped;

static int fails;

static uint32_t *reg(uintptr_t a) {
    if (a >= CCU && a < CCU + sizeof(ccu)) {
        return &ccu[(a - CCU) / 4];
    }
    if (a >= PRCM && a < PRCM + sizeof(prcm)) {
        return &prcm[(a - PRCM) / 4];
    }
    printf("register 0x%08lx is not one of the test's\n", (unsigned long)a);
    exit(2);
}

static void note(int what, uint32_t r, uint32_t val, unsigned long n) {
    if (what == LOOK && evs && ev[evs - 1].what == LOOK && ev[evs - 1].reg == r) {
        ev[evs - 1].n++;
        ev[evs - 1].val = val;
        return;
    }
    if (evs == (int)(sizeof(ev) / sizeof(ev[0]))) {
        printf("more than %d steps\n", evs);
        exit(2);
    }
    ev[evs++] = (struct ev){what, r, val, n};
}

static bool on_pll(void) {
    return *reg(CPU_AXI) >> 17 & 1; /* 1x: the PLL, 01: the oscillator */
}

static double pll_mhz(uint32_t v) {
    return 24.0 * ((v >> 8 & 31) + 1) * ((v >> 4 & 3) + 1) / (((v & 3) + 1) * (1 << (v >> 16 & 3)));
}

uint32_t test_readl(uintptr_t a) {
    uint32_t v = *reg(a);

    if (a == PLL_CPUX) {
        looks++;
        now_us += 1;
        bool up = lock.stale || ((v & EN) && (lock.at_look ? looks >= lock.at_look
                                                           : lock.after_us >= 0 && now_us - on_us >= lock.after_us));
        v          = (v & ~LOCK) | (up ? LOCK : 0);
        lock_seen |= up;
    } else if (a == PLL_PERIPH) {
        v |= LOCK;
    }
    note(LOOK, a, v, 1);
    return v;
}

void test_writel(uint32_t v, uintptr_t a) {
    if (a == PLL_CPUX) {
        if (on_pll()) {
            broken = "the PLL was changed under the processor";
        }
        looks     = 0;
        lock_seen = false;
        on_us     = now_us;
    } else if (a == CPU_AXI && (v >> 17 & 1) && !lock_seen) {
        broken = "the processor was put on the PLL without its lock bit";
    }
    *reg(a) = v;
    note(WRITE, a, v, 0);
}

void sdelay(unsigned long loops) {
    now_us += loops / (on_pll() ? pll_mhz(*reg(PLL_CPUX)) : 24.0);
    note(DELAY, 0, 0, loops);
}

void udelay(unsigned long usec) {
    printf("udelay(%lu): U-Boot's timer is not up on the first call\n", usec);
    exit(2);
}

void test_puts(const char *s) {
    snprintf(said, sizeof(said), "%s", s);
    note(SAY, 0, 0, 0);
}

void hang(void) {
    note(STOP, 0, 0, 0);
    longjmp(stopped, 1);
}

static void check(const char *name, const char *why) {
    printf("%-4s %s%s%s\n", why ? "FAIL" : "ok", name, why ? ": " : "", why ? why : "");
    if (why) {
        fails++;
        for (int i = 0; i < evs; i++) {
            printf("       %-6s reg 0x%08x val 0x%08x n %lu\n", ev_name[ev[i].what], ev[i].reg, ev[i].val, ev[i].n);
        }
    }
}

/* The steps of one change of the PLL from entry i on: up to the looks, then onto the PLL (started) or the stop */
static const char *steps(int i, uint32_t factors, bool started, long want_looks) {
    const struct ev want[] = {
        {WRITE, CPU_AXI, ON_OSC24M, 0},        /* off the PLL */
        {DELAY, 0, 0, 100},
        {WRITE, PLL_CPUX, factors, 0},         /* gated, with the new factors */
        {DELAY, 0, 0, 100},
        {WRITE, PLL_CPUX, factors | EN, 0},    /* and on */
        {LOOK, PLL_CPUX, 0, want_looks},
        {started ? DELAY : SAY, 0, 0, started ? 4000 : 0},
        {started ? WRITE : STOP, started ? CPU_AXI : 0, started ? ON_PLL1 : 0, 0},
        {DELAY, 0, 0, 400000},                 /* started only */
    };
    static char why[160];
    int         n = started ? 9 : 8;

    for (int k = 0; k < n; k++) {
        const struct ev *w = &want[k], *e = &ev[i + k];

        if (i + k >= evs || e->what != w->what || e->reg != w->reg || (w->what == WRITE && e->val != w->val) ||
            (w->what == DELAY && e->n != w->n) || (w->what == LOOK && want_looks && (long)e->n != want_looks)) {
            snprintf(why, sizeof(why), "step %d is not the %s expected there", k + 1, ev_name[w->what]);
            return why;
        }
    }
    return NULL;
}

/* One call on the clock unit as reset leaves it, or as the first call left it. true: it came back */
static bool run(void (*init)(void), unsigned int clk) {
    evs    = 0;
    looks  = 0;
    broken = NULL;
    memset(said, 0, sizeof(said));
    if (setjmp(stopped)) {
        return false;
    }
    if (init) {
        init();
    } else {
        clock_set_pll1(clk);
    }
    return true;
}

static void reset(void) {
    memset(ccu, 0, sizeof(ccu));
    memset(prcm, 0, sizeof(prcm));
    *reg(PLL_CPUX) = 0x00001000; /* the manual's reset values: off, 408 MHz; the processor on the oscillator */
    *reg(CPU_AXI)  = 0x00010000;
    now_us = on_us = 0;
    lock_seen      = false;
}

static void one_rate(unsigned int mhz, uint32_t factors) {
    static const struct {
        const char *name;
        long        at_look;
        double      after_us;
        bool        stale, starts;
        long        looks; /* 0: not looked at */
    } cases[] = {
        {"lock with the first look", 1, 0, false, true, 1},
        {"lock 255 us after the PLL is on", 0, 255, false, true, 0},
        {"lock with the last look", LOOKS, 0, false, true, LOOKS},
        {"lock one look after the last", LOOKS + 1, 0, false, false, LOOKS},
        {"no lock at all", 0, -1, false, false, LOOKS},
        {"lock bit left from the last setting (a limit)", 0, 0, true, true, 1},
    };

    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        char        name[96];
        const char *why;

        snprintf(name, sizeof(name), "%u MHz, %s", mhz, cases[i].name);
        reset();
        if (mhz != 408) { /* the second call: the first one's PLL, locked, with the processor on it */
            lock.at_look = 1, lock.after_us = 0, lock.stale = false;
            if (!run(NULL, 408000000) || !on_pll()) {
                check(name, "the first call did not start");
                continue;
            }
        }
        lock.at_look  = cases[i].at_look;
        lock.after_us = cases[i].after_us;
        lock.stale    = cases[i].stale;

        bool back = run(NULL, mhz * 1000000);

        why = broken;
        if (!why && back != cases[i].starts) {
            why = back ? "it went on" : "it stopped";
        }
        if (!why) {
            why = steps(0, factors, cases[i].starts, cases[i].looks);
        }
        if (!why && evs != (cases[i].starts ? 9 : 8)) {
            why = "there is more after it";
        }
        if (!why && cases[i].starts &&
            (!on_pll() || pll_mhz(*reg(PLL_CPUX)) != mhz || (*reg(PLL_CPUX) & 3) || said[0])) {
            why = "not on the PLL at the asked rate with M = 1, or something was said";
        }
        if (!why && !cases[i].starts && (on_pll() || !strstr(said, "PLL1: no lock"))) {
            why = "not on the oscillator, or the message is not there";
        }
        check(name, why);
    }
}

/* clock_init_safe(): the SPL's first call with what comes after it */
static void first_call(bool locks) {
    const char *why;
    int         pll = -1, next = 0;

    reset();
    lock.at_look = 0, lock.after_us = locks ? 255 : -1, lock.stale = false;

    bool back = run(clock_init_safe, 0);

    for (int i = 0; i < evs; i++) {
        if (ev[i].what == WRITE && ev[i].reg == CPU_AXI && pll < 0) {
            pll = i;
        }
        if (ev[i].what == WRITE && (ev[i].reg == PLL_PERIPH || ev[i].reg == AHB1_APB1 || ev[i].reg == MBUS)) {
            next++;
        }
    }
    why = broken;
    if (!why && pll < 0) {
        why = "no PLL change";
    }
    if (!why) {
        why = steps(pll, 0x00001000, locks, locks ? 0 : LOOKS);
    }
    if (!why && locks && (!back || next != 3 || ev[pll + 9].reg != PLL_PERIPH)) {
        why = "the other clocks are not set up after it";
    }
    if (!why && !locks && (back || next || evs != pll + 8 || on_pll())) {
        why = "it went on with the other clocks";
    }
    check(locks ? "the SPL's clock set-up, with the lock" : "the SPL's clock set-up, no lock at all", why);
}

int main(void) {
    one_rate(408, 0x00001000);  /* N = 17, K = 1, M = 1 */
    one_rate(1008, 0x00001410); /* N = 21, K = 2, M = 1 */
    first_call(true);
    first_call(false);
    printf("%s\n", fails ? "FAILED" : "all ok");
    return fails ? 1 : 0;
}
