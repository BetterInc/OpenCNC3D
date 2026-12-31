/* ================================================================================== *
 *  model3d_mod.h -- authored vehicle models, lit by a real light, from .c3m files.
 *
 *  WHAT THIS IS
 *
 *  A SECOND ART SET for vehicles, drawn instead of the cartridge's model when one is
 *  installed and Enhanced Visuals is on. The console's own model stays in the mission
 *  pack, untouched, and is what Classic draws and what Win98 draws. Nothing here
 *  replaces a decode: every triangle and every texel is authored, so this module can
 *  be wrong about a tank but it cannot be unfaithful about the cartridge.
 *
 *  WHY IT IS NOT IN THE PACK. A pack vehicle is 38 to 139 triangles with 16x16
 *  textures and the console's lighting baked into its vertex colours, because the
 *  mesh path has no lights: it multiplies texture by vertex colour and that is the
 *  whole shading model. An authored vehicle is the other shape -- thousands of
 *  triangles, one atlas, and a base colour that means nothing until a light has been
 *  applied to it. Putting the second inside the first would throw away the part worth
 *  having. It gets a file and a draw of its own, the way the solid tiberium crystals
 *  already do.
 *
 *  THE LIGHT, AND WHAT IS OURS ABOUT IT
 *
 *  ALL OF IT. The cartridge has no lights, so a physically based evaluation here is
 *  an addition and is named as one. It is a single directional sun plus a two-colour
 *  hemisphere ambient:
 *
 *    - the SUN is the one the rest of the Enhanced chain already uses, the azimuth
 *      and elevation on the Visuals page. It is read from the same g_fxSunDir the
 *      ground's own term and the shadow matrix read, so turning the dial turns the
 *      light on the tank and the shadow it casts together. Using a second light here
 *      would have given a hull lit from one bearing and a shadow lying on another.
 *    - the AMBIENT is a sky colour from above and a bounce colour from below, and
 *      exists because a single sun leaves everything facing away from it pure black,
 *      which no photograph of a tank has ever looked like.
 *    - the SPECULAR is Cook-Torrance with GGX, Smith height-correlated visibility and
 *      a Schlick Fresnel: the standard metal/rough parameterisation, so the maps the
 *      artist authored against a standard viewer mean here what they meant there.
 *    - the AMBIENT SPECULAR is the usual split-sum stand-in against a flat
 *      environment. Without it every metal part reads as black, because metal has no
 *      diffuse term at all and a lone sun only ever lights the sliver of it that
 *      happens to be at the mirror angle.
 *
 *  The post chain does NOT light this a second time. Its sun term is applied to
 *  ground pixels only (the light pass tests the ground class in the normal buffer),
 *  so shadows, occlusion, bloom and the grade still reach the model while the
 *  directional light reaches it exactly once.
 *
 *  THE PLAYER COLOUR is a mask in the base map's alpha, not a second texture set. The
 *  cartridge recolours by swapping a palette, which an RGBA image cannot carry; the
 *  mask says which texels are paint and the house tint multiplies them, so a model
 *  ships once and wears every one of the eight player colours.
 *
 *  TIER 1 (Win98, Voodoo 2): ABSENT BY DESIGN, and that is a complete answer rather
 *  than a gap. Glide is fixed function with no vertex or fragment stage at all, so
 *  none of the above can be drawn there under any budget. The Win98 build keeps the
 *  cartridge's model, which is the picture it has always had and the one the charter
 *  promises. See the row this feature owns in docs/tier1-gap.md.
 *
 *  DETERMINISM. Nothing here reads a clock. The only value that advances is the belt
 *  scroll, and it is handed in from the per-tick object parse (the same g_treadNow the
 *  pack path uses) rather than sampled in the draw, so two screenshot runs of one
 *  script stay byte identical.
 * ================================================================================== */
#ifndef OPENCNC3D_MODEL3D_MOD_H
#define OPENCNC3D_MODEL3D_MOD_H
#include "model_cloth_reference.h"

