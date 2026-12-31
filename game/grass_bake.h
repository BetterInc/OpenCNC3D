/* ====================================================================================
 *  grass_bake.h -- EVERYTHING THE GRASS DOES ONCE, AT MAP LOAD.
 *
 *  This file reads the art, decides where grass grows, generates every blade in the
 *  map and puts the whole field into ONE static vertex buffer that is never rewritten.
 *  It draws nothing. The draw path is a separate file and is declared, not defined,
 *  at the bottom of this one.
 *
 *  WHY A STATIC BUFFER AND NOT A PER-VIEW REBUILD. Measured on this context: a client
 *  array rebuild of the visible grass costs 5 ms at 268k vertices and 39 ms at 1.34M:
 *  0.86 and 0.55 GB/s at 16 bytes a vertex. The identical geometry drawn from a static
 *  VBO costs 0.07 ms and 0.30 ms. That is 50x to 129x, and it is a property of the bus
 *  rather than of the card, so it transfers to every machine. Everything that
 *  MOVES during a match (wind, the shroud, tread marks, the fade under a new building,
 *  the density dial, the distance LOD) is a uniform or a texture the vertex stage
 *  reads. Nothing that moves is in this buffer.
 *
 *  THE VERTEX, 16 BYTES, three interleaved arrays. Verified with a compile probe:
 *  sizeof 16, offsets 0 / 6 / 12, no padding anywhere.
 *
 *      offset  type            name          meaning
 *       0      GLshort x3      px, py, pz    THE BLADE'S ROOT in world cells scaled by
 *                                            g_grassPosScale. IDENTICAL ON ALL FOUR
 *                                            CORNERS of the blade: the card must fade,
 *                                            sample the ground colour and read the wind
 *                                            as ONE thing, so nothing may vary a
 *                                            lookup between a blade's root and its tip.
 *       6      GLshort         side          -32767 left, +32767 right
 *       8      GLshort         b2t           0 at the root, 32767 at the tip
 *      10      GLshort         sd            distance from the root to the nearest
 *                                            silhouette edge (water, absent cell, the
 *                                            play rectangle's border), in 1/256 cell,
 *                                            saturating at g_grassSdRange, which
 *                                            grass_sd_range_of derives from the height
 *                                            dial's range ceiling and the uniform table
 *                                            below exports as uSdRange. On the default
 *                                            dials that is 1.216 cells, so 311 units.
 *      12      GLubyte         hgt           per blade height and width variation
 *      13      GLubyte         yaw           the card's bearing, 0..255 = 0..2pi
 *      14      GLubyte         phase         the blade's own offset into the wind cycle
 *      15      GLubyte         slot          the thinning slot, (s*255+63)/127, so
 *                                            gl_Color.a IS s/127 and the draw's
 *                                            uSlotCut = sc/127 compares against it
 *                                            directly
 *
 *      glVertexPointer  (3, GL_SHORT,         16, base +  0)
 *      glTexCoordPointer(3, GL_SHORT,         16, base +  6)
 *      glColorPointer   (4, GL_UNSIGNED_BYTE, 16, base + 12)
 *
 *  The type rules are not preference. glTexCoordPointer REFUSES GL_UNSIGNED_BYTE with
 *  GL_INVALID_ENUM and draws nothing; glColorPointer is the only array that takes
 *  bytes, and it NORMALISES, so gl_Color arrives as 0..1. GL_SHORT is legal on both
 *  and does NOT normalise, so the vertex shader scales by the constants exported
 *  below. This is the same smuggling TREE_VS uses to get four per-vertex extras
 *  through gl_Color (cnc_eyes.cpp:7705), for the same reason: fx_gl.h resolves no
 *  glVertexAttribPointer and no glBindAttribLocation, so the fixed-function arrays
 *  are the whole of what is available.
 *
 *  THE TOTALS, at the default bake ceiling of 128 slots a cell, 64 bytes a blade. The
 *  bake below was driven over the shipped packs off disk and these are the bytes it
 *  handed to glBufferData, but MIND THE RECTANGLE: the run supplied one fixed 62x62 play
 *  rectangle to every map instead of reading each map's own g_mapX..g_mapH
 *  (cnc_eyes.cpp:1123), so every row below covers 3,844 cells while its map covers fewer.
 *  SCG03EA's rect is 45x37, SCB31EA's is 60x60, SCB61EA's is 52x58. No row is therefore
 *  that map's own figure, and the first is out by more than a factor of two: 45x37 cells
 *  at 128 slots cannot exceed 213,120 blades = 13.01 MiB however green the art is. Read
 *  them as the cost of a full 62x62 field, which is what they measure.
 *
 *      A SUPPLIED 62x62 PLAY RECTANGLE inside a 64x64 grid
 *         SCG03EA, the densest sampled    452,663 blades   28,970,432 B   27.63 MiB
 *         SCB31EA                         322,957 blades   20,669,248 B   19.71 MiB
 *         SCB61EA, the thinnest sampled   268,277 blades   17,169,728 B   16.37 MiB
 *         256 tiles either way: 65,536 B of cumulative tables and 70,656 B of tile
 *         records, because tiles cover the GRID and the ones outside the rectangle
 *         simply hold no blades. 294,912 B of CPU mask, 16,384 B of per cell colour.
 *      The whole 64x64 grid as the rectangle, for scale: 484,295 / 354,873 / 291,063
 *      blades, 29.56 / 21.66 / 17.77 MiB. The arithmetic ceiling, every cell grass,
 *      is 524,288 blades and 33,554,432 B = 32.00 MiB.
 *
 *      256x256 GRID, 65536 cells, measured on USER50.pack with both gates lifted
 *         8,057,176 blades  515,659,264 B  491.77 MiB
 *         4096 tiles: 1,048,576 B of cumulative tables, 1,130,496 B of tile records,
 *         4,718,592 B of CPU mask, 262,144 B of per cell colour.
 *         The arithmetic ceiling is 8,388,608 blades and 536,870,912 B = 512.00 MiB.
 *
 *      The shared index buffer is 24,576 B (2048 blades x 6 indices x 2 B) for ANY
 *      map size, because every tile has the same blade stride.
 *
 *  SO THE 256 MAP IS REFUSED, LOUDLY, and this file says so at load rather than
 *  allocating half a gigabyte behind the player's back. Two gates, each naming its own
 *  constant and the number that broke it, both fired on real files in the run folder:
 *      GRASS_GRID_MAX     128 cells a side. USER50.pack is 256x256 and is turned away
 *                         before a single texel is read.
 *      GRASS_VBO_BUDGET   48 MiB. A 128x128 map that gets this far is turned away after
 *                         the mask pass, with its blade count, its size and the density
 *                         ceiling that WOULD have fitted, all three printed by the
 *                         refusal itself rather than quoted here. What is arithmetic is
 *                         only the bound above them: 128x128 cells at 128 slots is
 *                         2,097,152 blades = 128.00 MiB, and a play rectangle inside that
 *                         grid always comes in under it. A map whose theater fails the
 *                         gate in the mask pass stops there instead and never reaches
 *                         this check, whatever its size.
 *  In both cases grass is the only thing that stops. The rest of the Enhanced chain is
 *  untouched, which is the same promise the buffer entry points make below.
 *
 *  DETERMINISM. Nothing here reads a clock. Every blade's position, height, bearing and
 *  wind phase is an integer hash of (cell x, cell y, slot), the shape tree3d_hash
 *  (tree3d_mod.h:277) and tib3d_hash (tib3d_mod.h:268) both use and for the reason both
 *  of them state. The bake is a pure function of the pack, the play rectangle, the
 *  drawn atlas and the configuration struct, so G36c's five identical --shot digests
 *  are satisfied by construction.
 *
 *  CLASSIC AND WIN98 ARE UNTOUCHED. Nothing in this file is called unless g_fxActive.
 *  It uses no shader entry point at all: glGetTexImage is GL 1.0 core, and the five
 *  buffer entry points are resolved into their OWN optional group with their own ready
 *  flag. A driver without vertex buffer objects loses grass and keeps bloom, shadows,
 *  water and the trees.
 * ==================================================================================== */

