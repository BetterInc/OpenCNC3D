/* ====================================================================================
 * dosopt_gl.h -- the pause dialog, on the glass.
 *
 * dosopt.c rasterises the 1995 Options dialog into a 320x200 8-bit surface and knows
 * nothing else. This is the twenty lines that put that surface in front of the
 * tactical view: one palette conversion, one texture, one quad, in the same y-down
 * pixel ortho the sidebar draws in.
 *
 * Tier 1 note (Win98 / Voodoo 2): GL 1.1 only, one GL_NEAREST texture, one quad, and
 * the transparency is a plain alpha test on the DOS index 0, done on the CPU during
 * the palette conversion. Nothing here is Tier 2.
 *
 * Included by cnc_eyes.cpp AFTER cnc_sidebar.h, because it borrows that file's pack
 * (g_dbPack) rather than loading a second copy of the same art.
 * ==================================================================================== */

#ifndef DOSOPT_GL_H
#define DOSOPT_GL_H

extern "C" {
#include "dosopt.h"
#include "../menu/enhanced_menu.h"
}

#define OPT_TEX_POT 512   /* 320x200 rounded up to a power of two, for GL 1.1 */

extern DOPT_State g_optState;
extern bool       g_optOpen;
extern bool       g_optRedAlert;
extern bool       g_optEnhanced;
/* Title dialogs paint their own backdrop; pause dialogs preserve the battlefield. */
extern bool       g_optOnTitle;
extern GLuint     g_optTex;
extern unsigned char g_optScreen[DOPT_SCREEN_W * DOPT_SCREEN_H];
extern unsigned char g_optRGBA[DOPT_SCREEN_W * DOPT_SCREEN_H * 4];
extern DB_Surface g_optSurf;
/* The letterbox, recomputed every frame so a resize cannot leave it stale. Kept here
   because the hit test needs exactly the same numbers the draw used. */
extern int g_optScale, g_optX0, g_optY0;

static void opt_scroll(int delta)
{
    if (g_optEnhanced) em_opt_scroll(&g_optState, delta);
    else dopt_scroll(&g_optState, delta);
}

static void opt_layout(int fbw, int fbh)
{
    int sc = fbw / DOPT_SCREEN_W;
    if (fbh / DOPT_SCREEN_H < sc) sc = fbh / DOPT_SCREEN_H;
    g_optScale = sc < 1 ? 1 : sc;
    g_optX0 = (fbw - DOPT_SCREEN_W * g_optScale) / 2;
    g_optY0 = (fbh - DOPT_SCREEN_H * g_optScale) / 2;
}

/* Framebuffer pixels -> DOS pixels. Outside the plate the answer is deliberately far
   off it, so a click on the surrounding battlefield hits nothing in the dialog. */
static void opt_to_dos(int fx, int fy, int* dx, int* dy)
{
    if (g_optEnhanced && em_available()) { em_to_legacy(fx, fy, dx, dy); return; }
    *dx = (fx - g_optX0) / g_optScale;
    *dy = (fy - g_optY0) / g_optScale;
    if (fx < g_optX0 || fy < g_optY0) { *dx = -1000; *dy = -1000; }
}

static void opt_free(void)
{
    if (g_optTex) glDeleteTextures(1, &g_optTex);
    g_optTex = 0;
    g_optOpen = false;
}

void opt_ra_palette(void);

void opt_draw(int fbw, int fbh, int mouse_fx, int mouse_fy);

#endif /* DOSOPT_GL_H */
