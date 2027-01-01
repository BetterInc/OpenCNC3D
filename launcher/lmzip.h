/*
 * lmzip.h -- files taken out of a disc image that only exists inside a zip.
 *
 * A zip whose image is compressed cannot be asked for one movie by its byte range, so
 * it is read from its first byte and the movies are written as they pass. The image
 * itself is never written to the disk.
 */
#ifndef LMZIP_H
#define LMZIP_H

typedef struct
{
    long long at, size;        /* the range in the image                        */
    const unsigned char *head; /* written ahead of the range, or NULL           */
    int nhead;
    char part[1640];           /* where it goes; the caller checks and renames it */
    void *f;                   /* lmz_unpack's own                              */
    int whole;                 /* set when every byte of it was written         */
} LMZ_Want;

enum { LMZ_OK = 1, LMZ_DAMAGED = 0, LMZ_STOPPED = -1, LMZ_DISK = -2 };

/* `path` holds raw deflate data, at least as far as the last wanted byte. */
int lmz_unpack(const char *path, LMZ_Want *w, int n, volatile int *stop);

#endif
