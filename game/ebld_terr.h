/* ---------------------------------------------------------------------------------- *
 *  THE REMASTERED CELL DECORATIONS, Enhanced only: the bonus crates (SCRATE, WCRATE),
 *  the haystacks and fields placed as overlays (V12..V18) and the crashed Orca lying on
 *  rock patch P04.
 *
 *  None of the three is an object. The crates and the fields are cell overlays the brain
 *  reports as CRATE| and FIELD| lines, and the wreck stands on any cell whose ground is
 *  template P04 (wreck_mod.h). The cartridge draws all three through its one
 *  cell-decoration path, and so does this renderer: draw_crates, draw_fields and
 *  wreck_draw. Each of them asks eterr_cell_draw first; where a remastered model of the
 *  type is attached to the pack and Enhanced is on, it draws that model whole at the
 *  cell and the cartridge's mesh is not drawn. Classic never reaches a remaster, because
 *  ebld_model_of answers nothing outside Enhanced's rule.
 *
 *  THE MODELS ARE INTACT-ONLY .ebld FILES (game/ebld/<TYPE>.ebld, bake_ebld.py), read and
 *  attached by ebld_mod.h like every remastered building: the same residency, the same
 *  mipmapped atlases, the same smooth normals. The field overlays draw the V13..V18
 *  buildings' files: the overlay is never damaged, so only their intact mesh is used.
 *  An overlay V12 draws V13's model, as the console draws its single haystack for it
 *  (FIELD_MESH_KEY); the structure form keeps the two stacks.
 *
 *  WHERE THEY STAND. Every one of these models is authored centred on its cell and
 *  standing on the ground (the lab's frame), the same anchor the cartridge's meshes use:
 *  the cell centre, no facing, no lift. A field (0.88 of a cell, its soil easing under
 *  the ground at the edge) and the wreck (0.88 across, its nose and soil heap in the
 *  ground) take the ground under every vertex, as the walls do, so neither floats one
 *  edge on a slope; a crate is a rigid box and takes the ground under its centre, as the
 *  cartridge's cube does.
 *
 *  THE OTHER PASSES. The sun's shadow casters and the relight bake already draw the field
 *  overlays (draw_fields); eterr_draw_aux adds the crates and the wreck there, which the
 *  cartridge's meshes never reached, so a remastered crate or wreck casts and is relit
 *  like a remastered building. eterr_draw_normals puts all three into the light pass's
 *  normal target with the remasters' own class. Opaque only: no triangle of any of these
 *  models is cut out or translucent (the baker writes the export's modes; measured).
 *
 *  THE TERRAIN OBJECTS (the desert rocks, the blossom trees) are objects, and
 *  ebld_draw_object draws their remasters whole, idle loop and all, from every pass the
 *  object loops reach; only the normal target is added here.
 *
 *  THE REMASTERED TREES (T01, drawn for T16 too: tools/art/remaster/foliage) go the same
 *  way, and two things more are needed for them. The rebuilt photogrammetry tree of
 *  tree3d_mod.h claims every tree under Enhanced, so it stands down for a type with a
 *  remaster (eterr_tree_claims, asked by tree3d_claims); and the tree clumps TC01..TC05
 *  are drawn whole from a model of their own where they have one (eterr_clump_whole: the
 *  approved trees composed as the 1995 art pastes them, at the clump's centre coordinate),
 *  and otherwise composed of single trees on their cells (--clumptrees), a cell whose
 *  pick is a remastered type drawn from its model too (eterr_tree_draw), so a wood is
 *  never half one look and half the other. A tree's crown is alpha-cut spray cards (MODE_CUTOUT, two-sided,
 *  their coverage-held mip chain, the light of where each hangs as its vertex colour),
 *  drawn in the cutout passes the object loops already run for the cartridge's own leaf
 *  cards; its trunk and limbs are opaque. Its wind is the file's weights, played by
 *  draw_mesh (g_meshSwayT, set per tree by ebld_draw_object). The temperate look only: a tree's file is
 *  <TYPE>_TEM, so a desert map (which draws the cactus and scrub meshes for the same type
 *  names) and a winter map keep what they drew.
 *
 *  --noeterr is the A/B: the cartridge's meshes come back for all three cell decorations
 *  under Enhanced (--noebld takes the terrain objects' remasters away with the rest).
 * ---------------------------------------------------------------------------------- */
#ifndef EBLD_TERR_H
#define EBLD_TERR_H
#include "scenery_bounds.h"

