/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - host test of the WiFi window's list (src/wifi.cpp, wifi_get_available_access_points()) with hidden
 *  networks around: access points that send no SSID.
 *
 *  The real wifi.cpp on the PC build's LVGL, with GLib's real objects. NetworkManager is not asked for anything: the
 *  client, the device and the access points are objects of the test's own types, and the libnm calls wifi.cpp makes
 *  on them are the test's (a symbol of the program goes before the library's). An access point's SSID is NULL when it
 *  sends none, as libnm gives it (an empty SSID on D-Bus is made NULL too).
 *
 *  Checked:
 *  - not connected, three hidden networks among named ones: no row for any hidden one (before: a "--" row each,
 *    sorted before the named networks, and the knob stuck on them)
 *  - connected to one of the hidden networks (a profile made elsewhere), the active access point among the other
 *    hidden ones: one row for it, marked connected, the other hidden ones still left out
 *  - the same with the active hidden access point first, last and in the middle of NetworkManager's list
 *  - connected to a named network with two access points: one row, the strongest, marked connected; the hidden
 *    networks left out
 *  - the device not activated: nothing marked connected
 *  See the Makefile.
 *
 *  Copyright (c) 2026 Dave Stewart K7XST
 */

#include "wifi.h"

extern "C" {
#include "lvgl.h"
#include "params/params.h"
#include "radio.h"
}

#include <glib-object.h>
#include <NetworkManager.h>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

/* ---- What wifi.cpp calls of the rest of the GUI, stood in for ---- */

extern "C" {

params_t params;
uint32_t lv_tick_mono_now;

void radio_wifi_power(bool on) {
    (void)on;
}

void params_bool_set(params_bool_t *var, bool x) {
    var->x = x;
}

void msg_update_text_fmt(const char *fmt, ...) {
    (void)fmt;
}

int sh_run(const char *cmd, char *out, size_t size) {
    (void)cmd, (void)out, (void)size;
    return 0;
}

void buttons_refresh(void) {
}

}   /* extern "C" */

/* ---- NetworkManager, played by the test ---- */

static GType     dev_type, client_type, ap_type;
static GObject  *the_client, *the_dev;
static guint     dev_state = NM_DEVICE_STATE_ACTIVATED;
static GPtrArray *aps;              /* the device's access points, as NetworkManager lists them */
static GObject  *active;            /* its active access point, NULL when none */

static GObject *new_ap(const char *ssid, guint8 strength, const char *bssid) {
    GObject *ap = (GObject *)g_object_new(ap_type, NULL);

    if (ssid) {
        g_object_set_data_full(ap, "ssid", g_bytes_new(ssid, strlen(ssid)), (GDestroyNotify)g_bytes_unref);
    }
    g_object_set_data(ap, "strength", GUINT_TO_POINTER(strength));
    g_object_set_data_full(ap, "bssid", g_strdup(bssid), g_free);
    return ap;
}

