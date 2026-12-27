/* SPDX-License-Identifier: LGPL-2.1-or-later
 * Keyboard rediscovery (#536). Run the worker's wait with a fake BlueZ
 * object manager and clock. No system bus, adapter or pairing agent.
 */
#include <assert.h>
#include <gio/gio.h>
#include <stdio.h>

#include "kbd_hyper.h"

static gint64 elapsed_us;
static void advance_clock(gulong usec);
static GVariant *bluez_reply(const char *method, GVariant *params);

static FILE *no_file(const char *path, const char *mode) {
    return NULL;
}

#define g_dbus_connection_call_sync(c, dest, path, iface, method, params, type, flags, timeout, cancel, err) \
    bluez_reply(method, params)
#define g_get_monotonic_time() elapsed_us
#define g_usleep(usec) advance_clock(usec)
#define fopen no_file
#include "bt_dev.c"

static const char addr[] = "12:34:56:78:9A:BC";
static const char *keyboard_transport;
static char filter[8];
static bool active, released;
static int starts, stops;
static gint64 appears_at;

static void advance_clock(gulong usec) {
    assert(usec > 0 && usec <= G_USEC_PER_SEC / 2);
    if (!released) {
        /* A Space key-up with CapsLock held during discovery must never trigger PTT. */
        kbd_hyper_t keys = { .held = true };
        kbd_hyper_action_t action = HYPER_NONE;
        assert(kbd_hyper_key(&keys, KEY_SPACE, 0, &action) != HYPER_CHORD);
        assert(action == HYPER_NONE);
        released = true;
    }
    elapsed_us += usec;
    assert(elapsed_us <= PAIR_FIND_S * G_USEC_PER_SEC);
}

static GVariant *objects(void) {
    GVariantBuilder devices;
    g_variant_builder_init(&devices, G_VARIANT_TYPE("a{oa{sa{sv}}}"));
    if (active && !strcmp(filter, keyboard_transport) && elapsed_us >= appears_at) {
        GVariantBuilder props, ifaces;
        g_variant_builder_init(&props, G_VARIANT_TYPE("a{sv}"));
        g_variant_builder_add(&props, "{sv}", "Address", g_variant_new_string(addr));
        if (!strcmp(filter, "bredr")) {
            g_variant_builder_add(&props, "{sv}", "Class", g_variant_new_uint32(0x2540));
        } else {
            g_variant_builder_add(&props, "{sv}", "Name", g_variant_new_string("LE Keyboard"));
            g_variant_builder_add(&props, "{sv}", "Appearance", g_variant_new_uint16(0x03c1));
        }
        g_variant_builder_init(&ifaces, G_VARIANT_TYPE("a{sa{sv}}"));
        g_variant_builder_add(&ifaces, "{sa{sv}}", "org.bluez.Device1", &props);
        g_variant_builder_add(&devices, "{oa{sa{sv}}}", "/org/bluez/hci0/dev_12_34_56_78_9A_BC", &ifaces);
    }
    return g_variant_new("(a{oa{sa{sv}}})", &devices);
}

static GVariant *bluez_reply(const char *method, GVariant *params) {
    if (!strcmp(method, "GetManagedObjects")) return objects();
    if (!strcmp(method, "SetDiscoveryFilter")) {
        GVariant *props = g_variant_get_child_value(params, 0);
        const char *transport;
        assert(!active);
        assert(g_variant_lookup(props, "Transport", "&s", &transport));
        assert(!strcmp(transport, starts % 2 ? "bredr" : "le"));
        g_strlcpy(filter, transport, sizeof(filter));
        g_variant_unref(props);
        g_variant_unref(params);
    } else if (!strcmp(method, "StartDiscovery")) {
        int elapsed_s = (starts / 2) * (SCAN_LE_S + SCAN_BREDR_S) + (starts % 2) * SCAN_LE_S;
        assert(!active && elapsed_us == elapsed_s * G_USEC_PER_SEC);
        active = true;
        starts++;
    } else {
        assert(!strcmp(method, "StopDiscovery") && active);
        active = false;
        stops++;
    }
    return g_variant_new("()");
}

static void search(const char *transport, const char *name, const char *old_addr, int half_seconds, int turns) {
    char out[18] = "";
    keyboard_transport = transport;
    appears_at = half_seconds * (G_USEC_PER_SEC / 2);
    elapsed_us = 0;
    starts = stops = 0;
    released = false;
    bool found = wait_keyboard(name, old_addr, out, sizeof(out));
    assert(found == (transport[0] != '\0'));
    if (found) assert(!strcmp(out, addr));
    assert(elapsed_us == appears_at && starts == turns && stops == starts && !active);
    bt_key_event_t event;
    bool lost;
    assert(released && bt_dev_keys_take(&event, 1, &lost) == 0 && !lost);
}

int main(void) {
    S.conn = g_object_new(G_TYPE_DBUS_CONNECTION, NULL);
    search("bredr", "", addr, 7, 2);                         /* nameless at 3.5 s */
    search("le", "LE Keyboard", "12:34:56:78:9A:01", 1, 1); /* new address at 0.5 s */
    search("", "", addr, PAIR_FIND_S * 2, 8);                /* final BR/EDR turn cut short */
    g_object_unref(S.conn);
    puts("bt_keyboard: classic, LE and timeout passed");
    return 0;
}
