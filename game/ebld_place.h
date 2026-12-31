/* ================================================================================
 * THE PLACEMENT (eplc) -- a remastered structure going up part by part, under Enhanced,
 * as the remaster viewer's Place button plays it.
 *
 * WHAT IT IS. A structure put down in Enhanced, of a type with a remastered model
 * (ebld_mod.h) and a baked eplc/<TYPE>.eplc (tools/art/remaster/bake_eplc.py), does not
 * show the cartridge's section-by-section reveal. Instead:
 *
 *   1. the slab rises out of the ground on its own, with the ground breaking round its
 *      foot: a burst of dust and a rolling cloud along its outline, clods thrown up and
 *      falling back, and a ring of broken earth that stays a while after;
 *   2. the parts of the building come up through the slab in overlapping waves, each as
 *      its purpose suggests: walls and halls rise, roofs and plates slide home and latch,
 *      stacks telescope while turning slowly, ducts and panels hinge open, pipes and braces
 *      grow along their routes, doors close, lamps come last. Every part rising through
 *      the slab streams dust from its outline there for as long as it moves through it;
 *   3. the camera gives the game's one placement jolt as the building is put down, stays
 *      still while the slab comes up, then rumbles as the main structure rises, strongest
 *      as it arrives, dying away a third of a second after (the player's own buildings
 *      only, as the jolt always was);
 *   4. at the end every part is at rest, which is exactly the model the remastered
 *      building draws from then on: its turning parts carry on from where the placement
 *      left them (a fan spun up to its idle speed meets the idle turn without a jump), its
 *      flipbooks from the frame they were held at, and its idle effects start then, not
 *      before.
 *
 * THE DATA. The baked file carries the lab's ACTORS: sets of triangles that move as one,
 * each riding a parent, with their motions (slide, hinge, extend, spin up, shake, scale,
 * and from version 2 morph: every vertex eased from an offset pose back to rest, a hand
 * closing round what it catches), the planes they are cut by while they play (the ground,
 * the slab's top, the surface they come out of), the outline they raise dust from (from
 * version 2 at another surface of the slab than its top where a part rises through one,
 * and with more dust than its outline gives where it says so) and the shared preset (place.json:
 * the slab's dust, the ring, the camera). It names NO triangle of the building's own
 * file: it carries, per triangle of the lab's model, the actor and where the triangle
 * lies. At every pack load the remastered building's intact pack mesh is walked and each
 * of its triangles is found again by its centre and facing (eplc_attach), so the
 * placement draws whatever that file holds, at whatever texture size or lighting, as long
 * as it is the same geometry. A file whose triangles stop matching is refused for the
 * type, and the cartridge's reveal draws it, rather than anything being moved wrongly.
 *
 * THE CLOCK. The placement plays in the lab's own seconds, fifteen engine ticks to the
 * second, from the tick the engine first reports the building in its build-up state
 * (BSTATE_CONSTRUCTION). The engine's build-up lasts three ticks a frame of the building's
 * MAKE animation, which for most structures is within a few ticks of the placement's own
 * length (the Power Plant's is 58 ticks against 58.2). The approved timings are kept rather
 * than stretched to the engine's: a placement longer than the build-up carries on past it
 * (the building already works in the engine), and one shorter holds at rest for what is
 * left. A hit while it plays does not stop it: the 1995 engine's build-up runs on when the
 * building is damaged (BuildingClass::Take_Damage never touches the build state), so the
 * placement plays to its end and the damaged stage shows after it. Only the building's
 * destruction ends a placement early.
 *
 * SELLING plays the placement backwards on the engine's own deconstruction clock (the
 * build-up fraction of a building being sold runs from 1 to 0), so the parts fold away and
 * sink through the slab, the slab last, and the building is gone exactly when the engine
 * removes it; the emergence dust streams as the parts pass back down through the slab, and
 * nothing else: no camera, no clods, no ring. The Construction Yard's placement is its
 * deploy out of the MCV, and it too plays backwards: the yard folds back into the MCV,
 * which backs off the slab and is gone with the building, as the cartridge's own MCV deploy
 * rig is played backwards over a sold yard (the engine gives no MCV back for it).
 *
 * THE WALLS. A wall cell is one of sixteen connection pieces (ebld_mod.h); the file holds
 * sixteen rigs, one per piece, each the lab's own placement of a cell of that shape (the
 * sandbags' courses rising out of one another, the concrete wall's footing, pillar and
 * wall, the fence's kerb, posts, mesh and rail growing along the run), started per cell at
 * the moment the wall line's stagger (cnc_eyes.cpp, wall_rise_note_tick) gives it.
 *
 * THE DRAW is fixed function: a draw_mesh call per run of triangles, in the model's own
 * order, and user clip planes (glClipPlane, planes 1 to 5; plane 0 is a ship's waterline
 * cut, evhc_mod.h) for the cuts. A run whose motion is rigid is drawn at rest, kept on the card
 * as a standing building's pieces are, with its motion on the modelview stack
 * (eplc_draw_run below); every other run has its motion applied on the CPU through
 * draw_mesh's 3x4 extra matrix, as ebld_mod.h draws its pieces. A part that grows along a
 * path, or bends (morph), has its vertices moved on the CPU in a scratch copy of its
 * triangles.
 *
 * TIER 1. Enhanced does not exist on the Win98 build, so neither does this. Every motion
 * is a matrix or a vertex move and the dust ordinary particles; the clip planes have no
 * Voodoo 2 answer, and docs/tier1-gap.md lists what that build would lose.
 * ================================================================================ */
