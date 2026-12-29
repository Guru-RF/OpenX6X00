// SPDX-License-Identifier: LGPL-2.1-or-later
#pragma once

#include <stdbool.h>

typedef enum { DV_DSTAR, DV_ALLSTAR, DV_FUSION, DV_ECHOLINK, DV_COUNT } dv_mode_t;

typedef struct {
    dv_mode_t mode;
    char call[11], host[128], port[6];
    char echo_call[16]; // EchoLink callsign for the selected node, from the directory
    char local[11], remote[11], module;  // DCS modules and reflector or IAX node numbers
} dv_peer_t;

bool dv_config(dv_peer_t *peer, const char *mode, const char *call, const char *line);

/* A single selection. The first PTT permits network setup only, even if the
 * key is still held when the peer answers. No saved enable or reconnect. */
typedef struct {
    dv_mode_t mode;
    enum { DV_OFF, DV_ARMED, DV_JOINING, DV_READY } state;
} dv_page_t;

static inline void dv_select(dv_page_t *p, dv_mode_t mode) {
    *p = (dv_page_t){.mode = mode, .state = DV_OFF};
}

static inline void dv_toggle(dv_page_t *p) {
    p->state = p->state == DV_OFF ? DV_ARMED : DV_OFF;
}

static inline bool dv_join(dv_page_t *p) {
    if (p->state != DV_ARMED) return false;
    p->state = DV_JOINING;
    return true;
}

static inline void dv_leave(dv_page_t *p) {
    dv_select(p, DV_DSTAR);
}
