/* eyes_ground.cpp -- shroud, seams, grass mask and ground materials.
   One part of the game view; eyes_internal.h declares what the parts share. */
#include "eyes_internal.h"

/* ---------- shroud_mod.h ---------- */

int g_shroudOn = 1;
int g_shroudGX = 0, g_shroudGY = 0, g_shroudGW = 0, g_shroudGH = 0;
int g_shroudValid = 0;
int g_shroudCornersDirty = 1;
int g_shroudWhined = 0;
int g_shroudCacheMode = -1;

int shroud_cache_mode(void)
{
    if (g_shroudCacheMode < 0) {
        const char* e = getenv("OPENCNC3D_SHROUD_CACHE");
        g_shroudCacheMode = (e && !strcmp(e, "verify")) ? 2 : (e && !strcmp(e, "0")) ? 0 : 1;
        if (g_shroudCacheMode != 1)
            printf("SHROUDCACHE|mode|%s\n", g_shroudCacheMode ? "verify" : "off");
    }
    return g_shroudCacheMode;
}

ShroudCacheStats g_shroudCache;
unsigned g_shroudFieldGen = 1;
unsigned char g_shroudCell[C3D_MAP_MAX * C3D_MAP_MAX];
shroud_firestate_fn g_shroudFireState = NULL;
float g_shroudFireAlpha[C3D_MAP_MAX * C3D_MAP_MAX];
signed char g_shroudShadow[C3D_MAP_MAX * C3D_MAP_MAX];
int g_shroudCornW = 65, g_shroudCornH = 65;
int g_shroudClampWhined = 0;

void shroud_set_world_grid(int cornW, int cornH)
{
    /* THE CLAMP SAYS SO NOW, and it used to be the only world-grid gate in the host that
       did not. load_pack refuses a pack whose dims exceed the ceiling and prints why;
       edit_set_world_grid refuses a world the same way and prints why; this one quietly
       took the smaller number and carried on, which on a map larger than the ceiling
       produces a shroud covering part of the board and no statement anywhere that
       anything was dropped.
       It is the SAME ceiling as everything else now (c3d_ceiling.h). Until 27 Aug 2026
       it was a second one: this header is included above the renderer's grid seam and so
       sized itself from the ENGINE's map constant, which meant raising the renderer's
       ceiling moved the rest of the program and left the shroud behind, silently.
       It still clamps rather than refusing, because the storage above is static at the
       ceiling and there is nothing safe to do with a larger grid until it is heap-sized.
       Once, not per call: the setter runs on every pack load and every mission reset. */
    if (cornW > SHROUD_CORN_MAX || cornH > SHROUD_CORN_MAX) {
        if (!g_shroudClampWhined) {
            g_shroudClampWhined = 1;
            fprintf(stderr,
                    "*** shroud: asked for a %dx%d corner grid and this build's storage "
                    "stops at %dx%d, so the shroud will cover only part of this map. The "
                    "shroud's ceiling is the BRAIN's MAP_MAX_CELL_WIDTH, separate from the "
                    "renderer's own C3D_MAP_MAX; both have to move together.\n",
                    cornW, cornH, SHROUD_CORN_MAX, SHROUD_CORN_MAX);
        }
    }
    if (cornW < 2) cornW = 2; else if (cornW > SHROUD_CORN_MAX) cornW = SHROUD_CORN_MAX;
    if (cornH < 2) cornH = 2; else if (cornH > SHROUD_CORN_MAX) cornH = SHROUD_CORN_MAX;
    g_shroudCornW = cornW;
    g_shroudCornH = cornH;
    g_shroudCornersDirty = 1;          /* the field's shape changed with its stride */
}

unsigned char g_shroudBuf[sizeof(CNCShroudStruct)
                                 + C3D_MAP_MAX * C3D_MAP_MAX
                                       * sizeof(CNCShroudEntryStruct)
                                 + 256];

/* The shroud grid is the STATIC MAP rect, verbatim: pass CNCMapDataStruct's
   MapCellX/Y/Width/Height (NOT the Original* fields). Call once after
   GAME_STATE_STATIC_MAP is read; the rect never changes mid-scenario. */
void shroud_init(int mapX, int mapY, int mapW, int mapH)
{
    g_shroudGX = mapX;
    g_shroudGY = mapY;
    g_shroudGW = mapW;
    g_shroudGH = mapH;
    g_shroudValid = 0;
    g_shroudCornersDirty = 1;          /* the rim moved with the rect */
}

/* Undo shroud_init. The shroud owns no GL objects and no heap, only the snapshot
   grid and the "already whined" latch, so leaving a game and entering another has
   to clear both or mission two starts explored and stays silent about a grid
   mismatch it already reported for mission one. */
void shroud_free(void)
{
    g_shroudGX = g_shroudGY = g_shroudGW = g_shroudGH = 0;
    g_shroudValid = 0;
    g_shroudWhined = 0;
    memset(g_shroudCell, 0, sizeof(g_shroudCell));
    memset(g_shroudFireAlpha,0,sizeof g_shroudFireAlpha);g_shroudFireFading.clear();
    memset(g_shroudShadow, -1, sizeof(g_shroudShadow));
    g_shroudCornersDirty = 1;          /* no rect, no rim, no snapshot */
}

/* Pull GAME_STATE_SHROUD and reduce each entry to a SHROUD_* byte. Player id 0 is
   correct in single player: Set_Player_Context ignores it for GAME_NORMAL
   (dllinterface.cpp:783 path). Returns 1 on a good snapshot. */
int shroud_fetch(shroud_getstate_fn getstate)
{
    const CNCShroudStruct* sh;
    int i, n;

    if (!getstate || g_shroudGW <= 0)
        return 0;
    if (!getstate(GAME_STATE_SHROUD, 0, g_shroudBuf, (unsigned int)sizeof(g_shroudBuf)))
        return 0;

    sh = (const CNCShroudStruct*)g_shroudBuf;
    n = g_shroudGW * g_shroudGH;
    if (sh->Count != n) {
        if (!g_shroudWhined) {
            fprintf(stderr,
                    "SHROUD: DLL exported %d entries, expected %dx%d=%d "
                    "-- grid arithmetic out of step with Get_Shroud_State, "
                    "shroud stays OFF\n",
                    sh->Count, g_shroudGW, g_shroudGH, n);
            g_shroudWhined = 1;
        }
        g_shroudValid = 0;
        return 0;
    }
    /* The corner field is marked for a rebuild only when a cell's state really moved, or
       when the snapshot becomes valid: most ticks hand back the same shroud. The partial
       fog frames are read by the Classic view directly and are not part of the field. */
    int changed = !g_shroudValid || shroud_cache_mode() == 0;
    g_shroudFireNext.resize(n);std::fill(g_shroudFireNext.begin(),g_shroudFireNext.end(),0.0f);
    g_shroudFireFading.clear();
    const int fireCount=g_shroudFireState?g_shroudFireState(NULL,0):0;
    if(fireCount>0&&fireCount<=C3D_MAP_MAX*C3D_MAP_MAX) {
        g_shroudFireRows.resize((size_t)fireCount*4);
        const int got=g_shroudFireState(g_shroudFireRows.data(),fireCount);
        if(got==fireCount)for(int fi=0;fi<fireCount;fi++) {
            const int *row=&g_shroudFireRows[(size_t)fi*4];
            const int x=row[0]-g_shroudGX,y=row[1]-g_shroudGY;
            if(x<0||y<0||x>=g_shroudGW||y>=g_shroudGH||row[2]<1||row[2]>=15)continue;
            const float target=row[3]==SHROUD_HIDDEN?1.0f:shroud_dark_alpha();
            g_shroudFireNext[(size_t)y*g_shroudGW+x]=target*(15-row[2])/15.0f;
            g_shroudFireFading.push_back(row[0]);g_shroudFireFading.push_back(row[1]);
        }
    }

    for (i = 0; i < n; i++) {
        /* ASSEMBLY CHANGE (cursors x shroud reconciliation, measured on SCG01EB):
           the engine reports edge-of-reveal cells as IsVisible=1 IsMapped=0 with a
           partial ShadowIndex, and its own click path treats them as attackable
           ground (the cursors module proved an attack order into such a cell sets
           TarCom). The original classification here (!IsMapped -> HIDDEN) painted
           that ring opaque black and culled objects the engine considers visible,
           so the cursor promised an attack the renderer refused to show. Now
           IsVisible decides black-and-cull, and any half-known cell (visible
           edge ring, or classic mapped-but-unseen fog if a future brain exports
           it) takes the blended DARK pass. Deep shroud is unchanged. NOTE: if fog
           (IsMapped && !IsVisible) ever becomes reachable, units standing there
           will need a cull bit DARK cannot carry today. */
        const CNCShroudEntryStruct* e = &sh->Entries[i];
        const unsigned char state = (unsigned char)(e->IsVisible
                                              ? (e->IsMapped ? SHROUD_CLEAR
                                                             : SHROUD_DARK)
                                              : (e->IsMapped ? SHROUD_DARK
                                                             : SHROUD_HIDDEN));
        g_shroudShadow[i] = (signed char)e->ShadowIndex;
        if(g_shroudFireAlpha[i]!=g_shroudFireNext[i])changed=1;
        g_shroudFireAlpha[i]=g_shroudFireNext[i];
        if (g_shroudCell[i] != state) changed = 1;
        g_shroudCell[i] = state;
    }
    g_shroudValid = 1;
    if (changed) g_shroudCornersDirty = 1;
    return 1;
}

int g_shroudRimOn = 1;

int shroud_state_at(int cellx, int celly)
{
    int gx, gy;
    if (shroud_is_rim(cellx, celly))
        return SHROUD_HIDDEN;
    if (!g_shroudOn || !g_shroudValid)
        return SHROUD_CLEAR;
    gx = cellx - g_shroudGX;
    gy = celly - g_shroudGY;
    if (gx < 0 || gx >= g_shroudGW || gy < 0 || gy >= g_shroudGH)
        return SHROUD_HIDDEN;
    return (int)g_shroudCell[gy * g_shroudGW + gx];
}

int g_shroudEditorOff = 0;
int g_shroudRevealed = 0;

/* SYNTHETIC TEST ONLY: reclassify every CLEAR cell of the local snapshot as DARK so
   the blended pass can be photographed. Tiberian Dawn itself can never produce a
   mapped-but-unseen cell: DisplayClass::Map_Cell (display.cpp:1851) sets Mapped and
   Visible together, always, and only the DARKNESS crate clears them, together again
   (cell.cpp:2160). This mutates the local PROJECTION for one frame, never the engine;
   the next shroud_fetch overwrites it. */
void shroud_test_darken(void)
{
    int i, n = g_shroudGW * g_shroudGH;
    if (!g_shroudValid)
        return;
    for (i = 0; i < n; i++)
        if (g_shroudCell[i] == SHROUD_CLEAR)
            g_shroudCell[i] = SHROUD_DARK;
    g_shroudCornersDirty = 1;
}

/* Totals for scripts and harnesses: measured evidence, not an impression. */
void shroud_counts(int* hidden, int* dark, int* clear)
{
    int i, n = g_shroudGW * g_shroudGH;
    *hidden = *dark = *clear = 0;
    if (!g_shroudValid)
        return;
    for (i = 0; i < n; i++) {
        if (g_shroudCell[i] == SHROUD_HIDDEN)
            (*hidden)++;
        else if (g_shroudCell[i] == SHROUD_DARK)
            (*dark)++;
        else
            (*clear)++;
    }
}

int g_shroudMaskPass=0;
float (*g_shroudGroundY)(float wx, float wz) = 0;

/* Draw both shroud passes over cell range [x0,x1) x [y0,y1) (caller passes its drawn
   terrain range, i.e. map rect + margin). `shown` is the renderer's own view-clip test,
   NULL means draw every cell in range.

   GL contract: called inside the 3D scene AFTER every object pass. Leaves blend and
   texture state off, depth mask on, exactly as draw_frame's later passes expect.
   Depth test stays ON so explored-side buildings nearer the camera keep occluding the
   shroud behind them; depth WRITE is off so these quads never mask later overlays. */
void shroud_draw(int x0, int y0, int x1, int y1, shroud_cellshown_fn shown)
{
    int x, y, s;

    if (!g_shroudRimOn && (!g_shroudOn || !g_shroudValid))
        return;                       /* the rim alone still draws, see shroud_is_rim */

    /* The same one-cell overhang the soft path takes. G17 compares these two paths
       against each other, so they have to agree on the range or the gate measures the
       difference between two clip rectangles instead of the seal it is meant to test. */
    if (x0 < -1) x0 = -1;
    if (y0 < -1) y0 = -1;
    if (x1 > g_shroudCornW) x1 = g_shroudCornW;   /* world cells + the one-cell ring */
    if (y1 > g_shroudCornH) y1 = g_shroudCornH;

    glDisable(GL_TEXTURE_2D);
    glDisable(GL_ALPHA_TEST);
    glDepthMask(GL_FALSE);

    /* Written through an OverlayArrays (overlay_arrays.h): immediate mode by default,
       or with the overlay_arrays dial one array draw a pass. Both passes are one flat
       colour each, set before the pass, so the batch carries positions only. */
    static OverlayArrays quads;
    quads.reset(false, false);

    /* Pass 1: darkened (blended) */
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    shroud_colour(SHROUD_DARK_ALPHA);
    quads.begin(GL_QUADS);
    for (y = y0; y < y1; y++) {
        for (x = x0; x < x1; x++) {
            if (shroud_state_at(x, y) != SHROUD_DARK)
                continue;
            if (shown && !shown(x, y))
                continue;
            quads.vertex((float)x, SHROUD_DARK_Y + shroud_gy((float)x, (float)y), (float)y);
            quads.vertex((float)x + 1.0f, SHROUD_DARK_Y + shroud_gy((float)x + 1.0f, (float)y), (float)y);
            quads.vertex((float)x + 1.0f, SHROUD_DARK_Y + shroud_gy((float)x + 1.0f, (float)y + 1.0f), (float)y + 1.0f);
            quads.vertex((float)x, SHROUD_DARK_Y + shroud_gy((float)x, (float)y + 1.0f), (float)y + 1.0f);
        }
    }
    quads.end();
    quads.flush();
    glDisable(GL_BLEND);

    /* Pass 2: unexplored (opaque black) */
    shroud_colour(1.0f);
    quads.begin(GL_QUADS);
    for (y = y0; y < y1; y++) {
        for (x = x0; x < x1; x++) {
            s = shroud_state_at(x, y);
            if (s != SHROUD_HIDDEN)
                continue;
            if (shown && !shown(x, y))
                continue;
            quads.vertex((float)x, SHROUD_BLACK_Y + shroud_gy((float)x, (float)y), (float)y);
            quads.vertex((float)x + 1.0f, SHROUD_BLACK_Y + shroud_gy((float)x + 1.0f, (float)y), (float)y);
            quads.vertex((float)x + 1.0f, SHROUD_BLACK_Y + shroud_gy((float)x + 1.0f, (float)y + 1.0f), (float)y + 1.0f);
            quads.vertex((float)x, SHROUD_BLACK_Y + shroud_gy((float)x, (float)y + 1.0f), (float)y + 1.0f);
        }
    }
    quads.end();
    quads.flush();

    glDepthMask(GL_TRUE);
}

int g_shroudSoft = 1;

float shroud_opacity(int cellx, int celly)
{
    if (shroud_is_rim(cellx, celly)) return 1.0f;
    if (g_shroudRevealed) return 0.0f;             /* rim-only: the rest is open */
    switch (shroud_state_at(cellx, celly)) {
        case SHROUD_HIDDEN: return 1.0f;
        case SHROUD_DARK:   return std::max(SHROUD_DARK_ALPHA,shroud_fire_alpha(cellx,celly));
        default:            return shroud_fire_alpha(cellx,celly);
    }
}

float g_shroudCornerA[SHROUD_CORN_MAX * SHROUD_CORN_MAX];
int g_shroudOpacW = 0, g_shroudOpacH = 0;

void shroud_build_corners(void)
{
    int x, y;
    g_shroudCornersDirty = 0;
    if (shroud_cache_mode() == 0) {
        for (y = 0; y < g_shroudCornH; y++)
            for (x = 0; x < g_shroudCornW; x++)
                g_shroudCornerA[y * g_shroudCornW + x] =
                    0.25f * (shroud_opacity(x - 1, y - 1) + shroud_opacity(x, y - 1) +
                             shroud_opacity(x - 1, y)     + shroud_opacity(x, y));
        g_shroudFieldGen++;
        g_shroudCache.fieldBuilt++;
        return;
    }
    /* Each cell's opacity once instead of four times, then the same four-term average
       summed in the same order, which gives the same bits. Nothing moves, and the
       generation stays, when the grid is the one the field was last built from. */
    const int ow = g_shroudCornW + 1, oh = g_shroudCornH + 1;
    static std::vector<float> op;
    shroud_opacity_grid(op, ow, oh);
    if (ow == g_shroudOpacW && oh == g_shroudOpacH
        && !memcmp(op.data(), g_shroudOpac.data(), op.size() * sizeof(float))) {
        g_shroudCache.fieldKept++;
        return;
    }
    g_shroudOpac.swap(op);
    g_shroudOpacW = ow;
    g_shroudOpacH = oh;
    const float* o = g_shroudOpac.data();
    for (y = 0; y < g_shroudCornH; y++)
        for (x = 0; x < g_shroudCornW; x++)
            g_shroudCornerA[y * g_shroudCornW + x] =
                0.25f * (o[y * ow + x]       + o[y * ow + x + 1] +
                         o[(y + 1) * ow + x] + o[(y + 1) * ow + x + 1]);
    g_shroudFieldGen++;
    g_shroudCache.fieldBuilt++;
}

int g_shroudCornersMode = -1;

void shroud_corners_sync(void)
{
    const int mode = (g_shroudRimOn << 2) | (shroud_rim_only() << 1) | (g_shroudRevealed ? 1 : 0);
    static float lastDark=-1.0f;
    if (g_shroudCornersDirty || mode != g_shroudCornersMode || lastDark!=SHROUD_DARK_ALPHA) {
        lastDark=SHROUD_DARK_ALPHA;
        shroud_build_corners();
        g_shroudCornersMode = mode;
    }
}

/* Verify, once a frame: the field worked out again from the live shroud, the way the
   per-frame build made it, against the kept one. This is also the check that every
   writer of the shroud still marks the field for a rebuild. */
void shroud_cache_check_field(void)
{
    if (shroud_cache_mode() != 2) return;
    shroud_corners_sync();
    g_shroudCache.checks++;
    long bad = 0;
    for (int y = 0; y < g_shroudCornH; y++)
        for (int x = 0; x < g_shroudCornW; x++) {
            const float a = 0.25f * (shroud_opacity(x - 1, y - 1) + shroud_opacity(x, y - 1) +
                                     shroud_opacity(x - 1, y)     + shroud_opacity(x, y));
            if (memcmp(&a, &g_shroudCornerA[y * g_shroudCornW + x], sizeof a)) bad++;
        }
    static std::vector<float> op;
    shroud_opacity_grid(op, g_shroudCornW + 1, g_shroudCornH + 1);
    if (g_shroudOpacW != g_shroudCornW + 1 || g_shroudOpacH != g_shroudCornH + 1
        || memcmp(op.data(), g_shroudOpac.data(), op.size() * sizeof(float)))
        bad++;
    if (bad) shroud_cache_mismatch("field", bad);
}

int g_shroudTerrainLight = 1;

