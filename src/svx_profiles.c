/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - the SVXConnect app's profiles: svx_profiles.h
 *
 *  Copyright (c) 2027 Joeri Van Dooren ON6URE / Guru-RF
 */
#include "svx_profiles.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

static void conf_path(char *out, size_t size, const char *dir, int n) {
    if (n == 1) snprintf(out, size, "%s/svxconnect.conf", dir);
    else snprintf(out, size, "%s/svxconnect-%d.conf", dir, n);
}

static char *trimmed(char *s) {
    size_t n;

    while (isspace((unsigned char)*s)) s++;
    n = strlen(s);
    while (n && isspace((unsigned char)s[n - 1])) n--;
    s[n] = 0;
    return s;
}

/* s into out, cut before a UTF-8 character that does not fit whole */
static void put(char *out, size_t size, const char *s) {
    size_t n = strlen(s);

    if (n >= size) {
        n = size - 1;
        while (n && ((unsigned char)s[n] & 0xC0) == 0x80) n--;
    }
    memcpy(out, s, n);
    out[n] = 0;
}

/* The letters with accents that the radio's fonts do not have, U+0100 to U+017F (Polish, Czech, Hungarian...), as the
 * plain ones: a name typed on the web page, which shows them as they are. Those of Latin-1 the fonts have */
static void plain_letters(char *s) {
    static const char plain[] = "AaAaAaCcCcCcCcDdDdEeEeEeEeEeGgGgGgGgHhHhIiIiIiIiIiIiJjKkkLlLlLlL"
                                "lLlNnNnNnnNnOoOoOoOoRrRrRrSsSsSsSsTtTtTtUuUuUuUuUuUuWwYyYZzZzZzs";
    char             *out     = s;

    for (; *s; s++) {
        unsigned char c = (unsigned char)s[0], d = (unsigned char)s[1];

        if ((c == 0xC4 || c == 0xC5) && (d & 0xC0) == 0x80) {
            *out++ = plain[(c - 0xC4) * 64 + (d & 0x3F)];
            s++;
        } else {
            *out++ = *s;
        }
    }
    *out = 0;
}

bool svx_profile_read(const char *dir, int n, svx_profile_t *p) {
    char  path[256], line[2048];
    FILE *f;

    memset(p, 0, sizeof(*p));
    if (n < 1 || n > SVX_PROFILES_MAX) return false;
    conf_path(path, sizeof(path), dir, n);
    if (!(f = fopen(path, "re"))) return false;
    p->n = n;
    while (fgets(line, sizeof(line), f)) {
        char *eq, *key, *val;

        line[strcspn(line, "#;")] = 0;      /* svxconnect's comments */
        if (!(eq = strchr(line, '='))) continue;
        *eq = 0;
        key = trimmed(line);
        val = trimmed(eq + 1);
        if (!strcasecmp(key, "name")) {
            plain_letters(val);
            put(p->name, sizeof(p->name), val);
        } else if (!strcasecmp(key, "reflector")) put(p->host, sizeof(p->host), val);
        else if (!strcasecmp(key, "callsign")) put(p->call, sizeof(p->call), val);
        else if (!strcasecmp(key, "protocol")) p->v2 = !strcmp(val, "2");
    }
    fclose(f);
    if (!p->name[0]) put(p->name, sizeof(p->name), p->host);
    return true;
}

int svx_profiles_read(const char *dir, svx_profile_t out[SVX_PROFILES_MAX]) {
    int k = 0;

    for (int n = 1; n <= SVX_PROFILES_MAX; n++) {
        if (svx_profile_read(dir, n, &out[k])) k++;
    }
    return k;
}

char *const *svx_profile_cmd(svx_cmd_t *c, const char *prog, const char *dir, const svx_profile_t *p) {
    char **a = c->argv;

    snprintf(c->prog, sizeof(c->prog), "%s", prog);
    conf_path(c->conf, sizeof(c->conf), dir, p->n);
    snprintf(c->proto, sizeof(c->proto), "protocol=%d", p->v2 ? 2 : 3);
    *a++ = c->prog;
    *a++ = "--stdio";
    *a++ = "-c";
    *a++ = c->conf;
    *a++ = "--set";
    *a++ = c->proto;
    *a   = NULL;
    return c->argv;
}
