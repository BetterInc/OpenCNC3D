/* ==================================================================================
 *  SHROUD + HEALTH BARS module                                        shroud_mod.h
 *
 *  Two independent pieces, both driven by the brain's own state and by numbers read
 *  out of the engine source rather than invented:
 *
 *  1. SHROUD. GAME_STATE_SHROUD (dllinterface.h:856, CNCShroudStruct) is fetched once
 *     per engine tick and drawn as flat ground quads in the tactical view:
 *        - unexplored cells (IsMapped == false)             -> opaque black
 *        - mapped but not currently seen (IsVisible false)  -> darkened, blended
 *     The entry grid the DLL exports carries no origin or pitch of its own. It is
 *     EXACTLY the rectangle GAME_STATE_STATIC_MAP reports in MapCellX/Y/Width/Height:
 *     both exports start from the engine's playable rect (Map.MapCellX..) and apply
 *     the identical grow-by-one steps (compare dllinterface.cpp:2863..2880 for the
 *     static map with dllinterface.cpp:5496..5513 for the shroud), so the already-
 *     grown static-map rect must be handed to shroud_init AS IS. Growing it again
 *     was this module's first bug; the Count guard below caught it: shroud_fetch()
 *     refuses the snapshot (and says so once) if the exported Count disagrees with
 *     rect width x height, because a silently mis-shaped grid would paint the shroud
 *     one row off and look almost right.
 *
 *     Semantics of the two dark states follow the DOS original: units standing in a
 *     mapped-but-unseen cell stay bright (Tiberian Dawn has no unit fog), so the dark
 *     quad is drawn at ground level with depth test ON and units drawn earlier win.
 *     Unexplored cells hide everything: the OBJECT PASSES must skip objects whose
 *     centre cell reports shroud_cell_hidden(), because a ground-level black quad
 *     cannot occlude a mesh standing on top of it.
 *
 *  2. HEALTH BARS. DOS-style bar drawn above an object, geometry and colours from
 *     TechnoClass::Draw_It (tiberiandawn/techno.cpp):
 *        - shown when: Strength > 0 and (selected OR damaged)     (techno.cpp:1069)
 *          [engine gates the damaged case on Special.HealthBarDisplayMode ==
 *           HB_DAMAGED; vanilla's default is HB_SELECTED (special.h:75). Which of the
 *           two applies is a RUNTIME mode here rather than a compile-time one, read
 *           from the F5 dial hb_mode, and HB_MODE_SELECTED is its default -- the engine's
 *           own. The enum
 *           beside hb_should_show carries the reasoning and the third position, off.]
 *        - ratio = Cardinal_To_Fixed(MaxStrength, Strength)       (object.cpp:1707)
 *                = (Strength << 8) / MaxStrength                  (common/misc.cpp:18)
 *        - colour: LTGREEN; YELLOW when ratio < 0x7F; RED when ratio < 0x3F
 *                                                                 (techno.cpp:1091..1096)
 *        - fill width: Fixed_To_Cardinal(interior, ratio), bounded [1, interior]
 *                                                                 (techno.cpp:1086..1088)
 *        - shape: 4-row outlined box, rows 1..2 are the fill      (techno.cpp:1080..1097)
 *     Colour values are the fixed first-16 palette slots (common/wwstd.h:198 ColorType:
 *     LTGREEN=4, YELLOW=5, RED=8, BLACK=12), taken from the shipped TEMPERAT.PAL /
 *     DESERT.PAL (identical in the fixed range) at the engine's canonical 6-to-8 bit
 *     scaling, v << 2:  LTGREEN (84,252,84)  YELLOW (252,252,84)  RED (168,0,0).
 *
 *  GL 1.1 only: immediate mode quads, no textures, no extensions. Plain C (C89-ish),
 *  compiles inside a C++ translation unit the way cnc_sidebar.h does. Include AFTER
 *  dllinterface.h (needs GAME_STATE_SHROUD, CNCShroudStruct, MAP_MAX_CELL_WIDTH) and
 *  after the GL header.
 *
 *  The brain's ShadowIndex is retained for the DOS Classic path. Its original
 *  SHADOW.SHP frame is drawn over visible-but-unmapped edge cells. The 3D
 *  shroud still uses its own soft corner coverage and does not use those frames.
 *  Other limitations:
 *    - Cloak: the engine also hides the bar for cloaked objects (Is_Cloaked,
 *      techno.cpp:1069). The object dump carries no cloak flag, so a cloaked stealth
 *      tank would show a bar. No cloaked unit exists in the prototype missions.
 *    - The engine's one-off vertical nudges (infantry -6, barracks -5, techno.cpp
 *      1060..1066) are the caller's business since only the caller knows object kind;
 *      hb_draw_one() takes the final screen-space anchor.
 * ================================================================================== */

