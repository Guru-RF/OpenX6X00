/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI - the drive level of a digital-mode transmission (randal007, x6100-js8 beta 4.7)
 *
 *  tx_player.c plays a JS8 frame in blocks of 2048 samples (about 43 ms at
 *  48 kHz) and reads the radio's ALC and power after each. The old loop
 *  turned the gain after every block from that one reading: up to +0.6 dB
 *  whenever the power read short, down when the ALC rose. The radio reads
 *  power in 0.1 W steps, so at 0.3 W a true 0.28 W reads 0.2 W "short",
 *  and the drive swung by several dB a second (VE7NHW, 2026-10-04: an
 *  XPA125B behind it went 18-35 W and back every two seconds).
 *
 *  Now, with readings averaged over half a second: while the ALC reads
 *  under 1 the drive ramps up, one way only (1 dB a second while the power
 *  is under half the setting, then 0.5 dB a second), and stops for the rest
 *  of the transmission once the ALC reads 1 (it then holds the power at the
 *  setting, whatever the 0.1 W reading says, and the meter shows it at
 *  work) or the power reads over the setting (a base whose ALC does not
 *  hold it). Overdrive (ALC over 3) brings it down a little. The level
 *  found is kept (tx_player.c), so the next transmission starts there and
 *  stays steady. Silence in a key gives it no readings (below). Pure
 *  arithmetic: tests/test_js8.cpp runs it against a model radio,
 *  tools/txlevel against a model X6200 (power_hold: its ALC left out, no
 *  step while its power still comes up after the key) and a model X6100.
 *
 *  On the X6200 a signal of one constant level (FT8, FT4) is not ramped up
 *  (#591). gdyuldin's base scales the audio it gets and never makes it
 *  louder, so at the level Xiegu's base gives the setting at it gave 0.38 W
 *  of 2: FT8 climbed 1 dB a second all through each transmission, ended
 *  short of the setting and began at 0.2 W again. There the power follows
 *  the drive dB for dB, so what is missing is read, steady over two windows,
 *  made up in one step, and read again: a step that brought no power goes
 *  back (tx_level_measured). Two or three steps find the level.
 *
 *  From 1.2.4-rfg8 on that base takes the audio 8 dB louder: the level
 *  Xiegu's gives the setting at gives it there too, a little into its
 *  limiter (bench: 1.0 W of 1, ALC 1.8 through a whole FT8 transmission),
 *  and its ALC tells how far (alc_follows). With the power at the setting
 *  nothing goes up, and an ALC of 1 or more in most readings of two windows
 *  in a row takes the drive down a step, read again before the next, until
 *  it reads less.
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define TX_LEVEL_SETTLE_BLOCKS 30    /* about 1.3 s: the PA and the ALC settle first */
#define TX_LEVEL_WINDOW_BLOCKS 12    /* about 0.5 s of blocks per decision */
#define TX_LEVEL_ALC_HIGH      3.0f  /* the radio's ALC (0-10) above this: overdriven */
#define TX_LEVEL_ALC_SHOWS     1.0f  /* from this the ALC is working (and seen to): hold there */
#define TX_LEVEL_DOWN_MAX_DB   0.75f /* the most the drive drops in one window */
#define TX_LEVEL_UP_FAST_DB    0.5f  /* up a window while far short (1 dB a second) */
#define TX_LEVEL_UP_SLOW_DB    0.25f /* up a window when near (0.5 dB a second) */
#define TX_LEVEL_UP_MAX_DB     8.0f  /* the most it ramps up in one transmission */
#define TX_LEVEL_PWR_STEP_W    0.1f  /* the radio's power reading resolution */
#define TX_LEVEL_TRIAL_DB      0.5f  /* power_hold: the steps up judged together, from this much */
/* After a block of silence, this many blocks of sound (about 0.75 s) before a reading counts again: the readings lag
 * the audio (its queue, the base's 2.5 readings a second) */
#define TX_LEVEL_QUIET_BLOCKS  16
/* power_hold, a constant level: the most in one step (the power is read again after it), and the blocks (1.1 s) before
 * a reading counts after it: 0.8 s of audio is queued ahead of it (audio.c), then the base's own lag. alc_follows waits
 * them after a step down too */
#define TX_LEVEL_STEP_MAX_DB   6.0f
#define TX_LEVEL_STEP_BLOCKS   24
/* Constant is a level that was the same this many blocks in a row (1.2 s): all that the readings of a window show */
#define TX_LEVEL_CONST_BLOCKS  26

typedef struct {
    float target_w; /* the power asked for */
    int   blocks;   /* blocks played so far */
    int   n;        /* readings in the current window */
    int   wb;       /* blocks in the current window */
    float sum_pwr;
    float sum_alc;
    bool  held;     /* the level was found (or had to come down): no more ramping up */
    bool  power_hold; /* the ALC does not follow the drive (HW_CAP_TX_NO_ALC): held once the power reaches the setting */
    bool  alc_follows; /* power_hold, but on this base it does (tx_player.c): with the power at the setting it counts */
    int   alc_n;      /* alc_follows: the window's readings with an ALC that shows */
    float alc_was;    /* alc_follows: the last window's ALC, 0 when it did not count */
    float prev_p;     /* power_hold: the last window's power, and the step up made after it */
    float last_up;
    int   flat_n;     /* power_hold: steps up in a row that brought no more power, and their sum */
    float flat_db;
    float trial_p;    /* power_hold: the power before the steps up on trial, and the climb then */
    float trial_db;
    float up_db;    /* ramped up so far this transmission */
    int   sound;    /* blocks of sound in a row, since the start or the last block of silence */
    int   windows;  /* decisions made this transmission, and its blocks of silence (tx_player.c's log line) */
    int   silent;
    float room_db;  /* power_hold: the most the drive can go up in this transmission before the samples are full */
    /* The audio since the last block (tx_level_audio), and the blocks in a row whose level was the same */
    int64_t audio_sq;
    int     audio_n, audio_peak, audio_was;
    int     level_n;
    /* power_hold, a constant level: the last window's power (under 0 none), whether it was well over the setting, the
     * blocks to let pass after a step, and whether this transmission's level was found this way */
    float   even_p;
    bool    over;
    int     wait;
    bool    measured;
} tx_level_t;

void tx_level_start(tx_level_t *l, float target_w);

/* Audio of the next block as the app made it, before any gain; in parts too. Not told, or an X6100: no constant level */
void tx_level_audio(tx_level_t *l, const int16_t *buf, size_t n);

/* One block played; `sound` its audio not all zeros, `have` a new reading
 * (power in W, ALC 0-10). Returns the gain change to make now, in dB. */
float tx_level_block(tx_level_t *l, bool sound, bool have, float pwr_w, float alc);

/* The steps up still on trial, dB: made, and not read yet whether they brought power. A transmission that ends then
 * (FT2's 2.5 s) hands them to the next one, which starts with them and tells */
float tx_level_open(const tx_level_t *l);
/* What the last transmission on this dial at this power left: those steps (0 none), and the power without them (its
 * trial_p) */
void  tx_level_resume(tx_level_t *l, float open_db, float level_w);

/* A reading now counts: the PA settled, and no silence in the last TX_LEVEL_QUIET_BLOCKS */
bool tx_level_counts(const tx_level_t *l);

#ifdef __cplusplus
}
#endif
