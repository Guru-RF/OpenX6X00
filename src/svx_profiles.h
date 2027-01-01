/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - the SVXConnect app's profiles (#773): the reflectors set up on the web page (webserver apps.py), each a
 *  file of svxconnect's own settings, and the helper's command line for one. Apart from the GUI so a PC can test it
 *  (tools/svx). In their folder (SVX_DIR):
 *
 *    svxconnect.conf      profile 1, where the settings were before there were profiles
 *    svxconnect-2.conf    profile 2, and so on to SVX_PROFILES_MAX
 *    pki/, pki/2/, ...    what each of them logs in with, for root alone: the key and the certificate, or the auth key
 *
 *  Nothing here opens what is in pki/. A profile's settings name its own, and the helper, which gets that one file of
 *  settings, reads no other.
 *
 *  Copyright (c) 2027 Joeri Van Dooren ON6URE / Guru-RF
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SVX_PROFILES_MAX 8          /* apps.py's SVX_PROFILES */

typedef struct {
    int  n;                 /* its number, 1..SVX_PROFILES_MAX; 0 there is none */
    char name[100];         /* as the user calls it, else the reflector's host */
    char host[128];
    char call[20];
    bool v2;                /* protocol 2: an auth key, and nothing encrypted. Else 3: a certificate */
} svx_profile_t;

/* The helper's command line: argv, and its strings */
typedef struct {
    char  prog[256], conf[256], proto[16];
    char *argv[7];
} svx_cmd_t;

/* Profile n as its file in dir has it. False: there is none, and *p is empty */
bool svx_profile_read(const char *dir, int n, svx_profile_t *p);
/* All of them in dir, by number: how many */
int svx_profiles_read(const char *dir, svx_profile_t out[SVX_PROFILES_MAX]);
/* prog run as the app's helper on profile p of dir: argv, in c. The protocol is p's, whatever its file says by then:
 * what the app takes the connection for is what it is */
char *const *svx_profile_cmd(svx_cmd_t *c, const char *prog, const char *dir, const svx_profile_t *p);

#ifdef __cplusplus
}
#endif
