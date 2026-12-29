/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Bluetooth devices straight to BlueZ over D-Bus, instead of driving
 *  bluetoothctl through a pipe:
 *
 *    list     ObjectManager.GetManagedObjects, Device1 properties
 *    scan     Adapter1.StartDiscovery / StopDiscovery, LE and classic in turns
 *    pair     Device1.Pair, then Trusted = true, then Device1.Connect
 *    connect  Device1.Connect           disconnect  Device1.Disconnect
 *    forget   Adapter1.RemoveDevice
 *
 *  Each step gets BlueZ's own reply or error name, not text guessed from a
 *  terminal. Ported from openx6100's bt_dev.c: D-Bus backend and agent by
 *  SP2KMO, alternating scan, keyboards found again at a new address and
 *  recovery after WiFi off/on by randal007.
 *
 *  Differences from upstream: "one device at a time" only for headphones
 *  (connecting a pair disconnects the others; a CAT phone and a keyboard stay,
 *  and nothing is Blocked, so the startup list still works); the pairing
 *  window is btcat-ctl's (/tmp/btcat-pairing, the Pairing switch in
 *  Settings > Bluetooth), and the log is /tmp/bt_pair.log.
 *  From upstream's bt-security work (3b8fd331): the window enforced on every
 *  refresh, the phone tag, the adapter state for the status row.
 *
 *  Our agent, on its own thread and D-Bus connection, is the only one and
 *  the default one. It answers pairing questions only while the window is
 *  open:
 *    RequestPinCode       "0000" (older headsets), a random code to type
 *                         for a keyboard
 *    DisplayPasskey/PinCode  shown in bt_dev_activity(): type it on the keyboard
 *    RequestPasskey       0 (nothing to type it on)
 *    RequestConfirmation, RequestAuthorization  accepted (no keypad)
 *  AuthorizeService is accepted for a paired device at any time. It
 *  registers again whenever bluetoothd (re)appears on the bus, and asks to
 *  be the default agent every 30 s.
 *
 *  The worker's D-Bus calls are synchronous on its own connection; the GUI
 *  only reads the cached list.
 *
 *  TCI over Bluetooth: the agent's thread also offers the service
 *  "OpenX6X00 TCI" (ProfileManager1.RegisterProfile, TCI_BT_UUID in
 *  tci_server.h) on RFCOMM channel TCI_BT_CHANNEL. BlueZ makes its SDP
 *  record, listens, asks for an encrypted link (a paired device) and asks
 *  the agent's AuthorizeService for a device it does not trust; each
 *  connection comes to Profile1.NewConnection as a socket, handed to the
 *  TCI server. Registered again whenever bluetoothd (re)appears.
 *
 *  The headset's buttons, kept for the GUI, which keys the headset's mic
 *  with them (bt_dev_keys_take, bt_button.h). They come three ways, all to
 *  the agent's thread:
 *    play/pause   AVRCP PLAY or PAUSE: a Play or Pause call from BlueZ to
 *                 the media player offered to it (Media1.RegisterPlayer on
 *                 the adapter in use, an org.mpris.MediaPlayer2.Player
 *                 object). Registered again when bluetoothd (re)appears or
 *                 the adapter in use changes (a dongle plugged or pulled)
 *    call button  a signal from PulseAudio, which has the hands-free link
 *                 (buildroot/pulseaudio, patch 0101)
 *    fast forward and rewind
 *                 a speaker-microphone's PTT button, rewind pressed going
 *                 down and let go coming up (avkey_ready), or any other
 *                 headset's two keys with Settings' switch: AVRCP
 *                 keys BlueZ passes to nobody, read from the kernel's monitor
 *                 while a dongle is in use (bt_avkey.h). They come only
 *                 while the music link is up, which such a microphone closes
 *                 when it likes: that one is opened again (never played to),
 *                 headset_tick
 *  The headset whose mic is on the air: the agent's thread also follows
 *  BlueZ's news of its link (no longer connected, forgotten, bluetoothd
 *  gone) for the GUI, which lets go of the TX then (bt_dev_link_watch,
 *  bt_dev_link_lost).
 *  The adapter: hci0, or with Settings > Bluetooth > USB dongle on a USB
 *  dongle when one is plugged in (bt_pick.h, bt_adapter_sys), whatever
 *  number the kernel gave it; /usr/sbin/bt-dongle lets the radio's own go
 *  meanwhile. From OlivLoze's fork (F4OLI, 07a4140f, 3497515f).
 */

#include "bt_dev.h"
#include "bt_avkey.h"
#include "bt_pick.h"
#include "board.h"
#include "btaudio.h"
#include "tci_server.h"

#include <gio/gio.h>
#include <gio/gunixfdlist.h>
#include <glib-unix.h>

#include <dirent.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define SCAN_LE_S       3       /* Scan: LE turn ...                       */
#define SCAN_BREDR_S    5       /* ... then classic ...                    */
#define SCAN_ROUNDS     2       /* ... twice: 16 s, see do_scan()          */
#define PAIR_FIND_S     30      /* wait this long for a new device to show up */
#define PAIR_TIMEOUT_MS 60000
#define CONN_TIMEOUT_MS 30000
#define CALL_TIMEOUT_MS 10000
#define AGENT_TICK_S    30

#define BLUEZ           "org.bluez"
#define AGENT_PATH      "/org/x6100/bt_agent"
#define AGENT_CAP       "NoInputNoOutput"
#define AGENT_CAP_KBD   "KeyboardDisplay"   /* only while pairing a keyboard */
#define AGENT_PIN       "0000"
#define TCI_PROFILE_PATH "/org/x6100/bt_tci"
#define PLAYER_PATH     "/org/x6100/bt_button"
#define HEADSET_IFACE   "org.openx6x00.Headset1"    /* PulseAudio's signal of the call button, member Button */
#define HEADSET_TICK_S  5
#define UUID_A2DP_SINK  "0000110b-0000-1000-8000-00805f9b34fb"
#define UUID_AVRCP      "0000110e-0000-1000-8000-00805f9b34fb"

#define BTCAT_CTL       "/usr/sbin/btcat-ctl"
#define BTAUDIO_CTL     "/usr/sbin/btaudio-ctl"
#define PAIR_WIN        "/tmp/btcat-pairing"    /* btcat-ctl: window end, s of uptime */
#define PAIR_LOG        "/tmp/bt_pair.log"
#define PAIR_LOG_MAX    65536
#define BTCAT_CONF      BOARD_DATA "/btcat.conf"    /* btcat-ctl's: BTCAT_DONGLE, Settings' USB dongle */
#define BT_SYS          "/sys/class/bluetooth"
#ifdef HOST_BUILD
/* A PC has no radio chip: the adapters for the screenshots, "hci1 dongle", "hci0 own" or "hci0 unknown" a line
 * (tools/screenshots) */
#define BT_SYS_FAKE     BOARD_DATA "/bt_adapters.txt"
#endif

/* The adapter in use (bt_adapter_sys): "/org/bluez/hciN", an interned string swapped whole, so the agent's thread
 * reads the old one or the new one, never half of either. The worker sets it at each refresh */
static _Atomic(const char *) adapter_now = "/org/bluez/hci0";

static const char *adapter_path(void) {
    return atomic_load(&adapter_now);
}

static atomic_bool dongle_on;   /* Settings > Bluetooth > USB dongle, as btcat.conf has it */
static atomic_bool ffrew_on;    /* Settings > Bluetooth > PTT on fast-forward / rewind (bt_dev_ffrew_set) */

typedef enum {
    CMD_NONE = 0,
    CMD_REFRESH,
    CMD_CONNECT,
    CMD_DISCONNECT,
    CMD_SCAN,
    CMD_FORGET,
} cmd_t;

static struct {
    pthread_t       thread;
    pthread_mutex_t lock;
    pthread_cond_t  cond;

    cmd_t           cmd;
    char            cmd_addr[18];
    bool            busy;

    bt_dev_t        list[BT_DEV_MAX];
    int             count;
    bt_adapter_t    adapter;
    bool            scanning;
    char            activity[48];
    char            agent_cap[20];

    GDBusConnection *conn;      /* worker thread only */
} S = {
    .lock = PTHREAD_MUTEX_INITIALIZER,
    .cond = PTHREAD_COND_INITIALIZER,
};

static struct {
    GMainContext    *ctx;
    GDBusConnection *conn;      /* agent thread */
    char             player_on[32];     /* the adapter the player is registered on, "" when it is not */
} A;

/* The headset's keys the GUI has not taken yet, and the last press for Settings. Agent thread writes, GUI reads */
static struct {
    pthread_mutex_t lock;
    bt_key_event_t  ev[BT_KEYS_MAX];
    int             n;
    bool            lost;       /* more came than there is room for */
    bt_heard_t      heard;      /* the last press, as the headset sent it */
    time_t          last;
} B = {
    .lock = PTHREAD_MUTEX_INITIALIZER,
};

/* Agent thread only: the monitor that brings fast forward and rewind (avkey_follow), who sent play/pause last, what
 * each device is, and the music link of the headset in use that brings these two (headset_tick) */
static struct {
    int      fd;
    uint16_t adapter;           /* hciN's N */
    int      err;               /* why it did not open last time, said once */
    char     play_addr[18];
    gint64   play_us;
    GHashTable *who;            /* address -> bt_who_t, of the audio devices seen connected (headset_seen) */
    char     mic[18];           /* the headset whose music link is kept (headset_seen) */
    int      tries;             /* its music link asked for so often without it staying up */
    gint64   next_us;           /* not before then again */
    bool     asked;             /* no answer yet */
} K = {
    .fd = -1,
};

/* The headset whose mic is on the air (bt_dev_link_watch): its address, "" for none, and its link gone down since,
 * latched. GUI thread sets the address, agent thread the loss */
static struct {
    pthread_mutex_t lock;
    char            addr[18];
    bool            lost;
} L = {
    .lock = PTHREAD_MUTEX_INITIALIZER,
};

static void agent_set_cap(const char *cap);
static void player_register(void);

/* ---- Log ------------------------------------------------------------ */

static pthread_mutex_t log_lock = PTHREAD_MUTEX_INITIALIZER;

static void plog(const char *fmt, ...) {
    struct stat st;
    struct tm   tm;
    time_t      now = time(NULL);
    char        ts[24];
    va_list     ap;
    FILE       *f;

    pthread_mutex_lock(&log_lock);
    f = fopen(PAIR_LOG, (stat(PAIR_LOG, &st) == 0 && st.st_size > PAIR_LOG_MAX) ? "w" : "a");
    if (f) {
        localtime_r(&now, &tm);
        strftime(ts, sizeof(ts), "%Y-%m-%d %H:%M:%S", &tm);
        fprintf(f, "%s ", ts);
        va_start(ap, fmt);
        vfprintf(f, fmt, ap);
        va_end(ap);
        fputc('\n', f);
        fclose(f);
    }
    pthread_mutex_unlock(&log_lock);
}