#ifndef OPENCNC3D_GRASS_BAKE_H
#define OPENCNC3D_GRASS_BAKE_H

/* Include AFTER water_mod.h (cnc_eyes.cpp:6979). By then everything this file reads is
   in scope: PackCell and Pack (cnc_eyes.cpp:998, :1022), terrain_y (:1188), cell_shown
   (:6477), terrain_atlas_index (:6642), g_gridW / g_gridH (:1137), the play rectangle
   g_mapX..g_mapH (:1123), and, through remaster_tex.h (:149), tt_table / tt_slot_rect
   (terrain_tiles.h:4462, :4498) and edit_land_of (edit_tables.h:277). No forward
   declaration is needed for any of them. */

/* ---- the shape of the field ------------------------------------------------------ */

/* 4x4 cells to a tile, and this number must not move.
   Not to save draw calls: 24 draws over one buffer measured 0.28 ms against 0.25 ms for
   180 draws, so draw call count is irrelevant here. It is the granularity of the cull,
   and it is what keeps the 16-bit index ceiling out of the density dial's way. 4 verts
   a blade means a tile can hold 65536/4 = 16384 blades, which over 16 cells is 1024
   blades a cell: eight times the ceiling below, so THE TILE SIZE NEVER CHANGES WHEN THE
   DIAL MOVES. An 8x8 tile would cap the dial at 256 and would have had to halve itself
   the first time somebody pushed the slider past it, which is a layout moving under the
   person tuning it. Same idiom as cnc_eyes.cpp:7494, where the tiberium batch says of
   itself that "the batch flushes before it could overrun them". */
