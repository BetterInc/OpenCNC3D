/* =====================================================================================
 *  ra3d_atom_mod.h -- Red Alert under Enhanced: the atom bomb's own blast in 3D.
 *
 *  Tiberian Dawn's nuclear strike under Enhanced is the cartridge's: the ATOM_BLAST
 *  recipe's ring of fire (efx_recipes.h) and the NUKEFX mushroom, four animated script
 *  models baked from the cartridge (effects_mod.h, efx_draw_nuke_meshes). Red Alert's
 *  ATOMSFX used to borrow both, through its anim number (ra3d_effects_mod.h maps its 60
 *  to Tiberian Dawn's 60). It has its own now, drawn here and only here:
 *
 *    - THE FORMS: thirteen mesh parts out of ATOMSFX.efxm (the fireball, its soot, the
 *      cap's glowing heart, the cap's rolling torus and its crown, the stem, the skirt,
 *      the condensation shell and collar, the shock ring, its dust wall, the base surge,
 *      the light on the ground), 111 frames of a tick each, every part carrying per frame
 *      a 3x4 matrix, whether it is drawn, a tint, an alpha, a texture scroll and an
 *      alpha-test level (a rising level dissolves a cloud into puffs, since each
 *      texture's alpha is the cloud's density). The file is written by the effect's own
 *      generator in the Red Alert lab (tools/art/remaster/ra/nuke3d_ATOMSFX.py, layout in
 *      its write_efxm); the lab's effects viewer plays the same parts the same way.
 *    - THE PARTICLES layered on them (the fireball's halo, the sparks, the surge's dust,
 *      the wisps off the cap, the debris drawn up the stem) are Enhanced emitters of a
 *      recipe of its own, ATOM_BLAST_RA, generated from the lab's fx.json into
 *      efx_enhanced.h like every other Enhanced emitter, and fired on their own clock.
 *      The anim's Tiberian Dawn recipe stands down for it (g_efxRecipeOf), and so does
 *      the NUKEFX mushroom (g_efxOwnMeshes).
 *    - THE FLASH: a white overlay over the battlefield driven by the blast's own clock
 *      (fx.json's screen_flash: up to 0.85 one tick after the detonation, gone seven
 *      ticks later), and the 1996 game's screen shake when the damage lands (stage 19,
 *      Do_Atom_Damage's Shake_The_Screen(3)), through the renderer's camera jolt.
 *
 *  THE CLOCK. One frame a tick, from the anim's stage 0, kept here per blast rather than
 *  read off the anim's stage: the blast runs to frame 110 and the anim does not live that
 *  long, so each blast is armed at its first sighting (born = engine frame - stage) and
 *  drawn on (engine frame - born + the tick's fraction) until its last frame, whether or
 *  not the anim is still in the dump. The particles' own clock (efx_linger_step) is
 *  armed the same way. A pure function of the engine's frame, so two --shot runs agree.
 *
 *  NO SHROUD, the superweapon rule (efx_draw_nuke_meshes says why): the player aimed this
 *  strike and the engine fires it whether the cell is mapped or not, so it is neither
 *  culled nor darkened by the shroud.
 *
 *  Red Alert, Enhanced effects only: Classic draws the 1996 anim itself, and the 3D view
 *  without Enhanced effects keeps the anim's card. Tiberian Dawn never reaches any of
 *  this: every hook below is installed by ra3d_efx_install, for a Red Alert mission.
 *
 *  Fixed function throughout (a matrix, a vertex colour, a texture offset, an alpha test,
 *  two blend modes and backface culling), drawn by draw_mesh like every other model.
 *  The file is read, attached and drawn by the EFXM code every Red Alert effect with forms
 *  of its own shares (ra3d_efxm_mod.h), which also reaches this file's hooks.
 * ===================================================================================== */
#pragma once

static const int RA3D_ATOM_TYPE = 60;            /* Red Alert's ANIM_ATOM_BLAST */
static const int RA3D_ATOM_DAMAGE_TICK = 19;     /* AnimTypeClass AtomBomb: Biggest */

/* The blast's file (ra3d_efxm_mod.h reads, attaches and draws EFXM files for every Red
   Alert effect with forms of its own; this one is the atom bomb's). */
extern Ra3dEfxm g_atomFx;
extern bool g_atomLoaded;
extern int g_atomMesh;                      /* in this pack, once attached */
extern int g_atomFrames;

/* A blast being drawn: its anim (id, born on the engine's frame) and where it went off. */
struct Ra3dAtomBlast {
    int id, born, seen;
    float wx, wz;
    bool shaken;
    int said;                                    /* the last frame reported */
};
extern std::vector<Ra3dAtomBlast> g_atomBlasts;
extern float g_atomFlashNow;

void ra3d_atom_load(const char* dir);

/* Into the pack just loaded, beside the remastered buildings (ra3d_efxm_attach). */
static void ra3d_atom_attach(void)
{
    g_atomMesh = -1;
    g_atomBlasts.clear();
    if (!g_raModule || g_atomFx.parts.empty()) return;
    ra3d_efxm_attach(g_atomFx, "ATOMSFX");
    g_atomMesh = g_atomFx.mesh;
}

/* Whether this anim is a Red Alert atom bomb this file draws. */
static bool ra3d_atom_is(const EfxAnim& a)
{
    return g_raModule && g_efxEnhOn && g_atomMesh >= 0
        && a.etype == RA3D_ATOM_TYPE && !strcmp(a.name, "ATOMSFX");
}

/* g_efxOwnMeshes: the NUKEFX mushroom stands down for it. */
static bool ra3d_atom_owns(const EfxAnim& a)
{
    return ra3d_atom_is(a);
}

/* THE SCREEN FLASH, below the seam and under the sidebar: up to its peak one tick after the
   detonation and back to nothing seven ticks later (fx.json's screen_flash, which the lab's
   viewer plays the same way), the brightest blast's. */
static const float RA3D_ATOM_FLASH_PEAK = 0.85f, RA3D_ATOM_FLASH_UP = 1.0f,
                   RA3D_ATOM_FLASH_DOWN = 7.0f;
void ra3d_atom_flash_draw(int fbw, int fbh);

void ra3d_atom_dump(void);

/* The hook of its own, beside ra3d_efx_install's, for a Red Alert mission; its recipe and
   its parts' draw are reached through ra3d_efxm_install's. */
static void ra3d_atom_install(void)
{
    if (!g_raModule) return;
    g_efxOwnMeshes = ra3d_atom_owns;
}
