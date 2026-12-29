/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI
 *
 *  Copyright (c) 2022-2023 Belousov Oleg aka R1CBU
 */

#include "gps.h"
#include "gps_network.h"

#include "lvgl/lvgl.h"
#include "events.h"
#include "dialog_gps.h"
#include "usb_devices.h"
#include "pubsub_ids.h"

#include <errno.h>
#include <sys/eventfd.h>
#include <glob.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <poll.h>
#include <math.h>
#include <time.h>
#include <unistd.h>

/* gpsd, and how the GUI stays with it (#237). Times in ms; the host test (tools/gps) makes them short */
#ifndef GPSD_HOST
#define GPSD_HOST       "localhost"
#endif
#ifndef GPSD_PORT
#define GPSD_PORT       "2947"
#endif
#ifndef QUIET_MS
#define QUIET_MS        5000        /* no report this long: connected again, as gpsd may have let this client go */
#endif
#ifndef QUIET_MAX_MS
#define QUIET_MAX_MS    60000       /* and twice as long each time it stays quiet (no GPS plugged in), up to this */
#endif
#ifndef RETRY_MAX_MS
#define RETRY_MAX_MS    60000       /* gpsd not there or its connection lost: again after 1 s, doubling up to this */
#endif
#ifndef RESTART_MS
#define RESTART_MS      60000       /* a GPS plugged in and no report this long: gpsd started again */
#endif
#ifndef RESTART_MAX_MS
#define RESTART_MAX_MS  1800000     /* and while that brings nothing, the next one twice as long after, up to this */
#endif
#ifndef WINDOW_MS
#define WINDOW_MS       100         /* the GPS window's copies at most this often */
#endif
#ifndef GPS_LINKS
#define GPS_LINKS       "/dev/gps*" /* udev's names for the ports of the GPS receivers it knows (25-gpsd.rules) */
#endif
#ifndef GPSD_RESTART
#ifdef HOST_BUILD
#define GPSD_RESTART    NULL        /* a PC's gpsd is not the GUI's to start */
#else
#define GPSD_RESTART    "/etc/init.d/S50gpsd restart >/dev/null 2>&1"
#endif
#endif

#define MIN_MS(a, b)    ((a) < (b) ? (a) : (b))

#if HAVE_LIBGPS
static struct gps_data_t    gpsdata;
static int64_t              heard;          /* the last report from gpsd, or the last time the GUI started it */
static char                 port[sizeof(gpsdata.dev.path)];    /* where the last report came from */
static gps_mask_t           win_set;        /* the flags of the reports not yet in a copy for the GPS window */
static int64_t              win_at;         /* the last copy */
static char                 line[512];      /* the start of the last line gpsd sent: a SKY's counts come early in it */
static int                  sats_seen;      /* the last count of the satellites gpsd gave, for the GPS window */
static int                  sats_used;
static bool                 sats_known;     /* one came */
#endif
static _Atomic gps_status_t status = GPS_STATUS_WAITING;
static int wake_fd = -1;
static pthread_mutex_t pos_lock = PTHREAD_MUTEX_INITIALIZER;
const int gps_baud_rates[] = {0, 4800, 9600, 19200, 38400, 57600, 115200, 230400, 460800, 921600};
static gps_config_t selected = {.source = GPS_FIX_GPSD, .port = 50000, .channel = 1};
static unsigned generation, reading_generation;
static gps_reading_t position;
static int64_t position_at, quality_at;
static bool valid;

static void wake_reader(void) {
    uint64_t one = 1;
    while (write(wake_fd, &one, sizeof(one)) < 0 && errno == EINTR) {}
}

static void pause_ms(int ms) {
    struct pollfd p = {wake_fd, POLLIN, 0};
    while (poll(&p, 1, ms) < 0 && errno == EINTR) {}
}