#define GRASS_TILE   4

/* The number of thinning slots, which is also the bake ceiling in blades a cell.
   The buffer is sized by THIS and thinned to the live density dial for free, so
   raising it costs memory at load and nothing at all per frame. */
#define GRASS_SLOTS  128

/* Texels of terrain art to a cell. TT_TS is the tile art's own size (terrain_tiles.h:15)
   and the mask is read at exactly that rate, so it can never disagree with the picture
   by more than half a texel. The per cell rule and this per texel rule disagree on
   15.2% of a real map, and 14.5 of those 15.2 points are the grass verges along roads
   and cliffs, which are the most visible boundary in the frame. */
#define GRASS_MASK_RES TT_TS

/* The two refusals. See the header note. */
#ifndef GRASS_GRID_MAX
#define GRASS_GRID_MAX    128
#endif
#ifndef GRASS_VBO_BUDGET
#define GRASS_VBO_BUDGET  (48u * 1024u * 1024u)
#endif

/* The skirt's units and its bounds. How FAR the skirt reaches is not a constant: it is
   derived at bake time from the height dial's RANGE CEILING, because the widest band the
   live height can ever ask for is what the baked distance has to be able to express.
   See grass_sd_range_of. The two bounds here only keep the short and the search cost
   finite.

   GRASS_SD_MAX IS A CEILING ON COST, NOT A FREE ONE. The whole cell radius the range
   rounds up to is the R of two square searches: the near block flag walks (2R+1)
   squared cells for every cell of the map, and the per blade distance walks the same
   square with a square root in it, twice, because the counting pass runs the same
   placement as the writing pass. A bigger radius also flags more cells as near block,
   so the bill grows faster than the square. At the default range of 1.216 cells R is 2
   and 25 tests; at this ceiling it is 289. The bake stays correct either way, so
   grass_bake warns about a large radius rather than refusing. */
#define GRASS_SD_STEP     256.0f      /* sd units a cell */
#define GRASS_SD_MIN      0.25f
#define GRASS_SD_MAX      8.0f

/* What the draw's vertex shader must divide by. Exported rather than repeated, because
   a mismatch here is a silent geometry bug, not a compile error. */
#define GRASS_SIDE_ONE    32767.0f
#define GRASS_B2T_ONE     32767.0f

/* ---- the buffer entry points, IN THEIR OWN OPTIONAL GROUP ------------------------- */

/* fx_gl.h resolves 26 pointers and not one of them is a buffer call: a repo wide search
   for glGenBuffers, glBindBuffer, glBufferData, glBufferSubData and glDeleteBuffers
   over game/ finds nothing. So grass has to resolve its own, and it MUST NOT do it
   through fx_proc. fx_proc's FX_REQ path sets fx_gl_missing, and fx_gl.h:246 turns that
   into fx_gl_ready = 0, which takes down bloom, shadows, water and the tree pass with
   it (fx_gl.h:180-186 puts the decision on the resolve line for exactly this reason).
   Five new required pointers would mean a driver with no vertex buffer objects loses
   the whole Enhanced chain to buy grass it was never going to get. This group is
   separate, is resolved on first use, and reports its own failure. */

#ifndef GL_ARRAY_BUFFER
#define GL_ARRAY_BUFFER          0x8892
#endif
#ifndef GL_ELEMENT_ARRAY_BUFFER
#define GL_ELEMENT_ARRAY_BUFFER  0x8893
#endif
#ifndef GL_STATIC_DRAW
#define GL_STATIC_DRAW           0x88E4
#endif
#ifndef GL_BUFFER_SIZE
#define GL_BUFFER_SIZE          0x8764
#endif

typedef void (APIENTRY *GRPFNGENBUFFERS)(GLsizei, GLuint*);
typedef void (APIENTRY *GRPFNDELETEBUFFERS)(GLsizei, const GLuint*);
typedef void (APIENTRY *GRPFNBINDBUFFER)(GLenum, GLuint);
typedef void (APIENTRY *GRPFNBUFFERDATA)(GLenum, FxGLsizeiptr, const void*, GLenum);
typedef void (APIENTRY *GRPFNBUFFERSUBDATA)(GLenum, FxGLsizeiptr, FxGLsizeiptr, const void*);
typedef void (APIENTRY *GRPFNGETBUFFERPARAMETERIV)(GLenum, GLenum, GLint*);

