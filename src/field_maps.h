/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI - Field Ops' offline maps: x6100-maps (rootfs/usr/sbin) downloading the aerial photo round
 *  a position, started and watched from here (the MAPS tile, dialog_field.c). The download runs on its own: it goes
 *  on with Field Ops closed, and pauses while the radio transmits (field_maps_tx, from the main screen).
 */

#pragma once

#include "board.h"

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define FIELD_MAPS_DIR  BOARD_DATA "/field"

typedef struct {
    bool      running;          /* a download holds its lock now */
    char      state[8];         /* prep (listing the card), run, pause, wait (no internet), done, stopped, error; "" none */
    char      zone[48], name[48], source[40], why[96];
    int       done, total, have, none, left_s;
    long long bytes;
    float     rate;             /* tiles a second */
    bool      tx;               /* paused for the radio's TX */
} field_maps_progress_t;

/* The last download's progress (<dir>/.maps.progress): false when there was none */
bool field_maps_read(field_maps_progress_t *p);
bool field_maps_running(void);

/* A zone round lat, lon: km, detail "light", "normal" or "fine"; false when one runs already or it could not start */
bool field_maps_get(double lat, double lon, int km, const char *detail);
/* Again what a zone misses, and its old tiles */
bool field_maps_update(const char *zone);

/* Pause by hand (Pause), and its state */
void field_maps_pause(bool on);
bool field_maps_paused(void);
/* Stop: the tiles got stay, get again goes on from there */
void field_maps_stop(void);
/* The radio's TX: no download while on the air. LVGL thread, from the main screen */
void field_maps_tx(bool tx);

/* The command: /usr/sbin/x6100-maps, or $X6100_MAPS (the PC build's tests); for a shell, with its folders */
const char *field_maps_cmd(void);
const char *field_maps_shell(void);

#ifdef __cplusplus
}
#endif
