/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - the base's supply readings as radio.c takes them, about every 0.4 s: whether they
 *  are the battery's yet, external power, and the low battery that starts the 30 s power-off
 *  (screen_main.c).
 *
 *  Seen on one X6100 on battery (#17), by its owner: after power-on its base sent about 3 s of
 *  nothing measured (0 V on both), then a % that climbed to the battery's over about 7 s more.
 *  Other bases, the X6200's among them, have not been watched doing it, and none of it was logged.
 *  Such readings are not the battery's. The top bar, the battery log with the time left, its
 *  10 % warning and the low battery take readings from BAT_SETTLE_MS after the first one with a
 *  voltage, which covers that sequence and costs a base that reports at once only the wait.
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "board.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Voltages in 0.1 V; LOW + HYSTERESIS = HIGH (upstream 21c2b93) */
#define BAT_LOW         BOARD_BAT_LOW   /* the power-off: 6.0 V, the X6200 7.0 V (board.h) */
#define BAT_HYSTERESIS  2
#define BAT_HIGH        (BAT_LOW + BAT_HYSTERESIS)
#define BAT_LOW_READS   3       /* in a row, about 1.2 s */
#define BAT_NONE        30      /* under 3.0 V: no battery, none fitted or nothing measured yet (clock.c) */
#define BAT_EXT         90      /* on the jack: external power whatever the flags say */
#define BAT_SETTLE_MS   15000   /* after the first reading with a voltage: twice the climb #17 saw */
#define BAT_HELD_MS     5000    /* the X6200: DC IN at BOARD_BAT_EXT_MIN so long holds the battery up (bat_watch.c) */

typedef struct {
    uint64_t settle_at;     /* the readings count from then on; 0 before the first with a voltage */
    uint8_t  low_reads;     /* readings in a row of a battery at BAT_LOW or under */
    bool     low;           /* low battery: the power-off runs */
    bool     counts;        /* the last reading is the battery's and the supply's */
    bool     ext;           /* the last reading: on external power */
    bool     by_volts;      /* the % shown is the voltage's, not the base's (bat_watch_cap, bat_watch_cap_ext) */
    uint8_t  cap_vbat;      /* the voltage the voltage's % is of (bat_watch_cap, bat_watch_cap_ext); 0 none yet */
    uint8_t  cap_ext;       /* on external power: the most the % shown goes to while by_volts (bat_watch_cap_ext) */
    uint8_t  up_reads;      /* readings in a row over cap_vbat */
    bool     held;          /* the X6200: on a supply that holds the battery up (bat_watch.c) */
    uint64_t over_since;    /* the X6200: the first of the readings in a row at BOARD_BAT_EXT_MIN and more; 0 none */
    uint8_t  under_reads;   /* the X6200: receive readings in a row under BOARD_BAT_EXT_MIN */
    uint64_t hold_until;    /* hold the last RX percentage through TX and 30 s afterwards */
    int8_t   shown_cap;     /* -1 until this pack and supply have a reading */
#ifdef BOARD_X6200
    uint64_t last_pack_ms;  /* last settled battery reading, to bound a gap on unplug */
    bool     follow_base;   /* continue using the base's percentage after unplugging */
#endif
} bat_watch_t;

/* One reading; bat_missing: the base found no battery (the X6200's says so), tx: the base transmits. True when low
 * changed */
bool bat_watch_reading(bat_watch_t *w, uint8_t vbat, uint8_t vext, bool vext_flag, bool charging, bool bat_missing,
                       bool tx, uint64_t now_ms);

/* The supply the X6200's TX power cap and its S-meter's attenuator figure follow (radio.c): external power or the
 * battery alone, once the readings that count have said so for BAT_SUPPLY_MS in a row, as Xiegu's app waits for the
 * cap. External power until they count. So a supply that flickers in or out for less than that changes neither: the
 * meter's figure for ATT went from 16 dB to 27-35 dB the moment the supply went out (#125). All zero: external power */
#define BAT_SUPPLY_MS   5000

typedef struct {
    bool     seen_bat;  /* the readings that count say: the battery alone */
    uint64_t seen_ms;   /* since then */
    bool     bat;       /* the supply followed: the battery alone */
} bat_supply_t;

/* After each bat_watch_reading, from its ext and counts. True when bat changed */
bool bat_supply_reading(bat_supply_t *s, const bat_watch_t *w, uint64_t now_ms);

/* The low battery's warning on the screen, apart from the power-off (low), which it neither starts nor stops. A TX that
 * sags the battery to BAT_LOW starts the power-off, and a short one is over, the battery back up, before the 30 s are:
 * on an X6200 at 82 % each FT8 transmission said "Low battery! Turning off in 30s." (#500). The warning is due with the
 * power-off running on receive: at once, but after a TX the battery has BAT_WARN_RX_MS to come back to BAT_HIGH, which
 * calls the power-off off. And BAT_WARN_TX_MS after the power-off started in any case, 15 s before the radio is off: it
 * does not wait for the end of a TX that goes on. An FT8 transmission, 12.64 s, is over by then. In ms, not readings:
 * those come every 12 packets, some 60 ms on the X6100 and 0.4 s on the X6200. All zero: not due */
#define BAT_WARN_RX_MS  5000
#define BAT_WARN_TX_MS  15000

typedef struct {
    uint64_t low_ms;    /* the power-off runs since; 0 it does not */
    uint64_t tx_ms;     /* the last reading on TX; 0 none yet */
    bool     due;       /* until the power-off is called off */
} bat_warn_t;

/* After each bat_watch_reading, with its tx. True while the warning is due */
bool bat_warn_reading(bat_warn_t *n, const bat_watch_t *w, bool tx, uint64_t now_ms);

/* The % of a pack at vbat (0.1 V) on battery and receive: what an X6100 base (1.1.8) reports there,
 * from its discharge 8.3 to 6.4 V on the bench */
uint8_t bat_cap_of_volts(uint8_t vbat);

/* The % to show on battery, on receive: the base's, and the voltage's while that is more than
 * BAT_CAP_APART over it, until they meet within BAT_CAP_MET with the voltage's at BAT_CAP_STEEP or more.
 * The base counts the charge it sees: a pack charged with the radio off stayed near empty at 8.2 V,
 * in Xiegu's firmware too (#49). From 7.3 V down the voltage's falls through 24, 9 and 3 to 0, where
 * it meets a base stuck at 0 as well as one that counts right: there it does not go back to the base's.
 * Nor is a stuck base 25 apart there: the voltage's is also taken when the base says 0 % with the
 * voltage's at BAT_CAP_AT_ZERO or more (7.2 V and up), where one that counts right still had some */
#define BAT_CAP_APART   25
#define BAT_CAP_MET     10
#define BAT_CAP_STEEP   25
#define BAT_CAP_AT_ZERO 9

/* The voltage's only when it is the higher one, the base that has lost count downwards (#49). A base higher than the
 * voltage's is shown: that is a worn pack's sag under load (CX8ANM's fork, 26ba3086, bat_watch.c), where the
 * voltage's said 0 % for the last 39 minutes. But no more than BAT_CAP_END_MAX % from BAT_CAP_END_V down and
 * BAT_CAP_LAST_MAX % from BAT_CAP_LAST_V down, the voltages by the board as the power-off's (board.h): his X6100's
 * worn pack went from 6.5 V to its end at 6.1 V in 18 minutes with the base still at 34 % */
#define BAT_CAP_END_V    BOARD_BAT_END
#define BAT_CAP_END_MAX  10
#define BAT_CAP_LAST_V   BOARD_BAT_LAST
#define BAT_CAP_LAST_MAX 3

/* The voltage's % follows a voltage down at once, back up 0.1 V only after BAT_CAP_UP_READS readings in a row over
 * it (about 1 min), 0.2 V or more at once: on a 0.1 V step the readings go back and forth, and the % with them,
 * 24 and 9 % in turn at 7.3 and 7.2 V (#160). From the first reading again when external power comes or goes */
#define BAT_CAP_UP_READS 150
uint8_t bat_watch_cap(bat_watch_t *w, uint8_t vbat, uint8_t batcap);

/* The % to show on external power. There the voltage says little: charging, the pack reads higher than on battery, on
 * the bench X6100 7.6 V with the base at 21-46 % (65 % on battery). So the base's, with two exceptions for a base
 * that has lost count. From BAT_CAP_TOP up the pack is full or close (the bench X6100's sat at 8.3 V on its supply,
 * the base at 99 %, also on TX at 10 W): the voltage's when the base's is more than BAT_CAP_APART under it, as #223's
 * full pack, charged with the radio off, had the base at 2 % on the supply. And plugged in with the voltage's % shown,
 * that % stays: a charge only adds to it. Under BAT_CAP_TOP no more than that one, or than the last from BAT_CAP_TOP
 * up, and the voltage's where it is lower (a supply that does not hold the battery up), down at once and back up as on
 * battery (BAT_CAP_UP_READS); back to the base's once it is within BAT_CAP_MET */
#define BAT_CAP_TOP     82
uint8_t bat_watch_cap_ext(bat_watch_t *w, uint8_t vbat, uint8_t batcap);

/* After bat_watch_reading, before the clock and log. Returns -1 while settling.
 * tx here is the GUI's TX state, independent of the base's supply readings. */
int bat_watch_display(bat_watch_t *w, uint8_t vbat, uint8_t batcap, bool tx, uint64_t now_ms);

#ifdef BOARD_X6200
/* The X6200 base can keep its charging flag set while the battery runs down.
 * Use the base's raw percentage, independent of the display hold during TX. */
#define BAT_DC_BASE_MIN 4      /* a stuck gauge can report 0-3% (#49) */
#define BAT_SAMPLE_GAP_MS 1500 /* allow a missed reading, then discard continuity */
#define BAT_DC_MINUTES  10
#define BAT_DC_DROP     3      /* percentage points across the window */
typedef struct {
    uint64_t last_ms, sampled_ms;
    uint8_t  cap[BAT_DC_MINUTES];
    uint8_t  count;
    bool     falling;
} bat_dc_t;

/* Feed every supply reading. A break in DC or a missing pack starts a new window. */
bool bat_dc_falling(bat_dc_t *d, uint64_t now_ms, uint8_t cap, bool valid);

/* Lower a gauge held through repeated transmissions only on a sustained decline. */
uint8_t bat_dc_held_cap(const bat_dc_t *d, uint8_t held);
#endif

/* The battery log's row a minute (radio.c): the % it keeps, from which the time left is learned and "Battery N%:
 * connect power" said. A % more than BAT_CAP_APART off the last row's with the voltage within 0.1 V of it, no supply
 * measured and not charging, is one reading gone wrong: on the bench X6100 one row read 7.7 V and 0 % between rows
 * of 7.7 V 73 %, the radio said "Battery 0%: connect power" and the time left went from 2h43 to 0h00, then 0h31. The
 * last row's % for it; the second such row in a row is taken as it is. last_* zero: no row yet */
typedef struct {
    uint8_t vbat;   /* the last row's, 0.1 V */
    int16_t cap;    /* its %, -1 none */
    bool    held;   /* the last row was held */
} bat_row_t;
int bat_row_cap(bat_row_t *r, uint8_t vbat, int cap, bool supply);

#ifdef __cplusplus
}
#endif