extern GRPFNGENBUFFERS     gr_glGenBuffers;
extern GRPFNDELETEBUFFERS  gr_glDeleteBuffers;
extern GRPFNBINDBUFFER     gr_glBindBuffer;
extern GRPFNBUFFERDATA     gr_glBufferData;
extern GRPFNBUFFERSUBDATA  gr_glBufferSubData;
extern GRPFNGETBUFFERPARAMETERIV gr_glGetBufferParameteriv;

/* Every GL_ARRAY_BUFFER bind in this renderer comes through gr_glBindBuffer, so the
   binding is known without asking for it (gl_state_cache.h); a delete can unbind the
   bound buffer, so it forgets. */
static inline void gls_bind_buffer(GLenum t, GLuint b)
{
    if(t!=GL_ARRAY_BUFFER || !gls_reduce_calls() || !g_glsArrayKnown || g_glsArray!=b)
        (gr_glBindBuffer)(t, b);
    else if (gls_query_verify()) gls_verify_skip_i("skip array buffer bind", GL_ARRAY_BUFFER_BINDING, (GLint)b);
    if (t == GL_ARRAY_BUFFER) { g_glsArray = b; g_glsArrayKnown = true; }
    else if (t == GL_ELEMENT_ARRAY_BUFFER) { g_glsElement.i[0] = (GLint)b; g_glsElement.known = true; }
}
static inline void gls_delete_buffers(GLsizei n, const GLuint* b)
{
    (gr_glDeleteBuffers)(n, b);
    g_glsArrayKnown = false;
    g_glsElement.known = false;
}
#define gr_glBindBuffer(t, b)    gls_bind_buffer((t), (b))
#define gr_glDeleteBuffers(n, b) gls_delete_buffers((n), (b))
#define gr_glGetBufferParameteriv(t, p, o) GLS_ASK("glGetBufferParameteriv", gr_glGetBufferParameteriv(t, p, o))

extern int  g_grassBufReady;
extern int  g_grassBufTried;
extern char g_grassBufWhy[160];

void* grass_proc(const char* core, const char* alt);

bool grass_store_made(GLenum target, unsigned long want, const char* what);

/* ---- what the bake produces ------------------------------------------------------ */

struct GrassVert {
    GLshort px, py, pz;          /* the ROOT, identical on all four corners           */
    GLshort side, b2t, sd;       /* corner, and the skirt distance at the root        */
    GLubyte hgt, yaw, phase, slot;
};

/* One 4x4 cell tile. 276 bytes, measured.

   cum[] IS THE ANTI POP, and it is why the density dial and the distance LOD are the
   same mechanism. Blades are written SLOT MAJOR inside a tile (slot 0 of every cell in
   the tile, then slot 1 of every cell, and so on), so the first N blades of a tile are
   always a UNIFORM thinning of the whole tile rather than fully grassed cells beside
   bald ones. cum[i] is the number of blades in the tile whose slot is i or lower, so
   drawing cum[i] blades draws exactly the slots up to i, in every tile, uniform or not.

   The draw picks a FRACTIONAL slot cutoff sc in [0, GRASS_SLOTS-1], sets
       count    = cum[(int)sc]
       uSlotCut = sc / 127.0
   and the vertex's gl_Color.a is its own slot / 127. Count and fade then name the same
   number: the blades that are drawn are exactly those with slot <= floor(sc), and
   uSlotCut says how far through that last slot the cut has travelled, so the shader
   fades it out instead of dropping it. Getting this wrong is not cosmetic. A cutoff
   expressed as a fraction of the tile's ACTUAL blade count puts the fade twenty four
   slots above the highest blade drawn on a uniform tile, and the LOD then pops at every
   band boundary, which is the whole thing the table exists to prevent.

   cum is indexed 0..GRASS_SLOTS-1 and cum[GRASS_SLOTS-1] is the tile total, so full
   density is expressible. A table of "blades with slot strictly less than i" cannot say
   "all of them" without a 129th entry.

   y0 and y1 bracket the BLADES and not the roots. ylo and yhi are gathered from root
   heights, so the top of the bracket has the tallest tip the height dial's RANGE can
   grow added to it, height_ceiling * (1 + vary_ceiling), which is 0.435 cells on the
   defaults. Under a pitched camera a higher point projects higher on screen, the fact
   the shroud blanket's own lid rests on (game/shroud_mod.h:642-645), so a bracket taken
   from the roots alone reports a tile as below the frustum while its grass is in frame,
   and a cull built on it would drop four cells of grass at a time along that edge. */
struct GrassTile {
    unsigned short cx, cy;                   /* tile origin in CELLS                   */
    unsigned int   vert0;                    /* first vertex of this tile in the VBO   */
    unsigned int   blades;                   /* blades in this tile                    */
    float          y0, y1;                   /* world y bracket of its BLADES, for the cull */
    unsigned short cum[GRASS_SLOTS];
};

