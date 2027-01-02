/* Host check of the Turkish part of src/navtex/navtr.c: notices on stdin, ended by a
 * 0x1E byte; for each: the model's sentences (or NONE), the paragraphs, and each
 * paragraph word by word (known unknown French), fields split by 0x1F, then 0x1E. */
#define _GNU_SOURCE
#include "navtex/navtr.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(void)
{
    char   *rec = NULL;
    size_t  cap = 0;
    ssize_t n;

    navtr_set_target(getenv("NAVTR_CIBLE"));   /* "en": into English */
    while ((n = getdelim(&rec, &cap, 0x1E, stdin)) > 0) {
        int    nm, np;
        char **m, **p;

        if (rec[n - 1] == 0x1E) rec[--n] = 0;
        m = navtr_tr_model(rec, &nm);
        if (m) {
            printf("M");
            for (int i = 0; i < nm; i++) printf("\x1f%s", m[i]);
        } else
            printf("M\x1fNONE");
        navtr_free_list(m, nm);
        p = navtr_tr_paragraphs(rec, &np);
        printf("\x1fP%d", np);
        for (int i = 0; i < np; i++) {
            navtr_count_t c;
            char         *fr = navtr_tr_line(p[i], &c);

            printf("\x1f%s\x1f%d %d %s", p[i], c.known, c.unknown, fr ? fr : "(null)");
            free(fr);
        }
        navtr_free_list(p, np);
        printf("\x1e");
    }
    free(rec);
    return 0;
}
