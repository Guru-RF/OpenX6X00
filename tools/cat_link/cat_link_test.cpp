/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - host test of the CAT port's CI-V line (src/cat_link.h, #387)
 *
 *  The CAT thread's own loop (cat_link_run) on one side of a pty, and on the other a program that talks as Hamlib
 *  4.5.4 does to this radio (model 3087): it empties the line, writes a request a byte at a time 3 ms apart (the
 *  backend's write_delay), reads the next frame and wants it to be its own request (the CI-V echo), then reads the
 *  answer, where a transceive frame (to 00) may come first. Meanwhile the radio's knob turns: a transceive
 *  frequency frame queued every 2 ms, as the GUI's observers queue them.
 *
 *  Cases:
 *    1. 60 such requests with the knob turning: every one reads its echo first, then its answer
 *    2. a transceive frame on a quiet line goes out at once (within 50 ms)
 *    3. one queued just after an answer waits CAT_QUIET_MS, then goes
 *    4. a request that stops halfway holds the frames back CAT_QUIET_MS after its last byte, not for ever
 *    5. two requests written together (after the half one) are both echoed and answered, in order
 *    6. frames queued while the line is busy are folded: the last mode, then the last frequency
 *    7. the CAT thread's loop of v0.3.13.2, as a check that case 1 finds the fault: there requests read a
 *       transceive frame where their echo should be
 *
 *  Copyright (c) 2026 RF.Guru
 */

#include "cat_link.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>
#include <vector>

#include <fcntl.h>
#include <poll.h>
#include <pty.h>
#include <termios.h>
#include <unistd.h>

#define CODE_OK 0xFB

typedef std::vector<uint8_t> bytes;
typedef std::chrono::steady_clock clk;

static int fails;

#define CHECK(cond, ...) do { if (!(cond)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); \
                                             printf(__VA_ARGS__); printf("\n"); } } while (0)

static long ms_since(clk::time_point t) {
    return std::chrono::duration_cast<std::chrono::milliseconds>(clk::now() - t).count();
}

static std::string hex(const bytes &b) {
    std::string s;
    char        x[4];
    for (uint8_t c : b) { snprintf(x, sizeof(x), "%02x ", c); s += x; }
    return s;
}

/* The computer's side of the line */
struct Host {
    int   fd;
    bytes rx;

    /* Hamlib's rig_flush: what came before the request is thrown away */
    void flush() {
        uint8_t b[256];
        while (read(fd, b, sizeof(b)) > 0) {}
        rx.clear();
    }

    void write_paced(const bytes &frame, int gap_ms) {
        for (uint8_t c : frame) {
            if (write(fd, &c, 1) != 1) perror("write");
            if (gap_ms) std::this_thread::sleep_for(std::chrono::milliseconds(gap_ms));
        }
    }

    /* The next whole frame, FE FE .. FD, or empty after timeout_ms */
    bytes frame(int timeout_ms) {
        auto t0 = clk::now();
        while (true) {
            size_t s = 0;
            while (s + 1 < rx.size() && !(rx[s] == FRAME_PRE && rx[s + 1] == FRAME_PRE)) s++;
            for (size_t e = s + 2; e < rx.size(); e++) {
                if (rx[e] == FRAME_END && e >= s + FRAME_ADD_LEN) {
                    bytes f(rx.begin() + s, rx.begin() + e + 1);
                    rx.erase(rx.begin(), rx.begin() + e + 1);
                    return f;
                }
            }
            long left = timeout_ms - ms_since(t0);
            if (left <= 0) return {};
            struct pollfd p = {fd, POLLIN, 0};
            if (poll(&p, 1, left) > 0) {
                uint8_t b[256];
                ssize_t n = read(fd, b, sizeof(b));
                if (n > 0) rx.insert(rx.end(), b, b + n);
            }
        }
    }
};

static bytes freq_frame(uint32_t hz) {
    bytes f = {FRAME_PRE, FRAME_PRE, 0x00, LOCAL_ADDRESS, 0x00};
    for (int i = 0; i < 5; i++) {
        f.push_back((uint8_t)((hz % 10) | ((hz / 10 % 10) << 4)));
        hz /= 100;
    }
    f.push_back(FRAME_END);
    return f;
}

static bytes mode_frame(uint8_t mode) {
    return {FRAME_PRE, FRAME_PRE, 0x00, LOCAL_ADDRESS, 0x01, mode, FRAME_END};
}

static void push(TSQueue<std::vector<char>> &q, const bytes &f) {
    q.push(std::vector<char>(f.begin(), f.end()));
}