/* ---- the file ---------------------------------------------------------------------
   Written by tools/art/blender_c3m.py, which carries the format's other half. Little
   endian throughout, and every count is up front so the whole file is one pass.

       char     magic[8]     "C3DMODL1"
       u32      version, nvert, nidx, npart, nsub, nmat, ntex, reserved
       char     type[8]      the engine's type name, e.g. HTNK
       f32      bbox[6]      min xyz then max xyz, model units
       vert[]   8 floats     position, normal, uv
       idx[]    u32
       part[]   u32 role, 3f pivot, char name[16]
       sub[]    u32 part, mat, idx0, nidx
       mat[]    i32 base, norm, orm, u32 flags
       tex[]    u32 w, h, nbytes, then nbytes of RGBA8

   VERSION 2 appends a tail, and puts the bone count in the header's eighth word (which
   version 1 wrote as zero):

       u32      nclip, reserved[3]
       -- present when nbone > 0 --
       skin[]   per vertex: u8 bone[4], u8 weight[4], the weights summing to 255
       bone[]   char name[32], f32 inverse bind[12] (row-major 3x4: model -> bone space)
       clip[]   char name[16], u32 nframe, f32 fps, f32 stride, u32 flags,
                then nframe * nbone * 8 floats: the bone's MODEL-space pose as
                quaternion xyzw, translation xyz and a uniform scale

   tools/art/fbx_c3m.py writes it from an FBX. A skinned model's vertices are its BIND
   pose, which is what every pass draws until something poses it (m3_pose).

   A SUBMESH is one part's triangles in one material. Splitting at bake time is what
   lets the draw be a bind and a glDrawElements per material rather than a test per
   triangle, which is the shape the pack path has and the reason it is slow. */

#define M3_MAGIC   "C3DMODL1"
#define M3_VERSION 3u          /* the newest this build reads; 1 and 2 are read too  */
#define M3_MAX_BONES 64        /* the pose palette, and the converter's own limit   */

enum { M3_ROLE_STATIC = 0, M3_ROLE_TURRET = 1 };
enum { M3_MAT_TREAD = 1 << 0, M3_MAT_NO_PLAYER = 1 << 1, M3_MAT_CLOTH = 1 << 2,
       M3_MAT_EMBLEM = 1 << 3, M3_MAT_FLUID = 1 << 4, M3_MAT_ANT_GLOSS = 1 << 5 };

/* THE SHOULDER EMBLEM'S PAINT. A material flagged M3_MAT_EMBLEM carries two stencils, the
   GDI eagle in its surface map's alpha and the Nod emblem in its normal map's alpha, over
   a colour map with the eagle painted out; the soldier's side picks one and it is painted
   in this colour. Measured: the mean of the eagle's own texels on the Tempest Rising
   rifleman's symbol sheet (T_GDI_Symbol_D), linear, so the GDI soldier's shoulder looks as
   it was painted and the Nod one's emblem is the same paint. */
#define M3_LOGO_R 0.4869f
#define M3_LOGO_G 0.4822f
#define M3_LOGO_B 0.4760f

/* (M3_CLOTH_REF, the cloth colour's reference brightness: model_cloth_reference.h) */

struct M3Part { int role; float px, py, pz; char name[17]; };
struct M3Sub  { int part, mat; unsigned idx0, nidx; };
struct M3Mat  { int base, norm, orm; unsigned flags; float clothRef=0.0f; };
struct M3Tex  { int w, h; std::vector<unsigned char> px; GLuint gl; };

enum { M3_CLIP_LOOP = 1 << 0, M3_CLIP_LOCOMOTION = 1 << 1 };
struct M3Bone { char name[33]; float ib[12]; };
struct M3Clip {
    std::string name;
    int nframe;
    float fps;
    float stride;                   /* model units of ground per loop; 0 if not a gait */
    unsigned flags;
    std::vector<float> pose;        /* nframe * nbone * 8 */
};

/* VERSION 3: A COARSER LEVEL OF DETAIL. Its own index list and submeshes over the SAME
   vertex array, using only the first nvert vertices (the exporter puts a coarser level's
   vertices first), so drawing it skins only that prefix. screen is the switch in Unreal's
   own ScreenSize measure -- the bind pose's bounding sphere, its projected diameter over
   the screen's height -- below which the level is drawn. */
struct M3Lod {
    float screen;
    unsigned nvert;
    std::vector<unsigned int> idx;
    std::vector<M3Sub> sub;
};

/* A bind/weight edit must get a fresh revision, even when it fits the existing
   vector capacity. Pointer/size stamps below also catch appended corpse caps. */
