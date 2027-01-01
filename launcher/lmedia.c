/*
 * lmedia.c -- see lmedia.h.
 *
 * WHERE THE BYTES COME FROM, and why this is the whole of it. Every file is a run of
 * bytes at a known offset inside a disc image some host serves, so a download is one
 * HTTP Range request per file (ln_get_range), resumed from what an earlier attempt
 * left, and checked against the SHA-256 the manifest pins before it takes its name.
 * A host that ignores Range is refused at its first byte rather than allowed to stream
 * a whole disc; a host that sends the wrong bytes is caught by the hash and the next
 * host is asked. Nothing is unpacked, so nothing here needs a decompressor.
 *
 * WHAT IS TRIED, IN WHAT ORDER. The mirrors of the file's disc, in the manifest's
 * order. Each gets up to three attempts, two seconds and then eight apart, each one
 * resuming the part file. A host that cannot be reached at all, or that answers Range
 * with the whole file or another piece, is not asked again in the same job, so a
 * machine with no network fails in the time it takes each host to not answer once,
 * rather than three times per file. A host that answers one file wrongly (damaged
 * bytes, a 404) is passed over for that file at once, because asking again gets the
 * same answer.
 *
 * WHAT IS REMOVED. Exactly the paths the manifest names for a component, its file and
 * legacy lines, and each one's .ocpart. Never a pattern, never a folder, and never a
 * path that runs through a link: a development folder whose dosdata is a link to the
 * repository's own data has nothing taken out of it.
 *
 * A MODULE'S FILES COUNT ONLY WHERE THE MODULE IS. The manifest's `module ra3d` line says
 * that the files under ra3d/ are the Red Alert module's movies and score, so they are
 * fetched, counted as missing and summed into the sizes only where lmodule.c says Red
 * Alert is installed, the same test the module grid draws its tile by, asked again each
 * time rather than once at start, because an update can bring the module into a folder
 * the launcher is already running in. Unticking a box removes them wherever they are.
 *
 * A FILE WITH A HEAD is the head's bytes followed by its range of the disc. Red Alert's
 * score is one: the game's audio reader takes plain MIX headers only, and the disc's
 * archive has an encrypted one, so the manifest pins the plain header (258 bytes) and the
 * range is the disc's data block as it is. The range arrives in its own part file,
 * <name>.range.ocpart, resumable like any other, and the file is then written whole as
 * <name>.ocpart, head first, and checked against its SHA-256 before it takes its name.
 */

#include "lmedia.h"
#include "lmodule.h"
#include "lmzip.h"
#include "lown.h"
#include "lnet.h"
#include "lpath.h"
#include "lzip.h"
#include "../game/lang_manifest.h"

#include <SDL.h>

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#ifdef _WIN32
#include <windows.h>
#endif

/* The compiled-in manifest, generated into launcher/lmedia_manifest.c. */
extern const char LMEDIA_MANIFEST[];

#define LM_MOVIES 0
#define LM_MUSIC 1
#define LM_NCOMP 2

#define LM_MAX_MIRRORS 32
#define LM_MAX_ZIPS 16
#define LM_MAX_MODULES 4
#define LM_MAX_HEAD 2048 /* bytes; localized Red Alert SOUNDS.MIX needs 1422 */
#define LM_ATTEMPTS 3

/* FILES ARRIVING AT ONCE. One connection to archive.org can run at 0.2 MB/s while four
 * to the same item run at 10: each is sent to a server of its own. Four is also what a
 * browser would do, and no more than that is asked of a free service. */
#define LM_WORKERS 4

/* A COPY THAT CRAWLS IS LEFT. Every LM_SLOW_MS a download is measured; one under
 * LM_SLOW_RATE, while another in this job has done four times better, asks another copy
 * for the rest. The comparison is what keeps a player whose own line is slow from being
 * sent round the mirrors for nothing, and LM_SWITCHES bounds it for a file. */
#define LM_SLOW_MS 8000
#define LM_SLOW_RATE (512L * 1024)
#define LM_SWITCHES 3

/* Where a file with a head keeps its range while it arrives. It ends in LZ_PART, so
 * everything that refuses a part file in a package refuses this one too. */
#define LM_RANGE_PART ".range" LZ_PART

/* Kept free beyond the download itself: a disk filled to its last byte is a machine
 * in trouble, whatever the game wanted. */
#define LM_SPARE (16LL * 1024 * 1024)

static const char *const lm_comp_name[LM_NCOMP] = {"movies", "music"};
static const char *const lm_comp_label[LM_NCOMP] = {"MOVIES", "MUSIC"};
static const char *const lm_disc_name[] = {"GDI", "NOD", "COVERT", "RA_ALLIED", "RA_SOVIET", "DE_GDI", "DE_NOD", "DE_RA_ALLIED", "DE_RA_SOVIET", "FR_RA_SOVIET", NULL};

typedef struct
{
    int disc;
    char url[2048];
    long long base;
} LM_Mirror;

/* A copy of a disc inside a zip that has to be read from its start: the backup, for when
 * the mirrors cannot be reached or crawl. See lmzip.h. */
typedef struct
{
    int disc;
    char url[2048];
    long long data, size; /* where the compressed image starts, and how much is needed */
    long long earlier;    /* how much earlier in this image the files are             */
} LM_Zip;

typedef struct
{
    int comp;
    char rel[512];
    long long size;
    char sha[65];
    int disc;
    long long offset;      /* where the range starts in the disc image */
    long long zipat;       /* where it starts in the zip's image, or -1: offset - earlier */
    unsigned char *head;   /* written ahead of the range; NULL for most files */
    int nhead;
    int module;            /* the index of its module folder, or -1 for the game's own */
} LM_File;

typedef struct
{
    int comp;
    char rel[512];
} LM_Legacy;

struct LM_State
{
    SDL_mutex *mx;
    SDL_Thread *worker;
    char dir[1024];
    char record[96];

    /* The manifest, read once by lm_create and never changed afterwards. */
    int ok;
    char bad[300];
    LM_Mirror mir[LM_MAX_MIRRORS];
    int nmir;
    LM_Zip zips[LM_MAX_ZIPS];
    int nzip;
    LM_File *files;
    int nfiles;
    LM_Legacy *legacy;
    int nlegacy;
    char modules[LM_MAX_MODULES][32];
    int nmodules;

    int stall;

    /* The job. Written by the worker under mx, read by anyone under mx. */
    int want[LM_NCOMP];
    /* Install checkboxes request additions; unchecked content and its prior
     * preference/state are retained. Settings continues to use replacement mode. */
    int add_only, keep_record, keep_want[LM_NCOMP];
    char keep_state[LM_NCOMP][32];
    LM_Phase phase;
    long long done, total;
    long long shown; /* the most `done` has been in this job: what lm_bytes reports */
    char item[200];
    char status[512];
    int offline;
    int own;             /* files that came from the player's own discs        */
    volatile int cancel; /* the player stopped the job                        */
    volatile int stop;   /* cancel, or one download failed: the others end too */
};

/* ------------------------------------------------------------------------ *
 * Small things.
 * ------------------------------------------------------------------------ */

static void lm_lock(LM_State *m)
{
    SDL_LockMutex(m->mx);
}

static void lm_unlock(LM_State *m)
{
    SDL_UnlockMutex(m->mx);
}

static void lm_set_phase(LM_State *m, LM_Phase p)
{
    lm_lock(m);
    m->phase = p;
    lm_unlock(m);
}

/* "MOVIES: GDI1.VQA (12 OF 75)", "MUSIC: CHECKING SCORES.MIX (1 OF 2)". */
static void lm_set_item(LM_State *m, int comp, const char *verb, const char *name, int i, int n)
{
    lm_lock(m);
    snprintf(m->item, sizeof m->item, "%s: %s%.120s (%d OF %d)", lm_comp_label[comp], verb, name, i,
             n);
    lm_unlock(m);
}

static const char *lm_base(const char *rel)
{
    const char *b = strrchr(rel, '/');
    return b ? b + 1 : rel;
}

static int lm_find_disc(const char *s)
{
    int i;
    for (i = 0; lm_disc_name[i]; i++)
        if (!strcmp(s, lm_disc_name[i]))
            return i;
    return -1;
}

static int lm_find_comp(const char *s)
{
    int i;
    for (i = 0; i < LM_NCOMP; i++)
        if (!strcmp(s, lm_comp_name[i]))
            return i;
    return -1;
}

static int lm_same_name(const char *a, const char *b)
{
    for (; *a && *b; a++, b++)
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b))
            return 0;
    return *a == *b;
}

/* A path the launcher keeps for itself can never be a movie or a piece of music: a
 * manifest naming one would have the media job write over the record or an update's
 * own files. */
static int lm_rel_ok(const char *rel)
{
    const char *b = lm_base(rel);
    size_t n = strlen(b);
    if (!lz_name_safe(rel) || rel[strlen(rel) - 1] == '/')
        return 0;
    if (!strncmp(rel, "opencnc3d-", 10) || !strncmp(rel, ".opencnc3d-", 11))
        return 0;
    if (n > 7 && lm_same_name(b + n - 7, ".ocpart"))
        return 0;
    return 1;
}

/* A whole, non-negative decimal number and nothing after it. */
static int lm_num(const char *s, long long *out)
{
    long long v = 0;
    if (!*s)
        return 0;
    for (; *s; s++) {
        if (*s < '0' || *s > '9' || v > (0x7fffffffffffffffLL - 9) / 10)
            return 0;
        v = v * 10 + (*s - '0');
    }
    *out = v;
    return 1;
}

/* An even run of lower-case hex digits, decoded into `out` when it is not NULL. */
static int lm_hexbytes(const char *s, unsigned char *out)
{
    size_t i, n = strlen(s);
    if (n == 0 || n % 2)
        return 0;
    for (i = 0; i < n; i += 2) {
        int hi = (s[i] >= '0' && s[i] <= '9') ? s[i] - '0' : (s[i] >= 'a' && s[i] <= 'f') ? s[i] - 'a' + 10 : -1;
        int lo = (s[i + 1] >= '0' && s[i + 1] <= '9') ? s[i + 1] - '0'
                 : (s[i + 1] >= 'a' && s[i + 1] <= 'f') ? s[i + 1] - 'a' + 10 : -1;
        if (hi < 0 || lo < 0)
            return 0;
        if (out)
            out[i / 2] = (unsigned char)(hi * 16 + lo);
    }
    return 1;
}

