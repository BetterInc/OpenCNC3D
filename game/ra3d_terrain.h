/* ra3d_terrain.h -- RED ALERT'S GROUND under Enhanced.
 *
 * Under Enhanced the Red Alert module draws its world in the shared 3D path, and that
 * path's ground used to be a placeholder: the Tiberian Dawn pack the module loads so the
 * renderer has a pack at all, 64 cells wide on Red Alert's 128-cell maps. This replaces
 * the placeholder's ground (its sea, its terrain, its coast, its ground detail) with the
 * Red Alert mission's own map, and nothing else: everything the mode draws on the ground
 * (the infantry, the buildings and vehicles, the effects, the shroud) still draws, on it.
 *
 * THE MAP is the one the engine exports (GAME_STATE_STATIC_MAP: per cell the template's
 * INI name and the icon within it, the mission rectangle and the theater), laid flat on
 * the world grid at Red Alert's own cell coordinates.
 *
 * THE SHEET. terrainenh_RA_<TH>.pack (in the module's ra3d/ folder) carries one 144-texel
 * RGB painting per (template name, icon, variant), with the template's size in cells.
 * Every key in the pack gets a slot of its own in one sheet, laid out like Tiberian
 * Dawn's Enhanced sheet (each cell with a gutter of its own edge, one texel for each of
 * the 1995 cell's 24, the sheet at its own size rather than a power of two). Red Alert
 * has no cartridge bank, so the slots come from the pack's keys rather than a bank table.
 * A cell the map uses and the pack lacks takes the 1995 tile out of ra3d/terrain.pack,
 * enlarged the way Tiberian Dawn's sheet enlarges its own 1995 fallback, so there are no
 * holes. The 1995 set (the DOS texset, and Interior, which has no Enhanced set) is the
 * same sheet built from those tiles alone at 24 texels a cell.
 *
 * THE BUFFERS. What is drawn from the sheet (the ground, the sea floor, the join strips,
 * the normal pass) is kept on the GPU per sheet, and each cell's light is sent again only
 * when it changes: see "THE GROUND KEPT ON THE GPU" below.
 *
 * A variant is chosen per PLACEMENT by the same rule as Tiberian Dawn's
 * (enh_variant_pick): the placement's corner counted in template widths and heights.
 *
 * THE JOIN BLEND. terrainseam_RA_<TH>.pack carries the strips, drawn by the same code as
 * Tiberian Dawn's (terrain_seam.h): the right or lower piece's left or top strip over its
 * neighbour, one direction per join, a feature's strip never over a cliff, per variant.
 * The clear ground (CLEAR1) takes no strip, as Tiberian Dawn's grass takes none.
 *
 * WATER is Tiberian Dawn's Enhanced sea (water_mod.h), on Red Alert's map. Red Alert's
 * templates carry no alpha, so the cut is read off the 1995 tiles: a texel of a template
 * that can hold water (the open sea W1 and W2, the shores SH, the sea cliffs WC, the
 * rivers RV and river cliffs RC, the bridges, the fords, the falls and F01..F06) is water
 * where its palette index is one of the sea's (RA3D_WATER_INDEX below), cleaned of single
 * stray texels. Each slot the map draws carries that cut in its alpha, bilinear up to the
 * cell, the land solid and the painted water fading out into the sea over the width of
 * Tiberian Dawn's soft coast. When the sea is drawn the ground is cut and blended there
 * over it, with the same painted ground under it as the sea floor (ra3d_draw_floor); the
 * sea's base texture is Red Alert's own open-water painting (W2, else W1) from the same
 * set. When it is not (water_fx off, Interior, the chain off) the ground draws opaque as
 * it always did and the painted water shows. Surface ships leave Tiberian Dawn's boats'
 * wake (water_is_boat). The cut is the 1995 tile's: where a 144-texel painting puts its
 * coast somewhere else, its painted water stays opaque on the land side of the cut, and
 * on the water side the sea yields to the painting wherever the painting is not blue
 * (water_mod.h). The sea's hue is the painting's own: C&C's water_natural is not
 * applied to it.
 *
 * THE HEIGHTS are the mission's own scene's (ra3d/3d/<SCEN>.pack, its auto heightmap on
 * Red Alert's 128-cell grid, read through terrain_corner_y), and the ground is lit as
 * Tiberian Dawn's Enhanced ground is: the shroud's corner light times the level ground's
 * 160/255, with the per-pixel sun of the post chain over it from the scene's corner
 * normal (one sun, ra3d_one_sun); the console's own corner shade off those heights
 * (g_shadeGrid) only where the post chain does not shade the ground. A mission
 * with no scene of its own draws flat at 0 (ra3d_flat_ground in cnc_eyes.cpp).
 *
 * Tier 2 only, like the Tiberian Dawn Enhanced terrain it follows: Win98 has no Red Alert
 * module at all.
 */
