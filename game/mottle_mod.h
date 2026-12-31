/*
 * mottle_mod.h -- patches of ground variation laid over plain terrain.
 *
 * WHAT A MOTTLE IS. One blended quad on a cell's own four terrain corners: the same four
 * heights draw_terrain used, so it lies exactly in the ground rather than above it, and
 * depth writes stay off so it never hides anything. It is ground, not an overlay.
 *
 * WHY IT IS NOT CALLED A DECAL. That word already has a meaning in this renderer: the
 * cartridge's own scorch marks, craters and building aprons. A second feature under the
 * same name would make every later search, gate name and note ambiguous about which of
 * the two was meant.
 *
 * IT CANNOT PAINT A VEHICLE OR A STRUCTURE, and that falls out of where it is drawn
 * rather than being arranged. It goes down in the band between the shore wash and the
 * tiberium, before anything that stands on the ground is drawn, and it writes no depth.
 * Whatever is drawn afterwards is nearer the camera and simply covers it. There is no
 * projection anywhere in this file, which is the whole reason a unit can never catch one.
 *
 * WHERE THEY GO. Only on plain ground, and only where the eight neighbours are plain
 * ground too, so a patch never reaches over a road, a river, a shore, a bridge or a
 * cliff. The test is one integer compare: in every theater's tile table the clear
 * template occupies slots 0 to 15 and nothing else does.
 *
 * THE SAME MAP GIVES THE SAME PATCHES EVERY TIME. Which cell carries one, which art it
 * uses and how it is turned are all a hash of the cell's own coordinates, so nothing is
 * stored, nothing accumulates, and two runs of one scene produce identical frames, which
 * is a standing requirement of this renderer's gates.
 *
 * TIER 2 ONLY. It is blended, mip mapped RGBA over ground the Win98 build does not draw
 * this way; there, the ground is the cartridge's own art and no mottle is laid on it.
 */

#ifndef MOTTLE_MOD_H
#define MOTTLE_MOD_H

#define MOTTLE_MAGIC "CNC3DMOT"
#define MOTTLE_VER_MIN 1
#define MOTTLE_VER_MAX 1

/* How many of the eligible cells carry a patch, out of 256. Ground that is entirely
 * covered reads as a second texture rather than as variation, and ground with three
 * patches on a screen reads as litter. */
#define MOTTLE_DENSITY 40

struct MottlePatch {
    std::string name;
    GLuint tex;
    int side;      /* texels across the top level; this decides how much ground it covers */
};

extern std::vector<MottlePatch> g_mottle;
extern std::string g_mottlePath;
extern std::vector<unsigned char> g_mottleClear;  /* per grid cell: plain ground?    */
extern bool g_mottleReady;
extern bool g_mottleActive;              /* last frame, after postprocessing ends */
extern int  g_mottleDrawn;                    /* last frame's count, for the log */
/* Move whenever the patch set or the plain-ground map is replaced, for the kept patches
   in mottle_draw. */
extern unsigned g_mottleSetGen, g_mottleClearGen;

/* A cell's own number, mixed. Nothing here reads a clock or a counter, so the answer for
 * a cell is the same in every frame of every run. */
static unsigned mottle_hash(int x, int y)
{
    unsigned h = (unsigned)(x * 73856093) ^ (unsigned)(y * 19349663);
    h ^= h >> 13;
    h *= 1274126177u;
    h ^= h >> 16;
    return h;
}

bool mottle_load(const char* path);

void mottle_free(void);

void mottle_mark_clear(void);

static bool mottle_cell_ok(int x, int y)
{
    if (x <= 0 || y <= 0 || x >= g_gridW - 1 || y >= g_gridH - 1) return false;
    for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++)
            if (!g_mottleClear[(size_t)(y + dy) * g_gridW + (x + dx)]) return false;
    return true;
}

static float mottle_ground_texels(void);

