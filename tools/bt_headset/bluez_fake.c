/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - BlueZ for the headset test: a dbus-daemon of the test's own (never the PC's bus or its Bluetooth), on it
 *  org.bluez with a USB dongle's adapter (hci1) and three devices as bluetoothd 5.65 shows them, PulseAudio's signal of
 *  the call button, and the kernel's Bluetooth sockets: the monitor is one end of a socket pair, on which the kernel runs
 *  the very filter bt_avkey.h attaches.
 *
 *  bus_settle() is the test's measure of "nothing came of it": the GUI's side answers a call only after all it was sent
 *  before, so what the test sent has been dealt with.
 */

#include "headset_fakes.h"

#include "bt_avkey.h"
#include "tci_server.h"

#include <gio/gio.h>

#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <time.h>
#include <unistd.h>

#if __has_include(<bluetooth/hci.h>)
#include <bluetooth/bluetooth.h>
#include <bluetooth/hci.h>
/* bt_avkey.h's own copies against BlueZ's */
_Static_assert(BT_AF == AF_BLUETOOTH && BT_PROTO_HCI == BTPROTO_HCI, "the socket's family and protocol");
_Static_assert(BT_CHANNEL_RAW == HCI_CHANNEL_RAW && BT_CHANNEL_MONITOR == HCI_CHANNEL_MONITOR, "its channels");
_Static_assert(BT_DEV_NONE == HCI_DEV_NONE && BT_LINK_ACL == ACL_LINK && BT_GETCONNLIST == HCIGETCONNLIST, "constants");
_Static_assert(sizeof(struct bt_avkey_sockaddr) == sizeof(struct sockaddr_hci), "the address");
_Static_assert(sizeof(struct bt_avkey_conn) == sizeof(struct hci_conn_info), "a link");
_Static_assert(offsetof(struct bt_avkey_conn, addr) == offsetof(struct hci_conn_info, bdaddr), "a link's address");
_Static_assert(offsetof(struct bt_avkey_conn, type) == offsetof(struct hci_conn_info, type), "a link's type");
#endif

const char *const dev_addr[DEVS] = {
    [MIC] = "AA:BB:CC:DD:EE:01", [HEADSET] = "AA:BB:CC:DD:EE:02", [SPEAKER] = "11:22:33:44:55:66",
};

#define ADAPTER "/org/bluez/hci1"

bool bluez_sink_brings_control = true, bluez_sink_refused, air_denied;

typedef struct {
    const char *name, *path;
    guint32     cls;
    const char *uuids[4];
    bool        connected, control;
} device_t;

static device_t dev[DEVS] = {
    [MIC] = {"KST_vHMIC010", ADAPTER "/dev_AA_BB_CC_DD_EE_01", 0x240414,
             {"0000110b-0000-1000-8000-00805f9b34fb", "0000110e-0000-1000-8000-00805f9b34fb",
              "0000111e-0000-1000-8000-00805f9b34fb"}, false, false},
    [HEADSET] = {"Headset", ADAPTER "/dev_AA_BB_CC_DD_EE_02", 0x240404,
                 {"0000110b-0000-1000-8000-00805f9b34fb", "0000111e-0000-1000-8000-00805f9b34fb"}, false, false},
    [SPEAKER] = {"Music speaker", ADAPTER "/dev_11_22_33_44_55_66", 0x240414,
                 {"0000110b-0000-1000-8000-00805f9b34fb", "0000111e-0000-1000-8000-00805f9b34fb"}, false, false},
};

/* ---- The clock ---- */

static _Atomic int64_t skipped;

int64_t clock_us(void) {
    struct timespec ts;

    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000000 + ts.tv_nsec / 1000 + skipped;
}

void clock_skip(double s) {
    skipped += (int64_t)(s * 1e6);
}

gint64 __wrap_g_get_monotonic_time(void) {
    return clock_us();
}

/* ---- The files bt_dev.c has outside BOARD_DATA, and the helpers it would run ---- */

FILE *__real_fopen(const char *path, const char *mode);

FILE *__wrap_fopen(const char *path, const char *mode) {
    if (strcmp(path, "/tmp/bt_pair.log") == 0) path = RUN_DIR "/bt_pair.log";
    if (strcmp(path, "/tmp/btcat-pairing") == 0) path = RUN_DIR "/btcat-pairing";
    if (strcmp(path, "/etc/default/btcat") == 0) path = RUN_DIR "/btcat";
    return __real_fopen(path, mode);
}