extern unsigned long long g_m3PoseRevision;
struct M3Model {
    std::string type;
    std::vector<float>        vert;   /* 8 floats each: x y z nx ny nz u v */
    std::vector<unsigned int> idx;
    std::vector<M3Part>       part;
    std::vector<M3Sub>        sub;
    std::vector<M3Mat>        mat;
    std::vector<M3Tex>        tex;
    /* version 2, a skinned model; all three empty for a rigid one */
    std::vector<unsigned char> skin;  /* 8 bytes a vertex: bone[4], weight[4] */
    std::vector<M3Bone>       bone;
    std::vector<M3Clip>       clip;
    /* THE POSED COPY OF vert, for a pose the frame's pose cache had no room for (m3_skin
       writes a pose into the cache when it can, and draws point at it through drawPosed).
       One buffer per model rather than per object, because a pose written here is drawn
       straight after and nothing reads it between two objects. */
    std::vector<float>        posed;
    /* THE BONE POSES the last m3_skin used (8 floats a bone, model space), kept so a
       point held by a bone -- the muzzle of the rifle in his hands -- can be placed on
       the pose that was just drawn. Like posed, one per model and rewritten per object. */
    std::vector<float>        pose;
    /* version 3, finest first; empty for every model without levels */
    std::vector<M3Lod>        lod;
    /* Bind/skin content identity for exact pose-cache lookups. */
    unsigned long long poseRevision;
    /* WHICH LEVEL THE NEXT POSE AND DRAW USE: -1 the full mesh, else an index into lod.
       Set by the caller for one object and handed back to -1 after it. */
    int   drawLod;
    float bb[6];
    bool  uploaded;
    /* A REMASTERED SOLDIER (einf/<TYPE>.c3m): Enhanced's own infantry, drawn with the
       experimental set OFF. The experimental set (models3d/) is a different look and
       keeps its own models; the two never stand in for each other (m3inf_set_now). */
    bool  enh;
    /* A RIGID MODEL IN GPU MEMORY: vert in one vertex buffer, and idx followed by each
       level's list in one index buffer, level l starting at lodBase[l]. Both 0 for a
       skinned model, whose vertices change with every pose, and wherever the driver has
       no buffer objects or would not make the store; the draw then reads vert and idx
       from system memory, as it always did, so both stay loaded. */
    GLuint vbo, ibo;
    std::vector<unsigned> lodBase;
    /* WHERE THE NEXT DRAW OF A SKINNED MODEL READS ITS POSE: this object's entry in the
       frame's pose cache (m3_pose_find), position and normal at 6 floats a vertex. Set by
       m3_skin and taken back to 0 by the draw that reads it; 0 draws posed. */
    const float* drawPosed;
    /* ...and which entry that is, so the draw can find the entry's GPU copy
       (m3_pose_gpu). Read only while drawPosed is set, and checked against it. */
    int drawPosedEnt;
    /* A SKINNED MODEL'S FIXED HALF IN GPU MEMORY (m3_skin_buffers): the texture
       coordinates, which no pose changes, in one buffer, and idx followed by each level's
       list in another, level l starting at skinLodBase[l]. Built from vert and idx as they
       stand, and built again if either has grown since: a torn body's ends and split seams
       are appended to both (infdeath_mod.h ir_build_caps). skinTried stops a driver that
       would not make the store from being asked again on every draw. */
    GLuint skinUv, skinIbo;
    size_t skinUvN, skinIdxN;
    bool   skinTried;
    std::vector<unsigned> skinLodBase;
    /* A SKINNED MODEL THE CARD SKINS ITSELF (m3_skin_gpu): its bind pose with each
       vertex's bones and weights in one buffer, built from vert and skin as they stand
       at revision gskinRev, and the bone palette of the pose the next draw shows, 12
       floats a bone. drawGpuSkin is set by that pose and taken back to 0 by the draw. */
    GLuint gskinVbo;
    unsigned long long gskinRev;
    size_t gskinN;
    bool   gskinTried;
    int    drawGpuSkin;
    std::vector<float> palette;
    /* WHERE THIS MODEL'S TEXTURES ARE IN ITS FILE: the file, the offset of the first
       texture record, and how many records it holds (tex may grow past them later, as a
       torn body's caps are appended). texParked: their pixels were let go after the load
       without being uploaded (an experimental model, boot_art.h), and m3_upload reads them
       again from here. buffersTried: m3_upload_buffers has run, so it never runs twice. */
    std::string texFile;
    long     texAt;
    unsigned texFromFile;
    bool     texParked;
    bool     buffersTried;
    M3Model() : poseRevision(++g_m3PoseRevision), drawLod(-1), uploaded(false), enh(false), vbo(0), ibo(0), drawPosed(0),
                drawPosedEnt(-1), skinUv(0), skinIbo(0), skinUvN(0), skinIdxN(0),
                skinTried(false), gskinVbo(0), gskinRev(0), gskinN(0), gskinTried(false),
                drawGpuSkin(0), texAt(-1), texFromFile(0), texParked(false), buffersTried(false)
    { memset(bb, 0, sizeof bb); }
};

