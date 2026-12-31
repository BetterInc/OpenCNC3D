/* =====================================================================================
 *  ra3d_efxm_mod.h -- Red Alert under Enhanced: its own effects, in particles and in 3D.
 *
 *  Red Alert's anims with a Tiberian Dawn counterpart play that counterpart's approved
 *  effect (ra3d_effects_mod.h maps the numbers). The rest have effects of their own, made
 *  in the Red Alert lab, and this file is how the game plays them:
 *
 *    - THE PARTICLES. Each such effect's emitters are a recipe of its own in
 *      efx_enhanced.h (FBALL1_RA, ELECTRO_RA, H2O_EXP1_RA and the rest; EFX_RA_RECIPE names
 *      them by the anim), generated from the effect's fx.json by
 *      tools/art/remaster/fx/gen_efx_enhanced.py. The anim fires that recipe in place of
 *      its Tiberian Dawn one (g_efxRecipeOf), on its own clock, rebuilt from scratch. An
 *      anim with no Tiberian Dawn counterpart rides an empty one (RA3D_EFXM_CARRIER) so the
 *      particle tick takes it at all. The sheets painted for them (the Tesla arcs, the
 *      water splash, the twinkles) are in the module's efx/efx_ra.pack, read beside
 *      efx_enh.pack in a Red Alert mission only, and worn through the source-sheet table
 *      like every other Enhanced sheet.
 *    - THE FORMS. The crate and power-up pick-ups, the parachutes, the capture-the-flag
 *      flag, the move order's flash, the GPS launch's rocket and the stain a dead soldier
 *      lies in are 3D parts out of <ANIM>.efxm (the atom bomb's format: parts, a frame a
 *      tick of a matrix, visibility, tint, alpha, texture scroll and alpha-test level),
 *      written into the module's efx/ by their generators
 *      (tools/art/remaster/ra/crates3d.py, others3d.py) when the module is staged. Each is
 *      drawn by draw_mesh frame by frame as the lab plays it, where the engine raised the
 *      anim (Ra3dFormDef says how each is placed and how long it lives).
 *    - THE CARDS. Under Enhanced the 1996 card of an anim drawn here stands down
 *      (ra3d_anim_card), with two exceptions kept on purpose: an electrocution keeps its
 *      card, since the engine deletes the soldier or the dog and the card is the only body
 *      there is, the new arcs and glow over it; and a corpse's card stands down only where
 *      a 3D soldier's body lies (the stain is drawn under that body), and stays where none
 *      does (a 1996 soldier's body is in the card).
 *
 *  THE CLOCK of a form. A tick of the file is a tick of the 1996 anim at its own delay
 *  (adata.cpp, the lab's timing), but the engine runs some anims at another pace (a corpse
 *  holds each frame twice as long). So while the anim lives the form's frame follows the
 *  anim's own stage: stage * delay, plus the ticks spent in that stage scaled to the
 *  delay by how long the stage before it lasted. That keeps a form in step with the
 *  engine's loops too (a parachute sways while its stages loop, a flag waves for as long
 *  as it flies). Once the anim is gone a one-shot form plays out its file on the tick
 *  clock (the move flash fades) and a looping one goes with it. Armed and stepped on the
 *  tick (ra3d_efxm_track, beside efx_step), never from the draw.
 *
 *  Red Alert, Enhanced effects only. Classic draws the 1996 anims itself and the 3D view
 *  without Enhanced effects keeps the cards. Tiberian Dawn never reaches any of this: the
 *  hooks are installed for a Red Alert mission (ra3d_efxm_install) and the files are read
 *  only by one.
 *
 *  Fixed function throughout, as the atom bomb's: a matrix, a vertex colour, a texture
 *  offset, an alpha test, two blend modes and backface culling.
 * ===================================================================================== */
#pragma once

/* ------------------------------------------------------------------ the EFXM file */

struct Ra3dEfxmPart {
    char name[17];
    int tex;                        /* into the file's textures */
    unsigned char blend;            /* 0 alpha, 1 additive */
    unsigned char depth;            /* writes depth */
    unsigned char cutout;           /* alpha tested at its level; else blended */
    unsigned char twosided;
    unsigned order;                 /* below 10 drawn before the particles, else after */
    int tri0, ntris;                /* its run of the mesh's triangles */
};
/* one part on one frame */
struct Ra3dEfxmKey {
    unsigned char vis, r, g, b;
    float a, u, v, cut;
};
struct Ra3dEfxmTex { int w, h; std::vector<unsigned char> rgba; };
/* the triangles as the file has them: 3 corners of (x y z u v r g b a), in cells */
struct Ra3dEfxmCorner { float x, y, z, u, v; unsigned char r, g, b, a; };

