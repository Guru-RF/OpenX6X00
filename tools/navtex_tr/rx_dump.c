/* Host check of src/navtex/rx.c: every match of the pattern (argv[1]) in each line of stdin,
 * as re.finditer gives them: start end, then each group's start end (-1 -1 not set). */
#define _GNU_SOURCE
#include "navtex/rx.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv)
{
    rx_t   *r = argc > 1 ? rx_compile(argv[1]) : NULL;
    char   *l = NULL;
    size_t  cap = 0;
    ssize_t n;

    if (!r) {
        fprintf(stderr, "rx_dump: pattern not understood\n");
        return 2;
    }
    while ((n = getline(&l, &cap, stdin)) >= 0) {
        int       len, from = 0;
        rx_caps_t c;

        if (n && l[n - 1] == '\n') l[--n] = 0;
        len = (int)n;
        while (from <= len && rx_exec(r, l, len, from, RX_SEARCH, &c)) {
            printf("%d %d", c.so[0], c.eo[0]);
            for (int g = 1; g <= rx_groups(r); g++) printf(" %d %d", c.so[g], c.eo[g]);
            printf(";");
            /* as re.finditer: after an empty match the next one starts a character later */
            from = c.eo[0] > c.so[0] ? c.eo[0] : c.eo[0] + (c.eo[0] < len ? (((unsigned char)l[c.eo[0]] < 0x80) ? 1 : ((unsigned char)l[c.eo[0]] < 0xE0) ? 2 : ((unsigned char)l[c.eo[0]] < 0xF0) ? 3 : 4) : 1);
        }
        printf("\n");
    }
    free(l);
    rx_free(r);
    return 0;
}
