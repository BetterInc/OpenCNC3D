/* eyes_decl_units.h -- types, shared variables and functions of the game view.
   Part of eyes_internal.h, which includes these headers in the order they need. */
#ifndef EYES_DECL_UNITS_H
#define EYES_DECL_UNITS_H

/* The gate's own control. G20 proves the wall pass puts PIXELS on the glass by shooting
   the identical frame twice and diffing, which needs a way to take the walls back out
   again -- the same trick G17 plays with `shroudsoft 0`. It is a presentation switch in
   the family of --noshroud / --clumptrees / --dosmake, not a gameplay one: the brain
   still exports every cell and walldump still reports them. */
/* The cartridge's stored wall facing, turned into OURS.
   OUR ROTATION RUNS THE OTHER WAY, and this is the correction that makes the table above
   usable rather than merely faithful. `draw_mesh`'s `face` and the cartridge's stored
   facing turn in OPPOSITE senses, so the table has to be negated on the way out. That is
   not a guess: the hand-derived table this replaced was, on all sixteen masks with no
   exceptions, exactly `(256 - cartridge) & 255`. Whoever derived it by eye was measuring
   the same mirror and folding it into the numbers, which is why it LOOKED right and why
   transcribing the ROM's own values on top of it broke the corners that had been working.
   Negating here instead keeps the two facts separate and each one checkable: the table is
   the cartridge's, and the flip is our renderer's convention. Masks 0, 2, 8, 10, 14, 15
   (facing 0) and 9, 11 (facing 128) are their own mirror image, which is exactly why
   the project owner's photographed corner pair -- icons 6 and 9 -- looked identical before and after
   the transcription and had to be a separate, older bug. It is not: it is this one, and
   those two masks simply could not show it. */
static int wall_face(unsigned char face)
{
    return (int)((256 - (int)face) & 255);
}

extern bool g_wallsDraw;
/* The rise of the wall cell being drawn (wall_rise_lift), handed to the remastered wall
   draw the way the mesh hooks are: set for one cell, then back to 0. */
extern float g_wallLiftNow;

bool aux_object_outside(float x, float z, float r, float up);

/* ONE CLIENT-ARRAY SCOPE AND ONE CULL BRACKET FOR THE WHOLE WALK. Each wall cell is its
   own small draw, and each used to save and restore the client arrays around itself and
   toggle the one-sided cull state in and out (ebld_wall_cull_begin). The walk holds only
   model draws, each of which sets every array it reads, so one scope round the walk leaves
   every draw the same arrays; the cull state is entered once and left before any draw that
   does not want it (ebld_wall_cull_hold). OPENCNC3D_WALL_WALK_SCOPE=0 brackets every cell
   on its own again. */
struct WallWalkScope {
    bool on;
    WallWalkScope() : on(mesh_perf_switch("OPENCNC3D_WALL_WALK_SCOPE")) { if (on) ebld_wall_cull_hold(true); }
    ~WallWalkScope() { if (on) ebld_wall_cull_hold(false); }
    void release() { if (on) ebld_wall_cull_release(); }
};
void draw_walls(int wallpass);

/* ---- THE BONUS CRATES -------------------------------------------------------------
   The cartridge's own 3D crate. It lives HERE, beside draw_walls and after draw_mesh,
   for the same three reasons that one does: it needs draw_mesh, it needs g_pack, and it
   needs the MODE_ constants. It took this long to arrive because a crate is a terrain
   OVERLAY on a cell and not an object in any heap, so nothing the object walk reaches
   ever names it and the baker had no entry for it.

   WHICH MODELS, read out of the ROM rather than chosen. The console keeps one
   cell-decoration draw table at RAM 0x8020FF58, 39 records of {mode, descriptor}, indexed
   by bits 15..20 of the cell object's word at +8. Record 34's descriptor at RAM 0x8020FF48
   is the two s32 {88, -1} and record 36's at RAM 0x8020FF50 is {90, -1}: body model id 88
   with NO shadow set, and body 90 with no shadow set. Model slot = type id + 10, the same
   bias the walls and terrain take, so those are model-table slots 98 and 100, scene-graph
   nodes RAM 0x801B775C and RAM 0x801B6930, display lists 0x011D4C8 (grey steel) and
   0x010F3C8 (olive wood). Ten triangles each: a cube with its unseen bottom face left off.

   THE NAMES ARE THE ENGINE'S OWN, which is why the pack keys below need no translation.
   The 30 OverlayTypeClass registrations pass the overlay enum as a1, the IniName pointer
   as a2 and the draw index as a3. The call whose jal is at ROM 0x195A18 passes a1 = 29,
   a2 -> "SCRATE", a3 = 34; the one at ROM 0x1959C4 passes a1 = 28, a2 -> "WCRATE",
   a3 = 36. 29 and 28 are OVERLAY_STEEL_CRATE and OVERLAY_WOOD_CRATE counted from the
   engine's own enum in tiberiandawn/defines.h, so enum, name and draw index agree three
   ways and neither binding is a guess.

   SEVEN SLOTS, ONE MESH, and this is the question the model table poses. Records 99, 100,
   101, 102, 103, 104 and 105 all carry the IDENTICAL node pointer RAM 0x801B6930, and the
   cartridge's name catalogue calls all eight of 98..105 ANY_STR_CRATESZ1. They are not
   seven crates and not seven crate contents: the mode-2 draw arm at RAM 0x801F57B4 takes
   a piece index from bits 9..14 of the cell word, indexes the 16-record table at
   RAM 0x802100D0 and ADDS that record's first word to the body id (RAM 0x801F5848). Those
   offsets run 0..3, so the run of duplicates is what keeps ids 90..93 all landing on a
   crate rather than on some unrelated model. Every crate the engine places carries
   OverlayData 0 (Place_Random_Crate in tiberiandawn/map.cpp writes it), so the offset is
   always 0 and exactly two cubes can ever draw. One mesh per kind is the whole of the art,
   which is why there are two entries below and not eight.

   IT IS SMALLER THAN THE SPRITE IT REPLACES, and that is the cartridge's number rather
   than a mistake: the cube measures 185 x 185 x 184 mesh units, 0.18 of a cell on a side,
   while the 1995 sprite is 10x11 of a 24-pixel DOS cell, 0.42 of a cell. So the crate
   reads as a smaller object than it used to. It is also authored CENTRED on its cell
   (x[-92,+93], z[-94,+90]) and STANDING on the ground (y starts at +2), so the draw anchor
   is the cell centre and no lift is wanted.

   THE 1995 SPRITES STAY, as the fallback and not as an alternative. A pack baked before
   these two entries carries no SCRATE and no WCRATE type at all, and a crate that
   disappeared would be worse than a flat one: the bonus would go back to arriving with no
   picture. So an old pack keeps the sprite, and says so on stderr once. */
extern bool g_cratesDraw;          /* the gate's control leg; see `crates` */
extern int  g_crateMesh[2];  /* [0] wood, [1] steel: CrateCell::steel */
extern bool g_crateArtReady;

/* WHERE EACH CUBE WENT, taken from draw_mesh and not computed beside it. One record
   per crate the cube pass emitted in the last frame, holding the cell it came from and
   the anchor draw_mesh was handed for it (g_meshAnchor*, declared above draw_mesh).
   `cratedump` prints these, so the gate asserts the POSITION the renderer used. Cleared
   at the top of every cube pass, so a stale frame cannot answer for a live one, and
   empty until a frame has actually been drawn -- a script that dumps before its first
   `shot` gets placed=0 and the gate calls that a failure rather than "no crates". */
struct CrateDraw { short x, y; unsigned char steel; int mesh; float ax, az, ay; };
extern std::vector<CrateDraw> g_crateDrawn;

void crate_art_init(void);

/* THE REMASTERED CELL DECORATIONS (ebld_terr.h, included after ebld_mod.h, whose models
   they are): the crate, field and wreck passes below ask it first, and draw their own
   cartridge mesh only where it answers false. Classic always gets false. */
#define ETERR_CRATE 0
#define ETERR_FIELD 1
#define ETERR_WRECK 2
#define ETERR_N     3
#define ETERR_NONE  0
#define ETERR_DRAWN 1
#define ETERR_OFF   2
int eterr_cell_draw(int what, const char* type, int x, int y, int pass);
static void eterr_frame_begin(void);
/* Red Alert's indoor walls (ra3d_interior_mod.h), drawn in every pass the remasters are */
void ra3d_interior_draw(int pass, int slot);

void draw_crates(void);

/* ---- THE CIVILIAN FIELDS AND HAYSTACKS PLACED AS OVERLAYS --------------------------
   V12..V18 are both a structure and an overlay in the engine, and the shipped scenarios
   place the overlay form far more often: 96 cells over 17 missions, against three that
   place them as [STRUCTURES]. The structure form arrives as an OBJ| line and draws
   through the object passes; the overlay form is a cell decoration, reported by the
   brain's FIELD| lines, and draws here, beside the crates and the walls, because the
   console draws all three through one cell-decoration path.

   WHICH MODELS, read out of the ROM. The 30 OverlayTypeClass registrations pass a draw
   index into the cell-decoration table at RAM 0x8020FF58 (see the crate block above for
   how that table is read). V13..V18 pass 23..28, mode-2 records naming body model slots
   67..72 with no shadow set (record 23 is {57, -1}): the same meshes the structure form
   draws, which the pack keys by the type's own name.

   AND V12 PASSES 23 TOO. Index 22, {56, -1}, model slot 66 and V12's own mesh, is reached
   by nothing, so on the console an overlay V12 draws the V13 haystack. This reproduces
   that: FIELD_MESH_KEY maps kind 0 to "V13". The structure form of V12 is untouched and
   still draws slot 66, as the console's structure path does. Only the overlay is
   affected, and it is the cartridge's picture rather than a substitution.

   PLACEMENT. All seven are one cell (BSIZE_11 in the structure form) and authored
   centred on the cell, standing on the ground, so the anchor is the cell centre with no
   lift and no facing, exactly as the 1x1 structure form is drawn. The display lists
   carry body faces and, for V14, V15, V16 and V18, two shadow faces each, so the opaque
   and the shadow passes both owe them a draw; none carries a cutout or translucent
   face (measured on the baked pack). The livery slot is 0, the table the console loads
   for every house but GDI, which is what the Neutral structure form gets.

   A PACK WITHOUT THE MESHES DRAWS NOTHING, as the 1995 game drew nothing extra either:
   unlike the crates there is no older picture to fall back to. The miss is said once on
   stderr and is visible in `fielddump` as mesh=-1. */
extern const char* const FIELD_MESH_KEY[7];
static const char* const FIELD_NAME[7]     = { "V12", "V13", "V14", "V15", "V16", "V17", "V18" };
extern bool g_fieldsDraw;          /* the gate's control leg; see `fields` */
extern int  g_fieldMesh[7];
extern bool g_fieldArtReady;

/* Where each field went, straight out of draw_mesh's anchor witness, for the same
   reason the crate records exist: a position recomputed beside the draw agrees with
   itself whatever the draw did. Filled by the lit opaque pass only, cleared at its top. */
struct FieldDraw { short x, y; unsigned char kind; int mesh; float ax, az, ay; };
extern std::vector<FieldDraw> g_fieldDrawn;
extern bool g_fieldRecord;        /* set by the caller that owns the witness */

void field_art_init(void);

void draw_fields(int mode);

/* The console's world-space cursor. Included HERE, not up with the other modules, for
   the same reason draw_walls lives here: it is built on draw_mesh, g_pack and the
   MODE_ constants, all of which are defined immediately above. */
#include "cursor3d_mod.h"

/* The terrain's own wrecked airframe, here for exactly that reason and no other: it is
   draw_mesh, g_pack, cell_shown and the MODE_ constants, and nothing else. */
#include "wreck_mod.h"

/* ---- the console's debris chunks ---------------------------------------------------
   Two families of seven display lists (VehicleDamage, StructureDamage), baked into the
   pack as ordinary types DBRV0..6 / DBRS0..6, so nothing about the pack format changed.
   Resolved once and cached; -1 means a pack from before the chunk bake, and the effects
   module then keeps the old ember sprite rather than drawing nothing. */
extern int  g_chunkMesh[2][7];
extern bool g_chunkReady;

void chunk_init(void);

static int efx_chunk_model(int family, int idx)
{
    if (!g_chunkReady) chunk_init();
    if (family < 0 || family > 1 || idx < 0 || idx > 6) return -1;
    return g_chunkMesh[family][idx];
}

/* THE SHELL LAID ALONG ITS FLIGHT, an Enhanced-only departure from the console.
   The 120MM/BOMB display list is authored standing on end: 24 x 77 x 20 mesh units
   with the 77 on the display frame's Y, which draw_mesh treats as height. This 3x4
   (column-vector form, out = M * v + t, applied before the yaw) takes the authored
   vertical onto model +z, which the +128 bias below then turns along the direction of
   travel: (x, y, z) -> (x, -z, y - 38.5). The -38.5 centres the 77-unit length on the
   bullet's own coordinate so the shell neither leads nor trails it, and the box then
   spans -10..10 in y, which is why the draw lifts it by ten mesh units: at altitude 0
   its underside would otherwise sit in the ground.
   The box is symmetric under a half turn, so which end becomes the nose cannot show;
   the parts that CAN go wrong are the centring and the lift, and the gate on the flight
   line measures both (the bright box's centre against the bullet's projected centre). */
static const float EFX_SHELL_LAY_FLAT[12] = { 1.0f, 0.0f,  0.0f,   0.0f,
                                              0.0f, 0.0f, -1.0f,   0.0f,
                                              0.0f, 1.0f,  0.0f, -38.5f };

/* Which bullets fly laid flat, decided BY NAME and only under the Enhanced picture.
   By name rather than by measuring the mesh, because the bake maps more than one type
   onto this display list (BOMB, and a ROAD entry in the model table) and a rule keyed on
   the box's proportions would follow the mesh onto whatever else arrives sharing it
   after a re-bake. Only the tank round: the grenade keeps the console's upright box on
   both tiers, and DRAGON/MISSILE/BOMBLET are authored along z already. Case is folded
   because the engine spells the round "120mm" while the pack key is "120MM".
   Classic is the cartridge's picture, and there the shell stands on end. */
static bool efx_bullet_lays_flat(const char* name)
{
    if (!g_fx.enabled)
        return false;
    return strcasecmp(name, "120MM") == 0;
}

/* Where the middle of the 120MM/BOMB box sits above the bullet's ground lift, in cells,
   for the efxdump readout to project: half the 77-unit length when the box stands on
   end, and the ten-unit clearance lift when it lies along its travel (the lay-flat
   matrix already centres the length on the coordinate). A gate compares the bright
   box in a screenshot against this projection, which is what makes the centring and
   the lift measurable rather than eyeballed. */
static float efx_bullet_centre_lift(float ylift, bool lay_flat)
{
    return ylift + (lay_flat ? 10.0f : 38.5f) * MODEL_SCALE;
}

/* ---- THE NUCLEAR STRIKE's mushroom --------------------------------------------------
   Four cartridge script models (slots 6 dome, 7 stem, 8 collar, 9 ground cloud) baked
   into ONE four-part mesh with a 31-frame clip; see bake_nuke_effect in bake5.py for the
   extraction and for why the motion is read out of the composed C matrix rather than the
   per-frame T/Q/S, which are flat.

   OPAQUE, DEPTH-WRITING, TEXTURE UNMODULATED, and that is a measurement rather than a
   preference. None of the four display lists issues a single G_SETCOMBINE,
   G_SETOTHERMODE_L, G_GEOMETRYMODE, G_SETPRIMCOLOR or G_SETENVCOLOR -- 479 commands, zero
   render state -- so they run under whatever the scene left set. Both sibling effect
   lists RESTORE the same pair on the way out (the beam at ROM 0x0103F70/0x0103F78, the
   ring at ROM 0x01047B8/0x01047C0): combine FFFCF279, which decodes to colour = TEXEL0
   and alpha = TEXEL0_A -- the plain decal combiner, the texture drawn exactly as authored
   -- and othermode_L 0x00552078, which is AA on, Z compare on, Z WRITE ON, ZMODE_OPA, no
   FORCE_BL. That is an opaque surface. The art agrees: the fire texture at ROM 0x0DB060
   is RGBA16 with the alpha bit set on all 1024 of its texels, so nothing about it wants
   blending.

   The two draw_mesh calls are the same OPAQUE-then-CUTOUT pair every other mesh in this
   file uses, and the blend/depth state is handed back exactly as efx_bullet_draw_model
   hands it back, because the effects pass runs on blend-on/depth-writes-off and a pass
   that quietly changed that would take the particles with it. */
/* THE CACHES ARE MESH INDICES INTO g_pack, SO THEY CANNOT OUTLIVE THE PACK.
   pack_free invalidates every index and the next mission's load_pack renumbers them, so
   a cache that survives a mission change resolves to WHATEVER MESH NOW SITS AT THAT
   INDEX. These two were function-local statics with no reset at all, which is the exact
   mistake the note on g_dmgCache above warns about, and it was measured both ways with
   the `remission` verb: boot SCG74EA with SCG01EA.pack (ION0..ION9 = mesh 227..236),
   fire, change mission, and 227..236 are DBRS1..DBRV3 in the other 98 shipped packs --
   the strike draws DEBRIS CHUNKS at the target. The mirror case is worse because it is
   silent: boot a pack WITHOUT the meshes first, latch -1, and no strike ever draws again
   for the rest of the process, with the one-shot warning already spent.
   Reset from game_shutdown beside g_c3dReady, which invalidates the cursor models'
   cache for exactly this reason, and again from game_load_slot beside shatter_reset()
   and dmg_reset() because a save can be loaded from a DIFFERENT mission and brings its
   own pack. The first cut put it only in game_load_slot -- the save/load path -- which
   left the mission-to-mission case, the one that was actually measured failing, still
   broken. */
extern int  g_nukeMeshCache;             /* -2 unresolved, -1 absent from the pack */
extern int  g_ionMeshCache[ION_SNAPSHOTS];
extern bool g_ionMeshReady;
extern int  g_rallyFlagCache;
extern int  g_scriptShowWindow;   /* --showwindow: watch a scripted run */

static void efx_mesh_reset(void)
{
    g_nukeMeshCache = -2;
    g_ionMeshReady = false;
    g_rallyFlagCache = -2;   /* a mesh INDEX, so it cannot outlive its pack either */
}

/* HOW LONG THE MUSHROOM DISSIPATES FOR, in clip frames, once its clip has finished.
   ANIM_ATOM_BLAST outlives its own animation: the clip's last frame is reached at engine
   stage 27 and the anim was measured alive past stage 44. Drawn with a clamp and nothing
   else, that is a mushroom which grows, FREEZES for seventeen stages, and then pops out
   of existence when the anim ends -- which is exactly what the project owner reported on 25 Aug:
   "the nuke effect gets stuck and just suddenly disappears".
   Fading over the tail turns the freeze into a dissipation and removes the pop. 14 frames
   at the cartridge's 10/9 is about 12.6 stages, so the cloud is gone at roughly stage 40,
   inside the anim's own life rather than depending on when the engine drops it. */
#define NUKE_FADE_FRAMES 14.0f

/* WHERE A GUN ACTUALLY POINTS, measured off the shipped mesh rather than tabulated.
   
   THE BUG THIS EXISTS FOR. The cannon muzzle flash was emitted at the FIRER'S OWN
   CENTRE at ground + 0.10 cells. A Medium Tank's hull spans 0 to 0.167 cells and the
   particle pass is depth TESTED against geometry drawn before it, so all 260 flashes a
   400-tick battle produces were rendered inside the tank that fired them and discarded.
   the project owner reported it twice as "I cannot see it", and every review that looked at the
   emitter found it present, default-on and burst-gated, all of which was true.

   The bakery's own survey table already carries the numbers -- MTNK "barrel z 856,
   mount y 213", HTNK "twin barrels z 961" -- but they are comments in a python file, so
   this measures the same thing from the pack the renderer is already holding: over the
   ROLE_TURRET part's own vertices, the one furthest from the mount pivot in the
   horizontal plane IS the muzzle, and its height is the muzzle's height. That
   generalises to every turreted type without a second table to keep in step, and a
   model whose barrel changes length moves the flash with it.

   Cached per mesh: it is a walk over a few dozen triangles, but it would otherwise run
   once per shot per tank. */
struct MuzzleGeom { bool have; float fwd, up, px, pz; };
extern std::map<int, MuzzleGeom> g_muzzleGeom;

const MuzzleGeom* muzzle_geom(int mi);

bool mesh_has_role(int mi, int role);