static int lm_hex64(const char *s)
{
    int i;
    for (i = 0; i < 64; i++)
        if (!((s[i] >= '0' && s[i] <= '9') || (s[i] >= 'a' && s[i] <= 'f')))
            return 0;
    return s[64] == '\0';
}

void lm_format_size(long long bytes, char *buf, int len)
{
    const double mib = 1024.0 * 1024.0;
    double b = (double)(bytes < 0 ? 0 : bytes);
    /* The switch to GB is where one decimal of MB would read 1024.0. */
    if (b >= 1023.95 * mib)
        snprintf(buf, (size_t)len, "%.1f GB", b / (mib * 1024.0));
    else
        snprintf(buf, (size_t)len, "%.1f MB", b / mib);
}

int lm_choice_recorded(const char *dir)
{
    char path[1600];
    if (!dir)
        return 0;
    snprintf(path, sizeof path, "%s/%s", dir, LZ_MEDIA_RECORD);
    return ln_file_size(path) >= 0;
}

/* ------------------------------------------------------------------------ *
 * The manifest.
 * ------------------------------------------------------------------------ */

static int lm_parse(LM_State *m, const char *text)
{
    const char *p = text;
    int lineno = 0, header = 0, capf = 0, capl = 0, i, j;
    char line[8192];
    char g[2 * LM_MAX_HEAD + 8];

    while (*p) {
        const char *nl = strchr(p, '\n');
        size_t n = nl ? (size_t)(nl - p) : strlen(p);
        char kind[32], a[2048], b[2048], c[64], d[80], e[32], f[64];
        char *q;
        int got;

        lineno++;
        if (n >= sizeof line) {
            snprintf(m->bad, sizeof m->bad, "line %d is too long", lineno);
            return 0;
        }
        memcpy(line, p, n);
        line[n] = '\0';
        p = nl ? nl + 1 : p + n;
        if ((q = strchr(line, '#')) != NULL)
            *q = '\0';
        for (q = line + strlen(line); q > line && isspace((unsigned char)q[-1]);)
            *--q = '\0';
        for (q = line; *q && isspace((unsigned char)*q);)
            q++;
        if (!*q)
            continue;

        if (!header) {
            if (strcmp(q, "OCMEDIA 1") != 0) {
                snprintf(m->bad, sizeof m->bad, "it does not start with OCMEDIA 1");
                return 0;
            }
            header = 1;
            continue;
        }

        got = sscanf(q, "%31s %2047s %2047s %63s %79s %31s %63s %4103s", kind, a, b, c, d, e, f, g);
        if (got >= 1 && !strcmp(kind, "mirror")) {
            LM_Mirror *mr;
            long long base = -1;
            if (got != 4 || lm_find_disc(a) < 0
                || (strncmp(b, "http://", 7) && strncmp(b, "https://", 8)) || !lm_num(c, &base)) {
                snprintf(m->bad, sizeof m->bad, "line %d is not a mirror line it can read", lineno);
                return 0;
            }
            if (m->nmir >= LM_MAX_MIRRORS) {
                snprintf(m->bad, sizeof m->bad, "it lists more than %d mirrors", LM_MAX_MIRRORS);
                return 0;
            }
            if (strlen(b) >= sizeof m->mir[0].url - 1) {
                snprintf(m->bad, sizeof m->bad, "line %d names an address too long to use", lineno);
                return 0;
            }
            mr = &m->mir[m->nmir++];
            mr->disc = lm_find_disc(a);
            memcpy(mr->url, b, strlen(b) + 1);
            mr->base = base;
            continue;
        }
        if (got >= 1 && !strcmp(kind, "zip")) {
            LM_Zip *z = &m->zips[m->nzip];
            if (got != 6 || m->nzip >= LM_MAX_ZIPS || (z->disc = lm_find_disc(a)) < 0
                || (strncmp(b, "http://", 7) && strncmp(b, "https://", 8))
                || !lm_num(c, &z->data) || !lm_num(d, &z->size) || z->size <= 0
                || !lm_num(e, &z->earlier)) {
                snprintf(m->bad, sizeof m->bad, "line %d is not a zip line it can read", lineno);
                return 0;
            }
            snprintf(z->url, sizeof z->url, "%s", b);
            m->nzip++;
            continue;
        }
        /* After the file it is about: a place in the zip that `earlier` does not give. */
        if (got >= 1 && !strcmp(kind, "zipat")) {
            long long at = -1;
            for (i = 0; i < m->nfiles && strcmp(m->files[i].rel, a); i++) {}
            if (got != 3 || i == m->nfiles || !lm_num(b, &at)) {
                snprintf(m->bad, sizeof m->bad, "line %d is not a zipat line it can read", lineno);
                return 0;
            }
            m->files[i].zipat = at;
            continue;
        }
        if (got >= 1 && !strcmp(kind, "module")) {
            if (got != 2 || !lmod_known_folder(a) || strlen(a) >= sizeof m->modules[0]) {
                snprintf(m->bad, sizeof m->bad, "line %d names a module this launcher does not know",
                         lineno);
                return 0;
            }
            for (j = 0; j < m->nmodules; j++)
                if (!strcmp(m->modules[j], a)) {
                    snprintf(m->bad, sizeof m->bad, "it names the module %.40s twice", a);
                    return 0;
                }
            if (m->nmodules >= LM_MAX_MODULES) {
                snprintf(m->bad, sizeof m->bad, "it names more than %d modules", LM_MAX_MODULES);
                return 0;
            }
            memcpy(m->modules[m->nmodules++], a, strlen(a) + 1);
            continue;
        }
        if (got >= 1 && !strcmp(kind, "file")) {
            LM_File *fl;
            long long size = -1, off = -1;
            size_t nhex = got == 8 ? strlen(g) : 0;
            if ((got != 7 && got != 8) || lm_find_comp(a) < 0 || strlen(b) >= sizeof fl->rel
                || !lm_rel_ok(b) || !lm_num(c, &size) || size <= 0
                || !lm_hex64(d) || lm_find_disc(e) < 0 || !lm_num(f, &off)
                || (got == 8 && (nhex % 2 || nhex > 2 * LM_MAX_HEAD || (long long)nhex / 2 >= size
                                 || !lm_hexbytes(g, NULL)))) {
                snprintf(m->bad, sizeof m->bad, "line %d is not a file line it can read", lineno);
                return 0;
            }
            if (m->nfiles >= capf) {
                LM_File *grown;
                capf = capf ? capf * 2 : 64;
                grown = (LM_File *)realloc(m->files, (size_t)capf * sizeof *grown);
                if (!grown) {
                    snprintf(m->bad, sizeof m->bad, "out of memory");
                    return 0;
                }
                m->files = grown;
            }
            fl = &m->files[m->nfiles++];
            fl->zipat = -1;
            fl->comp = lm_find_comp(a);
            memcpy(fl->rel, b, strlen(b) + 1);
            fl->size = size;
            memcpy(fl->sha, d, 64); /* lm_hex64 has checked it is exactly 64 */
            fl->sha[64] = '\0';
            fl->disc = lm_find_disc(e);
            fl->offset = off;
            fl->head = NULL;
            fl->nhead = 0;
            fl->module = -1;
            if (nhex) {
                fl->head = (unsigned char *)malloc(nhex / 2);
                if (!fl->head) {
                    snprintf(m->bad, sizeof m->bad, "out of memory");
                    return 0;
                }
                lm_hexbytes(g, fl->head);
                fl->nhead = (int)(nhex / 2);
            }
            continue;
        }
        if (got >= 1 && !strcmp(kind, "legacy")) {
            LM_Legacy *lg;
            if (got != 3 || lm_find_comp(a) < 0 || strlen(b) >= sizeof lg->rel || !lm_rel_ok(b)) {
                snprintf(m->bad, sizeof m->bad, "line %d is not a legacy line it can read",
                         lineno);
                return 0;
            }
            if (m->nlegacy >= capl) {
                LM_Legacy *grown;
                capl = capl ? capl * 2 : 32;
                grown = (LM_Legacy *)realloc(m->legacy, (size_t)capl * sizeof *grown);
                if (!grown) {
                    snprintf(m->bad, sizeof m->bad, "out of memory");
                    return 0;
                }
                m->legacy = grown;
            }
            lg = &m->legacy[m->nlegacy++];
            lg->comp = lm_find_comp(a);
            memcpy(lg->rel, b, strlen(b) + 1);
            continue;
        }
        snprintf(m->bad, sizeof m->bad, "line %d is a kind of line it does not know", lineno);
        return 0;
    }
    if (!header) {
        snprintf(m->bad, sizeof m->bad, "it is empty");
        return 0;
    }

    /* One name, one file: a second line for the same path would download it twice
     * and remove it once. And every file needs somewhere to come from. */
    for (i = 0; i < m->nfiles; i++) {
        int has = 0;
        for (j = i + 1; j < m->nfiles; j++)
            if (lm_same_name(m->files[i].rel, m->files[j].rel)) {
                snprintf(m->bad, sizeof m->bad, "it lists %.200s twice", m->files[i].rel);
                return 0;
            }
        for (j = 0; j < m->nmir; j++)
            if (m->mir[j].disc == m->files[i].disc)
                has = 1;
        if (!has) {
            snprintf(m->bad, sizeof m->bad, "%.200s comes from %s, which has no mirror",
                     m->files[i].rel, lm_disc_name[m->files[i].disc]);
            return 0;
        }
        /* Its module, by its first folder. A file in a module's folder with no module
         * line for it would be fetched into every install, so that is refused. */
        {
            char top[40];
            size_t k = strcspn(m->files[i].rel, "/");
            if (m->files[i].rel[k] == '/' && k < sizeof top) {
                memcpy(top, m->files[i].rel, k);
                top[k] = '\0';
                for (j = 0; j < m->nmodules; j++)
                    if (!strcmp(m->modules[j], top))
                        m->files[i].module = j;
                if (m->files[i].module < 0 && lmod_known_folder(top)) {
                    snprintf(m->bad, sizeof m->bad,
                             "%.200s is in the %s folder and it names no module line for it",
                             m->files[i].rel, top);
                    return 0;
                }
            }
        }
    }
    return 1;
}

/* Which of the manifest's modules are installed in the folder now. */
static void lm_modules_now(const LM_State *m, int inst[LM_MAX_MODULES])
{
    int j;
    for (j = 0; j < LM_MAX_MODULES; j++)
        inst[j] = j < m->nmodules && lmod_folder_installed(m->dir, m->modules[j]);
}

