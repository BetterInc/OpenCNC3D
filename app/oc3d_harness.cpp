/* oc3d_harness.cpp -- part of the program in opencnc3d.cpp.
 *  What the test runs measure: memory, clicks, screenshots, and the state of OpenGL. */
#include "oc3d_internal.h"
#ifdef __APPLE__
#include <mach/mach.h>
#include <mach/task_info.h>
#include <malloc/malloc.h>
#elif defined(_WIN32)
#include <psapi.h>
#endif

namespace oc3d {

/* What the process is actually costing, for the harness only. A boot/shutdown pair that
   leaks shows up here as a staircase, and a staircase is the difference between "you can
   quit to the menu" and "you can quit to the menu twice". On Windows the two numbers that
   matter are what the process has committed (every allocation is charged against the
   machine's commit limit, touched or not) and what it has in memory. Windows has no cheap
   count of the live heap to match the macOS one, so the heap reads 0 there. */
#ifdef __APPLE__
/* THE NUMBER THE LIMIT IS ASSERTED ON IS THE LIVE HEAP: the bytes this process has asked
   malloc for and not given back, summed over every zone. Nothing else on this list can
   answer the question the gate is asking.

   The old assertion read the RESIDENT SET, which counts every page the kernel happens to
   have left mapped in, the malloc zones' freed-but-not-yet-reclaimed pages included, and
   whether those are still resident is a property of how much memory pressure the machine
   is under rather than of this build. Measured over nine boot/shutdown cycles of one
   unchanged binary: resident grew 161.9 MB while the process's DIRTY total grew 24.3 MB,
   so seven eighths of what the old assertion read was clean pages the kernel could have
   taken back at any moment. That is why three runs of the same binary on an otherwise
   idle machine reported the first cycle's growth as 20288, 33864 and 45936 KiB against a
   30000 KiB limit: one pass and two failures out of identical code.

   THE PHYSICAL FOOTPRINT IS BETTER AND STILL NOT GOOD ENOUGH, which is worth writing down
   because it was tried second. It is what the kernel charges the process for, dirty and
   compressed with no clean file-backed pages, and it is the number Activity Monitor
   shows -- but a leak does not have to add a page to it. The allocator already holds
   dirty pages from the last round's churn, and a leak that fits in them raises nothing.
   Measured on a build with a known 2 MB-a-round leak in it and on the same build with
   that leak fixed: the footprint after ten cycles landed within 1 MB of the same place
   either way, while the live heap told the two apart on the first cycle. It is printed
   beside the assertion as context, not asserted on.

   getrusage's ru_maxrss was tried before any of these and is useless here: it is a PEAK,
   and the harness itself allocates a 2.7 MB readback buffer with two more per screenshot,
   so a peak climbs every round whether anything leaks or not.

   WHAT THIS NUMBER CANNOT SEE is memory that is not malloc's: textures and buffers living
   on the card. A leak of those alone would pass here. In practice every pack this program
   uploads holds a matching CPU-side copy or table, so the leaks that have actually
   happened were visible in both; the gap is real and worth knowing about rather than
   assuming coverage. */
long heap_kib(void)
{
    malloc_statistics_t st;
    memset(&st, 0, sizeof st);
    malloc_zone_statistics(NULL, &st);   /* NULL = every zone, summed */
    return (long)(st.size_in_use / 1024);
}
long phys_kib(void)
{
    task_vm_info_data_t vm;
    mach_msg_type_number_t count = TASK_VM_INFO_COUNT;
    if (task_info(mach_task_self(), TASK_VM_INFO,
                  (task_info_t)&vm, &count) != KERN_SUCCESS)
        return 0;
    return (long)(vm.phys_footprint / 1024);
}
/* The quantity the old assertion used, still printed so a log from before this change and
   a log from after it can be laid against each other. Nothing asserts on it. */
long res_kib(void)
{
    mach_task_basic_info_data_t info;
    mach_msg_type_number_t count = MACH_TASK_BASIC_INFO_COUNT;
    if (task_info(mach_task_self(), MACH_TASK_BASIC_INFO,
                  (task_info_t)&info, &count) != KERN_SUCCESS)
        return 0;
    return (long)(info.resident_size / 1024);
}
#elif defined(_WIN32)
/* footprint= is the commit charge (PrivateUsage) and resident= the working set, read
   through kernel32's own K32GetProcessMemoryInfo so no psapi.dll is loaded. */
static bool win_mem(PROCESS_MEMORY_COUNTERS_EX* pm)
{
    typedef BOOL (WINAPI *ProcMem)(HANDLE, PROCESS_MEMORY_COUNTERS*, DWORD);
    static ProcMem fn = NULL;
    static int looked = 0;
    if (!looked) {
        const HMODULE k32 = GetModuleHandleA("kernel32.dll");
        fn = k32 ? (ProcMem)(void*)GetProcAddress(k32, "K32GetProcessMemoryInfo") : NULL;
        looked = 1;
    }
    memset(pm, 0, sizeof *pm);
    pm->cb = sizeof *pm;
    return fn && fn(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS*)pm, sizeof *pm);
}
long heap_kib(void) { return 0; }
long phys_kib(void)
{
    PROCESS_MEMORY_COUNTERS_EX pm;
    return win_mem(&pm) ? (long)(pm.PrivateUsage / 1024) : 0;
}
long res_kib(void)
{
    PROCESS_MEMORY_COUNTERS_EX pm;
    return win_mem(&pm) ? (long)(pm.WorkingSetSize / 1024) : 0;
}
#else
long heap_kib(void) { return 0; }
long phys_kib(void) { return 0; }
long res_kib(void) { return 0; }
#endif

