/* ================================================================================== *
 *  effects_mod.h -- OpenCNC3D combat presentation: anims (muzzle flashes, impacts,
 *  explosions) and bullets in flight.
 *
 *  WHERE THE DATA COMES FROM
 *    The engine's Anims heap IS its effect layer. TechnoClass::Fire_At spawns the
 *    muzzle anim its weapon declares (const.cpp Weapons[]: ANIM_GUN_N for machine
 *    guns, ANIM_MUZZLE_FLASH for cannon), BulletClass spawns its impact anim on
 *    detonation (ANIM_PIFF for small arms), and UnitClass::Take_Damage spawns the
 *    death explosion the unit type declares (ANIM_FRAG1 / ANIM_FBALL1, udata.cpp).
 *    The patched OpenCNC3D_Dump_Objects walks Anims and Bullets and prints one
 *    EFX|ANIM / EFX|BULLET line each; this module parses and draws them.
 *
 *  ART STATUS -- THE CARTRIDGE'S REAL EFFECT ART (round r030)
 *    The N64 game draws combat effects with a particle engine (../src/n64particle.c
 *    per the ROM's own debug strings). Its ten systems (gGameParticleSystems, BSS
 *    0x800EC1B0, name registry at ROM 0x0A2BD4) each own a STATIC texture sequence
 *    in the resident segment; the system init at RAM 0x80056944 hands out image
 *    pointer + format + size + frame count, which is where bake_efx.py reads them
 *    from. None of this art is in the cartridge file system; the FS really does
 *    contain no effect sprites (NEXPLO* is the nuke cutscene, EFFECTS* the sound
 *    menu). This module now draws those sequences as textured billboards, mapped
 *    per engine anim name following the N64's own anim->particle-source recipe
 *    table in n64specialeffect.c (66 entries at CodeOverlay ROM 0x1B6444).
 *
 *    Anything with no N64 counterpart is listed (EFXART lines in efxdump; stderr note
 *    at startup). Three deliberate cases:
 *      - CHEM-* spray: the N64 anim table has no chem entries, so it BORROWS the
 *        flamethrower's recipe for the same compass direction and recolours it green.
 *        Everything but the colour is the cartridge's. See efx_recipe_index.
 *      - GUNFIRE (= ANIM_MUZZLE_FLASH): the N64 recipe is EMPTY by design (the
 *        cartridge shows no cannon muzzle flash) -> we draw nothing, and say so.
 *      - FBALL1: the cartridge never spawns it; the anim the console really uses is
 *        substituted at the spawn, which recipe depending on the footprint.
 *    Bullets in flight draw as the cartridge's own tiny 3D models (bullet table
 *    ROM 0x1693B0: 120MM/DRAGON/MISSILE/BOMBLET -> model slots 92..95, -1 for the
 *    never-drawn 50CAL/FLAME); the mesh side lives in cnc_eyes.cpp behind the two
 *    forward-declared hooks below, with the old procedural dart as loud fallback.
 *
 *  RENDER RULES (Voodoo2-safe)
 *    GL 1.1 immediate mode only: glBegin quads, glBlendFunc, glBindTexture with
 *    power-of-two textures, GL_CLAMP (the 1.1 token, not CLAMP_TO_EDGE), no
 *    extensions. Additive blending (GL_SRC_ALPHA, GL_ONE) is plain 1.1 and maps to
 *    GR_BLEND_ONE on Glide. Depth test on, depth write off, so effects overlay
 *    units but still sit behind hills.
 * ================================================================================== */

#ifndef OPENCNC3D_EFFECTS_MOD_H
#define OPENCNC3D_EFFECTS_MOD_H

#include <set>

/* The cartridge's own recipe tables, transcribed from data/rom/cnc_eu.z64 by
   game/gen_efx_recipes.py. Three tables: EFX_SRC[65] (the emitter sources),
   EFX_RECIPE[66] (which sources each anim instantiates and where), and
   EFX_ANIM2RECIPE[85] (the engine's AnimType -> the cartridge's table index). */
#include "efx_recipes.h"
#include "efx_enhanced.h"   /* Enhanced mode's own additions, see g_efxEnhOn */

struct EfxAnim {
    int  id, type, stage, start, stages, loops, size, ground, attref, attkind, owner;
    /* The engine's own AnimType number as the dump gave it. `type` is the same number
       under Tiberian Dawn and its Tiberian Dawn counterpart under Red Alert (g_efxTypeOf);
       every table here is indexed by `type`. */
    int  etype;
    /* AnimTypeClass::Biggest, the frame at which the anim is at its largest (adata.cpp),
       exported by the brain on the EFX|ANIM line. It is the only stage count we have for
       an ART-LESS anim, whose Stages resolves through Get_Build_Frame_Count(NULL) to 0.
       See the ghost clock at EfxGhost below. 0 when the brain does not export it. */
    int  biggest;
    int  ssmlBullet = -1;       /* Dawn Honest John smoke provenance */
    /* Whose wreckage this anim's chunks are. -2 = not yet resolved; resolved ONCE at
       the first chunk burst and reused, because the stamp the dead vehicle left on its
       cell ages out while the anim is still bursting. */
    int  chunkHouse;
    char name[16];
    float wx, wz;                /* world cells, straight from the lepton coord */
};

struct EfxBullet {
    int  id, type, face, alt, invis, arcing, homing;
    int  arcStep, arcTicks;     /* Dawn Honest John flight clock */
    char name[16];
    /* The picture it flies as (BulletTypeClass's graphic, "120MM", "DRAGON"), from a brain
       whose bullet names are not their pictures (Red Alert's "Cannon", "HeatSeeker"); "?"
       from one that prints none, whose names are (Tiberian Dawn's). */
    char img[16];
    float wx, wz;
    /* where its fuse is set to go off, world cells (Red Alert's brain says; NAN where a
       brain does not) */
    float tx, tz;
    /* the engine's own point, as dumped: wx, wz and alt are where it is DRAWN, which is the
       same for every projectile but one fired from the air (efx_air_shots in cnc_eyes.cpp) */
    float ewx, ewz;
};

extern std::vector<EfxAnim>   g_efxAnims;
extern std::vector<EfxBullet> g_efxBullets;

/* A SHOT, as the engine reports it (EFX|FIRE, written by TechnoClass::Fire_At through
   OpenCNC3D_Note_Fire): who fired (heap id and RTTI kind, the pair an anim's attref/attkind
   names), which weapon (0 primary, 1 secondary), which barrel of a two-shooter (the
   engine's IsSecondShot as the shot left: 0 moves it to the facing's west, 1 to its
   east), the projectile it launched and the point it launched it from. Every shot is
   reported, visible projectile or not; a line is printed once and the brain forgets it.
   Nothing here draws it: the hook below hands it to whoever wants shots (the Unity muzzle
   flashes and projectile trails). */
struct EfxFire {
    int id, kind, which, second, bullet, btype;
    char type[16], bname[16];
    float wx, wz;
};
extern void (*g_efxOnFire)(const EfxFire& f);
extern int g_efxFiresSeen;
/* This dump's shots that launched a projectile, kept for efx_air_shots (cnc_eyes.cpp), which
   draws the ones fired from the air from the aircraft rather than from the 2D point. */
extern std::vector<EfxFire> g_efxFiresNow;

/* A LASER LINE, as the engine reports it (EFX|LINE, written by TechnoClass::Fire_At through
   OpenCNC3D_Note_Line in the block that sets up the Obelisk's beam). The 1995 engine draws
   that beam as lines kept on the firer, not as an anim or a projectile, so nothing else in
   this module ever sees it. The two ends are the engine's own coordinates (Fire_Coord and
   As_Coord(target)) in world cells; tkind/tid name what was aimed at (RTTI kind and heap
   id, -1 for a cell); frames is the engine's LineMaxFrames; colour[] and off[] are each
   line's palette index and its source-end x offset in 1995 pixels from the last line, the
   core; cx/cz is the firer's Center_Coord when it fired (NAN from a brain that predates
   the field). Printed once; the hook below (laser_mod.h) keeps it for as long as it shows. */
struct EfxLine {
    int id, kind, which, tkind, tid, frames, count;
    int colour[3], off[3];
    char type[16];
    float sx, sz, tx, tz, cx, cz;
};
extern void (*g_efxOnLine)(const EfxLine& l);

/* The mesh side of bullet drawing, implemented in cnc_eyes.cpp AFTER draw_mesh and
   g_pack exist (this header is included before either). Returns the pack mesh index
   for a bullet name, or -1; the draw wraps draw_mesh with the bullet's altitude and
   restores the effects pass's blend/depth state afterwards. efx_bullet_lays_flat says
   whether that name flies with its long axis along its travel (the tank shell, under
   the Enhanced picture only) rather than standing on end as the console draws it. */
int efx_bullet_model(const char* name);
static bool efx_bullet_lays_flat(const char* name);
void efx_bullet_draw_model(int mi, float wx, float ylift, float wz, int face,
                                  bool lay_flat);
/* WHERE A PROJECTILE REALLY LEFT FROM, when something upstream knows better than the
   engine. The engine flies a tank shell and an infantry rocket at altitude 0 from a launch
   point of its own; the Unity muzzle flashes (unityvfx_mod.h) know the barrel. When set and
   it answers true, the offset is added to where the bullet model is drawn, so the round
   leaves the barrel its flash played at and its trail runs through it. NULL, or false for
   a bullet it knows nothing of: drawn where the engine says, as always. */
extern bool (*g_efxSmokeReplaced)(const EfxAnim&);
extern bool (*g_efxBulletReplaced)(const EfxBullet&);
extern bool (*g_efxBulletOffset)(int id, int type, float wx, float wz, float out[3]);

/* RED ALERT'S ANIMS IN TIBERIAN DAWN'S NUMBERS. Every table in this file (the recipes, the
   ghost clock, the Enhanced extras) is indexed by Tiberian Dawn's AnimType, and the Red
   Alert engine numbers the same effects its own way (its ANIM_GUN_N is 33, Tiberian Dawn's
   50; its ANIM_FIRE_SMALL is 13, Tiberian Dawn's 30). Under Red Alert the host turns each
   anim, as it is parsed, into the Tiberian Dawn anim that is the same effect, or into
   EFX_TYPE_HOST: an anim this module has no counterpart for, which the host keeps drawing
   itself (Red Alert's 1996 card) and which is left alone here. NULL under Tiberian Dawn,
   where a type is its own. The engine's number stays in EfxAnim::etype. */