extern bool g_eterrOn;

/* What eterr_cell_draw was asked to draw (ETERR_CRATE, ETERR_FIELD, ETERR_WRECK are
   defined in cnc_eyes.cpp beside the forward declarations the three passes call). */
static const char* const ETERR_WHAT[ETERR_N] = { "crate", "field", "wreck" };

/* THE WITNESS: one record per cell the lit opaque pass drew as a remaster in the last
   frame, the anchor read back out of draw_mesh (g_meshAnchor*), never recomputed beside
   it. Cleared at the top of every colour frame by eterr_frame_begin. */
struct EterrDraw { int what, x, y, model; float ax, az, ay; };
extern std::vector<EterrDraw> g_eterrDrawn;
/* Remastered cell draws in each auxiliary pass of the last frame: casters, bake, normals. */
extern long g_eterrAux[3];

/* The remastered model standing in for a cell decoration of this type, or -1: Enhanced's
   rule (ebld_rule_now: the remasters on, Enhanced on), this module on, and a model of the
   type attached to the current pack whose meshes are there. */
static int eterr_model(const char* type)
{
    if (!g_eterrOn || g_ebld.empty() || !ebld_rule_now()) return -1;
    return ebld_model_of(type);
}

bool eterr_draw_at(int m, float cx, float cz, int pass, bool perVertex);

/* NOTHING OFF THE PICTURE IS SUBMITTED. The cartridge's cell meshes are 10 to 60
   triangles and every pass drew all of them; a remastered field is up to 4,140 and the
   wreck 1,768, and a mission can hold twenty of either. The camera's ground box
   (cell_in_view, two cells of margin) is the main view's in the colour, normal and bake
   passes and the sun's own box while the casters draw (fx_draw_shadow_casters swaps it
   in), so a cell outside it can put nothing on the screen or into the shadow map. */
static bool eterr_cell_off(int x, int y)
{
    return !cell_in_view(x, y);
}

/* The original projected-ground reach, retained for the blossom stain and the
   diagnostic legacy path. Whole scenery now uses the selected model's complete
   tuned/wind bounds below: this radius predates those F5 geometry controls. */
extern std::vector<float> g_eterrReach;
float eterr_reach(int m);
bool eterr_ground_off(const SimObject& o);

/* The early test uses the exact model SELECTED by ebld_draw_object, including a
   burning tree or snag. Its attached mesh also includes the borrowed shadow
   plate. Cache rest extents only: every call expands wind over all phases and
   applies this object's current F5 scale/variation/lean, so no tune or clock can
   leave yesterday's smaller box behind. A pack switch invalidates the cache.
   Unsupported deformation keeps its preexisting cull and preparation path;
   a supported bound with invalid math fails open. The ground-reach test stays
   at its original call sites. By default the new bounds activate only after
   pose-cache pressure latches for the mission. OPENCNC3D_SCENERY_PREP_CULL=1/0
   forces the new/legacy policy for diagnostic comparisons. */
struct EterrRestBounds {
    int serial = -1, mesh = -1;
    const PackTri* source = NULL;
    size_t count = 0;
    bool usable = false;
    SceneryBounds box;
};
extern std::vector<EterrRestBounds> g_eterrRestBounds;

/* Accepted Enhanced trees, controlled by Visuals / 3D Trees, the tree clumps TC01 to TC05
   among them. Rocks and blossom trees retain their separate settings. Unavailable tree
   types keep the cartridge. */
static bool eterr_tree_claims(const SimObject& o)
{
    if (o.kind != K_TERRAIN || o.type[0] != 'T') return false;
    if ((o.type[1] < '0' || o.type[1] > '9') && !ebld_packless_type(o.type)) return false;
    if (!g_fx.tree3d || g_ebld.empty() || !ebld_rule_now()) return false;
    const int m = ebld_model_of(o.type);
    return m >= 0 && g_ebld[(size_t)m].nset == 1;
}

/* One tree, or one cell of a composed clump, drawn whole from its remaster in this pass.
   True: it is this system's (drawn, or off the picture); false: not a remastered tree, or
   its model could not be drawn, and the caller draws what it would have. */
static bool eterr_tree_draw(const SimObject& o, int pass)
{
    if (!eterr_tree_claims(o)) return false;
    if (eterr_object_off(o)) return true;
    return ebld_draw_object(mesh_for(o), o, pass);
}

