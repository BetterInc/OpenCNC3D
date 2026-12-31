/* ====================================================================================
 *  fx_panel.h -- the F5 tuning panel.
 *
 *  Press F5 in game. Toggles and sliders for the active Enhanced look, live, on a
 *  moving picture. SAVE writes the current values to a text file; that file is what
 *  gets sent back, and its numbers become the new defaults in fx_state.h.
 *
 *  Controls are drawn from the preset schema through one visibility policy. Dormant
 *  legacy effects stay loadable and scriptable without filling the tuning panel.
 *  Enhanced and Weather tabs use the same filtered walk for drawing and hit testing.
 *
 *  WHY A PANEL AND NOT MORE KEYBOARD SHORTCUTS. This renderer already tunes shadows
 *  and effect sizes with bracket keys, and that convention stops working at sixty
 *  parameters. The judgement being made here is an ART judgement -- someone looking at a
 *  moving battlefield and deciding -- so the instrument has to show every number at
 *  once so one dial can be dragged while another is watched.
 *
 *  SELF CONTAINED ON PURPOSE. Its own 5x7 font, its own texture, its own quads. It
 *  does NOT borrow the DOS sidebar's font printer, because a debug instrument that
 *  stops working when a pack fails to load is an instrument you cannot use to
 *  diagnose a pack that failed to load.
 *
 *  Tier 2 only, like everything it drives. It is also drawn AFTER fx_present, on the
 *  real framebuffer, so it is never bloomed, graded, scanlined or supersampled: the
 *  panel must read the same however the dials are set.
 * ==================================================================================== */
#ifndef OPENCNC3D_FX_PANEL_H
#define OPENCNC3D_FX_PANEL_H

#include "fx_state.h"
#include "fx_panel_policy.h"
#include "fx_filter.h"

extern const unsigned char FXP_FONT[95][5];

#define FXP_CELLW 6
#define FXP_CELLH 8
#define FXP_COLS  16
#define FXP_ROWS  6

extern GLuint g_fxpFont;

void fxp_font_init(void);

/* ---- Panel state ------------------------------------------------------------------ */

extern int   g_fxpOpen;
extern int   g_fxpScroll;
extern int   g_fxpTab; /* Enhanced, Weather, Lighting, Experimental */
extern int g_fxpTheaterOpen;
extern int   g_fxpDrag;      /* index into FX_PARAMS being dragged, or -1 */
extern char  g_fxpStatus[192];
extern bool g_fxpEnhancedLocked;
extern char  g_fxpSavePath[512];

/* Geometry, all in unscaled units; everything is multiplied by an integer scale so the
   panel stays legible on a 5K window without ever landing on a half pixel. */
#define FXP_W      348
#define FXP_ROWH    15
#define FXP_TOP     (g_fxpTab == 2 ? 108 : 80)
#define FXP_LABX     8
#define FXP_TRKX   176
#define FXP_TRKW   112
#define FXP_VALX   292

/* In window points times the whole pixels per point (g_fxHidpi), so the panel keeps its
   physical size on a Retina window. */
static int fxp_scale(int fbh)
{
    const int hp = g_fxHidpi > 1 ? g_fxHidpi : 1;
    int s = (fbh / hp) / 620; if (s < 1) s = 1; if (s > 3) s = 3; return s * hp;
}

static void fxp_set_save_path(const char* p)
{
    if (!p || !*p) return;
    snprintf(g_fxpSavePath, sizeof g_fxpSavePath, "%s", p);
}

static int fxp_is_open(void) { return g_fxpOpen; }

/* Is this screen column inside the panel? Asked by update_cursor for exactly the reason
   it asks sb_over_panel the same question: over an instrument the pointer is a plain
   arrow, not an attack reticle aimed at whatever the panel happens to be covering. It
   also clears g_cursorOnMap, which stops the world cursor being drawn on the ground
   under the panel and stops the pick running at all. */
static int fxp_over_panel(float col, int fbh)
{
    if (!g_fxpOpen) return 0;
    return col >= 0.0f && col < (float)(FXP_W * fxp_scale(fbh));
}

/* NO GL HERE. This is reachable from argv parsing, which on the shipping binary runs
   before the window exists, and the font atlas is built lazily by fxp_draw for exactly
   that reason: a toggle that uploaded a texture would segfault on --gfxpanel.

   A COOKED BUILD HAS NO PLAYER'S DOOR TO THIS. F5 is a developer's key: on in a
   developer's own build, and in a cooked build not bound at all, so pressing it does
   nothing -- no panel, no message, nothing on screen. Three things call this: the F5 key
   (fxp_event, below), the --gfxpanel switch (cnc_eyes.cpp's argv loop) and the
   `gfxpanel` script verb. Under OPENCNC3D_COOKED the first two are not compiled in. The
   switch, which no player passes, answers with one line on stderr naming why; the key
   answers with nothing, and G313 presses it through the live loop to prove so. The
   script verb stays, because it is the harness's door and nothing else's -- a script
   file is what the gate suite feeds a binary, and the suite is what proves the cooked
   binaries before they ship (G39 and G144 open the panel through it). A player has no
   script. The define is set by tools/release.sh alone, through the build scripts; a
   developer's own build never sets it and keeps F5 with nothing to remember. The
   packagers refuse a cooked package whose binary does not carry the --gfxpanel refusal
   sentence. */