#ifndef OPENCNC3D_RA3D_TERRAIN_H
#define OPENCNC3D_RA3D_TERRAIN_H
#include "ground_mem.h"   /* the build's measured peak, its restore switch, the refused set */

#define RA3D_ENH_MAGIC  "C3DRA144"
/* GL 1.4's automatic mipmaps, which the Windows headers (GL 1.1) do not name */
#define RA3D_GENERATE_MIPMAP 0x8191
#define RA3D_TEXTURE_LOD_BIAS 0x8501
#define RA3D_SEAM_MAGIC "C3DRASEM"

struct Ra3dSlot { int name, icon, var, w, h; };

struct Ra3dGround {
    bool built = false, ok = false;
    std::string key;                 /* theater, set and scenario the sheet was built for */
    std::string shape;               /* the key without the map revision                 */
    char theater = 0;                /* 'S' snow, 'T' temperate, 'I' interior          */
    int set = -1;                    /* FX_TEX_ENH or FX_TEX_DOS, as built             */
    GLuint tex = 0, dryTex = 0, drySeamL = 0, drySeamT = 0;
    std::map<int,std::vector<unsigned char> > cliffRepair;
    int w = 0, h = 0, ts = 0, gutter = 0, pitch = 0, cols = 1;
    std::vector<Ra3dSlot> slot;
    std::unordered_map<std::string, int> slotOf;   /* "name/icon/var" -> slot           */
    std::vector<std::string> names;
    std::unordered_map<std::string, int> nameOf;
    int clearName = -1;
    std::vector<int> cellBase;       /* per map cell: its first painting's slot          */
    std::vector<unsigned char> varHas;   /* per slot: bit v set if variant v exists      */
    std::vector<int> varSlot;        /* slot * TS_VARS + v -> the variant's slot, or -1  */
    std::vector<unsigned char> avg;  /* per slot: its painting's mean colour, for the radar */
    std::vector<unsigned char> wet;  /* per slot: 1 when its cut holds water          */
    int fromPack = 0, fromTiles = 0, missing = 0, variants = 0, coast = 0;
    int wetSlots = 0;
};
extern Ra3dGround g_ra3d;
extern TerrainSeams g_ra3dSeams;     /* indexed by Red Alert slot and template name      */
extern bool g_ra3dSeamsTried;
/* Moves every time a sheet is built: the ground's buffers (below) are laid out from the
   sheet's slots, its water cells and its strips, and are stale the moment it is rebuilt. */
extern unsigned g_ra3dSheetGen;
void ra3d_cache_free(void);

/* 'S' snow, 'T' temperate, 'I' interior (exported as NONE, see ra2d_pal_index) */
static char ra3d_theater(void) { return ra2d_theater_letter(); }
static const char* ra3d_theater_name(char th)
{
    return th == 'S' ? "SNOW" : th == 'I' ? "INTERIOR" : "TEMPERAT";
}

