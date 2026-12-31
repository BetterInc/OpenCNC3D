/* ====================================================================================
 *  codex_mod.h -- the DATABASE tab: a full-screen in-game codex of every buildable
 *  structure, soldier, vehicle and aircraft, with the real model turning in it.
 *
 *  WHERE THE TAB COMES FROM. The 1995 pre-release tab strip carried FOUR captions --
 *  TACTICAL, OPTIONS, DATABASE, S.DIGEST -- and shipped with one. This brings the second
 *  one back. It is not an invention: the plate is the same plate, lettered from the same
 *  GRAD6FNT at the same scale as OPTIONS (tools/sidebar_redesign/tabs.py), and it takes
 *  the 160-pixel slot immediately right of OPTIONS, which is the slot the 640 HUD has
 *  been leaving empty since it was laid out.
 *
 *  ENHANCED ONLY, and behind g_fx.enabled exactly like the movement queue in
 *  cnc_eyes.cpp -- there is no second switch for it. Classic is the 1995 game and the
 *  1995 game has no database.
 *
 *  HOW IT DRAWS, and why it is done this way. The page is rasterised into ONE 8-bit DOS
 *  surface and put on the glass as one texture and one quad. That is dosopt_gl.h's
 *  mechanism, verbatim, and the reason to copy it is the text: db_print gives the game's
 *  own 6POINT and 8POINT letterforms for nothing, so not one glyph on this screen is
 *  authored. The alternative -- GL quads plus a font atlas -- would have meant inventing
 *  letterforms for a screen that is mostly words.
 *
 *  The surface is rasterised only when something CHANGES (g_cxDirty). The three moving
 *  things are drawn over it afterwards in their own GL viewports: the model, the faction
 *  emblem and the EVA wordmark. So a still page costs one quad a frame.
 *
 *  IT PAUSES THE WORLD the way the pause dialog does, through the same gate in the tick
 *  loop, and for the same reason: reading is not playing. codex_holds_the_world() is the
 *  one place that decides, and it is written so the networked-multiplayer branch has a
 *  single line to change rather than a search to do.
 *
 *  WHAT IS AND IS NOT REAL DATA. Every number is the 1995 engine's own, decoded out of
 *  EA's GPL source into codex_table.h (see that file's header, and
 *  tools/database_codex/codex_data.py for the reader). The one thing on the page that is
 *  NOT 1995's is the description line: the manual is not in this repository, so the row
 *  carries a sentence derived from the entry's own fields and the design doc records the
 *  manual copy as owed. Nothing here paraphrases a manual nobody has read.
 *
 *  Included by cnc_eyes.cpp AFTER edit_mod.h, because it uses this file's draw_mesh,
 *  terrain_y, begin_overlay and the sidebar's pack.
 * ==================================================================================== */

#ifndef CODEX_MOD_H
#define CODEX_MOD_H

#include "codex_table.h"
#include "../menu/enhanced_menu.h"
extern "C" {
#include "../app/logo3d.h"
}

/* --------------------------------------------------------------------------- state */

extern bool     g_cxOpen;
extern int      g_cxCat;
extern int      g_cxSel[CODEX_CATS];
extern int      g_cxTop[CODEX_CATS];
extern unsigned g_cxHouse;
/* The DRAW counter, not the engine's. The world is stopped while this is up, so the
   engine frame is standing still and cannot turn anything -- the same reason eui_coin
   spins off the editor's own counter. */
extern int g_cxDetail;
extern unsigned long g_cxFrame;
extern bool     g_cxDirty;
extern int      g_cxSlideWas;   /* the drawer's position before we folded it away */

/* The page surface. POT because GL 1.1 wants it; see the Tier 1 note in
   docs/design-database-codex.md -- a Voodoo 2 caps at 256x256 and this page will need
   tiling there, which is the Win98 branch's problem and is registered in missing.md. */
#define CODEX_TEX_POT 1024
extern int            g_cxW, g_cxH;
extern unsigned char* g_cxPx;
extern unsigned char* g_cxRGBA;
extern GLuint         g_cxTex;
extern DB_Surface     g_cxSurf;

extern Logo3D g_cxLogos;
extern bool   g_cxLogosTried;