/* Whether a file belongs to this install: the game's own always, a module's only where
 * that module is installed. */
static int lm_counts(const LM_File *f, const int inst[LM_MAX_MODULES])
{
    return f->module < 0 || inst[f->module];
}

static char *lm_read_text(const char *path)
{
    FILE *f = fopen(path, "rb");
    char *buf;
    long n;
    if (!f)
        return NULL;
    if (fseek(f, 0, SEEK_END) != 0 || (n = ftell(f)) < 0 || n > 4 * 1024 * 1024) {
        fclose(f);
        return NULL;
    }
    rewind(f);
    buf = (char *)malloc((size_t)n + 1);
    if (!buf) {
        fclose(f);
        return NULL;
    }
    if (fread(buf, 1, (size_t)n, f) != (size_t)n) {
        free(buf);
        fclose(f);
        return NULL;
    }
    buf[n] = '\0';
    fclose(f);
    return buf;
}

/* ------------------------------------------------------------------------ *
 * Life cycle and the accessors.
 * ------------------------------------------------------------------------ */

LM_State *lm_create(const char *dir, const char *manifest_override_path)
{
    LM_State *m = (LM_State *)calloc(1, sizeof *m);
    if (!m)
        return NULL;
    m->mx = SDL_CreateMutex();
    m->stall = 30;
    m->phase = LM_IDLE;
    snprintf(m->dir, sizeof m->dir, "%s", dir ? dir : ".");
    snprintf(m->record, sizeof m->record, "%s", LZ_MEDIA_RECORD);

    if (manifest_override_path && *manifest_override_path) {
        char *text = lm_read_text(manifest_override_path);
        if (!text) {
            snprintf(m->bad, sizeof m->bad, "%s could not be read", manifest_override_path);
        } else {
            m->ok = lm_parse(m, text);
            free(text);
        }
    } else {
        m->ok = lm_parse(m, LMEDIA_MANIFEST);
    }
    if (!m->ok)
        snprintf(m->status, sizeof m->status,
                 "the list of movies and music in this launcher is damaged (%.200s), so nothing "
                 "can be downloaded",
                 m->bad);
    return m;
}

/* Settings owns a physically scoped manifest: reads, legacy cleanup, resumed parts,
 * and removal all see exactly the same game's file set. The first-install/CLI
 * combined manifest remains available through lm_create. */
LM_State *lm_create_game(const char *dir, const char *override, int ra)
{
    LM_State *m = lm_create(dir, override);
    int i, n = 0;
    if (!m) return NULL;
    for (i = 0; i < m->nfiles; i++) {
        if ((!strncmp(m->files[i].rel, "ra3d/", 5)) == !!ra)
            m->files[n++] = m->files[i];
        else free(m->files[i].head);
    }
    m->nfiles = n; n = 0;
    for (i = 0; i < m->nlegacy; i++)
        if ((!strncmp(m->legacy[i].rel, "ra3d/", 5)) == !!ra)
            m->legacy[n++] = m->legacy[i];
    m->nlegacy = n;
    snprintf(m->record, sizeof m->record, "opencnc3d-media-%s.txt", ra ? "ra" : "td");
    return m;
}

int lm_language_pack(int ra, int index, char *code, int code_len, char *name, int name_len)
{
    const char *p = LANG_MANIFEST;
    char c[16], game[16], label[80];
    int count = 0;
    while (*p) {
        const char *nl = strchr(p, '\n');
        if (sscanf(p, "pack %15s %15s %79[^\n]", c, game, label) == 3 &&
            !strcmp(game, ra ? "ra" : "td") && count++ == index) {
            snprintf(code, (size_t)code_len, "%s", c);
            snprintf(name, (size_t)name_len, "%s", label);
            return 1;
        }
        if (!nl) break;
        p = nl + 1;
    }
    return 0;
}

/* Adapt the existing pinned language catalog to the same safe range downloader.
 * Only the selected pack's exact paths may enter this manifest. */
LM_State *lm_create_language(const char *dir, int ra, const char *code, const char *override)
{
    LM_State *m = (LM_State *)calloc(1, sizeof *m);
    char *owned = override ? lm_read_text(override) : NULL;
    const char *source = override ? owned : LANG_MANIFEST, *p;
    char *text, prefix[80];
    size_t used;
    int files = 0;
    if (!m) { free(owned); return NULL; }
    m->mx = SDL_CreateMutex(); m->stall = 30; m->phase = LM_IDLE;
    snprintf(m->dir, sizeof m->dir, "%s", dir ? dir : ".");
    if (!code || (strcmp(code, "de") && (strcmp(code, "fr") || !ra)) || !source ||
        strncmp(source, "OCLANG 1\n", 9)) {
        snprintf(m->status, sizeof m->status, "The language catalog could not be read.");
        free(owned); return m;
    }
    snprintf(m->record, sizeof m->record, "opencnc3d-language-%s-%s.txt", ra ? "ra" : "td", code);
    snprintf(prefix, sizeof prefix, "%s%s/", ra ? "ra3d/lang/" : "dosdata/lang/", code);
    text = (char *)malloc(2 * strlen(source) + 128);
    if (!text) { free(owned); lm_destroy(m); return NULL; }
    strcpy(text, ra ? "OCMEDIA 1\nmodule ra3d\n" : "OCMEDIA 1\n"); used = strlen(text);
    p = source;
    while (*p) {
        const char *nl = strchr(p, '\n');
        size_t n = nl ? (size_t)(nl - p) : strlen(p);
        char c[16], game[16], rel[512], line[8192]; int rest = 0;
        if (n >= sizeof line) { snprintf(m->bad, sizeof m->bad, "language catalog line too long"); break; }
        memcpy(line, p, n); line[n] = 0;
        if (!strncmp(line, "mirror ", 7)) {
            memcpy(text + used, p, n); used += n; text[used++] = '\n';
        } else if (sscanf(line, "file %15s %15s %511s %n", c, game, rel, &rest) == 3 && rest > 0 && (size_t)rest < n &&
                   !strcmp(c, code) && !strcmp(game, ra ? "ra" : "td")) {
            if (strncmp(rel, prefix, strlen(prefix))) {
                snprintf(m->bad, sizeof m->bad, "language file outside its pack"); break;
            }
            used += (size_t)sprintf(text + used, "file movies %s ", rel);
            memcpy(text + used, line + rest, n - (size_t)rest);
            used += n - (size_t)rest; text[used++] = '\n'; files++;
        }
        if (!nl) break;
        p = nl + 1;
    }
    text[used] = 0;
    if (!m->bad[0] && files) m->ok = lm_parse(m, text);
    if (!m->ok) snprintf(m->status, sizeof m->status, "The language pack cannot be managed (%.200s).", m->bad);
    free(text); free(owned); return m;
}

void lm_destroy(LM_State *m)
{
    int i;
    if (!m)
        return;
    m->cancel = 1;
    if (m->worker)
        SDL_WaitThread(m->worker, NULL);
    for (i = 0; i < m->nfiles; i++)
        free(m->files[i].head);
    free(m->files);
    free(m->legacy);
    SDL_DestroyMutex(m->mx);
    free(m);
}

void lm_set_stall(LM_State *m, int seconds)
{
    if (m && seconds > 0)
        m->stall = seconds;
}

void lm_installed(LM_State *m, int *movies, int *music)
{
    int have[LM_NCOMP] = {1, 1}, count[LM_NCOMP] = {0, 0}, i, inst[LM_MAX_MODULES];
    if (!m) {
        if (movies)
            *movies = 0;
        if (music)
            *music = 0;
        return;
    }
    lm_modules_now(m, inst);
    for (i = 0; i < m->nfiles; i++) {
        char path[1600];
        const LM_File *f = &m->files[i];
        if (!lm_counts(f, inst))
            continue;
        count[f->comp]++;
        snprintf(path, sizeof path, "%s/%s", m->dir, f->rel);
        if (ln_file_size(path) != f->size)
            have[f->comp] = 0;
    }
    if (movies)
        *movies = count[LM_MOVIES] > 0 && have[LM_MOVIES];
    if (music)
        *music = count[LM_MUSIC] > 0 && have[LM_MUSIC];
}

void lm_present_any(LM_State *m, int *movies, int *music, long long *movies_bytes,
                    long long *music_bytes)
{
    int any[LM_NCOMP] = {0, 0}, i;
    long long bytes[LM_NCOMP] = {0, 0};
    if (m) {
        for (i = 0; i < m->nfiles + m->nlegacy; i++) {
            const char *rel = i < m->nfiles ? m->files[i].rel : m->legacy[i - m->nfiles].rel;
            int comp = i < m->nfiles ? m->files[i].comp : m->legacy[i - m->nfiles].comp;
            char path[1600], part[1640], rpart[1660];
            long long n, p, r;
            snprintf(path, sizeof path, "%s/%s", m->dir, rel);
            snprintf(part, sizeof part, "%s%s", path, LZ_PART);
            snprintf(rpart, sizeof rpart, "%s%s", path, LM_RANGE_PART);
            n = ln_file_size(path);
            p = ln_file_size(part);
            r = ln_file_size(rpart);
            if (n >= 0 || p >= 0 || r >= 0)
                any[comp] = 1;
            bytes[comp] += (n > 0 ? n : 0) + (p > 0 ? p : 0) + (r > 0 ? r : 0);
        }
    }
    if (movies)
        *movies = any[LM_MOVIES];
    if (music)
        *music = any[LM_MUSIC];
    if (movies_bytes)
        *movies_bytes = bytes[LM_MOVIES];
    if (music_bytes)
        *music_bytes = bytes[LM_MUSIC];
}

