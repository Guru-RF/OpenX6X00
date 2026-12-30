// SPDX-License-Identifier: Artistic-2.0
// OpenX6X00's outbound Winlink host for Data2G. The GUI owns the radio.
#include "host/host.hpp"
#include "util/pool.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <string>

#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/file.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

namespace {
using namespace std::chrono;
using namespace data2g;
using Clock = steady_clock;
static_assert(config::FS == 8000);
constexpr int samples = 160; // 20 ms at the engine's native 8000 Hz

// src/winlink.c protocol 2. One send per packet, including the last partial TX block.
struct Packet {
    char type;
    uint8_t arg;
    uint16_t n;
    int16_t pcm[samples];
};
static_assert(sizeof(Packet) == 4 + 2 * samples);

void send_packet(int gui, const Packet &p) {
    const int size = 4 + 2 * p.n;
    if (send(gui, &p, size, MSG_NOSIGNAL | MSG_DONTWAIT) != size)
        throw std::runtime_error("GUI socket closed or full");
}

int connect_gui(const char *path) {
    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    if (std::string_view(path).size() >= sizeof(addr.sun_path))
        throw std::runtime_error("GUI socket path too long");
    strcpy(addr.sun_path, path);
    int fd = socket(AF_UNIX, SOCK_SEQPACKET, 0);
    if (fd < 0 || connect(fd, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)))
        throw std::runtime_error("cannot connect to GUI socket");
    send_packet(fd, {'H', 2, 2, {8000, 30}});
    fprintf(stderr, "x6x00-data2g: connected to GUI at %s\n", path);
    return fd;
}

int server(int port) {
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = htons(port);
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    int one = 1;
    if (fd < 0 || setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one)) ||
        bind(fd, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) || listen(fd, 1))
        throw std::runtime_error("cannot open Pat port " + std::to_string(port));
    return fd;
}

// Pat holds a shared lock from before it dials. An exclusive modem change or
// no lock at all must never authorize a call.
bool session(const char *path) {
    int fd = open(path, O_RDONLY);
    if (fd < 0) return false;
    bool held = flock(fd, LOCK_SH | LOCK_NB) == 0 &&
                flock(fd, LOCK_EX | LOCK_NB) < 0 && errno == EWOULDBLOCK;
    close(fd);
    return held;
}

struct Modem {
    arq::Engine engine;
    host::Host tnc;
    std::string pending;
    Clock::time_point rx_due{};
    unsigned dropped = 0;
    Clock::time_point last_warning{};
    bool keyed = false;

    Modem() : engine("N0CALL", settings()), tnc(engine) {}

    static arq::EngineConfig settings() {
        arq::EngineConfig cfg;
        cfg.ptt_delay_s = 0.5;
        return cfg;
    }

    // Only Pat's connected-mode commands. In particular no LISTEN ON, CQ,
    // broadcast, tune or rig control. Pat waits for DISCONNECTED on failure.
    void command(const std::string &line, const char *lock) {
        auto word = line.substr(0, line.find(' '));
        if (word == "CONNECT") {
            if (session(lock)) {
                tnc.command(line);
                if (tnc.out_cmd.back() == "OK") return;
            }
            tnc.out_cmd.emplace_back("DISCONNECTED");
        } else if (word == "MYCALL" || word == "VERSION" || word == "DISCONNECT" ||
                   word == "ABORT" || line == "LISTEN OFF" || word == "CWID" ||
                   host::bw_cap(word) || host::ignored(word)) {
            tnc.command(line);
        } else {
            tnc.out_cmd.emplace_back("WRONG");
        }
    }

    bool read_client(int fd, bool control, const char *lock) {
        uint8_t buf[4096];
        auto n = recv(fd, buf, sizeof(buf), 0);
        if (n <= 0) return false;
        if (!control) {
            tnc.data_in({buf, static_cast<size_t>(n)});
            return true;
        }
        for (int i = 0; i < n; ++i) {
            if (buf[i] == '\r' || buf[i] == '\n') {
                if (!pending.empty()) command(pending, lock);
                pending.clear();
            } else if (pending.size() >= 512) {
                return false;
            } else {
                pending += buf[i];
            }
        }
        return true;
    }