/* ---- Helpers ---------------------------------------------------------- */

static void set_activity(const char *what) {
    pthread_mutex_lock(&S.lock);
    snprintf(S.activity, sizeof(S.activity), "%s", what);
    pthread_mutex_unlock(&S.lock);
}

static bool addr_ok(const char *addr) {
    if (!addr || strlen(addr) != 17) {
        return false;
    }
    for (int i = 0; i < 17; i++) {
        if (i % 3 == 2 ? addr[i] != ':' : !g_ascii_isxdigit(addr[i])) {
            return false;
        }
    }
    return true;
}

/* The adapters the kernel has: name, and the radio's own chip, a dongle or not to be told (bt_hci_kind), at most max */
static int hci_list(bt_hci_t *h, int max) {
    int n = 0;

#ifdef HOST_BUILD
    FILE *f = fopen(BT_SYS_FAKE, "r");
    char  name[16], kind[16];

    while (f && n < max && fscanf(f, "%15s %15s", name, kind) == 2) {
        if (bt_hci_name_ok(name)) {
            snprintf(h[n].name, sizeof(h[n].name), "%s", name);
            h[n++].kind = strcmp(kind, "dongle") == 0 ? BT_HCI_DONGLE :
                          strcmp(kind, "own") == 0    ? BT_HCI_OWN : BT_HCI_UNKNOWN;
        }
    }
    if (f) fclose(f);
#else
    DIR           *d = opendir(BT_SYS);
    struct dirent *e;

    while (d && n < max && (e = readdir(d)) != NULL) {
        bt_hci_sys_t sys;

        if (!bt_hci_name_ok(e->d_name)) {
            continue;
        }
        bt_hci_look(BT_SYS, e->d_name, &sys);
        snprintf(h[n].name, sizeof(h[n].name), "%s", e->d_name);
        h[n++].kind = bt_hci_kind(&sys, BOARD_BT_X6200);
    }
    if (d) closedir(d);
#endif
    return n;
}

/* The adapter in use and what it is; false while there is none */
static bool adapter_look(bt_hci_t *out) {
    bt_hci_t h[8];
    int      i = bt_hci_pick(h, hci_list(h, 8), atomic_load(&dongle_on));

    if (i < 0) {
        return false;
    }
    *out = h[i];
    return true;
}

bool bt_adapter_sys(char *out, size_t size, bool *dongle) {
    bt_hci_t h;

    if (!adapter_look(&h)) {
        return false;
    }
    if (out) snprintf(out, size, "%s", h.name);
    if (dongle) *dongle = atomic_load(&dongle_on) && h.kind == BT_HCI_DONGLE;
    return true;
}

bool bt_adapter_untold(void) {
    bt_hci_t h[8];

    return bt_hci_untold(h, hci_list(h, 8));
}

void bt_dev_dongle_set(bool on) {
    atomic_store(&dongle_on, on);
}

bool bt_dev_dongle_get(void) {
    return atomic_load(&dongle_on);
}

void bt_dev_ffrew_set(bool on) {
    atomic_store(&ffrew_on, on);
}

/* BTCAT_DONGLE=yes in btcat.conf (btcat-ctl writes it, its defaults file first) */
static bool dongle_conf(void) {
    const char *files[] = { "/etc/default/btcat", BTCAT_CONF };
    bool        on = false;

    for (size_t i = 0; i < sizeof(files) / sizeof(files[0]); i++) {
        FILE *f = fopen(files[i], "r");
        char  line[128];

        while (f && fgets(line, sizeof(line), f)) {
            if (strncmp(line, "BTCAT_DONGLE=", 13) == 0) {
                on = strncmp(line + 13 + (line[13] == '"'), "yes", 3) == 0;
            }
        }
        if (f) fclose(f);
    }
    return on;
}

/* "AA:BB:..." -> "/org/bluez/hci0/dev_AA_BB_..." (the adapter in use) */
static void dev_path(const char *addr, char *out, size_t out_sz) {
    snprintf(out, out_sz, "%s/dev_%.17s", adapter_path(), addr);
    for (char *p = out; *p; p++) {
        if (*p == ':') *p = '_';
    }
}

static GDBusConnection *bus_new(void) {
    GError          *err = NULL;
    GDBusConnection *c = NULL;
    gchar           *addr = g_dbus_address_get_for_bus_sync(G_BUS_TYPE_SYSTEM, NULL, &err);

    if (addr) {
        c = g_dbus_connection_new_for_address_sync(addr,
                G_DBUS_CONNECTION_FLAGS_AUTHENTICATION_CLIENT | G_DBUS_CONNECTION_FLAGS_MESSAGE_BUS_CONNECTION,
                NULL, NULL, &err);
        g_free(addr);
    }
    if (!c) {
        plog("D-Bus: %s", err ? err->message : "?");
        g_clear_error(&err);
    }
    return c;
}

/* Private system-bus connection of the worker, reopened if the bus went away */
static GDBusConnection *bus(void) {
    if (S.conn && g_dbus_connection_is_closed(S.conn)) {
        g_object_unref(S.conn);
        S.conn = NULL;
    }
    if (!S.conn) {
        S.conn = bus_new();
    }
    return S.conn;
}

/* Synchronous call on connection c. Returns the reply (unref it) or NULL;
 * on failure the BlueZ error name goes to errname (may be NULL). */
static GVariant *call_on(GDBusConnection *c, const char *path, const char *iface, const char *method,
                         GVariant *params, const GVariantType *reply_type, int timeout_ms,
                         char *errname, size_t errname_sz) {
    GError   *err = NULL;
    GVariant *r;

    if (errname && errname_sz) {
        errname[0] = '\0';
    }
    if (!c) {
        if (params) g_variant_unref(g_variant_ref_sink(params));
        return NULL;
    }
    r = g_dbus_connection_call_sync(c, BLUEZ, path, iface, method, params, reply_type,
                                    G_DBUS_CALL_FLAGS_NONE, timeout_ms, NULL, &err);
    if (!r) {
        gchar *remote = g_dbus_error_get_remote_error(err);

        if (errname && errname_sz) {
            snprintf(errname, errname_sz, "%s", remote ? remote : "");
        }
        g_free(remote);
        /* list and property polls fail quietly while BT is off or a device is unknown */
        if (strcmp(method, "GetManagedObjects") != 0 && strcmp(method, "Get") != 0 && strcmp(method, "GetAll") != 0) {
            plog("%s %s: %s", method, path, err ? err->message : "?");
        }
        g_clear_error(&err);
    }
    return r;
}

static GVariant *call(const char *path, const char *iface, const char *method, GVariant *params,
                      const GVariantType *reply_type, int timeout_ms, char *errname, size_t errname_sz) {
    return call_on(bus(), path, iface, method, params, reply_type, timeout_ms, errname, errname_sz);
}

static void unref(GVariant *v) {
    if (v) g_variant_unref(v);
}

static bool set_prop(GDBusConnection *c, const char *path, const char *iface, const char *prop, bool val) {
    GVariant *r = call_on(c, path, "org.freedesktop.DBus.Properties", "Set",
                          g_variant_new("(ssv)", iface, prop, g_variant_new_boolean(val)),
                          NULL, CALL_TIMEOUT_MS, NULL, 0);
    unref(r);
    return r != NULL;
}

/* Boolean property; false when missing, and then *exists (if given) is false too */
static bool get_prop(GDBusConnection *c, const char *path, const char *iface, const char *prop, bool *exists) {
    GVariant *v = NULL;
    bool      val = false;
    GVariant *r = call_on(c, path, "org.freedesktop.DBus.Properties", "Get",
                          g_variant_new("(ss)", iface, prop), G_VARIANT_TYPE("(v)"), CALL_TIMEOUT_MS, NULL, 0);

    if (exists) *exists = r != NULL;
    if (!r) return false;
    g_variant_get(r, "(v)", &v);
    if (v && g_variant_is_of_type(v, G_VARIANT_TYPE_BOOLEAN)) {
        val = g_variant_get_boolean(v);
    }
    unref(v);
    g_variant_unref(r);
    return val;
}

static bool dev_bool(const char *addr, const char *prop, bool *exists) {
    char path[64];

    dev_path(addr, path, sizeof(path));
    return get_prop(bus(), path, "org.bluez.Device1", prop, exists);
}

static bool device_known(const char *addr) {
    bool exists = false;

    dev_bool(addr, "Paired", &exists);
    return exists;
}

static GVariant *managed_objects(void) {
    return call("/", "org.freedesktop.DBus.ObjectManager", "GetManagedObjects", NULL,
                G_VARIANT_TYPE("(a{oa{sa{sv}}})"), CALL_TIMEOUT_MS, NULL, 0);
}

/* Start or stop an inquiry; false only if it could not start. transport:
 * "auto", "le" or "bredr". Classic and LE together is what this chip
 * (RTL8723BU) does worst: during a classic inquiry it hears hardly any LE
 * advertising, none at all after BT was switched off and on with WiFi
 * running. Scan and keyboard rediscovery take turns on each transport. */
static bool discovery(bool on, const char *transport) {
    char      en[96];
    GVariant *r;

    if (on) {
        GVariantBuilder b;

        g_variant_builder_init(&b, G_VARIANT_TYPE("a{sv}"));
        g_variant_builder_add(&b, "{sv}", "Transport", g_variant_new_string(transport));
        unref(call(adapter_path(), "org.bluez.Adapter1", "SetDiscoveryFilter",
                   g_variant_new("(a{sv})", &b), NULL, CALL_TIMEOUT_MS, NULL, 0));
    }
    r = call(adapter_path(), "org.bluez.Adapter1", on ? "StartDiscovery" : "StopDiscovery", NULL, NULL,
             CALL_TIMEOUT_MS, en, sizeof(en));
    unref(r);
    /* "InProgress": another client's inquiry is running, fine too */
    return r || !on || strstr(en, "InProgress");
}

/* ---- Device kinds ------------------------------------------------------- */

static bool has_uuid(GVariant *dev, const char *prefix) {
    GVariant    *uuids = g_variant_lookup_value(dev, "UUIDs", G_VARIANT_TYPE("as"));
    GVariantIter it;
    const char  *u;
    bool         found = false;

    if (!uuids) return false;
    g_variant_iter_init(&it, uuids);
    while (!found && g_variant_iter_next(&it, "&s", &u)) {
        found = g_ascii_strncasecmp(u, prefix, 8) == 0;
    }
    g_variant_unref(uuids);
    return found;
}

