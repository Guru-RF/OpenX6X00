/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - the settings of the SvxLink repeater (node.h, #193): the reflector, the callsign there, the talkgroup,
 *  the password. One reader and one writer for both who use them, Settings (settings_window.cpp) and the helper that
 *  talks to the reflector (svxnode/), so what one takes the other takes. All empty until the operator fills them in.
 *
 *  In the folder NODE_DIR, for root alone: repeater.conf, "name=value" a line, and pki/ with the key, the certificate
 *  and the reflector's CA, which the helper keeps there, and the operator's word for that CA, which Settings writes.
 *  The password is in no other place: not on a command line, not in a log, not in what the web page serves or backs up.
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define NODE_CONF_FILE  "repeater.conf"
#define NODE_PKI_DIR    "pki"
#define NODE_CA_FILE    "ca-bundle.crt"     /* the reflector's CA */
#define NODE_CA_SHA     "ca-bundle.sha256"  /* its SHA-256 as the operator confirmed it: without this no CA is believed */

#define NODE_HOST_MAX   127             /* characters */
#define NODE_CALL_MAX   20
#define NODE_PASS_MAX   63
#define NODE_SHA_LEN    64              /* a SHA-256 in small hex, as sha256sum writes it */

typedef struct {
    char     reflector[NODE_HOST_MAX + 1];  /* a name or an address, ":port" after it or not */
    char     callsign[NODE_CALL_MAX + 1];   /* the one the reflector knows; empty: the station's */
    uint32_t talkgroup;                     /* 0: not set */
    char     password[NODE_PASS_MAX + 1];   /* empty: a certificate */
} node_conf_t;

typedef enum { NODE_SET_REFLECTOR, NODE_SET_CALLSIGN, NODE_SET_TALKGROUP, NODE_SET_PASSWORD } node_item_t;

/* What dir holds; a value that does not read is left empty, as is everything when there is no file */
void node_conf_read(const char *dir, node_conf_t *out);

/* One setting written, value as typed (spaces round it go, the callsign in capitals); empty takes it away. NULL done,
 * else why not, in English for the screen (i18n.h) */
const char *node_conf_set(const char *dir, node_item_t item, const char *value);

/* reflector taken apart: the host into host (NODE_HOST_MAX + 1), the port, 0 when none is given. False: not one */
bool node_conf_host(const char *reflector, char *host, uint16_t *port);

/* The folder in dir with this reflector's files (svxnode/pki.h), its path into out. False: it does not fit */
bool node_conf_pki(const char *dir, const char *host, uint16_t port, char *out, size_t cap);

/* The CA confirmed for the reflector whose folder pki is, its SHA-256 into sha256 (NODE_SHA_LEN + 1). False: none */
bool node_conf_ca(const char *pki, char *sha256);
/* The operator has compared this SHA-256 with the sysop's: a CA with it is that reflector's from now on, and no other.
 * NULL done, else why not, as node_conf_set's */
const char *node_conf_confirm_ca(const char *pki, const char *sha256);

/* A file written beside the old one, on the card, then in its place: a reader or a power cut finds one or the other */
bool node_conf_write(const char *path, const void *p, size_t n);

/* A callsign a reflector takes: letters, digits and "-", with a letter and a digit in it. The key and the certificate
 * are files of its name */
bool node_conf_call_ok(const char *call);

#ifdef __cplusplus
}
#endif
