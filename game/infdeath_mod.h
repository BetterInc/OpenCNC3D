/* infdeath_mod.h -- what Enhanced's 3-D soldiers (einf/, model3d_mod.h) leave behind and
   throw out: bodies that stay where they fell, darkened, at most a set number of them;
   a ragdoll that takes over from the death clip part way through the fall and that
   vehicles and soldiers shove; blood pooled under each body; and on each shot of a weapon
   that has them, a flash at the model's own muzzle and spent casings thrown from its
   ejection port, bouncing on the ground and fading.

   Included by cnc_eyes.cpp after the corpse list (M3Corpse, g_m3Corpses) and before the
   soldier's draw. Models are found by m3inf_model_any, which answers on a tick with no
   frame drawn (m3inf_find answers only while one is). Everything here steps once an engine tick from refresh_objects and reads
   no clock, so two runs of the same script are the same picture. Drawing is the host's:
   infdeath_draw_blood with the ground decals, infdeath_draw_casings with the soldiers.

   THE RAGDOLL is joints as points with fixed distances between them (Verlet integration,
   the distances satisfied by repeated projection), the way a character's skeleton is
   usually done when a full rigid-body solver is more than it needs: 22 points, the bones
   between them and a few braces that keep the hips, shoulders and head one rigid torso.
   It starts from two samples of the death clip one tick apart, so it carries on with the
   clip's own velocity and does not jump. Each bone of the model is then posed from the
   points: a limb by the turn that carries its direction at the hand-over to its direction
   now (keeping the clip's twist), the hips, chest and head by the turn of a two-axis
   frame, so their breadth turns with them.

   UNITS: the points are in WORLD cells (x east, y up, z south). A model point p maps to
   the world as  anchor + Ry(d.yaw) * MODEL_SCALE * scale * p, which is m3_matrix with no
   wobble; infdeath_to_model is its inverse. */
#ifndef OPENCNC3D_INFDEATH_MOD_H
#define OPENCNC3D_INFDEATH_MOD_H

#include <map>
#include <vector>
#include <cmath>
#include <cstring>
#include <algorithm>

#include "stable_vector_step.h"
inline bool ir_pool_compact_enabled(){static const bool on=[](){const char* p=getenv("OPENCNC3D_BLOOD_STABLE_COMPACT");
#ifdef __APPLE__
return !p||strcmp(p,"0"); // Ordered-pool proof and paired native Mac improvement.
#else
return p&&strcmp(p,"0"); // No repeatable Windows FPS benefit: retain its original loop.
#endif
}();return on;}
extern unsigned long long g_irPoolVisited,g_irPoolMoved,g_irPoolRemoved;
template<class T>void ir_pool_finish(StableVectorStep<T>& step){step.finish();g_irPoolVisited+=step.visited;g_irPoolMoved+=step.moved;g_irPoolRemoved+=step.removed;}

bool visible(const SimObject& o);

/* ---- the points -------------------------------------------------------------------- */
enum {
    IR_PELVIS, IR_CHEST, IR_HEAD, IR_HEADTIP,
    IR_HIP_L, IR_KNEE_L, IR_ANKLE_L, IR_TOE_L,
    IR_HIP_R, IR_KNEE_R, IR_ANKLE_R, IR_TOE_R,
    IR_SH_L, IR_EL_L, IR_WR_L, IR_FIN_L,
    IR_SH_R, IR_EL_R, IR_WR_R, IR_FIN_R,
    /* THE FAR SIDE OF EACH JOINT A BODY CAN COME APART AT. Each sits on its partner,
       held there by a link of length zero, until the joint is cut (see IR_JOINT_P):
       the chest's joint as the hips carry it, the neck as the head carries it with a
       point beside the head to turn it by, and the hips and shoulders as the limbs
       carry them. */
    IR_WAIST, IR_NECKX, IR_HEADSIDE,
    IR_HIPX_L, IR_HIPX_R, IR_SHX_L, IR_SHX_R,
    IR_GRIP, IR_TIP,
    IR_N
};
/* each point's radius against the ground, as a share of his standing height */
static const float IR_RADIUS[IR_N] = {
    0.085f, 0.090f, 0.075f, 0.030f,
    0.070f, 0.055f, 0.050f, 0.030f,
    0.070f, 0.055f, 0.050f, 0.030f,
    0.060f, 0.045f, 0.040f, 0.025f,
    0.060f, 0.045f, 0.040f, 0.025f,
    0.080f, 0.065f, 0.050f,
    0.065f, 0.065f, 0.055f, 0.055f,
    0.025f, 0.020f };