/* Keyboard or other input device: Class major 0x05, HID Appearance, Icon
 * "input-..." or the HID services (0x1812 HID over GATT, 0x1124 classic HID).
 * dev: a Device1 property dictionary (a{sv}). */
static bool props_input(GVariant *dev) {
    guint32     cls = 0;
    guint16     appearance = 0;
    const char *icon = NULL;

    g_variant_lookup(dev, "Class", "u", &cls);
    g_variant_lookup(dev, "Appearance", "q", &appearance);
    g_variant_lookup(dev, "Icon", "&s", &icon);
    return ((cls >> 8) & 0x1F) == 0x05 || (appearance & 0xFFC0) == 0x03C0 ||
           (icon && strncmp(icon, "input-", 6) == 0) ||
           has_uuid(dev, "00001812") || has_uuid(dev, "00001124");
}

/* Headphones, a headset or a speaker: Icon "audio-...", or an A2DP sink
 * (0x110B) or a hands-free unit (0x111E: a speaker-microphone without music)
 * that is not a phone (Handsfree Audio Gateway 0x111F) */
static bool props_audio(GVariant *dev) {
    const char *icon = NULL;

    g_variant_lookup(dev, "Icon", "&s", &icon);
    return (icon && strncmp(icon, "audio-", 6) == 0) ||
           ((has_uuid(dev, "0000110b") || has_uuid(dev, "0000111e")) && !has_uuid(dev, "0000111f"));
}

/* A phone (Class major 0x02 or Icon "phone"): a CAT client, it pairs and
 * connects from its own side (upstream's props_phone) */
static bool props_phone(GVariant *dev) {
    guint32     cls = 0;
    const char *icon = NULL;

    g_variant_lookup(dev, "Class", "u", &cls);
    g_variant_lookup(dev, "Icon", "&s", &icon);
    return ((cls >> 8) & 0x1F) == 0x02 || (icon && strcmp(icon, "phone") == 0);
}

/* A receiver may not publish its Serial Port UUID until paired. The
 * positioning service class or a GPS name also lets Scan offer it. */
static bool props_serial(GVariant *dev) {
    guint32 cls = 0;
    const char *name = NULL;
    g_variant_lookup(dev, "Class", "u", &cls);
    g_variant_lookup(dev, "Name", "&s", &name);
    return has_uuid(dev, "00001101") || (cls & 0x010000) ||
           (name && (strcasestr(name, "GPS") || strcasestr(name, "GNSS")));
}

/* Device1 properties of path over c (unref), or NULL */
static GVariant *dev_props(GDBusConnection *c, const char *path) {
    GVariant *props;
    GVariant *r = call_on(c, path, "org.freedesktop.DBus.Properties", "GetAll",
                          g_variant_new("(s)", "org.bluez.Device1"), G_VARIANT_TYPE("(a{sv})"),
                          CALL_TIMEOUT_MS, NULL, 0);

    if (!r) return NULL;
    props = g_variant_get_child_value(r, 0);
    g_variant_unref(r);
    return props;
}

static bool path_is_input(GDBusConnection *c, const char *path) {
    GVariant *props = path ? dev_props(c, path) : NULL;
    bool      input = props && props_input(props);

    unref(props);
    return input;
}

static bool path_is_paired(GDBusConnection *c, const char *path) {
    GVariant *props = path ? dev_props(c, path) : NULL;
    gboolean  paired = FALSE;

    if (props) g_variant_lookup(props, "Paired", "b", &paired);
    unref(props);
    return paired;
}

/* ---- Pairing window ------------------------------------------------------
 *
 * The radio has no screen for pairing questions, and an agent that accepts
 * everything all the time lets anyone in range pair. So pairing is open
 * only during btcat-ctl's window: the Pairing switch in Settings, or a
 * pairing started here. Paired devices connect at any time. */
int bt_dev_visible_s(void) {
    long            end = 0;
    struct timespec now;
    FILE           *f = fopen(PAIR_WIN, "r");

    if (f) {
        if (fscanf(f, "%ld", &end) != 1) end = 0;
        fclose(f);
    }
    clock_gettime(CLOCK_BOOTTIME, &now);
    return end > now.tv_sec ? (int)(end - now.tv_sec) : 0;
}

static bool pairing_is_open(void) {
    return bt_dev_visible_s() > 0;
}

/* Visible and pairable for 3 min, with the countdown in Settings */
static void pairing_open(void) {
    if (system(BTCAT_CTL " discoverable on >/dev/null 2>&1") != 0) {
        plog("btcat-ctl discoverable on failed");
    }
    plog("pairing open");
}

/* ---- Device list -------------------------------------------------------- */

/* Paired or connected devices are listed. Not paired: headphones with a name
 * and keyboards or serial receivers (what Scan is for); phones pair from their side in the
 * pairing window. Many cheap BT 3.0 keyboards never answer the remote-name
 * request, so a keyboard without a Name is listed as "Keyboard <addr>".
 * Fills d->name. */
static bool dev_listed(bt_dev_t *d, const char *addr, const char *name, bool paired) {
    if (!paired && !(d->input || d->serial || (name && d->audio))) {
        return false;
    }
    if (name) {
        snprintf(d->name, sizeof(d->name), "%s", name);
    } else {
        snprintf(d->name, sizeof(d->name), d->input ? "Keyboard %s" : "%s", addr);
    }
    return true;
}

static void do_refresh(void) {
    bt_dev_t      list[BT_DEV_MAX];
    bt_dev_t      rest[BT_DEV_MAX];
    int           n = 0, nrest = 0;
    GVariantIter *objs;
    const char   *path;
    GVariant     *ifaces;
    GVariant     *r;
    bt_adapter_t  ad = { .seen = true };
    char          hci[16];

    /* The adapter in use first: a dongle that took over, or the radio's own back */
    if (bt_adapter_sys(hci, sizeof(hci), NULL)) {
        char p[32];

        snprintf(p, sizeof(p), "/org/bluez/%s", hci);
        if (strcmp(p, adapter_path())) {
            plog("adapter: %s", p);
            atomic_store(&adapter_now, g_intern_string(p));
        }
    }
    const char *adp_path = adapter_path();
    size_t      adp_len  = strlen(adp_path);

    r        = managed_objects();
    ad.bluez = r != NULL;
    if (r) {
        g_variant_get(r, "(a{oa{sa{sv}}})", &objs);
        while (g_variant_iter_next(objs, "{&o@a{sa{sv}}}", &path, &ifaces)) {
            GVariant   *dev = g_variant_lookup_value(ifaces, "org.bluez.Device1", G_VARIANT_TYPE("a{sv}"));
            GVariant   *adp = strcmp(path, adp_path) == 0 ?
                              g_variant_lookup_value(ifaces, "org.bluez.Adapter1", G_VARIANT_TYPE("a{sv}")) : NULL;

            if (adp) {
                const char *a = NULL;
                gboolean    b;

                ad.present = true;
                if (g_variant_lookup(adp, "Address", "&s", &a)) snprintf(ad.addr, sizeof(ad.addr), "%s", a);
                if (g_variant_lookup(adp, "Powered", "b", &b)) ad.powered = b;
                if (g_variant_lookup(adp, "Discoverable", "b", &b)) ad.discoverable = b;
                if (g_variant_lookup(adp, "Pairable", "b", &b)) ad.pairable = b;
                g_variant_unref(adp);
            }
            const char *addr = NULL;
            const char *name = NULL;
            gboolean    paired = FALSE;
            gboolean    connected = FALSE;
            bt_dev_t    d;

            if (dev && strncmp(path, adp_path, adp_len) == 0 && path[adp_len] == '/') {
                g_variant_lookup(dev, "Address", "&s", &addr);
                g_variant_lookup(dev, "Name", "&s", &name);
                g_variant_lookup(dev, "Paired", "b", &paired);
                g_variant_lookup(dev, "Connected", "b", &connected);

                memset(&d, 0, sizeof(d));
                d.paired = paired;
                d.connected = connected;
                d.input = props_input(dev);
                d.audio = !d.input && props_audio(dev);
                d.phone = !d.input && !d.audio && props_phone(dev);
                d.serial = !d.input && !d.audio && !d.phone && props_serial(dev);
                if (addr && addr_ok(addr) && dev_listed(&d, addr, name, paired || connected)) {
                    snprintf(d.addr, sizeof(d.addr), "%s", addr);
                    if (paired || connected) {
                        if (n < BT_DEV_MAX) list[n++] = d;
                    } else if (nrest < BT_DEV_MAX) {
                        rest[nrest++] = d;
                    }
                }
            }
            unref(dev);
            g_variant_unref(ifaces);
        }
        g_variant_iter_free(objs);
        g_variant_unref(r);
    }
    for (int i = 0; i < nrest && n < BT_DEV_MAX; i++) {
        list[n++] = rest[i];
    }

    /* Upstream's pairing_enforce(): outside the window hidden and not
     * pairable again at once, whatever turned them on (the agent tick does
     * it too, every 30 s, with the page closed) */
    if (ad.present && (ad.discoverable || ad.pairable) && !pairing_is_open()) {
        set_prop(bus(), adapter_path(), "org.bluez.Adapter1", "Discoverable", false);
        set_prop(bus(), adapter_path(), "org.bluez.Adapter1", "Pairable", false);
        ad.discoverable = ad.pairable = false;
        plog("pairing closed: hidden, not pairable");
    }

    pthread_mutex_lock(&S.lock);
    memcpy(S.list, list, sizeof(list[0]) * n);
    S.count = n;
    S.adapter = ad;
    pthread_mutex_unlock(&S.lock);
}

/* ---- Pair / connect ------------------------------------------------------ */

/* One pair of headphones at a time (upstream's make_exclusive, for audio
 * only): the others are disconnected, not Blocked, so they still come back
 * at startup if they are on the startup list */
static void drop_other_audio(const char *keep) {
    GVariantIter *objs;
    const char   *path;
    GVariant     *ifaces;
    bool          dropped = false;
    GVariant     *r = managed_objects();

    if (!r) return;
    g_variant_get(r, "(a{oa{sa{sv}}})", &objs);
    while (g_variant_iter_next(objs, "{&o@a{sa{sv}}}", &path, &ifaces)) {
        GVariant *dev = g_variant_lookup_value(ifaces, "org.bluez.Device1", G_VARIANT_TYPE("a{sv}"));
        gboolean  connected = FALSE;

        if (dev) {
            g_variant_lookup(dev, "Connected", "b", &connected);
            if (connected && strcmp(path, keep) != 0 && !props_input(dev) && props_audio(dev)) {
                unref(call(path, "org.bluez.Device1", "Disconnect", NULL, NULL, CALL_TIMEOUT_MS, NULL, 0));
                plog("headphones %s disconnected: one pair at a time", path);
                dropped = true;
            }
            g_variant_unref(dev);
        }
        g_variant_unref(ifaces);
    }
    g_variant_iter_free(objs);
    g_variant_unref(r);
    if (dropped) sleep(2);  /* let the old link go before paging the new one */
}

