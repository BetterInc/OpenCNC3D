/*
 * remote_play.h -- play the game from another program, the same way on every system.
 *
 * `opencnc3d --remote` opens a hidden window and reads commands from standard input, one a
 * line. tools/playtest/game_mcp.py is the program at the other end.
 *
 *   move X Y          put the pointer there, in pixels of the picture
 *   down N | up N     press or let go of a mouse button, 1 left, 2 middle, 3 right
 *   key NAME          press and let go of a key, by its SDL name: Escape, Return, A
 *   wait MS           let the game run for that long
 *   shot PATH         write the next frame, as a binary PPM
 *   say TEXT          print REMOTE|TEXT, which tells the other end that it got this far
 *
 * One command is done a frame, so a press and its release are never seen as one. The end of
 * the input asks the game to quit: it does not outlive the program that drives it.
 *
 * It is a header and not a module so that no build script has to know about it. The state
 * is one block hung on the window, found by every file that includes this. Without
 * --remote there is no block, and the calls below are SDL's own.
 *
 * Include it LAST: it puts itself in front of three SDL calls.
 */
#ifndef OPENCNC3D_REMOTE_PLAY_H
#define OPENCNC3D_REMOTE_PLAY_H

#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <io.h>
#define REMOTE_READ(b, n) _read(0, (b), (unsigned)(n))
#else
#include <unistd.h>
#define REMOTE_READ(b, n) (int)read(0, (b), (n))
#endif

#if defined(__GNUC__)
#define REMOTE_FN static __attribute__((unused))
#else
#define REMOTE_FN static
#endif

#define REMOTE_LINES 256
#define REMOTE_LINE  512

typedef struct {
    SDL_mutex *lock;
    char       line[REMOTE_LINES][REMOTE_LINE];
    int        head, count, ended, quit_sent;   /* under lock, but for quit_sent */
    int        x, y;                            /* in window points, as SDL gives them */
    Uint32     buttons, wait_until;
} RemotePlay;

REMOTE_FN RemotePlay *remote_play_of(SDL_Window *w)
{
    return w ? (RemotePlay *)SDL_GetWindowData(w, "remote-play") : NULL;
}

/* Reads with read() and not with fgets: a thread that waits inside stdio holds the lock
   that exit() wants. */
REMOTE_FN int SDLCALL remote_play_reader(void *p)
{
    RemotePlay *r = (RemotePlay *)p;
    char buf[512], cur[REMOTE_LINE];
    int n, i, len = 0;
    while ((n = REMOTE_READ(buf, sizeof buf)) > 0) {
        for (i = 0; i < n; i++) {
            if (buf[i] != '\n') {
                if (buf[i] != '\r' && len < REMOTE_LINE - 1) cur[len++] = buf[i];
                continue;
            }
            cur[len] = 0;
            len = 0;
            for (;;) {
                int put = 0;
                SDL_LockMutex(r->lock);
                if (r->count < REMOTE_LINES) {
                    strcpy(r->line[(r->head + r->count++) % REMOTE_LINES], cur);
                    put = 1;
                }
                SDL_UnlockMutex(r->lock);
                if (put) break;
                SDL_Delay(5);
            }
        }
    }
    SDL_LockMutex(r->lock);
    r->ended = 1;
    SDL_UnlockMutex(r->lock);
    return 0;
}

/* Never freed: the reader may be waiting for input until the process is gone. */
REMOTE_FN int remote_play_start(SDL_Window *w)
{
    RemotePlay *r = (RemotePlay *)calloc(1, sizeof *r);
    SDL_Thread *t;
    if (!r) return 0;
    r->lock = SDL_CreateMutex();
    t = r->lock ? SDL_CreateThread(remote_play_reader, "remote", r) : NULL;
    if (!t) { free(r); return 0; }
    SDL_DetachThread(t);
    SDL_SetWindowData(w, "remote-play", r);
    printf("REMOTE|ready\n");
    fflush(stdout);
    return 1;
}

#ifdef _WIN32
#define REMOTE_GLAPI __stdcall
#else
#define REMOTE_GLAPI
#endif
REMOTE_FN void remote_play_shot(SDL_Window *w, const char *path)
{
    typedef void (REMOTE_GLAPI *ReadPixels)(int, int, int, int, unsigned, unsigned, void *);
    ReadPixels rd = (ReadPixels)SDL_GL_GetProcAddress("glReadPixels");
    int dw = 0, dh = 0, x, y, ok = 0;
    unsigned char *px, *out;
    FILE *f;
    SDL_GL_GetDrawableSize(w, &dw, &dh);
    px = (unsigned char *)malloc((size_t)dw * dh * 4 + 1);
    out = (unsigned char *)malloc((size_t)dw * 3 + 1);
    f = px && out && rd && dw > 0 && dh > 0 ? fopen(path, "wb") : NULL;
    if (f) {
        rd(0, 0, dw, dh, 0x1908 /* GL_RGBA */, 0x1401 /* GL_UNSIGNED_BYTE */, px);
        fprintf(f, "P6\n%d %d\n255\n", dw, dh);
        for (y = dh - 1; y >= 0; y--) {
            const unsigned char *s = px + (size_t)y * dw * 4;
            for (x = 0; x < dw; x++) memcpy(out + x * 3, s + x * 4, 3);
            fwrite(out, 3, (size_t)dw, f);
        }
        ok = !ferror(f);
        if (fclose(f)) ok = 0;
    }
    free(px);
    free(out);
    printf("REMOTE|shot|%s|%dx%d\n", ok ? "ok" : "FAILED", dw, dh);
}