/* THE JOINTS A BODY COMES APART AT, and the two pieces of him each one joins: the hips
   (with the legs) are the root, the chest hangs from them at the waist, the head and the
   arms from the chest, the legs from the hips. */
enum { IJ_WAIST, IJ_NECK, IJ_HIP_L, IJ_HIP_R, IJ_SH_L, IJ_SH_R, IJ_N };
enum { IG_LOWER, IG_UPPER, IG_HEAD, IG_ARM_L, IG_ARM_R, IG_LEG_L, IG_LEG_R, IG_N };
static const unsigned char IR_JOINT_G[IJ_N][2] = {
    { IG_LOWER, IG_UPPER }, { IG_UPPER, IG_HEAD }, { IG_LOWER, IG_LEG_L }, { IG_LOWER, IG_LEG_R },
    { IG_UPPER, IG_ARM_L }, { IG_UPPER, IG_ARM_R } };
/* the joint's point on the parent's side and on the child's */
static const unsigned char IR_JOINT_P[IJ_N][2] = {
    { IR_WAIST, IR_CHEST }, { IR_HEAD, IR_NECKX }, { IR_HIP_L, IR_HIPX_L }, { IR_HIP_R, IR_HIPX_R },
    { IR_SH_L, IR_SHX_L }, { IR_SH_R, IR_SHX_R } };

/* the bones (pairs held at their length) and the braces that make each piece one rigid
   thing; the third number is the joint whose cut removes the link (0 none, else 1 + IJ_) */
#define IRJ(j) (1 + (j))
extern const unsigned char IR_LINKS[49][3];
static const int IR_NLINK = (int)(sizeof IR_LINKS / sizeof IR_LINKS[0]);
/* knees and elbows may bend but not fold flat: the hip-to-ankle and shoulder-to-wrist
   distances held above a share of the limb's length */
static const unsigned char IR_REACH[][2] = {
    { IR_HIPX_L, IR_ANKLE_L }, { IR_HIPX_R, IR_ANKLE_R }, { IR_SHX_L, IR_WR_L }, { IR_SHX_R, IR_WR_R } };
static const float IR_REACH_MIN[4] = { 0.55f, 0.55f, 0.35f, 0.35f };
static const unsigned char IR_REACH_MID[4] = { IR_KNEE_L, IR_KNEE_R, IR_EL_L, IR_EL_R };

/* ---- what a model gives us, found by bone name once ------------------------------- */
struct InfRig {
    bool ok;
    int pelvis, chest, head, root, thigh[2], shin[2], foot[2], uarm[2], farm[2], hand[2];
    int rifle, muzzle, eject, ejectdir;
    float heightU;                  /* his standing height in model units */
    float headTip[3], headSide[3], toe[2][3], fin[2][3];   /* rest places of the points no joint marks */
    int shootN, proneN;             /* the engine's firing stages, standing and prone */
    unsigned shootAt, proneAt;      /* which of them a shot leaves on (bit per stage) */
    /* which piece of him each bone belongs to (IG_), -1 for the weapon and its marks */
    signed char grp[M3_MAX_BONES];
    /* THE CAPS: for each joint, the torn end on the parent's side [0] and on the child's
       [1], as draw ranges over triangles appended to the model (ir_build_caps). Drawn only
       for a body cut at that joint. */
    bool capOk;
    M3Sub cap[IJ_N][2];
    /* THE TORN DRAW (ir_build_caps): every vertex's home piece, and the model's triangles
       again with each one's vertices on its own side of every joint, a vertex shared
       across a joint being copied for the far side, so one skinning can fold each side
       of a cut onto its own end of it */
    std::vector<signed char> vhome;
    std::vector<M3Sub> tornSub;
};
extern std::map<int, InfRig> g_irRig;

static int ir_bone(const M3Model& m, const char* name)
{
    for (size_t i = 0; i < m.bone.size(); i++)
        if (!strcmp(m.bone[i].name, name)) return (int)i;
    return -1;
}

static int ir_bone_prefix(const M3Model& m, const char* prefix)
{
    const size_t n = strlen(prefix);
    for (size_t i = 0; i < m.bone.size(); i++)
        if (!strncmp(m.bone[i].name, prefix, n)) return (int)i;
    return -1;
}

