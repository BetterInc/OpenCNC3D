/* ================================================================================== *
 *  foliage3d_mod.h -- bushes and grass clumps scattered over plain grass.
 *
 *  WHAT THIS IS. The cartridge's maps carry trees, and nothing smaller: between the
 *  trees a temperate field is one flat grass texture. This module stands bushes and
 *  clumps of tall grass on it, from a Unity Asset Store pack ("Realistic Grass and Bush
 *  Pack1", two bushes and three grass clumps), under ENHANCED ONLY. Nothing here
 *  is faithful to the console and nothing claims to be: it is decoration, placed by the
 *  renderer, with no counterpart in the engine.
 *
 *  WHERE A PLANT MAY STAND, which is the one rule the whole feature rests on. On a
 *  temperate map, in a cell whose terrain is the clear template (atlas slots 0 to 15,
 *  the same one-compare test the ground patches use, so a road, a bridge, water, a
 *  shore, a cliff or a rough patch is never plain grass), that shows on the map and is
 *  not under the shroud, and that holds none of: tiberium, a wall, a crate, a smudge
 *  (a crater or a building's apron), a building's footprint, or a terrain object (a tree,
 *  a rock, a clump). fol_margin then keeps each plant that far from every cell that
 *  fails the test, so a bush does not lean out over the road beside it.
 *
 *  THE SAME MAP GIVES THE SAME PLANTS EVERY TIME. Which cell carries a plant, which
 *  model, how big, how turned and how tilted are all hashes of the cell and the seed
 *  dial, so two --shot runs of one script produce identical frames. The field that
 *  gathers plants into thickets is value noise over the same hash.
 *
 *  HOW IT IS DRAWN, and why that way. The pack is written in the trees' own format
 *  (tools/art/foliage/bake_foliage3d.py) and drawn with the trees' own GLSL, so a bush is
 *  lit by the same sun, sky, occlusion, transmission and wind as the wood beside it.
 *  What differs is the submission. A map carries a few dozen trees and hundreds to
 *  thousands of these, so each is not a draw: the map is cut into 8x8 cell chunks and
 *  every plant in a chunk is baked into world space in one vertex buffer per model,
 *  drawn with the tree program's placement uniforms at identity. A chunk is rebuilt
 *  only when what it depends on changes (its cells' eligibility, a ring around them for
 *  the margin, the ground's heights, or a layout dial), which is what a building going
 *  down, tiberium spreading or the shroud lifting looks like from here.
 *
 *  THE WIND IS PER CHUNK, NOT PER PLANT. The sway is a shear the tree program takes as
 *  a uniform, so every plant in one chunk and one model sways on one phase. The flutter
 *  term is keyed on each vertex's world position, so neighbours still disagree, and the
 *  sway is small; a chunk seam cannot show because plants are separate objects.
 *
 *  TIER 2 ONLY. Vertex buffers and the tree program; the Win98 build draws none of it.
 *  Listed as absent in docs/tier1-gap.md.
 * ================================================================================== */
#ifndef FOLIAGE3D_MOD_H
#define FOLIAGE3D_MOD_H

/* Where the pack is read from: beside the missions, or --foliage FILE ("" is off). */
extern const char* g_folPath;

extern std::vector<Tree3dModel> g_folModel;
extern std::vector<Tree3dSet>   g_folSet;
extern std::vector<Tree3dCode>  g_folCode;
extern bool g_folHave;
extern std::vector<int> g_folModelKind;   /* per model: 0 plant, 2 rock */
extern int  g_folBush[2];          /* this frame's pick, made in foliage3d_prepare */
extern int  g_folBushLod[2][3];  /* [bush][LOD0..2] */
extern int  g_folGrass[3];

#define FOL_CHUNK 8
/* The tallest a plant can stand, at the top of both the size and the variation dials.
   The sway weight is baked against it, so a clump and a bush move by the same share of
   their own height; see foliage3d_build_chunk. */
#define FOL_HREF 2.7f

bool foliage3d_load(const char* path);