REMOTE_FN void remote_play_do(RemotePlay *r, SDL_Window *w, const char *s)
{
    SDL_Event e;
    int a = 0, b = 0;
    memset(&e, 0, sizeof e);
    if (sscanf(s, "move %d %d", &a, &b) == 2) {
        int ww = 0, wh = 0, dw = 0, dh = 0;
        SDL_GetWindowSize(w, &ww, &wh);
        SDL_GL_GetDrawableSize(w, &dw, &dh);
        if (dw > 0 && dh > 0) { a = a * ww / dw; b = b * wh / dh; }
        e.type = SDL_MOUSEMOTION;
        e.motion.windowID = SDL_GetWindowID(w);
        e.motion.state = r->buttons;
        e.motion.xrel = a - r->x;
        e.motion.yrel = b - r->y;
        e.motion.x = r->x = a;
        e.motion.y = r->y = b;
        SDL_PushEvent(&e);
    } else if (sscanf(s, "down %d", &a) == 1 || sscanf(s, "up %d", &a) == 1) {
        const int down = s[0] == 'd';
        if (a < 1 || a > 5) return;
        if (down) r->buttons |= SDL_BUTTON(a); else r->buttons &= ~(Uint32)SDL_BUTTON(a);
        e.type = down ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP;
        e.button.windowID = SDL_GetWindowID(w);
        e.button.button = (Uint8)a;
        e.button.state = down ? SDL_PRESSED : SDL_RELEASED;
        e.button.clicks = 1;
        e.button.x = r->x;
        e.button.y = r->y;
        SDL_PushEvent(&e);
    } else if (!strncmp(s, "key ", 4)) {
        const SDL_Keycode k = SDL_GetKeyFromName(s + 4);
        if (k == SDLK_UNKNOWN) { printf("REMOTE|unknown key|%s\n", s + 4); return; }
        e.key.windowID = SDL_GetWindowID(w);
        e.key.keysym.sym = k;
        e.key.keysym.scancode = SDL_GetScancodeFromKey(k);
        e.type = SDL_KEYDOWN;
        e.key.state = SDL_PRESSED;
        SDL_PushEvent(&e);
        e.type = SDL_KEYUP;
        e.key.state = SDL_RELEASED;
        SDL_PushEvent(&e);
    } else if (sscanf(s, "wait %d", &a) == 1) {
        r->wait_until = SDL_GetTicks() + (Uint32)(a > 0 ? a : 0);
    } else if (!strncmp(s, "shot ", 5)) {
        remote_play_shot(w, s + 5);
    } else if (!strncmp(s, "say ", 4)) {
        printf("REMOTE|%s\n", s + 4);
    } else {
        printf("REMOTE|unknown command|%s\n", s);
    }
}

/* Runs before the swap, while the finished frame is still in the back buffer. */
REMOTE_FN void remote_play_swap(SDL_Window *w)
{
    RemotePlay *r = remote_play_of(w);
    if (r) {
        char s[REMOTE_LINE];
        int have = 0, ended;
        SDL_LockMutex(r->lock);
        if (r->count && SDL_TICKS_PASSED(SDL_GetTicks(), r->wait_until)) {
            strcpy(s, r->line[r->head]);
            r->head = (r->head + 1) % REMOTE_LINES;
            r->count--;
            have = 1;
        }
        ended = r->ended && !r->count;
        SDL_UnlockMutex(r->lock);
        if (have) remote_play_do(r, w, s);
        if (ended && !r->quit_sent) {
            SDL_Event e;
            memset(&e, 0, sizeof e);
            e.type = SDL_QUIT;
            SDL_PushEvent(&e);
            r->quit_sent = 1;
        }
        fflush(stdout);      /* a pipe holds the output back otherwise */
    }
    SDL_GL_SwapWindow(w);
}

REMOTE_FN Uint32 remote_play_mouse(int *x, int *y)
{
    RemotePlay *r = remote_play_of(SDL_GL_GetCurrentWindow());
    if (!r) return SDL_GetMouseState(x, y);
    if (x) *x = r->x;
    if (y) *y = r->y;
    return r->buttons;
}

/* A hidden window never has the focus, and without it the game ignores the pointer. */
REMOTE_FN Uint32 remote_play_flags(SDL_Window *w)
{
    const Uint32 f = SDL_GetWindowFlags(w);
    return remote_play_of(w) ? f | SDL_WINDOW_INPUT_FOCUS | SDL_WINDOW_MOUSE_FOCUS : f;
}

/* The controller (game/pad_input.h) and the HDR screen (game/hdr_present.h) already stand in
   front of two of these. The functions above were read with their names in force, so they
   call them, and both keep working. */
#undef SDL_GL_SwapWindow
#undef SDL_GetMouseState
#undef SDL_GetWindowFlags
#define SDL_GL_SwapWindow  remote_play_swap
#define SDL_GetMouseState  remote_play_mouse
#define SDL_GetWindowFlags remote_play_flags

#endif
