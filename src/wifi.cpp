/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI
 *
 *  Copyright (c) 2024 Georgy Dyuldin aka R2RFE
 */


#include "wifi.h"

extern "C" {

#include "btaudio.h"             /* sh_run: the WiFi log after a failed join */
#include "msg.h"
#include "params/params.h"
#include "pubsub_ids.h"

#include "radio.h"
#include <arpa/inet.h>
#include <glib.h>
#include <stdio.h>
#include <stdlib.h>

}

#include <string>
#include <map>
#include <mutex>
#include <vector>
#include <algorithm>
#include <array>

#include "voice.h"

#define WLAN_IFACE "wlan0"
#define EMPTY_SSID_STR "--"

static GMainLoop *loop;
static NMClient  *client = NULL;
static NMDevice  *device = NULL;

static lv_timer_t *loop_timer;
static lv_timer_t *scan_timer = NULL;
/* The join asked for by hand (a press of Connect): its profile, for the retries and the reason on the screen */
static char        retry_uuid[40];
static char        retry_ssid[33];
static int         retry_n;
static gint64      retry_us;          /* when the last try started */

#define RETRY_TRIES     4
#define RETRY_WINDOW_US (120 * G_USEC_PER_SEC)   /* a failure later than this is not that join's */

/* An SSID for the message box, whose label colours "#rrggbb text#": a '#' in the name hid characters */
static const char *shown(const char *ssid) {
    static char buf[40];
    size_t      i = 0;

    for (; ssid[i] && i + 1 < sizeof(buf); i++) buf[i] = ssid[i] == '#' ? '-' : ssid[i];
    buf[i] = '\0';
    return buf;
}

static void retry_start(const char *uuid, const char *ssid) {
    snprintf(retry_uuid, sizeof(retry_uuid), "%s", uuid);
    snprintf(retry_ssid, sizeof(retry_ssid), "%s", ssid);
    retry_n = 0;
    retry_us = g_get_monotonic_time();
}

static wifi_status_t status = WIFI_OFF;
static bool          scanning = false;
static uint64_t      last_scan;
static bool          eth_holds_wifi;   /* a wired adapter is connected with a gateway: WiFi's radio off for it */
static bool          eth_up;           /* a wired adapter is connected, with or without a gateway */

static void loop_iterations_cb(lv_timer_t *);
static void update_scan_status_cb(lv_timer_t *t);

static void setup_nm_client();
static void setup_wifi_device();
static void fill_access_point_info(NMAccessPoint *active_ap, GBytes *active_ssid, NMAccessPoint *ap,
                                   wifi_ap_info_t *ap_info);

static void set_status(wifi_status_t val);

static void device_added_sig_cb(NMClient *client, GObject *device, gpointer user_data);
static void device_removed_sig_cb(NMClient *client, GObject *device, gpointer user_data);
static void device_state_changed_sig_cb(NMDevice *device, guint new_state, guint old_state, guint reason,
                                        gpointer user_data);
static void active_con_state_changed_sig_cb(NMActiveConnection *active_connection, guint state, guint reason,
                                            gpointer user_data);

static void device_disconnection_cb(GObject *client, GAsyncResult *result, gpointer user_data);
static void scan_request_finishing_cb(GObject *source, GAsyncResult *result, gpointer user_data);
static void connection_adding_cb(GObject *client, GAsyncResult *result, gpointer user_data);
static void connection_adding_and_activating_cb(GObject *client, GAsyncResult *result, gpointer user_data);
static void connection_modify_cb(GObject *connection, GAsyncResult *result, gpointer user_data);
static void connection_delete_cb(GObject *connection, GAsyncResult *result, gpointer user_data);
static void connection_activating_cb(GObject *client, GAsyncResult *result, gpointer user_data);
static void eth_refresh_cb(lv_timer_t *t);
static void wifi_radio_enable(bool on);

static void scan_clear() {
    if (scan_timer) {
        lv_timer_del(scan_timer);
        scan_timer = NULL;
    }
    scanning = false;
}

/* One interface, either a station or an AP. Track the AP by its own activation:
 * switching from a station also takes the device through Disconnected. */
static wifi_hotspot_t hotspot;
static NMActiveConnection *hotspot_ac;
static guint hotspot_generation;

const wifi_hotspot_t *wifi_hotspot(void) {
    return &hotspot;
}

const char *wifi_hotspot_unavailable(void) {
    if (eth_holds_wifi) return "Ethernet in use";
    if (!params.wifi_enabled.x) return "WiFi is off";
    if (!device || status == WIFI_STARTING) return "Starting WiFi";
    if (!(nm_device_wifi_get_capabilities(NM_DEVICE_WIFI(device)) & NM_WIFI_DEVICE_CAP_AP))
        return "AP unsupported";
    return NULL;
}

static void hotspot_state_cb(NMActiveConnection *ac, guint state, guint reason, gpointer data);

static void hotspot_clear() {
    ++hotspot_generation;
    if (hotspot_ac) {
        g_signal_handlers_disconnect_by_func(hotspot_ac, (gpointer)hotspot_state_cb, NULL);
        g_clear_object(&hotspot_ac);
    }
    hotspot = {};
}

static void hotspot_state_cb(NMActiveConnection *ac, guint state, guint reason, gpointer data) {
    if (state == NM_ACTIVE_CONNECTION_STATE_DEACTIVATED) {
        if (hotspot.state != HOTSPOT_STOPPING)
            msg_update_text_fmt("Hotspot %s (reason %u)", hotspot.state == HOTSPOT_ON ? "lost" : "failed", reason);
        hotspot_clear();
    } else if (state == NM_ACTIVE_CONNECTION_STATE_ACTIVATED && hotspot.state == HOTSPOT_STARTING) {
        hotspot.state = HOTSPOT_ON;
    }
    lv_msg_send(MSG_WIFI_STATE_CHANGED, NULL);
}

static void hotspot_stop_cb(GObject *source, GAsyncResult *result, gpointer data) {
    GError *error = NULL;

    if (!nm_client_deactivate_connection_finish(NM_CLIENT(source), result, &error)) {
        if (GPOINTER_TO_UINT(data) == hotspot_generation && hotspot_ac) {
            msg_update_text_fmt("Could not stop hotspot");
            hotspot.state = HOTSPOT_STARTING;
            hotspot_state_cb(hotspot_ac, nm_active_connection_get_state(hotspot_ac), 0, NULL);
        }
        g_error_free(error);
    }
}

static void hotspot_stop() {
    /* Deactivate only our profile. Disconnecting the device would block
     * NetworkManager's normal autoconnect to saved station networks. */
    hotspot.state = HOTSPOT_STOPPING;
    if (hotspot_ac)
        nm_client_deactivate_connection_async(client, hotspot_ac, NULL, hotspot_stop_cb,
                                              GUINT_TO_POINTER(hotspot_generation));
}

static void hotspot_started_cb(GObject *source, GAsyncResult *result, gpointer data) {
    GError *error = NULL;
    NMActiveConnection *ac = nm_client_add_and_activate_connection2_finish(NM_CLIENT(source), result, NULL, &error);

    if (GPOINTER_TO_UINT(data) != hotspot_generation) {
        /* Power off or USB reset before the reply. Never stop a newer connection. */
        if (ac) {
            nm_client_deactivate_connection_async(client, ac, NULL, NULL, NULL);
            g_object_unref(ac);
        }
    } else if (!ac) {
        if (hotspot.state != HOTSPOT_STOPPING) msg_update_text_fmt("Could not start hotspot");
        hotspot_clear();
    } else {
        hotspot_ac = ac;
        g_signal_connect(ac, "state-changed", G_CALLBACK(hotspot_state_cb), NULL);
        hotspot_state_cb(ac, nm_active_connection_get_state(ac), 0, NULL);
        if (hotspot.state == HOTSPOT_STOPPING) hotspot_stop();
    }
    g_clear_error(&error);
}

static NMConnection *hotspot_profile() {
    NMConnection *con = nm_simple_connection_new();
    NMSetting *settings = nm_setting_connection_new();
    char *uuid = nm_utils_uuid_generate();

    g_object_set(settings, NM_SETTING_CONNECTION_ID, hotspot.ssid, NM_SETTING_CONNECTION_UUID, uuid,
                 NM_SETTING_CONNECTION_TYPE, NM_SETTING_WIRELESS_SETTING_NAME,
                 NM_SETTING_CONNECTION_AUTOCONNECT, FALSE, NULL);
    g_free(uuid);
    nm_connection_add_setting(con, settings);

    GBytes *ssid = g_bytes_new(hotspot.ssid, strlen(hotspot.ssid));
    settings = nm_setting_wireless_new();
    g_object_set(settings, NM_SETTING_WIRELESS_SSID, ssid, NM_SETTING_WIRELESS_MODE, NM_SETTING_WIRELESS_MODE_AP,
                 NM_SETTING_WIRELESS_BAND, "bg", NM_SETTING_WIRELESS_CHANNEL, 6u, NULL);
    g_bytes_unref(ssid);
    nm_connection_add_setting(con, settings);

    settings = nm_setting_wireless_security_new();
    g_object_set(settings, NM_SETTING_WIRELESS_SECURITY_KEY_MGMT, "wpa-psk",
                 NM_SETTING_WIRELESS_SECURITY_PSK, hotspot.password, NULL);
    nm_setting_wireless_security_add_proto(NM_SETTING_WIRELESS_SECURITY(settings), "rsn");
    nm_setting_wireless_security_add_pairwise(NM_SETTING_WIRELESS_SECURITY(settings), "ccmp");
    nm_setting_wireless_security_add_group(NM_SETTING_WIRELESS_SECURITY(settings), "ccmp");
    nm_connection_add_setting(con, settings);

    /* NetworkManager owns dnsmasq for the lifetime of the shared address. */
    settings = nm_setting_ip4_config_new();
    g_object_set(settings, NM_SETTING_IP_CONFIG_METHOD, NM_SETTING_IP4_CONFIG_METHOD_SHARED,
                 NM_SETTING_IP_CONFIG_MAY_FAIL, FALSE, NM_SETTING_IP_CONFIG_NEVER_DEFAULT, TRUE, NULL);
    NMIPAddress *addr = nm_ip_address_new(AF_INET, "10.42.0.1", 24, NULL);
    nm_setting_ip_config_add_address(NM_SETTING_IP_CONFIG(settings), addr);
    nm_ip_address_unref(addr);
    nm_connection_add_setting(con, settings);
    settings = nm_setting_ip6_config_new();
    g_object_set(settings, NM_SETTING_IP_CONFIG_METHOD, NM_SETTING_IP6_CONFIG_METHOD_DISABLED, NULL);
    nm_connection_add_setting(con, settings);
    return con;
}

