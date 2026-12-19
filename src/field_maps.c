/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI - Field Ops' offline maps (field_maps.h)
 */

#include "field_maps.h"

#include "cJSON.h"

#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#define PROGRESS    FIELD_MAPS_DIR "/.maps.progress"
#define PAUSE_PATH  FIELD_MAPS_DIR "/.maps.pause"
#define TX_PATH     FIELD_MAPS_DIR "/.maps.tx"
#define LOCK_PATH   FIELD_MAPS_DIR "/.maps.lock"
#define SOURCES     BOARD_SHARE "/field/maps_sources.json"
#ifndef X6100_SBIN      /* the PC build: the helpers from the tree */
#define X6100_SBIN  "/usr/sbin"
#endif

const char *field_maps_cmd(void) {
    const char *c = getenv("X6100_MAPS");
    return c && *c ? c : X6100_SBIN "/x6100-maps";
}

const char *field_maps_shell(void) {
    static char s[512];
    snprintf(s, sizeof(s), "X6100_FIELD_DIR='%s' X6100_MAPS_SOURCES='%s' '%s'", FIELD_MAPS_DIR, SOURCES, field_maps_cmd());
    return s;
}

/* x6100-maps holds the lock while it downloads: taken here, nothing runs */
bool field_maps_running(void) {
    int fd = open(LOCK_PATH, O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        return false;
    bool held = flock(fd, LOCK_SH | LOCK_NB) != 0;
    close(fd);
    return held;
}

static void copy_str(char *dst, size_t n, const cJSON *o, const char *key) {
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, key);
    snprintf(dst, n, "%s", cJSON_IsString(v) ? v->valuestring : "");
}

static double num(const cJSON *o, const char *key) {
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, key);
    return cJSON_IsNumber(v) ? v->valuedouble : 0;
}

bool field_maps_read(field_maps_progress_t *p) {
    char  line[1024];
    FILE *f = fopen(PROGRESS, "r");

    memset(p, 0, sizeof(*p));
    p->running = field_maps_running();
    if (!f)
        return false;
    bool got = fgets(line, sizeof(line), f) != NULL;
    fclose(f);
    cJSON *o = got ? cJSON_Parse(line) : NULL;
    if (!o)
        return false;
    copy_str(p->state, sizeof(p->state), o, "state");
    copy_str(p->zone, sizeof(p->zone), o, "zone");
    copy_str(p->name, sizeof(p->name), o, "name");
    copy_str(p->source, sizeof(p->source), o, "source");
    copy_str(p->why, sizeof(p->why), o, "why");
    p->done   = (int)num(o, "done");
    p->total  = (int)num(o, "total");
    p->have   = (int)num(o, "have");
    p->none   = (int)num(o, "none");
    p->left_s = (int)num(o, "left_s");
    p->bytes  = (long long)num(o, "bytes");
    p->rate   = (float)num(o, "rate");
    p->tx     = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "tx"));
    cJSON_Delete(o);
    /* a run that died (power off, killed) left "run": it is stopped */
    if (!p->running && (!strcmp(p->state, "run") || !strcmp(p->state, "pause") || !strcmp(p->state, "wait")
                        || !strcmp(p->state, "prep")))
        snprintf(p->state, sizeof(p->state), "stopped");
    return true;
}

/* x6100-maps on its own: a session of its own, its output nowhere, not the GUI's child (double fork), so that it goes
 * on whatever the GUI does and leaves no zombie */
static bool spawn(char *const argv[]) {
    pid_t pid = fork();

    if (pid < 0)
        return false;
    if (pid == 0) {
        if (fork() != 0)
            _exit(0);
        setsid();
        int fd = open("/dev/null", O_RDWR);
        if (fd >= 0) {
            dup2(fd, 0);
            dup2(fd, 1);
            dup2(fd, 2);
            if (fd > 2) close(fd);
        }
        setenv("X6100_FIELD_DIR", FIELD_MAPS_DIR, 1);
        setenv("X6100_MAPS_SOURCES", SOURCES, 1);
        execvp(argv[0], argv);
        _exit(127);
    }
    waitpid(pid, NULL, 0);
    return true;
}

bool field_maps_get(double lat, double lon, int km, const char *detail) {
    char la[24], lo[24], k[8], d[16];

    if (field_maps_running())
        return false;
    unlink(PAUSE_PATH);
    unlink(TX_PATH);
    snprintf(la, sizeof(la), "%.5f", lat);
    snprintf(lo, sizeof(lo), "%.5f", lon);
    snprintf(k, sizeof(k), "%d", km);
    snprintf(d, sizeof(d), "%s", detail);
    char *argv[] = {(char *)field_maps_cmd(), "get", la, lo, "--km", k, "--detail", d, NULL};
    return spawn(argv);
}

bool field_maps_update(const char *zone) {
    char z[48];

    if (field_maps_running())
        return false;
    unlink(PAUSE_PATH);
    unlink(TX_PATH);
    snprintf(z, sizeof(z), "%s", zone);
    char *argv[] = {(char *)field_maps_cmd(), "update", z, NULL};
    return spawn(argv);
}

static void touch(const char *path, bool on) {
    if (on) {
        int fd = open(path, O_WRONLY | O_CREAT | O_CLOEXEC, 0644);
        if (fd >= 0) close(fd);
    } else {
        unlink(path);
    }
}

void field_maps_pause(bool on) {
    touch(PAUSE_PATH, on);
}

bool field_maps_paused(void) {
    return access(PAUSE_PATH, F_OK) == 0;
}

void field_maps_stop(void) {
    char  line[1024];
    FILE *f = fopen(PROGRESS, "r");

    if (!f)
        return;
    bool got = fgets(line, sizeof(line), f) != NULL;
    fclose(f);
    cJSON *o = got ? cJSON_Parse(line) : NULL;
    int    pid = o ? (int)num(o, "pid") : 0;
    cJSON_Delete(o);
    if (pid > 1 && field_maps_running())
        kill(pid, SIGTERM);
    unlink(PAUSE_PATH);
}

/* Only while a download runs: the card is not written at each PTT otherwise */
void field_maps_tx(bool tx) {
    static bool marked;

    if (tx && !field_maps_running())
        return;
    if (!tx && !marked)
        return;
    touch(TX_PATH, tx);
    marked = tx;
}
