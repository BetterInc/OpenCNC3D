/* terrain_seam.h -- THE JOIN BLEND: the high-resolution terrain's pieces carried across
 * their joins.
 *
 * Every piece is painted on its own, and across the shipped maps one side of a piece
 * meets up to eleven different neighbours, so no single picture per piece can line up
 * with all of them: at a join the rock, the road's ruts or the beach's sand stopped on
 * the tile line. Each piece was painted among its most common neighbours, and the
 * painting runs on past its borders; the strip just outside its LEFT and TOP borders is
 * kept (tools/art/remaster/textures, write_margins for a cliff and write_feature_margins
 * for a road, shore, river or bridge; tools/bakery/pack_terrain_seams.py), with an alpha
 * that is solid at the border and gives out a quarter cell in, irregularly, along the
 * painting's own cracks and ruts. A feature's strip carries only the feature: its plain
 * ground and its water are alpha 0.
 *
 * Drawn after the ground: where a piece's left (top) side is a template border and the
 * cell beyond it is also a non-grass cell, that piece's left (top) strip is laid over the
 * neighbouring cell along their common edge. Across the border the rock is then one
 * painting, and the change to the neighbour's own rock happens at a crack-like line
 * inside its tile. One direction per join (the right or lower piece over the left or
 * upper), so two strips never cross. A feature's strip is never laid over a cliff: it
 * carries whatever the painting has beyond the border that is not plain ground, the
 * painter's boulders and stones as well as the ruts and the sand, and over a cliff's
 * ground those stood as pale ghost rocks. The cliffs' own joins are the cliffs' strips.
 *
 * NEVER ON THE SEA: the strip's alpha is multiplied by the cell's own atlas alpha on a
 * second texture unit, the same cartridge water cut the ground is drawn with, so painted
 * sand or rock cannot land where the renderer draws its own water.
 *
 * Fixed function: the strip is a textured, alpha-blended quad strip on the cell's own
 * surface (terrain_y), drawn with the ground's own texture environment and per-vertex
 * light, a polygon offset, no depth write, and the atlas's alpha on unit 1.
 *
 * Tier 2 only with the high-resolution terrain itself: Win98 draws the 1995 tiles, which
 * meet by design and need no blend.
 */
#ifndef OPENCNC3D_TERRAIN_SEAM_H
#define OPENCNC3D_TERRAIN_SEAM_H
#include "ground_mem.h"   /* ground_mem_note: a strip sheet is part of a measured ground build */

#define TS_MAGIC "C3DSEAM\0"
#define TS_VARS 4     /* a slot's first painting and its variants (enh_cell_variant) */

struct TerrainSeams {
    bool tried = false, ok = false;
    char theater[17] = "";
    int cell = 0, margin = 0;
    GLuint texL = 0, texT = 0;       /* the left strips' sheet and the top strips'     */
    int wL = 0, hL = 0, wT = 0, hT = 0, colsL = 1, colsT = 1;
    std::vector<int> slotL, slotT;   /* bank slot -> strip index in its sheet, or -1    */
    std::vector<unsigned char> featL, featT;   /* bank slot -> 1 if that strip is a feature's */
    std::vector<unsigned char> cliffTmpl;      /* template number -> 1 if a cliff (has a cliff strip) */
};
extern TerrainSeams g_seams;

static void terrain_seams_free(void)
{
    if (g_seams.texL) glDeleteTextures(1, &g_seams.texL);
    if (g_seams.texT) glDeleteTextures(1, &g_seams.texT);
    g_seams = TerrainSeams();
}

static int ts_pot(int v) { int p = 1; while (p < v) p *= 2; return p; }

/* The size and columns ts_sheet lays `count` strips of sw x sh texels out at. */
static void ts_sheet_dims(size_t count, int sw, int sh, int* outW, int* outH, int* cols)
{
    const int pw = sw + 2, ph = sh + 2;
    *cols = 4096 / pw; if (*cols < 1) *cols = 1;
    const int rows = ((int)count + *cols - 1) / *cols;
    *outW = ts_pot(*cols * pw); *outH = ts_pot(rows * ph);
}