const char *wifi_hotspot_set(bool on) {
    if (!on) {
        if (hotspot.state == HOTSPOT_ON || hotspot.state == HOTSPOT_STARTING) hotspot_stop();
        return NULL;
    }
    if (hotspot.state == HOTSPOT_STOPPING) return "Hotspot is stopping";
    if (hotspot.state != HOTSPOT_OFF) return NULL;
    if (const char *why = wifi_hotspot_unavailable()) return why;

    /* Fresh SSID too, so phones don't try a previous session's password. */
    static const char alphabet[] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
    uint8_t bytes[14];
    FILE *rng = fopen("/dev/urandom", "rb");
    bool ok = rng && fread(bytes, 1, sizeof(bytes), rng) == sizeof(bytes);
    if (rng) fclose(rng);
    if (!ok) return "Could not generate hotspot password";
    snprintf(hotspot.ssid, sizeof(hotspot.ssid), "OpenX6X00-%02X%02X", bytes[0], bytes[1]);
    for (size_t i = 0; i < sizeof(hotspot.password) - 1; ++i)
        hotspot.password[i] = alphabet[bytes[i + 2] & 31];

    retry_uuid[0] = 0;
    scan_clear();
    hotspot.state = HOTSPOT_STARTING;
    NMConnection *con = hotspot_profile();
    GVariantBuilder opts;
    g_variant_builder_init(&opts, G_VARIANT_TYPE_VARDICT);
    g_variant_builder_add(&opts, "{sv}", "persist", g_variant_new_string("volatile"));
    g_variant_builder_add(&opts, "{sv}", "bind-activation", g_variant_new_string("dbus-client"));
    nm_client_add_and_activate_connection2(client, con, device, NULL, g_variant_builder_end(&opts), NULL,
                                           hotspot_started_cb, GUINT_TO_POINTER(hotspot_generation));
    g_object_unref(con);
    return NULL;
}

static void power_on_cb(lv_timer_t *t) {
    wifi_power_on();
}

/* What the driver, NetworkManager and the supplicant said, for a report: /mnt/app_logs/wifi.txt */
static void wifi_log(const char *ssid) {
    FILE *f = fopen("/tmp/x6100-wifilog.ssid", "w");

    if (f) {
        fputs(ssid, f);
        fclose(f);
    }
    sh_run("/usr/sbin/x6100-wifilog", NULL, NULL);
}

/* No network in reach for three minutes, WiFi on and not connected: the chip is powered off
 * and on again, two seconds apart. Now and then it stops seeing any network until it is. Not
 * while a cable is connected: the radio has a network then, and the restart would cut Bluetooth */
static void no_network_cb(lv_timer_t *t) {
    static int empty;

    /* Disconnected, or the device there but not available (Starting with a device: the chip stopped under it):
     * that showed as Disconnected before the device's going states were followed, and was restarted here */
    if ((status != WIFI_DISCONNECTED && status != WIFI_STARTING) || !device || eth_up || hotspot.state != HOTSPOT_OFF) {
        empty = 0;
        return;
    }
    const GPtrArray *aps = nm_device_wifi_get_access_points(NM_DEVICE_WIFI(device));
    if (aps && aps->len > 0) {
        empty = 0;
        return;
    }
    if (++empty < 3) {
        wifi_start_scan();
        return;
    }
    empty = 0;
    LV_LOG_WARN("No WiFi network found for 3 minutes: the chip is restarted");
    wifi_power_off();
    lv_timer_set_repeat_count(lv_timer_create(power_on_cb, 2000, NULL), 1);
}

/* The WiFi device: wlan0, or else the WiFi device NetworkManager has under another name (issue #3: a
 * radio refused every join with "mismatching interface name") */
static NMDevice * find_wifi_device(void) {
    NMDevice *d = nm_client_get_device_by_iface(client, WLAN_IFACE);

    if (d && NM_IS_DEVICE_WIFI(d)) {
        return d;
    }
    const GPtrArray *devs = nm_client_get_devices(client);

    for (guint i = 0; devs && i < devs->len; i++) {
        d = NM_DEVICE(g_ptr_array_index(devs, i));
        if (NM_IS_DEVICE_WIFI(d)) {
            return d;
        }
    }
    return NULL;
}

/* The WiFi device taken, with a reference of our own. It was a pointer borrowed from NetworkManager's client, which
 * drops the device when the interface goes: the chip powered off, or its USB link reset under it. The pointer kept
 * was then to a freed device, read by the scan timer, the "no network" check and the WiFi window */
static void device_take(NMDevice *d) {
    device = NM_DEVICE(g_object_ref(d));
    setup_wifi_device();
}

/* Its handlers off and our reference dropped: what it says while it goes (the chip losing its power) is no longer
 * ours, and the same device taken again gets no second set of handlers */
static void device_drop(void) {
    if (hotspot.state != HOTSPOT_OFF) {
        wifi_hotspot_set(false);
        hotspot_clear();
    }
    NMActiveConnection *active_con = nm_device_get_active_connection(device);

    if (active_con) {
        g_signal_handlers_disconnect_by_func(active_con, (gpointer)active_con_state_changed_sig_cb, NULL);
    }
    g_signal_handlers_disconnect_by_func(device, (gpointer)device_state_changed_sig_cb, NULL);
    g_object_unref(device);
    device = NULL;
}

void wifi_power_setup() {
    set_status(WIFI_DISCONNECTED);
    loop = g_main_loop_new(NULL, FALSE);
    setup_nm_client();
    if (client != NULL) {
        NMDevice *d = find_wifi_device();

        if (d) {
            device_take(d);
        }
    }
    loop_timer = lv_timer_create(loop_iterations_cb, 30, NULL);
    /* NetworkManager keeps its WirelessEnabled across restarts: a radio held off for an
     * adapter that is gone now would stay off. On; eth_refresh_cb holds it again if need be */
    wifi_radio_enable(true);
    lv_timer_create(eth_refresh_cb, 1000, NULL);
    lv_timer_create(no_network_cb, 60000, NULL);

    if (params.wifi_enabled.x)
        wifi_power_on();
    else
        wifi_power_off();
}

void wifi_power_on() {
    LV_LOG_USER("Power on wifi/bt");
    params_bool_set(&params.wifi_enabled, true);
    radio_wifi_power(false);
    /* The device NetworkManager still has, if any: after a quick off and on the chip may never have left the bus, and
     * no device-added comes then (the status stayed Starting). One that is on its way out is dropped when it goes
     * (device_removed_sig_cb()), and the chip's new one taken when it comes */
    if (!device && client) {
        NMDevice *d = find_wifi_device();

        if (d) {
            device_take(d);
        }
    }
    if (!device) {
        set_status(WIFI_STARTING);
    }
    lv_msg_send(MSG_WIFI_STATE_CHANGED, NULL);
}

void wifi_power_off() {
    LV_LOG_USER("Power off wifi/bt");
    set_status(WIFI_OFF);
    if (device) {
        device_drop();
    }
    params_bool_set(&params.wifi_enabled, false);
    radio_wifi_power(true);
    scan_clear();
}

wifi_status_t wifi_get_status() {
    return eth_holds_wifi ? WIFI_OFF : status;
}

bool wifi_eth_active(void) {
    return eth_holds_wifi;
}

bool net_connected(void) {
    return eth_up || status == WIFI_CONNECTED;
}

/* NetworkManager's WirelessEnabled (the rfkill soft switch of wlan0), asynchronously */
static void wifi_radio_enable(bool on) {
    if (!client) {
        return;
    }
    nm_client_dbus_set_property(client, NM_DBUS_PATH, NM_DBUS_INTERFACE, "WirelessEnabled",
                                g_variant_new_boolean(on), -1, NULL, NULL, NULL);
}

void wifi_start_scan() {
    if (device && hotspot.state == HOTSPOT_OFF) {
        last_scan = nm_device_wifi_get_last_scan(NM_DEVICE_WIFI(device));
        nm_device_wifi_request_scan_async(NM_DEVICE_WIFI(device), NULL, scan_request_finishing_cb, loop);
    }
}

bool wifi_scanning() {
    return scanning;
}