#ifndef EBLD_PLACE_H
#define EBLD_PLACE_H

#ifndef GL_CURRENT_PROGRAM
#define GL_CURRENT_PROGRAM 0x8B8D
#endif

/* ---- the file's vocabulary (tools/art/remaster/bake_eplc.py) ---------------------- */
enum { EPM_SLIDE = 0, EPM_HINGE, EPM_EXTEND, EPM_SPINUP, EPM_SHAKE, EPM_SCALE,
       EPM_MORPH /* version 2 */ };
enum { EPE_POWER = 0, EPE_INOUT, EPE_IN, EPE_LINEAR };
enum { EPMF_HOLD = 1, EPMF_OPEN = 2 };
enum { EPA_EMERGE = 1, EPA_PUFF = 2, EPA_SPLIT = 4, EPA_COMP = 8,
       /* version 2: an emergence through another surface than the slab's top, and more
          dust than an outline's span gives, on an emergence and on a puff */
       EPA_THROUGH = 16, EPA_EBOOST = 32, EPA_PBOOST = 64 };
/* the versions this reads: 1, and 2, which is 1 with the morph, `through` and `boost` */
enum { EPLC_VERSION_MIN = 1, EPLC_VERSION = 2 };
/* how near (pack units) a vertex of a morphed part must lie to a position of its morph to
   take that position's offset (the baker's MORPH_TOL; the bake's own check proves every
   vertex finds one at 0 error) */
static const float EPLC_MORPH_TOL = 0.25f;
/* SPLASH: the placement's impact, and its sale's, is Red Alert's water splash (VOC_SPLASH)
   in place of the cinematic placement impact: a building that stands in the sea */
enum { EPX_WALL = 1, EPX_COMP = 2, EPX_SPLASH = 4 };
/* the sheet a template's particles wear: the smoke sheet (every file before the field), the
   steam sheet, the glow specks */
enum { EPS_SMOKE = 0, EPS_STEAM, EPS_GLOW };
enum { EPT_SLAB = 0, EPT_EMERGE, EPT_PUFF };
enum { EPTF_BURST = 1, EPTF_GRAVITY = 2, EPTF_UNTIL = 4, EPTF_RAMP = 8, EPTF_DELAY = 16 };
/* an emitter template's fields, in the file's order */
enum { EPF_RATE = 0, EPF_LIFE0, EPF_LIFE1, EPF_SIZE0, EPF_SIZE1, EPF_OUT, EPF_UP, EPF_SPEED,
       EPF_VX, EPF_VY, EPF_VZ, EPF_JITTER, EPF_DRAG, EPF_RISE, EPF_GRAVITY, EPF_R, EPF_G,
       EPF_B, EPF_ALPHA, EPF_FADE, EPF_EDGE, EPF_SPACING, EPF_Z, EPF_DELAY, EPF_RAMP,
       EPF_UNTIL, EPF_UNTILFADE, EPF_EVERY0, EPF_EVERY1, EPF_COUNT0, EPF_COUNT1, EPF_N };

