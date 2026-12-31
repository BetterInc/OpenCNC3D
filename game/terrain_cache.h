/* ---------------------------------------------------------------------------------- *
 *  THE GROUND, KEPT ON THE GPU.
 *
 *  draw_terrain and draw_terrain_seams run once for the frame and once more for the sea's
 *  reflection, and each time they used to recompute every corner of every cell in view:
 *  its height under the strip (terrain_y), its texture coordinates, its light, and send
 *  the lot. None of that changes from one frame to the next except the light, and the
 *  light only where the shroud moved. Measured on two Windows PCs, the reflection alone
 *  was the largest pass of the frame.
 *
 *  So the shape is built once per map into buffers on the GPU, the cells as six corners
 *  each and every seam strip as its TS_LAT shared corners with an index list, in the
 *  order the per-frame loops visit them. Each cell's corner light is remembered; a pass
 *  recomputes the light of each cell it draws, exactly as before, and only a cell whose
 *  light differs from the remembered one has its colours rebuilt and sent again. Then
 *  the cells and strips the pass admits go down in runs of consecutive records, so the
 *  triangles, their corners and their order are those of the loops they replace, and
 *  where blending makes order matter (the strips) it is the same order.
 *
 *  Not in the editor (it rewrites cells and heights in place every frame) and not on a
 *  driver without buffers: those keep the per-frame path. Red Alert's ground is another
 *  map with another sheet, and keeps its own buffers the same way (ra3d_terrain.h, which
 *  uses the stage and array helpers below). OPENCNC3D_TERRAIN_CACHE=0 turns both off for an
 *  A/B.
 * ---------------------------------------------------------------------------------- */
#ifndef OPENCNC3D_TERRAIN_CACHE_H
#define OPENCNC3D_TERRAIN_CACHE_H

#ifndef GL_ELEMENT_ARRAY_BUFFER
#define GL_ELEMENT_ARRAY_BUFFER 0x8893
#endif
#ifndef GL_DYNAMIC_DRAW
#define GL_DYNAMIC_DRAW         0x88E8
#endif

/* One cell's corner light, NW NE SE SW, as terrain_cell_light gives it. Zeroed whole
   before it is filled, so two of them compare with memcmp. */
struct TcLight { float s[4]; unsigned char t[4][3]; unsigned char tinted, known; };

/* Everything the shape of the cells is computed from. Compared whole. */
struct TcKey {
    const void* cells; size_t ncells; unsigned gen, pad;
    int gridW, gridH, mapX, mapY, mapW, mapH, margin, clip, relief, varOff, enhVar, enhSlots, atlas;
    float base, us, vs;
};
/* And the strips': the seam sheets, their tables and the atlas scale. */
struct TcSeamKey {
    GLuint texL, texT; int cell, margin, colsL, colsT, wL, hL, wT, hT, nslots;
    size_t slotL, slotT; const void* tab; float aus, avs;
};

struct TcStage {                     /* one set of buffers */
    std::vector<float> geo, col;     /* per corner: geometry (5 or 7 floats), colour (4) */
    GLuint geoVbo, colVbo, idxVbo;
    size_t dirtyLo, dirtyHi;         /* corners whose colour changed since the last upload */
};

struct TerrainCache {
    bool cellsBuilt, stripsBuilt, failed;
    TcKey key;
    TcSeamKey seamKey;
    /* the cells: six corners per record, x y z u v */
    std::vector<int> cellRec;        /* record -> pack cell */
    std::vector<int> recOfCell;      /* pack cell -> record, or -1 */
    TcStage A;
    /* the strips, pass 0 (left) then pass 1 (top): TS_LAT corners each, x y z u0 v0 u1 v1 */
    std::vector<int> stripCell[2];   /* strip -> pack cell a */
    std::vector<int> stripBx[2], stripBy[2];
    std::vector<int> stripK[2];      /* strip -> its strip in the pass's sheet */
    std::vector<int> stripOfCell[2]; /* pack cell -> strip, or -1 */
    std::vector<float> fxz;          /* per strip corner: its fraction of the cell */
    std::vector<unsigned> idx;       /* TS_IDX per strip, absolute */
    size_t stripFirst[2];            /* first strip of each pass */
    TcStage B;
    std::vector<TcLight> light;      /* per pack cell */
    unsigned revSeq;                 /* g_groundSeq the shape was last brought up to date at */
    unsigned stripPlane;             /* water_plane_epoch when the strips were last built whole */
};
extern TerrainCache g_tc;

