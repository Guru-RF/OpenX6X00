/*
 * Host test of when the X6200's notice comes up that its base is older than the one OpenX6X00 goes with
 * (src/base_notice_rule.h), from the reads of the base's info block on (src/hw/x6200/ext_page.c, ext_page_base; see
 * the Makefile). A start of the GUI reads as hw_x6200.c does, once at the start and once with each of the next ten
 * keepalive blocks while none is answered, and the notice is asked for after every one, as base_notice.c asks each
 * second:
 *  - still looking: no read answered yet, the start's or the first nine after it: no notice
 *  - answered, but not ours (zeros, 0xFF, another rate, a later layout): settled at once, the notice; also when only a
 *    later read is answered
 *  - none answered at all: the notice after the tenth, not before
 *  - by the version the base reports, the whole text, as numbers: an older one (Xiegu's, gdyuldin's own build, an
 *    older one of ours) and a text in no release's form, the notice; the very one (BASE_OURS_VER) and a later one,
 *    found at the start or with any of the ten, no notice then, nor later whatever is read
 *  - its version not read: the notice when it is not ours, none when it is, as it may be the very one
 *  - Cancel remembered: shown once, it does not come up again in that start; the next start has it again
 *  - Skip this version: no notice of that release at any later start, whichever older base there is, nor of one before
 *    it; a later release has its notice again
 *  - it waits for a write to the base to end, and for the screen to be free, and comes up once after them
 *  - a radio it does not apply to (the X6100): never
 * And which row of the release list (rootfs/usr/share/x6100/base_releases.txt) its Flash now chooses
 * (src/base_ours.h): that release's, the first of ours there, and never the older one's.
 */
#include "base_notice_rule.h"
#include "ext_page.h"

#include <stdio.h>
#include <string.h>

/* The release a card image brings now, the one before it and one after it; Xiegu's latest */
#define NOW     "1.2.4-rfg9"
#define BEFORE  "1.2.4-rfg3"
#define AFTER   "1.2.4-rfg10"
#define STOCK   "1.0.8"

static int fails, checks;

#define CHECK(cond, ...)                                                    \
    do {                                                                    \
        checks++;                                                           \
        if (!(cond)) {                                                      \
            fails++;                                                        \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                     \
            printf(__VA_ARGS__);                                            \
            printf("\n");                                                   \
        }                                                                   \
    } while (0)

#define AGAIN   10      /* hw_x6200.c's EXT_DETECT_AGAIN; tools/hw_x6200 has the count of the real one */

/* What a read of the info block brings */
typedef enum { NOTHING, ZEROS, ONES, OTHER_RATE, LATER_LAYOUT, OURS } answer_t;

static const char *const answer_name[] = {"nothing", "zeros", "0xFF", "another rate", "a later layout", "ours"};

/* False: not answered */
static bool info(answer_t a, uint8_t blk[EXT_PAGE_INFO_LEN]) {
    uint32_t w[3] = {EXT_PAGE_LAYOUT, EXT_PAGE_RATE, 64};

    if (a == ZEROS || a == ONES) {
        memset(w, a == ONES ? 0xFF : 0, sizeof(w));
    } else if (a == OTHER_RATE) {
        w[1] = 48000;
    } else if (a == LATER_LAYOUT) {
        w[0] = EXT_PAGE_LAYOUT + 1;
    }
    for (int i = 0; i < 12; i++) {
        blk[i] = w[i / 4] >> 8 * (i % 4) & 0xFF;
    }
    return a != NOTHING;
}

/* A start of the GUI, from its first read on */
typedef struct {
    ext_page_t        page;
    int               left;
    radio_base_kind_t kind;
    const char       *ver;          /* the version the base reports, read at the start (hw_base_ver_str) */
    const char       *skip;         /* the release Skip this version was chosen for (params.base_notice_skip) */
    base_notice_t     notice;
    int               shown;        /* how often the notice came up */
} gui_t;

