// SPDX-License-Identifier: GPL-3.0-or-later
// Foreground voice_net child. Its lifetime is the GUI's sequenced-packet
// socket. Only the first PTT starts this process. No RF or device access.
#include "speech.h"

#include <errno.h>
#include <netdb.h>
#include <poll.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

static uint64_t millis(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

static void event(const char *text) {
    send(STDOUT_FILENO, text, strlen(text), MSG_NOSIGNAL);
}

static bool packet(int fd, dv_packet_t b) {
    return !b.n || send(fd, b.data, b.n, MSG_DONTWAIT) == (ssize_t)b.n;
}

static int udp(const dv_peer_t *peer) {
    struct addrinfo hints = {.ai_socktype = SOCK_DGRAM, .ai_flags = AI_NUMERICSERV}, *list;
    if (getaddrinfo(peer->host, peer->port, &hints, &list)) return -1;
    int fd = -1;
    for (struct addrinfo *a = list; a; a = a->ai_next) {
        fd = socket(a->ai_family, SOCK_DGRAM, 0);
        if (fd < 0) continue;
        if (connect(fd, a->ai_addr, a->ai_addrlen) == 0) break;
        close(fd);
        fd = -1;
    }
    freeaddrinfo(list);
    return fd;
}

typedef struct {
    int fd;
    dv_link_t link;
    speech_t codec;
    int16_t mic[320];
    size_t used;
    uint32_t last_voice;
} session_t;

static bool encode_block(session_t *s) {
    dv_audio_t encoded;
    s->used = 0;
    return speech_encode(&s->codec, s->mic, &encoded) && packet(s->fd, dv_voice(&s->link, &encoded));
}

static bool from_gui(session_t *s, uint32_t now) {
    uint8_t buf[2049];
    ssize_t n = recv(STDIN_FILENO, buf, sizeof(buf), 0);
    if (n <= 0) return false;
    if (n == 5 && !memcmp(buf, "press", 5) && s->link.ready && !s->link.keyed) {
        s->used = 0;
        speech_reset(&s->codec, true);
        if (!packet(s->fd, dv_press(&s->link, now))) return false;
        event("talk");
    } else if (n == 7 && !memcmp(buf, "release", 7)) {
        // Preserve the last syllable. Finish only the current frame with
        // silence, including the remaining 20 ms slots of a Fusion packet.
        while (s->link.keyed && (s->used || s->link.pending)) {
            memset(s->mic + s->used, 0, sizeof(s->mic) - s->used * sizeof(s->mic[0]));
            if (!encode_block(s)) return false;
        }
        if (!packet(s->fd, dv_release(&s->link))) return false;
        event("listen");
    } else if (buf[0] == 0 && s->link.keyed) {
        for (ssize_t i = 1; i + 1 < n; i += 2) {
            memcpy(&s->mic[s->used++], buf + i, 2);
            if (s->used == 320 && !encode_block(s)) return false;
        }
    }
    return true;
}

static int from_peer(session_t *s, uint32_t now) {
    uint8_t buf[1500];
    ssize_t n = recv(s->fd, buf, sizeof(buf), MSG_DONTWAIT);
    if (n < 0) return errno == EAGAIN ? DV_IGNORE : DV_END;
    dv_packet_t reply;
    dv_audio_t audio;
    bool ready = s->link.ready;
    int result = dv_receive(&s->link, buf, n, &reply, &audio);
    if (!packet(s->fd, reply)) return DV_END;
    if (!ready && s->link.ready) event("ready");
    if (result == DV_AUDIO && !s->link.keyed) {
        if (now - s->last_voice > 500) speech_reset(&s->codec, false);
        s->last_voice = now;
        int rows = s->link.peer.mode == DV_FUSION ? 5 : 1;
        for (int i = 0; i < rows; i++) {
            int16_t pcm[320];
            uint8_t record[1 + sizeof(pcm)] = {0};
            if (!speech_decode(&s->codec, &audio, i, pcm)) continue;
            memcpy(record + 1, pcm, sizeof(pcm));
            send(STDOUT_FILENO, record, sizeof(record), MSG_NOSIGNAL | MSG_DONTWAIT);
        }
    }
    return result;
}

static void run(session_t *s) {
    struct pollfd fds[] = {{.fd = STDIN_FILENO, .events = POLLIN}, {.fd = s->fd, .events = POLLIN}};
    uint64_t start = millis();
    uint32_t last_rx = 0, last_poll = 0, now = 0;
    s->link.id = (start ^ getpid()) % 32767 + 1;
    // The operator may have left during DNS resolution.
    if (poll(fds, 1, 0) != 0) return;
    if (!packet(s->fd, dv_connect(&s->link))) {
        event("error Could not connect");
        return;
    }
    for (;;) {
        int count = poll(fds, 2, 100);
        if (count < 0 && errno == EINTR) continue;
        now = millis() - start;
        if (count < 0 || (fds[0].revents & (POLLERR | POLLHUP))) break;
        if (fds[0].revents && !from_gui(s, now)) {
            event("error Digital voice stopped");
            break;
        }
        if (fds[1].revents) {
            int result = from_peer(s, now);
            if (result == DV_END) {
                event("error Peer refused or ended the connection");
                break;
            }
            if (result != DV_IGNORE) last_rx = now;
        }
        if (s->link.ready ? now - last_rx > 60000 : now > 8000) {
            event("error No response from peer");
            break;
        }
        if (s->link.ready && now - last_poll >= 5000) {
            last_poll = now;
            if (!packet(s->fd, dv_keepalive(&s->link, now))) {
                event("error Connection lost");
                break;
            }
        }
    }
    if (s->link.ready) {
        packet(s->fd, dv_release(&s->link));
        packet(s->fd, dv_disconnect(&s->link, now));
    }
}

int main(int argc, char **argv) {
    session_t s = {0};
    int type;
    socklen_t len = sizeof(type);
    if (argc != 4 || getsockopt(STDIN_FILENO, SOL_SOCKET, SO_TYPE, &type, &len) || type != SOCK_SEQPACKET)
        return 1;
    if (!dv_config(&s.link.peer, argv[1], argv[2], argv[3])) {
        event("error Check station callsign and digital-voice.conf");
        return 1;
    }
    if (!speech_open(&s.codec, s.link.peer.mode)) {
        event("error Speech codec unavailable");
        return 1;
    }
    s.fd = udp(&s.link.peer);
    if (s.fd < 0) event("error Cannot reach peer");
    else {
        run(&s);
        close(s.fd);
    }
    speech_free(&s.codec);
    return 0;
}