bool tcache_switch_on(void);

void tcache_stage_free(TcStage& s);

static bool tcache_usable(void)
{
    return !g_editOn && !g_raModule && !g_tc.failed && tcache_switch_on() && grass_buf_load();
}

bool tcache_store(GLuint* vbo, GLenum target, const void* data, size_t bytes, GLenum usage);

static void tcache_dirty(TcStage& s, size_t lo, size_t hi)
{
    if (s.dirtyLo == s.dirtyHi) { s.dirtyLo = lo; s.dirtyHi = hi; return; }
    if (lo < s.dirtyLo) s.dirtyLo = lo;
    if (hi > s.dirtyHi) s.dirtyHi = hi;
}

void tcache_upload_colours(TcStage& s);

void tcache_colour_cell(int rec, const TcLight& L);

static void tcache_colour_strip(int strip, const TcLight& L)
{
    const size_t v0 = (size_t)strip * TS_LAT;
    for (int j = 0; j < TS_LAT; j++)
        ts_corner_rgba(L.s, L.t, L.tinted != 0, g_tc.fxz[(v0 + j) * 2], g_tc.fxz[(v0 + j) * 2 + 1],
                       &g_tc.B.col[(v0 + j) * 4]);
    tcache_dirty(g_tc.B, v0, v0 + TS_LAT);
}

void tcache_light(int i, const PackCell& c, bool tinted);

void tcache_key_now(TcKey* k, float us, float vs, bool enhVar, int enhSlots);

void tcache_cell_geo(const PackCell& c, float us, float vs, bool enhVar, int enhSlots, float V[30]);

bool tcache_build_cells(const TcKey& k, float us, float vs, bool enhVar, int enhSlots);

void tcache_arrays_begin(const TcStage& s, int stride, bool unit1);

/* ---- A BUILDING MOVES A FEW CELLS, NOT THE MAP ----
   A pad change used to throw the whole cache away: every cell and strip laid again, both
   stores reallocated and every light forgotten, so every cell in view was coloured and
   sent again on the next draw. The heights are the only thing a pad reaches, so when the
   key differs in nothing but the pad epoch, the records of the cells the revision grid
   stamped since the last refresh are laid again with the same functions and sent over
   their old bytes, and everything else stays. A cell's light does not read the pad, so
   the remembered lights and colours stay right. The strips also read the water plane,
   which the key does not hold; a plane that moved since they were laid sends this back
   to the whole rebuild, as before. */
typedef void (APIENTRY *GroundGetBufferSubData)(GLenum, FxGLsizeiptr, FxGLsizeiptr, void*);
/* Send the corners [lo, hi) of a geometry array over their old bytes. */
static void ground_send_range(GLuint vbo, const std::vector<float>& geo, int stride, size_t lo, size_t hi)
{
    if (lo >= hi) return;
    gr_glBindBuffer(GL_ARRAY_BUFFER, vbo);
    gr_glBufferSubData(GL_ARRAY_BUFFER, (FxGLsizeiptr)(lo * stride * sizeof(float)),
                       (FxGLsizeiptr)((hi - lo) * stride * sizeof(float)), &geo[lo * stride]);
    gr_glBindBuffer(GL_ARRAY_BUFFER, 0);
}
void ground_patch_record(GLuint vbo, std::vector<float>& geo, int stride, int corners, size_t rec,
                                const float* fresh, size_t& runLo, size_t& runHi, long& patched);
bool tcache_build_strips(const TcSeamKey& sk, float aus, float avs, int nslots);
bool tcache_patch(const TcKey& k, float us, float vs, bool enhVar, int enhSlots);

#endif /* OPENCNC3D_TERRAIN_CACHE_H */