static bool look(gui_t *g, answer_t a) {
    uint8_t blk[EXT_PAGE_INFO_LEN];
    bool    got = info(a, blk);

    ext_page_found(&g->page, got ? blk : NULL, sizeof(blk));
    return got;
}

/* The notice asked for, with nothing in its way */
static void ask(gui_t *g) {
    g->shown += base_notice_due(&g->notice, g->kind, g->ver, g->skip, false, true);
}

/* hw_x6200.c's ext_start, then its ext_keepalive */
static void start(gui_t *g, answer_t a, const char *ver) {
    memset(g, 0, sizeof(*g));
    g->ver  = ver;
    g->skip = "";
    ext_page_start(&g->page, 1);
    g->left = look(g, a) ? 0 : AGAIN;
    g->kind = ext_page_base(&g->page, g->left);
}

static void keepalive(gui_t *g, answer_t a) {
    if (!g->page.present && g->left > 0) {
        g->left = look(g, a) ? 0 : g->left - 1;
        g->kind = ext_page_base(&g->page, g->left);
    }
}

/* No read answered: looking until the tenth after the start's, then the notice, once */
static void not_answered(void) {
    gui_t g;

    start(&g, NOTHING, STOCK);
    ask(&g);
    CHECK(g.kind == RADIO_BASE_LOOKING && !g.shown, "the start's read not answered: kind %d, shown %d", g.kind,
          g.shown);
    for (int i = 1; i < AGAIN; i++) {
        keepalive(&g, NOTHING);
        ask(&g);
        CHECK(g.kind == RADIO_BASE_LOOKING && !g.shown && !g.notice.over, "read %d after it not answered: kind %d, "
              "shown %d", i, g.kind, g.shown);
    }
    keepalive(&g, NOTHING);
    CHECK(g.kind == RADIO_BASE_NOT_OURS, "the last read not answered: kind %d", g.kind);
    ask(&g);
    CHECK(g.shown == 1, "the last read not answered: shown %d times", g.shown);
}

/* Answered with something that is not our block, at the start or with read at after it: the notice then */
static void not_ours(void) {
    for (answer_t a = ZEROS; a < OURS; a++) {
        for (int at = 0; at <= AGAIN; at++) {
            gui_t g;

            start(&g, at ? NOTHING : a, STOCK);
            for (int i = 1; i <= at; i++) {
                ask(&g);
                CHECK(g.kind == RADIO_BASE_LOOKING && !g.shown, "%s at read %d, before read %d: kind %d, shown %d",
                      answer_name[a], at, i, g.kind, g.shown);
                keepalive(&g, i == at ? a : NOTHING);
            }
            ask(&g);
            CHECK(g.kind == RADIO_BASE_NOT_OURS && g.left == 0 && g.shown == 1, "%s at read %d: kind %d, %d reads "
                  "left, shown %d", answer_name[a], at, g.kind, g.left, g.shown);
        }
    }
}

/* The base OpenX6X00 goes with, or a later one, found at the start or with read at after it: never, whatever is read
 * or said after */
static void ours(const char *ver) {
    for (int at = 0; at <= AGAIN; at++) {
        gui_t g;

        start(&g, at ? NOTHING : OURS, ver);
        for (int i = 1; i <= at; i++) {
            ask(&g);
            keepalive(&g, i == at ? OURS : NOTHING);
        }
        ask(&g);
        CHECK(g.kind == RADIO_BASE_OURS && !g.shown, "%s at read %d: kind %d, shown %d", ver, at, g.kind, g.shown);
        for (int i = 0; i < 2 * AGAIN; i++) {
            keepalive(&g, i % 2 ? NOTHING : ZEROS);
            ask(&g);
        }
        CHECK(g.kind == RADIO_BASE_OURS && !g.shown, "%s at read %d, later: kind %d, shown %d", ver, at, g.kind,
              g.shown);
        g.kind = RADIO_BASE_NOT_OURS;
        g.ver  = STOCK;
        ask(&g);
        CHECK(!g.shown, "%s at read %d: the notice after all", ver, at);
    }
}