/* The template's INI name out of the engine's export ("D01_i3.tga" -> "D01"). */
static void ra3d_template_name(const char* exported, char out[17])
{
    const char* suffix = strstr(exported, "_i");
    size_t len = suffix ? (size_t)(suffix - exported) : strcspn(exported, ".");
    if (len > 16) len = 16;
    memcpy(out, exported, len);
    out[len] = 0;
}

static std::string ra3d_key(const char* name, int icon, int var)
{
    return std::string(name) + "/" + std::to_string(icon) + "/" + std::to_string(var);
}

int ra3d_name_id(const char* name);

const char* ra3d_pack_path(const char* env, const char* stem, char th,
                                  char* buf, size_t n);

/* Whether the Enhanced set exists for the mission's theater (the Visuals dialog greys
   the entry otherwise). */
static int ra3d_enh_available(void)
{
    char buf[256];
    const char th = ra3d_theater();
    if (!th || th == 'I') return 0;
    return ra3d_pack_path("OPENCNC3D_RATERRAINENH", "terrainenh", th, buf, sizeof buf) != NULL;
}

std::vector<unsigned char> ra3d_read_file(const char* path);

void ra3d_place(std::vector<unsigned char>& sheet, int slot, const unsigned char* rgb,
                       const unsigned char* alpha);

bool ra3d_tile_rgb(char th, const char* name, int icon, unsigned char out[24 * 24 * 3]);

/* A painting's mean colour, every eighth texel each way. */
static void ra3d_mean(const unsigned char* rgb, int ts, unsigned char out[3])
{
    long sum[3] = { 0, 0, 0 }, n = 0;
    for (int y = 0; y < ts; y += 8)
        for (int x = 0; x < ts; x += 8, n++)
            for (int c = 0; c < 3; c++) sum[c] += rgb[((size_t)y * ts + x) * 3 + c];
    for (int c = 0; c < 3; c++) out[c] = (unsigned char)(n ? sum[c] / n : 0);
}

/* ---- THE WATER CUT ------------------------------------------------------------------ */

/* The templates that can hold water at all. The palette's water colours also turn up,
   a texel here and there, in snow shadows on cliffs and in road dust; gating by template
   keeps every one of those land. Interior has none of these. */
static bool ra3d_water_family(const char* n)
{
    static const char* const pre[] = { "W1", "W2", "SH", "WC", "RV", "RC", "BR", "F0",
                                       "FALLS", "FORD", NULL };
    for (int i = 0; pre[i]; i++)
        if (!strncmp(n, pre[i], strlen(pre[i]))) return true;
    return false;
}

/* THE SEA'S PALETTE INDICES, the same in the snow, temperate and interior palettes:
   46, 47 and 62..67 and 72 are the open water's blues and greys, 96..102 the seven
   colours the 1996 game cycles for the glint, 167 and 176..180 the shallow blue-greys a
   shore and a river lay along the bank. Measured over every template of both theaters:
   with the template gate above, no road, slope, cliff or clear piece is cut. */
static bool ra3d_water_index(unsigned char i)
{
    return i == 46 || i == 47 || (i >= 62 && i <= 67) || i == 72 || (i >= 96 && i <= 102)
        || i == 167 || (i >= 176 && i <= 180);
}

void ra3d_cut_majority(unsigned char m[576]);

void ra3d_cut_specks(unsigned char m[576], unsigned char val);

int ra3d_water_cut(char th, const char* name, int icon, unsigned char out[576]);

void ra3d_water_alpha(const unsigned char cut[576], int ts, unsigned char* alpha);

void ra3d_snow_coast_alpha(const Ra3dGround& G,
        const std::vector<const unsigned char*>& pixels,
        const std::vector<unsigned char>& used,
        std::vector<std::vector<unsigned char> >& result,
        std::vector<std::vector<unsigned char> >* featherRGB = NULL);

#include "ra3d_cliff_material.h"

void ra3d_cliff_material_sheet(Ra3dGround& G,std::vector<unsigned char>& sheet);

void ra3d_coast_feather_sheet(const Ra3dGround& G,
        const std::vector<unsigned char>& used,std::vector<unsigned char>& sheet);

