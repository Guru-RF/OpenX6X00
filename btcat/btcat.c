/*
 * btcat - Bluetooth SPP bridge for X6100 CAT (CI-V)
 *
 * - opens the real CAT UART (/dev/ttyS2, USB-CAT)
 * - creates a pty and bind-mounts its slave over /dev/ttyS2, so x6100_gui
 *   (unmodified) talks to btcat instead of the UART
 * - listens on RFCOMM channel 1 (SPP)
 * - multiplexes USB + BT clients: one request at a time to the GUI,
 *   replies routed to the requester by a tag in place of its address (#387),
 *   transceive (dst=0x00) broadcast to all,
 *   held back for a client in the middle of a request (#387)
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/socket.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

/* minimal bluetooth defs (no libbluetooth needed) */
#ifndef AF_BLUETOOTH
#define AF_BLUETOOTH 31
#endif
#define BTPROTO_RFCOMM 3
typedef struct { uint8_t b[6]; } __attribute__((packed)) bdaddr_t;
struct sockaddr_rc { sa_family_t rc_family; bdaddr_t rc_bdaddr; uint8_t rc_channel; };
#define SOL_BLUETOOTH      274
#define BT_SECURITY        4
#define BT_SECURITY_MEDIUM 2
struct bt_security { uint8_t level; uint8_t key_size; };

#define UART_DEFAULT "/dev/ttyS2"
static const char *UART_PATH = UART_DEFAULT;
#define RF_CHANNEL 1
#define RADIO_ADDR 0xA4
#define MAX_EP     4            /* 0 = USB, 1..3 = BT clients */
#define BUF_SZ     2048
#define REQ_TMO_MS 300
#define TRN_QUIET_MS 300        /* no transceive frame to a client this long after its last byte or answer (#387) */
#define TRN_PART_MS  1000       /* ...nor while its request is not through, unless it stopped that long ago */
#define HOLD_N     4            /* transceive frames kept for a busy client: the last of each command */
#define HOLD_FL    16
#define TXQ_N      32           /* requests at the GUI not answered yet, at most (a power of 2) (#387) */
#define TAG_N      159          /* tags 0x01..0x9F: never 0x00, the radio's 0xA4, a controller's 0xE0, FD, FE */
#define GUI_MAX    1024         /* the GUI's frame buffer (src/cat_link.h): a longer request it cannot read */
#define CLIENTS_FILE "/tmp/btcat.clients"

typedef struct {
    int     fd;
    int     is_bt;
    uint8_t buf[BUF_SZ];
    size_t  len;
    long    last;               /* when it last sent a byte or was sent its echo or reply */
    uint8_t hold[HOLD_N][HOLD_FL];  /* transceive frames waiting until it is not busy (#387) */
    uint8_t hold_fl[HOLD_N];
    int     hold_n;
    unsigned  gen;              /* the connection on this slot: an answer for one before is not for it (#387) */
    long long cur;              /* the number of its last request sent to the GUI, -1 none */
} ep_t;

static ep_t ep[MAX_EP];
static int  gui_fd = -1, slave_fd = -1, rf_fd = -1;
static uint8_t gbuf[BUF_SZ];
static size_t  glen;
static int  pending = -1;       /* endpoint awaiting reply */
static long pend_ts;
static int  rr;                 /* round-robin start */

/* A request sent to the GUI (#387). It goes with a tag of btcat's in place of the program's own address: the GUI
 * echoes it and answers to that address, so the echo and the answer say whose they are, late ones too. The GUI
 * reads and answers in order, one at a time, so a frame for one request also means none comes any more for those
 * sent before it. A tag is used again only after TAG_N others, and at most TXQ_N requests are open: one frame can
 * never be taken for another request's */
typedef struct {
    int      ep;
    unsigned gen;
    uint8_t  src;               /* the program's address, put back in the echo and the answer */
    uint8_t  tag;
} tx_t;

static tx_t     txq[TXQ_N];
static unsigned tx_head, tx_next;   /* numbers of the oldest request open and of the next one */
static unsigned pend_seq;           /* the number of the request pending */
static uint8_t  tag_next = 1;
static unsigned gen_next;

static long now_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000L + t.tv_nsec / 1000000L;
}

static void set_raw(int fd, speed_t sp) {
    struct termios a;
    if (tcgetattr(fd, &a) < 0) return;
    cfmakeraw(&a);
    if (sp) { cfsetispeed(&a, sp); cfsetospeed(&a, sp); }
    tcsetattr(fd, TCSANOW, &a);
}