/* THE PUFFS. The lab gives a heavy part a short puff of settling dust where it lands
   (place_rm.py's `puff`), timed as it times them and sized as it sizes them: by the span of
   the puff's outline (its points' larger extent, worked out here as they are read, since the
   bake carries none), as an emerging part's dust is by its own. */
static const bool EPLC_PUFFS = true;

struct EplcMotion {
    int type, ease, flags;
    float delay, len, power, over, settle, a[12];
    std::vector<std::vector<float> > path;    /* EXTEND: polylines, xyz pack units */
    std::vector<float> morph;                 /* MORPH: per position, (x, y, z) at rest and
                                                 its offset at the start, pack units */
};
struct EplcClip { int in; float p[3], n[3]; };
struct EplcOutline {
    float y, edge, span, at, len;
    float through;                            /* EMERGE with THROUGH: the surface it rises
                                                 through, pack y in the slab's frame */
    float boost;                              /* EBOOST / PBOOST: the dust taken this many
                                                 times; 1 without */
    std::vector<float> pt;                    /* npt x (x, z, nx, nz), pack units */
};
struct EplcActor {
    char name[25];
    int parent, flags;
    float zmin, zmax;                         /* pack y, its extent at rest */
    std::vector<EplcMotion> mo;
    std::vector<EplcClip> clip;
    EplcOutline emerge, puff;
    int spinUp, extend, morph;                /* the motion of that type, -1 none */
};
struct EplcTriRec { int actor; float c[3], n[3]; };
struct EplcRig {
    float length, slabLen, slabTop, r0, r1;
    int slab;
    std::vector<EplcActor> actor;
    std::vector<EplcTriRec> tri;
};
struct EplcTmpl { int role, flags, sheet; float f[EPF_N]; };
/* ONE DRAW RUN: triangles [a, b) of the remastered building's intact mesh (grow < 0) or of
   this model's grow mesh, all of one actor, one moving part and one flipbook. */
struct EplcRun { int grow, a, b, actor, move, flip; };
/* A PART THAT GROWS along its paths (extend): its triangles copied into the grow mesh at
   [t0, t1), their rest positions, and where each vertex lies along its nearest path.
   A PART THAT BENDS (morph, version 2) is copied there the same way, and carries instead
   each vertex's offset at the motion's start (`off`). */
enum { EPG_EXTEND = 0, EPG_MORPH };
struct EplcSeg { float a[3], d[3], L, cum; };
struct EplcGrow {
    int kind, actor, motion, t0, t1;
    std::vector<float> rest;                  /* 9 floats a triangle */
    std::vector<float> at;                    /* per vertex: distance along its path */
    std::vector<int> path, seg;               /* per vertex */
    std::vector<std::vector<EplcSeg> > P;     /* per path, its segments */
    std::vector<float> plen;                  /* per path, its length */
    std::vector<float> off;                   /* MORPH: 9 floats a triangle */
    float k;                                  /* the growth written last, -1 none */
};
struct EplcModel {
    std::string type, path;
    int flags;
    float jolt, cam[5], emerge[3];
    std::vector<EplcTmpl> tmpl;
    float foot[4];                            /* band, scale, edge (cells), top */
    std::vector<float> hull;                  /* x, z pack, counter-clockwise from above */
    float ring[6], ringBox[4];
    int ringW, ringH;
    std::vector<unsigned char> ringPx;
    std::vector<EplcRig> rig;
    bool comp;
    std::string compModel;
    float compYaw, compShift[2];
    int compFlags;
    std::vector<EplcTriRec> compTri;
    /* THE ATTACHMENT, per pack load (eplc_attach) */
    int ebld;                                 /* the remastered model it moves, -1 */
    int evhc;                                 /* the companion's vehicle model, -1 */
    bool attached;
    int matched, unmatched;
    int morphed, unmorphed;                   /* vertices of morphed parts that found their
                                                 offset, and that did not */
    std::vector<std::vector<EplcRun> > run;   /* per rig */
    std::vector<std::vector<EplcGrow> > grow; /* per rig */
    std::vector<std::vector<int> > moveRoot;  /* per rig: per moving part, its root actor */
    std::vector<EplcRun> compRun;
    int growMesh, ringTex, ringMesh;
    bool ringUp;
    long drawn;                               /* placement draws since the last dump */
    long normalDrawn, companionNormalDrawn;     /* actual surface-lighting pass coverage */
};
extern std::vector<EplcModel> g_eplc;
extern bool g_eplcLoaded;
/* --noeplc clears it: the remastered buildings then go up by the cartridge's reveal. */
extern bool g_eplcOn;
extern int g_eplcSerial;