int __wrap_system(const char *cmd) {
    (void)cmd;
    return 0;
}

/* The logging programs' service over Bluetooth, not of this test */
void tci_server_bt_take(int fd, const char *addr) {
    (void)addr;
    close(fd);
}

void tci_server_bt_drop(const char *addr) {
    (void)addr;
}

/* ---- The bus ---- */

static GMainContext    *ctx;
static GDBusConnection *conn;       /* bluetoothd's */
static GDBusConnection *pulse;      /* PulseAudio's */

static void die(const char *what, GError *err) {
    fprintf(stderr, "%s: %s\n", what, err ? err->message : "?");
    exit(1);
}

static GDBusConnection *bus_connect(void) {
    GError          *err = NULL;
    GDBusConnection *c   = g_dbus_connection_new_for_address_sync(getenv("DBUS_SYSTEM_BUS_ADDRESS"),
        G_DBUS_CONNECTION_FLAGS_AUTHENTICATION_CLIENT | G_DBUS_CONNECTION_FLAGS_MESSAGE_BUS_CONNECTION, NULL, NULL, &err);

    if (!c) die("the test's bus", err);
    return c;
}

/* On an abstract socket, so that it leaves no file; gone with the test. Signals are for all to send and to get, as in the
 * radio's own system.conf */
void bus_start(void) {
    char  address[256];
    int   out[2];
    pid_t pid;
    FILE *f = fopen(RUN_DIR "/bus.conf", "w");

    if (!f || pipe(out) != 0) die("bus.conf", NULL);
    fprintf(f, "<busconfig><type>system</type><listen>unix:abstract=openx6x00-bt-headset-%d</listen><auth>EXTERNAL</auth>"
               "<policy context=\"default\"><allow user=\"*\"/><allow own=\"*\"/><allow send_type=\"method_call\"/>"
               "<allow send_type=\"signal\"/><allow send_type=\"method_return\"/><allow send_type=\"error\"/>"
               "<allow receive_type=\"method_call\"/><allow receive_type=\"signal\"/>"
               "<allow receive_type=\"method_return\"/><allow receive_type=\"error\"/></policy></busconfig>\n", getpid());
    fclose(f);
    pid = fork();
    if (pid == 0) {
        char fd[32];

        prctl(PR_SET_PDEATHSIG, SIGKILL);
        close(out[0]);
        snprintf(fd, sizeof(fd), "--print-address=%d", out[1]);
        execlp("dbus-daemon", "dbus-daemon", "--config-file=" RUN_DIR "/bus.conf", "--nofork", "--nopidfile", fd, NULL);
        _exit(127);
    }
    close(out[1]);
    f = fdopen(out[0], "r");
    if (pid < 0 || !f || !fgets(address, sizeof(address), f)) die("dbus-daemon", NULL);
    address[strcspn(address, "\n")] = '\0';
    fclose(f);
    setenv("DBUS_SYSTEM_BUS_ADDRESS", address, 1);
}

/* ---- bluetoothd ---- */

static GMutex lock;
static char   player_path[64], player_owner[64];

typedef struct {
    int  dev;
    char uuid[40];
} asked_t;

static asked_t asked[64];
static int     n_asked;

