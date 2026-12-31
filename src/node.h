/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - the SvxLink repeater (#193): the radio as a node on a SvxLink reflector, the way TailChaser's nodes
 *  are, on 10 m, 8 m, 6 m and, through a transverter, 4 m. Settings > General turns it on, one of three
 *  (node_rules.h): Transmit, Receive or Simplex. Off at every start of the radio: a transmitter nobody sits at is
 *  turned on by somebody, not by the power coming back.
 *
 *  It is a session of voice_net.c like Zello's and SVXConnect's links, so its audio and its PTT go the way theirs do,
 *  and one runs at a time. The reflector is spoken to by a program of its own, x6100-svxnode (svxnode/), which lives
 *  only while the repeater is on. Tuned off its bands, or stopped by the radio (SWR), it turns itself off and says why.
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */
#pragma once

#include "node_conf.h"
#include "node_rules.h"
#include "voice_net.h"

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    node_mode_t mode;
    bool        connected;      /* logged in to the reflector */
    char        text[128];      /* how it goes, for the screen: where it is connected, who talks, why it is not. Off:
                                 * why, when that was not the last choice */
    char        ca[NODE_SHA_LEN + 1];   /* the SHA-256 of the CA the reflector shows and nobody has confirmed: it is not
                                         * logged in to. "" none */
} node_status_t;

/* The repeater in the session's terms (voice_net.h) */
extern const vnet_app_t node_app;

/* All on the GUI thread */
node_mode_t node_mode(void);
/* Another choice. NULL done, else why it does not start (what ran before goes on), for the screen (i18n.h) */
const char *node_set_mode(node_mode_t m);
void        node_status(node_status_t *out);
void        node_settings(node_conf_t *out);
/* A setting changed: a repeater that is on goes on with it, or off when it cannot. NULL done, else why not */
const char *node_set(node_item_t item, const char *value);
/* The CA confirmed for the reflector that is set, its SHA-256 (NODE_SHA_LEN + 1). False: none */
bool        node_ca(char *sha256);
/* The operator found this SHA-256 (node_status_t.ca) to be the sysop's: a repeater that is on logs in now. NULL done,
 * else why not */
const char *node_confirm_ca(const char *sha256);

#ifdef __cplusplus
}
#endif
