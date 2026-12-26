/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Host test of src/bat_watch.c (#160): the low-battery power-off as radio.c feeds it, one reading of the base's
 *  supply every 0.4 s. Built as the X6100 (6.0 V) and as the X6200 (BOARD_X6200, 7.0 V): not before the readings
 *  count, at BAT_LOW three readings in a row, back off at BAT_HIGH, not on external power (on the X6200 12.0 V and
 *  more on DC IN); and on the X6200 #160's discharges, on battery and on a charger under 12 V, the power-off's 30 s
 *  and the save done before the base's own cut, and a supply close to 12.0 V or one that sags on TX. The warning
 *  apart from the power-off (bat_warn_reading, #500), at both radios' pace: with it on receive, none for a TX that sags
 *  the battery and is over with the battery back up, after the TX when it is not, during one that goes on. Then the
 *  voltage's % (bat_watch_cap) on a 0.1 V step, and on external power (bat_watch_cap_ext) with a base that has lost
 *  count (#223), on a supply that does not hold the battery up too, and one that counts right.
 */

#include "bat_watch.h"

#include <stdio.h>
#include <string.h>

#define READ_MS 400         /* radio.c: a reading every 12 packets, about 0.4 s */
#define T0      1000000     /* the GUI's start, ms of the monotonic clock */
#define OFF_MS  35000       /* from "Low battery!" to the radio off: the 30 s, then the charger, the save, the sync */
#define CUT_MS  30000       /* the 30 s alone (screen_main.c) */
#define FT8_TX  12640       /* an FT8 transmission, and the receive until the next */
#define FT8_RX  17360
#define NONE    (-1)

static int         fails, checks;
static bat_watch_t w;
static bat_warn_t  warn;
static long        warned;  /* when the warning came due in the last feed(), in ms into it, or NONE */
static uint64_t    now;
static long        read_ms = READ_MS;   /* a reading every */
static bool        on_tx;   /* the readings feed() gives are on TX */
static bool        no_bat;  /* and with the base's no battery */

static void check(bool ok, const char *what, long v) {
    checks++;
    if (!ok) {
        fails++;
        printf("FAIL %s: %ld\n", what, v);
    }
}

/* A fresh start: the first reading at T0 */
static void start(void) {
    memset(&w, 0, sizeof(w));
    memset(&warn, 0, sizeof(warn));
    now    = T0;
    on_tx  = false;
    no_bat = false;
}

/* Readings every read_ms for ms: when low first changed, in ms into the stretch, or NONE. The warning after each, as
 * radio.c does */
static long feed(uint8_t vbat, uint8_t vext, bool flag, bool charging, long ms) {
    long changed = NONE;

    warned = NONE;
    for (long t = 0; t < ms; t += read_ms, now += read_ms) {
        bool was = warn.due;

        if (bat_watch_reading(&w, vbat, vext, flag, charging, no_bat, on_tx, now) && changed == NONE) {
            changed = t;
        }
        if (bat_warn_reading(&warn, &w, on_tx, now) && !was && warned == NONE) {
            warned = t;
        }
    }
    return changed;
}

/* The same on TX */
static long feed_tx(uint8_t vbat, uint8_t vext, bool flag, bool charging, long ms) {
    on_tx  = true;
    long t = feed(vbat, vext, flag, charging, ms);
    on_tx  = false;
    return t;
}

/* The same sequence as radio.c, including the TX hold. */
static int display(uint8_t vbat, uint8_t vext, uint8_t batcap, bool missing, bool tx) {
    bat_watch_reading(&w, vbat, vext, vext >= BAT_NONE, vext >= BAT_NONE, missing, tx, now);
    int cap = bat_watch_display(&w, vbat, batcap, tx, now);
    now += READ_MS;
    return cap;
}

static int pct(uint8_t vbat, uint8_t vext, uint8_t batcap) {
    return display(vbat, vext, batcap, false, false);
}

/* pct() for ms: the lowest and the highest % shown */
static void pct_for(uint8_t vbat, uint8_t vext, uint8_t batcap, long ms, int *lo, int *hi) {
    *lo = 255;
    *hi = -1;
    for (long t = 0; t < ms; t += READ_MS) {
        int p = pct(vbat, vext, batcap);

        *lo = p < *lo ? p : *lo;
        *hi = p > *hi ? p : *hi;
    }
}

/* From a start, until the readings count: on battery, or with vext on the jack */
static void settled(uint8_t vbat, uint8_t vext) {
    start();
    feed(vbat, vext, vext >= BAT_NONE, false, BAT_SETTLE_MS + READ_MS);
    check(w.counts && !w.low, "the readings count after the settle", vbat);
}

/* The low battery's warning apart from its power-off (#500), with a reading every pace ms */
static void warnings(long pace) {
    long t, off = 2 * pace;     /* the power-off's third reading */
    int  starts = 0, ends = 0, said = 0;

    read_ms = pace;

    /* On receive with the power-off, at the same reading, and once */
    settled(BAT_LOW + 5, 0);
    t = feed(BAT_LOW, 0, false, false, 5000);
    check(t == off && warned == t, "at BAT_LOW on receive: the warning with the power-off", warned);
    check(feed(BAT_LOW + 1, 0, false, false, 20000) == NONE && warned == NONE && warn.due, "one step over: said once",
          warned);
    feed(BAT_HIGH, 0, false, false, pace);
    check(!w.low && !warn.due, "at BAT_HIGH: no longer due", 0);

    /* The report: FT8 with the battery well up on receive (the X6200 at 7.8 V), at BAT_LOW and under on each TX. The
     * power-off starts at each and is called off after it, as before; no warning in 10 min */
    settled(BAT_LOW + 8, 0);
    for (int i = 0; i < 20; i++) {
        starts += feed_tx(BAT_LOW - i % 3, 0, false, false, FT8_TX) == off && w.low;
        said += warned != NONE;
        ends += feed(BAT_LOW + 8, 0, false, false, FT8_RX) == 0 && !w.low;
        said += warned != NONE;
    }
    check(starts == 20 && ends == 20, "FT8 that sags the battery to BAT_LOW: the power-off as before", starts + ends);
    check(said == 0, "and no warning", said);

    /* Coming back over two seconds, to BAT_HIGH and no further: none */
    settled(BAT_HIGH, 0);
    feed_tx(BAT_LOW, 0, false, false, FT8_TX);
    feed(BAT_LOW, 0, false, false, 1000);
    feed(BAT_HIGH - 1, 0, false, false, 1000);
    check(w.low && !warn.due, "still down 2 s after the TX: not yet", 0);
    check(feed(BAT_HIGH, 0, false, false, 5000) == 0 && warned == NONE, "then BAT_HIGH: no warning", warned);

    /* The power-off started just after a TX that did not: the same wait */
    feed_tx(BAT_LOW + 1, 0, false, false, 5000);
    t = feed(BAT_LOW, 0, false, false, 3000);
    check(t == off && w.low && warned == NONE, "at BAT_LOW just after a TX: the power-off, no warning yet", warned);
    check(feed(BAT_HIGH, 0, false, false, 5000) == 0 && warned == NONE, "then BAT_HIGH: none", warned);

    /* Keyed again before the 5 s are over: they start again */
    said = 0;
    for (int i = 0; i < 2; i++) {
        feed_tx(BAT_LOW, 0, false, false, 3000);
        said += warned != NONE;
        feed(BAT_LOW, 0, false, false, 4000);
        said += warned != NONE;
    }
    check(w.low && said == 0, "two short TX, 4 s after each: none", said);

    /* Still down after a short TX, at BAT_LOW or a step under BAT_HIGH, where the power-off goes on: the warning 5 s
     * after it. Called off by BAT_HIGH, the next TX holds it back again */
    for (uint8_t v = BAT_LOW - 1; v < BAT_HIGH; v++) {
        settled(BAT_LOW + 8, 0);
        t = feed_tx(BAT_LOW, 0, false, false, 4000);
        check(t == off && w.low && warned == NONE, "a TX at BAT_LOW: the power-off, no warning yet", warned);
        check(feed(v, 0, false, false, 10000) == NONE && w.low && warned >= BAT_WARN_RX_MS - pace &&
              warned < BAT_WARN_RX_MS, "still down after it: the warning 5 s after the TX", warned);
        feed(BAT_HIGH, 0, false, false, 5000);
        check(!w.low && !warn.due, "then BAT_HIGH: called off, no longer due", 0);
        feed_tx(BAT_LOW, 0, false, false, 4000);
        check(w.low && warned == NONE, "the next TX: held back again", warned);
    }

    /* Still down after an FT8 TX: the warning 15 s after the power-off started, 15 s before the radio is off */
    settled(BAT_LOW + 8, 0);
    uint64_t low_at = now + off;

    t = feed_tx(BAT_LOW, 0, false, false, FT8_TX);
    check(t == off && warned == NONE, "an FT8 TX at BAT_LOW: no warning yet", warned);
    uint64_t rx_at = now;

    feed(BAT_LOW, 0, false, false, 10000);
    t = warned == NONE ? NONE : (long)(rx_at + warned - low_at);
    check(t >= BAT_WARN_TX_MS && t < BAT_WARN_TX_MS + pace, "still down after it: the warning, 15 s left", t);

    /* A TX that goes on (WSPR, SSTV, a long over), whose end the power-off does not wait for: during it, as late.
     * From the last start: one reading at BAT_HIGH calls the power-off off */
    settled(BAT_LOW + 8, 0);
    t = feed_tx(BAT_LOW, 0, false, false, CUT_MS);
    check(t == off && warned >= t + BAT_WARN_TX_MS && warned < t + BAT_WARN_TX_MS + pace,
          "a TX that goes on: the warning 15 s after the power-off started", warned);
    check(warned != NONE && t + CUT_MS - warned > 14000, "with more than 14 s left", t + CUT_MS - warned);
    settled(BAT_LOW + 8, 0);
    feed_tx(BAT_LOW, 0, false, false, 14000);
    said = warned != NONE;
    check(feed_tx(BAT_HIGH, 0, false, false, pace) == 0, "BAT_HIGH on TX: called off", 0);
    feed_tx(BAT_LOW, 0, false, false, 14000);
    check(w.low && said == 0 && warned == NONE, "14 s down on TX, twice: none", warned);

#ifdef BOARD_X6200
    /* On a supply that does not hold the battery up (#160), as on battery */
    settled(BAT_LOW + 8, 118);
    starts = said = 0;
    for (int i = 0; i < 20; i++) {
        starts += feed_tx(BAT_LOW, 116, true, true, FT8_TX) == off;
        said += warned != NONE;
        feed(BAT_LOW + 8, 118, true, true, FT8_RX);
        said += warned != NONE;
    }
    check(starts == 20 && said == 0, "on 11.8 V, FT8 that sags the battery to 7.0 V: no warning", said);
    feed_tx(BAT_LOW, 116, true, true, 4000);
    check(feed(BAT_LOW, 118, true, true, 10000) == NONE && warned >= BAT_WARN_RX_MS - pace && warned < BAT_WARN_RX_MS,
          "still at 7.0 V after a TX: the warning", warned);
#endif
    read_ms = READ_MS;
}

#ifdef BOARD_X6200
/* Real readings continue between the minute samples. */
static bool dc_minute(bat_dc_t *d, uint64_t ms, uint8_t cap) {
    if (d->count) {
        for (uint64_t t = d->last_ms + READ_MS; t < ms; t += READ_MS) {
            bat_dc_falling(d, t, cap, true);
        }
    }
    return bat_dc_falling(d, ms, cap, true);
}
#endif

int main(void) {
    long t;

#ifdef BOARD_X6200
    check(BAT_LOW == 70 && BAT_HIGH == 72, "the X6200: the power-off at 7.0 V, back off at 7.2 V", BAT_LOW);
#else
    check(BAT_LOW == 60 && BAT_HIGH == 62, "the X6100: the power-off at 6.0 V, back off at 6.2 V", BAT_LOW);
#endif

    /* Not before the readings count: a flat battery at power-on waits the settle, then three readings */
    start();
    check(feed(BAT_LOW - 5, 0, false, false, BAT_SETTLE_MS) == NONE, "flat at power-on: not before the settle", 0);
    t = feed(BAT_LOW - 5, 0, false, false, 5000);
    check(t == 2 * READ_MS && w.low, "flat at power-on: the third reading that counts", t);

    /* At BAT_LOW three readings in a row; one over, never; two then one over, not yet */
    settled(BAT_LOW + 5, 0);
    check(feed(BAT_LOW + 1, 0, false, false, 600000) == NONE, "one step over BAT_LOW for 10 min: never", 0);
    feed(BAT_LOW, 0, false, false, 2 * READ_MS);
    feed(BAT_LOW + 1, 0, false, false, READ_MS);
    check(!w.low, "two readings at BAT_LOW, then one over: not yet", w.low_reads);
    t = feed(BAT_LOW, 0, false, false, 5000);
    check(t == 2 * READ_MS && w.low, "at BAT_LOW: the third reading in a row", t);

    /* Back: one step over stays low (the voltage on a step goes back and forth), BAT_HIGH ends it */
    check(feed(BAT_LOW + 1, 0, false, false, 60000) == NONE && w.low, "one step over: still low", 0);
    t = feed(BAT_HIGH, 0, false, false, 5000);
    check(t == 0 && !w.low, "at BAT_HIGH: back at once", t);

    /* On battery the readings on TX count: a TX that sags it to BAT_LOW starts it, BAT_HIGH at rest after it calls it
     * off, one step under that does not */
    settled(BAT_HIGH, 0);
    on_tx = true;
    t     = feed(BAT_LOW, 0, false, false, 15000);
    on_tx = false;
    check(t == 2 * READ_MS && w.low, "a TX that sags the battery to BAT_LOW: the power-off", t);
    t = feed(BAT_HIGH, 0, false, false, 5000);
    check(t == 0 && !w.low, "then BAT_HIGH at rest: back at once", t);
    settled(BAT_HIGH - 1, 0);
    on_tx = true;
    feed(BAT_LOW, 0, false, false, 15000);
    on_tx = false;
    check(feed(BAT_HIGH - 1, 0, false, false, 60000) == NONE && w.low, "the same from one step under BAT_HIGH: still low",
          0);

    warnings(60);       /* the X6100's 12 packets, 5 ms each */
    warnings(READ_MS);  /* the X6200's, 35 ms each */

    /* No battery, or none measured: never */
    settled(0, 138);
    check(feed(0, 138, true, false, 60000) == NONE, "no battery on a supply: never", 0);
    check(feed(BAT_NONE - 1, 0, false, false, 60000) == NONE, "under 3.0 V: none fitted, never", 0);

    /* External power: the base's flag, its charging flag, or 9.0 V and more on the jack alone */
    settled(BAT_LOW + 5, 0);
    check(feed(BAT_LOW - 3, 138, true, true, 600000) == NONE, "a flat battery on 13.8 V: never", 0);
    check(feed(BAT_LOW - 3, 138, false, false, 600000) == NONE, "on 13.8 V without the flags: never", 0);
    settled(BAT_LOW + 5, 0);
    feed(BAT_LOW, 0, false, false, 5000);
    t = feed(BAT_LOW, 138, true, true, 5000);
    check(t == 0 && !w.low, "low, then a 13.8 V supply: back at once", t);
    settled(BAT_LOW + 5, 120);
    check(feed(BAT_LOW, 120, true, true, 600000) == NONE, "at BAT_LOW on 12.0 V: never", 0);

#ifdef BOARD_X6200
    /* Under 12.0 V on DC IN the X6200's battery ran the radio (#160): whatever the flags say (its charging flag comes
     * with any supply), the power-off as on battery; plugged in once it runs, it goes on; 12.0 V and more ends it */
    settled(BAT_LOW + 5, 0);
    t = feed(BAT_LOW, 117, true, true, 5000);
    check(t == 2 * READ_MS && w.low && w.ext, "the X6200 at 7.0 V on 11.7 V, the flags on: the power-off", t);
    settled(BAT_LOW + 5, 0);
    t = feed(BAT_LOW, 119, false, false, 5000);
    check(t == 2 * READ_MS && w.low, "the X6200 at 7.0 V on 11.9 V without the flags: the power-off", t);
    check(feed(BAT_LOW, 116, true, true, 60000) == NONE && w.low, "then a charger at 11.6 V: still low", 0);
    t = feed(BAT_LOW, 120, true, true, 10000);
    check(t >= BAT_HELD_MS && t < BAT_HELD_MS + READ_MS && !w.low, "then 12.0 V: back after 5 s", t);
    t = feed(BAT_LOW, 116, true, true, 5000);
    check(t == 4 * READ_MS && w.low, "11.6 V again: the power-off at the fifth reading", t);
    t = feed(BAT_LOW, 122, true, true, 5000);
    check(t == 0 && !w.low, "then 12.2 V: back at once", t);
    check(feed(BAT_LOW - 3, 138, true, false, 600000) == NONE, "a flat battery on 13.8 V, Charger Off: never", 0);

    /* DC IN close to 12.0 V comes on both sides of it, 0.1 V steps: one start of the power-off, and the radio off.
     * Taken from each reading, 11.9 V three times and 12.0 V once started and ended it 75 times in 2 min, each with
     * a 4 s message, and with every other reading at 12.0 V it never started */
    for (int pattern = 0; pattern < 2; pattern++) {
        int changes = 0;

        settled(BAT_LOW + 5, 119);
        for (int i = 0; i < 300; i++) {     /* 2 min */
            changes += feed(BAT_LOW, (pattern ? i % 2 : i % 4 == 3) ? 120 : 119, true, true, READ_MS) != NONE;
        }
        check(changes == 1 && w.low,
              pattern ? "DC IN 11.9/12.0 V in turn: one start, the radio off"
                      : "DC IN 11.9 V three times, 12.0 V once: one start, the radio off", changes);
    }

    /* A flat battery on a supply at 12.2 or 12.0 V that sags to 11.8 V on each TX, FT8's 15 s on and 15 s off, the
     * battery sagging with it: never, it is not started and called off at each TX */
    for (uint8_t v = 120; v <= 122; v += 2) {
        long changed = NONE;

        settled(BAT_LOW, v);
        for (int i = 0; i < 20 && changed == NONE; i++) {   /* 10 min */
            on_tx   = true;
            changed = feed(BAT_LOW - 2, 118, true, true, 15000);
            on_tx   = false;
            if (changed == NONE) changed = feed(BAT_LOW, v, true, true, 15000);
        }
        check(changed == NONE, v > 120 ? "on 12.2 V, 11.8 V on each TX: never" : "on 12.0 V, 11.8 V on each TX: never",
              changed);
    }

    /* The supply gone: at once, also on TX; one that falls under 12.0 V on receive, after three readings */
    settled(BAT_LOW, 138);
    on_tx = true;
    t     = feed(BAT_LOW, 0, false, false, 5000);
    check(t == 2 * READ_MS && w.low, "the supply pulled on TX: the power-off at the third reading", t);
    settled(BAT_LOW, 122);
    t = feed(BAT_LOW, 118, true, true, 5000);
    check(t == 4 * READ_MS && w.low, "12.2 V, then 11.8 V on receive: the power-off at the fifth reading", t);

    /* The base finds no battery: never, whatever vbat says (the stock charger without a pack); ends a running one */
    start();
    no_bat = true;
    check(feed(50, 118, true, true, 600000) == NONE, "no battery found, 5.0 V on vbat, on 11.8 V: never", 0);
    settled(BAT_LOW + 5, 118);
    feed(BAT_LOW, 118, true, true, 5000);
    no_bat = true;
    t      = feed(BAT_LOW, 118, true, true, 5000);
    check(t == 0 && !w.low, "low on 11.8 V, then no battery found: back at once", t);

    /* #160, 2 November: switched on again on the charger (11.6-11.8 V), the battery fell from 6.9 to 6.4 V in
     * 2 minutes and the base cut the power. Here 0.1 V every 24 s from the first reading, the cut at 6.4 V */
    start();
    long low_on = NONE;

    for (int step = 0; step < 5 && low_on == NONE; step++) {
        if ((t = feed(69 - step, step % 2 ? 116 : 118, true, true, 24000)) != NONE) low_on = step * 24000 + t;
    }
    check(low_on != NONE && low_on + OFF_MS < 120000 - 30000, "#160 on the charger at 11.6-11.8 V: off before the cut",
          low_on == NONE ? -1 : (120000 - low_on - OFF_MS) / 1000);
    check(warned != NONE && warned == t, "#160 on the charger: said as the power-off starts", warned);
    printf("#160 on the charger: \"Low battery!\" %.1f s after the first reading, the radio off %ld s before the cut\n",
           low_on / 1000.0, (120000 - low_on - OFF_MS) / 1000);
#else
    /* The X6100 on a supply whatever its voltage: 11.7 V on the jack and both flags clear (#17's charger) */
    settled(BAT_LOW + 5, 0);
    check(feed(BAT_LOW - 1, 117, false, false, 600000) == NONE, "the X6100 on 11.7 V, the flags clear: never", 0);
#endif

#ifdef BOARD_X6200
    /* #160, 1 and 2 November: on battery, receive, WiFi and BT on. The first 6.8 V reading 4-5 min before the base cut
     * the power, 6.7 V about 2.5 min, the last log rows 6.6 and 6.4 V; 6 November, the same load: 7.0 V 3 min before
     * 6.8 V. Here the shorter 4 min, the voltage first on the 7.1/7.0 V step for a minute, as it goes back and forth
     * on a step, then 7.0 V for 1.5 min and 6.9 V for 30 s */
    settled(73, 0);
    feed(71, 0, false, false, 300000);
    long first70 = now - T0, low_at = NONE;

    for (int i = 0; i < 150 && low_at == NONE; i++) {      /* 7.0, 7.1, 7.0, 7.0, 7.1 ... for 60 s */
        if (feed(i % 3 == 1 ? 71 : 70, 0, false, false, READ_MS) != NONE) low_at = now - T0 - READ_MS;
    }
    if (low_at == NONE && (t = feed(70, 0, false, false, 90000)) != NONE) low_at = now - T0 - 90000 + t;
    if (low_at == NONE && (t = feed(69, 0, false, false, 30000)) != NONE) low_at = now - T0 - 30000 + t;
    if (low_at == NONE && (t = feed(68, 0, false, false, 240000)) != NONE) low_at = now - T0 - 240000 + t;
    long cut = first70 + 180000 + 240000;

    check(low_at != NONE && low_at + OFF_MS < cut - 300000, "#160's discharge: off 5 min or more before the cut",
          low_at == NONE ? -1 : (cut - low_at - OFF_MS) / 1000);
    check(w.low && warned == t, "#160's discharge: said as the power-off starts", warned);
    printf("#160's discharge: \"Low battery!\" %.1f s after the first 7.0 V, the radio off %ld s before the cut\n",
           (low_at - first70) / 1000.0, (cut - low_at - OFF_MS) / 1000);
#else
    /* The X6100 runs to 6.0 V, as before */
    settled(70, 0);
    check(feed(61, 0, false, false, 600000) == NONE, "the X6100 at 6.1 V: running", 0);
#endif

    /* The voltage's % on a 0.1 V step (#160: 24 and 9 % in turn), with a base stuck at 0 % (#49) so that the voltage's
     * is shown: down at once, back up 0.1 V after BAT_CAP_UP_READS readings in a row over it, 0.2 V at once */
    settled(73, 0);
    check(bat_watch_cap(&w, 73, 0) == 24, "7.3 V: 24 %", w.cap_vbat);
    check(bat_watch_cap(&w, 72, 0) == 9, "7.2 V: 9 % at once", w.cap_vbat);
    int flips = 0;

    for (int i = 0; i < 1000; i++) {    /* 7.3, 7.2, 7.3, 7.3, 7.2 ... for some 7 min, the last 7.2 */
        flips += bat_watch_cap(&w, i % 3 == 1 || i == 999 ? 72 : 73, 0) != 9;
    }
    check(flips == 0, "on the 7.3/7.2 V step: 9 % throughout", flips);
    for (int i = 1; i < BAT_CAP_UP_READS; i++) {
        flips += bat_watch_cap(&w, 73, 0) != 9;
    }
    check(flips == 0, "7.3 V again: 9 % for a minute", flips);
    check(bat_watch_cap(&w, 73, 0) == 24, "then 24 %", w.cap_vbat);
    check(bat_watch_cap(&w, 71, 0) == 3 && bat_watch_cap(&w, 73, 0) == 24, "7.1 V, then 7.3 V: 24 % at once", 0);

    /* A TX: the % held (radio.c), then the battery a step under for a while as it comes back */
    check(bat_watch_cap(&w, 72, 0) == 9, "after a TX at 7.2 V: 9 %", 0);
    for (int i = 0; i < BAT_CAP_UP_READS; i++) {
        bat_watch_cap(&w, 73, 0);
    }
    check(bat_watch_cap(&w, 73, 0) == 24, "back at 7.3 V for a minute: 24 % again", w.cap_vbat);

    /* External power: from the first reading on battery again, as it is */
    check(bat_watch_cap(&w, 72, 0) == 9, "7.2 V: 9 %", 0);
    feed(73, 138, true, true, 5000);
    feed(73, 0, false, false, READ_MS);
    check(bat_watch_cap(&w, 73, 0) == 24, "a short charge to 7.3 V: 24 % at once", w.cap_vbat);

    /* A base that counts right (the bench X6100, 1.1.8) is shown as it is, on the step too */
    settled(73, 0);
#ifdef BOARD_X6200
    /* the X6200: from 7.2 V down no more than 10 %, its power-off is at 7.0 V (BOARD_BAT_END) */
    check(bat_watch_cap(&w, 73, 26) == 26 && bat_watch_cap(&w, 72, 20) == 10 && bat_watch_cap(&w, 73, 19) == 10,
          "a base that counts right: its own %, 10 % at the most from 7.2 V down", 0);
#else
    check(bat_watch_cap(&w, 73, 26) == 26 && bat_watch_cap(&w, 72, 20) == 20 && bat_watch_cap(&w, 73, 19) == 19,
          "a base that counts right: its own %", 0);
#endif

    /* A worn pack (CX8ANM's fork, 26ba3086, his X6100's battery log of 23 November): it sags under the radio's load,
     * and the base's 99 % at 7.6 V is shown, not the voltage's 65 %; near the end no more than 10 %, then 3 % */
    memset(&w, 0, sizeof(w));
    check(bat_watch_cap(&w, 76, 99) == 99, "a worn pack, 7.6 V, the base at 99 %: 99 %", 0);
#ifndef BOARD_X6200
    check(bat_watch_cap(&w, 72, 88) == 88, "7.2 V, the base at 88 %: 88 %, not 9", 0);
    check(bat_watch_cap(&w, 69, 70) == 70, "6.9 V, the base at 70 %: 70 %, not 1", 0);
    check(bat_watch_cap(&w, 65, 34) == 10, "6.5 V, the base at 34 %: 10 %", 0);
    check(bat_watch_cap(&w, 63, 20) == 3, "6.3 V, the base at 20 %: 3 %", 0);
#else
    check(bat_watch_cap(&w, 73, 88) == 88, "7.3 V, the base at 88 %: 88 %, not 24", 0);
    check(bat_watch_cap(&w, 72, 70) == 10, "the X6200 at 7.2 V, the base at 70 %: 10 %", 0);
    check(bat_watch_cap(&w, 71, 34) == 3, "the X6200 at 7.1 V, the base at 34 %: 3 %", 0);
#endif
    check(BAT_CAP_END_V == BAT_LOW + (BAT_LOW == 60 ? 5 : 2) && BAT_CAP_LAST_V > BAT_LOW && BAT_CAP_LAST_V < BAT_CAP_END_V,
          "the caps over the board's power-off", BAT_CAP_END_V);
    /* the caps by the voltage the % is of: on the 0.1 V step over the cap the lower one's, as #160's 24 and 9 % */
    memset(&w, 0, sizeof(w));
    flips = 0;
    bat_watch_cap(&w, BAT_CAP_END_V, 40);
    for (int i = 0; i < BAT_CAP_UP_READS * 2; i++) {
        flips += bat_watch_cap(&w, BAT_CAP_END_V + (i % 3 != 1), 40) != BAT_CAP_END_MAX;
    }
    check(flips == 0, "on the step over the first cap: 10 % throughout", flips);
    check(bat_watch_cap(&w, BAT_CAP_END_V + 2, 40) == 40, "0.2 V over it: the base's again at once", 0);
    check(bat_watch_cap(&w, BAT_CAP_END_V, 8) == 8 && bat_watch_cap(&w, BAT_CAP_LAST_V, 2) == 2,
          "a base under the caps: its own %", 0);
    /* #49 as before: the voltage's when it is the higher one, and the base's once that is the higher */
    memset(&w, 0, sizeof(w));
    check(bat_watch_cap(&w, 82, 2) == 98, "#49 still: 8.2 V, the base at 2 %: the voltage's 98 %", 0);
    check(bat_watch_cap(&w, 74, 2) == 42 && w.by_volts, "down to 7.4 V: the voltage's 42 %", 0);
    memset(&w, 0, sizeof(w));
    check(bat_watch_cap(&w, 78, 40) == 80 && bat_watch_cap(&w, 74, 90) == 90 && !w.by_volts,
          "the voltage's, then a base that is the higher one: the base's", 0);

    /* #223: a full pack charged with the radio off, the radio started on its supply (11.9 V) with the base at 2 %:
     * from 8.2 V up the voltage's. Charging there the pack reads 8.3 V, now and then 8.2: the % of the lower one, as on
     * battery, while the base counts to 4 % */
    int lo, hi, changes = 0, last = NONE;

    start();
    pct_for(83, 119, 2, BAT_SETTLE_MS + READ_MS, &lo, &hi);
    check(pct(83, 119, 2) == 100, "#223 on the supply, 8.3 V and the base at 2 %: 100 %", w.cap_ext);
    for (int i = 0; i < 1500; i++) {    /* 10 min */
        int p = pct(i % 4 == 1 ? 82 : 83, 119, 2 + i / 600);

        changes += last != NONE && p != last;
        last = p;
        lo = i ? (p < lo ? p : lo) : p;
    }
    check(lo >= 98 && changes == 1, "#223 on the 8.3/8.2 V step, the base 2-4 %: 98 % and up, one change", lo);
    check(pct(82, 0, 4) == 98, "#223 unplugged at 8.2 V: 98 % on battery", 0);

    /* Plugged in with the voltage's % shown: that one on the supply while the pack charges, the voltage's over it
     * not taken under 8.2 V; from 8.2 V up the voltage's */
    settled(79, 0);
    check(pct(79, 0, 2) == 84, "7.9 V on battery, the base at 2 %: 84 %", 0);
    pct_for(80, 138, 2, 600000, &lo, &hi);
    check(lo == 84 && hi == 84, "plugged in, charging at 8.0 V (88 % on battery): 84 %", hi);
    pct_for(81, 138, 3, 600000, &lo, &hi);
    check(lo == 84 && hi == 84, "then 8.1 V: 84 %", hi);
    pct_for(82, 138, 4, (BAT_CAP_UP_READS + 1) * READ_MS, &lo, &hi);
    check(lo == 84 && pct(82, 138, 4) == 98, "then 8.2 V: 84 %, 98 % after a minute (a step up, as on battery)",
          w.cap_ext);

    /* The base catches up on the supply: its own % once within 10 */
    settled(76, 0);
    check(pct(76, 0, 2) == 65, "7.6 V on battery, the base at 2 %: 65 %", 0);
    check(pct(78, 138, 54) == 65 && pct(78, 138, 55) == 55, "on the supply, the base at 54 %: 65 %, at 55 %: 55 %", 0);
    check(pct(80, 138, 60) == 60, "then the base's", 0);

    /* A supply that does not hold the battery up: under 8.2 V the voltage's, down at once and back up as on battery,
     * not over the last from 8.2 V up */
    start();
    pct_for(83, 117, 2, BAT_SETTLE_MS + READ_MS, &lo, &hi);
    check(pct(81, 117, 2) == 94 && pct(80, 117, 2) == 88, "on the supply 8.3 V, then 8.1 and 8.0 V: 94 and 88 %", 0);
    pct_for(81, 117, 2, (BAT_CAP_UP_READS - 1) * READ_MS, &lo, &hi);
    check(lo == 88 && hi == 88 && pct(81, 117, 2) == 94, "then 8.1 V again: 88 %, 94 % after a minute", hi);

    /* Plugged into one at 7.9 V with the voltage's 84 % shown, the base at 2 %: the pack at 7.5 V for a while (a TX on
     * after radio.c's 30 s hold), then 7.9 V: 84 % again at once; one reading at 7.8 V: 84 % again after a minute.
     * Charging up to 8.1 V meanwhile: not over 84 % */
    settled(79, 0);
    check(pct(79, 0, 2) == 84, "7.9 V on battery, the base at 2 %: 84 %", 0);
    pct_for(79, 117, 2, 60000, &lo, &hi);
    check(lo == 84 && hi == 84, "plugged into a supply that does not hold it up: 84 %", lo);
    pct_for(75, 117, 2, 2000, &lo, &hi);
    check(lo == 56 && hi == 56, "the pack at 7.5 V: 56 %", hi);
    check(pct(79, 117, 2) == 84, "then 7.9 V: 84 % at once", w.cap_ext);
    check(pct(78, 117, 2) == 80, "a reading at 7.8 V: 80 %", 0);
    pct_for(79, 117, 2, (BAT_CAP_UP_READS - 1) * READ_MS, &lo, &hi);
    check(lo == 80 && hi == 80 && pct(79, 117, 2) == 84, "then 7.9 V: 80 %, 84 % after a minute", hi);
    pct_for(81, 117, 2, 600000, &lo, &hi);
    check(lo == 84 && hi == 84, "then 8.1 V for 10 min: 84 %", hi);

    /* A base that counts right is shown as it is on the supply: the bench X6100's charge from empty (7.6 V at 21-46 %,
     * 65 % on battery), its end at 8.2 V (87-95 %) and 8.3 V (99 %); and after the base's own % on battery */
    start();
    pct_for(76, 135, 33, BAT_SETTLE_MS + READ_MS, &lo, &hi);
    check(pct(76, 135, 21) == 21 && pct(76, 135, 46) == 46, "the bench X6100 charging at 7.6 V: its own %", 0);
    check(pct(82, 135, 87) == 87 && pct(83, 135, 99) == 99, "at 8.2 V 87 %, at 8.3 V 99 %: its own", 0);
    settled(79, 0);
    check(pct(79, 0, 72) == 72 && pct(80, 135, 73) == 73, "plugged in with its own % shown: its own", 0);
    start();
    pct_for(0, 138, 0, BAT_SETTLE_MS + READ_MS, &lo, &hi);
    check(pct(0, 138, 0) == 0, "no battery on a supply: the base's", 0);

    /* A TX holds the preceding RX reading until exactly 30 s after the
     * last TX sample. A change of supply always takes a fresh reading. */
    settled(77, 120);
    check(pct(77, 120, 60) == 60, "RX before TX", 0);
    check(display(72, 120, 25, false, true) == 60, "hold through TX", 0);
    uint64_t release = now - READ_MS + 30000;
    while (now < release - READ_MS) pct(77, 120, 58);
    check(pct(77, 120, 58) == 60, "hold before expiry", 0);
    check(now == release && pct(77, 120, 58) == 58, "release after 30 seconds", 0);
    display(72, 120, 25, false, true);
    check(pct(77, 0, 55) == 55, "TX hold does not cross the supply change", 0);

    /* A healthy gauge on DC, then the same voltage for a minute on battery.
     * On the X6200 a power change alone must not select the X6100 curve. */
    settled(76, 117);
    check(pct(76, 117, 20) == 20, "on DC at 7.6 V, base at 20%", 0);
    pct_for(76, 0, 20, 60000, &lo, &hi);
#ifdef BOARD_X6200
    check(lo == 20 && hi == 20, "unplug at 7.6 V: keep 20%", hi);
    check(pct(77, 0, 19) == 19 && pct(76, 117, 19) == 19, "gauge changes and DC returns", 0);
    check(pct(76, 0, 19) == 19 && pct(72, 0, 18) == 10, "keep the low-voltage caps", 0);
    check(pct(71, 0, 17) == 3, "keep the last cap", 0);
    check(pct(76, 0, 0) == 65, "a gauge at zero still gets the fallback", 0);

    settled(76, 117);
    check(pct(76, 117, 2) == 2 && pct(76, 0, 2) == 65, "a stuck gauge on DC still gets the fallback", 0);
    settled(81, 117);
    check(pct(81, 117, 68) == 68 && pct(83, 117, 69) == 69, "charging voltage alone cannot fill the pack", 0);
    pct(0, 117, 0);
    check(pct(78, 0, 40) == 80, "removing the pack clears the previous source", 0);

    settled(76, 117);
    pct(76, 117, 20);
    check(pct(0, 0, 0) == NONE && pct(76, 0, 20) == 20, "one blank reading while unplugging", 0);
    now += BAT_SAMPLE_GAP_MS + 1;
    check(pct(76, 0, 20) == 65, "do not trust a prior pack after a long gap", 0);
    settled(76, 117);
    pct(76, 117, 20);
    no_bat = true;
    feed(76, 117, true, true, READ_MS);
    no_bat = false;
    check(pct(76, 0, 20) == 65, "an explicit removal clears the previous source", 0);

    settled(77, 120);
    pct(77, 120, 60);
    display(72, 120, 25, false, true);
    display(77, 120, 0, true, false);
    check(pct(76, 120, 20) == 20 && pct(76, 0, 20) == 20, "replacement during a TX hold", 0);
    check(pct(76, 0, 2) == 65, "gauge falls into the stuck range after unplug", 0);
    display(76, 0, 10, false, true);
    now += BAT_SAMPLE_GAP_MS + 1;
    check(pct(76, 0, 50) == 50, "gap clears held percentage and voltage fallback", 0);

    settled(83, 120);
    check(pct(83, 120, 2) == 100, "voltage fallback before pack loss", 0);
    display(0, 120, 0, false, false);
    check(pct(77, 120, 20) == 20, "replacement does not inherit the voltage source", 0);
    check(pct(77, 120, 255) == 20, "one bad gauge byte on DC", 0);
    check(pct(77, 120, 101) == 73, "repeated bad gauge bytes use the voltage", 0);
    check(pct(77, 120, 20) == 20 && pct(76, 0, 20) == 20, "real gauge resumes", 0);
    check(pct(72, 0, 255) <= BAT_CAP_END_MAX, "bad byte at low voltage", 0);
    check(pct(71, 0, 128) <= BAT_CAP_LAST_MAX, "bad byte at the last cap", 0);

    /* A minute's worth of identical packets gives one sample. A gap or a
     * source change starts a new window. A single gauge glitch cannot trip it. */
    bat_dc_t dc = {0};
    for (int i = 0; i <= BAT_DC_MINUTES; i++) {
        uint64_t ms = T0 + i * 60000;
        uint8_t level = 60 - i / 3;
        bool falling = dc_minute(&dc, ms, level);
        check(falling == (i == BAT_DC_MINUTES), "sustained loss on DC", i);
        check(bat_dc_falling(&dc, ms + READ_MS, level, true) == falling, "between samples", i);
    }
    check(bat_dc_held_cap(&dc, 60) == 57, "a long TX hold follows a sustained loss", 0);
    check(bat_dc_held_cap(&dc, 56) == 56, "never raise a held gauge", 0);
    check(dc_minute(&dc, T0 + 11 * 60000, 58), "one point back, still down overall", 0);
    check(bat_dc_held_cap(&dc, 60) == 58, "use the higher of two samples", 0);
    check(dc_minute(&dc, T0 + 12 * 60000, 60), "a flat window does not imply charging", 0);
    check(!dc_minute(&dc, T0 + 13 * 60000, 60), "recovery clears the decline", 0);
    check(bat_dc_held_cap(&dc, 63) == 63, "leave a normal TX hold alone", 0);
    check(!dc_minute(&dc, T0 + 14 * 60000, 25), "reject a sudden gauge jump", 0);
    check(dc.count == 1, "start afresh after a jump", dc.count);
    check(!bat_dc_falling(&dc, T0 + 16 * 60000, 24, true) && dc.count == 1, "gap breaks the window", dc.count);
    check(!bat_dc_falling(&dc, T0 + 16 * 60000 + READ_MS, 24, false) && !dc.count, "DC lost", dc.count);
    check(!bat_dc_falling(&dc, T0, 255, true) && !dc.count, "invalid percentage", dc.count);
    check(!bat_dc_falling(&dc, T0, 2, true) && !dc.count, "a stuck gauge cannot establish a decline", 0);
    for (int i = 0; i <= BAT_DC_MINUTES; i++) {
        dc_minute(&dc, T0 + i * 60000, i == 9 ? 58 : 60);
    }
    check(!dc.falling, "one dip and recovery do not indicate a sustained decline", 0);
    bat_dc_falling(&dc, T0, 55, true);
    check(dc.count == 1 && !dc.falling, "time going backwards resets the window", dc.count);
#else
    check(lo == 65 && hi == 65, "X6100 keeps its voltage correction", hi);
#endif

    /* The log's row a minute (bench X6100, 19 Nov: 7.7 V 73 %, then one row 7.7 V 0 %, then 73 % again) */
    bat_row_t r = {0, -1, false};
    check(bat_row_cap(&r, 77, 74, false) == 74 && bat_row_cap(&r, 77, 73, false) == 73, "rows: as they come", 0);
    check(bat_row_cap(&r, 77, 0, false) == 73, "rows: one at 0 % at the same voltage keeps the last", 0);
    check(bat_row_cap(&r, 77, 73, false) == 73 && bat_row_cap(&r, 77, 72, false) == 72, "rows: then on as before", 0);
    check(bat_row_cap(&r, 77, 10, false) == 72 && bat_row_cap(&r, 77, 10, false) == 10,
          "rows: the second such row in a row is taken", 0);
    r = (bat_row_t){0, -1, false};
    check(bat_row_cap(&r, 77, 73, false) == 73 && bat_row_cap(&r, 72, 9, false) == 9,
          "rows: a drop with the voltage (7.7 to 7.2 V) is taken", 0);
    r = (bat_row_t){0, -1, false};
    check(bat_row_cap(&r, 76, 65, false) == 65 && bat_row_cap(&r, 76, 21, true) == 21,
          "rows: on a supply, the base's own (charging at 7.6 V, 21 %) is taken", 0);
    r = (bat_row_t){0, -1, false};
    check(bat_row_cap(&r, 77, 0, false) == 0, "rows: the first row as it is", 0);

    printf("bat_watch (%s): %d checks, %d failed\n", BOARD_BAT_LOW == 60 ? "X6100" : "X6200", checks, fails);
    return fails != 0;
}
