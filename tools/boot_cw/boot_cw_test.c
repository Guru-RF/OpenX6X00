/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - host test of the boot sound's text (src/boot_cw.c, #289), of the callsign on the boot logo
 *  (bootanim/boot_call.c, #292) and of the versions there (bootanim/boot_ver.c, src/base_seen.h).
 *
 *  The sound: Off plays nothing; CQ CQ keys the very code bootanim keyed up to v0.3.12, at 20 WPM; the callsign and
 *  the own text in their place, CQ CQ when there is none or nothing in it to key (a CB call is keyed as any). Letters,
 *  figures, strokes, word gaps and a prosign as the keyer codes them. A text up to BOOT_CW_MAX_MS at 20 WPM; a longer
 *  one faster to fit, never past 40 WPM, then cut after a whole character and not on a stroke; nothing ever longer
 *  than bootanim's sound may be (its lead and the codec's buffer with it). The own text as Settings keeps it:
 *  capitals, one space between words, only what can be keyed, at most BOOT_CW_TEXT_MAX.
 *
 *  The logo: nothing drawn without a callsign or with nothing the font has; a callsign centred over the ring (above
 *  its first row), in the logo's gold where the font inks fully, the rest of the logo untouched; the longest
 *  callsign Settings takes fits the screen.
 *
 *  The versions: each in its own lower corner, whole when it fits, else cut and ending in "...", never in the
 *  maintainer's line between them; no version of the base gives "not known", with nothing in the versions' white. An
 *  X6100's text without its build's date, a patched or a test base's with its mark. What the base last reported, kept
 *  in a file: read back as it was, written only when it changed, gone once forgotten or when it can't be written.
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */

#include "base_seen.h"
#include "boot_call.h"
#include "boot_cw.h"
#include "boot_ver.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define W       800
#define H       480
#define LEAD_MS 1500    /* bootanim.c: the silence before the CW, */
#define MAX_MS  5700    /* the most its sound may last, */
#define BUF_MS  100     /* the codec's buffer after the last sample */

static int fails;

#define CHECK(cond, ...)                                    \
    do {                                                    \
        if (!(cond)) {                                      \
            fails++;                                        \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);     \
            printf(__VA_ARGS__);                            \
            printf("\n");                                   \
        }                                                   \
    } while (0)

/* text planned: its code, its speed and how much of it went */
static void plan(const char *text, const char *code, int dit_ms, const char *keyed) {
    boot_cw_t cw;

    CHECK(boot_cw_plan(text, &cw), "\"%s\": nothing to key", text);
    if (code) CHECK(!strcmp(cw.code, code), "\"%s\": \"%s\", not \"%s\"", text, cw.code, code);
    CHECK(cw.dit_ms == dit_ms, "\"%s\": a dit of %d ms, not %d", text, cw.dit_ms, dit_ms);
    CHECK(cw.used == strlen(keyed) && !strncmp(text, keyed, cw.used), "\"%s\": \"%.*s\" keyed, not \"%s\"", text,
          (int)cw.used, text, keyed);
    CHECK(cw.dits * cw.dit_ms <= BOOT_CW_MAX_MS, "\"%s\": %d ms", text, cw.dits * cw.dit_ms);
    CHECK(LEAD_MS + cw.dits * cw.dit_ms + BUF_MS < MAX_MS, "\"%s\": the sound past bootanim's limit", text);
}

static void clean(const char *in, const char *want) {
    char out[BOOT_CW_TEXT_MAX + 1];

    boot_cw_clean(in, out);
    CHECK(!strcmp(out, want), "clean \"%s\": \"%s\", not \"%s\"", in, out, want);
}

