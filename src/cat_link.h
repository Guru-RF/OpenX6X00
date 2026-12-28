/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI
 *
 *  Copyright (c) 2022-2023 Belousov Oleg aka R1CBU
 */

/*
 * The CI-V line of the CAT port (cat.cpp): the frames, the port's bytes, and one turn of the CAT thread, which
 * answers each request and sends the transceive frames (a frequency, mode or VFO the radio changed) between them.
 * Apart from the rest of cat.cpp so a host test runs it over a pty (tools/cat_link).
 *
 * A transceive frame waits while the line is busy (#387): from the first byte of a request until CAT_QUIET_MS
 * after its last byte or its answer. Hamlib writes its requests a byte at a time, 3 ms apart for this radio, and
 * reads its own request back first (the CI-V echo); a frame sent between those bytes came back where the echo
 * should be, Hamlib took it for a broken line, and with the knob turned rigctld closed and reopened the radio,
 * whose VFO probe swapped VFO A and B. The quiet time also covers the next request of a poll and a retry. The
 * frames that wait are folded, the last of each command in the order of the last ones: a knob turned during a
 * long poll leaves no backlog.
 *
 * With Bluetooth CAT on (btcat, the default on both radios) this port is btcat's pty, where a request arrives
 * whole: btcat holds the transceive frames back for each of its clients the same way.
 */

#pragma once

#include <algorithm>
#include <atomic>
#include <chrono>
#include <thread>
#include <cstdint>
#include <cstring>
#include <stdio.h>
#include <vector>

#include <unistd.h>

#include "common/queue.h"

#define FRAME_PRE 0xFE
#define FRAME_END 0xFD

#include "cat.h"
#define LOCAL_ADDRESS CAT_ADDRESS

#define FRAME_ADD_LEN 5 /* Header and end len */

/* No transceive frame for this long after the last byte from the computer or the last answer to it (#387): longer
 * than the gap between the requests of a poll and than Hamlib's wait before it tries a request again */
#define CAT_QUIET_MS 300

struct Frame {
    uint8_t dst_addr;
    uint8_t src_addr;
    uint8_t command;
    std::vector<uint8_t> data;

    Frame(uint8_t dst, uint8_t src, uint8_t command): dst_addr(dst), src_addr(src), command(command) {};

    Frame(const char * data, const uint16_t len): data(len - FRAME_ADD_LEN - 1) {
        dst_addr = data[2];
        src_addr = data[3];
        command = data[4];
        std::copy(&data[5], &data[len - 1], this->data.begin());
    };

    Frame(const Frame *req) {
        // Swap address
        dst_addr = req->src_addr;
        src_addr = LOCAL_ADDRESS;
        command  = req->command;
        data = req->data;
    }

    void set_code(uint8_t code) {
        set_payload_len(1);
        command = code;
    }

    void set_payload_len(size_t len) {
        data.resize(len - 1);
    }

    size_t get_len() const {
        return data.size() + 1 + FRAME_ADD_LEN;
    }

    std::vector<char> dump() const {
        std::vector<char> buf(data.size() + 1 + FRAME_ADD_LEN);
        buf[0] = FRAME_PRE;
        buf[1] = FRAME_PRE;
        buf[2] = dst_addr;
        buf[3] = src_addr;
        buf[4] = command;
        std::copy(data.begin(), data.end(), buf.begin() + 5);
        *--buf.end() = FRAME_END;
        return buf;
    }
};


class Connection {
    typedef std::chrono::steady_clock clock;

    int        fd;
    char       buf[1024];
    const char header[2] = {(char)FRAME_PRE, (char)FRAME_PRE};   /* char is signed on a PC */
    size_t     start=0;
    size_t     end=0;
    clock::time_point last_act = clock::now() - std::chrono::milliseconds(CAT_QUIET_MS);  /* quiet at first */

  protected:
    void write_buf(const char *buf, size_t len) {
        ssize_t l;
        while (len) {
            l = write(fd, buf, len);
            if (l < 0) {
                perror("Error during writing message");
                return;
            }
            len -= l;
        }
    }