/* ---- THE ROCKS ---------------------------------------------------------------------
   rock3d.pack (tools/art/rocks/bake_rock3d.py) is fifteen stones in three colourings,
   RK<stone><A|B|C>, each centred on its bounding box with its longest side one. It is
   read with the trees' reader and APPENDED to the foliage's models and sheets, so a rock
   is batched, culled, shadowed and lit by exactly the code the plants are, as bark. What
   a rock has that a plant does not is a body: see the physics below. */
extern const char* g_rockPath;
extern bool g_rockPathGiven;    /* --rocks named a pack: that one, whatever the map */

const char* rock3d_path_for_theater(void);

/* THE PAINTED STONES' EXPOSURE. Their albedo is painted in the remaster set's range, the
   light of the form in it, where the experimental pack's was a photographed scan about
   half as bright, and the rock exposure dial (rock_gain) was tuned on that scan. So the
   painted stones, which mark themselves with the code RKPAINT, are drawn at the dial
   times this, measured on the Enhanced desert: at the dial's default the sunlit face of a
   sandstone boulder comes out at the desert ground's own pebbles' tone. One dial still
   moves every rock. */
#define ROCK_PAINTED_EXPOSURE 1.70f
extern bool g_rockPainted;
static float rock_gain_now(void)
{
    return g_fx.rock_gain * (g_rockPainted ? ROCK_PAINTED_EXPOSURE : 1.0f);
}
static bool rock_cliff_material(void)
{
    return fx_unified_lighting() && fx_texset_get()==FX_TEX_ENH && g_rockPainted
        && (!strcmp(g_pack.theater,"DESERT") || !strcmp(g_pack.theater,"SAND"));
}
struct RockModel {
    int model;                  /* index into g_folModel                               */
    int stone, colour;          /* 1..15 and 0..2                                      */
    bool detail;                /* stones 11..15 are the pack's small detail stones    */
    float minY;                 /* lowest vertex: how far the centre sits above ground */
    std::vector<float> sup;     /* extreme vertices, the hull the physics touches with */
};
extern std::vector<RockModel> g_rockModels;
extern bool g_rockHave;

void rock_support_points(const Tree3dModel& m, std::vector<float>& out);

bool rock3d_load(const char* path);

/* One model's plants in one chunk, in world space, in a vertex buffer. */
struct FolBatch { GLuint vbo, ibo; int nidx, model, count; };
struct FolChunk {
    unsigned sig;
    bool     built;
    std::vector<FolBatch> batch;
    int      nbush, nclump, nrock;
    /* where its plants stand at rest, and their lowest root, for the sun's receiver
       window (fol_recv_outside); boxed is false until a build has measured them */
    bool     boxed;
    float    lo[3], hi[3], rootLo;
    /* The pad epoch and ground stamp (g_groundSeq) it was last brought up to date at,
       the water plane its plants were stood on, and what it read that neither its
       signature nor the ground stamps cover. */
    unsigned pad, rev, plane;
    std::vector<unsigned> history;
};
/* One plant, kept for the dump and for nothing else. */
struct FolInst { short cx, cy, model; float x, z, h; int id; };

/* ---- What vehicles do to the plants ----------------------------------------------
   EVERY PLANT HAS AN ID FOR THE WHOLE MISSION, keyed on its cell, its kind and its slot
   in that cell, so a chunk rebuilt because the shroud lifted or a building went down
   hands the same plant the same id and a flattened bush stays flattened. The id indexes
   one texel of g_folCrushTex: red is how far the plant has been laid flat, green how far
   it has faded. The tree program reads it in the vertex stage (TREE_VS, uFol). Time is
   simulated seconds, so a paused game holds every plant where it is and two scripted
   runs are identical. */