#define EFX_TYPE_HOST (-2)
extern int (*g_efxTypeOf)(int type, const char* name);
extern std::map<std::string, int> g_efxHostDrawn;      /* anims left to the host, by name */
/* WHERE AN ANIM'S EMITTERS START, when the host knows better than the ground under the
   anim's point: a Red Alert anim riding an object drawn as its 1996 card (the point lies on
   the card, as high as the 2D picture puts it) or a building's model (on its roof), and a
   building's death blast at the middle of its plot. Fills out[] in world cells and answers
   true; NULL, or false, keeps the ground under the anim, as always. */
extern bool (*g_efxBaseOf)(const EfxAnim& an, float out[3]);
/* ONE DEATH BLAST PER BUILDING, however many ticks its cells' fireballs straddle. The engine
   puts a fireball on every cell of a dead building, and each is an anim of its own: on one
   step only the first of a footprint takes the blast, but when that one ends the next would
   take it again. Off unless the host turns it on (Red Alert, whose building deaths are
   Enhanced's rebuilt blast with its smoke column). */
extern bool g_efxBlastPerFootprint;
extern std::map<int, std::pair<int, int> > g_efxFootBlast;   /* footprint -> (anim key, last tick) */
extern long g_efxFootBlasts;                             /* footprints that took one, a mission */
/* Whether the bullets in flight are drawn here, as the cartridge's little models. Red
   Alert's scenes carry no bullet models and its sprite pass draws every projectile as its
   own 1996 card, so the host turns this off there. */
extern bool g_efxDrawBullets;

/* THE NUCLEAR STRIKE's mushroom, same split and the same reason: the mesh side needs
   draw_mesh and g_pack, which this header is included before. */
int  efx_nuke_model(void);
bool efx_nuke_draw_model(int mi, float wx, float wz, float frame);
/* Must match bake5.py's ION_NSLOT. The snapshot grid covers the strike's transforms
   (finished by clip tick 1600) plus the rings' texture dissolve, at 160 ticks a slot, so
   0..14. The renderer's clamp is DERIVED from this rather than written as a literal,
   which is what let a table of ten and a clamp of nine drift apart in the first cut.
   Defined here rather than in cnc_eyes.cpp because this header is included first. */
#define ION_SNAPSHOTS 15

int  efx_ion_model(int snapshot);
void efx_ion_draw_model(int mi, float wx, float wz);
/* THE DEBRIS CHUNKS. Resolved from the pack's type table (DBRV0..6 / DBRS0..6) and drawn
   as real meshes with a free 3-axis tumble, which is what the console does and which a
   billboard cannot express. Implemented in cnc_eyes.cpp beside the bullet model draw,
   because only that file has draw_mesh and the pack. Returns -1 when the pack predates
   the chunk bake, and the caller then keeps the ember sprite. */
static int  efx_chunk_model(int family, int idx);
void efx_chunk_draw_model(int mi, float wx, float wy, float wz,
                                 float degX, float degY, float degZ,
                                 float scale, int house);
extern std::map<std::string, int> g_efxBulletMiss;

/* Cumulative evidence for the harness: how many distinct anim spawns of each name this
   run has seen. A spawn is a (name, heap id) pair that was not live on the previous
   dump -- heap ids are stable for an anim's lifetime, so re-seeing id 3 on consecutive
   dumps is one anim, but id 3 vanishing and returning is a new one. */
extern std::map<std::string, int>           g_efxSpawns;
extern std::map<std::string, std::set<int> > g_efxLivePrev, g_efxLiveNow;
extern int g_efxDeathsSeen;                 /* infantry ever seen with dying=1 */
extern std::set<int> g_efxDeathIds;

/* The men dying THIS refresh, for efx_dump: id, world cell, death-Do stage. */
/* house is in the RENDERER'S convention: 1 = GDI (binds the gl_gdi sand table),
   0 = Nod/neutral. Recorded so a death's debris chunks can take the DYING OBJECT'S
   palette -- the anim itself cannot supply it (Anim::OwnerHouse is -1 for death
   anims, measured; see the chunk-house note in efx_emit_chunks). */
struct EfxDying { int id; float wx, wz; int stage; int house; };
extern std::vector<EfxDying> g_efxDying;
extern bool g_efxAnnounced;
extern std::map<std::string, int> g_efxUnknown; /* names with no placeholder mapping */

/* ASSEMBLY ADDITION (shroud x effects): optional shroud predicate, set by the host
   after shroud_init. When set, effects standing in shroud-hidden cells are not DRAWN
   (the module predates the shroud pass and would otherwise flash above the black).
   efx_dump still reports them: the dump is engine truth, the draw is the view. */
extern int (*g_efxCellHidden)(int cellx, int celly);

/* THE BUILDING EXPLOSION. Reported: "when a building explodes on the N64 it explodes into
   small pieces; that doesn't happen on the PC version." Our build draws nothing at all,
   and the reason is a mismatch between the two engines rather than a missing effect.

   The DOS engine we run spawns ANIM_FBALL1 once per occupied cell when a building dies
   (building.cpp:1549). The cartridge's recipe for ANIM_FBALL1 is genuinely empty -- that
   decode is correct and was re-checked -- but the console NEVER SPAWNS IT THERE. The N64
   replaced that call with ANIM_FRAG3: ROM 0x404B0 is `addiu $a1, $zero, 4` and the
   constructor at ROM 0x404EC loads AnimTypes[4], whose first slot is SOURCE_Debris2, the
   StructureDamage chunk system. Aircraft take ANIM_FRAG2 the same way (ROM 0x183DB8,
   literal 3). A ROM-wide scan of the encoded `jal 0x800334F8` finds 37 anim-spawn sites
   and not one of them passes a literal 0.

   So FBALL1 is unreachable on the cartridge, and our EFX_ANIM2RECIPE had no entry
   mapping to recipe 4 at all: the console's building-debris effect was dead code.

   This hook lets the renderer answer "was this cell covered by a building on the PREVIOUS
   tick?" -- the building is already out of the heap by the time its FBALL1s appear -- and
   returns a stable key for that building's footprint so a multi-cell structure fires ONE
   FRAG3 rather than one per cell, which is what the console does. Returns -1 for open
   ground, where FBALL1 maps to FRAG2 one for one. */
extern int (*g_efxDeadFootprint)(int cellx, int celly);
/* Same map, the HOUSE half: 1 = GDI, 0 = Nod/neutral, -1 = no dead building here. */
extern int (*g_efxDeadHouse)(int cellx, int celly);
/* WHICH PLOT A FIREBALL BELONGS TO: the dead footprint under it (g_efxDeadFootprint), or -1.
   Where the host asks for one blast a building (g_efxBlastPerFootprint) the answer is the
   one its fireball had when it was first seen, for its whole life: the plot is let go a few
   ticks after its building leaves the dump, and a fireball still burning then would change
   recipe halfway, a second explosion where the first was. Asked once per fireball a step. */
extern std::map<int, std::pair<int, int> > g_efxFbPlot;      /* anim key -> (plot, last tick) */
int efx_fb_footprint(const EfxAnim& an, int frame);
static int efx_hidden(float wx, float wz)
{
    return g_efxCellHidden && g_efxCellHidden((int)wx, (int)wz);
}

/* ASSEMBLY ADDITION (terrain x effects): optional ground-height query, set by the
   host once the PK9 heightfield exists. Every effect's hardcoded lift is relative
   to the GROUND under it, not to the old y = 0 plane. NULL = flat, as before. */
extern float (*g_efxGroundY)(float wx, float wz);
static float efx_ground(float wx, float wz)
{
    return g_efxGroundY ? g_efxGroundY(wx, wz) : 0.0f;
}

/* ASSEMBLY ADDITION (models x effects): WHERE A GUN POINTS. Same shape as the ground
   hook above and for the same reason: this file knows about anims and particles and
   deliberately nothing about meshes, the object list or facings, so the host answers
   the one question it cannot. Given the anim's attref -- the engine heap slot of the
   object the anim is attached to, which the brain already exports -- it fills in the
   world position of that object's weapon and returns 1. 0 means "no such object, or one
   whose weapon the host cannot place", and the caller falls back to what it did before.

   attkind is that object's RTTI, which the brain exports beside attref, and it is not
   decoration: attref is a slot in the object's OWN heap, so an infantryman and a tank
   can carry the same number and only the kind tells them apart. -1 is a brain older than
   the export; the host then matches on the heap id alone, exactly as it did before the
   kind was passed. */
extern int (*g_efxMuzzleAt)(int attref, int attkind,
                            float* wx, float* wy, float* wz);

/* ------------------------------------------------- the N64 effect art (efx.pack) */

/* One texture sequence from the cartridge (see bake_efx.py for provenance). Every
   frame is its own small power-of-two GL texture; uw/uh is the used sub-rect. */
struct EfxSeq {
    char name[9];
    int frames, w, h, uw, uh;
    std::vector<GLuint> gl;
};
extern std::vector<EfxSeq> g_efxSeqs;
extern bool g_efxHaveArt;

/* ENHANCED EFFECTS. A second set of sequences out of efx_enh.pack, the remastered art
   (tools/art/remaster/fx, baked by its make_fx.py), in the same format and under the same
   names as the cartridge's, plus sheets of its own for single sources (efx_enhanced.h).
   The host sets g_efxEnhOn once per frame from the Enhanced settings; while it is on,
   every lookup takes the remastered sequence where the pack has one, the recipes fire
   Enhanced mode's extra emitters, and particles of a source with a sheet of its own wear
   it. While it is off nothing here is consulted and the effects are the cartridge's,
   particle for particle: the extra emitters are the only thing that adds particles, and
   they only fire while it is on. A missing pack leaves it off. */
extern std::vector<EfxSeq> g_efxSeqsEnh;
extern bool g_efxHaveEnh;
extern bool g_efxEnhOn;

static const EfxSeq* efx_seq_in(const std::vector<EfxSeq>& v, const char* name)
{
    for (size_t i = 0; i < v.size(); i++)
        if (!strcmp(v[i].name, name))
            return &v[i];
    return NULL;
}

/* Whether a sequence is one of the remastered set's rather than the cartridge's. Asked of
   the pointer, not the name: both packs use the same names on purpose. */
static bool efx_seq_is_enh(const EfxSeq* s)
{
    return s && !g_efxSeqsEnh.empty()
        && s >= &g_efxSeqsEnh[0] && s < &g_efxSeqsEnh[0] + g_efxSeqsEnh.size();
}

