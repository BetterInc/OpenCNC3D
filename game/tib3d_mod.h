/* ================================================================================== *
 *  tib3d_mod.h -- solid tiberium crystals, from tib3d.pack.
 *
 *  WHAT THIS IS, AND WHAT IT IS NOT
 *
 *  The console draws tiberium as a flat 24x24 decal on the cell and nothing else:
 *  twelve overlays (TI1..TI12), twelve density frames each, one quad, no height.
 *  dostib_mod.h ships that art and it stays the default. This module stands
 *  geometry on top of the same cells, and every part of it is OURS or IMPORTED --
 *  there is no cartridge model of tiberium to be faithful to, so nothing here can
 *  claim to be a decode.
 *
 *  The clumps come from a third-party Command & Conquer 3 mod, decoded by
 *  bake_tib3d.py, which carries the container and mesh formats. Four of them, in
 *  growth order:
 *
 *      0  a dark rocky vent, the seed a field starts from
 *      1  two crystal shards standing up
 *      2  a fan of shards, and the tallest
 *      3  a dense crystal bush
 *
 *  ENHANCED ONLY, for the same reason the terrain art sets are: the shipped
 *  picture is the console's, and a player who has not asked for anything else
 *  gets it. Under Enhanced the crystals REPLACE the decal rather than standing on
 *  it: the decal is a flat tiberium field of its own, and seen through solid
 *  crystals the two read as one another's shadow. It can be put back under them
 *  with one dial, which is worth having because the decal is the only thing that
 *  states a field's footprint at cell resolution.
 *
 *  HOW A CELL IS FILLED, WHICH IS AN EXTRAPOLATION
 *
 *  The engine gives two numbers per cell and this module spends both. `kind` is
 *  which of the twelve overlays (odata.cpp names TI1..TI12; the brain's TIB| line
 *  sends Overlay - OVERLAY_TIBERIUM1). `stage` is OverlayData, which
 *  CellClass::Tiberium_Adjust sets from _adj[] over the count of adjacent
 *  tiberium cells, so it is a DENSITY in 0..11 and it falls as the cell is
 *  harvested. So: denser cell, more clumps and later ones. The count and the
 *  choice below are a judgement, not a decode, and the twelve overlay shapes are
 *  NOT reproduced -- kind only feeds the hash, so two neighbouring patch types
 *  scatter differently instead of stamping the same arrangement twice.
 *
 *  Placement is a hash of the cell and the clump index, never a random number and
 *  never the clock, so a field looks the same on every run and two --shot runs of
 *  one script stay byte-identical.
 *
 *  THREE PASSES, all GL 1.1 and all Voodoo 2 safe: client vertex arrays and
 *  glDrawElements, no shaders, no buffer objects, two textures in the whole
 *  feature, both powers of two inside the TMU's 256-per-side limit.
 *
 *    1  the GROUND SPLAT, one quad per cell of the sheet's own rock, alpha
 *       blended over the terrain. Drawn WIDER than a cell so neighbours overlap
 *       toward opaque across the middle of a field and feather at its edge
 *       rather than tiling into a grid of squares.
 *    2  the CLUMPS, opaque with depth writes on, modulated by a per-vertex
 *       shade: the clump's own normal against the sun the rest of the Enhanced
 *       chain uses, times the cell's ground shade and shroud.
 *    3  the GLOW, the same geometry added over itself through the emissive mask
 *       in the sheet's alpha. The source shader had an emissive term and this
 *       renderer has no shader to carry one, so the mask is baked instead: see
 *       emissive_alpha in bake_tib3d.py for how it is derived rather than
 *       invented. Additive, depth writes off, so it lights nothing but itself.
 * ================================================================================== */

#ifndef OPENCNC3D_TIB3D_MOD_H
#define OPENCNC3D_TIB3D_MOD_H

struct Tib3dVert { float x, y, z, nx, ny, nz, u, v; };