/* a bone's rest joint, model space: its bone space is the joint, so the inverse bind is
   a translation by minus it */
static void ir_joint(const M3Model& m, int b, float* j)
{
    const float* I = m.bone[b].ib;
    j[0] = -I[3]; j[1] = -I[7]; j[2] = -I[11];
}

unsigned ir_stage_mask(const char* s);

void ir_build_caps(int mi);
const InfRig& ir_rig(int mi);

/* ---- the torn ends ---------------------------------------------------------------------
   A BODY CUT AT A JOINT IS DRAWN AS SEVERAL DRAWS OF THE ONE MODEL, a piece each: every
   bone outside the piece is folded to nothing at the joint the piece was cut from (its
   scale 0, its place that joint), so the skin that hung from it closes into the joint and
   the piece shows no hole and no second copy of anything. What closes it is drawn here:
   a torn end for each side of each joint, a shallow dome of meat with bone at its heart
   and a short wall of it back into the stump, sized to the cross-section the skin
   actually has there in the bind pose. The caps are appended to the model's own vertex
   and index arrays, weighted whole to the bone on their side, and listed in no draw list:
   a piece's draw adds the caps of its own cuts for that draw only, so a whole soldier
   draws exactly what he did before and his coarser levels of detail are untouched. */
static unsigned ir_cap_hash(unsigned a, unsigned b)
{
    unsigned h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u + (a << 6) + (a >> 2));
    h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12; h *= 0x297A2D39u; h ^= h >> 15;
    return h;
}

int ir_cap_textures(M3Model& m);

void ir_qrot(const float* q, const float* v, float* o);

static void ir_qmul(const float* a, const float* b, float* o)
{
    const float x = a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1];
    const float y = a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0];
    const float z = a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3];
    const float w = a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2];
    o[0] = x; o[1] = y; o[2] = z; o[3] = w;
}

static void ir_norm3(float* v)
{
    const float l = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (l > 1e-12f) { v[0] /= l; v[1] /= l; v[2] /= l; }
}

void ir_qarc(const float* a, const float* b, float* q);

void ir_qmat(const float* c0, const float* c1, const float* c2, float* q);

void ir_qframe(const float* a, const float* b, const float* c, const float* d, float* q);

/* ---- a body -------------------------------------------------------------------------- */
enum { IRS_ANIM, IRS_RAG, IRS_ASLEEP };
struct InfRag {
    int id, since, mi, variant;
    int state;                       /* IRS_*: the clip still plays, the ragdoll has it, at rest */
    int handoff;                     /* the engine frame the ragdoll took over */
    int still;                       /* ticks at rest in a row */
    float ax, ay, az, yawDeg, S;     /* the anchor m3inf_draw_as places him by */
    float p[IR_N][3], pp[IR_N][3];   /* points now and a substep ago, world cells */
    float len[IR_NLINK];             /* the links' lengths, from the hand-over */
    float reach[4];                  /* the limbs' full lengths */
    bool  freeGun, handGun;          /* the weapon falls on its own / stays in his right hand */
    /* at the hand-over, per bone: its pose (8 floats) and the points that turn it */
    std::vector<float> pose0;
    float hoP[IR_N][3];              /* the points at the hand-over, MODEL space */
    /* blood */
    int bloodBorn;                   /* engine frame it began to spread, -1 none yet */
    float bx, bz, bsize, brot;
    int bvar;
    /* coming apart */
    int cause;                       /* IRC_: what killed him, which decides how he comes apart */
    unsigned cut;                    /* the joints cut, a bit per IJ_ */
    int cutAt[IJ_N];                 /* the engine frame each was cut, for its spray */
    long long overBy;                /* the tracked vehicle over him last tick, 0 none */
    int splats;                      /* drops of his spray that have landed */
    float crushX, crushZ, crushSX, crushSZ;   /* the vehicle that ran him over, and its step */
};
enum { IRC_NONE, IRC_BLAST, IRC_CRUSH };
/* which piece of him each point belongs to (IG_), -1 the weapon */
static const signed char IR_PGRP[IR_N] = {
    IG_LOWER, IG_UPPER, IG_UPPER, IG_HEAD,
    IG_LOWER, IG_LEG_L, IG_LEG_L, IG_LEG_L,
    IG_LOWER, IG_LEG_R, IG_LEG_R, IG_LEG_R,
    IG_UPPER, IG_ARM_L, IG_ARM_L, IG_ARM_L,
    IG_UPPER, IG_ARM_R, IG_ARM_R, IG_ARM_R,
    IG_LOWER, IG_HEAD, IG_HEAD,
    IG_LEG_L, IG_LEG_R, IG_ARM_L, IG_ARM_R,
    -1, -1 };