int lm_wanted(LM_State *m, int *movies, int *music, int *movies_pending, int *music_pending)
{
    char path[1600], line[256];
    int want[LM_NCOMP] = {-1, -1}, pend[LM_NCOMP] = {0, 0}, k;
    FILE *f;

    if (movies)
        *movies = 0;
    if (music)
        *music = 0;
    if (movies_pending)
        *movies_pending = 0;
    if (music_pending)
        *music_pending = 0;
    if (!m)
        return 0;
    snprintf(path, sizeof path, "%s/%s", m->dir, m->record);
    f = fopen(path, "rb");
    if (!f)
        return 0;
    while (fgets(line, sizeof line, f)) {
        char key[32], val[32];
        if (line[0] == '#' || sscanf(line, "%31s %31s", key, val) != 2)
            continue;
        for (k = 0; k < LM_NCOMP; k++) {
            char state_key[40];
            snprintf(state_key, sizeof state_key, "%s_state", lm_comp_name[k]);
            if (!strcmp(key, lm_comp_name[k]))
                want[k] = !strcmp(val, "yes") ? 1 : !strcmp(val, "no") ? 0 : -1;
            else if (!strcmp(key, state_key))
                pend[k] = !strcmp(val, "pending");
        }
    }
    fclose(f);
    if (want[LM_MOVIES] < 0 || want[LM_MUSIC] < 0)
        return 0;
    if (movies)
        *movies = want[LM_MOVIES];
    if (music)
        *music = want[LM_MUSIC];
    if (movies_pending)
        *movies_pending = pend[LM_MOVIES];
    if (music_pending)
        *music_pending = pend[LM_MUSIC];
    return 1;
}

void lm_sizes(LM_State *m, long long *movies_bytes, long long *music_bytes)
{
    long long sizes[LM_NCOMP] = {0, 0};
    int i, inst[LM_MAX_MODULES];
    if (m) {
        lm_modules_now(m, inst);
        for (i = 0; i < m->nfiles; i++)
            if (lm_counts(&m->files[i], inst))
                sizes[m->files[i].comp] += m->files[i].size;
    }
    if (movies_bytes)
        *movies_bytes = sizes[LM_MOVIES];
    if (music_bytes)
        *music_bytes = sizes[LM_MUSIC];
}

void lm_missing(LM_State *m, long long *movies_bytes, long long *music_bytes)
{
    long long sizes[LM_NCOMP] = {0, 0};
    int i, inst[LM_MAX_MODULES];
    if (m) {
        lm_modules_now(m, inst);
        for (i = 0; i < m->nfiles; i++) {
            char path[1600];
            const LM_File *f = &m->files[i];
            if (!lm_counts(f, inst))
                continue;
            snprintf(path, sizeof path, "%s/%s", m->dir, f->rel);
            if (ln_file_size(path) != f->size)
                sizes[f->comp] += f->size;
        }
    }
    if (movies_bytes)
        *movies_bytes = sizes[LM_MOVIES];
    if (music_bytes)
        *music_bytes = sizes[LM_MUSIC];
}

void lm_game_sizes(LM_State *m,long long *movies,long long *music)
{
    long long sizes[LM_NCOMP]={0,0};int i;
    if(m)for(i=0;i<m->nfiles;i++)sizes[m->files[i].comp]+=m->files[i].size;
    if(movies)*movies=sizes[LM_MOVIES];
    if(music)*music=sizes[LM_MUSIC];
}

void lm_cancel(LM_State *m)
{
    if (m)
        m->cancel = m->stop = 1;
}

LM_Phase lm_phase(LM_State *m)
{
    LM_Phase p;
    if (!m)
        return LM_IDLE;
    lm_lock(m);
    p = m->phase;
    lm_unlock(m);
    return p;
}

void lm_bytes(LM_State *m, long long *done, long long *total)
{
    if (!m) {
        *done = *total = 0;
        return;
    }
    lm_lock(m);
    *done = m->shown;
    *total = m->total;
    lm_unlock(m);
    if (*total > 0 && *done > *total)
        *done = *total;
}

void lm_item(LM_State *m, char *buf, int len)
{
    if (!m) {
        snprintf(buf, (size_t)len, "%s", "");
        return;
    }
    lm_lock(m);
    snprintf(buf, (size_t)len, "%s", m->item);
    lm_unlock(m);
}

void lm_status(LM_State *m, char *buf, int len)
{
    if (!m) {
        snprintf(buf, (size_t)len, "%s", "");
        return;
    }
    lm_lock(m);
    snprintf(buf, (size_t)len, "%s", m->status);
    lm_unlock(m);
}

int lm_offline(LM_State *m)
{
    int o;
    if (!m)
        return 0;
    lm_lock(m);
    o = m->offline;
    lm_unlock(m);
    return o;
}

/* ------------------------------------------------------------------------ *
 * The disk.
 * ------------------------------------------------------------------------ */

/* The full path of `rel` inside the install, made only through lz_inside, so that a
 * folder on its way that is a link or a file refuses it. A refusal fills `why`. A path
 * that is itself a link is refused too: neither a download nor a removal acts on one. */
static int lm_path(const LM_State *m, const char *rel, char *out, size_t outlen, char *why,
                   int whylen)
{
    size_t n;
    if (!lz_inside(m->dir, rel, out, outlen)) {
        n = strlen(m->dir);
        if (out[0] && !strncmp(out, m->dir, n) && out[n] && out[n + 1])
            snprintf(why, (size_t)whylen,
                     "%s in the game folder is a link or a file, not a real folder, so %s was "
                     "left alone",
                     out + n + 1, lm_base(rel));
        else
            snprintf(why, (size_t)whylen, "%s could not be checked, so it was left alone", rel);
        return 0;
    }
    if (lz_is_symlink(out)) {
        snprintf(why, (size_t)whylen, "%s in the game folder is a link, so it was left alone", rel);
        return 0;
    }
    return 1;
}

/* Something on the name: a file, a folder, a link. */
static int lm_exists(const char *path)
{
#ifdef _WIN32
    return GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES;
#else
    struct stat st;
    return lstat(path, &st) == 0;
#endif
}

/* `from` onto `to`, replacing it. Windows' rename refuses an existing target, and
 * removing the target first would leave a moment with neither file. */
static int lm_replace(const char *from, const char *to)
{
#ifdef _WIN32
    int tries;
    for (tries = 0; tries < 20; tries++) {
        if (MoveFileExA(from, to, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            return 1;
        Sleep(50); /* a scanner reading the file that was just written */
    }
    return 0;
#else
    return rename(from, to) == 0;
#endif
}

/* Removes one name, if anything is on it. 1 when nothing is there afterwards. */
static int lm_remove(const char *path)
{
    if (!lm_exists(path))
        return 1;
#ifdef _WIN32
    {
        DWORD a = GetFileAttributesA(path);
        if (a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY))
            return 0; /* a folder on a file's name is not this file's to remove */
        if (a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_READONLY))
            SetFileAttributesA(path, a & ~(DWORD)FILE_ATTRIBUTE_READONLY);
    }
#else
    {
        struct stat st;
        if (lstat(path, &st) == 0 && S_ISDIR(st.st_mode))
            return 0;
    }
#endif
    remove(path);
    return !lm_exists(path);
}

/* The record, written whole and renamed over the old one, so a kill leaves the old
 * record or the new one and never half of either. Called with the install lock held. */
static int lm_keep_record(LM_State *m)
{
    char path[1600], line[256], why[300];
    FILE *f;
    int k, ok;
    m->keep_record = 0;
    for (k = 0; k < LM_NCOMP; k++) {
        m->keep_want[k] = 0;
        snprintf(m->keep_state[k], sizeof m->keep_state[k], "none");
    }
    if (!lm_path(m, m->record, path, sizeof path, why, sizeof why)) return 0;
    f = fopen(path, "rb");
    if (!f) return !lm_exists(path);
    m->keep_record = 1;
    while (fgets(line, sizeof line, f)) {
        char key[32], val[32];
        if (line[0] == '#' || sscanf(line, "%31s %31s", key, val) != 2) continue;
        for (k = 0; k < LM_NCOMP; k++) {
            char state_key[40];
            snprintf(state_key, sizeof state_key, "%s_state", lm_comp_name[k]);
            if (!strcmp(key, lm_comp_name[k])) m->keep_want[k] = !strcmp(val, "yes");
            else if (!strcmp(key, state_key))
                snprintf(m->keep_state[k], sizeof m->keep_state[k], "%s", val);
        }
    }
    ok = !ferror(f);
    fclose(f);
    return ok;
}

static int lm_write_record(LM_State *m, const char *state[LM_NCOMP])
{
    char path[1600], part[1640], why[300];
    FILE *f;
    int ok;

    /* An entirely unchecked reinstall is a genuine no-op, including comments
     * and timestamps in an existing selection record. */
    if (m->add_only && !m->want[LM_MOVIES] && !m->want[LM_MUSIC] && m->keep_record)
        return 1;

    if (!lm_path(m, m->record, path, sizeof path, why, sizeof why))
        return 0;
    snprintf(part, sizeof part, "%s%s", path, LZ_PART);
    remove(part);
    f = fopen(part, "wb");
    if (!f)
        return 0;
    ok = fprintf(f,
                 "# Written by the OpenCNC3D launcher. Delete this file to see the setup screen "
                 "again.\n"
                 "movies %s\nmusic %s\nmovies_state %s\nmusic_state %s\n",
                 (m->want[LM_MOVIES] || (m->add_only && m->keep_want[LM_MOVIES])) ? "yes" : "no",
                 (m->want[LM_MUSIC] || (m->add_only && m->keep_want[LM_MUSIC])) ? "yes" : "no",
                 state[LM_MOVIES], state[LM_MUSIC])
         > 0;
    if (fflush(f) != 0)
        ok = 0;
    if (fclose(f) != 0)
        ok = 0;
    if (!ok || !lm_replace(part, path)) {
        remove(part);
        return 0;
    }
    return 1;
}

/* ------------------------------------------------------------------------ *
 * The worker.
 * ------------------------------------------------------------------------ */

/* The bytes so far, under mx. The bar shows the most they have ever been in this job,
 * so a file fetched a second time is counted again without the bar stepping back. */
static void lm_set_done_locked(LM_State *m, long long done)
{
    m->done = done;
    if (done > m->shown)
        m->shown = done;
}

/* A wait that a Cancel cuts short. Returns 0 when cancelled. */
static int lm_wait(LM_State *m, int seconds)
{
    int i;
    for (i = 0; i < seconds * 10; i++) {
        if (m->stop)
            return 0;
        SDL_Delay(100);
    }
    return !m->stop;
}

/* The order files are fetched in: movies before music, and the small ones first in
 * each, so the bar and the counter move early. Ties keep the manifest's order. */
static int lm_by_size(const void *a, const void *b)
{
    const LM_File *fa = *(const LM_File *const *)a, *fb = *(const LM_File *const *)b;
    if (fa->comp != fb->comp)
        return fa->comp - fb->comp;
    if (fa->size != fb->size)
        return fa->size < fb->size ? -1 : 1;
    return fa < fb ? -1 : (fa > fb ? 1 : 0);
}