static void sound(void) {
    boot_cw_t cw;
    char      all[512] = "";

    /* What plays */
    CHECK(boot_cw_text(BOOT_SOUND_OFF, "ON6URE", "VVV") == NULL, "Off plays");
    CHECK(!strcmp(boot_cw_text(BOOT_SOUND_CQ, "ON6URE", "VVV"), "CQ CQ"), "CQ CQ");
    CHECK(!strcmp(boot_cw_text(BOOT_SOUND_CALL, "ON6URE", "VVV"), "ON6URE"), "the callsign");
    CHECK(!strcmp(boot_cw_text(BOOT_SOUND_CALL, "", "VVV"), "CQ CQ"), "no callsign: CQ CQ");
    CHECK(!strcmp(boot_cw_text(BOOT_SOUND_CALL, NULL, "VVV"), "CQ CQ"), "no callsign read: CQ CQ");
    CHECK(!strcmp(boot_cw_text(BOOT_SOUND_CALL, "26AT101", ""), "26AT101"), "a CB callsign");
    CHECK(!strcmp(boot_cw_text(BOOT_SOUND_TEXT, "ON6URE", "VVV DE ON6URE"), "VVV DE ON6URE"), "the own text");
    CHECK(!strcmp(boot_cw_text(BOOT_SOUND_TEXT, "ON6URE", ""), "CQ CQ"), "no own text: CQ CQ");
    CHECK(!strcmp(boot_cw_text(BOOT_SOUND_TEXT, "ON6URE", " <> "), "CQ CQ"), "nothing to key: CQ CQ");
    CHECK(!strcmp(boot_cw_text(7, "ON6URE", "VVV"), "CQ CQ"), "a choice of a later version: CQ CQ");
    CHECK(!boot_cw_plan("", &cw) && !boot_cw_plan("  <> ", &cw), "nothing planned from nothing");

    /* CQ CQ as bootanim keyed it up to v0.3.12, 3.72 s */
    plan("CQ CQ", "-.-. --.-   -.-. --.-", 60, "CQ CQ");
    boot_cw_plan("CQ CQ", &cw);
    CHECK(cw.dits == 62, "CQ CQ is %d dits", cw.dits);

    /* Callsigns and texts at 20 WPM, small letters, word gaps, what has no code left out */
    plan("ON6URE", "--- -. -.... ..- .-. .", 60, "ON6URE");
    plan("on6ure", "--- -. -.... ..- .-. .", 60, "on6ure");
    plan("K #", "-.-", 60, "K");
    plan("#K", "-.-", 60, "#K");

    /* Longer: faster to fit (3900 ms / its dits), the code the same; a CB call's figures are long, a prosign */
    plan("CX8ANM", "-.-. -..- ---.. .- -. --", 55, "CX8ANM");                    /* 70 dits */
    plan("DE  ON6URE", "-.. .   --- -. -.... ..- .-. .", 51, "DE  ON6URE");                /* 76, one word gap */
    plan("26AT101", "..--- -.... .- - .---- ----- .----", 36, "26AT101");       /* 106 */
    plan("DE ON6URE <SK>", "-.. .   --- -. -.... ..- .-. .   ...-.-", 39, "DE ON6URE <SK>");
    plan("VVV DE ON6URE", NULL, 33, "VVV DE ON6URE");
    /* At 40 WPM and still too long: cut, not on a stroke */
    plan("EA8/ON6URE/P", ". .- ---.. -..-. --- -. -.... ..- .-. .", 30, "EA8/ON6URE");
    plan("0000000000000000", NULL, 30, "000000");
    /* Every character the own text may hold, alone and in the longest text: none longer than the limit */
    for (const char *c = BOOT_CW_TEXT_CHARS; *c; c++) {
        char one[2] = {*c, 0};

        if (*c == ' ' || *c == '<' || *c == '>') continue;
        CHECK(boot_cw_plan(one, &cw) && cw.used == 1, "'%c' has no code", *c);
        for (int i = 0; i < 4; i++) strncat(all, one, sizeof(all) - strlen(all) - 1);
    }
    CHECK(boot_cw_plan(all, &cw) && cw.dit_ms == 30 && cw.dits * 30 <= BOOT_CW_MAX_MS, "everything: %d dits at %d ms",
          cw.dits, cw.dit_ms);

    /* The own text as kept */
    clean("vvv de on6ure", "VVV DE ON6URE");
    clean("  CQ   CQ  ", "CQ CQ");
    clean("QRV? 73!", "QRV? 73");
    clean("\xc3\xa9t\xc3\xa9 <SK>", "T <SK>");
    clean("ABCDEFGHIJKLMNOPQRSTU", "ABCDEFGHIJKLMNOP");
    clean("ABCDEFGHIJKLMNO PQ", "ABCDEFGHIJKLMNO");
    clean("", "");
}

