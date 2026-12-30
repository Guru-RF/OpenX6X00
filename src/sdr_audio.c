/*
 * SPDX-License-Identifier: LGPL-2.1-or-later
 * One receive-only helper. A private socket carries the connection details once, then dial
 * changes out and blocks of mono PCM back. No receiver text goes to a log or to the screen.
 */
#include "sdr.h"
#include "audio.h"
#include "radio.h"

#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <spawn.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>
#include <errno.h>

#ifndef X6100_SBIN
#define X6100_SBIN "/usr/sbin"
#endif

extern char **environ;
static int fd;
static pthread_t thread;
static atomic_bool running;
static _Atomic sdr_status_t status;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t stopped = PTHREAD_COND_INITIALIZER;
static char pending[32];

sdr_status_t sdr_status(void) { return atomic_load(&status); }
static bool playing(void) {
    return atomic_load(&running) && radio_get_state() == RADIO_RX && !radio_get_ptt() && !radio_get_modem();
}

void sdr_send(int32_t hz, const char *mode) {
    pthread_mutex_lock(&lock);
    snprintf(pending, sizeof(pending), "%d %s", hz, mode);
    pthread_mutex_unlock(&lock);
}

/* Interpolate between adjacent samples, carrying the fraction across packets. */
static bool play(int rate, int16_t *pcm, size_t n) {
    static int last, phase;
    int16_t out[1024];
    int used = 0;
    if (!n) {
        last = phase = 0;
        return true;
    }
    for (size_t i = 0; i < n; i++) {
        while (phase < AUDIO_PLAY_RATE) {
            out[used++] = (last * (AUDIO_PLAY_RATE - phase) + pcm[i] * phase) / AUDIO_PLAY_RATE;
            phase += rate;
            if (used == 1024) {
                if (audio_listen_play(AUDIO_USER_SDR, out, used, playing, 2000)) return false;
                used = 0;
            }
        }
        phase -= AUDIO_PLAY_RATE;
        last = pcm[i];
    }
    return !used || !audio_listen_play(AUDIO_USER_SDR, out, used, playing, 2000);
}

static pid_t child;

static void finish(void) {
    close(fd);
    kill(child, SIGKILL);   /* a helper in DNS or a TLS handshake may not see the socket close */
    while (waitpid(child, NULL, 0) < 0 && errno == EINTR) {}
}

static void *listen_thread(void *arg) {
    struct pollfd p = {.fd = fd, .events = POLLIN};
    int16_t block[4097];
    sdr_status_t end = SDR_FAILED;

    (void)arg;
    audio_listen_begin(AUDIO_USER_SDR);
    play(0, NULL, 0);
    if (audio_listen_open(AUDIO_USER_SDR) >= 0) {
        while (playing()) {
            pthread_mutex_lock(&lock);
            if (*pending && send(fd, pending, strlen(pending), MSG_DONTWAIT | MSG_NOSIGNAL) >= 0) *pending = 0;
            pthread_mutex_unlock(&lock);
            int ready = poll(&p, 1, 50);
            if (!ready || (ready < 0 && errno == EINTR)) continue;
            if (ready < 0) break;
            ssize_t n = recv(fd, block, sizeof(block), 0);
            if (n == 1) {
                end = *(char *)block == 'P' ? SDR_REFUSED : SDR_OUTSIDE;
                break;
            }
            if (n < 4 || n % 2) break;
            int rate = (uint16_t)block[0];
            if (rate < 4000 || rate > 50000) break;
            atomic_store(&status, SDR_PLAYING);
            if (!play(rate, block + 1, n / 2 - 1)) break;
        }
    }
    atomic_store(&status, end);
    finish();
    /* A lost connection must not sound like the station still being there on the remote frequency. */
    pthread_mutex_lock(&lock);
    while (atomic_load(&running)) pthread_cond_wait(&stopped, &lock);
    pthread_mutex_unlock(&lock);
    audio_listen_end(AUDIO_USER_SDR);
    return NULL;
}

void sdr_stop(void) {
    pthread_mutex_lock(&lock);
    atomic_store(&running, false);
    pthread_cond_signal(&stopped);
    pthread_mutex_unlock(&lock);
    pthread_join(thread, NULL);
}

bool sdr_start(const sdr_entry_t *entry, int32_t hz, const char *mode) {
    int pair[2];
    char *args[] = {X6100_SBIN "/x6100-sdr", NULL};
    posix_spawn_file_actions_t actions;
    if (socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, pair)) return false;
    fd = pair[0];
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_adddup2(&actions, pair[1], STDIN_FILENO);
    posix_spawn_file_actions_addopen(&actions, STDERR_FILENO, "/dev/null", O_WRONLY, 0);
    int err = posix_spawn(&child, args[0], &actions, NULL, args, environ);
    posix_spawn_file_actions_destroy(&actions);
    close(pair[1]);
    if (err) {
        close(fd);
        return false;
    }
    char init[512];
    int len = snprintf(init, sizeof(init), "%s\t%s\t%s\t%s\t%d\t%s", sdr_kind_name[entry->kind],
                       entry->url, entry->password, entry->call, hz, mode);
    *pending = 0;
    atomic_store(&status, SDR_CONNECTING);
    atomic_store(&running, true);
    if (len < 0 || (size_t)len >= sizeof(init) || send(fd, init, len, MSG_NOSIGNAL) != len ||
        pthread_create(&thread, NULL, listen_thread, NULL)) {
        atomic_store(&running, false);
        finish();
        return false;
    }
    return true;
}