static const EfxSeq* efx_seq(const char* name)
{
    if (g_efxEnhOn) {
        const EfxSeq* e = efx_seq_in(g_efxSeqsEnh, name);
        if (e) return e;
    }
    return efx_seq_in(g_efxSeqs, name);
}

unsigned char efx_src_sheet(const char* source);

int efx_sheet_slot(const char* sheet, unsigned sys);

/* Call once with a live GL context (same rule as sb_init: it uploads textures).
   Missing pack = the old procedural billboards, announced, not an error. */
bool efx_read_pack(const char* path, std::vector<EfxSeq>& into, const char* what);

static bool efx_load_pack(const char* path)
{
    if (!efx_read_pack(path, g_efxSeqs, "N64 art pack"))
        return false;
    g_efxHaveArt = true;
    return true;
}

/* The remastered art for Enhanced mode. Missing is not an error: Enhanced then draws the
   cartridge's art, and says so once. */
static bool efx_load_pack_enh(const char* path)
{
    g_efxHaveEnh = efx_read_pack(path, g_efxSeqsEnh, "Enhanced art pack");
    return g_efxHaveEnh;
}

/* Per-anim recipe: which cartridge sequence draws this engine anim, following the
   N64's own ANIM -> particle-source table (n64specialeffect.c). size = billboard
   half-width in world cells for a Size=24 (one-cell) anim; the anim's own Size
   field scales it. oneshot: frame indexed by life t; else loop on engine stage.
   smoke: add the Burn_Smoke puff layer the N64 recipe also spawns. NULL seq with
   drawn=1 means "the N64 deliberately draws nothing" (cannon muzzle flash). */
struct EfxArt {
    const char* name;
    const char* seq;
    unsigned char oneshot, additive, smoke;
    float size;
    const char* n64src;                     /* provenance note for the dump */
};

extern const EfxArt EFX_ART[38];

static const EfxArt* efx_art(const char* name)
{
    for (size_t i = 0; i < sizeof(EFX_ART) / sizeof(EFX_ART[0]); i++)
        if (!strcmp(EFX_ART[i].name, name))
            return &EFX_ART[i];
    return NULL;
}

/* -------------------------------------------------------------- tiny line parser */
static int efx_field(char** f, int nf, const char* key, int dflt)
{
    const size_t n = strlen(key);
    for (int i = 0; i < nf; i++)
        if (!strncmp(f[i], key, n) && f[i][n] == '=')
            return atoi(f[i] + n + 1);
    return dflt;
}

void efx_str_field(char** f, int nf, const char* key, char* out, size_t outn);

void efx_begin(void);

void efx_parse_line(char* line);

void efx_note_dying(int heapid, float wx, float wz, int stage, int house);

int efx_dying_house_near(float wx, float wz);

/* The house feeding efx_emit_chunks for the anim currently being spawned. Ambient
   rather than threaded through every slot call, the same way g_efxDeadFootprint is. */
extern int g_efxSpawnHouse;

/* THE RECIPE AN ANIM DRAWS WITH. The cartridge's own for all but one family, and the
   ONE PLACE that is decided -- efx_recipes.h is a decode record of the ROM and is
   regenerated by a script, so a departure from it belongs in the runtime, declared, and
   in exactly one function rather than spelled out at each of the three sites that ask.
   (ANIM_FBALL1 is the exception that stays at its site: which recipe it becomes depends
   on whether the cell it died on is a building footprint, so it is not a function of the
   type alone.)

   THE CHEMICAL SPRAY ON THE FLAMETHROWER'S RECIPE, which is a decision and not a
   discovery: take the flamethrower's effect and tint it green.

   The cartridge has no chem effect at all -- the N64 enum dropped all eight ANIM_CHEM_*
   and CHEM_BALL with them, which is why their rows read -1 -- so a chem warrior fired and
   the renderer drew nothing of its own. It does have the FLAMETHROWER, whose eight
   direction-specific anims sit at DOS types 14..21 in the SAME compass order N, NE, E,
   SE, S, SW, W, NW that the chem anims use at 22..29. So the mapping is a subtraction,
   and every part of the effect except its colour is the console's:

     - the art is FLTHROW, the cartridge's own 8-frame flame sprite (efx.pack);
     - the direction is the source record's own angle cone, not one we compute -- and it
       is per-direction, which is what those eight records exist for;
     - the emitter is moved to the firer's MUZZLE by the FLAME_ branch in efx_fire_slot,
       so the spray leaves the sprayer rather than the man's feet;
     - the speed, the life, the growth and the alpha ramp are the ROM's numbers.

   What is OURS is three colour bytes, applied to a COPY of the source record in
   efx_fire_slot. That is the whole departure and it is the smallest one available: a
   chemical spray is a flame that is the wrong colour. It is still a departure: the 1995
   game has real CHEM-N..CHEM-NW art in its MIX files and this build has no pipeline that
   reads DOS effect art at all. When one exists, this function is where it stops. */
enum { EFX_CHEM_FIRST = 22, EFX_CHEM_LAST = 29, EFX_CHEM_TO_FLAME = 8 };

static int efx_recipe_index(int type)
{
    if (type < 0 || type >= EFX_ANIM2RECIPE_N)
        return -1;
    if (type >= EFX_CHEM_FIRST && type <= EFX_CHEM_LAST)
        return EFX_ANIM2RECIPE[type - EFX_CHEM_TO_FLAME];
    return EFX_ANIM2RECIPE[type];
}

/* THE CHEM SPRAY'S GREEN, MEASURED rather than picked, because a glColor tint under
   GL_MODULATE can only SUBTRACT: it multiplies the FLTHROW texels, and those carry real
   saturated hue -- frames 0 and 1 are blue (48,53,255 and 103,107,254, the flame's hot
   nozzle) and frames 2..7 orange, from 189,156,29 down to 194,83,26. So the question is
   not "which green" but "which green survives that multiply", and it was answered by
   running the candidates over the pack's own texels:

     tint            green-dominant texels   mean value kept (orange = 168)
     127,255,102          75%                    116     a straight channel swap: olive
     77,255,102           85%                    115     <- this one
     0,255,0             100%                    107     flat: throws the art's shading away

   Red is cut hardest because red is what the orange frames are made of. BLUE IS LEFT AT
   THE SOURCE'S OWN 102 on purpose, so the cartridge's blue-hot first two frames survive
   as a blue tip: the spray then reads as the flamethrower's own effect wearing another
   colour, which is what it is. */
enum { EFX_CHEM_R = 77, EFX_CHEM_G = 255, EFX_CHEM_B = 102 };

static bool efx_type_is_chem(int type)
{
    return type >= EFX_CHEM_FIRST && type <= EFX_CHEM_LAST;
}

/* ------------------------------------------------------------------ classification */
enum EfxClass {
    EFXC_SPARK = 0,     /* PIFF / PIFFPIFF: small-arms impact */
    EFXC_MUZZLE,        /* MINIGUN / GUNFIRE / SAMFIRE / FLAME-* / CHEM-*  */
    EFXC_EXPLOSION,     /* FBALL1 / FRAG* / VEH-HIT* / ART-EXP1 / NAPALM* */
    EFXC_FIRE,          /* FIRE1..4 / BURN-* / FLMSPT: lingering flames */
    EFXC_SMOKE,         /* SMOKEY / SMOKLAND */
    EFXC_UNKNOWN
};

EfxClass efx_classify(const char* n);

static bool efx_is_muzzle_flash(const char* n)
{ return !strcmp(n,"GUNFIRE") || !strcmp(n,"MINIGUN") || !strcmp(n,"SAMFIRE"); }

float efx_life(const EfxAnim& a, EfxClass c);

/* Looping effects (fire, smoke) pulse instead of dying: phase 0..1 off the stage. */
static float efx_pulse(const EfxAnim& a, int period)
{
    return (float)(a.stage % period) / (float)period;
}

/* ================================================================================== *
 *  THE PARTICLE SYSTEM  (n64particle.c / n64specialeffect.c, recreated)
 *
 *  WHAT THE CONSOLE ACTUALLY DOES, and what this replaces.
 *    Our old draw put ONE textured billboard on screen per live engine anim. The
 *    cartridge treats the anim as nothing but a TRIGGER: it instantiates up to four
 *    emitter "sources" (ten for ION_CANNON / ATOM_BLAST) from EFX_RECIPE[], each of
 *    which spawns trunc(particles_per_tick) INDEPENDENT particles every tick, each
 *    with its own randomised launch angle, speed, life and size, its own gravity and
 *    its own size growth -- and every one of them OUTLIVES the anim that spawned it.
 *    SOURCE_Debris additionally throws solid chunks on ballistic arcs, and each chunk
 *    tows a chain of embers (System_Debris) behind it. That structure is the whole of
 *    what the reference frames show and the whole of what was missing.
 *
 *  UNITS. The cartridge counts WORLD UNITS, 256 to the cell -- the same space its
 *    camera (docs/n64-camera-math.md: cell (cx,cy) sits at (cx*256, 0, cy*256)) and
 *    its terrain vertices (tools/romdump/heightmap_notes.md:12/:69, vtx.x = x*256,
 *    vtx.y = h*4) live in, and the same LEPTONS_PER_CELL cnc_eyes.cpp already uses for
 *    the engine's coordinates. particle_recipes.json's `_meta` string says "cell =
 *    192"; it is WRONG, and nothing but this one divisor ever depended on it.
 *    MODEL_SCALE (1/1024) is the MESH authoring scale and must never appear here.
 *      SOURCE_Debris speed  20..25 u/tick -> 0.078..0.098 cells/tick (1.2..1.5 cells/s)
 *      SOURCE_Explode_L     30.6 + 30.0/tick -> 1.29 cells across after 10 ticks
 *      SOURCE_Smoke_Burn_L  165.5 + 21.0/tick -> 1.63 cells across after 12 ticks
 *      ANIM_BURN_BIG slot 2 dy = 152 -> 0.594 cells above the ground under (x,z)
 *      ANIM_ATOM_BLAST ring |offset| <= 615 -> 2.4 cells radius
 *
 *  THE CLOCK is the engine tick, never the wall clock. efx_step() is called once per
 *    CNC_Advance_Instance from the renderer's deduplicated tick edge; one recipe tick
 *    is one engine tick is 1/15 s. Proven on SCG01EC: an anim's `stage=` advances +1
 *    per engine tick, so the recipes' fire_stage compares directly against it with no
 *    rescaling; and the reference footage's ember trails put one ember every
 *    0.084..0.102 cells, which is SOURCE_Debris's own 20..25 u/tick to within
 *    measurement error. There is no scale factor anywhere in here.
 *
 *  DETERMINISM (load-bearing -- gate G4 compares digests across runs). Every random
 *    draw comes from efx_hash(key, bornFrame, slot/tick, ordinal), a pure function of
 *    engine state:
 *        key       = (AnimType << 16) | the anim's heap id
 *        bornFrame = the engine frame on which that anim was first seen
 *        slot/tick = the recipe slot index and the tick within its burst
 *        ordinal   = the particle's index inside this emission
 *    Nothing is carried between frames, nothing is drawn from a wall clock, and no
 *    accumulating global whose order depends on frame timing takes part. A paused
 *    frame, a re-dump or a second --shot pass therefore cannot perturb one particle,
 *    and two runs of the same input log are identical particle for particle. The pool
 *    is only ever appended to in g_efxAnims order (the brain's own heap walk order)
 *    and evicted oldest-first, both deterministic.
 * ================================================================================== */

