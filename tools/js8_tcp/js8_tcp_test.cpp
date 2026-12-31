// SPDX-License-Identifier: GPL-3.0-only
// A JS8Spotter client and the JS8 window's poll and receive hooks, all on this PC.
#include "cJSON.h"
#include "js8/js8_tcp.h"

#include <arpa/inet.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <cassert>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

constexpr int64_t utc = 1779894536796;

static void tick(int ms = 0) {
    assert(js8_tcp_poll("K1ABC", 4, ms, utc));
}

static int connect_client(int host = 1) { // from 127.0.0.<host>
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    assert(fd >= 0);
    sockaddr_in from{};
    from.sin_family      = AF_INET;
    from.sin_addr.s_addr = htonl(0x7f000000 + host);
    assert(!bind(fd, reinterpret_cast<sockaddr *>(&from), sizeof(from)));
    timeval timeout{1, 0};
    int     one = 1;
    assert(!setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)));
    assert(!setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one)));
    sockaddr_in server{};
    server.sin_family      = AF_INET;
    server.sin_port        = htons(2442);
    server.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    assert(!connect(fd, reinterpret_cast<sockaddr *>(&server), sizeof(server)));
    tick();
    return fd;
}

static void write_client(int fd, const std::string &text) {
    assert(send(fd, text.data(), text.size(), MSG_NOSIGNAL) == (ssize_t)text.size());
    tick();
}

static void expect(int fd, const char *json) {
    std::string line;
    char        ch;
    do {
        assert(recv(fd, &ch, 1, 0) == 1);
        line += ch;
    } while (ch != '\n');
    auto *got    = cJSON_ParseWithOpts(line.c_str(), nullptr, true);
    auto *wanted = cJSON_Parse(json);
    if (!cJSON_Compare(got, wanted, true)) {
        fprintf(stderr, "Expected %s\nGot %s", json, line.c_str());
        assert(false);
    }
    cJSON_Delete(got);
    cJSON_Delete(wanted);
}

static void expect_eof(int fd) {
    char ch;
    assert(recv(fd, &ch, 1, 0) == 0);
    close(fd);
}

static const char ask[]    = "{\"type\":\"MODE.GET_SPEED\",\"params\":{\"_ID\":8}}\n";
static const char answer[] = R"({"type":"MODE.SPEED","value":"","params":{"SPEED":4,"_ID":8}})";

static bool open_now(int fd) {
    char    ch;
    ssize_t n = recv(fd, &ch, 1, MSG_DONTWAIT | MSG_PEEK);
    return n > 0 || (n < 0 && errno == EAGAIN);
}

// Connections that say nothing take all four places: a JS8Spotter that comes still gets one, and keeps it
static void crowd() {
    std::vector<int> silent, all;
    auto             join = [&](int host) {
        all.push_back(connect_client(host));
        return all.back();
    };
    auto left = [&] { return std::ranges::count_if(silent, open_now); };
    auto done = [&] {
        js8_tcp_stop();
        for (int fd : all)
            close(fd);
        all.clear();
        silent.clear();
        tick();
    };

    for (int n = 0; n < 4; n++)
        silent.push_back(join(2));
    assert(left() == 4);
    int passive = join(1); // 1.20: as silent as the others
    assert(open_now(passive) && left() == 3 && !open_now(silent[0]));
    int spotter = join(1);
    write_client(spotter, ask);
    expect(spotter, answer);
    for (int n = 0; n < 12; n++)
        silent.push_back(join(2));
    assert(open_now(passive) && open_now(spotter) && left() == 2);
    done();

    for (int host = 2; host < 6; host++)
        silent.push_back(join(host));
    spotter = join(1);
    write_client(spotter, ask);
    expect(spotter, answer);
    for (int host = 6; host < 30; host++)
        silent.push_back(join(host));
    assert(open_now(spotter) && left() == 3);
    done();

    // The owner's PC lost its network four times, and none of those connections was closed
    for (int n = 0; n < 4; n++)
        write_client(join(1), ask);
    spotter = join(1);
    write_client(spotter, ask);
    expect(spotter, answer);
    done();
}

