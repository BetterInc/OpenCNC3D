#ifndef OPENCNC3D_STARTUP_TRACE_H
#define OPENCNC3D_STARTUP_TRACE_H

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#ifndef O_BINARY
#define O_BINARY 0
#endif

struct StartupTraceState {
    FILE* output = NULL;
    bool checked = false;
    bool active = false;
    bool ready = false;
    bool retireGpu = false;
    unsigned mission = 0;
    unsigned prepareCalls = 0;
    Uint64 frequency = 0;
    Uint64 bootBegin = 0;
    Uint64 bootEnd = 0;
    Uint64 prepareTicks = 0;
    Uint64 frameBegin = 0;
    Uint64 drawBegin = 0;
    Uint64 swapBegin = 0;
    Uint64 swapEnd = 0;
    Uint64 completed = 0;
    Uint64 retirementTicks = 0;
    char scene[64] = {};
};

extern StartupTraceState g_startupTrace;

void startup_trace_emit(const char* event, Uint64 counter, size_t objects = 0,
                               int engineFrame = -1, int simTicks = -1,
                               int width = 0, int height = 0, Uint32 flags = 0);

void startup_trace_begin(const char* scene);

struct StartupBootScope {
    unsigned mission;
    bool completed = false;
    explicit StartupBootScope(const char* scene) {
        startup_trace_begin(scene);
        mission = g_startupTrace.mission;
    }
    void complete() {
        completed = true;
        if (!g_startupTrace.active || mission != g_startupTrace.mission) return;
        g_startupTrace.bootEnd = SDL_GetPerformanceCounter();
        startup_trace_emit("boot_end", g_startupTrace.bootEnd);
    }
    ~StartupBootScope() {
        if (!completed && g_startupTrace.active && mission == g_startupTrace.mission) {
            startup_trace_emit("boot_failed", SDL_GetPerformanceCounter());
            g_startupTrace.active = false;
        }
    }
};

void startup_trace_prepare_loading(bool deferRequired = false);

void startup_trace_prepare_required(int width, int height);

static void startup_trace_frame_begin()
{
    if (g_startupTrace.active && !g_startupTrace.ready) {
        g_startupTrace.frameBegin = SDL_GetPerformanceCounter();
        g_startupTrace.drawBegin = g_startupTrace.swapBegin = g_startupTrace.swapEnd = 0;
    }
}

static void startup_trace_draw_begin()
{
    if (g_startupTrace.active && !g_startupTrace.ready)
        g_startupTrace.drawBegin = SDL_GetPerformanceCounter();
}

static void startup_trace_swap_begin()
{
    if (g_startupTrace.active && !g_startupTrace.ready)
        g_startupTrace.swapBegin = SDL_GetPerformanceCounter();
}

static void startup_trace_swap_end()
{
    if (g_startupTrace.active && !g_startupTrace.ready)
        g_startupTrace.swapEnd = SDL_GetPerformanceCounter();
}

void startup_trace_frame_completed(SDL_Window* window, size_t objects, int engineFrame,
                                          int simTicks, int width, int height);

static void startup_trace_shutdown()
{
    if (!g_startupTrace.active) return;
    startup_trace_emit("shutdown", SDL_GetPerformanceCounter());
    g_startupTrace.active = false;
}

#endif