/* Under Enhanced, on a high-resolution ground (mottle_ground_texels), Temperate or Desert/Sand. They
   were the experimental art's, and they did not go when that look was retired. */
static bool mottle_available(void)
{
    return g_mottleReady && g_fxActive && g_fx.enabled
           && g_fx.mottle_on && g_fx.mottle_strength > 0.0f
           && (g_raModule ? ra3d_detail_plants() : (!strcmp(g_pack.theater, "TEMPERAT") || !strcmp(g_pack.theater, "DESERT")
               || !strcmp(g_pack.theater, "SAND"))) && mottle_ground_texels() > 0.0f;
}

/* CAN THIS MISSION'S THEATER EVER DRAW THEM: the theater half of mottle_available, asked
   at the start, before any frame (boot_art.h). Tiberian Dawn's test is the same one on the
   same pack; Red Alert's draw asks ra3d_detail_plants, whose theater is the map's letter,
   and this reads the letter of the engine's theater number the boot has already taken
   from that map (g_theater). The mode, the ground set and the dials are left to the draw:
   any of them can change in the middle of a mission, the theater cannot. */
static char ra2d_theater_letter_of(int theater);   /* dosclassic_mod.h */
static bool mottle_theater_can_draw(void)
{
    return g_raModule ? ra2d_theater_letter_of(g_theater) == 'T'
                      : (!strcmp(g_pack.theater, "TEMPERAT") || !strcmp(g_pack.theater, "DESERT")
                         || !strcmp(g_pack.theater, "SAND"));
}

/* ------------------------------------------------------------------------------ *
 *  HOW MUCH GROUND A PATCH COVERS IS NOT A CHOICE. IT IS ARITHMETIC.
 *
 *  A patch and the ground under it have to carry texels of the SAME SIZE. Any other
 *  ratio shows: a patch denser than the ground reads as something sharp stuck onto a
 *  soft surface, and one thinner than it reads as a blurred spot, and both are wrong in
 *  the same way. So the world size follows from the art rather than being picked:
 *
 *      cells covered = texels across the patch / texels the ground gives a cell
 *
 *  The ground's figure is not a constant. It is the tile size times the scale the atlas
 *  was built at, and that scale changes when the generated detail art is in use. So the
 *  span is worked out per frame from the live value, and a patch covers less ground by
 *  itself when the ground gets denser.
 *
 *  IT COMES OUT FRACTIONAL AND THAT IS THE POINT. At 1024 texels over a ground giving a
 *  cell 264, a patch covers 3.88 cells. It is not snapped to the grid, it is not fitted
 *  to the shape of the clear area it lands in, and it OVERFLOWS the cells it started in.
 *  Fitting a patch to a region would mean stretching it, and stretching it is exactly
 *  what breaks the one rule this rests on. Size variety comes from baking at more than
 *  one resolution, never from scaling.
 *
 *  ON A COARSER GROUND THE PATCH KEEPS ITS OWN SIZE. The patches were made and tuned on
 *  the generated detail ground, 264 texels a cell. The Enhanced textures give a cell 144,
 *  and at that figure a 1024-texel patch would cover seven cells and need a clear disc
 *  nine cells across, which the playable part of a real map rarely has: on the two maps
 *  measured, every patch that fitted lay off the playable part, outside what is shown,
 *  drawn and counted and never seen. So the figure a patch
 *  is laid at never drops below 264 (mottle_patch_texels): it keeps the size it was tuned
 *  at, and is SHRUNK onto the coarser ground, which is the one direction the rule
 *  allows, because its trilinear mipmaps then draw it at about the ground's own texel
 *  size (the 512 level gives a cell 132). Stretching, the direction that blurs, is still
 *  never done.
 * ------------------------------------------------------------------------------ */