/* How big one sprite texel is on the ground.

   A terrain cell is a 24x24 texel tile (terrain_*.json tileSize) and covers one world
   unit. The rule in both modes is the same: one sprite texel should come out the same
   size on screen as one terrain texel. What changes is the arithmetic that gets there.

   CAM_ORTHO: a ground-plane cell edge projects to cos45 = 0.7071 screen units, so the
   ground carries 24/0.7071 = 33.94 texels per screen unit. g_bbRight / g_bbUp each
   project to exactly 1.0 screen unit per world unit, so 33.94 sprite texels per world
   unit matches them.

   CAM_N64: yaw is zero, so a cell edge along X projects to a full world unit, and the
   answer is a flat 24. THIS IS THE POINT WHERE PERSPECTIVE PAYS FOR ITSELF: the quad is
   sized in WORLD units, and the projection divide then shrinks it with depth by exactly
   the same factor it shrinks the terrain under it. Sprite scale stops being a constant
   in screen pixels without a single per-sprite fudge -- but anything that needs the
   sprite's size IN PIXELS (picking, the minimum clickable width) can no longer multiply
   by the zoom, and now projects the real corners or asks px_per_cell_at(). */
static float sprite_texels_per_unit(void)
{
    return (g_camMode == CAM_N64) ? 24.0f : (24.0f / 0.70710678f);
}

/* THE ENHANCED INFANTRY SIZE DIAL, applied as a DIVISOR ON tpu and not as a multiply on
   the finished quad. Three reasons it goes here rather than on wid/hgt:
     - ox and drop are in the strip's own texels and are divided by this same tpu, so
       scaling tpu scales the card ABOUT THE MAN'S GROUND LINE. A multiply on hgt alone
       would shrink a Remastered attack pose toward the bottom of its crop box, which is
       below his boots, and lift him off the ground (the very bug G202 was written for).
     - the Remastered strips carry their OWN tpu (RI_SIZE), so a change to
       sprite_texels_per_unit() alone would miss them.
     - CLASSIC NEVER MULTIPLIES, so it never rounds: the early return hands back the exact
       float the caller had, and every pixel gate on the Classic path is bit-identical.
   dosmake_draw_card (the building scaffold) divides by the plain divisor on purpose. */
/* WHICH INFANTRY SIZE IS IN FORCE: experimental art has its own row, so its soldiers
   can stand larger without changing the Enhanced picture. */
static float inf_scale_now(void)
{
    return g_fx.experimental_textures ? g_fx.inf_scale_exp : g_fx.inf_scale;
}

/* THE SIZE A 3-D SOLDIER DRAWS AT: the remastered set has its own row (einf_scale), the
   experimental set shares the cards' size. */
static float m3inf_scale(const M3Model& m)
{
    const float s = m.enh ? g_fx.einf_scale : inf_scale_now();
    return s > 0.0f ? s : 1.0f;
}

static float inf_card_tpu(float base)
{
    if (!g_fx.enabled) return base;
    const float s = inf_scale_now();
    if (s <= 0.0f) return base;
    return base / s;
}

/* The strips were drawn for the classic C&C view, where world north is straight up the
   screen. CAM_ORTHO yaws the camera 45 degrees, so world north appears up-and-LEFT, and
   without this correction every infantryman stands one octant off his true heading.
   CAM_N64 has yaw 0 in Classic: north is straight up the screen exactly as the art
   assumes, so the correction is zero. Under the Perspective row's yaw (Isometric) the
   same undoing applies to that yaw, in DirType units with the opposite sign: at -45
   that is +32, a man facing world north drawn from his north-east strip because north
   runs up-and-right; at the shipped 16 it is -11. */
static int sprite_facing_bias(void)
{
    if (g_camMode != CAM_N64) return -(int)(YAW_DEG * 256.0f / 360.0f);          /* -32 */
    if (g_camYaw == 0.0f) return 0;                                               /* Classic */
    return -(int)lroundf(g_camYaw * 256.0f / (2.0f * (float)M_PI));
}

/* Diagnostics for the animation, printed by --dumpanim. */
struct AnimPick { int id; const char* set; int anim, oct, stage, frame; float phase; };
extern std::vector<AnimPick> g_animPicks;
extern bool g_dumpanim;
extern std::map<std::string, int> g_spriteMisses;

void sprite_pick_facing(int nfac, int face, int* oct, int* row, bool* mirror);

/* Which compass direction the art chosen by sprite_pick_facing ACTUALLY depicts, in
   world DirType units. Row r depicts (256 - 32r) & 255 (the proven CCW order); a mirror
   flips east/west; the CAM_ORTHO screen bias is then removed so the answer is comparable
   with the engine's facing and with a displacement vector. */
static int sprite_row_world_dir(int row, bool mirror)
{
    int d = (256 - 32 * row) & 255;
    if (mirror) d = (256 - d) & 255;
    return (d - sprite_facing_bias()) & 255;
}

/* Which of the two uniform rows a man wears. The N64 has exactly two combat-infantry
   colourways and they are the two sides; anyone who is not Nod gets the tan one, which
   is also what a neutral civilian's fixed palette is stored under. */
static int sprite_house(const SimObject& o)
{
    return obj_side(o) == 1 ? SPRH_NOD : SPRH_GDI;
}

int sprite_livery(const SimObject& o, int* row);

/* Do the 1995 sprite strips draw at all? They are loaded whenever dosinfantry.pack is
   present, but the player can now ask for the cartridge's own billboards instead, and
   that choice has to reach every site that assumes "loaded means drawn" -- the draw
   itself and the quad size picking and health bars measure. */
static bool inf_use_sprites(void)
{
    return g_dosinfOn && fx_infset_get() != FX_INF_N64;
}

#include "new_sprites_mod.h"

/* ---- REMASTERED INFANTRY -------------------------------------------------------------
 *
 * The player's own Remastered Collection, read at runtime and never shipped. The strips
 * it produces are DosStrip records in g_dosStrips, so everything downstream -- the draw
 * below, the shadow, picking, health bars, the codex page -- is untouched and the only
 * question here is which strip index to hand it.
 *
 * BUILT PER (TYPE, ACTION, LIVERY), AND ONLY WHEN ONE IS ASKED FOR. E1's fifteen actions
 * come to 35 MB in ONE colour; a four-type four-colour skirmish built eagerly would be
 * over half a gigabyte. Most actions never occur in a given mission and most seats are
 * not in play, so a slot stays RM_UNBUILT until something draws it and then becomes an
 * index or RM_NOART for good.
 *
 * THE COLOUR IS BAKED INTO THE STRIP, which is why gl_extra stays zero on these. The DOS
 * path keeps an 8-bit source alive so dosinf_livery_build can make extra sheets by
 * substituting palette indices; there is no palette here, so the uniform is repainted
 * while the sheet is assembled and the strip IS that seat's. The draw's gl_extra lookup
 * then finds a zero and falls through to sp.gl, which is already the right colour.
 */
enum { RM_UNBUILT = -2, RM_NOART = -1 };

extern std::map<std::string, DosInfType> g_rmInf;   /* key "TYPE#livery" */
/* ONE SCALE AND ONE ANCHOR PER TYPE, both read off its STAND action. tpu is why the man
   is the right size; ax/ay are why he is in the right place whatever he is doing. */
struct RmInfRef { float tpu; int ax, ay; };
extern std::map<std::string, RmInfRef> g_rmInfRef;
extern RtMeg  g_rmInfMeg, g_rmInfCfg;
extern RiBand g_rmInfBand;
extern bool   g_rmInfOpen, g_rmInfTried;

bool rm_inf_open(void);

static void rm_inf_close(void)
{
    if (g_rmInfOpen) { rt_meg_close(&g_rmInfMeg); rt_meg_close(&g_rmInfCfg); }
    g_rmInfOpen = g_rmInfTried = false;
    g_rmInf.clear();
    g_rmInfRef.clear();
}

RmInfRef rm_inf_ref(const std::string& ty, const RiZip* z, const DosInfType& dosT);

int rm_inf_strip(const std::string& ty, int anim, int lv, const DosInfType& dosT);

void fx_emit_sprite_shadow(const SimObject& o, GLuint tex,
                                  float ua, float ub, float v0, float v1,
                                  float wid, float hgt,
                                  float bx, float by, float bz);

static float rollfall_angle(int phase)
{
    // Ease into the tuck and out of the landing without changing the simulation clock.
    const float t = (float)(phase - 1) / 255.0f;
    return 2.0f * (float)M_PI * t * t * (3.0f - 2.0f * t);
}

void rollfall_billboard_begin(const SimObject& o, float x, float y, float z);

bool dosinf_draw_sprite(const SimObject& o);

/* ---------------------------------------------------------------------------------- *
 *  The 1995 construction animation (dosmake.pack; loader in dosmake_mod.h).
 *
 *  While a building's BState is BSTATE_CONSTRUCTION its mesh is suppressed in the
 *  shadow/opaque/cutout passes and this card draws instead: a camera-facing quad on
 *  the building's own footprint carrying the MAKE.SHP frame the ENGINE is on. The
 *  frame rule is BuildingClass::Draw_It verbatim: frame = Fetch_Stage(), reversed
 *  against the engine's own count while Mission == Deconstruction (selling).
 * ---------------------------------------------------------------------------------- */

/* The strip to draw for this building RIGHT NOW, or -1 for "draw the mesh as always"
   (pack off, not a building, not constructing, or a type the pack does not know --
   the last one logged loudly once per type below). */
extern std::map<std::string, int> g_makeMisses;
int dosmake_strip_for(const SimObject& o);

/* Legibility: one line per FRAME CHANGE per building, so a scripted run can prove the
   scaffold actually stepped (and stepped backwards for a sell) without reading pixels
   every tick. Erased when the building leaves the state, so a second buildup on the
   same heap slot prints again. */
extern std::map<int, int> g_makeLastFrame;

float structure_death_phase(const SimObject& o);

float construction_frac(const SimObject& o);

/* "This building is going up (or being sold) RIGHT NOW", the console's own test.

   NOT the same question as construction_frac(o) >= 1.0f, which three draw sites used as a
   proxy for it. construction_frac is 2*stage/count clamped to 1 -- the
   cartridge's own 2x reveal rate -- so it SATURATES at stage = count/2 and reports
   "finished" for the whole second half of a buildup. With PROC's makecnt of 20 it reads
   1.00 from stage 10 onward while the engine is still ten stages from done.
   BuildingClass::Draw3D asks the state itself: BState at RAM 0x8003DBF4, and everything
   in the per-StructType jump table (the fans, the texture books, the refinery's second
   command) hangs off the non-zero branch. Selling is BSTATE_CONSTRUCTION too, so it is
   covered by the same test. False for anything that is not a building, which is what the
   call sites want: they read "not constructing" and a unit never is. */
static bool building_constructing(const SimObject& o)
{
    return o.kind == K_BUILDING && o.doing == DOSMAKE_BSTATE_CONSTRUCTION;
}

/* ---- the MCV deploy rig -------------------------------------------------------------
 *
 * WHAT IT IS. The cartridge does not deploy an MCV by growing a Construction Yard out of
 * the ground: it plays a dedicated, separately authored model. Model-table slot 18,
 * ANY_UNIT_MCVANIMZ1 -- the cartridge names it itself, in the pointer array at ROM
 * 0x1DE924 whose entries 7, 8, 9 read ANY_STR_CONYARDZ1, ANY_UNIT_MCVANIMZ1,
 * ANY_STR_REFINERYZ1, i.e. exactly the +10 model-index bias the draw-command interpreter
 * at RAM 0x8004C108 applies -- re-read instruction by instruction after a
 * decode pass claimed that address was something else entirely, and it holds:
 *     8004C11C  lui   v1, 0x800a
 *     8004C120  addiu v1, v1, -0x65c8     ; v1 = 0x80099A38 = modelTable + 10*16
 *     8004C134  sll   v0, s1, 4           ; idx * 16
 *     8004C138  addu  s4, v0, v1          ; s4 = &modelTable[idx + 10]
 * The competing claim (that 0x8004C108 is a `lb v1,165(v0)` type test against 10 and 19)
 * describes a DIFFERENT function a few instructions earlier; 0x8004C0F4 really is an
 * `slti v0, v1, 0xc`, which is probably what was seen. The bias is also independently
 * confirmed by the 64-record structure table at ROM 0x165FDC, where each type id sits in
 * the byte before its inline name and slot = tid + 10 across all of them, so two separate
 * readings agree. THE LOOKUP is exactly 152 entries -- the one at RAM 0x801D19B4 passes
 * its length as an immediate -- and so it reaches model slots 10..161 only. THE ARRAY
 * BEHIND IT IS LONGER, and the two are worth keeping apart: a scan of the pointer table
 * finds names still resolving at slots 249..264, 277..279, 308..314, 319 and 332..334,
 * which are the front end's own BRF_* roots. So 10..161 is a fact about what the game can
 * ask for, not about what was authored, and a reader who takes it as the latter concludes
 * a named slot is unnamed. Slot 205 is unnamed either way: its table entry is zero.
 * tools/bakery/name_catalogue.py regenerates all of this and prints the scan bound beside
 * every total, because the totals move with it.
 * Scene-graph root RAM 0x801BA324, 21 rigged nodes, 25
 * keyframed TRS tracks, t = 0..16048, ONE-SHOT. Two subtrees do the work: 0x801B9060 is
 * the MCV hull, whose scale falls 1.0 -> 0.116 over t = 6400..6560, and 0x801BA2FC is the
 * yard pad, whose scale rises 0.152 -> 1.0 over t = 6720..6880. That is the shape of
 * the project owner's MCV.mov: the hull panels splay past the vehicle's own footprint, then the body
 * shrinks away as a small pad grows into the finished yard.
 *
 * THE DRIVER IS OURS AND IT IS NOT A DECODE. Said plainly here and in known-gap notes.
 * A one-shot clip has to be told where in itself it is, and the cartridge's own answer
 * (the frame number is a field of the draw command; RAM 0x8004C12C is a LEAD, not a
 * decode -- it reads a float at drawcmd+0x14 that traces into a fade or size
 * argument rather than a track evaluation) sits upstream
 * of anything our brain exposes. What the brain does export is `dostage` and `makecnt`,
 * and ONLY for RTTI_BUILDING: the MCV unit itself reports doing/dostage/makecnt = -1,
 * which was measured rather than assumed (objdump every tick across a deploy on SCG01EC).
 * So the rig is driven off the CONSTRUCTION YARD the deploy produces, while its BState is
 * BSTATE_CONSTRUCTION, as u = (dostage + 1) / makecnt of the clip. Measured on SCG01EC:
 * the MCV is gone and the yard exists on the same tick, then the yard runs dostage 0..31
 * against makecnt 32 at one stage per two ticks. Deterministic, engine-driven, needs no
 * tick-rate calibration, and identical on two --shot runs.
 *
 * WHAT THE MCV DOES WHILE THE RIG PLAYS: nothing, because there is no MCV. The engine
 * removes the unit and creates the building on the same tick, and the rig carries its own
 * MCV hull (subtree 0x801B9060, its own display lists, not unit slot 43's), which is
 * exactly why the cartridge authors this as a separate model. Nothing is hidden here and
 * nothing is substituted.
 *
 * SELLING is a registered CHOICE, not a decode: a sold Construction Yard hands an MCV
 * back in Tiberian Dawn, so the same clip runs BACKWARDS. No ROM evidence was found
 * either way, and none is claimed.
 *
 * The clip's tick domain is collapsed onto the baked frame grid by bake5.py (the pack
 * stores 102 frames at 1 tick/frame), so u * (animFrames - 1) is the same quantity as the
 * cartridge's t = 16048 * (dostage + 1) / makecnt read at 160 ticks per frame. */
extern int g_mcvRigMesh;           /* -2 = not looked up yet, -1 = not in this pack */

int mcvrig_mesh(void);

/* One line per frame change, so a scripted run can prove the rig actually STEPPED
   without reading pixels every tick. Keyed on the object id like BUILDUP| is. */
extern std::map<int, int> g_mcvRigLastFrame;

/* -> the mesh index of the rig to draw INSTEAD of this object's own mesh, or -1.
   *animT receives the clip frame (fractional) whenever this returns >= 0. */
/* The refinery's SECOND draw command. PROC's arm (RAM 0x8003DFD8) is the only one in the
   59-entry table that emits two MODEL commands: model 9 -> slot 19, the refinery itself,
   and model 10 -> slot 20, an unnamed 6-node rig with its own one-shot clip, for the
   middle of the engine's refinery animation. Slot 19's own tracks are FLAT on every frame
   -- which is why "PROC bakes to an identity clip" read as an extractor bug for a month.
   It was never a bug: the refinery's animation is in the OTHER model. */
extern int g_procRigMesh;

/* THE TRANSPORTS' DOORS, model-table slots 203 and 204, and they are second draw commands
   exactly like the refinery's below.

   Both were "slot 204 unidentified" in the register until they were disassembled. The APC's
   arm at resident RAM 0x80013FD4 tests UnitType == 5, calls DoorClass::Door_Stage() and
   issues model index 193 -- slot 203 after the +10 bias -- before drawing the hull at the
   same position and yaw. The transport helicopter's arm at RAM 0x801E0568 does the same for
   AircraftType 0 with model index 194. Geometry corroborates the APC one independently: its
   child quad is the hull's own rear face inset about 6.5 units and standing 13-15 proud, on
   a 16x16 texture no other slot in the ROM uses.

   NEITHER DOOR MODEL CARRIES ANIMATION TRACKS, so the Door_Stage()*10 clip time the arms
   compute has nothing to drive and no door state is needed on our side. That is the
   cartridge's own arrangement, not a simplification: the leaf is drawn, it does not swing. */
extern int g_apcDoorMesh, g_tranRampMesh;
extern bool g_doorsDraw;      /* --nodoors for the A/B */

int door_mesh(const char* code, int* cache);

int transport_door_for(const SimObject& o);

int procrig_mesh(void);

int procrig_for(const SimObject& o, float* animT);

int mcvrig_for(const SimObject& o, float* animT);

void dosmake_draw_card(const SimObject& o, int si);

/* Infantry: a camera-facing quad carrying one frame of an N64 sprite strip.
   The strips are baked through their real ROM TLUTs (see bake.py / soldier.py), so the
   texture is already the finished figure: no tint, no modulate. */
/* ---- THE AUTHORED INFANTRY ------------------------------------------------------------
   An infantry type with a SKINNED .c3m installed is drawn as that model, posed from one
   of its clips, instead of as a sprite. It is NOT the sprite with more polygons: the
   sprite has eight headings and one strip at a time, and the model has neither limit.
   He faces the way he is actually stepping, or his target, at any angle, turning at a
   set rate; and his clips CROSS-FADE, so going from standing to running to firing is a
   blend of the two poses over a fifth of a second rather than a cut (m3inf_tick keeps
   that state per soldier, m3_pose_blend mixes it). What the man is doing is the sprite
   path's own evidence, read the same way, so the two art sets cannot disagree about it:

     - firing (DoType FIRE_WEAPON)          the "shoot" clip, driven by the engine's own
                                            Fetch_Stage over the action's Count, so the
                                            recoil lands on the stage the shot does
     - moving (the AnimState walk test)     the "run" clip, advanced by GROUND COVERED
                                            over the clip's measured stride, so the feet
                                            travel as far as the man and do not skate
     - anything else upright                the "idle" clip, on the engine clock

     - aiming (a target, not firing)        the "aim" clip where the model has one
     - an engine fidget                     the engine's own choice, played to its end:
                                            DO_IDLE1/2 "idle2"/"idle3", DO_GESTURE1/2
                                            "idle4"/"idle5", DO_SALUTE1/2 "idle6"/"idle7"
     - 8 s standing about                   "idle2" or "idle3", the engine's two idles
     - lying down, prone, crawling, firing  "liedown", "prone", "crawl" (by ground, like
       prone, getting up                    run), "fireprone" (by Fetch_Stage, like
                                            shoot), "getup"
     - dying                                "die1".."die5" by the engine's kind of death,
                                            "dieprone1/2" for a man already on the ground

   A POSE THE MODEL HAS NO CLIP FOR GOES BACK TO THE SPRITE when it is one of the ground
   or death poses, and to idle when it is aim or a fidget. The clips a delivery carries
   are the whole of what it can show, and a soldier who stands upright while the engine
   has him flat on the ground is wrong about something the player acts on (a prone man
   takes less damage). The sprite for that pose is what the game has always drawn, so it
   is shown rather than a pose being invented for the model. g_m3InfFall counts them.

   A DEATH OUTLIVES THE ENGINE'S OWN. The engine deletes a man on the last stage of its
   death Do, 16 ticks for a gun death, and an authored death clip runs two to three
   seconds. So the body is kept here (g_m3Corpses) once the engine lets go: it finishes
   its fall, lies for M3INF_CORPSE_LIE ticks and sinks into the ground over
   M3INF_CORPSE_SINK. It is drawn only, never picked, and holds nothing in the engine.

   DETERMINISM: every input is engine state or engine_time(); the sub-tick fraction is
   zero under --shot and --script unless a script sets it, exactly as for movement. */
static const float M3INF_TICKS_PER_SECOND = 15.0f;   /* the engine's TICKS_PER_SECOND */

int m3inf_slot_clip(const M3Model& m, int slot, int variant);