wifi_ap_arr_t wifi_get_available_access_points() {
    const GPtrArray *aps;
    NMAccessPoint   *active_ap = NULL;
    GBytes          *active_ssid = NULL;
    uint             i;

    wifi_ap_arr_t aps_info;

    aps_info.count = 0;
    aps_info.ap_arr = NULL;
    aps_info.is_connected = false;

    if (device && hotspot.state == HOTSPOT_OFF) {
        /* Get active AP */
        if (nm_device_get_state(device) == NM_DEVICE_STATE_ACTIVATED) {
            if ((active_ap = nm_device_wifi_get_active_access_point(NM_DEVICE_WIFI(device)))) {
                active_ssid = nm_access_point_get_ssid(active_ap);
            }
        }

        aps = nm_device_wifi_get_access_points(NM_DEVICE_WIFI(device));

        // map ssid -> [strength, ap_vec_id]
        std::map<std::string, std::array<uint, 2>> ssid_strength_map{};
        std::vector<wifi_ap_info_t>                ap_info_vec;

        for (i = 0; aps && i < aps->len; i++) {
            wifi_ap_info_t ap_info = {};
            NMAccessPoint *ap = NM_ACCESS_POINT(g_ptr_array_index(aps, i));
            fill_access_point_info(active_ap, active_ssid, ap, &ap_info);

            /* No row for a hidden network (one that does not send its name), unless it is the one connected (a
             * profile made elsewhere): the window cannot join one. Their rows were all named "--" and sorted
             * before the named networks, and the selection, kept on the chosen network's name at each refresh,
             * went back every second to the first "--" row: with a few hidden networks around, the knob could
             * not get past them to the networks below */
            if (ap_info.ssid_len == 0 && !ap_info.is_connected) {
                continue;
            }

            std::string ssid = ap_info.ssid;

            /* One row per network, the strongest of its access points: [1] is its place in ap_info_vec (it
             * was set to the access point's index in NM's list, which wrote over another network's row or
             * past the end with three or more access points of one network) */
            auto search = ssid_strength_map.find(ssid);
            if ((search != ssid_strength_map.end()) && (ssid.compare(EMPTY_SSID_STR) !=0 )) {
                if (search->second[0] < ap_info.strength) {
                    ap_info_vec[search->second[1]] = ap_info;
                    search->second[0] = ap_info.strength;
                }

            } else {
                ssid_strength_map[ssid] = {
                    {ap_info.strength, (uint)ap_info_vec.size()}
                };
                ap_info_vec.push_back(ap_info);
            }
        }

        aps_info.count = (uint8_t)std::min<size_t>(ap_info_vec.size(), 255);
        aps_info.ap_arr = (wifi_ap_info_t *)malloc(sizeof(wifi_ap_info_t) * std::max<size_t>(aps_info.count, 1));
        for (i = 0; i < aps_info.count; i++) {
            aps_info.ap_arr[i] = ap_info_vec[i];
            aps_info.is_connected |= aps_info.ap_arr[i].is_connected;
        }
    }
    return aps_info;
}

void wifi_aps_info_delete(wifi_ap_arr_t aps_info) {
    if (aps_info.ap_arr != NULL) {
        free(aps_info.ap_arr);
    }
}

/* The strongest access point of the network now, NULL when none is in the list */
static NMAccessPoint *find_ap(const uint8_t *ssid, size_t len) {
    const GPtrArray *aps = device ? nm_device_wifi_get_access_points(NM_DEVICE_WIFI(device)) : NULL;
    NMAccessPoint   *best = NULL;

    for (guint i = 0; aps && i < aps->len; i++) {
        NMAccessPoint *ap = NM_ACCESS_POINT(g_ptr_array_index(aps, i));
        GBytes        *s = nm_access_point_get_ssid(ap);
        gsize          n = 0;
        const void    *d = s ? g_bytes_get_data(s, &n) : NULL;

        if (d && n == len && memcmp(d, ssid, len) == 0
            && (!best || nm_access_point_get_strength(ap) > nm_access_point_get_strength(best))) {
            best = ap;
        }
    }
    return best;
}

const char *wifi_ap_refusal(const wifi_ap_info_t *ap) {
    if (ap->unsupported) {
        static char buf[160];

        snprintf(buf, sizeof(buf), "%s uses %s: the radio joins open and WPA2 networks", shown(ap->ssid), ap->unsupported);
        return buf;
    }
    if (ap->wpa3_only) {
        return "WPA3-only network: set the router to WPA2 or WPA2/WPA3";
    }
    if (ap->ssid_len == 0) {
        return "A hidden network: not supported";
    }
    return NULL;
}

static bool wifi_station(NMConnection *con) {
    NMSettingWireless *sw = nm_connection_get_setting_wireless(con);
    const char        *mode = sw ? nm_setting_wireless_get_mode(sw) : NULL;

    return sw && !g_strcmp0(nm_connection_get_connection_type(con), NM_SETTING_WIRELESS_SETTING_NAME) &&
           (!mode || !strcmp(mode, NM_SETTING_WIRELESS_MODE_INFRA));
}

/* The saved profile of a network, by its SSID's bytes (the latest used of several), NULL when there is none */
static NMRemoteConnection *saved_for_ssid(const uint8_t *ssid, size_t len) {
    const GPtrArray    *cons = nm_client_get_connections(client);
    NMRemoteConnection *best = NULL;
    guint64             latest = 0;

    for (guint i = 0; cons && i < cons->len; i++) {
        NMRemoteConnection *rc = NM_REMOTE_CONNECTION(g_ptr_array_index(cons, i));
        NMConnection       *con = NM_CONNECTION(rc);

        if (!wifi_station(con)) {
            continue;
        }
        GBytes     *s = nm_setting_wireless_get_ssid(nm_connection_get_setting_wireless(con));
        gsize       n = 0;
        const void *d = s ? g_bytes_get_data(s, &n) : NULL;
        guint64     ts = nm_setting_connection_get_timestamp(nm_connection_get_setting_connection(con));

        if (d && n == len && memcmp(d, ssid, len) == 0 && (!best || ts > latest)) {
            best = rc;
            latest = ts;
        }
    }
    return best;
}

/* The network a saved profile is joined on, kept for the commit's callback: the access point is looked up again
 * then, the list may have changed meanwhile */
static uint8_t join_ssid[32];
static size_t  join_ssid_len;

static void saved_join_cb(GObject *connection, GAsyncResult *result, gpointer user_data) {
    NMRemoteConnection *rc = NM_REMOTE_CONNECTION(connection);
    GError             *error = NULL;

    if (!nm_remote_connection_commit_changes_finish(rc, result, &error)) {
        LV_LOG_ERROR("Failed to save connection '%s': %s", nm_connection_get_id(NM_CONNECTION(rc)), error->message);
        msg_update_text_fmt("WiFi: %s", error->message);
        retry_uuid[0] = '\0';
        g_error_free(error);
    } else if (device && hotspot.state == HOTSPOT_OFF) {
        NMAccessPoint *ap = find_ap(join_ssid, join_ssid_len);

        LV_LOG_USER("Connection '%s' (%s) saved again, joining it", nm_connection_get_id(NM_CONNECTION(rc)),
                    nm_connection_get_uuid(NM_CONNECTION(rc)));
        nm_client_activate_connection_async(client, NM_CONNECTION(rc), device,
                                            ap ? nm_object_get_path(NM_OBJECT(ap)) : NULL, NULL,
                                            connection_activating_cb, loop);
    }
    g_main_loop_quit(loop);
}

/* A network joined again that has a saved profile, one that does not fit it now (the router went from open to
 * WPA2, or the profile came from a backup tied to another access point or WiFi adapter): that profile takes the
 * password and the security the network has now, and is joined. A second profile of the same name was added
 * before, and NetworkManager went on trying the old one too. Its name and its address settings stay */
static void join_saved(NMRemoteConnection *rc, NMAccessPoint *ap, const wifi_ap_info_t *ap_info,
                       const char *password) {
    NMConnection      *c = nm_simple_connection_new_clone(NM_CONNECTION(rc));
    NMSettingWireless *sw = nm_connection_get_setting_wireless(c);

    // clang-format off
    g_object_set(nm_connection_get_setting_connection(c),
                 NM_SETTING_CONNECTION_AUTOCONNECT, TRUE,
                 NM_SETTING_CONNECTION_AUTOCONNECT_RETRIES, 0,   // 0 = forever, see fix_wifi_profiles()
                 NM_SETTING_CONNECTION_INTERFACE_NAME, NULL,     // any WiFi device: see fix_wifi_profiles()
                 NULL);
    /* Any access point of the network, on any band and channel, broadcast as it is in the list, on this adapter */
    g_object_set(sw,
                 NM_SETTING_WIRELESS_BSSID, NULL,
                 NM_SETTING_WIRELESS_BAND, NULL,
                 NM_SETTING_WIRELESS_CHANNEL, 0,
                 NM_SETTING_WIRELESS_HIDDEN, FALSE,
                 NM_SETTING_WIRELESS_MAC_ADDRESS, NULL,
                 NULL);
    // clang-format on
    nm_connection_remove_setting(c, NM_TYPE_SETTING_WIRELESS_SECURITY);
    nm_connection_remove_setting(c, NM_TYPE_SETTING_802_1X);
    if (password) {
        NMSettingWirelessSecurity *s_wsec = (NMSettingWirelessSecurity *)nm_setting_wireless_security_new();

        // clang-format off
        g_object_set(s_wsec,
                     NM_SETTING_WIRELESS_SECURITY_AUTH_ALG, "open",
                     NM_SETTING_WIRELESS_SECURITY_KEY_MGMT, "wpa-psk",
                     NM_SETTING_WIRELESS_SECURITY_PSK, password,
                     NULL);
        // clang-format on
        nm_connection_add_setting(c, NM_SETTING(s_wsec));
    }
    memcpy(join_ssid, ap_info->ssid_raw, ap_info->ssid_len);
    join_ssid_len = ap_info->ssid_len;
    retry_start(nm_connection_get_uuid(NM_CONNECTION(rc)), ap_info->ssid);
    LV_LOG_USER("Saving connection %s again (%s)", ap_info->ssid, nm_access_point_get_bssid(ap));
    msg_update_text_fmt("Connecting to %s...", shown(ap_info->ssid));
    nm_connection_replace_settings_from_connection(NM_CONNECTION(rc), c);
    nm_remote_connection_commit_changes_async(rc, TRUE, NULL, saved_join_cb, NULL);
    g_object_unref(c);
}