extern "C" {

GType nm_client_get_type(void) { return client_type; }
GType nm_device_get_type(void) { return dev_type; }
GType nm_device_wifi_get_type(void) { return dev_type; }
GType nm_access_point_get_type(void) { return ap_type; }

NMClient *nm_client_new(GCancellable *c, GError **error) {
    (void)c, (void)error;
    return (NMClient *)the_client;
}

const GPtrArray *nm_client_get_devices(NMClient *client) {
    static GPtrArray *arr;

    (void)client;
    if (!arr) {
        arr = g_ptr_array_new();
        g_ptr_array_add(arr, the_dev);
    }
    return arr;
}

NMDevice *nm_client_get_device_by_iface(NMClient *client, const char *iface) {
    (void)client;
    return strcmp(iface, "wlan0") == 0 ? (NMDevice *)the_dev : NULL;
}

const GPtrArray *nm_client_get_connections(NMClient *client) {
    static GPtrArray *none;

    (void)client;
    if (!none) none = g_ptr_array_new();
    return none;
}

NMRemoteConnection *nm_client_get_connection_by_id(NMClient *client, const char *id) {
    (void)client, (void)id;
    return NULL;
}

void nm_client_dbus_set_property(NMClient *client, const char *path, const char *iface, const char *name, GVariant *v,
                                 int timeout, GCancellable *c, GAsyncReadyCallback cb, gpointer data) {
    (void)client, (void)path, (void)iface, (void)name, (void)timeout, (void)c, (void)cb, (void)data;
    g_variant_unref(g_variant_ref_sink(v));
}

const char *nm_device_get_iface(NMDevice *d) {
    (void)d;
    return "wlan0";
}

const char *nm_device_get_driver(NMDevice *d) {
    (void)d;
    return "rtl8723bu";
}

NMDeviceState nm_device_get_state(NMDevice *d) {
    (void)d;
    return (NMDeviceState)dev_state;
}

NMActiveConnection *nm_device_get_active_connection(NMDevice *d) {
    (void)d;
    return NULL;
}

NMIPConfig *nm_device_get_ip4_config(NMDevice *d) {
    (void)d;
    return NULL;
}

const GPtrArray *nm_device_wifi_get_access_points(NMDeviceWifi *d) {
    (void)d;
    return aps;
}

NMAccessPoint *nm_device_wifi_get_active_access_point(NMDeviceWifi *d) {
    (void)d;
    return (NMAccessPoint *)active;
}

gint64 nm_device_wifi_get_last_scan(NMDeviceWifi *d) {
    (void)d;
    return 1;
}

void nm_device_wifi_request_scan_async(NMDeviceWifi *d, GCancellable *c, GAsyncReadyCallback cb, gpointer data) {
    (void)d, (void)c, (void)cb, (void)data;
}

GBytes *nm_access_point_get_ssid(NMAccessPoint *ap) {
    return (GBytes *)g_object_get_data(G_OBJECT(ap), "ssid");
}

const char *nm_access_point_get_bssid(NMAccessPoint *ap) {
    return (const char *)g_object_get_data(G_OBJECT(ap), "bssid");
}

guint8 nm_access_point_get_strength(NMAccessPoint *ap) {
    return (guint8)GPOINTER_TO_UINT(g_object_get_data(G_OBJECT(ap), "strength"));
}

NM80211Mode nm_access_point_get_mode(NMAccessPoint *ap) {
    (void)ap;
    return NM_802_11_MODE_INFRA;
}

NM80211ApFlags nm_access_point_get_flags(NMAccessPoint *ap) {
    (void)ap;
    return NM_802_11_AP_FLAGS_PRIVACY;
}

NM80211ApSecurityFlags nm_access_point_get_wpa_flags(NMAccessPoint *ap) {
    (void)ap;
    return NM_802_11_AP_SEC_NONE;
}

NM80211ApSecurityFlags nm_access_point_get_rsn_flags(NMAccessPoint *ap) {
    (void)ap;
    return (NM80211ApSecurityFlags)(NM_802_11_AP_SEC_PAIR_CCMP | NM_802_11_AP_SEC_GROUP_CCMP |
                                    NM_802_11_AP_SEC_KEY_MGMT_PSK);
}

GPtrArray *nm_access_point_filter_connections(NMAccessPoint *ap, const GPtrArray *connections) {
    (void)ap, (void)connections;
    return g_ptr_array_new();
}

}   /* extern "C" */

/* ---- The checks ---- */

static int cases, good;

static void check(bool ok, const char *fmt, ...) {
    va_list ap;

    cases++;
    good += ok;
    printf("%s ", ok ? "  ok " : "  BAD");
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    putchar('\n');
}

/* The list as the window gets it, one "ssid bssid strength [connected]" per row */
static std::vector<std::string> rows(bool *any_connected) {
    wifi_ap_arr_t            list = wifi_get_available_access_points();
    std::vector<std::string> out;

    for (uint i = 0; i < list.count; i++) {
        const wifi_ap_info_t *a = &list.ap_arr[i];
        char                  row[160];

        snprintf(row, sizeof(row), "%s %s %u%s", a->ssid_len ? a->ssid : "(hidden)", a->bssid, (unsigned)a->strength,
                 a->is_connected ? " connected" : "");
        out.push_back(row);
    }
    *any_connected = list.is_connected;
    wifi_aps_info_delete(list);
    return out;
}

static std::string join(const std::vector<std::string> &v) {
    std::string s;

    for (const std::string &r : v) s += (s.empty() ? "" : ", ") + r;
    return s.empty() ? "(none)" : s;
}

static void set_aps(std::vector<GObject *> list) {
    g_ptr_array_set_size(aps, 0);
    for (GObject *ap : list) g_ptr_array_add(aps, ap);
}

