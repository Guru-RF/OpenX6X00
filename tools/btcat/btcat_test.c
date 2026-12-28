/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - host test of the Bluetooth/USB CAT bridge (btcat/btcat.c, #387)
 *
 *  btcat's own main() runs in a thread with its system calls for the bind mount and Bluetooth wrapped: the USB
 *  port is a pty, the GUI's end is the pty btcat makes, and a Bluetooth client is a socket pair handed out by
 *  accept4. A GUI stand-in answers each request as v0.3.13.2's cat.cpp does (the echo at once, then FB) and, while
 *  the knob turns, sends a transceive frequency frame every 2 ms. A client talks as Hamlib 4.5.4 does to this
 *  radio (model 3087): it empties the line, writes a request a byte at a time 3 ms apart, wants its own request
 *  back first (the CI-V echo), then the answer, where a transceive frame may come first.
 *
 *  Cases:
 *    0. USB after boot: Test CAT, PTT on, an interrupted request and a complete PTT off, then a fresh session (#663)
 *    1. USB: 40 requests with the knob turning, each reads its echo first, then its answer
 *    2. Bluetooth: the same
 *    3. a Bluetooth client that only listens follows the knob while USB polls, and ends on the last frequency
 *    4. a read answered after 450 ms to a Bluetooth client, while USB at the same controller address (E0) waits
 *       behind it: each gets its own echo and answer, the late one too
 *    5. transceive frames during a Bluetooth request wait until after its answer, folded: the last mode, then the
 *       last frequency
 *    6. a client asks and goes, a new one takes its slot and asks: it gets its own echo and answer, never the
 *       late answer of the one before
 *    7. a request the GUI reads and loses (never answers): the next, from another client, is answered in time
 *  The first request of 1 and 2 is apart: one that starts after a quiet while can meet a frame already on its way,
 *  as on any line with transceive, and Hamlib tries it again.
 *
 *  `make compare` runs it on btcat.c of v0.3.13.2, where 1, 2, 4, 5 and 6 fail (3 and 7 pass there).
 *
 *  Copyright (c) 2026 RF.Guru
 */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <pty.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

int btcat_main(void);       /* btcat.c's main(), renamed by the Makefile */

static int fails;
#define CHECK(cond, ...) do { if (!(cond)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); \
                                             printf(__VA_ARGS__); printf("\n"); } } while (0)

static long ms_now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000L + t.tv_nsec / 1000000L;
}

static void sleep_ms(int ms) {
    struct timespec t = {ms / 1000, (ms % 1000) * 1000000L};
    nanosleep(&t, NULL);
}

/* ---- btcat's system calls ---- */
static char       gui_pts[64];              /* the pty btcat bind-mounts over the UART: the GUI's end */
static atomic_int mounted;
static int        accept_pipe[2] = {-1, -1};  /* the "listening socket": readable while a client waits */
static atomic_int next_client = -1;

int   __real_socket(int, int, int);
int   __real_setsockopt(int, int, int, const void *, socklen_t);
int   __real_bind(int, const struct sockaddr *, socklen_t);
int   __real_listen(int, int);
int   __real_accept4(int, struct sockaddr *, socklen_t *, int);
FILE *__real_fopen(const char *, const char *);

int __wrap_mount(const char *src, const char *target, const char *type, unsigned long flags, const void *data) {
    (void)target; (void)type; (void)flags; (void)data;
    snprintf(gui_pts, sizeof(gui_pts), "%s", src);
    atomic_store(&mounted, 1);
    return 0;
}

int __wrap_umount2(const char *target, int flags) {
    (void)target; (void)flags;
    errno = EINVAL;
    return -1;
}

int __wrap_socket(int domain, int type, int protocol) {
    return domain == 31 /* AF_BLUETOOTH */ ? accept_pipe[0] : __real_socket(domain, type, protocol);
}

int __wrap_setsockopt(int fd, int level, int name, const void *v, socklen_t l) {
    return fd == accept_pipe[0] ? 0 : __real_setsockopt(fd, level, name, v, l);
}

int __wrap_bind(int fd, const struct sockaddr *a, socklen_t l) {
    return fd == accept_pipe[0] ? 0 : __real_bind(fd, a, l);
}

int __wrap_listen(int fd, int n) {
    return fd == accept_pipe[0] ? 0 : __real_listen(fd, n);
}

