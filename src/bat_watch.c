/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - the base's supply readings (bat_watch.h)
 */

#include "bat_watch.h"

#include <stdlib.h>

bool bat_watch_reading(bat_watch_t *w, uint8_t vbat, uint8_t vext, bool vext_flag, bool charging, bool bat_missing,
                       bool tx, uint64_t now_ms) {
    bool measured = vbat >= BAT_NONE || vext >= BAT_NONE;
    bool was_ext  = w->ext;

    /* External power: the flag alone is not enough, charging an empty battery it stayed clear with
     * 11.7 V on the jack and the radio switched itself off on the charger */
    w->ext = vext_flag || charging || vext >= BAT_EXT;
    if (measured && !w->settle_at) {
        w->settle_at = now_ms + BAT_SETTLE_MS;
    }
    w->counts = measured && w->settle_at && now_ms >= w->settle_at;
    /* The voltage's % from the next reading as it is, on battery (bat_watch_cap) and on external power
     * (bat_watch_cap_ext). Plugged in with the voltage's % shown, that one on the supply */
    if (w->ext != was_ext || !w->counts) {
        w->cap_ext   = w->ext && w->by_volts && w->cap_vbat ? bat_cap_of_volts(w->cap_vbat) : 0;
        w->cap_vbat  = 0;
        w->shown_cap = -1;
    }

#ifdef BOARD_X6200
    /* One all-zero reading as DC disappears does not identify a different pack.
     * An explicit removal, a missing battery on DC, or a longer gap does. */
    if (bat_missing || (vbat < BAT_NONE && vext >= BAT_NONE) || now_ms - w->last_pack_ms > BAT_SAMPLE_GAP_MS) {
        /* A new pack must not inherit the previous pack's TX hold or
         * voltage fallback, even if the supply never changed. */
        w->shown_cap = -1;
        w->hold_until = 0;
        w->by_volts = false;
        w->cap_vbat = w->cap_ext = w->up_reads = 0;
        w->follow_base = false;
        w->last_pack_ms = 0;
    }
    if (w->counts && !bat_missing && vbat >= BAT_NONE) w->last_pack_ms = now_ms;
#endif

    /* External power that holds the battery up: on the X6200 only DC IN at BOARD_BAT_EXT_MIN and more (board.h),
     * under it the battery ran the radio down to the base's cut with the flags saying external power. With
     * hysteresis: DC IN comes in 0.1 V steps, and taken from each reading a supply close to 12.0 V started the
     * power-off and called it off again over and over, or with every other reading at 12.0 V never started it.
     * Held after BAT_HELD_MS of readings in a row at BOARD_BAT_EXT_MIN and more, at once from 0.2 V over; no longer
     * after BAT_LOW_READS receive readings in a row under it, at once with no supply at all. The readings on TX
     * don't take it down: the supply sags under the TX current (the DCIN TOO LOW blink) */
#ifdef BOARD_BAT_EXT_MIN
    if (vext >= BOARD_BAT_EXT_MIN) {
        w->under_reads = 0;
        if (!w->over_since) w->over_since = now_ms;
        if (vext >= BOARD_BAT_EXT_MIN + BAT_HYSTERESIS || now_ms - w->over_since >= BAT_HELD_MS) w->held = true;
    } else {
        w->over_since = 0;
        if (!tx && w->under_reads < BAT_LOW_READS) w->under_reads++;
        if (w->under_reads >= BAT_LOW_READS || vext < BAT_NONE) w->held = false;
    }
    bool held = w->held;
#else
    (void)tx;
    bool held = w->ext;
#endif

    /* Only on a change, with hysteresis: around BAT_LOW the 30 s power-off timer was started and
     * stopped over and over. Low only after 3 readings in a row: one of the base's first packets
     * (0 V on both) alone started "Low battery!" with a full battery on the charger. And only on a
     * battery that is there and measured: under 3 V there is none, or no reading yet. Nor when the base finds none
     * (the X6200's says so): a supply under BOARD_BAT_EXT_MIN does not stop it there, and what vbat says with no
     * pack has not been seen (clock.c takes the two apart); a radio on its stock charger without one stays on */
    bool battery_low = w->counts && !held && !bat_missing && vbat >= BAT_NONE && vbat <= BAT_LOW;

    w->low_reads = battery_low ? (w->low_reads < BAT_LOW_READS ? w->low_reads + 1 : BAT_LOW_READS) : 0;

    bool enter = w->low_reads >= BAT_LOW_READS;
    bool leave = held || bat_missing || vbat >= BAT_HIGH;

    if ((!w->low && enter) || (w->low && leave)) {
        w->low = !w->low;
        return true;
    }
    return false;
}

