/* SPDX-License-Identifier: GPL-3.0-or-later
 * wfview LAN server. Credentials and switch shared with the web configurator. */
#pragma once
#include "board.h"
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#ifndef WF_PORT
#define WF_PORT 50001
#endif
#define WF_CONF BOARD_DATA "/wfview.conf"
#define WF_MAX 16

typedef struct {
    bool enabled;
    char user[WF_MAX + 1], password[WF_MAX + 1];
} wf_conf_t;

void      wfview_init(void);
wf_conf_t wfview_read(void);
/* Change one setting, keeping the others. Error for the screen, NULL on success. */
const char *wfview_set_enabled(bool enabled);
const char *wfview_set_login(bool password, const char *value);

#ifdef __cplusplus
}
#endif