int __wrap_accept4(int fd, struct sockaddr *a, socklen_t *l, int flags) {
    char c;
    int  s;
    if (fd != accept_pipe[0]) return __real_accept4(fd, a, l, flags);
    if (read(accept_pipe[0], &c, 1) != 1 || (s = atomic_exchange(&next_client, -1)) < 0) {
        errno = EAGAIN;
        return -1;
    }
    return s;
}

FILE *__wrap_fopen(const char *path, const char *mode) {
    return __real_fopen(strcmp(path, "/tmp/btcat.clients") ? path : "/dev/null", mode);
}

static void *run_btcat(void *arg) {
    (void)arg;
    btcat_main();
    return NULL;
}

/* ---- the GUI stand-in ---- */
static int         gui_fd = -1;
static atomic_int  turning;                 /* a transceive frequency frame every 2 ms */
static atomic_int  answer_delay;            /* ms from a request's echo to its answer */
static atomic_int  burst;                   /* with the next request: 20 frequencies, a mode, 5 frequencies */
static atomic_int  read_replies;            /* answer a read: the command and one byte of data, not FB */
static atomic_int  drop_next;               /* the next request is read and lost: no echo, no answer */
static atomic_int  ptt, presses;            /* PTT seen at the GUI, and how many times it was asked on */
static atomic_uint freq = 14074000;         /* the last frequency sent */

static void put_bcd(uint8_t *p, uint32_t hz) {
    for (int i = 0; i < 5; i++) {
        p[i] = (uint8_t)((hz % 10) | ((hz / 10 % 10) << 4));
        hz /= 100;
    }
}

static uint32_t get_bcd(const uint8_t *p) {
    uint32_t v = 0, m = 1;
    for (int i = 0; i < 5; i++, m *= 100) v += (p[i] & 0x0F) * m + (p[i] >> 4) * m * 10;
    return v;
}

static size_t freq_frame(uint8_t *f, uint32_t hz) {
    f[0] = 0xFE; f[1] = 0xFE; f[2] = 0x00; f[3] = 0xA4; f[4] = 0x00;
    put_bcd(f + 5, hz);
    f[10] = 0xFD;
    return 11;
}

static size_t mode_frame(uint8_t *f, uint8_t mode) {
    f[0] = 0xFE; f[1] = 0xFE; f[2] = 0x00; f[3] = 0xA4; f[4] = 0x01; f[5] = mode; f[6] = 0xFD;
    return 7;
}

static void gui_write(const uint8_t *p, size_t n) {
    while (n) {
        ssize_t w = write(gui_fd, p, n);
        if (w > 0) {
            p += w;
            n -= (size_t)w;
        } else {
            struct pollfd pf = {gui_fd, POLLOUT, 0};
            poll(&pf, 1, 10);
        }
    }
}