/* One cell, in the cartridge's world units. See the units note above. */
static const float EFX_U = 1.0f / 256.0f;

/* ---- THE EFFECT SIZE DIALS -------------------------------------------------------
   OURS, not the cartridge's, and they default to 1.0 = exactly what the ROM says.

   Both numbers below were checked against the ROM before this dial was added, because
   a knob over a decode error is just a bug with a nicer interface:

     SPRITES.  The quad path (RAM 0x80050298) builds each corner as
     `centre + f20 * axis`, and f20 is `lwc1 f20, 0x28(s1)` -- the particle's own size
     field, loaded DIRECTLY with no multiply. So `size` IS the half-extent and there is
     no 0.5 to apply. (An earlier pass had one, which drew every sprite at half its
     linear size and a quarter of its area; removing it was correct.)

     CHUNKS.  Birth scale is 0.25 and 1024 mesh units x 0.25 = 256 leptons = one cell,
     so 0.25 corresponds exactly to the renderer's MODEL_SCALE of 1/1024: a chunk is
     born at its authored size. The -0.005/tick shrink is the console's own
     (visual +0x2C), reaching zero at tick 50 against a 40..50 tick life.

   Both still read as smaller than the console. Since chunks are MESHES and
   sprites are BILLBOARDS, no single shared defect explains both, and the honest
   position is that something upstream of the arithmetic differs (candidates not yet
   eliminated: the console's billboard axes may not be unit vectors, and the recipe
   source records themselves are a transcription). So these are art dials set
   by eye, exactly as --shadowscale was, and the number they land on is evidence for
   whoever chases the real cause. */
/* THREE groups, because they are three different things on screen and they are judged
   them separately. Split by PARTICLE SYSTEM, which is the cartridge's own grouping
   (EFX_SYS, decoded from the ROM) rather than a category invented here:

     BLAST   systems 0,1,4,7 -- GLOW, FIREBALL, SHOCK, IONSPARK.  The bright flash:
                                Explode_S/M/L, Sparks, Dirt, muzzle glows.
     TRAIL   the EMBER TRAILS: the orange dotted arcs that stream behind each flying
                                chunk and stay drawn on the air after it has gone.
                                These are what is meant by "trails" -- the report pointed at
                                a screenshot of exactly these arcs. They are born in
                                the chunk integrator, NOT from a recipe source, which
                                is why an earlier version of this dial keyed on
                                particle system could not touch them at all: pressing
                                it moved Fire_S, a fireball sprite, instead.
     SMOKE   systems 5,6,9   -- FLAME, SMOKE, FLTHROW: the fire and smoke that hang
                                in the air afterwards.
     CHUNK   the ballistic debris MESHES (they live in g_efxChunk).

   All three default to 1.0 = exactly what the ROM says. See the note above about why
   these are dials and not a fix. */
extern float g_efxBlastScale;
/* 4.0, NOT 1.0, and this is the one dial that does not default to the cartridge's
   own value. Set it by eye against the console: at the ROM's
   size the ember arcs behind flying debris read far too thin next to the real thing.
   Everything else here stays at 1.0 = exactly what the ROM says, so this is a single
   deliberate art decision rather than a general fudge -- and it is only the EMBER
   size. The explosion sprite that goes off alongside the trails is untouched, which
   is the deliberate choice here. --trailscale 1 restores the cartridge. */
extern float g_efxTrailScale;   /* the ember arcs; applied at ember birth */
extern float g_efxSmokeScale;
extern float g_efxChunkScale;

/* Which dial a RECIPE-SPAWNED sprite's system belongs to. The ember trails are not
   here: they have no recipe source of their own, and are scaled where they are born
   (see THE TRAIL in the chunk integrator). System 8 is the ember ART, used by the
   trail, so it follows the trail dial for consistency if a recipe ever spawns it. */
static float efx_sprite_scale_for_sys(unsigned sys)
{
    switch (sys) {
        case 0: case 1: case 4: case 7: return g_efxBlastScale;
        case 8:                         return g_efxTrailScale;
        default:                        return g_efxSmokeScale;
    }
}

/* How far a bullet floats above the ground, in cells. The cartridge adds NO constant:
   its bullet draw (RAM 0x801D6418) hands the draw interpreter a lift of 1.5 x the
   engine's own altitude and nothing else, the interpreter's lift arm (RAM 0x8004C41C,
   ROM 0x4D01C) adds exactly that, and the per-model offset record for bullet type ids
   0x52..0x57 reads (0,0,0) at ROM 0x99AC0..0x99B10. The mesh's own vertices (y 30..53
   mesh units = 0.029..0.052 cells) are the whole lift a rocket gets on hardware, and
   the cartridge's answer to z-fighting is a per-class depth-range bias (table ROM
   0x1B6760, mode 7 = near +200 / far +1800), not geometry.
   The 1.5 factor is NOT carried here: the bullet pass below lifts by altitude / 256,
   one cell per 256 leptons of altitude, and the unit the console's lift arm works in
   has not been read, so whether an arcing round (the grenade, artillery) should ride
   half as high again is unmeasured. A flat-firing round has altitude 0 either way.
   If a slope ever clips a bullet, raise this to 0.05f and record the residue as a
   known gap. Do not grow it silently: the whole point is that the rocket and its
   own smoke trail must occupy the same place on screen. */
static const float EFX_BULLET_LIFT = 0.0f;

/* A bullet's height above the ground under it, in cells: the constant above plus the
   engine's altitude at 256 leptons to the cell. One function because the bullet pass
   draws with it and the efxdump readout projects with it, and the two must agree. */
static float efx_bullet_lift(const EfxBullet& b)
{
    return EFX_BULLET_LIFT + (float)b.alt / 256.0f;
}

/* Pool sizes, and why these numbers. MEASURED, not guessed: a 900-tick run of the
   SCG01EC skirmish (two burning wrecks plus a running firefight) peaked at 979 live
   sprites and 34 live chunks, and evicted 249 sprites against a 1024 cap. So 1024 was
   too small for an ordinary skirmish, never mind a base assault; 2048 clears the
   measured peak with room for a second front.
   WHAT FILLS IT: chunk-trail embers. Each chunk emits one ember per tick for its
   40 +- 10 tick life, so twenty chunks in the air is eight hundred embers on their own.
   FILL, which is the limit that matters on a Voodoo2: an ember is 0.045 x 0.09 cells,
   about 4 x 7 px at 640x480, so 1800 of them cost ~50 kpix; the expensive quads are
   the few dozen large ones (a spent Explode_L reaches 1.3 cells, ~108 px, 12 kpix
   each) for another ~90 kpix. About 140 kpix of blended fill per frame, 4.2 Mpix/s at
   30 Hz, against a Voodoo2's ~90 Mpix/s -- roughly 5%, and comfortably clear.
   CPU is the tighter budget: 2048 quads is 8192 vertices of immediate mode. Batching
   by (system, frame) keeps it to ~20 texture binds and ~10 blend changes for the whole
   frame; DO NOT let anyone "simplify" the draw into one loop per particle, or the
   Win98 port will crawl.
   DEGRADE: at the cap we evict the OLDEST SPRITES, never a chunk (the chunks are the
   silhouette in question), in one block of EFX_EVICT_BLOCK so the eviction
   memmove is amortised instead of running on every single push; and we print EFXCAP|
   so truncation is visible to the harness instead of being guessed at. */
#ifndef EFX_MAX_PART
#define EFX_MAX_PART  2048
#endif
#ifndef EFX_MAX_CHUNK
#define EFX_MAX_CHUNK   96
#endif
#define EFX_EVICT_BLOCK 64

/* 16 of the 66 cartridge anims have an entirely empty recipe (see efx_recipes.h).
   The console spawns NOTHING for those: the spawn wrapper skips a zero source_id
   (RAM 0x801FC884) and carries no fallback. We honour that, which means ANIM_FBALL1
   (the death explosion of the LST, harvester, MCV and gunboat -- udata.cpp:426/588/
   641/963), ANIM_SMOKE_M and ANIM_MUZZLE_FLASH draw nothing at all. That is
   data-backed and it WILL read as a regression to anyone expecting the old
   billboard, so it is reported as `empty-by-design` in efxdump.

   DEFAULTED TO 1 (keep the billboard) ON PURPOSE, and the reasoning is worth
   keeping because the evidence CONTRADICTS ITSELF. Two facts cannot both be
   right: the recipe table really is empty for FBALL1, and a harvester blowing up
   in silence with no visible effect is not what the cartridge does. The decode
   notes resolve it with "for an empty recipe the anim's own billboard art is the
   whole effect" -- but this module's own header establishes that the cartridge
   file system contains NO effect sprites, so that resolution cannot be right
   either. Something else draws those, and it has not been found yet.
   Until it is, drawing the cartridge's own particle texture (efx.pack, from the
   resident segment -- not invented art) is the honest choice: a real explosion
   we cannot yet source exactly beats an invisible one we can defend on a
   technicality. MUZZLE_FLASH stays invisible regardless: that one was settled
   independently and matches the console. Recorded as a known gap.
   Set to 0 to see the strict data-only reading. */