void wifi_add_connection(const wifi_ap_info_t *ap_info, const char *password) {
    if (hotspot.state != HOTSPOT_OFF) return;
    NMAccessPoint *ap = find_ap(ap_info->ssid_raw, ap_info->ssid_len);

    if (!ap) {
        msg_update_text_fmt("WiFi %s: no longer in range, scan again", shown(ap_info->ssid));
        return;
    }
    NMRemoteConnection *saved = saved_for_ssid(ap_info->ssid_raw, ap_info->ssid_len);

    if (saved) {
        join_saved(saved, ap, ap_info, password);
        return;
    }
    const char *ssid = ap_info->ssid;
    NMConnection              *connection;
    NMSettingConnection       *s_con;
    NMSettingWireless         *s_wireless;
    NMSettingWirelessSecurity *s_wsec;
    NMSettingIP4Config        *s_ip4;
    GBytes                    *g_ssid;
    char                      *uuid;

    /* Create a new connection object */
    connection = nm_simple_connection_new();

    /* Build up the 'connection' Setting */
    s_con = (NMSettingConnection *)nm_setting_connection_new();
    uuid = nm_utils_uuid_generate();
    retry_start(uuid, ssid);
    // clang-format off
    g_object_set(G_OBJECT(s_con),
				 NM_SETTING_CONNECTION_UUID, uuid,
				 NM_SETTING_CONNECTION_ID, ssid,
                 NM_SETTING_CONNECTION_TYPE, NM_SETTING_WIRELESS_SETTING_NAME,
				 NM_SETTING_CONNECTION_AUTOCONNECT, TRUE,
                 NM_SETTING_CONNECTION_AUTOCONNECT_RETRIES, 0,   // 0 = forever, see fix_wifi_profiles()
				 NM_SETTING_CONNECTION_INTERFACE_NAME, NULL,   // any WiFi device: see fix_wifi_profiles()
				 NULL);
    // clang-format on
    g_free(uuid);
    nm_connection_add_setting(connection, NM_SETTING(s_con));

    /* Build up the 'wireless' Setting */
    // nm_utils_ap_mode_security_valid
    g_ssid = g_bytes_new(ap_info->ssid_raw, ap_info->ssid_len);   /* the bytes, not the UTF-8 shown */
    s_wireless = (NMSettingWireless *)nm_setting_wireless_new();
    // clang-format off
    g_object_set(G_OBJECT(s_wireless),
				 NM_SETTING_WIRELESS_SSID, g_ssid,
				 NM_SETTING_WIRELESS_MODE, NM_SETTING_WIRELESS_MODE_INFRA,
				 NULL);
    // clang-format on
    g_bytes_unref(g_ssid);
    nm_connection_add_setting(connection, NM_SETTING(s_wireless));

    /* Wifi security */
    if (password) {
        s_wsec = (NMSettingWirelessSecurity *)nm_setting_wireless_security_new();
        // clang-format off
        g_object_set(G_OBJECT(s_wsec),
                    NM_SETTING_WIRELESS_SECURITY_AUTH_ALG, "open",
                    NM_SETTING_WIRELESS_SECURITY_KEY_MGMT, "wpa-psk",
                    NM_SETTING_WIRELESS_SECURITY_PSK, password,
                    NULL);
        // clang-format on
        nm_connection_add_setting(connection, NM_SETTING(s_wsec));
    }

    /* Build up the 'ipv4' Setting */
    s_ip4 = (NMSettingIP4Config *)nm_setting_ip4_config_new();
    // clang-format off
    g_object_set(G_OBJECT(s_ip4),
			     NM_SETTING_IP_CONFIG_METHOD, NM_SETTING_IP4_CONFIG_METHOD_AUTO,
				 NULL);
    // clang-format on
    nm_connection_add_setting(connection, NM_SETTING(s_ip4));

    /* No IPv6: the kernel has none, and NetworkManager would retry its address every 2 s */
    NMSettingIP6Config *s_ip6 = (NMSettingIP6Config *)nm_setting_ip6_config_new();
    g_object_set(G_OBJECT(s_ip6), NM_SETTING_IP_CONFIG_METHOD, NM_SETTING_IP6_CONFIG_METHOD_DISABLED, NULL);
    nm_connection_add_setting(connection, NM_SETTING(s_ip6));

    /* On the access point the list showed: NetworkManager otherwise looked for one itself, and with none that
     * fits (a security other than the profile's) it saved the profile as a hidden network, "known" from then on */
    LV_LOG_USER("Adding connection to %s (%s)", ssid, nm_access_point_get_bssid(ap));
    msg_update_text_fmt("Connecting to %s...", shown(ssid));
    nm_client_add_and_activate_connection_async(client, connection, device, nm_object_get_path(NM_OBJECT(ap)), NULL,
                                                connection_adding_and_activating_cb, NULL);
    g_object_unref(connection);
}

enum { SAVE_PASSWORD = 1, SAVE_IP };

static bool wifi_active(const char *uuid) {
    NMActiveConnection *ac = device ? nm_device_get_active_connection(device) : NULL;

    return ac && !g_strcmp0(nm_active_connection_get_uuid(ac), uuid);
}

void wifi_update_connection(const char *uuid, const char *password) {
    if (hotspot.state != HOTSPOT_OFF) return;
    NMRemoteConnection        *rem_con = NULL;
    NMConnection              *new_connection;
    NMSettingWirelessSecurity *s_wsec;
    gboolean                   temporary = FALSE;

    rem_con = nm_client_get_connection_by_uuid(client, uuid);
    if (rem_con) {
        new_connection = nm_simple_connection_new_clone(NM_CONNECTION(rem_con));
        nm_connection_remove_setting(new_connection, NM_TYPE_SETTING_WIRELESS_SECURITY);
        /* tied to no interface name, as fix_wifi_profiles() leaves them */
        g_object_set(nm_connection_get_setting_connection(new_connection), NM_SETTING_CONNECTION_INTERFACE_NAME, NULL,
                     NULL);
        if (password) {
            s_wsec = (NMSettingWirelessSecurity *)nm_setting_wireless_security_new();
            // clang-format off
            g_object_set(s_wsec,
                        NM_SETTING_WIRELESS_SECURITY_AUTH_ALG, "open",
                        NM_SETTING_WIRELESS_SECURITY_KEY_MGMT, "wpa-psk",
                        NM_SETTING_WIRELESS_SECURITY_PSK, password,
                        NULL);
            // clang-format on
            nm_connection_add_setting(new_connection, NM_SETTING(s_wsec));
        }
        nm_connection_replace_settings_from_connection(NM_CONNECTION(rem_con), new_connection);
        /* user_data: join it again once saved ("Change password" saved and never reconnected) */
        nm_remote_connection_commit_changes_async(rem_con, !temporary, NULL, connection_modify_cb,
                                                  GINT_TO_POINTER(SAVE_PASSWORD));
        g_object_unref(new_connection);
    } else {
        LV_LOG_ERROR("Connection %s not found", uuid);
    }
}

void wifi_delete_connection(const char *uuid) {
    NMRemoteConnection *rem_con = nm_client_get_connection_by_uuid(client, uuid);

    if (rem_con) {
        nm_remote_connection_delete_async(rem_con, NULL, connection_delete_cb, NULL);
    }
}

void wifi_connect(const char *uuid) {
    if (hotspot.state != HOTSPOT_OFF) return;
    NMRemoteConnection *rem_con;

    if (device != NULL) {
        rem_con = nm_client_get_connection_by_uuid(client, uuid);
        if (rem_con != NULL) {
            retry_start(uuid, nm_connection_get_id(NM_CONNECTION(rem_con)));
            msg_update_text_fmt("Connecting to %s...", shown(retry_ssid));
            nm_client_activate_connection_async(client, NM_CONNECTION(rem_con), device, NULL, NULL,
                                                connection_activating_cb, loop);
        } else {
            LV_LOG_WARN("Connection %s is not found", uuid);
        }
    }
}

void wifi_disconnect() {
    if (hotspot.state != HOTSPOT_OFF) {
        wifi_hotspot_set(false);
        return;
    }
    if (device != NULL) {
        nm_device_disconnect_async(device, NULL, device_disconnection_cb, NULL);
    }
}

bool wifi_get_ipaddr(char **ip_addr, char **gateway) {
    NMIPConfig *ip = device ? nm_device_get_ip4_config(device) : NULL;
    GPtrArray *addresses = ip ? nm_ip_config_get_addresses(ip) : NULL;

    if (!addresses || !addresses->len) {
        return false;
    }
    NMIPAddress *address = (NMIPAddress *)g_ptr_array_index(addresses, 0);
    const char *gw = nm_ip_config_get_gateway(ip);

    strcpy(*ip_addr, nm_ip_address_get_address(address));
    strcpy(*gateway, gw ? gw : "");
    return true;
}

