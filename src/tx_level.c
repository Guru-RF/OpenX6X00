/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI - the drive level of a digital-mode transmission (randal007, x6100-js8 beta 4.7)
 */

#include "tx_level.h"

#include <math.h>
#include <stdlib.h>

void tx_level_start(tx_level_t *l, float target_w) {
    *l          = (tx_level_t){0};
    l->target_w = target_w;
    l->room_db  = TX_LEVEL_UP_MAX_DB;
    l->even_p   = -1.0f;
}

void tx_level_audio(tx_level_t *l, const int16_t *buf, size_t n) {
    for (size_t i = 0; i < n; i++) {
        int v = abs(buf[i]);

        if (v > l->audio_peak) l->audio_peak = v;
        l->audio_sq += (int64_t)v * v;
    }
    l->audio_n += (int)n;
}

/* The block's level: as a sine's, whose mean square is half its peak's, and the peak of the block before. So is all
 * that only changes its frequency: FT8, FT4, FT2, JS8, JTTY, RTTY, SSTV, WeFax, a tune. PSK and Olivia fade from one
 * symbol to the next, and the peaks of OFDM are far over its mean: their power says less than their level needs */
static void tx_level_even(tx_level_t *l) {
    bool even = l->audio_n > 0 && l->audio_peak > 0
             && (float)l->audio_sq / l->audio_n >= 0.45f * l->audio_peak * l->audio_peak
             && abs(l->audio_peak - l->audio_was) <= l->audio_was / 20;

    l->level_n    = even ? l->level_n + 1 : 0;
    l->audio_was  = l->audio_peak;
    l->audio_peak = l->audio_n = 0;
    l->audio_sq   = 0;
}

static bool tx_level_constant(const tx_level_t *l) {
    return l->power_hold && l->level_n >= TX_LEVEL_CONST_BLOCKS;
}

float tx_level_open(const tx_level_t *l) {
    return l->held ? 0.0f : l->up_db - l->trial_db;
}

void tx_level_resume(tx_level_t *l, float open_db, float level_w) {
    l->trial_db = -open_db;
    l->trial_p  = level_w;
}

static float tx_level_decide(tx_level_t *l);

bool tx_level_counts(const tx_level_t *l) {
    return l->blocks > TX_LEVEL_SETTLE_BLOCKS && l->sound > TX_LEVEL_QUIET_BLOCKS;
}

float tx_level_block(tx_level_t *l, bool sound, bool have, float pwr_w, float alc) {
    l->blocks++;
    /* Silence in a key (XARA waits out the other station's CW ID keyed, 2.7-3.6 s of zeros): the base puts out
     * nothing, and its 0 W and ALC 0 took the drive up 0.5 dB a window, kept for every app; on the X6100 towards where
     * the ALC reads 3, on the X6200 to the codec's top. No readings in it, nor in the sound's first blocks after it,
     * and the window it cut into starts again */
    l->sound = sound ? l->sound + 1 : 0;
    if (!sound) l->silent++;

    /* A window is of one kind of signal too: FT8 fades out in its last block, and the window it cut into was judged
     * as a varying signal's, on the one reading it had */
    bool constant = tx_level_constant(l);

    tx_level_even(l);
    if (!sound || tx_level_constant(l) != constant) {
        l->n = l->wb = l->alc_n = 0;
        l->sum_pwr = l->sum_alc = 0.0f;
        l->even_p = -1.0f;
        l->alc_was = 0.0f;
    }
    if (!tx_level_counts(l)) return 0.0f;
    if (l->wait > 0) {      /* a measured step on its way to the base: what is read now is the power before it */
        l->wait--;
        return 0.0f;
    }
    /* A decision every half second of blocks, on the readings that came in it: the radio sends
     * about 2.5 a second, so counting readings made a window of 5 s and the drive crept down
     * by 1-2 dB a transmission */
    l->wb++;
    if (have) {
        if (alc < 0.0f) alc = 0.0f;
        if (alc > 10.0f) alc = 10.0f;
        l->n++;
        l->sum_pwr += pwr_w;
        l->sum_alc += alc;
        l->alc_n   += alc >= TX_LEVEL_ALC_SHOWS;
    }
    /* A constant level's steps are large: never on one reading, so its window goes on until it has two */
    if (l->wb < TX_LEVEL_WINDOW_BLOCKS || l->n < (tx_level_constant(l) ? 2 : 1)) return 0.0f;
    return tx_level_decide(l);
}

