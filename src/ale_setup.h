/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  2G ALE's settings and channels (#272), two text files on the card: ale.conf, a name=value line each, and
 *  ale_channels.txt, a channel each. No radio and no window in here: dialog_ale.c shows them, tools/ale tests them.
 *
 *  Without a channel file the channels are HFLink's (hflink.com/channels, 2019-07-15), the radio amateurs' ALE network:
 *  those its page lists for the region, the scan on those it marks as the ones to be heard on. All USB, the frequency
 *  the dial's.
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */

#pragma once

#include "ale_link.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ---- Settings ---- */

typedef struct {
    char addr[ALE_ADDR_LEN];    /* typed by the operator; "": made of the callsign (ale_addr_from_call) */
    char nets[80];              /* as typed, "HFL HFN MYNET:2/5" */
    int  call_s;                /* how long a call goes on, for stations that scan */
    int  reply_s;               /* and how long the other station may tune before it answers */
    int  idle_s;                /* a link nobody uses ends after this, 0 never */
    bool reports;               /* calls ask how they are heard */
} ale_setup_t;

void ale_setup_default(ale_setup_t *s);     /* HFLink's values */
/* False: no such file, s as it was. What makes no sense in it is left out */
bool ale_setup_read(ale_setup_t *s, const char *path);
bool ale_setup_save(const ale_setup_t *s, const char *path);

/* The nets of a text: names, each with this station's place in the net's replies if that is not the first of three
 * (HFLink's): NAME:2/5; NAME:0 listens and never answers. False: one is no address, or its place makes no sense; self
 * has the nets that do */
bool ale_setup_nets(const char *text, ale_self_t *self);

/* What the station works with (ale_link_config) */
void ale_setup_cfg(const ale_setup_t *s, const char *callsign, bool listen, ale_cfg_t *cfg);

/* ---- Channels ---- */

#define ALE_NAME_LEN 12

typedef struct {
    int32_t hz;
    bool    scan;
    char    name[ALE_NAME_LEN];     /* the net that is there, or what the operator called it */
} ale_chan_t;

/* HFLink's for an IARU region, 1 to 3. How many */
int  ale_chans_hflink(int region, ale_chan_t *out, int max);
/* 0: no such file, or nothing in it */
int  ale_chans_read(const char *path, ale_chan_t *out, int max);
bool ale_chans_save(const char *path, const ale_chan_t *c, int n);

/* In frequency order. Add: where it is now, -1 with the list full; a frequency already there stays as it is */
int  ale_chans_add(ale_chan_t *c, int *n, int max, int32_t hz, const char *name);
void ale_chans_remove(ale_chan_t *c, int *n, int i);
int  ale_chans_nearest(const ale_chan_t *c, int n, int32_t hz);     /* -1: there are none */

#ifdef __cplusplus
}
#endif
