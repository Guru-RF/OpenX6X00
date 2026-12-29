/*
 * SPDX-License-Identifier: LGPL-2.1-or-later
 *
 * NMEA from the hotspot over TCP or a paired serial GPS over RFCOMM.
 */
#include "gps_network.h"
#include "default_gateway.h"
#include "bt_dev.h"

#include <ctype.h>
#include <errno.h>
#include <poll.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>

#ifndef GPS_NETWORK_RETRY_MS
#define GPS_NETWORK_RETRY_MS 3000
#endif
#define IDLE_MS 10000

static int stop_fd;  /* owned by the GPS worker */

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

/* NMEA decimals use a point even when the GUI locale uses a comma. */
static double hdop(const char *s) {
    double value = 0;
    if (!isdigit((unsigned char)*s))
        return 0;
    while (isdigit((unsigned char)*s))
        value = value * 10 + *s++ - '0';
    if (*s == '.' && isdigit((unsigned char)s[1])) {
        s++;
        for (double place = 0.1; isdigit((unsigned char)*s); place *= 0.1)
            value += (*s++ - '0') * place;
    }
    return *s || value >= 1000 ? 0 : value;
}

#define LINE_SIZE 160
/* A bad sentence leaves the last position and its age alone. An explicit
 * loss of fix withdraws the live position. Only a dated, checksummed active
 * Bluetooth RMC can go to gpsd for time (S50gpsd). */
nmea_result_t gps_parse_nmea(const char *line, gps_reading_t *reading) {
    char copy[LINE_SIZE];
    if (*line != '$' || strlen(line) >= LINE_SIZE)
        return NMEA_IGNORE;
    strcpy(copy, line + 1);
    char *s = copy, *star = strchr(s, '*');
    if (star) {
        unsigned sum = 0, given;
        if (strlen(star + 1) != 2 || !isxdigit((unsigned char)star[1]) || !isxdigit((unsigned char)star[2]))
            return NMEA_IGNORE;
        for (char *p = s; p < star; p++)
            sum ^= (unsigned char)*p;
        if (sscanf(star + 1, "%x", &given) != 1 || sum != given)
            return NMEA_IGNORE;
        *star = 0;
    }

    char *f[13] = {0};
    for (int i = 0; i < 13 && s; i++)
        f[i] = strsep(&s, ",");
    if (!f[6] || strlen(f[0]) != 5 || f[0][0] != 'G' || !isupper((unsigned char)f[0][1]))
        return NMEA_IGNORE;

    gps_reading_t fix = {.used = -1};
    int i;
    if (!strcmp(f[0] + 2, "GGA")) {
        if (!strcmp(f[6], "0")) {
            return NMEA_LOST;
        }
        if (strlen(f[6]) != 1 || !strchr("12345", *f[6]))
            return NMEA_IGNORE;
        fix.quality = *f[6] - '0';
        if (f[7] && *f[7] && strlen(f[7]) <= 3 && strspn(f[7], "0123456789") == strlen(f[7]))
            fix.used = atoi(f[7]);
        if (f[8])
            fix.hdop = hdop(f[8]);
        i = 2;
    } else if (!strcmp(f[0] + 2, "RMC")) {
        if (!strcmp(f[2], "V")) {
            return NMEA_LOST;
        }
        if (strcmp(f[2], "A") || (f[12] && *f[12] && (f[12][1] || !strchr("ADFRP", *f[12]))))
            return NMEA_IGNORE;
        i = 3;
    } else {
        return NMEA_IGNORE;
    }
    if (!coordinate(f[i], f[i + 1], true, &fix.lat) || !coordinate(f[i + 2], f[i + 3], false, &fix.lon))
        return NMEA_IGNORE;
    *reading = fix;
    if (i == 3 && star && f[9] && strspn(f[1], "0123456789") == 6 &&
        (!f[1][6] || (f[1][6] == '.' && f[1][7] && strspn(f[1]+7, "0123456789") == strlen(f[1]+7))) &&
        strlen(f[9]) == 6 && strspn(f[9], "0123456789") == 6) {
        int utc = atoi(f[1]), date = atoi(f[9]);
        if (utc / 10000 < 24 && utc / 100 % 100 < 60 && utc % 100 < 60 &&
            date / 10000 >= 1 && date / 10000 <= 31 && date / 100 % 100 >= 1 && date / 100 % 100 <= 12)
            return NMEA_DATED;
    }
    return NMEA_POSITION;
}

