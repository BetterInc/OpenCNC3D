/* ================================================================================== *
 *  unityvfx_mod.h -- Unity particle effects, replayed. EXPERIMENTAL ART ONLY.
 *
 *  WHAT THIS IS
 *    An explosion authored in Unity as a Shuriken particle-system prefab (the Vefects
 *    "Explosions VFX - URP" pack, VFX_Explosion_Generic), drawn in the game so that it
 *    looks the way Unity draws it. It replaces the cartridge's explosion for the anims
 *    listed in UVFX_CLAIM below, and only while experimental art is on.
 *
 *  THE SPLIT, and why it is where it is.
 *    Unity's SIMULATION is not reproduced. The prefab's noise module, its collisions
 *    and its private per-particle random streams cannot be matched outside Unity, so
 *    Unity runs it: tools/art/unity_vfx/Editor/OpenCNC3DVfxBake.cs steps the prefab at 60 Hz
 *    with fixed seeds and records every live particle's state, for several seeds. This
 *    file replays those recordings. Which seed and which heading an explosion gets is
 *    hashed from the engine anim's id, so the same game draws the same explosions.
 *
 *    Everything AFTER the simulation is reproduced here, and was checked against Unity
 *    rather than written from its documentation:
 *      - geometry: billboards, horizontal billboards, stretched billboards and mesh
 *        particles, view or locally aligned, rebuilt from the recorded state. Checked
 *        against Unity's own baked geometry (tools/art/unity_vfx/check_recon.py):
 *        under 2 mm off at every vertex of every system, streams exact. Three things
 *        Unity does that nobody would guess are in there because of that check: a
 *        horizontal billboard is 1/sqrt(2) of its nominal size; a view-aligned billboard
 *        turns by its Euler rotation with the ROLL negated; mesh normals take the
 *        inverse transpose of the per-axis size.
 *      - the seven shaders the explosion uses, transcribed from their URP forward pass.
 *      - URP's bloom and ACES tonemap, checked against Unity's own post-processed frames
 *        (tools/art/unity_vfx/urp_post.py): 0.08 of a level mean difference over six
 *        frames from flash to smoke. The bloom scatter is the MEASURED 0.5 rather than
 *        the 0.7 the pack's profile leaves at its default: 0.7 was two to twenty-seven
 *        levels out, 0.5 is exact.
 *
 *  THE LAYER. Unity blends these particles in linear light, in a high range buffer, and
 *    then blooms and tonemaps the result. The game's picture is none of those things: it
 *    is display encoded and graded by its own chain. So the explosion is drawn into a
 *    layer of its own -- sixteen bit float, the scene's size, depth tested against the
 *    scene's depth by hand in the shader -- that holds, per pixel, the light the effect
 *    adds (rgb) and how much of what is behind it survives (a). Alpha blended particles
 *    blend into it with the separate function (SRC_ALPHA, ONE_MINUS_SRC_ALPHA | ZERO,
 *    ONE_MINUS_SRC_ALPHA), additive ones add to rgb and leave a alone. That makes
 *    "background * a + rgb" exactly what Unity's blending would have produced over that
 *    background, whatever the background turns out to be. The layer is then bloomed,
 *    tonemapped and laid over the game's FINISHED tactical view, after the game's own
 *    grade and gamma and before the sidebar, so the game's look does not change and the
 *    explosion's does not either.
 *
 *  WHAT IS NOT REPRODUCED:
 *    the particle point light (the game's own explosion light still fires), the
 *    screen-wide vignette and chromatic aberration of the pack's demo profile, and
 *    Unity's max particle size clamp. The bloom is the effect's own light only: Unity
 *    would also bloom a background brighter than 1.0, and the game has none.
 *
 *  TIER 1: absent. No shaders, no float targets. The cartridge's explosion draws, as it
 *    always has. docs/tier1-gap.md has the row.
 * ================================================================================== */
#ifndef OPENCNC3D_UNITYVFX_MOD_H
#define OPENCNC3D_UNITYVFX_MOD_H

#include <zlib.h>
#include <vector>
#include <string>
#include <map>

#ifndef GL_SRGB8_ALPHA8
#define GL_SRGB8_ALPHA8 0x8C43
#endif
#ifndef GL_TEXTURE_MAX_LEVEL
#define GL_TEXTURE_MAX_LEVEL 0x813D     /* GL 1.2; the Windows header stops at 1.1 */
#endif
#ifndef GL_FUNC_ADD
#define GL_FUNC_ADD 0x8006
#endif

/* WHICH ENGINE EXPLOSION BECOMES WHICH UNITY ONE is data, not code: vfx3d/claims.txt, one
   line per engine AnimType, "TYPE PACK LIFT", LIFT in Unity metres above the ground (the
   "Aerial" prefabs are authored for mid-air and were chosen as seen three metres up).
   Claimed by TYPE rather than by art name because two anims share one: ANIM_GRENADE and
   ANIM_VEH_HIT2 are both "VEH-HIT2" to the renderer. */
struct UvfxRule { int type, pack; float liftM, size; };   /* size: on top of the scale, 1 as made */

