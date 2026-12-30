// SPDX-License-Identifier: LGPL-2.1-or-later
#include "protocol.h"
#include "echo_directory.h"
#include "tx_player.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

float tx_digital_cap(void) { return 7.0f; }

static void switches(void) {
    dv_page_t p = {0};
    for (dv_mode_t mode = DV_DSTAR; mode < DV_COUNT; mode++) {
        dv_select(&p, mode);
        assert(p.mode == mode && p.state == DV_OFF && !dv_join(&p));
        dv_toggle(&p);
        assert(p.state == DV_ARMED && dv_join(&p) && !dv_join(&p));
        p.state = DV_READY;
        dv_leave(&p);
        assert(p.state == DV_OFF && !dv_join(&p));
        dv_toggle(&p);
        dv_select(&p, (mode + 1) % DV_COUNT);
        assert(p.state == DV_OFF);
        dv_toggle(&p);
        dv_toggle(&p);
        assert(p.state == DV_OFF);
    }
    assert(tx_digital_power(2.5f) == 2.5f);
    assert(tx_digital_power(7) == 7);
    assert(tx_digital_power(10) == 7);
}

static dv_link_t start(const char *mode, const char *line) {
    dv_link_t l = {.id = 0x1234};
    assert(dv_config(&l.peer, mode, "test1", line));
    assert(!dv_press(&l, 1).n && !l.keyed);
    assert(!dv_voice(&l, NULL).n && !dv_release(&l).n);
    return l;
}

static void dstar(void) {
    dv_link_t l = start("dstar", "dstar peer.invalid 30051 C DCS999 E");
    dv_packet_t b = dv_connect(&l), reply;
    dv_audio_t a = {.dstar = {1,2,3,4,5,6,7,8,9}}, rx;
    assert(b.n == 519 && !memcmp(b.data, "TEST1   CE\0DCS999  ", 19));
    for (int i = 19; i < 519; i++) assert(!b.data[i]);
    const uint8_t ack[] = "TEST1   CEACK";
    assert(dv_receive(&l, ack, sizeof(ack), &reply, &rx) == DV_CONTROL && l.ready);
    assert(!dv_voice(&l, &a).n);
    b = dv_keepalive(&l, 0);
    assert(b.n == 17 && !memcmp(b.data, "TEST1  C\0DCS999 E", 17));
    dv_press(&l, 0);
    b = dv_voice(&l, &a);
    assert(b.n == 100 && !memcmp(b.data, "0001", 4));
    assert(!memcmp(b.data + 43, "\x35\x12\0", 3));
    assert(!memcmp(b.data + 55, "\x55\x2d\x16", 3));
    assert(dv_receive(&l, b.data, b.n, &reply, &rx) == DV_AUDIO && !memcmp(rx.dstar, a.dstar, 9));
    b = dv_release(&l);
    assert(b.data[45] == 0x41 && !dv_voice(&l, &a).n);
    b = dv_disconnect(&l, 0);
    assert(!l.ready && b.n == 19 && b.data[9] == ' ');
}

static void fusion(void) {
    dv_link_t l = start("ysf", "ysf peer.invalid 42000");
    dv_packet_t b = dv_connect(&l), reply;
    dv_audio_t a = {0}, rx;
    assert(b.n == 14 && !memcmp(b.data, "YSFPTEST1     ", 14));
    assert(dv_receive(&l, b.data, 13, &reply, &rx) == DV_IGNORE && !l.ready);
    assert(dv_receive(&l, b.data, 14, &reply, &rx) == DV_CONTROL && l.ready);
    assert(!dv_voice(&l, &a).n);
    b = dv_press(&l, 1);
    assert(b.n == 155 && !memcmp(b.data, "YSFDTEST1     TEST1     ALL       ", 34));
    assert(!memcmp(b.data + 35, "\xd4\x71\xc9\x63\x4d", 5));
    assert(dv_receive(&l, b.data, 155, &reply, &rx) == DV_IGNORE);
    for (int i = 0; i < 5; i++) {
        for (int j = 0; j < 49; j++) a.fusion[0][j] = (i + j) & 1;
        b = dv_voice(&l, &a);
        assert(b.n == (i == 4 ? 155 : 0));
    }
    assert(b.data[34] == 2);
    b.data[70] ^= 0x80; // one of the first three copies
    assert(dv_receive(&l, b.data, 155, &reply, &rx) == DV_AUDIO);
    for (int i = 0; i < 5; i++)
        for (int j = 0; j < 49; j++) assert(rx.fusion[i][j] == ((i + j) & 1));
    b.data[40] ^= 0x80;
    assert(dv_receive(&l, b.data, 155, &reply, &rx) == DV_IGNORE);
    b = dv_release(&l);
    assert((b.data[34] & 1) && !dv_voice(&l, &a).n);
    b = dv_disconnect(&l, 0);
    assert(!memcmp(b.data, "YSFUTEST1     ", 14));
}