/* The downloads' shared bookkeeping. Everything here changes only under m->mx. */
typedef struct
{
    LM_State *m;
    int dead[LM_MAX_MIRRORS];   /* never reached this job: not asked again          */
    int active[LM_MAX_MIRRORS]; /* downloads running from it now                    */
    int slow[LM_MAX_MIRRORS];   /* times it was left for crawling: asked last       */
    int reached;                /* some host answered something, at least once      */
    double best;                /* the fastest any one download has been, bytes/ms  */

    const LM_File **fetch;
    const long long *parts;     /* what each file's part held when the job began    */
    int nfetch, next;
    long long finished, rest;   /* files done; part files nobody has started on yet */
    long long slot[LM_WORKERS]; /* the file each download is at                     */

    /* The backup. */
    int *left;                  /* for each file: 1 when it waits for the zip      */
    int nozip, zipnow;          /* no more speed tests; used for all that is left   */
    int ziptried;               /* it had its turn, so a failure now is the last word */
    int skip[16];               /* discs whose mirrors gave nothing                */
    Uint32 began;
    long long before;           /* `finished` when these downloads began           */

    int failed, offline, fail_comp;
    char why[512];              /* the first failure: the one worth reading         */
} LM_Job;

typedef struct
{
    LM_Job *job;
    int slot;
    int may_switch, slow;
    Uint32 since;
    long long from;
} LM_Tick;

/* The bar: the files finished, the ones arriving, and what earlier attempts left in the
 * part files still to come, so it never steps back when the next file starts. */
static void lm_progress_locked(LM_Job *job)
{
    long long done = job->finished + job->rest;
    int i;
    for (i = 0; i < LM_WORKERS; i++)
        done += job->slot[i];
    lm_set_done_locked(job->m, done);
}

static int lm_tick(void *user, long long have, long long total)
{
    LM_Tick *t = (LM_Tick *)user;
    LM_Job *job = t->job;
    const Uint32 now = SDL_GetTicks(), ms = now - t->since;
    (void)total;
    lm_lock(job->m);
    job->slot[t->slot] = have;
    lm_progress_locked(job);
    if (t->from < 0) {
        t->from = have;
        t->since = now;
    } else if (ms >= LM_SLOW_MS) {
        const double rate = (double)(have - t->from) / ms;
        if (rate > job->best)
            job->best = rate;
        if (t->may_switch && rate * 1000 < LM_SLOW_RATE && rate * 4 < job->best)
            t->slow = 1;
        t->from = have;
        t->since = now;
    }
    lm_unlock(job->m);
    return !job->m->stop && !t->slow && !job->zipnow;
}

/* The backup for a disc, the one after `after`; -1 when there is none. */
static int lm_zip_of(const LM_State *m, int disc, int after)
{
    int i;
    for (i = after + 1; i < m->nzip; i++)
        if (m->zips[i].disc == disc)
            return i;
    return -1;
}

static void lm_zip_path(const LM_State *m, int disc, char *out, size_t len)
{
    snprintf(out, len, "%s/opencnc3d-disc-%s%s", m->dir, lm_disc_name[disc], LZ_PART);
}

typedef struct
{
    LM_Job *job;
    Uint32 until;     /* for the speed test: when to stop, or 0 */
    Uint32 since;     /* and its first bytes                     */
    long long first, have;
    long long size, worth; /* the zip, and what the files out of it count for */
} LM_ZipTick;

static int lm_zip_tick(void *user, long long have, long long total)
{
    LM_ZipTick *t = (LM_ZipTick *)user;
    (void)total;
    if (t->until) {
        if (!t->since && have > 0) {
            t->since = SDL_GetTicks();
            t->first = have;
        }
        t->have = have;
        return !t->job->m->stop && !SDL_TICKS_PASSED(SDL_GetTicks(), t->until);
    }
    lm_lock(t->job->m);
    t->job->slot[0] = (long long)((double)t->worth * (double)have / (double)t->size);
    lm_progress_locked(t->job);
    lm_unlock(t->job->m);
    return !t->job->m->stop;
}

#define LM_ZIP_AFTER_MS 15000 /* the mirrors get this long to show their speed    */
#define LM_ZIP_RATE 1024      /* bytes/ms: at 1 MB/s and above, they are left alone */
#define LM_ZIP_TEST_MS 5000

/* THE MIRRORS CRAWL, ALL TOGETHER: would the zips be quicker? They are whole discs, far
 * more bytes, and the slow part may be the player's own line, so a few seconds of one are
 * measured first. Asked once in a job, by whichever download is between two files. */
static void lm_zip_maybe(LM_Job *job)
{
    LM_State *m = job->m;
    const Uint32 ms = SDL_GetTicks() - job->began;
    double rate, ziprate;
    long long files = 0, zips = 0, done;
    int i, z = -1, seen[16];
    char path[1600], err[400];
    LM_ZipTick t;

    lm_lock(m);
    done = job->finished - job->before;
    for (i = 0; i < LM_WORKERS; i++)
        done += job->slot[i];
    rate = (double)done / (ms ? ms : 1);
    if (job->nozip || ms < LM_ZIP_AFTER_MS || rate >= LM_ZIP_RATE) {
        lm_unlock(m);
        return;
    }
    job->nozip = 1;
    memset(seen, 0, sizeof seen);
    for (i = job->next; i < job->nfetch; i++) {
        const int disc = job->fetch[i]->disc, k = lm_zip_of(m, disc, -1);
        files += job->fetch[i]->size;
        if (k < 0) {
            lm_unlock(m);
            return;
        }
        if (!seen[disc]) {
            zips += m->zips[k].size;
            z = k;
        }
        seen[disc] = 1;
    }
    lm_unlock(m);
    if (z < 0)
        return;
    memset(&t, 0, sizeof t);
    t.job = job;
    t.until = SDL_GetTicks() + LM_ZIP_TEST_MS;
    if (!t.until)
        t.until = 1;
    lm_zip_path(m, m->zips[z].disc, path, sizeof path);
    ln_get_range(m->zips[z].url, NULL, path, m->zips[z].data, m->zips[z].size, m->stall, &m->stop,
                 lm_zip_tick, &t, NULL, err, sizeof err);
    remove(path);
    if (!t.since || SDL_GetTicks() == t.since)
        return;
    ziprate = (double)(t.have - t.first) / (SDL_GetTicks() - t.since);
    if (ziprate > 0 && (double)zips / ziprate * 1.5 < (double)files / (rate > 0.001 ? rate : 0.001)) {
        lm_lock(m);
        job->zipnow = 1;
        lm_unlock(m);
    }
}

/* The copy to ask for a file: of those not asked yet, the one that crawled least, then
 * the one with the fewest downloads running, and the manifest's order between equals. `avoid` was too slow a moment ago
 * and is used only when there is no other. -1 when none is left. */
static int lm_pick(LM_Job *job, const LM_File *f, const int *asked, int avoid)
{
    LM_State *m = job->m;
    int i, best = -1;
    lm_lock(m);
    for (i = 0; i < m->nmir; i++) {
        if (m->mir[i].disc != f->disc || job->dead[i] || asked[i] || i == avoid)
            continue;
        if (best < 0 || job->slow[i] < job->slow[best] ||
            (job->slow[i] == job->slow[best] && job->active[i] < job->active[best]))
            best = i;
    }
    if (best < 0 && avoid >= 0 && !job->dead[avoid] && !asked[avoid])
        best = avoid;
    if (best >= 0)
        job->active[best]++;
    lm_unlock(m);
    return best;
}

/* A file with a head, written whole: the head, then the range that has arrived in
 * `rpart`, into `part`. 1 when it is all there. */
static int lm_join(const LM_File *f, const char *rpart, const char *part)
{
    FILE *in, *out;
    char buf[16384]; /* on the worker's stack */
    size_t n;
    int ok;
    remove(part);
    in = fopen(rpart, "rb");
    if (!in)
        return 0;
    out = fopen(part, "wb");
    if (!out) {
        fclose(in);
        return 0;
    }
    ok = fwrite(f->head, 1, (size_t)f->nhead, out) == (size_t)f->nhead;
    while (ok && (n = fread(buf, 1, sizeof buf, in)) > 0)
        ok = fwrite(buf, 1, n, out) == n;
    if (ferror(in))
        ok = 0;
    fclose(in);
    if (fflush(out) != 0)
        ok = 0;
    if (fclose(out) != 0)
        ok = 0;
    if (!ok)
        remove(part);
    return ok;
}

/* What one mirror gave. LM_SLOWER keeps the part file for the next one to carry on. */
enum { LM_GOT = 1, LM_NEXT = 0, LM_STOPPED = -1, LM_DISK = -2, LM_SLOWER = -3 };