#ifndef SHROUD_MOD_H
#define SHROUD_MOD_H

/* ---------------------------------------------------------------------------------- *
 *  Shroud state
 * ---------------------------------------------------------------------------------- */

#define SHROUD_CLEAR  0   /* mapped and currently visible: draw nothing */
#define SHROUD_DARK   1   /* mapped, not visible now: darkened ground   */
#define SHROUD_HIDDEN 2   /* unexplored (or off the exported grid): opaque black */

/* Same signature as CNC_Get_Game_State, so the caller hands its dlsym'd pointer in. */
typedef bool (*shroud_getstate_fn)(GameStateRequestEnum, uint64, unsigned char*, unsigned int);
/* The renderer's own per-cell view test (cnc_eyes cell_shown), int for C linkage. */
typedef int (*shroud_cellshown_fn)(int cellx, int celly);
/* Narrows the cell range [*x0,*x1) x [*y0,*y1) to the cells the camera can see. */
typedef void (*shroud_viewrect_fn)(int* x0, int* y0, int* x1, int* y1);

extern int g_shroudOn;   /* master switch; CLI flips it */

/* The exported entry grid: origin and size, derived in shroud_init and REQUIRED to
   match the DLL's Count on every fetch. */
extern int g_shroudGX, g_shroudGY, g_shroudGW, g_shroudGH;
extern int g_shroudValid;          /* a good snapshot is in g_shroudCell */
/* Set whenever the cell grid changes, cleared when the per-corner coverage averages are
   rebuilt from it (shroud_build_corners). The TERRAIN pass reads those corners too now,
   and it runs BEFORE the blanket pass, so building them can no longer be a side effect
   of drawing the blanket or the ground would light itself from the previous frame's
   shroud. */
extern int g_shroudCornersDirty;
extern int g_shroudWhined;         /* count-mismatch reported once, not per frame */

/* ---------------------------------------------------------------------------------- *
 *  KEEPING WHAT THE SHROUD DERIVES UNTIL THE SHROUD CHANGES
 *
 *  The engine's shroud moves at most once a tick, and in most ticks it does not move at
 *  all. What is drawn from it (the corner field, the blanket's vertices, the Enhanced
 *  fog field and its texture, the air's visibility texture, the shroud term of the mesh
 *  batch keys, the ground patches' colours) used to be worked out again every frame
 *  anyway, the blanket twice a frame under Enhanced. Each is now built when what it is
 *  made of changes, and kept otherwise; a frame redoes only the view test, which moves
 *  with the camera. The blanket's cells and the ground patches are worked out one by one
 *  as a frame first draws them, never the ones off screen, so a frame in which the
 *  shroud moves does no more of that work than a frame did before anything was kept. A
 *  kept copy holds the very floats the per-frame code made, made by the same code, so
 *  the picture does not change by a bit.
 *
 *  g_shroudFieldGen is the shroud's own part of every such key. It moves when the
 *  per-cell opacity the corner field is averaged from changes, and only then: a fetched
 *  snapshot equal to the last one, or a mode switch that lands where it started, leaves
 *  it where it was.
 *
 *  OPENCNC3D_SHROUD_CACHE, read once:
 *     1 (or unset)  keep and reuse: the default;
 *     0             build everything again every frame, as before the copies existed;
 *     verify        keep and reuse, and every frame build everything again from scratch
 *                   and compare it bit for bit with what is kept. A difference prints
 *                   SHROUDCACHE|verify|mismatch|<what>|<count> and is counted, and the
 *                   shroudcache script verb prints the counts. Slow; for gates and checks.
 * ---------------------------------------------------------------------------------- */
