/* lself.c -- see lself.h */
#include "lself.h"

#include "ljson.h"
#include "lzip.h"

#include <SDL.h>
#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <windows.h>
#include <direct.h>
#define rmdir _rmdir
#else
#include <dirent.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

#define LSELF_API "https://api.github.com/repos/BetterInc/OpenCNC3D/releases/latest"
#define LSELF_FILES "https://github.com/BetterInc/OpenCNC3D/releases/download/"
#define LSELF_PAGES "https://github.com/BetterInc/OpenCNC3D/releases/"
#define LSELF_KEPT ".before-update"          /* the ending of a file that was replaced */
#define LSELF_LIST "opencnc3d-replaced.txt"  /* their names, for lself_tidy */
#define LSELF_TEMP "opencnc3d-update"        /* the download and the unpacked folder */
#define LSELF_MAX 400

/* A test may put a server on this computer in GitHub's place, and nothing else. */
static const char *lself_test_host(void)
{
    const char *t = SDL_getenv("OPENCNC3D_SELF_TEST");
    return t && !strncmp(t, "http://127.0.0.1:", 17) ? t : NULL;
}

static int lself_exists(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0;
}

static int lself_move(const char *from, const char *to)
{
#ifdef _WIN32
    return MoveFileExA(from, to, MOVEFILE_REPLACE_EXISTING) != 0;
#else
    return rename(from, to) == 0;
#endif
}

int lself_newer(const char *a, const char *b)
{
    while (*a || *b) {
        if (isdigit((unsigned char)*a) && isdigit((unsigned char)*b)) {
            char *ea, *eb;
            const unsigned long na = strtoul(a, &ea, 10), nb = strtoul(b, &eb, 10);
            if (na != nb)
                return na > nb;
            a = ea;
            b = eb;
        } else if (*a == *b) {
            a++;
            b++;
        } else if (!*b || !*a) {
            return !*b; /* the longer one: 0.9.12+betterinc.1 comes after 0.9.12 */
        } else {
            return 0;   /* another kind of name altogether: not ours to call newer */
        }
    }
    return 0;
}

void lself_place(LSELF_Place *p)
{
    char *base = SDL_GetBasePath();
    size_t n;
    memset(p, 0, sizeof *p);
    snprintf(p->target, sizeof p->target, "%s", base ? base : "");
    SDL_free(base);
    n = strlen(p->target);
    while (n > 1 && (p->target[n - 1] == '/' || p->target[n - 1] == '\\'))
        p->target[--n] = 0;
#ifdef _WIN32
    p->kind = LSELF_WINDOWS;
#elif defined(__linux__)
    {
        const char *image = getenv("APPIMAGE");
        char mark[1100];
        snprintf(mark, sizeof mark, "%s/start.sh", p->target); /* only that download has it */
        if (image && image[0] == '/' && lself_exists(image)) {
            snprintf(p->target, sizeof p->target, "%s", image);
            p->kind = LSELF_APPIMAGE;
        } else if (lself_exists(mark) && access(p->target, W_OK) == 0) {
            p->kind = LSELF_DECK;
        }
    }
#endif
}

static int lself_ends(const char *s, const char *end)
{
    const size_t n = strlen(s), m = strlen(end);
    return n >= m && !strcmp(s + n - m, end);
}