/* THE CONSOLE'S SHROUD BYTE FOR ONE TERRAIN CORNER, as a fraction of full light.

   gterrain.c's colour pass writes each corner's vertex alpha as shade * shroudByte / 255
   (ROM 0x1965C0..0x1965E4), indexing the shroud with the SAME corner index it uses for
   the heightmap. On the console, therefore, ground under the shroud is DRAWN DARK, and
   the translucent shroud sprite over it lies on ground that is already dim.

   Our shroud is a separate blanket layer, and until this existed the byte was simply
   left at 255: the ground under the blanket was drawn at full light and the blanket's
   own translucency alone decided how much of it reached the player. That is a lot of
   ground. A mapped-but-unseen cell is covered at SHROUD_DARK_ALPHA, which leaves 55% of
   fully lit terrain showing; the feather band is capped at SHROUD_SOFT_MAXA, which
   leaves 21.6% showing along the entire reveal perimeter. Measured on the first GDI
   mission at 1280x720, 105101 pixels of lit ground were still lit through the shroud.

   The byte returned here is one minus the same per-corner coverage the blanket's own
   vertex fade uses. Sharing the one array is what keeps the two layers agreeing corner
   by corner instead of drifting apart across the feather band.

   SOFT PATH ONLY, and that is not a preference. The coverage array is the SOFT
   blanket's four-cell corner average; the hard path draws one flat square per DARK or
   HIDDEN cell and has no per-corner term at all. Applied under the hard path this
   returned half light on two corners of a fully explored cell whose neighbour merely
   happened to be unseen, with no blanket anywhere over it to explain the dimming, so
   ground the player had already uncovered went dark for no visible reason. */
float shroud_corner_vis(int x, int y)
{
    /* THE EDITOR SEES EVERYTHING -- and this is the half that was missed.
       g_shroudEditorOff already stopped the blanket being drawn, but the terrain's
       vertex colour is multiplied by THIS per corner, so unexplored ground was still
       drawn pure black. On a shipped mission that only darkened the far corners and
       read as "outside the map"; on a new blank map it made almost the whole world
       black and looked like the terrain had failed to draw at all. */
    if (g_shroudEditorOff)
        return 1.0f;
    if (!g_shroudTerrainLight || !g_shroudSoft)
        return 1.0f;
    /* With the shroud proper out of play the field still carries the rim, so the
       ground under the rim goes dark with its blanket rather than glowing beneath it. */
    if (!g_shroudRimOn && (!g_shroudOn || !g_shroudValid || g_shroudRevealed))
        return 1.0f;
    shroud_corners_sync();
    return 1.0f - shroud_fow_curve(shroud_corner_a(x, y));
}

/* ---- the shroud on WORLD OBJECTS, not just on the ground -------------------------
   the project owner: "if a tree is half covered in shroud, the covered side will be covered in
   shadow, while the visible part will be lit up."

   Our build had NO shroud term on objects at all: visible() culled on the object's
   CENTRE cell and draw_mesh emitted the baked vertex colour untouched, so an object
   popped from full brightness to gone at a cell boundary.

   The cartridge samples a CONTINUOUS visibility and subtracts it from the object's
   lighting inside the RDP combiner. Shroud_Vis_At (RAM 0x801F7B48 / ROM 0x199938) is a
   BILINEAR interpolation over the same four per-corner bytes the terrain shroud uses --
   literally the same data, which is why the console's objects and ground never disagree.
   The object dispatcher (RAM 0x8004BF80) calls it once per object at eight sites and
   does:
       v = Shroud_Vis_At(x, y) & 0xFF
       if (v == 0) { discard the node; }            <- not drawn at all
       set_node_env(node, (255 - v) & 0xFF)         <- RAM 0x80055FFC
   and that setter CLAMPS the darkening at 0xC8 = 200/255, which is the same ceiling
   SHROUD_SOFT_MAXA already carries. The combiner then computes (SHADE - ENV) * TEXEL0,
   which is exactly our GL_MODULATE against a per-vertex colour with env subtracted. */
float shroud_vis_at(float wx, float wz)
{
    if (g_shroudEditorOff)                        /* see shroud_corner_vis */
        return 1.0f;
    if (!g_shroudRimOn && (!g_shroudOn || !g_shroudValid || g_shroudRevealed))
        return 1.0f;
    shroud_corners_sync();
    const int cx = (int)floorf(wx), cz = (int)floorf(wz);
    if(shroud_fow_enhanced() && g_fx.fow_smooth)return 1.0f-shroud_fow_at(wx,wz);
    const float fx = wx - (float)cx, fz = wz - (float)cz;
    const float v00 = 1.0f - shroud_corner_a(cx,     cz);
    const float v10 = 1.0f - shroud_corner_a(cx + 1, cz);
    const float v01 = 1.0f - shroud_corner_a(cx,     cz + 1);
    const float v11 = 1.0f - shroud_corner_a(cx + 1, cz + 1);
    return (v00 * (1.0f - fx) + v10 * fx) * (1.0f - fz)
         + (v01 * (1.0f - fx) + v11 * fx) * fz;
}

/* Works out cell (x, y), which `ring` must admit (NULL admits every cell): the tests and
   the arithmetic of the two blocks the blanket draws, unchanged. */
void shroud_soft_work(ShroudSoftCell& c, int x, int y, shroud_cellshown_fn ring)
{
    c.blocks = 0;
    c.n = 0;

    /* Block 1: the deep black core, unblended. A cell is core when its centre and all
       four corners are fully opaque, i.e. it and every neighbour that touches it
       through a corner is HIDDEN. */
    if (!(shroud_opacity(x, y) < 1.0f) &&
        !(shroud_corner_a(x, y)         < 1.0f ||
          shroud_corner_a(x + 1, y)     < 1.0f ||
          shroud_corner_a(x, y + 1)     < 1.0f ||
          shroud_corner_a(x + 1, y + 1) < 1.0f) &&
        !(ring && !ring(x, y))) {
        /* ALL FOUR corners ride the heightfield. Two of them once did not: the
           west pair was pinned to the absolute plane while the east pair rode
           the ground, so every deep-shroud cell drew as a RAMP, not a lid.
           Uphill the ramp sank under the terrain and let the ground show
           through (black stripes); downhill it floated a whole cell up and
           painted black over sand and water (the shoreline wedges). */
        c.blocks |= SHROUD_SOFT_CORE;
        shroud_soft_put(&c.core[0], (float)x,        SHROUD_BLACK_Y + shroud_gy((float)x, (float)y), (float)y);
        shroud_soft_put(&c.core[3], (float)x + 1.0f, SHROUD_BLACK_Y + shroud_gy((float)x + 1.0f, (float)y), (float)y);
        shroud_soft_put(&c.core[6], (float)x + 1.0f, SHROUD_BLACK_Y + shroud_gy((float)x + 1.0f, (float)y + 1.0f), (float)y + 1.0f);
        shroud_soft_put(&c.core[9], (float)x,        SHROUD_BLACK_Y + shroud_gy((float)x, (float)y + 1.0f), (float)y + 1.0f);
    }

    /* Block 2: the feather ring, one blended pass. Every remaining cell that any
       non-zero alpha touches becomes a 4-triangle fan; the fan (rather than one quad)
       keeps the interpolation symmetric so no diagonal seam shows. */
    float a00, a10, a01, a11, ac, cx, cy;
    a00 = shroud_corner_a(x, y);
    a10 = shroud_corner_a(x + 1, y);
    a01 = shroud_corner_a(x, y + 1);
    a11 = shroud_corner_a(x + 1, y + 1);
    ac  = shroud_opacity(x, y);
    if (ac >= 1.0f && a00 >= 1.0f && a10 >= 1.0f && a01 >= 1.0f && a11 >= 1.0f)
        return;                                 /* the core block already owns it */
    if (a00 <= 0.0f && a10 <= 0.0f && a01 <= 0.0f && a11 <= 0.0f && ac <= 0.0f)
        return;                                 /* fully clear, nothing to draw */
    if (ring && !ring(x, y))
        return;
    c.blocks |= SHROUD_SOFT_FEATHER;
    if(shroud_fow_enhanced() && g_fx.fow_smooth) {
        for(int j=0;j<4;j++)for(int i=0;i<4;i++) {
            const float u0=x+i*0.25f,v0=y+j*0.25f,u1=u0+0.25f,v1=v0+0.25f;
            shroud_fow_vertex(c,u0,v0);shroud_fow_vertex(c,u1,v0);shroud_fow_vertex(c,u1,v1);
            shroud_fow_vertex(c,u0,v0);shroud_fow_vertex(c,u1,v1);shroud_fow_vertex(c,u0,v1);
        }
        return;
    }
    /* ROM 0xC8 ceiling (see SHROUD_SOFT_MAXA), applied per vertex and on the
       SAME test for all five: clamp a value only when it is inside the band,
       which is to say when that vertex is not fully interior. The centre used
       to be clamped unconditionally, which held the centre of a cell that is
       itself completely unexplored at the 0.784 ceiling merely because one of
       its corners touched the reveal edge: 21.6% of the ground under it stayed
       visible in the middle of territory the player has never seen. */
    if (a00 < SHROUD_SOFT_OPAQ && a00 > SHROUD_SOFT_MAXA) a00 = SHROUD_SOFT_MAXA;
    if (a10 < SHROUD_SOFT_OPAQ && a10 > SHROUD_SOFT_MAXA) a10 = SHROUD_SOFT_MAXA;
    if (a01 < SHROUD_SOFT_OPAQ && a01 > SHROUD_SOFT_MAXA) a01 = SHROUD_SOFT_MAXA;
    if (a11 < SHROUD_SOFT_OPAQ && a11 > SHROUD_SOFT_MAXA) a11 = SHROUD_SOFT_MAXA;
    if (ac  < SHROUD_SOFT_OPAQ && ac  > SHROUD_SOFT_MAXA) ac  = SHROUD_SOFT_MAXA;
    cx = (float)x + 0.5f;
    cy = (float)y + 0.5f;

    /* four triangles around the centre vertex */
    shroud_soft_feather(c, ac,  cx, SHROUD_BLACK_Y + shroud_gy(cx, cy), cy);
    shroud_soft_feather(c, a00, (float)x, SHROUD_BLACK_Y + shroud_gy((float)x, (float)y), (float)y);
    shroud_soft_feather(c, a10, (float)x + 1.0f, SHROUD_BLACK_Y + shroud_gy((float)x + 1.0f, (float)y), (float)y);

    shroud_soft_feather(c, ac,  cx, SHROUD_BLACK_Y + shroud_gy(cx, cy), cy);
    shroud_soft_feather(c, a10, (float)x + 1.0f, SHROUD_BLACK_Y + shroud_gy((float)x + 1.0f, (float)y), (float)y);
    shroud_soft_feather(c, a11, (float)x + 1.0f, SHROUD_BLACK_Y + shroud_gy((float)x + 1.0f, (float)y + 1.0f), (float)y + 1.0f);

    shroud_soft_feather(c, ac,  cx, SHROUD_BLACK_Y + shroud_gy(cx, cy), cy);
    shroud_soft_feather(c, a11, (float)x + 1.0f, SHROUD_BLACK_Y + shroud_gy((float)x + 1.0f, (float)y + 1.0f), (float)y + 1.0f);
    shroud_soft_feather(c, a01, (float)x, SHROUD_BLACK_Y + shroud_gy((float)x, (float)y + 1.0f), (float)y + 1.0f);

    shroud_soft_feather(c, ac,  cx, SHROUD_BLACK_Y + shroud_gy(cx, cy), cy);
    shroud_soft_feather(c, a01, (float)x, SHROUD_BLACK_Y + shroud_gy((float)x, (float)y + 1.0f), (float)y + 1.0f);
    shroud_soft_feather(c, a00, (float)x, SHROUD_BLACK_Y + shroud_gy((float)x, (float)y), (float)y);
}

/* Forgets every kept cell, and sizes the table for range [x0,x1) x [y0,y1). */
void shroud_soft_forget(ShroudSoftCells& t, int x0, int y0, int x1, int y1)
{
    const int w = x1 > x0 ? x1 - x0 : 0, h = y1 > y0 ? y1 - y0 : 0;
    if (w != t.w || h != t.h || x0 != t.x0 || y0 != t.y0 || ++t.epoch == 0) {
        const size_t n = (size_t)w * h;
        t.x0 = x0; t.y0 = y0; t.w = w; t.h = h;
        t.stamp.assign(n, 0u);
        t.blocks.resize(n); t.core.resize(n); t.first.resize(n); t.n.resize(n);
        t.epoch = 1;
    }
    t.corePos.clear(); t.featherPos.clear(); t.featherA.clear();
}

/* Cell (x, y) of the table, worked out now if this epoch has not done it yet. */
size_t shroud_soft_at(ShroudSoftCells& t, int x, int y, shroud_cellshown_fn ring)
{
    const size_t i = (size_t)(y - t.y0) * t.w + (size_t)(x - t.x0);
    if (t.stamp[i] == t.epoch)
        return i;
    static ShroudSoftCell c;
    shroud_soft_work(c, x, y, ring);
    t.blocks[i] = (unsigned char)c.blocks;
    if (c.blocks & SHROUD_SOFT_CORE) {
        t.core[i] = (unsigned)t.corePos.size();
        t.corePos.insert(t.corePos.end(), c.core, c.core + 12);
    }
    if (c.blocks & SHROUD_SOFT_FEATHER) {
        t.first[i] = (unsigned)t.featherA.size();
        t.n[i] = (unsigned short)c.n;
        t.featherA.insert(t.featherA.end(), c.a, c.a + c.n);
        t.featherPos.insert(t.featherPos.end(), c.pos, c.pos + 3 * c.n);
    }
    t.stamp[i] = t.epoch;
    g_shroudCache.blanketCells++;
    return i;
}

/* Draws the cells of [vx0,vx1) x [vy0,vy1), the camera's part of the table, working out
   any not yet kept. Written through OverlayArrays (overlay_arrays.h): immediate mode by
   default, or with the overlay_arrays dial one array draw a block. The core is positions
   under one colour, the feather carries a colour per vertex; the calls are the ones the
   blanket made when it worked each vertex out as it drew it, in the same order with the
   same values. */
void shroud_soft_replay(ShroudSoftCells& t, int vx0, int vy0, int vx1, int vy1,
                               shroud_cellshown_fn ring)
{
    int x, y;
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_ALPHA_TEST);
    glDepthMask(GL_FALSE);

    static OverlayArrays core, feather;
    core.reset(false, false);
    feather.reset(true, false);

    glDisable(GL_BLEND);
    shroud_colour(1.0f);
    core.begin(GL_QUADS);
    for (y = vy0; y < vy1; y++)
        for (x = vx0; x < vx1; x++) {
            const size_t i = shroud_soft_at(t, x, y, ring);
            if (!(t.blocks[i] & SHROUD_SOFT_CORE))
                continue;
            const float* p = &t.corePos[t.core[i]];
            core.vertex(p[0], p[1], p[2]);
            core.vertex(p[3], p[4], p[5]);
            core.vertex(p[6], p[7], p[8]);
            core.vertex(p[9], p[10], p[11]);
        }
    core.end();
    core.flush();

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    const float k = g_shroudMaskPass ? 1.0f : 0.0f;   /* shroud_colour's own value */
    feather.begin(GL_TRIANGLES);
    for (y = vy0; y < vy1; y++)
        for (x = vx0; x < vx1; x++) {
            const size_t i = (size_t)(y - t.y0) * t.w + (size_t)(x - t.x0);
            if (!(t.blocks[i] & SHROUD_SOFT_FEATHER))
                continue;
            const float* a = &t.featherA[t.first[i]];
            const float* p = &t.featherPos[3 * (size_t)t.first[i]];
            for (int v = 0; v < t.n[i]; v++, p += 3) {
                feather.color(k, k, k, a[v]);
                feather.vertex(p[0], p[1], p[2]);
            }
        }
    feather.end();
    feather.flush();
    glDisable(GL_BLEND);

    glDepthMask(GL_TRUE);
}

/* Verify, per draw: every drawn cell worked out again from scratch against its kept
   copy, and the camera's rectangle against the per-cell view test it stands for. */
void shroud_soft_check(ShroudSoftCells& t, int x0, int y0, int x1, int y1,
                              int vx0, int vy0, int vx1, int vy1,
                              shroud_cellshown_fn ring, shroud_cellshown_fn inview)
{
    static ShroudSoftCell c;
    long bad = 0, badView = 0;
    for (int y = vy0; y < vy1; y++)
        for (int x = vx0; x < vx1; x++) {
            const size_t i = (size_t)(y - t.y0) * t.w + (size_t)(x - t.x0);
            shroud_soft_work(c, x, y, ring);
            g_shroudCache.checks++;
            if (t.stamp[i] != t.epoch || c.blocks != t.blocks[i]) { bad++; continue; }
            if ((c.blocks & SHROUD_SOFT_CORE)
                && memcmp(c.core, &t.corePos[t.core[i]], sizeof c.core))
                bad++;
            else if ((c.blocks & SHROUD_SOFT_FEATHER)
                     && (c.n != t.n[i]
                         || memcmp(c.a, &t.featherA[t.first[i]], (size_t)c.n * sizeof(float))
                         || memcmp(c.pos, &t.featherPos[3 * (size_t)t.first[i]], (size_t)c.n * 3 * sizeof(float))))
                bad++;
        }
    if (inview)
        for (int y = y0; y < y1; y++)
            for (int x = x0; x < x1; x++)
                if ((inview(x, y) != 0) != (x >= vx0 && x < vx1 && y >= vy0 && y < vy1)) badView++;
    if (bad) shroud_cache_mismatch("blanket", bad);
    if (badView) shroud_cache_mismatch("blanket view", badView);
}

/* Same GL contract as shroud_draw: inside the 3D scene after every object pass,
   depth test ON (near buildings keep occluding), depth write OFF, leaves blend and
   texture off. The view test comes in two halves: `ring`, which depends only on the
   map rectangle and the drawn margin, is asked when a cell is worked out; the camera's
   box is asked per draw, as the rectangle `viewrect` narrows the range to (NULL draws
   the whole range). `inview` is the same box asked cell by cell, used only by verify to
   check the rectangle. hostKey lists everything else the cells are made of that this
   module cannot see (the ground heights' generations, the rectangle `ring` reads); the
   kept cells are forgotten when it or the shroud changes. */
