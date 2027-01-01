/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - base_flash.c's pieces on their own, on this computer (tools/base_update/test/run.sh builds it with the
 *  stub headers): SHA-256 against FIPS 180-2's test vectors, the packet CRC against CRC-16/XMODEM's check value and
 *  against Xiegu's own Xmodem::crc16 as disassembled from x6200_ui_v100 1.0.8 (2000 random packets), the packet's
 *  frame, and the file check: the base files known here taken (when build/base_update has them), anything else refused;
 *  and OpenX6X00's own: a file named as one (src/base_ours.h) is taken when it is a line of the list, the writer's or
 *  one given with --list, and refused otherwise, gdyuldin's own v1.2.4 with it. The release the GUI's start offers
 *  (BASE_OURS_VER) is the list's first of ours. And the two rules before an X6200's base is written (src/base_gate.h):
 *  which file it takes by its version, and the external supply read from its packets; an X6100's takes every file of
 *  its own, whatever version it says.
 */

#define main base_flash_main
#include "../base_flash.c"
#undef main
#include "../../../src/base_wait.h"

/* gdyuldin's own v1.2.4, the base before OpenX6X00's: nobody's list has it */
#define HIS_1_2_4 "e0739981755ff97ec9625c4bcc557b6d7d96a5a5faff547052c38a1fad29594b"

/* Xmodem::crc16 (x6200_ui_v100 1.0.8, 0x9adf4): for each data bit, MSB first, the register shifted, the polynomial
 * folded in once if its top bit was set and once if the data bit is */
static uint16_t xiegu_crc16(const uint8_t *p, unsigned n, uint32_t poly) {
    uint32_t r = 0;

    for (unsigned i = 0; i < n; i++)
        for (int m = 0x80; m; m >>= 1) {
            uint32_t top = r & 0x8000;

            r <<= 1;
            if (top)
                r ^= poly;
            if (p[i] & m)
                r ^= poly;
        }
    return (uint16_t)r;
}

static int fails;

static void expect(bool ok, const char *what) {
    printf("%s  %s\n", ok ? "pass" : "FAIL", what);
    fails += !ok;
}

/* A file of len bytes, no plain ARM image, its content by seed; its SHA-256 in sum */
static bool make_file(const char *name, long len, int seed, char sum[65]) {
    FILE    *f = fopen(name, "wb");
    uint8_t *d = malloc(len);
    bool     ok;

    for (long i = 0; d && i < len; i++) d[i] = 0x5a ^ (uint8_t)(i * 131 + seed);
    ok = f && d && fwrite(d, 1, len, f) == (size_t)len;
    if (f) fclose(f);
    if (ok) sha256_hex(d, len, sum);
    free(d);
    return ok;
}

/* The verdict on a file: taken or not, --unknown-ok or not, and what --identify calls it */
static bool taken(const char *name, bool unknown, const char *ver) {
    bool ok;

    image      = NULL;
    image_ver  = NULL;
    unknown_ok = unknown;
    ok         = load(name) == 0;
    free(image);
    unknown_ok = false;
    if (ver && (!image_ver || strcmp(image_ver, ver))) {
        printf("      %s is \"%s\", not \"%s\"\n", name, image_ver ? image_ver : "", ver);
        return !ok;                             /* not as expected, whichever way the caller asks */
    }
    return ok;
}

/* A packet of len bytes with the supply at tenths of a volt, its CRC given: the one the GUI's own library makes of these
 * bytes at 13.0 V (calc_crc32 of aether-x6100-control, the same in the X6200's), or 0 for packet_crc's */
static void make_packet(uint8_t *p, size_t len, int tenths, uint32_t crc) {
    for (size_t i = 0; i < len; i++) p[i] = (uint8_t)(i * 7 + 3);
    memcpy(p, packet_start, sizeof(packet_start));
    p[len - PACKET_SUPPLY] = (uint8_t)tenths;
    if (!crc) crc = packet_crc(p, len - 4);
    for (int i = 0; i < 4; i++) p[len - 4 + i] = (uint8_t)(crc >> (8 * i));
}

/* n bytes as SLIP has them, into out: how many */
static size_t slip(const uint8_t *p, size_t n, uint8_t *out) {
    size_t k = 0;

    for (size_t i = 0; i < n; i++) {
        bool esc = p[i] == 0xc0 || p[i] == 0xdb;

        if (esc) out[k++] = 0xdb;
        out[k++] = !esc ? p[i] : p[i] == 0xc0 ? 0xdc : 0xdd;
    }
    return k;
}

