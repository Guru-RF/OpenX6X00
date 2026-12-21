/*
 * Host test of when the X6200's notice comes up that its base is not OpenX6X00's (src/base_notice_rule.h), from the
 * reads of the base's info block on (src/hw/x6200/ext_page.c, ext_page_base; see the Makefile). A start of the GUI
 * reads as hw_x6200.c does, once at the start and once with each of the next ten keepalive blocks while none is
 * answered, and the notice is asked for after every one, as base_notice.c asks each second:
 *  - still looking: no read answered yet, the start's or the first nine after it: no notice
 *  - answered, but not ours (zeros, 0xFF, another rate, a later layout): settled at once, the notice; also when only a
 *    later read is answered
 *  - none answered at all: the notice after the tenth, not before
 *  - ours at the start, or found with any of the ten: no notice then, nor later whatever is read
 *  - Cancel remembered: shown once, it does not come up again in that start; the next start has it again
 *  - it waits for a write to the base to end, and for the screen to be free, and comes up once after them
 *  - a radio it does not apply to (the X6100): never
 */
#include "base_notice_rule.h"
#include "ext_page.h"

#include <stdio.h>
#include <string.h>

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
    g->shown += base_notice_due(&g->notice, g->kind, false, true);
}

/* hw_x6200.c's ext_start, then its ext_keepalive */
static void start(gui_t *g, answer_t a) {
    memset(g, 0, sizeof(*g));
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

    start(&g, NOTHING);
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

            start(&g, at ? NOTHING : a);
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

/* Our base, found at the start or with read at after it: never, whatever is read or said after */
static void ours(void) {
    for (int at = 0; at <= AGAIN; at++) {
        gui_t g;

        start(&g, at ? NOTHING : OURS);
        for (int i = 1; i <= at; i++) {
            ask(&g);
            keepalive(&g, i == at ? OURS : NOTHING);
        }
        ask(&g);
        CHECK(g.kind == RADIO_BASE_OURS && !g.shown, "ours at read %d: kind %d, shown %d", at, g.kind, g.shown);
        for (int i = 0; i < 2 * AGAIN; i++) {
            keepalive(&g, i % 2 ? NOTHING : ZEROS);
            ask(&g);
        }
        CHECK(g.kind == RADIO_BASE_OURS && !g.shown, "ours at read %d, later: kind %d, shown %d", at, g.kind, g.shown);
        g.kind = RADIO_BASE_NOT_OURS;
        ask(&g);
        CHECK(!g.shown, "ours at read %d: the notice after all", at);
    }
}

/* Shown and closed: not again in this start, however long it is asked for. The next start has it again */
static void cancelled(void) {
    gui_t g;

    for (int run = 1; run <= 2; run++) {
        start(&g, ZEROS);
        ask(&g);
        CHECK(g.shown == 1, "start %d: shown %d times", run, g.shown);
        for (int i = 0; i < 100; i++) {
            keepalive(&g, ZEROS);
            ask(&g);
        }
        CHECK(g.shown == 1 && g.notice.over, "start %d, after Cancel: shown %d times", run, g.shown);
    }
}

/* Settled, but a write to the base goes on or something else has the screen: it waits, and comes up once after. While
 * it waits nothing is taken as shown */
static void waits(void) {
    for (int why = 1; why <= 3; why++) {
        bool  flashing = why & 1, taken = why & 2;
        gui_t g;

        start(&g, ZEROS);
        for (int i = 0; i < 20; i++) {
            CHECK(!base_notice_due(&g.notice, g.kind, flashing, !taken) && !g.notice.over, "flashing %d, screen taken "
                  "%d: shown, or over", flashing, taken);
        }
        ask(&g);
        ask(&g);
        CHECK(g.shown == 1, "flashing %d, screen taken %d, then neither: shown %d times", flashing, taken, g.shown);
    }
}

/* The X6100, the PC build: never */
static void not_applicable(void) {
    base_notice_t n = {0};

    for (int i = 0; i < 20; i++) {
        CHECK(!base_notice_due(&n, RADIO_BASE_NA, false, true), "not applicable: shown");
    }
    CHECK(n.over, "not applicable: still asked for");
}

int main(void) {
    not_answered();
    not_ours();
    ours();
    cancelled();
    waits();
    not_applicable();
    printf("%d checks, %d failed\n", checks, fails);
    return fails != 0;
}