int main() {
    tick();
    crowd();
    int spotter = connect_client();
    int passive = connect_client(); // 1.20 has no startup requests

    // 1.21 startup, split across reads, then two requests in one write.
    write_client(spotter, R"({"params": {}, "type": "MODE.GET_)");
    write_client(spotter, "SPEED\"}\n{\"params\":{},\"type\":\"STATION.GET_CALLSIGN\"}\r\n");
    expect(spotter, R"({"type":"MODE.SPEED","value":"","params":{"SPEED":4,"_ID":280595336796}})");
    expect(spotter, R"({"type":"STATION.CALLSIGN","value":"K1ABC","params":{"_ID":280595336796}})");

    for (auto bad : {"GET / HTTP/1.1\r\n", "garbage", "{bad}\n", "{\"type\":\"OTHER\"}\n", "{}\n"}) {
        int fd = connect_client();
        write_client(fd, bad);
        expect_eof(fd);
    }
    int stalled = connect_client();
    write_client(stalled, "{");
    tick(3001);
    expect_eof(stalled);

    js8_rx_msg_t m{};
    strcpy(m.from, "K2XYZ");
    strcpy(m.text, "K2XYZ: @TEST MSG SAY \"HI\"");
    m.freq_hz    = 1450.8f;
    m.snr        = -12;
    m.submode    = 1;
    m.dt         = 0.25f;
    auto receive = [&] { js8_tcp_message(&m, "FN42", 7078000, utc); };
    receive(); // no destination
    strcpy(m.to, "@TEST");
    m.tx = true;
    receive();
    m.tx      = false;
    m.partial = true;
    receive();
    m.partial  = false;
    m.checksum = -1;
    receive();
    m.checksum = 1;
    receive();

    for (int fd : {spotter, passive}) {
        expect(fd, R"({"type":"RX.DIRECTED","value":"K2XYZ: @TEST MSG SAY \"HI\" ♢ ",
                "params":{"FROM":"K2XYZ","TO":"@TEST","CMD":" MSG","EXTRA":"","GRID":"FN42",
                "TEXT":"K2XYZ: @TEST MSG SAY \"HI\" ♢ ","DIAL":7078000,"OFFSET":1451,"FREQ":7079451,
                "SNR":-12,"SPEED":1,"TDRIFT":0.25,"UTC":1779894536796,"_ID":-1}})");
    }
    js8_tcp_message(&m, "FN42", 10489745000, utc); // QO-100 downlink
    for (int fd : {spotter, passive}) {
        expect(fd, R"({"type":"RX.DIRECTED","value":"K2XYZ: @TEST MSG SAY \"HI\" ♢ ",
                "params":{"FROM":"K2XYZ","TO":"@TEST","CMD":" MSG","EXTRA":"","GRID":"FN42",
                "TEXT":"K2XYZ: @TEST MSG SAY \"HI\" ♢ ","DIAL":10489745000,"OFFSET":1451,"FREQ":10489746451,
                "SNR":-12,"SPEED":1,"TDRIFT":0.25,"UTC":1779894536796,"_ID":-1}})");
    }
    write_client(spotter, "{\"type\":\"MODE.SET_SPEED\",\"params\":{\"SPEED\":1,\"_ID\":7}}\n"
                          "{\"type\":\"MODE.GET_SPEED\",\"params\":{\"_ID\":8}}\n");
    expect(spotter, R"({"type":"API.ERROR","value":"Receive only","params":{"_ID":7}})");
    expect(spotter, R"({"type":"MODE.SPEED","value":"","params":{"SPEED":4,"_ID":8}})");
    js8_tcp_stop();
    for (int fd : {spotter, passive}) {
        expect(fd, R"({"type":"STATION.CLOSING","value":"","params":{"_ID":-1,"REASON":"JS8 app closed"}})");
        expect_eof(fd);
    }
    puts("JS8 TCP on 127.0.0.1:2442 passed");
}