int ir_components(unsigned cut, int comp[IG_N]);
extern std::map<long long, InfRag> g_irBody;
extern int g_irLastFrame;
extern int g_irDrawnBlood, g_irRagLive, g_irPushes;

static long long ir_key(int id, int since) { return ((long long)id << 32) ^ (unsigned)since; }

/* The memory/physics cap stays separate. This cohort only controls what the local
   player sees, with the same owners reused by colour, shadow, normal and FX passes. */
extern std::set<long long> g_irViewBodies,g_irViewDrawn;
extern bool g_irViewValid,g_irEffectsSweep;
extern size_t g_irViewCandidates,g_irViewGround,g_irViewDrops;
static bool infdeath_view_enabled() {return mesh_perf_switch("OPENCNC3D_CORPSE_VIEW_LIMIT");}
static bool infdeath_body_shown(long long key) {
    return !infdeath_view_enabled() || !g_irViewValid || g_irViewBodies.count(key)!=0;
}
void infdeath_view_begin();

static unsigned ir_hash(unsigned a, unsigned b)
{
    unsigned h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u + (a << 6) + (a >> 2));
    h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12; h *= 0x297A2D39u; h ^= h >> 15;
    return h;
}
static float ir_r01(unsigned h) { return (float)(h & 0xFFFFu) / 65535.0f; }

static void ir_to_world(const InfRag& b, const float* m, float* w)
{
    const float ry = -b.yawDeg * (float)M_PI / 180.0f;
    const float cy = cosf(ry), sy = sinf(ry);
    w[0] = b.ax + b.S * (cy * m[0] + sy * m[2]);
    w[1] = b.ay + b.S * m[1];
    w[2] = b.az + b.S * (-sy * m[0] + cy * m[2]);
}

void ir_to_model(const InfRag& b, const float* w, float* m);

void ir_carry(const M3Model& m, const float* pose, int bone, const float* rest, float* out);

void ir_points(const M3Model& m, const InfRig& r, const float* pose, float P[IR_N][3]);

/* where in its death clip each death hands over to the ragdoll: mid-fall, after the
   clip's own hit and stagger (die1..die5, then lying down) */
static float ir_handoff_share(int variant)
{
    static const float s[5] = { 0.50f, 0.42f, 0.45f, 0.40f, 0.72f };
    if (variant >= 100) return 0.25f;
    return s[(variant % 5 + 5) % 5];
}

static bool ir_ragdoll_on(void) { return g_fx.enabled && g_fx.einf_ragdoll; }

void ir_start(InfRag& b, const SimObject& o, const AnimState& a, int ci, float frame);

/* ---- the step ---------------------------------------------------------------------- */
static float ir_ground(float x, float z) { return terrain_y(x, z); }

void ir_integrate(InfRag& b, const InfRig& r);

/* ---- coming apart ---------------------------------------------------------------------- */
static bool ir_gibs_on(void) { return g_fx.enabled && g_fx.einf_gibs && ir_ragdoll_on(); }
extern int g_irCuts, g_irBlasts, g_irCrushes, g_irRunOver;

bool ir_crusher(const SimObject& o);

static void ir_cut(InfRag& b, int j)
{
    if (b.cut & (1u << j)) return;
    b.cut |= 1u << j;
    b.cutAt[j] = g_engineFrame;
    g_irCuts++;
}

void ir_throw(InfRag& b, int piece, const int comp[IG_N], const float* v, const float* w);

void ir_piece_middle(const InfRag& b, int piece, const int comp[IG_N], float* c);

void ir_blast(InfRag& b, const InfRig& r);

void ir_crush(InfRag& b, const InfRig& r);

/* is a ground point under a vehicle's hull: its own measured box (crush_hull_for_mesh),
   turned to the engine's facing (0 north, clockwise; north is -z), shrunk by a share */
