/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  2G ALE's settings and channels (ale_setup.h).
 */

#include "ale_setup.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* ---- Files ---- */

/* The new file whole, or the old one as it was: the card may lose its power at any moment */
static FILE *write_begin(const char *path, char *tmp, size_t size) {
    if (snprintf(tmp, size, "%s.tmp", path) >= (int)size) return NULL;
    return fopen(tmp, "w");
}

static bool write_end(FILE *f, const char *tmp, const char *path) {
    bool ok = !ferror(f) && fflush(f) == 0 && fsync(fileno(f)) == 0;

    ok = fclose(f) == 0 && ok;
    if (ok) ok = rename(tmp, path) == 0;
    if (!ok) unlink(tmp);
    return ok;
}

/* A line without its end; a longer one is dropped whole */
static bool next_line(FILE *f, char *line, size_t size) {
    while (fgets(line, (int)size, f)) {
        size_t n = strcspn(line, "\r\n");

        if (line[n] || feof(f)) {
            line[n] = '\0';
            return true;
        }
        for (int c = fgetc(f); c != '\n' && c != EOF;) c = fgetc(f);
    }
    return false;
}

/* ---- Settings ---- */

void ale_setup_default(ale_setup_t *s) {
    memset(s, 0, sizeof(*s));
    strcpy(s->nets, "HFL HFN");
    s->call_s  = 15;
    s->reply_s = 3;
    s->idle_s  = 360;
}

static void number(const char *text, int least, int most, int *out) {
    char *end;
    long  v = strtol(text, &end, 10);

    if (end != text && !*end && v >= least && v <= most) *out = (int)v;
}

bool ale_setup_read(ale_setup_t *s, const char *path) {
    FILE      *f = fopen(path, "r");
    char       line[160];
    ale_self_t self;
    int        on;

    if (!f) return false;
    while (next_line(f, line, sizeof(line))) {
        char *v = strchr(line, '=');

        if (!v || line[0] == '#') continue;
        *v++ = '\0';
        if (!strcmp(line, "address")) {
            if (!*v || ale_addr_type(v) == ALE_ADDR_PLAIN) snprintf(s->addr, sizeof(s->addr), "%s", v);
        } else if (!strcmp(line, "nets")) {
            if (strlen(v) < sizeof(s->nets) && ale_setup_nets(v, &self)) strcpy(s->nets, v);
        } else if (!strcmp(line, "call")) {
            number(v, 1, 60, &s->call_s);
        } else if (!strcmp(line, "reply")) {
            number(v, 0, 30, &s->reply_s);
        } else if (!strcmp(line, "idle")) {
            number(v, 0, 3600, &s->idle_s);
        } else if (!strcmp(line, "reports")) {
            on = s->reports;
            number(v, 0, 1, &on);
            s->reports = on;
        }
    }
    fclose(f);
    return true;
}

bool ale_setup_save(const ale_setup_t *s, const char *path) {
    char  tmp[256];
    FILE *f = write_begin(path, tmp, sizeof(tmp));

    if (!f) return false;
    fprintf(f, "# 2G ALE. address empty: made of the callsign. nets: NAME, or NAME:slot/slots. Times in seconds\n");
    fprintf(f, "address=%s\nnets=%s\ncall=%d\nreply=%d\nidle=%d\nreports=%d\n", s->addr, s->nets, s->call_s, s->reply_s,
            s->idle_s, s->reports);
    return write_end(f, tmp, path);
}

bool ale_setup_nets(const char *text, ale_self_t *self) {
    char  buf[sizeof(((ale_setup_t *)0)->nets)], *save = NULL;
    bool  ok = strlen(text) < sizeof(buf);

    self->nets = 0;
    snprintf(buf, sizeof(buf), "%s", text);
    for (char *w = strtok_r(buf, " ,", &save); w; w = strtok_r(NULL, " ,", &save)) {
        char *place = strchr(w, ':'), junk;
        int   slot = 1, slots = 3, got = 0;

        if (place) {
            *place++ = '\0';
            got = sscanf(place, "%d/%d%c", &slot, &slots, &junk);
        }
        if ((place && got != 1 && got != 2) || slot < 0 || slots < 1 || slots > 20 || slot > slots ||
            ale_addr_type(w) != ALE_ADDR_PLAIN || self->nets == ALE_NETS) {
            ok = false;
            continue;
        }
        strcpy(self->net[self->nets].name, w);
        self->net[self->nets].slot  = (uint8_t)slot;
        self->net[self->nets].slots = (uint8_t)slots;
        self->nets++;
    }
    return ok;
}

void ale_setup_cfg(const ale_setup_t *s, const char *callsign, bool listen, ale_cfg_t *cfg) {
    memset(cfg, 0, sizeof(*cfg));
    if (s->addr[0]) strcpy(cfg->self.addr, s->addr);
    else ale_addr_from_call(callsign, cfg->self.addr);
    if (ale_addr_type(cfg->self.addr) != ALE_ADDR_PLAIN) cfg->self.addr[0] = '\0';
    ale_setup_nets(s->nets, &cfg->self);
    cfg->call_ms = s->call_s * 1000;
    cfg->tune_ms = s->reply_s * 1000;
    cfg->idle_ms = s->idle_s * 1000;
    cfg->reports = s->reports;
    cfg->listen  = listen;
}