/* Layout in PAGE pixels, filled by codex_layout and read by both the rasteriser and the
   hit test, so a click can never land somewhere the picture is not. */
typedef struct {
    int   scale;                       /* page pixels -> framebuffer pixels */
    int   stripFb;                     /* the tab strip's height in FRAMEBUFFER pixels */
    int   boxX, boxY, boxW, boxH;      /* the page's own dialog box */
    int   catY, catH, catW, catGap;
    int   listX, listY, listW, listH, rowH, rows;
    int   detX, detY, detW, detH;
    int   viewX, viewY, viewW, viewH;
    int   embX, embY, embW, embH;      /* faction emblem, top left */
    int   evaX, evaY, evaW, evaH;      /* EVA wordmark, top right */
} CodexLayout;
extern CodexLayout g_cxL;

/* ------------------------------------------------------------------------ the roster */

/* The rows of one category that the CURRENT house can field. Rebuilt on demand rather
   than cached: it is fifty rows and a strcmp, and a cache here would be one more thing
   to invalidate when the house changes. */
static int codex_rows(int cat, int* out, int max)
{
    int n = 0;
    for (int i = 0; i < CODEX_N && n < max; i++)
        if (CODEX[i].cat == cat && (CODEX[i].houses & g_cxHouse))
            out[n++] = i;
    return n;
}

static int codex_count(int cat)
{
    int buf[CODEX_N];
    return codex_rows(cat, buf, CODEX_N);
}

int codex_current(void);

/* ------------------------------------------------------------------------- geometry */

/* A mesh's bounding box in WORLD units, so the viewport camera can frame any model from
   a rifleman to a Temple without a per-entry number. Computed once per mesh from the
   pack's own triangles and cached; MODEL_SCALE is the same 1/1024 draw_mesh applies, so
   this is the box the draw will actually occupy.

   MODE_SHADOW TRIANGLES ARE EXCLUDED, and that is the whole of the difference between a
   model that sits in the middle of its window and one that does not. A structure carries
   baked shadow faces -- a flat sheet cast out across the ground beside it -- and this
   viewport does not draw them. Measuring them anyway inflated the box by the length of
   the shadow and dragged its centre off the building, so every structure came out small
   and parked in a corner. Measure what you draw. */
struct CodexBounds { float cx, cy, cz, r, dx, dy, dz; };
extern std::map<int, CodexBounds> g_cxBounds;

const CodexBounds* codex_bounds(int mi);

int codex_enhanced_mesh(const char* code);
static int codex_enhanced_m3(const char* code);
void codex_enhanced_draw_m3(int mi, float x, float y, float z, int house);
int codex_mesh_for(const char* code);

/* ------------------------------------------------------------------------ the layout */

/* THE PAGE IS LAID OUT IN A FIXED SPACE AND SCALED UP TO FILL THE WINDOW.
 *
 *  It used to take the HUD's own scale and lay itself out in whatever number of pixels
 *  that left, which is wrong in the one direction nobody tests on: a big display. Every
 *  size on this page is an absolute number of page pixels -- the list is 138 wide, a row
 *  is 10 tall -- so a page that gets LOGICALLY BIGGER with the window puts the same fixed
 *  content in a corner of it. On a 2560-wide screen the whole codex sat in the top left
 *  with two thirds of the screen black.
 *
 *  So the logical width is pinned at CODEX_PAGE_W and the scale is whatever multiple of
 *  it the window holds. The content is then the same fraction of the screen everywhere
 *  and the lettering grows with the display instead of shrinking against it. */
#define CODEX_PAGE_W 640

void codex_layout(int fbw, int fbh);