/* ------------------------------------------------------------------ the pack */
enum UvfxKind { UVK_PYRO, UVK_FLASH, UVK_WICKS, UVK_DECAL, UVK_SPRITEDEBRIS, UVK_CONCRETE,
                UVK_DISTORT, UVK_PYRONEW, UVK_PYROFIRE, UVK_DIRTDEBRIS,
                /* the gun pack's Shader Graphs */
                UVK_FUMES, UVK_SMOKEM, UVK_SMOKETRAIL, UVK_SPARK, UVK_EMBER,
                UVK_PYRONEWU, UVK_COUNT };
enum UvfxMode { UVM_BILLBOARD, UVM_HORIZONTAL, UVM_STRETCH, UVM_MESH };

struct UvfxTex {
    std::string name;
    int w, h, srgb, wrap, point, mips;
    GLuint gl;
    std::vector<unsigned char> px;     /* freed after upload */
};
struct UvfxMesh {
    std::vector<float> v;              /* 16 floats a vertex: pos3 nrm3 tan4 uv2 col4 */
    std::vector<unsigned> idx;
};
struct UvfxMat {
    UvfxKind kind;
    std::map<std::string, std::vector<float> > p;   /* every float and colour of the .mat */
    std::map<std::string, int> tex;                 /* slot -> texture index */
    float f(const char* k, float d) const {
        std::map<std::string, std::vector<float> >::const_iterator it = p.find(k);
        return (it == p.end() || it->second.empty()) ? d : it->second[0];
    }
    void v4(const char* k, float* o, float d) const {
        std::map<std::string, std::vector<float> >::const_iterator it = p.find(k);
        for (int i = 0; i < 4; i++)
            o[i] = (it != p.end() && (int)it->second.size() > i) ? it->second[i] : d;
    }
};
struct UvfxSys {
    int index;                         /* the system's slot in the recording */
    UvfxMode mode;
    int viewAligned;
    int mat;
    std::vector<int> meshes;
    float fudge, lengthScale, velocityScale;
    /* the system's transform scale (a "Large" variant is its prefab at x2): it multiplies
       the particle SIZE, except for a mesh aligned to the system, and nothing else --
       fitted against Unity's own geometry (tools/art/unity_vfx/recon.py system_scale) */
    float scale;
    int tilesX, tilesY;
    /* A LOCAL-SPACE system records its particles in its own space; where that space sits
       off the prefab's origin (the gun pack's flash and smoke sit centimetres along the
       barrel) its offset and turn come with it, in Unity metres. */
    int local;
    float loff[3], lrot[9];
    int simLocal;                      /* simulates in its own space (moves with its emitter) */
    std::string name;
};
/* One recorded seed: frame f's system s is recs[off[f*nsys+s] .. +cnt] of 30 floats. */
struct UvfxSeed {
    std::vector<float> recs;
    std::vector<unsigned> off, cnt;
};
enum { UVR_SEED = 0, UVR_POS = 1, UVR_ROT = 4, UVR_SIZE = 7, UVR_COL = 10, UVR_VEL = 14,
       UVR_LIFE = 17, UVR_START = 18, UVR_C1 = 19, UVR_C2 = 23, UVR_TILE = 27, UVR_MESH = 29,
       UVR_N = 30 };

/* One Unity prefab, recorded: its systems, materials, meshes and seeds. Textures are
   not here: several prefabs share the same 2048 flipbooks, so they live once, by name,
   in g_uvTex (vfx3d/_textures/). */
/* A system with a Lights module: each of its live particles is a point light. */
struct UvfxLightSpec {
    int sys;
    UvfxSys where;                     /* only its local offset and turn are used */
    float col[3];                      /* linear colour times intensity */
    float range, intensityMul, rangeMul;
    int useParticleColor, sizeAffectsRange, alphaAffectsIntensity;
};
/* A TRAILS MODULE in Ribbon mode: the system's live particles joined oldest first into a
   strip facing the camera, and (attach) on to the emitter itself. Unity's curves along
   the trail are sampled at 33 points. */
struct UvfxRibbonSpec {
    int sys, mat, mode, texMode, sizeWidth, inherit, attach;
    float widthMul;
    UvfxSys where;
    float width[33], color[33][4];
};
/* A TRAIL RENDERER (the component): a ribbon through the emitter's own past positions,
   each kept `time` seconds, its width and colour read off Unity's curves by the point's
   place along the line, 0 at the newest end. */
struct UvfxLineSpec {
    int mat, texMode;
    float time, widthMul, texScale[2];
    float width[33], color[33][4];
};
/* ONE PARTICLE'S WHOLE LIFE in a trail recording: born at tau seconds into the bake, when
   the emitter had flown bdist metres; its records are consecutive frames from `first`. */