/* Device1.Connect, once more after a pause: some headsets refuse the profile
 * connection while still settling after pairing */
static bool connect_dev(const char *path) {
    char      en[96];
    GVariant *props = dev_props(bus(), path);

    if (props && !props_input(props) && props_audio(props)) {
        drop_other_audio(path);
    }
    unref(props);

    for (int attempt = 1; attempt <= 2; attempt++) {
        GVariant *r = call(path, "org.bluez.Device1", "Connect", NULL, NULL, CONN_TIMEOUT_MS, en, sizeof(en));

        if (r || strstr(en, "AlreadyConnected")) {
            unref(r);
            plog("Connect: ok");
            return true;
        }
        if (attempt == 1) sleep(2);
    }
    return false;
}

/* Wait for a device to (re)appear in an inquiry */
static bool wait_known(const char *addr, bool *scanned) {
    int i;

    *scanned = discovery(true, "auto");
    plog("discovery %s, waiting up to %d s", *scanned ? "on" : "FAILED", PAIR_FIND_S);
    for (i = 0; i < PAIR_FIND_S && !device_known(addr); i++) {
        sleep(1);
    }
    if (!device_known(addr)) return false;
    plog("found after %d s", i);
    return true;
}

/* A keyboard not paired yet, at addr or under the same name: many keyboards
 * take a new address each time their pairing key is pressed, so the entry
 * pressed may be gone while the keyboard advertises under the next one.
 * The address found goes to out. (randal007) */
static bool find_keyboard(const char *name, const char *addr, char *out, size_t out_sz) {
    GVariantIter *objs;
    const char   *path;
    GVariant     *ifaces;
    bool          found = false;
    GVariant     *r = managed_objects();

    if (!r) return false;
    g_variant_get(r, "(a{oa{sa{sv}}})", &objs);
    while (!found && g_variant_iter_next(objs, "{&o@a{sa{sv}}}", &path, &ifaces)) {
        GVariant   *dev = g_variant_lookup_value(ifaces, "org.bluez.Device1", G_VARIANT_TYPE("a{sv}"));
        const char *a = NULL;
        const char *n = NULL;
        gboolean    paired = FALSE;

        if (dev) {
            g_variant_lookup(dev, "Address", "&s", &a);
            g_variant_lookup(dev, "Name", "&s", &n);
            g_variant_lookup(dev, "Paired", "b", &paired);
            if (a && addr_ok(a) && !paired &&
                (g_ascii_strcasecmp(a, addr) == 0 || (name[0] && n && strcmp(n, name) == 0 && props_input(dev)))) {
                snprintf(out, out_sz, "%s", a);
                found = true;
            }
            g_variant_unref(dev);
        }
        g_variant_unref(ifaces);
    }
    g_variant_iter_free(objs);
    g_variant_unref(r);
    return found;
}

/* Poll during each discovery turn: the keyboard's pairing window may be short. */
static bool wait_keyboard(const char *name, const char *addr, char *out, size_t out_sz) {
    gint64 deadline = g_get_monotonic_time() + PAIR_FIND_S * G_USEC_PER_SEC;

    for (bool le = true; g_get_monotonic_time() < deadline; le = !le) {
        const char *transport = le ? "le" : "bredr";
        bool scanned = discovery(true, transport);
        gint64 turn_end = g_get_monotonic_time() + (le ? SCAN_LE_S : SCAN_BREDR_S) * G_USEC_PER_SEC;
        bool found = false;

        while (g_get_monotonic_time() < deadline) {
            found = find_keyboard(name, addr, out, out_sz);
            if (found) break;
            gint64 left = MIN(turn_end, deadline) - g_get_monotonic_time();
            if (left <= 0) break;
            g_usleep(MIN(left, G_USEC_PER_SEC / 2));
        }
        if (scanned) discovery(false, NULL);
        if (found) {
            plog("keyboard: found %s during %s turn", out, transport);
            return true;
        }
    }
    return false;
}

/* After a keyboard paired at a new address its old pairings under the same
 * name go: pressing the pairing key made the keyboard drop them. One that
 * is connected stays (a second keyboard of the same model). */
static void forget_old_keyboards(const char *name, const char *keep) {
    GVariantIter *objs;
    const char   *path;
    GVariant     *ifaces;
    GVariant     *r;

    if (!name[0] || !(r = managed_objects())) return;
    g_variant_get(r, "(a{oa{sa{sv}}})", &objs);
    while (g_variant_iter_next(objs, "{&o@a{sa{sv}}}", &path, &ifaces)) {
        GVariant   *dev = g_variant_lookup_value(ifaces, "org.bluez.Device1", G_VARIANT_TYPE("a{sv}"));
        const char *a = NULL;
        const char *n = NULL;
        gboolean    paired = FALSE;
        gboolean    connected = FALSE;

        if (dev) {
            g_variant_lookup(dev, "Address", "&s", &a);
            g_variant_lookup(dev, "Name", "&s", &n);
            g_variant_lookup(dev, "Paired", "b", &paired);
            g_variant_lookup(dev, "Connected", "b", &connected);
            if (a && addr_ok(a) && g_ascii_strcasecmp(a, keep) != 0 && paired && !connected &&
                n && strcmp(n, name) == 0 && props_input(dev)) {
                GVariant *rr = call(adapter_path(), "org.bluez.Adapter1", "RemoveDevice",
                                    g_variant_new("(o)", path), NULL, CALL_TIMEOUT_MS, NULL, 0);

                plog("keyboard: old pairing %s forgotten: %s", a, rr ? "ok" : "failed");
                unref(rr);
            }
            g_variant_unref(dev);
        }
        g_variant_unref(ifaces);
    }
    g_variant_iter_free(objs);
    g_variant_unref(r);
}

/* Pair, trust, connect. The result goes to the activity line. */
static void do_pair_connect(const char *addr) {
    char      path[64];
    char      en[96];
    char      kbd_addr[18];
    char      name[64] = "";
    GVariant *r;
    bool      scanned = false;
    bool      input;
    bool      classic = false;

    dev_path(addr, path, sizeof(path));
    plog("=== pair %s", addr);
    pairing_open();

    input = device_known(addr) && path_is_input(bus(), path);
    if (input) {
        GVariant   *props = dev_props(bus(), path);
        const char *n = NULL;
        guint32     cls;

        if (props && g_variant_lookup(props, "Name", "&s", &n)) {
            snprintf(name, sizeof(name), "%s", n);
        }
        /* A classic keyboard (Rii BT11) keeps its address: pair it where Scan found it. */
        classic = props && g_variant_lookup(props, "Class", "u", &cls);
        unref(props);
    }
    if (input && classic) {
        plog("keyboard: classic, paired where Scan found it");
    } else if (input) {
        /* Many keyboards take a pairing only for a few seconds after their
         * pairing key, and an entry left from Scan says nothing about now:
         * the old entry goes, and Pair() is sent the moment the keyboard
         * shows up again, at its old address or a new one */
        unref(call(adapter_path(), "org.bluez.Adapter1", "RemoveDevice", g_variant_new("(o)", path),
                   NULL, CALL_TIMEOUT_MS, NULL, 0));
        set_activity("press the keyboard's pairing key");
        plog("keyboard: waiting for \"%s\" to advertise again", name);
        if (!wait_keyboard(name, addr, kbd_addr, sizeof(kbd_addr))) {
            plog("result: keyboard not found");
            set_activity("keyboard not found");
            return;
        }
        addr = kbd_addr;
        dev_path(addr, path, sizeof(path));
    } else if (!device_known(addr)) {
        /* bluez forgets a scanned device ~30 s after the scan: look again */
        set_activity("searching...");
        if (!wait_known(addr, &scanned)) {
            plog("result: not found");
            if (scanned) discovery(false, NULL);
            set_activity("not found - is it in pairing mode?");
            return;
        }
        input = path_is_input(bus(), path);
    }
    /* an inquiry running alongside slows paging and pairing down */
    if (scanned) discovery(false, NULL);

    /* A keyboard often pairs with passkey entry: bluez offers it only to an
     * agent that can display, so only for this pairing; headphones stay
     * with Just Works */
    if (input) agent_set_cap(AGENT_CAP_KBD);
    set_activity("pairing...");
    r = call(path, "org.bluez.Device1", "Pair", NULL, NULL, PAIR_TIMEOUT_MS, en, sizeof(en));
    if (input) agent_set_cap(AGENT_CAP);
    if (r) {
        g_variant_unref(r);
        plog("Pair: ok");
        if (input) forget_old_keyboards(name, addr);
    } else if (strstr(en, "AlreadyExists")) {
        plog("Pair: already paired");
    } else {
        plog("result: pair failed (%s)", en[0] ? en : "no reply");
        set_activity("pairing failed");
        return;
    }

    /* Trusted: it reconnects by itself and its profiles need no agent */
    plog("Trusted: %s", set_prop(bus(), path, "org.bluez.Device1", "Trusted", true) ? "ok" : "failed");
    if (system(BTAUDIO_CTL " save") != 0) plog("btaudio-ctl save failed");

    /* BlueZ has no generic Connect profile for a serial GPS. Its RFCOMM
     * connection belongs to GPS / Clock and only starts on selection. */
    GVariant *props = dev_props(bus(), path);
    bool serial = props && !input && !props_audio(props) && !props_phone(props) && props_serial(props);
    unref(props);
    if (serial) {
        set_activity("paired");
        return;
    }
    set_activity("connecting...");
    if (!connect_dev(path)) {
        plog("result: connect failed");
        set_activity("paired, connect failed");
        return;
    }
    plog("result: connected%s", input ? " (keyboard)" : "");
    set_activity("");
}

static void do_connect(const char *addr) {
    char path[64];

    dev_path(addr, path, sizeof(path));
    if (!dev_bool(addr, "Paired", NULL)) {
        do_pair_connect(addr);
    } else {
        set_activity("connecting...");
        plog("=== connect %s", addr);
        set_prop(bus(), path, "org.bluez.Device1", "Trusted", true);
        set_activity(connect_dev(path) ? "" : "connect failed");
    }
    /* PulseAudio makes its card on the connection event: look again in a moment */
    sleep(2);
}

static void do_disconnect(const char *addr) {
    char path[64];

    dev_path(addr, path, sizeof(path));
    set_activity("disconnecting...");
    plog("=== disconnect %s", addr);
    unref(call(path, "org.bluez.Device1", "Disconnect", NULL, NULL, CALL_TIMEOUT_MS, NULL, 0));
    sleep(1);
    set_activity("");
}