/* Delete one of the ground's sheets or strip sheets. Each was told to the bilinear
   toggle (fx_filter_note in ra3d_sheet_upload and ts_sheet), so the toggle forgets it
   first: a deleted name is handed out again to whatever texture is made next, and the
   next switch of graphics mode would otherwise set that texture's filters to the
   ground's. */
static void ra3d_tex_delete(GLuint* name)
{
    if (!*name) return;
    fx_filter_forget(*name);
    glDeleteTextures(1, name);
    *name = 0;
}

void ra3d_free(void);

/* The set this frame asks for: Enhanced's own when its pack is there, the 1995 tiles
   otherwise (Red Alert has no cartridge art and no Remastered terrain). */
static int ra3d_set_wanted(void)
{
    /* a mission whose Enhanced ground did not fit in memory draws the 1995 tiles to its
       end (ra3d_ground_ensure) */
    if (!g_ra3dRefusedScene.empty() && g_ra3dRefusedScene == g_raStaticScene) return FX_TEX_DOS;
    return (fx_texset_get() == FX_TEX_ENH && ra3d_theater() != 'I' && ra3d_enh_available())
           ? FX_TEX_ENH : FX_TEX_DOS;
}

void ra3d_seams_load(const std::vector<unsigned char>* cleanSheet=NULL);

int ra3d_cell_slot(int i, int x, int y);
static void ra3d_slot_uv(int slot, float* u0, float* v0, float* u1, float* v1);

bool ra3d_water_base(const std::vector<const unsigned char*>& pixels,
                            std::vector<unsigned char>& out, int* side, const char** what);

void ra3d_water_census(char th);

/* The sea's base (ra3d_water_base), read once while the pack's paintings are in memory,
   for the sheet's still water and for the sea's source. */
struct Ra3dWaterBase { bool ok = false; std::vector<unsigned char> rgb; int side = 0; const char* what = ""; };

void ra3d_water_source(const Ra3dWaterBase& wb);

/* WHAT A REBUILD FOR A CHANGED MAP KEEPS. A bridge blown or a save loaded mid-mission
   moves g_raMapRev, and the sheet is built again for the same theater, set and scenario.
   Its size follows from the slot count, which the pack's keys decide, so it is the size
   it was: the new pictures then go into the textures already there (glTexSubImage2D),
   the main and dry sheets and the strip sheets, instead of into new ones made while the
   old ones' memory is still on its way back (a driver returns a deleted texture's memory
   at a later flush or buffer swap, not at the delete). A size that differs takes new
   textures, and the old ones are deleted and flushed before the new ones are asked for.
   Empty outside a rebuild; what the build does not take back, ra3d_keep_drop deletes.
   OPENCNC3D_RA_SHEET_LEGACY=1 keeps nothing (ground_mem.h). */
struct Ra3dKeep {
    GLuint tex = 0, dry = 0;                 /* the main and dry sheets, w x h             */
    int w = 0, h = 0;
    GLuint seamL = 0, drySeamL = 0;          /* the left strips and their dry copy, wL x hL */
    GLuint seamT = 0, drySeamT = 0;          /* the top strips and their dry copy, wT x hT  */
    int wL = 0, hL = 0, wT = 0, hT = 0;
};
extern Ra3dKeep g_ra3dKeep;

void ra3d_keep_drop(void);

GLuint ra3d_keep_take(GLuint* kept, int keptW, int keptH, int w, int h);

GLuint ra3d_seam_sheet(const std::vector<const unsigned char*>& strips, int sw, int sh,
                              int* outW, int* outH, int* cols, GLuint* kept, int keptW, int keptH);

bool ra3d_sheet_upload(GLuint* name, GLuint into, const unsigned char* px);

bool ra3d_ground_build(char th, int set, bool swap, const std::string& key,
                              const std::string& shape);

