/* =====================================================================================
 *  ra3d_ore_mod.h -- Red Alert's ore, gems and ore mine as their remastered models,
 *  under Enhanced (Red Alert only; Tiberian Dawn's Tiberium is tib3d_mod.h and is not
 *  touched by anything here).
 *
 *  WHAT THE ENGINE GIVES A CELL. An ore cell is an overlay GOLD01..GOLD04, a gem cell
 *  GEM01..GEM04: four ARRANGEMENTS of one mineral, picked at random per cell so that
 *  neighbours differ (CellClass::Tiberium_Adjust). Its OverlayData, which the engine's map
 *  export hands over as the entry's ShapeIndex, is the DENSITY FRAME the 1996 game draws:
 *  ore 0..11, gems 0..2. Growth raises it a step at a time (map.cpp), a harvester lowers
 *  it (CellClass::Reduce_Tiberium), and the overlay is cleared when the last of it is
 *  taken. On every parse the map is read (ra3d_cells_from_map) into g_ra3dOreCells.
 *
 *  THE FILES (ra3d/ore/ore3d_TEM.pack on the temperate theater, ore3d_WIN.pack on snow;
 *  written by tools/ra3d/bake-ore.py, which documents the format): per mineral a painted
 *  SET of pieces and a LAYOUT read off the 1996 frames. The set holds, per arrangement and
 *  density frame, the EARTH that frame's dirt streaks trace (a thin draped patch whose
 *  edge fades out through the sheet's alpha), and the pieces that stand on it: six nugget
 *  shapes for the ore, the gem stones themselves. The layout says what stands where: per
 *  arrangement every nugget of gold (its plan point, its plan axes and height, its
 *  bearing, the frame it is born on and its size at every frame) and every stone (its
 *  plan point and the frames it shows in).
 *
 *  THE RULE that lays a cell from them is the lab's own (tools/art/remaster/ra/ore_cells.py),
 *  so the game draws what was approved: the earth of (arrangement, frame) where it lies,
 *  unturned; each nugget whose size at the frame is above 0, one of the six shapes picked
 *  by a hash of the cell and the nugget, scaled on its three axes to its 1996 blob (plan
 *  axes at most ROUND apart, its height NUG_H of its narrow half width) times NUG_SCALE
 *  times its size at the frame, turned to the blob's bearing and a little more by the
 *  hash, set on the earth's height there (built sunk below its base, it lies bedded); a
 *  nugget full grown for three frames gets a small one beside it (0.45 of it) where the
 *  earth is under it, so the field thickens as it fills; each stone shown at the frame at
 *  its 1996 size, unturned, on the earth. The hash is the cell's, so a field is the same
 *  on every run and two --shot runs agree.
 *
 *  GROWING AND SHRINKING. When a cell's frame changes, the cell goes from the old frame to
 *  the new over tib3d_growtime seconds of simulated time, as Tiberium's rings do: each
 *  nugget scales between its sizes at the two frames (a nugget keeps its identity through
 *  the frames), a stone or a companion nugget grows in or shrinks out, and the two earths
 *  cross-fade. A cell the engine seeds starts from nothing; a cell harvested away shrinks
 *  to nothing. The first parse of a mission has no entrance.
 *
 *  HOW IT IS DRAWN, after the ground and its decals (cnc_eyes.cpp, where Tiberian Dawn
 *  draws its crystals): every earth first, BLENDED by the sheet's alpha, depth tested and
 *  not written, so its edge fades into the terrain as Tiberium's mound skirts do; then the
 *  nuggets and the stones, opaque, lit by the sun the rest of the Enhanced chain uses (the
 *  crystals' floor and range), the earth by its paint alone. Nothing of Tiberium's own
 *  look runs here: no glow, no flow, no crack decal, no contact patch, no colour dials.
 *  Each cell's geometry is built once on the CPU and kept in a buffer of its own on the
 *  card; it is rebuilt only while the cell changes (a transition, the sun, the ground).
 *  The 1996 decal of a cell drawn here stands down (ra3d_cell_model).
 *
 *  THE ORE MINE (MINE) is a terrain object, drawn by the remastered-building path as the
 *  trees are (ebld_ra_ready asks ra3d_ore_mine_claims): ra3d/ebld/MINE_TEM.ebld or
 *  MINE_WIN.ebld, the theater's look, at the engine's centre coordinate (the cell's
 *  middle). Its 1996 card stands down with it. It never animates and takes no damage.
 *
 *  `raore` dumps the cells and the mine (RA3DORE| lines); `raore 0` draws the 1996 decals
 *  and the mine's card again, for an A/B.
 *
 *  GL 1.1 plus vertex buffers where the driver has them (client arrays otherwise), no
 *  shaders in the colour pass; one RGBA texture per mineral, 512 a side with its mip chain,
 *  and its specular map beside it. The pieces also draw their normals and their shine for
 *  the post chain's light pass (Tier 2; see ra3d_ore_draw_normals).
 * ===================================================================================== */
#pragma once

