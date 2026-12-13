/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON3URE
 */

/* WSPR's distance column (#442): its title and every row's number in the same units, also after Units changes with
 * the app open. dist_fill() is cut out of src/dialog_wspr.c into build/ (as ft8_miles_test cuts decode_list.c) and
 * writes into a stand-in table; src/units.c is the real one. A PC shows no WSPR rows (they come from decodes), so the
 * rows are checked here and the title on the screen by units_live_test.py. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "units.h"

#define MAX_ROWS 8
typedef struct { int km; } row_t;
typedef struct { char cell[MAX_ROWS + 1][10][32]; int sets; } lv_obj_t;

static lv_obj_t  tbl, *table = &tbl;
static row_t     rows[MAX_ROWS];
static int       rows_n;
static bool      shown_mi;
static int       fails;

/* the setting's stand-in, as in units_test.c */
struct ParamInt {
    int32_t v;
};

static struct ParamInt global;
struct ParamInt       *cfg_units = &global;
#define units_now global.v

int32_t param_i_get(const struct ParamInt *p) {
    return p->v;
}

static void lv_table_set_cell_value(lv_obj_t *t, int r, int c, const char *txt) {
    snprintf(t->cell[r][c], sizeof(t->cell[r][c]), "%s", txt);
    t->sets++;
}

#include "build/wspr_dist_fill.c"

static void check(const char *what, const char *got, const char *want) {
    if (strcmp(got, want)) {
        printf("FAIL %s: \"%s\", want \"%s\"\n", what, got, want);
        fails++;
    }
}

/* the timer's step, as in src/dialog_wspr.c */
static void tick(void) {
    if (table && units_us(false) != shown_mi) {
        shown_mi = !shown_mi;
        dist_fill();
    }
}

int main(void) {
    rows_n = 3;
    rows[0].km = 1000;
    rows[1].km = -1;        /* no locator: no distance */
    rows[2].km = 8047;

    units_now = UNITS_APP;
    shown_mi  = units_us(false);
    dist_fill();
    check("opened Per app: title", tbl.cell[0][9], "km");
    check("opened Per app: row 1", tbl.cell[1][9], "1000");
    check("opened Per app: row 2", tbl.cell[2][9], "");
    check("opened Per app: row 3", tbl.cell[3][9], "8047");

    int before = tbl.sets;
    tick();
    if (tbl.sets != before) { printf("FAIL unchanged Units wrote the table again\n"); fails++; }

    units_now = UNITS_US;       /* from the web, the app open */
    tick();
    check("to US while open: title", tbl.cell[0][9], "mi");
    check("to US while open: row 1", tbl.cell[1][9], "621");
    check("to US while open: row 2", tbl.cell[2][9], "");
    check("to US while open: row 3", tbl.cell[3][9], "5000");

    units_now = UNITS_METRIC;
    tick();
    check("to Metric while open: title", tbl.cell[0][9], "km");
    check("to Metric while open: row 1", tbl.cell[1][9], "1000");
    check("to Metric while open: row 3", tbl.cell[3][9], "8047");

    units_now = UNITS_APP;      /* WSPR's own is km: nothing to change */
    before    = tbl.sets;
    tick();
    if (tbl.sets != before) { printf("FAIL Metric to Per app wrote the table again\n"); fails++; }
    check("Per app again: title", tbl.cell[0][9], "km");

    printf(fails ? "%d failed\n" : "wspr_dist_test: ok\n", fails);
    return fails != 0;
}
