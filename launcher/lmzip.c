/* lmzip.c -- see lmzip.h. */
#include "lmzip.h"

#include <zlib.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LMZ_IN 65536
#define LMZ_OUT 262144

/* The bytes [pos, pos + len) of the image, to every file they belong to. */
static int lmz_give(LMZ_Want *w, int n, long long pos, const unsigned char *b, long long len)
{
    int i;
    for (i = 0; i < n; i++) {
        const long long end = w[i].at + w[i].size;
        long long from = pos > w[i].at ? pos : w[i].at;
        long long to = pos + len < end ? pos + len : end;
        if (from >= to)
            continue;
        if (from == w[i].at) {
            w[i].f = fopen(w[i].part, "wb");
            if (!w[i].f)
                return 0;
            if (w[i].nhead && fwrite(w[i].head, 1, (size_t)w[i].nhead, (FILE *)w[i].f) != (size_t)w[i].nhead)
                return 0;
        }
        if (!w[i].f || fwrite(b + (from - pos), 1, (size_t)(to - from), (FILE *)w[i].f) != (size_t)(to - from))
            return 0;
        if (to == end) {
            const int bad = fclose((FILE *)w[i].f);
            w[i].f = NULL;
            if (bad)
                return 0;
            w[i].whole = 1;
        }
    }
    return 1;
}

int lmz_unpack(const char *path, LMZ_Want *w, int n, volatile int *stop)
{
    unsigned char *in = (unsigned char *)malloc(LMZ_IN), *out = (unsigned char *)malloc(LMZ_OUT);
    FILE *f = fopen(path, "rb");
    long long pos = 0, last = 0;
    int i, got = LMZ_OK, open = 0, rc = Z_OK;
    z_stream z;

    memset(&z, 0, sizeof z);
    for (i = 0; i < n; i++) {
        w[i].f = NULL;
        w[i].whole = 0;
        if (w[i].at + w[i].size > last)
            last = w[i].at + w[i].size;
    }
    if (!in || !out || !f || !(open = inflateInit2(&z, -MAX_WBITS) == Z_OK))
        got = LMZ_DISK;
    while (got == LMZ_OK && pos < last) {
        size_t len;
        if (*stop) {
            got = LMZ_STOPPED;
            break;
        }
        if (!z.avail_in) {
            z.next_in = in;
            z.avail_in = (uInt)fread(in, 1, LMZ_IN, f);
        }
        z.next_out = out;
        z.avail_out = LMZ_OUT;
        /* Data that ends early gives Z_BUF_ERROR here, and is damaged like any other. */
        if (rc != Z_OK || ((rc = inflate(&z, Z_NO_FLUSH)) != Z_OK && rc != Z_STREAM_END)) {
            got = LMZ_DAMAGED;
            break;
        }
        len = LMZ_OUT - z.avail_out;
        if (!lmz_give(w, n, pos, out, (long long)len))
            got = LMZ_DISK;
        pos += (long long)len;
    }
    for (i = 0; i < n; i++)
        if (w[i].f) {
            fclose((FILE *)w[i].f);
            w[i].f = NULL;
        }
    if (open)
        inflateEnd(&z);
    if (f)
        fclose(f);
    free(in);
    free(out);
    return got;
}
