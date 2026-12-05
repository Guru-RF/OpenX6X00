/* SPDX-License-Identifier: LGPL-2.1-or-later */
#pragma once
#include "lvgl/lvgl.h"
#include <string.h>

/* tiny_ttf caches bitmaps, but still walks CFF outlines for every metrics query.
 * LVGL asks for those metrics repeatedly while measuring and laying out labels.
 * Each script font below has one immutable size and lives as long as its file.
 * Keep a bounded, four-way cache of exact (letter, next letter) results: kerning,
 * missing glyphs and control characters retain the underlying font's behavior.
 * Access, like the underlying tiny_ttf bitmap cache, is on the GUI thread. */
#define SCRIPT_METRICS_SETS 256
#define SCRIPT_METRICS_WAYS 4

typedef struct {
    uint32_t letter, next;
    lv_font_glyph_dsc_t glyph;
    bool valid, found;
} script_metric_t;

typedef struct {
    lv_font_t font;
    lv_font_t *base;
    uint8_t hand[SCRIPT_METRICS_SETS];
    script_metric_t entries[SCRIPT_METRICS_SETS][SCRIPT_METRICS_WAYS];
} script_metrics_t;

static bool script_glyph_dsc(const lv_font_t *font, lv_font_glyph_dsc_t *out, uint32_t letter, uint32_t next) {
    script_metrics_t *cache = (script_metrics_t *)font->dsc;
    uint32_t hash = letter * 0x9e3779b1u ^ next * 0x85ebca6bu;
    unsigned set = (hash ^ (hash >> 16)) & (SCRIPT_METRICS_SETS - 1);
    script_metric_t *entry = cache->entries[set];

    for (unsigned i = 0; i < SCRIPT_METRICS_WAYS; i++) {
        if (entry[i].valid && entry[i].letter == letter && entry[i].next == next) {
            if (entry[i].found) *out = entry[i].glyph;
            return entry[i].found;
        }
    }
    entry += cache->hand[set];
    cache->hand[set] = (cache->hand[set] + 1) % SCRIPT_METRICS_WAYS;
    entry->letter = letter;
    entry->next = next;
    memset(&entry->glyph, 0, sizeof(entry->glyph));
    entry->found = cache->base->get_glyph_dsc(cache->base, &entry->glyph, letter, next);
    entry->valid = true;
    if (entry->found) *out = entry->glyph;
    return entry->found;
}

static const uint8_t *script_glyph_bitmap(const lv_font_t *font, uint32_t letter) {
    const script_metrics_t *cache = (const script_metrics_t *)font->dsc;

    return cache->base->get_glyph_bitmap(cache->base, letter);
}

/* Allocation failure keeps the original renderer and its behavior. The wrapper
 * owns no bitmap pointers; tiny_ttf remains responsible for bitmap eviction. */
static lv_font_t *script_metrics_font(lv_font_t *base) {
    if (!base) return NULL;
    script_metrics_t *cache = lv_mem_alloc(sizeof(*cache));

    if (!cache) return base;
    memset(cache, 0, sizeof(*cache));
    cache->base = base;
    cache->font = *base;
    cache->font.dsc = cache;
    cache->font.get_glyph_dsc = script_glyph_dsc;
    cache->font.get_glyph_bitmap = script_glyph_bitmap;
    return &cache->font;
}