/* Texels the ground gives one cell, live, read off the terrain sheet that is DRAWN: every
 * sheet lays its cells TT_TS * k texels wide on a pitch of TT_PITCH * k, TT_COLS to a row,
 * so its used width says which k it was built at (6 for the Enhanced textures at 144, 5
 * for the Remastered art, 1 for the 1995 and cartridge tiles). 0 when the ground is one of
 * those 24-texel sheets: the patches are high-resolution art, and at 24 texels a cell one
 * would cover forty cells, so none is laid there. */
static float mottle_patch_texels(void);

static float mottle_ground_texels(void)
{
    if(g_raModule)return ra3d_detail_texels();
    const int ai = terrain_atlas_index();
    if (ai < 0 || ai >= (int)g_pack.tex.size()) return 0.0f;
    const int k = g_pack.tex[ai].uw / (TT_COLS * TT_PITCH);
    return k >= RT_K_BASE ? (float)(TT_TS * k) : 0.0f;
}

/* Texels a patch is laid at per cell: the ground's own figure, but never fewer than the
 * detail ground's the patches were made on (TT_TS * RT_K_DETAIL, 264); see ON A COARSER
 * GROUND above. 0 where no patch is laid at all. */
static float mottle_patch_texels(void)
{
    const float g = mottle_ground_texels();
    return g > 0.0f ? std::max(g, (float)(TT_TS * RT_K_DETAIL)) : 0.0f;
}

bool mottle_disc_ok(float cx, float cz, float r);

/* THE PATCHES AS DATA. Where the patches lie depends on the map, the patch set and the
 * dials, and not on the shroud; the vertices of a patch depend as well on the ground, its
 * light and the shroud; and only the test of whether a patch is on screen depends on the
 * camera. So the whole-grid scan is done again only when its own inputs change, a patch's
 * vertices are worked out the first time a frame draws it after any of theirs changed
 * (never for a patch off screen), and a frame redoes the screen test and hands the kept
 * vertices over in the order the scan made the patches, with the same values
 * (OPENCNC3D_SHROUD_CACHE, shroud_mod.h; =0 works them out every frame as before). */
struct MottleKeptPatch {
    GLuint tex;
    int x0, x1, z0, z1;                /* the cells it can touch */
    float cx, cz, span, ca, sa;        /* its centre, its width in cells, its turn */
    unsigned stamp;                    /* the epoch its vertices were worked out in */
    int first, n;                      /* and where they are kept */
};
struct MottleKept {
    std::vector<MottleKeptPatch> patch;
    std::vector<float> col, uv, pos;   /* 4, 2 and 3 floats a vertex, patch by patch */
    unsigned epoch;
};

/* Everything the scan is made of, for its key. */
static void mottle_lay_key(std::vector<unsigned>& k, float groundTexels)
{
    k.clear();
    k.push_back((unsigned)g_gridW); k.push_back((unsigned)g_gridH);
    k.push_back(g_mottleClearGen); k.push_back(g_mottleSetGen);
    k.push_back(shroud_key_bits(g_fx.mottle_density));
    k.push_back(shroud_key_bits(groundTexels));
}

void mottle_vertex_key(std::vector<unsigned>& k, bool oneSun);

void mottle_lay(std::vector<MottleKeptPatch>& out, float groundTexels);

void mottle_patch_work(const MottleKeptPatch& kp, bool oneSun, std::vector<float>& col,
                              std::vector<float>& uv, std::vector<float>& pos);

/* Is any cell the patch can touch inside the camera's box? */
static bool mottle_seen(const MottleKeptPatch& kp)
{
    for (int gz = kp.z0; gz <= kp.z1; gz++)
        for (int gx = kp.x0; gx <= kp.x1; gx++)
            if (gx >= 0 && gz >= 0 && gx < g_gridW && gz < g_gridH
                && cell_in_view(gx, gz)) return true;
    return false;
}

void mottle_check(const MottleKept& kept, float groundTexels, bool oneSun);

void mottle_draw(void);

#endif /* MOTTLE_MOD_H */
