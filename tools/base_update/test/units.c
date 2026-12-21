/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - base_flash.c's pieces on their own, on this computer (tools/base_update/test/run.sh builds it with the
 *  stub headers): SHA-256 against FIPS 180-2's test vectors, the packet CRC against CRC-16/XMODEM's check value and
 *  against Xiegu's own Xmodem::crc16 as disassembled from x6200_ui_v100 1.0.8 (2000 random packets), the packet's
 *  frame, and the file check: the base files known here taken (when build/base_update has them), anything else refused;
 *  and which of them the base screen calls OpenX6X00's own (src/base_ours.h).
 */

#define main base_flash_main
#include "../base_flash.c"
#undef main

#include "../../../src/base_ours.h"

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

int main(int argc, char **argv) {
    char    h[65];
    uint8_t pkt[1029], blk[1024];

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

    /* base_flash's known[] and the release list: the same files, both ways (argv[1]: base_releases.txt) */
    FILE *rf = argc > 1 ? fopen(argv[1], "r") : NULL;
    if (rf) {
        char   line[600];
        size_t n_known = 0, in_list = 0;
        bool   all = true;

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
            in_list++;
        }
        fclose(rf);
        expect(all && in_list == n_known, "base_flash's known[] and base_releases.txt: the same files");
    }
    /* OpenX6X00's own (the base screen's label): its release, an ordinary X6200 file; and no file named as Xiegu names
     * its files */
    bool ours = false, xiegus = false;
    for (size_t k = 0; k < sizeof(known) / sizeof(known[0]); k++) {
        bool o = base_file_ours(known[k].name, known[k].sha256);

        if (!strncmp(known[k].name, "x6200_bb_fw_1.2.4-rfg0.xgf ", 27))
            ours = o && known[k].model == MODEL_X6200 && !known[k].test && known[k].size == 680176 &&
                   !strcmp(known[k].ver, "1.2.4-rfg0") &&
                   !strcmp(known[k].sha256, "9aad3696791e3c12bc6f01f937823468433f186e892065117f31b369104a813c");
        if (!strncmp(known[k].name, "x6200_mcu_", 10) || known[k].model == MODEL_X6100)
            xiegus = xiegus || o;
    }
    expect(ours, "OpenX6X00's base 1.2.4-rfg0 is known, and is OpenX6X00's");
    expect(!xiegus && !base_file_ours("x6200_mcu_20300101000000.xgf", "0"), "Xiegu's files are not OpenX6X00's");
    expect(base_file_ours("renamed.xgf", BASE_OURS_1_2_4) && !base_file_ours("renamed.xgf", "0") &&
               !base_file_ours("my_x6200_bb_fw.xgf", "0"),
           "gdyuldin's v1.2.4 is OpenX6X00's by its SHA-256, another file only by its name's start");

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

    /* A file with the name and the size of OpenX6X00's own, but another SHA-256: refused as any other unknown one */
    f = fopen("x6200_bb_fw_1.2.4-rfg0.xgf", "wb");
    if (f) {
        for (int i = 0; i < 680176; i++)
            fputc(rand(), f);
        fclose(f);
        model = MODEL_X6200;
        image = NULL;
        expect(load("x6200_bb_fw_1.2.4-rfg0.xgf") < 0, "OpenX6X00's file name with another SHA-256 is refused");
        remove("x6200_bb_fw_1.2.4-rfg0.xgf");
    }

    /* Unknown sizes: the X6200's application area is 896 KiB (x6200_bb_fw v1.2.4's .xgf is 679344 bytes), the
     * X6100's 512 KiB; one 16-byte block more is refused */
    {
        static const struct { model_t m; long len; bool ok; const char *what; } sz[] = {
            {MODEL_X6200, 679344, true, "on an X6200, --unknown-ok takes a 679344-byte file (x6200_bb_fw v1.2.4's size)"},
            {MODEL_X6200, 917504, true, "on an X6200, --unknown-ok takes a file of 896 KiB"},
            {MODEL_X6200, 917520, false, "on an X6200, a file over 896 KiB is refused"},
            {MODEL_X6200, 679340, false, "on an X6200, a size not a multiple of 16 is refused"},
            {MODEL_X6100, 524288, true, "on an X6100, --unknown-ok takes a file of 512 KiB"},
            {MODEL_X6100, 524304, false, "on an X6100, a file over 512 KiB is refused"},
        };
        unknown_ok = true;
        for (size_t k = 0; k < sizeof(sz) / sizeof(sz[0]); k++) {
            const char *name = sz[k].m == MODEL_X6100 ? "X6100_BBFW_units_size.xgf" : "x6200_bb_fw_units_size.xgf";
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
