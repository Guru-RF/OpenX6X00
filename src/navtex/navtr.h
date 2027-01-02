/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI - NAVTEX text into French with rules, on the radio: a glossary
 *  of phrases (longest first), the grammar of the English forecasts (wind, sea, weather,
 *  visibility), positions and quoted names kept as they are. A word not known stays in
 *  the original and is counted. Port of the Python prototype (~/navtex_tr/corpus),
 *  checked line by line against it by tools/navtex_tr.
 */

#pragma once

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    int known;     /* words translated or kept on purpose (names, numbers, codes) */
    int unknown;   /* words left in the original: 0 = translated in full */
} navtr_count_t;

/* The languages with rules: "en" "nl" "de" "es" "it" "hr" "pt" "el" */
/* The language translated into: "fr" (the default) or "en"; English notices then stay as they are (navtr_has_lang
 * says no for "en"). For all the functions below, from one thread */
void        navtr_set_target(const char *lang);
const char *navtr_target(void);

bool navtr_has_lang(const char *lang);

/* An English line that looks like a forecast ("SW 5 TO 7 ... MODERATE OR ROUGH") */
bool navtr_meteo_line(const char *line);

/* One line (no '\n') in French, malloc'd UTF-8 (NULL: out of memory or no such
 * language); meteo for English lines of a forecast (navtr_meteo_line) */
char *navtr_line(const char *lang, const char *line, bool meteo, navtr_count_t *count);

/* Turkish (Türk Radyo), the whole notice: French sentences when it is of a known family
 * (exercises, lights and buoys, objects reported, works, cancellations), else NULL;
 * otherwise its paragraphs (the lines of one sentence joined), each by navtr_tr_line.
 * Lists: malloc'd strings in a malloc'd array, for navtr_free_list. */
char **navtr_tr_model(const char *text, int *n);
char **navtr_tr_paragraphs(const char *text, int *n);
char *navtr_tr_line(const char *line, navtr_count_t *count);
void navtr_free_list(char **v, int n);

#ifdef __cplusplus
}
#endif