static void m3_pose_model_changed(M3Model& m)
{
    m.poseRevision = ++g_m3PoseRevision;
    m.drawPosed = 0;
    m.drawPosedEnt = -1;
    m.drawGpuSkin = 0;
}

extern std::vector<M3Model> g_m3;
extern bool g_m3Loaded;

bool m3_available(void);

/* THE 3D SOLDIERS' OWN GATE: the same experimental look, but their own row in place of
   m3_on. The vehicle row taking the soldiers out with it would be a switch with a
   side effect nobody can see from the panel. */
/* WHICH SET OF SOLDIERS THIS PICTURE USES, whether or not it is drawing them: the
   remastered soldiers (einf/) when their row is on and experimental art is off, else the
   experimental set's (models3d/). The soldier's state is stepped with the model of the
   set that would draw him, so its clips' lengths are the ones he is shown with. With
   the remastered row off the experimental set is still the one stepped, as it was
   before the remastered soldiers existed; it is drawn only under experimental art. */
static bool m3inf_set_now(void)
{
    return !g_fx.experimental_textures && g_fx.einf_on;
}

bool m3inf_available(void);

/* THE OBSERVER, and it counts SUBMITTED geometry rather than finished pixels.
   A gate that only photographs this feature cannot tell "Classic correctly drew the
   cartridge model" from "the authored model was built and then quietly discarded", and
   those are different bugs with the same picture. Zeroed at the top of every frame by
   the renderer, so a dump reads one frame and not a session. */
extern int g_m3Drawn;     /* objects answered by an authored model this frame */
extern int g_m3Tris;     /* triangles submitted for them                     */
extern int g_m3Turn;     /* of those objects, how many had a turned turret   */
extern int g_m3InfDrawn;  /* of those, infantry, posed from a clip            */
extern int g_m3InfViewCulled, g_m3InfSockOnly;  /* colour pass: off the picture, and posed only for sockets */
extern int g_m3InfFall;  /* infantry with a model but no clip for what they
                                 are doing, handed back to their sprite           */

/* SET FOR THE SUN'S CASTER PASS ONLY. That pass re-draws the world into a depth-only
   target from the sun's box: it wants this model's SHAPE and has no use for its
   shading, and running a fragment shader that samples three atlases to write nothing
   but depth would be the most expensive way to produce the same texture. */
extern int g_m3CasterDepth;
/* Set while the 3D soldiers' own sun map is being drawn: the one caster pass in which a
   soldier draws and the shared map's pass leaves him out. */
extern int g_m3InfOwnPass;

/* SET FOR THE WATER'S REFLECTION PASS, which is the caster's other caller. That pass
   draws the world with the modelview MIRRORED about the sea, and a mirror reverses
   winding: culling back faces under it culls the front ones and turns a solid hull
   inside out. The cheap and correct answer for a pass that is already drawing the
   scene twice is to stop culling for it. */
extern int g_m3Mirrored;

int m3_find(const char* type);

int m3inf_find(const char* type);

bool m3_read_one(const char* path, M3Model& m);

void m3_upload(M3Model& m);   /* with the rest of the GL, further down */
void m3_upload_buffers(M3Model& m);

size_t m3_park_textures(M3Model& m);

bool m3_unpark_textures(M3Model& m);

void m3_load(const char* dir);

/* ---- the shader ------------------------------------------------------------------ */

extern const char* M3_VS;

extern const char* M3_FS;

extern const char* M3_NRM_FS;

/* WHAT THE CHAIN CALLS AN AUTHORED HULL. Read by the light pass as the middle of three
   bands; see the class note in fx_post.h. */
#define M3_NORMAL_CLASS 0.35f
/* A 3D SOLDIER, still inside the light pass's object band (above 0.25, below the 0.40
   of foliage) so everything that treats him as a hull still does. The contact march is
   the one reader that tells him apart: it takes a depth sample as a solid 0.6 of a cell
   deep, which is a tank's thickness, and a man a seventh of a cell deep swept that far
   drew a hard-edged dark slab on the ground beside him. */
#define M3_SOLDIER_CLASS 0.30f

extern GLuint g_m3NrmProg;
extern int    g_m3NrmTried;
/* Set for the duration of the host's normal pass and cleared with it. */
extern int    g_m3LightSplit;
extern int    g_m3NormalPass;