#if defined(OPENCNC3D_COOKED) && OPENCNC3D_COOKED
#define FXP_COOKED 1
#define FXP_F5_HELP ""
#else
#define FXP_COOKED 0
#define FXP_F5_HELP "      F5 opens the TIER 2 tuning panel (toggles, sliders, SAVE),\n"
#endif
static void fxp_toggle(void)
{
    g_fxpOpen = !g_fxpOpen;
    g_fxpDrag = -1;
    fprintf(stderr, "FX|panel|%s\n", g_fxpOpen ? "open" : "closed");
}

/* Anything that changes a value goes through here, so the one setting with a side
   effect outside the shader uniforms cannot be changed without its side effect. */
/* Defined in cnc_sidebar.h, which the renderer includes after this header. */
static void sb_set_ui_scale(int div);
/* Defined in cnc_eyes.cpp beside the camera; the Perspective row's yaw. */
void cam_apply_option(void);

void fxp_after_change(const FxParam* p);

static void fxp_apply_all_side_effects(void)
{
    fx_filter_set(g_fx.bilinear);
    fx_texset_set((int)g_fx.texset);
    fx_infset_set((int)g_fx.infset);
    cam_apply_option();
}

/* ---- Row layout -------------------------------------------------------------------
   Walked twice: once to hit-test, once to draw. Same function, so a control can never
   be drawn somewhere it cannot be clicked. */
typedef void (*FxpRowFn)(const FxParam* p, int idx, int y, void* ctx);

int fxp_walk(int fbh, int scale, FxpRowFn fn, void* ctx);

int fxp_scroll_to(const char* key, int fbh);

/* ---- Hit testing ------------------------------------------------------------------ */

struct FxpHit { int mx, my; int idx; int onTrack; };

static void fxp_hit_row(const FxParam* p, int idx, int y, void* ctx)
{
    FxpHit* h = (FxpHit*)ctx;
    if (p->kind == FXP_GROUP || !fxp_row_enabled(p,&g_fx)) return;
    if (h->my < y || h->my >= y + FXP_ROWH) return;
    h->idx = idx;
    h->onTrack = (p->kind != FXP_BOOL && h->mx >= FXP_TRKX && h->mx <= FXP_TRKX + FXP_TRKW);
}

static void fxp_set_from_x(const FxParam* p, int mx)
{
    if(!fxp_row_enabled(p,&g_fx))return;
    float t = (float)(mx - FXP_TRKX) / (float)FXP_TRKW;
    t = fx_clampf(t, 0.0f, 1.0f);
    *fx_fptr(&g_fx, p) = fx_quant(p, fx_minimum(p) + t * (fx_maximum(p) - fx_minimum(p)));
}

/* ---- Buttons ---------------------------------------------------------------------- */

/* FREE CAM, the header toggle. Unreal's fly camera, the map editor's own, lent to the
   game: right mouse held looks, W A S D fly, Q and E go down and up, shift is faster,
   the wheel while looking sets the speed. Off puts the game's camera back exactly where
   it was when the toggle went on. A viewing aid, not a setting: it is not in FX_PARAMS,
   so it is never saved into a preset and always starts off. freecam_set lives beside
   the editor's camera in cnc_eyes.cpp, which this header is included long before. */
extern bool g_freeCam;
void freecam_set(bool on);
enum { FXP_FC_X = 236, FXP_FC_Y = 4, FXP_FC_W = 104, FXP_FC_H = 26 };

/* x, w, and what they do. Kept as a table for the same reason FX_PARAMS is one. */
enum { FXPB_SAVE = 0, FXPB_DEFAULTS, FXPB_ALLOFF, FXPB_N };
static const struct { int x, w; const char* label; } FXP_BTN[FXPB_N] = {
    {   8, 74, "SAVE"     },
    {  88, 106, "DEFAULTS" },
    { 200, 96, "ALL OFF"  },
};

void fxp_button(int which);

int fxp_event(const SDL_Event* e, int fbw, int fbh, float mscaleX, float mscaleY);

/* ---- Drawing ---------------------------------------------------------------------- */

void fxp_rect(float x, float y, float w, float h,
                     float r, float g, float b, float a);

void fxp_text(float x, float y, const char* s, float sc,
                     float r, float g, float b, float a);

/* ---- The resolution and FPS counter ------------------------------------------------
   Measured here, at the one place every drawn frame passes (after the chain has
   presented), from the wall clock between successive calls: frames counted over half a
   second, the mean frame time over the same window, and the slowest single frame in it,
   which is what a hitch looks like. The resolution is the drawable the frame was drawn
   at, in real pixels, so a Retina window reads twice its point size. Drawn outside the
   chain like the panel, so the grade and the CRT never touch it. */
extern Uint64 g_statsLast, g_statsWinStart;
extern int    g_statsFrames;
extern double g_statsWorst, g_statsFps, g_statsMs, g_statsWorstShown;

void fxp_draw_stats(int fbw, int fbh);

struct FxpDraw { float sc; int fbh; };

void fxp_draw_row(const FxParam* p, int idx, int y, void* ctx);

void fxp_draw(int fbw, int fbh);

#endif /* OPENCNC3D_FX_PANEL_H */
