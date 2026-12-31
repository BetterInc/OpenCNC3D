/* =====================================================================================
 *  ra3d_effects_mod.h -- Red Alert under Enhanced: OpenCNC3D's own explosions, fire,
 *  smoke and muzzle flashes.
 *
 *  Tiberian Dawn's Enhanced effects are the cartridge's particle recipes, one per engine
 *  anim, wearing the remastered art (effects_mod.h, efx_enh.pack) with Enhanced's own
 *  additions (efx_enhanced.h): the chain-gun and cannon flashes, a building's rebuilt death
 *  blast and its smoke column. The Red Alert engine raises the same anims for the same
 *  things -- most of its anim art IS Tiberian Dawn's (the Red Alert lab's reuse rows) -- but
 *  numbers them its own way, and its 3D view used to draw every one as its 1996 sprite on a
 *  card. Under Enhanced each anim with a Tiberian Dawn counterpart is now that effect,
 *  through the very same emitters, and the card stands down; the rest stay cards.
 *
 *    - THE NUMBERS (ra3d_efx_type): each Red Alert AnimType to the Tiberian Dawn AnimType
 *      that is the same effect, checked against the anim's own name, so a Red Alert brain
 *      numbering its anims otherwise falls back to the card rather than to a wrong effect.
 *    - WHERE THEY START (ra3d_efx_base): Red Alert's objects are cards, and the engine puts
 *      a muzzle flash or a burning tree's flames at the point of the 2D picture where they
 *      show (Fire_Coord lifts a barrel up the screen by its height). That point is found
 *      on the object's card as the sprite pass stood it (ra3d_sprites_mod.h keeps every
 *      body card's placement), so the flash leaves the drawn barrel. A fire on a building
 *      drawn as its model burns on the model's roof over its cell, and a dying building's
 *      blast goes off at the middle of its plot, once.
 *    - THE DAMAGED BUILDING'S SMOKE (ra3d_damage_smoke): Tiberian Dawn's intact-only
 *      remasters keep the cartridge's damage plume, placed for the cartridge's own model.
 *      Red Alert's structures have no such row (the few names they share with Tiberian
 *      Dawn's are other buildings), so below half strength each one drawn by its standing
 *      model takes the same plume from its own roof; one with its own stages has its own.
 *
 *  Classic is untouched (it draws the 1996 anims itself, dosclassic_mod.h), and so is the
 *  3D view without Enhanced effects: there every anim stays its card.
 * ===================================================================================== */
#pragma once

/* Red Alert's AnimType (redalert/defines.h, with its ants and the remaster's companions,
   both of which the brain is built with), its IniName, and the Tiberian Dawn AnimType
   that is the same effect; EFX_TYPE_HOST where nothing here is, and the card stays. */
struct Ra3dAnimMap { int ra; const char* name; int td; };
extern const Ra3dAnimMap RA3D_ANIM_MAP[51];

/* (an anim with no counterpart and an effect of its own instead, ra3d_efxm_mod.h) */
static int ra3d_efxm_type(int etype, const char* anim);
static int ra3d_efx_type(int type, const char* name)
{
    for (size_t i = 0; i < sizeof RA3D_ANIM_MAP / sizeof RA3D_ANIM_MAP[0]; i++)
        if (RA3D_ANIM_MAP[i].ra == type && !strcmp(RA3D_ANIM_MAP[i].name, name))
            return RA3D_ANIM_MAP[i].td;
    return ra3d_efxm_type(type, name);
}

/* A remaster companion: drawn by nothing in the 1996 game (AnimClass::Make_Invisible). */
static bool ra3d_anim_companion(const EfxAnim& a)
{
    return a.etype >= 84 && a.etype <= 88 && a.type >= 80 && a.type <= 84;
}

/* WHETHER THE SPRITE PASS STILL DRAWS THIS ANIM AS ITS 1996 CARD (ra3d_sprites_mod.h). */
bool ebld_ra_anim_played(const EfxAnim& an);
bool ra3d_efxm_keeps_card(const EfxAnim& a);   /* ra3d_efxm_mod.h */

bool ra3d_rtti_kind(int rtti, ObjKind* kind, int* layer);

float ra3d_model_top(int mi, float cx, float cz, float px, float pz);

int ra3d_dead_footprint(int cx, int cy);

extern int g_ra3dEfxCard, g_ra3dEfxRoof, g_ra3dEfxPlot, g_ra3dEfxTrail;

bool ra3d_efx_base(const EfxAnim& an, float out[3]);

/* A DAMAGED STRUCTURE'S SMOKE. The cartridge's black damage plume (its Communications
   Center row: every fourth tick, 31 units across growing 3.1 a tick, 25 ticks, leaning as
   it climbs), from the roof of every Red Alert structure its model draws once it is below
   half strength: over the middle of a plot up to two cells wide, and over two points a
   quarter of the plot either side of it on a wider one. A civilian building reused from
   OpenCNC3D's art has its own damage stages and keeps them, and so does a Red Alert
   structure staged from its lab (ebld_ra_staged). Enhanced effects only. */
extern long g_ra3dSmokeSpawned;

/* THE TESLA COIL'S GLOW. The bolt stays the 1996 pieces laid from the model's crown
   (ra3d_sprites_mod.h); under Enhanced each end of it also takes OpenCNC3D's electric
   spark, the remastered IONSPARK sheet the cartridge's lightning sources wear, additive
   so the bloom picks it up: on the crown the bolt leaves and where it lands, flickering
   through the sheet's frames on the engine's clock. Drawn from the bolts the frame's
   sprite pass laid, after the particles; nothing is emitted. */
extern int g_ra3dBoltGlows;
void ra3d_bolt_glow(void);

void ra3d_efx_probe(void);

/* The hooks, set where the effects module's other hooks are, for a Red Alert mission. */
static void ra3d_efx_install(void)
{
    if (!g_raModule) return;
    g_efxTypeOf = ra3d_efx_type;
    g_efxBaseOf = ra3d_efx_base;
    g_efxBlastPerFootprint = true;
    g_efxDrawBullets = false;
}
