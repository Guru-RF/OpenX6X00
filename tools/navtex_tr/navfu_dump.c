/* Host check of src/navtex/navfu.c: messages on stdin (copies split by 0x1F, messages
 * ended by 0x1E), the word counts in argv[1] ("word<TAB>count" lines); out for each:
 * copies used, 0x1F, the merged text, 0x1E. */
#define _GNU_SOURCE
#include "navtex/navfu.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char **fw;
static int   *fc, nf;

static int cmp(const void *k, const void *e) { return strcmp(k, *(char *const *)e); }

static int freq(const char *w, void *u)
{
    (void)u;
    char **e = bsearch(w, fw, (size_t)nf, sizeof(char *), cmp);

    return e ? fc[e - fw] : 0;
}

int main(int argc, char **argv)
{
    FILE   *f = argc > 1 ? fopen(argv[1], "r") : NULL;
    char   *l = NULL;
    size_t  cap = 0;
    ssize_t n;

    if (!f) return 2;
    while ((n = getline(&l, &cap, f)) > 0) {   /* sorted by bytes by the caller */
        char *t = strchr(l, '\t');

        if (!t) continue;
        *t = 0;
        fw = realloc(fw, sizeof(char *) * (size_t)(nf + 1));
        fc = realloc(fc, sizeof(int) * (size_t)(nf + 1));
        fw[nf] = strdup(l);
        fc[nf++] = atoi(t + 1);
    }
    fclose(f);
    while ((n = getdelim(&l, &cap, 0x1E, stdin)) > 0) {
        const char *cp[64];
        int         nc = 0, used = 0;

        if (l[n - 1] == 0x1E) l[--n] = 0;
        for (char *p = l; nc < 64;) {
            char *e = strchr(p, 0x1F);

            cp[nc++] = p;
            if (!e) break;
            *e = 0;
            p = e + 1;
        }
        char *m = navfu_merge(cp, nc, freq, NULL, &used);

        printf("%d\x1f%s\x1e", used, m ? m : "(null)");
        free(m);
    }
    free(l);
    return 0;
}