/* ------------------------------------------------------- rasterising the page
 *
 *  EVERY MARK ON THIS PAGE IS THE PAUSE DIALOG'S OWN, because the requirement is that
 *  this screen match the game's other menus: the same green, the same font, the same
 *  borders and frames.
 *
 *  So the four widgets come from dosopt.c through dosopt.h -- dopt_style_dialog,
 *  dopt_style_caption, dopt_style_plate and dopt_style_track -- rather than from a
 *  second copy of the same five lines here. The colours are its DOPT_ constants, which
 *  are the 1995 CC_ palette entries with the defines.h line numbers beside them. The
 *  font is GRAD6FNT through db_font_palette_grad, which is what every one of those
 *  screens prints with; the first cut of this page used 6POINT and 8POINT through the
 *  full-shadow palette, which is the SIDEBAR's idiom and reads as a different program.
 *
 *  THE PAGE IS MONOCHROME GREEN ON PURPOSE. The first cut coloured hitpoints green,
 *  damage red, speed blue and the weakness list red, which is informative and is not
 *  what a 1995 C&C dialog does: those screens carry one hue and separate things by
 *  BRIGHTNESS -- DOPT_TEXT_MEDIUM for a label, DOPT_TEXT_BRIGHT for its value. Meaning
 *  is carried by the label, not by the hue.
 */

/* A stat bar, which is the volume slider's own gauge. The fill is a fraction of that
   stat's maximum ACROSS THE WHOLE TABLE (CODEX_MAX_*, computed at generation time),
   which is what makes two entries comparable by eye; the printed figure beside it is
   always the raw one. */
static void codex_bar(DB_Surface* s, int x, int y, int w, int h, float frac)
{
    if (frac < 0.0f) frac = 0.0f;
    if (frac > 1.0f) frac = 1.0f;
    dopt_style_track(s, x, y, w, h, x + (int)((float)(w - 2) * frac + 0.5f));
}

int codex_wrap_print(DB_Surface* s, const DB_Font* f, const char* text,
                            int x, int y, int maxw, int lineh, int maxlines,
                            const unsigned char* fp);

void codex_stat(DB_Surface* s, const DB_Font* f,
                       const unsigned char* fpDim, const unsigned char* fpLit,
                       int x, int y, int labw, int barw,
                       const char* label, int value, int maxv, int invert,
                       const char* unit);

void codex_raster(void);

/* ------------------------------------------------------------------- the 3D viewport */

void codex_draw_model(int mi, int fx, int fy, int fw, int fh, int fbh,
                             float yaw, int house, int m3 = -1);

bool codex_draw_infantry(const char* code, int px, int py, int pw, int ph,
                                int scale, float turn);

/* ------------------------------------------------------------------------- the frame */

void codex_logos_open(void);

/* the Database in the game's own Enhanced kit: Red Alert's only from Red Alert's */
static bool codex_enhanced_ui(void){return (g_raModule || g_optRedAlert) == (em_red_alert() != 0) && g_fx.enabled && em_available();}
void codex_enhanced_page(int fbw,int fbh);

void codex_draw(int fbw, int fbh);

/* ------------------------------------------------------------------- the music duck
 *
 *  THE RULE: opening the page takes the music down by 40% over a second and a half, and
 *  closing it takes it back up to the volume set in Sound Controls over the same second
 *  and a half.
 *
 *  TWO THINGS MAKE THIS MORE THAN A LERP.
 *
 *  1. THE CEILING IS THE SOUND CONTROLS SETTING, not whatever the mixer happened to hold
 *     when the screen opened. Reading the live volume as the base would ratchet: open,
 *     close early, open again, and each pass would duck 25% off the ducked figure until
 *     the music was gone. g_optState.set.music is the player's own number and it is the
 *     only thing this fades back TO.
 *
 *  2. IT RUNS ON THE WALL CLOCK, NOT THE TICK. The world is stopped while the screen is
 *     up, which is exactly when the fade DOWN has to happen, so a fade driven by the
 *     engine frame would never move. And the fade UP outlives the screen -- the player
 *     closes it and the music has another second and a half to climb -- so the stepper
 *     is called every frame from draw_frame whether or not the codex is open.
 */
#define CODEX_DUCK_TO 0.60f            /* turn the music down by 40% */
#define CODEX_DUCK_MS 1500.0

extern float  g_cxDuck;         /* where the fade is now, 0..1 of the setting */
extern int    g_cxCeilingSeen;    /* the mixer's own level, before we touched it */
extern float  g_cxDuckFrom;
extern float  g_cxDuckTo;
extern double g_cxDuckT0;       /* wall ms the current fade started; <0 = idle */
extern int    g_cxDuckApplied;    /* the last 0..255 written, so a still fade is silent */

void codex_duck_to(float target, double now_ms);