/* Everything the bake reads that is not the pack. Passed in rather than reached for,
   because the sync guard has to compare it: water_field_sync carries exactly this and
   for exactly this reason (water_mod.h:775 compares g_fx.water_current and
   g_fx.water_river_width, "which exists so the two dials the build reads are live").
   A build time value that is not in this struct is a dead slider in the panel. */
struct GrassBakeCfg {
    float theater_cut;    /* green excess a bank must clear to grow grass at all       */
    float colour_sd;      /* how many standard deviations below the CLEAR1 mean the cut sits */
    int   den_max;        /* bake ceiling, blades a cell, 1..GRASS_SLOTS               */
    float height_ceiling; /* the TOP OF THE HEIGHT DIAL'S RANGE, cells. Not its value. */
    float vary_ceiling;   /* the top of the height variation dial's range              */
    float pitch_min;      /* the SHALLOWEST pitch the camera can reach, radians        */
    float fovy_max;       /* the WIDEST vertical field of view it can reach, radians   */
};

GrassBakeCfg grass_bake_cfg_default(void);

/* ---- the bake's state ------------------------------------------------------------ */

extern GLuint g_grassVBO;                 /* one static buffer, the whole map      */
extern GLuint g_grassIBO;                 /* one shared index list, any map size   */
extern GLuint g_grassGroundTex;           /* per cell RGB = drawn ground, A = cover */

extern std::vector<GrassTile>     g_grassTile;
extern std::vector<unsigned char> g_grassMask;   /* one BIT a terrain texel            */
extern std::vector<unsigned char> g_grassCellCov;/* 0..255 grass fraction of the cell  */
extern std::vector<unsigned char> g_grassBlock;  /* 1 = no grass and a silhouette edge */
extern std::vector<unsigned char> g_grassNearBlock;

extern int    g_grassTilesX, g_grassTilesY;
extern int    g_grassMaskW, g_grassMaskH;
extern float  g_grassPosScale;       /* vertex units a cell; see below        */
extern float  g_grassCut;              /* the learned green fraction cut        */
extern float  g_grassSdRange;          /* cells the skirt distance can express  */
extern int    g_grassSdCells;             /* the same, as a whole cell radius      */
extern unsigned g_grassBlades;
extern unsigned g_grassBytes;

/* The sync guard's memory of what it built from. */
extern char  g_grassScen[17];
extern int   g_grassGridW, g_grassGridH;
extern int   g_grassRect[4];
extern int   g_grassAtlas;
extern GLuint g_grassAtlasGL;
extern unsigned g_grassClearSignature;
extern GrassBakeCfg g_grassCfg;
extern int   g_grassHave;
extern int   g_grassRefused;   /* the last attempt refused, and printed why */

/* THE POSITION SCALE, and its third step.
   The root is stored in short world units. 1/256 cell is the brain's own lepton
   (cnc_eyes.cpp:5415), and it is the right unit up to 127 cells. At 128 cells the east
   edge reaches 32768, one past the signed short, and wraps to -32768: the last column
   of the map would read its wind phase, its ground colour and its skirt distance out of
   the opposite corner, silently, one column wide. So the scale steps down. It is a
   whole power of two so the shader's multiply is exact.

      grid <= 127   256 units a cell   placement quantum 1/256 cell
      grid <= 255   128 units a cell   placement quantum 1/128 cell
      otherwise      64 units a cell   placement quantum 1/64  cell

   The third step exists to be correct at the ceiling this build actually supports
   (C3D_MAP_MAX is 256, c3d_ceiling.h:45, raised from 128), even though GRASS_GRID_MAX
   currently refuses a grid that would need it. A per tile origin would keep 1/256
   everywhere and the tile record already carries cx and cy for it; that is the change
   to make if the ring below is ever built. */
static float grass_pos_scale_for(int gw, int gh)
{
    const int g = gw > gh ? gw : gh;
    if (g * 256 <= 32767) return 256.0f;
    if (g * 128 <= 32767) return 128.0f;
    return 64.0f;
}

float grass_sd_range_of(const GrassBakeCfg& c);

/* ---- the hash -------------------------------------------------------------------- */

/* The same mixer tib3d_hash uses (tib3d_mod.h:268), with the blade's slot folded in as
   the third term the way draw_tiberium already folds its clump index. Integer, bit
   exact, never a random number and never the clock, so the field is identical on every
   run of the same map and two --shot runs stay byte identical. */
static unsigned grass_hash(int x, int y, unsigned k)
{
    unsigned h = (unsigned)x * 73856093u ^ (unsigned)y * 19349663u ^ k * 83492791u;
    h ^= h >> 13; h *= 2654435761u; h ^= h >> 16;
    return h;
}