int lself_read(const char *json, LSELF_Kind kind, LSELF_Release *out, char *err, int errlen)
{
    static const char *const ends[] = {NULL, "-windows-x86_64.zip", "-x86_64.AppImage",
                                       "-steamdeck-bazzite.tar.gz"};
    const char *host = lself_test_host(), *files = host ? host : LSELF_FILES;
    char why[200] = "";
    LJ_Value *root = lj_parse(json, why, sizeof why);
    const LJ_Value *item;
    const char *tag, *page;
    memset(out, 0, sizeof *out);
    tag = root ? lj_str(root, "tag_name") : NULL;
    if (!tag || !isdigit((unsigned char)tag[tag[0] == 'v'])) {
        snprintf(err, (size_t)errlen, "GitHub's answer could not be read. %s", why);
        lj_free(root);
        return 0;
    }
    snprintf(out->version, sizeof out->version, "%s", tag + (tag[0] == 'v'));
    page = lj_str(root, "html_url");
    snprintf(out->page, sizeof out->page, "%s",
             page && !strncmp(page, LSELF_PAGES, strlen(LSELF_PAGES)) ? page : LSELF_PAGES "latest");
    for (item = ends[kind] ? lj_first(lj_get(root, "assets")) : NULL; item; item = lj_next(item)) {
        const char *name = lj_str(item, "name"), *url = lj_str(item, "browser_download_url");
        const char *sha = lj_str(item, "digest");
        if (!name || !url || !sha || !lself_ends(name, ends[kind]))
            continue;
        /* No hash, or a file from somewhere else: then there is nothing to offer. */
        if (strncmp(sha, "sha256:", 7) || strlen(sha) != 71
            || strspn(sha + 7, "0123456789abcdef") != 64 || strncmp(url, files, strlen(files))
            || strlen(url) >= sizeof out->url || strlen(name) >= sizeof out->name)
            continue;
        strcpy(out->name, name);
        strcpy(out->url, url);
        strcpy(out->sha, sha + 7);
        out->size = lj_num(item, "size", -1);
        break;
    }
    lj_free(root);
    return 1;
}

int lself_check(const char *current, LSELF_Kind kind, LSELF_Release *out, char *err, int errlen)
{
    const char *host = lself_test_host();
    char url[300], *text;
    int ok;
    snprintf(url, sizeof url, "%s%s", host ? host : LSELF_API, host ? "latest" : "");
    text = ln_get_text(url, NULL, 1024 * 1024, err, errlen);
    if (!text)
        return -1;
    ok = lself_read(text, kind, out, err, errlen);
    free(text);
    return !ok ? -1 : lself_newer(out->version, current);
}

/* ---- files ---------------------------------------------------------------------------- */

typedef struct
{
    char *name[LSELF_MAX];
    int n, full;
} LSELF_Names;

static void lself_add(LSELF_Names *l, const char *name)
{
    if (l->n < LSELF_MAX && (l->name[l->n] = SDL_strdup(name)) != NULL)
        l->n++;
    else
        l->full = 1;
}

static void lself_drop(LSELF_Names *l)
{
    while (l->n)
        SDL_free(l->name[--l->n]);
}