#ifndef GL_TEXTURE4
#define GL_TEXTURE4 0x84C4
#endif
#define FOL_CRUSH_W 256
#define FOL_CRUSH_MAXH 256
extern std::map<unsigned long long, int> g_folIdOf;
extern std::vector<float> g_folCrushT;              /* per id: when crushed, < 0 never */
extern std::vector<float> g_folRootX, g_folRootZ;   /* per id: where its root stands   */
extern std::vector<int>   g_folCrushed;             /* ids crushed and not yet gone    */
extern std::vector<std::vector<int> > g_folCellIds; /* per cell: ids standing there    */
extern std::vector<unsigned char> g_folKindOf;     /* per id: 0 bush, 1 clump, 2 rock  */
extern std::vector<int>   g_rockIdModel;            /* per id: the rock's model, or -1 */
extern std::vector<float> g_rockIdSize, g_rockIdYaw; /* per id: as it was placed        */
extern std::vector<int>   g_rockDynOf;              /* per id: its moving body, or -1  */
extern std::vector<unsigned char> g_folCrushPix;
extern GLuint g_folCrushTex;
extern int    g_folCrushH;                      /* texture rows allocated          */
extern bool   g_folCrushDirty;

int fol_id_for(int x, int y, int kind, int k, float px, float pz);

extern int g_rockCrumbled;
static void rock_dyn_reset(void);
void foliage3d_crush_reset(void);

extern std::vector<FolChunk>      g_folChunks;
extern std::vector<FolInst>       g_folInst;       /* every chunk's plants, for foldump */
extern std::vector<std::vector<FolInst> > g_folChunkInst;
extern int g_folCW, g_folCH, g_folGW, g_folGH;
/* Per cell, this frame: 1 when a plant may stand there. */
extern std::vector<unsigned char> g_folOk;
/* Per cell, why it was refused, for the dump: 0 ok, 1 not clear, 2 not shown,
   3 shroud, 4 building, 5 terrain object, 6 tiberium, 7 wall, 8 crate, 9 smudge. */
extern std::vector<unsigned char> g_folWhy;
extern std::vector<int>           g_folSlot;       /* atlas slot of each cell, -1 none */
extern int  g_folBuilt;                        /* chunks rebuilt, since the load  */
extern int  g_folDrawInst, g_folDrawTris, g_folDrawBatches;
extern int  g_folCastBatches, g_folNrmBatches;
extern int  g_folFrame, g_folPrepFrame;

#include "desert_details.h"

/* Whether the settings and the map ask for plants at all; the dump reports this, since
   outside the world pass g_fxActive is always false. */
static bool fol_plants_on(void)
{
    return g_folHave && g_fx.fol_on && (g_raModule ? ra3d_detail_plants() : !strcmp(g_pack.theater, "TEMPERAT"));
}
/* ROCKS ARE NOT TEMPERATE ONLY: a cliff is a cliff in the desert too. */
static bool fol_rocks_on(void)
{
    return g_rockHave && g_fx.rock_on;
}
/* UNDER ENHANCED, with their own switches, which Enhanced's mode row carries on and
   Classic's and N64's carry off. They were the experimental art's, and they did not go
   when that look was retired: bushes, clumps and rocks stand on any ground Enhanced draws. */
static bool foliage3d_wanted(void)
{
    return g_fx.enabled && g_gridW > 0 && g_gridH > 0 && (!g_raModule || ra3d_detail_texels()>0)
           && (fol_plants_on() || fol_rocks_on() || desert_detail_state());
}

static bool foliage3d_available(void)
{
    return g_fxActive && foliage3d_wanted() && grass_buf_load();
}

/* A desert detail landing outside its own chunk (fol_chunk_history): the partial refresh
   stands down for the mission, since a chunk rebuilt alone would clear that plant's id
   from a neighbour's cell where a whole rebuild puts it back. */
extern bool g_folSpill;
void foliage3d_free_chunks(void);

void foliage3d_free(void);

static unsigned fol_hash(unsigned a, unsigned b, unsigned c)
{
    unsigned h = a * 73856093u ^ b * 19349663u ^ c * 83492791u;
    h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;
    h *= 0x27d4eb2du; h ^= h >> 16;
    return h;
}
static float fol_rand(unsigned a, unsigned b, unsigned c)
{
    return (float)(fol_hash(a, b, c) & 0xFFFFFFu) / 16777215.0f;
}