GLuint ts_sheet(const std::vector<const unsigned char*>& strips, int sw, int sh,
                       int* outW, int* outH, int* cols, GLuint into = 0);

/* The theater's seam pack: OPENCNC3D_TERRAINSEAM if set (or "off"), else
   terrainseam_<TH>.pack beside the other packs, else in the repository (a repo run), the
   way the Enhanced terrain pack itself is found. Only with the high-resolution terrain
   drawing. */
void water_static_seam_alpha(int tid,int icon,int var,int side,unsigned char* rgba,int cell,int margin);
void terrain_seams_ensure(void);

/* A cell's bank slot, from its atlas rectangle (the same rule cliff_relief_slot_for keeps). */
static int ts_slot_of_cell(const PackCell& c, int nslots)
{
    const int rows = (nslots + TT_COLS - 1) / TT_COLS;
    const int col = (int)(std::min(c.u0, c.u1) * (float)TT_COLS + 1e-4f);
    const int row = (int)(std::min(c.v0, c.v1) * (float)rows + 1e-4f);
    const int slot = row * TT_COLS + col;
    return (slot >= 0 && slot < nslots) ? slot : -1;
}

/* ---- ONE BLOCK OF TRIANGLES INSTEAD OF A CALL PER CORNER ----
   The ground was sent to GL in immediate mode: a colour, one or two texture coordinates
   and a position per corner, each its own call. Under Enhanced that was about 560,000
   calls a frame on the GDI 1 map, 520,000 of them these strips, and on Windows drivers
   a call costs enough that the strips alone measured 8 to 30 ms a frame. The same
   corners, in the same order, now go into one array and are drawn with one
   glDrawArrays (imm_draw_triangles, defined once the buffer entry points are loaded).
   Client-side vertex arrays are GL 1.1, so Tier 1 keeps an answer for this. */
struct ImmVert { float p[3], t0[2], t1[2], c[4]; };
extern std::vector<ImmVert> g_tsBatch;
void imm_draw_triangles(const std::vector<ImmVert>& v, bool unit1);
static inline void imm_put(std::vector<ImmVert>& v, float x, float y, float z, float u, float t,
                           float r, float g, float b, float a, float u1 = 0.0f, float t1 = 0.0f)
{
    ImmVert q;
    q.p[0] = x; q.p[1] = y; q.p[2] = z;
    q.t0[0] = u; q.t0[1] = t;
    q.t1[0] = u1; q.t1[1] = t1;
    q.c[0] = r; q.c[1] = g; q.c[2] = b; q.c[3] = a;
    v.push_back(q);
}

/* ---- THE DRAWING, shared by both games' terrain (draw_terrain_seams for Tiberian Dawn,
   ra3d_draw_seams for Red Alert): each decides which strip goes over which cell, and
   these lay it. ---- */

/* One pass's strip sheet: 0 the left strips, 1 the top strips. */
struct TsPass {
    GLuint tex;
    const std::vector<int>* idx;
    const std::vector<unsigned char>* feat;
    int sw, sh, cols;
    float W, H;
};

bool ts_pass(const TerrainSeams& S, int pass, TsPass* p);

void ts_strips_begin(bool tinted, GLuint atGL);

/* THE STRIP'S LATTICE. A strip is TS_NA segments along the edge by TS_NX across, so
   (TS_NA + 1) x (TS_NX + 1) corners; the two triangles of each segment share them. Corner
   (ai along, xi across) in cell fractions: fx along x, fz along z. */
enum { TS_NA = 8, TS_NX = 2, TS_LAT = (TS_NA + 1) * (TS_NX + 1), TS_IDX = TS_NA * TS_NX * 6 };

static inline void ts_corner_f(const TerrainSeams& S, int pass, int ai, int xi, float* fx, float* fz)
{
    const float mf = (float)S.margin / (float)S.cell;
    const int NA = TS_NA, NX = TS_NX;
    const float p = (float)ai / NA;
    const float q = 1 - mf + mf * xi / NX;
    if (!pass) { *fx = q; *fz = p; }
    else       { *fx = p; *fz = q; }
}