static void ra3d_slot_uv(int slot, float* u0, float* v0, float* u1, float* v1)
{
    const Ra3dGround& G = g_ra3d;
    const int x0 = (slot % G.cols) * G.pitch + G.gutter, y0 = (slot / G.cols) * G.pitch + G.gutter;
    *u0 = (float)x0 / (float)G.w;        *v0 = (float)y0 / (float)G.h;
    *u1 = (float)(x0 + G.ts) / (float)G.w; *v1 = (float)(y0 + G.ts) / (float)G.h;
}

/* ONE SUN, as Tiberian Dawn's Enhanced ground has it (terrain_draw and its passes in
   cnc_eyes.cpp): while the post chain shades the ground per pixel from its normal
   (sun_lambert with terrain_normals), every corner is drawn at the level ground's 160/255
   and the console's baked shade is NOT also applied. That shade is the console's own
   fixed light, up to 255/160 = 1.59 times level on a slope turned
   to it; the post chain's sun then adds up to 1.35 times more on any slope that faces
   the F5 sun, so a slope facing both was lit twice, near 2.15 times level ground, and
   pale snow under the terrain brightness and the grade's gain went to pure white.
   Lowering the sun or the brightness could not reach it, since half of it was not the
   F5 sun at all. */
static bool ra3d_one_sun(void)
{
    return fx_unified_lighting() || (g_fxActive && g_fx.sun_lambert && g_fx.terrain_normals);
}

/* A corner's light before the shroud: the console's shade off the scene's heights, or
   the level ground's 160/255 where the ground is flat or the post chain's one sun
   shades it instead (ra3d_one_sun). */
static float ra3d_corner_light(int x, int z)
{
    if (ra3d_flat_ground() || g_pack.corner.empty() || !g_shadeReady || ra3d_one_sun())
        return 160.0f / 255.0f;
    if (x < 0) x = 0; else if (x > g_gridW) x = g_gridW;
    if (z < 0) z = 0; else if (z > g_gridH) z = g_gridH;
    return (float)g_shadeGrid[z * (g_gridW + 1) + x] * (1.0f / 255.0f);
}

/* A cell's four corners' light, NW NE SE SW: the corner shade times the shroud's. */
static inline void ra3d_cell_light(int cx, int cy, float s[4])
{
    s[0] = ra3d_corner_light(cx, cy) * shroud_corner_vis(cx, cy);
    s[1] = ra3d_corner_light(cx + 1, cy) * shroud_corner_vis(cx + 1, cy);
    s[2] = ra3d_corner_light(cx + 1, cy + 1) * shroud_corner_vis(cx + 1, cy + 1);
    s[3] = ra3d_corner_light(cx, cy + 1) * shroud_corner_vis(cx, cy + 1);
}

#include "ra3d_road_join.h"

/* ---- THE GROUND KEPT ON THE GPU ------------------------------------------------------
 *
 * The ground, the sea floor, the join strips and the ground's normals used to be sent
 * corner by corner, every cell in view, every time a pass drew them: the heights, the
 * texture coordinates and the light of each corner computed again and the lot sent in
 * immediate mode. On Red Alert's 128-cell maps that was the largest section of the
 * frame. None of it changes from one frame to the next except the light, and the light
 * only where the shroud moved.
 *
 * So it is Tiberian Dawn's arrangement (terrain_cache.h) on Red Alert's map: the shape is
 * built once per sheet into buffers on the GPU, in the order the loops visited it. The
 * records are one per map cell for the ground, then one per wet cell for the sea floor
 * (which carries its own texture coordinates, the ones the sea's source was built with),
 * six corners each; every strip of both passes as its TS_LAT corners and an index list;
 * and the normal pass's colours beside the ground's corners. Each cell's light is
 * recomputed at most once a frame, for the cells a pass draws, and only a cell whose
 * light differs from the one remembered has its colours rebuilt and sent again: its
 * ground, its floor and the strips laid over its neighbours. Then the records the pass
 * admits go down in runs of consecutive records, so the triangles, their corners and their
 * order are those of the loops they replace, and the pictures are the same.
 *
 * Rebuilt when the sheet is (a mission, a set), and when anything the shape is computed
 * from moves: the heights (a pad, a pack), the variants switch, the map's rectangle. Not
 * on a driver without buffers, where the loops below still run; OPENCNC3D_TERRAIN_CACHE=0
 * turns this and Tiberian Dawn's cache off for an A/B.
 * ------------------------------------------------------------------------------------- */