void shroud_draw_soft(int x0, int y0, int x1, int y1, shroud_cellshown_fn ring,
                             shroud_viewrect_fn viewrect, shroud_cellshown_fn inview,
                             const unsigned* hostKey, int nHostKey)
{
    if (!g_shroudRimOn && (!g_shroudOn || !g_shroudValid))
        return;                       /* the rim alone still draws, see shroud_is_rim */

    /* ONE RING OUTSIDE THE WORLD GRID. The blanket rides 0.11 world units above the
       ground it covers (SHROUD_BLACK_Y + the 0.06 pad in shroud_ground_y), and under a
       pitched camera a higher point projects HIGHER on screen. Inside the field that is
       invisible because the next cell's lid covers the gap; at the OUTERMOST ring there
       is no next cell, so the last strip of terrain was left uncovered and read as a
       bright lit line along the map edge -- measured at 3 screen rows on SCG01EB, and
       the second half of why the map's border was so easy to see.
       terrain_y clamps both coordinates to the world grid before indexing, so a ring vertex at
       -1 or 65 reuses the edge corner height and the lid simply extends flat outward:
       no out-of-bounds read and no phantom cliff, because nothing textured is drawn out
       there. shroud_opacity off-grid returns HIDDEN, so the ring is plain opaque black. */
    if (x0 < -1) x0 = -1;
    if (y0 < -1) y0 = -1;
    if (x1 > g_shroudCornW) x1 = g_shroudCornW;
    if (y1 > g_shroudCornH) y1 = g_shroudCornH;

    shroud_corners_sync();

    ShroudSoftCells& t = g_shroudSoftCells;
    static std::vector<unsigned> keptKey, key;
    key.clear();
    key.push_back(g_shroudFieldGen);
    key.push_back((unsigned)g_shroudCornW);
    key.push_back((unsigned)g_shroudCornH);
    key.push_back((unsigned)shroud_fow_enhanced());
    key.push_back(g_fx.fow_smooth ? 1u : 0u);
    key.push_back(shroud_key_bits(g_fx.fow_falloff));
    key.push_back((unsigned)x0); key.push_back((unsigned)y0);
    key.push_back((unsigned)x1); key.push_back((unsigned)y1);
    key.insert(key.end(), hostKey, hostKey + nHostKey);
    const int mode = shroud_cache_mode();
    if (mode == 0 || key != keptKey) {
        shroud_soft_forget(t, x0, y0, x1, y1);
        keptKey = key;
        g_shroudCache.blanketBuilt++;
    } else
        g_shroudCache.blanketKept++;

    int vx0 = x0, vy0 = y0, vx1 = x1, vy1 = y1;
    if (viewrect) viewrect(&vx0, &vy0, &vx1, &vy1);
    if (vx0 < x0) vx0 = x0;
    if (vy0 < y0) vy0 = y0;
    if (vx1 > x1) vx1 = x1;
    if (vy1 > y1) vy1 = y1;
    if (vx1 < vx0) vx1 = vx0;
    if (vy1 < vy0) vy1 = vy0;
    g_shroudCache.blanketView = (unsigned long)(vx1 - vx0) * (unsigned long)(vy1 - vy0);
    g_shroudCache.blanketRange = (unsigned long)t.w * (unsigned long)t.h;
    shroud_soft_replay(t, vx0, vy0, vx1, vy1, ring);
    if (mode == 2)
        shroud_soft_check(t, x0, y0, x1, y1, vx0, vy0, vx1, vy1, ring, inview);
}

int g_hbOn = 1;

/* Fill width in pixels for an interior of `interior` px: Fixed_To_Cardinal + the
   engine's Bound(pwidth, 1, width - 2) (techno.cpp:1086..1088, misc.cpp:23). */
int hb_fill_px(int interior, unsigned ratio)
{
    unsigned tmp = ratio * (unsigned)interior + 128u;
    int pw;
    if (tmp & 0xFF000000u)          /* engine's overflow guard */
        tmp = 0xFFFFu;
    else
        tmp >>= 8;
    pw = (int)tmp;
    if (pw < 1)
        pw = 1;
    if (pw > interior)
        pw = interior;
    return pw;
}

/* techno.cpp:1091..1096. Thresholds are strict less-than, out of 0x100. */
/* THE CARTRIDGE'S colours, not the 1995 DOS palette's. The two engines agree on the
   THRESHOLDS -- 0x3F and 0x7F are the floats 63/256 at RAM 0x801C2B74 and 127/256 at
   0x801C2B78, exactly techno.cpp's -- and disagree on every colour. Producer
   RAM 0x801D0854, colour block ROM 0x17275C..0x1727B4. */
void hb_colour(unsigned ratio, float* r, float* g, float* b)
{
    if (ratio < 0x3F) {             /* RED    (240,0,0)     */
        *r = 240.0f / 255.0f; *g = 0.0f;            *b = 0.0f;
    } else if (ratio < 0x7F) {      /* YELLOW (200,200,68)  */
        *r = 200.0f / 255.0f; *g = 200.0f / 255.0f; *b = 68.0f / 255.0f;
    } else {                        /* GREEN  (34,200,34)   */
        *r = 34.0f / 255.0f;  *g = 200.0f / 255.0f; *b = 34.0f / 255.0f;
    }
}

/* THE OBJECT UNDER THE POINTER SHOWS ITS HEALTH AS A SELECTED ONE DOES, a building above
   all: to select one is a press, and its health is often all one wants of it. Found once a
   frame (hb_hover_find in cnc_eyes.cpp); id -1 is nothing. The controller's frame can have
   closed round something beside the pointer, and then that is the one (g_hbAim*, pad_mod.h);
   a large frame points at nothing. */
int g_hbHovKind = 0, g_hbHovId = -1;
int g_hbAimKind = 0, g_hbAimId = -1;
int g_hbAimOff = 0;

/* techno.cpp:1069..1073 (cloak omitted; see header note). */
int hb_should_show(int strength, int maxstrength, int selected)
{
    int mode;
    if (strength <= 0)
        return 0;
    mode = hb_show_mode();
    if (mode == HB_MODE_OFF)
        return 0;
    if (selected)
        return 1;
    return mode == HB_MODE_ALWAYS
        || (mode == HB_MODE_DAMAGED_TOO && strength < maxstrength);
}

/* One bar. Screen-space pixels, y down; the caller has an ortho pixel projection up
   (cnc_eyes begin_overlay). cx = horizontal centre, top = the silhouette's top row,
   w = bar width in px (the DOS engine uses the object's logical width; the caller
   passes its measured silhouette width). scale = px-per-cell / 24: the multiplier
   from DOS pixels to screen pixels at this object's depth, floored to 1 by the caller.

   DOS shape at scale 1 (techno.cpp:1078..1097): outline box w x 4 in BLACK, interior
   rows 1..2, fill in the condition colour, unfilled interior darkened (the engine
   remaps through Map.FadingShade; a flat near-black reads the same at a glance). */
void hb_draw_one(float cx, float top, float w, float scale, int strength, int maxstrength)
{
    int b = (int)(scale + 0.5f);          /* one DOS pixel, scaled */
    int wi, h, x0, y0, inner, pw;
    unsigned ratio;
    float fr, fg, fb;

    if (b < 1)
        b = 1;
    h = 4 * b;                            /* the DOS bar is 4 rows tall */
    wi = (int)(w + 0.5f);
    if (wi < 8 * b)                       /* floor: a 3-px bar carries no information */
        wi = 8 * b;
    inner = wi - 2 * b;
    x0 = (int)(cx - (float)wi * 0.5f);
    y0 = (int)top - h - b;                /* sits just above the silhouette */

    ratio = hb_ratio256(strength, maxstrength);
    pw = hb_fill_px(inner, ratio);
    hb_colour(ratio, &fr, &fg, &fb);

    /* outline: BLACK, palette 12 */
    glColor3f(0.0f, 0.0f, 0.0f);
    glBegin(GL_QUADS);
    glVertex2i(x0, y0);
    glVertex2i(x0 + wi, y0);
    glVertex2i(x0 + wi, y0 + h);
    glVertex2i(x0, y0 + h);
    /* interior background: darkened */
    glColor3f(0.13f, 0.13f, 0.13f);
    glVertex2i(x0 + b, y0 + b);
    glVertex2i(x0 + b + inner, y0 + b);
    glVertex2i(x0 + b + inner, y0 + h - b);
    glVertex2i(x0 + b, y0 + h - b);
    /* the strength fill */
    glColor3f(fr, fg, fb);
    glVertex2i(x0 + b, y0 + b);
    glVertex2i(x0 + b + pw, y0 + b);
    glVertex2i(x0 + b + pw, y0 + h - b);
    glVertex2i(x0 + b, y0 + h - b);
    glEnd();
}

/* ---------- terrain_seam.h ---------- */

/* One sheet of strips of sw x sh texels, each with a one-texel gutter of its own edge.
   `into`, when not 0, is an existing texture of exactly this sheet's size (ts_sheet_dims)
   that is filled in place (glTexSubImage2D) instead of a new one being made; it is given
   the parameters a new sheet gets. */
GLuint ts_sheet(const std::vector<const unsigned char*>& strips, int sw, int sh,
                       int* outW, int* outH, int* cols, GLuint into)
{
    const int pw = sw + 2, ph = sh + 2;
    ts_sheet_dims(strips.size(), sw, sh, outW, outH, cols);
    std::vector<unsigned char> px((size_t)*outW * *outH * 4, 0);
    ground_mem_note();
    for (size_t k = 0; k < strips.size(); k++) {
        const int x0 = (int)(k % *cols) * pw, y0 = (int)(k / *cols) * ph;
        for (int y = -1; y <= sh; y++) {
            const int sy = y < 0 ? 0 : y >= sh ? sh - 1 : y;
            for (int x = -1; x <= sw; x++) {
                const int sx = x < 0 ? 0 : x >= sw ? sw - 1 : x;
                memcpy(&px[((size_t)(y0 + 1 + y) * *outW + x0 + 1 + x) * 4],
                       strips[k] + ((size_t)sy * sw + sx) * 4, 4);
            }
        }
    }
    GLuint t = into;
    if (!t) glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, fx_filter_mode(GL_NEAREST));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, fx_filter_mode(GL_NEAREST));
    fx_filter_note(t, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    if (into) glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, *outW, *outH, GL_RGBA, GL_UNSIGNED_BYTE, &px[0]);
    else glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, *outW, *outH, 0, GL_RGBA, GL_UNSIGNED_BYTE, &px[0]);
    glBindTexture(GL_TEXTURE_2D, 0);
    return t;
}

void terrain_seams_ensure(void)
{
    if (g_seams.tried && !strcmp(g_seams.theater, g_pack.theater)) return;
    terrain_seams_free();
    g_seams.tried = true;
    snprintf(g_seams.theater, sizeof g_seams.theater, "%s", g_pack.theater);
    char packaged[64], repo_root[160], repo_run[160];
    snprintf(packaged, sizeof packaged, "terrainseam_%s.pack", g_pack.theater);
    snprintf(repo_root, sizeof repo_root, "art/remaster/textures/%s/terrainseam_%s.pack",
             g_pack.theater, g_pack.theater);
    snprintf(repo_run, sizeof repo_run, "../art/remaster/textures/%s/terrainseam_%s.pack",
             g_pack.theater, g_pack.theater);
    const char* path = rt_override_path("OPENCNC3D_TERRAINSEAM", packaged, repo_root, repo_run);
    if (!path) return;
    FILE* f = fopen(path, "rb");
    if (!f) return;
    std::vector<unsigned char> d;
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    if (n > 20) { d.resize((size_t)n); if (fread(&d[0], 1, d.size(), f) != d.size()) d.clear(); }
    fclose(f);
    if (d.size() < 24 || memcmp(&d[0], TS_MAGIC, 8) != 0) {
        fprintf(stderr, "terrain seams: %s is not a seam pack\n", path);
        return;
    }
    const unsigned C = rt_le32(&d[12]), M = rt_le32(&d[16]), cnt = rt_le32(&d[20]);
    const size_t keys = 24, body = keys + (size_t)cnt * 8;
    if (rt_le32(&d[8]) != 1 || !C || !M || d.size() != body + (size_t)cnt * C * M * 4) {
        fprintf(stderr, "terrain seams: %s has the wrong size\n", path);
        return;
    }
    int nslots = 0;
    tt_table(g_pack.theater, &nslots);
    /* every per-slot table is indexed slot * TS_VARS + variant: a variant's strips are its
       own, keyed with the variant in the icon field as its cells are in the terrain pack */
    const size_t nv = (size_t)nslots * TS_VARS;
    g_seams.slotL.assign(nv, -1); g_seams.slotT.assign(nv, -1);
    g_seams.featL.assign(nv, 0); g_seams.featT.assign(nv, 0);
    g_seams.cliffTmpl.assign(65536, 0);
    std::vector<const unsigned char*> L, T;
    for (unsigned k = 0; k < cnt; k++) {
        const unsigned char* e = &d[keys + (size_t)k * 8];
        /* e[5], the kind, was padding in the first packs: 0 there, a cliff's strip */
        const int tmpl = e[0] | (e[1] << 8), icon16 = e[2] | (e[3] << 8), side = e[4], feat = e[5] == 1;
        const int icon = icon16 & 255, var = icon16 >= 256 ? (icon16 >> 8) & 3 : 0;
        const int slot0 = tt_slot_of(g_pack.theater, tmpl, icon, NULL);
        const unsigned char* px = &d[body + (size_t)k * C * M * 4];
        if (!feat) g_seams.cliffTmpl[tmpl] = 1;
        if (slot0 < 0 || slot0 >= nslots || var >= TS_VARS) continue;
        const int slot = slot0 * TS_VARS + var;
        water_static_seam_alpha(tmpl,icon,var,side,&d[body+(size_t)k*C*M*4],C,M);
        if (side == 0) { g_seams.slotL[slot] = (int)L.size(); g_seams.featL[slot] = feat; L.push_back(px); }
        else           { g_seams.slotT[slot] = (int)T.size(); g_seams.featT[slot] = feat; T.push_back(px); }
    }
    g_seams.cell = (int)C; g_seams.margin = (int)M;
    if (!L.empty()) g_seams.texL = ts_sheet(L, (int)M, (int)C, &g_seams.wL, &g_seams.hL, &g_seams.colsL);
    if (!T.empty()) g_seams.texT = ts_sheet(T, (int)C, (int)M, &g_seams.wT, &g_seams.hT, &g_seams.colsT);
    g_seams.ok = g_seams.texL || g_seams.texT;
    fprintf(stderr, "terrain seams: %s, %zu left and %zu top strips, %u deep at %u a cell\n",
            path, L.size(), T.size(), M, C);
}

bool ts_pass(const TerrainSeams& S, int pass, TsPass* p)
{
    p->tex = pass ? S.texT : S.texL;
    if (!p->tex) return false;
    p->idx = pass ? &S.slotT : &S.slotL;
    p->feat = pass ? &S.featT : &S.featL;
    p->sw = pass ? S.cell : S.margin;
    p->sh = pass ? S.margin : S.cell;
    p->cols = pass ? S.colsT : S.colsL;
    p->W = (float)(pass ? S.wT : S.wL);
    p->H = (float)(pass ? S.hT : S.hL);
    return true;
}

/* NEVER ON THE SEA: unit 1 samples the atlas the ground is drawn with at the cell's own
   rectangle and multiplies the strip's alpha by it, the cartridge's water cut (and
   Enhanced's soft coast about it). Colour passes through unchanged: tinted, the stage
   keeps its light multiply; plain, it is a pass-through. A sheet with no alpha (Red
   Alert's) reads as alpha 1 there, which cuts nothing. */
void ts_strips_begin(bool tinted, GLuint atGL)
{
    glActiveTexture(GL_TEXTURE1);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, atGL);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_COMBINE);
    if (!tinted) {
        glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_RGB, GL_REPLACE);
        glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE0_RGB, GL_PREVIOUS);
        glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND0_RGB, GL_SRC_COLOR);
    }
    glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_ALPHA, GL_MODULATE);
    glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE0_ALPHA, GL_PREVIOUS);
    glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND0_ALPHA, GL_SRC_ALPHA);
    glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE1_ALPHA, GL_TEXTURE);
    glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND1_ALPHA, GL_SRC_ALPHA);
    glActiveTexture(GL_TEXTURE0);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glAlphaFunc(GL_GREATER, 0.02f);
    glDepthMask(GL_FALSE);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(-1.0f, -2.0f);
}

/* Strip k of the pass laid over the cell at (ax, ay): its left strip along that cell's
   right edge, its top strip along its bottom edge. (au0..av1) is the cell's own rectangle
   in the ground's atlas, scaled by (aus, avs), for unit 1; s and t its corner light and
   tint, NW, NE, SE, SW. Appended to g_tsBatch, which the caller draws per pass. The
   cached ground (terrain_cache.h) lays the same corners through the same three helpers. */
void ts_strip_emit(const TerrainSeams& S, int pass, const TsPass& P, int k,
                          int ax, int ay, float au0, float au1, float av0, float av1,
                          float aus, float avs, const float s[4], const unsigned char t[4][3],
                          bool tinted)
{
    float geo[TS_LAT][7], fxz[TS_LAT][2];
    for (int ai = 0; ai <= TS_NA; ai++)
        for (int xi = 0; xi <= TS_NX; xi++) {
            const int c = ai * (TS_NX + 1) + xi;
            ts_corner_f(S, pass, ai, xi, &fxz[c][0], &fxz[c][1]);
            ts_corner_geo(S, pass, P, k, ax, ay, au0, au1, av0, av1, aus, avs,
                          fxz[c][0], fxz[c][1], geo[c]);
        }
    for (int ia = 0; ia < TS_NA; ia++)
        for (int ix = 0; ix < TS_NX; ix++) {
            int q[6];
            ts_quad_corners(pass, ia, ix, q);
            for (int j = 0; j < 6; j++) {
                const float* g = geo[q[j]];
                float rgba[4];
                ts_corner_rgba(s, t, tinted, fxz[q[j]][0], fxz[q[j]][1], rgba);
                imm_put(g_tsBatch, g[0], g[1], g[2], g[3], g[4], rgba[0], rgba[1], rgba[2], rgba[3],
                        g[5], g[6]);
            }
        }
}

/* The state back as the ground pass left it. Unit 1: tinted, its light stage (alpha
   passed on, atlGl bound but never sampled); plain, off. Unit 0 left with atGL bound. */
void ts_strips_end(bool tinted, bool softCoast, GLuint atlGl, GLuint atGL)
{
    glDisable(GL_POLYGON_OFFSET_FILL);
    glDepthMask(GL_TRUE);
    if (!softCoast) glDisable(GL_BLEND);
    glAlphaFunc(GL_GREATER, softCoast ? 0.02f : 0.5f);
    glActiveTexture(GL_TEXTURE1);
    if (tinted) {
        glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_ALPHA, GL_REPLACE);
        glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE0_ALPHA, GL_PREVIOUS);
        glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND0_ALPHA, GL_SRC_ALPHA);
        glBindTexture(GL_TEXTURE_2D, atlGl);
    } else {
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
        glBindTexture(GL_TEXTURE_2D, 0);
        glDisable(GL_TEXTURE_2D);
    }
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, atGL);
}

/* ---------- clear_blend_field.h ---------- */

float cb_noise(float x, float z, unsigned seed)
{
    const int ix = (int)std::floor(x), iz = (int)std::floor(z);
    const float fx = cb_smooth(0, 1, x - ix), fz = cb_smooth(0, 1, z - iz);
    float v[4];
    for (int k = 0; k < 4; ++k)
        v[k] = cb_random(seed ^ (unsigned)(ix + (k & 1)) * 0x85ebca6bu
                              ^ (unsigned)(iz + (k >> 1)) * 0xc2b2ae35u, 17);
    return (v[0] + (v[1] - v[0]) * fx) * (1 - fz)
         + (v[2] + (v[3] - v[2]) * fx) * fz;
}

/* Distance to the actual non-clear CELL RECTANGLE, not its centre. The collar leaves
   the existing painted grass beside roads/cliffs intact until those assets change. */
float cb_edge_distance(float x, float z, int w, int h,
                              const std::vector<unsigned char>& mask)
{
    const int ix = (int)std::floor(x), iz = (int)std::floor(z);
    if (!cb_is_clear(ix, iz, w, h, mask)) return 0;
    float d2 = 4.0f;
    for (int dz = -2; dz <= 2; ++dz) for (int dx = -2; dx <= 2; ++dx) {
        const int cx = ix + dx, cz = iz + dz;
        if (cb_is_clear(cx, cz, w, h, mask)) continue;
        const float qx = std::max((float)cx - x, std::max(x - (cx + 1.0f), 0.0f));
        const float qz = std::max((float)cz - z, std::max(z - (cz + 1.0f), 0.0f));
        d2 = std::min(d2, qx * qx + qz * qz);
    }
    return std::sqrt(d2);
}

/* Non-periodic, rotated octaves with independent phases. The result is a single
   coverage landscape, rather than a collection of spaced grass/dirt stamps. */