/* Drop the pairing on our side: needed when the headphones lost their key
 * for this radio (reset, paired elsewhere) */
static void do_forget(const char *addr) {
    char      path[64];
    char      cmd[96];
    GVariant *r;

    dev_path(addr, path, sizeof(path));
    set_activity("removing...");
    plog("=== forget %s", addr);
    unref(call(path, "org.bluez.Device1", "Disconnect", NULL, NULL, CALL_TIMEOUT_MS, NULL, 0));
    r = call(adapter_path(), "org.bluez.Adapter1", "RemoveDevice", g_variant_new("(o)", path), NULL,
             CALL_TIMEOUT_MS, NULL, 0);
    plog("RemoveDevice: %s", r ? "ok" : "failed");
    unref(r);
    snprintf(cmd, sizeof(cmd), BTAUDIO_CTL " autoconnect %s off; " BTAUDIO_CTL " save", addr);
    if (system(cmd) != 0) plog("%s failed", cmd);
    set_activity("");
}

/* Connect, disconnect or forget waiting: a scan ends early for it */
static bool cmd_waiting(void) {
    bool w;

    pthread_mutex_lock(&S.lock);
    w = S.cmd != CMD_NONE && S.cmd != CMD_REFRESH;
    pthread_mutex_unlock(&S.lock);
    return w;
}

/* LE and classic in turns, not together (see discovery()): an LE turn is
 * never far off, so it doesn't matter whether the keyboard's pairing key
 * was pressed before Scan or during it. The list is refreshed after every
 * turn so devices appear as they are found. (randal007) */
static void do_scan(void) {
    set_activity("scanning 16 s...");
    plog("=== scan");
    for (int i = 0; i < SCAN_ROUNDS * 2 && !cmd_waiting(); i++) {
        bool le = i % 2 == 0;

        if (discovery(true, le ? "le" : "bredr")) {
            for (int q = 0; q < (le ? SCAN_LE_S : SCAN_BREDR_S) * 4 && !cmd_waiting(); q++) {
                usleep(250000);
            }
            discovery(false, NULL);
        }
        do_refresh();
    }
    set_activity("");
}

/* ---- Agent ------------------------------------------------------------ */

static const char AGENT_XML[] =
    "<node>"
    " <interface name='org.bluez.Agent1'>"
    "  <method name='Release'/>"
    "  <method name='RequestPinCode'>"
    "   <arg type='o' name='device' direction='in'/>"
    "   <arg type='s' name='pincode' direction='out'/>"
    "  </method>"
    "  <method name='DisplayPinCode'>"
    "   <arg type='o' name='device' direction='in'/>"
    "   <arg type='s' name='pincode' direction='in'/>"
    "  </method>"
    "  <method name='RequestPasskey'>"
    "   <arg type='o' name='device' direction='in'/>"
    "   <arg type='u' name='passkey' direction='out'/>"
    "  </method>"
    "  <method name='DisplayPasskey'>"
    "   <arg type='o' name='device' direction='in'/>"
    "   <arg type='u' name='passkey' direction='in'/>"
    "   <arg type='q' name='entered' direction='in'/>"
    "  </method>"
    "  <method name='RequestConfirmation'>"
    "   <arg type='o' name='device' direction='in'/>"
    "   <arg type='u' name='passkey' direction='in'/>"
    "  </method>"
    "  <method name='RequestAuthorization'>"
    "   <arg type='o' name='device' direction='in'/>"
    "  </method>"
    "  <method name='AuthorizeService'>"
    "   <arg type='o' name='device' direction='in'/>"
    "   <arg type='s' name='uuid' direction='in'/>"
    "  </method>"
    "  <method name='Cancel'/>"
    " </interface>"
    "</node>";

/* A code for a legacy (PIN) keyboard: typed on it, so not "0000" */
static void random_pin(char *out, size_t out_sz) {
    snprintf(out, out_sz, "%06u", g_random_int_range(0, 1000000));
}

/* Runs on the agent thread */
static void agent_call(GDBusConnection *c, const gchar *sender, const gchar *obj, const gchar *iface,
                       const gchar *method, GVariant *params, GDBusMethodInvocation *inv, gpointer user) {
    const char *dev = NULL;
    char        text[48];

    if (g_variant_n_children(params) > 0) {
        GVariant *v = g_variant_get_child_value(params, 0);

        if (g_variant_is_of_type(v, G_VARIANT_TYPE_OBJECT_PATH)) {
            dev = g_variant_get_string(v, NULL);
        }
        g_variant_unref(v);     /* dev stays valid: params holds it */
    }
    plog("agent: %s %s", method, dev ? dev : "");

    if (strcmp(method, "Release") == 0) {
        g_dbus_method_invocation_return_value(inv, NULL);
        return;
    }
    if (strcmp(method, "Cancel") == 0) {
        pthread_mutex_lock(&S.lock);
        if (strncmp(S.activity, "type ", 5) == 0) S.activity[0] = '\0';
        pthread_mutex_unlock(&S.lock);
        g_dbus_method_invocation_return_value(inv, NULL);
        return;
    }
    if (strcmp(method, "AuthorizeService") == 0 ? !pairing_is_open() && !path_is_paired(A.conn, dev)
                                                : !pairing_is_open()) {
        plog("agent: refused %s, pairing is closed", method);
        g_dbus_method_invocation_return_dbus_error(inv, "org.bluez.Error.Rejected", "Pairing closed");
        return;
    }

    if (strcmp(method, "RequestPinCode") == 0) {
        if (path_is_input(A.conn, dev)) {
            char pin[8];

            random_pin(pin, sizeof(pin));
            snprintf(text, sizeof(text), "type %s and Enter on the keyboard", pin);
            set_activity(text);
            plog("agent: PIN %s for the keyboard", pin);
            g_dbus_method_invocation_return_value(inv, g_variant_new("(s)", pin));
        } else {
            g_dbus_method_invocation_return_value(inv, g_variant_new("(s)", AGENT_PIN));
        }
    } else if (strcmp(method, "DisplayPinCode") == 0) {
        const char *pin = NULL;

        g_variant_get(params, "(&o&s)", NULL, &pin);
        snprintf(text, sizeof(text), "type %.8s and Enter on the keyboard", pin ? pin : "?");
        set_activity(text);
        g_dbus_method_invocation_return_value(inv, NULL);
    } else if (strcmp(method, "DisplayPasskey") == 0) {
        guint32 passkey = 0;
        guint16 entered = 0;

        g_variant_get(params, "(&ouq)", NULL, &passkey, &entered);
        snprintf(text, sizeof(text), "type %06u and Enter on the keyboard", (unsigned)passkey);
        set_activity(text);
        plog("agent: passkey %06u (%u typed)", (unsigned)passkey, (unsigned)entered);
        g_dbus_method_invocation_return_value(inv, NULL);
    } else if (strcmp(method, "RequestPasskey") == 0) {
        g_dbus_method_invocation_return_value(inv, g_variant_new("(u)", 0u));
    } else {
        /* RequestConfirmation, RequestAuthorization, AuthorizeService */
        g_dbus_method_invocation_return_value(inv, NULL);
    }
}

static const GDBusInterfaceVTable agent_vtable = { .method_call = agent_call };

static bool agent_mgr(const char *method, GVariant *params) {
    GVariant *r = call_on(A.conn, "/org/bluez", "org.bluez.AgentManager1", method, params, NULL,
                          CALL_TIMEOUT_MS, NULL, 0);

    unref(r);
    return r != NULL;
}

static void agent_register(void) {
    char cap[20];

    pthread_mutex_lock(&S.lock);
    snprintf(cap, sizeof(cap), "%s", S.agent_cap[0] ? S.agent_cap : AGENT_CAP);
    pthread_mutex_unlock(&S.lock);

    if (agent_mgr("RegisterAgent", g_variant_new("(os)", AGENT_PATH, cap)) &&
        agent_mgr("RequestDefaultAgent", g_variant_new("(o)", AGENT_PATH))) {
        plog("agent: registered (%s)", cap);
    }
}

/* Worker thread: register again with another IO capability, bluez reads it
 * when a pairing starts */
static void agent_set_cap(const char *cap) {
    pthread_mutex_lock(&S.lock);
    if (strcmp(S.agent_cap[0] ? S.agent_cap : AGENT_CAP, cap) == 0) {
        pthread_mutex_unlock(&S.lock);
        return;
    }
    snprintf(S.agent_cap, sizeof(S.agent_cap), "%s", cap);
    pthread_mutex_unlock(&S.lock);

    agent_mgr("UnregisterAgent", g_variant_new("(o)", AGENT_PATH));
    agent_register();
}

/* Every 30 s: default agent again (another agent may have taken the place),
 * and hidden / not pairable outside the window, also after a bluetoothd
 * restart or the adapter coming back */
static gboolean agent_tick(gpointer user) {
    if (!agent_mgr("RequestDefaultAgent", g_variant_new("(o)", AGENT_PATH))) {
        agent_register();
    }
    if (!pairing_is_open() &&
        (get_prop(A.conn, adapter_path(), "org.bluez.Adapter1", "Discoverable", NULL) ||
         get_prop(A.conn, adapter_path(), "org.bluez.Adapter1", "Pairable", NULL))) {
        set_prop(A.conn, adapter_path(), "org.bluez.Adapter1", "Discoverable", false);
        set_prop(A.conn, adapter_path(), "org.bluez.Adapter1", "Pairable", false);
        plog("pairing closed: hidden, not pairable");
    }
    player_register();      /* on the adapter in use, a dongle plugged or pulled since */
    return G_SOURCE_CONTINUE;
}

/* ---- TCI over Bluetooth ------------------------------------------------- */

static const char PROFILE_XML[] =
    "<node>"
    " <interface name='org.bluez.Profile1'>"
    "  <method name='Release'/>"
    "  <method name='NewConnection'>"
    "   <arg type='o' name='device' direction='in'/>"
    "   <arg type='h' name='fd' direction='in'/>"
    "   <arg type='a{sv}' name='fd_properties' direction='in'/>"
    "  </method>"
    "  <method name='RequestDisconnection'>"
    "   <arg type='o' name='device' direction='in'/>"
    "  </method>"
    " </interface>"
    "</node>";

/* "/org/bluez/hci0/dev_AA_BB_CC_DD_EE_FF" -> "AA:BB:CC:DD:EE:FF"; false for anything else */
static bool path_addr(const char *path, char *out, size_t out_sz) {
    const char *d = path ? strstr(path, "/dev_") : NULL;

    if (!d || out_sz < 18) return false;
    snprintf(out, out_sz, "%.17s", d + 5);
    for (char *p = out; *p; p++) {
        if (*p == '_') *p = ':';
    }
    return addr_ok(out);
}