/* One file from one mirror, up to LM_ATTEMPTS times. */
static int lm_fetch_from(LM_Job *job, int i, const LM_File *f, const char *path, LM_Tick *tick,
                         char *why, int whylen)
{
    LM_State *m = job->m;
    const LM_Mirror *mr = &m->mir[i];
    char part[1640], rpart[1660], err[400];
    const char *into;
    int attempt;

    snprintf(part, sizeof part, "%s%s", path, LZ_PART);
    snprintf(rpart, sizeof rpart, "%s%s", path, LM_RANGE_PART);
    /* A file with a head fetches its range into a part file of its own, so the part a
     * resume reads is only ever the disc's bytes. */
    into = f->nhead ? rpart : part;

    for (attempt = 1; attempt <= LM_ATTEMPTS; attempt++) {
        long status = 0;
        int rc;

        if (m->stop)
            return LM_STOPPED;
        tick->from = -1;
        tick->slow = 0;
        err[0] = '\0';
        rc = ln_get_range(mr->url, NULL, into, mr->base + f->offset, f->size - f->nhead,
                          m->stall, &m->stop, lm_tick, tick, &status, err, sizeof err);
        lm_lock(m);
        /* A small file is in before it is ever measured, and its speed counts too. */
        if (rc == LN_RANGE_OK && tick->from >= 0 && SDL_GetTicks() - tick->since >= 200) {
            const double rate = (double)(f->size - f->nhead - tick->from) / (SDL_GetTicks() - tick->since);
            if (rate > job->best)
                job->best = rate;
        }
        if (rc != LN_RANGE_NOCONNECT)
            job->reached = 1;
        if (rc == LN_RANGE_NOCONNECT || rc == LN_RANGE_NORANGE)
            /* Not reached at all, or answering Range with something else: it will do
             * the same for every other file, so it is not asked again in this job. */
            job->dead[i] = 1;
        lm_unlock(m);

        if (rc == LN_RANGE_OK) {
            char hex[80], herr[256];
            if (f->nhead && !lm_join(f, rpart, part)) {
                snprintf(why, (size_t)whylen,
                         "the disk would not take %.200s. Make some room, then try again",
                         lm_base(f->rel));
                return LM_DISK;
            }
            if (!lz_sha256_file(part, hex, herr, sizeof herr)) {
                snprintf(why, (size_t)whylen, "%.200s could not be read back to check it",
                         lm_base(f->rel));
                return LM_DISK;
            }
            if (strcmp(hex, f->sha) != 0) {
                /* The host answered with the right number of bytes and the wrong
                 * ones: a page instead of a file, a different edition of the disc.
                 * Asking it again gets the same bytes, so the next host is asked. */
                char host[256];
                const char *u = strstr(mr->url, "://");
                size_t k;
                u = u ? u + 3 : mr->url;
                k = strcspn(u, "/?#");
                if (k >= sizeof host)
                    k = sizeof host - 1;
                memcpy(host, u, k);
                host[k] = '\0';
                remove(part);
                remove(rpart);
                snprintf(why, (size_t)whylen,
                         "%.200s did not match its checksum when it came from %.200s", lm_base(f->rel),
                         host);
                lm_lock(m);
                job->slot[tick->slot] = 0; /* lm_bytes keeps the bar where it got to */
                lm_unlock(m);
                return LM_NEXT;
            }
            if (!lm_replace(part, path)) {
                snprintf(why, (size_t)whylen,
                         "%.200s arrived but could not be put in place. Close the game, then try "
                         "again",
                         lm_base(f->rel));
                return LM_DISK;
            }
            if (f->nhead)
                remove(rpart);
            return LM_GOT;
        }
        if (rc == LN_RANGE_CANCEL)
            return tick->slow && !m->stop ? LM_SLOWER : LM_STOPPED;
        snprintf(why, (size_t)whylen, "%s", err);
        if (rc == LN_RANGE_DISK) {
            snprintf(why, (size_t)whylen,
                     "the disk would not take %.200s. Make some room, then try again",
                     lm_base(f->rel));
            return LM_DISK;
        }
        if (rc == LN_RANGE_NOCONNECT || rc == LN_RANGE_NORANGE)
            return LM_NEXT;
        if (rc == LN_RANGE_HTTP && !(status >= 500 || status == 408 || status == 429))
            return LM_NEXT; /* 404, 403, 410: this host does not have it, and will not */
        /* BROKEN, or a server error: the host may answer next time, from where
         * the part file stops. */
        if (attempt < LM_ATTEMPTS && !lm_wait(m, attempt == 1 ? 2 : 8))
            return LM_STOPPED;
    }
    return LM_NEXT;
}

/* One file, from the mirrors of its disc. LM_GOT with the file on its name, LM_NEXT when
 * no mirror gave it (why says the last reason), LM_STOPPED, or LM_DISK for a failure no
 * other host can help with. */
static int lm_fetch_one(LM_Job *job, int slot, const LM_File *f, const char *path, char *why,
                        int whylen)
{
    int asked[LM_MAX_MIRRORS], i, rc, avoid = -1, switches = 0;
    LM_Tick tick;
    memset(asked, 0, sizeof asked);
    memset(&tick, 0, sizeof tick);
    tick.job = job;
    tick.slot = slot;
    while ((i = lm_pick(job, f, asked, avoid)) >= 0) {
        tick.may_switch = switches < LM_SWITCHES;
        rc = lm_fetch_from(job, i, f, path, &tick, why, whylen);
        lm_lock(job->m);
        job->active[i]--;
        job->slow[i] += rc == LM_SLOWER;
        lm_unlock(job->m);
        if (rc == LM_SLOWER) {
            avoid = i;
            switches++;
        } else if (rc == LM_NEXT) {
            asked[i] = 1;
        } else {
            return rc;
        }
    }
    return LM_NEXT;
}

/* The parent folder of a file inside the install, made if it is missing. The path
 * has passed lm_path, so every folder on its way that exists is a real one. */
static void lm_make_parent(const char *path)
{
    char dir[1600], *slash;
    snprintf(dir, sizeof dir, "%s", path);
    slash = strrchr(dir, '/');
#ifdef _WIN32
    {
        char *back = strrchr(dir, '\\');
        if (back > slash)
            slash = back;
    }
#endif
    if (slash) {
        *slash = '\0';
        lz_mkdirs(dir);
    }
}

typedef struct
{
    LM_Job *job;
    int slot;
} LM_Worker;

/* Takes the next file until there are none, or one of the downloads fails. */
static int lm_worker(void *user)
{
    LM_Job *job = ((LM_Worker *)user)->job;
    const int slot = ((LM_Worker *)user)->slot;
    LM_State *m = job->m;

    while (!m->stop) {
        const LM_File *f;
        char path[1600], why[512];
        int got, n = 0, count = 0, i, j;
        lm_zip_maybe(job);
        lm_lock(m);
        if (job->next >= job->nfetch) {
            lm_unlock(m);
            break;
        }
        i = job->next++;
        f = job->fetch[i];
        if (job->zipnow || job->skip[f->disc]) {
            job->left[i] = 1;
            lm_unlock(m);
            continue;
        }
        job->rest -= job->parts[i];
        job->slot[slot] = job->parts[i];
        lm_unlock(m);
        for (j = 0; j < job->nfetch; j++) {
            if (job->fetch[j]->comp != f->comp)
                continue;
            count++;
            n += j <= i;
        }
        lm_set_item(m, f->comp, "", lm_base(f->rel), n, count);
        why[0] = '\0';
        if (lm_path(m, f->rel, path, sizeof path, why, sizeof why)) {
            lm_make_parent(path);
            got = lm_fetch_one(job, slot, f, path, why, sizeof why);
        } else {
            got = LM_DISK;
        }
        if (got == LM_STOPPED && m->stop)
            break;
        lm_lock(m);
        job->slot[slot] = 0;
        if (got == LM_GOT) {
            job->finished += f->size;
            lm_progress_locked(job);
        } else if (got == LM_STOPPED) {
            job->left[i] = 1; /* the zips are quicker */
        } else if (got == LM_NEXT && !job->ziptried && lm_zip_of(m, f->disc, -1) >= 0) {
            job->left[i] = 1;
            job->skip[f->disc] = 1;
        } else if (!job->failed) {
            /* No host gave this file. The rest would fare no better from the same hosts,
             * so the job stops here, and the next one resumes from here. */
            job->failed = 1;
            job->fail_comp = f->comp;
            job->offline = got == LM_NEXT && !job->reached;
            if (got == LM_NEXT && job->reached)
                snprintf(job->why, sizeof job->why, "%.150s could not be downloaded: %.300s",
                         lm_base(f->rel), why);
            else
                snprintf(job->why, sizeof job->why, "%s", why);
            m->stop = 1;
        }
        lm_unlock(m);
    }
    return 0;
}

/* Every file of the job, LM_WORKERS at a time. This thread is one of them, so a system
 * that gives it no others still downloads everything. */
static void lm_fetch_all(LM_Job *job)
{
    LM_Worker w[LM_WORKERS];
    SDL_Thread *t[LM_WORKERS];
    int i;
    ln_parallel(LM_WORKERS);
    lm_set_phase(job->m, LM_FETCHING);
    job->began = SDL_GetTicks();
    job->before = job->finished;
    for (i = 0; i < LM_WORKERS; i++) {
        w[i].job = job;
        w[i].slot = i;
        t[i] = i && i < job->nfetch ? SDL_CreateThread(lm_worker, "opencnc3d-media", &w[i]) : NULL;
    }
    lm_worker(&w[0]);
    for (i = 1; i < LM_WORKERS; i++)
        if (t[i])
            SDL_WaitThread(t[i], NULL);
}

/* The files of one disc that are left, out of one zip. LM_GOT when it gave them all. */
static int lm_zip_disc(LM_Job *job, int disc, int k, char *why, int whylen)
{
    LM_State *m = job->m;
    const LM_Zip *z = &m->zips[k];
    LMZ_Want *w = (LMZ_Want *)calloc((size_t)job->nfetch, sizeof *w);
    int *which = (int *)malloc((size_t)job->nfetch * sizeof *which);
    char path[1600], file[1600], err[400], hex[80];
    long long room = 0, need = z->size;
    int i, n = 0, attempt, rc = LN_RANGE_BROKEN, got = LM_NEXT;
    LM_ZipTick t;

    memset(&t, 0, sizeof t);
    t.job = job;
    t.size = z->size;
    lm_zip_path(m, disc, path, sizeof path);
    if (!w || !which) {
        snprintf(why, (size_t)whylen, "out of memory");
        goto out;
    }
    for (i = 0; i < job->nfetch; i++) {
        const LM_File *f = job->fetch[i];
        if (!job->left[i] || f->disc != disc)
            continue;
        if (!lm_path(m, f->rel, file, sizeof file, why, (size_t)whylen)) {
            got = LM_DISK;
            goto out;
        }
        lm_make_parent(file);
        w[n].at = f->zipat >= 0 ? f->zipat : f->offset - z->earlier;
        w[n].size = f->size - f->nhead;
        w[n].head = f->head;
        w[n].nhead = f->nhead;
        snprintf(w[n].part, sizeof w[n].part, "%s%s", file, LZ_PART);
        t.worth += f->size;
        need += f->size;
        which[n++] = i;
    }
    if (lp_free_bytes(m->dir, &room) && room < need + LM_SPARE) {
        snprintf(why, (size_t)whylen, "there is not enough room on the disk for the backup download");
        goto out;
    }
    for (attempt = 1; attempt <= LM_ATTEMPTS && rc != LN_RANGE_OK; attempt++) {
        long status = 0;
        rc = ln_get_range(z->url, NULL, path, z->data, z->size, m->stall, &m->stop, lm_zip_tick, &t,
                          &status, err, sizeof err);
        if (rc == LN_RANGE_CANCEL) {
            got = LM_STOPPED;
            goto out;
        }
        if (rc != LN_RANGE_NOCONNECT)
            job->reached = 1;
        if (rc == LN_RANGE_OK)
            break;
        snprintf(why, (size_t)whylen, "%s", err);
        if (rc == LN_RANGE_DISK || rc == LN_RANGE_NOCONNECT || rc == LN_RANGE_NORANGE
            || (rc == LN_RANGE_HTTP && status < 500 && status != 408 && status != 429))
            goto out;
        if (attempt < LM_ATTEMPTS && !lm_wait(m, attempt == 1 ? 2 : 8)) {
            got = LM_STOPPED;
            goto out;
        }
    }
    if (rc != LN_RANGE_OK)
        goto out;
    rc = lmz_unpack(path, w, n, &m->stop);
    if (rc == LMZ_STOPPED) {
        got = LM_STOPPED;
        goto out;
    }
    if (rc == LMZ_DISK) {
        snprintf(why, (size_t)whylen, "the disk would not take the files. Make some room, then try again");
        got = LM_DISK;
        goto out;
    }
    got = LM_GOT;
    for (i = 0; i < n; i++) {
        const LM_File *f = job->fetch[which[i]];
        if (!w[i].whole || !lz_sha256_file(w[i].part, hex, err, sizeof err) || strcmp(hex, f->sha)) {
            snprintf(why, (size_t)whylen, "%.200s did not match its checksum when it came from the backup",
                     lm_base(f->rel));
            got = LM_NEXT;
            continue;
        }
        if (!lm_path(m, f->rel, file, sizeof file, why, (size_t)whylen) || !lm_replace(w[i].part, file)) {
            snprintf(why, (size_t)whylen,
                     "%.200s arrived but could not be put in place. Close the game, then try again",
                     lm_base(f->rel));
            got = LM_DISK;
            break;
        }
        {
            char rpart[1660];
            snprintf(rpart, sizeof rpart, "%s%s", file, LM_RANGE_PART);
            remove(rpart);
        }
        job->left[which[i]] = 0;
        lm_lock(m);
        job->finished += f->size;
        job->slot[0] = 0;
        lm_unlock(m);
    }
    for (i = 0; i < n; i++)
        if (job->left[which[i]])
            remove(w[i].part);
out:
    lm_lock(m);
    job->slot[0] = 0;
    lm_progress_locked(job);
    lm_unlock(m);
    remove(path);
    free(w);
    free(which);
    return got;
}