static uint8_t logo[W * H * 3];

static void ground(void) {
    for (int i = 0; i < W * H; i++) {
        logo[3 * i] = 8;    /* the logo's (tools/logo/mklogo.py) */
        logo[3 * i + 1] = 9;
        logo[3 * i + 2] = 12;
    }
}

/* The box of what was drawn: false when nothing */
static int drawn(int *x1, int *y1, int *x2, int *y2, int *full) {
    int n = 0;

    *x1 = W, *y1 = H, *x2 = -1, *y2 = -1, *full = 0;
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            const uint8_t *p = logo + (y * W + x) * 3;

            if (p[0] == 8 && p[1] == 9 && p[2] == 12) continue;
            n++;
            if (x < *x1) *x1 = x;
            if (x > *x2) *x2 = x;
            if (y < *y1) *y1 = y;
            if (y > *y2) *y2 = y;
            if (p[0] == 229 && p[1] == 168 && p[2] == 35) (*full)++;
        }
    }
    return n;
}

static void call(const char *c, bool want) {
    int x1, y1, x2, y2, full;

    ground();
    CHECK(boot_call_draw(logo, W, H, c) == want, "\"%s\": drawn %d", c ? c : "(null)", !want);
    int n = drawn(&x1, &y1, &x2, &y2, &full);

    if (!want) {
        CHECK(n == 0, "\"%s\": %d pixels", c ? c : "(null)", n);
        return;
    }
    CHECK(y1 >= 4 && y2 < BOOT_CALL_BOTTOM, "\"%s\": rows %d to %d", c, y1, y2);
    CHECK(x1 >= 20 && x2 < W - 20, "\"%s\": columns %d to %d", c, x1, x2);
    CHECK(abs(x1 - (W - 1 - x2)) <= 4, "\"%s\": not centred, %d left, %d right", c, x1, W - 1 - x2);
    CHECK(full > 100, "\"%s\": %d pixels in the gold", c, full);
}

static void logo_call(void) {
    call(NULL, false);
    call("", false);
    call("#@!", false);
    call("ON6URE", true);
    call("on6ure", true);
    call("26AT101", true);
    call("EA8/ON6URE/P", true);
    call("WWWWWWWWWWWW", true);     /* the widest of Settings' 12 */
    CHECK(!boot_call_draw(logo, W, BOOT_CALL_BOTTOM - 1, "ON6URE"), "drawn on a logo too low");
}

/* The versions drawn on an empty logo, in a copy of its own */
static uint8_t *versions(const char *software, const char *base) {
    uint8_t *copy = malloc(sizeof(logo));

    ground();
    CHECK(boot_ver_draw(logo, W, H, software, base), "\"%s\", \"%s\": not drawn", software,
          base ? base : "(null)");
    memcpy(copy, logo, sizeof(logo));
    return copy;
}

/* The pixels drawn in columns x1 to x2 - 1, all of them in the versions' rows; white: those in a version's full ink */
static int corner(const uint8_t *l, int x1, int x2, int *left, int *right, int *white) {
    int n = 0;

    *left = W, *right = -1, *white = 0;
    for (int y = 0; y < H; y++) {
        for (int x = x1; x < x2; x++) {
            const uint8_t *p = l + (y * W + x) * 3;

            if (p[0] == 8 && p[1] == 9 && p[2] == 12) continue;
            CHECK(y >= BOOT_VER_TOP && y < BOOT_VER_BOTTOM, "a version drawn at %d, %d", x, y);
            n++;
            if (x < *left) *left = x;
            if (x > *right) *right = x;
            *white += p[0] == 241 && p[1] == 245 && p[2] == 249;
        }
    }
    return n;
}

static bool same(uint8_t *a, uint8_t *b) {
    bool eq = !memcmp(a, b, sizeof(logo));

    free(a);
    free(b);
    return eq;
}

static void shortened(const char *base, const char *want) {
    char out[64];

    boot_ver_short(base, out, sizeof(out));
    CHECK(!strcmp(out, want), "the base \"%s\": \"%s\", not \"%s\"", base, out, want);
}