/* One effect's file, and its mesh in the pack once attached. */
struct Ra3dEfxm {
    std::vector<Ra3dEfxmPart> parts;
    std::vector<Ra3dEfxmKey> keys;      /* frames * parts */
    std::vector<float> mats;            /* frames * parts * 12, in cells */
    std::vector<Ra3dEfxmTex> tex;
    std::vector<Ra3dEfxmCorner> corners;
    int frames = 0;
    int mesh = -1;                      /* in this pack, once attached */
    long partDraws = 0, triDraws = 0;
};

bool ra3d_efxm_read(const char* path, Ra3dEfxm& E, bool* missing);

GLuint ra3d_efxm_upload(const Ra3dEfxmTex& T);

void ra3d_efxm_attach(Ra3dEfxm& E, const char* label);

/* Whether part p is drawn on frame f (visible, alpha above nothing). */
static bool ra3d_efxm_on(const Ra3dEfxm& E, int f, int p)
{
    const Ra3dEfxmKey& K = E.keys[(size_t)f * E.parts.size() + p];
    return K.vis && K.a > 0.002f;
}

void ra3d_efxm_draw_part(Ra3dEfxm& E, int p, float x, float z, float ylift, float t);

int ra3d_efxm_sequence(const Ra3dEfxm& E, int phase, int* seq, int max);

void ra3d_efxm_begin(bool noShroud);

void ra3d_efxm_end(void);

/* ------------------------------------------------------------------ the forms */

/* How a form is placed and how long it lives. */
enum {
    RA3D_FORM_ONESHOT,      /* on the ground at the anim's point; plays its file out */
    RA3D_FORM_RIDER,        /* over the object it is attached to, at that object's height
                               (a parachute); goes with its anim */
    RA3D_FORM_LOOP,         /* on the ground at the anim's point; goes with its anim */
    RA3D_FORM_CORPSE        /* a one-shot drawn only where a 3D soldier's body lies */
};

/* Red Alert's anims with a form, by AnimType (redalert/defines.h) and IniName, how each is
   placed, and the 1996 delay its file was timed to (adata.cpp, the generators' timing). */
struct Ra3dFormDef { int etype; const char* anim; unsigned char kind; unsigned char delay; };
extern const Ra3dFormDef RA3D_FORMS[26];
static const int RA3D_NFORMS = (int)(sizeof RA3D_FORMS / sizeof RA3D_FORMS[0]);
extern Ra3dEfxm g_ra3dForm[sizeof RA3D_FORMS / sizeof RA3D_FORMS[0]];
/* A rider's hang: how far over its origin the form's lowest point is once open (the shroud
   lines' meeting point), read off the file at attach, so the load hangs from the lines. */
extern float g_ra3dFormHang[sizeof RA3D_FORMS / sizeof RA3D_FORMS[0]];
extern bool g_ra3dFormsLoaded;

/* A form being drawn: its anim, the engine frame its clock counts from, where it stands. */
struct Ra3dFormInst {
    int def, id, seen;
    float t;                            /* its frame (file ticks) on the last tick */
    float rate;                         /* file ticks a tick while its anim lives */
    int stage, stageAt, stageLen;       /* the anim's stage, since when, the last one's length */
    bool alive;                         /* its anim was in this tick's dump */
    float wx, wz, ylift;
    bool body;                          /* a corpse: a 3D soldier's body lies under it */
    bool corpseOwnerKnown;
    long long corpseOwner;
    int said;                           /* the last frame reported */
    int drawn;                          /* parts drawn this frame, both phases */
};
extern std::vector<Ra3dFormInst> g_ra3dForms;
extern long g_ra3dFormArmed;

static int ra3d_form_def(const EfxAnim& a)
{
    for (int i = 0; i < RA3D_NFORMS; i++)
        if (RA3D_FORMS[i].etype == a.etype && !strcmp(RA3D_FORMS[i].anim, a.name))
            return g_ra3dForm[i].mesh >= 0 ? i : -1;
    return -1;
}

void ra3d_efxm_load(const char* dir);

/* Red Alert's own sheets, beside efx_enh.pack's (efx_load_pack_enh has just read it, and
   efx_free takes both away). Called after it, for a Red Alert mission only. */
static void ra3d_efxm_sheets(const char* dir)
{
    if (!g_raModule || !g_efxHaveEnh) return;
    char path[512];
    snprintf(path, sizeof path, "%sra3d/efx/efx_ra.pack", dir && *dir ? dir : "");
    efx_read_pack(path, g_efxSeqsEnh, "Red Alert's own effect art");
}

void ra3d_efxm_attach_all(void);

bool ra3d_efxm_body_at(float x, float z);

/* WHERE A RIDER'S FORM STANDS: over the object its anim is attached to. The engine puts the
   anim (ObjectClass::Paradrop) 0x30 leptons over the falling object, and the object its
   height (ObjectClass::Height, leptons) over its ground point, which the 2D picture draws
   as that many leptons up the screen; so the dump's anim point is that far north of the
   object's ground point, and the height is read back off the two. Heights here are the
   projectiles' scale (efx_bullet_lift: a lepton up is a lepton across). A paratrooper's 3D
   body is lifted to his height on the same tick (the infantry pass draws him at o.ylift,
   the lift an LST's riders stand on), so he hangs under his canopy and comes down with it
   rather than standing on the ground below it; a parabomb is a projectile, drawn at its
   own height already, and its canopy rides it. The canopy is hung so its shroud lines
   meet the load (the hang, read off the file), where the 1996 picture has them meet. An
   anim on nothing (one raised by itself) stands where it is. */