extern GLuint g_m3Prog;
extern int    g_m3ProgTried;

/* EVERY SHADER PARAMETER'S LOCATION, looked up once when its program links. m3_draw sets
   about forty parameters per object in each lit pass (the main view and the water's
   reflection) and eight or more in the normals pass, for every tank, yard and 3D
   soldier on the map, and asking the driver for each one by name on every draw is a
   string search that always gives the same answer. A location is fixed at link time,
   and these two programs are linked once per process and never deleted or relinked, so
   a table filled then stays right. One table per program, and not one shared, because
   the submesh parameters are set on whichever of the two is drawing and each program
   numbers them its own way. A name a program does not use holds -1 and is skipped,
   exactly as a lookup by name would be. */
struct M3Loc {
    GLint uBase, uNorm, uORM, uSunDir, uSecondSunDir, uSecondSunOn, uSecondSunCol, uSunCol, uSkyCol, uGndCol;
    GLint uEnvOn, uEnv, uEnvMaxLod, uEnvAmb, uSH, uCamPos;
    GLint uPlayer, uCloth, uClothRef, uSide, uLogo, uPlayerGain;
    GLint uTint, uShroud, uFlash, uAlpha, uLightSplit;
    GLint uObjectGrade0, uObjectGrade1, uObjectGradeRGB;
    GLint uNormalStr, uAoStr, uRoughMin, uSpecAmb, uGamma, uClass;
    GLint uModel, uUVOffset, uPlayerOn, uClothOn, uClothKey, uEmblemOn;
    GLint uFluidOn, uFluidGrowth, uAntGloss;
    GLint uBounceDelta, uBounceOn;   /* GROUND BOUNCE */
    GLint uBone;                     /* the bone palette: only the card-skinned programs */
};
extern M3Loc g_m3Loc, g_m3NrmLoc;

void m3_loc_fill(GLuint p, M3Loc& L);

/* The setters, by location: a negative one is a parameter the program does not have. */
static inline void m3_u1i(GLint l, int v) { if (l >= 0) fx_glUniform1i(l, v); }
static inline void m3_u1f(GLint l, float v) { if (l >= 0) fx_glUniform1f(l, v); }
static inline void m3_u2f(GLint l, float a, float b) { if (l >= 0) fx_glUniform2f(l, a, b); }
static inline void m3_u3f(GLint l, float a, float b, float c)
{ if (l >= 0) fx_glUniform3f(l, a, b, c); }
static inline void m3_u4fv(GLint l, int n, const float* v) { if (l >= 0) fx_glUniform4fv(l, n, v); }
static inline void m3_umat(GLint l, const float* m)
{ if (l >= 0) fx_glUniformMatrix4fv(l, 1, GL_FALSE, m); }

GLuint m3_prog(void);

GLuint m3_nrm_prog(void);

/* ---- the skin on the card -------------------------------------------------------------
   A WHOLE SOLDIER'S POSE AS A BONE PALETTE, the vertices moved by the vertex stage. The
   CPU skin (m3_skin, below) costs every vertex of the model, times its bones, once a
   frame for every soldier, and then sends the result to the card again; the palette is
   three rows a bone, about a kilobyte, and the bind pose with its bones and weights goes
   to the card once per model. The rows are the CPU skin's own matrices (m3_bone_matrices)
   and the stage blends them by the same weights, so the vertices are the CPU's to within
   the order of a few float roundings: a few edge pixels and a level or two of shade
   move, nothing else does.

   THREE PROGRAMS, ONE VERTEX STAGE: the lit draw (M3_FS), the ground-normal pass
   (M3_NRM_FS), and depth alone for the soldiers' sun map, which the CPU path draws with
   the fixed pipeline and which cannot skin. The lit and normal passes depth-test each
   other's soldiers, so gl_Position is invariant and computed by the same text in all
   three. A vertex's bones and weights ride on texture coordinate sets 1 and 2 (the
   indices as shorts, a weight as the float the CPU skin multiplies by), because this
   renderer resolves no generic-attribute entry points and glTexCoordPointer takes no
   bytes. A weight of zero has its bone index set to 0, so no unused slot reads past the
   palette. M3_GPU_BONES is the widest palette the stage holds: 96 rows, 384 of the 512
   vertex uniform components GLSL 1.20 guarantees; the shipped soldiers have 21 to 26
   bones, and a model with more is skinned on the CPU as before.

   OPENCNC3D_SKIN_GPU=0 skins every pose on the CPU exactly as before; 1 skins on the card
   on any driver; verify skins on the card and also checks every palette and the packed
   bones and weights against the CPU's own skin of the same pose (m3dump, M3GPUSKIN).
   Unset, the card skins only on the drivers it has been run on (m3_skin_gpu_mode). A torn
   body, the database's preview, and a driver that will not link these programs or make
   the buffer all keep the CPU skin. */