/* EFX_EMPTY_PROC: draw a procedural billboard for an anim whose cartridge recipe is
   empty. DEFAULTS TO 0 NOW, and the reasoning that used to keep it at 1 is gone.

   It was 1 because the evidence looked self-contradictory: the recipe table really is
   empty for ANIM_FBALL1, ANIM_SMOKE_M and ANIM_MUZZLE_FLASH, and "a harvester blows up
   with no visible effect" is plainly not what the console does. Wave 5 removed the
   contradiction. The console NEVER SPAWNS ANIM_FBALL1: it replaced the building-death
   call with ANIM_FRAG3 (ROM 0x404B0) and the aircraft one with ANIM_FRAG2 (ROM 0x183DB8),
   and this module now substitutes exactly that. So the explosion is drawn, by the right
   recipe, and the only thing this flag still did was paint the OTHER two.

   That was visible and wrong: SMOKE_M drew a hard-edged 0.40-cell smoke quad next to
   every explosion -- the translucent grey rectangle in the screenshots -- while
   it was recorded in as many words that SMOKE_M "stays deliberately silent". The
   code and the register disagreed, and the register was right.

   Set to 1 to see the old behaviour. */
#ifndef EFX_EMPTY_PROC
#define EFX_EMPTY_PROC 0
#endif

/* The ten particle systems (gGameParticleSystems, BSS 0x800EC1B0; names from the ROM's
   own registry at ROM 0xA2BD4), bound to the sequences bake_efx.py pulled out of the
   resident segment.

   THE BLEND MODE IS READ OFF THE REFERENCE PIXELS, NOT OUT OF CODE. The ROM's answer
   is the system-init argument the JSON records as `mode`/`draw_type`, and the blender
   it selects lives in the G_SETOTHERMODE_L at RAM 0x8004F6FC that nobody has decoded.
   Every system that could be OBSERVED turned out to be ORDINARY ALPHA, and three
   independent things say so:
     - Burn_Smoke's art DARKENS TO BLACK across its six frames. Additive would erase it
       entirely; alpha gives the grey-to-dark smoke of p077/p080.
     - Debris's embers are SOLID burnt-orange dots over PALE SAND in p084 -- a
       brightening blend cannot draw a dark dot on a light background.
     - Intensity's art is a plain white blob, and every source using it carries a TINT
       the ROM stored separately (Sam_x/Gun_x grey 150,150,150; Sparks pale blue at
       alpha 78; Dirt orange-red). Additively those tints collapse into the same pale
       wash; rendered that way the FRAG1 smoke turned the grass under it bright pale
       green where the console shows grey smoke sitting ON the grass.
     - FireBall and Burn_Fire were tried BOTH ways against c078 (the
       A/B was rendered and compared by eye). Additive stacks seven coincident
       Explode_L quads at their stored alpha 209 into a saturated white cut-out; alpha
       gives the orange-gold glow the console shows. Alpha wins on the pixels.
   The stored per-template alphas are themselves the argument: 78 for Sparks, 136 for
   Burn_Fire, 140/182 for the smokes, 164 for Shock, 209 for the explosions. That is a
   translucency ladder, which is meaningful under an alpha blender and very nearly
   invisible under an additive one.
   Shock, Ion_Spark and FlameThrower have NOT been seen on screen (no ion
   cannon, no flamethrower unit in the test scenario), so they follow the others by
   consistency rather than by evidence. The flag is kept per system so any one of them
   is a one-character change if the ROM later disagrees.

   Systems 2 and 3 own no texture of their own: they are the explosion systems, whose
   chunks the cartridge draws as little 3D meshes (display lists at RAM 0x80193080..,
   tables ROM 0xA2BA0/0xA2BBC) that are decoded but not baked. We
   draw those chunks with System_Debris's own ember sprite instead, tinted by the chunk
   visual's two variant colours. Real cartridge art, wrong primitive. */
struct EfxSystem { const char* seq; unsigned char additive; };
extern const EfxSystem EFX_SYS[10];

unsigned efx_hash(unsigned a, unsigned b, unsigned c, unsigned d);

/* The console draws rand8/256 (particle_recipes_notes.md line 46, RAM 0x8004F0F8):
   EIGHT bits, not twenty-four. Match it, so the quantisation of every speed, life,
   size and angle is the cartridge's own rather than a finer one of our invention. */
static float efx_r8(unsigned h) { return (float)(h & 0xFFu) / 256.0f; }

/* ------------------------------------------------------------------------- the pool */
struct EfxPart {
    float x, y, z;            /* position, CELLS                                     */
    float vx, vy, vz;         /* velocity, cells per engine tick                     */
    /* ALL THREE ACCELERATION COMPONENTS, not just the vertical one. The recipe table's
       visual sub-record is read for its y acceleration and for a damping term, and two
       further floats in it are still unnamed, so ay was all this struct ever carried. The cartridge's
       PER-BUILDING emitter templates store the full vector at +0x1C..+0x24, and 19 of the
       25 damaged-building nodes lean on it -- 17 of them with the same accel z of -0.1,
       the tip that carries a damage plume off the vertical as it climbs. A pool that held
       only ay could not run those chains without throwing away two thirds of their
       acceleration, which is why the damage smoke sat decoded and unwired. */
    float ax, ay, az;         /* acceleration, cells/tick^2 (template +0x1C..+0x24)  */
    float hw, grow;           /* HALF-width in cells, and its growth per tick        */
    float sx, sy, sz;         /* where it was born, for the "did it move" witness    */
    unsigned char arate;      /* visual +0x31: the ALPHA RAMP SLOPE, not a frame rate */
    short life, age;          /* ticks                                               */
    unsigned char sys;        /* index into EFX_SYS                                  */
    unsigned char r, g, b, a; /* the source's visual colour                          */
    unsigned int  seed;       /* chunks only: seeds their trail                       */
    /* CHUNKS ONLY, and only meaningful for a particle in g_efxChunk.
       mesh 0..6 picks one of the seven display lists of its family; family 0 is
       VehicleDamage (SOURCE_Debris) and 1 is StructureDamage (SOURCE_Debris2). scale is
       the console's own live size: it starts at the source record's 0.25 -- which is
       exactly the renderer's MODEL_SCALE -- and SHRINKS by 0.005 a tick (visual +0x2C),
       reaching zero at tick 50 against a 40..50 tick life. house 1 binds the GDI texture
       variant. */
    unsigned char mesh, family, house;
    float scale;
    /* ENHANCED ONLY: 1 + the efx_enhanced.h source-sheet row this particle wears, set at
       birth while Enhanced effects are on; 0 = its system's sheet. The draw honours it
       only while they are still on. */
    unsigned char sheet;
    /* ENHANCED ONLY: 1 = lies flat on the ground (a shockwave ring) instead of facing the
       camera. Only the extra emitters of efx_enhanced.h set it. */
    unsigned char flat;
    /* ENHANCED ONLY: 1 = skips off the ground instead of sinking through it (a remastered
       building's sparks, which fall). Only ebld_mod.h's emitters set it, so every other
       particle integrates exactly as it did. */
    unsigned char bounce = 0;
    bool muzzleFlash = false;
    bool explosionBloom = false; /* retained from the spawning anim, independent of heap reuse */
    /* A CHUNK TRAIL'S EMBER: the step back to where its chunk was one tick before, which
       is where the ember before it lies (cells). Set at the ember's birth in the chunk
       integrator and nowhere else, 0 on every other particle; only the Enhanced draw reads
       it (efx_streak_batched), so the simulation and Classic's draw do not change. */
    float tx = 0.0f, ty = 0.0f, tz = 0.0f;
};

/* The two pools. WHICH ONE a particle is in is the only thing that says whether it is a
   sprite or a debris mesh -- there is deliberately no marker byte for it any more. There
   was one, a sys value of 9 stamped onto every chunk, and 9 is also a real particle
   system (FLTHROW, the flamethrower's), so every flame sprite the engine raised was
   mistaken for a chunk and dropped. See efx_draw_particles. */
extern EfxPart g_efxPart[EFX_MAX_PART];        /* sprites: puffs, flames, embers */
extern EfxPart g_efxChunk[EFX_MAX_CHUNK];      /* ballistic debris chunks        */
extern int  g_efxNPart, g_efxNChunk;
extern long g_efxPartSpawned, g_efxChunkSpawned;
extern long g_efxEvicted, g_efxChunkDropped;
extern float g_efxMaxMove;              /* furthest any particle has travelled */
extern std::map<std::string, long> g_efxRecipeParts, g_efxRecipeChunks;
extern std::map<std::string, std::string> g_efxRecipeName;  /* art name -> ANIM_* recipe */
extern std::map<std::string, int>  g_efxEmpty;  /* anims whose recipe is empty by design */
extern std::map<std::string, int>  g_efxNoRecipe;/* anims with no cartridge counterpart  */

/* ---- THE TUNING RANGE (--efxloop) -------------------------------------------------
   Sets off an explosion near the camera every N ticks, for ever, so the effect dials
   can be judged on a moving picture rather than one lucky frame. It exists because the
   dials only take effect on the NEXT spawn -- a particle's half-extent is fixed at
   birth on the console too -- so without a steady supply of fresh explosions, pressing
   a key appears to do nothing at all.

   The anim it injects is a REAL one: the same EfxAnim record the brain's EFX|ANIM line
   would produce, pushed into the same list and fired through the same recipe. Nothing
   about the particle path is special-cased, which is the point: what is being tuned is
   what will ship. Injected anims use NEGATIVE ids so they cannot collide with an engine
   heap id, and are cleared with the pool.

   TEST-ONLY. Off unless --efxloop is passed. */
extern int  g_efxLoop;                 /* ticks between explosions; 0 = off       */
/* ANIM_FRAG1 (engine AnimType 2). Chosen because its recipe is the only shape that
   exercises ALL THREE dials at once -- Debris(sys 2) = CHUNK, Fire_S(sys 5) = TRAIL,
   Sam_S(sys 0) and Explode_L(sys 1) = BLAST. ART_EXP1, the obvious first guess, has
   only blast sources, so two of the three keys appeared dead against it: measured,
   401 pixels moved for blast and exactly 0 for trail and debris. */
extern int  g_efxLoopType;
extern int  g_efxLoopNext;
extern int  g_efxLoopId;
extern float g_efxLoopCX, g_efxLoopCZ;   /* set from the camera */

void efx_loop_spawn(int frame);