static inline GLshort grass_short(float v)
{
    long q = lrintf(v);
    if (q >  32767l) q =  32767l;
    if (q < -32767l) q = -32767l;
    return (GLshort)q;
}

/* ---- reading the art ------------------------------------------------------------- */

/* THE MASK AND THE COLOUR COME FROM DIFFERENT SHEETS, and that split is the design.
 *
 * THE MASK is read from the CARTRIDGE atlas, which the pack always keeps
 * (cnc_eyes.cpp:2096-2098 copies it into p.terrainCart before anything else touches it).
 * On that sheet the CLEAR1 palette sits +0.1723 above neutral in green fraction with a
 * standard deviation of 0.0116, so a cut three deviations below its mean separates
 * grass from road, cliff, rock and shore cleanly. Measured again here, independently:
 * TEMPERAT cartridge mean 0.5056, sd 0.0116, cut 0.4708.
 *
 * THE 1995 DOS SHEET CANNOT DO THIS JOB. Its CLEAR1 mean is only +0.0513 above neutral
 * with a deviation 3.6 times wider, and at zero tolerance its CLEAR1 palette already
 * matches 73.4% of ROAD texels. A mask built from it carpets every road in grass.
 *
 * AND THE CARTRIDGE COPY IS THE RIGHT COPY FOR ANOTHER REASON. It is taken at
 * cnc_eyes.cpp:2096, BEFORE fx_bleed_rgba runs over the same buffer at :2117. The bleed
 * writes colour into alpha 0 texels so bilinear has something to average; the mask
 * therefore reads TRUE holes where the GPU readback of the drawn sheet would read bled
 * colour. That is the right way round and it is load bearing.
 *
 * THE COLOUR is read from whichever atlas is DRAWN, off the GPU, exactly as
 * water_mod.h:673-687 already reads the sand under the sea, and for the reason stated
 * there: only the cartridge sheet is kept and it is not the one on screen. Flipping
 * --texset then repaints the grass and never moves it, which is both correct and what
 * the split buys.
 *
 * TD'S OWN LAND TABLE IS BLIND TO ROADS. Every template D01 through D43 carries
 * Land = EDIT_LAND_CLEAR in both columns (edit_tables.h:150-192), so edit_land_of
 * cannot find a road and anyone reaching for it as the whole classifier will grow grass
 * down the middle of every one of them. It is used here for the WATER veto only, where
 * it is exact.
 */

bool grass_atlas_readback(int ti, std::vector<unsigned char>& out,
                                 int* w, int* h, int* uw, int* uh);

/* The green fraction of one RGBA texel, and whether it is opaque enough to count.
   g/(r+g+b) rather than a distance to a palette, because the same visual green is
   stored as (48,92,41) inside CLEAR1 and (49,90,41) inside D01: two different 5 bit
   expansions in one sheet, so a set membership rule misses half of it while a ratio
   rule does not. */
static inline bool grass_texel_green(const unsigned char* q, float* g)
{
    if (q[3] < 128) return false;
    const int t = (int)q[0] + (int)q[1] + (int)q[2];
    if (t <= 0) return false;
    *g = (float)q[1] / (float)t;
    return true;
}

bool grass_learn_cut(const unsigned char* cart, int cw, int ch,
                            const GrassBakeCfg& cfg, float* cut, float* excess);

/* ---- the mask, the coverage and the skirt ---------------------------------------- */

static inline int grass_mask_get(int tx, int ty)
{
    if (tx < 0 || ty < 0 || tx >= g_grassMaskW || ty >= g_grassMaskH) return 0;
    const size_t bit = (size_t)ty * g_grassMaskW + tx;
    return (g_grassMask[bit >> 3] >> (bit & 7)) & 1;
}

static inline void grass_mask_set(int tx, int ty)
{
    const size_t bit = (size_t)ty * g_grassMaskW + tx;
    g_grassMask[bit >> 3] |= (unsigned char)(1u << (bit & 7));
}

int grass_cell_land(const PackCell& c, int uw, int uh, const int* rev, int nrev);

/* Build the per texel mask, the per cell coverage, and the per cell block flag.
   Returns false when this pack or this theater has no grass at all. */
/* Enhanced uses the SAME saved Outline Check coverage as the terrain finish.
   Cartridge edge-green texels are not grass on the remastered beach. RA uses its own
   map cells, never the TD placeholder pack. Keep only 24x24 coverage on the CPU. */
static bool grass_native_mask_wanted(void)
{
    return fx_texset_get()==FX_TEX_ENH && (!strcmp(g_pack.theater,"TEMPERAT")||!strcmp(g_pack.theater,"RATEMP"));
}
extern bool g_grassNativeMask;
bool grass_mask_build_native(void);