/* THE CEILING THE FADE RETURNS TO, and it is not always in the place you would look.
 *
 *  g_optState.set.music is the Sound Controls slider and it is the right answer -- but it
 *  is SEEDED INSIDE opt_show(), the first time the pause dialog opens, or by the shell
 *  restoring a settings file. A player who launches, starts a mission and clicks DATABASE
 *  without ever pressing ESC has neither: the struct is still zeroed, so reading it as the
 *  ceiling multiplies the music by nothing, and closing the page fades it back up to
 *  nothing as well. The music would go off and stay off, and the last thing anyone would
 *  suspect is the codex.
 *
 *  So until the dialog has run, the MIXER is the authority -- captured once, before the
 *  first duck writes anything, which is the only moment it is still the player's own
 *  number. After it has run, the slider wins, including when the player moves it. */
static int codex_music_ceiling(void)
{
    if (g_optSeeded) return g_optState.set.music * 255 / DOPT_VOL_TOP;
    if (g_cxCeilingSeen < 0 && g_au) g_cxCeilingSeen = cnc_audio_get_music_volume(g_au);
    return g_cxCeilingSeen < 0 ? 255 : g_cxCeilingSeen;
}

void codex_audio_step(double now_ms);

/* ---------------------------------------------------------------------------- input */

/* WHO IS ALLOWED TO STOP TIME. One place answers, so the tick loop's gate and anything
   else that asks cannot drift apart.

   THE RULE: opening the page pauses the game, EXCEPT in multiplayer. There is no
   networked game on this branch to except -- the lockstep work lives on `multiplayer` --
   so the condition is written as one named predicate with the network case spelled out,
   returning the same answer the pause DIALOG gives today. When that branch lands this is
   the single line it changes, and a codex left open in a network game becomes a screen
   you can read while the war carries on without you. */
static bool codex_holds_the_world(void)
{
    return g_cxOpen;
}

/* IS THERE A DATABASE TAB AT ALL. Three conditions, and each is the point rather than
   belt and braces:

   g_fx.enabled is ENHANCED. Classic is the 1995 game and the 1995 game shipped no
   database, so the plate must not appear there; this is the same switch the movement
   queue is behind and no new one is added for it.

   g_hudNew is the ENHANCED HUD. The tab strip this plate lives in is the 640 HUD's; the
   classic DOS bar has no plate row to put it in and its own tab art is the cartridge's,
   which carries no DATABASE caption. The requirement is explicit: this is built on the
   Enhanced HUD and is not available in Classic mode.

   NOT IN RED ALERT, until Red Alert has rows of its own. CODEX is Tiberian Dawn's table,
   read out of Tiberian Dawn's source, so in a Red Alert mission the page listed GDI's and
   Nod's structures and units under Red Alert's Allied and Soviet badges. No list is
   better than the other game's list; the 1996 game had no database tab either, so its
   strip is OPTIONS, credits and SIDEBAR as it was.

   Everything else -- the hit test, the plate draw, the key, the script verbs -- asks this
   one function, so the tab cannot be clickable on a screen that is not drawing it. The
   first two conditions are enhanced_hud_ready, which the unit card asks on its own: the
   card is Red Alert's as much as Tiberian Dawn's, and must not go with the tab. */
static bool enhanced_hud_ready(void)
{
    return g_fx.enabled != 0 && sb_hud_active();
}

static bool codex_available(void)
{
    return enhanced_hud_ready() && !g_raModule;
}

static void codex_set_house_from_player(void)
{
    g_cxHouse = (g_playerHouse[0] && !strcmp(g_playerHouse, "BadGuy"))
                ? CODEX_HOUSE_NOD : CODEX_HOUSE_GDI;
}

void codex_open(void);

void codex_close(void);

static void codex_toggle(void)
{
    if (g_cxOpen) codex_close(); else codex_open();
}

void codex_select(int cat, int sel);

bool codex_click(float col, float row, int fbw, int fbh);

static bool codex_wheel(int delta)
{
    if (!g_cxOpen) return false;
    codex_select(g_cxCat, g_cxSel[g_cxCat] + (delta < 0 ? 1 : -1));
    return true;
}

bool codex_key(int sym);

#endif /* CODEX_MOD_H */