static bool ir_under_hull(const SimObject& o, float x, float z, float keep)
{
    const CrushHull hl = crush_hull_for_mesh(mesh_for(o));
    const float a = (float)(o.face >= 0 ? o.face : 0) * (6.2831853f / 256.0f);
    const float dx = x - o.ex, dz = z - o.ez;
    const float lf = dx * sinf(a) - dz * cosf(a), lr = dx * cosf(a) + dz * sinf(a);
    return fabsf(lf) <= hl.len * 0.5f * keep && fabsf(lr) <= hl.beam * 0.5f * keep;
}

/* VEHICLES AND SOLDIERS SHOVE A BODY: a point inside a vehicle's round footprint (a
   soldier's, smaller) is moved out of it and given the vehicle's own step, so a tank
   rolling over a body carries it along and rolls it aside; it wakes a body at rest. */
extern std::map<long long, std::pair<float, float> > g_irPrevPos;

/* Broad phase rebuilt from the immutable object snapshot for this physics step.
   Cell lists retain object indices. Re-query after a shove so chained contacts
   still follow the original full-scan order, including a departed overBy hull. */
extern std::map<std::pair<int,int>,std::vector<size_t> > g_irPushGrid;
extern std::map<long long,size_t> g_irPushIds;
extern unsigned long g_irPushCandidates;
void ir_push_grid();
std::vector<size_t> ir_push_candidates(const InfRag& b);
void ir_push(InfRag& b, const InfRig& r);

void ir_blood_start(InfRag& b, const InfRig& r);

/* ---- the corpse list's side: one body per corpse, and the cap ------------------------- */
/* the soldiers the engine had last tick, and the ones a tracked vehicle has just crushed */
struct IrSeen { SimObject o; AnimState a; int frame; };
struct IrCrush { float x, z, sx, sz; };
extern std::map<int, IrSeen> g_irSeen;
extern std::map<long long, IrCrush> g_irCrushed;

InfRag* ir_body_for(const M3Corpse& c);

void infdeath_cap(void);

/* ---- the spray -------------------------------------------------------------------------
   A TORN JOINT SPRAYS FOR 3 SECONDS (IR_SPRAY_TICKS), from both its sides: drops thrown out
   of the torn end, fewer and slower as it goes, carrying some of the piece's own motion.
   A drop is a point under gravity. Where it lands it leaves a small splat: on the ground
   a decal laid on the terrain (ir_splat), on a vehicle or a building a decal projected
   onto whatever surface the depth buffer has there (IrObjSplat), which stays on a
   vehicle as it drives. The drops of one body leave at most IR_SPLATS_PER_BODY splats
   on the ground, and the splats go with the body when the cap takes it. */
struct IrDrop { float p[3], v[3]; int born; long long body; };
struct IrSplat { float x, z, size, rot, stretch; int var, born; long long body; };
struct IrObjSplat { long long body=0;int kind, id; float l[3], d[3]; float size, rot; int var, born; };
extern std::vector<IrDrop> g_irDrops;
extern std::vector<IrSplat> g_irSplats;
extern std::vector<IrObjSplat> g_irObjSplats;
extern int g_irDropsMade, g_irSplatGround, g_irSplatObj;
static const int IR_SPRAY_TICKS = 45;              /* 3 s at the engine's 15 ticks */
static const size_t IR_DROP_MAX = 3000, IR_SPLAT_MAX = 12000, IR_OBJSPLAT_MAX = 1500;
static const int IR_SPLATS_PER_BODY = 90, IR_OBJSPLATS_PER_OBJ = 40;
extern unsigned long long g_irSplatOverwrites,g_irSplatRotations;
bool ir_splat_fifo_enabled();

/* the point inside each side of a joint the torn end faces away from */
static const unsigned char IR_SPRAY_IN[IJ_N][2] = {
    { IR_PELVIS, IR_HEAD }, { IR_CHEST, IR_HEADTIP }, { IR_WAIST, IR_KNEE_L }, { IR_WAIST, IR_KNEE_R },
    { IR_CHEST, IR_EL_L }, { IR_CHEST, IR_EL_R } };

void ir_spray_emit(const InfRag& b, long long key);

/* a vehicle's heading as two ground axes, ahead and to its right, from the engine's
   PrimaryFacing (0 north, turning clockwise; north is -z) */
static void ir_axes_of(const SimObject& o, float* fwd, float* right)
{
    const float a = (float)(o.face >= 0 ? o.face : 0) * (6.2831853f / 256.0f);
    fwd[0] = sinf(a); fwd[1] = -cosf(a);
    right[0] = cosf(a); right[1] = sinf(a);
}