extern bool g_ra3dOreOn;
struct Ra3dOreCell { int x, y; unsigned char kind, frame; };   /* kind 0..3 GOLD01..04, 4..7 GEM01..04 */
extern std::vector<Ra3dOreCell> g_ra3dOreCells;              /* the last parse's */
static void ra3d_ore_cells_clear(void) { g_ra3dOreCells.clear(); }
static void ra3d_ore_cell_add(int x, int y, int kind, int frame)
{
    Ra3dOreCell c;
    c.x = x; c.y = y; c.kind = (unsigned char)kind;
    c.frame = (unsigned char)(frame < 0 ? 0 : frame > 255 ? 255 : frame);
    g_ra3dOreCells.push_back(c);
}

/* the lab's rule (ore_cells.py): NUG_SCALE is Tiberian Dawn's mound rule as shipped */
static const float RA3D_ORE_NUG_SCALE = 0.83f;
static const float RA3D_ORE_ROUND = 1.35f, RA3D_ORE_NUG_H = 1.10f;
/* how far the earth's draped patch stands over the ground under it, in cells: it is a
   hair above the terrain's own triangles, so the depth test keeps it */
static const float RA3D_ORE_EARTH_LIFT = 0.006f;
/* the nuggets' and stones' shade: a floor under the sun's lambert, as the crystals'
   (draw_tiberium_solid) */
static const float RA3D_ORE_FLOOR = 0.46f, RA3D_ORE_RANGE = 0.54f;

static int ra3d_ore_kind(const char* n)
{
    if (!strncmp(n, "GOLD0", 5) && n[5] >= '1' && n[5] <= '4' && !n[6]) return n[5] - '1';
    if (!strncmp(n, "GEM0", 4) && n[4] >= '1' && n[4] <= '4' && !n[5]) return 4 + n[4] - '1';
    return -1;
}

struct Ra3dOreVert { float x, y, z, nx, ny, nz, u, v; };
struct Ra3dOreClump { int role; float ax, ay, top; std::vector<Ra3dOreVert> v; std::vector<unsigned short> idx; };
struct Ra3dOreNug { float x, y, a, b, h, ang; int born; float size[12]; };
struct Ra3dOreStone { int clump; float x, y; unsigned char shown[12]; };
struct Ra3dOreSet {
    int kind, narr, nf;
    GLuint tex;
    GLuint spec;                            /* its specular map (version 2), 0 none */
    std::vector<Ra3dOreClump> clumps;
    std::vector<int> earth;                 /* [arr * nf + frame] */
    std::vector<Ra3dOreNug> nug[4];
    std::vector<Ra3dOreStone> stone[4];
    std::vector<int> nugShape;              /* the clumps of role 1, in order */
};
extern Ra3dOreSet g_ra3dOreSet[2];
extern int g_ra3dOreHave;              /* the theater loaded (0 temperate, 2 snow), -1 none */
extern int g_ra3dOreTried;             /* the theater last tried */
extern std::string g_ra3dOreDir;

static void ra3d_ore_dir(const char* dir) { g_ra3dOreDir = dir ? dir : ""; }

/* the pack's theater: 0 temperate, 2 snow, -1 a theater with no ore (the interior) */
static int ra3d_ore_theater(void)
{
    if (!strcmp(g_pack.theater, "RATEMP")) return 0;
    if (!strcmp(g_pack.theater, "RASNOW")) return 2;
    return -1;
}

void ra3d_ore_free(void);

GLuint ra3d_ore_upload(const std::vector<unsigned char>& px, int side);

bool ra3d_ore_read(const char* path);

bool ra3d_ore_ready(void);

/* Whether this frame draws the ore as its models: Red Alert in a 3D mode, Enhanced and its
   solid resources on, the theater's pack read. */
static bool ra3d_ore_drawn(void)
{
    return g_raModule && g_ra3dSprites && g_ra3dOreOn && !ra3d_ore_off() && g_fx.enabled
        && g_fx.tib3d && ra3d_ore_ready();
}

/* ---- each cell's state and geometry ---------------------------------------------- */
struct Ra3dOreGpuV { float p[3], uv[2]; unsigned char c[4]; float n[3]; };   /* n: the world normal */
struct Ra3dOreState {
    int x, y, kind;
    int from, to;          /* density frames, -1 none (a cell growing in or harvested away) */
    float t0;              /* the transition's start (simulated seconds), < 0 none */
    bool live;             /* on the last parse */
    /* the geometry as built, and what it was built for */
    std::vector<Ra3dOreGpuV> v;
    std::vector<unsigned short> ie, is;   /* the earth's triangles, the pieces' */
    int bFrom, bTo; float bU; unsigned bSun, bGround;
    GLuint vbo, ibo;
    int pieces;
};
extern std::map<int, Ra3dOreState> g_ra3dOreState;
extern std::string g_ra3dOreScen;
extern int g_ra3dOreLastFrame;
extern bool g_ra3dOreSeen;       /* a parse of this mission has been taken */
/* the last frame's counts, for `raore` */
extern int g_ra3dOreCellsDrawn, g_ra3dOrePiecesDrawn, g_ra3dOreBuilt;
extern int g_ra3dOreFrames[12];          /* the cells drawn at each density frame */
extern int g_ra3dOreCast;            /* the cells whose pieces cast into the sun's map */
extern long g_ra3dOreTrisDrawn;
extern long g_ra3dOreNrmDrawn, g_ra3dOreSpecDrawn;   /* the pieces' triangles in the light pass's targets */
extern double g_ra3dOreMs;