struct UvfxLife {
    float tau, bdist;
    int first;
    std::vector<unsigned> rec;         /* index of its record in each frame, first.. */
};
struct UvfxPack {
    std::string name;
    std::vector<UvfxLightSpec> lights;
    std::vector<UvfxRibbonSpec> ribbons;
    std::vector<UvfxLineSpec> lines;
    float move[3], moveStop;           /* a trail recording's flight; move 0 for a still one */
    int trail;
    std::vector<std::vector<std::vector<UvfxLife> > > lives;   /* [seed][system], by bdist */
    int fps, frames, nsys;
    std::vector<UvfxMesh> mesh;
    std::vector<UvfxMat>  mat;
    std::vector<UvfxSys>  sys;
    std::vector<UvfxSeed> seed;
};
extern std::vector<UvfxTex>      g_uvTex;
extern std::map<std::string, int> g_uvTexIdx;
extern std::vector<UvfxPack>     g_uvPacks;
extern std::vector<UvfxRule>     g_uvRules;
struct g_uv_t { int loaded, failed, uploaded; };
extern g_uv_t g_uv;

/* ------------------------------------------------------------------ instances */
struct UvfxInst {
    int   animId, seed, pack;
    int   anyShroud;                   /* a superweapon: drawn under the shroud too */
    int   surfaced;                    /* its start point has been checked against the picture */
    float lift;                        /* Unity metres above the ground */
    float spawnT;                      /* engine time (ticks) of first sight */
    float x, y, z, yaw;
    /* WHERE UNITY'S AXES GO in the game's world, row-major (game = A * unity), with the
       handedness flip in it. An explosion stands upright and is only turned about the
       vertical (uvfx_basis_yaw); a muzzle flash points down its barrel. */
    float A[9];
    float k;                           /* size on top of the metres-to-cells scale */
    /* A MUZZLE FLASH RIDES ITS GUN: the firer's socket key and the socket's slot in that
       key's list, re-read every frame the firer is drawn (-1: stays where it started). */
    int   follow, sock;
};
extern std::vector<UvfxInst> g_uvInst;

/* THE TEST STAGE (script: uvfxstage SEED SECONDS / uvfxstage off). One explosion at a
   fixed age, seen from EXACTLY the camera Unity's reference frames were rendered from
   (OpenCNC3DVfxBake.cs defaults: 50 degree field, pitched 48.7 degrees, 36 m back, the
   pack's demo sun), over black and with no scene depth, so a shot of it can be diffed
   pixel for pixel against Unity's own frame. Nothing else in the picture changes: the
   game still draws underneath and the composite simply ignores it. */
extern int g_uvStageTrail;        /* the stage is showing a trail (uvfx_after_resolve) */
struct g_uvStage_t { int on, seed, pack; float t; float dist; int aim; float lift; };
extern g_uvStage_t g_uvStage;
/* WHAT HAS BEEN CLAIMED, by engine anim id. The engine REUSES an anim's slot as soon as
   it is done with it, so a remembered id alone would swallow whatever anim takes the
   slot next -- a muzzle flash, a fire -- and draw nothing for it. An entry therefore
   holds the anim's type and last stage: the same type at the same or a later stage is
   the same anim; anything else in that slot is a new one. */
struct UvfxClaimed { int type, lastStage, lastSeen; };
extern std::map<int, UvfxClaimed> g_uvClaimed;
/* AND IT MUST HAVE BEEN THERE AT THE LAST STEP. A live anim is seen at every step, so a
   slot empty at the previous step holds a new anim whatever its stage says. The stage
   alone was not enough: a tank shell's hit (VEH-HIT3) reports stage 0 all its short life,
   so every later hit landing in the same slot read as the first one still playing, and a
   tank firing steadily at one target drew its first explosion and then none at all. */
extern int g_uvClaimStep, g_uvClaimPrev;
extern int g_uvSpawned, g_uvDrawnFrames, g_uvLastLive;

bool uvfx_read_file(const std::string& path, std::vector<unsigned char>& out);
static unsigned uvfx_u32(const unsigned char* p)
{
    return (unsigned)p[0] | ((unsigned)p[1] << 8) | ((unsigned)p[2] << 16) | ((unsigned)p[3] << 24);
}
static bool uvfx_inflate(const unsigned char* src, size_t n, std::vector<unsigned char>& out, size_t raw)
{
    out.resize(raw);
    uLongf dl = (uLongf)raw;
    return uncompress(&out[0], &dl, src, (uLong)n) == Z_OK && dl == raw;
}

bool uvfx_load_tex(const std::string& dir, UvfxTex& t);

bool uvfx_load_seed(const std::string& path, UvfxSeed& s, const UvfxPack& pk);

bool uvfx_load_mesh(const std::string& path, UvfxMesh& m);

char* uvfx_tok(char** s, char ch);

std::vector<float> uvfx_nums(const char* s);

void uvfx_upload(void);
/* One pack, vfx3d/<name>/fx.txt and its files; its textures into the shared table. */
static float uvfx_srgb2lin(float c);
static bool uvfx_life_before(const UvfxLife& a, const UvfxLife& b) { return a.bdist < b.bdist; }
bool uvfx_load_pack(const std::string& root, const std::string& name, UvfxPack& pk);

