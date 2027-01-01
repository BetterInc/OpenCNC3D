/* The pictures of launcher/lkit_art.h, which are PNG files as they are in art/, handed to
 * lskin. It reads only what those files are: 8-bit RGBA, not interlaced. */
#include "lkit.h"
#include "lskin.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

#include "lkit_art.h"

static unsigned long lk_u32(const unsigned char *p)
{
    return (unsigned long)p[0] << 24 | (unsigned long)p[1] << 16 | (unsigned long)p[2] << 8 | p[3];
}

static int lk_paeth(int a, int b, int c)
{
    const int pa = abs(b - c), pb = abs(a - c), pc = abs(a + b - 2 * c);
    return pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
}

/* The picture as malloc'd RGBA, or NULL. */
static unsigned char *lk_png(const unsigned char *png, size_t size, int *w, int *h)
{
    unsigned char *raw = NULL, *out = NULL;
    size_t at = 8, row = 0, want = 0;
    z_stream z;
    int y, ok = 0;

    memset(&z, 0, sizeof z);
    if (size < 33 || memcmp(png, "\211PNG\r\n\032\n", 8) || inflateInit(&z) != Z_OK)
        return NULL;
    while (at + 12 <= size) {
        const size_t len = lk_u32(png + at);
        const unsigned char *body = png + at + 8;
        if (len > size - at - 12)
            break;
        if (!memcmp(png + at + 4, "IHDR", 4) && !raw) {
            *w = (int)lk_u32(body);
            *h = (int)lk_u32(body + 4);
            if (*w < 1 || *h < 1 || *w > 4096 || *h > 2048 || body[8] != 8 || body[9] != 6 || body[12])
                break;
            row = (size_t)*w * 4;
            want = (row + 1) * (size_t)*h;
            raw = (unsigned char *)malloc(want);
            out = (unsigned char *)malloc(row * (size_t)*h);
            if (!raw || !out)
                break;
            z.next_out = raw;
            z.avail_out = (uInt)want;
        } else if (!memcmp(png + at + 4, "IDAT", 4) && raw) {
            z.next_in = (Bytef *)body;
            z.avail_in = (uInt)len;
            if (inflate(&z, Z_NO_FLUSH) < 0)
                break;
        } else if (!memcmp(png + at + 4, "IEND", 4)) {
            ok = raw && z.total_out == want;
            break;
        }
        at += len + 12;
    }
    inflateEnd(&z);
    for (y = 0; ok && y < *h; y++) {
        const unsigned char *in = raw + (size_t)y * (row + 1);
        unsigned char *d = out + (size_t)y * row;
        const unsigned char *up = y ? d - row : NULL;
        const int filter = *in++;
        size_t x;
        if (filter > 4)
            ok = 0;
        for (x = 0; ok && x < row; x++) {
            const int a = x >= 4 ? d[x - 4] : 0, b = up ? up[x] : 0;
            const int c = x >= 4 && up ? up[x - 4] : 0;
            d[x] = (unsigned char)(in[x] + (filter == 1 ? a : filter == 2 ? b : filter == 3 ? (a + b) / 2
                                            : filter == 4 ? lk_paeth(a, b, c) : 0));
        }
    }
    free(raw);
    if (!ok) {
        free(out);
        out = NULL;
    }
    return out;
}

int lk_load(void)
{
    size_t i;
    ls_free();
    for (i = 0; i < sizeof lk_art / sizeof lk_art[0]; i++) {
        int w = 0, h = 0;
        unsigned char *rgba = lk_png(lk_art[i].png, lk_art[i].size, &w, &h);
        if (!rgba || !ls_add(lk_art[i].name, w, h, rgba)) {
            fprintf(stderr, "LAUNCHER|kit|%s could not be read\n", lk_art[i].name);
            free(rgba);
            ls_free();
            return 0;
        }
    }
    return ls_finish();
}