/* Runs on the agent thread. A connection BlueZ made from a paired device: its socket to the TCI server, which closes
 * it (also when TCI is off). BlueZ keeps a copy of its own, so what ends the link is the server's shutdown */
static void profile_call(GDBusConnection *c, const gchar *sender, const gchar *obj, const gchar *iface,
                         const gchar *method, GVariant *params, GDBusMethodInvocation *inv, gpointer user) {
    const char *dev = NULL;
    char        addr[18];

    if (strcmp(method, "NewConnection") == 0) {
        GUnixFDList *fds = g_dbus_message_get_unix_fd_list(g_dbus_method_invocation_get_message(inv));
        GError      *err = NULL;
        gint32       idx = -1;
        int          fd;

        g_variant_get(params, "(&oh@a{sv})", &dev, &idx, NULL);
        fd = fds ? g_unix_fd_list_get(fds, idx, &err) : -1;    /* a copy of its own, ours to close */
        if (fd < 0 || !path_addr(dev, addr, sizeof(addr))) {
            plog("tci: connection from %s not taken: %s", dev ? dev : "?", err ? err->message : "no socket");
            g_clear_error(&err);
            if (fd >= 0) close(fd);
            g_dbus_method_invocation_return_dbus_error(inv, "org.bluez.Error.Rejected", "Not taken");
            return;
        }
        plog("tci: connection from %s", addr);
        tci_server_bt_take(fd, addr);
    } else if (strcmp(method, "RequestDisconnection") == 0) {
        g_variant_get(params, "(&o)", &dev);
        if (path_addr(dev, addr, sizeof(addr))) {
            plog("tci: %s to be let go", addr);
            tci_server_bt_drop(addr);
        }
    }
    g_dbus_method_invocation_return_value(inv, NULL);
}

static const GDBusInterfaceVTable profile_vtable = { .method_call = profile_call };

/* The service on BlueZ: on a channel of its own, as Bluetooth CAT is on channel 1. Left to choose one, the kernel
 * would give channel 1 here too: it looks only for a listener on the adapter's own address, and the CAT bridge
 * listens on any address. RequireAuthentication: an encrypted link, so a paired device (BT_SECURITY_MEDIUM, as the
 * CAT bridge); RequireAuthorization: a device not trusted is the agent's to allow (only one that is paired) */
static void profile_register(void) {
    GVariantBuilder o;
    GVariant       *r;
    char            err[96];

    g_variant_builder_init(&o, G_VARIANT_TYPE("a{sv}"));
    g_variant_builder_add(&o, "{sv}", "Name", g_variant_new_string(TCI_BT_NAME));
    g_variant_builder_add(&o, "{sv}", "Role", g_variant_new_string("server"));
    g_variant_builder_add(&o, "{sv}", "Channel", g_variant_new_uint16(TCI_BT_CHANNEL));
    g_variant_builder_add(&o, "{sv}", "RequireAuthentication", g_variant_new_boolean(TRUE));
    g_variant_builder_add(&o, "{sv}", "RequireAuthorization", g_variant_new_boolean(TRUE));
    g_variant_builder_add(&o, "{sv}", "AutoConnect", g_variant_new_boolean(FALSE));
    r = call_on(A.conn, "/org/bluez", "org.bluez.ProfileManager1", "RegisterProfile",
                g_variant_new("(osa{sv})", TCI_PROFILE_PATH, TCI_BT_UUID, &o), NULL, CALL_TIMEOUT_MS,
                err, sizeof(err));
    if (r) {
        plog("tci: service registered, RFCOMM channel %d", TCI_BT_CHANNEL);
    } else if (strcmp(err, "org.bluez.Error.AlreadyExists") != 0) {
        plog("tci: service not registered (%s)", err[0] ? err : "no reply");
    }
    unref(r);
}

/* ---- The headset's buttons ------------------------------------------------ */

/* Runs on the agent thread. A key of the headset at addr ("": not known whose), for the GUI's next look */
static void key_push(bt_key_t key, const char *addr) {
    pthread_mutex_lock(&B.lock);
    if (B.n < BT_KEYS_MAX) {
        bt_key_event_t *e = &B.ev[B.n++];

        e->key = key;
        e->us  = g_get_monotonic_time();
        snprintf(e->addr, sizeof(e->addr), "%s", addr);
        e->who = GPOINTER_TO_INT(g_hash_table_lookup(K.who, addr));     /* not there: BT_WHO_UNKNOWN */
    } else {
        B.lost = true;
    }
    pthread_mutex_unlock(&B.lock);
}

/* Runs on the agent thread. Settings' Last press: every key pressed, whoever sent it and whatever it did */
static void key_heard(bt_heard_t heard) {
    pthread_mutex_lock(&B.lock);
    B.heard = heard;
    B.last  = time(NULL);
    pthread_mutex_unlock(&B.lock);
}

static const char PLAYER_XML[] =
    "<node>"
    " <interface name='org.mpris.MediaPlayer2.Player'>"
    "  <method name='Play'/>"
    "  <method name='Pause'/>"
    "  <method name='PlayPause'/>"
    "  <method name='Stop'/>"
    "  <method name='Next'/>"
    "  <method name='Previous'/>"
    " </interface>"
    "</node>";

/* Runs on the agent thread. Play, Pause, PlayPause and Stop are all the same press: a headset sends PLAY and PAUSE
 * in turns (F4OLI's Monster Blaster Micro, 13/12/2026), so which one tells nothing. Next and Previous are let be.
 * BlueZ does not say whose key it was; the monitor, where it is open, had it a moment before (avkey_ready) */
static void player_call(GDBusConnection *c, const gchar *sender, const gchar *obj, const gchar *iface,
                        const gchar *method, GVariant *params, GDBusMethodInvocation *inv, gpointer user) {
    if (strcmp(method, "Next") != 0 && strcmp(method, "Previous") != 0) {
        const char *who = g_get_monotonic_time() - K.play_us < G_USEC_PER_SEC ? K.play_addr : "";

        key_push(BT_KEY_PLAY, who);
        key_heard(BT_HEARD_PLAY);
        plog("button: %s %s", method, who);
    }
    g_dbus_method_invocation_return_value(inv, NULL);
}

static const GDBusInterfaceVTable player_vtable = { .method_call = player_call };

/* On the adapter in use, as that one changes. The properties BlueZ reads: it calls Play and Pause only on a player
 * that says it can play, pause and be controlled */
static void player_register(void) {
    static char     failed_on[32];
    char            path[32];
    char            err[96];
    GVariantBuilder o;
    GVariant       *r;

    char name[16];

    /* From sysfs, not adapter_path: that one follows the worker's refreshes, which come only with Settings >
     * Bluetooth open; at the start it still says hci0 with the dongle in use (hci1), whose BlueZ has the player */
    if (!bt_adapter_sys(name, sizeof(name), NULL)) {
        return;
    }
    snprintf(path, sizeof(path), "/org/bluez/%s", name);
    if (strcmp(path, A.player_on) == 0) {
        return;
    }
    if (A.player_on[0]) {
        unref(call_on(A.conn, A.player_on, "org.bluez.Media1", "UnregisterPlayer",
                      g_variant_new("(o)", PLAYER_PATH), NULL, CALL_TIMEOUT_MS, err, sizeof(err)));
        A.player_on[0] = 0;
    }
    g_variant_builder_init(&o, G_VARIANT_TYPE("a{sv}"));
    g_variant_builder_add(&o, "{sv}", "PlaybackStatus", g_variant_new_string("stopped"));
    g_variant_builder_add(&o, "{sv}", "Identity", g_variant_new_string("X6100"));
    g_variant_builder_add(&o, "{sv}", "CanPlay", g_variant_new_boolean(TRUE));
    g_variant_builder_add(&o, "{sv}", "CanPause", g_variant_new_boolean(TRUE));
    g_variant_builder_add(&o, "{sv}", "CanControl", g_variant_new_boolean(TRUE));
    r = call_on(A.conn, path, "org.bluez.Media1", "RegisterPlayer", g_variant_new("(oa{sv})", PLAYER_PATH, &o), NULL,
                CALL_TIMEOUT_MS, err, sizeof(err));
    if (r || strcmp(err, "org.bluez.Error.AlreadyExists") == 0) {
        snprintf(A.player_on, sizeof(A.player_on), "%s", path);
        failed_on[0] = 0;
        plog("button: player registered on %s", path);
    } else if (strcmp(path, failed_on) != 0) {    /* once per adapter: it is tried again every 30 s */
        plog("button: no player on %s (%s)", path, err[0] ? err : "no reply");
        snprintf(failed_on, sizeof(failed_on), "%s", path);
    }
    unref(r);
}

static void headset_look(const char *path);

/* Runs on the agent thread. The call button of a headset that is hands-free: PulseAudio tells it of a call as the link
 * is made, never dialled, and a press hangs that up (buildroot/pulseaudio, patch 0101) */
static void call_button(GDBusConnection *c, const gchar *sender, const gchar *path, const gchar *iface,
                        const gchar *signal, GVariant *params, gpointer user) {
    const char *cmd = "";
    char        addr[18];

    if (path_addr(path, addr, sizeof(addr))) {
        if (g_variant_is_of_type(params, G_VARIANT_TYPE("(s)"))) g_variant_get(params, "(&s)", &cmd);
        key_push(BT_KEY_CALL, addr);
        key_heard(BT_HEARD_CALL);
        plog("button: call (%s) %s", cmd, addr);
        if (!g_hash_table_contains(K.who, addr)) headset_look(path);
    }
}

static void avkey_close(const char *why) {
    if (K.fd >= 0) {
        close(K.fd);
        K.fd = -1;
        key_push(BT_KEY_PTT_GONE, "");      /* a PTT button held now is not heard coming up */
        plog("button: PTT keys no longer read (%s)", why);
    }
}

/* Runs on the agent thread. The remote control keys as they come over the air, two ways:
 * - a speaker-microphone's PTT button is its rewind, pressed as the button goes down and let go as it comes up (#526,
 *   bt_avkey.h). Its fast forward, which it does not send, is shown and keys nothing;
 * - any other device's fast forward and rewind, for Settings' switch: pressed only, fast forward to key and rewind to
 *   let go. A device not known yet (headset_seen) is one of these: its rewind lets go */