/* ---- THE CANNON MUZZLE FLASH -- AUTHORED BY US, NOT DECODED -----------------------
   THE CARTRIDGE DRAWS NO CANNON FLASH. That is not a gap in our decode, it is the
   cartridge's authoring: LTNK(75mm), MTNK(105mm), HTNK(120mm), ARTY(155mm) and the GUN
   turret all name ANIM_MUZZLE_FLASH in the console's own weapon table, and recipe 27
   MUZZLE_FLASH has nslot == 0 -- an empty recipe that draws nothing at all. Sixteen of
   the sixty-six are empty like that, by design. Chain-gun vehicles (Jeep, Buggy, APC,
   Guard Tower) are unaffected: they name ANIM_GUN_N, which the cartridge rotates by
   firing octant into recipes 43..50, and those already work.

   a flash is drawn anyway, "similar to the DOS version", so this is
   a DELIBERATE DEPARTURE from the console and is kept OUT of efx_recipes.h -- that file
   is generated from the ROM and every number in it is the cartridge's own. Mixing an
   invented record into it would destroy exactly the property that makes it worth
   having. It lives here instead, clearly labelled, and --nocannonflash restores the
   console's silence.

   The values are the cartridge's own Gun_N muzzle glow (source 9: system 0 GLOW, the
   same art the chain guns flash with) with two changes, both because a tank cannon is a
   bigger gun than a minigun: size 30.6 -> 46.0, and a 2-tick burst kept so it is a
   FLASH and not a stream. Everything else -- speed, life, cone, colour, alpha ramp --
   is copied unchanged from the source the console really does use, so it sits in the
   same visual family as the flashes around it rather than looking like a different
   game's effect. */
extern bool g_cannonFlash;
static const EfxSourceRec EFX_CANNON_FLASH = {
    "CannonFlash_OURS", 0, 1,
    6.000000f, 0.800000f, 2,          /* ppt, mult, burst  -- Gun_N's                */
    5.000000f, 4.000000f, 10, 5,      /* spd, spdR, life, lifeR -- Gun_N's           */
    46.000000f, 0.000000f,            /* size: OURS, Gun_N's 30.6 scaled for a cannon */
    -1.000000f, 0.000000f, -0.500000f, 0.500000f,   /* cone -- Gun_N's               */
    0.400000f, 0.000000f,             /* yacc, grow -- Gun_N's                       */
    255, 150, 150, 150, 0x10          /* a,r,g,b, arate -- Gun_N's                   */
};

/* Whether the pool has a clock. efx_step() is called from cnc_eyes.cpp's deduplicated
   engine-tick edge; if that call is absent the pool never runs and efx_draw falls back
   to the old one-billboard-per-anim path, so this header is safe to land on its own. */
extern bool g_efxPoolLive;
extern int  g_efxStepFrame;

/* Which anims are already alive, so a recipe slot fires once per (anim, stage). Keyed
   on (type<<16)|heapId because the engine reuses anim heap ids constantly (a missile's
   ANIM_SMOKE_PUFF trail markers cycle through id 0 every tick). A stage that does NOT
   strictly advance means the slot was reused by a new anim, which restarts bornFrame
   and therefore gives the new anim its own particles. */
struct EfxLiveAnim { int bornFrame, lastStage; };
extern std::map<int, EfxLiveAnim> g_efxAnimLive;

/* ---------------------------------------------------- THE ART-LESS ANIM'S OWN CLOCK
   20 Aug: "Flame Trooper still looks like it doesnt have any fire effect when
   shooting. I CAN see a small little orange particle, but not a true fire effect."
   That was literally what the code produced: ONE particle per shot where the cartridge
   emits one per anim STAGE.

   The chain. ANIM_FLAME_* is art-less in our data, so AnimTypeClass::Stages resolves
   through Get_Build_Frame_Count(NULL) to 0, AnimClass ends after its first logic pass,
   and OpenCNC3D_Stage() never leaves 0. The renderer therefore sees each FLAME anim in
   exactly ONE dump (measured: 17 FLAME anims in SCG36EA over 449 ticks produced
   `EFXSPAWN|FLAME-SE|particles=14` against `EFXSEEN|FLAME-SE|14`, one particle each),
   fires its one continuous slot once, and that slot's ppt of 1.0715 truncates to 1.

   The cartridge's own number is Biggest, which the brain already exports: the
   AnimTypeClass for ANIM_FLAME_N is constructed at RAM 0x801884B0 with 9 stored at
   object+0x28 (ROM 0x18872C), and 9 is exactly the Biggest the 1995 adata.cpp gives
   FlameN, whose Delay is 1. Ten stages, one particle each, ten particles per shot.

   So such an anim gets a clock of its own here: the renderer keeps it alive after the
   engine has dropped it and feeds efx_fire_slot a SYNTHETIC stage of (frame - bornFrame)
   for biggest+1 ticks. Both terms are engine ticks and never a wall clock, so two runs
   of one script still produce identical particles (G4).

   THE SCOPE IS NARROWER THAN "art-less", and measurement is why. `stages == 0` is not
   the flamethrower's signature: FRAG3, PIFF, PIFFPIFF, VEH-HIT2, VEH-HIT3, ART-EXP1 and
   SMOKE_M all report Stages 0 as well. Two separate cuts are needed.

     1. Some of them ADVANCE anyway -- measured `EFXDUMP|ANIM|FRAG3|...|stage=22/0`, an
        anim whose stage reached 22 with Stages 0. The engine is driving those and the
        normal path is already right, so the clock disarms the moment a key is seen above
        stage 0.
     2. Of the ones that really do live one tick at stage 0, only a CONTINUOUS source
        (burst == 0) is silenced by it. A continuous source has no clock but the stage:
        the ROM's wrapper re-arms it every stage, which is the whole of its emission, so a
        stage that never advances cuts it to one particle -- the bug. A burst source
        already emits on the stage it arms; whether its REMAINING burst ticks run on the
        anim's stage or on the particle system's own action clock (RAM 0x8004F3F8) is not
        settled by anything anyone has disassembled. Firing them here measured PIFF 294 ->
        482, VEH-HIT3 216 -> 588 and ART-EXP1 9 -> 16 particles on one 449-tick run: a
        visible change to every bullet impact in the game, off an assumption, for a bug
        nobody reported. It is recorded as a known gap instead, with those numbers.

   So: continuous slots only, and only on an anim the engine drops at stage 0. On
   SCG36EA that is every FLAME-* and nothing else -- verified by diffing the whole
   EFXSPAWN table before and after. */
struct EfxGhost {
    EfxAnim an;        /* the last engine sighting: position, name, type, chunkHouse */
    int key;           /* the (type<<16)|id anim key, for the particle hash          */
    int recipe;        /* EFX_RECIPE index, resolved once at registration            */
    int bornFrame;     /* engine tick of that sighting; synthetic stage counts from it */
    int biggest;       /* last synthetic stage that still emits                       */
};
/* KEYED ON THE ANIM KEY AND THE FIRER, not on the anim key alone, and that second half
   is measured rather than defensive. g_efxAnimLive's (type<<16)|heapId is not unique over
   TIME, only within one dump, and a ghost by definition outlives its dump. Walking ticks
   435..465 of SCG36EA: one flamethrower anim at frame 440, `id=0 attref=7`, cell 10.8;
   another at frame 443, `id=0 attref=3`, cell 14.2 -- a second trooper, three cells away,
   in the same anim heap slot. On the anim key alone the second shot overwrote the first
   and cut it from ten particles to three. attref is the firing object's own heap slot, so
   the two are told apart and each gets its whole tongue; a genuine re-sighting of the same
   anim, or the same trooper firing again, still lands on the same entry and re-arms it. */
extern std::map<std::pair<int, int>, EfxGhost> g_efxGhost;

/* (anim id, clip-frame bucket) pairs the nuke draw has already reported; see
   efx_draw_nuke_meshes for why the line is emitted from the draw. Cleared with the rest
   of the effects state so a second mission starts silent. */
extern std::set<std::pair<int, int> > g_efxNukeSaid;
/* the same, for the ion cannon's snapshot index */
extern std::set<std::pair<int, int> > g_efxIonSaid;

/* ANIM HEAP IDS ARE RECYCLED WITHIN A MISSION, which this file already says twice --
   g_efxAnimLive above, and g_efxGhost, which adds attref for exactly this reason. Keying
   the two "already reported" sets on the id alone meant a SECOND strike that landed in
   the same heap slot inherited the first one's entries and printed nothing at all.
   Measured: two nuclear strikes one mission, 20 EFXNUKE lines, every one of them from the
   first strike and zero from the second, which detonated and drew perfectly normally.
   A gate asserting a later strike drew would read zero on a working build.

   attref cannot be the discriminator here the way it is for the ghosts: a superweapon
   anim has no firing object and reports attref=-1. What it does have is a stage that only
   ever ADVANCES within one anim, so a stage that goes backwards on a known id is a new
   anim in a reused slot -- the same rule g_efxAnimLive uses. That bumps a generation
   counter which joins the key. */
extern std::map<int, std::pair<int, int> > g_efxFxGen;   /* id -> (last stage, generation) */

int efx_fx_gen(int id, int stage);

/* A slot the ghost clock is allowed to fire: a real source whose burst window is 0, the
   table's own marker for "continuous, re-armed every stage" (efx_recipes.h's EfxSourceRec
   comment on +0x18). Every FLAME-* slot is one of these; Gun_* and Dirt are not. */
static bool efx_slot_continuous(const EfxSlot& sl)
{
    return sl.src != 0 && EFX_SRC[sl.src].burst == 0;
}

static bool efx_recipe_continuous(const EfxRecipe& rec)
{
    for (int i = 0; i < (int)rec.nslot; i++)
        if (efx_slot_continuous(rec.slot[i]))
            return true;
    return false;
}

/* Lingering emitters (see efx_linger_step), declared here because the pool clears them. */
struct EfxLinger { int extra, slot; unsigned key; int born, start; float x, y, z; std::string anim; };
extern std::vector<EfxLinger> g_efxLinger;
/* (anim key, emitter) pairs with a linger running, so an anim sighted again at stage 0
   (which re-dates it) does not arm a second copy; freed when that linger ends. */
extern std::set<std::pair<unsigned, int> > g_efxLingerArmed;

void efx_pool_clear(void);

void efx_push(const EfxPart& p);

void efx_emit(const EfxSourceRec& s, float ex, float ey, float ez,
                     int n, unsigned key, int bornFrame, int slot, int k,
                     unsigned char flat = 0, int sheet = -1, bool explosionBloom = false, bool muzzleFlash = false);

void efx_emit_chunks(const EfxSourceRec& s, float ex, float ey, float ez,
                            int n, unsigned key, int bornFrame, int slot, int k,
                            int ownerHouse);

void efx_fire_slot(const EfxAnim& an, const EfxSlot& sl, int slotIdx,
                          unsigned key, int bornFrame, const char* rname,
                          const float* base = NULL);

