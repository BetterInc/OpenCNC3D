/* lown.c -- see lown.h. */
#include "lown.h"
#include "lzip.h"

#include <zlib.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <sys/types.h>
#define lo_seek _fseeki64
#define lo_tell _ftelli64
#else
#include <sys/types.h>
#define lo_seek fseeko
#define lo_tell ftello
#endif

#define LO_IN 65536
#define LO_OUT 262144
#define LO_SEE 32             /* bytes needed to know a file by        */
#define LO_RAW 2352           /* a sector with its header, as in a BIN */
#define LO_LEAST (64L * 1024) /* nothing smaller in a zip is a disc    */

/* ------------------------------------------------------------------------ *
 * The list.
 * ------------------------------------------------------------------------ */

static char lo_path[LOWN_MAX][1024];
static int lo_n;

int lown_add(const char *path)
{
    FILE *f;
    int i;
    for (i = 0; i < lo_n; i++)
        if (!strcmp(lo_path[i], path))
            return 1;
    if (lo_n >= LOWN_MAX || !path[0] || strlen(path) >= sizeof lo_path[0])
        return 0;
    f = lown_open(path);
    if (!f)
        return 0;
    i = fgetc(f); /* a folder opens on some systems, and then gives nothing */
    fclose(f);
    if (i == EOF)
        return 0;
    strcpy(lo_path[lo_n++], path);
    return 1;
}

void lown_clear(void) { lo_n = 0; }
int lown_count(void) { return lo_n; }
const char *lown_path(int i) { return lo_path[i]; }

void lown_names(char *buf, int len)
{
    int i, n = 0;
    buf[0] = '\0';
    for (i = 0; i < lo_n && n < len; i++) {
        const char *b = lo_path[i], *p;
        for (p = b; *p; p++)
            if (*p == '/' || *p == '\\')
                b = p + 1;
        n += snprintf(buf + n, (size_t)(len - n), "%s%s", i ? ", " : "", b);
    }
}

/* ------------------------------------------------------------------------ *
 * Finding the files in a run of bytes.
 * ------------------------------------------------------------------------ */

/* The first bytes of the archives the music is in: how many files and bytes they say they
 * hold, and the first entries of their index. */
static const struct
{
    long long size;
    unsigned char sig[LO_SEE];
} lo_music[] = {
    {79361148, {0x29,0x00,0x8a,0xf2,0xba,0x04,0xe9,0xa6,0x5c,0x82,0xbd,0x81,0x9f,0x03,0xa4,0x69,
        0x1f,0x00,0x30,0xf2,0xa5,0x9f,0x45,0xda,0x52,0x02,0x44,0x27,0x1d,0x00,0xc0,0xdd}},
    {4105646, {0x0a,0x00,0x30,0xa5,0x3e,0x00,0xdc,0xd3,0xf1,0xa6,0x94,0x48,0x0a,0x00,0xfb,0xd7,
        0x06,0x00,0xc8,0xc3,0xf5,0xa6,0x00,0x00,0x00,0x00,0x94,0x48,0x0a,0x00,0x36,0xec}},
    {64171270, {0x22,0x56,0x17,0xeb,0x1b,0x00,0x7e,0xf4,0x6d,0x00,0x02,0x63,0x00,0x02,0x00,0x08,
        0xaf,0xde,0x00,0x00,0x00,0x00,0x00,0x90,0x11,0x01,0x19,0x91,0x10,0x09,0x00,0x90}},
};

typedef struct
{
    LOWN_Want *w;
    int n;
    volatile int *stop;
    void (*found)(void *, int);
    void *user;
    int left;            /* wanted and not found yet                     */
    FILE *out;           /* the file going by, and how much of it is left */
    int cur;
    long long rest;
    unsigned char keep[LO_SEE]; /* the end of the last run, too short to judge */
    int nkeep;
} LO_Sink;

