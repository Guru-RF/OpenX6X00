// SPDX-License-Identifier: LGPL-2.1-or-later
// Fake EiBi rows through the radio's CSV parser, UTC rules and APP selection logic.

#include "swl_list.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static bool can_tune(int32_t hz) {
    return hz >= 100000 && hz <= 55000000;
}

static void load(const char *rows) {
    FILE *f = fopen(BOARD_DATA "/broadcast.csv", "w");

    assert(f);
    fputs("kHz;Time(UTC);Days;ITU;Station;Lng;Target;Remarks;P;Start;Stop\n", f);
    fputs(rows, f);
    assert(fclose(f) == 0);
    assert(broadcast_db_init());
}

int main(void) {
    const time_t now = 1736123400;   /* Monday 2025-01-06 00:30 UTC */
    swl_list_t list = {0};

    load("9876.543;0030-0100;Mo;;Starts now;;;;;0110;3103\n"
         "4000;0000-0030;;;Ended;;;;;;\n"
         "5000;0000-2400;Tu;;Wrong day;;;;;;\n"
         "6000;0000-2400;;;Summer;;;;;0104;3009\n"
         "7000;0031-0100;;;Later;;;;;;\n"
         "12;0000-2400;;;Out of range;;;;;;\n"
         "3456;2300-0045;Su;;Overnight;;;;;;\n"
         "9876.543;0000-2400;;;Same frequency;;;;;;\n");
    assert(swl_list_refresh(&list, now, 4000000, can_tune));
    assert(list.count == 3 && list.selected == 0);
    assert(!strcmp(list.rows[0].station->station, "Overnight"));
    assert(!strcmp(list.rows[1].station->station, "Starts now"));
    assert(!strcmp(list.rows[2].station->station, "Same frequency"));

    assert(!list.auto_tune);
    assert(swl_list_select(&list, 1, false) == 0 && list.selected == 1);
    assert(swl_list_select(&list, list.selected, true) == 9876543);
    assert(swl_list_select(&list, -1, true) == 0);
    assert(swl_list_select(&list, list.count, true) == 0);
    list.auto_tune = true;
    assert(swl_list_select(&list, 1, false) == 0);
    assert(swl_list_select(&list, 0, false) == 3456000);
    assert(swl_list_select(&list, 2, false) == 9876543);
    assert(!swl_list_refresh(&list, now + 30, 3456000, can_tune));
    assert(swl_list_refresh(&list, now + 60, 3456000, can_tune));
    assert(list.count == 4 && list.selected == 3 && list.auto_tune);
    assert(!strcmp(list.rows[list.selected].station->station, "Same frequency"));
    list.auto_tune = false;
    assert(swl_list_select(&list, 1, false) == 0);

    /* A Settings update can finish while the list is open. */
    load("8888;1200-1300;;;No stations now;;;;;;\n");
    assert(swl_list_select(&list, 1, true) == 0);
    assert(swl_list_refresh(&list, now + 60, 3456000, can_tune));
    assert(list.count == 0 && swl_list_select(&list, 0, true) == 0);
    list.auto_tune = true;
    swl_list_free(&list);
    assert(!list.auto_tune);
    puts("SWL list OK");
}
