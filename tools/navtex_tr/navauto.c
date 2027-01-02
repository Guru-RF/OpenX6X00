/* For the Pi's machine translation (~/navtex_tr/auto_pi.py): the radio's store file argv[1] read with the radio's
 * own code, each message's lines as the radio shows them, and out on stdout, one a line, those the rules leave with
 * 4 words or more, one the rules know (names alone, sea areas, are no sentence: NLLB "translates" them), and 40 %
 * of them or more untranslated (a line the rules mostly read keeps theirs), or in a language they have no rules for:
 * "freq \t id \t lang \t line" (lang "-" none known). argv[2] "en": for the radio translating into English (its
 * NAVTEX lang file), English messages left and the French ones sent; else into French. Of a Turkish notice a model read, the sentences it leaves
 * (navstore_pi_sentences: where, why, which ships); of one no model read, each line the rules leave untranslated.
 * The header lines (date-time group, id, station) and the lines of noise (a word that cannot be one and half of them
 * unknown, navfu_score) are left out. */

#include "navtex/navstore.h"
#include "navtex/navfu.h"
#include "navtex/navtr.h"

#include <stdbool.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool noise(const char *line)
{
    char b[1024];
    int  bad = 0, weak = 0, tok = 0;

    snprintf(b, sizeof(b), "%s", line);
    for (char *p = strtok(b, " "); p; p = strtok(NULL, " ")) {
        int sc = navfu_score(p, NULL, NULL);

        tok++;
        bad += sc < 0;
        weak += sc <= 0;
    }
    return !tok || (bad && weak * 2 >= tok);
}

/* A Turkish sentence garbled past use: a quarter of its words without a vowel or four consonants in a row
 * ("LWXMALZR RXKZ"); noise() knows the English words, not these */
static bool tr_noise(const char *line)
{
    int words = 0, bad = 0;

    for (const char *p = line; *p;) {
        while (*p && !isalpha((unsigned char)*p)) p++;
        int  l = 0, run = 0, maxrun = 0;
        bool vow = false;

        for (; isalpha((unsigned char)*p); p++, l++) {
            bool v = strchr("AEIOUaeiou", *p) != NULL;

            vow |= v;
            run = v ? 0 : run + 1;
            if (run > maxrun) maxrun = run;
        }
        if (l < 3) continue;
        words++;
        bad += !vow || maxrun >= 4;
    }
    return !words || bad * 4 >= words;
}

int main(int argc, char **argv)
{
    navtr_set_target(argc > 2 ? argv[2] : "fr");   /* before the store derives anything */
    navstore_t *s = navstore_open(argc > 1 ? argv[1] : NULL);

    if (!s) return 1;
    for (int i = 0; i < navstore_count(s); i++) {
        navent_t *e = navstore_get(s, i);

        navstore_derive(s, e);
        if (e->model) {
            char *S[32];
            int   n = navstore_pi_sentences(e, S, 32);

            for (int j = 0; j < n; j++) {
                if (!tr_noise(S[j])) printf("%d\t%s\t%s\t%s\n", (int)e->freq_hz, e->id, e->lang, S[j]);
                free(S[j]);
            }
            continue;
        }
        if (e->lang && !strcmp(e->lang, navtr_target())) continue;   /* in the language asked already */
        for (int k = 0; k < e->norig; k++) {
            const char   *l = e->orig[k];
            navtr_count_t c = {0, 0};
            bool          send = !e->lang || !navtr_has_lang(e->lang);

            if (!l[0] || navstore_line_kind(e, k) || strchr(l, '\t') || noise(l)) continue;
            if (!send && !strcmp(e->lang, "tr"))   /* the Turkish rules count nothing per line: what they left */
                send = !(k < e->nfr && e->fr[k]);
            else if (!send) {
                char *t = navtr_line(e->lang, l, false, &c);

                free(t);
                /* a sentence (a word the rules know: a line of names, sea areas, is not one) mostly untranslated */
                send = c.known >= 1 && c.unknown * 100 >= (c.known + c.unknown) * 40;
            }
            int words = 0;

            for (const char *p = l; *p; p++) words += (p == l || p[-1] == ' ') && *p != ' ';
            if (send && words >= 4) printf("%d\t%s\t%s\t%s\n", (int)e->freq_hz, e->id, e->lang ? e->lang : "-", l);
        }
    }
    navstore_close(s);
    return 0;
}
