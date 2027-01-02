/* frame_limit.h -- the player's own highest frame rate (Settings, Display).
 *
 * The battle draws as fast as it can unless vertical sync holds it back, which keeps a fast
 * graphics card working flat out for frames nobody sees. With a limit the loop sleeps for
 * what is left of each frame. It sleeps after the frame is shown and before the input is
 * read, so a limited game answers as soon as it can. 0 is no limit and does nothing at all.
 *
 * The menus already run at the screen's own rate (dms_pace, dosmenu_shell.c). */
#ifndef FRAME_LIMIT_H
#define FRAME_LIMIT_H

static double frame_limit_now(void)
{
    return (double)SDL_GetPerformanceCounter() * 1000.0 / (double)SDL_GetPerformanceFrequency();
}

/* Vertical sync already holds the game at or under the limit. Two clocks at nearly the same
   rate drop a frame now and then, so then the screen's is the only one. Asked once a second:
   the window can move to another screen. */
static bool frame_limit_by_sync(SDL_Window* win, int limit)
{
    static Uint32 asked = 0;
    static int hz = -1;
    if (SDL_GL_GetSwapInterval() == 0) return false;
    if (hz < 0 || SDL_GetTicks() - asked > 1000) {
        SDL_DisplayMode mode;
        const int display = SDL_GetWindowDisplayIndex(win);
        hz = display >= 0 && SDL_GetCurrentDisplayMode(display, &mode) == 0 ? mode.refresh_rate : 0;
        asked = SDL_GetTicks();
    }
    return hz > 0 && hz <= limit;
}

static void frame_limit_wait(SDL_Window* win, int limit)
{
    static double due = 0;
    if (limit <= 0 || frame_limit_by_sync(win, limit)) { due = 0; return; }
    const double period = 1000.0 / limit, target = due + period;
    double now = frame_limit_now();
    if (due > 0 && now < target) {
        /* whole milliseconds asleep; the rest, under one, is waited out */
        const int ms = (int)(target - now);
        if (ms > 0) SDL_Delay((Uint32)ms);
        while ((now = frame_limit_now()) < target) {}
    }
    /* keep the cadence unless this frame ran over by a whole one: then start from now */
    due = due > 0 && now < target + period ? target : now;
}
#endif