float fol_noise1(float x, float z, float len, unsigned seed);
static float fol_field(float x, float z)
{
    const unsigned seed = 7001u + (unsigned)g_fx.fol_seed * 131u;
    const float L = g_fx.fol_cluster_len > 0.5f ? g_fx.fol_cluster_len : 0.5f;
    return 0.68f * fol_noise1(x, z, L, seed) + 0.32f * fol_noise1(x, z, L * 0.43f, seed + 17u);
}

float fol_weight(float x, float z);

/* ---- Which cells may carry a plant, this frame ---------------------------------- */
static void fol_block(int x, int y, unsigned char why)
{
    if (x < 0 || y < 0 || x >= g_gridW || y >= g_gridH) return;
    const size_t i = (size_t)y * g_gridW + x;
    if (g_folOk[i]) { g_folOk[i] = 0; g_folWhy[i] = why; }
}

static void fol_block_rect(float cx, float cz, int w, int h, unsigned char why)
{
    if (w <= 0 || h <= 0) return;
    const int x0 = (int)floorf(cx - 0.5f * (float)w + 0.01f);
    const int z0 = (int)floorf(cz - 0.5f * (float)h + 0.01f);
    for (int y = z0; y < z0 + h; y++)
        for (int x = x0; x < x0 + w; x++) fol_block(x, y, why);
}

void rock_face_update(void);
void foliage3d_mark(void);

/* ---- WHERE THE ROCK FACES ARE ------------------------------------------------------
   A rock face is a cell whose template is one of the engine's SLOPE1..SLOPE38 (the
   cliffs and rock walls, template numbers 13 to 50) or BOULDER1..BOULDER6 (82 to 87), or
   one whose ground climbs steeply across it (corners more than 0.35 of a cell apart in
   height), which catches the heightfield's own escarpments where the tile art is plain.
   The template comes from the cell's atlas slot through the theater's own tile table
   (terrain_tiles.h) read backwards. g_rockFace holds each cell's distance in cells to the
   nearest face (a chamfer transform, 1 and 1.414), recomputed only when the map's slots
   change. */
extern std::vector<float> g_rockFace;
extern std::vector<unsigned char> g_rockWater;   /* per cell: water or shore template */
extern unsigned g_rockFaceKey;
extern int g_rockFaceCells;

static inline bool fol_ok(int x, int y)
{
    if (x < 0 || y < 0 || x >= g_gridW || y >= g_gridH) return false;
    return g_folOk[(size_t)y * g_gridW + x] != 0;
}

bool fol_clear_around(float px, float pz, float m);

unsigned fol_layout_sig(void);

unsigned fol_chunk_sig(int cx, int cy, unsigned layout, bool withPad = true);

/* ---- Building a chunk ----------------------------------------------------------- */
/* Interleaved, 28 bytes: position and uv as floats, the normal as signed bytes (GL
   normalises them), then the four baked bytes. A default scatter on the largest
   temperate mission is about a million vertices, so every byte here is a megabyte. */
struct FolVert { float p[3]; signed char n[4]; float uv[2]; unsigned char c[4];
                 float t1[4]; /* the plant's id (-1: none) and its root x, y, z */ };

int fol_pick_grass(float r);

static int fol_pick_bush(float r)
{
    const int a = g_folBush[0], b = g_folBush[1];
    if (a < 0) return b;
    if (b < 0) return a;
    return r < g_fx.fol_bush_mix ? b : a;
}

void fol_emit(std::vector<FolVert>& V, std::vector<unsigned int>& I,
                     const Tree3dModel& m, float px, float py, float pz, float h,
                     float yaw, float tiltA, float tiltDir, int id);

int rock_pick(float rStone, float rCol, bool detail);

void rock_place_cell(int x, int y, std::vector<FolInst>& list, FolChunk& ch);

void foliage3d_build_chunk(int cx, int cy);

void fol_crush_scan(float now, bool instant);