/* ---- one building going up or being sold ------------------------------------------ */
enum { EPS_PLACE = 0, EPS_SELL };
struct EplcBld {
    int model, mode, id, cx, cy, start, str0;
    char type[16];
    float wx, wz;
    int fw, fh;
    bool mine;                                /* the player's own: the camera feels it */
    bool cut;                                 /* the building's destruction ended it */
    bool struck;                              /* hit while it plays (it plays on) */
    bool seen, jolted, ended;
    int endTick;
    std::vector<float> acc;                   /* per (actor or footprint) emitter */
    std::vector<float> next;                  /* a bursting emitter's next burst, seconds */
    float lastT;                              /* the sell's clock last tick */
};
extern std::map<long long, EplcBld> g_eplcBld;
extern int g_eplcLastTick;

/* ---- reading a file --------------------------------------------------------------- */
struct EplcIn {
    const std::vector<unsigned char>& b;
    size_t o;
    bool bad;
    EplcIn(const std::vector<unsigned char>& bb) : b(bb), o(0), bad(false) {}
    bool need(size_t n) { if (bad || o + n > b.size()) { bad = true; return false; } return true; }
    unsigned u32() { if (!need(4)) return 0; unsigned v; memcpy(&v, &b[o], 4); o += 4; return v; }
    int i32() { return (int)u32(); }
    float f32() { if (!need(4)) return 0.0f; float v; memcpy(&v, &b[o], 4); o += 4; return ebld_finite(v) ? v : (bad = true, 0.0f); }
    unsigned u16() { if (!need(2)) return 0; unsigned short v; memcpy(&v, &b[o], 2); o += 2; return v; }
    unsigned u8() { if (!need(1)) return 0; return b[o++]; }
    void bytes(void* d, size_t n) { if (!need(n)) return; memcpy(d, &b[o], n); o += n; }
};

void eplc_read_outline(EplcIn& in, EplcOutline& O, bool puff, int aflags);

bool eplc_read_tris(EplcIn& in, std::vector<EplcTriRec>& out, int nactor);

bool eplc_read_one(const char* path, EplcModel& m);

void eplc_load(const char* dir);

/* ---- finding the building's own triangles again ----------------------------------- */
/* A grid over the lab's triangle centres, 8 pack units a cell, for the nearest-centre
   search the attachment runs once per pack and type. */
struct EplcGrid {
    float cell;
    std::map<long long, std::vector<int> > g;
    static long long key(int x, int y, int z)
    {
        return ((long long)(x + 1048576) << 42) ^ ((long long)(y + 1048576) << 21)
               ^ (long long)(z + 1048576);
    }
    void build(const std::vector<EplcTriRec>& T)
    {
        cell = 8.0f;
        g.clear();
        for (size_t i = 0; i < T.size(); i++)
            g[key((int)floorf(T[i].c[0] / cell), (int)floorf(T[i].c[1] / cell),
                  (int)floorf(T[i].c[2] / cell))].push_back((int)i);
    }
    /* the record lying at c facing n (within 4 pack units and 25 degrees); a triangle of no
       area matches the nearest centre whatever its facing. -1: none */
    int find(const std::vector<EplcTriRec>& T, const float* c, const float* n, bool flat) const
    {
        const int x = (int)floorf(c[0] / cell), y = (int)floorf(c[1] / cell),
                  z = (int)floorf(c[2] / cell);
        int best = -1;
        float bd = 16.0f;
        for (int dz = -1; dz <= 1; dz++)
            for (int dy = -1; dy <= 1; dy++)
                for (int dx = -1; dx <= 1; dx++) {
                    std::map<long long, std::vector<int> >::const_iterator it =
                        g.find(key(x + dx, y + dy, z + dz));
                    if (it == g.end()) continue;
                    for (size_t q = 0; q < it->second.size(); q++) {
                        const EplcTriRec& R = T[it->second[q]];
                        const float ex = R.c[0] - c[0], ey = R.c[1] - c[1], ez = R.c[2] - c[2];
                        const float d = ex * ex + ey * ey + ez * ez;
                        if (d >= bd) continue;
                        const float rn = R.n[0] * R.n[0] + R.n[1] * R.n[1] + R.n[2] * R.n[2];
                        const float dot = R.n[0] * n[0] + R.n[1] * n[1] + R.n[2] * n[2];
                        if (!flat && rn > 0.25f && dot <= 0.9f) continue;
                        bd = d;
                        best = it->second[q];
                    }
                }
        return best;
    }
};