/* The two rules before an X6200's base is written (src/base_gate.h), as the notice, the window and the writer ask
 * them; and the writer's first on an X6100, which has neither */
static void gate_tests(void) {
    static const struct { const char *base; bool first; } bases[] = {
        {"1.0.7", true}, {"1.0.6", true}, {"1.0.3", true}, {"1.0.0", true}, {"0.9.9", true}, {"V1.0.7", true},
        {"1.0.7-rfg1", true}, {"?", true}, {"", true}, {"1.0", true}, {"1..8", true}, {"rfg10", true},
        {"1.0.8", false}, {"V1.0.8", false}, {"1.0.9", false}, {"1.0.10", false}, {"1.1.0", false}, {"1.2.4", false},
        {"1.2.4-rfg10", false}, {"1.2.4-f57b812", false}, {"2.0.0", false},
    };
    static const char *others[] = {BASE_OURS_VER, "1.2.4-rfg3", "9.9.9-rfg1", "1.0.7", "1.0.6", "1.0.9", "unknown"};
    static const char *x6100_files[] = {"V1.1.8", "V1.1.9", "V1.1.9-tx1a2-test", "unknown"};
    static const struct { size_t len; uint32_t crc; const char *what; } form[] = {
        {552, 0x593a5eae, "an X6200 base's packets, 552 bytes"},
        {2088, 0xe2d2aff5, "an X6200 base's before 1.0.7, 2088 bytes"},
    };
    static uint8_t p[PACKET_MAX], s[2 * PACKET_MAX];
    char           what[160];
    bool           takes = true;

    for (size_t i = 0; i < sizeof(bases) / sizeof(bases[0]); i++) {
        bool first = bases[i].first, ok = base_gate_first(bases[i].base) == first;

        ok = ok && !strcmp(base_gate_offer(bases[i].base), first ? "1.0.8" : BASE_OURS_VER);
        ok = ok && base_gate_file(bases[i].base, "1.0.8");
        for (size_t k = 0; k < sizeof(others) / sizeof(others[0]); k++)
            ok = ok && base_gate_file(bases[i].base, others[k]) == !first;
        snprintf(what, sizeof(what), "a base that says \"%s\" is offered %s, and takes %s", bases[i].base,
                 first ? "1.0.8" : BASE_OURS_VER, first ? "nothing else" : "any file");
        expect(ok, what);
    }
    expect(!base_gate_supply(0) && !base_gate_supply(129) && base_gate_supply(130) && base_gate_supply(138) &&
               !base_gate_supply(-1), "a write starts at 13.0 V, not at 12.9 V, at 0.0 V or without a reading");

    model = MODEL_X6100;
    for (size_t i = 0; i < 2 * sizeof(bases) / sizeof(bases[0]); i++) {
        base_runs = i % 2;                                      /* --recover has one that does not run */
        for (size_t k = 0; k < sizeof(x6100_files) / sizeof(x6100_files[0]); k++) {
            image_ver = x6100_files[k];
            takes     = takes && first_gate(bases[i / 2].base);
        }
    }
    expect(takes, "an X6100's base takes its files whatever version it says, older than 1.0.8 or none at all");
    model     = MODEL_X6200;
    base_runs = false;
    image_ver = NULL;

    for (size_t i = 0; i < sizeof(form) / sizeof(form[0]); i++) {
        size_t len = form[i].len;
        bool   ok;

        make_packet(p, len, 130, form[i].crc);
        ok = packet_supply(p, len) == 130 && packet_supply(p, len - 1) < 0;
        ok = ok && packet_supply(s, slip(p, len, s)) == 130;
        make_packet(p, len, 0, 0);
        ok = ok && packet_supply(p, len) == 0;
        make_packet(p, len, 192, 0);                            /* 0xc0, which SLIP escapes */
        ok = ok && packet_supply(p, len) == 192 && packet_supply(s, slip(p, len, s)) == 192;
        make_packet(p, len, 130, form[i].crc);
        for (size_t at = 4; ok && at < len; at += 97) {         /* a byte read wrong, the supply's own with it */
            p[at] ^= 0x10;
            ok = packet_supply(p, len) < 0;
            p[at] ^= 0x10;
        }
        p[len - PACKET_SUPPLY] = 138;
        ok = ok && packet_supply(p, len) < 0;
        snprintf(what, sizeof(what), "the supply is read from %s, by the CRC of the GUI's library", form[i].what);
        expect(ok, what);
    }
    model = MODEL_NONE;
}