float cb_landscape(float x, float z, unsigned seed)
{
    float sum=0, norm=0, amp=1;
    for(int octave=0;octave<5;++octave) {
        sum += amp * cb_noise(x+13.71f*octave,z-8.39f*octave,
                               clear_blend_hash(seed+(unsigned)octave*0x9e3779b9u));
        norm += amp; amp *= 0.48f;
        const float qx=x*1.7073f-z*1.1031f;
        z=x*1.1031f+z*1.7073f; x=qx;
    }
    return sum/norm;
}

ClearBlendField cb_make_field(int w, int h,
                                     const std::vector<unsigned char>& mask, unsigned seed)
{
    ClearBlendField out;
    if(w<=0 || h<=0 || w>256 || h>256 || mask.size()!=(size_t)w*h) return out;
    out.w=w*out.samples;out.h=h*out.samples;
    out.signature=cb_mask_signature(w,h,mask,seed);
    out.rgba.assign((size_t)out.w*out.h*4,0);
    std::vector<float> values((size_t)out.w*out.h,0), eligibleValues;
    eligibleValues.reserve(values.size());
    for(int pz=0;pz<out.h;++pz) for(int px=0;px<out.w;++px) {
        const float x=(px+0.5f)/out.samples,z=(pz+0.5f)/out.samples;
        if(!cb_is_clear((int)x,(int)z,w,h,mask)) continue;
        const float wx=5.2f*(cb_landscape(x/21.3f,z/21.3f,seed^0x4528u)-0.5f);
        const float wz=5.2f*(cb_landscape(x/18.7f+19.3f,z/18.7f-7.1f,seed^0x9317u)-0.5f);
        const float u=x+wx,v=z+wz;
        const float large=cb_landscape((u*0.857f-v*0.515f)/10.7f,
                                      (u*0.515f+v*0.857f)/10.7f,seed^0x3275u);
        const float medium=cb_landscape((u*0.61f+v*0.7924f)/4.13f,
                                       (-u*0.7924f+v*0.61f)/4.13f,seed^0x6819u);
        const float small=cb_noise(u/1.37f+37.1f,v/1.37f-13.7f,seed^0x7139u);
        const float f=0.70f*large+0.23f*medium+0.07f*small;
        values[(size_t)pz*out.w+px]=f;
        eligibleValues.push_back(f);
    }
    if(eligibleValues.empty()) return out;
    std::sort(eligibleValues.begin(),eligibleValues.end());
    const float lo=eligibleValues[(size_t)((eligibleValues.size()-1)*0.23)];
    const float hi=eligibleValues[(size_t)((eligibleValues.size()-1)*0.55)];
    const float range=std::max(0.045f,hi-lo);
    for(int z=0;z<out.h;++z) for(int x=0;x<out.w;++x) {
        unsigned char* q=&out.rgba[((size_t)z*out.w+x)*4];q[3]=255;
        const float wx=(x+0.5f)/out.samples,wz=(z+0.5f)/out.samples;
        if(!cb_is_clear((int)wx,(int)wz,w,h,mask)) continue;
        const float d=cb_edge_distance(wx,wz,w,h,mask);
        const float f=values[(size_t)z*out.w+x];
        const float transition=range*(0.16f+0.19f*cb_noise(wx/3.71f,wz/3.71f,seed^0x8813u));
        const float dirt=1-cb_smooth(lo-transition,lo+transition,f);
        const float grass=cb_smooth(hi-transition,hi+transition,f);
        const float room=cb_smooth(0.5f,1.05f,d);
        const float w2=dirt*room,w3=std::max(0.0f,1-dirt-grass)*room;
        q[0]=(unsigned char)std::floor(w2*255+0.5f);
        q[1]=(unsigned char)std::floor(w3*255+0.5f);
        if(q[0]+q[1]>255)q[1]=255-q[0];
        q[2]=(unsigned char)std::floor(cb_smooth(0.08f,0.72f,d)*255+0.5f);
    }
    /* Legacy log counters now count connected strong regions, not placed blobs. */
    for(int material=0;material<2;++material) {
        std::vector<unsigned char> seen(values.size(),0);
        std::vector<size_t> stack;
        for(size_t i=0;i<values.size();++i) {
            if(seen[i] || out.rgba[i*4+material]<180 || !out.rgba[i*4+2])continue;
            ++out.clumps[material];seen[i]=1;stack.clear();stack.push_back(i);
            while(!stack.empty()) {
                const size_t at=stack.back();stack.pop_back();
                const int px=(int)(at%out.w),pz=(int)(at/out.w);
                const int nx[4]={px-1,px+1,px,px},nz[4]={pz,pz,pz-1,pz+1};
                for(int k=0;k<4;++k)if(nx[k]>=0&&nz[k]>=0&&nx[k]<out.w&&nz[k]<out.h) {
                    const size_t next=(size_t)nz[k]*out.w+nx[k];
                    if(!seen[next]&&out.rgba[next*4+material]>=180&&out.rgba[next*4+2]) {
                        seen[next]=1;stack.push_back(next);
                    }
                }
            }
        }
    }
    return out;
}

/* Desert keeps broad quiet sand and sparse, unequal mineral coverage. This changes
   presentation weights only: authored feature coverage, density and map cells stay
   exact. Large independent fields vary visibility without stamping spots or using
   the simulation RNG. Temperate retains its existing field byte for byte. */
void cb_desert_material_weights(ClearBlendField& field,unsigned seed)
{
    for(int z=0;z<field.h;++z)for(int x=0;x<field.w;++x) {
        unsigned char* q=&field.rgba[((size_t)z*field.w+x)*4];
        if(!q[2])continue;
        const float wx=(x+0.5f)/field.samples,wz=(z+0.5f)/field.samples;
        const float mineral=cb_landscape(wx/9.1f+11.7f,wz/9.1f-6.3f,seed^0xd358u);
        const float dust=cb_landscape(wx/13.7f-21.3f,wz/13.7f+9.7f,seed^0xa192u);
        const float strength2=0.06f+0.84f*cb_smooth(0.35f,0.70f,mineral);
        const float strength3=0.04f+0.43f*cb_smooth(0.30f,0.70f,dust);
        q[0]=(unsigned char)std::floor(q[0]*strength2+0.5f);
        q[1]=(unsigned char)std::floor(q[1]*strength3+0.5f);
    }
}

/* ---------- clear_blend_gpu.h ---------- */

CbgGen cbgGen;
CbgDelete cbgDelete;
CbgBind cbgBind;
CbgData cbgData;
CbgSub cbgSub;
CbgSize cbgSize;
CbgRead cbgRead;
unsigned long long g_cbGpuDraws=0,g_cbGpuUploads=0,g_cbGpuUpdates=0,g_cbGpuBytes=0,g_cbGpuVerified=0,g_cbGpuBad=0,g_cbGpuRefused=0;

bool cbg_load(){static const bool ready=[](){
    if(!mesh_perf_switch("OPENCNC3D_CLEARBLEND_VBO_LOAD_OK"))return false;
    cbgGen=(CbgGen)cbg_proc("glGenBuffers","glGenBuffersARB");cbgDelete=(CbgDelete)cbg_proc("glDeleteBuffers","glDeleteBuffersARB");
    cbgBind=(CbgBind)cbg_proc("glBindBuffer","glBindBufferARB");cbgData=(CbgData)cbg_proc("glBufferData","glBufferDataARB");
    cbgSub=(CbgSub)cbg_proc("glBufferSubData","glBufferSubDataARB");cbgSize=(CbgSize)cbg_proc("glGetBufferParameteriv","glGetBufferParameterivARB");
    cbgRead=(CbgRead)cbg_proc("glGetBufferSubData","glGetBufferSubDataARB");
    return cbgGen&&cbgDelete&&cbgBind&&cbgData&&cbgSub&&cbgSize;
}();return ready;}

bool clear_blend_gpu_upload(ClearBlendState& B){
    if(!clear_blend_gpu_mode()||B.gpuFailed)return false;
    if(!cbg_load()){B.gpuFailed=true;g_cbGpuRefused++;return false;}
    const std::vector<float>* data[4]={&B.geometry,&B.colours,&B.maskUV,&B.groundEdges};
    const size_t cap=32u*1024u*1024u;size_t total=0;bool rebuild=false;
    for(int k=0;k<4;k++){
        if(data[k]->size()>cap/sizeof(float)||data[k]->size()*sizeof(float)>cap-total){B.gpuFailed=true;g_cbGpuRefused++;return false;}
        const size_t bytes=data[k]->size()*sizeof(float);total+=bytes;
        if(!B.gpu[k]||B.gpuSize[k]!=bytes)rebuild=true;
    }
    const GLuint before=gls_array_binding();
    const auto refused=[&](){clear_blend_gpu_release(B,true);cbg_bind(before);g_cbGpuRefused++;return false;};
    if(rebuild){
        clear_blend_gpu_release(B);
        LowmemNeed need;need.buffer=total;
        if(!mesh_perf_switch("OPENCNC3D_CLEARBLEND_VBO_ALLOC_OK")||!lowmem_fits(need,"clear_blend_buffers",LOWMEM_RESERVE_REQUIRED,true))return refused();
        cbgGen(4,B.gpu);
        for(int k=0;k<4;k++){
            if(!B.gpu[k])return refused();
            cbg_bind(B.gpu[k]);const size_t bytes=data[k]->size()*sizeof(float);
            cbgData(CBG_ARRAY,(FxGLsizeiptr)bytes,data[k]->data(),CBG_DYNAMIC);
            GLint actual=-1;gls_query_note("glGetBufferParameteriv",__FILE__,__LINE__);cbgSize(CBG_ARRAY,CBG_SIZE,&actual);
            if(actual<0||(size_t)actual!=bytes||(k==1&&!mesh_perf_switch("OPENCNC3D_CLEARBLEND_VBO_STORE_OK")))return refused();
            B.gpuSize[k]=bytes;B.gpuLo[k]=B.gpuHi[k]=0;g_cbGpuUploads++;g_cbGpuBytes+=bytes;
        }
        lowmem_charge(need);
    }else for(int k=0;k<4;k++)if(B.gpuLo[k]!=B.gpuHi[k]){
        cbg_bind(B.gpu[k]);const size_t lo=B.gpuLo[k],n=B.gpuHi[k]-lo;
        cbgSub(CBG_ARRAY,(FxGLsizeiptr)(lo*sizeof(float)),(FxGLsizeiptr)(n*sizeof(float)),data[k]->data()+lo);
        B.gpuLo[k]=B.gpuHi[k]=0;g_cbGpuUpdates++;g_cbGpuBytes+=n*sizeof(float);
    }
    if(clear_blend_gpu_mode()==2){
        if(!cbgRead)return refused();
        try{std::vector<float> read;
            for(int k=0;k<4;k++){
                read.resize(data[k]->size());cbg_bind(B.gpu[k]);gls_query_note("glGetBufferSubData",__FILE__,__LINE__);
                cbgRead(CBG_ARRAY,0,(FxGLsizeiptr)B.gpuSize[k],read.data());g_cbGpuVerified++;
                if(memcmp(read.data(),data[k]->data(),B.gpuSize[k])){g_cbGpuBad++;return refused();}
            }
        }catch(const std::bad_alloc&){return refused();}
    }
    cbg_bind(before);return true;
}

/* ---------- clear_blend.h ---------- */

/* Search once for the normal installed asset. No launch-only environment is needed.
   The Dock launcher starts in playable; the extra roots support repo and RA runs. */
const char* clear_blend_path(void)
{
    const char* overridePath = getenv("OPENCNC3D_CLEARBLEND");
    if (overridePath && *overridePath)
        return (!strcmp(overridePath,"off") || !strcmp(overridePath,"none")) ? NULL : overridePath;
    const std::string theater = g_raModule && !strcmp(g_pack.theater,"RASNOW") ? "RA_SNOW"
        : !strcmp(g_pack.theater,"DESERT") ? "DESERT" : !strcmp(g_pack.theater,"SAND") ? "SAND" : "TEMPERAT";
    static std::map<std::string,std::string> paths;
    if (!paths.count(theater)) {
        std::string& installed=paths[theater];
        const std::string filename="clearblend_"+theater+".pack";
        const char* roots[] = {"", "game/", "../game/", "ra3d/", "../"};
        for (size_t i=0;i<sizeof roots/sizeof roots[0];++i) {
            const std::string path=std::string(roots[i])+filename;
            FILE* f=fopen(path.c_str(),"rb");
            if(f){fclose(f);installed=path;break;}
        }
        if(installed.empty()) {
            char* base=SDL_GetBasePath();
            if(base) {
                const std::string root=base;SDL_free(base);
                const char* relative[]={"","../"};
                for(size_t i=0;i<2;++i) {
                    const std::string path=root+relative[i]+filename;FILE* f=fopen(path.c_str(),"rb");
                    if(f){fclose(f);installed=path;break;}
                }
            }
        }
    }
    const std::string& installed=paths[theater];
    return installed.empty()?NULL:installed.c_str();
}

bool g_clearBlendPrepareOnly = false;

void clear_blend_free(void)
{
    clear_blend_gpu_release(g_clearBlend);
    for (int k = 0; k < 3; ++k)
        if (g_clearBlend.material[k]) glDeleteTextures(1, &g_clearBlend.material[k]);
    if (g_clearBlend.weights) glDeleteTextures(1, &g_clearBlend.weights);
    if (g_clearBlend.program && fx_glDeleteProgram) fx_glDeleteProgram(g_clearBlend.program);
    g_clearBlend = ClearBlendState();
}

/* ---------- terrain_grass_mask.h ---------- */

/* One 24-byte key of the pack, for atlas slot `slot`, into M's maps; false for a key
   that makes the whole pack invalid. */
bool terrain_grass_mask_key(TerrainGrassMasks& M,const unsigned char* key,unsigned slot)
{
    char name[17];memcpy(name,key,16);name[16]=0;
    const unsigned tid=(unsigned)key[16]|((unsigned)key[17]<<8);
    const unsigned icon=(unsigned)key[18]|((unsigned)key[19]<<8),var=key[20];
    if(var>3 || key[21]>1 || !*name)return false;
    if(key[22]==1 && key[21]==0)M.td3d[(tid<<16)|(icon<<2)|var]=(int)slot;
    else if(key[21])M.ra[terrain_grass_ra_key(name,(int)icon,(int)var)]=(int)slot;
    else M.td[(tid<<16)|(icon<<2)|var]=(int)slot;
    if(!key[21] && (!strncmp(name,"SH",2) || !strncmp(name,"RV",2)
        || !strncmp(name,"FORD",4) || !strncmp(name,"FALLS",5)))M.softBoundary[tid]=true;
    return true;
}

/* THE PACK READ WHOLE, as it always was (OPENCNC3D_PACK_WHOLE_READ=1): the file in one
   vector, then the atlas laid out from it. Fills M, `pixels` (the atlas, or left alone)
   and *count; true for a valid pack. *had says the file was read at all (an unreadable
   or out-of-range file is no pack, not an invalid one). */
bool terrain_grass_masks_read_whole(FILE* f,TerrainGrassMasks& M,std::vector<unsigned char>& pixels,
                                           unsigned* countOut,bool* had)
{
    std::vector<unsigned char> data;
    if(fseek(f,0,SEEK_END)==0) {
        const long size=ftell(f);
        if(size>=20 && size<=192L*1024*1024 && fseek(f,0,SEEK_SET)==0) {
            data.resize((size_t)size);
            if(fread(&data[0],1,data.size(),f)!=data.size())data.clear();
        }
    }
    ground_mem_note();
    *had=!data.empty();
    unsigned count=0,cell=0;
    bool valid=data.size()>=20 && !memcmp(&data[0],"C3DGRAS\0",8) && cb_u32(&data[8])==1;
    if(valid) {
        cell=cb_u32(&data[12]);count=cb_u32(&data[16]);
        valid=cell>=24 && cell<=240 && count>0 && count<=4096
            && data.size()==20+(size_t)count*24+(size_t)count*cell*cell*2;
    }
    if(valid) {
        M.cell=(int)cell;M.gutter=2;M.pitch=M.cell+4;
        M.columns=(int)std::ceil(std::sqrt((double)count+1));
        M.width=M.columns*M.pitch;M.height=((int)count+M.columns)/M.columns*M.pitch;
        GLint maxSize=0;glGetIntegerv(GL_MAX_TEXTURE_SIZE,&maxSize);
        valid=M.width<=maxSize && M.height<=maxSize;
    }
    if(valid) {
        memfail_point("grassmask");
        M.coverage.assign(((size_t)count+1)*24*24,255);
        for(unsigned slot=1;slot<=count;slot++)for(int y=0;y<24;y++)for(int x=0;x<24;x++) {
            unsigned sum=0,samples=0;
            const int x0=x*(int)cell/24,x1=(x+1)*(int)cell/24,y0=y*(int)cell/24,y1=(y+1)*(int)cell/24;
            for(int sy=y0;sy<y1;sy++)for(int sx=x0;sx<x1;sx++) {
                sum+=data[20+(size_t)count*24+((size_t)(slot-1)*cell*cell+sy*cell+sx)*2];samples++;
            }
            M.coverage[((size_t)slot*24+y)*24+x]=(unsigned char)(sum/std::max(1u,samples));
        }
        pixels.assign((size_t)M.width*M.height*2,0);
        ground_mem_note();
        for(unsigned slot=0;slot<=count;++slot) {
            const int gx=(int)(slot%M.columns)*M.pitch,gy=(int)(slot/M.columns)*M.pitch;
            for(int y=0;y<M.pitch;++y)for(int x=0;x<M.pitch;++x) {
                const int sx=std::max(0,std::min(M.cell-1,x-M.gutter));
                const int sy=std::max(0,std::min(M.cell-1,y-M.gutter));
                unsigned char* dest=&pixels[((size_t)(gy+y)*M.width+gx+x)*2];
                if(!slot){dest[0]=255;dest[1]=128;}
                else {
                    const size_t offset=20+(size_t)count*24+((size_t)(slot-1)*cell*cell+sy*cell+sx)*2;
                    dest[0]=data[offset];dest[1]=data[offset+1];
                }
            }
            if(!slot)continue;
            const unsigned char* key=&data[20+(size_t)(slot-1)*24];
            if(!terrain_grass_mask_key(M,key,slot)){valid=false;break;}
        }
    }
    *countOut=count;
    return valid;
}

/* THE PACK READ SLOT BY SLOT: the header and the keys, then each slot's cell x cell LA8
   picture read straight into its place in the atlas (and its coverage), so only the
   atlas and one slot are ever held, never the whole file. The same atlas, maps and
   coverage as the whole read, byte for byte; a read that fails part way is no pack. */