const char* m3inf_model_type(const SimObject& o);

int m3inf_model_any(const SimObject& o);

static bool m3inf_slot_once(const SimObject& o, int slot, int variant)
{
    const int mi = m3inf_model_any(o);
    if (mi < 0) return false;
    const int ci = m3inf_slot_clip(g_m3[mi], slot, variant);
    return ci >= 0 && !(g_m3[mi].clip[ci].flags & 1u);
}

/* THE GAIT BLEND, the way Tempest Rising's movement blend spaces do it
   (BS_Rifleman_Movement, BS_DYN_RocketSoldier_Movement): the walk, trot and run a model
   carries each have a speed of their own, their stride over their length, and a man is
   drawn as the two either side of how fast he really moves, mixed by where he falls
   between them; slower than the walk he walks, faster than the run he runs. REALLY
   moves: cells a tick times the ticks a second the game speed setting runs at, so a
   faster game breaks into a faster gait. All of them play on one phase, advanced by
   ground over the blended stride (the clips are authored to start on the same foot),
   so the feet plant through the mix. The F5 gait dial (m3inf_runrate) scales the speed
   the blend reads: above 1 he picks a faster gait sooner and his legs outpace the
   ground a little. */
struct M3Gait { int n; int ci[2]; float w[2]; float stride; };
static float m3inf_tick_hz(void);
M3Gait m3inf_gait(const M3Model& m, float cellsPerTick, float scale);

static float m3inf_gait_stride(const SimObject& o, float cellsPerTick)
{
    const int mi = m3inf_model_any(o);
    if (mi < 0) return 0.0f;
    return m3inf_gait(g_m3[mi], cellsPerTick, m3inf_scale(g_m3[mi])).stride;
}

float m3inf_engine_phase(const SimObject& o, int da);

/* Bodies whose engine object is gone; see "A DEATH OUTLIVES THE ENGINE'S OWN" above. */
static const int M3INF_CORPSE_LIE  = 60;    /* 4 s on the ground after the fall ends */
static const int M3INF_CORPSE_SINK = 20;    /* then into it over 1.3 s               */
struct M3Corpse {
    SimObject o;
    AnimState a;
    int lastSeen;      /* the engine frame the engine last had him; < now once it let go */
};
extern std::vector<M3Corpse> g_m3Corpses;
/* what a 3-D soldier leaves and throws: ragdolls, kept and darkened bodies under a cap,
   blood, muzzle flashes and casings (Enhanced only) */
#include "infdeath_mod.h"
#include "render_capture.h"

/* WHICH LEVEL OF DETAIL, by Unreal's own ScreenSize measure so Tempest Rising's
   thresholds mean here what they meant there: the bind pose's bounding sphere, its
   projected diameter over the screen's height (cot(fovy/2) * radius / distance under
   the perspective camera, 2 * radius * px-per-cell / height under the old one). Taken
   against the sphere and not the man's height on screen on purpose: this camera looks
   down at 45 to 53 degrees, which foreshortens a standing man by about a third, and a
   sphere reads the same from any angle. The coarsest level whose threshold he is under,
   else the full mesh. A script can pin a level with m3lod. */
extern int g_m3ForceLod;          /* -2 automatic; -1 the full mesh; 0.. a level */
extern int g_m3InfLod[4];   /* soldiers drawn per level this frame */
extern int g_m3InfCloth;   /* ...of them, drawn with a side's cloth over the paint */
int m3inf_lod(const M3Model& m, const SimObject& o, float scale, float ground);

bool m3inf_down(const SimObject& o, const M3Model& m, const AnimState* a);

/* A body in one piece is the ordinary draw; a torn one is skinned with each side of every
   cut folded onto its own end of it, and drawn with the torn ends (infdeath_mod.h). */
static void m3inf_draw_pieces(int mi, const M3Draw& d, const SimObject& o, const AnimState* a,
                              int pieces, const float* ragPose)
{
    if (pieces <= 1 || !a) { m3_draw(mi, d); return; }
    infdeath_torn_begin(mi, o, *a, ragPose);
    m3_draw(mi, d);
    infdeath_torn_end(mi);
}

bool m3inf_draw_as(const SimObject& o, const AnimState* a, bool corpse);

static bool m3inf_draw(const SimObject& o)
{
    std::map<int, AnimState>::iterator ai = g_anim.find(o.id);
    const AnimState* a = (o.id >= 0 && ai != g_anim.end()) ? &ai->second : NULL;
    return m3inf_draw_as(o, a, false);
}

bool visible(const SimObject& o);

int inf_engine_count(const SimObject& o);

void draw_sprite(const SimObject& o, size_t idx);

/* TC01..TC05 tree clumps: the cartridge genuinely has NO model for them.

   Proof, all read out of the EU ROM, not inferred:
   1. The TerrainTypeClass registration chain (ROM 0x018CE30, ctor 0x801EAC0C) passes a
      per-theater model index triple for each of the 32 terrain types; T01 gets 103/103,
      ROCK1..7 get 124..130 (both calibrate the extraction) and TC01..TC05 pass -1 for
      DESERT, TEMPERATE and WINTER alike. The triple lands at record +0x26/+0x28/+0x2A
      and theater init copies the active one to record word 0.
   2. The ScriptModels-aware model-table walk (the old walk only accepted node pointers
      inside GameModelsGeometry) resolves ten previously "missing" slots, but every one
      is a mesh the pack already carries (TMPL, FACT, SAM, ...). No clump mesh anywhere.
   3. The console's own missions place the clumps: the ROM's compressed SCG01EA.INI
      (archive dir 0x0460540, method-0x22) decompresses to a [TERRAIN] section that
      matches the DOS CD's cell for cell, TC02 at 48,47 included.
   4. TerrainClass::Read_INI (RAM 0x80047440) creates exactly ONE object per INI line
      via From_Name + the 0x80046868 ctor. There is no clump-to-trees expansion.
   So the real N64 renders these clumps as NOTHING: the footprint blocks movement and
   no pixels are drawn. The faithful default here is the same: invisible, plus one
   honest report line per clump so absence never reads as a silent bug.

   --clumptrees is the OPT-IN presentation alternative: a COMPOSITION (not console
   behavior, and labelled so in the log) that plants one single-tree mesh per occupied
   cell of the clump's own footprint. Under Enhanced a clump with a remaster of its own
   (game/ebld/TC0N_TEM.ebld: the approved trees composed as the 1995 art pastes them) is
   drawn whole from it instead, at its centre coordinate (ebld_terr.h, clump_draw_whole). The footprints below are the engine's occupy
   lists (tdata.cpp _List000110 etc.), byte-identical in the ROM at 0x801C7988+. */

struct ClumpCell { signed char dx, dy; };
struct ClumpDef  { const char* type; int n; ClumpCell at[6]; };
extern const ClumpDef CLUMPS[5];
/* g_clumpTrees is defined with the shared foliage renderer. */
extern int  g_nInvisible, g_nComposed;
extern int  g_nClumpModel;   /* clumps drawn whole from a model of their own */
extern int  g_nNoCartType;
extern int  g_nVShadow;      /* vehicle/aircraft ground shadows actually drawn */

/* ---- STRUCTURES THE CARTRIDGE HAS NO TYPE FOR --------------------------------------
   The N64 keeps its buildable and civilian structures in ONE static 64-record array in
   the CodeOverlay, records 0xAC bytes, the four-character name inline at record offset
   0, first record TMPL at ROM 0x165FDC. It is the same array unit_models.json derives
   every structure's model_index from. Read end to end it holds exactly these 64 names:

     TMPL EYE WEAP GTWR ATWR OBLI GUN FACT PROC SILO HPAD HQ SAM AFLD NUKE NUK2
     HOSP BIO PYLE HAND FIX V01..V37 MISS SBAG CYCL BRIK BARB WOOD

   ARCO, the 1995 game's civilian oil derrick, is NOT in it, and the cartridge therefore
   has no model, no armour and no footprint for one. The cartridge nevertheless ships the
   DOS scenario files VERBATIM, and one of them still places an ARCO:

     SCB10EA.INI:435   059=Neutral,ARCO,252,1197,0,None

   That is the ONLY such line in the whole 36-mission campaign -- all 51 other structure
   names the campaign places are in the array. The console's own INI parser cannot match
   the name against the array, so the console creates nothing there and the map has no
   derrick on it.

   Our brain is Vanilla Tiberian Dawn, which knows ARCO perfectly well, so it DOES create
   the building and hands it to us. Drawing it as a fallback box is wrong twice over: the
   console shows nothing there, and a magenta debug box has no business in a build. So we
   draw nothing, and count it separately from the fallbacks so the coverage line never
   pretends the object was resolved.

   REGISTERED DIVERGENCE (known-gap notes): the object still EXISTS in our sim, so it
   occupies its cell and can be shot, where the console has no object at all. Fixing that
   properly means dropping unknown structures at scenario load, which is a brain-side
   change, not a renderer one. */
static bool cart_lacks_structure_type(const SimObject& o)
{
    return o.kind == K_BUILDING && !strcmp(o.type, "ARCO");
}

extern std::set<std::string> g_ncSeen;
void nocarttype_log(const SimObject& o);

static const ClumpDef* clump_def(const char* type)
{
    for (int i = 0; i < 5; i++)
        if (!strcmp(CLUMPS[i].type, type))
            return &CLUMPS[i];
    return NULL;
}

int place_own_wall_kind(int cellx, int celly);

/* How much of the ground at a world point the player can see: 1 in the open, 0 under full
   shroud, by the same reading the meshes are darkened with. The modern placement grid
   fades with it. */
static float place_ground_seen(float wx, float wz)
{
    if (g_objShroud) return 1.0f - shroud_env_at(wx, wz);
    return shroud_cell_hidden((int)floorf(wx), (int)floorf(wz)) ? 0.0f : 1.0f;
}

/* A structure's footprint covers this cell, by the map refresh_objects stamps every tick
   (the BSIZE rectangle of every building it read). The modern placement grid paints
   these amber. A cell under shroud answers no, for the reason place_blocker_name gives. */
static int place_cell_structure(int cellx, int celly)
{
    if (cellx < 0 || celly < 0 || cellx >= g_gridW || celly >= g_gridH) return 0;
    if (shroud_cell_hidden(cellx, celly)) return 0;
    return g_bldOccNow[celly * g_gridW + cellx] ? 1 : 0;
}

const char* place_blocker_name(int cellx, int celly);

/* Deterministic tree pick per world cell, so a clump neither shimmers frame to frame
   nor plants four clones. All four types carry conf=2 meshes in both theater packs. */
const char* clump_tree_type(int cellx, int celly);
static int clump_tree_mesh(int cellx, int celly)
{
    const char* t = clump_tree_type(cellx, celly);
    std::map<std::string, PackType>::iterator it = g_pack.type.find(t);
    if (it == g_pack.type.end() || it->second.conf < 1)
        return -1;
    return it->second.mesh;
}

/* The two forward-declared halves the ground-normals pass reaches, which is compiled
   before ClumpDef is complete. */
static int clump_def_count(const ClumpDef* cd) { return cd ? cd->n : 0; }
/* A CELL OF A CLUMP IS DRAWN ONLY IF THAT CELL IS: a clump whose origin stands inside the
   map can have a cell in the always-hidden edge ring, and the ring stays black. The same
   two tests a placed single tree gets, applied per cell rather than to the clump's
   origin. */
static bool clump_cell_drawn(int cellx, int celly)
{
    return cell_shown(cellx, celly) && !shroud_cell_hidden(cellx, celly);
}
SimObject clump_part(const SimObject& o, int cellx, int celly);
static SimObject clump_part_n(const SimObject& o, const ClumpDef* cd, int c)
{
    return clump_part(o, o.cx + cd->at[c].dx, o.cy + cd->at[c].dy);
}

/* ONE LINE PER CLUMP DRAWN WHOLE, the first time the lit pass draws it: its cell, the
   engine's centre coordinate and the anchor draw_mesh last stood the model on, read back
   out of draw_mesh (g_meshAnchorX, Z), never recomputed beside it, so a gate can hold the
   model to the clump's own point. */
extern std::set<std::string> g_clumpWholeSeen;
void clump_whole_log(const SimObject& o);

/* One report line per missing-model terrain instance, first time it is drawn. The
   legibility rail: absence must explain itself. */
extern std::set<std::string> g_terrainMissSeen;
void terrain_missing_log(const SimObject& o, const char* how);

/* Is this object drawable as a real N64 mesh? Low-confidence mappings deliberately are
   NOT: drawing a wrong model silently would be worse than an honest box. */
/* HOW HIGH AN AIRCRAFT IS DRAWN, in cells.
   AircraftClass::Altitude runs 0..FLIGHT_LEVEL, which is 24 (aircraft.h:83), and the
   cartridge converts it to world units by multiplying by TEN LEPTONS: its overlay arm
   lifts the health bar and the pip row by `Altitude * 10` for RTTI_AIRCRAFT and by
   nothing for anything else (ROM 0x1727B8 and 0x17645C). So a fully airborne aircraft
   flies 240 leptons up, which is 0.9375 of a cell. The same number lifts the MESH, the
   bar and the pips, because on the console they are one object's worth of geometry at
   one height; computing it twice is how they drift apart.
   Zero for every other kind, so callers can add it unconditionally.

   AND THE DECK IT IS PARKED ON, because Altitude alone is measured from the GROUND. The
   engine has no third dimension, so a helicopter docked on a helipad reports Altitude 0
   and would be drawn standing in the terrain UNDER the pad rather than on the pad's
   landing plate -- 41 percent of an Orca's body below the surface. o.deck carries that
   plate's height, read off the building's own mesh once per tick.

   IT IS FADED OUT OVER THE CLIMB rather than simply added, and that is what keeps the
   picture free of steps. Added flat, a craft would sit a seventh of a cell too high at
   cruise and drop that far the moment it crossed off the pad's cells; applied only at
   Altitude 0, it would pop the same distance on the first tick of every takeoff. Faded,
   the value at Altitude 0 is exactly the plate, the value at FLIGHT_LEVEL is exactly the
   cartridge's 0.9375 with the deck term gone, and an aircraft with no deck under it is
   unchanged BY THE DECK TERM at every altitude.
   THAT SENTENCE USED TO END "every aircraft in flight, every helicopter landed on open
   ground, and every fixed wing always -- is unchanged at every altitude", and the stand
   term below made the second of those three false: a helicopter landed on open ground is
   exactly the case o.stand exists for, and it is the only case that moves. In flight and
   fixed wing are still true, because stand fades out over the climb on the same curve the
   deck does. One residue, stated rather than hidden:
   Process_Take_Off gives the craft speed at Altitude 16 (aircraft.cpp:2762-2766), so
   about a third of the deck is still in the number for the tick it leaves the pad, worth
   roughly a twentieth of a cell.

   The deck belongs HERE and not at the draw sites, for the reason stated above it: the
   hull, the transport door, the health bar, the pip row and the shatter all take their
   height from this one helper, and a second place to compute it is a place for them to
   disagree.

   AND THE STEP IT IS PARKED AGAINST, for a craft standing on the ground rather than on a
   plate. o.stand is what keeps a landed helicopter out of a hard rise in the terrain
   beside it, and aircraft_stand_resolve carries the whole account of why it exists. It
   takes the same fade for the same reason, and the two terms can never both be non-zero:
   a craft that has a deck is skipped by that resolver. */
/* A SHIP'S HEIGHT ON THE SEA (ship_swell_heave above): its draft under the anchor and the
   swell's heave, and nothing where the cartridge's models are drawn. Riding alt_lift, it
   reaches every place a ship is put: its model, its pick box, its muzzles and missiles,
   its selection brackets and the first frame of its wreck. A deck rider takes it too
   (wobble_of: the carrier's mode). Tiberian Dawn's hovercraft rides on its cushion, so it
   and its riders heave and lean with the swell without sitting down in the water. */
static float ship_ride(const SimObject& o)
{
    if (!ship_swell_on() || wobble_of(o) != WOBBLE_SHIP) return 0.0f;
    const bool cushion = !g_raModule && (!strcmp(o.type, "LST") || o.ylift > 0.0f);
    return ship_swell_heave(o.wx, o.wz) - (cushion ? 0.0f : SHIP_DRAFT);
}

float flight_floor_at(float wx, float wz);
struct FlightFloor { int frame; float prev, cur; };
extern std::map<int, FlightFloor> g_flightFloor;
float flight_floor(const SimObject& o);

/* ---- fallback forensics ------------------------------------------------------------
   One line per (type, cell) the first time that fallback is actually DRAWN, so a run's
   stderr enumerates exactly which objects were on screen as a coloured box, and where.
   Deduplicated or a 15 Hz run would print thousands. */
extern std::set<std::string> g_fbSeen;
void fallback_log(const SimObject& o, const char* how);

/* ---- CLOAK -----------------------------------------------------------------------------
 *
 * The draw alpha for a cloaking unit, 0..1, or CLOAK_HIDDEN for "draw nothing at all".
 *
 * THE LADDER IS THE CARTRIDGE'S. UnitClass::Draw3D at RAM 0x80013C68 masks a two-bit cloak
 * state out of the object, clamps the device's stage to 38 (the engine's own
 * MAX_UNCLOAK_STAGE), computes a fade from it and enqueues the model through the stealth
 * enqueue at RAM 0x8004A2E8, which the consumer turns into a constant per-object alpha on a
 * translucent material:
 *
 *     CLOAKING   (1)  alpha = 1 - stage/38     fading out       RAM 0x80013D18..0x80013D38
 *     UNCLOAKING (3)  alpha =     stage/38     fading back in   RAM 0x80013D44..0x80013D5C
 *     CLOAKED    (2)  a constant alpha for one side, nothing at all for the other
 *                                                               RAM 0x80013D60..0x80013D6C
 *
 * WHICH SIDE SEES A FULLY CLOAKED TANK IS OURS, AND DELIBERATELY NOT THE ROM'S ANSWER. The
 * console picks that arm from a bit at 0x10 which has NOT been decoded: it is as consistent
 * with IsSelected as with "belongs to the viewer", and reading it the first way would hide
 * the player's own unselected Stealth Tank from the player, which is worse than the bug being
 * fixed. So the arm is taken on OWNERSHIP, which this renderer already knows for certain, and
 * that is recorded here as ours rather than dressed up as a decode.
 *
 * SO IS THE SHARE THE PLAYER'S OWN CLOAKED TANK IS DRAWN AT. The cartridge's constant is
 * 0.80, and at 0.80 the player's own cloaked tank read as a tank that had not cloaked at
 * all: its colours, its outline and its shadow all still there, a little darker and bluer.
 * The 1995 engine draws it SHADOWY instead (Visual_Character, Techno_Draw_Object): none of
 * its colours, the ground under its shape darkened through Map.FadingShade (the palette
 * taken 150/256 of the way to black) and shimmering. So the player's own is drawn at 0.40,
 * darkened toward a dark blue-grey (CLOAK_GHOST_R/G/B, cloak_tint) rather than lightened
 * toward a pale blue: a dark see-through ghost, the ground plainly showing
 * through it. Its shadow plate takes the same share. Under Enhanced the screen door shows
 * six cells of sixteen, the ground under its shape is darkened as well (CLOAK_GHOST_SHADE)
 * and the 1995 shimmer is drawn through it (fx_cloak_shimmer_apply). The 0.40 is the
 * share a Rally draws the player's own cloaked racer at.
 *
 * THE PLAYER'S OWN TANK NEVER LEAVES ITS GHOST, AND THAT IS OURS TOO. Read literally, the
 * ladder takes the player's tank down to nothing as it cloaks, then jumps it up to the
 * constant once the engine calls it cloaked, and drops it back to nothing on the first
 * frame of uncloaking: two pops on every cycle, the one tank on the map the player is
 * watching. So the player's own fades from solid to the ghost's share over the same 38
 * stages, holds it, and fades back from it, and its darkening (cloak_tint) comes and goes
 * on the same ramp. Another house's tank keeps the ladder exactly.
 *
 * A constant per-object alpha on a see-through draw (cloak_draw_ghosts), and a fully
 * cloaked enemy is simply not submitted, which costs nothing anywhere. */
static const float CLOAK_HIDDEN = -1.0f;
static const float CLOAK_MAX_UNCLOAK_STAGE = 38.0f;   /* the engine's MAX_UNCLOAK_STAGE */
static const float CLOAK_OURS_ALPHA = 0.40f;          /* the player's own ghost (above) */
/* the colour the player's own ghost is multiplied toward, fully cloaked: a dark blue-grey */
static const float CLOAK_GHOST_R = 36.0f, CLOAK_GHOST_G = 42.0f, CLOAK_GHOST_B = 58.0f;

static bool cloak_ours(const SimObject& o)
{
    return g_playerHouse[0] && !strcmp(o.house, g_playerHouse);
}