static void logo_versions(void) {
    static const char *bases[] = {"1.0.8", "1.2.4", "1.2.4-rfg1", "1.2.4-rfg0", "1.2.4-rfg10", "1.2.4-f57b812",
                                  "V1.1.8 Sep 15 2024,15:22:37", "V1.1.9 Nov 27 2025,tx1a2-test",
                                  "WWWWWWWWWWWWWWWWWWWW"};
    int      l, r, white, n;
    uint8_t *v;

    shortened("1.2.4-rfg1", "1.2.4-rfg1");
    shortened("1.2.4-rfg0", "1.2.4-rfg0");
    shortened("V1.1.8 Sep 15 2024,15:22:37", "V1.1.8");
    shortened("V1.1.9 Nov 27 2025,tx1a2-test", "V1.1.9,tx1a2-test");
    shortened("V1.1.6 Aug 24 2023,r13", "V1.1.6,r13");
    shortened("", "");

    /* Each in its corner, up to the margin, and nothing between them, where the maintainer's line is */
    for (size_t i = 0; i < sizeof(bases) / sizeof(bases[0]); i++) {
        v = versions("v0.3.15", bases[i]);
        n = corner(v, 0, BOOT_VER_LEFT, &l, &r, &white);
        CHECK(n > 200 && l >= 22 && l <= 24 && white > 50, "software: %d pixels from column %d, %d white", n, l, white);
        n = corner(v, BOOT_VER_RIGHT, W, &l, &r, &white);
        CHECK(n > 200 && r <= 777 && r >= 774 && white > 50, "\"%s\": %d pixels up to column %d, %d white", bases[i],
              n, r, white);
        CHECK(!corner(v, BOOT_VER_LEFT, BOOT_VER_RIGHT, &l, &r, &white), "\"%s\": out of its corner", bases[i]);
        free(v);
    }
    CHECK(!same(versions("v0.3.15", "1.0.8"), versions("v0.3.15", "1.0.7")), "1.0.8 and 1.0.7 look the same");
    CHECK(!same(versions("v0.3.15", "1.2.4-rfg0"), versions("v0.3.15", "1.2.4")), "1.2.4-rfg0 looks as 1.2.4");
    CHECK(!same(versions("v0.3.15", "1.2.4-rfg1"), versions("v0.3.15", "1.2.4-rfg0")), "rfg1 and rfg0 look the same");
    CHECK(!same(versions("v0.3.15", "1.0.8"), versions("v0.3.16", "1.0.8")), "v0.3.15 and v0.3.16 look the same");

    /* The longest of our builds whole; a longer text is the longest start of it that fits, with "..." */
    CHECK(!same(versions("v0", "1.2.4-f57b812"), versions("v0", "1.2.4-f57b8...")), "1.2.4-f57b812 is cut");
    n = 0;
    for (int k = 1; k < 17; k++) {
        char cut[32];

        snprintf(cut, sizeof(cut), "%.*s...", k, "V1.1.9,tx1a2-test");
        if (same(versions("v0", "V1.1.9 Nov 27 2025,tx1a2-test"), versions("v0", cut)) && !n) n = k;
    }
    CHECK(n >= 9, "the test base's version is cut after %d characters", n);

    /* Not known: said so, in the label's colour, and no version */
    CHECK(same(versions("v0.3.15", NULL), versions("v0.3.15", "")), "no text and an empty one differ");
    v = versions("v0.3.15", "");
    n = corner(v, BOOT_VER_RIGHT, W, &l, &r, &white);
    CHECK(n > 400 && white == 0 && l > BOOT_VER_RIGHT && r <= 777, "not known: %d pixels, %d white", n, white);
    n = corner(v, 0, BOOT_VER_LEFT, &l, &r, &white);
    CHECK(white > 50, "not known: the software's version is gone");
    free(v);

    /* A base's text is its own: every printable character is there to draw it */
    for (char c = '!'; c <= '~'; c++) {
        char one[3] = {'1', c, 0};

        CHECK(!same(versions("v0", one), versions("v0", "1")), "'%c' has no glyph", c);
    }
    ground();
    CHECK(!boot_ver_draw(logo, 640, H, "v0.3.15", "1.0.8") && !corner(logo, 0, W, &l, &r, &white),
          "drawn on a logo of another size");
}