extern int g_shroudCacheMode;
int shroud_cache_mode(void);
/* What the copies did, for the shroudcache verb: built is a copy made again because its
   inputs moved, kept is one reused as it stood. */
struct ShroudCacheStats {
    unsigned long fieldBuilt, fieldKept;     /* the corner field, on each rebuild request */
    unsigned long blanketBuilt, blanketKept; /* the soft blanket's kept cells: forgotten, or
                                                still good, per draw */
    unsigned long fogBuilt, fogKept;         /* the Enhanced fog field, per frame */
    unsigned long visBuilt, visKept;         /* the air's visibility texture, per request */
    unsigned long sigReset;                  /* the mesh shroud-key memo, emptied */
    unsigned long mottleBuilt, mottleKept;   /* the ground patches, per frame */
    unsigned long checks, mismatches;        /* verify: comparisons made, and failed */
    unsigned long blanketCells, mottleCells; /* blanket cells and ground patches worked out */
    unsigned long blanketView, blanketRange; /* the last draw's cells on screen, and in all */
};
extern ShroudCacheStats g_shroudCache;
static void shroud_cache_mismatch(const char* what, long count)
{
    g_shroudCache.mismatches++;
    if (g_shroudCache.mismatches <= 16)
        printf("SHROUDCACHE|verify|mismatch|%s|%ld\n", what, count);
}
extern unsigned g_shroudFieldGen;
/* A key is a list of words, compared whole. Floats go in by their bits. */
static unsigned shroud_key_bits(float f) { unsigned u; memcpy(&u, &f, sizeof u); return u; }

#include "c3d_ceiling.h"

/* One byte per grid entry, SHROUD_* values, sized from the RENDERER's ceiling like every
   other grid in this program. It used to size from the engine's MAP_MAX_CELL_WIDTH, which
   is a different number that moves for different reasons, and that is how the shroud came
   to have a ceiling of its own that nothing named. */
extern unsigned char g_shroudCell[C3D_MAP_MAX * C3D_MAP_MAX];
/* Optional engine extension: a three-second firing reveal fades during its last
   second, before the native exploration bits return to their saved state. */
typedef int (*shroud_firestate_fn)(int* rows,int capacity);
extern shroud_firestate_fn g_shroudFireState;
extern float g_shroudFireAlpha[C3D_MAP_MAX * C3D_MAP_MAX];
extern std::vector<float> g_shroudFireNext;
extern std::vector<int> g_shroudFireRows;
extern std::vector<int> g_shroudFireFading; /* x,y pairs for Classic's overlay */
static float shroud_dark_alpha(void);

/* Original partial fog frame from DisplayClass::Cell_Shadow, -1 when absent. */
extern signed char g_shroudShadow[C3D_MAP_MAX * C3D_MAP_MAX];

/* THE WORLD-GRID CORNER DIMS, (packW+1) x (packH+1): the per-corner coverage field
   further down covers the whole PACK grid, which stopped being a constant 64x64 when
   the PKF map-size format landed. This header is included above the host's own grid
   seam (C3D_MAP_MAX / g_gridW in cnc_eyes.cpp), so it cannot read those names; the
   host calls this setter at the two places the grid changes (load_pack's commit and
   the mission-state reset). Storage stays static at the ceiling -- the same
   MAP_MAX_CELL_WIDTH the two buffers above already size from -- and every corner
   INDEX strides by these. */
#define SHROUD_CORN_MAX C3D_CORN_MAX
extern int g_shroudCornW, g_shroudCornH;
extern int g_shroudClampWhined;
void shroud_set_world_grid(int cornW, int cornH);

/* Fetch buffer: header + max entries + the DLL's own 256-byte slack (dllinterface.cpp:
   5481 counts that slack against buffer_size, so it must really be there). */