void eplc_tri_key(const PackTri& t, float* c, float* n, bool* flat);

int eplc_match(const PackMesh& pm, int a, int b, const std::vector<EplcTriRec>& T,
                      const EplcGrid& G, std::vector<int>& out);

void eplc_grow_prep(EplcGrow& G, const EplcMotion& M, const PackMesh& gm);

void eplc_morph_prep(EplcGrow& G, const EplcMotion& M, const PackMesh& gm, int* found,
                            int* miss);

/* A copied triangle keeps whatever the pack mesh carries per triangle beside it: a pack
   mesh that holds a normal per corner and a class byte per triangle (`nrm`, 9 floats, and
   `tfl`) has them copied with the triangle, so a grown part lights as it does standing.
   Chosen at compile time, so this reads the same against a pack mesh without them. */
template <class PM>
auto eplc_copy_extra(PM& d, const PM& s, size_t i, int)
    -> decltype(d.nrm.push_back(0.0f), d.tfl.push_back(s.tfl[0]), void())
{
    if (s.nrm.size() < (i + 1) * 9 || s.tfl.size() <= i
        || d.nrm.size() != (d.tris.size() - 1) * 9 || d.tfl.size() != d.tris.size() - 1)
        return;
    d.nrm.insert(d.nrm.end(), s.nrm.begin() + (long)(i * 9), s.nrm.begin() + (long)(i * 9 + 9));
    d.tfl.push_back(s.tfl[i]);
}
template <class PM>
void eplc_copy_extra(PM&, const PM&, size_t, long) {}

/* The piece of a wall's model for connection mask k, by its name "w<k>", -1 none. */
static int eplc_wall_piece(const EbldSet& S, int k)
{
    char nm[8];
    snprintf(nm, sizeof nm, "w%d", k);
    for (size_t i = 0; i < S.piece.size(); i++)
        if (!strcmp(S.piece[i].name, nm)) return (int)i;
    return -1;
}

void eplc_attach(bool fresh = true);

static bool eplc_rule_now(void) { return g_eplcOn && ebld_rule_now(); }

/* Whether the play folder has a placement for this type, attached yet or not (Red Alert's are
   attached the first time a building of the type goes up or is sold, eplc_attach_late). */
static bool eplc_has_type(const char* type)
{
    if (!eplc_rule_now()) return false;
    type = ebld_alias(type);     /* a Red Alert decoy goes up as the building it copies */
    for (size_t i = 0; i < g_eplc.size(); i++)
        if (g_eplc[i].type == type) return true;
    return false;
}
int eplc_model_of(const char* type);

/* ---- the motions, as the viewer's rigProgress, rigEase and rigMatrix --------------- */
static float eplc_ease(const EplcMotion& m, float u)
{
    if (m.ease == EPE_INOUT) return u * u * (3.0f - 2.0f * u);
    if (m.ease == EPE_IN) return u * u;
    if (m.ease == EPE_LINEAR) return u;
    return 1.0f - powf(1.0f - u, m.power);
}
void eplc_progress(const EplcMotion& m, float t, float* k, float* b);
static EbXf eplc_trans(float x, float y, float z)
{
    EbXf X;
    ebxf_id(X);
    X.t[0] = x; X.t[1] = y; X.t[2] = z;
    return X;
}
EbXf eplc_local(const EplcActor& A, float t);