bool grass_mask_build(const GrassBakeCfg& cfg);

/* ---- one blade ------------------------------------------------------------------- */

struct GrassBlade {
    float x, y, z;                 /* the root, world cells                            */
    float sd;                      /* cells to the nearest silhouette edge, saturating  */
    unsigned char hgt, yaw, phase;
};

float grass_skirt_dist(int cx, int cy, float wx, float wz);

bool grass_blade_at(int cx, int cy, int slot, GrassBlade* out);

unsigned grass_emit_tile(GrassTile& t, int denMax, float tipRise, GrassVert* out);

/* ---- the geometry ---------------------------------------------------------------- */

bool grass_geometry_build(const GrassBakeCfg& cfg);

/* ---- the ground colour ----------------------------------------------------------- */

bool grass_colour_build(void);

/* ---- the public face ------------------------------------------------------------- */

void grass_free(void);

/* What the last attempt was made FROM, which is not the same thing as what the field IS.
   A successful bake commits this as the field's identity; a REFUSED bake records it too,
   so the guard below can tell a map that has already said no from a map nothing has been
   tried on yet. Without that record the guard has only g_grassHave to read, and a map
   that refuses itself rebuilds from scratch on every frame for ever: two of the three
   refusals fire only AFTER the mask pass, so the whole cost is paid and thrown away each
   time. grass_buf_load latches itself the same way and for the same reason. It is one
   helper rather than two copies because the two call sites have to stamp exactly the
   same fields the guard compares, and a field added to one copy and not the other is a
   stale bake nothing complains about. */
static void grass_bake_stamp(const GrassBakeCfg& cfg)
{
    snprintf(g_grassScen, sizeof g_grassScen, "%s", g_pack.scen);
    g_grassGridW = g_gridW; g_grassGridH = g_gridH;
    g_grassRect[0] = g_mapX; g_grassRect[1] = g_mapY;
    g_grassRect[2] = g_mapW; g_grassRect[3] = g_mapH;
    g_grassCfg = cfg;
}

bool grass_bake(const GrassBakeCfg& cfg);

bool grass_bake_sync(const GrassBakeCfg& cfg);

/* ---- what the draw path must supply ---------------------------------------------- */