/* A RALLY'S OWN CLOAKED RACER KEEPS THE LOOK IT WAS TUNED WITH. A Rally draws the player's
   cloaked racer itself, at a constant 0.40 over the picture (rly_draw_ghosts), and under
   that blend its door and its tint are still the ones here: the door at 0.80 and the tint
   toward a pale blue, which together read as a faint blue racer. The dark ghost and the
   shimmer are the Stealth Tank's; drawn under the Rally's own blend they would leave the
   racer at a sixth of itself. */
static const float CLOAK_RALLY_ALPHA = 0.80f;
static const float CLOAK_RALLY_R = 170.0f, CLOAK_RALLY_G = 205.0f, CLOAK_RALLY_B = 240.0f;
static bool cloak_rally_ghost(const SimObject& o)
{
    return g_rlyDraw && rly_defer_opaque(o);
}
/* the colour the player's own ghost is multiplied toward, fully cloaked */
static void cloak_tint_toward(const SimObject& o, float* r, float* g, float* b)
{
    const bool rally = cloak_rally_ghost(o);
    *r = rally ? CLOAK_RALLY_R : CLOAK_GHOST_R;
    *g = rally ? CLOAK_RALLY_G : CLOAK_GHOST_G;
    *b = rally ? CLOAK_RALLY_B : CLOAK_GHOST_B;
}

float cloak_depth(const SimObject& o);

float cloak_alpha(const SimObject& o);

/* How much of the player's own ghost's darkening a tank wears, 0 to 1, on the same ramp. */
static float cloak_tint(const SimObject& o)
{
    return (o.kind == K_UNIT && o.cloak != 0 && cloak_ours(o)) ? cloak_depth(o) : 0.0f;
}

bool cloak_light_share(const SimObject& o, float w[3]);

/* A CLOAKING VEHICLE IS DRAWN SEE-THROUGH. cloak_alpha gives the share of it that shows:
   fading out as it cloaks, in as it uncloaks, and the player's own cloaked tank at the
   ghost's share. Before, only "hidden or not" was ever asked, so a Stealth Tank
   stood solid through its whole fade and then blinked out. HOW it is drawn see-through
   depends on whether the light pass relights the picture afterwards (cloak_screen_now). */
static bool cloak_ghost(const SimObject& o)
{
    if (o.kind != K_UNIT || o.cloak == 0) return false;
    const float a = cloak_alpha(o);
    return a >= 0.0f && (a < 0.999f || cloak_tint(o) > 0.0f);
}
extern int g_cloakGhosts;   /* drawn by the last frame, for doscloakprobe */

/* UNDER ENHANCED, A SCREEN DOOR, NOT A BLEND. The light pass relights every pixel by what
   the targets drawn after the colour say it is (the normals and their class, the console's
   baked shade, the specular maps; ebld_aux_pass names them), and a blended pixel is two
   things at once that it can light as only one. Lit as the tank, the ground showing
   through it was lit as painted steel, and the fading tank read as a dark silhouette at
   its faintest (a tank blinking off and back on as a dark shape); lit as the ground, the
   tank showing was lit as grass and came out pale, a pop the moment it began to cloak.
   So under the light pass the tank is drawn solid, into the colour and every target alike,
   on that share of the screen's pixels (an ordered 4x4 pattern, cloak_screen_door), and
   each pixel is lit as what it is. The pattern moves every frame the temporal blend
   draws, which averages it into the share; without the blend it stays a fine screen
   door. Without the light pass (N64, the chain off) nothing relights the picture, and
   cloak_draw_ghosts blends the tank over what is behind it at its share instead.
   THE DOOR NEEDS ITS STAND-IN PROGRAM (cloak_door_prog), because the colour passes draw
   the tank with no program of their own. A driver that cannot build it would otherwise
   draw the tank solid there, through its whole cloak, while the targets drawn after
   carried the door: a Stealth Tank that never cloaks. Such a driver takes the blend
   instead, which is the fade with its faint steps lit as steel, and still a fade. */
static bool cloak_screen_now(void)
{
    return g_fxActive && (g_fx.relight_on || fx_unified_lighting()) && cloak_door_prog() != 0;
}
static bool defer_ghost(const SimObject& o)
{
    return (g_rlyDraw && rly_defer_opaque(o)) || (cloak_ghost(o) && !cloak_screen_now());
}

/* The screen door for a share a (0..1): how many of the 4x4 pattern's sixteen cells show,
   and the turn its thresholds take this frame (CLOAK_DOOR_GLSL draws it). Under the
   temporal blend the thresholds turn every frame, by the frame's count with its four bits
   reversed, so each pixel is lit on its share of frames and any few frames in a row are
   spread over the whole cell; the blend averages them towards the share. Measured over a
   still's settle frames, that order leaves the least pattern of the sixteen strides and
   orders tried (0.16 of a level against 0.41 for a plain count, 0.53 for alternating
   halves). */
static void cloak_screen_door(float a, float* cells, float* turn)
{
    const unsigned f = fx_taa_live() ? (g_fxTaaFrame & 15u) : 0u;
    *cells = (float)(int)(a * 16.0f + 0.5f);
    *turn = (float)(int)(((f & 1u) << 3) | ((f & 2u) << 1) | ((f & 4u) >> 1) | ((f & 8u) >> 3));
}

/* uDoor on a program, which need not be the one bound when this is called (a draw
   inside the door's scope may have bound another): glUniform writes to the bound one. */
static void cloak_door_set(GLuint prog, float x, float y)
{
    GLint cur = 0;
    glGetIntegerv(GL_CURRENT_PROGRAM, &cur);
    if ((GLuint)cur != prog) fx_glUseProgram(prog);
    fx_set2f(prog, "uDoor", x, y);
    if ((GLuint)cur != prog) fx_glUseProgram((GLuint)cur);
}

/* Around one object's draw (draw_object_mesh, evhc_draw_object): the screen door on and
   the player's ghost's darkening on, for a cloaking vehicle under the light pass, in every pass
   but the cartridge's plate, and nothing for anything else. The door goes on the program
   the pass has bound (every program a cloaking vehicle is drawn with there carries
   CLOAK_DOOR_GLSL), or, where the pass draws with fixed function, on the stand-in that
   takes its place for the draw (cloak_door_prog). Nested draws of one object (the
   cartridge path handing on to the remastered model) set it once. */
extern int g_cloakScreenDepth;
struct CloakScreen {
    bool on, own;
    GLuint prog;
    unsigned char tr, tg, tb;
    CloakScreen(const SimObject& o, int pass) : on(false), own(false), prog(0), tr(0), tg(0), tb(0)
    {
        if (g_cloakScreenDepth > 0 || pass == MODE_SHADOW || !cloak_ghost(o) || !cloak_screen_now())
            return;
        on = true;
        g_cloakScreenDepth++;
        float cells = 16.0f, turn = 0.0f;
        cloak_screen_door(cloak_alpha(o), &cells, &turn);
        GLint cur = 0;
        glGetIntegerv(GL_CURRENT_PROGRAM, &cur);
        if (cur) {
            prog = (GLuint)cur;
            fx_set2f(prog, "uDoor", cells + 1.0f, turn);
            /* a program with no door draws the tank solid in its pass: said once each,
               so a report of a tank that never cloaks can be traced to the pass */
            static std::set<GLuint> s_doorless;
            if (fx_uniform_location(prog, "uDoor") < 0 && s_doorless.insert(prog).second)
                fprintf(stderr, "cloak: program %u has no screen door; a cloaking vehicle "
                                "is drawn solid in its pass\n", (unsigned)prog);
        } else if (cloak_door_prog()) {
            own = true;
            prog = g_cloakDoorProg;
            /* what fixed function is set to do now, until draw_mesh's runs say otherwise
               (a depth-only draw binds no texture of its own) */
            GLint mode = 0;
            GLfloat scale = 1.0f;
            glGetTexEnviv(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, &mode);
            if (mode == GL_COMBINE) glGetTexEnvfv(GL_TEXTURE_ENV, GL_RGB_SCALE, &scale);
            fx_glUseProgram(prog);
            g_cloakDoorMesh = true;
            fx_set1i(prog, "uTex", 0);
            cloak_door_textured(glIsEnabled(GL_TEXTURE_2D) == GL_TRUE);
            cloak_door_scale(scale);
            fx_set2f(prog, "uDoor", cells + 1.0f, turn);
        }
        tr = g_meshTintR; tg = g_meshTintG; tb = g_meshTintB;
        /* NOT IN THE BAKE. The light pass takes each model's colour back as the colour
           drawn over the baked shade drawn here (fx_draw_mesh_bake), so a tint drawn
           into both divides itself out: the player's own cloaked tank lost all of its
           tint under Enhanced and read as a tank that never cloaked. Left out of the
           bake, the darkening stays in the colour it lights. */
        const float bt = g_meshBakePass ? 0.0f : cloak_tint(o);
        if (bt > 0.0f) {
            float gr, gg, gb;
            cloak_tint_toward(o, &gr, &gg, &gb);
            g_meshTintR = (unsigned char)(tr + (gr - tr) * bt + 0.5f);
            g_meshTintG = (unsigned char)(tg + (gg - tg) * bt + 0.5f);
            g_meshTintB = (unsigned char)(tb + (gb - tb) * bt + 0.5f);
        }
    }
    ~CloakScreen()
    {
        if (!on) return;
        if (own) {
            g_cloakDoorMesh = false;
            fx_glUseProgram(0);
        } else if (prog) {
            cloak_door_set(prog, 0.0f, 0.0f);
        }
        g_meshTintR = tr; g_meshTintG = tg; g_meshTintB = tb;
        g_cloakScreenDepth--;
    }
};

/* THE EDITOR'S VIEW TOGGLES. An editor needs to look UNDER things -- at the ground a
   building is standing on, at a shoreline a row of trees is hiding -- so it can turn
   each class off. Gated here, in the one place that already answers "is this drawn",
   so the radar and every screen-space bound agree with the picture. */
extern bool g_vShowBuildings, g_vShowUnits, g_vShowInfantry;
extern bool g_vShowTerrainObj;

/* ================================================================================== *
 *  Placement diagnostics
 *
 *  The mesh's world-space XZ box under the exact transform draw_mesh uses, so the drawn
 *  geometry can be compared against the footprint the engine declared, in cells, with no
 *  pixel-measuring in the loop.
 * ================================================================================== */

struct WorldBox { float x0, x1, z0, z1, y0, y1; bool ok; };

/* ---- THE CARTRIDGE'S OWN Dimensions().width, FOR A VEHICLE ------------------------
   The health bar's LENGTH and its SIDEWAYS STAND-OFF are both derived from one number,
   the object's dimw:  L = dimw/24 cells, and the bar's inner edge sits at wx - L/2. So
   a dimw that is too small shortens the bar AND slides it into the hull at the same
   time -- which is exactly what the project owner photographed.

   Our brain reports dimw from the 1995 UnitTypeClass::Dimensions (udata.cpp:1739,
   width = MaxSize - MaxSize/4 over the DOS SHP), and with no DOS unit art loaded that
   collapses to the MAX(largest, 8) floor: 6 for every vehicle. The cartridge computes
   it from the MODEL instead (UnitTypeClass::Dimensions RAM 0x801E9948, reading the
   per-model AABB half-extent tables at RAM 0x800EBFF8 / 0x800EBE40), giving 15 to 34
   depending on the hull.

   So compute the console's number from the mesh the renderer already has. Integer
   arithmetic throughout, because the console's is: u16 model units, then *48/1000 with
   integer division, then a floor of 8.

   UNROTATED on purpose -- this is an authored property of the model, not of the
   instance, so it must not go through mesh_world_box (which applies the facing and adds
   the terrain lift). MODE_SHADOW triangles are skipped for the same reason that
   function skips them: the shadow blob is not the object.

   Cached per mesh: it is a pure function of the mesh and the walk is not free. */
extern std::map<int, int> g_cartDimw;

int cart_dimw_for_mesh(int mi);

/* THE PER-TYPE WORLD-Z OFFSET, `Class->vtbl[+0x1C]`, in CELLS.
 *
 *  `cnc_eyes.cpp` recorded this for a long time as "never identified, so we use 0". It is
 *  identified (docs/pip-row.md section 6, RAM 0x801E62CC / ROM 0x1880BC):
 *
 *      BuildingTypeClass override:  return zHalfExtent[modelIndex] >> 3
 *      every other type class:      the base, which returns 0
 *
 *  so for units, infantry and aircraft "we use 0" was already right, and only BUILDINGS
 *  were wrong. The overlay arm adds it to the strip's world Z (`Z0 = objZ + vtbl[+0x1C]`),
 *  which pulls the health bar and the pip row TOWARD the camera by an eighth of the
 *  building's depth. Without it both strips sit inside big structures: a refinery is deep
 *  enough to swallow its own pips, which is what players reported.
 *
 *  THE UNIT-SCALE QUESTION section 6 left open does not arise, and that is worth saying
 *  because it is what kept this shut. The ROM takes an eighth of a half-extent measured in
 *  ITS units; we take an eighth of the same half-extent measured in OURS. A FRACTION of a
 *  length is scale free, so nothing has to be pinned against MODEL_SCALE first. Only the
 *  conversion of the result into cells does, and that is MODEL_SCALE's own job.
 *
 *  Cached like cart_dimw_for_mesh, and off the same walk, for the same reason. */
extern std::map<int, float> g_cartZoff;

float cart_zoff_for_mesh(int mi);

/* The offset for one object: buildings only, 0 for everything else, which is the
   cartridge's own split rather than ours. */
static float overlay_zoff(const SimObject& o)
{
    if (o.kind != K_BUILDING) return 0.0f;
    const int mi = mesh_for(o);
    if (mi < 0) return 0.0f;
    return cart_zoff_for_mesh(mi);
}

WorldBox mesh_world_box_uncached(int mi, float cx, float cz, int face);

/* Cache the complete result of the original vertex walk. Local-space extrema
   followed by translation can round differently, so neither that arithmetic nor
   the original comparison order is replaced. World position, terrain height,
   scale and facing all belong to the key. Geometry replacement changes its data
   identity/count; wave/growth writers advance gpuPoseRevision. g_groundGen changes
   on pack load/free and editor changes, including reuse of old mesh indices. */
struct MeshPickBoundsKey { uint64_t value[10]; };
struct MeshPickBoundsEntry {
    MeshPickBoundsKey key = {};
    WorldBox bounds = {};
    bool valid = false;
};
extern MeshPickBoundsEntry g_meshPickBoundsCache[4096];
extern int g_meshPickBoundsActive;
extern unsigned g_meshPickBoundsGeneration;
extern unsigned long long g_meshPickBoundsHits, g_meshPickBoundsMisses,
                          g_meshPickBoundsOff, g_meshPickBoundsChecks,
                          g_meshPickBoundsBad;

static bool mesh_pick_bounds_enabled()
{
    if (g_meshPickBoundsActive < 0) {
        const char* value = getenv("OPENCNC3D_MESH_PICK_BOUNDS");
        g_meshPickBoundsActive = !value || strcmp(value,"0") ? 1 : 0;
    }
    return g_meshPickBoundsActive != 0;
}

inline bool mesh_pick_bounds_verify_enabled()
{
    static const bool enabled = []() {
        const char* value = getenv("OPENCNC3D_MESH_PICK_BOUNDS_VERIFY");
        return value && !strcmp(value,"1");
    }();
    return enabled;
}

static uint64_t mesh_pick_bounds_float(float value)
{
    uint32_t bits;
    memcpy(&bits,&value,sizeof bits);
    return bits;
}

size_t mesh_pick_bounds_slot(const MeshPickBoundsKey& key);

bool mesh_pick_bounds_equal(const WorldBox& a, const WorldBox& b);

/* Moving objects miss the complete world-position cache. Retain the six
   source vertices that give the extrema for this exact facing, then evaluate
   those vertices with the ORIGINAL world-coordinate expressions. Keeping source
   vertices (rather than translated/scaled local bounds) preserves contraction
   and rounding at the final multiply/add. Positive finite scale makes each
   coordinate monotone; zero results, nonfinite inputs and sentinel-sized values
   use the original scan, including its signed-zero/tie behaviour. */
struct MeshPickExtrema {
    uint64_t key[8]={};
    PackVert vertex[6];
    bool valid=false,supported=false;
};
extern MeshPickExtrema g_meshPickExtrema[4096];
extern unsigned long long g_meshPickExtremaBuilds,g_meshPickExtremaHits,
    g_meshPickExtremaChecks,g_meshPickExtremaBad,g_meshPickExtremaFallbacks;
inline int mesh_pick_extrema_mode() {
    static const int mode=[](){const char* p=getenv("OPENCNC3D_MESH_PICK_EXTREMA");
        return !p?1:!strcmp(p,"verify")?2:strcmp(p,"0")?1:0;}();return mode;
}
WorldBox mesh_world_box_extrema(int mi,float cx,float cz,int face);
static void mesh_pick_extrema_dump() {
    printf("MESHPICKEXTREMA|mode=%d|builds=%llu|hits=%llu|verified=%llu|bad=%llu|fallbacks=%llu|slots=4096\n",
        mesh_pick_extrema_mode(),g_meshPickExtremaBuilds,g_meshPickExtremaHits,
        g_meshPickExtremaChecks,g_meshPickExtremaBad,g_meshPickExtremaFallbacks);
}

WorldBox mesh_world_box(int mi, float cx, float cz, int face);

void mesh_pick_bounds_dump();

bool mesh_world_centroid(int mi, float cx, float cz, int face, float* ox, float* oz);

bool launcher_follows_turret(const SimObject& o);

int turret_delta(const SimObject& o);

float draw_heading(const SimObject& o);

static float draw_turret_heading(const SimObject& o)
{
    const int mi = mesh_for(o);
    if (o.kind != K_UNIT || o.face < 0 || o.tface < 0 || g_legacy
        || mi < 0 || !mesh_has_role(mi, ROLE_TURRET))
        return (float)turret_delta(o);
    return heading_wrap(smooth_heading_of(o, true) - smooth_heading_of(o, false));
}

/* WHERE AN INFANTRYMAN'S WEAPON IS, in the sprite's own texels above the ground line.

   Infantry are BILLBOARDS, so there is no turret part to measure and muzzle_geom has
   nothing to say about them. The art does. The DOS infantry pack crops every strip to the
   union of its frames' body boxes and unifies the bottom row of the stand, walk and fire
   strips onto one FEET LINE; dosinf_draw_sprite then stands that bottom row on the
   terrain. So a frame row IS a height above the ground once it is divided by
   sprite_texels_per_unit().

   MEASURED, on the flame trooper's own firing art (E4_FIRE, 31x18 texels, 8 facings x 8
   stages): in the stage-0 frame of each facing the flame gun is the long horizontal bar
   of body pixels, and it sits on rows 9, 8, 9, 8, 9, 8, 9, 9 counting down from the top of
   the frame -- a mean 8.875 texels above the feet line. His prone firing art E4_FPRONE
   measures 9.125 the same way, so ONE number serves both poses and nothing here has to
   branch on the man's current Do.

   IN TEXELS RATHER THAN CELLS because the two camera modes scale sprites differently
   (sprite_texels_per_unit is 24 under the N64 camera and 33.94 under the old ortho one).
   A constant in cells would be right in one mode and wrong in the other. The number comes
   off the DOS art the game ships with; the N64 billboards that --nodosinf keeps are a
   comparison path and take the same height. */
static const float INF_MUZZLE_TEXELS = 8.9f;

ObjKind efx_att_objkind(int attkind);

int efx_muzzle_at(int attref, int attkind, float* wx, float* wy, float* wz);

/* ROTOR spin angle in radians. A deterministic function of the ENGINE frame (never
   wall clock: --shot must stay byte-reproducible), fast enough to read as motion at
   the 15 fps cadence.

   TWO RATES, AND THE RATIO IS THE CARTRIDGE'S. The console advances the rotor stage by
   (obj[+0x28] * k) % 10, with k = 2 (RAM 0x80097A50) while the aircraft's altitude word
   obj[+0x88] is non-zero and k = 1 (RAM 0x80097A4C) when it is zero, which is the
   console's form of the 1995 rule that a landed helicopter turns slow idling blades.
   The decode is recorded with this, along with the sibling measurement
   `40 + 10 * obj[+0x88]` that is what identifies that word as Altitude. So a grounded rotor runs at exactly HALF the
   airborne rate, and that halving is what is reproduced here. The ABSOLUTE rate is
   still ours and is not claimed to be faithful: the console's stage is a ten-frame
   index off its own counter, ours is a radian sweep off the engine frame, and only the
   2:1 relationship between the two states carries over.

   Altitude is the test the console uses, so it is the test used here. o.alt is
   AircraftClass::Altitude straight from the brain and is 0 for every other heap, which
   costs nothing: no mesh outside an aircraft carries a ROLE_ROTOR part, so the slow
   rate handed to a jeep reaches no geometry.

   The angle STEPS at the moment of touchdown and again at lift-off, because the phase is
   recomputed from the frame counter rather than accumulated. THE CONSOLE STEPS TOO, and
   that is the reason to keep it rather than an excuse: `(obj[+0x28] * k) % 10` is also
   recomputed from one free-running counter, so at the instant k flips the stage jumps
   there as well (counter 7 reads stage 4 airborne and stage 7 landed). Recomputing also
   spares this draw path the per-object phase state it does not carry, and the sweep
   already steps every 1024 frames where the mask wraps. */
