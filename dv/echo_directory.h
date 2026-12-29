// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "../src/dv.h"
#include <netinet/in.h>
#include <stdio.h>

typedef struct {
    struct sockaddr_in server;
    char password[64];
} echo_directory_t;

bool echo_find_node(FILE *list, dv_peer_t *peer);
const char *echo_sign_in(echo_directory_t *dir, const char *call);
bool echo_lookup(const echo_directory_t *dir, dv_peer_t *peer);
bool echo_login(const echo_directory_t *dir, const char *call, bool online);
