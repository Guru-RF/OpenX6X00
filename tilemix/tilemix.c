/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  x6100-tilemix: the map tiles' pictures for x6100-maps (rootfs/usr/sbin), which has no image library in Python.
 *  One command a line on stdin, fields between tabs, one answer a line on stdout:
 *
 *    mix PHOTO ROADS OUT    the photo (JPEG or PNG) with the roads (a PNG with alpha, "-" none) over it at 55 %, as
 *                           tuiles_carte.py made the tiles on the Pi: one JPEG the GUI's map reads as it is
 *    conv IN OUT            a JPEG or PNG as a JPEG (a service that sends PNG, a WMS's transparent edges)
 *    shrink NW NE SW SE OUT four tiles of a level into the one of the level above (x6100-maps' overview, the photo
 *                           as far out as a 500 km zone): each halved into its quarter, "-" or an unreadable one dark;
 *                           "blank" when none could be read
 *
 *  "ok", "blank" when the picture has nothing on it (OUT not written: transparent, white or black almost all over,
 *  or one flat colour, as a service answers outside its country), or "error <why>". OUT is quality 72, 256 px tiles
 *  are some 15 kB. The PNG reading is libpng's simplified API, the JPEG libjpeg's: both on the radio already.
 */

#include <png.h>
#include <setjmp.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <jpeglib.h>

#define MAX_SIDE    1024
#define ROADS_OPA   55          /* percent */
#define QUALITY     72

typedef struct {
    int      w, h;
    uint8_t *px;                /* RGBA */
} image_t;

struct jerr {
    struct jpeg_error_mgr pub;
    jmp_buf               jb;
};

static void jerr_exit(j_common_ptr c) {
    longjmp(((struct jerr *)c->err)->jb, 1);
}

static bool read_jpeg(FILE *f, image_t *im) {
    struct jpeg_decompress_struct c;
    struct jerr                   e;
    uint8_t                      *row = NULL;

    c.err = jpeg_std_error(&e.pub);
    e.pub.error_exit = jerr_exit;
    if (setjmp(e.jb)) {
        jpeg_destroy_decompress(&c);
        free(row);
        free(im->px);
        im->px = NULL;
        return false;
    }
    jpeg_create_decompress(&c);
    jpeg_stdio_src(&c, f);
    jpeg_read_header(&c, TRUE);
    c.out_color_space = JCS_RGB;
    jpeg_start_decompress(&c);
    if (c.output_width > MAX_SIDE || c.output_height > MAX_SIDE)
        longjmp(e.jb, 1);
    im->w  = c.output_width;
    im->h  = c.output_height;
    im->px = malloc((size_t)im->w * im->h * 4);
    row    = malloc((size_t)im->w * 3);
    if (!im->px || !row)
        longjmp(e.jb, 1);
    while (c.output_scanline < c.output_height) {
        uint8_t *d = im->px + (size_t)c.output_scanline * im->w * 4;
        jpeg_read_scanlines(&c, &row, 1);
        for (int x = 0; x < im->w; x++) {
            d[x * 4]     = row[x * 3];
            d[x * 4 + 1] = row[x * 3 + 1];
            d[x * 4 + 2] = row[x * 3 + 2];
            d[x * 4 + 3] = 255;
        }
    }
    jpeg_finish_decompress(&c);
    jpeg_destroy_decompress(&c);
    free(row);
    return true;
}

static bool read_png(FILE *f, image_t *im) {
    png_image p;

    memset(&p, 0, sizeof(p));
    p.version = PNG_IMAGE_VERSION;
    if (!png_image_begin_read_from_stdio(&p, f))
        return false;
    if (p.width > MAX_SIDE || p.height > MAX_SIDE) {
        png_image_free(&p);
        return false;
    }
    p.format = PNG_FORMAT_RGBA;
    im->w    = p.width;
    im->h    = p.height;
    im->px   = malloc(PNG_IMAGE_SIZE(p));
    if (!im->px || !png_image_finish_read(&p, NULL, im->px, 0, NULL)) {
        png_image_free(&p);
        free(im->px);
        im->px = NULL;
        return false;
    }
    return true;
}

/* JPEG or PNG by its first bytes */
static bool read_image(const char *path, image_t *im) {
    FILE   *f = fopen(path, "rb");
    uint8_t m[8];
    bool    ok = false;

    memset(im, 0, sizeof(*im));
    if (!f)
        return false;
    if (fread(m, 1, sizeof(m), f) == sizeof(m)) {
        rewind(f);
        if (m[0] == 0xff && m[1] == 0xd8)
            ok = read_jpeg(f, im);
        else if (!memcmp(m, "\x89PNG", 4))
            ok = read_png(f, im);
    }
    fclose(f);
    return ok;
}

/* Nothing on it: 98 % of it transparent, white or black, or the whole of it within a few levels of one grey */
static bool blank(const image_t *im) {
    size_t n = (size_t)im->w * im->h, empty = 0;
    int    lo = 255, hi = 0;

    for (size_t i = 0; i < n; i++) {
        const uint8_t *p = im->px + i * 4;
        int            y = (p[0] * 77 + p[1] * 150 + p[2] * 29) >> 8;

        if (p[3] < 16 || (p[0] >= 248 && p[1] >= 248 && p[2] >= 248) || (p[0] <= 6 && p[1] <= 6 && p[2] <= 6))
            empty++;
        if (p[3] >= 16) {
            lo = y < lo ? y : lo;
            hi = y > hi ? y : hi;
        }
    }
    return empty * 100 >= n * 98 || hi - lo < 6;
}

/* RGBA over black (a WMS's transparent edges go dark, as the map's empty tiles) into a JPEG */
static bool write_jpeg(const char *path, const image_t *im) {
    struct jpeg_compress_struct c;
    struct jerr                 e;
    FILE                       *f = fopen(path, "wb");
    uint8_t                    *row = malloc((size_t)im->w * 3);

    if (!f || !row) {
        if (f) fclose(f);
        free(row);
        return false;
    }
    c.err = jpeg_std_error(&e.pub);
    e.pub.error_exit = jerr_exit;
    if (setjmp(e.jb)) {
        jpeg_destroy_compress(&c);
        fclose(f);
        free(row);
        remove(path);
        return false;
    }
    jpeg_create_compress(&c);
    jpeg_stdio_dest(&c, f);
    c.image_width      = im->w;
    c.image_height     = im->h;
    c.input_components = 3;
    c.in_color_space   = JCS_RGB;
    jpeg_set_defaults(&c);
    jpeg_set_quality(&c, QUALITY, TRUE);
    c.optimize_coding = TRUE;
    jpeg_start_compress(&c, TRUE);
    while (c.next_scanline < c.image_height) {
        const uint8_t *s = im->px + (size_t)c.next_scanline * im->w * 4;
        for (int x = 0; x < im->w; x++) {
            int a = s[x * 4 + 3];
            for (int k = 0; k < 3; k++)
                row[x * 3 + k] = (uint8_t)(s[x * 4 + k] * a / 255);
        }
        jpeg_write_scanlines(&c, &row, 1);
    }
    jpeg_finish_compress(&c);
    jpeg_destroy_compress(&c);
    free(row);
    return fclose(f) == 0;
}

/* The roads over the photo, their own alpha times ROADS_OPA */
static void overlay(image_t *photo, const image_t *roads) {
    for (int y = 0; y < photo->h && y < roads->h; y++)
        for (int x = 0; x < photo->w && x < roads->w; x++) {
            uint8_t       *d = photo->px + ((size_t)y * photo->w + x) * 4;
            const uint8_t *s = roads->px + ((size_t)y * roads->w + x) * 4;
            int            a = s[3] * ROADS_OPA / 100;

            for (int k = 0; k < 3; k++)
                d[k] = (uint8_t)((s[k] * a + d[k] * (255 - a)) / 255);
        }
}

/* Four tiles into one of the same size, each halved (the mean of its 2 x 2 pixels) into its quarter; false none read */
static bool shrink(char *const q[4], image_t *out) {
    int got = 0;

    out->w  = out->h = 256;
    out->px = calloc((size_t)out->w * out->h, 4);
    if (!out->px)
        return false;
    for (size_t i = 0; i < (size_t)out->w * out->h; i++)
        out->px[i * 4 + 3] = 255;
    for (int k = 0; k < 4; k++) {
        image_t t;
        if (!strcmp(q[k], "-") || !read_image(q[k], &t))
            continue;
        int ox = (k & 1) * 128, oy = (k >> 1) * 128;
        for (int y = 0; y < 128; y++)
            for (int x = 0; x < 128; x++) {
                int sx = x * t.w / 128, sy = y * t.h / 128, sx1 = sx + 1 < t.w ? sx + 1 : sx, sy1 = sy + 1 < t.h ? sy + 1 : sy;
                const uint8_t *a = t.px + ((size_t)sy * t.w + sx) * 4, *b = t.px + ((size_t)sy * t.w + sx1) * 4,
                              *c = t.px + ((size_t)sy1 * t.w + sx) * 4, *d = t.px + ((size_t)sy1 * t.w + sx1) * 4;
                uint8_t *o = out->px + ((size_t)(oy + y) * out->w + ox + x) * 4;
                for (int ch = 0; ch < 3; ch++)
                    o[ch] = (uint8_t)((a[ch] + b[ch] + c[ch] + d[ch] + 2) / 4);
            }
        free(t.px);
        got++;
    }
    if (!got) {
        free(out->px);
        out->px = NULL;
    }
    return got > 0;
}

static const char *run(char *line) {
    char   *f[6];
    int     n = 0;
    image_t a, b;

    line[strcspn(line, "\r\n")] = 0;
    for (char *p = line; p && n < 6; n++) {
        f[n] = p;
        p    = strchr(p, '\t');
        if (p)
            *p++ = 0;
    }
    if (n == 4 && !strcmp(f[0], "mix")) {
        if (!read_image(f[1], &a))
            return "error photo";
        if (blank(&a)) {
            free(a.px);
            return "blank";
        }
        if (strcmp(f[2], "-") && read_image(f[2], &b)) {     /* no roads, or roads unreadable: the photo alone */
            overlay(&a, &b);
            free(b.px);
        }
        bool ok = write_jpeg(f[3], &a);
        free(a.px);
        return ok ? "ok" : "error write";
    }
    if (n == 3 && !strcmp(f[0], "conv")) {
        if (!read_image(f[1], &a))
            return "error picture";
        if (blank(&a)) {
            free(a.px);
            return "blank";
        }
        bool ok = write_jpeg(f[2], &a);
        free(a.px);
        return ok ? "ok" : "error write";
    }
    if (n == 6 && !strcmp(f[0], "shrink")) {
        if (!shrink(f + 1, &a))
            return "blank";
        bool ok = write_jpeg(f[5], &a);
        free(a.px);
        return ok ? "ok" : "error write";
    }
    return "error command";
}

int main(void) {
    char line[2048];

    while (fgets(line, sizeof(line), stdin)) {
        puts(run(line));
        fflush(stdout);
    }
    return 0;
}