  public:
    Connection(int fd) : fd(fd) {}
    Frame *feed() {
        if (start) {
            end -= start;
            memmove(buf, buf + start, end);
            start = 0;
        }
        while (1) {
            /* What is in the buffer first: frames that arrived together (a burst, a program that
             * does not wait for the answer) were answered one per later byte otherwise */
            if (end >= sizeof(header)) {
                char *frame_start = (char *)memmem(buf, end, header, sizeof(header));
                if (frame_start == NULL) {
                    // Move last byte to begin: it may be the first half of a header
                    buf[0] = buf[end - 1];
                    end    = 1;
                } else {
                    if (frame_start != buf) {
                        end -= frame_start - buf;
                        memmove(buf, frame_start, end);
                    }
                    if (end >= FRAME_ADD_LEN) {
                        char *end_pos = (char *)memchr(buf + FRAME_ADD_LEN, FRAME_END, end - FRAME_ADD_LEN);
                        /* A new FE FE before the end: what came before it was a request left halfway (a program
                         * that timed out), and the frame starts again there; it was read as one with it */
                        char *again = end_pos ? (char *)memmem(buf + 1, end_pos - buf - 1, header, sizeof(header))
                                              : NULL;
                        if (again) {
                            end -= again - buf;
                            memmove(buf, again, end);
                            continue;
                        }
                        if (end_pos) {
                            size_t frame_len = end_pos - buf + 1;
                            start            = frame_len;   /* what follows stays for the next call */
                            return new Frame(buf, frame_len);
                        }
                    }
                    if (end == sizeof(buf)) {
                        end = 0;    /* a header and no end in a full buffer: not a frame, dropped */
                    }
                }
            }
            int res = read(fd, buf + end, sizeof(buf) - end);
            if (res <= 0) {
                return nullptr;     /* nothing more now (or the port is gone) */
            }
            last_act = clock::now();
            end += res;
        }
    }

    /* A request answered: the quiet time counts from here too */
    void answered() {
        last_act = clock::now();
    }

    /* Whether a transceive frame may go out now (#387): not within CAT_QUIET_MS of the last byte in or answer
     * out, so not while a request is coming in either; one left halfway holds them that long after its last byte */
    bool quiet() const {
        return clock::now() - last_act >= std::chrono::milliseconds(CAT_QUIET_MS);
    }

    void send(const char * data, size_t len) {
        write_buf(data, len);
    }
    void send(const Frame * frame) {
        auto data = frame->dump();
        write_buf(data.data(), frame->get_len());
    }
};

/* A transceive frame waiting for a quiet line: an older one of the same command (00 frequency, 01 mode, 07 VFO)
 * goes, this one comes last */
static void cat_link_hold(std::vector<std::vector<char>> &held, std::vector<char> frame) {
    if (frame.size() > 4) {
        char cmd = frame[4];

        held.erase(std::remove_if(held.begin(), held.end(),
                                  [cmd](const std::vector<char> &f) { return f.size() > 4 && f[4] == cmd; }),
                   held.end());
    }
    held.push_back(std::move(frame));
}

/* One turn of the CAT thread: a request read is echoed (the CI-V bus's own echo, which Hamlib reads back) and
 * answered with what answer() makes of it; the transceive frames queued wait in held, folded, and go out when the
 * line is quiet. Returns whether it did anything, the thread sleeping otherwise */
template <typename Answer>
static bool cat_link_turn(Connection &conn, TSQueue<std::vector<char>> &notify, std::vector<std::vector<char>> &held,
                          Answer answer) {
    bool         did = false;
    const Frame *req = conn.feed();

    if (req) {
        did = true;
        conn.send(req);
        Frame *resp = answer(req);
        conn.send(resp);
        conn.answered();
        delete resp;
        delete req;
    }
    while (!notify.empty()) {
        cat_link_hold(held, notify.pop());
    }
    if (!held.empty() && conn.quiet()) {
        did = true;
        for (auto &f : held) {
            conn.send(f.data(), f.size());
        }
        held.clear();
    }
    return did;
}

/* The CAT thread's loop: turns, 10 ms apart while there is nothing to do; until *stop (a test), else for ever */
template <typename Answer>
static void cat_link_run(Connection &conn, TSQueue<std::vector<char>> &notify, Answer answer,
                         const std::atomic<bool> *stop = nullptr) {
    std::vector<std::vector<char>> held;

    while (!stop || !*stop) {
        if (!cat_link_turn(conn, notify, held, answer)) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    }
}