/* ==================================================================================
 *  ROCK PHYSICS
 *
 *  A rock is still until something moves it: a vehicle driving into it, or the ground
 *  pulse of a structure going up nearby. From then on it is a rigid body of its own, and
 *  it leaves the static batch (its texel there goes to "gone") for a list drawn one by
 *  one with its own position and rotation.
 *
 *  THE SHAPE IS THE MESH'S. The body touches the ground only at its 26 extreme vertices
 *  (rock_support_points), each an impulse contact against the heightfield with
 *  restitution and Coulomb friction, so a round stone rolls on and a flat or lopsided
 *  one flops over and stops. Mass goes with the cube of its size and its inertia is a
 *  ball's, so a big rock takes a small kick from the same shove, and the same friction
 *  then stops it sooner in both time and distance.
 *
 *  ON THE ENGINE'S CLOCK. Stepped once per engine tick in four substeps, from engine
 *  truth (a vehicle's ex/ez), so the result is the same however many frames are drawn
 *  and two scripted runs agree; the draw interpolates the last two tick poses with the
 *  tick's own sub-tick phase. It is decoration: nothing it does reaches the engine, and
 *  a rock never blocks a unit.
 * ================================================================================== */
struct RockDyn {
    int   id, rm;                       /* its id, and its entry in g_rockModels      */
    float size, invM, invI;
    float p[3], v[3], w[3], q[4];       /* position, velocity, spin, orientation      */
    float pp[3], pq[4];                 /* the pose at the start of this tick         */
    int   still;
    bool  sleep, gone;
    float rest[3];                      /* where it was a second ago (rock_tick)      */
    int   restAt;
};
extern std::vector<RockDyn> g_rockDyn;
struct RockPulse { float cx, cz, hw, hh; };
extern std::vector<RockPulse> g_rockPulses;
extern std::map<int, std::pair<float, float> > g_rockVehPrev;
extern int g_rockHits, g_rockPulsed;

/* A VEHICLE THE PLAYER CANNOT SEE LEAVES THE GROUND ALONE: another house's cloaked
   Stealth Tank. Rocks and bodies moving round an empty patch of ground were all the
   sign of it a player needed, which the cloak exists to deny. The player's own cloaked
   vehicle, which the player can see shimmer, still shoves. */
static bool shover_unseen(const SimObject& o)
{
    return o.cloak == 2 && !(g_playerHouse[0] && !strcmp(o.house, g_playerHouse));
}

static void rock_dyn_reset(void)
{
    g_rockDyn.clear(); g_rockPulses.clear(); g_rockVehPrev.clear();
    g_rockHits = g_rockPulsed = g_rockCrumbled = 0;
}

/* A structure going up: queued by the object refresh (cnc_eyes.cpp), spent by the next
   rock tick. Centre and half extents in cells. */
static void foliage3d_building_placed(float cx, float cz, int fw, int fh)
{
    RockPulse rp;
    rp.cx = cx; rp.cz = cz;
    rp.hw = 0.5f * (float)(fw > 0 ? fw : 1); rp.hh = 0.5f * (float)(fh > 0 ? fh : 1);
    g_rockPulses.push_back(rp);
}

void q_rot(const float q[4], const float v[3], float out[3]);

static void q_mat3(const float q[4], float m[9])
{
    /* column-major: m[col * 3 + row] */
    const float w = q[0], x = q[1], y = q[2], z = q[3];
    m[0] = 1 - 2*(y*y + z*z); m[3] = 2*(x*y - w*z);     m[6] = 2*(x*z + w*y);
    m[1] = 2*(x*y + w*z);     m[4] = 1 - 2*(x*x + z*z); m[7] = 2*(y*z - w*x);
    m[2] = 2*(x*z - w*y);     m[5] = 2*(y*z + w*x);     m[8] = 1 - 2*(x*x + y*y);
}

int rock_wake(int id);

float rock_kick_scale(float size);

void rock_ground_normal(float x, float z, float n[3]);

/* One ground contact of a body, as the solver below sees it. */
struct RockContact {
    float r[3], n[3], t1[3], t2[3];     /* arm from the centre, normal, two tangents   */
    float kn, kt1, kt2;                 /* effective mass along each, inverted         */
    float target;                       /* the normal speed the contact must reach     */
    float jn, jt1, jt2;                 /* impulse accumulated over the iterations     */
};

static void rock_cross(const float a[3], const float b[3], float o[3])
{
    o[0] = a[1]*b[2] - a[2]*b[1]; o[1] = a[2]*b[0] - a[0]*b[2]; o[2] = a[0]*b[1] - a[1]*b[0];
}