static void write_all(int fd, const uint8_t *p, size_t n) {
    long t0 = now_ms();
    while (n) {
        ssize_t w = write(fd, p, n);
        if (w > 0) { p += w; n -= w; continue; }
        if (w < 0 && errno != EAGAIN && errno != EINTR) return;
        if (now_ms() - t0 > 200) return;          /* peer stuck: drop */
        struct pollfd pf = { fd, POLLOUT, 0 };
        poll(&pf, 1, 50);
    }
}

/* number of BT clients, for the GUI status icon */
static void write_clients(void) {
    int n = 0;
    for (int i = 1; i < MAX_EP; i++) if (ep[i].fd >= 0) n++;
    FILE *f = fopen(CLIENTS_FILE, "w");
    if (f) { fprintf(f, "%d\n", n); fclose(f); }
}

static void ep_close(int i) {
    int was_bt = ep[i].is_bt && ep[i].fd >= 0;
    if (was_bt) {
        close(ep[i].fd);
        fprintf(stderr, "btcat: BT client %d disconnected\n", i);
    }
    ep[i].fd = -1; ep[i].len = 0; ep[i].hold_n = 0; ep[i].cur = -1;
    if (pending == i) pending = -1;    /* the next request goes; this one's answer is dropped when it comes */
    if (was_bt) write_clients();
}

/* extract one CI-V frame (FE FE ... FD) from buffer; returns length or 0 */
static size_t take_frame(uint8_t *b, size_t *len, uint8_t *out) {
    size_t s = 0;
    while (s + 1 < *len && !(b[s] == 0xFE && b[s + 1] == 0xFE)) s++;
    if (s) {                                   /* drop garbage */
        memmove(b, b + s, *len - s);
        *len -= s;
    }
    if (*len < 5) return 0;
    size_t st = 2;
    while (st < *len && b[st] == 0xFE) st++;   /* extra preambles */
    for (size_t i = st; i < *len; i++) {
        if (b[i] == 0xFD) {
            size_t fl = i + 1 - (st - 2);
            memcpy(out, b + st - 2, fl);
            memmove(b, b + i + 1, *len - i - 1);
            *len -= i + 1;
            return fl;
        }
    }
    if (*len == BUF_SZ) *len = 0;              /* overflow: reset */
    return 0;
}

/* A client in the middle of a request (#387): a transceive frame now would come where it reads its echo or
 * reply. From its first byte until TRN_QUIET_MS after its reply, which covers the next request of a poll and a
 * retry; a request left halfway holds them TRN_PART_MS at most */
static int busy(int i, long now) {
    return pending == i || now - ep[i].last < TRN_QUIET_MS || (ep[i].len && now - ep[i].last < TRN_PART_MS);
}

/* A transceive frame kept for a busy client: an older one of the same command (frequency, mode, VFO) goes and
 * this one comes last, so a knob turned meanwhile leaves the latest of each */
static void hold(ep_t *e, const uint8_t *f, size_t n) {
    int k = 0;
    if (n > HOLD_FL) return;                   /* not a transceive frame of the GUI's */
    for (int j = 0; j < e->hold_n; j++) {
        if (e->hold[j][4] == f[4]) continue;
        if (k != j) {
            memcpy(e->hold[k], e->hold[j], e->hold_fl[j]);
            e->hold_fl[k] = e->hold_fl[j];
        }
        k++;
    }
    if (k == HOLD_N) {                         /* full: the oldest goes */
        memmove(e->hold[0], e->hold[1], sizeof(e->hold[0]) * (HOLD_N - 1));
        memmove(e->hold_fl, e->hold_fl + 1, HOLD_N - 1);
        k--;
    }
    memcpy(e->hold[k], f, n);
    e->hold_fl[k] = (uint8_t)n;
    e->hold_n = k + 1;
}

static int held_any(void) {
    for (int i = 0; i < MAX_EP; i++)
        if (ep[i].fd >= 0 && ep[i].hold_n) return 1;
    return 0;
}

/* What was held for a client no longer busy goes to it */
static void release(void) {
    long now = now_ms();
    for (int i = 0; i < MAX_EP; i++) {
        if (ep[i].fd < 0 || !ep[i].hold_n || busy(i, now)) continue;
        for (int j = 0; j < ep[i].hold_n; j++) write_all(ep[i].fd, ep[i].hold[j], ep[i].hold_fl[j]);
        ep[i].hold_n = 0;
    }
}

