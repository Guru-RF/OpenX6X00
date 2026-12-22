/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - the remote control keys of a Bluetooth headset as they come over the air (AVRCP PASS THROUGH), each with
 *  the device that sent it: a speaker-microphone's PTT button, which comes no other way, and whose play/pause it was.
 *
 *  Such a microphone says nothing on the hands-free link when its PTT button is pressed with the audio open: it sends
 *  REWIND pressed as the button goes down and REWIND let go as it comes up, and no FAST FORWARD (#526: on an X6200's
 *  monitor, two presses gave the same two packets each time; tools/bt_headset replays them). bluetoothd 5.65
 *  gives a media player only play, stop, pause, next and previous (bt_dev.c, player_call); the other keys it would make
 *  a key of with uinput, which the radios' kernels do not have, and nobody hears of them. The kernel's Bluetooth
 *  monitor, which btmon reads too, gives a copy of every packet: a filter in the kernel leaves only these few, so the
 *  audio beside them wakes nobody.
 *
 *  A key's packet is 22 bytes: the monitor's header (6), HCI's (4), L2CAP's (4), AVCTP's (3), and the AV/C frame: a
 *  CONTROL command to the panel, PASS THROUGH, the key with bit 7 set as it is let go, no more data.
 *
 *  Header only, for bt_dev.c and its host test (tools/bt_headset).
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */
#pragma once

#include <linux/filter.h>

#include <errno.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>

/* The kernel's, from net/bluetooth/hci_sock.h: BlueZ's headers are not among the GUI's */
#define BT_AF               31
#define BT_PROTO_HCI        1
#define BT_CHANNEL_RAW      0
#define BT_CHANNEL_MONITOR  2
#define BT_DEV_NONE         0xffff
#define BT_GETCONNLIST      _IOR('H', 212, int)
#define BT_LINK_ACL         1

#define BT_AVKEY_LEN        22

/* AV/C's keys (AVRCP 1.6, the panel's operation ids) */
#define BT_AVKEY_PLAY       0x44
#define BT_AVKEY_STOP       0x45
#define BT_AVKEY_PAUSE      0x46
#define BT_AVKEY_REWIND     0x48
#define BT_AVKEY_FORWARD    0x49

typedef struct {
    uint16_t adapter;       /* hciN's N */
    uint16_t handle;        /* the link it came on */
    uint8_t  key;
    bool     released;
} bt_avkey_t;

struct bt_avkey_sockaddr {
    sa_family_t family;
    uint16_t    dev;
    uint16_t    channel;
};

struct bt_avkey_conn {
    uint16_t handle;
    uint8_t  addr[6];       /* the last byte of the address first */
    uint8_t  type, out;
    uint16_t state;
    uint32_t link_mode;
};

/* The monitor, not waiting for a packet, with only the keys let through. -1, errno set: a kernel without it, or no
 * right to it (it needs CAP_NET_RAW: the GUI is root on the radio, not on a PC) */
static inline int bt_avkey_open(void) {
    /* The multi-byte fields of the first two headers are little-endian, a BPF load is big-endian */
    static struct sock_filter f[] = {
        BPF_STMT(BPF_LD | BPF_W | BPF_LEN, 0),
        BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, BT_AVKEY_LEN, 0, 8),
        BPF_STMT(BPF_LD | BPF_H | BPF_ABS, 0),              /* an ACL packet received (5) */
        BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, 0x0500, 0, 6),
        BPF_STMT(BPF_LD | BPF_H | BPF_ABS, 15),             /* AVCTP: for AVRCP */
        BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, 0x110e, 0, 4),
        BPF_STMT(BPF_LD | BPF_W | BPF_ABS, 16),             /* 0x0e, CONTROL, the panel, PASS THROUGH */
        BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, 0x0e00487c, 0, 2),
        BPF_STMT(BPF_LD | BPF_W | BPF_LEN, 0),
        BPF_STMT(BPF_RET | BPF_A, 0),
        BPF_STMT(BPF_RET | BPF_K, 0),
    };
    struct sock_fprog        prog = { .len = sizeof(f) / sizeof(f[0]), .filter = f };
    struct bt_avkey_sockaddr a    = { .family = BT_AF, .dev = BT_DEV_NONE, .channel = BT_CHANNEL_MONITOR };
    int                      fd   = socket(BT_AF, SOCK_RAW | SOCK_CLOEXEC | SOCK_NONBLOCK, BT_PROTO_HCI);

    if (fd < 0) {
        return -1;
    }
    /* The filter first: bound, the packets come */
    if (setsockopt(fd, SOL_SOCKET, SO_ATTACH_FILTER, &prog, sizeof(prog)) != 0 ||
        bind(fd, (struct sockaddr *)&a, sizeof(a)) != 0) {
        int e = errno;

        close(fd);
        errno = e;
        return -1;
    }
    return fd;
}

/* The key in a packet of the monitor's, false where it is none */
static inline bool bt_avkey_parse(const uint8_t *p, size_t n, bt_avkey_t *k) {
    if (n != BT_AVKEY_LEN || p[0] != 5 || p[1] != 0 ||      /* the monitor: an ACL packet received */
        p[4] != 16 || p[5] != 0 || (p[7] & 0x30) == 0x10 || /* HCI: a packet's start, 12 bytes */
        p[8] != 12 || p[9] != 0 || p[10] != 8 || p[11] != 0 ||
        (p[14] & 0x0f) != 0 || p[15] != 0x11 || p[16] != 0x0e ||    /* AVCTP: one packet, a command, for AVRCP */
        p[17] != 0x00 || p[18] != 0x48 || p[19] != 0x7c) {          /* CONTROL, the panel, PASS THROUGH */
        return false;
    }
    k->adapter  = (uint16_t)(p[2] | p[3] << 8);
    k->handle   = (uint16_t)((p[6] | p[7] << 8) & 0x0fff);
    k->key      = p[20] & 0x7f;
    k->released = (p[20] & 0x80) != 0;
    return true;
}

/* Whose link the handle is, "AA:BB:CC:DD:EE:FF"; false, out "", where the kernel does not know it (any more). The
 * monitor's own socket is refused this question */
static inline bool bt_avkey_addr(uint16_t adapter, uint16_t handle, char out[18]) {
    struct {
        uint16_t             dev, n;
        struct bt_avkey_conn c[16];
    } l;
    int  fd    = socket(BT_AF, SOCK_RAW | SOCK_CLOEXEC, BT_PROTO_HCI);
    bool found = false;

    out[0] = '\0';
    memset(&l, 0, sizeof(l));
    l.dev = adapter;
    l.n   = sizeof(l.c) / sizeof(l.c[0]);
    if (fd >= 0 && ioctl(fd, BT_GETCONNLIST, &l) >= 0) {
        for (int i = 0; i < l.n && !found; i++) {
            const uint8_t *a = l.c[i].addr;

            if (l.c[i].handle == handle && l.c[i].type == BT_LINK_ACL) {
                snprintf(out, 18, "%02X:%02X:%02X:%02X:%02X:%02X", a[5], a[4], a[3], a[2], a[1], a[0]);
                found = true;
            }
        }
    }
    if (fd >= 0) close(fd);
    return found;
}