extern unsigned char g_shroudBuf[sizeof(CNCShroudStruct)
                                 + C3D_MAP_MAX * C3D_MAP_MAX
                                       * sizeof(CNCShroudEntryStruct)
                                 + 256];

void shroud_init(int mapX, int mapY, int mapW, int mapH);

void shroud_free(void);

int shroud_fetch(shroud_getstate_fn getstate);

/* SHROUD_* for a map cell. Off-grid is HIDDEN: the world beyond the exported rect has
   by definition never been seen. With no valid snapshot (fetch failed, or shroud off)
   everything reports CLEAR so the renderer degrades to exactly the old behaviour. */
/* THE RIM. The outermost ring of cells of the play rectangle, and
   everything beyond it, is shroud that nothing lifts: not the shroud switch, not
   --noshroud, not a revealed map after a match, not a unit standing on it. The
   director: "the furthermost right, left, top, down cells of every map in the entire
   game should always be covered by Shroud, EVEN if shroud / fog of war is turned off,
   and should never be able to be revealed." It is asked FIRST in every question below,
   ahead of every switch, which is what makes it unliftable. The one exception is the
   editor (g_shroudEditorOff), which must be able to paint the edge cells it hides.
   --norim / the `rim` verb exist so a gate can photograph the rule against its own
   absence. */
extern int g_shroudRimOn;
static int shroud_is_rim(int cellx, int celly)
{
    if (!g_shroudRimOn || g_shroudGW <= 0 || g_shroudGH <= 0) return 0;
    return cellx <= g_shroudGX || cellx >= g_shroudGX + g_shroudGW - 1
        || celly <= g_shroudGY || celly >= g_shroudGY + g_shroudGH - 1;
}
int shroud_state_at(int cellx, int celly);

/* The one question the object passes ask. */
/* THE EDITOR SEES EVERYTHING. A mission opens with most of its map shrouded, which is
   the point in play and useless in an editor: you cannot place a building on ground you
   cannot see, and the black is not a mistake anyone would recognise as shroud. The
   projection is left alone -- only whether it HIDES is overridden -- so pressing Play
   restores the mission's real fog exactly. */
extern int g_shroudEditorOff;

/* AND THE SAME OVERRIDE FOR A PLAYER WHO IS NO LONGER PLAYING. A match that has been
   decided shows everybody the whole map for a moment before the banner, and a player who
   surrendered or was defeated keeps seeing it, so they can watch the rest of the game out
   rather than stare at a black rectangle.
   
   PRESENTATION ONLY, and that is load bearing in a match: the engine dumps every object
   regardless of visibility, this renderer culls at draw time, and the desync hash is
   taken over that dump. Revealing the map therefore cannot part two worlds. The ENGINE's
   own unshroud (DEBUG_REQUEST_UNSHROUD) would, which is why it is not used here.
   
   Separate from g_shroudOn on purpose: that one also stops the per-tick snapshot being
   fetched, which is wrong for a spectator, whose world keeps moving underneath the
   override and must stay fresh. */
extern int g_shroudRevealed;

static void shroud_reveal(int on);

/* The blanket is drawn for the rim alone when the shroud proper is not in play. */
static int shroud_rim_only(void)
{
    return !g_shroudOn || !g_shroudValid || g_shroudRevealed;
}

static int shroud_shadow_at(int cellx, int celly)
{
    if (!g_shroudOn || !g_shroudValid || g_shroudEditorOff || g_shroudRevealed
        || shroud_is_rim(cellx, celly)) return -1;
    const int gx = cellx - g_shroudGX, gy = celly - g_shroudGY;
    if (gx < 0 || gx >= g_shroudGW || gy < 0 || gy >= g_shroudGH) return -1;
    return (int)g_shroudShadow[gy * g_shroudGW + gx];
}

static int shroud_cell_hidden(int cellx, int celly)
{
    if (g_shroudEditorOff) return 0;
    if (shroud_is_rim(cellx, celly)) return 1;      /* before the reveal: never lifted */
    if (g_shroudRevealed) return 0;
    return shroud_state_at(cellx, celly) == SHROUD_HIDDEN;
}