static gboolean avkey_ready(gint fd, GIOCondition cond, gpointer user) {
    uint8_t p[BT_AVKEY_LEN + 2];
    ssize_t n;

    while ((n = recv(fd, p, sizeof(p), 0)) > 0) {
        bt_avkey_t k;
        char       addr[18];
        bool       mic;

        if (!bt_avkey_parse(p, n, &k) || k.adapter != K.adapter) {
            continue;
        }
        bt_avkey_addr(k.adapter, k.handle, addr);
        mic = GPOINTER_TO_INT(g_hash_table_lookup(K.who, addr)) == BT_WHO_SPEAKER_MIC;
        if (mic && k.key == BT_AVKEY_REWIND) {
            key_push(k.released ? BT_KEY_PTT_UP : BT_KEY_PTT_DOWN, addr);
            if (!k.released) key_heard(BT_HEARD_REWIND);
            plog("button: PTT %s %s", k.released ? "let go (rewind released)" : "down (rewind pressed)", addr);
            continue;
        }
        if (k.released) {
            continue;
        }
        switch (k.key) {
        case BT_AVKEY_FORWARD:
        case BT_AVKEY_REWIND:
            if (!mic) key_push(k.key == BT_AVKEY_FORWARD ? BT_KEY_PTT_DOWN : BT_KEY_PTT_UP, addr);
            key_heard(k.key == BT_AVKEY_FORWARD ? BT_HEARD_FORWARD : BT_HEARD_REWIND);
            plog("button: %s %s", k.key == BT_AVKEY_FORWARD ? "fast forward" : "rewind", addr);
            break;
        case BT_AVKEY_PLAY:
        case BT_AVKEY_STOP:
        case BT_AVKEY_PAUSE:
            snprintf(K.play_addr, sizeof(K.play_addr), "%s", addr);
            K.play_us = g_get_monotonic_time();
            break;
        default:
            break;
        }
    }
    if (n < 0 && (errno == EAGAIN || errno == EINTR)) {
        return G_SOURCE_CONTINUE;
    }
    avkey_close(n < 0 ? strerror(errno) : "closed");
    return G_SOURCE_REMOVE;
}

/* The monitor open while a dongle is in use, for its keys alone: only there is a headset hands-free. Closed, the kernel
 * makes no copies of the packets */
static void avkey_follow(void) {
    static GSource *src;
    char            name[16];
    bool            dongle = false;
    bool            want   = bt_adapter_sys(name, sizeof(name), &dongle) && dongle;
    int             n      = want ? atoi(name + 3) : 0;

    if (K.fd >= 0 && want) {
        K.adapter = (uint16_t)n;
        return;
    }
    if (src) {
        g_source_destroy(src);
        g_source_unref(src);
        src = NULL;
    }
    if (!want) {
        avkey_close("no dongle in use");
        K.err = 0;
        return;
    }
    K.adapter = (uint16_t)n;
    K.fd      = bt_avkey_open();
    if (K.fd < 0) {
        int e = errno;

        if (K.err != e) plog("button: no PTT keys, the Bluetooth monitor: %s", strerror(e));
        K.err = e;
        return;
    }
    K.err = 0;
    src   = g_unix_fd_source_new(K.fd, G_IO_IN | G_IO_ERR | G_IO_HUP);
    g_source_set_callback(src, G_SOURCE_FUNC(avkey_ready), NULL, NULL);
    g_source_set_priority(src, G_PRIORITY_HIGH);    /* before BlueZ's call for the same key (player_call) */
    g_source_attach(src, A.ctx);
    plog("button: PTT keys read on %s", name);
}

int bt_dev_keys_take(bt_key_event_t *ev, int max, bool *lost) {
    int n;

    pthread_mutex_lock(&B.lock);
    n = MIN(B.n, max);
    memcpy(ev, B.ev, sizeof(ev[0]) * n);
    *lost  = B.lost || B.n > max;
    B.n    = 0;
    B.lost = false;
    pthread_mutex_unlock(&B.lock);
    return n;
}

time_t bt_dev_button_last(bt_heard_t *heard) {
    time_t t;

    pthread_mutex_lock(&B.lock);
    t      = B.last;
    *heard = B.heard;
    pthread_mutex_unlock(&B.lock);
    return t;
}

/* PulseAudio's name for a headset's mic (btaudio_mic_source), "bluez_source.AA_BB_CC_DD_EE_FF.handsfree_head_unit"
 * -> "AA:BB:CC:DD:EE:FF"; false for anything else */
static bool source_addr(const char *src, char *out, size_t out_sz) {
    static const char pre[] = "bluez_source.";
    const size_t      n = sizeof(pre) - 1;

    if (!src || out_sz < 18 || strncmp(src, pre, n) != 0) return false;
    snprintf(out, out_sz, "%.17s", src + n);
    for (char *p = out; *p; p++) {
        if (*p == '_') *p = ':';
    }
    return addr_ok(out) && (src[n + 17] == '.' || src[n + 17] == '\0');
}

bool bt_dev_mic(char *addr, size_t size) {
    char src[128];

    return btaudio_mic_source(src, sizeof(src)) && source_addr(src, addr, size);
}

/* ---- The music link that brings fast forward and rewind ---- */

/* Runs on the agent thread, as all of these: nothing here waits for an answer, a key or a lost link may come meanwhile */
static void ask(const char *path, const char *iface, const char *method, GVariant *args, const char *reply,
                GAsyncReadyCallback cb) {
    g_dbus_connection_call(A.conn, BLUEZ, path, iface, method, args, reply ? G_VARIANT_TYPE(reply) : NULL,
                           G_DBUS_CALL_FLAGS_NO_AUTO_START, CONN_TIMEOUT_MS, NULL, cb, g_strdup(path));
}

static void control_connected(GObject *o, GAsyncResult *res, gpointer path) {
    unref(g_dbus_connection_call_finish(G_DBUS_CONNECTION(o), res, NULL));
    K.asked = false;
    g_free(path);
}

static void sink_connected(GObject *o, GAsyncResult *res, gpointer path) {
    GError   *err = NULL;
    GVariant *r   = g_dbus_connection_call_finish(G_DBUS_CONNECTION(o), res, &err);

    if (r) {
        /* BlueZ opens the remote control's with it, unless the music link was up already */
        ask(path, "org.bluez.Device1", "ConnectProfile", g_variant_new("(s)", UUID_AVRCP), NULL, control_connected);
        g_variant_unref(r);
    } else {
        if (K.tries == 1) plog("button: %s: no music link for its PTT keys: %s", (char *)path, err->message);
        K.asked = false;
    }
    g_clear_error(&err);
    g_free(path);
}

/* The remote control's link of the headset in use (headset_seen): up, or its music link asked for, which brings it.
 * Every 5 s, from the fourth time in vain every 30 */
static void control_state(GObject *o, GAsyncResult *res, gpointer path) {
    GVariant *r   = g_dbus_connection_call_finish(G_DBUS_CONNECTION(o), res, NULL);
    gint64    now = g_get_monotonic_time();
    gboolean  up  = TRUE;       /* no such link at all: nothing to open */

    if (r) {
        GVariant *v;

        g_variant_get(r, "(v)", &v);
        if (g_variant_is_of_type(v, G_VARIANT_TYPE_BOOLEAN)) up = g_variant_get_boolean(v);
        g_variant_unref(v);
        g_variant_unref(r);
    }
    if (up) {
        K.tries = 0;
        K.next_us = 0;
    } else if (!K.asked && now >= K.next_us) {
        K.tries++;
        K.next_us = now + (K.tries < 4 ? HEADSET_TICK_S - 1 : AGENT_TICK_S) * G_USEC_PER_SEC;
        K.asked   = true;
        if (K.tries == 1) plog("button: %s: opening its music link for its PTT keys", (char *)path);
        ask(path, "org.bluez.Device1", "ConnectProfile", g_variant_new("(s)", UUID_A2DP_SINK), NULL, sink_connected);
    }
    g_free(path);
}

/* A device as BlueZ knows it: what its buttons may do without the switch (bt_who), and on to the remote control of the
 * one whose mic is in use, where its PTT keys come from: a speaker-microphone's rewind always, any other's fast forward
 * and rewind while PTT on fast-forward / rewind is on */
static void headset_seen(GObject *o, GAsyncResult *res, gpointer path) {
    static const char *const what[] = {"?", "a music speaker", "a headset", "a speaker-microphone"};
    GVariant                *r      = g_dbus_connection_call_finish(G_DBUS_CONNECTION(o), res, NULL);
    char                     addr[18], mic[18];

    if (r && path_addr(path, addr, sizeof(addr))) {
        GVariant   *props = g_variant_get_child_value(r, 0);
        const char *name  = "";
        guint32     cls   = 0;
        gboolean    on    = FALSE;

        g_variant_lookup(props, "Name", "&s", &name);
        g_variant_lookup(props, "Class", "u", &cls);
        g_variant_lookup(props, "Connected", "b", &on);
        if (on && props_audio(props)) {
            bt_who_t who = bt_who(name, cls, has_uuid(props, "0000110b"));

            if (GPOINTER_TO_INT(g_hash_table_lookup(K.who, addr)) != (int)who) {
                g_hash_table_replace(K.who, g_strdup(addr), GINT_TO_POINTER(who));
                plog("button: %s is %s", addr, what[who]);
            }
            if ((who == BT_WHO_SPEAKER_MIC || atomic_load(&ffrew_on)) && bt_dev_mic(mic, sizeof(mic)) &&
                bt_addr_same(addr, mic)) {
                if (!bt_addr_same(addr, K.mic)) {
                    snprintf(K.mic, sizeof(K.mic), "%s", addr);
                    K.tries   = 0;
                    K.next_us = 0;
                }
                ask(path, "org.freedesktop.DBus.Properties", "Get",
                    g_variant_new("(ss)", "org.bluez.MediaControl1", "Connected"), "(v)", control_state);
            }
        }
        g_variant_unref(props);
    }
    unref(r);
    g_free(path);
}

static void headset_look(const char *path) {
    ask(path, "org.freedesktop.DBus.Properties", "GetAll", g_variant_new("(s)", "org.bluez.Device1"), "(a{sv})",
        headset_seen);
}

/* The monitor as the adapter in use asks for, and the headset in use looked at: every 5 s, and as BlueZ appears */
static gboolean headset_tick(gpointer user) {
    char name[16], mic[18], path[64];
    bool dongle;

    avkey_follow();
    if (bt_dev_mic(mic, sizeof(mic)) && bt_adapter_sys(name, sizeof(name), &dongle) && dongle) {
        snprintf(path, sizeof(path), "/org/bluez/%s/dev_%s", name, mic);
        for (char *p = path; *p; p++) {
            if (*p == ':') *p = '_';
        }
        headset_look(path);
    }
    return G_SOURCE_CONTINUE;
}

/* ---- The headset's link ---- */

/* Runs on the agent thread. A device's link down (addr; NULL: all of them, bluetoothd gone): the watched headset's is
 * latched for the GUI, which lets go of its TX (screen_main.c, mic_tick_cb) */
static void link_down(const char *addr, const char *why) {
    bool hit;

    pthread_mutex_lock(&L.lock);
    hit = L.addr[0] && (!addr || g_ascii_strcasecmp(addr, L.addr) == 0);
    if (hit) L.lost = true;
    pthread_mutex_unlock(&L.lock);
    if (hit) plog("headset %s: link down (%s)", addr ? addr : "-", why);
}