/* A TREE CLUMP WITH A MODEL OF ITS OWN (TC01 to TC05: the approved trees composed as the
   1995 art pastes them, tools/art/remaster/foliage/compose_clump.py) is drawn whole, that
   one model at the clump's centre coordinate (the engine's point for it, the model's own
   origin), in every pass: no cell of it is composed of single trees (clump_part). False
   for a clump without one, which the callers compose as before. */
static bool eterr_clump_whole(const SimObject& o)
{
    return o.kind == K_TERRAIN && ebld_packless_type(o.type) && eterr_tree_claims(o);
}
/* The clump's intact mesh, for its pick box; -1 for a clump drawn otherwise. */
static int eterr_clump_mesh(const SimObject& o)
{
    if (!eterr_clump_whole(o)) return -1;
    const int m = ebld_model_of(o.type);
    return m >= 0 ? g_ebld[(size_t)m].mesh[EBM_INTACT] : -1;
}

static void eterr_frame_begin(void)
{
    g_eterrDrawn.clear();
}

void eterr_draw_aux(int pass, int slot);

void eterr_draw_normals(void);

/* ================================================================================
 * THE STAIN UNDER A BLOSSOM TREE, Enhanced only: green Tiberium veins spreading out from
 * the roots and fading into the ground, so the tree grows out of the terrain rather than
 * standing on it. It IS the crystals' ground crack (draw_tiberium_ground): the same tile
 * (recoloured with the crystals by tibglow_mod.h), the same additive blend over the ground
 * (GL_ONE, GL_ONE, depth test on, no depth written), the same brightness dial
 * (tib3d_ground), the same slow breathing (tib3d_pulse) and the same shroud term (the
 * cell's four corners averaged), drawn in the same slot of the frame.
 *
 * WHERE: about the roots, which are measured from the model (the centre and the reach of
 * everything under a quarter of a cell's height), so it follows the tree whatever its look.
 * SHAPE: not one disc but the crack quads of ETERR_STAIN laid in a ragged spread, the
 * two on the roots brightest and the outer ones dimmer and smaller, each stretched a little
 * its own way, reaching about a third beyond the roots; every tree turns the spread by a
 * hash of its cell so a grove is not stamped.
 * The lab draws the same table under its tree (index.html, `stainLayer`).
 * ============================================================================== */
/* Each quad of the spread: its centre dx, dz from the roots' centre, its half width east
   and south (all in root reaches), its brightness, and the turn of the tile (radians). The
   tile's veins fill the middle two thirds of it, so the first two quads, centred on the
   roots and turned apart, reach about a third past them; the four smaller ones are the
   veins running on beyond on four uneven sides. */
static const float ETERR_STAIN[6][6] = {
    {  0.00f,  0.00f, 2.10f, 1.80f, 1.00f, 0.0f },
    {  0.15f,  0.10f, 1.60f, 1.90f, 0.80f, 1.9f },
    {  0.85f,  0.35f, 0.90f, 0.80f, 0.55f, 3.1f },
    { -0.75f,  0.70f, 0.80f, 0.95f, 0.50f, 4.4f },
    { -0.55f, -0.85f, 0.90f, 0.75f, 0.50f, 0.8f },
    {  0.60f, -0.75f, 0.70f, 0.70f, 0.45f, 5.6f },
};
#define ETERR_NSTAIN 6
/* How much brighter than one crystal's crack the spread is drawn: one tree's spread is a
   single layer where a field's cracks lie four deep. */
static const float ETERR_STAIN_GAIN = 3.0f;
extern bool g_eterrStainOn;            /* --noeterrstain, the A/B */
struct EterrRoots { float x, z, r; bool done; };
extern std::vector<EterrRoots> g_eterrRoots;
EterrRoots eterr_roots(int m);
/* The trees whose spread the last colour frame drew, for the dump: cell, centre, reach,
   quads drawn. */
struct EterrStainSeen { int x, y, quads; float cx, cz, r, lit; };
extern std::vector<EterrStainSeen> g_eterrStainSeen;

void eterr_draw_stains(void);

/* eterrstain FILE: the crack tile as the game draws it now (recoloured with the crystals),
   written as a PNG over black, which is what an additive tile adds to. The lab lays this
   file under its blossom trees (tools/art/remaster/make_tibstain.sh writes it there); it
   is third-party art and never committed. */
bool write_png(const char* path, int w, int h, const unsigned char* rgb);
void eterr_stain_png(const char* path);

int eterr_model_peek(const char* type);

void eterr_dump(void);

#endif /* EBLD_TERR_H */
