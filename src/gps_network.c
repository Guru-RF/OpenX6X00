/*
 * SPDX-License-Identifier: LGPL-2.1-or-later
 *
 * Phone GPS over TCP. Read NMEA here, outside gpsd: gpsd also publishes time to ntpd.
 */
#include "gps_network.h"
#include "default_gateway.h"

#include <ctype.h>
#include <errno.h>
#include <poll.h>
#include <pthread.h>
#include <stdint.h>
#include <string.h>
#include <sys/eventfd.h>
#include <unistd.h>

#ifndef GPS_NETWORK_RETRY_MS
#define GPS_NETWORK_RETRY_MS 3000
#endif
#define IDLE_MS 10000

static int       port = 50000;
static int       stop_fd = -1;
static pthread_t reader;

/* ddmm.mmmm or dddmm.mmmm. Read digits directly, independent of the decimal locale. */
static bool coordinate(const char *s, const char *hemi, bool lat, double *out) {
    int value = 0, limit = lat ? 90 : 180;

    if (!*hemi || hemi[1] || !strchr(lat ? "NS" : "EW", *hemi))
        return false;
    for (int i = 0; i < (lat ? 4 : 5); i++) {
        if (!isdigit((unsigned char)*s))
            return false;
        value = value * 10 + *s++ - '0';
    }
    double minutes = value % 100;
    if (*s == '.' && isdigit((unsigned char)s[1])) {
        s++;
        for (double place = 0.1; isdigit((unsigned char)*s); place *= 0.1)
            minutes += (*s++ - '0') * place;
    }
    int degrees = value / 100;
    if (*s || minutes >= 60 || degrees > limit || (degrees == limit && minutes != 0))
        return false;
    *out = (degrees + minutes / 60) * (*hemi == 'S' || *hemi == 'W' ? -1 : 1);
    return true;
}

/* Phone apps may omit the checksum. When present it covers everything between $ and *. */
static void sentence(char *s) {
    if (*s++ != '$')
        return;
    char *star = strchr(s, '*');
    if (star) {
        unsigned sum = 0, given;
        if (strlen(star + 1) != 2 || !isxdigit((unsigned char)star[1]) || !isxdigit((unsigned char)star[2]))
            return;
        for (char *p = s; p < star; p++)
            sum ^= (unsigned char)*p;
        if (sscanf(star + 1, "%x", &given) != 1 || sum != given)
            return;
        *star = 0;
    }

    char *f[7];
    for (int i = 0; i < 7; i++) {
        if (!(f[i] = strsep(&s, ",")))
            return;
    }
    if (strlen(f[0]) != 5 || f[0][0] != 'G')
        return;

    int i;
    if (!strcmp(f[0] + 2, "GGA")) {
        if (!strcmp(f[6], "0")) {
            gps_network_report(false, 0, 0);
            return;
        }
        if (strlen(f[6]) != 1 || !strchr("12345", *f[6]))
            return;
        i = 2;
    } else if (!strcmp(f[0] + 2, "RMC")) {
        if (!strcmp(f[2], "V")) {
            gps_network_report(false, 0, 0);
            return;
        }
        if (strcmp(f[2], "A"))
            return;
        i = 3;
    } else {
        return;
    }
    double lat, lon;
    if (coordinate(f[i], f[i + 1], true, &lat) && coordinate(f[i + 2], f[i + 3], false, &lon))
        gps_network_report(true, lat, lon);
}

/* Off or a port change interrupts connect, receive and the pause between tries. */
static bool wait_for(int fd, short events, int ms) {
    struct pollfd p[] = {{stop_fd, POLLIN, 0}, {fd, events, 0}};
    int n;

    do {
        n = poll(p, 2, ms);
    } while (n < 0 && errno == EINTR);
    if (fd < 0)
        return n == 0;  /* retry delay elapsed */
    return n > 0 && !p[0].revents && (p[1].revents & events);
}

static void receive(int fd, struct sockaddr_in *to) {
    if (connect(fd, (struct sockaddr *)to, sizeof(*to)) < 0) {
        int error;
        socklen_t len = sizeof(error);
        if (errno != EINPROGRESS || !wait_for(fd, POLLOUT, GPS_NETWORK_RETRY_MS) ||
            getsockopt(fd, SOL_SOCKET, SO_ERROR, &error, &len) || error)
            return;
    }

    char buf[512], line[160];
    size_t used = 0;
    while (wait_for(fd, POLLIN, IDLE_MS)) {
        ssize_t n = recv(fd, buf, sizeof(buf), 0);
        if (n <= 0)
            return;
        for (ssize_t i = 0; i < n; i++) {
            char c = buf[i];
            if (c == '\r' || c == '\n') {
                if (used && used < sizeof(line)) {
                    line[used] = 0;
                    sentence(line);
                }
                used = 0;
            } else if (c < ' ' || c > '~') {
                used = sizeof(line);   /* discard this line */
            } else if (used < sizeof(line)) {
                line[used++] = c;
            }
        }
    }
}

static void *network_thread(void *arg) {
    struct sockaddr_in to = {.sin_family = AF_INET, .sin_port = htons(port)};

    (void)arg;
    do {
        if (default_gateway(&to.sin_addr)) {
            int fd = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
            if (fd >= 0) {
                receive(fd, &to);
                close(fd);
                gps_network_report(false, 0, 0);
            }
        }
    } while (wait_for(-1, 0, GPS_NETWORK_RETRY_MS));
    return NULL;
}

bool gps_network_enabled(void) {
    return stop_fd >= 0;
}

int gps_network_port(void) {
    return port;
}

bool gps_network_set(bool on, int new_port) {
    if (new_port < 1 || new_port > 65535)
        return false;
    if (gps_network_enabled()) {
        uint64_t one = 1;
        if (on && new_port == port)
            return true;
        while (write(stop_fd, &one, sizeof(one)) < 0 && errno == EINTR) {}
        pthread_join(reader, NULL);
        close(stop_fd);
        stop_fd = -1;
    }
    port = new_port;
    if (!on)
        return true;
    stop_fd = eventfd(0, EFD_CLOEXEC);
    if (stop_fd < 0)
        return false;
    if (pthread_create(&reader, NULL, network_thread, NULL) != 0) {
        close(stop_fd);
        stop_fd = -1;
        return false;
    }
    return true;
}
