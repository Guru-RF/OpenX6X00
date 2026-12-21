/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - host test of the Bluetooth adapter the GUI uses (src/bt_pick.h, from OlivLoze's fork): with
 *  Settings > Bluetooth > USB dongle off it is hci0 whatever else is there, as always; with it on a dongle when one
 *  is plugged in (the lowest number of several), else the radio's own chip. What an adapter is comes from sysfs, on each
 *  radio by its own rule, and one that cannot be told is never a dongle: no headset hands-free on it.
 *  An adapter's connections (hci0:12) are not adapters.
 *
 *  bt_pick_test look <class directory> x6100|x6200 on|off: what the GUI makes of that stand-in sysfs, "hci0 own" a line
 *  and the one in use last, for bt_dongle_test.py, which holds /usr/sbin/bt-dongle against it. See the Makefile.
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */

#include "bt_pick.h"

#include <stdio.h>

/* The two places an adapter sits in, on either radio: the MUSB host and the SoC's other USB host */
#define MUSB_LINK   "../../devices/platform/soc/1c19000.usb/musb-hdrc.1.auto/usb2/2-1/2-1:1.0/bluetooth/hci0"
#define EHCI_LINK   "../../devices/platform/soc/1c1a000.usb/usb1/1-1/1-1:1.0/bluetooth/hci1"
#define UART_LINK   "../../devices/platform/soc/1c28400.serial/serial0/serial0-0/bluetooth/hci0"

#define OWN         BT_HCI_OWN
#define DONGLE      BT_HCI_DONGLE
#define UNKNOWN     BT_HCI_UNKNOWN

static int checks, failed;

static void check(bool ok, const char *what) {
    checks++;
    if (!ok) {
        failed++;
        printf("FAIL %s\n", what);
    }
}

static const char *pick(const bt_hci_t *h, int n, bool on) {
    int i = bt_hci_pick(h, n, on);

    return i < 0 ? "-" : h[i].name;
}

static bt_hci_kind_t kind(const char *link, const char *id, bool wifi, bool x6200) {
    bt_hci_sys_t s = {.wifi = wifi};

    snprintf(s.link, sizeof(s.link), "%s", link);
    snprintf(s.id, sizeof(s.id), "%s", id);
    return bt_hci_kind(&s, x6200);
}

/* The GUI's own look at a sysfs, printed (bt_dongle_test.py) */
static int look(const char *dir, bool x6200, bool on) {
    bt_hci_t       h[8];
    int            n = 0, i;
    DIR           *d = opendir(dir);
    struct dirent *e;

    while (d && n < 8 && (e = readdir(d)) != NULL) {
        bt_hci_sys_t s;

        if (!bt_hci_name_ok(e->d_name)) continue;
        bt_hci_look(dir, e->d_name, &s);
        snprintf(h[n].name, sizeof(h[n].name), "%.15s", e->d_name);
        h[n].kind = bt_hci_kind(&s, x6200);
        printf("%s %s %s\n", h[n].name, h[n].kind == OWN ? "own" : h[n].kind == DONGLE ? "dongle" : "unknown",
               s.id[0] ? s.id : ":");
        n++;
    }
    if (d) closedir(d);
    i = bt_hci_pick(h, n, on);
    printf("use %s %s\n", i < 0 ? "-" : h[i].name, i >= 0 && on && h[i].kind == DONGLE ? "dongle" : "-");
    return 0;
}

int main(int argc, char **argv) {
    if (argc == 5 && !strcmp(argv[1], "look")) {
        return look(argv[2], !strcmp(argv[3], "x6200"), !strcmp(argv[4], "on"));
    }

    /* The X6100: its chip on the MUSB host, a dongle anywhere else on USB */
    check(kind(MUSB_LINK, "0bda:b720", true, false) == OWN, "X6100: the chip on the MUSB host is the radio's own");
    check(kind(MUSB_LINK, "", false, false) == OWN, "X6100: the place alone says so");
    check(kind(EHCI_LINK, "0a12:0001", false, false) == DONGLE, "X6100: an adapter on the EHCI host is a dongle");
    check(kind("", "0a12:0001", false, false) == UNKNOWN, "X6100: an unreadable link: not told");
    check(kind(UART_LINK, "", false, false) == UNKNOWN, "X6100: an adapter not on USB: not told");

    /* The X6200: the other way round, and the place alone is not enough */
    check(kind(EHCI_LINK, "0bda:d723", true, true) == OWN, "X6200: the chip on the EHCI host is the radio's own");
    check(kind(EHCI_LINK, "0bda:d723", false, true) == OWN, "X6200: ... with its WiFi not there, by its id");
    check(kind(EHCI_LINK, "0bda:c820", true, true) == OWN, "X6200: ... another chip with a WiFi beside it");
    check(kind(MUSB_LINK, "0bda:d723", false, true) == OWN, "X6200: the chip on the MUSB host too: its id");
    check(kind(MUSB_LINK, "0bda:c820", true, true) == OWN, "X6200: a WiFi adapter on the MUSB host: never a dongle");
    check(kind(MUSB_LINK, "0a12:0001", false, true) == DONGLE, "X6200: a dongle in the HOST port");
    check(kind(MUSB_LINK, "", false, true) == UNKNOWN, "X6200: the HOST port and no id: not told");
    check(kind(EHCI_LINK, "0a12:0001", false, true) == UNKNOWN,
          "X6200: another adapter where the chip sits: not told, the chip may have another id");
    check(kind("", "0a12:0001", false, true) == UNKNOWN, "X6200: an unreadable link: not told");
    check(kind(UART_LINK, "", false, true) == UNKNOWN, "X6200: an adapter not on USB: not told");

    check(bt_hci_name_ok("hci0") && bt_hci_name_ok("hci12"), "hci0, hci12: adapters");
    check(!bt_hci_name_ok("hci0:12") && !bt_hci_name_ok("hci") && !bt_hci_name_ok(".") &&
          !bt_hci_name_ok("hcix") && !bt_hci_name_ok("hci0123456789abcd"), "a connection, dots and odd names: not");

    /* None */
    check(bt_hci_pick(NULL, 0, false) < 0 && bt_hci_pick(NULL, 0, true) < 0, "no adapter: none, either way");

    /* The radio's own alone, as nearly every radio */
    bt_hci_t own[] = {{"hci0", OWN}};
    check(!strcmp(pick(own, 1, false), "hci0"), "own alone, off: hci0");
    check(!strcmp(pick(own, 1, true), "hci0"), "own alone, on: hci0, the radio's own");

    /* A dongle that came first (hci0) and the chip after it (hci1), as at a start with the dongle in */
    bt_hci_t first[] = {{"hci1", OWN}, {"hci0", DONGLE}};
    check(!strcmp(pick(first, 2, false), "hci0"), "dongle hci0 and chip hci1, off: hci0, as always");
    check(!strcmp(pick(first, 2, true), "hci0"), "dongle hci0 and chip hci1, on: the dongle");

    /* The chip as hci0 and a dongle plugged in later, hci1 */
    bt_hci_t later[] = {{"hci0", OWN}, {"hci1", DONGLE}};
    check(!strcmp(pick(later, 2, false), "hci0"), "chip hci0 and dongle hci1, off: hci0, the chip, as always");
    check(!strcmp(pick(later, 2, true), "hci1"), "chip hci0 and dongle hci1, on: the dongle");

    /* The chip let go for the dongle: the dongle alone; off, hci0 only if it is hci0 */
    bt_hci_t alone[] = {{"hci1", DONGLE}};
    check(!strcmp(pick(alone, 1, true), "hci1"), "the dongle alone as hci1, on: it");
    check(bt_hci_pick(alone, 1, false) < 0, "the dongle alone as hci1, off: no hci0, none (as hci0 always was)");

    /* The chip back after a reset as hci2, no hci0 */
    bt_hci_t reset[] = {{"hci2", OWN}};
    check(!strcmp(pick(reset, 1, true), "hci2"), "the chip alone as hci2, on: it");

    /* Two dongles: the lowest number, whatever order the directory lists them in */
    bt_hci_t two[] = {{"hci12", DONGLE}, {"hci3", OWN}, {"hci2", DONGLE}};
    check(!strcmp(pick(two, 3, true), "hci2"), "two dongles, on: the lowest number");

    /* One that cannot be told: after a dongle, after the radio's own, and better than none */
    bt_hci_t odd[] = {{"hci0", UNKNOWN}, {"hci1", OWN}, {"hci2", DONGLE}};
    check(!strcmp(pick(odd, 3, true), "hci2"), "not told, own and dongle, on: the dongle");
    check(!strcmp(pick(odd, 2, true), "hci1"), "not told and own, on: the radio's own");
    check(!strcmp(pick(odd, 1, true), "hci0"), "not told alone, on: it");
    check(!strcmp(pick(odd, 3, false), "hci0"), "off: hci0 whatever it is, as always");

    /* Settings' "not recognised": no dongle, but one that may be */
    bt_hci_t combo[] = {{"hci0", OWN}, {"hci1", OWN}};
    check(!bt_hci_untold(NULL, 0) && !bt_hci_untold(own, 1), "no adapter, or the radio's own alone: nothing to say");
    check(!bt_hci_untold(later, 2) && !bt_hci_untold(odd, 3), "a dongle in use: nothing to say");
    check(bt_hci_untold(odd, 1), "one alone that cannot be told: said");
    check(bt_hci_untold(odd, 2), "... beside the radio's own: said, not \"not plugged in\"");
    check(bt_hci_untold(combo, 2), "one more that counts as the radio's own (a dongle with WiFi too): said");

    printf("bt_pick: %d checks, %d failed\n", checks, failed);
    return failed ? 1 : 0;
}
