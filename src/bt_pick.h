/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - which Bluetooth adapter the radio uses, among those the kernel lists (/sys/class/bluetooth): the
 *  radio's own, its WiFi/BT chip, or a USB dongle. With Settings > Bluetooth > USB dongle on, a dongle when one is
 *  plugged in, else the radio's own; with it off hci0, as always. Only on a dongle does a headset go hands-free (HFP):
 *  on the X6100's chip the hands-free link (SCO) gave no audio and dropped the WiFi. So an adapter is a dongle only
 *  when sysfs says so, and one that cannot be told is used as the radio's own is, never hands-free (bt_hci_kind).
 *  The scripts ask /usr/sbin/bt-dongle, which goes by the same rule (tools/bt_dongle runs both on the same trees).
 *  Header only, for bt_dev.c and its host test.
 *
 *  From OlivLoze's fork (F4OLI, 07a4140f and 3497515f), with the switch.
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */
#pragma once

#include <dirent.h>
#include <limits.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

typedef enum {
    BT_HCI_UNKNOWN,     /* cannot be told: used as the radio's own, no headset hands-free on it */
    BT_HCI_OWN,         /* the radio's own WiFi/BT chip */
    BT_HCI_DONGLE,      /* a USB dongle */
} bt_hci_kind_t;

typedef struct {
    char          name[16];     /* hci0, hci1... */
    bt_hci_kind_t kind;
} bt_hci_t;

/* What sysfs says of an adapter (bt_hci_look) */
typedef struct {
    char link[256];     /* where it sits, "" where unreadable:
                         * "../../devices/platform/soc/1c19000.usb/musb-hdrc.1.auto/usb1/1-1/1-1:1.0/bluetooth/hci0" */
    char id[10];        /* its USB device, "0bda:d723"; "" where unreadable */
    bool wifi;          /* the same USB device is a WiFi adapter too */
} bt_hci_sys_t;

/* The X6200's own chip, an RTL8723DU: its USB id (linux, rtw88/rtw8723du.c) */
#define BT_HCI_X6200_ID "0bda:d723"

/* An adapter's own entry: hci0, hci1..., not one of its connections (hci0:12) */
static inline bool bt_hci_name_ok(const char *name) {
    return strncmp(name, "hci", 3) == 0 && name[3] >= '0' && name[3] <= '9' && !strchr(name, ':') &&
           strlen(name) < sizeof(((bt_hci_t *)0)->name);
}

/* The two radios have it the other way round. The X6100's chip is the adapter on the MUSB host (musb-hdrc in its
 * link), and a dongle in the USB-A port sits on any other. On the X6200 the HOST port is the MUSB host, and its chip
 * sits on the SoC's other USB host (usb_devices.cpp, log_host_port). Nobody has read an X6200's own link, so there the
 * place alone is not enough: an adapter that is a WiFi adapter too, or has the chip's id, is the radio's own wherever
 * it sits, and a dongle is one in the HOST port that says what it is and is neither */
static inline bt_hci_kind_t bt_hci_kind(const bt_hci_sys_t *s, bool x6200) {
    const char *usb  = strstr(s->link, "/usb");
    bool        musb = strstr(s->link, "musb-hdrc") != NULL;

    if (!usb || usb[4] < '0' || usb[4] > '9') {
        return BT_HCI_UNKNOWN;      /* no link, or not on USB */
    }
    if (!x6200) {
        return musb ? BT_HCI_OWN : BT_HCI_DONGLE;
    }
    if (s->wifi || strcmp(s->id, BT_HCI_X6200_ID) == 0) {
        return BT_HCI_OWN;
    }
    return musb && s->id[0] ? BT_HCI_DONGLE : BT_HCI_UNKNOWN;
}

/* Reads what sysfs says of the adapter name; sys is /sys/class/bluetooth */
static inline void bt_hci_look(const char *sys, const char *name, bt_hci_sys_t *s) {
    char           path[PATH_MAX + 300], dev[PATH_MAX];
    char           vid[5] = "", pid[5] = "";
    ssize_t        l;
    DIR           *d;
    struct dirent *e;

    memset(s, 0, sizeof(*s));
    snprintf(path, sizeof(path), "%s/%s", sys, name);
    l = readlink(path, s->link, sizeof(s->link) - 1);
    s->link[l > 0 ? l : 0] = '\0';

    /* .../usb1/1-1/1-1:1.0/bluetooth/hci0: 1-1 is the USB device, 1-1:1.0, 1-1:1.1... are its functions */
    snprintf(path, sizeof(path), "%s/%s/../../..", sys, name);
    if (!realpath(path, dev)) {
        return;
    }
    for (int i = 0; i < 2; i++) {
        FILE *f;

        snprintf(path, sizeof(path), "%s/%s", dev, i ? "idProduct" : "idVendor");
        f = fopen(path, "r");
        if (f) {
            if (fscanf(f, "%4s", i ? pid : vid) != 1) (i ? pid : vid)[0] = '\0';
            fclose(f);
        }
    }
    if (strlen(vid) == 4 && strlen(pid) == 4) {
        snprintf(s->id, sizeof(s->id), "%s:%s", vid, pid);
    }
    d = opendir(dev);
    while (d && !s->wifi && (e = readdir(d)) != NULL) {
        if (!strchr(e->d_name, ':')) {
            continue;
        }
        snprintf(path, sizeof(path), "%s/%s/net", dev, e->d_name);
        s->wifi = access(path, F_OK) == 0;
        snprintf(path, sizeof(path), "%s/%s/ieee80211", dev, e->d_name);
        s->wifi = s->wifi || access(path, F_OK) == 0;
    }
    if (d) closedir(d);
}

/* No dongle among the n listed, but one that may be: an adapter that cannot be told, or one more that counts as the
 * radio's own (WiFi and Bluetooth in one dongle, on the X6200). Settings says so, instead of "not plugged in" */
static inline bool bt_hci_untold(const bt_hci_t *h, int n) {
    int own = 0, unknown = 0;

    for (int i = 0; i < n; i++) {
        if (h[i].kind == BT_HCI_DONGLE) {
            return false;
        }
        if (h[i].kind == BT_HCI_OWN) {
            own++;
        } else {
            unknown++;
        }
    }
    return unknown > 0 || own > 1;
}

/* The one in use among the n listed, its index; -1 none. Among dongles the lowest number; without one the radio's
 * own, or the one that cannot be told */
static inline int bt_hci_pick(const bt_hci_t *h, int n, bool dongle_on) {
    int best = -1;

    for (int i = 0; i < n; i++) {
        if (!dongle_on) {
            if (strcmp(h[i].name, "hci0") == 0) {
                return i;
            }
        } else if (best < 0 || h[i].kind > h[best].kind ||
                   (h[i].kind == h[best].kind && atoi(h[i].name + 3) < atoi(h[best].name + 3))) {
            best = i;       /* a dongle before the radio's own, that before one that cannot be told */
        }
    }
    return best;
}