static const char XML[] =
    "<node>"
    " <interface name='org.freedesktop.DBus.ObjectManager'>"
    "  <method name='GetManagedObjects'><arg type='a{oa{sa{sv}}}' direction='out'/></method>"
    " </interface>"
    " <interface name='org.bluez.AgentManager1'>"
    "  <method name='RegisterAgent'><arg type='o' direction='in'/><arg type='s' direction='in'/></method>"
    "  <method name='UnregisterAgent'><arg type='o' direction='in'/></method>"
    "  <method name='RequestDefaultAgent'><arg type='o' direction='in'/></method>"
    " </interface>"
    " <interface name='org.bluez.ProfileManager1'>"
    "  <method name='RegisterProfile'><arg type='o' direction='in'/><arg type='s' direction='in'/>"
    "   <arg type='a{sv}' direction='in'/></method>"
    " </interface>"
    " <interface name='org.bluez.Adapter1'>"
    "  <property name='Address' type='s' access='read'/><property name='Powered' type='b' access='read'/>"
    "  <property name='Discoverable' type='b' access='read'/><property name='Pairable' type='b' access='read'/>"
    " </interface>"
    " <interface name='org.bluez.Media1'>"
    "  <method name='RegisterPlayer'><arg type='o' direction='in'/><arg type='a{sv}' direction='in'/></method>"
    "  <method name='UnregisterPlayer'><arg type='o' direction='in'/></method>"
    " </interface>"
    " <interface name='org.bluez.Device1'>"
    "  <method name='ConnectProfile'><arg type='s' direction='in'/></method>"
    "  <property name='Address' type='s' access='read'/><property name='Name' type='s' access='read'/>"
    "  <property name='Alias' type='s' access='read'/><property name='Class' type='u' access='read'/>"
    "  <property name='UUIDs' type='as' access='read'/><property name='Paired' type='b' access='read'/>"
    "  <property name='Connected' type='b' access='read'/>"
    " </interface>"
    " <interface name='org.bluez.MediaControl1'>"
    "  <property name='Connected' type='b' access='read'/>"
    " </interface>"
    "</node>";

static device_t *dev_at(const char *path) {
    for (int i = 0; i < DEVS; i++) {
        if (strcmp(path, dev[i].path) == 0) return &dev[i];
    }
    return NULL;
}

static GVariant *device_prop(const device_t *d, const char *prop) {
    if (strcmp(prop, "Address") == 0) return g_variant_new_string(dev_addr[d - dev]);
    if (strcmp(prop, "Name") == 0 || strcmp(prop, "Alias") == 0) return g_variant_new_string(d->name);
    if (strcmp(prop, "Class") == 0) return g_variant_new_uint32(d->cls);
    if (strcmp(prop, "UUIDs") == 0) return g_variant_new_strv(d->uuids, -1);
    if (strcmp(prop, "Paired") == 0) return g_variant_new_boolean(TRUE);
    if (strcmp(prop, "Connected") == 0) return g_variant_new_boolean(d->connected);
    return NULL;
}

static GVariant *get_property(GDBusConnection *c, const gchar *sender, const gchar *path, const gchar *iface,
                              const gchar *prop, GError **err, gpointer user) {
    device_t *d = dev_at(path);
    GVariant *v = NULL;

    (void)c; (void)sender; (void)err; (void)user;
    g_mutex_lock(&lock);
    if (!d) {
        v = strcmp(prop, "Address") == 0 ? g_variant_new_string("00:1A:7D:DA:71:13") :
                                           g_variant_new_boolean(strcmp(prop, "Powered") == 0);
    } else if (strcmp(iface, "org.bluez.MediaControl1") == 0) {
        v = g_variant_new_boolean(d->control);
    } else {
        v = device_prop(d, prop);
    }
    g_mutex_unlock(&lock);
    return v;
}

static void changed(const char *path, const char *iface, bool on) {
    GVariantBuilder p;

    g_variant_builder_init(&p, G_VARIANT_TYPE("a{sv}"));
    g_variant_builder_add(&p, "{sv}", "Connected", g_variant_new_boolean(on));
    g_dbus_connection_emit_signal(conn, NULL, path, "org.freedesktop.DBus.Properties", "PropertiesChanged",
                                  g_variant_new("(sa{sv}as)", iface, &p, NULL), NULL);
}

static void control_set(device_t *d, bool on) {
    g_mutex_lock(&lock);
    d->control = on;
    g_mutex_unlock(&lock);
    changed(d->path, "org.bluez.MediaControl1", on);
}