static void *gui_thread(void *arg) {
    uint8_t rx[1024], ans[8], f[16];
    size_t  n = 0, ans_len = 0;
    long    ans_due  = -1;
    long    knob_due = ms_now();
    (void)arg;
    for (;;) {
        struct pollfd pf = {gui_fd, POLLIN, 0};
        poll(&pf, 1, 1);
        ssize_t r = read(gui_fd, rx + n, sizeof(rx) - n);
        if (r > 0) n += (size_t)r;
        while (ans_due < 0) {               /* one request at a time, as the GUI's CAT thread (cat_link.h) */
            size_t s = 0, e, p;
            while (s + 1 < n && !(rx[s] == 0xFE && rx[s + 1] == 0xFE)) s++;
            for (e = s + 5; e < n && rx[e] != 0xFD; e++) {}     /* FE FE dst src cmd .. FD: 6 bytes at least */
            if (e >= n) break;
            for (p = s + 1; p + 1 < e && !(rx[p] == 0xFE && rx[p + 1] == 0xFE); p++) {}
            if (p + 1 < e) {                /* FE FE inside: the GUI starts again there */
                memmove(rx, rx + p, n - p);
                n -= p;
                continue;
            }
            if (atomic_exchange(&drop_next, 0)) {     /* read, then lost (the GUI went): no echo, no answer */
                memmove(rx, rx + e + 1, n - e - 1);
                n -= e + 1;
                continue;
            }
            gui_write(rx + s, e + 1 - s);    /* the echo */
            if (e == s + 7 && rx[s + 4] == 0x1C && rx[s + 5] == 0 && rx[s + 6] <= 1) {
                atomic_store(&ptt, rx[s + 6]);
                if (rx[s + 6]) atomic_fetch_add(&presses, 1);
            }
            ans[0] = 0xFE; ans[1] = 0xFE; ans[2] = rx[s + 3]; ans[3] = 0xA4;    /* to the request's address */
            if (atomic_load(&read_replies)) {     /* a read: the command and its data */
                ans[4] = rx[s + 4]; ans[5] = rx[s + 4] ^ 0x5A; ans[6] = 0xFD; ans_len = 7;
            } else {
                ans[4] = 0xFB; ans[5] = 0xFD; ans_len = 6;
            }
            memmove(rx, rx + e + 1, n - e - 1);
            n -= e + 1;
            if (atomic_exchange(&burst, 0)) {
                for (int k = 0; k < 20; k++) gui_write(f, freq_frame(f, 7080000 + k * 10));
                gui_write(f, mode_frame(f, 0x01));
                for (int k = 20; k < 25; k++) gui_write(f, freq_frame(f, 7080000 + k * 10));
            }
            int d = atomic_exchange(&answer_delay, 0);      /* for this request only */
            if (d) ans_due = ms_now() + d;
            else gui_write(ans, ans_len);
        }
        if (ans_due >= 0 && ms_now() >= ans_due) {
            gui_write(ans, ans_len);
            ans_due = -1;
        }
        if (atomic_load(&turning) && ms_now() >= knob_due) {
            gui_write(f, freq_frame(f, atomic_fetch_add(&freq, 10) + 10));
            knob_due = ms_now() + 2;
        }
    }
    return NULL;
}

/* ---- a client ---- */
typedef struct {
    int     fd;
    uint8_t rx[8192];
    size_t  n;
} host_t;

static void host_flush(host_t *h) {
    uint8_t b[512];
    while (read(h->fd, b, sizeof(b)) > 0) {}
    h->n = 0;
}

static void host_write_paced(host_t *h, const uint8_t *f, size_t n, int gap_ms) {
    for (size_t i = 0; i < n; i++) {
        while (write(h->fd, f + i, 1) != 1) sleep_ms(1);
        if (gap_ms) sleep_ms(gap_ms);
    }
}

/* The next whole frame FE FE .. FD into out: its length, or 0 after timeout_ms */
static size_t host_frame(host_t *h, uint8_t *out, int timeout_ms) {
    long t0 = ms_now();
    for (;;) {
        size_t s = 0;
        while (s + 1 < h->n && !(h->rx[s] == 0xFE && h->rx[s + 1] == 0xFE)) s++;
        for (size_t e = s + 2; e < h->n; e++) {
            if (h->rx[e] == 0xFD && e >= s + 5) {
                size_t fl = e + 1 - s;
                memcpy(out, h->rx + s, fl);
                memmove(h->rx, h->rx + e + 1, h->n - e - 1);
                h->n -= e + 1;
                return fl;
            }
        }
        long left = timeout_ms - (ms_now() - t0);
        if (left <= 0) return 0;
        struct pollfd p = {h->fd, POLLIN, 0};
        if (poll(&p, 1, (int)left) > 0) {
            if (h->n == sizeof(h->rx)) h->n = 0;
            ssize_t r = read(h->fd, h->rx + h->n, sizeof(h->rx) - h->n);
            if (r > 0) h->n += (size_t)r;
        }
    }
}

static const uint8_t req03[6] = {0xFE, 0xFE, 0x70, 0xE0, 0x03, 0xFD};
static const uint8_t rd03[6]  = {0xFE, 0xFE, 0x70, 0xE0, 0x03, 0xFD};      /* read the frequency */
static const uint8_t rd04[6]  = {0xFE, 0xFE, 0x70, 0xE0, 0x04, 0xFD};      /* read the mode */

/* A client's frames for its read req, transceive ones skipped: the first must be its echo, the next its answer
 * (to E0, from A4, the same command); *first: the command of the first frame when that was not the echo */