/* A pty for the CAT port, opened as cat_init() opens it */
static bool open_line(int *radio_fd, int *host_fd) {
    if (openpty(host_fd, radio_fd, nullptr, nullptr, nullptr) < 0) {
        perror("openpty");
        return false;
    }
    struct termios t;
    tcgetattr(*radio_fd, &t);
    cfmakeraw(&t);
    tcsetattr(*radio_fd, TCSANOW, &t);
    fcntl(*radio_fd, F_SETFL, O_NONBLOCK);
    fcntl(*host_fd, F_SETFL, O_NONBLOCK);
    return true;
}

/* Every request answered OK, as process_req() answers a set */
static Frame *answer_ok(const Frame *req) {
    Frame *resp = new Frame(req);
    resp->set_code(CODE_OK);
    return resp;
}

/* The CAT thread of v0.3.13.2 (cat.cpp): every queued transceive frame went out at each turn */
static void legacy_run(Connection &conn, TSQueue<std::vector<char>> &notify, const std::atomic<bool> &stop) {
    while (!stop) {
        bool         sleep = true;
        const Frame *req   = conn.feed();
        if (req) {
            sleep = false;
            conn.send(req);
            Frame *resp = answer_ok(req);
            conn.send(resp);
            delete resp;
            delete req;
        }
        while (!notify.empty()) {
            sleep     = false;
            auto data = notify.pop();
            conn.send(data.data(), data.size());
        }
        if (sleep) std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
}

/* n of Hamlib's transactions while the knob turns. Returns how many read something else where their echo should
 * be, the first apart (*first): a request that starts after a quiet while can meet a frame already on its way, as
 * on any line with transceive, and Hamlib tries it again */
static int hamlib_polls(Host &host, TSQueue<std::vector<char>> &notify, int n, int *bad_answer, bool *first) {
    std::atomic<bool> turning{true};
    std::thread knob([&] {
        uint32_t hz = 14074000;
        while (turning) {
            push(notify, freq_frame(hz += 10));
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
    });
    /* 25 00 (the selected VFO's frequency), 26 00, 1A 03, 03: what an 'fmv' poll sends */
    static const bytes reqs[] = {{0xFE, 0xFE, 0x70, 0xE0, 0x25, 0x00, 0xFD}, {0xFE, 0xFE, 0x70, 0xE0, 0x26, 0x00, 0xFD},
                                 {0xFE, 0xFE, 0x70, 0xE0, 0x1A, 0x03, 0xFD}, {0xFE, 0xFE, 0x70, 0xE0, 0x03, 0xFD}};
    int bad_echo = 0;
    for (int i = 0; i < n; i++) {
        const bytes &req = reqs[i % 4];
        host.flush();
        host.write_paced(req, 3);
        bytes echo = host.frame(1000);
        if (echo != req) {
            if (i == 0) {
                *first = true;
            } else if (bad_echo++ < 3) {
                printf("  request %d: wanted the echo %s, read %s\n", i, hex(req).c_str(), hex(echo).c_str());
            }
            continue;
        }
        bytes ans;
        do { ans = host.frame(1000); } while (!ans.empty() && ans[2] == 0x00);     /* transceive frames */
        if (ans.size() != 6 || ans[2] != 0xE0 || ans[3] != LOCAL_ADDRESS || ans[4] != CODE_OK) (*bad_answer)++;
    }
    turning = false;
    knob.join();
    return bad_echo;
}

int main() {
    int radio_fd, host_fd;
    if (!open_line(&radio_fd, &host_fd)) return 2;

    Connection                  conn(radio_fd);
    TSQueue<std::vector<char>>  notify;
    std::atomic<bool>           stop{false};
    std::atomic<int>            answered{0};

    std::thread cat([&] {
        cat_link_run(conn, notify, [&](const Frame *req) {
            answered++;
            return answer_ok(req);
        }, &stop);
    });

    Host host = {host_fd, {}};

    /* 1. Hamlib's transactions while the knob turns */
    {
        int  bad_answer = 0;
        bool first      = false;
        int  bad_echo   = hamlib_polls(host, notify, 60, &bad_answer, &first);
        CHECK(bad_echo == 0, "%d of 59 requests read a transceive frame where their echo should be", bad_echo);
        CHECK(bad_answer == 0, "%d of 60 requests had no OK answer", bad_answer);
        if (first) printf("  (the first request met a frame already on its way)\n");
    }

    /* The knob's frames, left over, go out on the quiet line */
    std::this_thread::sleep_for(std::chrono::milliseconds(CAT_QUIET_MS + 200));
    host.flush();

    /* 2. on a quiet line at once */
    {
        auto t0 = clk::now();
        push(notify, freq_frame(7074000));
        bytes f  = host.frame(500);
        long  ms = ms_since(t0);
        CHECK(f == freq_frame(7074000), "a transceive frame on a quiet line: read %s", hex(f).c_str());
        CHECK(ms < 50, "a transceive frame on a quiet line took %ld ms", ms);
    }

    /* 3. just after an answer: CAT_QUIET_MS later */
    {
        bytes req = {0xFE, 0xFE, 0x70, 0xE0, 0x03, 0xFD};
        host.write_paced(req, 0);
        bytes echo = host.frame(500);
        bytes ans  = host.frame(500);
        auto  t0   = clk::now();
        push(notify, freq_frame(7075000));
        bytes f  = host.frame(CAT_QUIET_MS + 500);
        long  ms = ms_since(t0);
        CHECK(echo == req && ans.size() == 6, "a request: echo %s, answer %s", hex(echo).c_str(), hex(ans).c_str());
        CHECK(f == freq_frame(7075000), "the frame after an answer: read %s", hex(f).c_str());
        CHECK(ms >= CAT_QUIET_MS - 5 && ms < CAT_QUIET_MS + 60, "the frame after an answer came after %ld ms, not about %d",
              ms, CAT_QUIET_MS);
    }

    /* 4. a request stopped halfway: held CAT_QUIET_MS after its last byte, then sent */
    {
        host.write_paced({0xFE, 0xFE, 0x70}, 0);
        std::this_thread::sleep_for(std::chrono::milliseconds(15));     /* the CAT thread has read them */
        auto t0 = clk::now();
        push(notify, freq_frame(7076000));
        bytes f  = host.frame(CAT_QUIET_MS + 500);
        long  ms = ms_since(t0);
        CHECK(f == freq_frame(7076000), "the frame after half a request: read %s", hex(f).c_str());
        CHECK(ms >= CAT_QUIET_MS - 40 && ms < CAT_QUIET_MS + 100,
              "the frame after half a request came after %ld ms, not about %d", ms, CAT_QUIET_MS - 15);
    }

    /* 5. two requests in one write: both echoed and answered, in order (the half one before is dropped) */
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        host.flush();
        bytes a = {0xFE, 0xFE, 0x70, 0xE0, 0x03, 0xFD}, b = {0xFE, 0xFE, 0x70, 0xE0, 0x04, 0xFD}, both = a;
        both.insert(both.end(), b.begin(), b.end());
        int before = answered;
        host.write_paced(both, 0);
        bytes e1 = host.frame(500), r1 = host.frame(500), e2 = host.frame(500), r2 = host.frame(500);
        CHECK(e1 == a && e2 == b, "two requests together: echoes %s, %s", hex(e1).c_str(), hex(e2).c_str());
        CHECK(r1.size() == 6 && r2.size() == 6 && answered - before == 2, "two requests together: %d answered",
              (int)answered - before);
    }

    /* 6. queued while the line is busy: folded to the last of each command, in the order of the last ones */
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(CAT_QUIET_MS + 100));
        host.flush();
        bytes req = {0xFE, 0xFE, 0x70, 0xE0, 0x03, 0xFD};
        host.write_paced(req, 0);
        bytes echo = host.frame(500), ans = host.frame(500);
        for (int k = 0; k < 20; k++) push(notify, freq_frame(7080000 + k * 10));
        push(notify, mode_frame(0x01));
        for (int k = 20; k < 25; k++) push(notify, freq_frame(7080000 + k * 10));
        bytes f1 = host.frame(CAT_QUIET_MS + 300), f2 = host.frame(200), f3 = host.frame(150);
        CHECK(echo == req && ans.size() == 6, "a request: echo %s, answer %s", hex(echo).c_str(), hex(ans).c_str());
        CHECK(f1 == mode_frame(0x01) && f2 == freq_frame(7080240) && f3.empty(),
              "the frames that waited: read %s, then %s, then %s", hex(f1).c_str(), hex(f2).c_str(), hex(f3).c_str());
    }

    stop = true;
    cat.join();

    /* 7. the loop of v0.3.13.2 on a line of its own: case 1 must find the fault there */
    {
        int r2, h2;
        if (open_line(&r2, &h2)) {
            Connection                 conn2(r2);
            TSQueue<std::vector<char>> notify2;
            std::atomic<bool>          stop2{false};
            std::thread                old([&] { legacy_run(conn2, notify2, stop2); });
            Host                       host2 = {h2, {}};
            int                        bad_answer2 = 0;
            bool                       first2      = false;
            int                        bad2        = hamlib_polls(host2, notify2, 60, &bad_answer2, &first2);
            stop2 = true;
            old.join();
            printf("  the loop of v0.3.13.2: %d of 59 requests read a transceive frame where their echo should be\n", bad2);
            CHECK(bad2 > 0, "the loop of v0.3.13.2 passed case 1: case 1 does not find the fault");
        } else {
            fails++;
        }
    }

    printf("%s: cat_link (%d failed)\n", fails ? "FAIL" : "ok", fails);
    return fails ? 1 : 0;
}