bool bat_supply_reading(bat_supply_t *s, const bat_watch_t *w, uint64_t now_ms) {
    if (w->counts && w->ext == s->seen_bat) {
        s->seen_bat = !w->ext;
        s->seen_ms  = now_ms;
    }
    if (s->seen_bat == s->bat || now_ms - s->seen_ms < BAT_SUPPLY_MS) return false;
    s->bat = s->seen_bat;
    return true;
}

bool bat_warn_reading(bat_warn_t *n, const bat_watch_t *w, bool tx, uint64_t now_ms) {
    if (tx) n->tx_ms = now_ms;
    if (!w->low) {
        n->low_ms = 0;
        n->due    = false;
        return false;
    }
    if (!n->low_ms) n->low_ms = now_ms;
    if (now_ms - n->tx_ms >= BAT_WARN_RX_MS || now_ms - n->low_ms >= BAT_WARN_TX_MS) n->due = true;
    return n->due;
}

uint8_t bat_cap_of_volts(uint8_t vbat) {
    /* 0.1 V from 6.8 V up: the median % the base reported at each, on battery and receive */
    static const uint8_t cap[] = {0, 1, 1, 3, 9, 24, 42, 56, 65, 73, 80, 84, 88, 94, 98, 100};

    if (vbat <= 68) return 0;
    if (vbat >= 68 + sizeof(cap) - 1) return 100;
    return cap[vbat - 68];
}

/* The voltage the voltage's % is of: down at once, up a step after BAT_CAP_UP_READS readings over it (bat_watch.h) */
static uint8_t cap_volts(bat_watch_t *w, uint8_t vbat) {
    w->up_reads = vbat > w->cap_vbat && w->up_reads < BAT_CAP_UP_READS ? w->up_reads + 1 : 0;
    if (!w->cap_vbat || vbat < w->cap_vbat || vbat > w->cap_vbat + 1 || w->up_reads >= BAT_CAP_UP_READS) {
        w->cap_vbat = vbat;
        w->up_reads = 0;
    }
    return w->cap_vbat;
}

uint8_t bat_watch_cap(bat_watch_t *w, uint8_t vbat, uint8_t batcap) {
    /* Back up a step only once the battery stays there: after a TX, which radio.c holds the % over for 30 s, it
     * can still be coming back */
    uint8_t v = bat_cap_of_volts(cap_volts(w, vbat));
    int     apart = abs((int)batcap - v);

    /* #49's base (1.1.9) said 0-3 % from 8.2 V down. Back to it at the voltage's 9 % (7.2 V), the radio said
     * 0 % and "connect power" every minute for the 35 to 42 minutes the pack still had. Switched on at 7.3 or
     * 7.2 V, the two were never 25 apart and it said that from the first reading: a base at 0 % there has lost
     * count */
    /* Only when the voltage's is the higher one (CX8ANM's fork, 26ba3086). A worn pack sags under the radio's own
     * load: his was at once 0.7 V under the 8.3 V it rests at, at 7.2 V after 17 of the 66 minutes it lasted, and
     * the voltage's said 0 % 39 minutes before the end with the base's at 70 %. There the base's, under
     * BAT_CAP_END_V's caps near the end */
    bool lift = v > batcap && apart > BAT_CAP_APART;
#ifdef BOARD_X6200
    /* Removing DC can leave a charging voltage on the first reading. At 7.6 V the
     * X6100 curve would replace 20% with 65% and the TX hold could keep it there.
     * Keep following a working gauge. A stuck gauge still gets the #49 fallback. */
    if (batcap < BAT_DC_BASE_MIN || batcap > 100) w->follow_base = false;
    if (w->follow_base) lift = false;
#endif
    if (lift || (batcap == 0 && v >= BAT_CAP_AT_ZERO)) w->by_volts = true;
    else if (apart <= BAT_CAP_MET && v >= BAT_CAP_STEEP) w->by_volts = false;
    else if (v < batcap) w->by_volts = false;
    if (w->by_volts) return v;

    /* The caps by the voltage the voltage's % is of (down at once, back up after a minute), not by each reading:
     * on a 0.1 V step the % would go between the base's and the cap as it went 24 and 9 % in turn (#160) */
    uint8_t cap = batcap;

    if (w->cap_vbat <= BAT_CAP_END_V && cap > BAT_CAP_END_MAX) cap = BAT_CAP_END_MAX;
    if (w->cap_vbat <= BAT_CAP_LAST_V && cap > BAT_CAP_LAST_MAX) cap = BAT_CAP_LAST_MAX;
    return cap;
}

