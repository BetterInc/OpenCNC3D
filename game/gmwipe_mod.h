/* ====================================================================================
 *  gmwipe_mod.h -- SPACE cycles the graphics mode, live, by tearing the picture up.
 *
 *  WHAT A PLAYER SEES. SPACE takes the game to the next graphics mode (Classic, then
 *  N64, then Enhanced, then Classic again; where N64 is not offered, as in Red Alert,
 *  Classic and Enhanced in turn). A vertical line sweeps from the left edge to the right
 *  in a second and a half, fast at first and easing out, with the new mode already
 *  showing behind it and the old picture still in front of it (THE SWIPE, below). The
 *  line is green in Tiberian Dawn and red in Red Alert. The new mode's name comes up
 *  large at the top of the screen, holds, and fades. The earlier tile rip, the old
 *  picture torn up piece by piece with a rumble and a shake, is still here for
 *  comparison (OPENCNC3D_GFXWIPE=rip) and is not what a player sees.
 *
 *  HOW. The old mode's last finished frame is copied into a texture (a snapshot), the
 *  mode is switched through the same apply the Visuals screen uses (so the choice is
 *  saved like any other), and while the rip runs each new frame is drawn normally with
 *  the snapshot's pieces drawn back over it, flat where the front has not reached them.
 *  Nothing is rendered twice: the old picture is a still for the second and a half the
 *  swipe takes, which is what makes the switch free of cost while it happens.
 *
 *  WHERE IN THE FRAME. After fx_present, when the finished picture (post chain, sidebar
 *  and all) is on the real framebuffer, and before the pointer: while a snapshot is due
 *  or on screen the pointer is drawn after this, as it is while the F5 panel is up, so
 *  it is never frozen into the snapshot and never covered by it.
 *
 *  THE CLOCK. Presentation only, so it runs on the wall clock, but a frame counts for at
 *  most a thirtieth of a second: the first frame of a newly chosen mode can be slow (the
 *  bushes, rocks and grass build their batches on first sight), and a line that jumped
 *  forward by that frame's length would read as a stutter. A slow first frame therefore
 *  holds the line still for a moment instead. A scripted run can stand the clock still
 *  and place it by hand (`gfxwipe`), which is how a gate photographs the middle of it.
 *
 *  THE TITLE'S LETTERS use the original C&C GRAD6FNT from the DOS UI pack, with whole
 *  pixel enlargement and nearest filtering. Green lettering has a crisp dark drop shadow.
 *  No font data is added to the build.
 *
 * ==================================================================================== */
#ifndef OPENCNC3D_GMWIPE_MOD_H
#define OPENCNC3D_GMWIPE_MOD_H

#include "../audio/wavio.h"

#ifndef GL_GENERATE_MIPMAP
#define GL_GENERATE_MIPMAP 0x8191
#endif

static const float GMW_TITLE_IN   = 0.15f;  /* the title's fade in                     */
static const float GMW_TITLE_HOLD = 3.00f;  /* how long it stands before fading        */
static const float GMW_TITLE_FADE = 0.60f;  /* its fade out                            */

/* THE TILE RIP (its own section below): the front's crossing and one tile's own time. */
static const float GMW_RIP_S  = 0.95f;   /* the tear front's crossing, eased in and out    */
static const float GMW_TILE_S = 0.50f;   /* one tile, first lift to gone                   */
static const float GMW_RIP_SHAKE = 0.07f; /* the camera's jolt while it runs, in cells    */
/* THE SWIPE (the default, its own section below): one line crossing the screen. */
static const float GMW_SWIPE_S = 1.00f;  /* the line's crossing, eased out                */
bool gmw_rip_on(void);
/* The whole wipe: the swipe's crossing, or the rip's crossing and its last tile's time. */
static float gmw_wipe_total(void) { return gmw_rip_on() ? GMW_RIP_S + GMW_TILE_S : GMW_SWIPE_S; }
void gmw_rumble_build(short** out, int* outN);

enum { GMW_IDLE = 0, GMW_CAPTURE = 1, GMW_WIPE = 2 };

extern int    g_gmwState;
extern int    g_gmwQueued;       /* a press during a wipe, taken when it ends      */
extern int    g_gmwTarget;       /* the mode being switched to                     */
extern int    g_gmwFrom;       /* and the one it came from                       */
extern float  g_gmwT;    /* seconds since the line set off                 */
extern float  g_gmwTitleT;   /* seconds since the title came up; <0 none       */
extern int    g_gmwTitleMode;
extern Uint32 g_gmwLastMs;
extern int    g_gmwFrozen;       /* a script stands the clock still               */
extern unsigned g_gmwSeed;       /* one per wipe, so no two look alike             */
extern Uint64 g_gmwSwitchAt;
/* THE HIDDEN WARM-UP (gmw_warm): a mode about to be drawn for one frame under the
   snapshot, and the mode to come back to afterwards. */
