/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Host test of FT8/FT4's km or mi under Units (#442, tools/units): decode_list_miles(), cut out of
 *  src/ft8/decode_list.c by the Makefile, which the list, the saved QSO's message, the speech and the web pages' "mi"
 *  follow. Settings > Display > INTERFACE > FT8/FT4 info: 0 km, 1 mi, 2 Country, 3 Country + km (the default),
 *  4 Country + mi (#227). Settings > General > STATION > Units: 0 Per app (FT8/FT4 info decides, as before), 1 Metric,
 *  2 US; any other value Per app.
 */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#if __has_include("units.h")
#include "units.h"
#endif

struct ParamInt {
    int32_t v;
};
typedef struct ParamInt ParamInt;

static ParamInt info, global;
ParamInt       *cfg_ft8_info = &info;
ParamInt       *cfg_units    = &global;

int32_t param_i_get(const ParamInt *p) {
    return p->v;
}

#include "build/decode_list_miles.c"

static int fails, checks;

int main(void) {
    static const char *const infos[] = {"km", "mi", "Country", "Country + km", "Country + mi"};
    /* what each Units gives for each FT8/FT4 info: Per app as before, Metric never, US always; 7 and -1 Per app */
    static const struct {
        int32_t     units;
        const char *what;
        bool        miles[5];
    } cases[] = {
        {0, "Per app", {false, true, false, false, true}},
        {1, "Metric", {false, false, false, false, false}},
        {2, "US", {true, true, true, true, true}},
        {7, "7, no choice", {false, true, false, false, true}},
        {-1, "-1, no choice", {false, true, false, false, true}},
    };

    for (size_t c = 0; c < sizeof(cases) / sizeof(cases[0]); c++) {
        global.v = cases[c].units;
        for (int i = 0; i < 5; i++) {
            info.v = i;
            checks++;
            if (decode_list_miles() != cases[c].miles[i]) {
                fails++;
                printf("FAIL Units %s, FT8/FT4 info %s: %s, not %s\n", cases[c].what, infos[i],
                       decode_list_miles() ? "mi" : "km", cases[c].miles[i] ? "mi" : "km");
            }
        }
    }
    cfg_units = NULL;       /* no Units at all: FT8/FT4 info decides */
    for (int i = 0; i < 5; i++) {
        info.v = i;
        checks++;
        if (decode_list_miles() != (i == 1 || i == 4)) {
            fails++;
            printf("FAIL no Units, FT8/FT4 info %s\n", infos[i]);
        }
    }
    printf("ft8_miles: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
