/* SPDX-License-Identifier: LGPL-2.1-or-later */
#include "field/flog.h"
#include <stdlib.h>

int main(int argc, char **argv) {
    if (argc != 3)
        return 2;
    field_station_t st = {.call = "ON6URE/P", .grid = "JO20AB", .prog = 'A', .ref = "OL/US-001"};
    field_qso_t q = {.t = atoll(argv[2]), .call = "DL1ABC", .freq_hz = 14074000, .mode = "FT4",
                     .rst_s = "-07", .rst_r = "+02", .their_prog = 'A', .their_ref = "DA/NI-001"};
    return field_log_add(argv[1], &q, &st) ? 0 : 1;
}
