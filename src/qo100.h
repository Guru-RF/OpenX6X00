/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - QO-100 (#394): the satellite's frequencies and the converters' IFs. The radio, its VFOs and everything
 *  that tunes them stay on the RX converter's IF, an int32_t as every frequency of the radio; the satellite's own
 *  (10489.745 MHz) do not fit one and are 64 bits, for the screen and the log only. No LVGL and no settings here: the
 *  host test takes it as it is (tools/radio_wr12/qo100_test.c). The settings, and what the base gets: radio.c
 *
 *  Copyright (c) 2026 RF.Guru
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define QO100_NAME      "QO-100"                /* the log's SAT_NAME */

/* The narrowband transponder: 500 kHz, what goes up on 2400.000 MHz comes down on 10489.500 */
#define QO100_UP_HZ     INT64_C(2400000000)
#define QO100_DOWN_HZ   INT64_C(10489500000)
#define QO100_WIDTH_HZ  500000

/* The dial counts as on the satellite this far below and above the transponder: the numbers on the screen do not
 * change under the knob at its edges. TX is on the transponder only (qo100_tx_if) */
#define QO100_AROUND_HZ 1000000

typedef struct {
    bool    on;
    int32_t rx_if;      /* the RX converter gives 10489.500 MHz here */
    int32_t tx_if;      /* the TX converter sends this up on 2400.000 MHz */
} qo100_t;

/* On, and a dial at rx_hz is on the satellite. Here for src/cfg/, which its host tests link without qo100.c */
static inline bool qo100_here(const qo100_t *q, int32_t rx_hz) {
    int64_t up = (int64_t)rx_hz - q->rx_if;

    return q->on && up >= -QO100_AROUND_HZ && up <= QO100_WIDTH_HZ + QO100_AROUND_HZ;
}

/* The converters have two IFs: the radio transmits elsewhere than on its dial */
static inline bool qo100_two_ifs(const qo100_t *q) {
    return q->rx_if != q->tx_if;
}

/* What comes down where a VFO at vfo_hz listens, and what goes up when it transmits: both VFOs are on the RX IF */
int64_t qo100_down(const qo100_t *q, int32_t vfo_hz);
int64_t qo100_up(const qo100_t *q, int32_t vfo_hz);

/* The TX converter's IF for a VFO at vfo_hz: what the radio transmits on. 0: that is off the transponder, no IF */
int32_t qo100_tx_if(const qo100_t *q, int32_t vfo_hz);

/* Where a satellite frequency typed in, up or down, is on the dial; 0: neither, or outside what qo100_here takes */
int32_t qo100_dial(const qo100_t *q, int64_t sat_hz);

/* "10489.745.000", with `dot` before the Hz as the frequency strip has it */
char *qo100_text(int64_t hz, const char *dot, char *buf, size_t size);

#ifdef __cplusplus
}
#endif