/* Whether the GUI reads this as a request (src/cat_link.h): FE FE dst src cmd .. FD, 6 bytes at least, in its
 * buffer, no FE FE inside (it would start again there). It echoes and answers each one it reads (#387) */
static int gui_reads(const uint8_t *f, size_t n) {
    if (n < 6 || n > GUI_MAX) return 0;
    for (size_t i = 2; i + 2 < n; i++)
        if (f[i] == 0xFE && f[i + 1] == 0xFE) return 0;
    return 1;
}

/* An echo (from a tag) or an answer (from the radio to a tag) goes to the program whose request it is, with its
 * own address back: only to the same connection, only while that request is its last, and once late only while
 * it has sent nothing since. Anything else is dropped: a frame never goes to another program (#387) */
static void to_owner(uint8_t *f, size_t n) {
    int      reply = f[3] == RADIO_ADDR;
    uint8_t  tag   = reply ? f[2] : f[3];
    unsigned s     = tx_head;

    while (s != tx_next && txq[s % TXQ_N].tag != tag) s++;
    if (s == tx_next) return;                  /* no request open with it: from before, or not an answer */
    tx_head = s;                               /* those before it get no answer any more */

    tx_t *t    = &txq[s % TXQ_N];
    ep_t *e    = &ep[t->ep];
    int   live = pending >= 0 && pend_seq == s;
    if (e->fd >= 0 && e->gen == t->gen && e->cur == (long long)s && (live || !e->len)) {
        f[reply ? 2 : 3] = t->src;
        write_all(e->fd, f, n);
        e->last = now_ms();
    }
    if (reply) {
        tx_head = s + 1;
        if (live) pending = -1;                /* reply done */
    }
}

static void from_gui(void) {
    uint8_t f[BUF_SZ];
    size_t n;
    while ((n = take_frame(gbuf, &glen, f))) {
        uint8_t dst = f[2], src = f[3];
        if (dst == 0x00 && src == RADIO_ADDR) {  /* transceive broadcast, held for a busy client (#387) */
            long now = now_ms();
            for (int i = 0; i < MAX_EP; i++) {
                if (ep[i].fd < 0) continue;
                if (ep[i].hold_n || busy(i, now)) hold(&ep[i], f, n);
                else write_all(ep[i].fd, f, n);
            }
            continue;
        }
        to_owner(f, n);
    }
}

static void dispatch(void) {
    /* late: the next request goes; the late one keeps its tag, so its answer still finds its owner (#387) */
    if (pending >= 0 && now_ms() - pend_ts > REQ_TMO_MS) pending = -1;
    if (pending >= 0) return;
    if (tx_next - tx_head >= TXQ_N) return;    /* that many unanswered: none more until the GUI answers one */
    for (int k = 0; k < MAX_EP; k++) {
        int i = (rr + k) % MAX_EP;
        if (ep[i].fd < 0) continue;
        uint8_t f[BUF_SZ];
        size_t n;
        while ((n = take_frame(ep[i].buf, &ep[i].len, f)) && !gui_reads(f, n)) {}  /* the GUI would not answer */
        if (n) {
            unsigned s = tx_next++;
            txq[s % TXQ_N] = (tx_t){ i, ep[i].gen, f[3], tag_next };
            f[3] = tag_next;                   /* the GUI answers to the tag */
            tag_next = tag_next % TAG_N + 1;
            write_all(gui_fd, f, n);
            pending = i; pend_ts = now_ms(); pend_seq = s;
            ep[i].cur = s;
            rr = (i + 1) % MAX_EP;
            return;
        }
    }
}

static int rf_listen(void) {
    int s = socket(AF_BLUETOOTH, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, BTPROTO_RFCOMM);
    if (s < 0) return -1;
    struct sockaddr_rc a;
    memset(&a, 0, sizeof(a));
    a.rc_family = AF_BLUETOOTH;
    a.rc_channel = RF_CHANNEL;
    /* Paired (bonded) devices only: CAT can key the transmitter, and the
     * kernel default lets anyone in range connect without pairing.
     * From SP2KMO's fix in openx6100 (#292, PR #297). No listen without it. */
    struct bt_security sec = { .level = BT_SECURITY_MEDIUM };
    if (setsockopt(s, SOL_BLUETOOTH, BT_SECURITY, &sec, sizeof(sec)) < 0 ||
        bind(s, (struct sockaddr *)&a, sizeof(a)) < 0 || listen(s, 1) < 0) {
        close(s);
        return -1;
    }
    fprintf(stderr, "btcat: RFCOMM listening on channel %d\n", RF_CHANNEL);
    return s;
}

