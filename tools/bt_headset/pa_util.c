/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - PulseAudio's small helpers that hfp_test.c's two files call, doing what PulseAudio's do.
 */

#include <pulse/xmalloc.h>
#include <pulsecore/core-error.h>
#include <pulsecore/core-util.h>
#include <pulsecore/log.h>

#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

ssize_t pa_read(int fd, void *buf, size_t count, int *type) {
    (void)type;
    return read(fd, buf, count);
}

ssize_t pa_write(int fd, const void *buf, size_t count, int *type) {
    (void)type;
    return write(fd, buf, count);
}

const char *pa_split_in_place(const char *c, const char *delimiters, size_t *n, const char **state) {
    const char *current = *state ? *state : c;

    if (!*current) return NULL;
    *n     = strcspn(current, delimiters);
    *state = current + *n;
    if (**state) (*state)++;
    return current;
}

bool pa_startswith(const char *s, const char *pfx) {
    return strncmp(s, pfx, strlen(pfx)) == 0;
}

size_t pa_vsnprintf(char *str, size_t size, const char *format, va_list ap) {
    int n = vsnprintf(str, size, format, ap);

    return n < 0 ? 0 : (size_t)n >= size ? size - 1 : (size_t)n;
}

size_t pa_snprintf(char *str, size_t size, const char *format, ...) {
    va_list ap;
    size_t  n;

    va_start(ap, format);
    n = pa_vsnprintf(str, size, format, ap);
    va_end(ap);
    return n;
}

char *pa_sprintf_malloc(const char *format, ...) {
    va_list ap;
    char   *s = NULL;

    va_start(ap, format);
    if (vasprintf(&s, format, ap) < 0) abort();
    va_end(ap);
    return s;
}

void *pa_xmalloc0(size_t l) {
    void *p = calloc(1, l);

    if (!p) abort();
    return p;
}

void pa_xfree(void *p) {
    free(p);
}

const char *pa_cstrerror(int errnum) {
    return strerror(errnum);
}

/* HFP_LOG=1: what PulseAudio would log */
void pa_log_level_meta(pa_log_level_t level, const char *file, int line, const char *func, const char *format, ...) {
    va_list ap;

    (void)level; (void)file;
    if (!getenv("HFP_LOG")) return;
    va_start(ap, format);
    fprintf(stderr, "  %s:%d ", func, line);
    vfprintf(stderr, format, ap);
    fputc('\n', stderr);
    va_end(ap);
}