/* Runs on the agent thread. BlueZ's news of a device: its Connected gone false (device.c, device_remove_connection:
 * whichever side disconnected, or the link lost), or the device gone from its objects (forgotten, its adapter pulled).
 * And of its remote control's link alone (MediaControl1): gone, its PTT button is not heard coming up. Either one there:
 * what the device is */
static void link_signal(GDBusConnection *c, const gchar *sender, const gchar *path, const gchar *iface,
                        const gchar *signal, GVariant *params, gpointer user) {
    char        addr[18];
    const char *obj = path;
    bool        down = false;

    if (g_variant_is_of_type(params, G_VARIANT_TYPE("(sa{sv}as)"))) {
        const char *on;
        GVariant   *props;
        gboolean    connected;

        g_variant_get(params, "(&s@a{sv}@as)", &on, &props, NULL);
        if (g_variant_lookup(props, "Connected", "b", &connected)) {
            if (connected) {
                headset_look(obj);
            } else if (strcmp(on, "org.bluez.Device1") == 0) {
                down = true;
            } else if (path_addr(obj, addr, sizeof(addr))) {
                key_push(BT_KEY_PTT_GONE, addr);
            }
        }
        g_variant_unref(props);
    } else if (g_variant_is_of_type(params, G_VARIANT_TYPE("(oas)"))) {
        GVariant     *ifaces;
        const gchar **v;

        g_variant_get(params, "(&o@as)", &obj, &ifaces);
        v = g_variant_get_strv(ifaces, NULL);
        down = g_strv_contains(v, "org.bluez.Device1");
        g_free(v);
        g_variant_unref(ifaces);
    }
    if (down && path_addr(obj, addr, sizeof(addr))) {
        link_down(addr, signal);
    }
}

/* Runs on the agent thread. bluetoothd gone: the headset's link with it */
static void bluez_vanished(GDBusConnection *c, const gchar *name, gpointer user) {
    link_down(NULL, "bluetoothd gone");
}

void bt_dev_link_watch(const char *src) {
    char addr[18] = "";

    if (src && !source_addr(src, addr, sizeof(addr))) {
        addr[0] = '\0';
        plog("headset %s: no address, its link not followed", src);
    }
    pthread_mutex_lock(&L.lock);
    snprintf(L.addr, sizeof(L.addr), "%s", addr);
    L.lost = false;
    pthread_mutex_unlock(&L.lock);
}

bool bt_dev_link_lost(void) {
    bool lost;

    pthread_mutex_lock(&L.lock);
    lost = L.lost;
    pthread_mutex_unlock(&L.lock);
    return lost;
}

static void bluez_appeared(GDBusConnection *c, const gchar *name, const gchar *owner, gpointer user) {
    agent_register();
    profile_register();
    A.player_on[0] = 0;     /* a new bluetoothd knows no player */
    player_register();
    headset_tick(NULL);
}

static void *agent_thread(void *arg) {
    GError        *err = NULL;
    GDBusNodeInfo *info, *pinfo;
    GSource       *tick;

    A.ctx = g_main_context_new();
    /* agent calls and the name watch are dispatched in this thread's context */
    g_main_context_push_thread_default(A.ctx);
    K.who = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);

    A.conn = bus_new();
    info = g_dbus_node_info_new_for_xml(AGENT_XML, &err);
    if (!A.conn || !info ||
        !g_dbus_connection_register_object(A.conn, AGENT_PATH, info->interfaces[0], &agent_vtable, NULL, NULL, &err)) {
        plog("agent: not started: %s", err ? err->message : "no D-Bus");
        g_clear_error(&err);
        return NULL;
    }
    /* TCI over Bluetooth: the object BlueZ hands the connections to (profile_register, at each bluez_appeared) */
    pinfo = g_dbus_node_info_new_for_xml(PROFILE_XML, &err);
    if (!pinfo || !g_dbus_connection_register_object(A.conn, TCI_PROFILE_PATH, pinfo->interfaces[0], &profile_vtable,
                                                     NULL, NULL, &err)) {
        plog("tci: no Bluetooth service: %s", err ? err->message : "?");
        g_clear_error(&err);
    }
    /* The headset's play/pause: the player BlueZ calls (player_register, at each bluez_appeared and agent_tick) */
    GDBusNodeInfo *plinfo = g_dbus_node_info_new_for_xml(PLAYER_XML, &err);

    if (!plinfo || !g_dbus_connection_register_object(A.conn, PLAYER_PATH, plinfo->interfaces[0], &player_vtable,
                                                      NULL, NULL, &err)) {
        plog("button: no player: %s", err ? err->message : "?");
        g_clear_error(&err);
    }
    /* ... and its call button, from PulseAudio */
    g_dbus_connection_signal_subscribe(A.conn, NULL, HEADSET_IFACE, "Button", NULL, NULL, G_DBUS_SIGNAL_FLAGS_NONE,
                                       call_button, NULL, NULL);
    /* The headset whose mic is on the air (bt_dev_link_watch): BlueZ's news of a device's link down */
    g_dbus_connection_signal_subscribe(A.conn, BLUEZ, "org.freedesktop.DBus.Properties", "PropertiesChanged", NULL,
                                       "org.bluez.Device1", G_DBUS_SIGNAL_FLAGS_NONE, link_signal, NULL, NULL);
    g_dbus_connection_signal_subscribe(A.conn, BLUEZ, "org.freedesktop.DBus.Properties", "PropertiesChanged", NULL,
                                       "org.bluez.MediaControl1", G_DBUS_SIGNAL_FLAGS_NONE, link_signal, NULL, NULL);
    g_dbus_connection_signal_subscribe(A.conn, BLUEZ, "org.freedesktop.DBus.ObjectManager", "InterfacesRemoved", "/",
                                       NULL, G_DBUS_SIGNAL_FLAGS_NONE, link_signal, NULL, NULL);
    /* (re)register with bluez every time bluetoothd appears; its going takes the headset's link with it */
    g_bus_watch_name_on_connection(A.conn, BLUEZ, G_BUS_NAME_WATCHER_FLAGS_NONE, bluez_appeared, bluez_vanished, NULL,
                                   NULL);
    tick = g_timeout_source_new_seconds(AGENT_TICK_S);
    g_source_set_callback(tick, agent_tick, NULL, NULL);
    g_source_attach(tick, A.ctx);
    tick = g_timeout_source_new_seconds(HEADSET_TICK_S);
    g_source_set_callback(tick, headset_tick, NULL, NULL);
    g_source_attach(tick, A.ctx);

    for (;;) {
        g_main_context_iteration(A.ctx, TRUE);
    }
    return NULL;
}

/* ---- Worker ------------------------------------------------------------ */

static void *worker(void *arg) {
    for (;;) {
        cmd_t cmd;
        char  addr[18];

        pthread_mutex_lock(&S.lock);
        while (S.cmd == CMD_NONE) {
            pthread_cond_wait(&S.cond, &S.lock);
        }
        cmd = S.cmd;
        S.cmd = CMD_NONE;
        S.busy = cmd != CMD_REFRESH && cmd != CMD_SCAN;
        S.scanning = cmd == CMD_SCAN;
        snprintf(addr, sizeof(addr), "%s", S.cmd_addr);
        pthread_mutex_unlock(&S.lock);

        switch (cmd) {
            case CMD_CONNECT:    do_connect(addr);    break;
            case CMD_DISCONNECT: do_disconnect(addr); break;
            case CMD_SCAN:       do_scan();           break;
            case CMD_FORGET:     do_forget(addr);     break;
            default:                                  break;
        }
        do_refresh();

        pthread_mutex_lock(&S.lock);
        S.busy = false;
        S.scanning = false;
        pthread_mutex_unlock(&S.lock);
    }
    return NULL;
}

static void post(cmd_t cmd, const char *addr) {
    if (addr && !addr_ok(addr)) return;
    pthread_mutex_lock(&S.lock);
    /* one slot: a refresh never overwrites a command not picked up yet, nor
     * piles up behind a scan */
    if (cmd != CMD_REFRESH || (S.cmd == CMD_NONE && !S.scanning)) {
        S.cmd = cmd;
        if (addr) snprintf(S.cmd_addr, sizeof(S.cmd_addr), "%s", addr);
        if (cmd != CMD_REFRESH) S.activity[0] = '\0';
        pthread_cond_signal(&S.cond);
    }
    pthread_mutex_unlock(&S.lock);
}

/* ------------------------------------------------------------------ */

void bt_dev_init(void) {
    pthread_t agent;

    bt_dev_dongle_set(dongle_conf());
    pthread_create(&S.thread, NULL, worker, NULL);
    pthread_detach(S.thread);
    pthread_create(&agent, NULL, agent_thread, NULL);
    pthread_detach(agent);
}

void bt_dev_refresh(void) {
    post(CMD_REFRESH, NULL);
}

int bt_dev_count(void) {
    int n;

    pthread_mutex_lock(&S.lock);
    n = S.count;
    pthread_mutex_unlock(&S.lock);
    return n;
}

bool bt_dev_get(int idx, bt_dev_t *out) {
    bool ok;

    pthread_mutex_lock(&S.lock);
    ok = idx >= 0 && idx < S.count;
    if (ok) *out = S.list[idx];
    pthread_mutex_unlock(&S.lock);
    return ok;
}

void bt_dev_connect(const char *addr) {
    post(CMD_CONNECT, addr);
}

void bt_dev_disconnect(const char *addr) {
    post(CMD_DISCONNECT, addr);
}

void bt_dev_forget(const char *addr) {
    post(CMD_FORGET, addr);
}

void bt_dev_scan(void) {
    post(CMD_SCAN, NULL);
}

bool bt_dev_scanning(void) {
    bool s;

    pthread_mutex_lock(&S.lock);
    s = S.scanning || S.cmd == CMD_SCAN;
    pthread_mutex_unlock(&S.lock);
    return s;
}

bool bt_dev_busy(void) {
    bool b;

    pthread_mutex_lock(&S.lock);
    b = S.busy || (S.cmd != CMD_NONE && S.cmd != CMD_REFRESH && S.cmd != CMD_SCAN);
    pthread_mutex_unlock(&S.lock);
    return b;
}

void bt_dev_activity(char *out, int size) {
    pthread_mutex_lock(&S.lock);
    snprintf(out, size, "%s", S.activity);
    pthread_mutex_unlock(&S.lock);
}

void bt_dev_adapter(bt_adapter_t *out) {
    pthread_mutex_lock(&S.lock);
    *out = S.adapter;
    pthread_mutex_unlock(&S.lock);
}
