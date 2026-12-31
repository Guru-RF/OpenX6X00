/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - the settings of the SvxLink repeater. See node_conf.h.
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */
#include "node_conf.h"

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

static const char *const names[] = {"reflector", "callsign", "talkgroup", "password"};

bool node_conf_host(const char *reflector, char *host, uint16_t *port) {
    const char *b = reflector, *e, *p = NULL;
    bool        v6 = *b == '[';

    if (v6) {                                   /* [2001:db8::1]:5300 */
        if (!(e = strchr(++b, ']'))) return false;
        if (e[1] == ':') p = e + 2;
        else if (e[1]) return false;
    } else {
        e = strchr(b, ':');
        if (e && strchr(e + 1, ':')) {          /* an IPv6 address as it is */
            v6 = true;
            e  = b + strlen(b);
        } else if (e) {
            p = e + 1;
        } else {
            e = b + strlen(b);
        }
    }
    if (e == b || e - b > NODE_HOST_MAX) return false;
    for (const char *c = b; c < e; c++) {
        if (v6 ? !isxdigit((unsigned char)*c) && *c != ':' && *c != '.'
               : !isalnum((unsigned char)*c) && *c != '-' && *c != '.' && *c != '_') return false;
    }
    if (!v6 && (*b == '-' || *b == '.')) return false;
    *port = 0;
    if (p) {
        char *end;
        long  v = strtol(p, &end, 10);

        if (!isdigit((unsigned char)*p) || *end || v < 1 || v > 65535) return false;
        *port = (uint16_t)v;
    }
    memcpy(host, b, (size_t)(e - b));
    host[e - b] = 0;
    return true;
}

bool node_conf_pki(const char *dir, const char *host, uint16_t port, char *out, size_t cap) {
    char name[NODE_HOST_MAX + 8];
    int  n = snprintf(name, sizeof(name), port && port != 5300 ? "%s_%u" : "%s", host, (unsigned)port);

    if (n <= 0 || n >= (int)sizeof(name) || name[0] == '.') return false;
    for (char *p = name; *p; p++) {         /* one folder whatever the capitals; FAT takes no ':' (IPv6) */
        *p = isalnum((unsigned char)*p) || *p == '.' || *p == '-' || *p == '_' ? (char)tolower((unsigned char)*p) : '_';
    }
    return snprintf(out, cap, "%s/" NODE_PKI_DIR "/%s", dir, name) < (int)cap;
}

bool node_conf_call_ok(const char *call) {
    bool   letter = false, digit = false;
    size_t n = strlen(call);

    if (n < 3 || n > NODE_CALL_MAX || call[0] == '-' || call[n - 1] == '-') return false;
    for (const char *c = call; *c; c++) {
        if (*c >= 'A' && *c <= 'Z') letter = true;
        else if (*c >= '0' && *c <= '9') digit = true;
        else if (*c != '-') return false;
    }
    return letter && digit;
}

/* One value checked and put in its place. NULL done, else why not */
static const char *put(node_conf_t *c, node_item_t item, const char *v) {
    size_t   n = strlen(v);
    char     host[NODE_HOST_MAX + 1];
    uint16_t port;

    switch (item) {
        case NODE_SET_REFLECTOR:
            if (n && (n > NODE_HOST_MAX || !node_conf_host(v, host, &port))) {
                return "Not an address: a name, or a name:port";
            }
            strcpy(c->reflector, v);
            break;
        case NODE_SET_CALLSIGN:
            if (n && !node_conf_call_ok(v)) return "Letters, digits and - only, like ON0XXX-1";
            strcpy(c->callsign, v);
            break;
        case NODE_SET_TALKGROUP: {
            unsigned long long tg = 0;

            if (n > 10 || strspn(v, "0123456789") != n || (n && ((tg = strtoull(v, NULL, 10)) == 0 || tg > UINT32_MAX))) {
                return "Not a talkgroup: a number from 1 up";
            }
            c->talkgroup = (uint32_t)tg;
            break;
        }
        case NODE_SET_PASSWORD:
            if (n > NODE_PASS_MAX) return "The password is too long";
            for (const char *p = v; *p; p++) {
                if ((unsigned char)*p < 0x20 || *p == 0x7f) return "The password has a character that cannot be sent";
            }
            strcpy(c->password, v);
            break;
    }
    return NULL;
}