#define M3_GPU_BONES 32
#define M3_GPU_ROWS  96
typedef char m3_gpu_rows_check[(M3_GPU_ROWS == M3_GPU_BONES * 3) ? 1 : -1];
#define M3_GSKIN_STRIDE (8 * sizeof(float) + 4 * sizeof(short) + 4 * sizeof(float))
#define M3_STR_(x) #x
#define M3_STR(x) M3_STR_(x)

extern const char* M3_SKIN_VS;

extern const char* M3_SKIN_DEPTH_FS;

enum { M3_SKIN_LIT = 0, M3_SKIN_NRM = 1, M3_SKIN_DEPTH = 2 };
extern GLuint g_m3SkinProg[3];
extern M3Loc  g_m3SkinLoc[3];
extern int    g_m3SkinState;      /* 0 not yet asked, 1 linked, -1 refused */

/* WHERE THE UNSET SWITCH SKINS ON THE CARD: only on the drivers this path has been run on,
   Apple's own OpenGL on Apple silicon and NVIDIA's driver outside macOS. Any other driver
   links the same programs, but nothing reads its skin back (verify redoes the vertex
   stage's arithmetic on the CPU), so one that indexed the palette wrongly would draw
   broken soldiers with no way back to the CPU; there the unset switch keeps the CPU skin,
   and OPENCNC3D_SKIN_GPU=1 asks for the card anyway. macOS is decided by the build and
   Apple silicon by the vendor string, because an Intel Mac's OpenGL reports the GPU's
   maker ("Intel Inc.", "ATI Technologies Inc.", "NVIDIA Corporation") where Apple silicon
   reports "Apple". OPENCNC3D_SKIN_GPU_VENDOR stands in for the driver's vendor string in
   this one decision, so a gate can show the decision for another driver on one machine.
   M3GPUSKIN reports auto (the switch was unset), apple (a macOS build), applegl and
   nvidia (what the vendor string said); with the switch set nothing is asked and all four
   read 0. */
extern int g_m3SkinAuto, g_m3SkinApple, g_m3SkinAppleGl, g_m3SkinNvidia;

int m3_skin_gpu_mode(void);

bool m3_skin_programs(void);

void m3_upload_tex(M3Tex& t);

void m3_upload_verb(const char* type);

void m3_sample(const M3Model& m, int ci, float frame, float* out);

/* ---- the frame's poses ---------------------------------------------------------------
   ONE SKIN PER POSE PER FRAME. A 3D soldier is drawn by up to four passes a frame (his
   own sun map, the water's reflection, the main view and the normals), and each of them
   used to skin him again into the one m.posed his model shares with every other soldier
   of his type, because the next soldier's pose overwrote it between passes. The skin is
   the costly part: every vertex of the level drawn, times up to four bones.

   So the first skin of a pose in a frame is written into this cache, and every later
   draw of the same pose in that frame reads it back. THE KEY IS THE SKIN'S WHOLE INPUT:
   the model, how many vertices are posed, and the blended bone poses m3_skin is handed,
   compared to the last bit. Everything else the skin reads (the bind pose, the weights,
   the inverse binds) is fixed at load. Equal keys therefore run the same arithmetic on
   the same numbers, and the vertices read back are the bytes a fresh skin would write,
   whichever soldier or pass asks: a hit cannot be wrong, and anything that moves the
   pose (a clip, a frame, a weight, a level, the sub-tick fraction) is a different key and
   a fresh skin. Which soldier it is plays no part, so a recycled heap id, a corpse, a
   rider and a paused frame need no rule of their own.

   Only position and normal are kept, 6 floats a vertex; the draw takes the texture
   coordinates from the bind pose, which the skin never changes.

   Identical complete keys observed in consecutive frames may also retain their
   finished skin and vertex buffer in the bounded cross-frame cache (m3_rest.h).
   A model revision and its bind/skin/bone storage stamps accompany both caches.
   Edits that fit an existing vector must call m3_pose_model_changed; load and
   corpse-cap construction do so. Changed input always takes the original skin.

   The frame memory is M3_POSE_BLOCKS fixed blocks, allocated as a frame first needs them,
   refilled from the start every frame and never moved, so an entry's address holds for
   the frame. The cap bounds the memory the cache may take: past it a pose is skinned into
   m.posed per pass exactly as before, and only the saving is lost. The blocks go back at
   the end of each mission.

   OPENCNC3D_POSECHECK=1 re-skins every hit into a scratch array and compares it with the
   cached bytes; m3dump reports the count that differed, which must be 0. */
