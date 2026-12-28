/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI
 *
 *  CW receive: the decoders and the tuning indicator fed from the RX audio. DeepCW reads the text by default, the
 *  classic decoder where it was chosen (p_cw_deep), on the main screen and in the CW Console alike.
 */

#pragma once

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

void cw_init(void);

/* Audio thread: RX audio after the app decimation (AUDIO_CAPTURE_RATE / AUDIO_DECIM) */
void cw_put_audio_samples(unsigned int n, float *samples);
/* Something in CW takes that audio now: the decoder, the tuning bars or the CW trainer. Any thread */
bool cw_audio_wanted(void);

/* Received tone (Hz), smoothed: what the tuning indicator shows */
float cw_get_tone_freq(void);

/* Decoded speed (WPM), the last one measured */
int cw_get_wpm(void);

/* The last decoded character's signal over the noise (dB), as the squelch measures it */
float cw_get_snr(void);

/* DeepCW is the one that reads the text in CW: chosen, and not known to be missing from this card. Else the classic
 * decoder does. LVGL thread */
bool cw_reads_deep(void);

/* The CW Console is open: the text is read whatever the Decoder setting says, and goes to the console's sink
 * (cw_decoder_set_sink). The squelch and the speed range stay the band's. ahead gets what DeepCW reads of the last 2
 * to 3 s for now ("" when nothing), from its thread. NULL: closed again. LVGL thread */
void cw_console_set(void (*ahead)(const char *text));

/* CW trainer: the classic decoder always (it listens to the sidetone), its speed down to 5 WPM, the lowest key speed
 * (10 on the band). LVGL thread */
void cw_trainer_set(bool on);
/* The CW trainer is open (cw_trainer_set): any thread */
bool cw_trainer_on(void);
/* The CW trainer keys a group: the next `elements` dits and dahs the decoder hears are its own, and the characters
 * they make come to the trainer marked own (cw_decoder_set_sink), however late the decoder ends the last one. 0: no
 * more of them (the characters started keep their mark). Any thread */
void cw_trainer_own(int elements);
/* The CW trainer keys at wpm, or the answer comes at wpm (Calls with TX speed Fixed, #270): the decoder takes that
 * speed at once when its own is more than 25% off (as the trainer opens or the speed changes), else it goes on
 * learning it. Any thread */
void cw_trainer_speed(int wpm);

#ifdef __cplusplus
}
#endif