/* The monotonic clock in ms: the wall clock jumps when NTP or the GPS first sets it, the radio having no RTC battery */
static int64_t now_ms(void) {
    struct timespec t;

    clock_gettime(CLOCK_MONOTONIC, &t);
    return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

/* The phone's position, from the Panel page's GPS button (remote_server.c "pos"), under the same lock; its age on
 * the monotonic clock too, as the phone's own clock may set the wall clock (clk) */
static double  phone_lat, phone_lon;
static int     phone_acc;           /* m, as the phone says */
static int64_t phone_time;          /* when it came (now_ms) */
static bool    phone_fix;           /* one came */

#if HAVE_LIBGPS

static bool gpsd_connect(void) {
    if (gps_open(GPSD_HOST, GPSD_PORT, &gpsdata) != 0) {
        return false;
    }
    if (gps_stream(&gpsdata, WATCH_ENABLE | WATCH_JSON, NULL) != 0) {
        gps_close(&gpsdata);
        return false;
    }
    return true;
}

/* Closed without a WATCH_DISABLE first: gpsd lets a client go when it closes, and a write to a connection gpsd has
 * closed already would end the GUI (SIGPIPE) */
static void gpsd_disconnect(void) {
    gps_close(&gpsdata);
}

/* A report from gpsd: the position for the other threads; for the GPS window, its flags into the next copy */
static void report(void) {
    status = GPS_STATUS_WORKING;
    if (gpsdata.dev.path[0]) {
        snprintf(port, sizeof(port), "%s", gpsdata.dev.path);
    }
    /* libgps retains the last coordinates across SKY and other reports. Only a
     * new position in a TPV can renew the age of a USB fix. */
    if (strstr(line, "\"class\":\"TPV\"") && gpsdata.fix.mode >= MODE_2D &&
        (gpsdata.set & LATLON_SET) && strstr(line, "\"lat\":") && strstr(line, "\"lon\":")) {
        gps_reading_t fix = {.lat = gpsdata.fix.latitude, .lon = gpsdata.fix.longitude, .used = -1};
        gps_report(GPS_FIX_GPSD, &fix);
    }
    win_set |= gpsdata.set;
}

/* The satellites seen and used, from the SKYs that count them (#237). Once a fix is in, gpsd also sends a SKY with
 * only the DOPs for each sentence that gives them, every second, besides the ones with the satellites; libgps reads
 * such a SKY as 0 seen and 0 used, and the GPS window showed 0/0 with a fix. Those leave the count as it was, the
 * used one taken from their uSat when they carry one. A count of none that gpsd gives (nSat 0) is shown as it is */
static void satellites(void) {
    if (!strstr(line, "\"class\":\"SKY\"")) {
        return;
    }
    if (gpsdata.set & SATELLITE_SET) {          /* nSat and the list: libgps counted the list */
        sats_seen = gpsdata.satellites_visible;
        sats_used = gpsdata.satellites_used;
    } else if (strstr(line, "\"uSat\":")) {
        sats_used = gpsdata.satellites_used;
    } else {
        return;
    }
    sats_known = true;
}

/* The GPS window's copy of what gpsd said, with the flags of every report since the last copy: once no more lines
 * are waiting, at most every WINDOW_MS. A TPV and its SKY come as one; and the GUI's queue (63) is not filled when
 * lines come faster than ever before, the 100 ms sleep a line having held the copies to ten a second (#237). Its
 * satellites are the last count (SATELLITE_SET once one came), not what the last SKY left in gpsdata */
static void window_copy(int64_t now) {
    if (!win_set || now - win_at < WINDOW_MS) {
        return;
    }
    if (dialog_gps->run) {
        struct gps_data_t *msg = malloc(sizeof(struct gps_data_t));

        if (msg) {
            memcpy(msg, &gpsdata, sizeof(*msg));
            msg->set = (msg->set | win_set) & ~SATELLITE_SET;
            if (sats_known) {
                msg->satellites_visible = sats_seen;
                msg->satellites_used = sats_used;
                msg->set |= SATELLITE_SET;
            }
            event_send(dialog_gps->obj, EVENT_GPS, msg);
        }
    }
    win_set = 0;
    win_at = now;
}

enum { RX_DOWN, RX_GONE, RX_QUIET, RX_CHANGE };

/* The GPS thread's: the pause before the next try once gpsd was not there or let the GUI go, the quiet that makes it
 * connect again, the quiet that makes it start gpsd again; and what the log has said */
static int64_t wait_ms = 1000;
static int64_t quiet_ms = QUIET_MS;
static int64_t restart_ms = RESTART_MS;
static bool    down;        /* gpsd not there */
static bool    trouble;     /* the GPS went quiet, or gpsd let the GUI go */

/* The first report on a connection: all as at the start, and the log says so after trouble */
static void reporting(void) {
    if (trouble) {
        LV_LOG_USER("gps: reports again");
    }
    trouble = false;
    wait_ms = 1000;
    quiet_ms = QUIET_MS;
    restart_ms = RESTART_MS;
}

/* Every line gpsd sends, as soon as it is there, until it closes the connection or it fails (RX_GONE), or no report
 * comes for quiet_ms (RX_QUIET); talked: one came. Up to v0.3.10 one line every 100 ms at most: a GPS that gave gpsd
 * more than ten lines a second to send backed up in the socket until gpsd, a write to the GUI cut short, let it go;
 * and a connection closed by gpsd was then read on and on, never made again, the icon grey until a restart (#237) */
static int data_receive(bool *talked) {
    int64_t last = now_ms();

    while (true) {
        int     r = gps_read(&gpsdata, line, sizeof(line));
        int64_t now;

        if (r < 0) {
            return RX_GONE;     /* closed, failed, or a line longer than libgps's buffer: this connection is done */
        }
        now = now_ms();
        if (r > 0) {
            satellites();
        }
        /* Any line once a TPV has come (libgps keeps its MODE_SET): the SKYs too, for the window's satellites */
        if (r > 0 && (gpsdata.set & MODE_SET)) {
            if (!*talked) {
                reporting();
                *talked = true;
            }
            report();
            last = heard = now;
        }
        if (now - last >= quiet_ms) {
            return RX_QUIET;
        }
        if (r == 0) {           /* no whole line in libgps's buffer: what comes next, or the end of the wait */
            struct pollfd p[] = {{gpsdata.gps_fd, POLLIN, 0}, {wake_fd, POLLIN, 0}};
            int64_t       left = quiet_ms - (now - last);

            window_copy(now);
            if (win_set && WINDOW_MS - (now - win_at) < left) {
                left = WINDOW_MS - (now - win_at);
            }
            if (poll(p, 2, (int)left) < 0 && errno != EINTR) {
                return RX_GONE;
            }
            if (p[1].revents)
                return RX_CHANGE;
        }
    }
}

/* A GPS plugged in, into what: the port the last report came from, or one udev knows as a GPS receiver */
static bool plugged(char *what, size_t size) {
    glob_t g;

    if (port[0] && access(port, F_OK) == 0) {
        snprintf(what, size, "%s", port);
        return true;
    }
    if (glob(GPS_LINKS, 0, NULL, &g) == 0) {
        snprintf(what, size, "%s", g.gl_pathv[0]);
        globfree(&g);
        return true;
    }
    return false;
}

/* No report for restart_ms with a GPS plugged in: gpsd started again (S50gpsd), and the next time twice as long after,
 * up to RESTART_MAX_MS, while that brings nothing. For a gpsd that stopped, or that has a port that went quiet or came
 * back under a name it was not told of; a GPS that only a new plug-in brings back costs a start of gpsd now and then.
 * A working GPS reports every second, fix or not: it is never touched (#237) */
static void restart_gpsd(void) {
    const char *cmd = GPSD_RESTART;
    char        what[sizeof(port)];
    int64_t     quiet = now_ms() - heard;

    if (quiet < restart_ms || !plugged(what, sizeof(what))) {
        return;
    }
    heard = now_ms();
    restart_ms = MIN_MS(restart_ms * 2, RESTART_MAX_MS);
    if (!cmd) {
        return;
    }
    LV_LOG_USER("gps: no report for %d s with a GPS on %s: gpsd started again", (int)(quiet / 1000), what);
    if (system(cmd) != 0) {
        LV_LOG_USER("gps: %s failed", cmd);
    }
}

static void read_usb(void) {
    bool talked = false;
    int  why    = RX_DOWN;

    status = GPS_STATUS_WAITING;
    if (gpsd_connect()) {
        if (down) {
            LV_LOG_USER("gps: gpsd there again");
        }
        down = false;
        why = data_receive(&talked);
        status = GPS_STATUS_RESTARTING;
        gpsd_disconnect();
    } else if (!down) {
        LV_LOG_USER("gps: gpsd not there (%s), trying again, less and less often", gps_errstr(errno));
        down = true;
    }
    if (why == RX_CHANGE)
        return;
    if (why == RX_QUIET) {
        /* Connected again at once; when nothing came, later each time */
        if (talked) {
            LV_LOG_USER("gps: no report for %d s, connecting to gpsd again", (int)(quiet_ms / 1000));
            trouble = true;
        } else {
            quiet_ms = MIN_MS(quiet_ms * 2, QUIET_MAX_MS);
        }
    } else {
        if (why == RX_GONE && !trouble) {
            LV_LOG_USER("gps: gpsd closed the connection, connecting again");
            trouble = true;
        }
        pause_ms(wait_ms);
        if (!talked) {
            wait_ms = MIN_MS(wait_ms * 2, RETRY_MAX_MS);
        }
    }
    restart_gpsd();
}
#endif /* HAVE_LIBGPS */

gps_config_t gps_config(void) {
    pthread_mutex_lock(&pos_lock);
    gps_config_t config = selected;
    pthread_mutex_unlock(&pos_lock);
    return config;
}

bool gps_configure(gps_config_t config) {
    bool supported = false;
    for (size_t i = 0; i < sizeof(gps_baud_rates) / sizeof(gps_baud_rates[0]); i++)
        supported |= config.baud == gps_baud_rates[i];
    if (wake_fd < 0 || !supported || config.source < GPS_FIX_GPSD || config.source > GPS_FIX_BLUETOOTH ||
        config.port < 1 || config.port > 65535 || config.channel < 1 || config.channel > 30 ||
        config.peer[sizeof(config.peer) - 1])
        return false;

    pthread_mutex_lock(&pos_lock);
    bool change = config.source != selected.source ||
        (config.source == GPS_FIX_GPSD && config.baud != selected.baud) ||
        (config.source == GPS_FIX_NETWORK && config.port != selected.port) ||
        (config.source == GPS_FIX_BLUETOOTH &&
         (config.channel != selected.channel || strcmp(config.peer, selected.peer)));
    selected = config;
    if (change) {
        generation++;
        valid = false;
        status = GPS_STATUS_WAITING;
        wake_reader();
    }
    pthread_mutex_unlock(&pos_lock);
    return true;
}

/* The worker owns both the socket and gpsd changes. No service operations on
 * the GUI thread or on a PC. A GUI restart also restores USB after a session. */
static bool configure_daemon(gps_config_t config) {
#if HAVE_LIBGPS && !defined(HOST_BUILD)
    char cmd[96];
    const char *mode = config.source == GPS_FIX_NETWORK ? "network" :
                       config.source == GPS_FIX_BLUETOOTH ? "bluetooth" : "usb";
    snprintf(cmd, sizeof(cmd), "/etc/init.d/S50gpsd select %s %d", mode, config.baud);
    return system(cmd) == 0;
#else
    (void)config;
    return true;
#endif
}

static void *gps_thread(void *arg) {
    bool apply = true;
    while (true) {
        uint64_t count;
        pthread_mutex_lock(&pos_lock);
        while (read(wake_fd, &count, sizeof(count)) < 0 && errno == EINTR) {}
        gps_config_t config = selected;
        apply |= reading_generation != generation;
        reading_generation = generation;
        pthread_mutex_unlock(&pos_lock);

        if (apply) {
            status = GPS_STATUS_WAITING;
            if (!configure_daemon(config)) {
                LV_LOG_WARN("gps: cannot select receiver, retrying");
                pause_ms(3000);
                continue;
            }
            apply = false;
#if HAVE_LIBGPS
            heard = now_ms();
            quiet_ms = QUIET_MS;
            wait_ms = 1000;
            restart_ms = RESTART_MS;
            port[0] = 0;
            win_set = 0;
            sats_known = trouble = down = false;
#endif
        }
        if (config.source != GPS_FIX_GPSD) {
            gps_stream_read(&config, wake_fd);
            continue;
        }
#if HAVE_LIBGPS
        read_usb();
#else
        pause_ms(-1);
#endif
    }
    return NULL;
}

static void on_usb_device_change(void *s, lv_msg_t *msg) {
    enum usb_devices_event_t event = (enum usb_devices_event_t)(intptr_t)msg->payload;
    if (event == USB_DEV_ADDED && gps_config().source == GPS_FIX_GPSD && status != GPS_STATUS_WORKING)
        wake_reader();
}

void gps_init(void) {
    pthread_t thread;
    wake_fd = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
    if (wake_fd < 0 || pthread_create(&thread, NULL, gps_thread, NULL) != 0) {
        if (wake_fd >= 0)
            close(wake_fd);
        wake_fd = -1;
        LV_LOG_WARN("gps: cannot start reader");
        return;
    }
    pthread_detach(thread);
    lv_msg_subscribe(MSG_USB_DEVICE_CHANGED, on_usb_device_change, NULL);
}

gps_status_t gps_status(void) {
    return status;
}

/* One writer. A switch invalidates even a report already buffered by the
 * previous reader. RMC often follows GGA in the same second without its DOP. */
bool gps_report(gps_source_t source, const gps_reading_t *reading) {
    bool accepted = false;
    pthread_mutex_lock(&pos_lock);
    if (source == selected.source && reading_generation == generation) {
        if (!reading) {
            valid = false;
            status = GPS_STATUS_WAITING;
        } else if (fabs(reading->lat) <= 90 && fabs(reading->lon) <= 180) {
            int64_t now = now_ms();
            if (reading->quality || !valid || now - quality_at >= GPS_FRESH_S * 1000) {
                position = *reading;
                quality_at = now;
            } else {
                position.lat = reading->lat;
                position.lon = reading->lon;
            }
            accepted = valid = true;
            position_at = now;
            status = GPS_STATUS_WORKING;
        }
    }
    pthread_mutex_unlock(&pos_lock);
    return accepted;
}

gps_source_t gps_reading(gps_reading_t *reading, int *age) {
    pthread_mutex_lock(&pos_lock);
    gps_source_t source = GPS_FIX_NONE;
    int64_t elapsed = now_ms() - position_at;
    if (valid && (selected.source == GPS_FIX_GPSD || elapsed < GPS_FRESH_S * 1000)) {
        *reading = position;
        *age = (int)(elapsed / 1000);
        source = selected.source;
    }
    pthread_mutex_unlock(&pos_lock);
    return source;
}

gps_source_t gps_position(double *lat, double *lon, int *age) {
    gps_reading_t reading;
    gps_source_t source = gps_reading(&reading, age);
    if (source != GPS_FIX_NONE) {
        *lat = reading.lat;
        *lon = reading.lon;
    }
    return source;
}

bool gps_last_fix(double *lat, double *lon, int *age) {
    return gps_position(lat, lon, age) != GPS_FIX_NONE;
}

void gps_phone_set(double lat, double lon, int acc) {
    pthread_mutex_lock(&pos_lock);
    phone_lat  = lat;
    phone_lon  = lon;
    phone_acc  = acc;
    phone_time = now_ms();
    phone_fix  = true;
    pthread_mutex_unlock(&pos_lock);
}

bool gps_phone_fix(double *lat, double *lon, int *age, int *acc) {
    bool have;

    pthread_mutex_lock(&pos_lock);
    have = phone_fix;
    if (have) {
        *lat = phone_lat;
        *lon = phone_lon;
        *acc = phone_acc;
        *age = (int)((now_ms() - phone_time) / 1000);
    }
    pthread_mutex_unlock(&pos_lock);
    return have;
}