static void sentence(gps_source_t source, const char *line, int clock_fd) {
    gps_reading_t fix;
    nmea_result_t result = gps_parse_nmea(line, &fix);
    if (result == NMEA_IGNORE || !gps_report(source, result == NMEA_LOST ? NULL : &fix))
        return;
    if (source == GPS_FIX_BLUETOOTH && clock_fd >= 0 && result == NMEA_DATED) {
        struct sockaddr_in local = {.sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK),
                                    .sin_port = htons(52948)};
        char rmc[LINE_SIZE + 2];
        int n = snprintf(rmc, sizeof(rmc), "%s\r\n", line);
        sendto(clock_fd, rmc, n, MSG_DONTWAIT, (struct sockaddr *)&local, sizeof(local));
    }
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

static void receive(int fd, struct sockaddr *to, socklen_t size, gps_source_t source, int clock_fd) {
    if (connect(fd, to, size) < 0) {
        int error;
        socklen_t len = sizeof(error);
        if (errno != EINPROGRESS || !wait_for(fd, POLLOUT, GPS_NETWORK_RETRY_MS) ||
            getsockopt(fd, SOL_SOCKET, SO_ERROR, &error, &len) || error)
            return;
    }

    char buf[512], line[LINE_SIZE];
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
                    sentence(source, line, clock_fd);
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

/* Linux sockaddr_rc (as in bt_avkey.h, no BlueZ headers in the GUI sysroot).
 * A serial socket also works on the X6200 without RFCOMM TTY support. */
struct serial_address {
    sa_family_t family;
    uint8_t address[6], channel;
};

static bool address(struct serial_address *a, const char *mac) {
    uint8_t *b = a->address;
    return strlen(mac) == 17 && sscanf(mac, "%2hhx:%2hhx:%2hhx:%2hhx:%2hhx:%2hhx",
        b+5, b+4, b+3, b+2, b+1, b) == 6;
}

static void bluetooth(const gps_config_t *config) {
    bt_adapter_t adapter;
    bt_dev_t dev;
    bt_dev_refresh();
    bt_dev_adapter(&adapter);
    struct serial_address local = {.family = AF_BLUETOOTH};
    struct serial_address to = {.family = AF_BLUETOOTH, .channel = config->channel};
    if (!adapter.powered || !address(&local, adapter.addr) || !address(&to, config->peer))
        return;
    for (int i = 0; bt_dev_get(i, &dev); i++) {
        if (!dev.paired || strcmp(dev.addr, config->peer))
            continue;
        int fd = socket(AF_BLUETOOTH, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 3 /* BTPROTO_RFCOMM */);
        if (fd < 0)
            return;
        if (!bind(fd, (struct sockaddr *)&local, sizeof(local))) {
            int clock_fd = -1;
#ifndef HOST_BUILD
            clock_fd = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0);
#endif
            receive(fd, (struct sockaddr *)&to, sizeof(to), GPS_FIX_BLUETOOTH, clock_fd);
            if (clock_fd >= 0)
                close(clock_fd);
        }
        close(fd);
        return;
    }
}

void gps_stream_read(const gps_config_t *config, int wake_fd) {
    struct sockaddr_in to = {.sin_family = AF_INET, .sin_port = htons(config->port)};
    stop_fd = wake_fd;
    do {
        if (config->source == GPS_FIX_BLUETOOTH) {
            bluetooth(config);
        } else if (default_gateway(&to.sin_addr)) {
            int fd = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
            if (fd >= 0) {
                receive(fd, (struct sockaddr *)&to, sizeof(to), GPS_FIX_NETWORK, -1);
                close(fd);
            }
        }
        gps_report(config->source, NULL);
    } while (wait_for(-1, 0, GPS_NETWORK_RETRY_MS));
}

bool gps_network_enabled(void) {
    return gps_config().source == GPS_FIX_NETWORK;
}

int gps_network_port(void) {
    return gps_config().port;
}

bool gps_network_set(bool on, int port) {
    gps_config_t config = gps_config();
    config.port = port;
    if (on)
        config.source = GPS_FIX_NETWORK;
    else if (config.source == GPS_FIX_NETWORK)
        config.source = GPS_FIX_GPSD;
    return gps_configure(config);
}