/* An older one of ours, which has the extended page too: the notice once it is found, not before, and once */
static void older(void) {
    for (int at = 0; at <= AGAIN; at++) {
        gui_t g;

        start(&g, at ? NOTHING : OURS, BEFORE);
        for (int i = 1; i <= at; i++) {
            ask(&g);
            CHECK(g.kind == RADIO_BASE_LOOKING && !g.shown && !g.notice.over, BEFORE " found at read %d, before read "
                  "%d: kind %d, shown %d", at, i, g.kind, g.shown);
            keepalive(&g, i == at ? OURS : NOTHING);
        }
        for (int i = 0; i < 2 * AGAIN; i++) {
            ask(&g);
            CHECK(g.kind == RADIO_BASE_OURS && g.shown == 1, BEFORE " found at read %d: kind %d, shown %d", at, g.kind,
                  g.shown);
            keepalive(&g, NOTHING);
        }
    }
}

/* By the version alone, on a base settled at the start: an older one has the notice, the very one and a later one have
 * not. A text in another form than "1.2.4" or "1.2.4-rfg1" is not a later release, so it has it */
static void versions(void) {
    static const struct {
        answer_t    a;
        const char *ver;
        int         shown;
    } v[] = {
        {ZEROS, "1.0.8", 1},            /* Xiegu's */
        {ZEROS, "1.0.7", 1},
        {ZEROS, "1.0.6", 1},
        {ZEROS, "1.2.4", 1},
        {OURS, "1.2.4", 1},             /* gdyuldin's own build: our page, no -rfg: before -rfg0 */
        {OURS, "1.2.3", 1},             /* older: the first number that differs tells */
        {OURS, "1.2.3-rfg9", 1},
        {OURS, "1.1.9", 1},
        {OURS, "0.9.9", 1},
        {OURS, "1.2.4-rfg0", 1},
        {OURS, BEFORE, 1},
        {OURS, NOW, 0},                 /* the very one */
        {ZEROS, NOW, 0},                /* its page not told, but it says what it is */
        {OURS, AFTER, 0},               /* later: this one would be a step back */
        {OURS, "1.2.4-rfg5", 1},          /* older than 1.2.4-rfg9 */
        {OURS, "1.2.4-rfg10", 0},       /* by the number, not by the letters */
        {OURS, "1.2.5", 0},
        {OURS, "1.2.5-rfg0", 0},
        {OURS, "1.2.10", 0},
        {OURS, "1.10.0", 0},
        {OURS, "2.0.0", 0},
        {ZEROS, AFTER, 0},
        {ZEROS, "1.2.5", 0},
        {OURS, "1.2.4-rfg99999999999999999999", 0},     /* too long for a number: no small one of it */
        {OURS, "1.2.4-rfg", 1},         /* no release's form: not a later one */
        {OURS, "1.2.5-rfg", 1},
        {OURS, "1.2.4-rfg3-test", 1},
        {OURS, "V1.2.4-rfg3", 1},
        {OURS, "1.2.4-rfg4-test", 1},
        {OURS, "V1.2.5", 1},
        {OURS, "1.2.4-f57b812", 1},
        {OURS, "1.3", 1},
        {OURS, "1.2.5.0", 1},
        {OURS, "1.2.5 ", 1},
        {OURS, " 1.2.5", 1},
        {OURS, "1.2.+5", 1},
        {OURS, "1.2.4-rfg+2", 1},
        {ZEROS, "?", 1},                /* not read (hw_x6200.c): Xiegu's all the same, ours maybe the very one */
        {ZEROS, "", 1},
        {OURS, "?", 0},
        {OURS, "", 0},
    };

    long ours[4], bare[4], first[4];

    CHECK(!strcmp(BASE_OURS_VER, NOW), "BASE_OURS_VER is %s", BASE_OURS_VER);
    CHECK(base_ver_split(BASE_OURS_VER, ours) && ours[3] >= 0, "BASE_OURS_VER, %s, can't be compared", BASE_OURS_VER);
    /* Our count starts at -rfg0 again on a new version of gdyuldin's: that one goes before it too */
    CHECK(base_ver_split("1.2.5", bare) && base_ver_split("1.2.5-rfg0", first) && bare[3] < first[3], "1.2.5 is not "
          "before 1.2.5-rfg0");
    for (size_t i = 0; i < sizeof(v) / sizeof(v[0]); i++) {
        gui_t g;

        start(&g, v[i].a, v[i].ver);
        for (int k = 0; k < 2 * AGAIN; k++) {
            ask(&g);
            CHECK(g.shown == v[i].shown && g.notice.over, "\"%s\", the info block %s: shown %d (%d)", v[i].ver,
                  answer_name[v[i].a], g.shown, v[i].shown);
            keepalive(&g, v[i].a);
        }
    }
}