static int uvfx_pack_index(const char* name)
{
    for (size_t i = 0; i < g_uvPacks.size(); i++) if (g_uvPacks[i].name == name) return (int)i;
    return -1;
}
extern std::string g_uvRoot;
/* defined with the guns and the maths further down */
static bool uvfx_has_muzzle(const char* type);
static bool uvfx_any_muzzle(void);
bool uvfx_trail_near(float x, float z);
extern int g_uvPuffsTaken;
int  uvfx_rtti_of(ObjKind k);
static void uvfx_basis_yaw(float yaw, float* A);
int uvfx_pack_get(const char* name);
void uvfx_load_guns(const std::string& root);
void uvfx_load_trails(const std::string& root);
static bool uvfx_any_trail(void);
void uvfx_trail_start(const EfxFire& f, int frame, const float* from);

void uvfx_load(const char* base);

/* LOADED AT ITS FIRST USE, not at the start (boot_art.h). It is drawn only under
   experimental art, which nothing switches on, so at the start its 33 textures and its seed
   records only took memory. game_boot names the folder (uvfx_defer: the first start's, as
   uvfx_load kept the first start's) and uvfx_ensure loads from it, through uvfx_load
   unchanged, the first time uvfx_available's switches all pass or a picker verb asks for
   it. Needs the live GL context, as uvfx_load always has. */
extern std::string g_uvBase;
extern bool g_uvBaseSet;
static void uvfx_defer(const char* base)
{
    if (g_uvBaseSet) return;
    g_uvBase = base ? base : "";
    g_uvBaseSet = true;
}
static void uvfx_ensure(void)
{
    if (g_uv.loaded || g_uv.failed || !g_uvBaseSet) return;
    uvfx_load(g_uvBase.c_str());
}

/* ------------------------------------------------------------------ switch */
static bool uvfx_available(void)
{
    if (!(g_fx.enabled && g_fx.experimental_textures && g_fx.uvfx_on && fx_gl_ready))
        return false;
    uvfx_ensure();
    return g_uv.loaded != 0;
}

/* THE CLAIM, called by efx_step for every live anim on every step. An anim this takes
   draws nothing through the cartridge's recipe: the Unity explosion is instead. Once an
   anim is claimed it stays claimed for its whole life -- if the switch goes off mid
   explosion the cartridge's recipe does not start halfway through -- and a NEW anim in a
   reused slot is judged afresh (see UvfxClaimed). */
static const UvfxRule* uvfx_rule_for(int type)
{
    for (size_t i = 0; i < g_uvRules.size(); i++) if (g_uvRules[i].type == type) return &g_uvRules[i];
    return NULL;
}
bool uvfx_claim_override(int type, const char* pack, float lift, float size);

bool uvfx_claim(const EfxAnim& an, int frame);
/* For the effects module: is this live anim one the Unity explosion took? */
static bool uvfx_is_claimed(const EfxAnim& an)
{
    std::map<int, UvfxClaimed>::const_iterator it = g_uvClaimed.find(an.id);
    return it != g_uvClaimed.end() && it->second.type == an.type;
}

/* ------------------------------------------------------------------ camera */
extern float g_uvMV[16], g_uvP[16], g_uvVP[16], g_uvInvP[16];
extern float g_uvR[3], g_uvU[3], g_uvF[3], g_uvCam[3];
extern int   g_uvHaveCam;

void uvfx_capture_basis(void);
/* Taken where the cartridge's effects are drawn, so it is the world camera exactly. */
void uvfx_muzzle_fires(void);
extern int  g_uvFiresTaken;           /* the shots were taken this frame, before the effects */
void uvfx_capture_camera(void);

void uvfx_euler(float rxd, float ryd, float rzd, float* m);
static void uvfx_m3mul(const float* a, const float* b, float* o)
{
    for (int r = 0; r < 3; r++) for (int c = 0; c < 3; c++) {
        o[r * 3 + c] = 0;
        for (int k = 0; k < 3; k++) o[r * 3 + c] += a[r * 3 + k] * b[k * 3 + c];
    }
}
static float uvfx_srgb2lin(float c)
{
    return c <= 0.04045f ? c / 12.92f : powf((c + 0.055f) / 1.055f, 2.4f);
}

/* THE MAPPING FROM UNITY'S NUMBERS TO THE GAME'S. Unity's world is left handed and GL's
   right handed; taking Unity's coordinates with z negated (M = diag(1,1,-1)) and giving
   the camera the game's own right/up/forward reproduces Unity's picture, not its
   mirror image -- a point's screen x and y are the same dot products either way. The
   winding a face shows on screen is therefore Unity's too, which is why the draw sets
   glFrontFace(GL_CW): Unity calls a clockwise face the front. Then the effect is
   turned by its heading, scaled from metres to cells, and put where the engine put the
   anim. */