/* ---- Channels ---- */

#define R1  1
#define R2  2
#define R3  4
#define ALL (R1 | R2 | R3)

/* HFL is called on to talk, HFN to send texts and to make sounds. here: the regions it is listed for; scan: those the
 * page marks it as important to scan in. Three it lists for a country alone: Japan's 3527 is in the list of Region 3,
 * the USA's 3996 and 7296 in that of Region 2; 5371.5, for the USA and the UK, is not scanned in Region 1 until the
 * operator says so. Its 475.5 kHz the radios do not transmit on, and its channels over 60 MHz they do not have */
static const struct {
    int32_t     hz;
    const char *name;
    uint8_t     here, scan;
} hflink[] = {
    {1843000, "HFL", ALL, R1},
    {1909000, "HFL", R3, R3},
    {1996000, "HFL", R2, R2},
    {3527000, "HFN", R3, R3},
    {3596000, "HFN", ALL, ALL},
    {3600500, "HFL", R3, R3},
    {3791000, "HFL", R1 | R2, R1 | R2},
    {3996000, "HFL", R2, R2},
    {5354500, "HFL", ALL, ALL},
    {5357000, "HFL", ALL, ALL},
    {5371500, "HFL", R1 | R2, R2},
    {7049500, "HFL", ALL, 0},
    {7102000, "HFN", ALL, ALL},
    {7185000, "HFL", ALL, ALL},
    {7296000, "HFL", R2, R2},
    {10131000, "HFL", ALL, R3},
    {10145500, "HFN", ALL, ALL},
    {14109000, "HFN", ALL, ALL},
    {14346000, "HFL", ALL, ALL},
    {18106000, "HFN", ALL, ALL},
    {18117500, "HFL", ALL, ALL},
    {21096000, "HFN", ALL, 0},
    {21432500, "HFL", ALL, 0},
    {24926000, "HFN", ALL, 0},
    {24932000, "HFL", ALL, 0},
    {28146000, "HFN", ALL, ALL},
    {28312500, "HFL", ALL, ALL},
    {50162500, "HFL", ALL, 0},
};

int ale_chans_hflink(int region, ale_chan_t *out, int max) {
    uint8_t bit = region == 2 ? R2 : region == 3 ? R3 : R1;
    int     n = 0;

    for (size_t i = 0; i < sizeof(hflink) / sizeof(hflink[0]) && n < max; i++) {
        if (!(hflink[i].here & bit)) continue;
        out[n].hz   = hflink[i].hz;
        out[n].scan = hflink[i].scan & bit;
        snprintf(out[n++].name, ALE_NAME_LEN, "%s", hflink[i].name);
    }
    return n;
}

int ale_chans_add(ale_chan_t *c, int *n, int max, int32_t hz, const char *name) {
    int i = 0;

    while (i < *n && c[i].hz < hz) i++;
    if (i < *n && c[i].hz == hz) return i;
    if (*n >= max) return -1;
    memmove(c + i + 1, c + i, sizeof(*c) * (size_t)(*n - i));
    c[i].hz   = hz;
    c[i].scan = true;
    snprintf(c[i].name, sizeof(c[i].name), "%s", name);
    (*n)++;
    return i;
}

void ale_chans_remove(ale_chan_t *c, int *n, int i) {
    if (i < 0 || i >= *n) return;
    (*n)--;
    memmove(c + i, c + i + 1, sizeof(*c) * (size_t)(*n - i));
}

int ale_chans_nearest(const ale_chan_t *c, int n, int32_t hz) {
    int best = -1;

    for (int i = 0; i < n; i++)
        if (best < 0 || abs(c[i].hz - hz) < abs(c[best].hz - hz)) best = i;
    return best;
}

/* "7185.0 scan HFL", "7185.0 - my own": the dial in kHz, whether the scan stops there, the name */
int ale_chans_read(const char *path, ale_chan_t *out, int max) {
    FILE *f = fopen(path, "r");
    char  line[160];
    int   n = 0;

    if (!f) return 0;
    while (next_line(f, line, sizeof(line))) {
        char   what[8], name[ALE_NAME_LEN] = "";
        double khz;
        int    at;

        if (line[0] == '#' || sscanf(line, "%lf %7s %11[^\n]", &khz, what, name) < 2) continue;
        if (!(khz >= 100.0 && khz <= 2000000.0) || (strcmp(what, "scan") && strcmp(what, "-"))) continue;
        at = ale_chans_add(out, &n, max, (int32_t)(khz * 1000.0 + 0.5), name);
        if (at >= 0) out[at].scan = what[0] == 's';
    }
    fclose(f);
    return n;
}

bool ale_chans_save(const char *path, const ale_chan_t *c, int n) {
    char  tmp[256];
    FILE *f = write_begin(path, tmp, sizeof(tmp));

    if (!f) return false;
    fprintf(f, "# 2G ALE channels: the dial in kHz (USB), scan or -, a name. Delete the file for HFLink's\n");
    for (int i = 0; i < n; i++)
        fprintf(f, "%d.%03d %s %s\n", (int)(c[i].hz / 1000), (int)(c[i].hz % 1000), c[i].scan ? "scan" : "-", c[i].name);
    return write_end(f, tmp, path);
}
