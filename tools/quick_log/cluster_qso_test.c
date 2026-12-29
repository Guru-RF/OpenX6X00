/*
 * SPDX-License-Identifier: LGPL-2.1-or-later
 *
 * Real cluster store, dial lookup and Quick Log entry point. Capture the Field Ops
 * handoff and format it as ADIF without writing a day log or sending a notification.
 */
#include "cfg/cfg_api.h"
#include "cluster/client.h"
#include "cw_field.h"
#include "dialog_field.h"
#include "field/flog.h"
#include "radio.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

static int32_t dial_hz;
static int freq_param;
ComputedParamInt *cfg_fg_freq = (ComputedParamInt *)&freq_param;
ComputedParamInt *cfg_cur_mode;
int32_t cparam_i_get(const ComputedParamInt *p) {
    return p == cfg_fg_freq ? dial_hz : radio_mode_usb;
}

bool radio_sat(radio_sat_t *s) {    /* not on QO-100 (#394) */
    (void)s;
    return false;
}

static char handoff[16], record[1024];

bool dialog_field_qso_log_ref(const char *text, const char *their_ref) {
    assert(!strcmp(text, "T0DX|59|59|||||"));
    field_qso_t q = {.t = 0, .freq_hz = dial_hz, .call = "T0DX", .mode = "SSB", .rst_s = "59", .rst_r = "59"};
    field_station_t st = {.call = "T0LOG"};
    snprintf(handoff, sizeof(handoff), "%s", their_ref);
    if (field_ref_prog(their_ref)) snprintf(q.their_ref, sizeof(q.their_ref), "%s", their_ref);
    field_adif_record(record, sizeof(record), &q, &st);
    return true;
}

static void feed(int khz, const char *comment, time_t when) {
    char line[160], stamp[8];
    strftime(stamp, sizeof(stamp), "%H%M", gmtime(&when));
    snprintf(line, sizeof(line), "DX de T0RX: %d.0 T0DX %s %sZ", khz, comment, stamp);
    cluster_client_feed_line(line);
}

int main(void) {
    /* The older dual-program park stays visible under either setting. The newer spot
     * is 2 kHz away (a second store entry), with the voice dial in range of both. */
    static const struct {
        int dial;
        const char *comment, *ref, *adif;
    } tests[] = {
        {14200, "RX cutoff-2400 Hz", "", "<eor>"},
        {14210, "RX cutoff-2400 Hz US-1234 WWFF", "US-1234", "<SIG:4>POTA <SIG_INFO:7>US-1234 <POTA_REF:7>US-1234 <eor>"},
        {14220, "US-1234 RX cutoff-2400 Hz WWFF", "US-1234", "<SIG:4>POTA <SIG_INFO:7>US-1234 <POTA_REF:7>US-1234 <eor>"},
        {14230, "DLFF-10001 I/LO-123 WWFF", "I/LO-123", "<SOTA_REF:8>I/LO-123 <eor>"},
        {14240, "3D2FF-0001 US-1234 WWFF", "US-1234", "<SIG:4>POTA <SIG_INFO:7>US-1234 <POTA_REF:7>US-1234 <eor>"},
        {14250, "ONFF-0123", "ONFF-0123", "<SIG:4>WWFF <SIG_INFO:9>ONFF-0123 <eor>"},
        {14260, NULL, "US-1234", "<SIG:4>POTA <SIG_INFO:7>US-1234 <POTA_REF:7>US-1234 <eor>"},
    };
    time_t now = time(NULL);
    char unrestricted[sizeof(tests)/sizeof(tests[0])][sizeof(record)];
    int bad = 0;
    for (size_t i = 0; i < sizeof(tests)/sizeof(tests[0]); ++i)
        if (tests[i].comment) feed(tests[i].dial, tests[i].comment, now);
    feed(14259, "US-1234 WWFF", now - 60);
    feed(14261, "RX cutoff-2400 Hz", now);

    for (int selected = 0; selected <= 1; ++selected) {
        FILE *conf = fopen(CLUSTER_CONF ".tmp", "w");
        assert(conf);
        if (selected) fputs("filter_activity=WWFF\n", conf);
        assert(fclose(conf) == 0 && rename(CLUSTER_CONF ".tmp", CLUSTER_CONF) == 0);
#ifdef CLUSTER_ACT_WWFF
        assert(cluster_filter()->activity == (selected ? CLUSTER_ACT_WWFF : 0));
#endif
        for (size_t i = 0; i < sizeof(tests)/sizeof(tests[0]); ++i) {
            dial_hz = tests[i].dial * 1000;
            record[0] = 0;
            cw_field_log_qso("T0DX 59 59");
            const char *sig = strstr(record, "<SIG:");
            if (!sig) sig = strstr(record, "<SOTA_REF:");
            if (!sig) sig = strstr(record, "<eor>");
            if (!sig || strcmp(handoff, tests[i].ref) || strncmp(sig, tests[i].adif, strlen(tests[i].adif))) bad++;
            if (!selected) strcpy(unrestricted[i], record);
            else if (strcmp(unrestricted[i], record)) bad++;
            printf("selection=%d dial=%d ref=[%s] %s", selected, tests[i].dial, handoff, record);
        }
    }
    remove(CLUSTER_CONF);
    printf("Quick Log handoff and ADIF: %d failures\n", bad);
    return bad != 0;
}