static GVariant *managed_objects(void) {
    GVariantBuilder all;

    g_variant_builder_init(&all, G_VARIANT_TYPE("a{oa{sa{sv}}}"));
    g_variant_builder_open(&all, G_VARIANT_TYPE("{oa{sa{sv}}}"));
    g_variant_builder_add(&all, "o", ADAPTER);
    g_variant_builder_add_parsed(&all, "{'org.bluez.Adapter1': {'Powered': <true>}}");
    g_variant_builder_close(&all);
    g_mutex_lock(&lock);
    for (int i = 0; i < DEVS; i++) {
        static const char *const props[] = {"Address", "Name", "Alias", "Class", "UUIDs", "Paired", "Connected"};
        GVariantBuilder p;

        g_variant_builder_init(&p, G_VARIANT_TYPE("a{sv}"));
        for (size_t k = 0; k < G_N_ELEMENTS(props); k++) {
            g_variant_builder_add(&p, "{sv}", props[k], device_prop(&dev[i], props[k]));
        }
        g_variant_builder_open(&all, G_VARIANT_TYPE("{oa{sa{sv}}}"));
        g_variant_builder_add(&all, "o", dev[i].path);
        g_variant_builder_open(&all, G_VARIANT_TYPE("a{sa{sv}}"));
        g_variant_builder_add(&all, "{sa{sv}}", "org.bluez.Device1", &p);
        g_variant_builder_close(&all);
        g_variant_builder_close(&all);
    }
    g_mutex_unlock(&lock);
    return g_variant_new("(a{oa{sa{sv}}})", &all);
}

static void method(GDBusConnection *c, const gchar *sender, const gchar *path, const gchar *iface, const gchar *name,
                   GVariant *params, GDBusMethodInvocation *inv, gpointer user) {
    device_t *d = dev_at(path);

    (void)c; (void)iface; (void)user;
    if (strcmp(name, "GetManagedObjects") == 0) {
        g_dbus_method_invocation_return_value(inv, managed_objects());
        return;
    }
    if (strcmp(name, "RegisterPlayer") == 0) {
        const char *p;

        g_variant_get(params, "(&oa{sv})", &p, NULL);
        g_mutex_lock(&lock);
        snprintf(player_path, sizeof(player_path), "%s", p);
        snprintf(player_owner, sizeof(player_owner), "%s", sender);
        g_mutex_unlock(&lock);
    }
    if (d && strcmp(name, "ConnectProfile") == 0) {
        const char *uuid;
        bool        sink;

        g_variant_get(params, "(&s)", &uuid);
        sink = strncmp(uuid, "0000110b", 8) == 0;
        g_mutex_lock(&lock);
        if (n_asked < (int)G_N_ELEMENTS(asked)) {
            asked[n_asked].dev = d - dev;
            snprintf(asked[n_asked++].uuid, sizeof(asked[0].uuid), "%s", uuid);
        }
        g_mutex_unlock(&lock);
        if (sink && bluez_sink_refused) {
            g_dbus_method_invocation_return_dbus_error(inv, "org.bluez.Error.Failed", "br-connection-refused");
            return;
        }
        g_dbus_method_invocation_return_value(inv, NULL);
        if (!sink || bluez_sink_brings_control) control_set(d, true);
        return;
    }
    g_dbus_method_invocation_return_value(inv, NULL);
}

static const GDBusInterfaceVTable vtable = {.method_call = method, .get_property = get_property};
static guint                      registered[16];
static int                        n_registered;

static void object(GDBusNodeInfo *info, const char *path, const char *iface) {
    GError *err = NULL;
    guint   id  = g_dbus_connection_register_object(conn, path, g_dbus_node_info_lookup_interface(info, iface), &vtable,
                                                    NULL, NULL, &err);

    if (!id) die(iface, err);
    registered[n_registered++] = id;
}

static gpointer bluez_thread(gpointer loop) {
    g_main_context_push_thread_default(ctx);
    g_main_loop_run(loop);
    return NULL;
}

static bool on_bus(const char *method_name) {
    GVariant *r = g_dbus_connection_call_sync(conn, "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus",
                                              method_name, strcmp(method_name, "RequestName") == 0 ?
                                              g_variant_new("(su)", "org.bluez", 0) : g_variant_new("(s)", "org.bluez"),
                                              NULL, G_DBUS_CALL_FLAGS_NONE, 5000, NULL, NULL);

    if (r) g_variant_unref(r);
    return r != NULL;
}

