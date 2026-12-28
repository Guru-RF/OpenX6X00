/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI
 *
 *  Copyright (c) 2024 Georgy Dyuldin aka R2RFE
 */

#pragma once

#include <NetworkManager.h>
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus

extern "C" {

#endif

typedef enum {
    WIFI_OFF,
    WIFI_STARTING,
    WIFI_DISCONNECTED,
    WIFI_CONNECTING,
    WIFI_CONNECTED,
} wifi_status_t;

typedef gboolean (*password_validator_fn)(const char *);

typedef struct {
    char                  ssid[33];         /* shown (UTF-8) */
    uint8_t               ssid_raw[32];     /* as the network sends it: what a new profile is made with */
    uint8_t               ssid_len;
    char                  bssid[18];
    char                  uuid[40];         /* the saved profile that fits this network, "" for none */
    uint8_t               strength;
    NM80211Mode           mode;
    bool                  is_connected;
    bool                  known;            /* uuid names a saved profile */
    bool                  wpa3_only;        /* SAE only, no WPA2: the chip can't join it */
    const char           *unsupported;      /* WEP, WPA Enterprise, Enhanced Open: what it uses, NULL when it can be joined */
    password_validator_fn password_validator;   /* NULL: an open network */
} wifi_ap_info_t;

typedef struct {
    wifi_ap_info_t *ap_arr;
    uint8_t         count;
    bool            is_connected;
} wifi_ap_arr_t;

void wifi_power_setup();

/**
 * Turn WiFi/BT chip on
 */
void wifi_power_on();

/**
 * Turn WiFi/BT chip off
 */
void wifi_power_off();

wifi_ap_arr_t wifi_get_available_access_points();

void wifi_aps_info_delete(wifi_ap_arr_t aps_info);

wifi_status_t wifi_get_status();

void wifi_start_scan();

bool wifi_scanning();

/* LVGL thread. Credentials belong to this activation only. */
typedef enum { HOTSPOT_OFF, HOTSPOT_STARTING, HOTSPOT_ON, HOTSPOT_STOPPING } hotspot_state_t;
typedef struct {
    hotspot_state_t state;
    char ssid[24];
    char password[13];
} wifi_hotspot_t;

const wifi_hotspot_t *wifi_hotspot(void);
const char *wifi_hotspot_unavailable(void);
const char *wifi_hotspot_set(bool on);

/* NULL, or why the radio cannot join this network: said instead of asking for a password */
const char *wifi_ap_refusal(const wifi_ap_info_t *ap);

/* A new profile for the network, joined on the access point the list showed (NULL password: open) */
void wifi_add_connection(const wifi_ap_info_t *ap, const char *password);

/* The saved profile `uuid` with a new password, joined again */
void wifi_update_connection(const char *uuid, const char *password);

void wifi_delete_connection(const char *uuid);

void wifi_connect(const char *uuid);

void wifi_disconnect();

bool wifi_get_ipaddr(char **ip_addr, char **gateway);

/* IPv4 settings shared by Ethernet and each saved WiFi network */

enum { ETH_IP, ETH_MASK, ETH_GW, ETH_DNS, ETH_FIELDS };

typedef struct {
    bool dhcp;
    char field[ETH_FIELDS][16];     /* dotted quads; gateway and DNS may be empty */
} eth_cfg_t;

/* Ethernet: the first wired adapter NetworkManager sees (a USB one), one saved profile */
typedef struct {
    bool        present;            /* an adapter is plugged in */
    bool        connected;
    const char *state;              /* "connected", "no cable", ... */
    char        iface[16];
    char        addr[20];           /* in use: 192.168.1.20/24 */
    char        gw[16];
    eth_cfg_t   cfg;                /* saved (DHCP when there is no profile) */
} eth_info_t;

/* Any thread: the state as of the last second */
void eth_get_info(eth_info_t *info);

/* True while a wired adapter is connected with a gateway: WiFi's radio is held off for it (the chip
 * stays on for Bluetooth) and wifi_get_status() says WIFI_OFF. Back on when the gateway, the cable or
 * the adapter goes. A cable without a gateway leaves WiFi alone. */
bool wifi_eth_active(void);

/* Any thread: the radio has a network, by WiFi or by a wired adapter (also one without a gateway,
 * to a computer: a cluster node on it is in reach) */
bool net_connected(void);

/* Any thread: NULL or what is wrong. A field alone, or the whole set (netmask normalized to dotted) */
const char *eth_check_field(int field, char *val);
const char *eth_check(eth_cfg_t *cfg);

/* LVGL thread, a checked set: saves the profile and applies it to the adapter */
void eth_apply(const eth_cfg_t *cfg);

#ifdef __cplusplus
}

#include <string>
#include <vector>

/* LVGL thread only. A saved WiFi network need not be in range to set its address. */
struct wifi_profile_t {
    std::string uuid;
    std::string name;
    eth_cfg_t   cfg;
    bool        active;
};

std::vector<wifi_profile_t> wifi_profiles();
/* A checked set, as for eth_apply. NULL if the save started, otherwise the reason. */
const char *wifi_apply_ip(const char *uuid, const eth_cfg_t *cfg);
#endif