/* alc_follows: the power is at the setting. That base's limiter leaves it alone from 0.97 to 1.03 times the setting, so
 * after a step down it stays up to 3 % under, and the reading is cut off to 0.1 W on top of that (7 W: 6.7). 0 W read
 * is never the setting, at 0.1 W neither */
static bool tx_level_there(const tx_level_t *l, float p) {
    return l->alc_follows && p > fmaxf(0.97f * l->target_w - TX_LEVEL_PWR_STEP_W, 0.0f);
}

/* power_hold: the ALC to go by, 0 none. alc_follows: one that showed in two windows in a row, the lower of them, and in
 * most readings of each: a stray one now and then, or a few together, are not the drive's (#123). Only with the power
 * at the setting: a high SWR or an amplifier's ALC line shows in it too, with less power, and less drive is no help */
static float tx_level_alc(tx_level_t *l, float p, float a) {
    float was = l->alc_was;

    l->alc_was = a >= TX_LEVEL_ALC_SHOWS && 2 * l->alc_n > l->n && tx_level_there(l, p) ? a : 0.0f;
    return fminf(was, l->alc_was);
}

/* power_hold: the last step up raised the power by under a quarter of what it should have. Judged only near the
 * setting (from 60 % of it) and where the step should move the reading by a whole 0.1 W step at least: lower down
 * the readings' steps looked like no rise and stopped the drive far short. The steps counted add up in flat_db */
static bool tx_level_flat(tx_level_t *l, float p) {
    float expected = l->prev_p * (powf(10.0f, l->last_up / 10.0f) - 1.0f);
    bool  flat     = l->last_up > 0.0f && l->prev_p >= 0.6f * l->target_w && expected >= TX_LEVEL_PWR_STEP_W
                  && p - l->prev_p < 0.25f * expected;

    l->flat_db = flat ? l->flat_db + l->last_up : 0.0f;
    return flat;
}

/* power_hold: the steps up on trial, those since the last ones that brought power, judged together from the power
 * before them. Judged a step at a time (tx_level_flat), the readings' noise and 0.1 W steps fooled it now and then: a
 * window read a little high, a step that brought nothing passed for one that did, the count of flat steps started
 * again, and the steps before it were kept. With nothing on the X6200 to take the level down again, it climbed a
 * little each transmission where the power reads around or short of the setting, up to the top (a model X6200,
 * tools/txlevel: 7 W asked where the band gives 6 W, 2.5 readings a second, 8.9 dB in 30 transmissions). From half a
 * dB on trial they pass once they brought half of what they should, and the next go on trial from there */
static void tx_level_trial(tx_level_t *l, float p, float *trial, float *should) {
    if (l->up_db <= l->trial_db) l->trial_p = p;    /* none on trial: from the power now */
    *trial  = l->up_db - l->trial_db;
    *should = l->trial_p * (powf(10.0f, *trial / 10.0f) - 1.0f);
    if (*trial >= TX_LEVEL_TRIAL_DB && *should >= TX_LEVEL_PWR_STEP_W && p - l->trial_p >= 0.5f * *should) {
        l->trial_p  = p;
        l->trial_db = l->up_db;
        *trial = *should = 0.0f;
    }
}

/* The steps on trial brought next to nothing: under this share of what they should, and under two of the reading's
 * 0.1 W steps (a soft knee still gives that much, and its steps stay). Judged as tx_level_flat, near the setting */
static bool tx_level_idle(const tx_level_t *l, float p, float trial, float should, float share) {
    return trial > 0.0f && l->trial_p >= 0.6f * l->target_w && should >= TX_LEVEL_PWR_STEP_W
        && p - l->trial_p < fminf(share * should, 2.0f * TX_LEVEL_PWR_STEP_W);
}

/* power_hold, a constant level, p a window's power: the step to make now. Nothing on one window: two in a row have to
 * read the same, four readings at least, so neither a stray reading nor a power that still comes up by itself (#126)
 * moves the drive. Then the last step is judged, and the next one is what is missing to the setting. The reading is cut
 * off to 0.1 W, so the power is up to that much more: the step is for the most it can be, and does not go over */