struct UvfxFrame {
    float S;                 /* cells per Unity metre */
    float A[9];              /* Unity's axes in the game's world, row-major, M included */
    float ox, oy, oz;        /* the anim's place */
};
static inline void uvfx_dir(const UvfxFrame& F, float ux, float uy, float uz, float* o)
{
    o[0] = F.A[0] * ux + F.A[1] * uy + F.A[2] * uz;
    o[1] = F.A[3] * ux + F.A[4] * uy + F.A[5] * uz;
    o[2] = F.A[6] * ux + F.A[7] * uy + F.A[8] * uz;
}
/* An upright effect turned by `yaw` about the vertical: M = diag(1,1,-1), then the
   heading. What every explosion is. */
static void uvfx_basis_yaw(float yaw, float* A)
{
    const float c = cosf(yaw), s = sinf(yaw);
    A[0] = c;  A[1] = 0; A[2] = -s;
    A[3] = 0;  A[4] = 1; A[5] = 0;
    A[6] = -s; A[7] = 0; A[8] = -c;
}
void uvfx_basis_aim(const float* f0, const float* u0, float* A);
UvfxFrame uvfx_sys_frame(const UvfxFrame& F, const UvfxSys& s);
static inline void uvfx_point(const UvfxFrame& F, const float* u, float* o)
{
    uvfx_dir(F, u[0], u[1], u[2], o);
    o[0] = F.ox + o[0] * F.S; o[1] = F.oy + o[1] * F.S; o[2] = F.oz + o[2] * F.S;
}

extern const char* UVFX_VS;

extern const char* UVFX_FS_COMMON;

extern const char* UVFX_FS_FLIPBOOK;

extern const char* UVFX_FS_PYRO;

extern const char* UVFX_FS_PYRONEW;

extern const char* UVFX_FS_PYRONEWU;

extern const char* UVFX_FS_PYROFIRE;

extern const char* UVFX_FS_DIRTDEBRIS;

extern const char* UVFX_FS_FLASH;

extern const char* UVFX_FS_WICKS;

extern const char* UVFX_FS_DECAL;

extern const char* UVFX_FS_LIT;

extern const char* UVFX_FS_SPRITEDEBRIS;

extern const char* UVFX_FS_CONCRETE;

extern const char* UVFX_FS_DISTORT;

/* ---- THE GUN PACK'S FIVE SHADER GRAPHS (Realistic Gun VFX, URP), ported from the
   shader text Shader Graph itself generates (OpenCNC3DVfxBake.DumpShaderGraphs), node for
   node. None of them applies the material's _Texture_ST: each graph samples at the raw
   particle UV. Blend and cull come from the pack (make_pack.py): fixed in the three
   unlit graphs, the material's own in the two lit ones. */

extern const char* UVFX_FS_FUMES;

/* S_Spark: unlit, Blend SrcAlpha OneMinusSrcAlpha, the texture's red as both shape and
   coverage. */
extern const char* UVFX_FS_SPARK;

/* S_Ember: no texture at all, a round dot cut by Shader Graph's Sphere Mask on the
   four-component UV (the default particle streams leave its z and w at zero). */
extern const char* UVFX_FS_EMBER;

extern const char* UVFX_FS_SMOKEM;

extern const char* UVFX_FS_SMOKETRAIL;

extern GLuint g_uvProg[UVK_COUNT];
extern int    g_uvProgTried;

/* glBlendFuncSeparate is GL 1.4; the Windows header stops at 1.1, so it is resolved here
   the way fx_gl.h resolves the rest. Without it the layer cannot keep its coverage and
   the feature stays off rather than drawing wrong. */
typedef void (APIENTRY *UVPFNBLENDFUNCSEPARATE)(GLenum, GLenum, GLenum, GLenum);
extern UVPFNBLENDFUNCSEPARATE uv_glBlendFuncSeparate;
/* A separate pair is not shadowed by the state cache (gl_state_cache.h); setting one makes
   the factors unknown until the next glBlendFunc. */
static inline void gls_uv_blend_func_separate(GLenum a, GLenum b, GLenum c, GLenum d)
{ (uv_glBlendFuncSeparate)(a, b, c, d); gls_blend_written(); }
#define uv_glBlendFuncSeparate(a, b, c, d) gls_uv_blend_func_separate(a, b, c, d)

GLuint uvfx_link(const char* fs1, const char* fs2, const char* label, const char* fs3 = NULL);

extern const char* UVFX_FS_PREFILTER;
extern const char* UVFX_FS_BLURH;
extern const char* UVFX_FS_BLURV;
extern const char* UVFX_FS_UPSAMPLE;

extern const char* UVFX_FS_COMPOSITE;

extern GLuint g_uvPPre, g_uvPBlurH, g_uvPBlurV, g_uvPUp, g_uvPComp;
extern FxRT   g_uvLayer, g_uvDist, g_uvOut;
extern FxRT   g_uvDown[8], g_uvUp[8];

bool uvfx_programs(void);

/* ------------------------------------------------------------------ one particle */
struct UvfxP {                                     /* one particle at the draw's instant */
    float r[UVR_N];
};

void uvfx_state(const UvfxPack& pk, const UvfxSeed& sd, int sys, float t, std::vector<UvfxP>& out);