extern int    g_gmwWarmDue;      /* capture this frame and switch to g_gmwWarmMode   */
extern int    g_gmwWarmMode;
extern int    g_gmwWarmBack;
extern unsigned g_gmwWarmed;      /* bit per mode drawn at least once this mission    */
extern char   g_gmwWarmScen[20];      /* when the switch was made, to time the next frame */

extern GLuint g_gmwSnap;
extern int    g_gmwSnapW, g_gmwSnapH;

/* ---- the colours: one per mode, the line takes the colour of the mode arriving ------ */
static void gmw_mode_rgb(int mode, float* r, float* g, float* b)
{
    if (mode == FX_MODE_CLASSIC)    { *r = 0.36f; *g = 1.00f; *b = 0.40f; }  /* the dialog's green */
    else if (mode == FX_MODE_N64) { *r = 0.30f; *g = 0.82f; *b = 1.00f; }  /* electric cyan      */
    else                            { *r = 1.00f; *g = 0.74f; *b = 0.26f; }  /* amber              */
}

static const char* gmw_mode_title(int mode)
{
    return mode == FX_MODE_CLASSIC ? "CLASSIC" : mode == FX_MODE_N64 ? "N64"
                                                                       : "ENHANCED";
}

/* A small deterministic hash, so the arcs and sparks are the same for the same wipe and
   the same instant: two scripted shots of one moment are one picture. */
static float gmw_rand(unsigned a, unsigned b)
{
    unsigned h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u) * 0x85EBCA77u ^ g_gmwSeed * 0xC2B2AE3Du;
    h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12; h *= 0x297A2D39u; h ^= h >> 15;
    return (float)(h & 0xFFFFFF) / 16777215.0f;
}

static float gmw_smooth(float e0, float e1, float x)
{
    float t = (x - e0) / (e1 - e0);
    t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
    return t * t * (3.0f - 2.0f * t);
}

static float gmw_ease(float p)       /* cubic, in and out */
{
    if (p <= 0.0f) return 0.0f;
    if (p >= 1.0f) return 1.0f;
    return p < 0.5f ? 4.0f * p * p * p : 1.0f - powf(-2.0f * p + 2.0f, 3.0f) * 0.5f;
}

/* ================================================================================== *
 *  THE TITLE'S LETTERS
 * ================================================================================== */
enum { GMW_UP = 8, GMW_PAD = 1 };          /* growth factor and transparent atlas gutter */
extern GLuint g_gmwFontTex;
extern int    g_gmwFontW, g_gmwFontH;
extern int    g_gmwFontTried;
extern int    g_gmwCapH;
struct GmwGlyph { int x, y, w, h; float xo, yo, adv; int have; };
extern GmwGlyph g_gmwGlyph[96];

GLuint gmw_upload_alpha(const unsigned char* px, int w, int h);