static const int RA3D_RTTI_BULLET = 7;          /* redalert/defines.h RTTI_BULLET */
/* where a load meets the lines: a 3D paratrooper's shoulders over his feet, a bomb's nose
   over its middle (cells) */
static const float RA3D_RIDER_SHOULDER = 0.22f, RA3D_RIDER_NOSE = 0.05f;
void ra3d_form_rider(const EfxAnim& a, float hang, float* x, float* z, float* ylift);

/* Whether a corpse anim stands on a 3D soldier's body (its form drawn, its card not). */
static bool ra3d_efxm_corpse_body(const EfxAnim& a)
{
    for (size_t b = 0; b < g_ra3dForms.size(); b++)
        if (g_ra3dForms[b].id == a.id && RA3D_FORMS[g_ra3dForms[b].def].etype == a.etype)
            return g_ra3dForms[b].body;
    return false;
}

/* The older RA corpse overlay belongs to the same local corpse family as the
   retained soldier, including when the camera changes or that family is retired.
   A dying live actor is allowed until it enters the retained-corpse list. */
inline bool ra3d_corpse_form_view_on() {
    static const bool on=[](){const char* p=getenv("OPENCNC3D_RA_CORPSE_FORM_VIEW");return !p||strcmp(p,"0");}();return on;
}
bool ra3d_corpse_form_selected(Ra3dFormInst& form);
extern size_t g_ra3dCorpseFormOffers,g_ra3dCorpseFormAccepted,g_ra3dCorpseFormRejected;
/* THE FORMS' DRAW, phase 0 before the particles and phase 1 after them. */
extern long g_ra3dFormDraws;
void ra3d_efxm_draw_forms(int phase);

void ra3d_efxm_dump(void);

/* ------------------------------------------------------------------ the hooks */

/* The Tiberian Dawn anim an own effect with no counterpart rides, so the particle tick
   takes it: SMOKE_M, whose cartridge recipe is empty and fires nothing of its own. */
static const int RA3D_EFXM_CARRIER = 35;

/* Red Alert's recipe of its own for this anim, or NULL. */
static const char* ra3d_efxm_own_recipe(const char* anim)
{
    if (!strcmp(anim, "ATOMSFX")) return NULL;          /* the atom bomb's file decides */
    for (int i = 0; i < EFX_RA_NRECIPE; i++)
        if (!strcmp(EFX_RA_RECIPE[i].anim, anim)) return EFX_RA_RECIPE[i].recipe;
    return NULL;
}

/* For ra3d_efx_type: an anim with no Tiberian Dawn counterpart that has an effect of its
   own here rides the carrier; anything else keeps its card. */
static int ra3d_efxm_type(int etype, const char* anim)
{
    if (ra3d_efxm_own_recipe(anim)) return RA3D_EFXM_CARRIER;
    for (int i = 0; i < RA3D_NFORMS; i++)
        if (RA3D_FORMS[i].etype == etype && !strcmp(RA3D_FORMS[i].anim, anim) && g_ra3dForm[i].mesh >= 0)
            return RA3D_EFXM_CARRIER;
    return EFX_TYPE_HOST;
}

static bool ra3d_atom_is(const EfxAnim& a);   /* ra3d_atom_mod.h, below */
void ra3d_atom_draw(int phase);        /* ra3d_atom_mod.h, below */

/* g_efxRecipeOf: the recipe of its own an anim fires. The large fireball off a dying
   building's plot stays the building's blast (FRAG3, ra3d_effects_mod.h); every other
   large fireball is Red Alert's own. */
static const char* ra3d_efxm_recipe(const EfxAnim& a, const char* rname)
{
    if (!g_raModule || !g_efxEnhOn) return rname;
    if (ra3d_atom_is(a)) return "ATOM_BLAST_RA";
    if (a.etype == 0 && !strcmp(rname, "FRAG3")) return rname;
    const char* own = ra3d_efxm_own_recipe(a.name);
    return own ? own : rname;
}

/* g_efxHostMeshes: the atom bomb's parts and the forms'. */
static void ra3d_efxm_host_meshes(int phase)
{
    ra3d_atom_draw(phase);
    ra3d_efxm_draw_forms(phase);
}

/* The hooks, for a Red Alert mission (after ra3d_efx_install's). The atom bomb's own
   (ra3d_atom_mod.h) are reached through these. */
static void ra3d_efxm_install(void)
{
    if (!g_raModule) return;
    g_efxRecipeOf = ra3d_efxm_recipe;
    g_efxHostMeshes = ra3d_efxm_host_meshes;
}