static float tx_level_measured(tx_level_t *l, float p) {
    float was = l->even_p;

    l->even_p   = p;
    l->measured = true;
    if (was < 0.0f || fabsf(p - was) > fmaxf(0.5f * TX_LEVEL_PWR_STEP_W, 0.03f * p)) return 0.0f;
    p = 0.5f * (p + was);

    float trial = l->up_db - l->trial_db, before = l->trial_p;

    if (trial > 0.0f && (p >= TX_LEVEL_PWR_STEP_W || before >= TX_LEVEL_PWR_STEP_W)) {
        /* The step on trial, against the power before it. It brought its power: kept. The power stopped rising on the
         * way (a weak supply, a poor antenna: the base holds it lower): the part that was read stays, the rest goes
         * back. It brought next to nothing: all of it goes back (#126). After either no more steps. Under 0.1 W before
         * and after it, it can't be told yet */
        float rose   = p - before;
        float should = fmaxf(before * (powf(10.0f, trial / 10.0f) - 1.0f), TX_LEVEL_PWR_STEP_W);
        float most   = 10.0f * log10f((p + TX_LEVEL_PWR_STEP_W) / fmaxf(before, 0.01f)); /* the readings cut off */

        if (rose < 0.5f * should || most < trial - TX_LEVEL_TRIAL_DB) {
            l->held = true;
            if (rose < 0.25f * should || rose < TX_LEVEL_PWR_STEP_W) return -trial;
            l->trial_p = p;
            return fminf(10.0f * log10f((p + 0.5f * TX_LEVEL_PWR_STEP_W) / (before + 0.5f * TX_LEVEL_PWR_STEP_W))
                         - trial, 0.0f);
        }
        trial = 0.0f;
    } else if (trial <= 0.0f && before > p && before - p < 1.1f * TX_LEVEL_PWR_STEP_W) {
        /* This level read up to 0.1 W more before: the power is at the edge of two readings, and the higher one counts.
         * By the lower one a step that brought nothing passed now and then, once the higher one was read after it, and
         * the level went up a dB in some transmissions and never down again (#126) */
        p = before;
    }
    if (trial <= 0.0f) {
        l->trial_db = l->up_db;
        l->trial_p  = p;
    }

    /* What is missing, and the least a 0.1 W reading shows: a smaller step could not be judged. Under half of that it is
     * there, the setting read or next to it */
    float missing = 10.0f * log10f(l->target_w / (p + TX_LEVEL_PWR_STEP_W));
    float least   = p >= TX_LEVEL_PWR_STEP_W ? 10.0f * log10f((p + TX_LEVEL_PWR_STEP_W) / p) : 0.0f;

    least = fmaxf(least, TX_LEVEL_UP_SLOW_DB);
    if (missing < 0.5f * least || tx_level_there(l, p)) {
        l->held = true;
        return 0.0f;
    }

    float d = fminf(fmaxf(missing, least), TX_LEVEL_STEP_MAX_DB);

    d = fminf(d, fminf(l->room_db, TX_LEVEL_UP_MAX_DB) - l->up_db);
    if (d < least) return 0.0f;     /* no room for it */
    l->up_db  += d;
    l->last_up = d;
    l->wait    = TX_LEVEL_STEP_BLOCKS;
    l->even_p  = -1.0f;             /* the readings from here on are another level's */
    return d;
}