struct Tib3dClump {
    std::vector<Tib3dVert>    vert;
    std::vector<unsigned int> idx;     /* 3 per triangle */
    float height, radius;              /* pack units: the tallest clump is 1.0 */
    /* HOW HIGH THIS CLUMP'S SURFACE IS AT ITS OWN MIDDLE. Measured at load rather than
       baked, because it is a property of the geometry and nothing else needs it in the
       file. It exists for the POD: the pod is a crater with a dip in the middle, so a
       crystal whose base sits at ground level sits in the HOLE, with the pod's rim
       standing up around it. Seating the crystal on this height puts it on the pod
       instead of in it. */
    float seat;
    /* WHICH GROWTH STAGE THIS CLUMP IS: 0 the pod, 1 a sprout, 2 a mid-growth cluster, 3 a
       full one. A version 3 pack states it per clump, and may carry several clumps (shape
       variants) per stage; a version 1 or 2 pack does not, and its four clumps are their
       own index, as they always were. */
    int stage;
};

/* Clump 0 is the brown rocky pod. Named here because both the loader and the placement
   need it and it indexes the vector below. */
enum { TIB3D_POD = 0 };

/* THE RINGS RULE'S RATIO: a ring's (mound's) radius over its mid-growth cluster's. First set
   after the 1995 render of Tiberium (big dark mounds, small crystals a third of their width:
   3.0), then rebalanced against game shots, where at the game camera that field read as dark
   mounds with the crystals barely showing, and a cluster as wide as its mound read as far too
   large: the size between the two, a cluster 0.71 of its mound's BODY radius (their shards
   are thin, so its mass sits well inside that), the body three quarters of the 1995 crater,
   so a field reads green first, mounds second. The mound's flared skirt (its farthest
   vertex, which sizes it) reaches 1.1 of its body, hence 0.83 and 1.55 here. The version 1/2 rule sized
   a pod to 0.85 of its crystals instead (tib3d_pod); here that dial scales this ratio
   about its shipped value. tools/art/remaster/resources/build_TIB.py builds to the same
   number. */
#define TIB3D_RINGS_POD_RATIO 1.55f
/* And how big a mound is against the 1995 crater it stands for (tuned against game shots,
   so the mounds frame their crystals rather than dominate a field). */
#define TIB3D_RINGS_MOUND_SCALE 0.83f
/* GROUNDING: how far a mound beds into the terrain, as a share of its own height (on top of
   tib3d_sink, which every clump takes), and how wide and dark the contact patch under it is
   (its radius over the mound's; the ground at its middle multiplied by this). */
#define TIB3D_RINGS_BED       0.02f
#define TIB3D_RINGS_CONTACT_R 1.70f
/* how far up a mound's skirt fades in, as a share of its height: the skirt's outermost ring
   is on the ground, the next a little up */
#define TIB3D_RINGS_SKIRT     0.06f
/* the ground's colour creeps up a mound to this share of its height (tib3d_ground_rgb) */
/* the remastered pack's file, loaded while the default is asked for (tib3d.pack the fallback) */
#define TIB3D_RINGS_PACK "tib3d_rings.pack"
/* the temperate theater's mound colour, a multiply on its vertex shade per channel */
#define TIB3D_TEMPERATE_R 0.72f
#define TIB3D_TEMPERATE_G 0.76f
#define TIB3D_TEMPERATE_B 0.84f
#define TIB3D_RINGS_GRADE     0.75f
#define TIB3D_RINGS_GRADE_MAX 0.80f
#define TIB3D_RINGS_CONTACT   0.72f
/* THE FLOW: how many times the flow tile repeats across the sheet (u, v), how fast it
   drifts (tile lengths a second), and how bright it is over the crystals' glow. */
#define TIB3D_RINGS_FLOW_U     24.0f
#define TIB3D_RINGS_FLOW_V     9.37f
#define TIB3D_RINGS_FLOW_SPEED 0.11f
#define TIB3D_RINGS_FLOW       0.70f

/* The rings rule's crystal colour (tibcol_hue in tibglow_mod.h). */
#define TIB3D_RINGS_HUE 82.0f
#define TIB3D_RINGS_SAT 1.35f

extern std::vector<Tib3dClump> g_tib3dClump;
extern GLuint g_tib3dTex;   /* the clump sheet; alpha is the emissive mask */
extern GLuint g_tib3dGround;   /* the ground splat; alpha is its coverage     */
extern bool   g_tib3dHave;
extern bool   g_tib3dHaveGround;
/* THE RINGS RULE, for a version 3 pack (the remastered Tiberium, art/remaster/resources).
   Off for a version 1 or 2 pack, which keeps every rule below exactly as it was: see
   tib3d_rebuild_rings in cnc_eyes.cpp for what the rule does and why it is tied to the
   pack. g_tib3dVariants lists each stage's clumps, so a cell can pick a shape variant. */
