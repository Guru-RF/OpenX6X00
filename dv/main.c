// SPDX-License-Identifier: GPL-3.0-or-later
// Foreground voice_net child. Its lifetime is the GUI's sequenced-packet
// socket. Only the first PTT starts this process. No RF or device access.
#include "speech.h"
#include "echo_directory.h"

#include <arpa/inet.h>
#include <errno.h>
#include <netdb.h>
#include <poll.h>
#include <pthread.h>
#include <stdatomic.h>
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

// EchoLink requires separate, fixed source and destination ports. Connected
// UDP sockets filter both streams down to the node returned by the directory.
static int echo_socket(const char *host, uint16_t port) {
    struct sockaddr_in local = {.sin_family = AF_INET, .sin_port = htons(port)};
    struct sockaddr_in peer = local;
    if (inet_pton(AF_INET, host, &peer.sin_addr) != 1) return -1;
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd >= 0 && (bind(fd, (struct sockaddr *)&local, sizeof(local)) ||
                    connect(fd, (struct sockaddr *)&peer, sizeof(peer)))) {
        close(fd);
        return -1;
    }
    return fd;
}

typedef struct {
    int fd, control;
    echo_directory_t directory;
    atomic_bool login_failed;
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
        // silence, including remaining 20 ms slots in a Fusion or EchoLink packet.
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

static int from_peer(session_t *s, int fd, uint32_t now) {
    uint8_t buf[1500];
    ssize_t n = recv(fd, buf, sizeof(buf), MSG_DONTWAIT);
    if (n < 0) return errno == EAGAIN ? DV_IGNORE : DV_END;
    dv_packet_t reply;
    dv_audio_t audio;
    bool ready = s->link.ready;
    int result;
    if (fd != s->fd) {
        result = echo_control(&s->link, buf, n);
    } else {
        result = dv_receive(&s->link, buf, n, &reply, &audio);
        if (!packet(fd, reply)) return DV_END;
    }
    if (!ready && s->link.ready) event("ready");
    if (result == DV_AUDIO && !s->link.keyed) {
        if (now - s->last_voice > 500) speech_reset(&s->codec, false);
        s->last_voice = now;
        int rows = dv_audio_rows(s->link.peer.mode);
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

// Do not block a PTT release or voice playback during directory refresh.
static void *renew(void *arg) {
    session_t *s = arg;
    if (!echo_login(&s->directory, s->link.peer.call, true)) atomic_store(&s->login_failed, true);
    return NULL;
}

static void run(session_t *s) {
    bool echo = s->link.peer.mode == DV_ECHOLINK;
    struct pollfd fds[] = {{.fd = STDIN_FILENO, .events = POLLIN}, {.fd = s->fd, .events = POLLIN},
                           {.fd = echo ? s->control : -1, .events = POLLIN}};
    pthread_t refresh;
    bool started = false;
    uint32_t last_login = 0;
    uint64_t start = millis();
    uint32_t last_rx = 0, last_poll = 0, now = 0;
    s->link.id = (start ^ getpid()) % 32767 + 1;
    // The operator may have left during DNS resolution.
    if (poll(fds, 1, 0) != 0) return;
    if (!packet(s->control, dv_connect(&s->link))) {
        event("error Could not connect");
        return;
    }
    for (;;) {
        int count = poll(fds, 3, 100);
        if (count < 0 && errno == EINTR) continue;
        now = millis() - start;
        if (count < 0 || (fds[0].revents & (POLLERR | POLLHUP))) break;
        if (fds[0].revents && !from_gui(s, now)) {
            event("error Network voice stopped");
            break;
        }
        if (fds[1].revents || fds[2].revents) {
            int result = from_peer(s, fds[2].revents ? s->control : s->fd, now);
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
        if (echo && atomic_load(&s->login_failed)) {
            event("error EchoLink directory refresh failed");
            break;
        }
        if (echo && now - last_login >= 300000) {
            last_login = now;
            if (started) pthread_join(refresh, NULL);
            started = pthread_create(&refresh, NULL, renew, s) == 0;
            if (!started) {
                event("error Cannot refresh EchoLink login");
                break;
            }
        }
        if (s->link.ready && now - last_poll >= 5000) {
            last_poll = now;
            if (!packet(s->control, dv_keepalive(&s->link, now))) {
                event("error Connection lost");
                break;
            }
        }
    }
    if (s->link.ready) {
        packet(s->fd, dv_release(&s->link));
        packet(s->control, dv_disconnect(&s->link, now));
    }
    if (started) pthread_join(refresh, NULL);
}

static void run_echo(session_t *s) {
    dv_peer_t *peer = &s->link.peer;
    const char *error = echo_sign_in(&s->directory, peer->call);
    if (error) {
        event(error);
        return;
    }
    struct pollfd gui = {.fd = STDIN_FILENO, .events = POLLIN};
    if (poll(&gui, 1, 0) != 0) {
        echo_login(&s->directory, peer->call, false);
        return;
    }
    if (!echo_lookup(&s->directory, peer)) {
        event("error EchoLink node not found in directory");
    } else {
        s->fd = echo_socket(peer->host, 5198);
        s->control = echo_socket(peer->host, 5199);
        if (s->fd < 0 || s->control < 0) event("error Cannot open EchoLink UDP ports");
        else run(s);
        if (s->control >= 0) close(s->control);
        if (s->fd >= 0) close(s->fd);
    }
    echo_login(&s->directory, peer->call, false);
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
    if (s.link.peer.mode == DV_ECHOLINK) {
        run_echo(&s);
    } else if ((s.fd = udp(&s.link.peer)) < 0) {
        event("error Cannot reach peer");
    } else {
        s.control = s.fd;
        run(&s);
        close(s.fd);
    }
    speech_free(&s.codec);
    return 0;
}