/* Flash now: of the image's own list, the one row the Base firmware screen has chosen then (dialog_base_update.c,
 * choose_ours), whether its file is on the card or not */
static void flash_now(void) {
    FILE *f = fopen(LIST, "r");
    char  line[600];
    int   rows = 0, of_ours = 0, chosen = 0, before = 0;

    CHECK(f != NULL, "no " LIST);
    while (f && fgets(line, sizeof(line), f)) {
        char ver[16], built[16], name[80], sha[80];
        long size;

        if (line[0] == '#' || sscanf(line, "%15s %15s %79s %ld %79s", ver, built, name, &size, sha) != 5) continue;
        rows++;
        of_ours += base_file_ours(name);
        before += !strcmp(ver, BEFORE) && base_file_ours(name) && !base_ours_now(name, ver);
        if (!base_ours_now(name, ver)) continue;
        chosen++;
        CHECK(of_ours == 1, "Flash now: %s is not the first of ours in the list", ver);
        CHECK(!strcmp(ver, NOW) && !strcmp(name, "x6200_bb_fw_1.2.4-rfg9.xgf") && size == 692064
                  && !strcmp(sha, "e45095b1a880919359d3cbce748a6dc337f40265f5a6fcb955f25fad54506df6"),
              "Flash now: %s, %s, %ld bytes, %s", ver, name, size, sha);
    }
    if (f) fclose(f);
    CHECK(chosen == 1, "Flash now: %d rows of %d chosen", chosen, rows);
    CHECK(before == 1, "the release before, " BEFORE ": %d rows, not chosen (1)", before);
    CHECK(!base_ours_now("x6200_mcu_20300101000000.xgf", NOW), "Flash now: a file of Xiegu's chosen");
}

/* Shown and closed: not again in this start, however long it is asked for. The next start has it again */
static void cancelled(void) {
    gui_t g;

    for (int run = 1; run <= 2; run++) {
        start(&g, ZEROS, STOCK);
        ask(&g);
        CHECK(g.shown == 1, "start %d: shown %d times", run, g.shown);
        for (int i = 0; i < 100; i++) {
            keepalive(&g, ZEROS);
            ask(&g);
        }
        CHECK(g.shown == 1 && g.notice.over, "start %d, after Cancel: shown %d times", run, g.shown);
    }
}

/* Skip this version, saved: which releases it was chosen for keep the notice of NOW away, on every base that would have
 * it, found at the start or with the last read after it. Not before the base is settled, as without it */