/* Everything the mirrors left, from the zips, one disc at a time. What is still left
 * afterwards gets one more round of the mirrors, and then the job has failed. */
static void lm_zip_all(LM_Job *job)
{
    LM_State *m = job->m;
    int d, i, n = 0, count = 0, still = 0;
    lm_lock(m);
    job->rest = 0;
    lm_unlock(m);
    for (d = 0; lm_disc_name[d]; d++)
        for (i = 0; i < job->nfetch; i++)
            if (job->left[i] && job->fetch[i]->disc == d) {
                count++;
                break;
            }
    for (d = 0; lm_disc_name[d] && !m->stop; d++) {
        int k = -1, got = LM_NEXT;
        for (i = 0; i < job->nfetch && !(job->left[i] && job->fetch[i]->disc == d); i++) {}
        if (i == job->nfetch)
            continue;
        lm_set_item(m, job->fetch[i]->comp, "BACKUP COPY OF DISC ", lm_disc_name[d], ++n, count);
        while (got == LM_NEXT && (k = lm_zip_of(m, d, k)) >= 0)
            got = lm_zip_disc(job, d, k, job->why, sizeof job->why);
        if (got == LM_STOPPED)
            return;
        if (got == LM_DISK) {
            job->failed = 1;
            job->fail_comp = job->fetch[i]->comp;
            return;
        }
    }
    for (i = 0; i < job->nfetch; i++)
        if (job->left[i]) {
            job->fetch[still] = job->fetch[i];
            ((long long *)job->parts)[still] = 0;
            job->left[still++] = 0;
        }
    job->nfetch = still;
    job->next = 0;
    job->ziptried = job->nozip = 1;
    job->zipnow = 0;
    memset(job->skip, 0, sizeof job->skip);
    if (still && !m->stop)
        lm_fetch_all(job);
}

/* ------------------------------------------------------------------------ *
 * The player's own discs (lown.h), before anything is downloaded.
 * ------------------------------------------------------------------------ */

static void lm_own_found(void *user, int i)
{
    LM_Job *job = (LM_Job *)user;
    LM_State *m = job->m;
    lm_lock(m);
    m->own++;
    job->finished += job->fetch[i]->size;
    lm_progress_locked(job);
    lm_unlock(m);
}

/* What they give is put in place and leaves the job. 0 when the disk refused, with the
 * reason in job->why. */
static int lm_own_all(LM_Job *job)
{
    LM_State *m = job->m;
    LOWN_Want *w = (LOWN_Want *)calloc((size_t)job->nfetch, sizeof *w);
    long long rest = 0;
    int i, n = 0, ok = 1, left = job->nfetch;
    if (!w)
        return 1; /* then they are downloaded */
    for (i = 0; i < job->nfetch && ok; i++) {
        const LM_File *f = job->fetch[i];
        char path[1600];
        ok = lm_path(m, f->rel, path, sizeof path, job->why, sizeof job->why);
        if (!ok)
            break;
        lm_make_parent(path);
        w[i].size = f->size;
        w[i].sha = f->sha;
        w[i].head = f->head;
        w[i].nhead = f->nhead;
        /* not the download's part file, which may hold most of a movie already */
        snprintf(w[i].part, sizeof w[i].part, "%s.own%s", path, LZ_PART);
    }
    for (i = 0; ok && i < lown_count() && left && !m->stop; i++) {
        const char *b = lown_path(i), *p;
        int k, rc;
        for (p = b; *p; p++)
            if (*p == '/' || *p == '\\')
                b = p + 1;
        lm_set_phase(m, LM_CHECKING);
        lm_set_item(m, job->fetch[0]->comp, "READING ", b, i + 1, lown_count());
        rc = lown_take(lown_path(i), w, job->nfetch, &m->stop, lm_own_found, job);
        if (rc == LOWN_DISK) {
            snprintf(job->why, sizeof job->why, "the disk would not take the files. Make some room, then try again");
            ok = 0;
        }
        for (k = left = 0; k < job->nfetch; k++)
            left += !w[k].got;
        printf("LMEDIA|own|%s|%s|left=%d\n", b, rc == LOWN_READ ? "read" : rc == LOWN_BAD ? "not to its end" : "stopped", left);
    }
    for (i = 0; i < job->nfetch; i++) {
        const LM_File *f = job->fetch[i];
        char path[1600], other[1660];
        if (w[i].got) {
            if (lm_path(m, f->rel, path, sizeof path, job->why, sizeof job->why) && lm_replace(w[i].part, path)) {
                snprintf(other, sizeof other, "%s%s", path, LZ_PART);
                remove(other);
                snprintf(other, sizeof other, "%s%s", path, LM_RANGE_PART);
                remove(other);
                continue;
            }
            remove(w[i].part);
            snprintf(job->why, sizeof job->why, "%.200s could not be put in place. Close the game, then try again",
                     lm_base(f->rel));
            ok = 0;
        }
        job->fetch[n] = f;
        ((long long *)job->parts)[n] = job->parts[i];
        rest += job->parts[i];
        n++;
    }
    free(w);
    if (!ok)
        job->fail_comp = job->nfetch ? job->fetch[0]->comp : 0;
    job->nfetch = n;
    lm_lock(m);
    job->rest = rest;
    lm_progress_locked(job);
    lm_unlock(m);
    return ok;
}

int lm_own_got(LM_State *m)
{
    int n;
    lm_lock(m);
    n = m->own;
    lm_unlock(m);
    return n;
}