/* ------------------------------------------------------------------ drawing */
struct UvfxDrawItem { int inst, sys; float key; float c[3]; int trail, ribbon, line; };
/* One particle light at the draw's instant: place and range in cells, linear colour times
   intensity, and the cells per metre of the effect it belongs to. */
struct UvfxLight { float p[3], range, col[3], cpm; };
extern std::vector<UvfxLight> g_uvLights;
extern int g_uvLightsLast;

void uvfx_set_common(GLuint p, const UvfxFrame& F, float t);

static void uvfx_bind_tex(GLuint p, const UvfxMat& m, const char* slot, const char* uni, int unit)
{
    std::map<std::string, int>::const_iterator it = m.tex.find(slot);
    glActiveTexture(GL_TEXTURE0 + unit);
    glBindTexture(GL_TEXTURE_2D, it == m.tex.end() ? 0 : g_uvTex[it->second].gl);
    fx_set1i(p, uni, unit);
}

void uvfx_set_material(GLuint p, const UvfxMat& m);

GLenum uvfx_gl_blend(int b);
static void uvfx_blend_of(const UvfxMat& m, int* src, int* dst)
{
    const bool one = m.p.count("_Src1") > 0;
    const bool lit = m.kind == UVK_CONCRETE;          /* declares no blend: opaque */
    *src = (int)m.f(one ? "_Src1" : "_Src", lit ? 1.0f : 5.0f);
    *dst = (int)m.f(one ? "_Dst1" : "_Dst", lit ? 0.0f : 10.0f);
}
static bool uvfx_opaque(const UvfxMat& m)
{
    int a, b;
    uvfx_blend_of(m, &a, &b);
    return b == 0;
}
void uvfx_state_for(const UvfxMat& m);

void uvfx_quad(const float* c, const float* uv0, float tu, float tv, float tw, float th);

void uvfx_draw_system(const UvfxInst& in, const UvfxSys& S, const UvfxFrame& F,
                             float t, const std::vector<UvfxP>& P);

/* ================================================================== GUNS
   MUZZLE FLASHES, played where the engine says a shot left, at the gun that fired it.

   THE SHOT is the engine's own record (EFX|FIRE, one per projectile TechnoClass::Fire_At
   launches): who fired, which weapon, and which barrel of a two-shooter. So a flash
   lands on the tick the round leaves, on small arms whose rounds are never seen in
   flight as much as on a cannon.

   THE GUN is a SOCKET on the firer's authored model (vfx3d/sockets.txt, measured off the
   models by tools/art/unity_vfx/sockets.py): the tip of the rifle in a soldier's hands,
   carried by his weapon bone through whatever clip he is playing, or a barrel's muzzle
   ring on a tank's turret, turned with the turret. Each drawn frame, every socketed
   object that is drawn leaves its sockets here in world space; a shot then starts its
   flash at the socket, pointing out of the barrel, and the flash RIDES the socket for
   as long as it lives (every system in the gun pack simulates in its own local space,
   so in Unity too it moves with the gun).

   WHICH FLASH is data (vfx3d/muzzles.txt): "TYPE WEAPON SET PACK SIZE [BURST GAP]", the
   engine type, 0 primary or 1 secondary, the socket set, the Unity prefab and a size on
   top of the metres-to-cells scale (the gun pack is authored at real size, a rifle's flash
   a few centimetres across). Several lines for one weapon all play. BURST flashes play
   per shot, GAP engine ticks apart (default one): the engine fires the rifleman's gun
   once, but his 3D shoot clip kicks the rifle three times, 3 ticks apart (measured on
   the muzzle socket), and one flash against three kicks reads as a misfire. A set of two sockets is
   picked by the engine's barrel (0 the one a first shot leaves, 1 a second); a set of
   four is two per side, taken in turn.

   An object with no socket this frame (off screen, or drawn as a sprite) gets no flash:
   there is no gun to put it on. */
struct UvfxSockDef {
    std::string model, set;
    int index;
    int bone;                          /* -1 when the socket rides a part            */
    std::string boneName, partName;
    float p[3], f[3], u[3];
};
extern std::vector<UvfxSockDef> g_uvSockDefs;
struct UvfxSockXf { float p[3], f[3], u[3], k; };
struct UvfxSockRec {
    int serial;                        /* the frame these were placed on */
    std::vector<int> def;              /* g_uvSockDefs index of each     */
    std::vector<UvfxSockXf> xf;        /* world space                    */
};
extern std::map<int, UvfxSockRec> g_uvSock;       /* key: RTTI kind * 100000 + heap id */
extern int g_uvSerial;
struct UvfxMuzzleRule { std::string type, set; int which, pack; float size; int burst; float gap; };
/* the rest of a burst, waiting for its tick: the socket is looked up again then, so each
   flash starts where the barrel is when it plays */
struct UvfxBurstQ { EfxFire f; int key, slot, rule, k; float due; };
extern std::vector<UvfxBurstQ> g_uvBursts;
extern std::vector<UvfxMuzzleRule> g_uvMuzzles;
struct UvfxFireQ { EfxFire f; int frame; };
extern std::vector<UvfxFireQ> g_uvFires;
extern std::map<int, int> g_uvTurn;               /* key * 2 + weapon -> shots taken */
extern int g_uvMuzzleSpawned, g_uvFiresNoSocket;