/* The corner coverage field is cached, so a reveal that only flipped the flag would show
   the old soft edges for one more frame. Dirty it here and the next frame rebuilds. */
static void shroud_reveal(int on)
{
    const int want = on ? 1 : 0;
    if (g_shroudRevealed == want) return;
    g_shroudRevealed = want;
    g_shroudCornersDirty = 1;
}

void shroud_test_darken(void);

void shroud_counts(int* hidden, int* dark, int* clear);

/* How dark a mapped-but-unseen cell goes. The DOS original used translucency table
   entries for this job; a flat alpha is the GL 1.1 equivalent. */
static int shroud_fow_enhanced(void) { return fx_mode_of(&g_fx)==FX_MODE_ENHANCED; }
static float shroud_dark_alpha(void) { return shroud_fow_enhanced()?g_fx.fow_darkness:0.45f; }
#define SHROUD_DARK_ALPHA (shroud_dark_alpha())
extern int g_shroudMaskPass;
static void shroud_colour(float a) {
    const float c=g_shroudMaskPass?1.0f:0.0f;
    glColor4f(c,c,c,a);
}
/* Quad heights: terrain is y=0, water -0.015, selection brackets 0.09. The shroud sits
   between ground and brackets, dark slightly under black so coincident edges cannot
   z-fight. */
#define SHROUD_DARK_Y  0.045f
#define SHROUD_BLACK_Y 0.050f

/* ASSEMBLY ADDITION (terrain x shroud): the blanket rides the PK9 heightfield.
   Drawn flat above lowered ground, the old y = 0 quads let the player see UNDER
   the shroud from a pitched camera (a bright band of hidden terrain at the screen
   edge). The host sets this to its terrain sampler; NULL keeps the flat plane. */
extern float (*g_shroudGroundY)(float wx, float wz);
static float shroud_gy(float wx, float wz)
{
    return g_shroudGroundY ? g_shroudGroundY(wx, wz) : 0.0f;
}

void shroud_draw(int x0, int y0, int x1, int y1, shroud_cellshown_fn shown);

/* ---------------------------------------------------------------------------------- *
 *  Soft shroud (the N64 look)
 *
 *  The console does not draw per-cell black squares. Read out of the EU ROM
 *  (resident segment, RAM = ROM - 0x1000 + 0x80000400):
 *
 *    - draw_shroud_cell at ROM 0x4ACC4 (RAM 0x8004A0C4) takes (shapeIndex, cellX,
 *      cellY, ...), looks the shape up in a 16-byte-entry table at RAM 0x80099A38
 *      and skips the cell when entry+0xC (the art pointer) is null: per-cell EDGE
 *      SHAPE frames, the console's descendant of the DOS SHADOW.SHP frame set.
 *    - When the global at 0x80097A04 is set it reads a per-cell coverage byte via
 *      0x801F7B48(cx,cy) and stores alpha = ~byte & 0xFF into the node through the
 *      helper at RAM 0x80055FFC (ROM 0x56BFC), which CLAMPS TO 0xC8: the blended
 *      shroud sprite never exceeds 200/255 = 0.784 opacity. A CONTINUOUS alpha,
 *      not a bit.
 *    - The node scale is set to 0.25f (lui $a1,0x3e80 at ROM 0x4ADD0): the blob art
 *      is drawn scaled down through the RDP's bilinear filter, which is where the
 *      feathered gradient comes from.
 *    - The path then writes G_SETOTHERMODE_L words 0x00504240 / 0x00552230 into the
 *      display list (ROM 0x4AE08..0x4AE38): FORCE_BL | IM_RD render modes, i.e. a
 *      translucent blend over the framebuffer, depth-compared.
 *
 *  GL 1.1 translation: the RDP's "filtered blob sprite" becomes a VERTEX-FADED mesh.
 *  Each cell corner carries alpha = average of the four adjacent cells' opacity
 *  (HIDDEN 1.0, DARK 0.45, CLEAR 0.0; off-grid counts HIDDEN), the cell centre
 *  carries the cell's own opacity, and each boundary cell is drawn as a 4-triangle
 *  fan so Gouraud interpolation produces the gradient. Cells whose centre and all
 *  four corners are fully opaque are drawn as plain UNBLENDED black quads (the deep
 *  black interior; also the cheap path, no blending for the bulk of the map).
 *  No shaders, no textures, no extensions: glColor4f per vertex and one blend pass.
 * ---------------------------------------------------------------------------------- */

