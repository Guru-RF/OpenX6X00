/* Host check of the messages caught midway (navmsg_asm_keep_partial, navstore.c): a real message whose file is
 * argv[1] (its id on the first line, then its text), heard from its 6th line on, noise around, then heard whole.
 * The partial copy must be kept (id "~...", translated), the noise not, the whole copy must take its place, and the
 * store file read again must give the same. Prints its checks; rc 1 on a failed one. */
#include "navtex/navmsg.h"
#include "navtex/navstore.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static navstore_t *store;
static int         fails;

static void cb(const navmsg_t *m, void *u)
{
    bool fresh;

    (void)u;
    navstore_add(store, 490000, m, &fresh);
}

static void feed(navmsg_asm_t *a, const char *s, time_t t)
{
    for (const char *p = s; *p; p++) navmsg_char(a, *p, t);
}

static void check(bool ok, const char *what)
{
    printf("  %s  %s\n", ok ? "ok " : "NON", what);
    if (!ok) fails++;
}

int main(int argc, char **argv)
{
    static char text[40000], id[8];

    if (argc < 3) return 2;
    FILE       *f = fopen(argv[1], "r");
    const char *path = argv[2];
    size_t      n;

    if (!f || !fgets(id, sizeof(id), f)) return 2;
    id[strcspn(id, "\n")] = 0;
    n = fread(text, 1, sizeof(text) - 1, f);
    text[n] = 0;
    fclose(f);
    unlink(path);
    store = navstore_open(path);

    navmsg_asm_t *a = navmsg_asm_create(cb, NULL);
    const char   *mid = text;

    navmsg_asm_keep_partial(a, true);
    for (int i = 0; i < 5 && mid; i++) mid = strchr(mid, '\n') ? strchr(mid, '\n') + 1 : NULL;
    feed(a, "WPIHJFA\nAO$7IYI\nFUXJT\nE3TT NN\n", 1798800000);      /* noise before */
    feed(a, mid, 1798800060);
    feed(a, "NNNN\nWPIHJFA\nAO$7IYI\nFUXJT\n", 1798800600);          /* the end, noise after */
    navmsg_flush(a);
    check(navstore_count(store) == 1, "le morceau est gardé, le bruit non");
    navent_t *e = navstore_get(store, 0);

    if (e) {
        navstore_derive(store, e);
        printf("     id %s · titre « %s » · sous-titre « %s » · type %d · %d lignes · %d mots non traduits\n", e->id,
               e->title, e->sub, e->kind, e->norig, e->unknown);
        check(e->id[0] == '~', "marqué pris en route");
        check(e->nfr > 0 && e->fr[0] && strcmp(e->fr[0], e->orig[0]), "traduit (langue devinée)");
    }
    /* the same message heard again, halfway, then whole the next time */
    feed(a, strchr(mid + 200, '\n') + 1, 1798801000);
    feed(a, "NNNN\n", 1798801200);
    navmsg_flush(a);
    check(navstore_count(store) == 1, "un 2e morceau rejoint le 1er");
    e = navstore_get(store, 0);
    check(e && e->ncopies == 2, "2 copies partielles");
    feed(a, "ZCZC ", 1798804000);
    feed(a, id, 1798804000);
    feed(a, "\n", 1798804000);
    feed(a, text, 1798804000);
    feed(a, "NNNN\n", 1798804300);
    navmsg_flush(a);
    e = navstore_get(store, 0);
    check(navstore_count(store) == 1 && e && !strcmp(e->id, id) && e->ncopies == 1, "la copie entière remplace les morceaux");
    if (e) {
        navstore_derive(store, e);
        printf("     id %s · titre « %s »\n", e->id, e->title);
    }
    /* once whole, a part heard after it adds nothing */
    feed(a, mid, 1798805000);
    feed(a, "NNNN\n", 1798805300);
    navmsg_flush(a);
    check(navstore_count(store) == 1 && navstore_get(store, 0)->ncopies == 1, "un morceau après l'entière est ignoré");
    navstore_close(store);
    store = navstore_open(path);
    e = navstore_get(store, 0);
    check(navstore_count(store) == 1 && e && !strcmp(e->id, id), "relu du fichier : pareil");
    navstore_close(store);
    navmsg_asm_destroy(a);
    printf("%s\n", fails ? "ÉCHEC" : "tout bon");
    return fails != 0;
}
