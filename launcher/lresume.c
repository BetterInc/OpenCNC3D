/* lresume.c -- see lresume.h. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

#include "lcmdline.h"
#include "lmedia.h"
#include "lmodule.h"
#include "lpath.h"
#include "lresume.h"

static void lr_path(const char *dir, const char *name, char *out, size_t n)
{
    snprintf(out, n, "%s/%s", dir, name);
}

static int lr_there(const char *dir, const char *name)
{
    char path[1400];
    FILE *f;
    lr_path(dir, name, path, sizeof path);
    f = fopen(path, "rb");
    if (f)
        fclose(f);
    return f != NULL;
}

void lr_mark(const char *dir)
{
    char path[1400];
    FILE *f;
    lr_path(dir, LR_MARK, path, sizeof path);
    f = fopen(path, "wb");
    if (!f)
        return;
    fprintf(f, "# The movies and music go on downloading while the game is played.\n");
    fclose(f);
}

void lr_clear(const char *dir)
{
    char path[1400];
    lr_path(dir, LR_MARK, path, sizeof path);
    remove(path);
}

int lr_marked(const char *dir)
{
    return lr_there(dir, LR_MARK);
}

void lr_spawn(const char *dir, const char *manifest, long pid)
{
    char self[1200], id[32];
    const int more = manifest && *manifest;
    if (!lp_self(self, sizeof self))
        return;
    snprintf(id, sizeof id, "%ld", pid);
#ifdef _WIN32
    {
        static char cmd[8192];
        size_t n = 0;
        STARTUPINFOA si;
        PROCESS_INFORMATION pi;
        cmd[0] = '\0';
        if (!lc_win_append(cmd, sizeof cmd, &n, self) ||
            !lc_win_append(cmd, sizeof cmd, &n, "--media-resume") ||
            !lc_win_append(cmd, sizeof cmd, &n, dir) || !lc_win_append(cmd, sizeof cmd, &n, id) ||
            (more && !lc_win_append(cmd, sizeof cmd, &n, manifest)))
            return;
        memset(&si, 0, sizeof si);
        si.cb = sizeof si;
        if (!CreateProcessA(self, cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW | BELOW_NORMAL_PRIORITY_CLASS,
                            NULL, NULL, &si, &pi))
            return;
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
#else
    {
        pid_t child = fork();
        if (child == 0) {
            /* Twice, so that it is nobody's child: the game never waits for it. */
            if (fork() == 0) {
                char *args[6];
                int fd = open("/dev/null", O_RDWR), i = 0;
                if (fd >= 0) {
                    dup2(fd, 0);
                    dup2(fd, 1);
                    dup2(fd, 2);
                }
                for (fd = 3; fd < 256; fd++)
                    close(fd);
                setsid(); /* a Ctrl-C meant for the game */
                args[i++] = self;
                args[i++] = (char *)"--media-resume";
                args[i++] = (char *)dir;
                args[i++] = id;
                if (more)
                    args[i++] = (char *)manifest;
                args[i] = NULL;
                execv(self, args);
            }
            _exit(0);
        }
        if (child > 0)
            waitpid(child, NULL, 0);
    }
#endif
}

/* Whether the game is still there. */
typedef struct
{
#ifdef _WIN32
    HANDLE h;
#else
    pid_t pid;
#endif
} LR_Game;

static void lr_game_open(LR_Game *g, long pid)
{
#ifdef _WIN32
    g->h = OpenProcess(SYNCHRONIZE, FALSE, (DWORD)pid);
#else
    g->pid = (pid_t)pid;
#endif
}

static int lr_game_runs(const LR_Game *g)
{
#ifdef _WIN32
    return g->h && WaitForSingleObject(g->h, 0) == WAIT_TIMEOUT;
#else
    return g->pid > 1 && (kill(g->pid, 0) == 0 || errno == EPERM);
#endif
}

/* What one record still wants, fetched. 1 when nothing of it is left to do. It only ever
 * adds: a removal the player asked for and that did not finish is the launcher's. */
static int lr_finish(LM_State *m, const LR_Game *g)
{
    int movies, music, pm, pu, ok = 1;
    if (!m)
        return 0;
    if (lm_wanted(m, &movies, &music, &pm, &pu) && ((movies && pm) || (music && pu))) {
        ok = lm_apply_add_only(m, movies && pm, music && pu);
        while (ok) {
            const LM_Phase p = lm_phase(m);
            if (p == LM_DONE || p == LM_FAILED || p == LM_CANCELLED) {
                ok = p == LM_DONE;
                break;
            }
            if (!lr_game_runs(g))
                lm_cancel(m);
            SDL_Delay(100);
        }
    }
    lm_destroy(m);
    return ok;
}

int lr_main(int argc, char **argv)
{
    const char *dir = argc > 2 ? argv[2] : "", *manifest = argc > 4 ? argv[4] : NULL;
    LR_Game game;
    int ra, i, ok = 1;

    if (argc < 4 || !*dir)
        return 1;
    lr_game_open(&game, atol(argv[3]));
    if (!lr_marked(dir))
        return 0;
    /* The record of both games together is from before either had one of its own, and
     * theirs are what the settings screen goes by. */
    if (!lr_there(dir, "opencnc3d-media-td.txt") && !lr_there(dir, "opencnc3d-media-ra.txt"))
        ok = lr_finish(lm_create(dir, manifest), &game);
    for (ra = 0; ra < 2 && ok; ra++) {
        char code[32], name[64];
        if (!(ra ? lmod_ra_present(dir, NULL, 0) : lmod_td_present(dir)))
            continue;
        ok = lr_finish(lm_create_game(dir, manifest, ra), &game);
        for (i = 0; ok && lm_language_pack(ra, i, code, sizeof code, name, sizeof name); i++)
            ok = lr_finish(lm_create_language(dir, ra, code, NULL), &game);
    }
    if (ok)
        lr_clear(dir);
    return ok ? 0 : 2;
}