#define M3_POSE_BLOCK_FLOATS (1u << 20)      /* 4 MB a block                        */
#define M3_POSE_BLOCKS       8               /* 32 MB at most: about 240 soldiers at
                                                the coarsest level, 100 at full detail */
struct M3RestPose;
struct M3PoseModelStamp {
    unsigned long long revision;
    const void *vert, *skin, *bone;
    size_t vertN, skinN, boneN;
    bool operator==(const M3PoseModelStamp& b) const {
        return revision == b.revision && vert == b.vert && skin == b.skin && bone == b.bone
               && vertN == b.vertN && skinN == b.skinN && boneN == b.boneN;
    }
};
M3PoseModelStamp m3_pose_model_stamp(const M3Model& m);
struct M3PoseEnt {
    const M3Model* m;
    M3PoseModelStamp stamp;
    unsigned nv, nkey, hash;
    const float* key;        /* the bone poses the skin was handed: nkey floats  */
    float* out;              /* position and normal, 6 floats a vertex, nv of them */
    int gpu;                 /* out in g_m3PoseVbo[this entry]: 0 not yet, 1 yes, -1 failed */
    M3RestPose* rest;         /* stable until the next m3_pose_frame, else 0 */
};
extern float* g_m3PoseBlk[M3_POSE_BLOCKS];
extern int    g_m3PoseCur;               /* the block being filled               */
extern size_t g_m3PoseUsed;              /* floats used in it                    */
extern std::vector<M3PoseEnt> g_m3PoseEnt;   /* this frame's entries                 */
extern std::vector<int>       g_m3PoseTab;   /* open addressing into them; -1 empty  */
/* This frame's tally, zeroed with the rest of the observer: skins written into the
   cache, draws served from it, skins that found it full, and hits that re-skinned to
   something else under OPENCNC3D_POSECHECK. */
extern int g_m3PoseSkins, g_m3PoseHits, g_m3PoseFull, g_m3PoseBad;
/* ...and of the GPU copies (m3_pose_gpu): poses sent to the card, and draws that read one
   from there rather than from system memory. */
extern int g_m3PoseUploads, g_m3PoseGpuDraws;
/* The card skin's tally for the frame, zeroed with the pose cache's: palettes set up, and
   draws skinned on the card; under OPENCNC3D_SKIN_GPU=verify, vertices checked, those
   off, and the worst distance in model units. g_m3AuxArray* hold the uniform cache's
   array counts (gl_state_cache.h) at the frame's start. */
extern int g_m3SkinPalettes, g_m3SkinGpuDraws;
extern long g_m3SkinChecked, g_m3SkinCheckBad;
extern float g_m3SkinCheckWorst;
extern unsigned g_m3AuxArrayFull0, g_m3AuxArrayRange0;

/* One vertex buffer per entry, entry i's pose in g_m3PoseVbo[i], kept from frame to frame
   and given each frame's pose afresh. */
extern std::vector<GLuint> g_m3PoseVbo;

#include "m3_rest.h"

int m3_pose_check(void);

void m3_pose_frame(void);

void m3_pose_free(void);

float* m3_pose_alloc(size_t n);

static void m3_pose_tab_put(int e)
{
    const size_t mask = g_m3PoseTab.size() - 1;
    size_t i = g_m3PoseEnt[e].hash & mask;
    while (g_m3PoseTab[i] >= 0) i = (i + 1) & mask;
    g_m3PoseTab[i] = e;
}

int m3_pose_find(M3Model& m, size_t nv, const float* key, size_t nkey, float** out);

int m3_pose_gpu_on(void);

bool m3_skin_buffers(M3Model& m);

void m3_gskin_pack(const M3Model& m, size_t v, unsigned char* out);

bool m3_skin_gpu_buffers(M3Model& m);

bool m3_skin_gpu_ok(M3Model& m);

GLuint m3_pose_gpu(M3Model& m);

void m3_bone_matrices(const M3Model& m, const float* pose, float (*M)[12]);

void m3_skin_verts(const M3Model& m, const float (*M)[12], size_t nv, float* dst, size_t ds);

void m3_skin(M3Model& m, const float* pose);