/* What starts here: one of the files still wanted, or -1. */
static int lo_known(const LO_Sink *s, const unsigned char *b)
{
    long long size = 0;
    size_t k;
    int i;
    if (!memcmp(b, "FORM", 4) && !memcmp(b + 8, "WVQA", 4))
        size = 8 + (((long long)b[4] << 24) | (b[5] << 16) | (b[6] << 8) | b[7]);
    else
        for (k = 0; k < sizeof lo_music / sizeof lo_music[0]; k++)
            if (!memcmp(b, lo_music[k].sig, LO_SEE))
                size = lo_music[k].size;
    for (i = 0; size && i < s->n; i++)
        if (!s->w[i].got && s->w[i].size == size)
            return i;
    return -1;
}

/* The whole of a file went by. Two movies can be equally long, so it may be another one
 * of its size than the one it was taken for. */
static int lo_judge(LO_Sink *s)
{
    char hex[80], err[200];
    LOWN_Want *const c = &s->w[s->cur];
    int i;
    FILE *const f = s->out;
    s->out = NULL;
    if (fclose(f))
        return 0;
    if (lz_sha256_file(c->part, hex, err, sizeof err))
        for (i = 0; i < s->n; i++)
            if (!s->w[i].got && s->w[i].size == c->size && !strcmp(hex, s->w[i].sha)) {
                if (i != s->cur) {
                    remove(s->w[i].part);
                    if (rename(c->part, s->w[i].part))
                        break;
                }
                s->w[i].got = 1;
                s->left--;
                s->found(s->user, i);
                return 1;
            }
    remove(c->part);
    return 1;
}

static int lo_feed(LO_Sink *s, const unsigned char *b, size_t len);

static int lo_begin(LO_Sink *s, int i)
{
    LOWN_Want *const c = &s->w[i];
    s->cur = i;
    s->rest = c->size - c->nhead;
    s->out = fopen(c->part, "wb");
    return s->out && (!c->nhead || fwrite(c->head, 1, (size_t)c->nhead, s->out) == (size_t)c->nhead);
}

/* The next bytes of an image. 0 when the disk would not take them. */
static int lo_feed(LO_Sink *s, const unsigned char *b, size_t len)
{
    while (len) {
        if (s->out) {
            const size_t k = (long long)len < s->rest ? len : (size_t)s->rest;
            if (fwrite(b, 1, k, s->out) != k)
                return 0;
            b += k;
            len -= k;
            s->rest -= (long long)k;
            if (!s->rest && !lo_judge(s))
                return 0;
            continue;
        }
        if (s->nkeep) {
            /* A start that the last run cut off: put enough of this one behind it. */
            unsigned char two[2 * LO_SEE];
            const int old = s->nkeep;
            const int add = len < LO_SEE ? (int)len : LO_SEE;
            int i, at = -1;
            memcpy(two, s->keep, (size_t)old);
            memcpy(two + old, b, (size_t)add);
            for (i = 0; i < old && i + LO_SEE <= old + add; i++)
                if ((at = lo_known(s, two + i)) >= 0)
                    break;
            if (at >= 0) {
                s->nkeep = 0;
                if (!lo_begin(s, at) || fwrite(two + i, 1, (size_t)(old - i), s->out) != (size_t)(old - i))
                    return 0;
                s->rest -= old - i;
                continue;
            }
            if (old + add < LO_SEE) { /* still too short to judge */
                memcpy(s->keep + old, b, (size_t)add);
                s->nkeep = old + add;
                return 1;
            }
            if (i < old) { /* the run was short: the rest of it waits with this one */
                memcpy(s->keep, two + i, (size_t)(old + add - i));
                s->nkeep = old + add - i;
                return 1;
            }
            s->nkeep = 0;
        }
        {
            const size_t end = len >= LO_SEE ? len - LO_SEE + 1 : 0;
            size_t i;
            int at = -1;
            for (i = 0; i < end; i++)
                if ((b[i] == 'F' || b[i] == 0x29 || b[i] == 0x0a || b[i] == 0x22)
                    && (at = lo_known(s, b + i)) >= 0)
                    break;
            b += i;
            len -= i;
            if (at >= 0) {
                if (!lo_begin(s, at))
                    return 0;
                continue;
            }
            memcpy(s->keep, b, len);
            s->nkeep = (int)len;
            return 1;
        }
    }
    return 1;
}