/* --flowtest N (storage above the campaign helpers): run the whole campaign flow
   hands-off -- auto-click Start New Game, autopilot the side select / score / map
   screens, bound every movie to a few frames, and synthesize a WIN after N mission
   ticks (clearly labelled). Ends the program after the SECOND mission boots and
   returns, which proves the full loop: menu -> side select -> briefing -> mission
   -> win -> movie -> score -> map -> next briefing -> next mission. */

/* The live heap left standing after each round's teardown, so a leak is ASSERTED on and
   not just printed. There is no "known staircase" to make room for any more: the three
   allocations that made one have been given their frees (the 640x480 HUD pack and the
   C&C95 cameo pack, neither of which sb_free released, and the smudge sheets, which had
   no free at all, 2.0 MB a cycle between them), and what is left does not trend upwards
   at all.

   The limit is on the DRIFT across a whole run rather than on one cycle, for the reason
   set out beside the assertion itself. */
long g_rssAfterRound[RSS_MAX_ROUNDS];

void harness_click(int x, int y)
{
    SDL_Event e;
    memset(&e, 0, sizeof e);
    /* Exercise the same hover transition as moving the real pointer to this button. */
    e.type = SDL_MOUSEMOTION;
    e.motion.x = x;
    e.motion.y = y;
    SDL_PushEvent(&e);
    memset(&e, 0, sizeof e);
    e.type = SDL_MOUSEBUTTONDOWN;
    e.button.button = SDL_BUTTON_LEFT;
    e.button.state = SDL_PRESSED;
    e.button.clicks = 1;
    e.button.x = x;
    e.button.y = y;
    SDL_PushEvent(&e);
    e.type = SDL_MOUSEBUTTONUP;
    e.button.state = SDL_RELEASED;
    SDL_PushEvent(&e);
}

void shot(SDL_Window* win, const char* name)
{
    char path[512];
    int w = 0, h = 0;
    SDL_GL_GetDrawableSize(win, &w, &h);
    snprintf(path, sizeof path, "%s/%s", g_shotDir, name);
    if (!game_grab_png(path, w, h)) {
        fprintf(stderr, "HARNESS|FAIL|could not write %s\n", path);
        g_harnessFails++;
        return;
    }
    printf("HARNESS|shot|%s|%dx%d\n", path, w, h);
    fflush(stdout);
}