static float rotor_spin(const SimObject& o)
{
    return (float)(g_engineFrame & 1023) * (o.alt == 0 ? 0.45f : 0.9f);
}

/* ---------------------------------------------------------------------------------- *
 *  The facing audit (facewatch / facedump / --dumpfacing)
 *
 *  The invariant under test: the compass direction of the DRAWN art must match the
 *  direction the object actually MOVES. The engine facing is the middleman; both sides
 *  are reported so a break can be blamed on the right link of the chain.
 * ---------------------------------------------------------------------------------- */

/* Signed shortest distance between two DirType angles, in DirType units (-128..127). */
static int dir_diff(int a, int b)
{
    return ((a - b + 128) & 255) - 128;
}

/* Lepton displacement -> DirType. x is east, y is south, 0 = north, clockwise. */
static int dir_of_disp(int dx, int dy)
{
    const double a = atan2((double)dx, (double)-dy);          /* 0 = north, cw */
    int d = (int)lround(a * 256.0 / (2.0 * M_PI));
    return d & 255;
}

int object_render_dir(const SimObject& o, char* desc, size_t dn);

void report_facing(void);

extern bool g_dumpfacing;

/* The footprint the engine gave us, as a cell-aligned rectangle in world space. It is a
   rectangle in WORLD space in both modes; what differs is what it looks like on screen.
   CAM_ORTHO projects it to the familiar C&C diamond; CAM_N64, with yaw 0, projects it to
   an upright four-sided figure whose top edge is shorter than its bottom one. Nothing
   here needs to know which. */
static void footprint_rect(const SimObject& o, float* x0, float* z0, float* x1, float* z1)
{
    *x0 = o.ex - 0.5f * (float)o.fw;
    *z0 = o.ez - 0.5f * (float)o.fh;
    *x1 = o.ex + 0.5f * (float)o.fw;
    *z1 = o.ez + 0.5f * (float)o.fh;
}

void draw_diamonds(void);

void report_placement(void);

/* ================================================================================== *
 *  Picking
 *
 *  WHY ANALYTIC AND NOT A COLOUR-ID PASS.
 *
 *  The obvious alternative is to re-render the scene with each object painted a unique
 *  flat colour and read back the one pixel under the cursor. It is more accurate: it
 *  picks per-pixel, through the cutout holes in a tree crown, and needs no per-kind
 *  fudge. It is also the wrong trade here, for four reasons that all come from the
 *  Win98/Voodoo2 target:
 *
 *    1. Readback cost. Glide's only route is grLfbLock + read + grLfbUnlock, which
 *       stalls the FIFO and drags the whole frame over the PCI bus direction the
 *       Voodoo2 is worst at. It is milliseconds, on a 60 ms frame budget, per click.
 *    2. Colour precision. The Voodoo2 frame buffer is RGB565 and dithers. Unique ids
 *       survive only if dithering is switched off for the id pass, which means a second
 *       full state change plus a second full scene traversal every click.
 *    3. It needs a frame buffer at all. Headless scripted picking, which is how this
 *       task is verified, would have to spin up a GL context and render just to answer
 *       "what is under 640,360". The analytic path answers that from the object list
 *       alone, so the pick test runs with no window and no driver.
 *    4. The sim, not the pixels, is the authority. The engine already knows every
 *       object's footprint in cells; a screen-space test against that footprint is
 *       closer to what the original game did than sampling our own rendering of it.
 *
 *  So: project each object's bounding volume to a screen rectangle and hit-test that.
 *  The rectangles are not invented per kind, they are the actual drawn geometry:
 *    - mesh objects: the 8 corners of the mesh's world-space AABB, the same box
 *      --diamonds already draws in magenta;
 *    - infantry and tree billboards: the exact quad draw_sprite emits, which is axis
 *      aligned on screen by construction;
 *    - fallback boxes: the box draw_box emits.
 *  Only the tie-break is policy: units and infantry beat buildings, buildings beat
 *  terrain, and within a class the front-most (later in painter order) wins, exactly
 *  the object whose pixels are on top.
 * ================================================================================== */

/* The object's silhouette on screen, as an 8-sided convex bound (an 8-DOP).

   Three primitives were tried against the same set of real clicks on SCB01EA:

     bounding RECTANGLE of the mesh's world box  ..... 5 of 8 clicks correct
     convex HULL of the projected world box  ......... 6 of 8
     8-DOP over the mesh's actual VERTICES  .......... 8 of 8

   The rectangle is roughly twice the area of the shape it bounds under this camera, so
   bare sand up-and-left of a village house counted as a hit on that house. The box hull
   fixes that but still bounds the BOX, and a tree's box is mostly empty air: a click on
   a rock one cell away from a tree selected the tree.

   The 8-DOP is the furthest the real geometry reaches along eight screen directions. It
   costs one pass over the mesh's vertices to build, which is why picking is two-stage:
   reject cheaply against the projected world box first, then walk the vertices of only
   the two or three objects that survive. Testing a point against a built DOP is eight
   multiply-adds, so this stays affordable on the Pentium the Voodoo2 will be bolted to. */

void begin_overlay(int fbw, int fbh);
/* The controller (eyes_pad.cpp): its order and build wheels, and the selection frame that
   stands in for the pointer on the map. */
void pad_draw_wheel(int fbw, int fbh);
bool pad_frame_on(void);
void pad_draw_frame(int fbw, int fbh);
void pad_script(const char* arg, int fbw, int fbh);
void pad_frame_script(const char* arg, int fbw, int fbh);
void pad_before_events(bool live, int w, int h, float sx, float sy);
void pad_after_events(bool sim_over, bool live, int w, int h, float sx, float sy);
/* and the picture while a mission loads */
struct GameOpts;
void boot_screen(float share);
void boot_screen_begin(SDL_Window* win, const GameOpts* o);
void boot_screen_end(void);
/* Defined in unitcard_mod.h, included far below: is this point on the unit card, and
   a left press on it. Every ladder that decides what a press or a pointer means asks
   uc_over before it reaches the map, for the same reason it asks sb_over_panel. */
static bool uc_over(float col, float row, int fbw, int fbh);
bool uc_click(float col, float row, int fbw, int fbh);
/* Defined in edit_mod.h, included far below: is this point on the editor's own
   chrome? update_cursor needs it, and --edit switches the game's own sidebar off,
   so sb_over_panel cannot answer for the editor. */
bool edit_over_chrome(float mx, float my, int fbw, int fbh);
void end_overlay(void);
const char* kind_name(ObjKind k);

extern const float DOPX[8];
extern const float DOPY[8];

struct ScreenPoly {
    float d[8];                /* max of dot(dir_i, point) over the object */
    float c0, r0, c1, r1;      /* AABB, for the quick reject and the area tie-break */
    bool  ok;
};

static void dop_reset(ScreenPoly* s)
{
    for (int i = 0; i < 8; i++) s->d[i] = -1e30f;
    s->ok = false;
}

static void dop_add(ScreenPoly* s, float col, float row)
{
    for (int i = 0; i < 8; i++) {
        const float v = col * DOPX[i] + row * DOPY[i];
        if (v > s->d[i]) s->d[i] = v;
    }
    s->ok = true;
}

/* Add a WORLD point. Under perspective a point behind the camera has no screen position
   at all -- its projection lands on the far side of the screen, mirrored -- so it is
   dropped instead of poisoning the bound. An object with every point behind the camera
   ends up with ok = false and is unpickable, which is correct: it is not on screen. */
static void dop_add_world(ScreenPoly* s, float wx, float wy, float wz, int fbw, int fbh)
{
    float col, row;
    if (!project_point(wx, wy, wz, fbw, fbh, &col, &row)) return;
    dop_add(s, col, row);
}

void dop_finish(ScreenPoly* s);

static bool poly_contains(const ScreenPoly& s, float col, float row)
{
    if (!s.ok) return false;
    if (col < s.c0 || col > s.c1 || row < s.r0 || row > s.r1) return false;
    for (int i = 0; i < 8; i++)
        if (col * DOPX[i] + row * DOPY[i] > s.d[i] + 0.5f) return false;
    return true;
}

static float poly_area(const ScreenPoly& s)
{
    return (s.c1 - s.c0) * (s.r1 - s.r0);
}

/* An interior point of the silhouette. Used only by the test harness, to aim a click at
   the middle of a known object. */
static void poly_centre(const ScreenPoly& s, float* col, float* row)
{
    *col = (s.c0 + s.c1) * 0.5f;
    *row = (s.r0 + s.r1) * 0.5f;
}

ScreenPoly screen_poly_of_world_box(const WorldBox& b, int fbw, int fbh);

ScreenPoly screen_poly_of_mesh(int mi, float cx, float cz, int face,
                                      int fbw, int fbh, float lift = 0.0f);

ScreenPoly screen_poly_of_billboard(float bx, float bz, float wid, float hgt,
                                           int fbw, int fbh);

bool infantry_quad_size(const SimObject& o, float* wid, float* hgt);

/* Implemented beside the original 2D shape loader. Classic picking must use the
   sprite on the screen, including the upper half of an infantry frame. */
ScreenPoly dos2d_object_screen_poly(const SimObject& o, int fbw, int fbh);
bool gun_ra_screen_poly(const SimObject& o, int fbw, int fbh, ScreenPoly* out);
static bool gun_ra_sprite_fallback(const SimObject& o);
/* Implemented beside the 3D modes' Red Alert cards (ra3d_sprites_mod.h). */
bool ra3d_infantry_figure(const char* type, float* south, float* side,
                                 float* wid, float* hgt);
static int ebld_ra_pick_mesh(const SimObject& o);

/* `coarse` asks for the cheap world-box bound instead of the exact vertex silhouette.
   pick_at uses the coarse one to reject, then the exact one to decide. */
/* THE PICK SILHOUETTE READS ENGINE TRUTH, NEVER THE DRAWN POSITION.
   Today those are the same number, so every line below that changed wx/wz to ex/ez is a
   no-op and no gate moves. It stops being a no-op the moment movement smoothing is on,
   and THAT is why it is done first and separately: o.wx is about to become a position
   that lies by up to one engine tick, and a click must still select the unit the ENGINE
   thinks is there and hand the ENGINE's cell to BrainInput. A player clicking a smoothed
   silhouette would select by one truth and order by another, and the disagreement would
   be at its worst exactly when it is least forgivable: on a fast unit under fire.
   o.ex/o.ez is the engine's own footprint centre and is never smoothed. */
/* Enhanced vehicles are picked at their rendered pose, including the current
   interpolated position, slope lean, turret and moving parts. Engine identity and
   target cells still come from the selected SimObject. A cartridge proxy or the
   last integral engine position is not the silhouette the player is aiming at. */
bool evhc_screen_poly(const SimObject& o, int fbw, int fbh, bool coarse,
                              ScreenPoly* out);

ScreenPoly object_screen_poly(const SimObject& o, int fbw, int fbh, bool coarse);

float paint_depth(const SimObject& o);

int pick_class(const SimObject& o);

struct PickInfo {
    int   index;        /* into g_objects, -1 = nothing */
    int   cellX, cellY; /* the ground cell under the click, always filled in */
    float wx, wz;       /* the exact ground point, in cells */
    bool  onMap;
};

/* WALLS AND THE SELL CURSOR. Walls are OVERLAY cells, so they live in g_walls and in no
   heap pick_at walks -- which is why the project owner could not sell one: with nothing picked, the
   sell click fell straight through to "no own building here" and never asked the engine
   anything at all. The 1995 game reaches them the other way round: display.cpp:3306-3313
   falls through from "no sellable object here" to the CELL under the pointer.

   OWNERSHIP IS LOAD-BEARING AND IS NOT OURS TO GUESS. CellClass::Owner is HOUSE_NONE for
   every wall a scenario paints into [OVERLAY] and is set only for a wall the player BUILT
   (overlay.cpp:243), which is exactly the test HouseClass::Sell_Wall makes
   (house.cpp:4715). So the walls already standing on a shipped map do not sell here, and
   they did not sell in 1995 either. */
static const WallCell* wall_at(int cx, int cy)
{
    for (size_t i = 0; i < g_walls.size(); i++)
        if (g_walls[i].x == cx && g_walls[i].y == cy)
            return &g_walls[i];
    return NULL;
}

const WallCell* sellable_wall_at(int cx, int cy);

PickInfo pick_at(float col, float row, int fbw, int fbh);

void probe_at(float col, float row, int fbw, int fbh);

/* A crosshair burned into the overlay at a screen pixel, so a screenshot can show
   exactly which pixel a scripted click used. */
extern std::vector<float> g_marks;      /* col, row pairs */

void draw_marks(int fbw, int fbh);

/* ---- selection ------------------------------------------------------------------- */

/* SimObject::id is the slot in the object's OWN heap, so building 2, infantry 2 and tree
   2 all exist at once. Selection therefore has to key on (kind, id), never on id alone:
   with the plain id, selecting one village house also bracketed an unrelated tree. */
static int sel_key(const SimObject& o) { return (int)o.kind * 100000 + o.id; }

extern std::vector<int> g_selected;

static bool is_selected(const SimObject& o)
{
    if (o.id < 0) return false;
    const int k = sel_key(o);
    for (size_t i = 0; i < g_selected.size(); i++)
        if (g_selected[i] == k) return true;
    return false;
}

static void select_add(const SimObject& o)
{
    if (o.id >= 0 && !is_selected(o)) g_selected.push_back(sel_key(o));
}

/* The lift of the bracket off the terrain under each corner, in cells. */
static const float SEL_LIFT = 0.09f;

void bracket_trim_overhang(const SimObject& o, float* z0);

void sel_bracket_rect(const SimObject& o, float* bx0, float* bz0,
                             float* bx1, float* bz1);

void draw_selection(void);

/* ================================================================================== *
 *  PLAY: selection and orders
 *
 *  This is the layer that turns a mouse into a Command & Conquer. Three rules hold it
 *  together and none of them may be shortcut:
 *
 *  1. The renderer decides WHAT was clicked, because only the renderer knows what is on
 *     screen. The pick is done against the drawn silhouette (see pick_at), so the answer
 *     matches the pixels the player aimed at.
 *
 *  2. The BRAIN owns the selection and every order. We never move a unit ourselves and
 *     we never keep our own idea of what is selected: after any selection change we read
 *     the engine's CurrentObject list back and mirror it. If the engine refuses a click
 *     (a rock, a tree) the brackets do not appear, because nothing was selected.
 *
 *  3. Cells, not pixels, cross the boundary. Our screen pixels mean nothing to the
 *     engine; the cell does. engine_pixels_for_cell() is the only translator.
 * ================================================================================== */

bool engine_pixels_for_cell(int cell_x, int cell_y, int* px, int* py);

bool engine_pixels_for_object(const SimObject* o, int tx, int ty, int* px, int* py);

int dll_type_of(ObjKind k);

static bool is_players(const SimObject& o)
{
    return g_playerHouse[0] && !strcmp(o.house, g_playerHouse);
}

/* Commandable: something the player owns that the engine will accept a selection for. */
static bool selectable_by_player(const SimObject& o)
{
    return o.id >= 0 && is_players(o) && dll_type_of(o.kind) != UNKNOWN;
}

/* ---- the Gap Generator's range ring ------------------------------------------------
   While the player has a Gap Generator of their own selected, a thin ring shows how far it
   jams: Red Alert draws nothing for the owner (the jammed cells are shrouded for every OTHER
   house, and the owner's own map is untouched), so without it the reach of the gap could
   not be seen at all. The ring is new presentation; nothing is drawn for any other house's
   generator and the shroud the other houses see is the engine's, unchanged. Every mode:
   draw_gap_rings in the 3D ones, dos2d_gap_rings in Classic.

   THE BUILDING. MapClass::Jam_From jams each cell whose centre lies within GapShroudRadius
   cells of the centre of the cell holding the building's Center_Coord (ex/ez, which the
   brain exports exactly). For the 1x2 Gap Generator that is its TOP cell (CenterOffset
   for BSIZE_12 is 0x80,0xFF), so the ring is centred there, half a cell above the
   footprint's middle, as the jam is. The engine measures with its own Distance(), whose
   octagon reaches 0.94 of the radius on a diagonal, so the cells just inside the ring on a
   diagonal stay unjammed; the ring is the radius, not the cell set.

   THE MOBILE GAP GENERATOR. It jams a fixed patch round the cell it stands in
   (_GapShroudXTable/_GapShroudYTable in unit.cpp, 31 cells: five across, seven down), not a
   radius. The ring is drawn at three cells, centred on the vehicle as it is drawn, which
   takes in every cell of the patch but the four at (+-1,+-3) and adds the two at (+-3,0). */
static const int   GAP_RADIUS_1996 = 10;   /* RULES.INI [General] GapRadius */
static const float MGG_RING_CELLS  = 3.0f;

static int gap_radius_cells(void)
{
    const int r = BrainGapRadius ? BrainGapRadius() : GAP_RADIUS_1996;
    return r > 0 ? r : 0;
}

bool gap_ring_of(const SimObject& o, float* cx, float* cz, float* r);

/* What the last frame drew, for gapringdump: the ring in world cells and sixteen points of
   it in window pixels, so a gate can look for it in a shot. */
struct GapRingRec {
    char type[16];
    int id, classic;
    float cx, cz, r;
    float col[16], row[16];
};
extern std::vector<GapRingRec> g_gapRingRecs;   /* cleared by each frame's ring pass */

void gap_ring_record(const SimObject& o, bool classic, float cx, float cz, float r,
                            const float* col, const float* row);

void gap_ring_line(float cx, float cz, float r);

void draw_gap_rings(int fbw, int fbh);

/* ---- the weapon range outline -----------------------------------------------------
   While the player has one of their own rocket launchers or firing defences selected, a
   ring on the ground shows how far its weapon reaches. The tilted 3D camera draws
   distances up the screen at a little over half their length across it, so a Rocket
   Launcher firing from its full six cells up the screen looks as if it closed to three or
   four; the ring shows the reach as the engine measures it. It is new presentation and
   changes nothing in the game.

   WHAT HAS ONE. The long-range launcher vehicles (Tiberian Dawn's Rocket Launcher, ini
   MSAM, and SSM Launcher, ini MLRS; Red Alert's V2 Rocket Launcher, V2RL) and every
   structure with a weapon (in Tiberian Dawn the Guard Tower, Advanced Guard Tower, Gun
   Turret, Obelisk and SAM Site; in Red Alert the Pillbox, Camouflaged Pillbox, Turret,
   Flame Tower, Tesla Coil, SAM Site and AA Gun). Infantry, tanks and every other unit have
   none: their reach is short enough to read without one. Only the player's own, only
   while selected, so a multiplayer opponent's reach is never shown. Every mode:
   draw_range_rings in the 3D ones, dos2d_range_rings in Classic.

   THE REACH is the brain's own (OpenCNC3D_Weapon_Range), never a copied table: the range
   TechnoClass::In_Range compares against (TechnoClass::Weapon_Range, which for instance
   doubles the SAM Site's reach in a campaign game), plus the muzzle distance In_Range takes
   off the distance first, measured from the weapon's firing centre (Fire_Data), which on a
   tower stands a little north of the building's middle. The longer of the primary and the
   secondary weapon.

   THE SHAPE IS A CIRCLE, AND THAT IS A PRESENTATION CHOICE, NOT THE ENGINE'S MEASURE.
   Both games measure with Distance(): the larger of the two axis distances plus half the
   smaller. Its outline at reach R is an octagon with corners at R on the axes and at 2R/3
   on both axes on the diagonals, 0.943 R from the centre. Its edges between those corners
   are the straight lines x + z/2 = R, which come closest to the centre at 0.894 R
   (R / sqrt(1.25)), 26.6 degrees (atan 1/2) either side of each axis: sixteen places
   round the ring. The ring is a true circle of radius R, so off the four axes it lies
   beyond the engine's reach: by 0.057 R on the exact diagonals (six per cent of the
   engine's reach there) and by up to 0.106 R at those sixteen places (11.8 per cent of
   the engine's reach there). At the worst places that is 0.63 of a cell for a Rocket
   Launcher (6 cells), 1.06 cells for a V2 or an SSM Launcher (10), 0.79 of a cell for an
   Obelisk (7.5). A unit standing just inside the ring there can be out of reach.
   On the four axes the two agree exactly. A circle reads at a glance as "this far"; the
   octagon read as a shape with corners.

   THE LOOK. Dashes, white at 0.5 (Classic: the palette's white, solid), a dash and its gap
   together about three quarters of a cell along the ring (RANGE_RING_DASH_CELLS, rounded
   so a whole number of them closes the ring), that travel slowly clockwise round it, one
   whole turn in RANGE_RING_TURN_SEC. The motion marks the ring as a live guide rather
   than a marking on the ground, without asking to be looked at.

   THE CLOCK is the world's own seconds (wind_seconds): the engine frame and the frame's
   sub-tick phase, at the tick rate the match runs, so a turn takes the same real time at
   every game speed. It is a pure function of the frames a script played, so two runs of
   one script draw the dashes at the same angle and the two-run --shot determinism gates
   hold; a wall clock would break them, and a count of drawn frames would turn the ring
   faster on a machine that draws more frames. It holds still while the game is paused,
   as everything else on the ground does. Nothing in the game reads it.

   WHAT IT DOES NOT SHOW. The ring is the reach against a unit's centre. In_Range adds
   (Width + Height) quarter cells against a building, a cell further against a 2x2. */