void bluez_start(void) {
    static bool    once;
    static const char *const on_adapter[] = {"org.bluez.Adapter1", "org.bluez.Media1"};
    GError        *err = NULL;
    GDBusNodeInfo *info;

    if (!once) {
        once  = true;
        ctx   = g_main_context_new();
        pulse = bus_connect();
        conn  = bus_connect();
        info  = g_dbus_node_info_new_for_xml(XML, &err);
        if (!info) die("the stand-in's interfaces", err);
        /* what is registered now is called on the context that is the thread's default */
        g_main_context_push_thread_default(ctx);
        object(info, "/", "org.freedesktop.DBus.ObjectManager");
        object(info, "/org/bluez", "org.bluez.AgentManager1");
        object(info, "/org/bluez", "org.bluez.ProfileManager1");
        for (size_t i = 0; i < G_N_ELEMENTS(on_adapter); i++) object(info, ADAPTER, on_adapter[i]);
        for (int i = 0; i < DEVS; i++) {
            object(info, dev[i].path, "org.bluez.Device1");
            object(info, dev[i].path, "org.bluez.MediaControl1");
        }
        g_main_context_pop_thread_default(ctx);
        g_thread_new("bluez", bluez_thread, g_main_loop_new(ctx, FALSE));
    }
    if (!on_bus("RequestName")) die("org.bluez", NULL);
}

void bluez_stop(void) {
    g_mutex_lock(&lock);
    player_path[0] = '\0';
    g_mutex_unlock(&lock);
    if (!on_bus("ReleaseName")) die("org.bluez", NULL);
}

void bluez_connected(int i, bool on) {
    g_mutex_lock(&lock);
    dev[i].connected = on;
    if (!on) dev[i].control = false;
    g_mutex_unlock(&lock);
    changed(dev[i].path, "org.bluez.Device1", on);
}

void bluez_control(int i, bool on) {
    control_set(&dev[i], on);
}

void bluez_removed(int i) {
    static const char *const ifaces[] = {"org.freedesktop.DBus.Properties", "org.bluez.Device1", "org.bluez.MediaControl1",
                                         NULL};

    g_mutex_lock(&lock);
    dev[i].connected = dev[i].control = false;
    g_mutex_unlock(&lock);
    g_dbus_connection_emit_signal(conn, NULL, "/", "org.freedesktop.DBus.ObjectManager", "InterfacesRemoved",
                                  g_variant_new("(o^as)", dev[i].path, ifaces), NULL);
}

bool bluez_player(void) {
    bool there;

    g_mutex_lock(&lock);
    there = player_path[0];
    g_mutex_unlock(&lock);
    return there;
}

void bluez_play(const char *name) {
    GError   *err = NULL;
    GVariant *r   = g_dbus_connection_call_sync(conn, player_owner, player_path, "org.mpris.MediaPlayer2.Player", name, NULL,
                                                NULL, G_DBUS_CALL_FLAGS_NONE, 5000, NULL, &err);

    if (!r) die("the media player", err);
    g_variant_unref(r);
}

void bus_settle(void) {
    char owner[64];

    g_mutex_lock(&lock);
    snprintf(owner, sizeof(owner), "%s", player_owner);
    g_mutex_unlock(&lock);
    /* from both: what one of them sent may be under way still as the other is answered */
    for (int i = 0; owner[0] && i < 2; i++) {
        GVariant *r = g_dbus_connection_call_sync(i ? pulse : conn, owner, "/org/x6100/bt_button",
                                                  "org.mpris.MediaPlayer2.Player", "Next", NULL, NULL, G_DBUS_CALL_FLAGS_NONE,
                                                  5000, NULL, NULL);

        if (r) g_variant_unref(r);
    }
}

int bluez_asked(int i, const char *uuid) {
    int n = 0;

    g_mutex_lock(&lock);
    for (int k = 0; k < n_asked; k++) n += asked[k].dev == i && strncmp(asked[k].uuid, uuid, strlen(uuid)) == 0;
    g_mutex_unlock(&lock);
    return n;
}

void bluez_asked_clear(void) {
    g_mutex_lock(&lock);
    n_asked = 0;
    g_mutex_unlock(&lock);
}

void pulse_button(int i, const char *cmd) {
    g_dbus_connection_emit_signal(pulse, NULL, dev[i].path, "org.openx6x00.Headset1", "Button", g_variant_new("(s)", cmd),
                                  NULL);
}

/* ---- The kernel ---- */

int __real_socket(int domain, int type, int protocol);
int __real_bind(int fd, const struct sockaddr *a, socklen_t n);
int __real_ioctl(int fd, unsigned long req, void *arg);