extern bool   g_tib3dRings;
extern std::vector<int> g_tib3dVariants[4];
/* THE RINGS RULE'S TWO GENERATED TEXTURES, made at load (no pack data): the CONTACT patch,
   a subtle warm disturbed-earth tone with loose crumbs multiplied into the ground under each
   mound so there is no hard line where mound meets ground (128 x 128), and the FLOW tile,
   soft streaks of light drifting up through the crystals (draw_tiberium_solid's flow pass,
   64 x 64). */
extern GLuint g_tib3dContactTex, g_tib3dFlowTex;
/* THE TWO SHEETS AS THEY CAME OUT OF THE PACK, kept so the colour dials can repaint
   them (tibglow_mod.h) from the original every time rather than from a repaint of a
   repaint, which would drift with every move of the slider. */
extern std::vector<unsigned char> g_tib3dSheetPx, g_tib3dGroundPx;
extern unsigned g_tib3dSheetW, g_tib3dSheetH, g_tib3dGroundSide;

bool tib3d_load(const char* path);

void tib3d_free(void);

/* ---- how many clumps a cell gets, and which -----------------------------------------
   OURS. `stage` is the engine's density in 0..11 (Tiberium_Adjust's _adj[] only ever
   produces 0,1,3,4,6,7,8,10,11, so the table is written across the whole range rather
   than for the nine values that occur). A thin cell gets one small thing; a full one
   gets four and the big bush among them. Each row is the clump indices a cell at that
   density may draw, repeated to weight the choice. */
struct Tib3dFill { unsigned char count; unsigned char pick[6]; unsigned char npick; };

/* THE POD IS NOT IN THIS TABLE. Clump 0 is the brown rocky pod, and in the source art
   it is what a crystal grows out of rather than one more thing scattered through the
   field -- so it is not picked, it is PAIRED: every clump the table below asks for is
   placed on a pod of its own, sized to it and centred under it. Weighting the pod into
   the mix instead was tried and is wrong, because a cell then draws crystals with
   nothing under them and pods with nothing on them. */

static const Tib3dFill TIB3D_FILL[12] = {
    /*  0 */ { 1, { 1 },                1 },
    /*  1 */ { 1, { 1, 1, 2 },          3 },
    /*  2 */ { 2, { 1, 1, 2 },          3 },
    /*  3 */ { 2, { 1, 1, 2 },          3 },
    /*  4 */ { 2, { 1, 2, 2, 3 },       4 },
    /*  5 */ { 3, { 1, 2, 2, 3 },       4 },
    /*  6 */ { 3, { 1, 2, 2, 3, 3 },    5 },
    /*  7 */ { 3, { 1, 2, 2, 3, 3 },    5 },
    /*  8 */ { 4, { 2, 2, 3, 3 },       4 },
    /*  9 */ { 4, { 2, 2, 3, 3 },       4 },
    /* 10 */ { 4, { 2, 3, 3 },          3 },
    /* 11 */ { 5, { 2, 3, 3 },          3 },
};

/* ---- THE RINGS RULE (a version 3 pack only) ----------------------------------------------
   The 1995 layout of every Tiberium cell, read off the sprites: per shape TI1..TI12, its
   rings (where each sits in the cell, how big) and each ring's growth stage at each of the
   twelve density frames (a bare ring, a sprout, a mid-growth cluster, a full one).
   GENERATED by tools/art/remaster/resources/tib_layout.py; tib3d_rebuild_rings in
   cnc_eyes.cpp draws a cell from it. */
#include "tib3d_layout.h"

/* The same mixer draw_tiberium's procedural fallback uses, so the two arrangements are
   related rather than merely both arbitrary. Deterministic in the cell, which is what
   keeps a field steady under the camera and two --shot runs identical. */
static unsigned tib3d_hash(int x, int y, unsigned k)
{
    unsigned h = (unsigned)x * 73856093u ^ (unsigned)y * 19349663u ^ k * 83492791u;
    h ^= h >> 13; h *= 2654435761u; h ^= h >> 16;
    return h;
}

#endif /* OPENCNC3D_TIB3D_MOD_H */