extern int g_shroudSoft;   /* 1 = soft (N64 look), 0 = hard per-cell squares */

/* Feather ceiling: the ROM's own number. The alpha helper at ROM 0x56BFC clamps the
   edge-cell blob to 0xC8 (200/255), so on the console the feather band keeps a faint
   ~22% terrain glimmer; the separate opaque pass owns the interior. The vertex fade
   applies the clamp PER VERTEX below: the centre and every corner not fully inside
   the shroud are held at the ceiling, while fully-interior corners stay 1.0, so the
   fan's shared edge with an opaque core quad interpolates 1.0 -> 1.0 and the glimmer
   saturates exactly at the core boundary. That is the ROM's ceiling without the step
   a blanket clamp would cut at that edge (r031 verifier minor: v0.3.0 shipped 1.0f
   here and faded fully to black, losing the glimmer). */
#define SHROUD_SOFT_MAXA 0.784f
#define SHROUD_SOFT_OPAQ 0.9999f   /* >= this counts as fully interior */

static float shroud_fire_alpha(int cellx,int celly) {
    if(!g_shroudOn||!g_shroudValid||g_shroudEditorOff||g_shroudRevealed)return 0.0f;
    const int x=cellx-g_shroudGX,y=celly-g_shroudGY;
    return x>=0&&y>=0&&x<g_shroudGW&&y<g_shroudGH?g_shroudFireAlpha[(size_t)y*g_shroudGW+x]:0.0f;
}
float shroud_opacity(int cellx, int celly);

/* Corner (x,y) sits between cells (x-1,y-1) (x,y-1) (x-1,y) (x,y): the classic
   vertex-faded fog average. (packW+1) x (packH+1) corners cover the whole pack grid;
   the buffer holds the 129x129 ceiling and the live dims stride it (see
   shroud_set_world_grid at the top of this file). */
extern float g_shroudCornerA[SHROUD_CORN_MAX * SHROUD_CORN_MAX];

/* The opacity of every cell a corner reads, cells -1 .. CornW-1 by -1 .. CornH-1, row
   by row at a stride of CornW+1. The field is a function of this grid and nothing else,
   so the grid is what says whether the field moved. */
extern std::vector<float> g_shroudOpac;
extern int g_shroudOpacW, g_shroudOpacH;
static void shroud_opacity_grid(std::vector<float>& op, int ow, int oh)
{
    op.resize((size_t)ow * oh);
    for (int y = -1; y < oh - 1; y++)
        for (int x = -1; x < ow - 1; x++)
            op[(size_t)(y + 1) * ow + (x + 1)] = shroud_opacity(x, y);
}

void shroud_build_corners(void);

/* The corner field depends on which MODE built it (the shroud proper, or the rim
   alone), and the mode can change between frames without anyone dirtying the cache:
   --noshroud at boot, a reveal at match end, the rim verb in a script. */
extern int g_shroudCornersMode;
void shroud_corners_sync(void);

static float shroud_corner_a(int x, int y)
{
    if (x < 0) x = 0; else if (x >= g_shroudCornW) x = g_shroudCornW - 1;
    if (y < 0) y = 0; else if (y >= g_shroudCornH) y = g_shroudCornH - 1;
    return g_shroudCornerA[y * g_shroudCornW + x];
}

void shroud_cache_check_field(void);

/* Continuous Enhanced edge. Shared by the blanket and final fog mask. Four-by-four
   tessellation removes the centre-fan ridges; endpoints stay exactly clear/black. */