static void own_frames(host_t *h, const uint8_t *req, int timeout_ms, int *echo, int *ans, uint8_t *first) {
    uint8_t f[64];
    size_t  fl;
    do { fl = host_frame(h, f, timeout_ms); } while (fl && f[2] == 0x00 && f[3] == 0xA4);
    *echo = fl == 6 && !memcmp(f, req, 6);
    if (!*echo) {
        if (first && fl > 4) *first = f[4];
        return;
    }
    do { fl = host_frame(h, f, timeout_ms); } while (fl && f[2] == 0x00 && f[3] == 0xA4);
    *ans = fl == 7 && f[2] == 0xE0 && f[3] == 0xA4 && f[4] == req[4] && f[5] == (req[4] ^ 0x5A);
}

/* n requests as Hamlib makes them: how many read something else where their echo should be, the first apart */
static int polls(host_t *h, int n, int *bad_answer, int *first) {
    /* 25 00, 26 00, 1A 03, 03: what an 'fmv' poll sends */
    static const uint8_t reqs[4][7] = {{0xFE, 0xFE, 0x70, 0xE0, 0x25, 0x00, 0xFD}, {0xFE, 0xFE, 0x70, 0xE0, 0x26, 0x00, 0xFD},
                                       {0xFE, 0xFE, 0x70, 0xE0, 0x1A, 0x03, 0xFD}, {0xFE, 0xFE, 0x70, 0xE0, 0x03, 0xFD, 0}};
    static const size_t  lens[4]    = {7, 7, 7, 6};
    uint8_t              f[64];
    int                  bad = 0;
    for (int i = 0; i < n; i++) {
        const uint8_t *req = reqs[i % 4];
        size_t         rl  = lens[i % 4], fl;
        host_flush(h);
        host_write_paced(h, req, rl, 3);
        fl = host_frame(h, f, 1000);
        if (fl != rl || memcmp(f, req, rl)) {
            if (i == 0) *first = 1;
            else bad++;
            continue;
        }
        do { fl = host_frame(h, f, 1000); } while (fl && f[2] == 0x00);
        if (fl != 6 || f[2] != 0xE0 || f[3] != 0xA4 || f[4] != 0xFB) (*bad_answer)++;
    }
    return bad;
}

static int bt_connect(void) {
    int sv[2];
    if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK, 0, sv) < 0) return -1;
    atomic_store(&next_client, sv[0]);
    if (write(accept_pipe[1], "c", 1) != 1) return -1;
    for (int i = 0; i < 200 && atomic_load(&next_client) >= 0; i++) sleep_ms(5);
    return sv[1];
}