void m3_skin_gpu_check(const M3Model& m, const float (*M)[12]);

bool m3_skin_gpu(M3Model& m, const float* pose);

/* THE BLEND: up to M3_MAX_LAYERS clips, each at its own frame and weight, mixed per bone
   before skinning -- rotations by a weighted normalised sum (each aligned to the first
   layer's hemisphere), translation and scale linearly. This is what a cross-fade is: the
   outgoing clip's weight falls while the incoming one's rises, and every frame in between
   is a real mixture of the two rather than a cut. Weights need not sum to one. */
#define M3_MAX_LAYERS 4
void m3_pose_blend(M3Model& m, int n, const int* ci, const float* frame,
                          const float* weight, bool gpuOk = false, bool poseOnly = false);

static void m3_pose(M3Model& m, int ci, float frame)
{
    const float w = 1.0f;
    m3_pose_blend(m, 1, &ci, &frame, &w);
}

static int m3_clip(const M3Model& m, const char* name)
{
    for (size_t i = 0; i < m.clip.size(); i++)
        if (m.clip[i].name == name)
            return (int)i;
    return -1;
}

/* ---- draw ---------------------------------------------------------------------------
   The caller owns the placement and hands it in, for the same reason draw_mesh's
   callers do: the facing, the turret delta, the lean and the lift are the engine's
   answers and this module has no business asking for them a second time.

   `turyaw` is the engine's own 0..255 turret facing delta, the same number the pack
   path turns a turret part by. `treadV` is the belt scroll, accumulated per tick in
   the object parse.  `shroud` is 0..1. */
struct M3Draw {
    float cx, cz;          /* world cells                                      */
    float ground;          /* terrain height under the anchor                  */
    float ylift;           /* altitude, cells                                  */
    float yaw;             /* degrees about +Y, from the engine's facing       */
    float wobX, wobZ;      /* the cartridge's washboard lean, radians          */
    float rollFall;        /* forward somersault about the infantry's waist */
    float turyaw;          /* fractional render turret delta, 0..255                             */
    float treadV;          /* belt scroll                                      */
    float shroud;          /* 0..1                                             */
    float pr, pg, pb;      /* the house tint                                   */
    float tintR, tintG, tintB;
    float alpha;
    int   flash;
    float scale;           /* on top of MODEL_SCALE; 0 means 1                  */
    /* The side's cloth colour and how much of the fabric's own paint it replaces (0
       keeps the paint). Only a material flagged M3_MAT_CLOTH reads them, and every
       caller zeroes the struct first, so a draw that is not a soldier replaces nothing. */
    float cr, cg, cb, camt;
    /* 1 keeps the fabric's neutral paint under the cloth (the shader's uClothKey); 0, the
       zeroed struct's, recolours every masked texel */
    float ckey;
    float fluidGrowth;     /* Ant-only linear growth field; explicit material flag */
    int normalizeCloth;    /* source-led RA Allied material reference, 0 preserves legacy */
    float side;            /* the emblem an M3_MAT_EMBLEM material shows: 0 GDI, 1 Nod */
    int   soldier;         /* a 3D soldier: lit by the m3inf_ shares on top     */
    int   vehicle;         /* distinct from an authored building, for F5      */
    int   structure;       /* authored building second-sun category only      */
    /* GROUND BOUNCE (bounce_mod.h): drawn outside the battlefield, as the database's
       viewport draws a model at the origin. There is no ground under it, so it takes no
       bounce; 0, which every caller's zeroed struct gives, is a draw in the world. */
    int   offworld;
};

void m3_matrix(const M3Draw& d, float* m);

void m3_pivot_yaw(float* m, const float* p, float deg);

float m3_env_scale(void);

void m3_ambient(float* sky, float* gnd, float* sun, float fillK = 1.0f,
                       float sunK = 1.0f);

/* Is the caller inside a pass that wants depth and nothing else -- the sun's shadow
   map, or the squashed silhouette the renderer draws when the chain is off. Both want
   the SHAPE of this model and neither wants its shading, so the shader is skipped and
   the geometry goes down the fixed pipeline. */
static bool m3_depth_only(void)
{
    return g_meshShadowPass != 0 || g_m3CasterDepth != 0;
}

/* GROUND BOUNCE (bounce_mod.h, included later by the host) */
bool bounce_model_delta(float wx, float wz, const float skyUp[3], float out[3]);

void m3_draw(int mi, const M3Draw& d);

#endif /* OPENCNC3D_MODEL3D_MOD_H */