/* Everything the shape is computed from. Compared whole. */
struct Ra3dCacheKey {
    unsigned sheetGen, groundGen, padEpoch, flat, waterPlaneEpoch;
    int varOff, gridW, gridH, mapX, mapY, mapW, mapH, pad;
    float base;
    const void* floorCells;
    size_t nFloor;
    GLuint seamL, seamT;
    int seamCell, seamMargin;
    size_t seamSlots;
};

struct Ra3dCache {
    bool built, failed;
    Ra3dCacheKey key;
    int nCells;                       /* the map's cells, W x H                           */
    int nGround;                      /* ground records; the floor's follow them          */
    std::vector<int> recCell;         /* record -> map cell, ground then floor            */
    std::vector<int> groundOf, floorOf;   /* map cell -> its record, or -1               */
    TcStage A;                        /* per corner x y z u v, and its colour             */
    GLuint nrmVbo;                    /* per ground corner the normal pass's RGB          */
    bool nrmBuilt;
    unsigned nrmShade;
    int nrmLevel;
    /* the strips, pass 0 (left) then pass 1 (top): TS_LAT corners each, x y z u0 v0 u1 v1 */
    std::vector<int> stripCell[2];    /* strip -> map cell a                              */
    std::vector<int> stripBx[2], stripBy[2];   /* the world cell it is laid over        */
    std::vector<int> stripOf[2];      /* map cell -> its strip in that pass, or -1        */
    std::vector<int> stripK[2];       /* strip -> its strip in the pass's sheet           */
    std::vector<int> floorSrc;        /* floor record - nGround -> the sea source's cell  */
    std::vector<float> fxz;           /* per strip corner: its fraction of the cell       */
    std::vector<unsigned> idx;        /* TS_IDX per strip, absolute                       */
    size_t stripFirst[2];
    TcStage B;
    std::vector<float> light;         /* per map cell: NW NE SE SW, as last coloured      */
    std::vector<unsigned char> lit;   /* per map cell: 1 once it has been coloured        */
    std::vector<unsigned> lightAt;    /* per map cell: the stamp it was last computed for */
    unsigned stamp;                   /* moved once per ground pass (ra3d_cache_frame)    */
    std::vector<int> sig;             /* the light's inputs at that stamp (ra3d_cache_pass) */
    /* what the frame used, for the log */
    long uploads, recoloured;
    unsigned revSeq;                  /* g_groundSeq the shape was last brought up to date at */
};
extern Ra3dCache g_ra3dc;

static bool ra3d_cache_usable(void)
{
    return !g_editOn && !g_ra3dc.failed && tcache_switch_on() && grass_buf_load();
}

bool ra3d_cache_store(GLuint* vbo, GLenum target, const void* data, size_t bytes, GLenum usage);

void ra3d_cache_key_now(Ra3dCacheKey* k);

void ra3d_cache_put_cell(std::vector<float>& g, int cx, int cy, float u0, float v0, float u1, float v1,
                                const PackCell* floor = NULL);

bool ra3d_cache_build(const Ra3dCacheKey& k);

bool ra3d_cache_patch(const Ra3dCacheKey& k);

bool ra3d_cache_ready(void);

void ra3d_cache_frame(void);

void ra3d_cache_pass(void);

void ra3d_cache_colour_rec(int rec, const float s[4]);

void ra3d_cache_light(int i);

static void ra3d_cache_upload(TcStage& s)
{
    if (s.dirtyLo != s.dirtyHi) g_ra3dc.uploads++;
    tcache_upload_colours(s);
}