/* A corner's position, its strip-sheet coordinate (unit 0) and its coordinate in the
   cell's own atlas rectangle (unit 1): x y z u0 v0 u1 v1. */
static inline void ts_corner_geo(const TerrainSeams& S, int pass, const TsPass& P, int k,
                                 int ax, int ay, float au0, float au1, float av0, float av1,
                                 float aus, float avs, float fx, float fz, float out[7])
{
    const float mf = (float)S.margin / (float)S.cell;
    const int sw = P.sw, sh = P.sh;
    const float W = P.W, H = P.H;
    const float sx0 = (float)((k % P.cols) * (sw + 2) + 1), sy0 = (float)((k / P.cols) * (sh + 2) + 1);
    float u, v;
    if (!pass) { u = sx0 + (fx - (1 - mf)) / mf * (float)sw; v = sy0 + fz * (float)sh; }
    else       { u = sx0 + fx * (float)sw; v = sy0 + (fz - (1 - mf)) / mf * (float)sh; }
    const float wx = (float)ax + fx, wz = (float)ay + fz;
    out[0] = wx; out[1] = terrain_y_cell(wx,wz,ax,ay); out[2] = wz;
    out[3] = u / W; out[4] = v / H;
    out[5] = (au0 + (au1 - au0) * fx) * aus;
    out[6] = (av0 + (av1 - av0) * fz) * avs;
}

/* A corner's colour: the cell's corner light s and tint t (NW, NE, SE, SW), blended at
   the corner's position in the cell. */
static inline void ts_corner_rgba(const float s[4], const unsigned char t[4][3], bool tinted,
                                  float fx, float fz, float rgba[4])
{
    const float w00 = (1 - fx) * (1 - fz), w10 = fx * (1 - fz), w11 = fx * fz, w01 = (1 - fx) * fz;
    const float sh_ = s[0] * w00 + s[1] * w10 + s[2] * w11 + s[3] * w01;
    rgba[0] = rgba[1] = rgba[2] = sh_;
    rgba[3] = 1.0f;                                   /* glColor3f's alpha is 1 */
    if (tinted) {
        for (int ch = 0; ch < 3; ch++)
            rgba[ch] = (t[0][ch] * w00 + t[1][ch] * w10 + t[2][ch] * w11 + t[3][ch] * w01) / 255.0f;
        rgba[3] = sh_;
    }
}

/* The six corners of segment (ia, ix) in drawing order, two triangles, as lattice
   indices ai * (TS_NX + 1) + xi. The left strips (pass 0) run along z, the top strips
   (pass 1) along x, which swaps which neighbour is the second and third corner. */
static inline void ts_quad_corners(int pass, int ia, int ix, int out[6])
{
    const int W = TS_NX + 1;
    const int c0 = ia * W + ix, c3 = (ia + 1) * W + ix + 1;
    const int c1 = pass ? (ia + 1) * W + ix : ia * W + ix + 1;
    const int c2 = pass ? ia * W + ix + 1 : (ia + 1) * W + ix;
    out[0] = c0; out[1] = c2; out[2] = c1; out[3] = c1; out[4] = c2; out[5] = c3;
}

void ts_strip_emit(const TerrainSeams& S, int pass, const TsPass& P, int k,
                          int ax, int ay, float au0, float au1, float av0, float av1,
                          float aus, float avs, const float s[4], const unsigned char t[4][3],
                          bool tinted);

void ts_strips_end(bool tinted, bool softCoast, GLuint atlGl, GLuint atGL);

/* The ground kept on the GPU (terrain_cache.h, defined once the buffer entry points are
   loaded): draw_terrain's cells and draw_terrain_seams' strips, false when the per-frame
   loop has to run instead. */
bool tcache_cells_draw(bool tinted, float us, float vs, bool enhVar, int enhSlots);
bool tcache_strips_draw(int pass, bool tinted, float aus, float avs, int nslots, const TtSlot* tab);
void tcache_free(void);

#endif /* OPENCNC3D_TERRAIN_SEAM_H */
