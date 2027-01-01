/*
 * SPDX-License-Identifier: LGPL-2.1-or-later
 * Main screen receiver selection. Only the list persists. Index 0 is always the radio.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define SDR_MAX 32

typedef enum { SDR_KIWI, SDR_WEB888, SDR_UBER, SDR_OWRX, SDR_WEBSDR, SDR_KINDS } sdr_kind_t;
extern const char *const sdr_kind_name[SDR_KINDS];

typedef struct {
    sdr_kind_t kind;
    char name[32], url[256], password[128], call[32];
} sdr_entry_t;

void sdr_load(void);
int sdr_count(void);
bool sdr_configured(void);
const sdr_entry_t *sdr_entry(int index);
bool sdr_add(const sdr_entry_t *entry);
bool sdr_delete(int index);

int sdr_selected(void);
bool sdr_select(int index, int32_t initial_hz, const char *mode);
bool sdr_turn(int diff, int step);
int32_t sdr_frequency(void);
void sdr_tune(int32_t hz, const char *mode);
const char *sdr_mode(void);

/* One helper per connection. Only the GUI thread changes the selection or tunes. */
bool sdr_start(const sdr_entry_t *entry, int32_t hz, const char *mode);
void sdr_send(int32_t hz, const char *mode);
void sdr_stop(void);
typedef enum { SDR_CONNECTING, SDR_PLAYING, SDR_FAILED, SDR_REFUSED, SDR_OUTSIDE } sdr_status_t;
sdr_status_t sdr_status(void);