static void allstar(void) {
    dv_link_t l = start("allstar", "allstar peer.invalid 4569 123 456");
    dv_packet_t b = dv_connect(&l), reply;
    dv_audio_t a = {.ulaw = {0xff}}, rx;
    static const uint8_t dial[] = {
        0x92,0x34,0,0,0,0,0,0,0,0,6,1, 11,2,0,2, 1,3,'4','5','6', 2,3,'1','2','3',
        4,5,'T','E','S','T','1', 6,5,'r','a','d','i','o', 8,4,0,0,0,4, 9,4,0,0,0,4, 54,0
    };
    assert(b.n == sizeof(dial) && !memcmp(b.data, dial, b.n));
    const uint8_t token[] = {128,1,18,52,0,0,0,0,0,0,6,40,54,2,23,42};
    assert(dv_receive(&l, token, sizeof(token)-1, &reply, &rx) == DV_IGNORE);
    assert(dv_receive(&l, token, sizeof(token), &reply, &rx) == DV_CONTROL);
    assert(reply.n == sizeof(dial)+2 && reply.data[reply.n-1] == 42 && !l.ready);
    const uint8_t accept[] = {128,7,18,52,0,0,0,1,0,1,6,7,9,4,0,0,0,4};
    assert(dv_receive(&l, accept, sizeof(accept), &reply, &rx) == DV_CONTROL);
    assert(l.ready && reply.data[11] == 4 && !dv_voice(&l, &a).n);
    dv_press(&l, 300);
    b = dv_voice(&l, &a);
    assert(b.n == 172 && b.data[10] == 2 && b.data[11] == 4 && b.data[12] == 0xff);
    b = dv_voice(&l, &a);
    assert(b.n == 164 && !memcmp(b.data, "\x12\x34\x01\x40", 4));
    assert(dv_receive(&l, b.data, b.n, &reply, &rx) == DV_IGNORE);
    b.data[0] = 0;
    b.data[1] = 7;
    assert(dv_receive(&l, b.data, b.n, &reply, &rx) == DV_AUDIO && rx.ulaw[0] == 255);
    dv_release(&l);
    assert(!dv_voice(&l, &a).n && dv_disconnect(&l, 400).data[11] == 5);
}

static void echolink(void) {
    dv_link_t l = start("echolink", "echolink 456");
    char list[] = "@@@\r\n2\r\nTEST2\nOther\n1456\n192.0.2.2\n.\n\n\n\nTEST1\nHere\n456\n192.0.2.1\n";
    FILE *f = fmemopen(list, strlen(list), "r");
    assert(f && echo_find_node(f, &l.peer));
    fclose(f);
    assert(!strcmp(l.peer.host, "192.0.2.1") && !strcmp(l.peer.echo_call, "TEST1"));
    dv_packet_t hello = dv_connect(&l), reply;
    dv_audio_t audio = {0}, rx;
    assert(hello.n == 72 && !memcmp(hello.data, "\xc0\xc9\0\1\0\0\0\0\xc1\xca\0\x0f", 12));
    assert(!memcmp(hello.data + 28, "TEST1          OpenX6X00", 24));
    assert(echo_control(&l, hello.data, hello.n - 1) == DV_IGNORE && !l.ready);
    hello.data[32] = '2';
    assert(echo_control(&l, hello.data, hello.n) == DV_IGNORE && !l.ready);
    hello.data[32] = '1';
    assert(dv_receive(&l, hello.data, hello.n, &reply, &rx) == DV_IGNORE && !l.ready);
    assert(echo_control(&l, hello.data, hello.n) == DV_CONTROL && l.ready);
    assert(!dv_voice(&l, &audio).n);
    assert(!dv_press(&l, 100).n);
    for (int i = 0; i < 8; i++) {
        memset(audio.gsm[0], i, 33);
        dv_packet_t b = dv_voice(&l, &audio);
        if (i % 4 != 3) {
            assert(!b.n);
            continue;
        }
        assert(b.n == 144 && b.data[0] == 0xc0 && b.data[1] == 3 && b.data[3] == i / 4);
        assert(dv_receive(&l, b.data, b.n - 1, &reply, &rx) == DV_IGNORE);
        assert(dv_receive(&l, b.data, b.n, &reply, &rx) == DV_AUDIO);
        for (int j = 0; j < 4; j++) assert(rx.gsm[j][32] == i - 3 + j);
    }
    dv_release(&l);
    assert(!dv_voice(&l, &audio).n);
    dv_packet_t bye = dv_disconnect(&l, 0);
    assert(!l.ready && echo_control(&l, bye.data, bye.n) == DV_END);
}

int main(void) {
    dv_peer_t peer;
    assert(!dv_config(&peer, "dstar", "test1", "dstar peer.invalid 30051 C DCS999"));
    assert(!dv_config(&peer, "ysf", "test1", "ysf peer.invalid 65536"));
    assert(!dv_config(&peer, "allstar", "test1", "allstar peer.invalid 4569 x 456"));
    assert(!dv_config(&peer, "ysf", "", "ysf peer.invalid 42000"));
    assert(!dv_config(&peer, "echolink", "test1", "echolink 0"));
    assert(!dv_config(&peer, "echolink", "test1", "echolink bad"));
    assert(!dv_config(&peer, "echolink", "test1", "echolink 456 password"));
    switches();
    dstar();
    fusion();
    allstar();
    echolink();
    puts("PASS: off on entry / exit / mode change, PTT gating, 7 W, DCS, YSF DN, IAX2, EchoLink");
}