bool terrain_grass_masks_read_slots(FILE* f,TerrainGrassMasks& M,std::vector<unsigned char>& pixels,
                                           unsigned* countOut,bool* had)
{
    *had=false;*countOut=0;
    if(fseek(f,0,SEEK_END)!=0)return false;
    const long size=ftell(f);
    if(size<20 || size>192L*1024*1024 || fseek(f,0,SEEK_SET)!=0)return false;
    unsigned char head[20];
    if(fread(head,1,sizeof head,f)!=sizeof head)return false;
    *had=true;
    unsigned count=0,cell=0;
    bool valid=!memcmp(head,"C3DGRAS\0",8) && cb_u32(head+8)==1;
    if(valid) {
        cell=cb_u32(head+12);count=cb_u32(head+16);
        valid=cell>=24 && cell<=240 && count>0 && count<=4096
            && (size_t)size==20+(size_t)count*24+(size_t)count*cell*cell*2;
    }
    *countOut=count;
    if(valid) {
        M.cell=(int)cell;M.gutter=2;M.pitch=M.cell+4;
        M.columns=(int)std::ceil(std::sqrt((double)count+1));
        M.width=M.columns*M.pitch;M.height=((int)count+M.columns)/M.columns*M.pitch;
        GLint maxSize=0;glGetIntegerv(GL_MAX_TEXTURE_SIZE,&maxSize);
        valid=M.width<=maxSize && M.height<=maxSize;
    }
    if(!valid)return false;
    std::vector<unsigned char> keys((size_t)count*24);
    if(fread(&keys[0],1,keys.size(),f)!=keys.size()){*had=false;return false;}
    memfail_point("grassmask");
    M.coverage.assign(((size_t)count+1)*24*24,255);
    pixels.assign((size_t)M.width*M.height*2,0);
    std::vector<unsigned char> one((size_t)cell*cell*2);
    ground_mem_note();
    for(int y=0;y<M.pitch;++y)for(int x=0;x<M.pitch;++x) {
        unsigned char* dest=&pixels[((size_t)y*M.width+x)*2];
        dest[0]=255;dest[1]=128;
    }
    for(unsigned slot=1;slot<=count;++slot) {
        if(fread(&one[0],1,one.size(),f)!=one.size()){*had=false;return false;}
        for(int y=0;y<24;y++)for(int x=0;x<24;x++) {
            unsigned sum=0,samples=0;
            const int x0=x*(int)cell/24,x1=(x+1)*(int)cell/24,y0=y*(int)cell/24,y1=(y+1)*(int)cell/24;
            for(int sy=y0;sy<y1;sy++)for(int sx=x0;sx<x1;sx++) {
                sum+=one[((size_t)sy*cell+sx)*2];samples++;
            }
            M.coverage[((size_t)slot*24+y)*24+x]=(unsigned char)(sum/std::max(1u,samples));
        }
        const int gx=(int)(slot%M.columns)*M.pitch,gy=(int)(slot/M.columns)*M.pitch;
        for(int y=0;y<M.pitch;++y)for(int x=0;x<M.pitch;++x) {
            const int sx=std::max(0,std::min(M.cell-1,x-M.gutter));
            const int sy=std::max(0,std::min(M.cell-1,y-M.gutter));
            unsigned char* dest=&pixels[((size_t)(gy+y)*M.width+gx+x)*2];
            const size_t offset=((size_t)sy*cell+sx)*2;
            dest[0]=one[offset];dest[1]=one[offset+1];
        }
        if(!terrain_grass_mask_key(M,&keys[(size_t)(slot-1)*24],slot))return false;
    }
    return true;
}

void terrain_grass_masks_ensure(void)
{
    TerrainGrassMasks& M=g_terrainGrassMasks;
    const std::string theater = g_raModule && !strcmp(g_pack.theater,"RASNOW") ? "RA_SNOW"
        : !strcmp(g_pack.theater,"DESERT") ? "DESERT" : !strcmp(g_pack.theater,"SAND") ? "SAND" : "TEMPERAT";
    if(M.tried && M.theater==theater)return;
    if(M.texture)glDeleteTextures(1,&M.texture);
    M=TerrainGrassMasks(); M.theater=theater; M.tried=true;
    GroundMemPeak peak("mask_cpu_peak");
    const char* overridePath=getenv("OPENCNC3D_GRASSMASK");
    const bool disabled=overridePath && (!strcmp(overridePath,"off") || !strcmp(overridePath,"none"));
    std::string path;
    FILE* f=NULL;
    if(!disabled) {
        const char* roots[]={"","game/","../game/","../"};
        for(size_t i=0;i<sizeof roots/sizeof roots[0];++i) {
            path=(overridePath && *overridePath)?overridePath:std::string(roots[i])+(theater=="RA_SNOW"?"groundmask_RA_SNOW.pack":theater=="DESERT"?"groundmask_DESERT.pack":theater=="SAND"?"groundmask_SAND.pack":"grassmask_TEMPERAT.pack");
            f=fopen(path.c_str(),"rb");
            if(f)break;
        }
    }
    unsigned count=0;
    bool valid=false,had=false,caught=false;
    std::vector<unsigned char> pixels(2);pixels[0]=255;pixels[1]=128;
    /* A MASK THAT DOES NOT FIT IN MEMORY is drawn as no mask (neutral, as a missing pack
       is), and says so; where it fits nothing here changes what is built. */
    try {
        if(f)valid=ground_pack_whole_read()?terrain_grass_masks_read_whole(f,M,pixels,&count,&had)
                                           :terrain_grass_masks_read_slots(f,M,pixels,&count,&had);
    } catch(const std::bad_alloc&) {
        valid=false;had=false;caught=true;
    }
    if(f)fclose(f);
    if(caught) {
        printf("MEM|caught|grassmask|theater=%s|then=neutral\n",theater.c_str());
        fflush(stdout);
    }
    if(!valid) {
        M.coverage.clear();M.td.clear();M.td3d.clear();M.ra.clear();M.softBoundary.clear();M.cell=M.pitch=M.columns=M.width=M.height=1;M.gutter=0;
        std::vector<unsigned char>(2).swap(pixels);pixels[0]=255;pixels[1]=128;
        if(had)fprintf(stderr,"GRASSMASK|invalid pack|%s\n",path.c_str());
    }
    GLint active=GL_TEXTURE0;glGetIntegerv(GL_ACTIVE_TEXTURE,&active);
    glPushAttrib(GL_TEXTURE_BIT);glActiveTexture(GL_TEXTURE0);
    glGenTextures(1,&M.texture);glBindTexture(GL_TEXTURE_2D,M.texture);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
    GLint unpack=4;glGetIntegerv(GL_UNPACK_ALIGNMENT,&unpack);glPixelStorei(GL_UNPACK_ALIGNMENT,1);
    glTexImage2D(GL_TEXTURE_2D,0,GL_LUMINANCE_ALPHA,M.width,M.height,0,GL_LUMINANCE_ALPHA,GL_UNSIGNED_BYTE,&pixels[0]);
    glPixelStorei(GL_UNPACK_ALIGNMENT,unpack);glPopAttrib();glActiveTexture((GLenum)active);
    if(theater=="DESERT")fprintf(stderr,"GROUNDMASK|desert|cells=%u|neutral=%d|valid=%d\n",valid?count:0,had?0:1,valid?1:0);
    else fprintf(stderr,"GRASSMASK|loaded|cells=%u|td=%lu|ra=%lu|atlas=%dx%d|valid=%d\n",
            valid?count:0,(unsigned long)M.td.size(),(unsigned long)M.ra.size(),M.width,M.height,valid?1:0);
}

int terrain_grass_mask_td(unsigned tid,unsigned icon,int variant)
{
    terrain_grass_masks_ensure();
    if(desert_detail_replaces(tid)) {
        const auto& alt=g_terrainGrassMasks.td3d;auto i=alt.find((tid<<16)|(icon<<2)|(unsigned)variant);
        if(i!=alt.end())return i->second;
    }
    const std::map<unsigned,int>& m=g_terrainGrassMasks.td;
    std::map<unsigned,int>::const_iterator it=m.find((tid<<16)|(icon<<2)|(unsigned)variant);
    return it==m.end()?-1:it->second;
}

/* ---------- clear_blend.h ---------- */

/* Each family has its own atlas. The wide periodic gutters are rebuilt independently
   at EVERY mip level, from that layout alone. Stop before a gutter becomes smaller
   than one texel: automatic whole-atlas mipmaps would bleed other layouts into it. */
bool cb_upload_family(const unsigned char* source, int width, int variants,
                              int columns, int rows)
{
    const int gutter = 64;
    int last = 0;
    while (last < 8 && width % (2 << last) == 0 && gutter % (2 << last) == 0) ++last;
    std::vector<std::vector<unsigned char> > pixels((size_t)variants);
    for (int v = 0; v < variants; ++v)
        pixels[v].assign(source + (size_t)v * width * width * 3,
                         source + (size_t)(v + 1) * width * width * 3);
    int side = width;
    for (int level = 0; level <= last; ++level) {
        const int g = gutter >> level, pitch = side + 2 * g;
        const int aw = columns * pitch, ah = rows * pitch;
        std::vector<unsigned char> atlas((size_t)aw * ah * 3);
        for (int slot = 0; slot < columns * rows; ++slot) {
            const int v = slot < variants ? slot : 0;
            const int ox = (slot % columns) * pitch, oy = (slot / columns) * pitch;
            for (int y = 0; y < pitch; ++y) {
                const int sy = ((y - g) % side + side) % side;
                for (int x = 0; x < pitch; ++x) {
                    const int sx = ((x - g) % side + side) % side;
                    memcpy(&atlas[((size_t)(oy + y) * aw + ox + x) * 3],
                           &pixels[v][((size_t)sy * side + sx) * 3], 3);
                }
            }
        }
        glTexImage2D(GL_TEXTURE_2D, level, GL_RGB, aw, ah, 0, GL_RGB,
                     GL_UNSIGNED_BYTE, &atlas[0]);
        GLint actualW = 0, actualH = 0;
        glGetTexLevelParameteriv(GL_TEXTURE_2D, level, GL_TEXTURE_WIDTH, &actualW);
        glGetTexLevelParameteriv(GL_TEXTURE_2D, level, GL_TEXTURE_HEIGHT, &actualH);
        if (actualW != aw || actualH != ah) return false;
        if (level == last) break;
        const int n = side / 2;
        for (int v = 0; v < variants; ++v) {
            std::vector<unsigned char> next((size_t)n * n * 3);
            for (int y = 0; y < n; ++y) for (int x = 0; x < n; ++x)
                for (int c = 0; c < 3; ++c) {
                    const size_t a = ((size_t)(2 * y) * side + 2 * x) * 3 + c;
                    const unsigned sum = pixels[v][a] + pixels[v][a + 3]
                                       + pixels[v][a + side * 3] + pixels[v][a + side * 3 + 3];
                    next[((size_t)y * n + x) * 3 + c] = (unsigned char)((sum + 2) / 4);
                }
            pixels[v].swap(next);
        }
        side = n;
    }
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, last);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    const char* extensions=(const char*)glGetString(GL_EXTENSIONS);
    if(extensions && strstr(extensions,"GL_EXT_texture_filter_anisotropic")) {
        GLfloat maximum=1;glGetFloatv(0x84FF,&maximum);
        glTexParameterf(GL_TEXTURE_2D,0x84FE,maximum<8?maximum:8);
    }
    return true;
}

GLuint cb_program(void)
{
    const char* vs =
        "#version 120\n"
        "varying vec2 vWorld,vMaskUV,vCoastUV; varying vec4 vColour,vGroundEdges;\n"
        "varying float vRockRise;\n"
        "uniform int uSurface;\n"
        "void main(){vWorld=gl_Vertex.xz;vMaskUV=gl_MultiTexCoord0.xy;vCoastUV=gl_MultiTexCoord3.xy;vColour=uSurface==1?vec4(0.0,0.0,0.0,gl_Color.r):gl_Color;vGroundEdges=gl_MultiTexCoord1;"
        "vRockRise=uSurface==1?clamp((1.0-gl_MultiTexCoord2.x)/0.08,0.0,1.0):0.0;"
        "gl_Position=ftransform();gl_ClipVertex=gl_ModelViewMatrix*gl_Vertex;}\n";
    const char* fs = R"CBGLSL(#version 120
#extension GL_ARB_shader_texture_lod : require
uniform sampler2D uClear1,uClear2,uClear3,uWeights,uFeatureMask,uCoast;
uniform int uSurface;
uniform vec2 uGrid;
uniform vec4 uAtlas,uMean1,uMean2,uMean3,uLayouts,uMaskGeometry;
uniform float uMaskCell,uMaskColumns;
uniform float uTinted,uColumns,uSeed,uSaturation,uWorldScale,uSiteScale,uSolidFeatureGround,uGrassPalette;
varying float vRockRise;
varying vec2 vWorld,vMaskUV,vCoastUV;
varying vec4 vColour,vGroundEdges;

vec3 cbHash(vec2 id,float salt) {
    vec3 p=fract(vec3(id.x,id.y,id.x)*vec3(0.1031,0.1030,0.0973)
                  +vec3(salt*0.0317+uSeed*0.013));
    p+=dot(p,p.yxz+33.33);
    return fract((p.xxy+p.yzz)*p.zyx);
}
float cbNoise(vec2 p,float salt) {
    vec2 i=floor(p),f=fract(p);f=f*f*f*(f*(f*6.0-15.0)+10.0);
    return mix(mix(cbHash(i,salt).x,cbHash(i+vec2(1,0),salt).x,f.x),
               mix(cbHash(i+vec2(0,1),salt).x,cbHash(i+vec2(1,1),salt).x,f.x),f.y);
}
vec2 cbRotate(vec2 uv,float turn) {
    if(turn<0.5)return uv;
    if(turn<1.5)return vec2(-uv.y,uv.x);
    if(turn<2.5)return -uv;
    return vec2(uv.y,-uv.x);
}
vec3 cbPatch(sampler2D material,vec2 id,float salt,float count,vec3 mean,
              vec2 dx,vec2 dy) {
    vec3 h=cbHash(id,salt+41.3);
    float turn=floor(cbHash(id,salt+73.1).y*4.0),layout=floor(h.z*count);
    // Not mod(layout,uColumns): a card that divides by multiplying with 1/3 (the Steam
    // Deck's) makes 3/3 a hair less than one, so mod(3,3) is 3. That tile is off the
    // atlas, whose clamped edge then lay over a quarter of the desert as stripes.
    float row=floor((layout+0.5)/uColumns);
    vec2 tile=vec2(layout-row*uColumns,row);
    vec2 uv=fract(cbRotate(vWorld*uWorldScale,turn)+h.xy);
    vec2 ratio=vec2(uAtlas.x)/uAtlas.zw;
    vec2 atlasUV=(tile*uAtlas.y+vec2(64.0)+uv*uAtlas.x)/uAtlas.zw;
    vec3 fine=texture2DGradARB(material,atlasUV,cbRotate(dx,turn)*ratio,
                                                  cbRotate(dy,turn)*ratio).rgb;
    // Keep the full authored albedo: grass blades, mineral colour and local contrast.
    return fine;
}
vec3 cbMaterial(sampler2D material,float salt,float count,vec3 mean,
                 vec2 dx,vec2 dy) {
    // Crop below the source's internal two-cell repeat. Large stochastic regions
    // still revealed multiple copies of the same source motif inside one region.
    // This changes site spacing, not source texel density or the family/clump field.
    float angle=salt*0.137;
    mat2 rot=mat2(cos(angle),sin(angle),-sin(angle),cos(angle));
    vec2 p=rot*vWorld/((0.47+fract(salt*0.719)*0.19)*uSiteScale)+vec2(salt*0.419,salt*0.137);
    p+=1.9*vec2(cbNoise(p*0.237+vec2(7.1,17.3),salt+2.0)-0.5,
                 cbNoise(p*0.193+vec2(31.7,5.3),salt+7.0)-0.5);
    vec2 base=floor(p);
    vec4 distances=vec4(1.0e8);
    vec2 a=base,b=base,c=base,d=base;
    // The four nearest jittered sites, even at cell boundaries, are within the 5x5 cells
    // round this one. The fourth has zero weight, so changing the nearest set is continuous.
    // The inner nine are asked first: a site keeps a tenth of a cell from its cell's edge, so
    // none of the outer ring is nearer than 1.1 plus the way to this cell's own edge, and the
    // seven of the ring on this side are asked only when the fourth is farther than that. The
    // nine on the far side were never among the four in sixty million random cases.
#define CB_SITE(X,Y) {vec2 id=base+vec2(X,Y);\
        vec2 delta=p-(id+vec2(0.5)+(cbHash(id,salt).xy-vec2(0.5))*0.8);float q=dot(delta,delta);\
        if(q<distances.x) { distances=vec4(q,distances.xyz);d=c;c=b;b=a;a=id; }\
        else if(q<distances.y) { distances=vec4(distances.x,q,distances.yz);d=c;c=b;b=id; }\
        else if(q<distances.z) { distances=vec4(distances.xy,q,distances.z);d=c;c=id; }\
        else if(q<distances.w) { distances.w=q;d=id; }}
    CB_SITE(-1.0,-1.0) CB_SITE(0.0,-1.0) CB_SITE(1.0,-1.0)
    CB_SITE(-1.0, 0.0) CB_SITE(0.0, 0.0) CB_SITE(1.0, 0.0)
    CB_SITE(-1.0, 1.0) CB_SITE(0.0, 1.0) CB_SITE(1.0, 1.0)
    vec2 f=p-base,edge=min(f,1.0-f);
    float ring=1.1+min(edge.x,edge.y);
    if(distances.w>ring*ring) {
        vec2 o=vec2(f.x<0.5?-2.0:2.0,f.y<0.5?-2.0:2.0);
        CB_SITE(o.x,-1.0) CB_SITE(o.x,0.0) CB_SITE(o.x,1.0)
        CB_SITE(-1.0,o.y) CB_SITE(0.0,o.y) CB_SITE(1.0,o.y) CB_SITE(o.x,o.y)
    }
    vec3 w=max(vec3(distances.w)-distances.xyz,vec3(0));
    w/=max(max(w.x,max(w.y,w.z)),0.0000001);
    // Compact smooth joins preserve a single source copy through most of each patch.
    w*=w;w*=w;w*=w;
    float total=dot(w,vec3(1));w=total>0.0000001?w/total:vec3(1,0,0);
    vec3 colour=cbPatch(material,a,salt,count,mean,dx,dy)*w.x
               +cbPatch(material,b,salt,count,mean,dx,dy)*w.y
               +cbPatch(material,c,salt,count,mean,dx,dy)*w.z;
    // Grass families share a living-green midpoint. Keep their authored detail,
    // but do not amplify blended dark samples below zero: the old variance gain
    // clipped them to black and made islands beside the paler soil-rich family.
    if(uGrassPalette>0.5) {
        return colour*mix(vec3(1),vec3(0.140,0.245,0.050)/max(mean,vec3(0.025)),0.75);
    }
    float gain=min(1.5,inversesqrt(max(dot(w,w),0.000001)));
    return clamp(mean+(colour-mean)*gain,0.0,1.0);
}
float cbExposedGround(float encoded,vec2 uv,float distanceToEdge) {
    if(encoded<0.5 || distanceToEdge>=0.12)return 0.0;
    float slot=encoded-1.0;
    float row=floor((slot+0.5)/uMaskColumns);       // as in cbPatch
    vec2 tile=vec2(slot-row*uMaskColumns,row);
    vec2 st=(tile*uMaskGeometry.z+vec2(uMaskGeometry.w)+uv*uMaskCell)/uMaskGeometry.xy;
    return texture2D(uFeatureMask,st).r*(1.0-smoothstep(0.0,0.12,distanceToEdge));
}
void main() {
    vec2 dx=dFdx(vWorld*uWorldScale),dy=dFdy(vWorld*uWorldScale);
    vec3 m=texture2D(uWeights,vWorld/uGrid).rgb;m.rg/=max(1.0,m.r+m.g);
    float g=max(0.0,1.0-m.r-m.g);vec3 colour=vec3(0);
    // Explicit gradients permit coherent branches: pure regions sample one family.
    if(g>0.00001)colour+=cbMaterial(uClear1,1.7,uLayouts.x,uMean1.rgb,dx,dy)*g;
    if(m.r>0.00001)colour+=cbMaterial(uClear2,17.3,uLayouts.y,uMean2.rgb,dx,dy)*m.r;
    if(m.g>0.00001)colour+=cbMaterial(uClear3,39.1,uLayouts.z,uMean3.rgb,dx,dy)*m.g;
    if(uGrassPalette>0.5) {
        float y=dot(colour,vec3(0.2126,0.7152,0.0722));
        colour=mix(vec3(y),colour,uSaturation);
        // A soft material toe retains grain in the dark grass before lighting.
        // Apply it before corner shade/visibility so shroud and cast shade stay dark.
        vec3 green=vec3(0.140,0.245,0.050);
        green=mix(vec3(dot(green,vec3(0.2126,0.7152,0.0722))),green,uSaturation);
        vec3 chroma=mix(green/dot(green,vec3(0.2126,0.7152,0.0722)),
                        colour/max(y,0.001),smoothstep(0.0,0.035,y));
        colour=chroma*(0.110+0.700*y);
        colour=max(colour-vColour.rgb*uTinted,vec3(0))*vColour.a;
    } else {
        colour=max(colour-vColour.rgb*uTinted,vec3(0))*vColour.a;
        float luminance=dot(colour,vec3(0.2126,0.7152,0.0722));
        colour=mix(vec3(luminance),colour,uSaturation);
    }
    vec4 feature=texture2D(uFeatureMask,vMaskUV);
    // Only authored Desert rock cells sample their neighbour's ground coverage. A
    // continuing cliff keeps its existing matte across the shared cell edge.
    vec2 local=(mod(vMaskUV*uMaskGeometry.xy,vec2(uMaskGeometry.z))
                -vec2(uMaskGeometry.w))/uMaskCell;
    float exposed=max(max(cbExposedGround(vGroundEdges.x,vec2(1.0,local.y),local.x),
                          cbExposedGround(vGroundEdges.y,vec2(0.0,local.y),1.0-local.x)),
                      max(cbExposedGround(vGroundEdges.z,vec2(local.x,1.0),local.y),
                          cbExposedGround(vGroundEdges.w,vec2(local.x,0.0),1.0-local.y)));
    // Saved mattes retain full cliffs; only authored shore/river records provide
    // neighbouring ground slots, to feather an otherwise rectangular termination.
    vec2 maskTile=floor(vMaskUV*uMaskGeometry.xy/uMaskGeometry.z);
    // Only source shore/river records opt in; continuing rock samples zero
    // ground on the neighbouring face and keeps its full native contour.
    feature.r=max(feature.r,exposed);
    // The physical clear overlay must use the same saved land cut as colour.
    // Otherwise it paints grass over the newly depth-separated water holes.
    if(uSurface==1)feature.r=min(feature.r,texture2D(uCoast,vCoastUV).a);
    feature.a=mix(feature.a,128.0/255.0,exposed);
    // An explicit snow feature matte is authoritative inside its cell. Blending it
    // back toward the old painting at an eligibility boundary resurrected drift.
    float solid=uSolidFeatureGround*step(0.5,maskTile.x+maskTile.y);
    gl_FragColor=vec4(colour*(feature.a*(255.0/128.0)),mix(m.b,1.0,solid)*feature.r);
}
)CBGLSL";
    GLuint v = fx_compile(GL_VERTEX_SHADER, vs, "clear-blend-vs");
    if (!v) return 0;
    GLuint f = fx_compile(GL_FRAGMENT_SHADER, fs, "clear-blend-fs");
    if (!f) { fx_glDeleteShader(v); return 0; }
    GLuint p = fx_glCreateProgram();
    fx_glAttachShader(p, v); fx_glAttachShader(p, f); fx_glLinkProgram(p);
    GLint ok = 0; fx_glGetProgramiv(p, GL_LINK_STATUS, &ok);
    fx_glDeleteShader(v); fx_glDeleteShader(f);
    if (!ok) {
        char log[2048] = {0}; GLsizei n = 0;
        if (fx_glGetProgramInfoLog) fx_glGetProgramInfoLog(p, sizeof log - 1, &n, log);
        fprintf(stderr, "CLEARBLEND|shader refused|%s\n", log);
        fx_glDeleteProgram(p); return 0;
    }
    return p;
}

