/*
 * lown.h -- the movies and music out of the player's own discs.
 *
 * A player who has the discs, as an ISO, a BIN, a ZIP of either, or the .MIX files of the
 * disc itself, need not download them again. The files are found by what they look like
 * and not by where they stand, so every edition of a disc will do: a movie says how long
 * it is in its first bytes, and the three music archives are known by theirs. Nothing is
 * believed for that: the caller checks each one against the manifest's SHA-256.
 */
#ifndef LOWN_H
#define LOWN_H

#include <stdio.h>

#define LOWN_MAX 16

/* fopen for reading, with a name in UTF-8 on every system */
FILE *lown_open(const char *path);

/* The files the player chose, for every job of this run. Main thread only, and not while a
 * job runs. lown_add answers 0 for one that cannot be read, or when there are too many. */
int lown_add(const char *path);
void lown_clear(void);
int lown_count(void);
const char *lown_path(int i);
/* "GDI95.ISO, NOD95.ISO" */
void lown_names(char *buf, int len);

typedef struct
{
    long long size;            /* the whole file's, head included               */
    const char *sha;           /* its SHA-256 in hex                            */
    const unsigned char *head; /* written ahead of the disc's bytes, or NULL    */
    int nhead;
    char part[1660];           /* where it goes; the caller renames it          */
    int got;                   /* set when it is there and its SHA-256 is right */
} LOWN_Want;

enum { LOWN_READ = 1, LOWN_BAD = 0, LOWN_STOPPED = -1, LOWN_DISK = -2 };

/* Take what it can of `w` out of one file. `found` is called after each. LOWN_BAD is a
 * file that could not be read to its end; what it gave is good all the same. */
int lown_take(const char *path, LOWN_Want *w, int n, volatile int *stop,
              void (*found)(void *user, int i), void *user);

/* ASKING FOR THE FILES, in the system's own window, on a thread of its own because that
 * window may stand open for minutes. */
enum { LOWN_ASKING = 1, LOWN_CHOSEN = 2, LOWN_NONE = 0, LOWN_NOWINDOW = -1 };
int lown_ask(void);   /* 0 when one is open already */
/* Once a frame: LOWN_ASKING while it is open, then once what came of it (the files are
 * in the list by then), and LOWN_NONE from then on. NOWINDOW: this system has none. */
int lown_answer(void);

#endif