/* ENHANCED MODE'S EXTRA EMITTERS for one recipe (efx_enhanced.h), fired beside the
   cartridge's own while Enhanced effects are on. The same burst arithmetic as
   efx_fire_slot, and the same hash: the slot index runs on past the recipe's own
   (`first`), so an extra never shares a draw with a cartridge slot and the cartridge's
   particles are exactly what they are without it. The base is the ground under the anim,
   unless the caller has a better one (the cannon flash's muzzle). A facing is read off
   the recipe name's last part (GUN_NE), for `ahead`. */
/* LINGERING EMITTERS: an extra emitter with a `hold` keeps firing on its own clock after
   it arms, whether or not the engine's anim is still alive, so a building's smoke and
   embers can outlast its explosion by many seconds. Armed once per (anim, born frame,
   emitter), fired from efx_step, and gone with the pool. Every draw is still the same
   pure hash of (anim key, born frame, slot, tick since arming). */
/* (declared with the pool, which clears them) */

/* Particles Enhanced mode's extra emitters have spawned this mission, on their own
   clock or the anim's. The cartridge's recipes never add to it, so it stays 0 for as long
   as Enhanced effects are off. For efxdump. */
extern long g_efxExtraParts;

bool efx_enh_replaces(const char* rname);

void efx_linger_step(int frame);

/* NO EMBERS IN A BUILDING'S EXPLOSION. The lab's FRAG3 rows (and every remastered
   building's baked explosion recipe, ebld_mod.h) scatter BldgEmber_ENH coals that glow on
   the ground for ten to fifteen seconds; they are not fired. The source itself stays: a
   damaged building's own burning embers wear its sheet. Skipped where they would fire, so
   every other row keeps its slot and its particles their hashes. */
static bool efx_explosion_ember(const char* source, const char* sheet)
{
    return (source && !strcmp(source, "BldgEmber_ENH")) || (sheet && !strcmp(sheet, "COAL"));
}

void efx_fire_extras(const EfxAnim& an, const char* rname, int first,
                            unsigned key, int bornFrame, const float* base);

bool efx_proc_fallback(const EfxAnim& a);

void efx_integrate_once(void);

/* THE TICK. Call exactly once per engine tick, from the renderer's deduplicated
   tick edge, AFTER the EFX| lines have been parsed. Everything about the pool --
   spawning and integrating both -- happens here and nowhere else; the draw is pure.

   Self-deduplicating on the frame number as well, so a stray second call on the same
   engine frame cannot double-step the pool. dt is clamped to 4 ticks so that a long
   stall (a movie, a pause dialog, a mission change) cannot make the pool catch up
   over hundreds of ticks inside one frame. */
/* Set by the host. Returns true for an anim the host draws itself. */
extern bool (*g_efxClaim)(const EfxAnim& an, int frame);
/* Set by the host: particles of its own to emit on this tick, after every anim's recipe
   has fired and before the pool integrates, so what it emits takes the tick's step exactly
   as a recipe's particles do (a remastered building's explosion, ebld_mod.h). */
extern void (*g_efxBeforeIntegrate)(int frame);
/* Set by the host. True for a live anim the host already took, so parts drawn straight
   from the anim list (the nuke's mushroom) stand down too. */
extern bool (*g_efxIsClaimed)(const EfxAnim& an);
/* Set by the host: the recipe an anim fires under Enhanced, given the one its type names
   (Red Alert's atom bomb fires a recipe of its own, ra3d_atom_mod.h). NULL, or the name
   handed back, is the type's own recipe. */
extern const char* (*g_efxRecipeOf)(const EfxAnim& an, const char* rname);
static const char* efx_recipe_of(const EfxAnim& an, const char* rname)
{
    return g_efxRecipeOf ? g_efxRecipeOf(an, rname) : rname;
}
/* Set by the host. True for a live anim whose meshes the host draws itself, so the nuke's
   mushroom stands down for it (Red Alert's atom bomb, ra3d_atom_mod.h). */
extern bool (*g_efxOwnMeshes)(const EfxAnim& an);
/* Set by the host: meshes of its own drawn with the effects, phase 0 before the particles
   and phase 1 after them, in the state efx_draw leaves (each draw sets and restores its
   own). Called even on a frame with nothing else to draw, since the host's meshes may
   outlive every anim and particle. */
extern void (*g_efxHostMeshes)(int phase);

void efx_step(int frame);

/* ------------------------------------------------------------------------- drawing */

void efx_quad(const float* R, const float* U,
                     float x, float y, float z, float hw, float hh,
                     float r, float g, float b, float a);

void efx_quad_tex(const EfxSeq* s, int frame, const float* R, const float* U,
                         float x, float y, float z, float hw, float hh, float alpha);

void efx_particle_colour(const EfxPart& p,float alpha,bool bloomMask);

void efx_quad_batched(const EfxPart& p, const float* R, const float* U,
                             float u1, float v1, float alpha, bool bloomMask = false);

/* THE EMBER TRAIL AS A STREAK (Enhanced only). A debris chunk drops one ember a tick
   where it is and flies about 0.09 of a cell a tick, while the ember's speck is about
   0.07 across, so drawn as squares (the cartridge's way, which Classic keeps) the trail
   is a dotted chain of orange specks at the game camera. Enhanced draws each trail ember
   as a streak instead: from where it lies back along its tail to the ember before it, as
   wide as the square would be, overlapping its neighbours by EFX_STREAK_CAP of its half
   width at each end, and wearing one row of its frame across it (EFX_STREAK_ROW of the
   way down the used rows: the speck's widest), so the trail reads as one line that cools
   along its length, each link still through the strip's frames and the alpha law. The
   same embers, colours, speed and length. The remaster lab draws them the same way
   (TRAIL_STREAK in tools/art/remaster/viewer/index.html).
   Returns false, drawing nothing, for a link too short to see along (a chunk at rest):
   the caller draws the square. Fixed function, four vertices like any other particle:
   Tier 1 draws it as it stands. */
static const float EFX_STREAK_CAP = 0.4f, EFX_STREAK_ROW = 0.47f, EFX_STREAK_MIN = 0.2f;
bool efx_streak_batched(const EfxPart& p, const float* R, const float* U,
                               float u1, float v1, float alpha, bool bloomMask = false);

/* Scratch for the bucket sort. Static so the pass allocates nothing per frame. */
extern short g_efxOrder[EFX_MAX_PART + EFX_MAX_CHUNK];
extern short g_efxBKey[EFX_MAX_PART + EFX_MAX_CHUNK];
/* Ten systems, then one slot per Enhanced source sheet (efx_enhanced.h), each of 16
   frames. A sequence of more than 16 frames is drawn at its first 16: the frame is
   clamped to 15 where the key is built, not only in the draw loop, because a key past a
   slot's 16 lands in the NEXT slot's buckets, or past the end of the array. */
#define EFX_NSLOT (10 + EFX_ENH_NSRCSHEET)
#define EFX_NBUCKET (EFX_NSLOT * 16)
static const EfxSeq* efx_slot_seq(int slot)
{
    return slot < 10 ? efx_seq(EFX_SYS[slot].seq) : efx_seq(EFX_ENH_SRCSHEET[slot - 10].sheet);
}

/* Draw order: the alpha-blended systems first so the additive fire and glow sit on
   top of the smoke, which is what the reference frames show (p080: the chunks and
   their embers read in FRONT of the smoke column, the gold core in front of both). */
static const unsigned char EFX_DRAW_ORDER[10] = { 6, 2, 3, 8, 0, 1, 4, 5, 7, 9 };

extern int g_efxDrawn;             /* particles that survived the cull last frame */
/* Particle draws this mission, per draw slot, split by where the slot's texture came
   from: [1] the remastered pack, [0] the cartridge's. One count per particle per drawn
   frame. This is the renderer's own answer to "which art did the explosions wear", for
   efxdump, and it is taken where the texture is chosen, so it cannot disagree with it. */
extern long g_efxSlotDrawn[EFX_NSLOT][2];

void efx_draw_chunk_meshes(void);

void efx_draw_nuke_meshes(void);

void efx_draw_ion_meshes(void);

/* Effects-only grade. Native meshes opt in for the duration of their effect draw;
   ordinary objects, normals, shadows and terrain never enter this program. */
extern GLuint g_efxGradeProg;
extern bool g_efxGradeTried;
extern bool g_efxMeshGrade;
extern long g_efxGradeDraws;
static void efx_grade_textured(bool textured)
{
    if (g_efxGradeProg) fx_set1i(g_efxGradeProg,"uTextured",textured ? 1 : 0);
}
static void efx_grade_scale(float scale)
{
    if (g_efxGradeProg) fx_set1f(g_efxGradeProg,"uTextureScale",scale);
}
static void efx_grade_alpha(bool useTextureAlpha)
{
    if (g_efxGradeProg) fx_set1i(g_efxGradeProg,"uTextureAlpha",useTextureAlpha ? 1 : 0);
}
void efx_grade_uniforms(GLuint program);
bool efx_grade_begin(bool textured = true);
void efx_host_meshes_draw(int phase);