static float shroud_fow_curve(float a) {
    if(!shroud_fow_enhanced() || a<=0.0f || a>=1.0f)return a;
    return powf(a, g_fx.fow_falloff);
}
static float shroud_fow_at(float wx,float wz) {
    const int x=(int)floorf(wx), y=(int)floorf(wz);
    const float u=wx-x,v=wz-y;
    const float a=(shroud_corner_a(x,y)*(1-u)+shroud_corner_a(x+1,y)*u)*(1-v)
                 +(shroud_corner_a(x,y+1)*(1-u)+shroud_corner_a(x+1,y+1)*u)*v;
    return shroud_fow_curve(a);
}

/* 0 reproduces the older draw, in which the ground under the shroud was lit as though
   the shroud were not there. Kept as a switch so both can be photographed out of one
   binary and the difference counted in pixels. */
extern int g_shroudTerrainLight;

float shroud_corner_vis(int x, int y);

float shroud_vis_at(float wx, float wz);

/* The console's ENV term, 0..1 instead of 0..255. */
static float shroud_env_at(float wx, float wz)
{
    const float e = 1.0f - shroud_vis_at(wx, wz);
    if (e < 0.0f) return 0.0f;
    return e > SHROUD_SOFT_MAXA ? SHROUD_SOFT_MAXA : e;
}

/* THE SOFT BLANKET, CELL BY CELL. What one cell of the blanket draws depends on the shroud
   around it and the ground under it, and on nothing the camera does: the core quad's four
   corners, or the feather fan's vertices with an alpha each. So a cell is worked out the
   first time a draw needs it after the shroud or the ground last changed, kept, and
   handed over again by every later draw that needs it. A draw takes the cells of the
   camera's box, row by row and column by column, which is the order the blanket always
   drew them in, and a cell off screen is not worked out at all: a frame in which the
   shroud changes costs no more than one blanket cost before anything was kept, and a
   scroll works out only the strip that comes into view. The colour is not kept, because
   it is 0 in the picture and 1 in the fog mask (shroud_colour), the same for every
   vertex of a pass. */
enum { SHROUD_SOFT_CORE = 1, SHROUD_SOFT_FEATHER = 2 };
#define SHROUD_SOFT_CELL_VERTS 96            /* the smooth Enhanced fan, 4 x 4 x 6 */

/* One cell, worked out: the blocks it draws in, the core quad's corners (x y z each),
   and the feather vertices with their alphas. */
struct ShroudSoftCell {
    int blocks, n;
    float core[12];
    float pos[3 * SHROUD_SOFT_CELL_VERTS], a[SHROUD_SOFT_CELL_VERTS];
};
static void shroud_soft_put(float* p, float x, float y, float z)
{
    p[0] = x; p[1] = y; p[2] = z;
}
/* One feather vertex: its alpha, and where it lies. */
static void shroud_soft_feather(ShroudSoftCell& c, float a, float x, float y, float z)
{
    c.a[c.n] = a;
    shroud_soft_put(&c.pos[3 * c.n], x, y, z);
    c.n++;
}
/* One vertex of the continuous Enhanced edge, which the fog mask shares. */
static void shroud_fow_vertex(ShroudSoftCell& c, float x, float y)
{
    shroud_soft_feather(c, shroud_fow_at(x, y), x, SHROUD_BLACK_Y + shroud_gy(x, y), y);
}

void shroud_soft_work(ShroudSoftCell& c, int x, int y, shroud_cellshown_fn ring);

/* The kept cells of one cell range. A cell's stamp says which epoch worked it out; a new
   epoch (the shroud, the ground or the range moved) leaves every cell to be worked out
   again on its next draw. The vertices go into three pools in the order cells are
   worked out, which is not the order they are drawn in: each cell knows where its own
   are. */
struct ShroudSoftCells {
    int x0, y0, w, h;
    unsigned epoch;
    std::vector<unsigned> stamp;
    std::vector<unsigned char> blocks;
    std::vector<unsigned> core;              /* the first float of its quad in corePos */
    std::vector<unsigned> first;             /* its first feather vertex */
    std::vector<unsigned short> n;           /* and how many it has */
    std::vector<float> corePos, featherPos, featherA;
};
extern ShroudSoftCells g_shroudSoftCells;

void shroud_soft_forget(ShroudSoftCells& t, int x0, int y0, int x1, int y1);