    // The GUI drops capture when its socket fills. Drop stale blocks here
    // first so the decoder cannot stay seconds behind a live peer. Keep
    // short bursts of queued audio (e.g. while making a frame) in order.
    void catch_up(int gui, Packet &rx) {
        auto now = Clock::now();
        if (rx_due == Clock::time_point{}) rx_due = now;
        if (now - rx_due > 400ms) {
            Packet newer{};
            while (recv(gui, &newer, sizeof(newer), MSG_DONTWAIT | MSG_TRUNC) == sizeof(newer)) {
                if (newer.type != 'R' || newer.n != samples)
                    throw std::runtime_error("invalid GUI capture");
                rx = newer;
                dropped += samples;
            }
            rx_due = now;
            if (dropped && now - last_warning >= 5s) {
                fprintf(stderr, "x6x00-data2g: RX behind, dropped %u samples\n", dropped);
                dropped = 0;
                last_warning = now;
            }
        }
        rx_due = std::min(now, rx_due) + 20ms;
    }

    void step(int gui, Packet &rx) {
        if (keyed) rx_due = {};
        else catch_up(gui, rx);
        std::array<double, samples> input{};
        if (!keyed)
            std::transform(rx.pcm, rx.pcm + samples, input.begin(), [](int16_t v) { return v / 32768.0; });
        auto out = engine.step(input);
        // ptt describes the NEXT block. The one that ends a key still has audio.
        if (!keyed && out.ptt) send_packet(gui, {'P', 1, 0, {}});
        if ((keyed || out.ptt) && !out.tx_abort) {
            Packet tx{'T', 0, samples, {}};
            std::transform(out.audio.begin(), out.audio.end(), tx.pcm, [](double v) {
                return static_cast<int16_t>(std::clamp(v, -1.0, 1.0) * 32767);
            });
            send_packet(gui, tx);
        }
        if (keyed && !out.ptt) send_packet(gui, {'P', 0, 0, {}});
        keyed = out.ptt;
        tnc.after_step(keyed);
    }

    // Fail a stalled client instead of letting it block PTT or build up audio.
    bool flush(int cmd, int data) {
        for (const auto &line : tnc.out_cmd) {
            auto msg = line + "\r";
            if (send(cmd, msg.data(), msg.size(), MSG_NOSIGNAL | MSG_DONTWAIT) != ssize_t(msg.size())) return false;
        }
        tnc.out_cmd.clear();
        auto &bytes = tnc.out_data;
        if (!bytes.empty() && send(data, bytes.data(), bytes.size(), MSG_NOSIGNAL | MSG_DONTWAIT) != ssize_t(bytes.size()))
            return false;
        bytes.clear();
        return true;
    }
};

void run(int gui, const char *lock) {
    int control = server(8300), payload = server(8301);
    int cmd = -1, data = -1;
    std::unique_ptr<Modem> modem;
    auto next = Clock::now();
    for (;;) {
        // Pat opens the command port first. No DSP until it connects.
        pollfd fds[] = {{gui, POLLIN, 0}, {cmd < 0 ? control : cmd, POLLIN, 0},
                        {data < 0 ? payload : data, POLLIN, 0}};
        bool tx = modem && modem->keyed;
        int wait = tx ? std::max(0, int(ceil<milliseconds>(next - Clock::now()).count())) : -1;
        if (poll(fds, 3, wait) < 0) {
            if (errno == EINTR) continue;
            throw std::runtime_error("poll failed");
        }
        bool ok = true;
        if (fds[1].revents) {
            if (cmd < 0) {
                cmd = accept(control, nullptr, nullptr);
                if (cmd >= 0) modem = std::make_unique<Modem>();
            } else {
                ok = modem->read_client(cmd, true, lock);
            }
        }
        if (fds[2].revents) {
            if (data < 0) {
                data = accept(payload, nullptr, nullptr);
                if (!modem) ok = false;
            } else if (ok) {
                ok = modem->read_client(data, false, lock);
            }
        }
        Packet rx{};
        if (fds[0].revents) {
            if (recv(gui, &rx, sizeof(rx), MSG_TRUNC) != sizeof(rx) || rx.type != 'R' || rx.n != samples)
                throw std::runtime_error("GUI socket closed or invalid audio");
        }
        // RX is clocked by the GUI. It stops sending R while keyed, so
        // clock TX ourselves and discard any capture still in the socket.
        if (modem && ok && (tx ? Clock::now() >= next : rx.n != 0)) {
            modem->step(gui, rx);
            next = (tx ? next : Clock::now()) + 20ms;
        }
        if (!ok || (modem && !modem->flush(cmd, data))) {
            if (modem && modem->keyed) send_packet(gui, {'P', 0, 0, {}});
            modem.reset();
            if (cmd >= 0) close(cmd);
            if (data >= 0) close(data);
            cmd = data = -1;
        }
    }
}
} // namespace

int main(int argc, char **argv) {
    if (argc != 3) return 2;
    try {
        pool::set_threads(2);
        run(connect_gui(argv[1]), argv[2]);
    } catch (const std::exception &e) {
        fprintf(stderr, "x6x00-data2g: %s\n", e.what());
        return 1;
    }
}