static float rock_k(const RockDyn& d, const float r[3], const float dir[3])
{
    float rd[3];
    rock_cross(r, dir, rd);
    return d.invM + d.invI * (rd[0]*rd[0] + rd[1]*rd[1] + rd[2]*rd[2]);
}

/* Apply impulse j along dir at arm r. */
static void rock_impulse(RockDyn& d, const float r[3], const float dir[3], float j)
{
    float rd[3];
    rock_cross(r, dir, rd);
    for (int k = 0; k < 3; k++) { d.v[k] += dir[k] * j * d.invM; d.w[k] += rd[k] * j * d.invI; }
}

static float rock_point_speed(const RockDyn& d, const float r[3], const float dir[3])
{
    float wr[3];
    rock_cross(d.w, r, wr);
    return (d.v[0] + wr[0]) * dir[0] + (d.v[1] + wr[1]) * dir[1] + (d.v[2] + wr[2]) * dir[2];
}

void rock_step(RockDyn& d, float dt);

void rock_near(float x, float z, float reach, std::vector<int>& out);

static void rock_pos(int id, float* x, float* z)
{
    if (g_rockDynOf[id] >= 0) { *x = g_rockDyn[g_rockDynOf[id]].p[0]; *z = g_rockDyn[g_rockDynOf[id]].p[2]; }
    else { *x = g_folRootX[id]; *z = g_folRootZ[id]; }
}

/* A crushed stone becomes a short dust/grit burst in the existing bounded
   particle pool. It creates no persistent rigid bodies or new asset geometry. */
static bool rock_crumble_pick(int id) { return (fol_hash((unsigned)id,77u,193u)&3u)!=0; }
static void rock_crumble(RockDyn& d) {
    if (d.gone) return;
    d.gone=true;d.sleep=true;g_rockCrumbled++;
    if (g_efxPoolLive) for (int n=0;n<6;n++)
        wall_dust_one(WALL_DUST[n<2?0:1],d.p[0],d.p[2],n&3,
                      fol_hash((unsigned)d.id,(unsigned)g_engineFrame,(unsigned)n));
    printf("ROCKCRUSH|id=%d|frame=%d|dust=%d\n",d.id,g_engineFrame,g_efxPoolLive?6:0);
}

void rock_tick(void);

extern int g_folNoteFrame;

void foliage3d_crush_step(void);

void fol_chunk_history(int cx, int cy, std::vector<unsigned>& out);
bool fol_chunk_verify(int cx, int cy);

void foliage3d_prepare(int frame);

/* ---- Drawing -------------------------------------------------------------------- */
enum { FOL_LIT = 0, FOL_CAST = 1, FOL_NRM = 2, FOL_LIGHT_SPLIT = 3 };
/* GROUND BOUNCE (bounce_mod.h, included later by the host): the plants' ground colour
   from the map under them. Unit 5 is free here: 0 to 3 are the sheets, 4 the crush. */
enum { FOL_BOUNCE_UNIT = 5 };
bool bounce_foliage(int unit, const float skyCol[3], float xf[4], float k[3]);

static bool fol_chunk_in(int cx, int cy, float pad, float x0, float x1, float z0, float z1)
{
    const float ax = (float)(cx * FOL_CHUNK), az = (float)(cy * FOL_CHUNK);
    return !(ax + FOL_CHUNK < x0 - pad || ax > x1 + pad ||
             az + FOL_CHUNK < z0 - pad || az > z1 + pad);
}

bool fol_recv_outside(const FolChunk& ch);
bool rock_recv_outside(const Tree3dModel& M, const float p[3], float size);

void fol_bind_batch(const FolBatch& fb);

void fol_unbind(void);

void fol_place_constants(GLuint prog);

void fol_place(GLuint prog, int cx, int cy, int model);

void foliage3d_draw(int purpose, int boxOn, float bx0, float bx1, float bz0, float bz1);

void foliage3d_dump(int perPlant);

#endif /* FOLIAGE3D_MOD_H */