bool ir_in_object(const SimObject& o, const float* p, float* local);

void ir_drops_step(void);

void ir_objsplats_sweep(void);

void ir_detect_crushes(void);

bool infdeath_pose(int mi, const SimObject& o, const AnimState& a, float* out);

/* ---- the pieces ------------------------------------------------------------------------ */
static const InfRag* ir_body_drawn(int mi, const SimObject& o, const AnimState& a)
{
    std::map<long long, InfRag>::const_iterator it = g_irBody.find(ir_key(o.id, a.since));
    if (it == g_irBody.end() || it->second.state == IRS_ANIM || it->second.mi != mi) return NULL;
    return &it->second;
}

/* How many draws the body takes: 1 while he is whole. */
static int infdeath_npieces(int mi, const SimObject& o, const AnimState& a)
{
    const InfRag* b = ir_body_drawn(mi, o, a);
    if (!b || !b->cut || !ir_rig(mi).capOk) return 1;
    int comp[IG_N];
    return ir_components(b->cut, comp);
}

extern int g_irTornDraws;
extern std::vector<M3Sub> g_irSubSave;

void infdeath_torn_begin(int mi, const SimObject& o, const AnimState& a, const float* pose);

static void infdeath_torn_end(int mi)
{
    M3Model& m = g_m3[mi];
    if (!g_irSubSave.empty()) { m.sub.swap(g_irSubSave); g_irSubSave.clear(); }
}

float infdeath_tint(const SimObject& o, const AnimState& a, bool corpse);

/* ---- shots: the flash at the muzzle and the casings ---------------------------------------- */
struct IrCasing { float p[3], v[3], a[3], w[3]; int born; int rest; };
extern std::vector<IrCasing> g_irCasings;
extern std::map<int, int> g_irLastStage;          /* heap id -> last firing stage seen */
extern int g_irFlashes, g_irCasingsMade;
static const int IR_CASING_LIFE = 45;             /* 3 s at the engine's 15 ticks */
static const size_t IR_CASING_MAX = 600;

/* ---- drawing ------------------------------------------------------------------------- */
/* THE BLOOD, dark red PAINTED over the ground through its soft-edged coverage (alpha
   blend), with the ground's own light under it: a multiply toward dark red (the tracks'
   way) came out near black on the dark temperate grass and read as a shadow, not blood.
   The splatter is generated, four variants: a pool of overlapping blots and a spray of
   drops, a little darker and glossier at its heart. It spreads over the first two
   seconds. 128 texels a variant, mipmapped: at 64 the pool's edge and drops were soft
   blurs at the near camera. */
extern GLuint g_irBloodTex;
static const int IR_BT = 128;

void ir_build_blood(void);

void infdeath_draw_blood(void);

void infdeath_draw_casings(void);

void ir_draw_drops(void);

/* ---- splats on vehicles and buildings --------------------------------------------------
   PROJECTED THROUGH THE DEPTH BUFFER. A drop that lands on a hull is not laid on a mesh
   this module knows the triangles of: every vehicle and building is drawn by its own
   system. So the splat is a small box at the place the drop struck, long along the drop's
   path, and a fragment shader reads the scene's depth under each pixel of the box, turns
   it back into a point in the world, and paints the blood where that point falls inside
   the box: on whatever surface the hull really has there, at any angle. The depth is
   copied once a frame, only when there is a splat to draw. Enhanced only, like
   everything in this file; the shader is GLSL 1.20. */
extern GLuint g_irDecalProg, g_irDepthTex;
extern int g_irDecalTried, g_irDepthW, g_irDepthH, g_irObjDrawn;
extern const char* IR_DECAL_VS;
extern const char* IR_DECAL_FS;

GLuint ir_decal_prog(void);

bool ir_inv4(const float* m, float* o);

void ir_draw_objsplats(void);

/* the spray in the air and its splats on hulls, after every opaque thing is drawn */
static void infdeath_draw_spray(void)
{
    if (!g_fx.enabled || g_m3Mirrored) return;
    ir_draw_drops();
    ir_draw_objsplats();
}

void infdeath_reset(bool closeModels=true);

uint64_t ir_effect_state_hash();

uint64_t ir_pool_state_hash();

void infdeath_log(void);

#endif