bool cb_load(void)
{
    ClearBlendState& B = g_clearBlend;
    const std::string theater = g_raModule && !strcmp(g_pack.theater,"RASNOW") ? "RA_SNOW"
        : !strcmp(g_pack.theater,"DESERT") ? "DESERT" : !strcmp(g_pack.theater,"SAND") ? "SAND" : "TEMPERAT";
    if (B.tried && B.theater != theater) clear_blend_free();
    if (B.tried) return B.ok;
    if (!clear_blend_requested() || !fx_gl_ready) return false;
    B.tried = true; B.theater = theater;
    const char* path = clear_blend_path();
    FILE* file = fopen(path, "rb");
    if (!file) { fprintf(stderr, "CLEARBLEND|no pack|%s\n", path); return false; }
    unsigned char header[28];
    bool valid = fread(header, 1, sizeof header, file) == sizeof header;
    unsigned version = 0, cell = 0, width = 0, count = 0;
    unsigned layoutCounts[3]={1,1,1};
    if (valid) {
        version = cb_u32(header + 8); cell = cb_u32(header + 12);
        width = cb_u32(header + 16); count = cb_u32(header + 20);
        valid = !memcmp(header, "C3DCLR\0\0", 8)
             && ((version == 1 && count == 3) || (version == 2 && count == 15)
                 || (version == 3 && count >= 3 && count <= 24))
             && cell >= 24 && cell <= 240 && cell % 24 == 0
             && (width == 4 * cell || width == 8 * cell);
    }
    if(valid && version==2)layoutCounts[0]=layoutCounts[1]=layoutCounts[2]=5;
    if(valid && version==3) {
        unsigned char counts[12];valid=fread(counts,1,12,file)==12;
        if(valid)for(int k=0;k<3;++k)layoutCounts[k]=cb_u32(counts+4*k);
        valid=valid && layoutCounts[0]>=1 && layoutCounts[0]<=8
                    && layoutCounts[1]>=1 && layoutCounts[1]<=8
                    && layoutCounts[2]>=1 && layoutCounts[2]<=8
                    && layoutCounts[0]+layoutCounts[1]+layoutCounts[2]==count;
    }
    std::vector<unsigned char> rgb;
    if (valid) {
        rgb.resize((size_t)width * width * 3 * count);
        valid = fread(&rgb[0], 1, rgb.size(), file) == rgb.size() && fgetc(file) == EOF;
    }
    fclose(file);
    if (!valid) { fprintf(stderr, "CLEARBLEND|invalid pack|%s\n", path); return false; }
    B.variants=1;
    for(int k=0;k<3;++k) { B.layouts[k]=(int)layoutCounts[k];B.variants=std::max(B.variants,B.layouts[k]); }

    B.columns = std::min(3,B.variants); B.rows = (B.variants + B.columns - 1) / B.columns;
    B.pitch = (int)width + 128; B.atlasW = B.pitch * B.columns; B.atlasH = B.pitch * B.rows;
    GLint units = 0, maxSize = 0;
    glGetIntegerv(GL_MAX_TEXTURE_IMAGE_UNITS, &units);
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maxSize);
    if (units < 5 || B.atlasW > maxSize || B.atlasH > maxSize) {
        fprintf(stderr, "CLEARBLEND|driver refused|units=%d max=%d\n", units, maxSize);
        return false;
    }
    const char* extensions = (const char*)glGetString(GL_EXTENSIONS);
    if (!extensions || !strstr(extensions, "GL_ARB_shader_texture_lod")) {
        fprintf(stderr, "CLEARBLEND|driver refused|stochastic sampling needs GL_ARB_shader_texture_lod\n");
        return false;
    }
    B.program = cb_program();
    if (!B.program) return false;
    GLint align = 4; glGetIntegerv(GL_UNPACK_ALIGNMENT, &align);
    glPushAttrib(GL_TEXTURE_BIT);
    glActiveTexture(GL_TEXTURE0);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    bool uploaded = true;
    size_t fieldOffset=0;
    for (int k = 0; k < 3; ++k) {
        glGenTextures(1, &B.material[k]);
        if (!B.material[k]) { uploaded = false; break; }
        glBindTexture(GL_TEXTURE_2D, B.material[k]);
        const size_t pixels=(size_t)B.layouts[k]*width*width;
        double sums[3]={0,0,0};
        for(size_t p=0;p<pixels;++p)for(int c=0;c<3;++c)sums[c]+=rgb[(fieldOffset+p)*3+c];
        for(int c=0;c<3;++c)B.means[k][c]=(float)(sums[c]/(255.0*pixels));
        if (!cb_upload_family(&rgb[fieldOffset*3],
                               (int)width, B.layouts[k], B.columns, B.rows)) {
            uploaded = false; break;
        }
        fieldOffset+=pixels;
    }
    glPixelStorei(GL_UNPACK_ALIGNMENT, align);
    glPopAttrib();
    if (!uploaded) {
        clear_blend_free(); g_clearBlend.tried = true; g_clearBlend.theater = theater;
        fprintf(stderr, "CLEARBLEND|driver refused|incomplete material mip allocation\n");
        return false;
    }
    B.seed = cb_u32(header + 24); B.cell=(int)cell; B.width = (int)width; B.ok = true;
    fprintf(stderr, "CLEARBLEND|pack valid|%s|v%u|%u a cell|%ux%u|%u RGB fields|%u seed|"
                    "layouts=%d,%d,%d|atlas=%dx%d|sampling=warped-nearest-sites|detail=source-preserving\n",
             path, version, cell, width, width, count, B.seed, B.layouts[0], B.layouts[1], B.layouts[2], B.atlasW, B.atlasH);
    return true;
}

bool clear_blend_prepare(int width, int height,
                                const std::vector<unsigned char>& eligible, unsigned mapSeed,
                                float saturation)
{
    if (!cb_load() || g_clearBlend.fieldFailed) return false;
    ClearBlendState& B = g_clearBlend;
    B.saturation=std::isfinite(saturation)?std::max(0.0f,std::min(1.5f,saturation)):0.70f;
    if (width <= 0 || height <= 0 || width > 256 || height > 256
        || eligible.size() != (size_t)width * height) return false;
    const unsigned seed = clear_blend_hash(B.seed ^ mapSeed);
    const unsigned sig = cb_mask_signature(width, height, eligible, seed);
    if (B.weights && B.fieldSignature == sig && B.gridW == width && B.gridH == height) return true;
    ClearBlendField field = cb_make_field(width, height, eligible, seed);
    if((B.theater=="DESERT" || B.theater=="SAND"))cb_desert_material_weights(field,seed);
    if (field.rgba.empty()) return false;
    GLint maxSize = 0; glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maxSize);
    if (field.w > maxSize || field.h > maxSize) return false;
    glPushAttrib(GL_TEXTURE_BIT);
    glActiveTexture(GL_TEXTURE0);
    if (!B.weights) glGenTextures(1, &B.weights);
    if (!B.weights) {
        glPopAttrib(); B.fieldFailed = true;
        fprintf(stderr, "CLEARBLEND|driver refused|no weight texture name\n");
        return false;
    }
    glBindTexture(GL_TEXTURE_2D, B.weights);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, field.w, field.h, 0, GL_RGBA,
                 GL_UNSIGNED_BYTE, &field.rgba[0]);
    GLint actualW = 0, actualH = 0;
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &actualW);
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &actualH);
    glPopAttrib();
    if (!B.weights || actualW != field.w || actualH != field.h) {
        if (B.weights) glDeleteTextures(1, &B.weights);
        B.weights = 0; B.fieldFailed = true;
        fprintf(stderr, "CLEARBLEND|driver refused|incomplete weight allocation\n");
        return false;
    }
    B.gridW = width; B.gridH = height; B.fieldSignature = sig;B.control=field.rgba;
    clear_blend_gpu_release(B);
    B.geometry.assign((size_t)width * height * 6 * 3, 0);
    B.colours.assign((size_t)width * height * 6 * 4, 0);
    B.maskUV.assign((size_t)width * height * 6 * 2, 0);
    B.groundEdges.assign((size_t)width * height * 6 * 4, 0);
    B.heights.assign((size_t)width * height * 4, 0);
    B.known.assign((size_t)width * height, 0);
    int eligibleCount = 0;
    for (size_t i = 0; i < eligible.size(); ++i) eligibleCount += eligible[i] != 0;
    double mix[3] = {0, 0, 0}, covered = 0;
    for (size_t i = 0; i < field.rgba.size(); i += 4) {
        const double a = field.rgba[i + 2] / 255.0;
        const double w2 = field.rgba[i] / 255.0, w3 = field.rgba[i + 1] / 255.0;
        mix[0] += a * (1 - w2 - w3); mix[1] += a * w2; mix[2] += a * w3; covered += a;
    }
    const double norm = covered > 0 ? 100.0 / covered : 0;
    fprintf(stderr, "CLEARBLEND|field|%dx%d|eligible=%d|seed=%u|hash=%u|regions=%d,%d|"
                    "control=%dx%d|mix=%.1f,%.1f,%.1f\n",
             width, height, eligibleCount, seed, sig, field.clumps[0], field.clumps[1],
             field.w, field.h, mix[0] * norm, mix[1] * norm, mix[2] * norm);
    const char* dump = getenv("OPENCNC3D_CLEARBLEND_DUMP");
    if (dump && *dump) {
        FILE* f = fopen(dump, "wb");
        if (f) {
            fprintf(f, "P6\n%d %d\n255\n", field.w, field.h);
            for (size_t i = 0; i < field.rgba.size(); i += 4) {
                const unsigned w2 = field.rgba[i], w3 = field.rgba[i + 1];
                const unsigned a = field.rgba[i + 2];
                const unsigned char rgb[3] = {(unsigned char)((255 - w2 - w3) * a / 255),
                    (unsigned char)(w2 * a / 255), (unsigned char)(w3 * a / 255)};
                fwrite(rgb, 1, 3, f);
            }
            fclose(f); fprintf(stderr, "CLEARBLEND|control dump|%s\n", dump);
        }
    }
    return true;
}

bool clear_blend_grass_colour(int x,int z,unsigned char* colour)
{
    const ClearBlendState& B=g_clearBlend;
    if(B.theater != "TEMPERAT" || !B.ok || B.control.empty() || x<0 || z<0 || x>=B.gridW || z>=B.gridH)return false;
    const int sw=B.gridW*4;
    float w2=0,w3=0,coverage=0;
    // Average the central four control samples of this cell, matching bilinear use.
    for(int j=1;j<=2;++j)for(int i=1;i<=2;++i) {
        const unsigned char* q=&B.control[((size_t)(z*4+j)*sw+x*4+i)*4];
        w2+=q[0]/1020.0f;w3+=q[1]/1020.0f;coverage+=q[2]/1020.0f;
    }
    if(coverage<=0)return false;
    float mixed[3];
    const float target[3]={0.140f,0.245f,0.050f};
    for(int c=0;c<3;++c) {
        mixed[c]=0;
        const float weight[3]={1-w2-w3,w2,w3};
        for(int k=0;k<3;++k) {
            const float mean=B.means[k][c];
            const float gain=0.25f+0.75f*target[c]/std::max(mean,0.025f);
            mixed[c]+=255*mean*gain*weight[k];
        }
    }
    const float luminance=mixed[0]*0.2126f+mixed[1]*0.7152f+mixed[2]*0.0722f;
    for(int c=0;c<3;++c) {
        // Same material toe and saturation as cb_program, before blade lighting.
        const float value=(luminance+(mixed[c]-luminance)*B.saturation)
                           *(0.110f*255+0.700f*luminance)/std::max(luminance,0.001f);
        colour[c]=(unsigned char)std::floor(std::max(0.0f,std::min(255.0f,
                            value*coverage+colour[c]*(1-coverage)))+0.5f);
    }
    return true;
}

