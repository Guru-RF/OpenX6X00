/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  For tools/svx/svx_switch_test.py: the SVXConnect app's own view of its profiles (src/svx_profiles.c).
 *
 *    svx_profiles_dump <folder>                  each one there is: "<n>|<name>|<host>|<callsign>|V2 or V3"
 *    svx_profiles_dump <folder> <n> <program>    the command line the app starts <program> with on profile n, an
 *                                                argument a line; exit code 1 when there is no such profile
 *
 *  Copyright (c) 2027 Joeri Van Dooren ON6URE / Guru-RF
 */
#include "svx_profiles.h"

#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv) {
    svx_profile_t p[SVX_PROFILES_MAX];

    if (argc == 2) {
        int k = svx_profiles_read(argv[1], p);

        for (int i = 0; i < k; i++) printf("%d|%s|%s|%s|%s\n", p[i].n, p[i].name, p[i].host, p[i].call, p[i].v2 ? "V2" : "V3");
        return 0;
    }
    if (argc == 4) {
        svx_cmd_t c;

        if (!svx_profile_read(argv[1], atoi(argv[2]), p)) return 1;
        for (char *const *a = svx_profile_cmd(&c, argv[3], argv[1], p); *a; a++) puts(*a);
        return 0;
    }
    fprintf(stderr, "usage: svx_profiles_dump <folder> [<n> <program>]\n");
    return 2;
}