static void seen(const char *path, const char *want, const char *when) {
    char text[BASE_SEEN_MAX];
    bool got = base_seen_read(path, text, sizeof(text));

    CHECK(got == (want[0] != '\0') && !strcmp(text, want), "%s: \"%s\", not \"%s\"", when, text, want);
}

static void base_reported(void) {
    char        dir[] = "/tmp/x6100-boot-XXXXXX", folder[64], path[96], part[128];
    struct stat a, b;
    FILE       *f;

    if (!mkdtemp(dir)) {
        CHECK(false, "no folder in /tmp");
        return;
    }
    snprintf(folder, sizeof(folder), "%s/x6100", dir);
    snprintf(path, sizeof(path), "%s/base_version", folder);
    snprintf(part, sizeof(part), "%s.part", path);
    seen(path, "", "never reported");
    base_seen_forget(path);
    base_seen_save(path, "1.0.8");              /* its folder is not there yet */
    seen(path, "1.0.8", "reported");
    CHECK(stat(path, &a) == 0, "no file");
    base_seen_save(path, "1.0.8");
    CHECK(stat(path, &b) == 0 && a.st_ino == b.st_ino && a.st_mtim.tv_nsec == b.st_mtim.tv_nsec,
          "the same written again");
    base_seen_save(path, "1.2.4-rfg0");
    seen(path, "1.2.4-rfg0", "another base");
    CHECK(access(part, F_OK) != 0, "the file on its way is left there");
    base_seen_save(path, "");
    base_seen_save(path, "?");
    base_seen_save(path, "\xff\xff\xff");
    seen(path, "1.2.4-rfg0", "no version in what was read");
    base_seen_save(path, "V1.1.8 Sep 15 2024,15:22:37");
    seen(path, "V1.1.8 Sep 15 2024,15:22:37", "an X6100's");
    base_seen_save(path, "1.0.7\n\x01rest");
    seen(path, "1.0.7", "a text cut at what can't be printed");
    base_seen_forget(path);
    seen(path, "", "forgotten");

    /* It can't be written: the one before is not true any more */
    base_seen_save(path, "1.0.8");
    mkdir(part, 0755);
    base_seen_save(path, "1.2.4-rfg0");
    seen(path, "", "a new one that could not be written");
    rmdir(part);

    /* A file of any other making: never more than its first line's start */
    if ((f = fopen(path, "w"))) {
        for (int i = 0; i < 5000; i++) fputc('9', f);
        fclose(f);
    }
    char text[BASE_SEEN_MAX];
    CHECK(base_seen_read(path, text, sizeof(text)) && strlen(text) == sizeof(text) - 1, "a long line: %zu",
          strlen(text));
    unlink(path);
    rmdir(folder);
    CHECK(rmdir(dir) == 0, "%s is not empty", dir);
}

/* --draw in.rgb out.rgb CALL [SOFTWARE BASE]: CALL, and the versions, on a logo, to look at */
static int draw(const char *in, const char *out, const char *c, const char *software, const char *base) {
    FILE *f = fopen(in, "rb");

    if (!f || fread(logo, 1, sizeof(logo), f) != sizeof(logo)) return 1;
    fclose(f);
    boot_call_draw(logo, W, H, c);
    if (software) boot_ver_draw(logo, W, H, software, base);
    f = fopen(out, "wb");
    if (!f || fwrite(logo, 1, sizeof(logo), f) != sizeof(logo)) return 1;
    return fclose(f) != 0;
}

int main(int argc, char **argv) {
    if ((argc == 5 || argc == 7) && !strcmp(argv[1], "--draw"))
        return draw(argv[2], argv[3], argv[4], argc == 7 ? argv[5] : NULL, argc == 7 ? argv[6] : NULL);
    sound();
    logo_call();
    logo_versions();
    base_reported();
    printf("%s\n", fails ? "boot_cw: FAILED" : "boot_cw: all passed");
    return fails != 0;
}
