/*
 * SPDX-License-Identifier: LGPL-2.1-or-later
 * Host driver for the production day/activation log writer. Runs in a private field directory.
 * The two crash points model the process dying before the log write or before its WRL receipt.
 */
#define _GNU_SOURCE
#include "field/flog.h"
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static const char *failure;
static const char *path = "logs/20260805.adi";
FILE *__real_fopen(const char *, const char *);
ssize_t __real_write(int, const void *, size_t);

FILE *__wrap_fopen(const char *name, const char *mode) {
    if (!strcmp(failure, "before-log") && !strcmp(path, name) && !strcmp(mode, "a"))
        _exit(63);
    return __real_fopen(name, mode);
}

ssize_t __wrap_write(int fd, const void *buf, size_t n) {
    if (!strcmp(failure, "before-receipt") && n > 11 && !memcmp(buf, "\n{\"commit\":", 11))
        _exit(64);
    return __real_write(fd, buf, n);
}

int main(int argc, char **argv) {
    char qrz[40], wrl[40];
    field_qso_t q = {.t = 1785930900, .call = "T3STAA", .freq_hz = 14080000, .mode = "FT4",
                     .rst_s = "-07", .rst_r = "+02", .name = "Q \"É\"", .comment = "test <eor>"};
    field_station_t st = {.call = "T3STBB", .grid = "AA00aa", .prog = 'P', .ref = "US-9999"};
    if (argc != 2)
        return 2;
    failure = argv[1];
    const char *outbox = field_upload_gen("qrz_auto.conf", qrz, sizeof(qrz)) ? "qrz.outbox" : NULL;
    if (field_upload_gen("wrl_auto.conf", wrl, sizeof(wrl))) {
        bool receipt;
        if (!field_log_add_wrl(path, &q, &st, outbox, qrz, "./wrl.outbox", wrl, &receipt))
            return 1;
        return receipt ? 0 : 65;
    }
    return !field_log_add_upload(path, &q, &st, outbox, qrz);
}
