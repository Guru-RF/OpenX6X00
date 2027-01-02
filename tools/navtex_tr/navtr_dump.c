/* Host check of src/navtex/navtr.c: each line of stdin through one language, out:
 * meteo (English), known, unknown, French. */
#define _GNU_SOURCE
#include "navtex/navtr.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv)
{
    char   *l = NULL;
    size_t  cap = 0;
    ssize_t n;

    navtr_set_target(getenv("NAVTR_CIBLE"));   /* "en": into English */
    if (argc < 2 || !navtr_has_lang(argv[1])) {
        fprintf(stderr, "navtr_dump en|nl|de|es|it|hr|pt|el < lines\n");
        return 2;
    }
    bool en = !strcmp(argv[1], "en");

    while ((n = getline(&l, &cap, stdin)) >= 0) {
        if (n && l[n - 1] == '\n') l[--n] = 0;
        bool          met = en && navtr_meteo_line(l);
        navtr_count_t c;
        char         *fr = navtr_line(argv[1], l, met, &c);

        if (!fr) return 1;
        printf("%d\t%d\t%d\t%s\n", met, c.known, c.unknown, fr);
        free(fr);
    }
    free(l);
    return 0;
}
