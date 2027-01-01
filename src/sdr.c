/*
 * SPDX-License-Identifier: LGPL-2.1-or-later
 * The operator's receivers and their dial. No connection on startup, even after a power cut.
 */
#include "sdr.h"
#include "board.h"
#include "radio.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#define DIR_SDR BOARD_DATA "/sdr"
#define LIST DIR_SDR "/receivers.conf"
#define ADDED_MARKER "# Added receivers\n"

const char *const sdr_kind_name[] = {"KiwiSDR", "Web-888", "UberSDR", "OpenWebRX", "WebSDR"};
static const sdr_entry_t presets[] = {
    {SDR_UBER, "TEL", "https://on6ure-tel.tunnel.ubersdr.org/", "", ""},
    {SDR_UBER, "BTL", "https://on6ure-btl.tunnel.ubersdr.org/", "", ""},
};
enum { PRESET_COUNT = sizeof(presets) / sizeof(*presets) };
static sdr_entry_t entries[SDR_MAX + 1] = {{.name = "Radio"}};
static int count, preset_count, selected;
static int32_t frequency;
static char modulation[8];

int sdr_count(void) { return count; }
bool sdr_configured(void) { return selected || count > preset_count; }
int sdr_selected(void) { return selected; }
int32_t sdr_frequency(void) { return frequency; }
const char *sdr_mode(void) { return modulation; }

const sdr_entry_t *sdr_entry(int index) {
    return index >= 0 && index <= count ? &entries[index] : NULL;
}

static bool valid(const sdr_entry_t *e) {
    const char *host = e->url;
    if (!strncasecmp(host, "https://", 8)) host += 8;
    else if (!strncasecmp(host, "http://", 7)) host += 7;
    else return false;
    return (unsigned)e->kind < SDR_KINDS && *host && *host != '/' && *e->name &&
           !strpbrk(host, " \t\r\n@?#") && !strpbrk(e->name, "\t\r\n") &&
           !strpbrk(e->password, "\t\r\n") && !strpbrk(e->call, "\t\r\n");
}

/* One tab-separated record per receiver. An empty file is a saved empty list. */
void sdr_load(void) {
    FILE *f = fopen(LIST, "r");
    count = preset_count = 0;
    if (!f) {
        if (errno == ENOENT) {
            memcpy(entries + 1, presets, sizeof(presets));
            count = preset_count = PRESET_COUNT;
        }
        return;
    }
    /* Older lists have no marker. Add SDR appends, so the surviving
     * presets always come first, in their original order. */
    int next_preset = 0;
    char line[512];
    while (count < SDR_MAX && fgets(line, sizeof(line), f)) {
        if (!strcmp(line, ADDED_MARKER)) {
            next_preset = PRESET_COUNT;
            continue;
        }
        sdr_entry_t e = {0};
        char *p = line, *kind = strsep(&p, "\t");
        if (!p || !strchr(p, '\n')) continue;
        for (e.kind = 0; e.kind < SDR_KINDS; e.kind++)
            if (!strcmp(kind, sdr_kind_name[e.kind])) break;
        char *fields[] = {e.name, e.url, e.password, e.call};
        const size_t caps[] = {sizeof(e.name), sizeof(e.url), sizeof(e.password), sizeof(e.call)};
        int i;
        for (i = 0; i < 4; i++) {
            char *value = strsep(&p, i == 3 ? "\n" : "\t");
            if (!value || strlen(value) >= caps[i]) break;
            strcpy(fields[i], value);
        }
        if (i != 4 || !valid(&e)) continue;
        entries[++count] = e;
        while (next_preset < PRESET_COUNT) {
            const sdr_entry_t *preset = &presets[next_preset++];
            if (e.kind == preset->kind && !strcmp(e.name, preset->name) && !strcmp(e.url, preset->url) &&
                !*e.password && !*e.call) {
                preset_count++;
                break;
            }
        }
    }
    fclose(f);
}

/* As for repeater.conf, keep the whole directory private, including the replacement file. */
static bool save(int skip) {
    if (mkdir(DIR_SDR, 0700) && errno != EEXIST) return false;
    int fd = open(LIST ".tmp", O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW | O_CLOEXEC, 0600);
    if (fd < 0) return false;
    FILE *f = fdopen(fd, "w");
    if (!f) {
        close(fd);
        return false;
    }
    bool added = false;
    for (int i = 1; i <= count; i++) {
        if (i == skip) continue;
        if (!added && i > preset_count) {
            fputs(ADDED_MARKER, f);  /* An operator can add an exact copy of a preset. */
            added = true;
        }
        const sdr_entry_t *e = &entries[i];
        fprintf(f, "%s\t%s\t%s\t%s\t%s\n", sdr_kind_name[e->kind], e->name, e->url, e->password, e->call);
    }
    bool ok = !ferror(f) && !fflush(f) && !fsync(fd);
    if (!fclose(f) && ok && !rename(LIST ".tmp", LIST)) return true;
    unlink(LIST ".tmp");
    return false;
}

bool sdr_add(const sdr_entry_t *e) {
    if (count == SDR_MAX || !valid(e)) return false;
    entries[++count] = *e;
    if (save(0)) return true;
    memset(&entries[count--], 0, sizeof(*e));
    return false;
}

bool sdr_delete(int index) {
    if (index <= 0 || index > count || !save(index)) return false;
    if (index <= preset_count) preset_count--;
    if (selected == index) sdr_select(0, 0, NULL);
    if (selected > index) selected--;
    memmove(entries + index, entries + index + 1, (count - index) * sizeof(*entries));
    memset(&entries[count--], 0, sizeof(*entries));
    return true;
}

bool sdr_select(int index, int32_t initial_hz, const char *mode) {
    if (!sdr_entry(index) || (index && (!mode || initial_hz < 1))) return false;
    if (!index && !selected) return true;
    if (index && !selected) {
        if (!radio_listen_only(RADIO_WEB_SDR, true)) return false;
        frequency = initial_hz;
        snprintf(modulation, sizeof(modulation), "%s", mode);
    }
    if (selected) sdr_stop();
    selected = index;
    if (!index) {
        radio_listen_only(RADIO_WEB_SDR, false);
        return true;
    }
    if (sdr_start(&entries[index], frequency, modulation)) return true;
    selected = 0;
    radio_listen_only(RADIO_WEB_SDR, false);
    return false;
}

void sdr_tune(int32_t hz, const char *mode) {
    if (!selected || hz < 1) return;
    frequency = hz;
    if (mode) snprintf(modulation, sizeof(modulation), "%s", mode);
    sdr_send(frequency, modulation);
}

bool sdr_turn(int diff, int step) {
    if (!selected) return false;
    int64_t hz = frequency + (int64_t)diff * step;
    if (hz > 0 && hz <= INT32_MAX) sdr_tune(hz, NULL);
    return true;
}
