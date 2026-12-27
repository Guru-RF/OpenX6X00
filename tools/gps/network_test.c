/* SPDX-License-Identifier: LGPL-2.1-or-later
 * The phone is a TCP server on loopback. No GPS daemon, WiFi or clock changes.
 */
#include "gps.h"
#include "gps_network.h"
#include "lvgl/lvgl.h"
#include "../../src/clock_sync.h"
#include "../../src/qth/qth.h"

#include <arpa/inet.h>
#include <assert.h>
#include <math.h>
#include <poll.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

void *lv_msg_subscribe(uint32_t id, lv_msg_subscribe_cb_t cb, void *user) { return NULL; }
void test_log(const char *level, const char *fmt, ...) {}

static atomic_int elapsed;
int __wrap_clock_gettime(clockid_t id, struct timespec *t) {
    assert(id == CLOCK_MONOTONIC);
    *t = (struct timespec){.tv_sec = 100 + elapsed};
    return 0;
}

static int listen_on(int *port) {
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in addr = {.sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
    socklen_t len = sizeof(addr);

    assert(fd >= 0 && !bind(fd, (struct sockaddr *)&addr, len) && !listen(fd, 1));
    assert(!getsockname(fd, (struct sockaddr *)&addr, &len));
    *port = ntohs(addr.sin_port);
    return fd;
}

static int client(int fd) {
    struct pollfd p = {fd, POLLIN, 0};
    assert(poll(&p, 1, 2000) == 1);
    int c = accept(fd, NULL, NULL);
    assert(c >= 0);
    return c;
}

static void send_text(int fd, const char *s) {
    assert(write(fd, s, strlen(s)) == (ssize_t)strlen(s));
}

static void expect_closed(int fd) {
    struct pollfd p = {fd, POLLIN, 0};
    char c;
    assert(poll(&p, 1, 500) == 1 && read(fd, &c, 1) == 0);
    close(fd);
}

static double lat, lon;
static int age;

static void wait_for(gps_source_t source) {
    for (int i = 0; i < 200; i++) {
        if (gps_position(&lat, &lon, &age) == source)
            return;
        usleep(5000);
    }
    assert(!"timed out waiting for GPS source");
}

int main(void) {
    int port, other_port, acc;
    int first = listen_on(&port), second = listen_on(&other_port);

    assert(!gps_network_enabled() && gps_network_port() == 50000);
    assert(!gps_network_set(true, 0) && !gps_network_set(true, 65536));
    gps_phone_set(1, 2, 3);  /* the browser panel is independent */
    unlink(ROUTE_FILE);
    assert(gps_network_set(true, port));
    struct pollfd p = {first, POLLIN, 0};
    assert(poll(&p, 1, 100) == 0);  /* no route yet */

    FILE *routes = fopen(ROUTE_FILE, "w");
    assert(routes);
    fprintf(routes, "eth0 00000000 0200007F 0003 0 0 500 00000000\n"
                    "down 00000000 0300007F 0002 0 0 1 00000000\n"
                    "wlan0 00000000 0100007F 0003 0 0 100 00000000\n");
    fclose(routes);
    int fd = client(first);
    char oversized[512];
    snprintf(oversized, sizeof(oversized), "$GPGGA,120000,5000,N,00400,E,1,%0400d\n", 0);
    send_text(fd, oversized);
    send_text(fd, "$GPGGA,123519,4807.038,N,01131.000,E,1,08,0.9,545.4,M,46.9,M,,*00\r\n"
                  "$GNRMC,000000,A,9061.0,N,01131.00,E,,,010101\n"
                  "$GNGGA,120000,5000,N,18100,W,1\n"
                  "$GPRMC,235959,A,1234.5,X,01131.000,E\n"
                  "$GPGGA,123519,4807.");
    usleep(50000);
    assert(!gps_last_fix(&lat, &lon, &age));
    send_text(fd, "038,N,01131.000,E,1,08,0.9,545.4,M,46.9,M,,*47\r\n");
    wait_for(GPS_FIX_NETWORK);
    assert(gps_last_fix(&lat, &lon, &age) && age == 0);
    assert(fabs(lat - 48.1173) < 1e-7 && fabs(lon - 11.51666667) < 1e-7);
    char grid[9];
    qth_pos_to_str(lat, lon, grid);
    assert(!strncmp(grid, "JN58sc", 6));

    /* A position and a timestamp, with ntpd unsynchronised: Time Sync stays available. */
    uint8_t reply[12] = {0x16, 0x82, 0, 1, 0xc0};
    clock_by_t by = clock_sync_keeper_of(clock_sync_ntpd_reply(reply, sizeof(reply)), false);
    assert(by == CLOCK_BY_NONE && clock_sync_may_step(CLOCK_BY_HAND, by, CLOCK_BY_NONE, 0.325, false));

    send_text(fd, "$GNGGA,120000,,,,,0\r\n");
    wait_for(GPS_FIX_NONE);
    send_text(fd, "$GNZDA,123456,31,12,1999,00,00\n$GNRMC,123456,A,3456.0,S,05830.0,W,,,311299\n");
    wait_for(GPS_FIX_NETWORK);
    assert(fabs(lat + 34.93333333) < 1e-7 && lon == -58.5);
    elapsed += GPS_FRESH_S;
    assert(!gps_last_fix(&lat, &lon, &age));

    close(fd);
    fd = client(first);   /* reconnect after a drop */
    send_text(fd, "$GNGGA,120000,5000,N,00400,E,1\n");
    wait_for(GPS_FIX_NETWORK);
    send_text(fd, "$GNRMC,123456,V,3456.0,S,05830.0,W,,,311299\n");
    wait_for(GPS_FIX_NONE);
    send_text(fd, "$GNGGA,120000,5000,N,00400,E,1\n");
    wait_for(GPS_FIX_NETWORK);
    assert(gps_network_set(true, other_port));
    expect_closed(fd);
    assert(!gps_last_fix(&lat, &lon, &age));
    fd = client(second);
    send_text(fd, "$GNGGA,120000,5000,N,00400,E,1\n");
    wait_for(GPS_FIX_NETWORK);
    assert(gps_network_set(false, other_port) && !gps_network_enabled());
    expect_closed(fd);
    assert(!gps_last_fix(&lat, &lon, &age));
    assert(gps_phone_fix(&lat, &lon, &age, &acc) && lat == 1 && lon == 2 && acc == 3);
    close(first);
    close(second);
    unlink(ROUTE_FILE);
    puts("Network GPS: position, locator, time isolation, reconnect, port and off passed");
    return 0;
}
