/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - host test of buildroot/pulseaudio's patches in PulseAudio 16.1's own hands-free backend
 *  (src/modules/bluetooth/backend-native.c, included here as it is with them): a headset at the end of a socket pair, as
 *  BlueZ hands its RFCOMM link over. What the radio answers it, that it is told of a call once the link is made and the
 *  call never ends, and that each press of its call button, which hangs that call up, is a D-Bus signal (#526). The rest
 *  of PulseAudio is stood in for; a call this file does not expect traps (the Makefile).
 */

#include "backend-native.c"

#include "hfp_test.h"

#include <fcntl.h>
#include <stdio.h>
#include <string.h>

#define DEVICE  "/org/bluez/hci1/dev_AA_BB_CC_DD_EE_01"
#define CIND    "+CIND: (\"service\",(0-1)),(\"call\",(0-1)),(\"callsetup\",(0-3)),(\"callheld\",(0-2))"
#define L(text) "\r\n" text "\r\n"      /* one line to the headset */
#define CALL    L("+CIEV: 1,1") L("+CIEV: 2,1")

int checks, failed;

void check_(bool ok, const char *what, int line) {
    checks++;
    if (!ok) {
        failed++;
        printf("FAIL %s (line %d)\n", what, line);
    }
}

/* ---- PulseAudio's, as far as the backend goes ---- */

static struct {
    bool              put, unlinked;    /* the hands-free profile is there; gone */
    bool              msbc;             /* module-bluetooth-discover's enable_msbc */
    int               volume_told[2];   /* the sink's, the source's */
    pa_io_event_cb_t  io;
    void             *io_user;
    int               io_fd;
} pulse;

static char signals[8][160];
static int  n_signals;

dbus_bool_t dbus_connection_send(DBusConnection *c, DBusMessage *m, dbus_uint32_t *serial) {
    const char *arg = "?";

    (void)c; (void)serial;
    if (dbus_message_get_type(m) != DBUS_MESSAGE_TYPE_SIGNAL) return TRUE;
    dbus_message_get_args(m, NULL, DBUS_TYPE_STRING, &arg, DBUS_TYPE_INVALID);
    snprintf(signals[n_signals++ % 8], sizeof(signals[0]), "%s %s.%s(%s) %s%s", dbus_message_get_path(m),
             dbus_message_get_interface(m), dbus_message_get_member(m), dbus_message_get_signature(m), arg,
             dbus_message_get_destination(m) ? " to one only" : "");
    return TRUE;
}

DBusConnection *pa_dbus_connection_get(pa_dbus_connection *c) {
    return (DBusConnection *)c;
}

static pa_bluetooth_adapter   adapter = {.address = "00:1A:7D:DA:71:13"};
static pa_bluetooth_device    device  = {.adapter = &adapter, .path = DEVICE, .enable_hfp_hf = true};
static pa_bluetooth_transport transport;
static struct hfp_config      config;
static const pa_bt_codec      msbc = {.name = "mSBC"}, cvsd = {.name = "CVSD"};
static pa_hook                hooks[PA_BLUETOOTH_HOOK_MAX];

pa_bluetooth_device *pa_bluetooth_discovery_get_device_by_path(pa_bluetooth_discovery *y, const char *path) {
    (void)y;
    return strcmp(path, DEVICE) == 0 ? &device : NULL;
}

bool pa_bluetooth_discovery_get_enable_msbc(pa_bluetooth_discovery *y) {
    (void)y;
    return pulse.msbc;
}

pa_hook *pa_bluetooth_discovery_hook(pa_bluetooth_discovery *y, pa_bluetooth_hook_t hook) {
    (void)y;
    return &hooks[hook];
}

pa_hook_result_t pa_hook_fire(pa_hook *h, void *data) {
    if (data == &transport && h == &hooks[PA_BLUETOOTH_HOOK_TRANSPORT_SINK_VOLUME_CHANGED]) pulse.volume_told[0]++;
    if (data == &transport && h == &hooks[PA_BLUETOOTH_HOOK_TRANSPORT_SOURCE_VOLUME_CHANGED]) pulse.volume_told[1]++;
    return PA_HOOK_OK;
}

const pa_bt_codec *pa_bluetooth_get_hf_codec(const char *name) {
    return strcmp(name, "mSBC") == 0 ? &msbc : &cvsd;
}

pa_bluetooth_transport *pa_bluetooth_transport_new(pa_bluetooth_device *d, const char *owner, const char *path,
                                                   pa_bluetooth_profile_t p, const uint8_t *conf, size_t size) {
    (void)owner; (void)path; (void)conf;
    memset(&transport, 0, sizeof(transport));
    memset(&config, 0, sizeof(config));
    transport.device        = d;
    transport.profile       = p;
    transport.source_volume = transport.sink_volume = PA_VOLUME_INVALID;
    if (size) transport.config = &config;
    return &transport;
}

void pa_bluetooth_transport_reconfigure(pa_bluetooth_transport *t, const pa_bt_codec *codec,
                                        pa_bluetooth_transport_write_cb write_cb,
                                        pa_bluetooth_transport_setsockopt_cb setsockopt_cb) {
    (void)write_cb; (void)setsockopt_cb;
    t->bt_codec = codec;
}

void pa_bluetooth_transport_put(pa_bluetooth_transport *t) {
    (void)t;
    pulse.put = true;
}

void pa_bluetooth_transport_unlink(pa_bluetooth_transport *t) {
    (void)t;
    pulse.unlinked = true;
}

void pa_bluetooth_transport_free(pa_bluetooth_transport *t) {
    t->destroy(t);
}

void pa_bluetooth_device_deregister_battery(pa_bluetooth_device *d) {
    (void)d;
}

const char *pa_bluetooth_profile_to_string(pa_bluetooth_profile_t p) {
    (void)p;
    return "";
}

static pa_io_event *io_new(pa_mainloop_api *a, int fd, pa_io_event_flags_t events, pa_io_event_cb_t cb, void *user) {
    (void)a; (void)events;
    pulse.io      = cb;
    pulse.io_user = user;
    pulse.io_fd   = fd;
    return (pa_io_event *)&pulse;
}

static void io_free(pa_io_event *e) {
    (void)e;
    pulse.io = NULL;
}

static pa_mainloop_api      api  = {.io_new = io_new, .io_free = io_free};
static pa_core              core = {.mainloop = &api};
static pa_bluetooth_backend backend;

/* Never the PC's own Bluetooth: no socket for the headset's audio, which is not of this test */
int __wrap_socket(int domain, int type, int protocol) {
    (void)domain; (void)type; (void)protocol;
    errno = EAFNOSUPPORT;
    return -1;
}

/* ---- The headset ---- */

static int  headset = -1;
static char heard[2048];

/* BlueZ's NewConnection, on the profile given; the headset's end is ours */
static void connects(const char *profile) {
    DBusMessage    *m = dbus_message_new_method_call("org.pulseaudio", profile, BLUEZ_PROFILE_INTERFACE, "NewConnection");
    DBusMessageIter i, d;
    const char     *path = DEVICE;
    int             pair[2];

    if (!m || socketpair(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0, pair) != 0) abort();
    dbus_message_set_serial(m, 1);
    dbus_message_set_sender(m, ":1.7");
    dbus_message_iter_init_append(m, &i);
    dbus_message_iter_append_basic(&i, DBUS_TYPE_OBJECT_PATH, &path);
    dbus_message_iter_append_basic(&i, DBUS_TYPE_UNIX_FD, &pair[0]);
    dbus_message_iter_open_container(&i, DBUS_TYPE_ARRAY, "{sv}", &d);
    dbus_message_iter_close_container(&i, &d);
    close(pair[0]);
    if (headset >= 0) close(headset);
    headset       = pair[1];
    pulse         = (__typeof__(pulse)){.msbc = pulse.msbc};
    n_signals     = 0;
    backend.core  = &core;
    dbus_message_unref(profile_new_connection(NULL, m, &backend));
    dbus_message_unref(m);
}

/* The headset sends text, all in one read of the radio's; what it is answered */
static const char *says(const char *text) {
    ssize_t n;

    if (write(headset, text, strlen(text)) != (ssize_t)strlen(text)) abort();
    if (pulse.io) pulse.io(&api, (pa_io_event *)&pulse, pulse.io_fd, PA_IO_EVENT_INPUT, pulse.io_user);
    n = read(headset, heard, sizeof(heard) - 1);
    heard[n > 0 ? n : 0] = '\0';
    return heard;
}

#define answered(text, answer) check_(strcmp(says(text), answer) == 0, #text " is answered " #answer, __LINE__)

/* The start of every hands-free link, up to the headset asking for the news of a call */
static void negotiates(const char *codecs) {
    connects(HFP_AG_PROFILE);
    answered("AT+BRSF=191\r", L("+BRSF: 1600") L("OK"));
    if (codecs) answered(codecs, L("OK"));
    answered("AT+CIND=?\r", L(CIND) L("OK"));
    answered("AT+CIND?\r", L("+CIND: 0,0,0,0") L("OK"));
}

static void test_call(void) {
    /* Wideband: mSBC, 16 kHz */
    negotiates("AT+BAC=1,2\r");
    answered("AT+CMER=3,0,0,1\r", L("OK") L("+BCS:2"));
    answered("AT+CHLD=?\r", L("OK"));
    answered("AT+CHUP\r", L("OK"));
    check(!pulse.put && !n_signals && !config.call, "the codec not agreed on yet: no call, no button");
    answered("AT+BCS=2\r", L("OK") CALL);
    check(pulse.put && transport.bt_codec == &msbc, "the profile is there, in mSBC");
    answered("AT+VGS=9\r", L("OK"));
    answered("AT+CMEE=1\r", L("OK"));
    answered("AT+CIND?\r", L("+CIND: 1,1,0,0") L("OK"));
    answered("AT+CLCC\r", L("+CLCC: 1,0,0,0,0") L("OK"));
    check(!n_signals, "none of it is the button");

    /* The button, over and over: OK, and no word that the call ended */
    for (int i = 1; i <= 3; i++) {
        answered("AT+CHUP\r", L("OK"));
        check(n_signals == i && strcmp(signals[i - 1], DEVICE " org.openx6x00.Headset1.Button(s) AT+CHUP") == 0,
              "a signal from the headset's object, for all, with the command");
    }
    answered("ATA\r", L("OK"));
    check(n_signals == 4 && strcmp(signals[3], DEVICE " org.openx6x00.Headset1.Button(s) ATA") == 0, "answering, too");
    answered("AT+CHUP\rAT+VGS=8\rAT+CHUP\r", L("OK") L("OK") L("OK"));
    check(n_signals == 6, "two presses in one read: two signals");
    answered("AT+CHUP\r\n", L("OK"));
    check(n_signals == 7, "the command ended with a line feed too");

    /* A BHM-79 ends each command with two carriage returns, and lets go with three commands (#708). In one read, or
     * the second return in the next one: each command is answered once, and the press is not lost */
    answered("AT+XEVENT=PTT_DOWN\r\r", L("OK"));
    answered("AT+BLDN\r\r", L("OK"));
    answered("AT+XEVENT=PTT_UP\r\rAT+XEVENT=BLE\r\rAT+CHUP\r\r", L("OK") L("OK") L("OK"));
    check(n_signals == 8, "the press at the end of the read");
    answered("AT+CHUP\r", L("OK"));
    answered("\r", "");
    answered("\rAT+CHUP\r", L("OK"));
    answered("\r\nAT+CHUP\r\n", L("OK"));
    check(n_signals == 11, "one signal a press");

    /* What is no press: redial, voice dial, a dialled number, the music's own */
    answered("AT+BLDN\r", L("OK"));
    answered("AT+BVRA=1\r", L("OK"));
    answered("ATD123;\r", L("OK"));
    answered("AT+CKPD=200\r", L("OK"));
    check(n_signals == 11, "no signal");

    /* It asks again for another codec while the call is on: not told of a second one */
    answered("AT+BAC=1\r", L("OK"));
    answered("AT+BCS=1\r", L("OK"));
    check(transport.bt_codec == &cvsd, "8 kHz from then on");

    /* The next link has its own call */
    pulse.io(&api, (pa_io_event *)&pulse, pulse.io_fd, PA_IO_EVENT_HANGUP, pulse.io_user);
    check(pulse.unlinked && !pulse.io, "the link gone: the profile with it");
    negotiates("AT+BAC=1,2\r");
    answered("AT+CMER=3,0,0,1\r", L("OK") L("+BCS:2"));
    answered("AT+BCS=2\r", L("OK") CALL);
    answered("AT+CHUP\r", L("OK"));
    check(n_signals == 1, "connected again: the button works again");
}

static void test_codecs(void) {
    /* Narrowband alone: CVSD, 8 kHz */
    negotiates("AT+BAC=1\r");
    answered("AT+CMER=3,0,0,1\r", L("OK") L("+BCS:1"));
    answered("AT+BCS=1\r", L("OK") CALL);
    check(pulse.put && transport.bt_codec == &cvsd, "a headset without mSBC: 8 kHz");

    /* A headset that knows no codecs to choose from (before hands-free 1.6) */
    negotiates(NULL);
    answered("AT+CMER=3,0,0,1\r", L("OK") CALL);
    check(pulse.put && transport.bt_codec == &cvsd, "an old headset: 8 kHz");
    answered("AT+CHUP\r", L("OK"));
    check(n_signals == 1, "... its button too");

    pulse.msbc = false;
    negotiates("AT+BAC=1,2\r");
    answered("AT+CMER=3,0,0,1\r", L("OK") L("+BCS:1"));
    answered("AT+BCS=1\r", L("OK") CALL);
    pulse.msbc = true;

    /* Two commands in one read, the second ends the negotiation (patch 0100) */
    negotiates("AT+BAC=1,2\r");
    answered("AT+CMER=3,0,0,1\r", L("OK") L("+BCS:2"));
    answered("AT+CHLD=?\rAT+BCS=2\r", L("OK") L("OK") CALL);
    check(pulse.put && transport.bt_codec == &msbc, "both taken");
}

/* Muted at the headset: a gain of 0 for its mic */
static void test_muted(void) {
    negotiates("AT+BAC=1,2\r");
    answered("AT+CMER=3,0,0,1\r", L("OK") L("+BCS:2"));
    answered("AT+BCS=2\r", L("OK") CALL);
    check(transport.source_volume == PA_VOLUME_INVALID, "nothing said of its mic yet");
    answered("AT+VGM=0\r", L("OK"));
    check(transport.source_volume == PA_VOLUME_MUTED && pulse.volume_told[1] == 1, "muted: the source's volume is 0");
    answered("AT+VGM=1\r", L("OK"));
    check(transport.source_volume != PA_VOLUME_MUTED && pulse.volume_told[1] == 2, "the softest gain is not muted");
    answered("AT+VGM=15\r", L("OK"));
    check(transport.source_volume == PA_VOLUME_NORM && pulse.volume_told[1] == 3, "in full");
    answered("AT+VGS=0\r", L("OK"));
    check(transport.source_volume == PA_VOLUME_NORM && pulse.volume_told[0] == 1, "its earpiece at 0 is not its mic");
}

/* The headset profile (HSP), for a device without hands-free, has no calls: as it was */
static void test_hsp(void) {
    device.enable_hfp_hf = false;
    connects(HSP_AG_PROFILE);
    device.enable_hfp_hf = true;
    check(pulse.put, "there at once");
    answered("AT+CHUP\r", L("ERROR"));
    answered("AT+CKPD=200\r", L("OK"));
    check(!n_signals, "no call, and no signal");
}

int main(void) {
    pulse.msbc = true;
    test_call();
    test_codecs();
    test_muted();
    test_hsp();
    test_source();
    printf("hfp (PulseAudio with our patches): %d checks, %d failed\n", checks, failed);
    return failed ? 1 : 0;
}
