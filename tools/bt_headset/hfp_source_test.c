/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - the volume a headset's mic starts with in PulseAudio (module-bluez5-device.c's add_source, included here as
 *  it is with buildroot/pulseaudio's patches): what the headset said of its gain, 0 while it is muted there, else in full.
 *  Set, so module-device-restore gives it none from another time: it did, and a headset switched off while muted was
 *  told to stay so at its next start.
 */

#include "module-bluez5-device.c"

#include "hfp_test.h"

static struct {
    bool        set;
    pa_volume_t volume;
    int         channels;
} start;

pa_source_new_data *pa_source_new_data_init(pa_source_new_data *data) {
    memset(data, 0, sizeof(*data));
    return data;
}

void pa_source_new_data_set_sample_spec(pa_source_new_data *data, const pa_sample_spec *spec) {
    data->sample_spec = *spec;
}

void pa_source_new_data_set_volume(pa_source_new_data *data, const pa_cvolume *volume) {
    (void)data;
    start.set      = true;
    start.volume   = volume->values[0];
    start.channels = volume->channels;
}

void pa_source_new_data_done(pa_source_new_data *data) {
    (void)data;
}

pa_source *pa_source_new(pa_core *core, pa_source_new_data *data, pa_source_flags_t flags) {
    static pa_core   c;
    static pa_source s = {.core = &c};

    (void)core; (void)data; (void)flags;
    return &s;
}

void pa_source_set_set_volume_callback(pa_source *s, pa_source_cb_t cb) {
    (void)s; (void)cb;
}

int pa_proplist_sets(pa_proplist *p, const char *key, const char *value) {
    (void)p; (void)key; (void)value;
    return 0;
}

bool pa_bluetooth_profile_is_a2dp(pa_bluetooth_profile_t profile) {
    return profile == PA_BLUETOOTH_PROFILE_A2DP_SINK || profile == PA_BLUETOOTH_PROFILE_A2DP_SOURCE;
}

pa_cvolume *pa_cvolume_set(pa_cvolume *a, unsigned channels, pa_volume_t v) {
    a->channels = channels;
    for (unsigned i = 0; i < channels; i++) a->values[i] = v;
    return a;
}

static bool any_type(const char *type) {
    (void)type;
    return true;
}

/* The card's ports: one */
void *pa_hashmap_get(const pa_hashmap *h, const void *key) {
    static pa_device_port port = {.parent.check_type = any_type};

    (void)h; (void)key;
    return &port;
}

int pa_hashmap_put(pa_hashmap *h, void *key, void *value) {
    (void)h; (void)key; (void)value;
    return 0;
}

pa_object *pa_object_ref(pa_object *o) {
    return o;
}

static pa_volume_t starts(pa_bluetooth_profile_t profile, pa_volume_t said) {
    static pa_bluetooth_device    device = {.address = "AA_BB_CC_DD_EE_01"};
    static pa_bluetooth_transport transport;
    static pa_card                card;
    static struct userdata        u;

    memset(&u, 0, sizeof(u));
    memset(&start, 0, sizeof(start));
    transport.device              = &device;
    transport.source_volume       = said;
    u.device                      = &device;
    u.transport                   = &transport;
    u.transport_acquired          = true;
    u.profile                     = profile;
    u.card                        = &card;
    u.input_port_name             = "headset-input";
    u.decoder_sample_spec         = (pa_sample_spec){.format = PA_SAMPLE_S16LE, .channels = 1, .rate = 16000};
    check(add_source(&u) == 0 && u.source, "the source is there");
    return start.volume;
}

void test_source(void) {
    check(starts(PA_BLUETOOTH_PROFILE_HFP_HF, PA_VOLUME_INVALID) == PA_VOLUME_NORM && start.set && start.channels == 1,
          "a headset that said nothing of its mic: in full, not what was kept");
    check(starts(PA_BLUETOOTH_PROFILE_HFP_HF, PA_VOLUME_MUTED) == PA_VOLUME_MUTED && start.set, "muted as it connects: 0");
    check(starts(PA_BLUETOOTH_PROFILE_HFP_HF, PA_VOLUME_NORM / 2) == PA_VOLUME_NORM / 2 && start.set, "its own gain");
    starts(PA_BLUETOOTH_PROFILE_A2DP_SOURCE, PA_VOLUME_INVALID);
    check(!start.set, "a phone's music: as it was");
}