static float tx_level_decide(tx_level_t *l) {
    /* power_hold: the ALC does not follow the drive (the X6200's reads about 0 whatever it gets), so what it reads is
     * not ours: an ALC over 3 now and then (RF picked up, a base's own state) took the level down 0.75 dB a window and
     * kept it, from the setting to 0 W in two or three transmissions, then "TX 0 W" and back from the default (#123).
     * On a base where it does follow it (alc_follows) tx_level_alc says what counts */
    float p = l->sum_pwr / l->n, a = l->sum_alc / l->n;
    if (l->power_hold) a = tx_level_alc(l, p, a);
    l->windows++;
    l->n = l->wb = l->alc_n = 0;
    l->sum_pwr = l->sum_alc = 0.0f;

    /* Well over the setting. A constant level's power does not jump: in one window alone it was a stray reading */
    bool  over  = l->target_w > 0.0f && p > l->target_w * 1.25f + TX_LEVEL_PWR_STEP_W;
    bool  stray = over && !l->over && tx_level_constant(l);
    float d     = 0.0f;

    l->over = over;
    if (a > (l->power_hold ? 0.0f : TX_LEVEL_ALC_HIGH)) {
        /* Overdriven: half the old formula a window (ALC 1: -0.2 dB,
         * 3: -0.6, 5: -1.2, more: the limit). */
        d = (log10f(log10f(11.1f - a)) * 20.0f - 0.38f) * 0.5f;
        if (d > 0.0f) d = 0.0f;
        if (d < -TX_LEVEL_DOWN_MAX_DB) d = -TX_LEVEL_DOWN_MAX_DB;
        l->held = true;
        if (l->power_hold) {
            /* Not again before two windows read the base with it. The power read so far was without it */
            l->wait    = TX_LEVEL_STEP_BLOCKS;
            l->alc_was = l->trial_p = 0.0f;
        }
    } else if (over && !stray) {
        d = -10.0f * log10f(p / l->target_w) * 0.5f;
        if (d < -TX_LEVEL_DOWN_MAX_DB) d = -TX_LEVEL_DOWN_MAX_DB;
        l->held = true;
    } else if (!l->held && tx_level_constant(l)) {
        d = tx_level_measured(l, p);
    } else if (!l->held) {
        float trial = 0.0f, should = 0.0f;

        if (l->power_hold) tx_level_trial(l, p, &trial, &should);
        if (a >= TX_LEVEL_ALC_SHOWS || (l->target_w > 0.0f && p > l->target_w + TX_LEVEL_PWR_STEP_W)
            || (l->power_hold && l->target_w > 0.0f && p >= l->target_w - TX_LEVEL_PWR_STEP_W)
            || tx_level_there(l, p)) {
            /* power_hold: the reading got there by itself (its noise, its 0.1 W steps), not by the steps on trial:
             * they go back. Kept, they added up a transmission at a time with the power a hair under the setting */
            if (l->power_hold && tx_level_idle(l, p, trial, should, 0.5f)) d = -trial;
            l->held = true; /* there: the ALC holds the power at the setting (or nothing holds it) */
        } else if (l->power_hold && (l->flat_n = tx_level_flat(l, p) ? l->flat_n + 1 : 0) >= 2) {
            /* No ALC to stop at, and two steps up in a row brought no more power: the setting is out of reach (a
             * weak supply, the 7 W cap above what the band gives). Those steps back, all those on trial when together
             * they brought next to nothing, and held: without this the drive climbed to full scale over a few
             * transmissions */
            d = -l->flat_db;
            if (tx_level_idle(l, p, trial, should, 0.25f) && trial > l->flat_db) d = -trial;
            l->held = true;
        } else if (l->power_hold && p - l->prev_p > l->prev_p * (powf(10.0f, l->last_up / 10.0f) - 1.0f)
                                                    + TX_LEVEL_PWR_STEP_W) {
            /* The power rose by more than the last step up explains: the base still coming up by itself (the X6200
             * starts from 0 after each move and comes up in 0.1 W steps, #140). No step until it is up: the steps
             * made meanwhile were kept as found once it got there, and at 7 W the level climbed about 1 dB a
             * transmission, to the codec's top (#126) */
        } else if (l->up_db < TX_LEVEL_UP_MAX_DB) {
            /* The ALC under 1: up, faster while far short (under half the
             * setting), then gently into the ALC. */
            d = l->target_w > 0.0f && p < l->target_w * 0.5f ? TX_LEVEL_UP_FAST_DB : TX_LEVEL_UP_SLOW_DB;
            if (l->up_db + d > TX_LEVEL_UP_MAX_DB) d = TX_LEVEL_UP_MAX_DB - l->up_db;
            l->up_db += d;
            l->last_up = d;
        }
    }
    if (d <= 0.0f) {
        l->last_up = 0.0f;
    }
    l->prev_p = p;
    return d;
}