static int setup_pty(void) {
    /* undo stale bind mounts from a previous run */
    while (umount2(UART_PATH, MNT_DETACH) == 0) {}

    int u = open(UART_PATH, O_RDWR | O_NONBLOCK | O_NOCTTY | O_CLOEXEC);
    if (u < 0) { perror("btcat: open uart"); return -1; }
    set_raw(u, B19200);
    ep[0].fd = u; ep[0].is_bt = 0;

    gui_fd = posix_openpt(O_RDWR | O_NOCTTY | O_NONBLOCK | O_CLOEXEC);
    if (gui_fd < 0 || grantpt(gui_fd) < 0 || unlockpt(gui_fd) < 0) {
        perror("btcat: pty"); return -1;
    }
    const char *sn = ptsname(gui_fd);
    slave_fd = open(sn, O_RDWR | O_NOCTTY | O_CLOEXEC);  /* keep open: no EIO */
    set_raw(slave_fd, B19200);
    set_raw(gui_fd, 0);
    if (mount(sn, UART_PATH, NULL, MS_BIND, NULL) < 0) {
        perror("btcat: bind mount"); return -1;
    }
    fprintf(stderr, "btcat: %s -> %s\n", sn, UART_PATH);
    return 0;
}

int main(void) {
    if (getenv("BTCAT_UART")) UART_PATH = getenv("BTCAT_UART");
    signal(SIGPIPE, SIG_IGN);
    for (int i = 0; i < MAX_EP; i++) { ep[i].fd = -1; ep[i].len = 0; ep[i].cur = -1; }
    if (setup_pty() < 0) return 1;
    write_clients();

    long rf_retry = 0;
    for (;;) {
        if (rf_fd < 0 && now_ms() >= rf_retry) {
            rf_fd = rf_listen();
            if (rf_fd < 0) rf_retry = now_ms() + 5000;
        }

        struct pollfd pf[MAX_EP + 2];
        int map[MAX_EP + 2], n = 0;
        if (rf_fd >= 0) { pf[n] = (struct pollfd){ rf_fd, POLLIN, 0 }; map[n++] = -2; }
        for (int i = 0; i < MAX_EP; i++)
            if (ep[i].fd >= 0) { pf[n] = (struct pollfd){ ep[i].fd, POLLIN, 0 }; map[n++] = i; }
        /* the GUI last: a client's first byte is in before a transceive frame is sent to it (#387) */
        pf[n] = (struct pollfd){ gui_fd, POLLIN, 0 }; map[n++] = -1;

        poll(pf, n, pending >= 0 || held_any() ? 20 : 1000);

        for (int k = 0; k < n; k++) {
            if (!pf[k].revents) continue;
            if (map[k] == -1) {
                ssize_t r = read(gui_fd, gbuf + glen, BUF_SZ - glen);
                if (r > 0) { glen += r; from_gui(); }
                else if (r < 0 && errno == EIO) usleep(100000);  /* GUI restarting */
            } else if (map[k] == -2) {
                int c = accept4(rf_fd, NULL, NULL, SOCK_NONBLOCK | SOCK_CLOEXEC);
                if (c >= 0) {
                    int slot = -1;
                    for (int i = 1; i < MAX_EP; i++) if (ep[i].fd < 0) { slot = i; break; }
                    if (slot < 0) close(c);
                    else {
                        ep[slot].fd = c; ep[slot].is_bt = 1; ep[slot].len = 0;
                        ep[slot].last = 0; ep[slot].hold_n = 0;
                        ep[slot].gen = ++gen_next; ep[slot].cur = -1;
                        fprintf(stderr, "btcat: BT client %d connected\n", slot);
                        write_clients();
                    }
                } else if (errno != EAGAIN) {
                    close(rf_fd); rf_fd = -1; rf_retry = now_ms() + 5000;
                }
            } else {
                int i = map[k];
                if (ep[i].len == BUF_SZ) ep[i].len = 0;
                ssize_t r = read(ep[i].fd, ep[i].buf + ep[i].len, BUF_SZ - ep[i].len);
                if (r > 0) { ep[i].len += r; ep[i].last = now_ms(); }
                else if (ep[i].is_bt && (r == 0 || (errno != EAGAIN && errno != EINTR))) ep_close(i);
            }
        }
        dispatch();
        release();
    }
}