static void skipped(void) {
    static const struct {
        const char *skip;
        int         shown;
    } s[] = {
        {"", 1},                        /* never chosen */
        {NOW, 0},
        {BEFORE, 1},                    /* chosen for the release before: this one is news */
        {"1.2.4-rfg0", 1},
        {"1.2.4", 1},
        {AFTER, 0},                     /* OpenX6X00 put back to an older version since */
        {"1.2.5", 0},
        {STOCK, 1},                     /* nothing the button saves: as never chosen */
        {"?", 1},
        {NOW "-test", 1},
    };
    static const struct {
        answer_t    a;
        const char *ver;
    } base[] = {{ZEROS, STOCK}, {ZEROS, "1.0.7"}, {ZEROS, "?"}, {OURS, BEFORE}, {OURS, "1.2.4"}};

    for (size_t i = 0; i < sizeof(s) / sizeof(s[0]); i++) {
        for (size_t b = 0; b < sizeof(base) / sizeof(base[0]); b++) {
            for (int at = 0; at <= AGAIN; at += AGAIN) {
                gui_t g;

                start(&g, at ? NOTHING : base[b].a, base[b].ver);
                g.skip = s[i].skip;
                for (int k = 1; k <= at; k++) {
                    ask(&g);
                    CHECK(!g.shown && !g.notice.over, "\"%s\" skipped, \"%s\" not told yet: shown %d, over %d",
                          s[i].skip, base[b].ver, g.shown, g.notice.over);
                    keepalive(&g, k == at ? base[b].a : NOTHING);
                }
                for (int k = 0; k < 2 * AGAIN; k++) {
                    ask(&g);
                    CHECK(g.shown == s[i].shown && g.notice.over, "\"%s\" skipped, \"%s\" at read %d: shown %d (%d)",
                          s[i].skip, base[b].ver, at, g.shown, s[i].shown);
                    keepalive(&g, base[b].a);
                }
            }
        }
    }
}

/* The box, then its button: gone for the rest of that start, and at the next one */
static void skip_chosen(void) {
    const char *saved = "";

    for (int run = 1; run <= 3; run++) {
        gui_t g;

        start(&g, ZEROS, STOCK);
        g.skip = saved;
        ask(&g);
        CHECK(g.shown == (run == 1), "start %d: shown %d times", run, g.shown);
        g.skip = saved = BASE_OURS_VER;
        for (int i = 0; i < 100; i++) {
            keepalive(&g, ZEROS);
            ask(&g);
        }
        CHECK(g.shown == (run == 1), "start %d, after Skip this version: shown %d times", run, g.shown);
    }
}

/* Settled, but a write to the base goes on or something else has the screen: it waits, and comes up once after. While
 * it waits nothing is taken as shown */
static void waits(void) {
    for (int why = 1; why <= 3; why++) {
        bool  flashing = why & 1, taken = why & 2;
        gui_t g;

        start(&g, ZEROS, STOCK);
        for (int i = 0; i < 20; i++) {
            CHECK(!base_notice_due(&g.notice, g.kind, g.ver, g.skip, flashing, !taken) && !g.notice.over, "flashing %d, "
                  "screen taken %d: shown, or over", flashing, taken);
        }
        ask(&g);
        ask(&g);
        CHECK(g.shown == 1, "flashing %d, screen taken %d, then neither: shown %d times", flashing, taken, g.shown);
    }
}

/* The X6100, the PC build: never, whatever version is said */
static void not_applicable(void) {
    base_notice_t n = {0};

    for (int i = 0; i < 20; i++) {
        CHECK(!base_notice_due(&n, RADIO_BASE_NA, i % 2 ? STOCK : "V1.1.9 Nov 27 2025,13:31:09", "", false, true),
              "not applicable: shown");
    }
    CHECK(n.over, "not applicable: still asked for");
}

int main(void) {
    not_answered();
    not_ours();
    ours(NOW);
    ours(AFTER);
    older();
    versions();
    flash_now();
    cancelled();
    skipped();
    skip_chosen();
    waits();
    not_applicable();
    printf("%d checks, %d failed\n", checks, fails);
    return fails != 0;
}