static void loop_iterations_cb(lv_timer_t *t) {
    g_main_context_iteration(g_main_loop_get_context(loop), FALSE);
}

static void update_scan_status_cb(lv_timer_t *t) {
    uint64_t val;

    if (device) {
        val = nm_device_wifi_get_last_scan(NM_DEVICE_WIFI(device));
        if (val != last_scan) {
            LV_LOG_USER("Scan is finished");
            scanning = false;
            last_scan = val;
            lv_timer_del(scan_timer);
            scan_timer = NULL;
            lv_msg_send(MSG_WIFI_STATE_CHANGED, NULL);
        }
    }
}

/*
 * Networks saved by older versions have autoconnect-retries=1: one failed
 * attempt (e.g. while a Bluetooth voice link starves the shared RTL8723BU
 * radio) blocks the network, and NM no longer reconnects even after the
 * chip comes back. Retry forever instead.
 */
/* The saved WiFi networks: autoconnect retried forever (an old profile stopped after one try), and tied to no
 * interface name. A radio hit by issue #3 named its WiFi wlan1 until the update's udev rules took effect at the next
 * start, and a network joined meanwhile was tied to wlan1 and refused ever after on wlan0 */
static void fix_wifi_profiles() {
    const GPtrArray *cons = nm_client_get_connections(client);

    for (guint i = 0; i < cons->len; i++) {
        NMRemoteConnection  *rem_con = (NMRemoteConnection *)g_ptr_array_index(cons, i);
        NMSettingConnection *s_con = nm_connection_get_setting_connection(NM_CONNECTION(rem_con));

        if (!s_con || !wifi_station(NM_CONNECTION(rem_con)))
            continue;
        bool retries = nm_setting_connection_get_autoconnect_retries(s_con) == 1;
        bool iface   = nm_setting_connection_get_interface_name(s_con) != NULL;

        if (!retries && !iface)
            continue;
        if (retries)
            g_object_set(G_OBJECT(s_con), NM_SETTING_CONNECTION_AUTOCONNECT_RETRIES, 0, NULL);
        if (iface)
            g_object_set(G_OBJECT(s_con), NM_SETTING_CONNECTION_INTERFACE_NAME, NULL, NULL);
        nm_remote_connection_commit_changes_async(rem_con, TRUE, NULL, connection_modify_cb, NULL);
    }
}

static void setup_nm_client() {
    GError *error = NULL;

    /* Get NMClient object */
    client = nm_client_new(NULL, &error);
    if (!client) {
        LV_LOG_ERROR("Could not create NMClient: %s.", error->message);
        g_error_free(error);
        return;
    }
    g_signal_connect(client, "device-added", G_CALLBACK(device_added_sig_cb), NULL);
    g_signal_connect(client, "device-removed", G_CALLBACK(device_removed_sig_cb), NULL);
    fix_wifi_profiles();
}

static void setup_wifi_device() {
    NMActiveConnection *active_con;

    LV_LOG_USER("Setup WiFi device %s", nm_device_get_iface(device));
    g_signal_connect(device, "state-changed", G_CALLBACK(device_state_changed_sig_cb), NULL);
    active_con = nm_device_get_active_connection(device);
    if (active_con) {
        g_signal_connect(active_con, "state-changed", G_CALLBACK(active_con_state_changed_sig_cb), NULL);
        set_status(WIFI_CONNECTED);
    } else {
        set_status(WIFI_DISCONNECTED);
    }
}

/* A WiFi device came: the chip powered on, or back after its USB link was reset. Not while WiFi is off: a device
 * that comes after a quick on and off (the chip was already on its way up) showed as Disconnected with the switch
 * off; power on takes it. wlan0 goes over a device of another name (issue #3) */
static void device_added_sig_cb(NMClient *client, GObject *dev, gpointer user_data) {
    NMDevice *nm_dev = NM_DEVICE(dev);

    if (!NM_IS_DEVICE_WIFI(nm_dev) || !params.wifi_enabled.x) {
        return;
    }
    if (device) {
        if (nm_dev == device || strcmp(nm_device_get_iface(nm_dev), WLAN_IFACE) != 0) {
            return;
        }
        device_drop();
    }
    LV_LOG_USER("WiFi device %s came", nm_device_get_iface(nm_dev));
    device_take(nm_dev);
}

/* Ours gone: the chip powered off under us, or its USB link reset by the driver. Until one comes again the status
 * is as before the chip is up (Off when WiFi is off), and a scan in progress has ended */
static void device_removed_sig_cb(NMClient *client, GObject *dev, gpointer user_data) {
    if (!device || (gpointer)dev != (gpointer)device) {
        return;
    }
    LV_LOG_WARN("WiFi device %s gone", nm_device_get_iface(device));
    device_drop();
    scan_clear();
    set_status(params.wifi_enabled.x ? WIFI_STARTING : WIFI_OFF);
    lv_msg_send(MSG_WIFI_STATE_CHANGED, NULL);
}

static void fill_access_point_info(NMAccessPoint *active_ap, GBytes *active_ssid, NMAccessPoint *ap,
                                   wifi_ap_info_t *ap_info) {
    guint32     flags, wpa_flags, rsn_flags;
    GBytes     *ssid;
    const char *hwaddr;
    char       *ssid_str;

    memset(ap_info, 0, sizeof(*ap_info));
    flags = nm_access_point_get_flags(ap);
    wpa_flags = nm_access_point_get_wpa_flags(ap);
    rsn_flags = nm_access_point_get_rsn_flags(ap);
    ssid = nm_access_point_get_ssid(ap);
    hwaddr = nm_access_point_get_bssid(ap);

    gsize       ssid_len = 0;
    const void *ssid_data = ssid ? g_bytes_get_data(ssid, &ssid_len) : NULL;

    if (ssid_data && ssid_len > 0 && ssid_len <= sizeof(ap_info->ssid_raw)) {
        memcpy(ap_info->ssid_raw, ssid_data, ssid_len);
        ap_info->ssid_len = (uint8_t)ssid_len;
        ssid_str = nm_utils_ssid_to_utf8((const guint8 *)ssid_data, ssid_len);
    } else {
        ssid_str = g_strdup(EMPTY_SSID_STR);
    }
    snprintf(ap_info->bssid, sizeof(ap_info->bssid), "%s", hwaddr ? hwaddr : "");
    snprintf(ap_info->ssid, sizeof(ap_info->ssid), "%s", ssid_str);
    ap_info->strength = nm_access_point_get_strength(ap);
    ap_info->mode = nm_access_point_get_mode(ap);
    /* Connected: a named network by its SSID (any of its access points, the row shows the strongest); a hidden one
     * only as the active access point itself. Its SSID is NULL (libnm makes an empty one NULL too), so the SSIDs
     * can't tell it from the other hidden networks; libnm keeps one object per access point, the active one among
     * them */
    if (ap_info->ssid_len > 0) {
        ap_info->is_connected = active_ssid && ssid && (g_bytes_compare(ssid, active_ssid) == 0);
    } else {
        ap_info->is_connected = active_ap && ap == active_ap;
    }
    g_free(ssid_str);

    /* Known: a saved profile NetworkManager would use on this access point (its SSID and a security that fits),
     * the latest used if several; not one merely named after the SSID */
    GPtrArray *fits = nm_access_point_filter_connections(ap, nm_client_get_connections(client));
    guint64    latest = 0;

    for (guint i = 0; fits && i < fits->len; i++) {
        NMConnection        *c = NM_CONNECTION(g_ptr_array_index(fits, i));
        NMSettingConnection *sc = nm_connection_get_setting_connection(c);
        guint64              ts = sc ? nm_setting_connection_get_timestamp(sc) : 0;

        if (!ap_info->known || ts > latest) {
            snprintf(ap_info->uuid, sizeof(ap_info->uuid), "%s", nm_connection_get_uuid(c));
            ap_info->known = true;
            latest = ts;
        }
    }
    if (fits) {
        g_ptr_array_unref(fits);
    }

    /* What it takes. The validator was set only for WPA2-PSK and for flags exactly NONE, and ap_info was the
     * last network's memory: an open network that also says WPS (flags not NONE), or a WPA1 one, kept the
     * previous row's validator, and an open network was joined as WPA-PSK with a password it does not have */
    guint32 akm     = wpa_flags | rsn_flags;
    bool    privacy = flags & NM_802_11_AP_FLAGS_PRIVACY;
    bool    psk     = akm & NM_802_11_AP_SEC_KEY_MGMT_PSK;
    bool    sae     = rsn_flags & NM_802_11_AP_SEC_KEY_MGMT_SAE;
    bool    eap     = akm & NM_802_11_AP_SEC_KEY_MGMT_802_1X;
    bool    owe     = rsn_flags & NM_802_11_AP_SEC_KEY_MGMT_OWE;

    if (psk || sae) {
        ap_info->password_validator = nm_utils_wpa_psk_valid;
        /* WPA3 only (SAE without WPA2-PSK): the window says so instead of asking a password */
        ap_info->wpa3_only = sae && !psk;
    } else if (eap) {
        ap_info->unsupported = "WPA Enterprise (802.1X)";
    } else if (owe) {
        ap_info->unsupported = "Enhanced Open (OWE)";
    } else if (privacy) {
        ap_info->unsupported = "WEP";
    }
    /* else open: no validator */
}

