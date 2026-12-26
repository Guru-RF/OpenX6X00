/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - PulseAudio for the headset test: the client calls audio.c makes for a headset's mic on the air, against
 *  one source (the headset's, hands-free) that comes, goes, is suspended and is muted as the test says. What it does then
 *  is PulseAudio 16.1's: a stream on a source that goes ends (PA_STREAM_DONT_MOVE), one on a suspended source stays
 *  READY and is told so.
 */

#include "headset_fakes.h"

#include "audio.h"
#include "cfg/cfg_api.h"

#include <pulse/pulseaudio.h>
#include <pulse/rtclock.h>

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

bool pulse_deaf;

static struct {
    char       name[80];
    bool       there;
    pa_volume_t volume;
} source;

typedef struct {
    bool                 used, record, suspended;
    char                 dev[80];
    pa_stream_state_t    state;
    pa_stream_notify_cb_t state_cb, suspended_cb;
    void                *state_user, *suspended_user;
} model_t;

static model_t streams[8];

/* ---- The test's side ---- */

const char *pulse_recording(void) {
    for (size_t i = 0; i < sizeof(streams) / sizeof(streams[0]); i++) {
        if (streams[i].used && streams[i].record && streams[i].state == PA_STREAM_READY) return streams[i].dev;
    }
    return "";
}

void pulse_volume(int percent) {
    source.volume = (pa_volume_t)((uint64_t)PA_VOLUME_NORM * percent / 100);
}

void pulse_source(int dev, bool there) {
    if (there) {
        snprintf(source.name, sizeof(source.name), "bluez_source.%s.handsfree_head_unit", dev_addr[dev]);
        for (char *p = source.name; *p; p++) {
            if (*p == ':') *p = '_';
        }
        source.volume = PA_VOLUME_NORM;
    }
    source.there = there;
    for (size_t i = 0; !there && i < sizeof(streams) / sizeof(streams[0]); i++) {
        model_t *m = &streams[i];

        if (m->used && m->record && m->state == PA_STREAM_READY) {
            m->state = PA_STREAM_FAILED;
            if (m->state_cb) m->state_cb((pa_stream *)m, m->state_user);
        }
    }
}

void pulse_suspend(void) {
    for (size_t i = 0; i < sizeof(streams) / sizeof(streams[0]); i++) {
        model_t *m = &streams[i];

        if (m->used && m->record) {
            m->suspended = true;
            if (m->suspended_cb) m->suspended_cb((pa_stream *)m, m->suspended_user);
        }
    }
}

/* ---- The client's calls ---- */

pa_stream *pa_stream_new(pa_context *c, const char *name, const pa_sample_spec *ss, const pa_channel_map *map) {
    (void)c; (void)name; (void)ss; (void)map;
    for (size_t i = 0; i < sizeof(streams) / sizeof(streams[0]); i++) {
        if (!streams[i].used) {
            memset(&streams[i], 0, sizeof(streams[i]));
            streams[i].used = true;
            return (pa_stream *)&streams[i];
        }
    }
    return NULL;
}

int pa_stream_connect_playback(pa_stream *s, const char *dev, const pa_buffer_attr *attr, pa_stream_flags_t flags,
                               const pa_cvolume *volume, pa_stream *sync_stream) {
    (void)dev; (void)attr; (void)flags; (void)volume; (void)sync_stream;
    ((model_t *)s)->state = PA_STREAM_READY;
    return 0;
}

int pa_stream_connect_record(pa_stream *s, const char *dev, const pa_buffer_attr *attr, pa_stream_flags_t flags) {
    model_t *m = (model_t *)s;

    (void)attr;
    if (!dev || strncmp(dev, "bluez_source.", 13) != 0) {   /* the receiver's audio, not of this test */
        m->state = PA_STREAM_READY;
        return 0;
    }
    snprintf(m->dev, sizeof(m->dev), "%s", dev);
    m->record = true;
    m->state  = source.there && strcmp(dev, source.name) == 0 && (flags & PA_STREAM_DONT_MOVE) ? PA_STREAM_READY :
                                                                                                PA_STREAM_FAILED;
    return 0;
}

int pa_stream_disconnect(pa_stream *s) {
    ((model_t *)s)->state = PA_STREAM_TERMINATED;
    return 0;
}

void pa_stream_unref(pa_stream *s) {
    ((model_t *)s)->used = false;
}

pa_stream_state_t pa_stream_get_state(const pa_stream *s) {
    return ((const model_t *)s)->state;
}

int pa_stream_is_suspended(const pa_stream *s) {
    return ((const model_t *)s)->suspended;
}

void pa_stream_set_state_callback(pa_stream *s, pa_stream_notify_cb_t cb, void *userdata) {
    ((model_t *)s)->state_cb   = cb;
    ((model_t *)s)->state_user = userdata;
}

void pa_stream_set_suspended_callback(pa_stream *s, pa_stream_notify_cb_t cb, void *userdata) {
    ((model_t *)s)->suspended_cb   = cb;
    ((model_t *)s)->suspended_user = userdata;
}

void pa_stream_set_read_callback(pa_stream *s, pa_stream_request_cb_t cb, void *userdata) {
    (void)s; (void)cb; (void)userdata;
}

int pa_stream_peek(pa_stream *s, const void **data, size_t *nbytes) {
    (void)s;
    *data   = NULL;
    *nbytes = 0;
    return 0;
}

int pa_stream_drop(pa_stream *s) {
    (void)s;
    return 0;
}

size_t pa_stream_writable_size(const pa_stream *s) {
    (void)s;
    return 0;
}

int pa_stream_begin_write(pa_stream *s, void **data, size_t *nbytes) {
    (void)s; (void)nbytes;
    *data = NULL;
    return -1;
}

int pa_stream_write(pa_stream *s, const void *data, size_t nbytes, pa_free_cb_t free_cb, int64_t offset,
                    pa_seek_mode_t seek) {
    (void)s; (void)data; (void)nbytes; (void)free_cb; (void)offset; (void)seek;
    return 0;
}

/* One question at a time: its answer comes at the next wait, or never while the server is deaf */
static struct {
    pa_operation_state_t state;
    pa_source_info_cb_t  cb;
    void                *user;
    char                 name[80];
} op;

static struct {
    pa_time_event_cb_t cb;
    void              *user;
    bool               set;
} limit;

pa_operation *pa_context_get_source_info_by_name(pa_context *c, const char *name, pa_source_info_cb_t cb, void *user) {
    (void)c;
    op.state = PA_OPERATION_RUNNING;
    op.cb    = cb;
    op.user  = user;
    snprintf(op.name, sizeof(op.name), "%s", name);
    return (pa_operation *)&op;
}

pa_operation_state_t pa_operation_get_state(const pa_operation *o) {
    (void)o;
    return op.state;
}

void pa_operation_cancel(pa_operation *o) {
    (void)o;
    if (op.state == PA_OPERATION_RUNNING) op.state = PA_OPERATION_CANCELLED;
}

void pa_operation_unref(pa_operation *o) {
    (void)o;
}

pa_time_event *pa_context_rttime_new(const pa_context *c, pa_usec_t usec, pa_time_event_cb_t cb, void *userdata) {
    (void)c; (void)usec;
    limit.cb   = cb;
    limit.user = userdata;
    limit.set  = true;
    return (pa_time_event *)&limit;
}

static void time_free(pa_time_event *e) {
    (void)e;
    limit.set = false;
}

static pa_mainloop_api api = {.time_free = time_free};

pa_usec_t pa_rtclock_now(void) {
    return (pa_usec_t)clock_us();
}

size_t pa_usec_to_bytes(pa_usec_t t, const pa_sample_spec *spec) {
    return (size_t)(t * spec->rate / PA_USEC_PER_SEC) * spec->channels * 2;
}

pa_volume_t pa_cvolume_max(const pa_cvolume *a) {
    return a->values[0];
}

void pa_threaded_mainloop_wait(pa_threaded_mainloop *m) {
    (void)m;
    if (op.state != PA_OPERATION_RUNNING || pulse_deaf) {
        if (limit.set) limit.cb(&api, (pa_time_event *)&limit, NULL, limit.user);
        return;
    }
    if (source.there && strcmp(op.name, source.name) == 0) {
        pa_source_info i = {.name = source.name, .volume = {.channels = 1, .values = {source.volume}}};

        op.cb(NULL, &i, 0, op.user);
    }
    op.state = PA_OPERATION_DONE;
    op.cb(NULL, NULL, source.there ? 1 : -1, op.user);
}

static int loop, context;

pa_threaded_mainloop *pa_threaded_mainloop_new(void) {
    return (pa_threaded_mainloop *)&loop;
}

int pa_threaded_mainloop_start(pa_threaded_mainloop *m) {
    (void)m;
    return 0;
}

pa_mainloop_api *pa_threaded_mainloop_get_api(pa_threaded_mainloop *m) {
    (void)m;
    return &api;
}

void pa_threaded_mainloop_lock(pa_threaded_mainloop *m) {
    (void)m;
}

void pa_threaded_mainloop_unlock(pa_threaded_mainloop *m) {
    (void)m;
}

void pa_threaded_mainloop_signal(pa_threaded_mainloop *m, int wait_for_accept) {
    (void)m; (void)wait_for_accept;
}

pa_context *pa_context_new(pa_mainloop_api *a, const char *name) {
    (void)a; (void)name;
    return (pa_context *)&context;
}

void pa_context_unref(pa_context *c) {
    (void)c;
}

void pa_context_set_state_callback(pa_context *c, pa_context_notify_cb_t cb, void *userdata) {
    (void)c; (void)cb; (void)userdata;
}

int pa_context_connect(pa_context *c, const char *server, pa_context_flags_t flags, const pa_spawn_api *spawn) {
    (void)c; (void)server; (void)flags; (void)spawn;
    return 0;
}

pa_context_state_t pa_context_get_state(const pa_context *c) {
    (void)c;
    return PA_CONTEXT_READY;
}

int pa_context_errno(const pa_context *c) {
    (void)c;
    return 0;
}

const char *pa_strerror(int error) {
    (void)error;
    return "";
}

/* ---- What else audio.c reaches ---- */

ParamInt *cfg_bt_mic_gain, *cfg_bt_mic_agc, *cfg_bt_mic_agc_t, *cfg_bt_mic_eq, *cfg_bt_mic_eq_bass, *cfg_bt_mic_eq_mid,
    *cfg_bt_mic_eq_treble, *cfg_bt_mic_eq_overs;

int32_t param_i_get(const ParamInt *p) {
    (void)p;
    return 0;
}

/* Never the PC's own mixer */
int __wrap_snd_mixer_open(void **mixer, int mode) {
    (void)mode;
    *mixer = NULL;
    return -19;     /* ENODEV */
}

void dsp_put_audio_samples(size_t nsamples, int16_t *samples) {
    (void)nsamples; (void)samples;
}

void _lv_log_add(int8_t level, const char *file, int line, const char *func, const char *format, ...) {
    (void)level; (void)file; (void)line; (void)func; (void)format;
}