int main(void) {
    int            usb_host, usb_radio;
    char           usb_name[64];
    struct termios t;
    pthread_t      bt, gt;
    uint8_t        f[64];
    size_t         fl;

    setvbuf(stdout, NULL, _IOLBF, 0);
    if (openpty(&usb_host, &usb_radio, usb_name, NULL, NULL) < 0 || pipe2(accept_pipe, O_NONBLOCK) < 0) {
        perror("openpty/pipe");
        return 2;
    }
    tcgetattr(usb_host, &t);
    cfmakeraw(&t);
    tcsetattr(usb_host, TCSANOW, &t);
    fcntl(usb_host, F_SETFL, O_NONBLOCK);
    setenv("BTCAT_UART", usb_name, 1);

    pthread_create(&bt, NULL, run_btcat, NULL);
    for (int i = 0; i < 200 && !atomic_load(&mounted); i++) sleep_ms(5);
    if (!atomic_load(&mounted) || (gui_fd = open(gui_pts, O_RDWR | O_NOCTTY | O_NONBLOCK)) < 0) {
        printf("FAIL: btcat did not start\n");
        return 1;
    }
    tcgetattr(gui_fd, &t);
    cfmakeraw(&t);
    tcsetattr(gui_fd, TCSANOW, &t);
    host_t *usb = calloc(1, sizeof(host_t)), *bt1 = calloc(1, sizeof(host_t)), *bt2 = calloc(1, sizeof(host_t));
    usb->fd = usb_host;

    /* 0. After the X6200's post-update power-off, S94btcat has the UART before S95gui starts reading.
     * Let Test CAT arrive in that gap. No serial trace in #663: model a first release interrupted
     * before its end byte, then a complete retry. */
    for (int session = 1; session <= 2; session++) {
        int echo = 0, answer = 0;
        if (session == 2) {
            /* A last poll at disconnect. The UART stays open across a USB replug. Its late answer
             * must not reach Test CAT in a fresh session using the same controller address. */
            atomic_store(&answer_delay, 450);
            host_write_paced(usb, rd04, sizeof(rd04), 3);
            CHECK(host_frame(usb, f, 500) == sizeof(rd04) && !memcmp(f, rd04, sizeof(rd04)), "last poll echo");
            sleep_ms(330);   /* past the bridge's 300 ms request timeout */
        }
        host_flush(usb);
        atomic_store(&read_replies, 1);
        host_write_paced(usb, rd03, sizeof(rd03), 3);
        if (session == 1) pthread_create(&gt, NULL, gui_thread, NULL);
        own_frames(usb, rd03, 500, &echo, &answer, NULL);
        atomic_store(&read_replies, 0);
        CHECK(echo && answer, "USB session %d Test CAT: echo %d, answer %d", session, echo, answer);

        for (int on = 1; on >= 0; on--) {
            uint8_t req[] = {0xFE, 0xFE, 0x70, 0xE0, 0x1C, 0x00, on, 0xFD};
            const uint8_t ok[] = {0xFE, 0xFE, 0xE0, 0xA4, 0xFB, 0xFD};
            if (session == 1 && !on) {
                host_write_paced(usb, req, sizeof(req) - 1, 3);
                sleep_ms(1050);    /* past the bridge's wait for a partial request */
                host_flush(usb);
            }
            host_write_paced(usb, req, sizeof(req), 3);
            echo = host_frame(usb, f, 500) == sizeof(req) && !memcmp(f, req, sizeof(req));
            answer = host_frame(usb, f, 500) == sizeof(ok) && !memcmp(f, ok, sizeof(ok));
            CHECK(echo && answer && ptt == on && presses == session,
                  "USB session %d PTT %d: echo %d, answer %d, GUI PTT %d, presses %d",
                  session, on, echo, answer, atomic_load(&ptt), atomic_load(&presses));
        }
    }

    /* 1. USB */
    {
        int bad_answer = 0, first = 0;
        atomic_store(&turning, 1);
        sleep_ms(50);
        int bad = polls(usb, 40, &bad_answer, &first);
        atomic_store(&turning, 0);
        printf("  USB: %d of 39 requests read a transceive frame where their echo should be%s\n", bad,
               first ? " (and the first)" : "");
        CHECK(bad == 0 && bad_answer == 0, "USB: %d bad echoes, %d bad answers", bad, bad_answer);
    }

    /* 2. Bluetooth */
    bt1->fd = bt_connect();
    {
        int bad_answer = 0, first = 0;
        sleep_ms(50);
        atomic_store(&turning, 1);
        sleep_ms(50);
        int bad = polls(bt1, 40, &bad_answer, &first);
        atomic_store(&turning, 0);
        printf("  Bluetooth: %d of 39 requests read a transceive frame where their echo should be%s\n", bad,
               first ? " (and the first)" : "");
        CHECK(bad == 0 && bad_answer == 0, "Bluetooth: %d bad echoes, %d bad answers", bad, bad_answer);
    }

    /* 3. a Bluetooth client that only listens, while USB polls */
    bt2->fd = bt_connect();
    {
        int      bad_answer = 0, first = 0, got = 0;
        uint32_t last_got   = 0;
        sleep_ms(400);
        host_flush(bt2);
        atomic_store(&turning, 1);
        polls(usb, 20, &bad_answer, &first);
        atomic_store(&turning, 0);
        sleep_ms(20);
        uint32_t last_sent = atomic_load(&freq);
        sleep_ms(500);
        while ((fl = host_frame(bt2, f, 100)))
            if (fl == 11 && f[2] == 0x00 && f[4] == 0x00) {
                got++;
                last_got = get_bcd(f + 5);
            }
        printf("  a Bluetooth listener got %d frequency frames while USB polled\n", got);
        CHECK(got >= 100 && last_got == last_sent, "a Bluetooth listener: %d frames, ends on %u, not %u", got,
              last_got, last_sent);
    }

    /* 4. a read answered after 450 ms to Bluetooth, while USB (the same controller address) waits behind it */
    {
        sleep_ms(400);
        host_flush(bt1);
        host_flush(usb);
        atomic_store(&read_replies, 1);
        atomic_store(&answer_delay, 450);
        host_write_paced(bt1, rd03, 6, 0);
        sleep_ms(50);
        host_write_paced(usb, rd04, 6, 0);
        int a_echo = 0, a_ans = 0, b_echo = 0, b_ans = 0;
        uint8_t b_first = 0;
        own_frames(bt1, rd03, 2000, &a_echo, &a_ans, NULL);
        own_frames(usb, rd04, 2000, &b_echo, &b_ans, &b_first);
        atomic_store(&read_replies, 0);
        CHECK(b_echo && b_ans, "USB behind a late Bluetooth answer: its own echo %d and answer %d (it read a frame "
              "of command %02x first)", b_echo, b_ans, b_first);
        CHECK(a_echo && a_ans, "the late answer reached the Bluetooth client that asked: echo %d, answer %d", a_echo,
              a_ans);
    }

    /* 5. transceive frames during a Bluetooth request: after its answer, folded */
    {
        uint8_t e[64], a[64], m[64], q[64], z[64];
        size_t  el, al, ml, ql, zl;
        sleep_ms(400);
        host_flush(bt1);
        atomic_store(&answer_delay, 100);
        atomic_store(&burst, 1);
        host_write_paced(bt1, req03, 6, 0);
        el = host_frame(bt1, e, 300);
        al = host_frame(bt1, a, 500);
        ml = host_frame(bt1, m, 800);
        ql = host_frame(bt1, q, 300);
        zl = host_frame(bt1, z, 200);
        atomic_store(&answer_delay, 0);
        CHECK(el == 6 && !memcmp(e, req03, 6) && al == 6 && a[2] == 0xE0 && a[4] == 0xFB,
              "a Bluetooth request with frames on the way: the echo, then its answer (read %zu then %zu bytes, %02x)",
              el, al, al > 4 ? a[4] : 0);
        CHECK(ml == 7 && m[4] == 0x01 && m[5] == 0x01 && ql == 11 && q[4] == 0x00 && get_bcd(q + 5) == 7080240 && !zl,
              "after the answer: the last mode, then the last frequency, then nothing (%zu, %zu, %zu bytes)", ml, ql, zl);
    }

    /* 6. a client asks and goes, a new one takes its slot and asks: the late answer is not the new one's */
    {
        host_t *gone = calloc(1, sizeof(host_t)), *next = calloc(1, sizeof(host_t));
        int     c_echo = 0, c_ans = 0;
        uint8_t c_first = 0;
        sleep_ms(400);
        atomic_store(&read_replies, 1);
        atomic_store(&answer_delay, 450);
        gone->fd = bt_connect();
        sleep_ms(50);
        host_write_paced(gone, rd03, 6, 0);
        sleep_ms(50);
        close(gone->fd);
        sleep_ms(50);
        next->fd = bt_connect();
        sleep_ms(50);
        host_write_paced(next, rd04, 6, 0);
        own_frames(next, rd04, 2000, &c_echo, &c_ans, &c_first);
        atomic_store(&read_replies, 0);
        CHECK(c_echo && c_ans, "a new client on the slot of one that left: its own echo %d and answer %d (it read a "
              "frame of command %02x first)", c_echo, c_ans, c_first);
        close(next->fd);
    }

    /* 7. a request the GUI never answers (read, then lost): the next one, from another client, still goes */
    {
        int  u_echo = 0, u_ans = 0;
        long t0;
        sleep_ms(400);
        host_flush(usb);
        host_flush(bt1);
        atomic_store(&read_replies, 1);
        atomic_store(&drop_next, 1);
        host_write_paced(bt1, rd03, 6, 0);
        sleep_ms(20);
        t0 = ms_now();
        host_write_paced(usb, rd04, 6, 0);
        own_frames(usb, rd04, 1500, &u_echo, &u_ans, NULL);
        long ms = ms_now() - t0;
        fl = host_frame(bt1, f, 200);
        atomic_store(&read_replies, 0);
        CHECK(u_echo && u_ans && ms < 600, "after a lost request: the next one's echo %d, answer %d, in %ld ms",
              u_echo, u_ans, ms);
        CHECK(!fl, "the client whose request was lost got a frame of %zu bytes", fl);
    }

    printf("%s: btcat (%d failed)\n", fails ? "FAIL" : "ok", fails);
    fflush(stdout);
    _exit(fails ? 1 : 0);
}