/* Does anything want this model's sockets? Cheap enough to ask on every draw. */
static bool uvfx_sock_wanted(const M3Model& m)
{
    /* (uvfx_available first: it is what loads the muzzle rules at the first use) */
    if (!uvfx_available() || g_uvMuzzles.empty()) return false;
    for (size_t i = 0; i < g_uvSockDefs.size(); i++) if (g_uvSockDefs[i].model == m.type) return true;
    return false;
}

void uvfx_sock_put(UvfxSockRec& rec, int di, const float* mat, const float* p, const float* f,
                          const float* u, float k);

bool uvfx_sock_demand(const SimObject& o);

void uvfx_sock_soldier(const SimObject& o, const M3Model& m, const M3Draw& d);

void uvfx_sock_vehicle(const SimObject& o, const M3Model& m, const M3Draw& d);

/* WHERE EACH FLYING ROUND LEFT FROM. The engine launches a tank shell or an infantry
   rocket from a point of its own at altitude 0, so its model skims the ground from in front
   of the firer while the muzzle flash plays at the barrel or up on the launcher: three
   places for one shot. A shot with a socket records the barrel (s) and the engine's launch
   point as the model would be drawn there (e); the model and its trail are then drawn
   offset by s - e, fading along the first UVFX_LAUNCH_EASE cells flown so the round
   leaves the barrel and joins the engine's line of flight. A tank shell keeps the
   barrel's height for the whole flight: it flies level from the gun, and its Unity hit is
   set off above the ground (vfx3d/claims.txt, VEH-HIT3), so a shell dropped to the ground
   ran in under its own explosion. Rockets and missiles sink to the ground they skim,
   where their hits are set off.
   Keyed by the bullet's heap id and type; a new shot with the same id replaces it. */
static float efx_bullet_centre_lift(float ylift, bool lay_flat);   /* cnc_eyes.cpp, after draw_mesh */
struct UvfxLaunch { int bullet, btype, hold, rigid; float s[3], e[3]; };
extern std::vector<UvfxLaunch> g_uvLaunch;
static const float UVFX_LAUNCH_EASE = 1.0f;
/* rounds the engine has just fired, by id: a trail still following an older round with
   the same id stops, since that id now names the new one */
struct UvfxNewRound { int bullet, btype, frame; };
extern std::vector<UvfxNewRound> g_uvNewRounds;

static void uvfx_launch_forget(int bullet, int btype)
{
    for (size_t i = 0; i < g_uvLaunch.size(); i++)
        if (g_uvLaunch[i].bullet == bullet && g_uvLaunch[i].btype == btype) {
            g_uvLaunch.erase(g_uvLaunch.begin() + (long)i);
            return;
        }
}

void uvfx_launch_note(const EfxFire& f, const float* from, bool rigid = false);

bool uvfx_launch_offset(int id, int type, float wx, float wz, float out[3]);

void uvfx_launch_prune(void);

/* The engine's shot, straight from the dump: queued for the next drawn frame, where the
   firer's sockets are known. */
extern bool (*g_uvRigidLaunch)(const EfxFire&, float[3]);
void uvfx_on_fire(const EfxFire& f);

static const char* uvfx_type_alias(const char* t)
{
    return !strcmp(t, "E1TR") ? "E1" : t;
}

static bool uvfx_any_muzzle(void) { return !g_uvMuzzles.empty(); }

/* Does this engine type have a Unity muzzle flash for any weapon? */
static bool uvfx_has_muzzle(const char* type)
{
    for (size_t i = 0; i < g_uvMuzzles.size(); i++)
        if (g_uvMuzzles[i].type == type || g_uvMuzzles[i].type == uvfx_type_alias(type)) return true;
    return false;
}

static void uvfx_place_on_socket(UvfxInst& in, const UvfxSockXf& x, float size)
{
    in.x = x.p[0]; in.y = x.p[1]; in.z = x.p[2];
    uvfx_basis_aim(x.f, x.u, in.A);
    in.k = x.k * size;
}

int uvfx_pick_slot(const UvfxSockRec& rec, const std::string& set, const EfxFire& f, int turn);

void uvfx_spawn_flash(const EfxFire& f, int key, const UvfxSockRec& rec, int slot, int r, int k, float at);

bool uvfx_muzzle_override(const char* type, int which, const char* set, const char* pack, float size,
                                 int burst = 1, float gap = 0.0f);

