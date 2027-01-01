/* lownask.c -- the system's own window for choosing files, for lown.h. */
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <commdlg.h>
#endif

#include "lown.h"

#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char lo_got[LOWN_MAX][1024];
static int lo_ngot, lo_nowindow;
static SDL_atomic_t lo_state; /* 0 nothing, 1 open, 2 answered */

static void lo_line(const char *s)
{
    if (s[0] && lo_ngot < LOWN_MAX && strlen(s) < sizeof lo_got[0])
        strcpy(lo_got[lo_ngot++], s);
}

#ifdef _WIN32
/* fopen takes the computer's own code page, which has no room for every name. */
FILE *lown_open(const char *path)
{
    wchar_t w[1024];
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, w, 1024))
        return fopen(path, "rb");
    return _wfopen(w, L"rb");
}

static void lo_wide(const wchar_t *a, const wchar_t *b)
{
    char p[1024], q[1024];
    if (!WideCharToMultiByte(CP_UTF8, 0, a, -1, p, sizeof p, NULL, NULL))
        return;
    if (b) {
        const size_t n = strlen(p);
        if (!WideCharToMultiByte(CP_UTF8, 0, b, -1, q, sizeof q, NULL, NULL)
            || n + strlen(q) + 2 > sizeof p)
            return;
        if (n && p[n - 1] != '\\')
            strcat(p, "\\");
        strcat(p, q);
    }
    lo_line(p);
}

static void lo_window(void)
{
    static wchar_t names[16384];
    OPENFILENAMEW o;
    memset(&o, 0, sizeof o);
    memset(names, 0, sizeof names);
    o.lStructSize = sizeof o;
    o.hwndOwner = GetForegroundWindow();
    o.lpstrFilter = L"Discs (ISO, BIN, ZIP, MIX)\0*.iso;*.bin;*.img;*.zip;*.mix\0All files\0*.*\0";
    o.lpstrFile = names;
    o.nMaxFile = sizeof names / sizeof names[0];
    o.lpstrTitle = L"Your Command & Conquer discs";
    o.Flags = OFN_EXPLORER | OFN_ALLOWMULTISELECT | OFN_FILEMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&o))
        return;
    /* one: its path. More: the folder, and then each name. */
    if (!names[wcslen(names) + 1])
        lo_wide(names, NULL);
    else {
        const wchar_t *n = names + wcslen(names) + 1;
        for (; *n; n += wcslen(n) + 1)
            lo_wide(names, n);
    }
}
#else
FILE *lown_open(const char *path) { return fopen(path, "rb"); }

/* 1 when the program was there, whatever the player did with it. */
static int lo_run(const char *cmd)
{
    char line[1100];
    FILE *f = popen(cmd, "r");
    int rc;
    if (!f)
        return 0;
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = '\0';
        if (line[0] == '/')
            lo_line(line);
    }
    rc = pclose(f);
    return rc != -1 && (rc >> 8) != 127;
}

static void lo_window(void)
{
#ifdef __APPLE__
    lo_nowindow = !lo_run("/usr/bin/osascript -e 'set f to choose file with prompt "
                          "\"Your Command & Conquer discs (ISO, BIN, ZIP or MIX)\" "
                          "with multiple selections allowed' -e 'set r to \"\"' "
                          "-e 'repeat with i in f' -e 'set r to r & POSIX path of i & linefeed' "
                          "-e 'end repeat' -e 'return r' 2>/dev/null");
#else
    /* The AppImage brings libraries of its own, which are not for the system's programs. */
#define LO_CLEAN "unset LD_LIBRARY_PATH LD_PRELOAD; command -v "
    static const char *const kde = LO_CLEAN "kdialog >/dev/null 2>&1 || exit 127; kdialog "
        "--title 'Your Command & Conquer discs' --multiple --separate-output --getopenfilename \"$HOME\" "
        "'*.iso *.ISO *.bin *.BIN *.img *.IMG *.zip *.ZIP *.mix *.MIX|Discs (ISO, BIN, ZIP, MIX)' 2>/dev/null";
    static const char *const gtk = LO_CLEAN "zenity >/dev/null 2>&1 || exit 127; zenity --file-selection "
        "--multiple --separator='\n' --title='Your Command & Conquer discs' "
        "--file-filter='Discs (ISO, BIN, ZIP, MIX) | *.iso *.ISO *.bin *.BIN *.img *.IMG *.zip *.ZIP *.mix *.MIX' "
        "--file-filter='All files | *' 2>/dev/null";
    const char *desk = getenv("XDG_CURRENT_DESKTOP");
    const int k = desk && strstr(desk, "KDE");
    lo_nowindow = !lo_run(k ? kde : gtk) && !lo_run(k ? gtk : kde);
#endif
}
#endif

static int lo_thread(void *user)
{
    (void)user;
    lo_window();
    SDL_AtomicSet(&lo_state, 2);
    return 0;
}

int lown_ask(void)
{
    SDL_Thread *t;
    if (SDL_AtomicGet(&lo_state) == 1)
        return 0;
    lo_ngot = lo_nowindow = 0;
    SDL_AtomicSet(&lo_state, 1);
    t = SDL_CreateThread(lo_thread, "opencnc3d-ask", NULL);
    if (t)
        SDL_DetachThread(t);
    else {
        lo_nowindow = 1;
        SDL_AtomicSet(&lo_state, 2);
    }
    return 1;
}

int lown_answer(void)
{
    int i, n = 0;
    const int s = SDL_AtomicGet(&lo_state);
    if (s < 2)
        return s ? LOWN_ASKING : LOWN_NONE;
    SDL_AtomicSet(&lo_state, 0);
    if (lo_nowindow)
        return LOWN_NOWINDOW;
    for (i = 0; i < lo_ngot; i++)
        n += lown_add(lo_got[i]);
    return n ? LOWN_CHOSEN : LOWN_NONE;
}
