/* lcheck.c -- see lcheck.h. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lcheck.h"
#include "lnet.h"
#include "lzip.h"

/* One "file <sha256> <size> <name>" line. Names with a space are not on these lists. */
static int lc_line(const char *line, char *sha, long long *size, char *name)
{
    return sscanf(line, "file %64s %lld %900s", sha, size, name) == 3 && *size >= 0 && lz_name_safe(name);
}

int lc_check(const char *dir, int ra, int quick, LC_Progress cb, void *user, LC_Result *out,
             char *err, int errlen)
{
    char path[1400], line[1200], sha[65], name[901], hex[65], why[200];
    long long size, done = 0, total = 0;
    FILE *f;

    memset(out, 0, sizeof *out);
    err[0] = '\0';
    snprintf(path, sizeof path, "%s/opencnc3d-module-%s.txt", dir, ra ? "ra" : "td");
    f = fopen(path, "rb");
    if (!f) {
        snprintf(err, (size_t)errlen, "This game has no list of its files, so they cannot be checked.");
        return 0;
    }
    while (fgets(line, sizeof line, f))
        if (lc_line(line, sha, &size, name)) {
            out->files++;
            total += size;
        }
    rewind(f);
    while (fgets(line, sizeof line, f)) {
        long long have;
        int bad;
        if (!lc_line(line, sha, &size, name))
            continue;
        if (cb && !cb(user, done, total)) {
            fclose(f);
            return 0;
        }
        have = lz_inside(dir, name, path, sizeof path) ? ln_file_size(path) : -1;
        if (quick)
            bad = have < size;
        else
            bad = have != size || !lz_sha256_file(path, hex, why, sizeof why) || strcmp(hex, sha) != 0;
        if (bad && !out->bad++)
            snprintf(out->name, sizeof out->name, "%.250s", name);
        done += size;
    }
    fclose(f);
    if (!out->files) {
        snprintf(err, (size_t)errlen, "The list of this game's files is damaged.");
        out->bad = 1;
        snprintf(out->name, sizeof out->name, "opencnc3d-module-%s.txt", ra ? "ra" : "td");
        return 1;
    }
    return 1;
}
