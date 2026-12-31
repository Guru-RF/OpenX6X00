/* SPDX-License-Identifier: GPL-3.0-only
 * JS8Call's newline-delimited JSON (MessageServer.cpp and MainWindow::networkMessage).
 * No socket waits, radio controls or decoder callbacks here.
 */
#include "js8_tcp.h"
#include "../cJSON.h"
#include "directed_msg.hpp"

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <string_view>
#include <tuple>

#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <sys/socket.h>
#include <unistd.h>

namespace {

struct Listener {
    int       fd = -1;
    in_addr_t addr, mask;
    bool      present;
};

struct Client {
    int         fd    = -1;
    in_addr_t   addr  = 0;
    int64_t     came  = 0;     // the number of its connection
    bool        asked = false; // it sent a request of the API
    std::string input;
    int64_t     started_ms = 0;
};

Listener listeners[8];
Client   clients[4];
int64_t  next_scan;

void drop(Client &c) {
    close(c.fd);
    c = {};
}

// Bind each LAN address separately. The radio's userspace Tailscale forwards
// to loopback, so only the PC build uses loopback. Recheck after DHCP changes.
void scan_addresses() {
    ifaddrs *list;
    if (getifaddrs(&list) < 0)
        return;
    for (auto &l : listeners)
        l.present = false;
    for (auto *i = list; i; i = i->ifa_next) {
        if (!i->ifa_addr || !i->ifa_netmask || i->ifa_addr->sa_family != AF_INET || !(i->ifa_flags & IFF_UP))
            continue;
        auto addr = *reinterpret_cast<sockaddr_in *>(i->ifa_addr);
        auto ip   = addr.sin_addr.s_addr;
        auto mask = reinterpret_cast<sockaddr_in *>(i->ifa_netmask)->sin_addr.s_addr;
#ifdef HOST_BUILD
        if (ip != htonl(INADDR_LOOPBACK))
            continue;
#else
        if (!ip || !mask || !(i->ifa_flags & IFF_BROADCAST) || (i->ifa_flags & (IFF_LOOPBACK | IFF_POINTOPOINT)) ||
            !strncmp(i->ifa_name, "tailscale", 9))
            continue;
#endif
        auto *slot = std::ranges::find(listeners, ip, &Listener::addr);
        if (slot != std::end(listeners)) {
            slot->mask    = mask;
            slot->present = true;
            continue;
        }
        slot = std::ranges::find(listeners, -1, &Listener::fd);
        if (slot == std::end(listeners))
            continue;
        int fd = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
        if (fd < 0)
            continue;
        int one = 1;
        setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
        addr.sin_port = htons(2442);
        if (bind(fd, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) < 0 || listen(fd, 4) < 0) {
            perror("JS8 TCP 2442");
            close(fd);
            continue;
        }
        *slot = {fd, ip, mask, true};
    }
    freeifaddrs(list);
    for (auto &l : listeners) {
        if (l.fd >= 0 && !l.present) {
            close(l.fd);
            l = {};
        }
    }
}

// The place for a new connection from addr: a free one, else one of the address with the most, the new one counted. So
// a host that takes them all makes room itself. Of that address's own, one that asked nothing goes first, then the
// oldest. Being silent alone ends no connection: JS8Spotter 1.20 is.
Client &place_for(in_addr_t addr) {
    return *std::ranges::max_element(clients, {}, [addr](const Client &c) {
        auto places = std::ranges::count(clients, c.addr, &Client::addr) + (c.addr == addr);
        return std::tuple(c.fd < 0, places, !c.asked, -c.came);
    });
}

void accept_client(const Listener &l) {
    sockaddr_in peer;
    socklen_t   len = sizeof(peer);
    int         fd  = accept4(l.fd, reinterpret_cast<sockaddr *>(&peer), &len, SOCK_NONBLOCK | SOCK_CLOEXEC);
    if (fd < 0)
        return;
    if ((peer.sin_addr.s_addr & l.mask) != (l.addr & l.mask)) {
        close(fd);
        return;
    }
    static int64_t came;
    Client        &c = place_for(peer.sin_addr.s_addr);
    if (c.fd >= 0)
        drop(c);
    c.fd   = fd;
    c.addr = peer.sin_addr.s_addr;
    c.came = ++came;
}

struct Message {
    cJSON *root   = cJSON_CreateObject();
    cJSON *params = cJSON_AddObjectToObject(root, "params");

    Message(const char *type, const char *value, double id) {
        cJSON_AddStringToObject(root, "type", type);
        cJSON_AddStringToObject(root, "value", value);
        cJSON_AddNumberToObject(params, "_ID", id);
    }
    ~Message() { cJSON_Delete(root); }
    Message(const Message &)            = delete;
    Message &operator=(const Message &) = delete;

    bool send_to(int fd) const {
        char *json = cJSON_PrintUnformatted(root);
        if (!json)
            return false;
        std::string line(json);
        cJSON_free(json);
        line += '\n';
        // Never block the UI or leave a truncated record on a slow connection.
        return send(fd, line.data(), line.size(), MSG_NOSIGNAL) == (ssize_t)line.size();
    }
};

bool request(int fd, const cJSON *obj, const char *call, int speed, int64_t utc_ms) {
    const char *name   = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(obj, "type"));
    auto       *params = cJSON_GetObjectItemCaseSensitive(obj, "params");
    auto       *value  = cJSON_GetObjectItemCaseSensitive(obj, "value");
    if (!name || (params && !cJSON_IsObject(params)) || (value && !cJSON_IsString(value)))
        return false;
    std::string_view type(name);
    if (type == "PING")
        return true; // no reply in JS8Call