/* OPENCNC3D_RA3DCACHE_VERIFY=1: A MEASURING INSTRUMENT, not a debug leftover. A cache that
   keeps a stale colour draws a picture that looks right until the shroud moves, so two
   matching screenshots say nothing about the invalidation. With this set, every record a
   pass draws from the buffers is computed again exactly as the per-frame loop computes it
   (its corners, its coordinates, its light this frame) and compared bit for bit with what
   the GPU holds, read back from the stores. Slow; for gates and checks only. */
typedef void (APIENTRY *Ra3dGetBufferSubData)(GLenum, FxGLsizeiptr, FxGLsizeiptr, void*);
extern Ra3dGetBufferSubData g_ra3dGetSub;
extern int  g_ra3dVerify;
extern long g_ra3dVerRecs, g_ra3dVerBad;

bool ra3d_verify_on(void);

void ra3d_verify_read(GLenum target, GLuint vbo, size_t bytes, void* out);

static void ra3d_verify_bad(const char* what, int rec)
{
    if (g_ra3dVerBad < 8)
        fprintf(stderr, "GROUND|ra|verify|MISMATCH|%s|record=%d\n", what, rec);
    g_ra3dVerBad++;
}

void ra3d_verify_cells(const std::vector<GLint>& first, const std::vector<GLsizei>& count, bool nrm,
                              bool level);

void ra3d_verify_strips(int pass, const std::vector<size_t>& first, const std::vector<GLsizei>& count);

void ra3d_cache_draw_runs(const std::vector<GLint>& first, const std::vector<GLsizei>& count, bool nrm);

static inline void ra3d_run_add(std::vector<GLint>& first, std::vector<GLsizei>& count, int rec)
{
    if (!count.empty() && first.back() + count.back() == rec * 6) count.back() += 6;
    else { first.push_back(rec * 6); count.push_back(6); }
}

extern int g_ra3dCellsDrawn;
void ra3d_draw_ground(bool sea, bool deferSnow = false, bool opaqueDepth = false,
                             bool writeDepth = true, bool depthPrepared = false);

void ra3d_draw_floor(void);

/* THE GROUND IN THE SEA'S MIRROR (water_mod.h's reflection, and the casters' reflection
   pass): cut where the sea is, so the mirror shows the sky there, as Tiberian Dawn's
   terrain does in its own. A pass of its own, so its cells' light is its own frame's. */
static void ra3d_reflect_ground(void)
{
    if (!g_ra3d.ok) return;
    ra3d_cache_frame();
    ra3d_draw_ground(water_fx_wanted());
}

// The physical S cliffs and their saved ground mattes replace the old colour-only
// skirts in both games. SH shore families and road joins keep their own strips.
static bool ra3d_unified_cliff_slot(int slot)
{
    const auto& G=g_ra3d;
    if(!fx_unified_lighting() || G.set!=FX_TEX_ENH || slot<0 || slot>=(int)G.slot.size())return false;
    const int id=G.slot[slot].name;if(id<0 || id>=(int)G.names.size())return false;
    const std::string& n=G.names[id];
    return n.size()>=2 && n[0]=='S' && n[1]>='0' && n[1]<='9';
}

/* THE JOIN BLEND over the ground, by Tiberian Dawn's rules and drawing code. */
extern int g_ra3dStripsDrawn;
void ra3d_draw_seams(void);

bool ra3d_cache_normals_ready(bool level);

bool ra3d_world_ground(void);

/* THE RADAR'S GROUND, from the same map and sheet: one entry per map cell, its painting's
   mean colour (radar_plot_into asks while this ground is the one drawn). */
static bool ra3d_radar_on(void) { return ra3d_own_ground() && g_ra3d.ok && !g_ra3d.cellBase.empty(); }
static int ra3d_radar_count(void) { return (int)g_ra3d.cellBase.size(); }

#endif /* OPENCNC3D_RA3D_TERRAIN_H */