static _Atomic int air = -1;        /* the kernel's end of the monitor */
static int         last_pair[2] = {-1, -1};

int __wrap_socket(int domain, int type, int protocol) {
    if (domain != BT_AF) return __real_socket(domain, type, protocol);
    if ((type & 0xf) != SOCK_RAW || protocol != BT_PROTO_HCI) {
        errno = EPROTONOSUPPORT;
        return -1;
    }
    /* One of a pair for each: the monitor's other end is kept as it is bound to its channel */
    if (last_pair[1] >= 0) close(last_pair[1]);
    if (socketpair(AF_UNIX, SOCK_SEQPACKET | (type & ~0xf), 0, last_pair) != 0) return -1;
    return last_pair[0];
}

int __wrap_bind(int fd, const struct sockaddr *a, socklen_t n) {
    const struct bt_avkey_sockaddr *h = (const struct bt_avkey_sockaddr *)a;

    if (a->sa_family != BT_AF) return __real_bind(fd, a, n);
    if (air_denied) {
        errno = EPERM;
        return -1;
    }
    if (h->channel != BT_CHANNEL_MONITOR || h->dev != BT_DEV_NONE || n != sizeof(*h) || fd != last_pair[0]) {
        errno = EINVAL;
        return -1;
    }
    if (air >= 0) close(air);
    air          = last_pair[1];
    last_pair[1] = -1;
    return 0;
}

/* The links of hci1: the handle is 0x40 more than the device's place. hci2, another dongle, has the same handles */
int __wrap_ioctl(int fd, unsigned long req, ...) {
    struct {
        uint16_t             dev, n;
        struct bt_avkey_conn c[];
    }      *l;
    va_list ap;
    void   *arg;

    va_start(ap, req);
    arg = va_arg(ap, void *);
    va_end(ap);
    if (req != BT_GETCONNLIST) return __real_ioctl(fd, req, arg);
    l = arg;
    if (l->dev != 1 && l->dev != 2) {
        errno = ENODEV;
        return -1;
    }
    if (l->n > DEVS) l->n = DEVS;
    for (int i = 0; i < l->n; i++) {
        unsigned a[6];

        sscanf(dev_addr[i], "%x:%x:%x:%x:%x:%x", &a[5], &a[4], &a[3], &a[2], &a[1], &a[0]);
        for (int k = 0; k < 6; k++) l->c[i].addr[k] = (uint8_t)a[k];
        l->c[i].handle = (uint16_t)(0x40 + i);
        l->c[i].type   = BT_LINK_ACL;
    }
    return 0;
}

/* A key of another adapter: it passes the filter, the GUI lets it be, and it cannot be sent with the GUI's end closed */
int air_open(void) {
    static const uint8_t p[BT_AVKEY_LEN] = {5, 0, 9, 0, 16, 0, 0x40, 0x20, 12, 0, 8, 0, 0x41, 0, 0x10, 0x11, 0x0e,
                                            0x00, 0x48, 0x7c, BT_AVKEY_FORWARD, 0};

    return air >= 0 && send(air, p, sizeof(p), MSG_NOSIGNAL) == sizeof(p);
}

void air_close(void) {
    int fd = air;

    air = -1;
    if (fd >= 0) close(fd);
}

void air_raw(const uint8_t *p, int n) {
    if (air >= 0 && send(air, p, n, MSG_NOSIGNAL) != n) perror("the monitor");
}

static void air_key_state(int i, uint8_t key) {
    /* the monitor's header, HCI's (the packet's start, automatically flushable), L2CAP's, AVCTP's, the AV/C frame */
    uint8_t p[BT_AVKEY_LEN] = {5, 0, 1, 0, 16, 0, (uint8_t)(0x40 + i), 0x20, 12, 0, 8, 0, 0x41, 0, 0x10, 0x11, 0x0e,
                               0x00, 0x48, 0x7c, key, 0};

    air_raw(p, sizeof(p));
}

void air_press(int i, uint8_t key) {
    air_key_state(i, key);
}

void air_let_go(int i, uint8_t key) {
    air_key_state(i, (uint8_t)(key | 0x80));
}

void air_key(int i, uint8_t key) {
    air_press(i, key);
    air_let_go(i, key);
}
