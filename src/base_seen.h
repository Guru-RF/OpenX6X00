/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - the base firmware's version as the base last reported it, kept for the next start's boot logo
 *  (bootanim/boot_ver.c), which is on the screen before anything asks the base.
 *
 *  The GUI keeps it at each start, once it has read it (radio.c). base_flash (tools/base_update/base_flash.c) removes
 *  it before it writes a base, whoever started it: from then on the base does not run that version any more. It keeps
 *  the new one when the base reports it after the write; if it does not, no version is known until the GUI's next
 *  start has read it. One line, the text as the base sends it; no file: not known.
 *
 *  On the system partition, as the settings' last good copy (params/db.c): ext4 with its journal, where a file renamed
 *  into place is whole after a power cut, and the base ends a write by switching the radio off. All of it in this
 *  header: base_flash.c is built on its own too, without the GUI's files (tools/base_update/build.sh).
 *
 *  Copyright (c) 2026 RF.Guru
 */

#pragma once

#include <fcntl.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#ifndef BASE_SEEN                   /* a test's own */
#define BASE_SEEN       "/var/lib/x6100/base_version"
#endif
#define BASE_SEEN_MAX   64          /* a text with its end; an X6100's: "V1.1.8 Sep 15 2024,15:22:37" */

/* What of text is printable, from its start, as far as it fits. False, and out empty, when there is no figure in it */
static inline bool base_seen_text(const char *text, char *out, size_t size) {
    size_t n = 0;

    while (n + 1 < size && text[n] >= ' ' && text[n] < 0x7f) {
        out[n] = text[n];
        n++;
    }
    out[n] = '\0';
    if (!strpbrk(out, "0123456789")) out[0] = '\0';
    return out[0] != '\0';
}

/* The base's version as last reported, into out. False, and out empty: not known */
static inline bool base_seen_read(const char *path, char *out, size_t size) {
    char  line[BASE_SEEN_MAX + 1] = "";
    FILE *f = fopen(path, "r");

    if (f) {
        if (!fgets(line, sizeof(line), f)) line[0] = '\0';
        fclose(f);
    }
    return base_seen_text(line, out, size);
}

/* The folder's entries on the card, not only in memory: a power cut may come at any time */
static inline void base_seen_sync(const char *path) {
    char  dir[256];
    char *end;
    int   fd;

    snprintf(dir, sizeof(dir), "%s", path);
    if (!(end = strrchr(dir, '/'))) return;
    *end = '\0';
    if ((fd = open(dir, O_RDONLY)) >= 0) {
        fsync(fd);
        close(fd);
    }
}

/* Not known from now on */
static inline void base_seen_forget(const char *path) {
    if (unlink(path) == 0) base_seen_sync(path);
}

/* The base reported text: kept. Nothing is written when it is kept already, or when there is no version in it. When
 * it can't be written the one before goes as well: not known, rather than an old one */
static inline void base_seen_save(const char *path, const char *text) {
    char  now[BASE_SEEN_MAX], was[BASE_SEEN_MAX], tmp[256];
    char *end;
    FILE *f;
    bool  ok;

    if (!base_seen_text(text, now, sizeof(now))) return;
    if (base_seen_read(path, was, sizeof(was)) && !strcmp(was, now)) return;
    snprintf(tmp, sizeof(tmp), "%s", path);
    if ((end = strrchr(tmp, '/'))) {            /* its folder, on a card that has none yet */
        *end = '\0';
        mkdir(tmp, 0755);
    }
    snprintf(tmp, sizeof(tmp), "%s.part", path);
    f  = fopen(tmp, "w");
    ok = f && fprintf(f, "%s\n", now) > 0 && fflush(f) == 0 && fsync(fileno(f)) == 0;
    if (f && fclose(f) != 0) ok = false;
    if (ok && rename(tmp, path) == 0) {
        base_seen_sync(path);
    } else {
        unlink(tmp);
        base_seen_forget(path);
    }
}