static const double RANGE_RING_TURN_SEC   = 36.0;   /* one turn of the dashes, seconds */
static const float  RANGE_RING_DASH_CELLS = 0.75f;  /* a dash and its gap, along the ring */
static const float  RANGE_RING_DUTY       = 0.55f;  /* the dash's share of that */
static const double RANGE_RING_TAU        = 6.283185307179586;

struct RangeRingRec {
    char type[16];
    int id, classic, kind, range, muzzle, dashes;
    float cx, cz, r;
    double clock, phase;          /* the clock in seconds; the dashes' angle, radians */
    float rmin, rmax;             /* distance of every drawn point from the centre, cells */
    float rdir[8], adir[8];       /* the drawn point nearest each compass direction (east,
                                     then clockwise in 45 degree steps): its distance in
                                     cells and its angle off that direction in degrees */
    float wx[16], wz[16];         /* sixteen dash middles round the ring, world cells */
    float col[16], row[16];       /* the same on the screen */
    float gcol[16], grow[16];     /* the middles of the gaps after them, on the screen */
};
extern std::vector<RangeRingRec> g_rangeRingRecs;   /* cleared by each frame's outline pass */
static const int RANGE_RING_MAX = 128;               /* outlines drawn in one frame */

int range_rtti_of(const SimObject& o);

/* The launcher vehicles that carry an outline, by their ini names. */
static bool range_ring_launcher(const SimObject& o)
{
    if (o.kind != K_UNIT) return false;
    if (g_raModule) return !strcmp(o.type, "V2RL");
    return !strcmp(o.type, "MSAM") || !strcmp(o.type, "MLRS");
}

bool range_ring_of(const SimObject& o, float* cx, float* cz, float* r, int* range,
                          int* muzzle);

/* How many dashes close a ring of reach r cells: about one to RANGE_RING_DASH_CELLS of
   its length, never fewer than twelve. */
static int range_ring_dash_count(float r)
{
    const int n = (int)floorf((float)RANGE_RING_TAU * r / RANGE_RING_DASH_CELLS + 0.5f);
    return n < 12 ? 12 : n;
}

/* The dashes' angle now, in radians, measured from east towards south (clockwise on the
   screen); and the clock it is read from. See THE CLOCK above. */
static double range_ring_clock(void)
{
    return wind_seconds();
}
static double range_ring_phase(double clock)
{
    double t = fmod(clock, RANGE_RING_TURN_SEC);
    if (t < 0.0) t += RANGE_RING_TURN_SEC;
    return t / RANGE_RING_TURN_SEC * RANGE_RING_TAU;
}

/* Whether the point of the ring at angle a (radians, as above) lies on a dash. */
static bool range_ring_on(double a, double phase, int n)
{
    double f = (a - phase) * (double)n / RANGE_RING_TAU;
    f -= floor(f);
    return f < (double)RANGE_RING_DUTY;
}

RangeRingRec range_ring_rec(const SimObject& o, bool classic, int range, int muzzle,
                                   float cx, float cz, float r);

void range_ring_measure(RangeRingRec* q, float dx, float dz);

/* The middle of dash j, or of the gap after it, as an angle. */
static double range_ring_dash_mid(double phase, int n, int j, bool gap)
{
    const double f = gap ? (double)RANGE_RING_DUTY + (1.0 - (double)RANGE_RING_DUTY) * 0.5
                         : (double)RANGE_RING_DUTY * 0.5;
    return phase + ((double)j + f) * RANGE_RING_TAU / (double)n;
}

void range_ring_draw(float cx, float cz, float r, double phase, int n, RangeRingRec* q);

void draw_range_rings(int fbw, int fbh);

/* The engine's CurrentObject list, mirrored into g_selected so the brackets show the
   truth rather than our hopes. Also remembers what the selection is doing, which is what
   the on-screen status line reports. */
extern int  g_selCount;
extern char g_selWhat[32];        /* type name of the first selected object */
extern char g_selMission[24];
extern int  g_selNav;             /* first selected object's NavCom cell, -1 = none */
extern int  g_selTar;             /* ... and its TarCom cell. A live TarCom is the
                                          only proof that an ATTACK order took. */

void sync_selection_from_brain(void);

/* IS EVERY SELECTED OBJECT A BUILDING? A structure cannot be told to go anywhere. The
   only ACTION_MOVE a BuildingClass ever answers for a cell is the Construction Yard's
   undeploy and the rally point a factory takes; for everything else the answer is
   ACTION_NONE. The two shroud shortcuts below answer for the selection WITHOUT asking
   the engine, so they need this to tell "a click here really moves something" apart
   from "a click here does nothing at all".

   The key is sel_key's own encoding, kind * 100000 + id. An empty selection answers no,
   so a run with no selection export behaves exactly as it did before. */
static bool selection_is_buildings(void)
{
    if (g_selected.empty()) return false;
    for (size_t i = 0; i < g_selected.size(); i++)
        if (g_selected[i] / 100000 != (int)K_BUILDING) return false;
    return true;
}

/* An order that has been sent but whose result nobody has seen yet. Painted on the
   ground for a moment so the player gets the same "yes, heard you" the original gave
   with its cursor flash, and so a screenshot can show where the click went. */
struct OrderMark { float x, z; int born, kind; }; /* kind 0 = move, 1 = attack,
                                                     2 = refused (no-entry)   */
extern std::vector<OrderMark> g_orderMarks;

/* How long a destination marker lives, in ENGINE TICKS -- not seconds, and not a wall
   clock. It used to age off SDL's frame delta, which meant the marker's animation ran at
   whatever rate the machine happened to render and froze outright in a --shot run, where
   almost no wall time passes between frames. Everything else in this renderer that moves
   is driven off g_engineFrame for exactly that reason, and now so is this.

   The number itself is OURS, like the trigger: the cartridge's own draw site for slot 107
   was never found, so nothing says how long the console shows it. 14 ticks is the 0.9
   seconds this used to be, at the engine's 15 Hz. */
static const int ORDER_MARK_TICKS = 14;

void add_order_mark(int cx, int cy, int kind);

/* 0 at birth, 1 at the end of its life. */
static float order_mark_age(const OrderMark& m)
{
    float t = (float)(g_engineFrame - m.born) / (float)ORDER_MARK_TICKS;
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    return t;
}

static void age_order_marks(float /*dt*/)
{
    /* The wall clock no longer decides this; see ORDER_MARK_TICKS. The parameter stays
       so the caller does not have to care. */
    for (size_t i = g_orderMarks.size(); i-- > 0; )
        if (g_engineFrame - g_orderMarks[i].born >= ORDER_MARK_TICKS)
            g_orderMarks.erase(g_orderMarks.begin() + i);
}

/* The cartridge's own destination marker. Model slot 107, and the cartridge NAMES it:
   the name-pointer array at ROM 0x1DE924 entry 97 points at ROM 0x1B7178
   "CURSOR_CIRCLES", and 97 plus the +10 bias the draw-command interpreter applies is
   slot 107. Three geometry nodes: a flat 3-vertex ground triangle and two rings whose
   only tracks are SCALE, over a one-shot 21-frame clip -- two rings growing on the
   ground and nothing else moving.

   WHAT IS OURS, stated plainly: the TRIGGER and the DURATION. The cartridge's own draw
   site for this slot was not found, so which event fires it and how long it lasts are
   both our choice; the clip is played once across the marker's existing 0.9 s life. The
   MODEL and its ANIMATION are the cartridge's, unaltered. Registered in
   known-gap notes. */
extern int g_curCircMesh;

static int curcirc_mesh(void)
{
    if (g_curCircMesh == -2) {
        std::map<std::string, PackType>::iterator it = g_pack.type.find("CURCIRC");
        g_curCircMesh = (it == g_pack.type.end()) ? -1 : it->second.mesh;
    }
    return g_curCircMesh;
}

/* THE RALLY MARKER, on its OWN list and its OWN flag, and both of those are deliberate.
 *
 *  NOT g_orderMarks: gate G32 scores three screenshots of the transient marker's birth,
 *  mid-life and expiry, so a marker in that list that stopped expiring would fail it.
 *  NOT --noordermarks either: that switch kills the whole draw, and a rally point that
 *  vanished with a debug flag would be a surprise rather than a setting.
 *
 *  Drawn at FRAME 0 of the same CURCIRC mesh the move marker uses. Frame 0 is the FULL
 *  ring: the order marker's clip runs from full to nothing as it ages (draw_order_marks
 *  feeds it t * (animFrames-1) with t rising from 0, and the line-drawn fallback shrinks
 *  its radius the same way), so the LAST frame -- which is what this first used -- is the
 *  marker at its smallest, a 12-pixel wedge. Measured before the fix. A rally point is a
 *  place, so it holds the pose that reads as a place.
 *
 *  Read from the BRAIN every frame rather than mirrored: ArchiveTarget is the single
 *  source of truth, and a renderer-side copy would drift the moment the engine cleared it
 *  (a captured factory, a new mission).
 */
extern bool g_rallyMarksOn;      /* --norallymark is the A/B */

int rally_flag_mesh(void);

void draw_rally_marks(void);

void draw_order_marks(void);

/* A UNIT THE SELL CLICK SELLS: the player's own vehicle (or Tiberian Dawn aircraft) that the
   brain's dump marked sellable, which is FootClass::Can_Demolish, a unit standing on a Repair
   Bay or Service Depot. The cursor and the click both ask this, so the preview and the deed
   cannot disagree. */
static bool sellable_unit(const SimObject& o)
{
    return (o.kind == K_UNIT || o.kind == K_AIRCRAFT) && o.sellu && o.id >= 0 && is_players(o);
}

/* The brain's RTTI value for a heap kind, which OpenCNC3D_Sell_Unit and the test hooks take.
   The two brains number them differently: Red Alert has RTTI_AIRCRAFT=1, RTTI_INFANTRY=13,
   RTTI_UNIT=28, RTTI_VESSEL=30; Tiberian Dawn RTTI_UNIT=3 and RTTI_AIRCRAFT=5. -1 for a kind
   the active brain has no answer for. */
static int brain_rtti_of(int kind)
{
    if (kind == K_AIRCRAFT) return g_dos2dRa ? 1 : 5;
    if (kind == K_UNIT) return g_dos2dRa ? 28 : 3;
    if (kind == K_INFANTRY && g_dos2dRa) return 13;
    if (kind == K_VESSEL && g_dos2dRa) return 30;
    return -1;
}

/* ---- the four things a mouse can do -------------------------------------------------
   Each of these is called by the SDL handler AND by the headless script, so a green
   script is evidence about the real UI and not about a parallel test path. */

int ui_left_click(float col, float row, int fbw, int fbh, bool additive);

/* Left DRAG on the map: a band select. Done against the drawn silhouettes rather than
   through INPUT_REQUEST_MOUSE_AREA, because the engine's rectangle is axis aligned in
   ITS cell space and ours is a rectangle on the SCREEN: the two enclose different sets
   of units, and the player is aiming at the screen. That gap is not an artefact of the
   old 45 degree camera and does not close under the N64 one -- a screen rectangle is a
   trapezoid on the ground there -- so the test stays where it is, against the drawn
   silhouettes, and works unchanged in both modes. Only the player's own mobile units are
   taken, which is what the original does too.

   A FRESH BAND THAT CATCHES NOTHING KEEPS THE SELECTION. This departs from 1995 and 1996,
   whose Select_These calls Unselect_All before it sweeps, so a box dragged over empty
   ground (often an order click that drifted) dropped whatever was selected. Whether the
   band caught anything is the ENGINE's answer (BrainBandWouldTake, the selector's own
   tests asked without selecting), taken over the same candidates the selection loop
   below walks, so a band never keeps the selection on a unit the engine would then
   refuse, nor clears it for one. The selection is never cleared and restored: selecting
   again would replay the units' voices. A click that never became a band is not this
   function and is unchanged, and the right button still deselects.

   (c0, r0) IS THE PRESS CORNER AND (c1, r1) THE POINTER'S. The pointer corner is held
   inside the tactical view here, so every way in (the release, lgesture, the band verbs)
   goes through the same bound, and nothing standing behind the sidebar can be taken. The
   press corner is NOT held here (band_anchor held the press pixel when the button went
   down): under a band that was held while the map scrolled it is where
   the pressed ground now stands, off the view, and the band takes everything between it
   and the pointer (band_track). */
static void band_clamp_pointer(float* c, float* r, int fbw, int fbh);
bool band_catches(const SimObject& o, float c0, float r0, float c1, float r1,
                  int fbw, int fbh, ScreenPoly* s);
bool sb_item_press(int idx, bool right);
int ui_band_select(float c0, float r0, float c1, float r1,
                          int fbw, int fbh, bool additive);

bool ui_select_same_type(float col, float row, int fbw, int fbh, bool additive);

/* ---- shroud ------------------------------------------------------------------------
   The engine's real click path is gated on Map[cell].Is_Visible(PlayerPtr) BEFORE it
   looks for an object (DisplayClass::TacticalClass): on an unexplored cell it sees
   bare ground and degrades the click into a move. The probe is shroud-blind, so an
   honest cursor and honest order feedback need the same gate the engine uses. This
   fetches GAME_STATE_SHROUD once per engine tick on demand; the entry grid is the
   map rect EXPANDED exactly as Get_Shroud_State expands it (dllinterface.cpp:2834ff,
   arithmetic mirrored line for line, MAP_MAX_CELL_WIDTH is 128 under MEGAMAPS). */
extern std::vector<unsigned char> g_gateShroudBuf;
extern int g_shroudFetchedFrame;
extern int g_shX, g_shY, g_shW, g_shH;      /* the expanded rect the entries cover */
extern bool g_shroudOk;

bool cell_is_visible(int cx, int cy);

/* ====================================================================================
 *  ATTACK-MOVE, AND THE ORDER QUEUE BEHIND IT. Both live entirely on this side.
 *
 *  WHAT THE ENGINE ALREADY HAS, measured rather than assumed. There is no attack-move
 *  mission, but MISSION_GUARD_AREA is most of one:
 *
 *    event.cpp:601-619   a guard-area order writes the clicked cell into BOTH
 *                        ArchiveTarget AND the destination, so the unit DRIVES there.
 *    foot.cpp:1013-1021  with no target it scans and with one it calls Approach_Target
 *                        and chases.
 *    foot.cpp:1007-1011  when the chase is over and it has strayed further than
 *                        MAX(Weapon_Range(0), Weapon_Range(1)) + 0x0100 from that archive
 *                        cell, it assigns the archive cell as the destination again. It
 *                        RESUMES, on its own, with nothing from us.
 *
 *  So travel, engage, chase and resume are the engine's. This layer issues one ordinary
 *  ctrl+alt order and then leaves the unit alone. That is the answer to "how do you avoid
 *  fighting the engine": nothing is ever re-issued, so there is nothing to thrash and no
 *  hysteresis to tune. It is also why there is no per-unit attack-move state to leak when
 *  the unit dies or is given something else to do.
 *
 *  Human travelling guard-area scans now centre on the unit inside each engine.
 *  Acquiring a target clears travel; after combat the archive destination resumes.
 *  Stationary guard-area and AI retain their original archive-centred scan, and
 *  weapon/threat ranges remain owned by the engine.
 *
 *  NON-COMBAT UNITS NEED NO SPECIAL CASE. TechnoClass::What_Action(CELL) only answers
 *  ACTION_GUARD_AREA when Can_Player_Fire() is true (techno.cpp:2728-2731), and that is
 *  false for anything whose Primary is WEAPON_NONE (techno.cpp:2806-2812): a Harvester, an
 *  MCV, an APC. Those fall through the same What_Action to ACTION_MOVE, per object, inside
 *  one mixed selection. Attack-move moves them, which is what was asked for, and the
 *  engine decides it rather than a list on this side.
 *
 *  THE QUEUE IS OURS BECAUSE THE ENGINE'S IS A STUB, and that was checked twice:
 *  DLLExportClass::Units_Queued_Movement_Toggle (dllinterface.cpp:6774-6778) is an empty
 *  body marked Red Alert only, and OptionsClass::KeyQueueMove1/2 = KN_Q (options.cpp:
 *  122-123) is declared, saved and loaded and read by nothing in the tree.
 * ==================================================================================== */

/* IS THE QUEUE ON? Enhanced only, and on by default there, which is exactly what
   g_fx.enabled already means -- it IS the "enhanced" field the Visuals page writes. No new
   switch is added for it. Classic keeps the gesture it has today: a shift click on the
   world that is not an add-to-selection does nothing whatever.
   ATTACK-MOVE IS DELIBERATELY NOT BEHIND THIS. It binds a key to an order the engine has
   always had and that ctrl+alt already sends in both modes, so putting it in Enhanced
   would be hiding a shortcut rather than gating an addition. */
static bool amq_queue_on(void) { return g_fx.enabled != 0; }

/* ---- the armed A verb ------------------------------------------------------------- */
extern bool g_amArmed;

static void am_set(bool on, const char* why)
{
    g_amArmed = on;
    printf("AMOVE|armed=%d|%s|selection=%d\n", on ? 1 : 0, why, g_selCount);
    fflush(stdout);
}

void am_toggle(void);

/* ---- the per-unit order queue ------------------------------------------------------ */
enum { AMQ_CONTEXT = 0, AMQ_FORCEFIRE = 1, AMQ_ATTACKMOVE = 2 };

struct QOrder {
    int  cx, cy;          /* the cell the click resolved to                            */
    int  tkey;            /* sel_key of the object clicked, -1 for bare ground          */
    unsigned char kind;   /* AMQ_CONTEXT / AMQ_FORCEFIRE / AMQ_ATTACKMOVE               */
    bool speak;           /* the first order of a route: the unit was standing idle     */
};
struct QUnit {
    std::vector<QOrder> pending;
    int idleSince;        /* first frame this unit read idle, -1 while it is busy       */
    int issued;           /* the frame it was last handed an order                      */
    QUnit() : idleSince(-1), issued(-1000000) {}
};
extern std::map<int, QUnit> g_orderQ;    /* keyed by sel_key: kind * 100000 + id        */
extern int g_amqLastFrame;
extern int g_amqHush;   /* above 0 the answers to an order are not played (ev_cb) */

/* HOW LONG "FINISHED" HAS TO HOLD, in ENGINE TICKS. Both numbers are OURS: nothing in the
   engine states them and the cartridge has no queue to copy. AMQ_SETTLE is the window an
   order needs to travel through OutList and reach NavCom -- an order is posted as an
   EventClass and executed by a later Advance, so a unit reads idle for a moment after it
   has been told to move, and a queue with no settle would empty itself in one frame.
   AMQ_IDLE is the hysteresis on the other side: the mission AIs re-run on their own delays
   (Mission_Move returns TICKS_PER_SECOND + 3) so nav can clear a beat before the unit is
   really done. If either is too small the queue does not collapse quietly -- G120's
   "nothing fires early" leg goes red, which is the direction to fail in.
   AMQ_MAX is a cap so a queue cannot grow without bound; eight waypoints is more than a
   hand ever queues in this game. */
static const int AMQ_SETTLE = 6;
static const int AMQ_IDLE   = 3;
static const int AMQ_MAX    = 8;

static int amq_total(void)
{
    int n = 0;
    for (std::map<int, QUnit>::const_iterator it = g_orderQ.begin();
         it != g_orderQ.end(); ++it)
        n += (int)it->second.pending.size();
    return n;
}

static int amq_pending(int key)
{
    std::map<int, QUnit>::const_iterator it = g_orderQ.find(key);
    return (it == g_orderQ.end()) ? 0 : (int)it->second.pending.size();
}

static void amq_clear(const char* why)
{
    if (!g_orderQ.empty()) {
        printf("QUEUE|clear|%s|had=%d\n", why, amq_total());
        fflush(stdout);
    }
    g_orderQ.clear();
}

/* The live object behind a selection key, or NULL if it has left the world. */
static const SimObject* amq_find(int key)
{
    for (size_t i = 0; i < g_objects.size(); i++) {
        const SimObject& o = g_objects[i];
        if (o.id >= 0 && sel_key(o) == key) return &o;
    }
    return NULL;
}

void amq_reset_selection(const char* why);