/* The back buffer, reduced to two numbers: how much of it is lit, and a hash of every
   byte.
 *
 *  "Lit" alone is not a test and this is the case that proves it. The first version
 *  of this harness only measured ink, and it passed a build whose menu came back
 *  multiplied by (0.82, 0.86, 0.92) -- the leftover glColor from the tactical camera
 *  HUD's second line of text, applied through GL_MODULATE to the menu's own texture.
 *  A uniformly 18 percent dark menu has almost exactly as much ink as a correct one.
 *  The HASH catches it, because a correct handoff means the menu after a mission is
 *  byte for byte the menu before any mission existed. */
unsigned long long frame_digest(SDL_Window* win, double* ink)
{
    int w = 0, h = 0;
    SDL_GL_GetDrawableSize(win, &w, &h);
    *ink = 0.0;
    if (w <= 0 || h <= 0) return 0;
    unsigned char* px = (unsigned char*)malloc((size_t)w * h * 3);
    if (!px) return 0;
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadBuffer(GL_BACK);
    glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, px);
    long lit = 0;
    unsigned long long hash = 1469598103934665603ULL;      /* FNV-1a */
    for (long i = 0; i < (long)w * h; i++) {
        if (px[i * 3] > 12 || px[i * 3 + 1] > 12 || px[i * 3 + 2] > 12)
            lit++;
        for (int k = 0; k < 3; k++) {
            hash ^= px[i * 3 + k];
            hash *= 1099511628211ULL;
        }
    }
    free(px);
    *ink = (double)lit / ((double)w * h);
    return hash;
}

/* What one screen actually leaves behind for the next one. Printed rather than
   assumed: the whole handoff question is "does the other screen's leftover state
   break mine", and that is answerable with glGet, not with an opinion. */
void gl_probe(SDL_Window* win, const char* when)
{
    GLboolean dmask = GL_FALSE;
    GLint dfunc = 0, vp[4] = {0, 0, 0, 0};
    GLfloat col[4] = {0, 0, 0, 0}, drange[2] = {0, 0};
    glGetBooleanv(GL_DEPTH_WRITEMASK, &dmask);
    glGetIntegerv(GL_DEPTH_FUNC, &dfunc);
    glGetIntegerv(GL_VIEWPORT, vp);
    glGetFloatv(GL_CURRENT_COLOR, col);
    glGetFloatv(GL_DEPTH_RANGE, drange);

    int w = 0, h = 0;
    SDL_GL_GetDrawableSize(win, &w, &h);
    float dmin = 1.0f, dmax = 0.0f;
    double dsum = 0.0;
    long n = 0;
    if (w > 0 && h > 0) {
        float* dz = (float*)malloc((size_t)w * sizeof(float));
        if (dz) {
            for (int y = 0; y < h; y += 37) {
                glReadPixels(0, y, w, 1, GL_DEPTH_COMPONENT, GL_FLOAT, dz);
                for (int x = 0; x < w; x += 7) {
                    if (dz[x] < dmin) dmin = dz[x];
                    if (dz[x] > dmax) dmax = dz[x];
                    dsum += dz[x];
                    n++;
                }
            }
            free(dz);
        }
    }
    printf("GLSTATE|%s|depth_test=%d|depth_func=0x%04X|depth_mask=%d|depth_range=%.2f..%.2f|"
           "blend=%d|alpha_test=%d|tex2d=%d|cull=%d|scissor=%d|"
           "color=%.2f,%.2f,%.2f,%.2f|viewport=%d,%d,%dx%d|"
           "zbuf min=%.4f mean=%.4f max=%.4f\n",
           when,
           (int)glIsEnabled(GL_DEPTH_TEST), (unsigned)dfunc, (int)dmask,
           drange[0], drange[1],
           (int)glIsEnabled(GL_BLEND), (int)glIsEnabled(GL_ALPHA_TEST),
           (int)glIsEnabled(GL_TEXTURE_2D), (int)glIsEnabled(GL_CULL_FACE),
           (int)glIsEnabled(GL_SCISSOR_TEST),
           col[0], col[1], col[2], col[3], vp[0], vp[1], vp[2], vp[3],
           dmin, n ? dsum / n : 0.0, dmax);
    fflush(stdout);
}

}  // namespace oc3d
