/*
 * lcheck.h -- is the installed game still whole?
 *
 * A download is checked before it is installed, and after that nothing looked again: a
 * disk that fails, a virus scanner or a copy that was cut short left a game that crashes
 * with no word of why. Each installed game keeps the list it came with
 * (opencnc3d-module-td.txt, -ra.txt), every file with its size and SHA-256, and this
 * compares the disk with it. Nothing is changed here; the repair is the launcher's.
 *
 * QUICK is for every start: only files that are gone, or shorter than they should be. A
 * file of another size or content may be a player's own, and that is not to be nagged
 * about. The full check reads everything and says what differs.
 */
#ifndef LCHECK_H
#define LCHECK_H

typedef struct
{
    int files;     /* on the list                       */
    int bad;       /* gone or not what the list says    */
    char name[256]; /* the first of those               */
} LC_Result;

/* Progress in bytes; 0 from it stops the check. */
typedef int (*LC_Progress)(void *user, long long done, long long total);

/* 1 when the whole list was compared (the answer is in `out`), 0 when it was stopped or
 * there is no list to go by, with the reason in `err`. */
int lc_check(const char *dir, int ra, int quick, LC_Progress cb, void *user, LC_Result *out,
             char *err, int errlen);

#endif