/* Every file under dir/sub, folders after what is in them when `folders` is given. */
static void lself_walk(const char *dir, const char *sub, LSELF_Names *files, LSELF_Names *folders)
{
    char path[2048], rel[1024];
#ifdef _WIN32
    WIN32_FIND_DATAA e;
    HANDLE h;
    snprintf(path, sizeof path, "%s/%s*", dir, sub);
    h = FindFirstFileA(path, &e);
    if (h == INVALID_HANDLE_VALUE)
        return;
    do {
        const char *name = e.cFileName;
        const int is_dir = (e.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
                           && !(e.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT);
#else
    DIR *d;
    struct dirent *e;
    struct stat st;
    snprintf(path, sizeof path, "%s/%s", dir, sub);
    d = opendir(path);
    if (!d)
        return;
    while ((e = readdir(d)) != NULL) {
        const char *name = e->d_name;
        int is_dir;
        snprintf(path, sizeof path, "%s/%s%s", dir, sub, name);
        is_dir = lstat(path, &st) == 0 && S_ISDIR(st.st_mode);
#endif
        if (!strcmp(name, ".") || !strcmp(name, ".."))
            continue;
        if (snprintf(rel, sizeof rel, "%s%s%s", sub, name, is_dir ? "/" : "") >= (int)sizeof rel) {
            files->full = 1;
        } else if (is_dir) {
            lself_walk(dir, rel, files, folders);
            if (folders)
                lself_add(folders, rel);
        } else {
            lself_add(files, rel);
        }
#ifdef _WIN32
    } while (FindNextFileA(h, &e));
    FindClose(h);
#else
    }
    closedir(d);
#endif
}

/* Only ever called on LSELF_TEMP, the folder this file makes. */
static void lself_remove_temp(const char *dir)
{
    LSELF_Names files, folders;
    char path[2048];
    int i;
    if (!lself_ends(dir, LSELF_TEMP) || lz_is_symlink(dir))
        return;
    memset(&files, 0, sizeof files);
    memset(&folders, 0, sizeof folders);
    lself_walk(dir, "", &files, &folders);
    for (i = 0; i < files.n; i++) {
        snprintf(path, sizeof path, "%s/%s", dir, files.name[i]);
        remove(path);
    }
    for (i = 0; i < folders.n; i++) {
        snprintf(path, sizeof path, "%s/%s", dir, folders.name[i]);
        path[strlen(path) - 1] = 0;
        rmdir(path);
    }
    rmdir(dir);
    lself_drop(&files);
    lself_drop(&folders);
}

static int lself_unpack(const char *archive, const char *dir, LSELF_Kind kind, char *err, int errlen)
{
    if (!lz_mkdirs(dir)) {
        snprintf(err, (size_t)errlen, "The folder for the update could not be made.");
        return 0;
    }
    if (kind == LSELF_WINDOWS) {
        LZ_Lock lock;
        int ok;
        if (lz_lock_new(dir, &lock) != 1) {
            snprintf(err, (size_t)errlen, "The folder for the update could not be used.");
            return 0;
        }
        ok = lz_extract(&lock, archive, lz_wrapped(archive) ? 1 : 0, NULL, NULL, NULL, NULL, err, errlen);
        lz_unlock(&lock);
        return ok;
    }
#ifndef _WIN32
    {
        int status = -1;
        const pid_t pid = fork();
        if (pid == 0) {
            execlp("tar", "tar", "-xzf", archive, "-C", dir, "--strip-components=1",
                   "--no-same-owner", (char *)NULL);
            _exit(127);
        }
        if (pid > 0 && waitpid(pid, &status, 0) == pid && WIFEXITED(status) && !WEXITSTATUS(status))
            return 1;
    }
#endif
    snprintf(err, (size_t)errlen, "The update could not be unpacked.");
    return 0;
}

/* Put every file under `from` in `to`. What was there gets LSELF_KEPT behind its name. */
static int lself_swap(const char *from, const char *to, char *err, int errlen)
{
    LSELF_Names files;
    char src[2048], dst[2048], old[2100], list[1200];
    FILE *f;
    int i, ok;
    memset(&files, 0, sizeof files);
    lself_walk(from, "", &files, NULL);
    ok = files.n > 0 && !files.full;
    snprintf(list, sizeof list, "%s/%s", to, LSELF_LIST);
    f = ok ? fopen(list, "w") : NULL;
    for (i = 0; f && i < files.n; i++)
        fprintf(f, "%s\n", files.name[i]);
    if (!f || fclose(f) != 0)
        ok = 0;
    if (!ok) {
        snprintf(err, (size_t)errlen, "The folder of the game cannot be written:\n%s", to);
        lself_drop(&files);
        return 0;
    }
    for (i = 0; i < files.n; i++) {
        char *slash;
        snprintf(src, sizeof src, "%s/%s", from, files.name[i]);
        if (!lz_inside(to, files.name[i], dst, sizeof dst))
            break;
        snprintf(old, sizeof old, "%s%s", dst, LSELF_KEPT);
        slash = strrchr(dst, '/');
        if (slash) {
            *slash = 0;
            lz_mkdirs(dst);
            *slash = '/';
        }
        if (lself_exists(dst) && !lself_move(dst, old))
            break;
        if (!lself_move(src, dst)) {
            if (lself_exists(old))
                lself_move(old, dst);
            break;
        }
    }
    ok = i == files.n;
    if (!ok) {
        snprintf(err, (size_t)errlen, "This file could not be replaced:\n%s\nNothing was changed.",
                 files.name[i]);
        while (i-- > 0) {
            snprintf(dst, sizeof dst, "%s/%s", to, files.name[i]);
            snprintf(old, sizeof old, "%s%s", dst, LSELF_KEPT);
            remove(dst); /* the new one; the old one may be a folder, which replaces nothing */
            if (lself_exists(old) && !lself_move(old, dst))
                snprintf(err, (size_t)errlen, "The update failed, and this file could not be put "
                         "back:\n%s\nPlease download the game again.", files.name[i]);
        }
        remove(list);
    }
    lself_drop(&files);
    return ok;
}

int lself_install(const LSELF_Place *p, const LSELF_Release *r, LN_Progress cb, void *user,
                  char *err, int errlen)
{
    char temp[1200], file[1400], from[1400], sha[65] = "", kept[1100];
    int ok;
    if (p->kind == LSELF_PAGE || !r->name[0]) {
        snprintf(err, (size_t)errlen, "This release has no download for this system.");
        return 0;
    }
    if (p->kind == LSELF_APPIMAGE) {
        /* Beside the old one, so that the last step is a rename. */
        snprintf(temp, sizeof temp, "%s.download", p->target);
        snprintf(kept, sizeof kept, "%s%s", p->target, LSELF_KEPT);
        ok = ln_get_file(r->url, NULL, temp, cb, user, err, errlen);
        if (ok && (!lz_sha256_file(temp, sha, err, errlen) || strcmp(sha, r->sha))) {
            snprintf(err, (size_t)errlen, "The download is not the file GitHub describes, so it "
                     "was not installed.");
            ok = 0;
        }
#ifndef _WIN32
        if (ok && (chmod(temp, 0755) != 0 || !lself_move(p->target, kept))) {
            snprintf(err, (size_t)errlen, "This file could not be replaced:\n%s", p->target);
            ok = 0;
        } else if (ok && !lself_move(temp, p->target)) {
            lself_move(kept, p->target);
            snprintf(err, (size_t)errlen, "The new version could not be put in place.");
            ok = 0;
        }
#endif
        if (!ok)
            remove(temp);
        return ok;
    }
    snprintf(temp, sizeof temp, "%s/%s", p->target, LSELF_TEMP);
    snprintf(file, sizeof file, "%s/download", temp);
    snprintf(from, sizeof from, "%s/new", temp);
    lself_remove_temp(temp);
    if (!lz_mkdirs(temp)) {
        snprintf(err, (size_t)errlen, "The folder of the game cannot be written:\n%s", p->target);
        return 0;
    }
    ok = ln_get_file(r->url, NULL, file, cb, user, err, errlen);
    if (ok && (!lz_sha256_file(file, sha, err, errlen) || strcmp(sha, r->sha))) {
        snprintf(err, (size_t)errlen, "The download is not the file GitHub describes, so it was "
                 "not installed.");
        ok = 0;
    }
    ok = ok && lself_unpack(file, from, p->kind, err, errlen);
    if (ok) {
        if (p->kind == LSELF_DECK)
            snprintf(from, sizeof from, "%s/new/programs", temp);
        ok = lself_swap(from, p->target, err, errlen);
    }
    lself_remove_temp(temp);
    return ok;
}

void lself_tidy(const LSELF_Place *p)
{
    char path[1200], line[1024], full[2048];
    FILE *f;
    if (p->kind == LSELF_APPIMAGE) {
        snprintf(path, sizeof path, "%s%s", p->target, LSELF_KEPT);
        remove(path);
        return;
    }
    if (p->kind == LSELF_PAGE)
        return;
    snprintf(path, sizeof path, "%s/%s", p->target, LSELF_LIST);
    f = fopen(path, "r");
    if (!f)
        return;
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        if (line[0] && lz_inside(p->target, line, full, sizeof full - sizeof LSELF_KEPT)) {
            strcat(full, LSELF_KEPT);
            remove(full);
        }
    }
    fclose(f);
    remove(path);
}

int lself_restart(const LSELF_Place *p)
{
#ifdef _WIN32
    char path[1200], cmd[1300];
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    snprintf(path, sizeof path, "%s\\OpenCNC3D.exe", p->target);
    snprintf(cmd, sizeof cmd, "\"%s\"", path);
    if (!CreateProcessA(path, cmd, NULL, NULL, FALSE, 0, NULL, p->target, &si, &pi))
        return 0;
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return 1;
#else
    char path[1200];
    if (p->kind == LSELF_APPIMAGE) {
        execl(p->target, p->target, (char *)NULL);
    } else {
        snprintf(path, sizeof path, "%s/start.sh", p->target);
        execl("/bin/sh", "sh", path, "--launcher", (char *)NULL);
    }
    return 0;
#endif
}
