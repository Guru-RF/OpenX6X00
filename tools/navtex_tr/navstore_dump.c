/* Host check of src/navtex/navstore.c: the store file argv[1] read, each message's title, reference, line after,
 * positions, doubts and unknown words, tab separated */
#include "navtex/navstore.h"

#include <stdio.h>

int main(int argc, char **argv)
{
    navstore_t *s = navstore_open(argc > 1 ? argv[1] : NULL);
    int         n = navstore_count(s);

    for (int i = 0; i < n; i++) {
        navent_t *e = navstore_get(s, i);

        navstore_derive(s, e);
        printf("%d\t%s\t%s\t%d\t%d/%d\t%s\t%s\t%s\t%d\t%d\t%d", e->band, e->id, e->st ? e->st->name : "?", e->kind,
               e->used, e->ncopies, e->title, e->sub, e->ref, e->npos, e->doubt, e->unknown);
        if (e->npos) printf("\t%.3f,%.3f", e->pos[0].lat, e->pos[0].lon);
        printf("\n");
    }
    navstore_close(s);
    return 0;
}