static int lm_thread(void *user)
{
    LM_State *m = (LM_State *)user;
    LZ_Lock lk;
    int own = 0, held = 0, record_ready = 0, rc, i, k, nfetch = 0;
    const LM_File **order = NULL, **fetch = NULL;
    long long *parts = NULL;
    int failed = 0, cancelled = 0, offline = 0, inst[LM_MAX_MODULES];
    int comp_ok[LM_NCOMP] = {1, 1};
    const char *state[LM_NCOMP];
    char why[512];
    LM_Job job;
    long long need = 0, have_parts = 0, total = 0;

    memset(&job, 0, sizeof job);
    why[0] = '\0';
    lm_modules_now(m, inst); /* asked once for the job, before the lock is taken */

    /* The lock: this process's own when it already has one on the folder, which is
     * the launcher's window, whose updater took it at start; otherwise a new one,
     * released when the job ends. */
    if (lz_held_here(m->dir)) {
        held = 1;
    } else {
        rc = lz_lock(m->dir, &lk);
        if (rc == 1) {
            own = held = 1;
        } else {
            if (rc == 0)
                snprintf(why, sizeof why,
                         "another OpenCNC3D launcher is using this game folder. Close it and try "
                         "again");
            else if (rc == -2)
                snprintf(why, sizeof why,
                         "this folder is not an OpenCNC3D install (it has no "
                         "opencnc3d-install.txt), so nothing in it was changed");
            else
                snprintf(why, sizeof why, "the game folder could not be locked for the download");
            failed = 1;
            goto finish;
        }
    }

    /* Snapshot only after taking the install lock, so another launcher cannot
     * change a preference between the snapshot and this transaction. */
    if (m->add_only && !lm_keep_record(m)) {
        snprintf(why, sizeof why, "The existing media choice could not be read safely, so nothing was changed.");
        failed = 1;
        goto finish;
    }
    record_ready = 1;

    for (i = 0; lm_disc_name[i]; i++) { /* left by a launcher that was killed */
        char zip[1600];
        lm_zip_path(m, i, zip, sizeof zip);
        remove(zip);
    }

    /* The choice goes on the disk before anything else does, as "pending" for each
     * component the disk may not match yet, so a job killed part way still says what
     * was chosen and that it is not finished. */
    for (k = 0; k < LM_NCOMP; k++) {
        int any = 0;
        if (m->add_only && !m->want[k]) {
            state[k] = m->keep_state[k];
            continue;
        }
        for (i = 0; i < m->nfiles; i++) {
            char path[1600];
            if (m->files[i].comp != k)
                continue;
            snprintf(path, sizeof path, "%s/%s", m->dir, m->files[i].rel);
            if (ln_file_size(path) >= 0)
                any = 1;
        }
        state[k] = (m->want[k] || any) ? "pending" : "none";
    }
    if (!lm_write_record(m, state)) {
        snprintf(why, sizeof why,
                 "opencnc3d-media.txt could not be written in the game folder, so nothing was "
                 "changed. Check that the folder can be written to");
        failed = 1;
        goto finish;
    }

    /* 1. REMOVAL, for each component that is not wanted: every name it owns, and then
     *    the verdict, so one refusal does not stop the rest from going. */
    for (k = 0; k < LM_NCOMP; k++) {
        int n = 0, count = 0;
        if (m->want[k] || m->add_only)
            continue;
        for (i = 0; i < m->nfiles; i++)
            count += m->files[i].comp == k;
        for (i = 0; i < m->nlegacy; i++)
            count += m->legacy[i].comp == k;
        lm_set_phase(m, LM_REMOVING);
        for (i = 0; i < m->nfiles + m->nlegacy; i++) {
            const char *rel = i < m->nfiles ? m->files[i].rel : m->legacy[i - m->nfiles].rel;
            int comp = i < m->nfiles ? m->files[i].comp : m->legacy[i - m->nfiles].comp;
            char path[1600], part[1640], pwhy[400];
            if (comp != k)
                continue;
            n++;
            lm_set_item(m, k, "REMOVING ", lm_base(rel), n, count);
            if (!lm_path(m, rel, path, sizeof path, pwhy, sizeof pwhy)) {
                comp_ok[k] = 0;
                if (!why[0]) /* the first refusal is the one worth reading */
                    snprintf(why, sizeof why, "%s", pwhy);
                continue;
            }
            snprintf(part, sizeof part, "%s%s", path, LZ_PART);
            if (!lm_remove(path) || !lm_remove(part)) {
                comp_ok[k] = 0;
                if (!why[0])
                    snprintf(why, sizeof why,
                             "%.200s could not be removed. Close the game, then try again",
                             lm_base(rel));
                continue;
            }
            snprintf(part, sizeof part, "%s%s", path, LM_RANGE_PART);
            if (!lm_remove(part)) {
                comp_ok[k] = 0;
                if (!why[0])
                    snprintf(why, sizeof why,
                             "%.200s could not be removed. Close the game, then try again",
                             lm_base(rel));
            }
        }
        if (!comp_ok[k])
            failed = 1;
    }

    /* 2. WHAT IS WANTED AND NOT THERE WHOLE, in fetching order. A file on the disk at
     *    its size is downloaded again only if its bytes are not the ones pinned. */
    order = (const LM_File **)malloc((size_t)(m->nfiles + 1) * sizeof *order);
    fetch = (const LM_File **)malloc((size_t)(m->nfiles + 1) * sizeof *fetch);
    parts = (long long *)malloc((size_t)(m->nfiles + 1) * sizeof *parts);
    if (!order || !fetch || !parts) {
        snprintf(why, sizeof why, "out of memory");
        failed = 1;
        goto finish;
    }
    for (i = 0; i < m->nfiles; i++)
        order[i] = &m->files[i];
    qsort(order, (size_t)m->nfiles, sizeof *order, lm_by_size);

    for (k = 0; k < LM_NCOMP; k++) {
        int n = 0, count = 0;
        if (!m->want[k])
            continue;
        for (i = 0; i < m->nfiles; i++)
            count += order[i]->comp == k && lm_counts(order[i], inst);
        for (i = 0; i < m->nfiles; i++) {
            const LM_File *f = order[i];
            char path[1600], pwhy[400];
            if (f->comp != k || !lm_counts(f, inst))
                continue;
            n++;
            if (m->cancel) {
                cancelled = 1;
                goto finish;
            }
            if (!lm_path(m, f->rel, path, sizeof path, pwhy, sizeof pwhy)) {
                comp_ok[k] = 0;
                failed = 1;
                if (!why[0]) /* the first refusal is the one worth reading */
                    snprintf(why, sizeof why, "%s", pwhy);
                continue;
            }
            if (ln_file_size(path) == f->size) {
                char hex[80], herr[256];
                lm_set_phase(m, LM_CHECKING);
                lm_set_item(m, k, "CHECKING ", lm_base(f->rel), n, count);
                if (lz_sha256_file(path, hex, herr, sizeof herr) && !strcmp(hex, f->sha))
                    continue;
            }
            fetch[nfetch++] = f;
        }
    }

    /* 3. ROOM FOR IT, counted from what the part files already hold. */
    for (i = 0; i < nfetch; i++) {
        char part[1660];
        long long have, range = fetch[i]->size - fetch[i]->nhead;
        snprintf(part, sizeof part, "%s/%s%s", m->dir, fetch[i]->rel,
                 fetch[i]->nhead ? LM_RANGE_PART : LZ_PART);
        have = ln_file_size(part);
        if (have < 0 || have > range)
            have = 0;
        parts[i] = have;
        total += fetch[i]->size;
        have_parts += have;
        need += range - have;
        /* and, for a file with a head, the whole file written beside its range */
        need += fetch[i]->nhead ? fetch[i]->size : 0;
    }
    if (nfetch) {
        long long free_bytes = 0;
        if (lp_free_bytes(m->dir, &free_bytes) && free_bytes < need + LM_SPARE) {
            char a[32], b[32];
            lm_format_size(need, a, sizeof a);
            lm_format_size(free_bytes, b, sizeof b);
            snprintf(why, sizeof why,
                     "there is not enough room on the disk: the download needs %s and %s is free",
                     a, b);
            for (k = 0; k < LM_NCOMP; k++)
                if (m->want[k])
                    comp_ok[k] = 0;
            failed = 1;
            goto finish;
        }
    }
    lm_lock(m);
    m->total = total;
    lm_set_done_locked(m, have_parts);
    lm_unlock(m);

    /* 4. THE DOWNLOADS, in fetching order (movies, then music, smallest first). */
    job.m = m;
    job.fetch = fetch;
    job.parts = parts;
    job.nfetch = nfetch;
    job.rest = have_parts;
    job.left = (int *)calloc((size_t)nfetch + 1, sizeof *job.left);
    if (!job.left) {
        snprintf(why, sizeof why, "out of memory");
        failed = 1;
        goto finish;
    }
    if (nfetch && lown_count()) {
        if (!lm_own_all(&job))
            job.failed = 1;
        nfetch = job.nfetch;
    }
    if (nfetch && !job.failed && !m->stop) {
        lm_fetch_all(&job);
        for (i = 0; i < nfetch && !job.left[i]; i++) {}
        if (i < nfetch && !job.failed && !m->stop)
            lm_zip_all(&job);
    }
    if (job.failed) {
        comp_ok[job.fail_comp] = 0;
        failed = 1;
        offline = job.offline;
        if (offline)
            snprintf(why, sizeof why,
                     "could not reach the download servers, so the movies and music were not "
                     "downloaded. The game plays without them, and the launcher's settings "
                     "can add them later");
        else
            snprintf(why, sizeof why, "%s", job.why);
    } else if (m->cancel) {
        cancelled = 1;
    }

finish:
    /* The record says where the disk got to. A wanted component is complete only when
     * every one of its files was checked or fetched in this job and nothing stopped
     * the job; an unwanted one is none only when every name it owns is gone. */
    if (held && record_ready) {
        for (k = 0; k < LM_NCOMP; k++) {
            if (m->want[k])
                state[k] = (comp_ok[k] && !failed && !cancelled) ? "complete" : "pending";
            else if (m->add_only)
                state[k] = m->keep_state[k];
            else
                state[k] = comp_ok[k] ? "none" : "pending";
        }
        if (!lm_write_record(m, state) && !failed && !cancelled) {
            snprintf(why, sizeof why, "opencnc3d-media.txt could not be written in the game folder");
            failed = 1;
        }
    }
    if (own)
        lz_unlock(&lk);
    free(order);
    free(fetch);
    free(parts);
    free(job.left);

    lm_lock(m);
    if (cancelled) {
        m->phase = LM_CANCELLED;
        snprintf(m->status, sizeof m->status, "%s",
                 "the download was stopped. What arrived is kept, and the next one carries on "
                 "from there");
    } else if (failed) {
        m->phase = LM_FAILED;
        m->offline = offline;
        snprintf(m->status, sizeof m->status, "%s", why[0] ? why : "the download failed");
    } else {
        m->phase = LM_DONE;
        m->status[0] = '\0';
        m->item[0] = '\0';
        if (m->total > 0)
            lm_set_done_locked(m, m->total);
    }
    lm_unlock(m);
    return 0;
}

static int lm_apply_mode(LM_State *m, int want_movies, int want_music, int add_only)
{
    LM_Phase p;
    if (!m)
        return 0;
    if (!m->ok)
        return 0; /* lm_status already says why */
    p = lm_phase(m);
    if (p == LM_FETCHING || p == LM_CHECKING || p == LM_REMOVING)
        return 0;
    if (m->worker) {
        SDL_WaitThread(m->worker, NULL);
        m->worker = NULL;
    }
    lm_lock(m);
    m->add_only = add_only;
    m->want[LM_MOVIES] = want_movies ? 1 : 0;
    m->want[LM_MUSIC] = want_music ? 1 : 0;
    m->done = m->total = m->shown = 0;
    m->item[0] = '\0';
    m->status[0] = '\0';
    m->offline = 0;
    m->cancel = m->stop = m->own = 0;
    /* The worker's first report, set before it exists, so a caller that asks at once
     * sees a job rather than the idle state it came from. */
    m->phase = (want_movies || want_music || add_only) ? LM_CHECKING : LM_REMOVING;
    lm_unlock(m);
    m->worker = SDL_CreateThread(lm_thread, "opencnc3d-media", m);
    if (!m->worker) {
        lm_lock(m);
        m->phase = LM_FAILED;
        snprintf(m->status, sizeof m->status, "could not start the download worker");
        lm_unlock(m);
        return 0;
    }
    return 1;
}

int lm_name(LM_State *m, int index, char *rel, int len)
{
    if (!m || index < 0 || !rel || len <= 0)
        return 0;
    if (index < m->nfiles)
        snprintf(rel, (size_t)len, "%s", m->files[index].rel);
    else if (index - m->nfiles < m->nlegacy)
        snprintf(rel, (size_t)len, "%s", m->legacy[index - m->nfiles].rel);
    else
        return 0;
    return 1;
}

int lm_apply(LM_State *m, int want_movies, int want_music)
{
    return lm_apply_mode(m, want_movies, want_music, 0);
}

int lm_apply_add_only(LM_State *m, int movies, int music)
{
    return lm_apply_mode(m, movies, music, 1);
}