void amq_push(unsigned char kind, int cx, int cy, int tkey, const char* why);

bool amq_issue(const std::vector<int>& keys, const QOrder& q, int cx, int cy);

void amq_dump(void);

bool gun_hidden_close(int cx, int cy);

void ui_order_at(float col, float row, int fbw, int fbh, bool ctrl, bool alt);

bool ra_chrono_dest_ok(int cx, int cy);

bool ui_super_fire(float col, float row, int fbw, int fbh);

static void gun_game_launch_cancel()
{
    g_gunLaunch = {};
    sb_super_disarm("launch cancelled");
}

void gun_game_launch_key(SDL_Keycode key);

void gun_game_launch_update();

void ui_click_action(float col, float row, int fbw, int fbh,
                            bool additive, bool ctrl, bool alt, bool select_only = false);

/* ---- THE RIGHT BUTTON: cancel, which is all 1995 ever used it for ------------------
 *  DisplayClass::Mouse_Right_Press: "cancel whatever mode or process is active. If
 *  there is nothing to cancel, then it will default to unselecting any units that
 *  might be currently selected." The mode arms (repair, sell, placement, an in-flight
 *  band) are cancelled by the SDL branch before this is reached; this is the default. */
/* THE RIGHT BUTTON'S WHOLE LADDER, in one place so the script verb and the mouse cannot
   drift apart. It used to live inline in the SDL event loop, which meant a gate could only
   reach it by simulating SDL -- and `rclick`, despite the name, calls ui_order_at (a
   legacy from when right-click WAS the order button) and never touched this at all.
   C&C: right-click holds a running item, cancels a held one, and leaves placement mode. On
   the map it CANCELS -- it is not the order button any more (the project owner, 21 Aug 2026).
   Mouse_Right_Press is "cancel whatever is active, otherwise unselect", and the arms below
   are that list in the engine's own order, ending in the default. */
void ui_cancel(void);
/* The radar's hit test lives further down, with the radar; the right button needs it. */
bool minimap_hit(float col, float row, int fbw, int fbh, float* wx, float* wz);

void ui_right_press(float mc, float mr, int dw, int dh, bool* lpress, bool* band);

void ui_unselect_for_targeting(void);

void ui_speak_vox(int index);

void ui_group(int slot, int act, int fbw, int fbh);

void ui_stop(void);

static void ui_guard(void)
{
    if (!BrainUnitReq) { printf("UNITREQ|NO INPUT EXPORTS\n"); return; }
    BrainUnitReq(INPUT_UNIT_GUARD_MODE, 0);
    printf("UNITREQ|guard|selection=%d\n", g_selCount);
}

/* SCATTER, the third of the coordinate-free orders and the one that was missing. The
   request enum has always been exported (INPUT_UNIT_SCATTER, dllinterface.h:443) and the
   brain has always implemented it (dllinterface.cpp:3878-3880 into Scatter_Selected at
   6646, which queues EventClass::SCATTER for every selected object that Can_Player_Move).
   Nothing here is new work in the brain: the key was simply pointed at STOP instead. */
static void ui_scatter(void)
{
    if (!BrainUnitReq) { printf("UNITREQ|NO INPUT EXPORTS\n"); return; }
    BrainUnitReq(INPUT_UNIT_SCATTER, 0);
    printf("UNITREQ|scatter|selection=%d\n", g_selCount);
}

/* GO TO THE BASE. conquer.cpp:590-616 is the whole of 1995's KeyBase and this is that
   list: unselect everything, take the player's own Construction Yard, fall back to the
   player's own MCV when there is no yard, then centre on what was taken.

   Three deliberate differences, each forced:

     - The centring is OURS, for the same reason ui_group's recall-centre arm is ours:
       Map.Center_Map moves the ENGINE's tactical rectangle and this renderer does not
       use that rectangle for anything.
     - IsLeader is not exported, so the FIRST own yard wins rather than the leader. On
       every shipped scenario the player owns one.
     - 1995's last resort is Map.Center_Map(PlayerPtr->Center), which is also not
       exported. With no yard and no MCV this says so and moves nothing, which is
       honest; a silent no-op reads as a dead key.

   The limbo test and not visible(): a building the player owns is never shrouded to that
   player, and the editor's view toggles must not be able to hide the key's subject. */
/* CENTRE ON THE MAP, NOT ON THE WINDOW.

   A jump sets the camera's look-at to the thing being jumped to, and project_point puts
   the look-at at exactly fbw * 0.5. That is the middle of the WINDOW, and the middle of
   what the player can actually see is left of it, because the sidebar owns the right of
   the frame. So a radar click or the base key landed its target right of centre, half a
   sidebar's width out, and the wider the window the worse it read: the bar's width comes
   from the window HEIGHT alone, so every extra pixel of width is tactical view and the
   look-at drifts further from the middle of it.

   Measured at 1280x720 with the DOS bar: the tactical view ends at 1040, so its centre is
   520 and the look-at was landing at 640, 120 pixels right of the middle of the map. At
   2560x1080 the bar is 480 wide and the error is 240 pixels.

   THE PROJECTION IS NOT THE PLACE TO FIX THIS. Moving the look-at off fbw * 0.5 inside
   project_point would shift every pixel the game draws, and the hand-written inverse that
   picking, band select, the radar and the 3D cursor all rely on would have to move with
   it, in step, forever. This is a property of the JUMP, so it is corrected where the jump
   happens: pan the camera right by half the width the bar hides, in the same screen-pixel
   units edge scrolling already uses, which keeps one definition of "a pixel of pan".

   It is a no-op when there is no bar: sb_tactical_right returns the window width with the
   sidebar hidden or under --nosidebar, and the shift falls to zero. */
static void camera_centre_on_map(int fbw, int fbh)
{
    const float shift = (float)fbw * 0.5f - sb_tactical_right(fbw, fbh) * 0.5f;
    if (shift > 0.5f)
        pan_screen_px(shift, 0.0f, fbw, fbh);
}

void ui_base_jump(int fbw, int fbh);

void ui_rebuild_last(void);

/* ================================================================================== *
 *  THE CURSOR
 *
 *  The DOS game's cursor IS its order preview: the frame under your hand is
 *  Best_Object_Action rendered as pixels. This host-side half decides WHICH cursor;
 *  cursors.h (the module) knows how to draw it. The decision comes from the same
 *  two sources the click paths use, so the preview cannot drift from the deed:
 *
 *    - no selection: pick_at(), the exact picker ui_left_click selects with.
 *      Over something of the player's own that the engine would accept: the
 *      select brackets. The probe cannot answer this case: OpenCNC3D_Probe_Object_At
 *      only asks Best_Object_Action when something IS selected (dllinterface.cpp).
 *    - with a selection: BrainProbe on the exact engine pixels ui_order_at
 *      would send the order to (same pick, same tx/ty substitution, same
 *      engine_pixels_for_cell), mapped through display.cpp's own switch
 *      (cur_mouse_for_action). Ctrl previews force-fire as the attack cursor,
 *      mirroring ui_order_at's ctrl override.
 *
 *  The probe prints one PROBE line per call from inside the DLL, so it is only
 *  re-asked when its inputs change (target cell, what was picked, the selection,
 *  ctrl) or when the engine has ticked 15 frames (~1s) past the cached answer:
 *  the world can change under a motionless mouse.
 * ================================================================================== */

/* g_mouseScrC / g_mouseScrR moved up into cnc_sidebar.h: the art HUD needs the pointer
   to pick its hover frame, and it draws from a header included long before this point.
   Every writer of those two (the SDL motion handler, push_motion, the script verbs) is
   still below the include, so nothing else changes. */
extern bool  g_cursorOn;

/* Where the pointer lands on the TERRAIN, in cells, and whether it is on the map at all.
   The console draws its cursor there, in the world; the 1995 sprite survives only over
   our DOS panel and the pause dialog, neither of which the console has. Published by
   update_cursor so the two draw sites can split cleanly without re-picking. */
extern float g_cursorWX, g_cursorWZ;
extern bool  g_cursorOnMap;

/* THE SCREEN-EDGE SCROLL, as the pointer has to show it. g_edgeDir is the way the view
   moved this frame because the pointer stands in a screen-edge strip, 0..7 for north,
   north-east, east and so round to north-west (the order of MOUSE_N..MOUSE_NW), or -1
   when the edge is not scrolling. g_edgeBlocked says the map could not move that way at
   all, which is when 1995 shows the barred arrow instead (scroll.cpp:191-195). Written
   by edge_step, read by update_cursor. --noedgearrow turns the arrows off for an A/B. */
extern int   g_edgeDir;
extern bool  g_edgeBlocked;
extern bool  g_edgeArrows;

/* Whether the pointer shows the screen-edge scroll arrow now. Classic and Enhanced show
   it, as 1995 did; N64 keeps only the cartridge's own arrow, which stands at the MAP's
   edge rather than the screen's (cursor3d_mod.h, c3d_edge_heading) because the console
   had no mouse and no screen-edge scrolling. */
static bool edge_arrow_now(void)
{
    return g_edgeArrows && g_edgeDir >= 0 && g_edgeDir < 8
        && fx_mode_of(&g_fx) != FX_MODE_N64;
}

/* The size the stand-in sprite draws at, LATCHED by update_cursor at the moment of the
   pick. It is a NUMBER, not a place, and that distinction is the whole fix: see the note
   on cursor_match_scale below. */
extern float g_cursorScale;

/* ------------------------------------------------------------------------------------
 *  Sizing the 2D cursor to match the 3D one.
 *
 *  Over the map the console's cursor MESH draws; over the sidebar it cannot, because it
 *  is a world-space node with no world position under the panel, drawn in the 3D pass
 *  before the sidebar paints over it. The 1995 sprite stands in there instead, and the project owner
 *  asked for the swap to be invisible - the sprite the same size as the mesh it replaces.
 *
 *  It was not: the sprite drew at the sidebar's integer magnification, which is unrelated
 *  to the camera, so the pointer visibly shrank as it crossed the edge.
 *
 *  Both numbers below were MEASURED off the running game at 1600x960, by diffing a shot
 *  with `cursor3d 1` against one with `cursor3d 0` to isolate the mesh's own pixels:
 *      the mesh covered 43 x 75 screen px
 *      the sprite covered 20 x 32 screen px at scale 2  ->  16 px tall per unit scale
 *  and C3D_CURSOR_CELLS was then CALIBRATED against a second measurement rather than
 *  derived, because the first pass used the startup log's "px/cell horizontally" figure
 *  and came out 13% too big.
 *
 *  px_per_cell_at is depth-dependent under the N64 camera, so the size has to be taken
 *  at the world point the 3D cursor occupied, giving the size the mesh had exactly where
 *  the pointer left the map rather than some average.
 *
 *  THE SIZE IS LATCHED AT THE PICK, NOT RE-DERIVED AT THE BLIT. Storing the world POINT
 *  and asking px_per_cell_at for it again at draw time is the same rule only while the
 *  camera stands still, and the camera does not: the pointer stops being picked the
 *  moment it crosses onto the panel or a building goes onto the cursor for placement,
 *  and from then on arrow keys, edge scroll and radar jumps walk the camera away from a
 *  point that is no longer refreshed. px_per_cell_at's depth is linear in the distance
 *  along the view axis, so once the camera has travelled about 17 cells past the frozen
 *  point that depth reaches zero, the small-depth clamp inside px_per_cell_at pegs it,
 *  and the scale runs into the tens of thousands: a screen filled with one arrow.
 *  Latching the NUMBER makes the stated rule literally true and is immune to camera
 *  motion by construction, because the only moment the size is ever computed is the
 *  moment the point and the camera agreed.
 * ---------------------------------------------------------------------------------- */
#define C3D_CURSOR_CELLS 0.754f   /* calibrated height of the cursor mesh, in world cells */
#define CUR_GLYPH_PX     16.0f    /* measured height of the sprite arrow at scale 1 */
/* AUTHORED BY US, not decoded: a ceiling on the stand-in's size, written as the fraction
   of the window height the arrow is allowed to fill. The console has no sidebar and
   therefore no sidebar pointer to be faithful to, so there is no cartridge number here to
   copy; this is a guard against an unbounded value reaching the screen, not a
   reproduction. A quarter of the window sits far above every size the match legitimately
   asks for (the scale measured 3.1 to 5.9 across the whole zoom range on a 960-row
   framebuffer, where this ceiling works out at 15.0) and far below the runaway described
   above. Recorded in the project's register of things we authored. */
#define CUR_MAX_WINDOW_FRAC 0.25f

float cursor_scale_at(float wx, float wz, int fbw, int fbh);

float cursor_match_scale(int fbw, int fbh, float plateScale = 0.0f);

void draw_cursor_top(int fbw, int fbh, bool dialogOpen = false,
                            float plateScale = 0.0f, bool dosClassic = false);

extern int g_gunHoverSeat;

void update_cursor(int fbw, int fbh);

/* The rubber band, in screen pixels. Only alive between a left press and its release.
   (g_bandC0, g_bandR0) is the corner the press made and (g_bandC1, g_bandR1) the one under
   the pointer. The pointer corner is held inside the tactical view; the press corner is
   wherever the ground it was pressed on now stands on the screen (band_track), which is
   off the view once the map has scrolled under a held band. */
extern bool  g_bandOn;
extern float g_bandC0, g_bandR0, g_bandC1, g_bandR1;
/* THE PRESS POINT ON THE GROUND, the band's anchor. Taken once, when the button goes
   down, and never again: whatever moves the camera while the button is held (the screen
   edge, the arrow keys, the wheel, a middle-button grab, the camera key), the band keeps
   hold of the ground it started on and stretches to follow it, the way modern RTS games
   behave. g_bandAnchored is false when the press had no ground under it (a pixel of sky
   under the free camera); the press corner then stays the press pixel. g_bandEX/EZ is the
   anchor as band_track last used it, which differs from the anchor only when the anchor
   has gone behind the eye (see band_track). */
extern float g_bandWX0, g_bandWZ0, g_bandEX, g_bandEZ;
extern bool  g_bandAnchored;
/* A band raised by a HELD button (the live drag or the bandhold script verb), as opposed
   to the instant band/bandobj verbs, which select at once and leave g_bandOn up only so a
   shot can show the walls. Only a held band changes anything outside this block: see
   band_held and edge_scroll_allowed. */
extern bool  g_bandHeld;
extern bool  g_bandWorld;       /* --oldband falls back to the flat green loop */
static bool band_held(void) { return g_bandOn && g_bandHeld; }

/* ---- THE CARTRIDGE'S RUBBER BAND ---------------------------------------------------
   The console does not draw a flat rectangle on the glass. It draws FOUR TRANSLUCENT
   VERTICAL WALLS standing on the terrain around the dragged rect -- no lid, no floor --
   and the cartridge's own DLSafe registry calls that draw-command type "RubberBand"
   (type 5, handler RAM 0x8004D024, name string ROM 0x54B0).

   Transcribed from the command stream it emits:
       G_GEOMETRYMODE  clear G_CULL_FRONT|G_CULL_BACK   -> culling OFF, both faces draw
       G_GEOMETRYMODE  set   G_ZBUFFER|G_SHADE|G_SHADING_SMOOTH
       G_SETPRIMCOLOR  the house colour
       G_SETCOMBINE    FC35FE6B/FFFFF7FB -> RGB = PRIM * SHADE_ALPHA, ALPHA = PRIM_A
       G_SETRENDERMODE 005049D8          -> blend over, Z COMPARE on, Z WRITE OFF
   so it is a solid PRIM colour at a constant alpha, depth-tested but never
   depth-written, and it does not fade out with distance or shroud alpha.

   WALL HEIGHT is 100 leptons. The base of each edge is subdivided at CELL BOUNDARIES
   and re-sampled against the heightfield, which is what lets the box stand on a slope
   instead of skewering the hillside -- the same reason the vehicle shadows are
   tessellated.

   REGISTERED DEVIATIONS, all deliberate:
     - The console nudges both X edges by -16 leptons. It is unambiguous in the ROM
       (addiu $a0,$v1,-0x10) and nothing explains it; we do NOT reproduce it, because a
       box that does not surround what you dragged is worse than one that does.
     - The +0.012 cell lift off the terrain is ours, the same z-fight margin the shadows
       and the 3D cursor use. The console writes the bare terrain height.
     - The console's box is the world-axis box the two drag corners span. Ours stands on
       the SCREEN rectangle the selection tests, unprojected onto the ground at its four
       corners and every few pixels along its edges (band_world_corners, band_wall), so
       the walls surround exactly what will be taken in every camera, including the old
       45 degree one and the Isometric turn the console never had. Under the console's
       own camera the difference is the trapezoid a ground box makes in perspective. How
       the console itself TESTED its band (screen rectangle or world box) is not
       established. */
static const float BAND_WALL_H   = 100.0f / 256.0f;   /* cells */
static const float BAND_LIFT     = 0.012f;

void band_view_rect(int fbw, int fbh, float* x0, float* y0, float* x1, float* y1);

static void band_clamp_pointer(float* c, float* r, int fbw, int fbh)
{
    float x0, y0, x1, y1;
    band_view_rect(fbw, fbh, &x0, &y0, &x1, &y1);
    if (x1 < x0 || y1 < y0) return;
    *c = fminf(fmaxf(*c, x0), x1);
    *r = fminf(fmaxf(*r, y0), y1);
}

void band_anchor(float c, float r, int fbw, int fbh);

/* How far in front of the eye the anchor must stay for its screen position to mean
   anything, in cells along the view axis. */
static const double BAND_NEAR_CELLS = 0.5;

void band_track(int fbw, int fbh);

bool band_world_corners(int fbw, int fbh, float wx[4], float wz[4]);

float band_roundtrip_error(int fbw, int fbh);

void band_house_colour(unsigned char* r, unsigned char* g, unsigned char* b,
                              unsigned char* a);

/* One wall, along the screen edge from (c0,r0) to (c1,r1), whose ends stand on the ground
   at (ax,az) and (bx,bz). The cartridge cuts its walls at cell boundaries and re-samples
   the heightfield so the base follows the ground. Here the base is cut every few PIXELS
   along the screen edge instead, and each cut is the ground under that pixel
   (screen_to_world), so the base follows the edge of the tested rectangle over hills and
   hollows rather than a straight line on the map whose projection bows away from it where
   the ground rises or falls. A cut with no ground under it (sky under the free camera, off
   the DOS page) takes the straight line between the ends instead. A long edge that has
   been stretched far off the screen is capped at BAND_CUTS_MAX cuts. */
static const int BAND_CUT_PX   = 8;
static const int BAND_CUTS_MAX = 192;
void band_wall(float c0, float r0, float c1, float r1,
                      float ax, float az, float bx, float bz, int fbw, int fbh);

void draw_band(int fbw, int fbh);

/* ================================================================================== *
 *  THE RADAR
 *
 *  The DOS sidebar has a radar HOLE, not a radar: dosbar.c draws the RADAR.<house>
 *  bezel and then fills the interior BLACK, which is exactly what radar.cpp:430-433
 *  does. What goes in the hole is this file's job, because this file is the one that
 *  knows the map.
 *
 *  It is plotted STRAIGHT INTO THE SAME 8-BIT SURFACE, one palette index per cell, the
 *  way RadarClass::Draw_It plotted Cell_Color() into the same page as everything else.
 *  That keeps the whole sidebar one texture and one upload: no second render target, no
 *  readback, nothing per-pixel on the card. Under Glide it is the same single texture.
 *
 *  The one thing that is NOT the 1995 behaviour: there is no shroud here, so the whole
 *  map is plotted rather than only the explored part.
 * ================================================================================== */

extern int   g_radZoom;      /* DOS radar pixels per cell */
extern int   g_radOx, g_radOy;                  /* DOS pixel of cell (mapX,mapY) */
extern int   g_mmX, g_mmY, g_mmW, g_mmH;  /* the same rect, SCREEN pixels */
extern float g_mmScale;                            /* screen pixels per cell       */
extern int   g_fbW, g_fbH;   /* last framebuffer, for the radar view cursor */

/* Nearest palette index for an RGB triple, memoised over a 5:5:5 cube. The radar has to
   speak the sidebar's 8-bit palette, so every colour this renderer knows in RGB has to
   be quantised exactly once. 32768 entries, built once, then a shift and a lookup. */
extern unsigned char g_palLut[32768];
extern bool g_palLutReady;
extern unsigned char g_palLutSource[768];

void build_pal_lut(const unsigned char* pal8);

static unsigned char pal_index(int r, int g, int b)
{
    if (r < 0) r = 0; if (r > 255) r = 255;
    if (g < 0) g = 0; if (g > 255) g = 255;
    if (b < 0) b = 0; if (b > 255) b = 255;
    return g_palLut[((r >> 3) << 10) | ((g >> 3) << 5) | (b >> 3)];
}

void radar_dos_transform(void);