int main(int argc, char **argv) {
    char    h[65];
    uint8_t pkt[1029], blk[1024];

    /* The window uses elapsed monotonic time, including a late tick or time spent closed. */
    const struct { double elapsed; const char *want; } wait[] = {
        {0, "3:00"}, {1, "2:59"}, {120.7, "1:00"}, {121, "0:59"},
        {179.999, "0:01"}, {180, "0:00"}, {200, "0:00"},
    };
    for (size_t i = 0; i < sizeof(wait) / sizeof(wait[0]); i++) {
        char left[16], what[80];

        base_wait_time(left, sizeof(left), wait[i].elapsed);
        snprintf(what, sizeof(what), "X6200 at %.3f s after write: %s left", wait[i].elapsed, wait[i].want);
        expect(!strcmp(left, wait[i].want), what);
    }

    clock_gettime(CLOCK_MONOTONIC, &t0);
    sha256_hex((const uint8_t *)"abc", 3, h);
    expect(!strcmp(h, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"), "SHA-256 of \"abc\"");
    sha256_hex((const uint8_t *)"", 0, h);
    expect(!strcmp(h, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"), "SHA-256 of \"\"");
    const char *m = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
    sha256_hex((const uint8_t *)m, strlen(m), h);
    expect(!strcmp(h, "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1"), "SHA-256 of the 448-bit vector");

    memset(blk, 0, sizeof(blk));
    memcpy(blk, "123456789", 9);
    expect(xiegu_crc16(blk, 9, 0x1021) == 0x31c3, "Xiegu's CRC gives CRC-16/XMODEM's check value 0x31c3");

    bool same = true;
    srand(7);
    for (int t = 0; t < 2000 && same; t++) {
        for (int i = 0; i < 1024; i++)
            blk[i] = (uint8_t)rand();
        put_packet((uint8_t)(t + 1), blk, pkt);
        uint16_t x = xiegu_crc16(blk, 1024, 0x1021);
        same = pkt[0] == 0x02 && pkt[1] == (uint8_t)(t + 1) && pkt[2] == (uint8_t)~(t + 1) &&
               !memcmp(pkt + 3, blk, 1024) && pkt[1027] == x >> 8 && pkt[1028] == (x & 0xff);
    }
    expect(same, "2000 packets: STX, number, complement, data, Xiegu's CRC high byte first");

    gate_tests();

    /* base_flash's known[] and the release list: the same files, both ways (argv[1]: base_releases.txt) */
    FILE *rf = argc > 1 ? fopen(argv[1], "r") : NULL;
    if (rf) {
        char   line[600], first[16] = "";
        size_t n_known = 0, in_list = 0, offered = 0;
        bool   all = true, his = false;

        for (size_t k = 0; k < sizeof(known) / sizeof(known[0]); k++)    /* the list is the X6200's */
            n_known += known[k].model == MODEL_X6200;

        while (fgets(line, sizeof(line), rf)) {
            char ver[16], built[16], name[80], sha[80];
            long size;

            if (line[0] == '#' || sscanf(line, "%15s %15s %79s %ld %79s", ver, built, name, &size, sha) != 5) continue;
            bool found = false;
            for (size_t k = 0; k < sizeof(known) / sizeof(known[0]); k++)
                if (known[k].model == MODEL_X6200 && !strncmp(known[k].name, name, strlen(name)) && known[k].size == size &&
                    !strcmp(known[k].sha256, sha) && !strcmp(known[k].ver, ver))
                    found = true;
            if (!found) printf("      %s %s is in the list but not in base_flash's known[]\n", ver, name);
            all = all && found;
            his = his || !strcmp(sha, HIS_1_2_4);
            if (!first[0] && base_file_ours(name)) snprintf(first, sizeof(first), "%s", ver);
            offered += base_ours_now(name, ver);
            in_list++;
        }
        fclose(rf);
        for (size_t k = 0; k < sizeof(known) / sizeof(known[0]); k++) his = his || !strcmp(known[k].sha256, HIS_1_2_4);
        expect(all && in_list == n_known, "base_flash's known[] and base_releases.txt: the same files");
        expect(!his, "gdyuldin's own v1.2.4 is in neither list");
        expect(!strcmp(first, BASE_OURS_VER) && offered == 1, "the release the GUI's start offers (src/base_ours.h, "
                                                              "BASE_OURS_VER) is the list's first of OpenX6X00's own");
    }
    /* OpenX6X00's own (the base screen's label): all its releases are ordinary X6200 files; and no
     * file named as Xiegu names its files */
    static const struct { const char *ver; long size; const char *sha; } own[] = {
        {"1.2.4-rfg3", 690208, "454dba83697b75a7975490dcd5c7c3156327e768627c90476c788d945e97af20"},
        {"1.2.4-rfg1", 690272, "f739861151f32f7385c96d686d7dd5f4188146c11d12f157b1f1ee85a88b52cc"},
        {"1.2.4-rfg0", 680176, "9aad3696791e3c12bc6f01f937823468433f186e892065117f31b369104a813c"},
    };
    bool ours[sizeof(own) / sizeof(own[0])] = {false}, xiegus = false;
    for (size_t k = 0; k < sizeof(known) / sizeof(known[0]); k++) {
        bool o = base_file_ours(known[k].name);

        for (size_t i = 0; i < sizeof(own) / sizeof(own[0]); i++) {
            char name[40];

            snprintf(name, sizeof(name), "x6200_bb_fw_%s.xgf ", own[i].ver);
            if (!strncmp(known[k].name, name, strlen(name)))
                ours[i] = o && known[k].model == MODEL_X6200 && !known[k].test && known[k].size == own[i].size &&
                          !strcmp(known[k].ver, own[i].ver) && !strcmp(known[k].sha256, own[i].sha);
        }
        if (!strncmp(known[k].name, "x6200_mcu_", 10) || known[k].model == MODEL_X6100)
            xiegus = xiegus || o;
    }
    expect(ours[0], "OpenX6X00's base 1.2.4-rfg3 is known, and is OpenX6X00's");
    expect(ours[1], "      and 1.2.4-rfg1, the release before it");
    expect(ours[2], "      and 1.2.4-rfg0");
    expect(!xiegus && !base_file_ours("x6200_mcu_20300101000000.xgf"), "Xiegu's files are not OpenX6X00's");
    expect(base_file_ours("x6200_bb_fw.xgf") && base_file_ours("X6200_BB_FW_1.2.4.XGF") &&
               !base_file_ours("renamed.xgf") && !base_file_ours("my_x6200_bb_fw.xgf") && !base_file_ours("x6200_bb_f"),
           "a file is named as OpenX6X00's by its name's start, in capitals or not");

    test_ok = true;                             /* each file given is known (a test build too, with --test-ok) */
    for (int i = 2; i < argc; i++) {
        image = NULL;
        expect(load(argv[i]) == 0, argv[i]);
        free(image);
    }
    test_ok = false;
    FILE *f = fopen("units_junk.xgf", "wb");     /* in the directory run.sh works in */
    model   = MODEL_X6200;                      /* on an X6200 */
    if (f) {
        for (int i = 0; i < 32768; i++)
            fputc(rand(), f);
        fclose(f);
        expect(load("units_junk.xgf") < 0, "a file not Xiegu's is refused");
        /* --unknown-ok takes it, unless it is named for another radio */
        unknown_ok = true;
        image      = NULL;
        expect(load("units_junk.xgf") == 0, "--unknown-ok takes an unknown file that passes the checks");
        free(image);
        rename("units_junk.xgf", "XIEGU_X6100_units_junk.xgf");
        image = NULL;
        expect(load("XIEGU_X6100_units_junk.xgf") < 0, "an X6100 base file is refused, --unknown-ok or not");
        rename("XIEGU_X6100_units_junk.xgf", "g90_units_junk.xgf");
        image = NULL;
        expect(load("g90_units_junk.xgf") < 0, "a G90 base file is refused, --unknown-ok or not");
        unknown_ok = false;

        /* On an X6100: the X6200's names refused, its own taken with --unknown-ok */
        model      = MODEL_X6100;
        unknown_ok = true;
        rename("g90_units_junk.xgf", "x6200_mcu_20300101000000.xgf");
        image = NULL;
        expect(load("x6200_mcu_20300101000000.xgf") < 0, "on an X6100, an X6200 base file is refused, --unknown-ok or not");
        rename("x6200_mcu_20300101000000.xgf", "X6100_BBFW_units_junk.xgf");
        image = NULL;
        expect(load("X6100_BBFW_units_junk.xgf") == 0, "on an X6100, --unknown-ok takes an unknown X6100 file");
        free(image);
        unknown_ok = false;
        image      = NULL;
        expect(load("X6100_BBFW_units_junk.xgf") < 0, "on an X6100, an unknown file is refused without --unknown-ok");
        remove("X6100_BBFW_units_junk.xgf");
    }

    /* Named as OpenX6X00's own, but none of its releases: refused, --unknown-ok or not, and --identify says so with
     * the SHA-256 (the screen's REFUSED row). Its own name and size with another content; gdyuldin's own v1.2.4 as he
     * names and sizes it; one in capitals. The same content under another name is an unknown file as any other */
    {
        static const struct { const char *name; long len; } no[] = {
            {"x6200_bb_fw_1.2.4-rfg3.xgf", 690208},
            {"x6200_bb_fw_1.2.4-rfg1.xgf", 690272},
            {"x6200_bb_fw_1.2.4-rfg0.xgf", 680176},
            {"x6200_bb_fw_v1.2.4.xgf", 679344},
            {"x6200_bb_fw.xgf", 679344},
            {"X6200_BB_FW_1.2.4.XGF", 679344},
        };
        char what[200], sum[65];

        model = MODEL_X6200;
        for (size_t k = 0; k < sizeof(no) / sizeof(no[0]); k++) {
            if (!make_file(no[k].name, no[k].len, 7, sum)) continue;
            snprintf(what, sizeof(what), "%s of %ld bytes, none of OpenX6X00's releases, is refused, --unknown-ok or "
                                         "not", no[k].name, no[k].len);
            expect(!taken(no[k].name, false, "refused") && !taken(no[k].name, true, "refused") &&
                       !strcmp(image_sha, sum), what);
            rename(no[k].name, "units_renamed.xgf");
            expect(!taken("units_renamed.xgf", false, NULL) && taken("units_renamed.xgf", true, "unknown"),
                   "      the same content under a name of its own: an unknown file");
            remove("units_renamed.xgf");
        }
    }

    /* A release newer than known[], by --list (ours.txt, x6x00-base-fetch's): taken by its size and SHA-256 */
    {
        static const char *NEW = "x6200_bb_fw_9.9.9-rfg3.xgf", *L = "units_ours.txt";
        char               sum[65];
        FILE              *l;

        /* ours.txt with one line, ver NAME size sha */
        #define LIST(ver, name, size, sha) \
            do { \
                if ((l = fopen(L, "w"))) { \
                    fprintf(l, "# ours.txt\n\nnot a line\n%s 2030-01-01 %s %ld %s - - -\n", ver, name, (long)(size), sha); \
                    fclose(l); \
                } \
            } while (0)

        model = MODEL_X6200;
        if (make_file(NEW, 680192, 11, sum)) {
            LIST("9.9.9-rfg3", NEW, 680192, sum);
            expect(!taken(NEW, false, "refused"), "a newer release of OpenX6X00's without --list is refused");
            more_list = L;
            expect(taken(NEW, false, "9.9.9-rfg3"), "a newer release of OpenX6X00's, its line in --list: taken, no "
                                                    "--unknown-ok");
            rename(NEW, "units_renamed.xgf");
            expect(taken("units_renamed.xgf", false, "9.9.9-rfg3"), "      under another name too: its SHA-256 says it");
            rename("units_renamed.xgf", NEW);
            model = MODEL_X6100;
            expect(!taken(NEW, true, NULL), "      but not on an X6100");
            model = MODEL_X6200;
            LIST("9.9.9-rfg3", NEW, 680192, "9aad3696791e3c12bc6f01f937823468433f186e892065117f31b369104a813c");
            expect(!taken(NEW, true, "refused"), "      refused when the line has another SHA-256");
            LIST("9.9.9-rfg3", NEW, 680176, sum);
            expect(!taken(NEW, true, "refused"), "      or another size");
            LIST("1.2.4-rfg3", NEW, 680192, sum);
            expect(!taken(NEW, true, "refused"), "      or the version of a release known[] has: known[]'s sum stands");
            LIST("1.2.4-rfg1", NEW, 680192, sum);
            expect(!taken(NEW, true, "refused"), "      also of an older one");
            LIST("1.2.4", NEW, 680192, sum);
            expect(!taken(NEW, true, "refused"), "      or no version of OpenX6X00's (no -rfg)");
            LIST("9.9.9-rfg3", "x6200_mcu_20300101000000.xgf", 680192, sum);
            expect(!taken(NEW, true, "refused"), "      or the name of a file of Xiegu's");
            more_list = "units_no_such_list.txt";
            expect(!taken(NEW, true, "refused"), "      or when the list is not there");
            /* The checks an unknown file gets, a listed one gets too */
            remove(NEW);
            more_list = L;
            if (make_file(NEW, 917520, 11, sum)) {
                LIST("9.9.9-rfg3", NEW, 917520, sum);
                expect(!taken(NEW, false, NULL), "      or a file over 896 KiB, listed or not");
            }
            remove(NEW);
        }
        #undef LIST
        more_list = NULL;
        remove(L);
    }

    /* Unknown sizes: the X6200's application area is 896 KiB, the X6100's 512 KiB; one 16-byte block more is refused */
    {
        static const struct { model_t m; long len; bool ok; const char *what; } sz[] = {
            {MODEL_X6200, 679344, true, "on an X6200, --unknown-ok takes a file of 679344 bytes"},
            {MODEL_X6200, 917504, true, "on an X6200, --unknown-ok takes a file of 896 KiB"},
            {MODEL_X6200, 917520, false, "on an X6200, a file over 896 KiB is refused"},
            {MODEL_X6200, 679340, false, "on an X6200, a size not a multiple of 16 is refused"},
            {MODEL_X6100, 524288, true, "on an X6100, --unknown-ok takes a file of 512 KiB"},
            {MODEL_X6100, 524304, false, "on an X6100, a file over 512 KiB is refused"},
        };
        unknown_ok = true;
        for (size_t k = 0; k < sizeof(sz) / sizeof(sz[0]); k++) {
            const char *name = sz[k].m == MODEL_X6100 ? "X6100_BBFW_units_size.xgf" : "units_size.xgf";
            FILE       *g    = fopen(name, "wb");
            if (!g) continue;
            for (long i = 0; i < sz[k].len; i++)
                fputc(0x5a ^ (int)(i * 131), g);   /* not a plain ARM image: no 0x2000xxxx stack, no 0x08xxxxxx reset */
            fclose(g);
            model = sz[k].m;
            image = NULL;
            expect((load(name) == 0) == sz[k].ok, sz[k].what);
            free(image);
            remove(name);
        }
        unknown_ok = false;
    }

    /* Each radio's known files on the other refused, the test build only with --test-ok (argv: the files given, matched
     * by their sums) */
    for (int i = 2; i < argc; i++) {
        size_t k;
        FILE  *g = fopen(argv[i], "rb");
        long   len;
        uint8_t *d;
        char   sum[65];

        if (!g) continue;
        fseek(g, 0, SEEK_END);
        len = ftell(g);
        rewind(g);
        d = malloc(len);
        if (!d || fread(d, 1, len, g) != (size_t)len) { fclose(g); free(d); continue; }
        fclose(g);
        sha256_hex(d, len, sum);
        free(d);
        for (k = 0; k < sizeof(known) / sizeof(known[0]); k++)
            if (!strcmp(known[k].sha256, sum)) break;
        if (k == sizeof(known) / sizeof(known[0])) continue;
        char what[300];

        model = known[k].model == MODEL_X6100 ? MODEL_X6200 : MODEL_X6100;
        unknown_ok = true, test_ok = true, image = NULL;
        snprintf(what, sizeof(what), "%s refused on the other radio, --unknown-ok or not", known[k].ver);
        expect(load(argv[i]) < 0, what);
        model = known[k].model, unknown_ok = false, test_ok = false, image = NULL;
        snprintf(what, sizeof(what), "%s %s", known[k].ver, known[k].test ? "refused without --test-ok" : "taken on its own radio");
        expect(known[k].test ? load(argv[i]) < 0 : load(argv[i]) == 0, what);
        free(image);
        if (known[k].test) {
            test_ok = true, image = NULL;
            snprintf(what, sizeof(what), "%s taken with --test-ok", known[k].ver);
            expect(load(argv[i]) == 0, what);
            free(image);
            test_ok = false;
        }
    }
    model = MODEL_NONE;
    printf("%s\n", fails ? "UNIT TESTS FAILED" : "unit tests: all pass");
    return fails != 0;
}