size_t shroud_soft_at(ShroudSoftCells& t, int x, int y, shroud_cellshown_fn ring);

void shroud_soft_replay(ShroudSoftCells& t, int vx0, int vy0, int vx1, int vy1,
                               shroud_cellshown_fn ring);

void shroud_soft_check(ShroudSoftCells& t, int x0, int y0, int x1, int y1,
                              int vx0, int vy0, int vx1, int vy1,
                              shroud_cellshown_fn ring, shroud_cellshown_fn inview);

void shroud_draw_soft(int x0, int y0, int x1, int y1, shroud_cellshown_fn ring,
                             shroud_viewrect_fn viewrect, shroud_cellshown_fn inview,
                             const unsigned* hostKey, int nHostKey);

/* ---------------------------------------------------------------------------------- *
 *  Health bars
 * ---------------------------------------------------------------------------------- */

extern int g_hbOn;

/* THE SHOW RULE IS A RUNTIME MODE, and the three positions are the only ones the two
   originals between them define:
       HB_MODE_OFF          nothing carries a bar, whatever is selected
       HB_MODE_SELECTED     selected only -- the vanilla DOS default (special.h:75
                            HB_SELECTED)
       HB_MODE_DAMAGED_TOO  selected OR below full health -- the remaster's HB_DAMAGED
       HB_MODE_ALWAYS       everything on screen, asked for by players (an enemy's pip
                            row stays hidden: hb_pips_wanted)
   It was a compile-time 0/1, so neither the strict default nor an off position was
   reachable from inside the game, which is what both of the reports against this rule
   come down to. The third position keeps the name HB_MODE_DAMAGED_TOO so that the
   references to it elsewhere in the tree still resolve to the thing they describe.

   IT IS NOT THE CARTRIDGE'S RULE, and that is registered rather than implied. The
   console shows a bar on every ALLIED object whether or not it is damaged, and this
   renderer is handed no ally relation to test: Is_Ally reads a per-house bitfield
   (house.cpp:2068) and the object export carries only the owning house's name, which
   answers "is this mine" and not "is this allied", so the ally arm of the console's
   rule cannot be reproduced without widening the export.

   OFF REACHES THE PIP ROW TOO, because both strips ask this one function. That coupling
   is deliberate: a pip row hovering beside no health bar
   reads as a bug. --nohb is the older switch and still gates the health bars alone. */
enum { HB_MODE_OFF = 0, HB_MODE_SELECTED = 1, HB_MODE_DAMAGED_TOO = 2, HB_MODE_ALWAYS = 3 };

/* ONE READ OF THE DIAL, and it clamps. Every supported path into g_fx.hb_mode already
   bounds it -- the panel slider, the gfx script verb and the cfg loader all go through
   fx_quant against the row's own 0..3 -- so the clamp is for a value that arrives some
   other way, where falling off the end of the range must not silently mean "draw none".
   g_fx comes from fx_state.h, which the one translation unit that includes this header
   includes well above it; shatter_mod.h reaches it the same way. */
static int hb_show_mode(void)
{
    float m = g_fx.hb_mode;
    if (m < (float)HB_MODE_OFF)         m = (float)HB_MODE_OFF;
    if (m > (float)HB_MODE_ALWAYS)      m = (float)HB_MODE_ALWAYS;
    return (int)(m + 0.5f);
}

/* Cardinal_To_Fixed(MaxStrength, Strength): common/misc.cpp:18. 0x100 = full health.
   The 0xFFFF degenerate (base 0) matches the engine and falls into "green". */
static unsigned hb_ratio256(int strength, int maxstrength)
{
    if (maxstrength <= 0)
        return 0xFFFFu;
    return ((unsigned)strength << 8) / (unsigned)maxstrength;
}

int hb_fill_px(int interior, unsigned ratio);

void hb_colour(unsigned ratio, float* r, float* g, float* b);

int hb_should_show(int strength, int maxstrength, int selected);

void hb_draw_one(float cx, float top, float w, float scale, int strength, int maxstrength);

#endif /* SHROUD_MOD_H */