/* Only the characters a title can use: capitals, digits, the hyphen and the space. */
static int gmw_title_char(int c)
{
    return (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == ' ';
}

void gmw_font_build(void);

float gmw_text_w(const char* s, float scale, float track);

void gmw_text_pass(GLuint tex, const char* s, float x, float top, float scale,
                          float track);

void gmw_text(const char* s, float cx, float top, float caps, float trackFrac,
                     float r, float g, float b, float a);

/* ================================================================================== *
 *  THE SOUND
 *
 *  The rumble of the rip (built in THE RUMBLE, below), SYNTHESISED once at boot like the
 *  rain (rain_audio.h): no clip on either disc is this, so there is no asset to license
 *  and the same bytes on every machine. It is played on the effects bus, so the Sound
 *  volume slider is its volume, and panned left to right with the tear front while it
 *  plays (gmw_frame). Nothing about the game's own sound changes.
 * ================================================================================== */
extern short* g_gmwRumble;
extern int    g_gmwRumbleN;
extern int    g_gmwRumbleVoice;

static float gmw_speed(float p)            /* the ease's slope, 0..1, peak at p = 0.5 */
{
    if (p <= 0.0f || p >= 1.0f) return 0.0f;
    const float d = p < 0.5f ? 12.0f * p * p : 3.0f * (2.0f - 2.0f * p) * (2.0f - 2.0f * p);
    return d / 3.0f;
}

/* Where the sound sits, -1000 left to +1000 right, when the front is `p` of the way
   across: the front's own eased position, kept a little in from the edges. One function
   for play and for the WAV, so the gate hears what the player hears. */
static int gmw_rumble_pan(float p)
{
    return (int)(-700.0f + 1400.0f * gmw_ease(p));
}

static void gmw_rumble_build(void)
{
    if (g_gmwRumble) return;
    gmw_rumble_build(&g_gmwRumble, &g_gmwRumbleN);
}

void gmw_rumble_play(void);

int gmw_rumble_wav(const char* path);

/* Left to right with the front, while it plays. */
static void gmw_rumble_follow(float p)
{
    if (!g_au || g_gmwRumbleVoice < 0) return;
    Mixer* m = cnc_audio_mixer(g_au);
    if (!mixer_voice_active(m, g_gmwRumbleVoice)) { g_gmwRumbleVoice = -1; return; }
    mixer_voice_gain(m, g_gmwRumbleVoice, 800, gmw_rumble_pan(p));
}

/* ================================================================================== *
 *  THE TILE RIP
 *
 *  WHAT A PLAYER SEES. The old picture is not wiped by a line: it is torn up, cell by
 *  cell, from left to right. A ragged front crosses the screen; as it passes a map cell
 *  the cell's piece of the old picture comes up on its left side, turns over towards the
 *  right and flies off that way, as a carpet of tiles would if it were ripped up from
 *  the left, and the new mode is already there beneath it. The ground shakes while it
 *  runs, and a low rumble goes with it. Units, buildings and shroud go up with the ground they stood on, like a
 *  carpet lifted with everything on it. Rows start a little apart so the front tears
 *  rather than marches. The sidebar comes up last, in one piece.
 *
 *  HOW. At the snapshot the four corners of every map cell are projected through the old
 *  mode's own camera (Classic's flat window or the console camera with the heightmap),
 *  which gives each cell a quadrilateral on the screen and the same quadrilateral in the
 *  snapshot. A tile at rest is that quadrilateral drawn flat, which is the old picture
 *  exactly; a lifted one is the same four corners rotated about its hinge in a small 3D
 *  overlay whose z = 0 plane is the screen in pixels. The depth buffer sorts the pieces.
 *  Cells that would stray under the sidebar are held in by a scissor to the map's
 *  rectangle. Fixed function throughout: one copied texture, quads, blending.
 *
 *  THE CLOCK. The front's crossing takes GMW_RIP_S, eased in and out, and a tile sets
 *  off at the moment the front reaches it (the ease inverted, so a frozen
 *  clock placed by hand gives the same picture every run); each tile then takes
 *  GMW_TILE_S from its first lift to gone. Everything is a function of the one clock and
 *  the per-wipe seed: no state is kept between frames.
 * ================================================================================== */

struct GmwTile {
    float x[4], y[4];      /* rest corners on the screen, pixel space, y down             */
    float u[4], v[4];      /* the same corners in the snapshot                            */
    float trig;            /* the screen x at which the front sets it off                 */
    float size;            /* its width on the screen, the reach of its lift              */
    int   hud;             /* 1: a piece of the HUD, outside the map's scissor            */
    unsigned id;           /* its own number, for its own scatter and axis                */
};
extern std::vector<GmwTile> g_gmwTiles;
extern float g_gmwMapRect[4];   /* x0 y0 x1 y1 of the map at the snapshot */
extern int   g_gmwMapRectOn;

/* The cubic ease run backwards: at what fraction of the crossing is the front at `y`. */
static float gmw_ease_inv(float y)
{
    if (y <= 0.0f) return 0.0f;
    if (y >= 1.0f) return 1.0f;
    return y < 0.5f ? cbrtf(y * 0.25f) : 1.0f - 0.5f * cbrtf(2.0f * (1.0f - y));
}

void gmw_tile_push(const float* x, const float* y, int fbw, int fbh, int hud, float jitter);

static void gmw_rect_push(float x0, float y0, float x1, float y1, int fbw, int fbh, int hud,
                          float jitter)
{
    if (x1 - x0 < 0.5f || y1 - y0 < 0.5f) return;
    const float x[4] = { x0, x1, x1, x0 }, y[4] = { y0, y0, y1, y1 };
    gmw_tile_push(x, y, fbw, fbh, hud, jitter);
}

void gmw_strip_push(float x0, float y0, float x1, float y1, float step, int fbw, int fbh,
                           unsigned salt);

void gmw_rip_capture(int fbw, int fbh);

void gmw_tile_place(const GmwTile* t, float q, float W, float H, float D,
                           float* px, float* py, float* pz, int* front, float* shade);

/* ================================================================================== *
 *  THE SWIPE
 *
 *  The old picture (the snapshot gmw_capture keeps) is drawn flat over the new frame to
 *  the right of a vertical line, and the line crosses the screen from left to right in
 *  GMW_SWIPE_S, eased out: quick off the left edge, settling into the right one. The
 *  line is the game's colour, green for Tiberian Dawn and red for Red Alert, with a soft
 *  glow either side. No shake, no sound and no title: a quick, quiet change of picture.
 * ================================================================================== */
static float gmw_ease_out(float p)
{
    if (p <= 0.0f) return 0.0f;
    if (p >= 1.0f) return 1.0f;
    const float q = 1.0f - p;
    return 1.0f - q * q * q;
}

void gmw_draw_swipe(int fbw, int fbh);

void gmw_draw_rip(int fbw, int fbh);

/* ================================================================================== *
 *  THE SWITCH, AND THE FRAME HOOK
 * ================================================================================== */

void gmw_switch_quiet(int mode);

static void gmw_switch(int mode)
{
    gmw_switch_quiet(mode);
    printf("GFXMODE|%s|space\n", FX_MODE_NAME[mode]);
    fflush(stdout);
}

void gmw_request(void);

/* While a snapshot is due or on screen the pointer is drawn after this hook. */
static bool gmw_holds_pointer(void)
{
    return g_gmwState != GMW_IDLE || g_gmwWarming || g_gmwWarmDue;
}

void gmw_capture(int fbw, int fbh);

/* ================================================================================== *
 *  AHEAD OF THE PRESS
 *
 *  Every mode builds things the first time it is drawn, and a SPACE into a mode that has
 *  never been drawn this mission used to pay for all of them in one frame. Measured on
 *  SCG01EA with the Remastered Collection installed, before any of this: 4.1 s for the
 *  first Enhanced frame, 1.6 s for the first Enhanced one after starting in Classic,
 *  0.55 to 0.68 s for every return to either afterwards.
 *
 *  The returns are gone at their source (the water keeps what it built per atlas). The
 *  first visits are paid here instead, while another mode is on screen, one task a frame
 *  in the first frames of the mission, where the map has only just appeared and a short
 *  pause reads as part of loading rather than as a stutter in play. The Remastered sheet,
 *  the one piece measured in seconds, is built on a thread (terrain_remaster_prebuild_tick
 *  in cnc_eyes.cpp) and reaches the GPU a band at a time.
 *
 *  Each task runs only when the mode on screen does not already need it (that mode
 *  builds it itself, on its own first frame, as it always has), and only in a player's
 *  run: an automated one keeps the old order unless a script asks (`gfxprebuild`).
 * ================================================================================== */
/* (built further down the file, in the headers that draw them) */
bool ra3d_ground_ensure(void);
void ra3d_draw_clear_blend(void);
void terrain_surface_prepare_td(void);
void terrain_surface_prepare_scene(void);
static bool bounce_wanted(void);
bool evhc_ahead_step(void);
void harvestfx_shards(void);

/* ENHANCED'S OWN INPUTS are built under Enhanced's own settings: the frame hook switches the
   live state to Enhanced quietly (nothing is written to the preset, nothing is drawn while it
   holds) for the one call, and straight back. Each builder keys what it makes on the inputs
   it read, so what is built here is exactly what Enhanced's first frame would build, and
   never stale: a build the real frame does not match is simply built again. */
extern GLint g_gmwQuietFb, g_gmwQuietVp[4];
extern int g_gmwQuietActive;
extern int g_gmwQuietWarming;
int gmw_quiet_enter(void);
static void gmw_quiet_leave(int back)
{
    g_fxActive = g_gmwQuietActive;
    fx_glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)g_gmwQuietFb);
    glViewport(g_gmwQuietVp[0], g_gmwQuietVp[1], g_gmwQuietVp[2], g_gmwQuietVp[3]);
    gmw_switch_quiet(back);
    g_gmwWarming = g_gmwQuietWarming;
}

enum {
    GMW_T_CHAIN, GMW_T_FIELD, GMW_T_SHEET, GMW_T_WATER, GMW_T_COAST, GMW_T_SURFACE,
    GMW_T_CLEAR, GMW_T_GRASS, GMW_T_LIGHT, GMW_T_AMBIENCE, GMW_T_COUNT
};

bool gmw_prewarm_task(int task, const char** what);

/* Which tasks are done for which mission (a new mission starts them over). */
extern char g_gmwPrewarmScen[20];
extern unsigned g_gmwPrewarmDone;
extern bool g_gmwVehiclesDone;
static void gmw_prewarm_scen(void)
{
    if (!strcmp(g_gmwPrewarmScen, g_pack.scen)) return;
    snprintf(g_gmwPrewarmScen, sizeof g_gmwPrewarmScen, "%s", g_pack.scen);
    g_gmwPrewarmDone = 0;
    g_gmwVehiclesDone = false;
    g_gmwWarmed = 0;
}

void gmw_prewarm_loading(void);

void gmw_prewarm(void);

void gmw_frame(int fbw, int fbh);

#endif /* OPENCNC3D_GMWIPE_MOD_H */