void clear_blend_draw(const std::vector<ClearBlendCell>& cells, bool tinted)
{
    ClearBlendState& B = g_clearBlend;
    if (!B.ok || !B.weights || cells.empty()) return;
    terrain_grass_masks_ensure();
    /* The shader generates continuous world UVs. Positions stay cached at stable cell
       indices; camera changes only assemble a list of which triangles to draw. */
    static std::vector<unsigned> indices;
    indices.clear(); indices.reserve(cells.size() * 6);
    const int corner[6] = {0, 3, 1, 1, 3, 2};
    const float dx[4] = {0, 1, 1, 0}, dz[4] = {0, 0, 1, 1};
    for (size_t i = 0; i < cells.size(); ++i) {
        const ClearBlendCell& c = cells[i];
        // A raised cell replaces the native slab. Painting both leaves a second
        // cliff silhouette below the displaced foot and tears at template joins.
        if (terrain_surface_has_cell(c.x,c.z)) continue;
        if (c.x < 0 || c.z < 0 || c.x >= B.gridW || c.z >= B.gridH) continue;
        const size_t ci = (size_t)c.z * B.gridW + c.x;
        const bool changed = !B.known[ci]
            || memcmp(&B.heights[ci * 4], c.height, sizeof c.height) != 0;
        for (int j = 0; j < 6; ++j) {
            const int k = corner[j]; const size_t vi = ci * 6 + j;
            float uv[2];terrain_grass_mask_uv(c.grassMask,dx[k],dz[k],uv);
            if(memcmp(&B.maskUV[vi*2],uv,sizeof uv)) {
                memcpy(&B.maskUV[vi*2],uv,sizeof uv);clear_blend_gpu_dirty(B,2,vi*2,vi*2+2);
            }
            if(memcmp(&B.groundEdges[vi*4],c.groundEdges,sizeof c.groundEdges)) {
                memcpy(&B.groundEdges[vi*4],c.groundEdges,sizeof c.groundEdges);clear_blend_gpu_dirty(B,3,vi*4,vi*4+4);
            }
            indices.push_back((unsigned)vi);
            if (changed) {
                B.geometry[vi * 3] = c.x + dx[k];
                B.geometry[vi * 3 + 1] = c.height[k]; B.geometry[vi * 3 + 2] = c.z + dz[k];
                clear_blend_gpu_dirty(B,0,vi*3,vi*3+3);
            }
            const float colour[4]={c.tint[k][0]/255.0f,c.tint[k][1]/255.0f,c.tint[k][2]/255.0f,c.light[k]};
            if(memcmp(&B.colours[vi*4],colour,sizeof colour)) {
                memcpy(&B.colours[vi*4],colour,sizeof colour);clear_blend_gpu_dirty(B,1,vi*4,vi*4+4);
            }
        }
        if (changed) { memcpy(&B.heights[ci * 4], c.height, sizeof c.height); B.known[ci] = 1; }
    }
    typedef void (APIENTRY *BindBuffer)(GLenum, GLuint);
    static BindBuffer bindBuffer = (BindBuffer)SDL_GL_GetProcAddress("glBindBuffer");
    if (!bindBuffer) bindBuffer = (BindBuffer)SDL_GL_GetProcAddress("glBindBufferARB");
    if (!bindBuffer) return;      /* original ground already drew */
    GLint oldProgram = 0; glGetIntegerv(GL_CURRENT_PROGRAM, &oldProgram);
    const GLuint oldBuffer = gls_array_binding();
    const bool gpu=clear_blend_gpu_upload(B);
    GLint oldElement = 0; glGetIntegerv(0x8895 /* GL_ELEMENT_ARRAY_BUFFER_BINDING */, &oldElement);
    glPushAttrib(GL_ALL_ATTRIB_BITS);
    glPushClientAttrib(GL_CLIENT_VERTEX_ARRAY_BIT);
    glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL); glDepthMask(GL_FALSE);
    glDisable(GL_ALPHA_TEST); glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_POLYGON_OFFSET_FILL); glPolygonOffset(-1.0f, -1.0f);
    for (int k = 0; k < 4; ++k) {
        glActiveTexture(GL_TEXTURE0 + k);
        glBindTexture(GL_TEXTURE_2D, k == 3 ? B.weights : B.material[k]);
    }
    glActiveTexture(GL_TEXTURE0+4);
    glBindTexture(GL_TEXTURE_2D,g_terrainGrassMasks.texture);
    fx_glUseProgram(B.program);
    fx_set1i(B.program,"uSurface",0);
    fx_set1i(B.program,"uFeatureMask",4);
    const TerrainGrassMasks& M=g_terrainGrassMasks;
    const float maskGeometry[4]={(float)M.width,(float)M.height,(float)M.pitch,(float)M.gutter};
    fx_set4fv(B.program,"uMaskGeometry",1,maskGeometry);
    fx_set1f(B.program,"uMaskCell",(float)M.cell);
    fx_set1f(B.program,"uMaskColumns",(float)M.columns);
    fx_set1i(B.program, "uClear1", 0); fx_set1i(B.program, "uClear2", 1);
    fx_set1i(B.program, "uClear3", 2); fx_set1i(B.program, "uWeights", 3);
    fx_set2f(B.program, "uGrid", (float)B.gridW, (float)B.gridH);
    fx_set1f(B.program, "uTinted", tinted ? 1.0f : 0.0f);
    fx_set1f(B.program, "uSaturation", B.saturation);
    fx_set1f(B.program, "uGrassPalette", B.theater=="TEMPERAT" && !fx_snow_terrain()?1.0f:0.0f);
    fx_set1f(B.program, "uSolidFeatureGround", (B.theater=="RA_SNOW" || (B.theater=="DESERT" || B.theater=="SAND"))?1.0f:0.0f);
    const float atlas[4] = {(float)B.width, (float)B.pitch, (float)B.atlasW, (float)B.atlasH};
    fx_set4fv(B.program, "uAtlas", 1, atlas);
    const float layouts[4]={(float)B.layouts[0],(float)B.layouts[1],(float)B.layouts[2],0};
    fx_set4fv(B.program,"uLayouts",1,layouts);
    fx_set4fv(B.program,"uMean1",1,B.means[0]);
    fx_set4fv(B.program,"uMean2",1,B.means[1]);
    fx_set4fv(B.program,"uMean3",1,B.means[2]);
    fx_set1f(B.program, "uColumns", (float)B.columns);
    fx_set1f(B.program, "uWorldScale", B.cell/(float)B.width);
    fx_set1f(B.program, "uSiteScale", (B.theater=="DESERT" || B.theater=="SAND")?4.0f:1.0f);
    fx_set1f(B.program, "uSeed", (float)(B.seed & 65535u) * (1.0f / 97.0f));
    bindBuffer(GL_ARRAY_BUFFER, 0); g_glsArrayKnown = false;
    bindBuffer(0x8893 /* GL_ELEMENT_ARRAY_BUFFER */, 0); g_glsElement.i[0] = 0; g_glsElement.known = true;
    glDisableClientState(GL_NORMAL_ARRAY); glDisableClientState(GL_INDEX_ARRAY);
    glDisableClientState(GL_EDGE_FLAG_ARRAY);
    /* Enabled legacy arrays are still part of DrawElements' input state, even when
       this shader does not use them. They may belong to a shorter caller buffer. */
    for (int unit = 0; unit < g_glsClientLimit; ++unit) {
        glClientActiveTexture(GL_TEXTURE0 + unit);
        glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    }
    glClientActiveTexture(GL_TEXTURE0);
    glEnableClientState(GL_VERTEX_ARRAY); glEnableClientState(GL_COLOR_ARRAY);
    if(gpu)cbg_bind(B.gpu[0]);
    glVertexPointer(3, GL_FLOAT, 0, gpu?NULL:&B.geometry[0]);
    if(gpu)cbg_bind(B.gpu[1]);
    glColorPointer(4, GL_FLOAT, 0, gpu?NULL:&B.colours[0]);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    if(gpu)cbg_bind(B.gpu[2]);
    glTexCoordPointer(2,GL_FLOAT,0,gpu?NULL:&B.maskUV[0]);
    glClientActiveTexture(GL_TEXTURE1);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    if(gpu)cbg_bind(B.gpu[3]);
    glTexCoordPointer(4,GL_FLOAT,0,gpu?NULL:&B.groundEdges[0]);
    glClientActiveTexture(GL_TEXTURE0);
    if(!indices.empty())glDrawElements(GL_TRIANGLES, (GLsizei)indices.size(), GL_UNSIGNED_INT, &indices[0]);
    if(gpu){g_cbGpuDraws++;cbg_bind(0);}
    terrain_surface_clear_draw(cells);
    glPopClientAttrib();
    bindBuffer(GL_ARRAY_BUFFER, oldBuffer); g_glsArray = oldBuffer; g_glsArrayKnown = true;
    bindBuffer(0x8893 /* GL_ELEMENT_ARRAY_BUFFER */, (GLuint)oldElement);
    g_glsElement.i[0] = oldElement; g_glsElement.known = true;
    fx_glUseProgram((GLuint)oldProgram);
    glPopAttrib();
}

/* ---------- foundation_draw.h ---------- */

size_t g_foundationDrawn[3]={0,0,0};

const std::vector<FoundationStep>& foundation_steps_now()
{
    static std::vector<FoundationStep> steps;
    static unsigned gen=0,epoch=0;
    if(gen!=g_groundGen||epoch!=g_padEpoch) {
        steps.clear();
        if(g_foundationGen==g_groundGen&&!g_pack.corner.empty())steps=g_foundations.steps(g_pack.corner.data());
        gen=g_groundGen;epoch=g_padEpoch;
    }
    return steps;
}

/* Closed vertical terrain faces between the independent cell planes. They reuse
   the higher cell's existing ground artwork: no authored assets or palettes are
   introduced. The same triangles enter colour, normal, depth and reflection
   passes. Native water holes remain open; submerged dock cells are not earth. */
void foundation_steps_draw(int mode) // 0 colour, 1 encoded normals, 2 depth
{
    g_foundationDrawn[mode]=0;
    const auto& steps=foundation_steps_now();
    if(steps.empty()||ra3d_flat_ground())return;
    static unsigned mapGen=0;static std::vector<int> of;
    if(mapGen!=g_groundGen||of.size()!=(size_t)g_gridW*g_gridH) {
        of.assign((size_t)g_gridW*g_gridH,-1);
        for(size_t i=0;i<g_pack.cell.size();++i) {
            const PackCell& c=g_pack.cell[i];
            if(c.x>=0&&c.y>=0&&c.x<g_gridW&&c.y<g_gridH)of[(size_t)c.y*g_gridW+c.x]=(int)i;
        }
        mapGen=g_groundGen;
    }
    static std::vector<ImmVert> verts;verts.clear();GLuint texture=0;
    for(const FoundationStep& s:steps) {
        const int nx=s.x+(s.axis==0),nz=s.z+(s.axis==1);
        if(!cell_shown(s.x,s.z)&&!cell_shown(nx,nz))continue;
        const bool a=(int)s.a0+s.a1>=(int)s.b0+s.b1;
        const int sx=a?s.x:nx,sz=a?s.z:nz;
        const int ci=of[(size_t)sz*g_gridW+sx];
        if(ci<0||g_pack.cell[ci].holes)continue;
        float uv[4]={0,0,1,1};
        if(mode==0) {
            if(g_raModule) {if(!ra3d_foundation_material(sx,sz,&texture,uv))continue;}
            else {
                const PackTex& t=g_pack.tex[terrain_atlas_index()];const PackCell& c=g_pack.cell[ci];
                texture=t.gl;
                uv[0]=c.u0*(float)t.uw/t.w;uv[1]=c.v0*(float)t.uh/t.h;
                uv[2]=c.u1*(float)t.uw/t.w;uv[3]=c.v1*(float)t.uh/t.h;
            }
        }
        float P[4][3];s.vertices(g_terrainBase,P);
        const int order[6]={0,1,2,2,1,3};
        const float sign=a?1.0f:-1.0f;
        for(int j:order) {
            const bool endVertex=(j&1)!=0,upperVertex=j>=2;
            float r=1,g=1,b=1;
            if(mode==1) {r=s.axis==0?0.5f+0.5f*sign:0.5f;g=0.5f;b=s.axis==1?0.5f+0.5f*sign:0.5f;}
            else if(mode==0) {
                const int cx=(int)P[j][0],cz=(int)P[j][2];
                r=g=b=(fx_unified_lighting()?160.0f/255.0f:terrain_shade(cx,cz))*shroud_corner_vis(cx,cz);
            }
            imm_put(verts,P[j][0],P[j][1],P[j][2],endVertex?uv[2]:uv[0],upperVertex?uv[1]:uv[3],r,g,b,1);
        }
    }
    if(verts.empty())return;
    g_foundationDrawn[mode]=verts.size()/6;
    glActiveTexture(GL_TEXTURE0);
    glPushAttrib(GL_ENABLE_BIT|GL_TEXTURE_BIT|GL_CURRENT_BIT|GL_COLOR_BUFFER_BIT);
    glActiveTexture(GL_TEXTURE1);glDisable(GL_TEXTURE_2D);glActiveTexture(GL_TEXTURE0);
    glDisable(GL_CULL_FACE);glDisable(GL_BLEND);glDisable(GL_ALPHA_TEST);
    if(mode==0) {glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,texture);glTexEnvi(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,GL_MODULATE);}
    else glDisable(GL_TEXTURE_2D);
    imm_draw_triangles(verts,false);
    glPopAttrib();
}

/* ---------- coast_mask.h ---------- */

void coast_masks_ensure(void)
{
    CoastMasks& M=g_coastMasks;
    const std::string theater=!strcmp(g_pack.theater,"DESERT")?"DESERT":!strcmp(g_pack.theater,"SAND")?"SAND"
        :!strcmp(g_pack.theater,"WINTER")?"WINTER":!strcmp(g_pack.theater,"SNOW")?"SNOW":"TEMPERAT";
    if(M.tried&&M.theater==theater)return;
    M=CoastMasks();M.tried=true;M.theater=theater;
    std::vector<unsigned char> d;std::string path;
    const char* overridePath=getenv("OPENCNC3D_COASTMASK");
    if(overridePath&&(!strcmp(overridePath,"off")||!strcmp(overridePath,"none")))return;
    const char* roots[]={"","game/","../game/","../"};
    for(size_t i=0;i<sizeof roots/sizeof roots[0];i++) {
        path=overridePath&&*overridePath?overridePath:std::string(roots[i])+"coastmask_"+theater+".pack";
        FILE* f=fopen(path.c_str(),"rb");if(!f)continue;
        fseek(f,0,SEEK_END);long size=ftell(f);
        if(size>=20&&size<=96L*1024*1024&&fseek(f,0,SEEK_SET)==0) {
            d.resize((size_t)size);if(fread(&d[0],1,d.size(),f)!=d.size())d.clear();
        }
        fclose(f);break;
    }
    if(d.empty())return;
    unsigned cell=0,count=0;
    bool valid=d.size()>=20&&!memcmp(&d[0],"C3DCOAS\0",8)&&rt_le32(&d[8])==1;
    if(valid){cell=rt_le32(&d[12]);count=rt_le32(&d[16]);valid=cell>=24&&cell<=240&&count>0&&count<=4096&&d.size()==20+(size_t)count*24+(size_t)count*cell*cell;}
    if(valid)for(unsigned i=0;i<count;i++) {
        const unsigned char* k=&d[20+(size_t)i*24];char name[17];memcpy(name,k,16);name[16]=0;
        const unsigned tid=k[16]|(k[17]<<8),icon=k[18]|(k[19]<<8),var=k[20],game=k[21];
        if(!*name||var>3||game>1){valid=false;break;}
        if(game)M.ra[coast_ra_key(name,icon,var)]=i;else M.td[(tid<<16)|(icon<<2)|var]=i;
    }
    if(!valid){M.td.clear();M.ra.clear();fprintf(stderr,"COASTMASK|invalid|%s\n",path.c_str());return;}
    M.cell=(int)cell;M.alpha.assign(d.begin()+20+(size_t)count*24,d.end());
    M.wet.assign(count,0);
    for(unsigned i=0;i<count;i++)for(unsigned j=0;j<cell*cell;j++)
        if(M.alpha[(size_t)i*cell*cell+j]<128){M.wet[i]=1;break;}
    if(theater=="WINTER"||theater=="SNOW")
        fprintf(stderr,"COASTMASK|loaded|theater=%s|cells=%u|td=%lu|ra=%lu|cell=%u\n",theater.c_str(),count,(unsigned long)M.td.size(),(unsigned long)M.ra.size(),cell);
    else
        fprintf(stderr,"COASTMASK|loaded|cells=%u|td=%lu|ra=%lu|cell=%u\n",count,(unsigned long)M.td.size(),(unsigned long)M.ra.size(),cell);
}

bool coast_mask_apply(unsigned char* rgba,int w,int h,size_t row,int tid,const char* name,int icon,int var)
{
    coast_masks_ensure();const CoastMasks& M=g_coastMasks;
    if(w!=M.cell||h!=M.cell)return false;
    int slot=-1;
    if(name){auto i=M.ra.find(coast_ra_key(name,icon,var));if(i!=M.ra.end())slot=i->second;}
    else {auto i=M.td.find(((unsigned)tid<<16)|((unsigned)icon<<2)|var);if(i!=M.td.end())slot=i->second;}
    if(slot<0)return false;
    const unsigned char* a=&M.alpha[(size_t)slot*w*h];
    for(int y=0;y<h;y++)for(int x=0;x<w;x++)rgba[(size_t)y*row+x*4+3]=a[(size_t)y*w+x];
    return true;
}

/* ---------- ground_material_mod.h ---------- */

/* shoreBound: 1 when this frame's light pass bound the sea's shore field and its
   visibility mask (terrain_visibility_bind), which is when uTerrainWater means anything. */
void ground_material_uniforms(GLuint prog, int shoreBound)
{
    const int on = g_fx.ground_mat_on && fx_unified_lighting();
    fx_set1i(prog, "uGmOn", on ? 1 : 0);
    if (!on) return;
    const char* th = g_pack.theater;
    /* Snow is Red Alert's snow theater (and the editor's SNOW); desert and its sand
       variant are sand; temperate and winter, in either game, are grass. Red Alert's
       interior matches none of them and keeps the plain ground light. */
    const float snow  = strstr(th, "SNOW") ? 1.0f : 0.0f;
    const float sand  = (!strcmp(th, "DESERT") || !strcmp(th, "SAND")) ? 1.0f : 0.0f;
    const float grass = (strstr(th, "TEMP") || strstr(th, "WINTER")) ? 1.0f : 0.0f;
    fx_set3f(prog, "uGmTheater", snow, sand, grass);
    const float strength[4] = { g_fx.ground_snow, g_fx.ground_wet, g_fx.ground_sand,
                                g_fx.ground_grass };
    fx_set4fv(prog, "uGmStrength", 1, strength);
    fx_set1f(prog, "uGmSparkle", g_fx.ground_sparkle);   /* the snow's glints; sand's ride ground_sand */
    /* The band's width from cells into the shore field's units: the field holds a signed
       distance of +-WATER_FIELD_RANGE cells across 0 to 1. Its inner edge is the swash's
       inland reach, the same edge the terrain grade stands back from.
       ONLY WHERE THE GROUND ITSELF MEETS THE WATER. On Tiberian Dawn's Enhanced temperate
       coast the painted cut puts the whole beach on the water side of the field: the
       sea's own pass draws the sand there, and the first ground inland is grass. A band
       measured from that coast would land on the grass, so there it is off, and the
       beach's wetness belongs to the sea's shading. */
    const float range2 = 2.0f * WATER_FIELD_RANGE;
    const float width = (g_fx.ground_wet_width > 0.05f ? g_fx.ground_wet_width : 0.05f) / range2;
    const int groundShore = shoreBound && (water_src_ra() || !water_painted_cut_td());
    const float dryEdge = 0.5f - (g_fx.water_foam_cross + 0.25f) / range2;
    const float wet[4] = { width, groundShore ? 1.0f : 0.0f, dryEdge, 0.15f / range2 };
    fx_set4fv(prog, "uGmWet", 1, wet);
    /* The sky's tint on snow in shade: a clear sky's blue, scaled to luminance 1 so it
       moves the hue of the shade and not its brightness. */
    const float c[3] = { 0.72f, 0.90f, 1.32f };
    const float y = 0.2126f * c[0] + 0.7152f * c[1] + 0.0722f * c[2];
    fx_set3f(prog, "uGmSnowSky", c[0] / y, c[1] / y, c[2] / y);
    /* A look at the masks themselves, for tuning: OPENCNC3D_GROUND_MAT_VIEW=1 paints snow
       blue, sand orange, grass green and the wet band magenta over a dimmed picture; =2
       paints the shore field; =3 paints the art's relief (red), the albedo's luminance
       (green) and the stone weight (blue). An instrument only, off unless asked for, and
       read once. */
    static int view = -1;
    if (view < 0) { const char* e = getenv("OPENCNC3D_GROUND_MAT_VIEW"); view = e ? atoi(e) : 0; }
    fx_set1i(prog, "uGmView", view);
}

/* ---------- mottle_mod.h ---------- */

bool g_mottleReady = false;
bool g_mottleActive = false;
int  g_mottleDrawn = 0;
unsigned g_mottleSetGen = 0, g_mottleClearGen = 0;

bool mottle_load(const char* path)
{
    FILE* f = fopen(path, "rb");
    if (!f) return false;

    char magic[8];
    unsigned ver = 0, count = 0;
    if (fread(magic, 1, 8, f) != 8 || memcmp(magic, MOTTLE_MAGIC, 8)
        || fread(&ver, 4, 1, f) != 1 || fread(&count, 4, 1, f) != 1) {
        fprintf(stderr, "mottle: %s is not a mottle pack\n", path);
        fclose(f);
        return false;
    }
    /* A RANGE, not one number. A reader that accepts exactly the version it was written
       against turns every later pack into "not a mottle pack", which says nothing about
       what is actually wrong. */
    if (ver < MOTTLE_VER_MIN || ver > MOTTLE_VER_MAX) {
        fprintf(stderr, "mottle: %s is version %u; this build reads %d to %d\n",
                path, ver, MOTTLE_VER_MIN, MOTTLE_VER_MAX);
        fclose(f);
        return false;
    }

    for (unsigned i = 0; i < count; i++) {
        unsigned nlen = 0, levels = 0;
        char name[64];
        if (fread(&nlen, 4, 1, f) != 1 || nlen >= sizeof name) break;
        if (fread(name, 1, nlen, f) != nlen) break;
        name[nlen] = '\0';
        if (fread(&levels, 4, 1, f) != 1) break;

        MottlePatch p;
        p.name = name;
        p.side = 0;
        glGenTextures(1, &p.tex);
        glBindTexture(GL_TEXTURE_2D, p.tex);
        bool ok = true;
        long long bytes = 0;   /* this patch's levels on the card, for the memory ledger */
        for (unsigned l = 0; l < levels && ok; l++) {
            unsigned w = 0, h = 0, raw = 0, comp = 0;
            if (fread(&w, 4, 1, f) != 1 || fread(&h, 4, 1, f) != 1
                || fread(&raw, 4, 1, f) != 1 || fread(&comp, 4, 1, f) != 1) { ok = false; break; }
            std::vector<unsigned char> cbuf(comp), rbuf(raw);
            if (fread(&cbuf[0], 1, comp, f) != comp) { ok = false; break; }
            uLongf got = raw;
            if (uncompress(&rbuf[0], &got, &cbuf[0], comp) != Z_OK || got != raw) { ok = false; break; }
            if (l == 0) p.side = (int)w;
            glTexImage2D(GL_TEXTURE_2D, (GLint)l, GL_RGBA8, (GLsizei)w, (GLsizei)h, 0,
                         GL_RGBA, GL_UNSIGNED_BYTE, &rbuf[0]);
            bytes += (long long)w * h * 4;
        }
        if (!ok) { glDeleteTextures(1, &p.tex); break; }
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        /* CLAMPED, because a mottle is one patch and not a tiling field: a wrapped sample
           at the quad's edge would fetch the far side of the same photograph and put a
           hard seam exactly where the mask is trying to fade out. */
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, (GLint)levels - 1);
        g_mottle.push_back(p);
        memledger_add("mottle_gl", bytes);
    }
    glBindTexture(GL_TEXTURE_2D, 0);
    fclose(f);

    g_mottleReady = !g_mottle.empty();
    g_mottlePath = g_mottleReady ? path : "";
    g_mottleSetGen++;
    fprintf(stderr, "mottle: %s -- %d patches\n", path, (int)g_mottle.size());
    return g_mottleReady;
}