/* Spoken once the network is joined: its address, which a blind operator has no other way to find
 * (the WiFi window shows it). "192 dot 168 dot 50 dot 80": RHVoice reads "192.168" as a number */
void voice_ip_text(char *out, size_t size) {
    char  ip[64] = "", gw[64] = "";
    char *ipp = ip, *gwp = gw;
    size_t n = 0;

    if (!out || !size) return;
    out[0] = 0;
    if (wifi_get_status() != WIFI_CONNECTED || !wifi_get_ipaddr(&ipp, &gwp) || !ip[0]) return;
    for (const char *c = ip; *c && n + 6 < size; c++) {
        if (*c == '.') {
            n += snprintf(out + n, size - n, " dot ");
        } else {
            out[n++] = *c;
            out[n] = 0;
        }
    }
}

static void say_ip_cb(lv_timer_t *t) {
    char spoken[128];

    (void)t;
    voice_ip_text(spoken, sizeof(spoken));
    if (hotspot.state == HOTSPOT_ON) {
        voice_say_text_fmt("WiFi hotspot %s, address %s", hotspot.ssid, spoken);
        return;
    }
    if (!spoken[0]) {
        voice_say_text_fmt("WiFi connected");
        return;
    }
    voice_say_text_fmt("WiFi connected, address %s", spoken);
}

static void set_status(wifi_status_t val) {
    wifi_status_t prev_val = status;
    status = val;
    if (val != prev_val) {
        lv_msg_send(MSG_WIFI_STATE_CHANGED, NULL);
    }
}

static void scan_request_finishing_cb(GObject *source, GAsyncResult *result, gpointer user_data) {
    GError *error = NULL;
    bool    res;

    res = nm_device_wifi_request_scan_finish(NM_DEVICE_WIFI(source), result, &error);

    if (!res) {
        LV_LOG_ERROR("Error during starting scan: %s", error->message);
        g_error_free(error);
    } else if (source == G_OBJECT(device) && hotspot.state == HOTSPOT_OFF && !eth_holds_wifi && !scan_timer) {
        LV_LOG_USER("Scan is started");
        scanning = true;
        scan_timer = lv_timer_create(update_scan_status_cb, 500, NULL);
    }
    lv_msg_send(MSG_WIFI_STATE_CHANGED, NULL);
    g_main_loop_quit(loop);
}

static void connection_adding_cb(GObject *client, GAsyncResult *result, gpointer user_data) {
    NMRemoteConnection *remote;
    GError             *error = NULL;

    /* NM responded to our request; either handle the resulting error or
     * print out the object path of the connection we just added.
     */
    remote = nm_client_add_connection_finish(NM_CLIENT(client), result, &error);

    if (error) {
        LV_LOG_ERROR("Error adding connection: %s (code: %zu, domain: %zu)", error->message, error->code,
                     error->domain);
        // stort password - (code: 7, domain: 53)
        g_error_free(error);
    } else {
        LV_LOG_USER("Added: %s\n", nm_connection_get_path(NM_CONNECTION(remote)));
        g_object_unref(remote);
    }

    /* Tell the mainloop we're done and we can quit now */
    g_main_loop_quit(loop);
}

static void connection_adding_and_activating_cb(GObject *client, GAsyncResult *result, gpointer user_data) {
    NMActiveConnection *active_con;
    GError             *error = NULL;

    active_con = nm_client_add_and_activate_connection_finish(NM_CLIENT(client), result, &error);

    if (error) {
        LV_LOG_ERROR("Error adding and activating connection: %s (code: %d, domain: %u)", error->message, error->code,
                     error->domain);
        msg_update_text_fmt("WiFi: %s", error->message);
        retry_uuid[0] = '\0';
        wifi_log(retry_ssid);   /* refused before the join started: no device state change writes it */
        g_error_free(error);
    } else {
        LV_LOG_USER("Activated: %s\n", nm_active_connection_get_id(active_con));
        set_status(WIFI_CONNECTING);
        g_signal_connect(active_con, "state-changed", G_CALLBACK(active_con_state_changed_sig_cb), NULL);
        g_object_unref(active_con);
    }

    /* Tell the mainloop we're done and we can quit now */
    g_main_loop_quit(loop);
}

static void connection_modify_cb(GObject *connection, GAsyncResult *result, gpointer user_data) {
    GError *error = NULL;

    if (!nm_remote_connection_commit_changes_finish(NM_REMOTE_CONNECTION(connection), result, &error)) {
        LV_LOG_ERROR(("Error: Failed to modify connection '%s': %s"), nm_connection_get_id(NM_CONNECTION(connection)),
                     error->message);
        msg_update_text_fmt("WiFi: %s", error->message);
        g_error_free(error);
    } else {
        LV_LOG_USER(("Connection '%s' (%s) successfully modified.\n"), nm_connection_get_id(NM_CONNECTION(connection)),
                    nm_connection_get_uuid(NM_CONNECTION(connection)));
        const char *uuid = nm_connection_get_uuid(NM_CONNECTION(connection));
        int action = GPOINTER_TO_INT(user_data);

        if (action == SAVE_IP) msg_update_text_fmt("WiFi settings saved");
        /* Try a new password at once. An address change must never switch networks. */
        if (action == SAVE_PASSWORD || (action == SAVE_IP && wifi_active(uuid))) {
            wifi_connect(uuid);
        }
    }
    g_main_loop_quit(loop);
}

static void connection_delete_cb(GObject *connection, GAsyncResult *result, gpointer user_data) {
    GError *error = NULL;

    if (!nm_remote_connection_delete_finish(NM_REMOTE_CONNECTION(connection), result, &error)) {
        LV_LOG_ERROR(("Error: Failed to delete connection '%s': %s"), nm_connection_get_id(NM_CONNECTION(connection)),
                     error->message);
    } else {
        LV_LOG_USER(("Connection '%s' (%s) successfully deleted.\n"), nm_connection_get_id(NM_CONNECTION(connection)),
                    nm_connection_get_uuid(NM_CONNECTION(connection)));
    }
    g_main_loop_quit(loop);
}

/* Why a join failed, in words. On a secured network NetworkManager ends any join that takes too long as "no
 * secrets" (it has no agent to ask for a password again), so that reason covers a weak signal and a WPA3 or
 * PMF mismatch as well as a wrong password */
static const char *fail_text(guint reason) {
    switch (reason) {
        case NM_DEVICE_STATE_REASON_NO_SECRETS:            return "handshake failed: password, signal or router security";
        case NM_DEVICE_STATE_REASON_SUPPLICANT_TIMEOUT:    return "no answer: signal, channel or router security";
        case NM_DEVICE_STATE_REASON_SUPPLICANT_DISCONNECT: return "dropped while joining: signal or router security";
        case NM_DEVICE_STATE_REASON_SUPPLICANT_FAILED:
        case NM_DEVICE_STATE_REASON_SUPPLICANT_CONFIG_FAILED: return "the WiFi service refused the profile";
        case NM_DEVICE_STATE_REASON_SSID_NOT_FOUND:        return "not in range";
        case NM_DEVICE_STATE_REASON_IP_CONFIG_UNAVAILABLE:
        case NM_DEVICE_STATE_REASON_IP_CONFIG_EXPIRED:
        case NM_DEVICE_STATE_REASON_DHCP_START_FAILED:
        case NM_DEVICE_STATE_REASON_DHCP_ERROR:
        case NM_DEVICE_STATE_REASON_DHCP_FAILED:           return "joined, but no address from DHCP";
        default:                                           return NULL;
    }
}

/* Worth another try: the join itself did not complete (the chip shares its antenna with Bluetooth, the
 * signal is weak) */
static bool fail_retry(guint reason) {
    return reason == NM_DEVICE_STATE_REASON_NO_SECRETS || reason == NM_DEVICE_STATE_REASON_SUPPLICANT_TIMEOUT
        || reason == NM_DEVICE_STATE_REASON_SUPPLICANT_DISCONNECT || reason == NM_DEVICE_STATE_REASON_SSID_NOT_FOUND;
}

