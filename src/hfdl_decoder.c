/* SPDX-License-Identifier: LGPL-2.1-or-later */
#include "hfdl_decoder.h"

#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

extern char          **environ;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static int             fd   = -1;
static pid_t           child;
static char            buf[32768];
static size_t          used;

void hfdl_stop(void) {
    pthread_mutex_lock(&lock);
    if (fd >= 0)
        close(fd);
    fd = -1;
    pthread_mutex_unlock(&lock);
    if (child > 0) {
        /* No files to flush. Don't wait for the decoder's input thread and
         * its one-second shutdown loop on every channel change. */
        kill(child, SIGKILL);
        while (waitpid(child, NULL, 0) < 0 && errno == EINTR) {
        }
        child = 0;
    }
    used = 0;
}

bool hfdl_start(const char *program, int hz) {
    hfdl_stop();
    if (hz <= 0 || hz % 1000)
        return false;
    char khz[16], rate[16];
    snprintf(khz, sizeof(khz), "%d", hz / 1000);
    snprintf(rate, sizeof(rate), "%d", HFDL_RATE);
    char *args[] = {(char *)program,
                    "--iq-file",
                    "-",
                    "--sample-format",
                    "CF32",
                    "--sample-rate",
                    rate,
                    "--read-buffer-size",
                    "8192",
                    "--centerfreq",
                    khz,
                    "--output",
                    "decoded:json:file:path=-",
                    khz,
                    NULL};

    int sv[2];
    if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, sv))
        return false;
    posix_spawn_file_actions_t actions;
    int                        err = posix_spawn_file_actions_init(&actions);
    if (!err) {
        err = posix_spawn_file_actions_adddup2(&actions, sv[1], STDIN_FILENO);
        if (!err)
            err = posix_spawn_file_actions_adddup2(&actions, sv[1], STDOUT_FILENO);
        if (!err)
            err = posix_spawn(&child, program, &actions, NULL, args, environ);
        posix_spawn_file_actions_destroy(&actions);
    }
    close(sv[1]);
    if (err) {
        child = 0;
        close(sv[0]);
        return false;
    }
    pthread_mutex_lock(&lock);
    fd = sv[0];
    pthread_mutex_unlock(&lock);
    return true;
}

/* USB puts the wanted signal at +1440 Hz. Send real audio as I with Q zero.
 * dumphfdl shifts by +1440 from the dial itself and filters out the mirror. */
size_t hfdl_feed(const float *samples, size_t count) {
    float  iq[512][2] = {0};
    size_t sent       = 0;
    pthread_mutex_lock(&lock);
    while (fd >= 0 && sent < count) {
        size_t n = count - sent;
        if (n > 512)
            n = 512;
        for (size_t i = 0; i < n; i++)
            iq[i][0] = samples[sent + i];
        ssize_t bytes = send(fd, iq, n * sizeof(*iq), MSG_DONTWAIT | MSG_NOSIGNAL);
        if (bytes < 0 && errno == EINTR)
            continue;
        if (bytes <= 0)
            break;
        if (bytes % sizeof(*iq)) {
            shutdown(fd, SHUT_RDWR); /* a partial float pair would misalign all subsequent samples */
            break;
        }
        sent += bytes / sizeof(*iq);
    }
    pthread_mutex_unlock(&lock);
    return sent;
}

bool hfdl_read(void (*line)(const char *)) {
    char chunk[4096];
    for (int i = 0; i < 8; i++) {
        ssize_t n = recv(fd, chunk, sizeof(chunk), MSG_DONTWAIT);
        if (n < 0)
            return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR;
        if (!n)
            return false;
        for (ssize_t j = 0; j < n; j++) {
            if (chunk[j] == '\n') {
                if (used && used < sizeof(buf)) {
                    buf[used] = 0;
                    line(buf);
                }
                used = 0;
            } else if (used < sizeof(buf)) {
                buf[used++] = chunk[j]; /* oversize: discard through the next newline */
            }
        }
    }
    return true;
}