/* ---- LIT SOFT SMOKE -----------------------------------------------------------------
   The remastered smoke and dust are flat cards: one colour across the whole puff, and a
   hard straight edge wherever a card standing upright cuts into the ground or a wall
   behind it. This block draws those same cards, with the same art, colours, alpha law,
   sizes and order, through a small shader that does two things the fixed-function draw
   cannot.

   SHAPE FROM THE SUN. Each card is shaded as the ball it depicts. A sphere's normal is
   rebuilt from where the fragment lies on the card (the card's right, up and toward-the-
   camera axes are the billboard basis the pass already draws with), and the sun lights
   it through a wrapped diffuse term, so the sun's side of a puff is brighter, the far
   side darker, and light still creeps round the terminator the way it does through a
   scattering medium. The sky's ambient is the floor under it. A second sun, where the
   theater has one, lights the ball the same way, in its share of the direct light.

   SHADOW INSIDE THE PUFF. A ball alone gives every puff the same smooth gradient. The
   art is lumpy, and in real smoke each lump shades the ones behind it. So the fragment
   also compares the smoke a short way across the card toward the sun with the smoke the
   same distance away from it (two taps of the art's own alpha each way) and takes the
   sun by the difference: a lump's sun side, with clear air toward the sun, comes out
   lit, and its lee, with smoke toward the sun, falls into shade. Inside an even patch
   of smoke the two sides match and nothing changes, so this moves light around a puff
   without darkening it overall. The comparison runs across the card, so it is weighted
   by how far across the card the sun lies; with the sun behind the camera the puff
   faces it and no lump hides another.

   THE BRIGHTNESS IS KEPT, NOT RE-DECIDED. The light pass that follows relights every
   pixel of the scene target by the surface behind it, smoke included: smoke over ground
   in a building's shadow already comes out darker, and smoke over sunlit ground already
   carries the sun's level. So this shader does not apply a second absolute light. It
   applies the shading as a RATIO against the mean shading of a puff
   (smoke_lit_reference, worked out on the CPU for the current suns and camera over the
   ball, trimmed by SMOKE_LIT_REF_TRIM), which moves light from the far side and the lee
   of each puff to its sun side and leaves the smoke's tuned average brightness where it
   was. Near-black soot has nothing to move, since a ratio of black is black, and it is
   left black on purpose: lifting the sun's side of a black column to a dark grey was
   tried, and the light pass then printed the shading of the buildings behind the column
   onto it, because it relights a smoke pixel as the surface behind it. Taking the sun's
   shadow at the puff itself, rather than at the ground behind it, would need the same
   change to the light pass, and is not done.

   SOFT AGAINST THE SCENE. Each puff is treated as a ball in depth as well, not as a
   card (smoke_soft scales its depth; at 1 it is round). At every fragment the ball spans a chord along the view; the
   part of that chord in front of the scene is what shows, so alpha is scaled by that
   fraction. Where the card meets the ground the chord is half buried and the puff is
   at half strength, fading smoothly to nothing a chord's depth below it and to full a
   chord's depth above. A flat card instead ends on a straight line there, with the
   lower half of the puff missing. To let the buried half draw, the card's depth (not
   its position on screen) is moved to the front of its ball; the scene's depth is
   copied before the first lit card draws, because the scene target's own depth is
   still attached and a texture bound for reading while it is attached for writing is
   undefined.

   WHICH PARTICLES. Particles standing up in the smoke system (Burn_Smoke, sys 6) and
   on every Enhanced sheet that is smoke (SMOKE, LZSMOKE). The Intensity system's white
   blob (sys 0) carries smoke puffs, sparks and water drops alike, so its particles are
   lit only when their colour is a grey short of white and no flash flag is on them. A
   particle that lies flat on the ground (Red Alert's water foam rings use the LZSMOKE
   sheet) is a decal, not a ball, and keeps the fixed-function draw, as do fire,
   explosions, muzzle flashes, sparks, embers, water and the debris trails: they give
   off light rather than take it, or are not smoke. Fire's
   light reaches the smoke through the light pass, which adds every point light to each
   pixel, smoke included; this shader adds none of its own, or smoke beside a fire
   would be lit twice.

   LINEAR LIGHT. The art and the scene target are display encoded. The shading is done
   on decoded colour (objectDecode, the sRGB transfer function the effects grade already
   compiles in) and encoded back (objectEncode), so the ratio is a ratio of linear light.
   With linear light on (linear_on, fx_post.h) the scene target stays an eight bit,
   display encoded target that the light pass decodes once at its start, so this shader
   draws the same smoke with linear light on or off and needs no switch of its own. The
   pass turns each tuned light factor into radiance with fx_lin_gain, which scales the
   decoded smoke exactly as the factor scaled the encoded smoke before, so the shading
   comes through the relight at the same size below the film curve's shoulder (measured:
   the change this feature makes is 91 to 101 per cent of its size without linear light,
   scene by scene, with the same pixels lit and shaded). If the scene target ever holds
   linear colour, the encode becomes the identity and nothing else changes.

   With smoke_lit at 0, or Enhanced effects off, or no post chain, the pass draws exactly
   what it drew before: none of this code runs and no GL state differs. */
extern GLuint g_smokeLitProg;
extern bool   g_smokeLitTried;
extern GLuint g_smokeLitDepth;
extern int    g_smokeLitDepthW, g_smokeLitDepthH;
extern bool   g_smokeLitReady;   /* this pass: depth copied and frame uniforms set */
extern long   g_smokeLitDrawn;       /* particles drawn lit, all mission, for efxdump */
extern float  g_smokeLitNormal[3];       /* the current normal, restored after the pass */

/* The mission is over: the depth copy, a full window of 24 bit depth, goes back with the
   chain's own targets; the next frame that draws lit smoke makes it again. */
static void smoke_lit_shutdown(void)
{
    if (g_smokeLitDepth) glDeleteTextures(1, &g_smokeLitDepth);
    g_smokeLitDepth = 0;
    g_smokeLitDepthW = g_smokeLitDepthH = 0;
    g_smokeLitReady = false;
}
extern float  g_smokeLitSun[2];          /* the sun across the card: right, up */
extern float  g_smokeLitLast[4];         /* the last pass's sky share, second sun, reference
                                            and self-shadow weight, for efxdump */

/* The puff as a ball fills this much of its card: the art of the SMOKE and LZSMOKE
   sheets reaches about this far out from the middle of its frame. */
static const float SMOKE_LIT_BALL = 0.85f;
/* How far toward and away from the sun the self-shadow looks, in card half-widths, and
   how strongly the difference shades, with the sun square across the card: a fragment
   with smoke on its sun side and none behind gets exp(-SMOKE_LIT_DENSITY) of the sun,
   the opposite case exp(+SMOKE_LIT_DENSITY), capped. */
static const float SMOKE_LIT_REACH = 0.36f;
static const float SMOKE_LIT_DENSITY = 1.8f;
/* The wrapped diffuse term's offset: how far light creeps round a puff past its
   terminator. Smoke scatters, so its far side is never fully dark. */
static const float SMOKE_LIT_WRAP = 0.25f;
/* The reference models the art as a ball of even density. The art is denser in the
   middle, which faces the sun more than the rim does, so a puff's true mean shading
   sits above the model's. Measured over the before/after scenes: the pixels the lit
   smoke changed came out 0.3 to 1.6 levels brighter on average than the flat cards
   until the reference was raised by this much, and within half a level after. */
static const float SMOKE_LIT_REF_TRIM = 1.06f;

extern const char* SMOKE_LIT_VS;

extern const char* SMOKE_LIT_FS;

bool smoke_lit_program(void);

/* Is the pass lit at all: Enhanced effects, the post chain running (its scene target
   holds the depth this reads), the master switch, and a program. */
static bool smoke_lit_want(void)
{
    return g_efxEnhOn && g_fxActive && g_fx.smoke_lit && smoke_lit_program();
}

/* Which particles of a draw slot may be lit: 0 none, 1 every standing particle, 2 the
   standing ones that are grey puffs (smoke_lit_particle). */
/* THE FLAMES go down with the smoke, unlit and in their own colours, for its soft depth
   and a rounded foot: a flame's card stands partly below the ground it burns on, which cut
   it off there in a straight line, and its art is opaque down to its last row, which ends
   in one wherever it stands. A large fire showed both plainly.
   OPENCNC3D_FIRE_SOFT=0 draws them as before. */
static const int SMOKE_LIT_FLAME = 3;
static bool fire_soft_on(void)
{
    static const bool on = [](){ const char* p = getenv("OPENCNC3D_FIRE_SOFT"); return !p || strcmp(p, "0"); }();
    return on;
}
static int smoke_lit_slot(int slot)
{
    if (slot < 10) return slot == 6 ? 1 : slot == 0 ? 2
                        : slot == 5 && g_fx.smoke_soft > 0.0f && fire_soft_on() ? SMOKE_LIT_FLAME : 0;
    const char* sheet = EFX_ENH_SRCSHEET[slot - 10].sheet;
    return (!strcmp(sheet, "SMOKE") || !strcmp(sheet, "LZSMOKE")) ? 1 : 0;
}

bool smoke_lit_particle(const EfxPart& p, int mode);

static float smoke_lit_wrapped(const float* N, const float* L, float wrap)
{
    const float s = (N[0] * L[0] + N[1] * L[1] + N[2] * L[2] + wrap) / (1.0f + wrap);
    return s < 0.0f ? 0.0f : s > 1.0f ? 1.0f : s;
}

float smoke_lit_reference(const float* R, const float* U, const float* F,
                                 const float* toSun, const float* toSun2, float sun2,
                                 float share, float wrap);

void smoke_lit_frame(const float* R, const float* U);

void smoke_lit_use(const float* R, const float* U, float u1, float v1, bool flame);

/* And back to what the rest of the pass draws with: the effects grade, or nothing. */
static void smoke_lit_done(bool graded)
{
    fx_glUseProgram(graded ? g_efxGradeProg : 0);
    glNormal3fv(g_smokeLitNormal);
}

/* End of the pass: unbind the depth copy, so no later draw samples it by accident. */
static void smoke_lit_end(void)
{
    if (!g_smokeLitReady) return;
    g_smokeLitReady = false;
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE0);
}
/* ---- end LIT SOFT SMOKE ---- */

void efx_draw_particles(const float* R, const float* U, bool explosionOnly = false);

const char* efx_draw_tex(const EfxAnim& a, const float* R, const float* U);

/* Draw every live effect. Call AFTER the infantry sprite pass with the same billboard
   basis, so effects composite over units. Leaves GL state as it found it (blend off,
   depth write on). */
/* Which art each live anim name resolved to this frame, for efxdump: seq name,
   "none" (N64 draws nothing), or "proc" (procedural placeholder). */
extern std::map<std::string, std::string> g_efxArtUsed;

void efx_draw(const float* bbRight, const float* bbUp);

/* ------------------------------------------------------------------ script support */

void efx_part_dump(void);

void efx_dump(void);

bool efx_expect_part(const char* name, const char* kind, int atleast);

/* "expectmove CELLS": some particle must have travelled that far, in the ground
   plane, from where it was born. This is the verb that catches a pool which spawns
   but never integrates -- the failure mode one level up from the one being fixed, and
   the one a single screenshot cannot tell apart from success. */
static bool efx_expect_move(float cells)
{
    const bool ok = g_efxMaxMove >= cells;
    printf("EXPECTMOVE|want>=%.3f|have=%.3f|%s\n", cells, g_efxMaxMove,
           ok ? "PASS" : "FAIL");
    return ok;
}

bool efx_expect(const char* name, int atleast);

/* "expectdeath N": at least N infantry deaths (dying=1 men) must have been seen. */
static bool efx_expect_death(int atleast)
{
    const bool ok = g_efxDeathsSeen >= atleast;
    printf("EXPECTDEATH|want>=%d|have=%d|%s\n", atleast, g_efxDeathsSeen,
           ok ? "PASS" : "FAIL");
    return ok;
}

void efx_free(void);

#endif /* OPENCNC3D_EFFECTS_MOD_H */