/* Declared here, defined by the grass draw file, which is included after this one. Same
   shape as the water and remaster forward declarations at cnc_eyes.cpp:6669-6670.

   grass_draw() belongs after the opaque and cutout passes so a blade depth tests against
   hulls, and BEFORE shroud_dispatch_draw so the blanket covers the blades as well as the
   ground under them. That second bound is the load bearing one: placed after the blanket
   instead, grass over mapped but unseen ground comes out 1 / (1 - a) brighter than the
   ground it stands in, which is the bright reveal ring the shroud note above measures.
   Any slot in that window is still a long way before fx_world_end, so the whole post
   chain runs over the finished picture. It draws ALPHA BLENDED with GL_DEPTH_TEST on,
   glDepthMask(GL_FALSE), no alpha test and no culling, and it writes NOTHING into the
   ground normal pass. That is the keystone: because grass leaves no depth behind, the
   terrain's own normal triangle still fills the pixel at alpha 1.0, and the post chain
   lights a blade exactly as it lights the ground beside it. There is therefore no N dot L
   anywhere in the grass shader, and no second grass pass.

   THE CRUSH FILE owns the LIVE half of the field, the half this file deliberately
   does not bake: the per corner light term (oneSun ? 160/255 : terrain_shade) times
   shroud_corner_vis, the per corner CM TINT that terrain_tint_shrouded returns for
   that same shroud fraction, and the crush field. Once per engine tick, never per
   frame.

   THE TINT IS HALF OF THAT HANDOFF, not an extra. The layer is on unless --nocmtint
   turns it off, and draw_terrain applies it to every corner it draws whenever
   terrain_tint_live() is true (cnc_eyes.cpp:6813, :6927-6930). So the blade's root
   colour is

       (stored atlas RGB - tint) * light

   with the subtraction BEFORE the multiply, which is the ground's own combiner
   (cnc_eyes.cpp:6600-6628) and is also why the ground cannot fold the tint into a
   vertex colour and pays for a second texture stage instead: the subtracted amount
   does not depend on the texel. A root that keeps what the ground beside it subtracted
   holds up to 25 of 255 on level ground on the shipped packs, about 16 output levels
   once the light is applied, and the tint is per channel rather than grey, so the
   blade reads warm as well as bright exactly where the colour map varies. That is the
   sticker the ground colour comment above names, at a fifth of its size.

   THE UNIFORMS THIS BAKE DEFINES, and which the draw must not invent for itself:
       uPosScale   1.0 / g_grassPosScale                world cells a vertex unit
       uSideScale  1.0 / GRASS_SIDE_ONE
       uB2TScale   1.0 / GRASS_B2T_ONE
       uSdScale    1.0 / GRASS_SD_STEP                  cells a sd unit
       uSdRange    g_grassSdRange                       where the baked distance saturates
       uFieldScale (1.0/g_gridW, 1.0/g_gridH)           g_grassGroundTex, at the ROOT
       uSlotCut    sc / (GRASS_SLOTS - 1)               with count = tile.cum[(int)sc]
       uSkirt      live height * cot(top row)           the band sd fades over

   uSkirt IS A COTANGENT, AND ITS ANGLE IS THE TOP ROW'S. A blade of live height h covers
   h * cot(elevation) of ground behind it, so the band widens as the view flattens;
   h / cos(pitch) is a length along the ray rather than a distance on the ground and
   moves the wrong way. Elevation varies down the screen, so one uniform for the whole
   frame has to take the top row's, pitch - fovy/2, or the skirt is short by nearly a
   factor of three exactly where the ground is seen most obliquely.

   THE SKIRT IS WHY sd IS IN THE VERTEX. Where a blade overlaps an object or the void the
   keystone inverts: the pixel's depth belongs to the object, the ground normal buffer's
   alpha is 0, the ground's own sun term is skipped and the ambient occlusion weight
   doubles against ssao_ground, which is a dark halo one blade tall around the base of
   every structure and every unit. WATER AND THE PLAY RECTANGLE'S BORDER ARE NOT ON THAT
   LIST, and nothing here may be sized from a halo at either of them. The ground normal
   pass (fx_draw_terrain_normals) redraws every shown cell with the alpha test off and
   does not skip the holed ones, and the sea floor under them is built from the same
   corner heights, so that quad passes its own depth and a sea pixel reaches the light
   pass at alpha 1, lit exactly as the sand beside it. The terrain margin is four cells
   and those cells are drawn and lit the same way, so the void that does invert the
   keystone begins four cells OUTSIDE the play rectangle, further out than a blade
   reaches. The fix is that no blade may put ink over an object edge. The STATIC skirt,
   water and the play rectangle's border, is kept for its own reason instead, which is
   that a blade has no business standing in the sea or on the map's outer ring: this file
   measures the distance and the draw fades the blade to nothing across it, and that band
   is sized from the blade's own reach. For the MOVING edges, buildings and vehicles, the
   same skirt has to be added to the flatten field's footprint, and that field is not this
   file's. */
bool grass_draw(void);
/* The live half of the field is the crush file's, and it is two functions rather than
   one: grass_crush_note_tick() records the tick with no GL, grass_crush_sim() replays
   it. Neither is declared here, because neither is called from this file. */

/* ---- what this file does not do, stated rather than left to be found -------------- *
 *
 * 1. A BUILDING PAD MOVES THE GROUND UNDER BAKED VERTICES. g_padOn and g_padH level the
 *    corners under a structure (corner_raw, cnc_eyes.cpp:1182-1186), so terrain_y changes
 *    after this bake ran and the feet of blades on a tile that straddles a pad no longer
 *    touch the ground. The same is true of the editor's height brush, which invalidates
 *    g_shadeReady in six places for the same underlying reason. There is no incremental
 *    path here. The mask, the coverage and the block flags are deliberately KEPT rather
 *    than freed after the bake, and grass_emit_tile is written to take a destination
 *    pointer, so rewriting the affected tiles through gr_glBufferSubData is a caller and
 *    not a rewrite. On a 64x64 map keeping them costs 296 KB against a 26 MB buffer.
 *
 * 2. A TEXSET FLIP READS THE SAME ATLAS OFF THE GPU TWICE, once here and once in
 *    water_field_sync. Sharing one readback is worth doing and needs a change in
 *    water_mod.h, which this file does not own.
 *
 * 3. THE SKIRT IS BAKED FROM THE HEIGHT DIAL'S RANGE CEILING, not from its value, so the
 *    height slider stays live. The consequence is that sd saturates at 1.216 cells on
 *    the defaults, and the draw's fade band, computed from the LIVE height and the
 *    frame's own top row, is what actually decides the skirt. Widening the height dial's
 *    RANGE, as opposed to moving it, does invalidate the buffer, which is why
 *    height_ceiling and vary_ceiling are in the configuration the sync guard compares.
 *
 * 4. NO RESIDENCY RING. A grid above GRASS_GRID_MAX is refused rather than windowed.
 *    One shipped pack is 256x256 and two are 128x128, so this is a real refusal on real
 *    files, not a hypothetical one.
 */

#endif /* OPENCNC3D_GRASS_BAKE_H */
