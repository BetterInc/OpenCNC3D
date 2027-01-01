/*
 * lself.h -- a newer build of these programs, from this project's releases on GitHub.
 *
 * lupdate.h looks after the game data, which comes from opencnc3d.com. This looks after
 * the programs of a build of our own (LCFG_OWN_PROGRAMS). It only ever says that there is
 * something newer; the player decides.
 *
 * The download is checked against the SHA-256 that GitHub publishes for the file. That
 * catches a broken or a changed download. It does not help against somebody who can
 * publish a release here, because they would publish the hash too.
 */
#ifndef LSELF_H
#define LSELF_H

#include "lnet.h"

typedef enum
{
    LSELF_PAGE = 0, /* a package, or a Mac: show the page, the system installs it */
    LSELF_WINDOWS,  /* the zip, over the programs beside this launcher            */
    LSELF_APPIMAGE, /* the one file                                               */
    LSELF_DECK      /* the Steam Deck and Bazzite folder                          */
} LSELF_Kind;

typedef struct
{
    LSELF_Kind kind;
    char target[1024]; /* the folder of the programs, or the AppImage itself */
} LSELF_Place;

typedef struct
{
    char version[64];
    char page[300];
    char name[200]; /* "" when this release has no file for this kind */
    char url[700];
    char sha[65];
    long long size;
} LSELF_Release;

/* How this copy was installed. */
void lself_place(LSELF_Place *p);

/* 1 when version `a` is newer than `b`: 0.9.12+betterinc.10 > 0.9.12+betterinc.9 > 0.9.12. */
int lself_newer(const char *a, const char *b);

/* Read GitHub's answer about the newest release. 1 with `out` filled in, 0 with `err`. */
int lself_read(const char *json, LSELF_Kind kind, LSELF_Release *out, char *err, int errlen);

/* Ask GitHub. 1: `out` is newer than `current`. 0: nothing newer. -1: see `err`. */
int lself_check(const char *current, LSELF_Kind kind, LSELF_Release *out, char *err, int errlen);

/* Download, check and put in place. Every file that is replaced is kept until the new
 * programs have started; if anything fails, the old ones are back. 1 on success. */
int lself_install(const LSELF_Place *p, const LSELF_Release *r, LN_Progress cb, void *user,
                  char *err, int errlen);

/* Remove what the last update kept. Called once the launcher has its window. */
void lself_tidy(const LSELF_Place *p);

/* Start the launcher again. Only returns when that failed (or on Windows, 1). */
int lself_restart(const LSELF_Place *p);

#endif