int main(void) {
    lv_init();
    dev_type = g_type_register_static_simple(G_TYPE_OBJECT, "TestDevice", sizeof(GObjectClass), NULL, sizeof(GObject), NULL,
                                             (GTypeFlags)0);
    client_type = g_type_register_static_simple(G_TYPE_OBJECT, "TestClient", sizeof(GObjectClass), NULL, sizeof(GObject),
                                                NULL, (GTypeFlags)0);
    ap_type = g_type_register_static_simple(G_TYPE_OBJECT, "TestAccessPoint", sizeof(GObjectClass), NULL, sizeof(GObject),
                                            NULL, (GTypeFlags)0);
    g_signal_new("state-changed", dev_type, G_SIGNAL_RUN_FIRST, 0, NULL, NULL, NULL, G_TYPE_NONE, 3, G_TYPE_UINT,
                 G_TYPE_UINT, G_TYPE_UINT);
    g_signal_new("device-added", client_type, G_SIGNAL_RUN_FIRST, 0, NULL, NULL, NULL, G_TYPE_NONE, 1, G_TYPE_OBJECT);
    g_signal_new("device-removed", client_type, G_SIGNAL_RUN_FIRST, 0, NULL, NULL, NULL, G_TYPE_NONE, 1, G_TYPE_OBJECT);
    the_client = (GObject *)g_object_new(client_type, NULL);
    the_dev = (GObject *)g_object_new(dev_type, NULL);
    aps = g_ptr_array_new();

    params.wifi_enabled.x = true;
    wifi_power_setup();

    GObject *home = new_ap("home", 70, "AA:00:00:00:00:01");
    GObject *home2 = new_ap("home", 40, "AA:00:00:00:00:02");
    GObject *cafe = new_ap("cafe", 50, "AA:00:00:00:00:03");
    GObject *h1 = new_ap(NULL, 80, "BB:00:00:00:00:01");
    GObject *h2 = new_ap(NULL, 60, "BB:00:00:00:00:02");
    GObject *h3 = new_ap(NULL, 30, "BB:00:00:00:00:03");
    bool     conn;
    std::vector<std::string> r;

    printf("Not connected, three hidden networks among named ones\n");
    dev_state = NM_DEVICE_STATE_DISCONNECTED;
    active = NULL;
    set_aps({h1, home, h2, cafe, h3, home2});
    r = rows(&conn);
    check(r.size() == 2 && r[0] == "home AA:00:00:00:00:01 70" && r[1] == "cafe AA:00:00:00:00:03 50" && !conn,
          "the named networks only, the strongest of each: %s", join(r).c_str());

    printf("Connected to a hidden network, among the other hidden ones\n");
    dev_state = NM_DEVICE_STATE_ACTIVATED;
    const char *where[] = {"first", "in the middle", "last"};
    std::vector<std::vector<GObject *>> orders = {{h2, h1, h3, home, cafe}, {h1, home, h2, cafe, h3},
                                                 {h1, home, h3, cafe, h2}};

    for (size_t k = 0; k < orders.size(); k++) {
        active = h2;
        set_aps(orders[k]);
        r = rows(&conn);
        int hidden = 0, hidden_conn = 0;

        for (const std::string &s : r) {
            if (s.rfind("(hidden)", 0) == 0) {
                hidden++;
                hidden_conn += s == "(hidden) BB:00:00:00:00:02 60 connected";
            }
        }
        check(hidden == 1 && hidden_conn == 1 && r.size() == 3 && conn,
              "the active one %s of the list: its row alone, connected: %s", where[k], join(r).c_str());
    }

    printf("Connected to a named network with two access points, hidden ones around\n");
    active = home2;
    set_aps({h1, home2, h2, home, cafe, h3});
    r = rows(&conn);
    check(r.size() == 2 && r[0] == "home AA:00:00:00:00:01 70 connected" && r[1] == "cafe AA:00:00:00:00:03 50" && conn,
          "one row for it, the strongest, connected; no hidden rows: %s", join(r).c_str());

    printf("The device not activated, an active access point still given\n");
    dev_state = NM_DEVICE_STATE_CONFIG;
    active = h2;
    set_aps({h1, h2, home});
    r = rows(&conn);
    check(r.size() == 1 && r[0] == "home AA:00:00:00:00:01 70" && !conn, "nothing connected, no hidden rows: %s",
          join(r).c_str());

    printf("%d of %d cases ok\n", good, cases);
    return good == cases ? 0 : 1;
}