/* ================================================================== TRAILS
   A PROJECTILE'S TRAIL, from a Unity prefab recorded in flight (the bake flies it at a
   steady speed, -vfxMove, and a world-space system leaves its particles behind). Every
   particle of that recording is a LIFE: when and where along the flight it was born, and
   its state every frame from then on (UvfxLife). In the game the same lives are laid down
   along the projectile's own path, each at the distance the recording's emitter had
   flown when it was born, turned to the projectile's heading there; from then on each
   plays its recorded life, relative to that birth point. So rate over distance, the
   drift, the rise and the fade are Unity's, and the path is the engine's.

   The recording's flight is finite; a longer path starts the lives again from the first
   (the seam is one particle spacing). A trail keeps laying particles while its
   projectile exists and stops when it is gone; the ones already laid live out their
   recorded lives, as Unity's do when an emitter stops.

   WHICH TRAIL is data (vfx3d/trails.txt): "BULLETTYPE PACK SIZE [OPACITY]", by the engine's
   BulletType number, because two projectiles share one name (the Mammoth's tusk missile
   and the rocket soldier's rocket are both "DRAGON"). The trail starts at the barrel the
   shot left (the same socket its muzzle flash plays at), else at the engine's own launch
   point. OPACITY (default 1) multiplies a smoke ribbon's alpha: the overheat ribbons were
   made as wisps off a hot barrel, their texture's smoke band averaging 0.02 in linear, and
   behind a rocket at the game's distance they all but vanish. */
struct UvfxTrailRule { int btype, pack; float size, opacity, rise, spread, age; };
extern std::vector<UvfxTrailRule> g_uvTrailRules;
struct UvfxTrailPt { float t, p[3], D; };            /* engine ticks, world, cells flown */
struct UvfxTrailP { int sys, life; float birthT; float o[3]; float A[9]; };
struct UvfxTrail {
    int pack, seed, bullet, btype;
    float k, op = 1.0f;
    float rise = 1.0f;                             /* of the smoke's climb (UvfxTrailRule) */
    float spread = 1.0f;                           /* of its drift across and along the flight */
    float age = 0.0f;                              /* seconds its smoke is already old when laid */
    int flying;
    std::vector<UvfxTrailPt> path;
    std::vector<int> next;                         /* per recorded system: next life      */
    std::vector<float> cyc;                        /* per recorded system: metres added   */
    std::vector<UvfxTrailP> parts;
};
extern std::vector<UvfxTrail> g_uvTrails;
extern int g_uvTrailsSpawned, g_uvTrailParts;

static bool uvfx_any_trail(void) { return !g_uvTrailRules.empty(); }

bool uvfx_trail_override(int btype, const char* pack, float size, float opacity = 1.0f, float rise = 1.0f);

/* Is recorded system s drawn by this pack, as particles or as a ribbon? */
static bool uvfx_sys_drawn(const UvfxPack& pk, int s)
{
    for (size_t i = 0; i < pk.sys.size(); i++) if (pk.sys[i].index == s) return true;
    for (size_t i = 0; i < pk.ribbons.size(); i++) if (pk.ribbons[i].sys == s) return true;
    return false;
}

/* Has this trail's trail renderer still got a point younger than its time? */
static bool uvfx_line_alive(const UvfxTrail& tr, float now)
{
    const UvfxPack& pk = g_uvPacks[tr.pack];
    if (pk.lines.empty() || tr.path.size() < 2) return false;
    float tmax = 0.0f;
    for (size_t i = 0; i < pk.lines.size(); i++) if (pk.lines[i].time > tmax) tmax = pk.lines[i].time;
    return (now - tr.path[tr.path.size() - 2].t) / 15.0f <= tmax;
}

void uvfx_trails_step(float S);

bool uvfx_trail_state(const UvfxPack& pk, const UvfxTrail& tr, const UvfxTrailP& P, float now, UvfxP& out);

/* The frame a trail's already-placed particles are drawn through: world axes, its scale. */
static UvfxFrame uvfx_trail_frame(const UvfxTrail& tr, float S)
{
    UvfxFrame F;
    F.S = S * tr.k;
    for (int k = 0; k < 9; k++) F.A[k] = (k % 4 == 0) ? 1.0f : 0.0f;
    F.ox = F.oy = F.oz = 0.0f;
    return F;
}

void uvfx_draw_ribbon(GLuint p, const UvfxRibbonSpec& R, const std::vector<UvfxP>& P,
                             const UvfxFrame& F, const float* attach);

void uvfx_draw_line(GLuint p, const UvfxLineSpec& L, const UvfxTrail& tr, float cpm, float now);

/* THE WHOLE PASS, called by the chain right after its resolve has written the finished
   tactical view into g_fxNativeA and before the CRT and the sidebar. */
void uvfx_after_resolve_run(void);
extern double g_uvPassMs;
/* THE WARM-UP. The first explosion of a mission used to cost two frames of 24 and 105
   ms, measured: the programs compiling, then the driver's first real use of them and of
   100 MB of textures. So on the first frame the chain runs with the feature available,
   one explosion is drawn from the test stage into the layer and thrown away (never
   swapped in), and the stall lands at the start of the mission instead of in a fight. */
extern int g_uvWarmed, g_uvWarmRun;
extern int    g_uvTime;       /* OPENCNC3D_UVFX_TIME set: finish the GPU around the pass and time it */
void uvfx_after_resolve(void);

void uvfx_dump(void);

#endif /* OPENCNC3D_UNITYVFX_MOD_H */