/* The same rectangle in window pixels, which is what a mouse click arrives in. */
static float eh_effect_time(void){return ((float)g_engineFrame+g_tickAlpha)/15.0f;}
static bool eh_owned_building(const char *name){for(size_t i=0;i<g_objects.size();i++){const SimObject& o=g_objects[i];if(o.kind==K_BUILDING&&is_players(o)&&!strcasecmp(o.type,name)&&o.str>0)return true;}return false;}

static float radar_fit(int w, int h, int* ox, int* oy)
{
    const float zoom = fminf((float)w / g_mapW, (float)h / g_mapH);
    *ox = (w - (int)(g_mapW * zoom)) / 2;
    *oy = (h - (int)(g_mapH * zoom)) / 2;
    return zoom;
}

void minimap_layout(int fbw, int fbh);

/* The radar contents, drawn into the sidebar's own 8-bit surface. Handed to the sidebar
   as SbHooks::RadarPlot and called between db_draw_sidebar and the one RGBA conversion. */
/* ---- ONE RADAR, TWO SURFACES ------------------------------------------------------
 *
 *  The 1995 bar rasterises into its own 8-bit DB_Surface; the 640x480 art HUD wants
 *  RGBA in a 136x120 box of its own. Both draw THE SAME radar, so there is one plotter
 *  and a target that says where the pixels land. The alternative -- a second plotter
 *  for the new HUD -- is two descriptions of one picture, and the day the terrain
 *  colours or the view brackets change, only one of them gets the change.
 *
 *  BOTH PATHS GO THROUGH THE PALETTE INDEX, including the RGBA one, which resolves the
 *  index back through pal8 at the end. That is deliberate: the house colours are the
 *  DOS GUI ramp's own entries (DB_YELLOW, DB_RED, DB_LTGREEN) and quantising the
 *  terrain to the same 256 entries is what makes the two radars the same picture rather
 *  than two renderings that look similar.
 */
struct RadarTarget {
    DB_Surface*          s8;    /* the DOS bar: 8-bit indices, its own clip */
    unsigned char*       rgba;  /* the 640x480 HUD: RGBA, w by h            */
    const unsigned char* pal;   /* 768 bytes, already widened to 0..255     */
    int w, h;
    int cx0, cy0, cx1, cy1;     /* inclusive                                */
};

void radar_put(const RadarTarget* t, int x, int y, unsigned char idx);

static void radar_hline(const RadarTarget* t, int x0, int x1, int y, unsigned char idx)
{
    if (x1 < x0) { const int q = x0; x0 = x1; x1 = q; }
    for (int x = x0; x <= x1; x++) radar_put(t, x, y, idx);
}

static void radar_vline(const RadarTarget* t, int x, int y0, int y1, unsigned char idx)
{
    if (y1 < y0) { const int q = y0; y0 = y1; y1 = q; }
    for (int y = y0; y <= y1; y++) radar_put(t, x, y, idx);
}

static bool ra3d_radar_on(void);         /* ra3d_terrain.h */
static int ra3d_radar_count(void);
void ra3d_radar_cell(int i, int* x, int* y, unsigned char rgb[3]);

void radar_plot_into(const RadarTarget* t, float z, int ox, int oy);

void dos_radar_plot(DB_Surface* s, const DB_Pack* p, int active);

void h6_radar_plot(unsigned char* rgba, int w, int h, const DB_Pack* p, int active);

/* Screen pixels per second. Not const: the scroll speed slider for the screen edges and
   the arrow keys drives them, which is what OptionsClass::ScrollRate does in the 1995
   engine (options.cpp:283 Set_Scroll_Rate). Index 3 is the default and reproduces the
   numbers these were before the slider existed. Declared up here because both the camera
   below and the dialog's apply callback need them. */
extern float EDGE_SPEED;
extern float KEY_SPEED;
/* THE SPEEDS ARE FOR A WINDOW 720 ROWS HIGH, and this makes them the same share of any
   larger one. They used to be spent as they are, so the map crossed a 4K screen at a third
   of the speed it crossed a 720 row window, with the slider at the same step. */
static inline float scroll_fit(int fbh) { return fbh > 720 ? (float)fbh / 720.0f : 1.0f; }

/* THE RIGHT-BUTTON PUSH, in the same units and down the same road: framebuffer pixels per
   second, spent through pan_screen_px, scaled by its own Right-button push slider in
   opt_apply_settings.

   TWICE THE EDGE STRIP, AND THAT IS A DESIGN CALL RATHER THAN AN OVERSIGHT. The first
   build took EDGE_SPEED's own 800 on the reasoning that full deflection is reached at
   the screen edge, which is exactly where the edge strip takes over, so the two would
   hand off without a step. Played, it is too slow: the edge strip is something the
   pointer WANDERS into and wants to be gentle, while the push is a deliberate shove and
   wants to cover ground. They are different gestures and they get different numbers.
   Anyone matching them again should know it was tried. */
#define PUSH_SPEED_BASE 3200.0f
extern float PUSH_SPEED;
/* THE MIDDLE-BUTTON DRAG'S GAIN: how far the ground moves for a given movement of the hand,
   1 being the exact grab. Set from the Middle-button drag slider in opt_apply_settings. */
extern float g_grabGain;
/* THE FLAT SPOT AT THE CENTRE, as a fraction of the WHOLE screen measured out from the
   middle: 0.05 is five percent of the screen each way, inside which the view does not move
   at all. Outside it the speed ramps linearly to full at the screen edge. */
#define PUSH_DEAD 0.05f
/* THE PUSH LATCH. Declared up here because cam_drag_begin and the cursor draw in
   draw_frame both read it, and both are compiled above the right button's own block. */
extern bool g_rbPush;

/* The power glyph comes from the approved 2D HUD icon, including the target cursor.
 * Engine dumps carry poweroff, so the marker can never disagree with the simulation. */
extern GLuint g_ehPowerGlyph;
/* Where the pointer glyph was last drawn, and on which engine frame, for powerdrawn. */
extern float g_ehPowerGlyphAt[2];
extern int g_ehPowerGlyphDrawn;
/* The power icon the Enhanced HUD draws on its lightning button: Tiberian Dawn's eh_power,
   or Red Alert's own "power" from its approved HUD pack. Red Alert's used to be ignored
   here, so in its Enhanced HUD power mode drew the 3D world pointer at the ground point
   under the building it pointed at, and the building's model hid it, and no switched-off
   building wore the marker Tiberian Dawn's do. */
static const H6_Asset *eh_power_icon(void){
    return rah_enabled()?hud640_asset(g_raHudPack,"power"):hud640_asset(g_h6Pack,"eh_power");
}
/* THE POWER GLYPH STANDS IN FOR THE POINTER only where it is drawn: the Enhanced HUD with
   a power icon in its pack. Everywhere else (the N64 HUD, a pack without that icon) the
   world pointer stays, showing the state ui_cursor_state sets for power mode; hiding it
   unconditionally left power mode with no pointer at all. The glyph is drawn on the glass,
   after the world, so a building under it can never cover it. */
static bool eh_power_glyph_is_pointer(void){
    return g_sbPowerOn&&eh_enabled()&&eh_power_icon()!=NULL;
}
void eh_draw_power_feedback(int fbw,int fbh);
void eh_draw_power_pointer(int fbw,int fbh);

/* THE MAP EDITOR. Included here and not at the top with cnc_sidebar.h because it calls
   this file's own camera and overlay helpers, and every one of them is declared above
   this line. */
/* Enhanced first: the editor's writer emits its sections, so it has to be declared by
   the time edit_mod.h is compiled. */
#include "edit_font.h"
#include "enhanced_mod.h"
#include "edit_mod.h"

static bool gun_game_wasd_pan()
{
    return g_sb.GunPlayers && !g_editOn && !g_freeCam
        && !(SDL_GetModState() & (KMOD_CTRL | KMOD_GUI | KMOD_ALT));
}
/* W A S D MOVE THE MAP: always in a Gun Game, and elsewhere when the Gameplay page's switch
   asks for it. Not in the editor or the free cam, which fly on those keys, and not with
   Ctrl, Cmd or Alt held, because then it is a shortcut. */
static bool wasd_pans()
{
    return gun_game_wasd_pan()
        || (g_fx.wasd_scroll && !g_sb.GunPlayers && !g_editOn && !g_freeCam
            && !(SDL_GetModState() & (KMOD_CTRL | KMOD_GUI | KMOD_ALT)));
}
/* The banded texture reads (gl_readback.h) keep the whole reads while the editor is open,
   which rebuilds the ground and the sea on every frame; declared there, answered here. */
static bool gl_readback_editor_open(void) { return g_editOn; }
#include "terrain_cache.h"  /* the ground kept on the GPU, for draw_terrain and its seams (after the editor, whose switch it reads) */
#include "water_array_cache.h"
#include "terrain_surface.h"
#include "td_road_join.h"

/* Geometry caches declared before terrain_surface.h use the effective surface
   generation without depending on its later-defined state type. Mirror the
   height sampler's availability checks so disabled/stale relief maps to zero. */
static unsigned terrain_surface_generation(void)
{
    const TerrainSurfaceState& surface = g_terrainSurface;
    return terrain_surface_on() && surface.ready && surface.gen == g_groundGen
        && surface.fw >= 2 && surface.fh >= 2 ? surface.epoch : 0;
}

/* FREE CAM (the F5 header toggle; g_freeCam in fx_panel.h). The editor's Unreal fly
   camera, lent to the game, so it is the same camera with the same hand-written inverse
   and picking, culling and the minimap all follow it. Turning it on remembers the game's
   own view (look-at point and distance); turning it off hands the yaw, pitch and eye
   height back to the console's rule and puts that view back, so "off" is a reset. The
   editor owns the camera while it is open, so opening it turns this off first. */
extern float g_fcSaveX, g_fcSaveZ, g_fcSaveDist;

/* ---- the world, as the Enhanced evaluator sees it ---------------------------------
 *
 *  Every one of these answers from state the renderer already keeps. The per-house line
 *  the brain prints each frame carries credits, units and buildings; the object list it
 *  draws from carries who owns what and where it stands. Nothing here asks the engine a
 *  new question, which is why the evaluator needed no brain change beyond the one call
 *  that fires a carrier.
 * ---------------------------------------------------------------------------------- */

static int enh_w_credits(const char* house)
{
    std::map<std::string, HouseStore>::const_iterator it = g_houseStore.find(house);
    return it == g_houseStore.end() ? 0 : it->second.credits;
}
static int enh_w_units(const char* house)
{
    std::map<std::string, HouseStore>::const_iterator it = g_houseStore.find(house);
    return it == g_houseStore.end() ? 0 : it->second.units;
}
static int enh_w_buildings(const char* house)
{
    std::map<std::string, HouseStore>::const_iterator it = g_houseStore.find(house);
    return it == g_houseStore.end() ? 0 : it->second.buildings;
}
static int enh_w_typecount(const char* house, const char* code)
{
    int n = 0;
    for (size_t i = 0; i < g_objects.size(); i++)
        if (!strcasecmp(g_objects[i].house, house) &&
            !strcasecmp(g_objects[i].type, code)) n++;
    return n;
}
int enh_w_inzone(const char* house, const short* cells, int rule);
/* "Has this native rule fired?" A volatile trigger REMOVES itself when it springs
   (trigger.cpp:905-907), so its absence is the record that it fired. A persistent one
   never goes, so asking about it always answers no -- which the editor says on the
   clause rather than letting it read as "has not fired yet" forever.
 *
 * ABSENCE IS ONLY EVIDENCE IF IT WAS EVER PRESENT. This was a bare "not there", and a
 * name that never existed is also not there -- so a FIRED clause naming a trigger that
 * had been deleted, or misspelt in a hand-edited file, was TRUE from the first tick and
 * for ever. The mission check calls that case an error and the runtime did the exact
 * opposite of what the check and the drawn sentence both say.
 *
 * So the names are asked ONCE, at the mission's first tick, and remembered. Seeded for
 * every FIRED clause in the file rather than on first use, because enh_rule_true
 * short-circuits: an ALL rule whose earlier clause is false never reaches its FIRED
 * clause, and a first look taken later could not tell "gone because it fired" from
 * "was never here". */
extern std::map<std::string, bool> g_enhFiredAtStart;

void enh_seed_fired(void);

static bool enh_w_fired(const char* name)
{
    if (!BrainTriggerInfo) return false;
    std::map<std::string, bool>::const_iterator it = g_enhFiredAtStart.find(name);
    if (it == g_enhFiredAtStart.end() || !it->second)
        return false;                    /* never existed: it cannot have fired */
    return !BrainTriggerInfo(name, 0, 0, 0, 0);
}
static bool enh_w_spring(const char* name)
{
    return BrainSpringTrigger ? BrainSpringTrigger(name) : false;
}

extern int  g_enhTick0;      /* the frame the mission started on */
extern bool g_enhWarned;

int cm_combine_selftest(int fbw, int fbh);

/* The 1995 in-game Options dialog (ESC), and the twenty lines that put it on the
   glass. It borrows the sidebar's DOS pack and this file's overlay projection, which
   is why it is included down here rather than up with the other modules. */
#include "dosopt_gl.h"

/* The slot dialog's row supplier, defined beside game_save_slot with the other three. */
int opt_slot_rows(void* user, DOPT_SlotRow* out, int max);
/* THE DATABASE TAB. After dosopt_gl.h because it reads g_optState.set.music as the
   ceiling its music duck fades back to, and after edit_mod.h because it draws through
   this file's draw_mesh, terrain_y and begin_overlay. */

/* THE GAME SPEED SETTING, defensively.
 *
 * g_optState is a static, so its settings block is ZERO until the pause dialog is first
 * opened and seeds it (dopt_settings_init). Zero is a LEGITIMATE speed -- the slowest
 * one -- so a tick loop that reads the raw field runs the whole game at half rate for
 * anyone who has not opened the dialog yet, which is everyone at the start of every
 * mission. That is exactly what happened when the slider was first wired up, and the
 * gate suite caught it by taking twice as long as it should.
 *
 * So: until the dialog has seeded the block, report THE SHIPPED DEFAULT, asked of
 * dopt_settings_init rather than written out here as a number. That matters more than it
 * looks. This used to be a literal 3 beside dosopt.c's own literal 3, two copies of one
 * decision, and when the shipped speed moved to 4 only one of them would have moved: a
 * new player's first mission would have run at the old rate and JUMPED the first time
 * ESC was pressed, because opening the dialog is what swaps this branch for the seeded
 * one. Asking the seeder removes the second copy. After the seed, report what the player
 * chose. */
/* ONE PACE IN EVERY MODE, and the two constants that have to agree for that to be true.
 * A campaign mission and a local skirmish run this machine's Game Controls speed; a
 * network or hosted match runs the speed that crossed the handshake, which starts at
 * the room's own default. They are separate numbers on purpose -- the match's belongs
 * beside the field it fills, and the lobby must not have to include the options page to
 * open a room -- but the decision is that a player meets ONE tick rate whichever mode
 * is picked, so the two are checked against each other where both headers happen to be
 * in scope. This is the only place in the program where they are. */
static_assert(NM_DEFAULT_SPEED == DOPT_DEFAULT_SPEED,
              "the speed a match opens at and the speed the Game Controls page ships "
              "must be the same slider index, or campaign and multiplayer run at "
              "different tick rates");
static_assert(NM_MAX_SPEED == DOPT_MAX_SPEED - 1, "network and local speed ranges must agree");
extern bool g_optSeeded;

/* Engine ticks a second at each game speed setting; the curve is described where the
   main loop paces its ticks by it. */
/* THE TOP END IS FAST ENOUGH TO SEE. It used to stop at 27 ticks a second, half again the
   Normal 18, and turning the slider up from Normal read as doing nothing: Fast is now one and
   a half times Normal and Fastest twice it. Below Normal the curve is unchanged. */
extern const double SPEED_HZ_TABLE[DOPT_MAX_SPEED];
int game_speed_setting(void);
/* the rate the world runs at now, for anything drawn by real speed (the soldiers' gait) */
static float m3inf_tick_hz(void)
{
    return (float)SPEED_HZ_TABLE[game_speed_setting()];
}

/* ---------------------------------------------------------------------------------- *
 *  THE PAUSE DIALOG.
 *
 *  ESC used to leave the mission outright. It now does what the 1995 game does: it
 *  stops the world and puts up the Options dialog (goptions.cpp GameOptionsClass),
 *  and leaving is one of the choices on it. Abort Mission ends the mission and shows
 *  the main menu, which is exactly Queue_Exit at goptions.cpp:433; Exit Game closes
 *  the program, which is ours (see the header comment in dosopt.h).
 *
 *  While it is open the brain does not advance. That is the whole point of a pause
 *  menu and it is also what makes the sliders usable: the mix keeps running, so the
 *  player hears the volume change against the music while nothing is shooting.
 * ---------------------------------------------------------------------------------- */

/* The one place the dialog reaches anything. Called by dosopt.c whenever a slider
   moves, with the whole settings block. */
/* A scroll speed setting as an index into the tables below, whatever was stored. */
static int opt_scroll_index(int v)
{
    return v < 0 ? 0 : (v >= DOPT_MAX_SCROLL_EXT ? DOPT_MAX_SCROLL_EXT - 1 : v);
}

void opt_apply_settings(void* user, const DOPT_Settings* set);

/* ---------------------------------------------------------------------------------- *
 *  THE GAME CONTROLS, REMEMBERED BETWEEN SESSIONS.
 *
 *  Speed, scroll rate and the three volumes were set every session and lost every
 *  session: the block above lives in a static and nothing ever read it off a disc or
 *  wrote it back. This is that file, and it is built the same way as the Visuals preset
 *  (fx_save / opencnc3d-fx.cfg): a small text file in the working folder, written only when
 *  something actually moved.
 *
 *  IT IS THE SHELL THAT DECIDES, for the same reason game_visuals_default_enhanced is a
 *  call the shell makes rather than a value in a defaults function. The path below starts
 *  EMPTY, and empty means no implicit saves. Only game_controls_remember arms a
 *  save path, and the shell makes that call on a player's launch and NOT on an
 *  automated one. game_controls_load_readonly restores the same values for a bare
 *  background player probe while leaving the save path empty. Explicit remembering
 *  callers retain their write opt-in even under a background or automated run.
 *
 *  THAT IS THE WHOLE GATE-SAFETY ARGUMENT, and it has to be one, because a remembered
 *  SPEED is not cosmetic: game_speed_setting feeds SPEED_HZ and therefore the engine tick
 *  rate of every timing-sensitive gate. A settings file that a run picked up merely by
 *  standing in the folder it lives in would silently retime the suite from whatever
 *  happened to be lying there. So:
 *    - cnc_eyes never calls this at all, so every cnc_eyes gate is untouched by
 *      construction, the script-driven `optslider` runs included;
 *    - the opencnc3d gates all enter through --harness, --flowtest, --lobbyshot, --lobbyplay
 *      or --visualsshot, which is exactly the `automated` test the shell already keeps
 *      for the same kind of reason about sound.
 *  Note what is NOT here: no per-user directory. The saves folder is established for
 *  every process whether or not anyone asked for one, so a settings file living there
 *  would be read by runs that never opted in, which is the trap this avoids.
 * ---------------------------------------------------------------------------------- */
extern char g_optCfgPath[512];
/* What is on disc right now, and whether that is known yet. The write compares against
   it, so a player who opens the dialog, looks at it and closes it again writes nothing:
   the same rule, and the same memcmp, that game_visuals_open uses for the preset.
   DOPT_Settings is a block of ints with no padding, so the compare is exact. */
extern DOPT_Settings g_optOnDisk;
extern bool g_optHaveBaseline;

static int opt_clampi(int v, int lo, int hi)
{ return v < lo ? lo : (v > hi ? hi : v); }

int opt_controls_save(const char* path);

int opt_controls_load(const char* path, DOPT_Settings* s);

/* Take the block as it now stands to be what is on disc. Called once the pause dialog has
   seeded itself, for the launch where there was no file to restore: the write has to
   compare against what the player was SHOWN and not against the shipped defaults, or a
   launch carrying --musicvol on the command line would mint a file nobody asked for. */
static void opt_controls_baseline(void)
{
    if (g_optHaveBaseline) return;
    g_optOnDisk = g_optState.set;
    g_optHaveBaseline = true;
}

void opt_controls_restore(const char* path, bool remember);

void opt_controls_sync(void);

/* THE DATABASE TAB. Included HERE and not up beside dosopt_gl.h, because its music
   duck needs BOTH g_optState.set.music (the Sound Controls slider) and g_optSeeded
   (whether that slider has ever been filled in), and the second is declared inside the
   options block above rather than in a header. It also draws through this file's own
   draw_mesh, terrain_y and begin_overlay, which are further up still. */
int n64fix_codex_mesh(int mi);   /* n64fix_mod.h, further down */
#include "codex_mod.h"
#include "unitcard_mod.h"
#include "ambience_mod.h"
#include "vehicle_audio.h"
#include "infantry_audio.h"
#include "hud_audio.h"

#endif /* EYES_DECL_UNITS_H */