int bat_row_cap(bat_row_t *r, uint8_t vbat, int cap, bool supply) {
    bool odd = !supply && r->vbat && r->cap >= 0 && abs((int)vbat - r->vbat) <= 1 && abs(cap - r->cap) > BAT_CAP_APART;

    if (odd && !r->held) {
        r->held = true;
        return r->cap;
    }
    r->held = false;
    r->vbat = vbat;
    r->cap  = (int16_t)cap;
    return cap;
}

uint8_t bat_watch_cap_ext(bat_watch_t *w, uint8_t vbat, uint8_t batcap) {
    if (vbat < BAT_NONE) return batcap;     /* no battery: clock.c shows the supply alone */

    /* On the 8.2/8.3 V step the % of the lower one, as on battery. Under it cap_ext, or the voltage's where that is
     * lower, back up after a dip as on battery: a % that only went down kept a dip of one reading for good */
    bool    top = cap_volts(w, vbat) >= BAT_CAP_TOP;
    uint8_t v   = bat_cap_of_volts(w->cap_vbat);

    bool lift = top && v > batcap + BAT_CAP_APART;
#ifdef BOARD_X6200
    /* A high terminal voltage during charging alone does not establish a full
     * pack. Once following a working gauge, do not switch on a 0.1 V step. */
    if (w->follow_base && batcap >= BAT_DC_BASE_MIN) lift = false;
#endif
    if (top) w->cap_ext = v;
    if (lift) w->by_volts = true;
    v = v < w->cap_ext ? v : w->cap_ext;
    if (w->by_volts && batcap + BAT_CAP_MET >= v) w->by_volts = false;
#ifdef BOARD_X6200
    /* A stuck gauge at 0-3% (#49) or a pack already using voltage (#223) still
     * needs the fallback on battery. */
    w->follow_base = w->last_pack_ms && !w->by_volts && batcap >= BAT_DC_BASE_MIN && batcap <= 100;
#endif
    return w->by_volts ? v : batcap;
}

int bat_watch_display(bat_watch_t *w, uint8_t vbat, uint8_t batcap, bool tx, uint64_t now_ms) {
    if (tx) w->hold_until = now_ms + 30000;
    if (!w->counts) return -1;
#ifdef BOARD_X6200
    if (!w->last_pack_ms) {
        w->hold_until = 0;
        return 0;    /* the clock shows the supply alone */
    }
    if (batcap > 100) {
        /* Do not narrow a bad gauge byte to int8_t. Ride over one bad
         * reading with the last percentage, then use the measured voltage.
         * Never carry a high percentage past the low-voltage caps. */
        int previous = w->shown_cap;

        w->shown_cap = -1;
        if (previous >= 0 && vbat > BAT_CAP_END_V) return previous;
        w->follow_base = false;
        return bat_cap_of_volts(vbat);
    }
#endif
    if (now_ms >= w->hold_until || w->shown_cap < 0) {
        w->shown_cap = w->ext ? bat_watch_cap_ext(w, vbat, batcap) : bat_watch_cap(w, vbat, batcap);
    }
    return w->shown_cap;
}

#ifdef BOARD_X6200
/* Look for a loss of three points over ten minutes, at least two steps.
 * Ignore single large jumps, including a gauge reset. Clear the indication
 * after a net rise. Use monotonic time so clock sync is harmless. */
bool bat_dc_falling(bat_dc_t *d, uint64_t now_ms, uint8_t cap, bool valid) {
    if (!valid || cap < BAT_DC_BASE_MIN || cap > 100) {
        *d = (bat_dc_t){0};
        return false;
    }
    if (d->count && now_ms - d->last_ms > BAT_SAMPLE_GAP_MS) *d = (bat_dc_t){0};
    d->last_ms = now_ms;
    if (d->count && now_ms - d->sampled_ms < 60000) return d->falling;
    if (d->count && abs((int)cap - d->cap[d->count - 1]) >= BAT_DC_DROP) {
        *d = (bat_dc_t){.last_ms = now_ms};
    }
    d->sampled_ms = now_ms;
    if (d->count == BAT_DC_MINUTES) {
        int loss = d->cap[0] - cap;
        if (loss >= BAT_DC_DROP) d->falling = true;
        if (loss < 0) d->falling = false;
        for (int i = 1; i < BAT_DC_MINUTES; i++) d->cap[i - 1] = d->cap[i];
        d->count--;
    }
    d->cap[d->count++] = cap;
    return d->falling;
}

/* The higher of the last two minute samples rejects a single low TX reading. */
uint8_t bat_dc_held_cap(const bat_dc_t *d, uint8_t held) {
    if (!d->falling || d->count < 2) return held;
    uint8_t a = d->cap[d->count - 2], b = d->cap[d->count - 1];
    uint8_t recent = a > b ? a : b;
    return recent < held ? recent : held;
}
#endif