/* ---- one placement's pose at one moment -------------------------------------------- */
struct EplcPose {
    float t;                                  /* seconds into the placement */
    float spinTick;                           /* the turning parts' clock, engine ticks */
    std::vector<EbXf> W;                      /* per actor, in the building's frame */
    std::vector<EbXf> spin;                   /* per moving part, its own turn now */
    std::vector<int> spinOn;                  /* per moving part: 1 turns, 0 fill, -1 none */
};

float eplc_spin_clock(const EplcRig& R, int root, float t, float endTick);

void eplc_pose(const EplcModel& P, int ri, const SimObject* o, float t, float endTick,
                      EplcPose& out);

/* Whether actor a's frame already carries the turn of moving part v (it rides the split
   part's root): its own share then needs no second turn. */
static bool eplc_rides_turn(const EplcModel& P, int ri, int a, int v)
{
    const EplcRig& R = P.rig[(size_t)ri];
    for (int p = R.actor[(size_t)a].parent; p >= 0; p = R.actor[(size_t)p].parent)
        if ((R.actor[(size_t)p].flags & EPA_SPLIT) && P.moveRoot[(size_t)ri][(size_t)v] == p) return true;
    return false;
}

/* ---- the clip planes ----------------------------------------------------------------- */
struct EplcPlanes { int n; GLdouble eq[5][4]; };
void eplc_planes(const EplcModel& P, int ri, const EplcPose& Q, int a, float cx,
                        float cz, float base, EplcPlanes& out);
extern int g_eplcPlanesOn;
void eplc_planes_set(const EplcPlanes* pl);

void eplc_uv_at(const EbldModel& M, int texIdx, float tick);

void eplc_grow_write(EplcModel& P, EplcGrow& G, float k);

void eplc_morph_write(EplcModel& P, EplcGrow& G, float k);

const EplcBld* eplc_find(const SimObject& o);
static bool eplc_selling(const SimObject& o)
{
    return building_constructing(o) && !strcmp(o.mission, "Selling");
}

float eplc_time_of(const EplcModel& P, const SimObject& o, const EplcBld* E, bool* sell);

/* Whether a type's one placement jolt is the placement's own (it plays later than the
   press: the Construction Yard's, as its MCV's box lands on the slab), so the game's jolt
   at the press stands down for it. */
static bool eplc_owns_jolt(const char* type)
{
    const int m = eplc_model_of(type);
    return m >= 0 && g_eplc[(size_t)m].jolt > 0.0f;
}

/* Whether a type's placement lands with a splash (EPX_SPLASH) rather than the cinematic
   impact. */
static bool eplc_splashes(const char* type)
{
    const int m = eplc_model_of(type);
    return m >= 0 && (g_eplc[(size_t)m].flags & EPX_SPLASH) != 0;
}

/* ---- the draw -------------------------------------------------------------------------- */
/* THE CARD MOVES THE RIGID PIECES. draw_mesh rebuilds a run on the CPU and uploads it again
   whenever the extra matrix it is handed changes, in every pass that draws it, and while a
   placement plays every part's matrix changes every frame: hundreds of uploads a frame for
   as long as a structure rose. A run whose motion is RIGID (a turn and a shift, no scale) is
   drawn AT REST instead, which the batch keeps on the card after its first frame exactly as
   it keeps a standing building's still pieces, and its motion goes on the modelview stack:
   the world-space matrix that carries it from where it stands at rest to where the
   placement has it now. The cuts are set before the push, in eye space, so they stay where
   the lab put them; the cull reads the pushed matrices; and the normal and specular
   targets, which read the normal attribute as the batch built it (at rest), turn it by the
   same motion in their vertex shader (uPose, ebld_mod.h).
   THE RUNS KEEP THE MODEL'S OWN ORDER. Parts of a model meet in faces that lie in one
   plane (the Temple of Nod's spine sliding along its ridge over the roof blades): where two
   such faces overlap, the one drawn last shows, so drawing the parts in another order
   changes the picture.
   EVERYTHING ELSE KEEPS THE CPU PATH, which is the arithmetic the approved placements were
   judged with: the vehicle a yard deploys from (its parts fold and are squashed flat onto
   one another, the Red Alert yard's gantry onto the MCV's bed, where the GPU's rounding
   decides a different face than the CPU's did), a part a motion scales, the grown and bent
   parts, whose vertices move every frame anyway, a fill, and a run collected into a
   fragment scope (a wreck's pieces), whose draws are replayed after the matrix would have
   been popped. OPENCNC3D_EPLC_CARD=0 puts every run on the CPU path, the A/B for this. */