static void device_state_changed_sig_cb(NMDevice *device, guint new_state, guint old_state, guint reason,
                                        gpointer user_data) {
    LV_LOG_USER("WiFi state %u -> %u, reason %u", old_state, new_state, reason);
    switch (new_state) {
    case NM_DEVICE_STATE_FAILED: {
        /* The join asked for by hand, if this is its failure (the active connection's profile, or within its
         * time when NetworkManager no longer says) */
        NMActiveConnection *ac = nm_device_get_active_connection(device);
        const char         *failed = ac ? nm_active_connection_get_uuid(ac) : NULL;
        bool                ours = retry_uuid[0]
            && (failed ? strcmp(failed, retry_uuid) == 0 : g_get_monotonic_time() - retry_us < RETRY_WINDOW_US);
        const char         *why = fail_text(reason);

        if (!ours) {
            LV_LOG_WARN("WiFi join failed (reason %u%s%s)", reason, why ? ": " : "", why ? why : "");
            break;
        }
        NMRemoteConnection *rc = nm_client_get_connection_by_uuid(client, retry_uuid);

        if (rc && fail_retry(reason) && retry_n < RETRY_TRIES - 1) {
            retry_n++;
            retry_us = g_get_monotonic_time();
            LV_LOG_WARN("WiFi %s: %s (reason %u), try %d/%d", retry_ssid, why ? why : "failed", reason, retry_n + 1,
                        RETRY_TRIES);
            msg_update_text_fmt("Connecting to %s... (try %d/%d)", shown(retry_ssid), retry_n + 1, RETRY_TRIES);
            nm_client_activate_connection_async(client, NM_CONNECTION(rc), device, NULL, NULL,
                                                connection_activating_cb, loop);
        } else {
            LV_LOG_WARN("WiFi %s: %s (reason %u)", retry_ssid, why ? why : "failed", reason);
            if (why) {
                msg_update_text_fmt("WiFi %s: %s", shown(retry_ssid), why);
            } else {
                msg_update_text_fmt("WiFi %s: join failed (reason %u)", shown(retry_ssid), reason);
            }
            retry_uuid[0] = '\0';
            retry_n = 0;
            wifi_log(retry_ssid);
        }
        break;
    }
    case NM_DEVICE_STATE_ACTIVATED:
        retry_uuid[0] = '\0';
        retry_n = 0;
        set_status(WIFI_CONNECTED);
        lv_timer_set_repeat_count(lv_timer_create(say_ip_cb, 1500, NULL), 1);   /* after "ready", the address */
        break;
    case NM_DEVICE_STATE_DISCONNECTED:
        set_status(WIFI_DISCONNECTED);
        break;
    case NM_DEVICE_STATE_UNMANAGED:     /* the interface going, before device-removed: not Connected meanwhile */
    case NM_DEVICE_STATE_UNAVAILABLE:
        set_status(WIFI_STARTING);
        break;
    }
}

static void active_con_state_changed_sig_cb(NMActiveConnection *active_connection, guint state, guint reason,
                                            gpointer user_data) {
    LV_LOG_USER("WiFi connection state %u, reason %u", state, reason);
    lv_msg_send(MSG_WIFI_STATE_CHANGED, NULL);
}

static void connection_activating_cb(GObject *client, GAsyncResult *result, gpointer user_data) {
    NMActiveConnection *active_con;
    GError             *error = NULL;

    active_con = nm_client_activate_connection_finish(NM_CLIENT(client), result, &error);

    if (error) {
        LV_LOG_ERROR("Error activating connection: %s (code: %d, domain: %u)", error->message, error->code,
                     error->domain);
        msg_update_text_fmt("WiFi: %s", error->message);
        retry_uuid[0] = '\0';
        wifi_log(retry_ssid);
        g_error_free(error);
    } else {
        LV_LOG_USER("Activated: %s\n", nm_active_connection_get_id(active_con));
        set_status(WIFI_CONNECTING);
        g_signal_connect(active_con, "state-changed", G_CALLBACK(active_con_state_changed_sig_cb), NULL);
        g_object_unref(active_con);
    }

    g_main_loop_quit(loop);
}

static void device_disconnection_cb(GObject *device, GAsyncResult *result, gpointer user_data) {
    GError *error = NULL;
    bool    res;

    res = nm_device_disconnect_finish(NM_DEVICE(device), result, &error);

    if (!res) {
        LV_LOG_ERROR("Error disconnecting: %s", error->message);
        g_error_free(error);
    } else {
        LV_LOG_USER("%s disconnected", nm_device_get_iface(NM_DEVICE(device)));
        set_status(WIFI_DISCONNECTED);
    }
    g_main_loop_quit(loop);
}

/*
 * Ethernet. One saved profile, "Ethernet", for any wired adapter (no interface name or MAC in it:
 * a USB adapter can be swapped). Routes keep the NetworkManager metrics: wired 100, WiFi 600.
 * A cable with a gateway (a router's DHCP, or one typed in) is the way out: WiFi's radio is held
 * off for it, see eth_refresh_cb. Without a gateway NetworkManager gives the cable no default
 * route: it reaches its own subnet only (a computer on the other end), WiFi stays on with the
 * default route, and NetworkManager writes the DNS of the device with the default route first.
 */

#define ETH_CON_ID "Ethernet"

static std::mutex eth_mutex;
static eth_info_t eth_info = {false, false, "no adapter"};

static NMDevice *eth_device() {
    if (!client) {
        return NULL;
    }
    const GPtrArray *devs = nm_client_get_devices(client);

    for (guint i = 0; i < devs->len; i++) {
        NMDevice *d = NM_DEVICE(g_ptr_array_index(devs, i));

        /* a phone's USB tethering is not the adapter: it has its own profile (usb-tether). Nor SmartCW's USB
         * network: its driver is the one of many USB Ethernet adapters (cdc_ncm), so udev names it smartcw<n> by its
         * USB IDs (72-smartcw.rules) and it has a profile of its own too (smartcw.nmconnection) */
        if (NM_IS_DEVICE_ETHERNET(d) && g_strcmp0(nm_device_get_driver(d), "rndis_host") != 0 &&
            !g_str_has_prefix(nm_device_get_iface(d), "smartcw")) {
            return d;
        }
    }
    return NULL;
}

static void mask_from_prefix(guint prefix, char *out) {
    struct in_addr a;

    a.s_addr = htonl(prefix ? 0xffffffffu << (32 - prefix) : 0);
    inet_ntop(AF_INET, &a, out, 16);
}

static eth_cfg_t read_ipv4(NMConnection *con) {
    eth_cfg_t          cfg = {};
    NMSettingIPConfig *s = con ? nm_connection_get_setting_ip4_config(con) : NULL;

    cfg.dhcp = !s || g_strcmp0(nm_setting_ip_config_get_method(s), NM_SETTING_IP4_CONFIG_METHOD_MANUAL);
    if (!cfg.dhcp) {
        if (nm_setting_ip_config_get_num_addresses(s)) {
            NMIPAddress *a = nm_setting_ip_config_get_address(s, 0);

            snprintf(cfg.field[ETH_IP], 16, "%s", nm_ip_address_get_address(a));
            mask_from_prefix(nm_ip_address_get_prefix(a), cfg.field[ETH_MASK]);
        }
        if (nm_setting_ip_config_get_gateway(s)) {
            snprintf(cfg.field[ETH_GW], 16, "%s", nm_setting_ip_config_get_gateway(s));
        }
        if (nm_setting_ip_config_get_num_dns(s)) {
            snprintf(cfg.field[ETH_DNS], 16, "%s", nm_setting_ip_config_get_dns(s, 0));
        }
    }
    return cfg;
}

static void eth_refresh_cb(lv_timer_t *t) {
    eth_info_t in = {};
    NMDevice  *d = eth_device();

    in.state = "no adapter";
    if (d) {
        NMDeviceState st = nm_device_get_state(d);

        in.present = true;
        in.connected = st == NM_DEVICE_STATE_ACTIVATED;
        snprintf(in.iface, sizeof(in.iface), "%s", nm_device_get_iface(d));
        if (in.connected) {
            in.state = "connected";
        } else if (!nm_device_ethernet_get_carrier(NM_DEVICE_ETHERNET(d))) {
            in.state = "no cable";
        } else if (st > NM_DEVICE_STATE_DISCONNECTED && st < NM_DEVICE_STATE_ACTIVATED) {
            in.state = "connecting";
        } else {
            in.state = "not connected";
        }
        NMIPConfig *ip = in.connected ? nm_device_get_ip4_config(d) : NULL;

        if (ip) {
            GPtrArray  *addrs = nm_ip_config_get_addresses(ip);
            const char *gw = nm_ip_config_get_gateway(ip);

            if (addrs->len) {
                NMIPAddress *a = (NMIPAddress *)g_ptr_array_index(addrs, 0);

                snprintf(in.addr, sizeof(in.addr), "%s/%u", nm_ip_address_get_address(a), nm_ip_address_get_prefix(a));
            }
            snprintf(in.gw, sizeof(in.gw), "%s", gw ? gw : "");
        }
    }

    NMRemoteConnection *rc = client ? nm_client_get_connection_by_id(client, ETH_CON_ID) : NULL;
    in.cfg = read_ipv4(rc ? NM_CONNECTION(rc) : NULL);

    /* A wired connection with a gateway takes over: WiFi's radio is held off while it lasts (a
     * radio the Bluetooth chip shares, and two routes to the same LAN confuse the TCI clients);
     * the chip stays powered for Bluetooth. One without a gateway, to a computer, has no way out
     * (#169: every lookup failed while it held WiFi off): WiFi stays and keeps the internet. The
     * gateway, the cable or the adapter gone: the radio comes back */
    bool hold = in.connected && in.gw[0];
    bool changed;
    {
        std::lock_guard<std::mutex> lock(eth_mutex);
        changed  = in.present != eth_info.present || in.connected != eth_info.connected || hold != eth_holds_wifi;
        eth_info = in;
    }
    /* Logged at each change of the cable's state. Apply in the settings activates the profile
     * again, so a gateway emptied there can pass through "not connected" first */
    if (hold != eth_holds_wifi || in.connected != eth_up) {
        LV_LOG_USER("Ethernet %s: WiFi radio %s",
                    hold           ? "connected with a gateway"
                    : in.connected ? "connected without a gateway"
                    : in.present   ? "not connected"
                                   : "gone",
                    hold != eth_holds_wifi ? (hold ? "off" : "on") : "stays on");
    }
    eth_up = in.connected;
    if (hold != eth_holds_wifi) {
        eth_holds_wifi = hold;
        if (hold) {
            wifi_hotspot_set(false);
            scan_clear();
        }
        wifi_radio_enable(!hold);
    }
    if (changed) {
        lv_msg_send(MSG_WIFI_STATE_CHANGED, NULL);   /* the info bar's symbol */
    }
}