/* ------------------------------------------------------------------------ *
 * Reading the player's file.
 * ------------------------------------------------------------------------ */

/* An image on its way to lo_feed. One with raw sectors (a BIN) has 2048 of every 2352
 * bytes of use, and those are what is fed. */
typedef struct
{
    LO_Sink *s;
    int known, raw, at, skip; /* at: where in the sector; skip: where its data starts */
    unsigned char first[16];
    int nfirst;
} LO_Image;

static int lo_image_body(LO_Image *im, const unsigned char *b, size_t len)
{
    if (!im->raw)
        return lo_feed(im->s, b, len);
    while (len) {
        size_t k;
        if (im->at == 15) /* the mode: where the data starts */
            im->skip = *b == 2 ? 24 : 16;
        if (im->at < im->skip || im->at < 16) {
            im->at++, b++, len--;
            continue;
        }
        k = (size_t)((im->at < im->skip + 2048 ? im->skip + 2048 : LO_RAW) - im->at);
        if (k > len)
            k = len;
        if (im->at < im->skip + 2048 && !lo_feed(im->s, b, k))
            return 0;
        im->at = (im->at + (int)k) % LO_RAW;
        b += k;
        len -= k;
    }
    return 1;
}

static int lo_image(LO_Image *im, const unsigned char *b, size_t len)
{
    static const unsigned char sync[12] = {0,255,255,255,255,255,255,255,255,255,255,0};
    if (!im->known) {
        while (im->nfirst < 16 && len)
            im->first[im->nfirst++] = *b++, len--;
        if (im->nfirst < 16)
            return 1;
        im->known = 1;
        im->raw = !memcmp(im->first, sync, sizeof sync);
        im->skip = 16;
        if (!lo_image_body(im, im->first, 16))
            return 0;
    }
    return lo_image_body(im, b, len);
}

/* `size` bytes from where the file stands, plain or deflated. */
static int lo_stream(FILE *f, long long size, int deflated, LO_Sink *s)
{
    unsigned char *in = (unsigned char *)malloc(LO_IN);
    unsigned char *out = deflated ? (unsigned char *)malloc(LO_OUT) : NULL;
    int got = LOWN_READ, rc = Z_OK, open = 0;
    LO_Image im;
    z_stream z;
    memset(&im, 0, sizeof im);
    memset(&z, 0, sizeof z);
    im.s = s;
    s->nkeep = 0;
    if (!in || (deflated && (!out || !(open = inflateInit2(&z, -MAX_WBITS) == Z_OK))))
        got = LOWN_DISK;
    while (got == LOWN_READ && s->left && rc != Z_STREAM_END) {
        if (*s->stop) {
            got = LOWN_STOPPED;
            break;
        }
        if (!deflated || !z.avail_in) {
            const size_t want = size < LO_IN ? (size_t)size : LO_IN;
            const size_t n = want ? fread(in, 1, want, f) : 0;
            if (!n) {
                if (deflated || size) /* it says there is more */
                    got = LOWN_BAD;
                break;
            }
            size -= (long long)n;
            if (!deflated) {
                if (!lo_image(&im, in, n))
                    got = LOWN_DISK;
                continue;
            }
            z.next_in = in;
            z.avail_in = (uInt)n;
        }
        z.next_out = out;
        z.avail_out = LO_OUT;
        rc = inflate(&z, Z_NO_FLUSH);
        if (rc != Z_OK && rc != Z_STREAM_END)
            got = LOWN_BAD;
        if (!lo_image(&im, out, LO_OUT - z.avail_out))
            got = LOWN_DISK;
    }
    if (s->out) { /* cut off in the middle of a file */
        fclose(s->out);
        s->out = NULL;
        remove(s->w[s->cur].part);
    }
    if (open)
        inflateEnd(&z);
    free(in);
    free(out);
    return got;
}