static void ra3d_ore_drop(Ra3dOreState& s)
{
    if (s.vbo && gr_glDeleteBuffers) { gr_glDeleteBuffers(1, &s.vbo); s.vbo = 0; }
    if (s.ibo && gr_glDeleteBuffers) { gr_glDeleteBuffers(1, &s.ibo); s.ibo = 0; }
}

static float ra3d_ore_now(void) { return engine_time() * (1.0f / 15.0f); }

void ra3d_ore_track(void);

float ra3d_ore_height_on(const Ra3dOreClump* e, float x, float y);

float ra3d_ore_u(const Ra3dOreState& s);

struct Ra3dOreBuild {
    Ra3dOreState* s;
    float cx, cz;                /* the cell's centre in the world */
    float lx, ly, lz;            /* towards the sun */
    int pieces;
};

void ra3d_ore_place(Ra3dOreBuild& B, const Ra3dOreClump& C, float x, float y, float yaw,
                           float sx, float sy, float sz, float lift);

void ra3d_ore_earth(Ra3dOreBuild& B, const Ra3dOreClump* e, float alpha);

/* Whether a nugget has its companion at a frame (ore_cells.py: full grown for three frames). */
static bool ra3d_ore_companion(const Ra3dOreNug& n, int f)
{
    return f >= 0 && f >= n.born + 3 && n.size[f] >= 0.95f;
}

void ra3d_ore_build(Ra3dOreState& s, float u, float lx, float ly, float lz);

void ra3d_ore_upload_cell(Ra3dOreState& s);

long ra3d_ore_draw_cell(const Ra3dOreState& s, int part);

/* THE FRAME'S CELLS: the states brought up to the parse, and the geometry of every cell in
   the view rebuilt where it changed. Once a frame, by whichever pass asks first (the sun's
   casters run before the colour pass). */
extern unsigned g_ra3dOrePrepared;
extern std::vector<Ra3dOreState*> g_ra3dOreView;
extern double g_ra3dOrePrepMs;
void ra3d_ore_prepare(void);

void ra3d_ore_draw(void);

/* THE PIECES' OWN NORMALS AND SHINE, for the post chain's light pass (fx_post.h), Tier 2
   only. The nuggets and the stones draw their smooth (gold) and flat (crystal facet)
   normals into the normal target, as the remastered buildings do (ebld_draw_normals), in
   a class of their own: an authored object's band, apart from the vehicles' and the
   structures' groups, so the light pass lights them on their real surface and no group's
   dials reach them. Then, when the frame wants the specular target (evhc_spec_want), they
   draw their specular map into it (evhc_draw_spec): the gold a bright tight glint, every
   crystal facet hard and glassy, so the sun's highlight lies on them where the sun, the
   piece and the camera line up and moves with the sun. The earths draw into neither:
   the dirt stays matte. */
static const float RA3D_ORE_NORMAL_CLASS = 0.36f;

long ra3d_ore_draw_pieces(GLuint* texOf);

/* Whether the specular target should be drawn for the ore this frame: a set with a map
   and pieces in the view. */
static bool ra3d_ore_spec_want(void)
{
    if (!g_raModule || !ra3d_ore_drawn()) return false;
    if (!g_ra3dOreSet[0].spec && !g_ra3dOreSet[1].spec) return false;
    ra3d_ore_prepare();
    return !g_ra3dOreView.empty();
}

/* Into the specular target, under the target's own program (evhc_draw_spec). */
static void ra3d_ore_draw_spec(void)
{
    g_ra3dOreSpecDrawn = 0;
    if (!ra3d_ore_spec_want()) return;
    GLuint tex[2] = { g_ra3dOreSet[0].spec, g_ra3dOreSet[1].spec };
    g_ra3dOreSpecDrawn = ra3d_ore_draw_pieces(tex);
}

/* Whether a 1996 ore or gem overlay stands down for its model (ra3d_draw_sprites). */
static bool ra3d_ore_claims_overlay(const char* name)
{
    return ra3d_ore_kind(name) >= 0 && ra3d_ore_drawn();
}

/* THE ORE MINE's claim for the remastered-building path (ebld_ra_ready): its model is
   staged and resident for the theater, and the ore is drawn as its models. */
static bool ra3d_ore_mine_claims(const SimObject& o)
{
    if (o.kind != K_TERRAIN || strcmp(o.type, "MINE") || !g_ra3dOreOn) return false;
    const int m = ebld_model_of(o.type);
    return m >= 0 && ebld_resident(g_ebld[(size_t)m]);
}

static const char* const RA3D_ORE_NAMES[8] = {
    "GOLD01", "GOLD02", "GOLD03", "GOLD04", "GEM01", "GEM02", "GEM03", "GEM04" };

void ra3d_ore_dump(void);
