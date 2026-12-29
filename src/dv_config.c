// SPDX-License-Identifier: LGPL-2.1-or-later
#include "dv.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

static bool digits(const char *s) {
    return *s && strspn(s, "0123456789") == strlen(s);
}

// One whitespace-delimited line per protocol. Reject truncated fields.
bool dv_config(dv_peer_t *peer, const char *mode, const char *call, const char *line) {
    char buf[256], *field[6], *save = NULL;
    if (strlen(line) >= sizeof(buf)) return false;
    strcpy(buf, line);
    int n = 0;
    for (char *p = strtok_r(buf, " \t\r\n", &save); p; p = strtok_r(NULL, " \t\r\n", &save)) {
        if (n == 6) return false;
        field[n++] = p;
    }
    dv_peer_t c = {0};
    if (!n || strcmp(field[0], mode)) return false;
    if (!*call || strlen(call) >= sizeof(c.call)) return false;
    for (int i = 0; call[i]; i++) {
        unsigned char ch = call[i];
        if (!isalnum(ch) && ch != '/' && ch != '-') return false;
        c.call[i] = toupper(ch);
    }
    if (!strcmp(mode, "echolink")) {
        if (n != 2 || !digits(field[1]) || field[1][0] == '0' || strlen(field[1]) >= sizeof(c.remote))
            return false;
        c.mode = DV_ECHOLINK;
        strcpy(c.remote, field[1]);
        *peer = c;
        return true;
    }
    if (n < 3 || strlen(field[1]) >= sizeof(c.host) ||
        strlen(field[2]) >= sizeof(c.port) || !digits(field[2]) || atoi(field[2]) < 1 || atoi(field[2]) > 65535)
        return false;
    strcpy(c.host, field[1]);
    strcpy(c.port, field[2]);
    if (!strcmp(mode, "dstar")) {
        if (n != 6 || strlen(c.call) > 7 || strlen(field[4]) > 7 || strlen(field[3]) != 1 ||
            strlen(field[5]) != 1 || !isupper((unsigned char)*field[5]) || !isupper((unsigned char)*field[3])) return false;
        c.mode = DV_DSTAR;
        c.module = *field[5];
    } else if (!strcmp(mode, "allstar")) {
        if (n != 5 || !digits(field[3]) || !digits(field[4])) return false;
        c.mode = DV_ALLSTAR;
    } else if (!strcmp(mode, "ysf") && n == 3) {
        c.mode = DV_FUSION;
    } else return false;
    if (n >= 5) {
        if (strlen(field[3]) >= sizeof(c.local) || strlen(field[4]) >= sizeof(c.remote)) return false;
        strcpy(c.local, field[3]);
        strcpy(c.remote, field[4]);
    }
    *peer = c;
    return true;
}