static unsigned long lo_u32(const unsigned char *p)
{
    return p[0] | (unsigned long)p[1] << 8 | (unsigned long)p[2] << 16 | (unsigned long)p[3] << 24;
}
static unsigned lo_u16(const unsigned char *p) { return p[0] | (unsigned)p[1] << 8; }

/* Everything in a zip that is large enough to hold something, by its directory. */
static int lo_zip(FILE *f, long long size, LO_Sink *s)
{
    const long tail = size < 65557 ? (long)size : 65557;
    unsigned char *t = (unsigned char *)malloc((size_t)tail), h[46], l[30];
    long long dir;
    long i;
    int n, got = LOWN_READ;
    if (!t)
        return LOWN_DISK;
    if (lo_seek(f, size - tail, SEEK_SET) || fread(t, 1, (size_t)tail, f) != (size_t)tail) {
        free(t);
        return LOWN_BAD;
    }
    for (i = tail - 22; i >= 0 && memcmp(t + i, "PK\5\6", 4); i--) {}
    if (i < 0) {
        free(t);
        return LOWN_BAD;
    }
    n = (int)lo_u16(t + i + 10);
    dir = (long long)lo_u32(t + i + 16);
    free(t);
    while (n-- > 0 && s->left && got != LOWN_STOPPED && got != LOWN_DISK) {
        long long packed;
        unsigned method;
        if (lo_seek(f, dir, SEEK_SET) || fread(h, 1, 46, f) != 46 || memcmp(h, "PK\1\2", 4))
            return LOWN_BAD;
        dir += 46 + lo_u16(h + 28) + lo_u16(h + 30) + lo_u16(h + 32);
        method = lo_u16(h + 10);
        packed = (long long)lo_u32(h + 20);
        if ((long long)lo_u32(h + 24) < LO_LEAST)
            continue;
        /* locked, packed some other way, or too large for a plain zip */
        if ((h[8] & 1) || (method != 0 && method != 8) || packed == 0xffffffffLL
            || lo_seek(f, (long long)lo_u32(h + 42), SEEK_SET) || fread(l, 1, 30, f) != 30
            || memcmp(l, "PK\3\4", 4) || lo_seek(f, lo_u16(l + 26) + lo_u16(l + 28), SEEK_CUR)) {
            got = LOWN_BAD;
            continue;
        }
        {
            const int r = lo_stream(f, packed, method == 8, s);
            if (r != LOWN_READ)
                got = r;
        }
    }
    return got;
}

int lown_take(const char *path, LOWN_Want *w, int n, volatile int *stop,
              void (*found)(void *, int), void *user)
{
    FILE *f = lown_open(path);
    unsigned char b[4];
    long long size;
    int i, got;
    LO_Sink s;
    memset(&s, 0, sizeof s);
    s.w = w;
    s.n = n;
    s.stop = stop;
    s.found = found;
    s.user = user;
    for (i = 0; i < n; i++)
        s.left += !w[i].got;
    if (!f)
        return LOWN_BAD;
    if (lo_seek(f, 0, SEEK_END) || (size = (long long)lo_tell(f)) < 4 || lo_seek(f, 0, SEEK_SET)
        || fread(b, 1, 4, f) != 4) {
        fclose(f);
        return LOWN_BAD;
    }
    if (!memcmp(b, "PK\3\4", 4))
        got = lo_zip(f, size, &s);
    else
        got = lo_seek(f, 0, SEEK_SET) ? LOWN_BAD : lo_stream(f, size, 0, &s);
    fclose(f);
    return got;
}