struct EplcCard { float W[16]; };
void eplc_card_matrix(const EbXf& X, float cx, float cz, float baseY, int face,
                             EplcCard& C);
bool eplc_rigid(const EbXf& X);
void eplc_pose_uniform(GLuint prog, const float* m);
/* Runs drawn each way since the last dump (eplcdump): the card's and the CPU's. */
extern long g_eplcCardRuns, g_eplcCpuRuns;
void eplc_draw_run(int mesh, const EbXf& X, bool card, float cx, float cz, float base,
                          int face, int pass, int house, float lift, int a, int b, GLint prog);
extern long g_eplcDrawRuns;
/* Whether two runs are cut by the same planes, to the bit. */
static bool eplc_planes_same(const EplcPlanes& a, const EplcPlanes& b)
{
    return a.n == b.n && !memcmp(a.eq, b.eq, sizeof(a.eq[0]) * (size_t)a.n);
}
void eplc_draw_runs(EplcModel& P, int ri, const EplcPose& Q, const SimObject* o,
                           int pass, float cx, float cz, int face, int house, bool clip,
                           float base, float lift, GLint prog);

/* Whether the placement draws this building this frame (going up, being sold, or its
   placement still playing): the cartridge's MCV deploy rig, which the main passes and the
   sun's ask for first, stands down for it. */
static bool eplc_owns(const SimObject& o)
{
    if (o.kind != K_BUILDING || o.id < 0 || g_placeGhostPass || g_eplc.empty()) return false;
    const int pm = eplc_model_of(o.type);
    if (pm < 0 || (g_eplc[(size_t)pm].flags & EPX_WALL) || object_model3d(o) >= 0) return false;
    bool sell = false;
    return eplc_time_of(g_eplc[(size_t)pm], o, eplc_find(o), &sell) >= 0.0f;
}

void eplc_draw_rings(void);

void eplc_particle(const EplcTmpl& T, float scale, float x, float y, float z,
                          const float* dir, unsigned h);

/* How much an emitter emits now (the lab's fxLive): 1, easing to nothing over until_fade
   before until. */
static float eplc_live(float T, float until, float fade, bool has)
{
    if (!has) return 1.0f;
    if (T >= until) return 0.0f;
    return fade > 0.0f ? fminf(1.0f, (until - T) / fade) : 1.0f;
}

void eplc_emit_outline(const EplcTmpl& T, float scale, const std::vector<float>& pts,
                              float y, const EbXf& F, float wx, float wz, float base, int n,
                              unsigned hk);

/* This tick's count from an accumulator (the lab's `acc`): a whole particle each time it
   passes one. */
static int eplc_take(float& acc, float add)
{
    acc += add;
    const int n = (int)floorf(acc);
    if (n > 0) acc -= (float)n;
    return n;
}

void eplc_foot_points(const EplcModel& P, const EplcTmpl& T, std::vector<float>& out);

float eplc_emerging(const EplcModel& P, int ri, const EplcPose& Q, const EplcPose& Q0,
                           int a);

void eplc_dust(EplcModel& P, int ri, const SimObject* o, float t, float t0, bool sell,
                      float wx, float wz, float base, std::vector<float>& acc,
                      std::vector<float>& next, unsigned key, int frame);

/* The dust of a wall cell rising t seconds after its start, for one tick. Answers false
   when the cell's wall has no placement (its old dust then plays). */
extern std::map<int, std::vector<float> > g_eplcWallAcc, g_eplcWallNext;

int eplc_attach_late(const char* type);

void eplc_attach_walls_ra(void);

bool eplc_force(const SimObject& o);

/* Placement retains the authored moving model, dust and sound, with a steady
   camera. Explosion and damage jolts remain in their separate paths. */
static void eplc_rumble(float* sx,float* sz) { *sx=*sz=0.0f; }

/* Mission boundary and shutdown. */
static void eplc_reset(void)
{
    g_eplcBld.clear();
    g_eplcWallAcc.clear();
    g_eplcWallNext.clear();
    g_eplcLastTick = -1;
}

void eplc_dump(void);

#endif /* EBLD_PLACE_H */