static void path_of(char *out, size_t cap, const char *dir, const char *tail) {
    snprintf(out, cap, "%s/" NODE_CONF_FILE "%s", dir, tail);
}

void node_conf_read(const char *dir, node_conf_t *out) {
    char  path[256], line[256];
    FILE *f;

    memset(out, 0, sizeof(*out));
    path_of(path, sizeof(path), dir, "");
    if (!(f = fopen(path, "re"))) return;
    while (fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\r\n")] = 0;
        for (int i = 0; i < (int)(sizeof(names) / sizeof(names[0])); i++) {
            size_t n = strlen(names[i]);

            if (!strncmp(line, names[i], n) && line[n] == '=') put(out, (node_item_t)i, line + n + 1);
        }
    }
    fclose(f);
}

bool node_conf_write(const char *path, const void *p, size_t n) {
    char tmp[512];
    int  fd;
    bool ok;

    if (snprintf(tmp, sizeof(tmp), "%s.tmp", path) >= (int)sizeof(tmp)) return false;
    fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC | O_NOFOLLOW, 0600);
    if (fd < 0) return false;
    ok = write(fd, p, n) == (ssize_t)n && fsync(fd) == 0;
    ok = close(fd) == 0 && ok && rename(tmp, path) == 0;
    if (!ok) unlink(tmp);
    return ok;
}

static bool save(const char *dir, const node_conf_t *c) {
    char path[256], tg[16] = "", text[sizeof(*c) + 64];
    int  n;

    path_of(path, sizeof(path), dir, "");
    if (c->talkgroup) snprintf(tg, sizeof(tg), "%u", (unsigned)c->talkgroup);
    n = snprintf(text, sizeof(text), "reflector=%s\ncallsign=%s\ntalkgroup=%s\npassword=%s\n", c->reflector,
                 c->callsign, tg, c->password);
    return n > 0 && n < (int)sizeof(text) && node_conf_write(path, text, (size_t)n);
}

static bool sha_ok(const char *sha256) {
    return strlen(sha256) == NODE_SHA_LEN && strspn(sha256, "0123456789abcdef") == NODE_SHA_LEN;
}

bool node_conf_ca(const char *pki, char *sha256) {
    char  path[448], line[NODE_SHA_LEN + 2] = "";
    FILE *f;

    snprintf(path, sizeof(path), "%s/" NODE_CA_SHA, pki);
    if (!(f = fopen(path, "re"))) return false;
    if (!fgets(line, sizeof(line), f)) line[0] = 0;
    fclose(f);
    line[strcspn(line, "\n")] = 0;
    if (!sha_ok(line)) return false;
    strcpy(sha256, line);
    return true;
}

const char *node_conf_confirm_ca(const char *pki, const char *sha256) {
    char path[448], line[NODE_SHA_LEN + 2];

    snprintf(path, sizeof(path), "%s/" NODE_CA_SHA, pki);
    if (sha_ok(sha256)) {
        snprintf(line, sizeof(line), "%s\n", sha256);
        if (node_conf_write(path, line, strlen(line))) return NULL;
    }
    return "The repeater's settings cannot be saved";
}

const char *node_conf_set(const char *dir, node_item_t item, const char *value) {
    char        v[256], path[256];
    size_t      n;
    int         lock;
    node_conf_t c;
    const char *err;

    /* As typed on the radio's keyboard: the spaces round it go; not the password's, they may be part of it */
    if (item != NODE_SET_PASSWORD) value += strspn(value, " ");
    if (strlen(value) >= sizeof(v)) return "That is too long";
    strcpy(v, value);
    if (item != NODE_SET_PASSWORD) {
        for (n = strlen(v); n && v[n - 1] == ' '; n--) v[n - 1] = 0;
    }
    if (item == NODE_SET_CALLSIGN) {
        for (char *p = v; *p; p++) *p = (char)toupper((unsigned char)*p);
    }

    if (mkdir(dir, 0700) != 0 && errno != EEXIST) return "The repeater's settings cannot be saved";
    path_of(path, sizeof(path), dir, ".lock");
    lock = open(path, O_CREAT | O_RDWR | O_CLOEXEC | O_NOFOLLOW, 0600);
    if (lock < 0) return "The repeater's settings cannot be saved";
    flock(lock, LOCK_EX);
    node_conf_read(dir, &c);
    err = put(&c, item, v);
    if (!err && !save(dir, &c)) err = "The repeater's settings cannot be saved";
    close(lock);
    return err;
}