/* THE PATCHES GO BACK WITH THE MISSION. game_boot loads them every time, so without this
 * each mission start stacked another full set of textures on the last one: about 60 MB of
 * live heap per mission, which is what the app harness's memory trend caught. The clear
 * map goes too, and not only for the memory: it is rebuilt only when the grid SIZE
 * changes, so a second 64 by 64 map kept the first map's idea of where plain ground was
 * and laid patches over its roads. */
void mottle_free(void)
{
    for (size_t i = 0; i < g_mottle.size(); i++)
        glDeleteTextures(1, &g_mottle[i].tex);
    g_mottle.clear();
    memledger_bytes("mottle_gl", 0);
    g_mottlePath.clear();
    g_mottleClear.clear();
    g_mottleReady = false;
    g_mottleDrawn = 0;
    g_mottleActive = false;
    g_mottleSetGen++;
    g_mottleClearGen++;
}

/* Plain ground, per cell, worked out once for the pack rather than per frame. The clear
 * template is slots 0 to 15 in every theater's table and nothing else reaches under 16,
 * so this is one compare and needs no template lookup and no map read. */
void mottle_mark_clear(void)
{
    g_mottleClear.assign((size_t)g_gridW * g_gridH, 0);
    g_mottleClearGen++;
    if(g_raModule) {
        for(int y=0;y<g_gridH;y++) for(int x=0;x<g_gridW;x++) {
            int slot=-1;g_mottleClear[(size_t)y*g_gridW+x]=(ra3d_detail_cell(x,y,&slot)&1)?1:0;
        }
        return;
    }
    /* Desert has 31 atlas rows, Temperate 24. A fixed 24-row lookup can
       mistake the Desert second row for clear ground. */
    int nslots = 0;
    tt_table(g_pack.theater, &nslots);
    for (size_t i = 0; i < g_pack.cell.size(); i++) {
        const PackCell& c = g_pack.cell[i];
        if (c.x < 0 || c.y < 0 || c.x >= g_gridW || c.y >= g_gridH) continue;
        const int slot = ts_slot_of_cell(c, nslots);
        g_mottleClear[(size_t)c.y * g_gridW + c.x] = (slot >= 0 && slot < 16) ? 1 : 0;
    }
}

/* Every cell the blend shape can reach is plain ground. The shape is a blob inscribed in
 * the patch, so whatever the angle it stays inside a circle of half the span; the corners
 * of the square are transparent and need not be tested. One cell of margin covers the
 * feathered edge. */
bool mottle_disc_ok(float cx, float cz, float r)
{
    const int x0 = (int)floorf(cx - r) - 1, x1 = (int)ceilf(cx + r) + 1;
    const int z0 = (int)floorf(cz - r) - 1, z1 = (int)ceilf(cz + r) + 1;
    int x, y;
    for (y = z0; y <= z1; y++)
        for (x = x0; x <= x1; x++) {
            const float dx = ((float)x + 0.5f) - cx, dz = ((float)y + 0.5f) - cz;
            if (dx*dx + dz*dz > (r + 1.0f) * (r + 1.0f)) continue;
            if (x < 0 || y < 0 || x >= g_gridW || y >= g_gridH) return false;
            if (!g_mottleClear[(size_t)y * g_gridW + x]) return false;
        }
    return true;
}

/* Everything else a patch's vertices are made of, for theirs. */
void mottle_vertex_key(std::vector<unsigned>& k, bool oneSun)
{
    shroud_corners_sync();
    const float tb = g_terrainBase;
    k.clear();
    k.push_back(shroud_key_bits(g_fx.mottle_strength));
    k.push_back(oneSun ? 1u : 0u);
    /* terrain_shade */
    k.push_back(g_terrainShade ? 1u : 0u); k.push_back(g_shadeReady ? 1u : 0u); k.push_back(g_shadeGen);
    /* terrain_corner_y */
    k.push_back(g_groundGen); k.push_back(g_padEpoch); k.push_back(shroud_key_bits(tb));
    k.push_back(ra3d_flat_ground() ? 1u : 0u); k.push_back(g_pack.corner.empty() ? 1u : 0u);
    /* shroud_corner_vis */
    k.push_back(g_shroudFieldGen); k.push_back((unsigned)g_shroudEditorOff);
    k.push_back((unsigned)g_shroudTerrainLight); k.push_back((unsigned)g_shroudSoft);
    k.push_back((unsigned)g_shroudRimOn); k.push_back((unsigned)g_shroudOn);
    k.push_back((unsigned)g_shroudValid); k.push_back((unsigned)g_shroudRevealed);
    k.push_back((unsigned)shroud_fow_enhanced()); k.push_back(shroud_key_bits(g_fx.fow_falloff));
    /* cell_shown */
    k.push_back(g_clip_to_map ? 1u : 0u); k.push_back((unsigned)g_terrainMargin);
    k.push_back((unsigned)g_mapX); k.push_back((unsigned)g_mapY);
    k.push_back((unsigned)g_mapW); k.push_back((unsigned)g_mapH);
    k.push_back(g_raModule ? 1u : 0u);
}

/* The scan: every patch the map has room for, in grid order, with where it lies. */
void mottle_lay(std::vector<MottleKeptPatch>& out, float groundTexels)
{
    int ax, ay;
    out.clear();
    for (ay = 0; ay < g_gridH; ay++)
    for (ax = 0; ax < g_gridW; ax++) {
        const unsigned h = mottle_hash(ax, ay);
        if ((h & 255u) >= (unsigned)(g_fx.mottle_density * 255.0f)) continue;

        const MottlePatch& p = g_mottle[(h >> 24) % g_mottle.size()];
        if (p.side <= 0 || groundTexels <= 0.0f) continue;

        /* THE ONE LINE THE WHOLE FEATURE RESTS ON. */
        const float span = (float)p.side / groundTexels;
        const float r = span * 0.5f;

        /* Anchored anywhere inside its own cell, so the field keeps no grid. */
        const float cx = (float)ax + (float)((h >> 11) & 255u) / 255.0f;
        const float cz = (float)ay + (float)((h >> 19) & 255u) / 255.0f;
        if (!mottle_disc_ok(cx, cz, r)) continue;

        const float ang = (float)((h >> 13) & 1023u) * (6.2831853f / 1024.0f);
        MottleKeptPatch kp;
        kp.tex = p.tex;
        kp.x0 = (int)floorf(cx - r) - 1; kp.x1 = (int)ceilf(cx + r) + 1;
        kp.z0 = (int)floorf(cz - r) - 1; kp.z1 = (int)ceilf(cz + r) + 1;
        kp.cx = cx; kp.cz = cz; kp.span = span;
        kp.ca = (float)cos(ang); kp.sa = (float)sin(ang);
        kp.stamp = 0; kp.first = 0; kp.n = 0;
        out.push_back(kp);
    }
}

/* Every vertex of one patch, appended in drawing order. */
void mottle_patch_work(const MottleKeptPatch& kp, bool oneSun, std::vector<float>& col,
                              std::vector<float>& uv, std::vector<float>& pos)
{
    const float flat = 160.0f / 255.0f;
    const float cx = kp.cx, cz = kp.cz, span = kp.span, ca = kp.ca, sa = kp.sa;
    int gx, gz, k, tix;
    for (gz = kp.z0; gz <= kp.z1; gz++)
    for (gx = kp.x0; gx <= kp.x1; gx++) {
        static const int QX[4] = { 0, 1, 1, 0 };
        static const int QZ[4] = { 0, 0, 1, 1 };
        static const int TRI[6] = { 0, 3, 1, 1, 3, 2 };
        float vx[4], vy[4], vz[4], vu[4], vv[4], vsh[4];
        if (gx < 0 || gz < 0 || gx >= g_gridW || gz >= g_gridH) continue;
        if (!cell_shown(gx, gz)) continue;
        for (k = 0; k < 4; k++) {
            const int wxi = gx + QX[k], wzi = gz + QZ[k];
            const float lx = ((float)wxi - cx) / span;
            const float lz = ((float)wzi - cz) / span;
            vx[k] = (float)wxi; vz[k] = (float)wzi;
            vy[k] = terrain_cell_corner_y(gx,gz,wxi,wzi);
            vsh[k] = (oneSun ? flat : terrain_shade(wxi, wzi))
                     * shroud_corner_vis(wxi, wzi);
            /* Offset from the patch centre in patch widths, turned, then moved
               into 0..1. Outside that the mask is transparent and the clamped
               edge keeps it so, which is what lets a patch overflow its cells. */
            vu[k] = (lx * ca - lz * sa) + 0.5f;
            vv[k] = (lx * sa + lz * ca) + 0.5f;
        }
        for (tix = 0; tix < 6; tix++) {
            k = TRI[tix];
            col.push_back(vsh[k]); col.push_back(vsh[k]);
            col.push_back(vsh[k]); col.push_back(g_fx.mottle_strength);
            uv.push_back(vu[k]); uv.push_back(vv[k]);
            pos.push_back(vx[k]); pos.push_back(vy[k]); pos.push_back(vz[k]);
        }
    }
}

/* Verify: the scan done again against the kept one, and every drawn patch's vertices
   worked out again against the kept ones. */
void mottle_check(const MottleKept& kept, float groundTexels, bool oneSun)
{
    static std::vector<MottleKeptPatch> lay;
    static std::vector<float> col, uv, pos;
    mottle_lay(lay, groundTexels);
    g_shroudCache.checks++;
    bool same = lay.size() == kept.patch.size();
    for (size_t i = 0; same && i < lay.size(); i++) {
        const MottleKeptPatch& a = lay[i];
        const MottleKeptPatch& b = kept.patch[i];
        same = a.tex == b.tex && a.x0 == b.x0 && a.x1 == b.x1 && a.z0 == b.z0 && a.z1 == b.z1
            && !memcmp(&a.cx, &b.cx, sizeof a.cx) && !memcmp(&a.cz, &b.cz, sizeof a.cz)
            && !memcmp(&a.span, &b.span, sizeof a.span)
            && !memcmp(&a.ca, &b.ca, sizeof a.ca) && !memcmp(&a.sa, &b.sa, sizeof a.sa);
    }
    if (!same) { shroud_cache_mismatch("mottle layout", (long)lay.size()); return; }
    long bad = 0;
    for (size_t i = 0; i < kept.patch.size(); i++) {
        const MottleKeptPatch& kp = kept.patch[i];
        if (!mottle_seen(kp)) continue;
        col.clear(); uv.clear(); pos.clear();
        mottle_patch_work(kp, oneSun, col, uv, pos);
        g_shroudCache.checks++;
        if (kp.stamp != kept.epoch || (int)(pos.size() / 3) != kp.n
            || memcmp(col.data(), kept.col.data() + (size_t)kp.first * 4, col.size() * sizeof(float))
            || memcmp(uv.data(), kept.uv.data() + (size_t)kp.first * 2, uv.size() * sizeof(float))
            || memcmp(pos.data(), kept.pos.data() + (size_t)kp.first * 3, pos.size() * sizeof(float)))
            bad++;
    }
    if (bad) shroud_cache_mismatch("mottle", bad);
}

void mottle_draw(void)
{
    g_mottleDrawn = 0;
    g_mottleActive = mottle_available();
    if (!g_mottleActive) return;
    if (g_mottleClear.size() != (size_t)g_gridW * g_gridH) mottle_mark_clear();

    glEnable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);

    const bool oneSun = g_fxActive && g_fx.sun_lambert && g_fx.terrain_normals;
    const float groundTexels = mottle_patch_texels();

    static MottleKept kept;
    static std::vector<unsigned> keptLay, lay, keptVertex, vertex;
    mottle_lay_key(lay, groundTexels);
    mottle_vertex_key(vertex, oneSun);
    const int cache = shroud_cache_mode();
    bool forget = false;
    if (cache == 0 || lay != keptLay) {
        mottle_lay(kept.patch, groundTexels);
        keptLay = lay;
        forget = true;
    }
    if (forget || vertex != keptVertex) {
        kept.col.clear(); kept.uv.clear(); kept.pos.clear();
        if (++kept.epoch == 0) {
            for (size_t i = 0; i < kept.patch.size(); i++) kept.patch[i].stamp = 0;
            kept.epoch = 1;
        }
        keptVertex = vertex;
        g_shroudCache.mottleBuilt++;
    } else
        g_shroudCache.mottleKept++;

    /* Written through an OverlayArrays (overlay_arrays.h): immediate mode by default.
       With the overlay_arrays dial every patch is collected with its texture and drawn
       after the loop, bound and drawn in the same order, one glDrawArrays where there
       was one glBegin/glEnd. */
    static OverlayArrays batch;
    batch.reset(true, true);

    bool worked = false;
    for (size_t i = 0; i < kept.patch.size(); i++) {
        MottleKeptPatch& kp = kept.patch[i];
        if (!mottle_seen(kp)) continue;
        if (kp.stamp != kept.epoch) {
            kp.first = (int)(kept.pos.size() / 3);
            mottle_patch_work(kp, oneSun, kept.col, kept.uv, kept.pos);
            kp.n = (int)(kept.pos.size() / 3) - kp.first;
            kp.stamp = kept.epoch;
            worked = true;
            g_shroudCache.mottleCells++;
        }

        batch.bind_texture(kp.tex);
        batch.begin(GL_TRIANGLES);
        const float* c = kept.col.data() + (size_t)kp.first * 4;
        const float* t = kept.uv.data() + (size_t)kp.first * 2;
        const float* v = kept.pos.data() + (size_t)kp.first * 3;
        for (int j = 0; j < kp.n; j++, c += 4, t += 2, v += 3) {
            batch.color(c[0], c[1], c[2], c[3]);
            batch.texcoord(t[0], t[1]);
            batch.vertex(v[0], v[1], v[2]);
        }
        batch.end();
        g_mottleDrawn++;
    }
    /* The key is taken again after any patch was worked out, which may have built the
       terrain light on its first use: what was worked out already saw that light. */
    if (worked) mottle_vertex_key(keptVertex, oneSun);
    if (cache == 2) mottle_check(kept, groundTexels, oneSun);

    batch.flush();

    glBindTexture(GL_TEXTURE_2D, 0);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glColor4f(1, 1, 1, 1);
}

/* ---------- desert_details.h ---------- */

bool g_desertDetailHave=false;

void desert_details_load(void)
{
    g_desertDetails.clear();g_desertDetailNeeds.clear();g_desertDetailHave=false;
    if(g_raModule || (strcmp(g_pack.theater,"DESERT") && strcmp(g_pack.theater,"SAND")))return;
    std::vector<unsigned char> raw;FILE* f=fopen("desert_details.pack","rb");if(!f)return;
    if(fseek(f,0,SEEK_END)==0) {long n=ftell(f);if(n>=16 && n<1024*1024 && fseek(f,0,SEEK_SET)==0){raw.resize((size_t)n);if(fread(raw.data(),1,raw.size(),f)!=raw.size())raw.clear();}}fclose(f);
    if(raw.size()<16 || memcmp(raw.data(),"C3DDECO\0",8) || cb_u32(raw.data()+8)!=1)return;
    const unsigned count=cb_u32(raw.data()+12);if(raw.size()!=16+(size_t)count*24)return;
    for(unsigned i=0;i<count;i++) {
        const unsigned char* p=raw.data()+16+i*24;DesertDetail d;
        d.tid=p[0]|(p[1]<<8);d.icon=p[2]|(p[3]<<8);d.var=p[4];d.model=p[5];
        memcpy(&d.x,p+8,4);memcpy(&d.z,p+12,4);memcpy(&d.scale,p+16,4);memcpy(&d.yaw,p+20,4);
        if(d.var>3 || d.model>1 || !std::isfinite(d.x) || !std::isfinite(d.z) || !std::isfinite(d.scale) || !std::isfinite(d.yaw) || d.scale<=0 || d.scale>8)return;
        g_desertDetails[(d.tid<<16)|(d.icon<<2)|d.var].push_back(d);
        g_desertDetailNeeds[d.tid]|=1u;
    }
    // The alternate matte must actually be installed with the meshes. A code-only
    // copy without it must not suppress the source relief or duplicate its paint.
    FILE* masks=fopen("groundmask_DESERT.pack","rb");bool matte=false;
    if(masks){unsigned char h[20];if(fread(h,1,20,masks)==20 && !memcmp(h,"C3DGRAS\0",8)) {
        const unsigned n=cb_u32(h+16);if(n<=8192)for(unsigned i=0;i<n;i++){unsigned char k[24];if(fread(k,1,24,masks)!=24)break;if(k[22]==1)matte=true;}
    }fclose(masks);}
    if(!matte)return;
    g_desertDetailHave=true;fprintf(stderr,"DESERTDETAIL|loaded|placements=%u|templates=%zu|families=2\n",count,g_desertDetailNeeds.size());
}

void desert_details_prepare(void)
{
    g_desertDetailCells.clear();if(!desert_detail_state())return;
    int n=0;const TtSlot* table=tt_table(g_pack.theater,&n);std::vector<unsigned> tid(n,65535),icon(n,0);
    for(int i=0;i<n;i++)if(table[i].slot<n){tid[table[i].slot]=table[i].tmpl;icon[table[i].slot]=table[i].icon;}
    for(const auto& c:g_pack.cell) {
        const int s=ts_slot_of_cell(c,n);if(s<0 || !desert_detail_replaces(tid[s]) || !cell_shown(c.x,c.y) || shroud_cell_hidden(c.x,c.y))continue;
        const unsigned key=(tid[s]<<16)|(icon[s]<<2)|(unsigned)enh_cell_variant(c,s);
        if(g_desertDetails.count(key))g_desertDetailCells.push_back({c.x,c.y,tid[s],key});
    }
}

void desert_details_place_chunk(int cx,int cy,std::vector<FolInst>& list,FolChunk& ch)
{
    for(const auto& c:g_desertDetailCells) {
        if(c.x/FOL_CHUNK!=cx || c.z/FOL_CHUNK!=cy)continue;
        const auto& data=g_desertDetails[c.key];int k=0;
        for(const auto& d:data) {
            const int model=g_folBush[d.model];if(model<0)continue;
            const float x=c.x+d.x,z=c.z+d.z;
            bool blocked=false;for(const auto& o:g_objects)if(o.kind==K_BUILDING && !o.limbo && fabsf(x-o.ex)<o.fw*.5f && fabsf(z-o.ez)<o.fh*.5f){blocked=true;break;}
            if(blocked)continue;
            FolInst fi;fi.cx=c.x;fi.cy=c.z;fi.model=model;fi.x=x;fi.z=z;
            fi.h=d.scale*(g_fx.fol_bush_size/.325f);
            fi.id=fol_id_for(c.x,c.z,0,128+k++,x,z);g_rockIdYaw[fi.id]=d.yaw*.0174532925f;
            const int gx=(int)floorf(x),gz=(int)floorf(z);
            if(gx>=0&&gz>=0&&gx<g_gridW&&gz<g_gridH)g_folCellIds[(size_t)gz*g_gridW+gx].push_back(fi.id);
            list.push_back(fi);ch.nbush++;
        }
    }
}