void eth_get_info(eth_info_t *info) {
    std::lock_guard<std::mutex> lock(eth_mutex);
    *info = eth_info;
}

static int mask_prefix(const char *mask) {
    struct in_addr a;

    inet_pton(AF_INET, mask, &a);
    return __builtin_popcount(a.s_addr);
}

const char *eth_check_field(int field, char *val) {
    static const char *bad[ETH_FIELDS] = {"IP address is not valid", "Netmask is not valid (255.255.255.0 or /24)",
                                          "Gateway is not valid", "DNS is not valid"};
    struct in_addr     a;
    char              *p = val;

    while (*p == ' ') p++;
    memmove(val, p, strlen(p) + 1);
    for (p = val + strlen(val); p > val && p[-1] == ' '; p--) p[-1] = 0;
    if (!*val) {
        return NULL;    /* eth_check() says which ones are needed */
    }
    if (field == ETH_MASK) {
        const char *digits = val[0] == '/' ? val + 1 : val;

        if (*digits && strlen(digits) <= 2 && strspn(digits, "0123456789") == strlen(digits)) {
            int prefix = atoi(digits);

            if (prefix < 1 || prefix > 32) {
                return bad[field];
            }
            mask_from_prefix(prefix, val);
            return NULL;
        }
        if (inet_pton(AF_INET, val, &a) != 1) {
            return bad[field];
        }
        uint32_t inv = ~ntohl(a.s_addr);

        return a.s_addr && !(inv & (inv + 1)) ? NULL : bad[field];     /* ones, then zeros */
    }
    if (inet_pton(AF_INET, val, &a) != 1) {
        return bad[field];
    }
    uint8_t first = ntohl(a.s_addr) >> 24;

    if (first == 0 || first == 127 || first >= 224) {
        return bad[field];
    }
    inet_ntop(AF_INET, &a, val, 16);
    return NULL;
}

const char *eth_check(eth_cfg_t *cfg) {
    if (cfg->dhcp) {
        return NULL;
    }
    for (int i = 0; i < ETH_FIELDS; i++) {
        const char *err = eth_check_field(i, cfg->field[i]);

        if (err) {
            return err;
        }
    }
    if (!cfg->field[ETH_IP][0] || !cfg->field[ETH_MASK][0]) {
        return "Static needs an IP address and a netmask";
    }
    struct in_addr ip, mask, gw;

    inet_pton(AF_INET, cfg->field[ETH_IP], &ip);
    inet_pton(AF_INET, cfg->field[ETH_MASK], &mask);
    if (mask_prefix(cfg->field[ETH_MASK]) <= 30) {
        uint32_t host = ip.s_addr & ~mask.s_addr;

        if (host == 0 || host == ~mask.s_addr) {
            return "The IP address is the network or broadcast address of its subnet";
        }
    }
    if (cfg->field[ETH_GW][0]) {
        inet_pton(AF_INET, cfg->field[ETH_GW], &gw);
        if ((gw.s_addr & mask.s_addr) != (ip.s_addr & mask.s_addr) || gw.s_addr == ip.s_addr) {
            return "The gateway is not in the subnet of the IP address";
        }
    }
    return NULL;
}

/* Replace just IPv4. A switch back to DHCP drops the static address, gateway and DNS. */
static void set_ipv4(NMConnection *con, const eth_cfg_t *cfg) {
    NMSettingIPConfig *s_ip4 = (NMSettingIPConfig *)nm_setting_ip4_config_new();

    if (cfg->dhcp) {
        g_object_set(G_OBJECT(s_ip4), NM_SETTING_IP_CONFIG_METHOD, NM_SETTING_IP4_CONFIG_METHOD_AUTO, NULL);
    } else {
        NMIPAddress *a = nm_ip_address_new(AF_INET, cfg->field[ETH_IP], mask_prefix(cfg->field[ETH_MASK]), NULL);

        g_object_set(G_OBJECT(s_ip4), NM_SETTING_IP_CONFIG_METHOD, NM_SETTING_IP4_CONFIG_METHOD_MANUAL, NULL);
        nm_setting_ip_config_add_address(s_ip4, a);
        nm_ip_address_unref(a);
        if (cfg->field[ETH_GW][0]) {
            g_object_set(G_OBJECT(s_ip4), NM_SETTING_IP_CONFIG_GATEWAY, cfg->field[ETH_GW], NULL);
        }
        if (cfg->field[ETH_DNS][0]) {
            nm_setting_ip_config_add_dns(s_ip4, cfg->field[ETH_DNS]);
        }
    }
    nm_connection_add_setting(con, NM_SETTING(s_ip4));
}

std::vector<wifi_profile_t> wifi_profiles() {
    std::vector<wifi_profile_t> profiles;
    const GPtrArray *cons = client ? nm_client_get_connections(client) : NULL;

    for (guint i = 0; cons && i < cons->len; i++) {
        NMConnection *con = NM_CONNECTION(g_ptr_array_index(cons, i));

        if (wifi_station(con)) {
            const char *uuid = nm_connection_get_uuid(con);

            profiles.push_back({uuid, nm_connection_get_id(con), read_ipv4(con), wifi_active(uuid)});
        }
    }
    return profiles;
}

const char *wifi_apply_ip(const char *uuid, const eth_cfg_t *cfg) {
    NMRemoteConnection *rc = client ? nm_client_get_connection_by_uuid(client, uuid) : NULL;

    if (!rc || !wifi_station(NM_CONNECTION(rc))) {
        return "WiFi network no longer saved";
    }
    set_ipv4(NM_CONNECTION(rc), cfg);
    nm_remote_connection_commit_changes_async(rc, TRUE, NULL, connection_modify_cb, GINT_TO_POINTER(SAVE_IP));
    return NULL;
}

static NMConnection *eth_connection_new(const eth_cfg_t *cfg, const char *uuid) {
    NMConnection        *con = nm_simple_connection_new();
    NMSettingConnection *s_con = (NMSettingConnection *)nm_setting_connection_new();
    NMSettingIPConfig   *s_ip6 = (NMSettingIPConfig *)nm_setting_ip6_config_new();

    g_object_set(G_OBJECT(s_con), NM_SETTING_CONNECTION_UUID, uuid, NM_SETTING_CONNECTION_ID, ETH_CON_ID,
                 NM_SETTING_CONNECTION_TYPE, NM_SETTING_WIRED_SETTING_NAME, NM_SETTING_CONNECTION_AUTOCONNECT, TRUE, NULL);
    nm_connection_add_setting(con, NM_SETTING(s_con));
    nm_connection_add_setting(con, nm_setting_wired_new());

    set_ipv4(con, cfg);

    /* No IPv6, as WiFi */
    g_object_set(G_OBJECT(s_ip6), NM_SETTING_IP_CONFIG_METHOD, NM_SETTING_IP6_CONFIG_METHOD_DISABLED, NULL);
    nm_connection_add_setting(con, NM_SETTING(s_ip6));
    return con;
}

static void eth_error(const char *what, GError *error) {
    LV_LOG_ERROR("Ethernet %s: %s", what, error->message);
    msg_update_text_fmt("Ethernet: %s", error->message);
    g_error_free(error);
}

static void eth_activated_cb(GObject *obj, GAsyncResult *result, gpointer user_data) {
    GError             *error = NULL;
    NMActiveConnection *ac = nm_client_activate_connection_finish(NM_CLIENT(obj), result, &error);

    if (ac) {
        g_object_unref(ac);
    } else {
        eth_error("activation", error);
    }
}

/* Saved: on the adapter now, if there is one. Not add-and-activate: it would tie the profile to this adapter's name */
static void eth_activate(NMRemoteConnection *rc) {
    NMDevice *d = eth_device();

    if (d) {
        nm_client_activate_connection_async(client, NM_CONNECTION(rc), d, NULL, NULL, eth_activated_cb, NULL);
    }
}

static void eth_added_cb(GObject *obj, GAsyncResult *result, gpointer user_data) {
    GError             *error = NULL;
    NMRemoteConnection *rc = nm_client_add_connection_finish(NM_CLIENT(obj), result, &error);

    if (rc) {
        eth_activate(rc);
        g_object_unref(rc);
    } else {
        eth_error("save", error);
    }
}

static void eth_saved_cb(GObject *obj, GAsyncResult *result, gpointer user_data) {
    GError *error = NULL;

    if (nm_remote_connection_commit_changes_finish(NM_REMOTE_CONNECTION(obj), result, &error)) {
        eth_activate(NM_REMOTE_CONNECTION(obj));
    } else {
        eth_error("save", error);
    }
}

void eth_apply(const eth_cfg_t *cfg) {
    if (!client) {
        msg_update_text_fmt("NetworkManager is not running");
        return;
    }
    NMRemoteConnection *rc = nm_client_get_connection_by_id(client, ETH_CON_ID);

    if (rc) {
        NMConnection *con = eth_connection_new(cfg, nm_connection_get_uuid(NM_CONNECTION(rc)));

        nm_connection_replace_settings_from_connection(NM_CONNECTION(rc), con);
        g_object_unref(con);
        nm_remote_connection_commit_changes_async(rc, TRUE, NULL, eth_saved_cb, NULL);
        return;
    }
    char         *uuid = nm_utils_uuid_generate();
    NMConnection *con = eth_connection_new(cfg, uuid);

    g_free(uuid);
    nm_client_add_connection_async(client, con, TRUE, NULL, eth_added_cb, NULL);
    g_object_unref(con);
}