    auto  *id         = cJSON_GetObjectItemCaseSensitive(params, "_ID");
    double request_id = cJSON_IsNumber(id) ? id->valuedouble : 0;
    if (cJSON_IsString(id))
        request_id = strtoll(id->valuestring, nullptr, 10);
    if (!request_id)
        request_id = utc_ms - 1499299200000LL; // Message::ensureId, epoch 6 July 2017

    if (type == "STATION.GET_CALLSIGN")
        return Message("STATION.CALLSIGN", call, request_id).send_to(fd);
    if (type == "MODE.GET_SPEED") {
        Message reply("MODE.SPEED", "", request_id);
        cJSON_AddNumberToObject(reply.params, "SPEED", speed);
        return reply.send_to(fd);
    }
    if (type == "MODE.SET_SPEED" || type == "TX.SET_TEXT" || type == "TX.SEND_MESSAGE")
        return Message("API.ERROR", "Receive only", request_id).send_to(fd);
    return false;
}

bool read_client(Client &c, const char *call, int speed, int64_t mono_ms, int64_t utc_ms) {
    // JS8Spotter 1.20 can listen without sending anything. Time out only
    // unfinished lines. 1.21 sends MODE.GET_SPEED and STATION.GET_CALLSIGN.
    if (!c.input.empty() && mono_ms - c.started_ms >= 3000)
        return false;
    char    buf[1024];
    ssize_t n = recv(c.fd, buf, sizeof(buf), 0);
    if (n < 0)
        return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR;
    if (!n)
        return false;
    for (char ch : std::string_view(buf, n)) {
        if (ch == '\n') {
            cJSON *obj = cJSON_ParseWithOpts(c.input.c_str(), nullptr, true);
            bool   ok  = obj && request(c.fd, obj, call, speed, utc_ms);
            cJSON_Delete(obj);
            if (!ok)
                return false;
            c.asked = true;
            c.input.clear();
            continue;
        }
        if (c.input.empty())
            c.started_ms = mono_ms;
        if (!ch || c.input.size() >= sizeof(buf))
            return false;
        c.input += ch;
    }
    // Drop obvious non-JSON traffic without waiting for a newline.
    auto first = c.input.find_first_not_of(" \t");
    return first == std::string::npos || c.input[first] == '{';
}

} // namespace

bool js8_tcp_poll(const char *call, int speed, int64_t mono_ms, int64_t utc_ms) {
    if (mono_ms >= next_scan) {
        scan_addresses();
        next_scan = mono_ms + 5000;
    }
    bool listening = false;
    for (auto &l : listeners) {
        if (l.fd < 0)
            continue;
        listening = true;
        accept_client(l);
    }
    for (auto &c : clients)
        if (c.fd >= 0 && !read_client(c, call, speed, mono_ms, utc_ms))
            drop(c);
    return listening;
}

void js8_tcp_message(const js8_rx_msg_t *msg, const char *grid, int64_t dial_hz, int64_t utc_ms) {
    if (msg->tx || msg->partial || !msg->from[0] || !msg->to[0] || msg->checksum < 0)
        return;
    if (std::ranges::none_of(clients, [](const Client &c) { return c.fd >= 0; }))
        return;
    auto d = x6100::js8::parse_directed(msg->text);
    if (!d)
        return;
    if (msg->cq)
        d->cmd = " CQ";
    if (msg->heartbeat && d->cmd != " HEARTBEAT SNR")
        d->cmd = " HEARTBEAT";
    const char *extra = d->cmd == " SNR" || d->cmd == " HEARTBEAT SNR" ? d->text.c_str() : "";
    std::string text(msg->text);
    text.erase(text.find_last_not_of(' ') + 1);
    text += " ♢ ";

    Message m("RX.DIRECTED", text.c_str(), -1);
    auto   *p = m.params;
    cJSON_AddStringToObject(p, "FROM", msg->from);
    cJSON_AddStringToObject(p, "TO", msg->to);
    cJSON_AddStringToObject(p, "CMD", d->cmd.c_str());
    cJSON_AddStringToObject(p, "EXTRA", extra);
    cJSON_AddStringToObject(p, "GRID", grid);
    cJSON_AddStringToObject(p, "TEXT", text.c_str());
    int offset = std::lround(msg->freq_hz);
    cJSON_AddNumberToObject(p, "DIAL", dial_hz);
    cJSON_AddNumberToObject(p, "OFFSET", offset);
    cJSON_AddNumberToObject(p, "FREQ", dial_hz + offset);
    cJSON_AddNumberToObject(p, "SNR", msg->snr);
    cJSON_AddNumberToObject(p, "SPEED", msg->submode);
    cJSON_AddNumberToObject(p, "TDRIFT", msg->dt);
    cJSON_AddNumberToObject(p, "UTC", utc_ms);
    for (auto &c : clients)
        if (c.fd >= 0 && !m.send_to(c.fd))
            drop(c);
}

void js8_tcp_stop(void) {
    for (auto &l : listeners) {
        if (l.fd >= 0)
            close(l.fd);
        l = {};
    }
    next_scan = 0;
    for (auto &c : clients) {
        if (c.fd < 0)
            continue;
        Message bye("STATION.CLOSING", "", -1);
        cJSON_AddStringToObject(bye.params, "REASON", "JS8 app closed");
        bye.send_to(c.fd);
        drop(c);
    }
}
