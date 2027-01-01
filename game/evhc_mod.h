/* ================================================================================
 * ENHANCED VEHICLES (evhc) -- the remastered vehicles and aircraft, drawn, animated and
 * broken apart by the renderer alone, under Enhanced.
 *
 * WHAT IT IS. A vehicle or aircraft type with a baked evhc/<TYPE>.evhc file is not drawn
 * from the cartridge's model under Enhanced. The file (tools/art/remaster/bake_evhc.py)
 * carries the remastered model as one piece per motion and a record per moving piece:
 *
 *   hull        everything fixed to the body
 *   turret      turns with the engine's turret facing, exactly as the cartridge's turret
 *               part does (the tanks, the Hum-vee, the buggy, the gun boat, the rocket
 *               launcher's launcher)
 *   belt, wflip a track's links scroll and its wheels step through their flipbook by how
 *               far that side of the vehicle has travelled
 *   wheel       rolls by its side's travel over its radius, and steers into a turn
 *   rotor       an aircraft's blades and, separately, their blur disc: blades on the
 *               ground, the disc in the air, spinning up on take-off and down on landing
 *   spin        a part turning at its own rate (the hovercraft's propellers, the Mobile
 *               HQ's radar)
 *   hinge       a door, a ramp, a hopper, a launcher's elevation, a duct's tilt, driven by
 *               the unit's own state
 *   clip        follows the cartridge's own animation of one of its parts (the
 *               harvester's collector arms, which work only while it lifts Tiberium:
 *               object_anim_t's harvester gate)
 *   deploy      one of the MCV's five groups, moved by the cartridge's deploy rig
 *   recoil      a barrel that kicks back along its axis when the unit fires
 *
 * and a DESTROYED set: the pieces the vehicle breaks into, each knowing the intact piece it
 * came from, so it starts exactly where that piece stood and turned.
 *
 * THE SIBLING OF ebld_mod.h. The file shares the remastered buildings' texture, piece and
 * triangle records, and this module keeps each model in the buildings' own EbldModel, so
 * the residency (textures read from the file the first time the model is drawn), the
 * skirmish liveries through the house mask, the pack meshes and the rigid-body solver are
 * the buildings' and are not copied. What is a vehicle's own is here: the part records, the
 * per-unit motion state, the draw with a matrix per piece, the dock and deploy rigs, and the
 * death.
 *
 * WHO OWNS WHAT. Everything is gated on one rule: the Enhanced picture is on, this switch
 * is on (--noevhc is the A/B), the object is a unit or an aircraft and a model is attached
 * for its type. Classic never reaches any of it. Under the rule, for such a unit: its
 * cartridge model and transport door stand down, the refinery's dock rig and the MCV's
 * deploy rig draw the remastered vehicle in the cartridge vehicle's place, the old unit
 * shatter does not spawn when it dies (this system's wreck does), and the deck riders on a
 * hovercraft stand on the remastered deck. The authored art set (experimental art) still
 * wins where it has a model, as it does over the remastered buildings.
 *
 * THE CLOCK. Every state change (travel, rotor spin, door, tilt, elevation, a shot, the
 * wreck's physics) advances on the engine tick edge (evhc_step), never per drawn frame;
 * draws lerp between the last two ticks with g_tickAlpha, which is 0 under --shot and
 * --script, so two runs of one script draw the same frames. Randomness is efx_hash keyed
 * on the unit's kind-qualified key, the tick and the piece.
 *
 * THE DRAW is fixed function throughout: every piece is a draw_mesh call with a 3x4 extra
 * matrix and a triangle range; a track's scroll and a wheel's flipbook frame are the
 * texture-coordinate hook the remastered buildings' water uses. Nothing in the colour
 * picture needs more than GL 1.1.
 *
 * THE SMOOTH NORMALS (file version 2). Every corner carries the export's smoothed normal,
 * and evhc_draw_normals draws every piece, posed exactly as the colour picture posed it,
 * into the light pass's normal target with the remastered buildings' small program, so a
 * round hull, a turret or a nose is lit by its surface and not facet by facet. A version 1
 * file still reads; its corners take their faces' normals. --noevhcnormals is the A/B.
 *
 * TIER 1. Enhanced does not exist on the Win98 build, so neither does this; see
 * docs/tier1-gap.md. The Classic path, the cartridge models and the old unit shatter, is
 * what that build keeps.
 * ================================================================================ */
#ifndef EVHC_MOD_H
#define EVHC_MOD_H
#include "vehicle_suspension.h"

/* ---- the file's vocabulary (tools/art/remaster/bake_evhc.py) ---------------------- */
enum { EVP_SPIN = 0, EVP_TURRET, EVP_ROTOR, EVP_WHEEL, EVP_BELT, EVP_WFLIP, EVP_HINGE,
       EVP_CLIP, EVP_DEPLOY, EVP_RECOIL, EVP_N };
/* (after the hovercraft's stern ramp, Red Alert's, driven only under Red Alert: the Ore
   Truck's scoop, its dump body rising and tipping, and the ore load it carries; the V2
   Rocket's erector, the rocket on it, the erector's two rams and their rods; the
   Transport's four ramps; evhc_step's RED ALERT blocks). Then the Harvester's, driven in
   either game by whether it is harvesting: its claws' lift, the lift rams' barrels and
   rods, and its mouth's lower jaw (evhc_step's THE HARVESTER'S CLAWS). Last, Red Alert's
   landing gear: each gear leg and gear door of an aircraft that lands on an Airfield (the
   MiG first), down on the ground and stowed in flight (evhc_step's THE LANDING GEAR). And
   the Harvester's hoop, swung forward over its cab in the Refinery's dock before the tank
   tips (evhc_dock_draw, THE HOOP SWINGS BEFORE THE TANK TIPS). */
enum { EVD_NONE = 0, EVD_APC_DOOR, EVD_TRAN_RAMP, EVD_LST_BOW, EVD_C17_RAMP,
       EVD_HARV_HOPPER, EVD_ELEVATION, EVD_DUCT, EVD_LST_STERN,
       EVD_ORE_SCOOP, EVD_ORE_DUMP, EVD_ORE_LOAD,
       EVD_V2_ERECTOR, EVD_V2_ROCKET, EVD_V2_RAM, EVD_V2_ROD, EVD_RA_RAMP,
       EVD_HARV_LIFT, EVD_HARV_RAM, EVD_HARV_ROD, EVD_HARV_JAW, EVD_GEAR, EVD_HARV_HOOP, EVD_SSML_ROUND, EVD_N };
enum { EVC_TRACKED = 0, EVC_WHEELED, EVC_HALF, EVC_HELI, EVC_PLANE, EVC_HOVER, EVC_BOAT };
enum { EVQ_CLASS = 0, EVQ_GAUGE, EVQ_SINK_AFTER, EVQ_SINK_TIME, EVQ_SINK_DEPTH, EVQ_SHADE,
       EVQ_DOCK_X, EVQ_DOCK_Z, EVQ_DOCK_YAW, EVQ_DECK,
       /* A SUBMARINE'S DIVE, an optional tail (bake_evhc.py: painter.submerge): how far under
          the sea (cells) it is drawn awash, at periscope depth and fully under */
       EVQ_DIVE_AWASH, EVQ_DIVE_PERISCOPE, EVQ_DIVE_UNDER, EVQ_N_DIVE, EVQ_N_MIN = 6 };
enum { EVF_DISC = 1 };
static const char* const EVP_NAME[EVP_N] = { "spin", "turret", "rotor", "wheel", "belt",
                                             "wflip", "hinge", "clip", "deploy", "recoil" };

struct EvhcPart { int piece, kind, parent, driver, side, flags; float a[12]; };
/* A LIGHT the export gives the vehicle (version 2's light table, lights.json): where it
   sits on its piece at rest (pack units), the way it points (pack frame), its colour,
   cone (half angles, degrees), range (cells) and strength, and its lens: the way the lens
   faces (pack frame) and its radius (cells). */
enum { EVL_HEAD = 0, EVL_TAIL, EVL_NAV, EVL_BEACON, EVL_OTHER, EVL_N };
enum { EVLF_SHADOWS = 1, EVLF_LENS = 2 };
struct EvhcLight {
    char  name[17];
    int   piece, kind, flags;
    float pos[3], dir[3], col[3], cone[2], range, intensity, lensN[3], lensR, lensUV[2];
};
struct EvhcModel {
    /* THE BUILDINGS' STRUCT, so their residency, liveries, mesh filling and piece drawing
       serve these too: tex, set[EBS_INTACT] (the model) and set[EBS_DESTROYED] (the wreck,
       its parents INTACT pieces), path and size, the attachment (mesh[EBM_INTACT] and
       mesh[EBM_WRECK] with their piece runs in rng[]) and residency. */
    EbldModel m;
    std::vector<EvhcPart> part;
    std::vector<int> partOf;                  /* per INTACT piece, its part or -1 */
    int  fileVer;                             /* the file's format version, 1 or 2 */
    std::vector<EvhcLight> light;             /* version 2: the vehicle's lights */
    /* per wreck piece: its launch up (a range), outward (a range), cells a second, and its
       spin, radians a second (the lab's blast by role) */
    std::vector<float> blast;
    int cls;
    float gauge;                              /* cells between the two sides' running gear */
    bool turret, rotors, discs;
    int  nbarrel;                             /* recoil parts */
    /* PER PACK: the rig parts the dock (PROCANIM) and the deploy (MCVANIM) move each
       piece with, and the deploy rig's frame fitted onto the remaster (evhc_attach). */
    std::vector<int> rigPart;
    float rigYaw, rigX, rigZ, rigErr;
    bool  rigOk;
    /* the Harvester's claws' lift part (EVD_HARV_LIFT), -1 for a vehicle without one; the
       lift the dock rig last drew it at, degrees (the dump) */
    int   liftPart;
    float rigLift;
    /* the Harvester's hoop (EVD_HARV_HOOP), -1 for a vehicle without one; in the dock rig
       since the last dump: the hoop's share and the tank's rig frame last drawn, and the
       draws with the hoop part way (mid), with the tank off its rest and the hoop fully
       swung (full), and with the tank off its rest while the hoop was not (bad: never) */
    int   hoopPart;
    float rigHoop, rigTank;
    /* Red Alert's Ore Truck's load (EVD_ORE_LOAD), -1 for a vehicle without one, and the
       lowest point of its piece at rest, pack units up: the bed's floor it fills from */
    int   loadPart;
    float loadFloor;
    long  rigHoopMid, rigHoopFull, rigHoopBad;
    /* it carries landing gear (EVD_GEAR hinges): Red Alert's aircraft that land */
    bool  gear;
    bool  gunRa;
    long  drawn;                              /* whole-model draws since the last dump */
    long  rigDrawn;                           /* drawn in the dock or deploy rig, likewise */
    /* RESIDENCY IN TWO HALVES: the textures the standing model draws with go to the card the
       first time it is drawn, the wreck's (its charred atlases, broken material and glow,
       more than half the bytes) only the first time one of its wrecks is. */
    std::vector<unsigned char> texUp;         /* per texture: on the card this pack */
    std::vector<unsigned char> texIntact;     /* per texture: the standing model uses it */
    bool intactUp, allUp;
    /* THE OWNER'S PAINT for a model whose file carries none (evhc_own_paint): one byte a
       texel of a base texture, empty for every other model */
    int paintW, paintH;
    std::vector<unsigned char> paint;
};
extern std::vector<EvhcModel> g_evhc;
extern bool g_evhcLoaded;
/* --noevhc clears it: the A/B for every judgement about this system. */
extern bool g_evhcOn;
/* --noharvlift clears it (and `harvlift 0`): the Harvester's claws, their rams and its
   mouth's lower jaw stand at the model's rest (claws lowered, jaw shut) instead of
   following the harvest. */
extern bool g_evhcHarvLiftOn;
extern bool g_evhcHarvSuspOn; /* script A/B; normal Enhanced launches use suspension */
/* Inside evhc_draw_normals: the pieces go into the light pass's normal target; a wreck
   the colour picture draws fading (blended, no depth) does not. The counts are what the
   last frame drew there, for the dump. */
extern bool g_evhcNrmPass;
extern long g_evhcNrmObjs, g_evhcNrmRigs, g_evhcNrmWrecks;
/* --noevhcspec clears it (and `evhcspec 0|1`): no vehicle's specular map is drawn, and the
   light pass adds no highlight from one. The F5 panel's vspec_on is the player's switch. */
extern bool g_evhcSpecOn;
extern long g_evhcSpecObjs, g_evhcSpecRigs, g_ebldSpecObjs;
extern int  g_evhcSpecFrames;
extern int  g_evhcPackSerial;

/* ---- one unit's motion state, advanced on the tick edge ----------------------------- */
struct EvhcUnit {
    int   model, id, kind;
    char  type[16];
    int   tick;                               /* last tick advanced */
    bool  have;
    float ex, ez;                             /* last tick's engine position */
    int   face;                               /* last tick's engine facing (DirType) */
    float trav[2], travP[2];                  /* travel per side, cells: 0 right, 1 left */
    VehicleSuspension suspension;
    float dSuspension[3];
    float v, w;                               /* this tick: cells forward, radians left */
    int   td;                                 /* this tick's turret delta (the death's aim) */
    float turn, turnP;                        /* steering, -1 (right) .. 1 (left) */
    float spin, spinP;                        /* rotor clock, seconds at full rate */
    float rate;                               /* rotor rate, 0..1 */
    float disc;                               /* the blur disc's opacity, 0..1 */
    float duct, ductP;                        /* the Orca's duct tilt, degrees */
    float elev, elevP;                        /* the launcher's elevation, degrees */
    float door, doorP;                        /* a door or ramp, 0 shut .. 1 open */
    /* Red Alert's Ore Truck: its scoop up (0 down .. 1 at the top of its swing), its dump
       body risen on its rams and tipped (each 0 .. 1), from the engine's harvest and dump
       frames; and the frame it was last told (doing 1 lifting, 2 dumping) */
    float scoop, scoopP, lift, liftP, tip, tipP;
    int   oreDoing, oreFrame;
    /* Red Alert's V2 Rocket: how far its launch section is through its lift (0 down .. 1
       at the firing lift; drawn eased), from the engine's launcher state (doing 3 while it
       stands to fire, dostage the ticks before it may fire), the rocket's rounds as the
       engine last said them (ammo, -1 unknown), the ticks it was told it would fire in */
    float erect, erectP;
    int   v2Doing, v2Ammo, v2FireIn;
    /* Red Alert's Transport: each ramp's angle (degrees open from closed), in the order of
       its ramp parts, the door state the engine last said, the tick its closing began, and
       which ramp was the far one when the door began to open */
    float ramp[4], rampP[4];
    int   lstDoor, lstClose, lstFar, lstStageAt, lstFace;
    /* the Harvester's claws: how far through their change they stand (0 lowered to
       harvest .. 1 raised), whether it was harvesting on the last tick, and whether the
       state has been set (a harvester first seen takes its pose at once) */
    float claw, clawP;
    bool  clawSet, clawHarv;
    /* Red Alert's Ore Truck's load: how full its bed is drawn (0 empty .. 1 the heap as
       modelled), eased toward the engine's pips, and whether it has been set (a truck
       first seen takes its load at once) */
    float fill, fillP, fillWant;
    bool  fillSet;
    /* Red Alert's landing gear: how far it is stowed (0 down .. 1 up, drawn eased), from
       the aircraft's altitude, and the altitude the engine said on the last tick */
    float gear, gearP;
    int   gearAlt;
    int   shots;
    int   fire[4];                            /* the tick each barrel last fired */
    bool  seen;
    /* what the colour picture last drew, for the dump */
    int   dTur, dFrame[2];
    float dTrav[2], dRotor, dDisc, dDuct, dElev, dDoor, dTurn, dKick, dClip, dErect, dClaw;
    float dGear;
    float dDive;                              /* how far under the sea it was drawn (cells) */
    int   dCloak, dCstage;                    /* the engine's cloak state and stage then */
    /* the lean the hull was drawn at, radians about world X and Z (draw_mesh's witness):
       a ship's roll on the sea, which changes as it sails */
    float dWob[2];
    bool  dRocket;
    bool  drawnNow;
};
extern std::map<int, EvhcUnit> g_evhcUnit;
extern int g_evhcLastTick;

/* ---- a wreck: the DESTROYED pieces, falling, settling, sinking ---------------------- */
struct EvhcWreck {
    std::uint64_t physicsTicket=0;
    int   model, id, kind, house;
    char  type[16];
    int   deathTick, impactTick;
    bool  air, falling, sinking, dropped;
    bool  wet;                                /* it came to rest on a water cell */
    EbldBody carrier;                         /* an aircraft falls whole until it lands */
    std::vector<float> off;                   /* per piece: offset in the carrier, cells */
    std::vector<float> qoff;                  /* per piece: rotation in the carrier */
    std::vector<EbldBody> body;
    float wx, wz, ground;
};
extern std::map<long long, EvhcWreck> g_evhcWreck;
extern long long g_evhcWreckSerial;

bool evhc_wreck_in_local_view(const EvhcWreck& e,const EvhcModel& model);

static bool evhc_on_water(const EvhcWreck& E)
{
    return E.wet;
}

static bool evhc_finite(float f) { return f == f && f < 3.0e38f && f > -3.0e38f; }

bool evhc_read_one(const char* path, EvhcModel& V);

std::string evhc_load_types(const char* dir, const char* folder,
                                   const char* const* types, bool gunRa);

static bool evhc_gun_ra_match()
{
    /* a LAN room or a local skirmish (gun_game_match covers both) */
    return !g_raModule && gun_game_match();
}

void evhc_load_gun_ra(const char* dir);

void evhc_load(const char* dir);

/* ---- small matrix helpers: 3x4 row-major, v' = M v, pack units ---------------------- */
static void ev_ident(float* M)
{
    static const float I[12] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0 };
    memcpy(M, I, sizeof I);
}
void ev_mul(const float* A, const float* B, float* R);
static void ev_apply(const float* M, const float* v, float* o)
{
    for (int i = 0; i < 3; i++)
        o[i] = M[i * 4] * v[0] + M[i * 4 + 1] * v[1] + M[i * 4 + 2] * v[2] + M[i * 4 + 3];
}
static bool ev_is_ident(const float* M)
{
    static const float I[12] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0 };
    for (int i = 0; i < 12; i++) if (fabsf(M[i] - I[i]) > 1e-6f) return false;
    return true;
}

bool evhc_anim_mat(int mi, int part, float animT, float* M, bool* vis);

/* A rotation about the vertical by `ang` radians in draw_mesh's own sense (its turret
   and facing turn: x' = x c + z s, z' = -x s + z c), about a point in the plane. */
static void ev_yaw_about(float px, float pz, float ang, float* M)
{
    const float c = cosf(ang), s = sinf(ang);
    const float R[12] = { c, 0, s, px - c * px - s * pz,
                          0, 1, 0, 0,
                          -s, 0, c, pz + s * px - c * pz };
    memcpy(M, R, sizeof R);
}

/* ================================================================================
 * ATTACHING TO THE PACK just loaded: textures reserved for residency, the intact and
 * the wreck meshes built, and the dock and deploy rigs matched to the pieces.
 * ============================================================================== */
int procrig_mesh(void);
int mcvrig_mesh(void);

bool evhc_rig_centre(int rmi, int part, float* c);
/* The centre of an intact piece, pack units. */
static void evhc_piece_centre(const EvhcModel& V, int k, float* c)
{
    const EbldPiece& P = V.m.set[EBS_INTACT].piece[k];
    for (int q = 0; q < 3; q++) c[q] = P.c[q];
}

void evhc_dock_matrix(const EvhcModel& V, float* M);

void evhc_attach(void);

bool evhc_resident_some(EvhcModel& V, bool all, int limit);
static bool evhc_resident(EvhcModel& V, bool all) { return evhc_resident_some(V, all, 0); }

/* ---- the rule ---------------------------------------------------------------------- */
static bool evhc_rule_now(void) { return g_evhcOn && g_fx.enabled; }

bool evhc_meshes_ok(const EvhcModel& V);
static int evhc_model_of(const char* type)
{
    for (size_t i = 0; i < g_evhc.size(); i++) {
        const EvhcModel& V = g_evhc[i];
        if (V.m.attached && V.m.type == type) return evhc_meshes_ok(V) ? (int)i : -1;
    }
    return -1;
}

/* The authored art set's choice for an object (model3d_mod.h). */
static int object_model3d(const SimObject& o);
/* A KIND THIS SYSTEM DRAWS: units and aircraft, and under Red Alert its vessels (Tiberian
   Dawn's gunboat and hovercraft are units; its brain exports no vessel). */
static bool evhc_kind(int kind)
{
    return kind == K_UNIT || kind == K_AIRCRAFT || (g_raModule && kind == K_VESSEL);
}
int evhc_for(const SimObject& o);

/* AHEAD OF A SWITCH TO ENHANCED (gmw_prewarm): one vehicle type on the map a call has its
   standing textures put on the card, where Enhanced's first frame would otherwise put every
   one in view on the card at once. True while there was one to do. */
static bool evhc_resident(EvhcModel& V, bool all);

/* THE WRECKS' TEXTURES AHEAD OF THE FIRST DEATH. A vehicle's wreck atlases (its charred
   atlases, broken material and glow, more than half its bytes) went to the card the first
   time one of its wrecks was drawn: on the frame it died, which in a big blast is the frame
   that already draws every new piece of every building and vehicle at once. Measured on an
   atom bomb over an Allied base: the V2 launcher's six wreck atlases, 5.1 MB, 10 to 20 ms
   on that frame.
   Now every remastered vehicle type on the map has them on the card before play: in Red
   Alert on the first tick, after its structures' own preparation (ebld_prepare_ra); in
   Tiberian Dawn at the end of the buildings' loading walk (ebld_prepare_loading). The
   buildings go first and the vehicles have caps of their own, so a vehicle never takes a
   building's room; the memory test (lowmem.h) is the one both answer to.
   A type first seen in play is not loaded on the tick it appears, which is the frame that
   also puts its standing textures on the card (the landing ship arriving on Allied 5: 8
   atlases, 8.1 MB, 22 to 25 ms in one go). It waits until its standing textures are up and
   a frame has passed, then goes up one texture a frame (evhc_prepare_frame). If one dies
   before its last texture is up, its first wreck loads what is left, as before.
   A type that does not fit stays on the demand path, and the refusal is printed
   (EVHCPREPARE|rejected, EVHCPREPARE|spread-rejected). */
#define EVHC_PREPARE_CPU ebld_prepare_cap(64u * 1024u * 1024u)
#define EVHC_PREPARE_GPU ebld_prepare_cap(128u * 1024u * 1024u)
struct EvhcPrepareSpread {
    int model;
    unsigned seenUp;                           /* the frame its standing set was seen up, 0 not yet */
    bool admitted;
};
struct EvhcPrepareState {
    unsigned generation = ~0u;
    bool loaded = false;
    std::set<int> tried;                       /* (each type once a mission, uploaded or not) */
    std::set<std::string> settled;             /* type names with nothing more to do here */
    std::vector<EvhcPrepareSpread> spread;     /* types first seen in play, still going up */
    uint64_t cpu = 0, gpu = 0;                 /* charged against EVHC_PREPARE_CPU / _GPU */
    unsigned types = 0, textures = 0, rejectedCap = 0, rejectedHeadroom = 0, rejectedTransient = 0;
    unsigned spreadTypes = 0, spreadTextures = 0;
    uint64_t bytes = 0;
};
extern EvhcPrepareState g_evhcPrepare;
static bool evhc_prepare_on(void)
{
    return ebld_prepare_on() && g_evhcOn && !g_evhc.empty()
        && mesh_perf_switch("OPENCNC3D_EVHC_PREPARE");
}
static void evhc_prepare_sync(void)
{
    if (g_evhcPrepare.generation == g_ebldPrepareGeneration) return;
    g_evhcPrepare = EvhcPrepareState();
    g_evhcPrepare.generation = g_ebldPrepareGeneration;
}
const char* evhc_prepare_price(int m, EbldPrepareCost& sum, unsigned& n);
static void evhc_prepare_charge(const EbldPrepareCost& sum)
{
    g_evhcPrepare.cpu += sum.cpu;
    g_evhcPrepare.gpu += sum.gpu;
    ebld_prepare_charged(sum);
}
bool evhc_prepare_model(int m);
/* The buildings have had their claim: Red Alert's first-tick preparation has run, or
   Tiberian Dawn's loading walk has, this mission. */
static bool evhc_prepare_after_buildings(void)
{
    if (g_ebldPrepare.generation != g_ebldPrepareGeneration) return false;
    return g_raModule ? g_ebldPrepare.raLoaded : g_ebldPrepare.loadingAttempted;
}

/* Only TD's remastered Harvester: cartridge and Red Alert motion remain unchanged. */
static bool evhc_suspension_vehicle(const SimObject& o)
{
    return !g_raModule && o.kind == K_UNIT && !strcmp(o.type, "HARV") && evhc_for(o) >= 0;
}

/* The hull's facing: PrimaryFacing for a vehicle (the rocket launcher's too: its launcher
   is a turret part here and follows the turret facing on its own), the aircraft's body
   facing for an aircraft, both through the type's authored-forward bias. */
static int evhc_face(const SimObject& o)
{
    if (o.kind == K_AIRCRAFT) return draw_facing(o);
    if (o.face < 0) return -1;
    const int bias = g_nofacefix ? (((int)g_faceBias) & 255) : model_face_bias(o.type);
    return (o.face + bias) & 255;
}
static int evhc_turret_delta(const EvhcModel& V, const SimObject& o)
{
    /* (a Red Alert vessel's turret facing is its Turret_Facing, the brain's tface=) */
    if (!V.turret || (o.kind != K_UNIT && o.kind != K_VESSEL) || o.face < 0 || o.tface < 0
        || g_legacy) return 0;
    return (o.tface - o.face) & 255;
}

/* Keep tick observations above integral; only posed/drawn geometry interpolates. */
static float evhc_draw_face(const SimObject& o)
{
    const int face = evhc_face(o);
    if (face < 0) return (float)face;
    const bool secondary = o.kind == K_AIRCRAFT && o.tface >= 0;
    const int raw = secondary ? o.tface : o.face;
    return heading_wrap((float)face + smooth_heading_of(o, secondary) - (float)raw);
}
static float evhc_draw_turret_delta(const EvhcModel& V, const SimObject& o)
{
    if (!V.turret || (o.kind != K_UNIT && o.kind != K_VESSEL)
        || o.face < 0 || o.tface < 0 || g_legacy) return 0.0f;
    return heading_wrap(smooth_heading_of(o,true) - smooth_heading_of(o,false));
}

/* ================================================================================
 * RED ALERT. Its 3D modes draw every object as its 1996 sprite card (ra3d_sprites_mod.h)
 * except where a model is staged for its type: a unit or aircraft whose type has a file in
 * ra3d/evhc is drawn, moved and broken apart here exactly as Tiberian Dawn's are, and its
 * card (body, turret, rotors, shadow) stands down. The engine's dump carries the same
 * fields for both games (facing, turret facing, altitude brought to Tiberian Dawn's scale
 * at the parse, strength, cloak), so nothing below is Red Alert's own but the side colours
 * (the base slot is the Allies' light blue, evhc_resident) and the shots' names (evhc_step).
 * Classic and the hidden N64 mode keep the cards: the rule needs Enhanced.
 * ============================================================================== */
static bool evhc_resident(EvhcModel& V, bool all);
/* The pick volume of such a unit: its standing model, at the facing it is drawn with and
   lifted as an aircraft is drawn, so a click lands on the picture. -1 for anything else. */
static int evhc_ra_pick(const SimObject& o, int* face, float* lift)
{
    if (!evhc_ra_ready(o)) return -1;
    const int m = evhc_for(o);
    *face = evhc_face(o);
    *lift = alt_lift(o);
    return g_evhc[m].m.mesh[EBM_INTACT];
}

/* ================================================================================
 * THE TICK. From the deduplicated tick edge, after efx_step (the shots are read off the
 * newborn muzzle anims) and after the smoothing window has been recorded.
 * ============================================================================== */
/* THE LANDING GEAR'S TARGET, 0 down .. 1 stowed, from the aircraft's altitude (0 on the
   ground .. 24 at flight level, the renderer's scale for both games). The engine climbs and
   descends a fixed wing aircraft one step a tick (Red Alert's Landing_Takeoff_AI), so the
   gear swings up between EVHC_GEAR_LO and EVHC_GEAR_HI on the climb, over about half a
   second after it leaves the runway, and comes down over the same heights on the approach,
   down and locked before it touches. Parked on its Airfield, taxiing or landed: down. */
static const float EVHC_GEAR_LO = 2.0f, EVHC_GEAR_HI = 10.0f;
static float evhc_gear_want(const SimObject& o)
{
    if (o.kind != K_AIRCRAFT || o.alt <= 0) return 0.0f;
    const float u = ((float)o.alt - EVHC_GEAR_LO) / (EVHC_GEAR_HI - EVHC_GEAR_LO);
    return u < 0.0f ? 0.0f : u > 1.0f ? 1.0f : u;
}

EvhcUnit* evhc_unit(const SimObject& o, int m);

static float ev_ease(float cur, float want, float step)
{
    if (cur < want) return cur + step > want ? want : cur + step;
    if (cur > want) return cur - step < want ? want : cur - step;
    return cur;
}

float evhc_door_want(const EvhcModel& V, const SimObject& o, int driver);

void evhc_note_fire(int key, int frame);
void evhc_wreck_step(int frame);
static const int EVHC_V2_RAISE = 8;             /* ticks the V2's launch section rises over */
void evhc_v2_launch(const SimObject& o, int m, const EvhcUnit* U, int frame);
void evhc_lst_step(const SimObject& o, const EvhcModel& V, EvhcUnit* U, int frame);
void evhc_v2_launch_step(int frame);
void evhc_ssml_step(int frame);
void evhc_v2_flight_step(int frame);

/* ================================================================================
 * THE POSE. Every part's matrix, in pack units, inside the hull's (draw_mesh then turns
 * the lot with the facing and lifts it with the altitude). A child rides its parent's
 * matrix: an Orca's fan inside its tilting duct, the launcher's box on the turret.
 * ============================================================================== */
struct EvhcPose {
    float suspension[3];                     /* relative sprung body: heave, pitch, roll */
    float td;                                 /* fractional render turret delta, DirType */
    float trav[2], turn, spin, disc, duct, elev, door, t;
    float clipT;                              /* the cartridge clip's time, -1 for none */
    int   cartMi;
    bool  air;
    float scoop, lift, tip;                   /* Red Alert's Ore Truck, 0 .. 1 each */
    bool  load;                               /* it carries ore (its load part shows) */
    float fill;                               /* how full the bed is drawn, 0 .. 1 */
    float erect;                              /* Red Alert's V2 Rocket's erector, 0 .. 1 */
    float ramp[4];                            /* Red Alert's Transport's ramps, degrees */
    int   ammo;                               /* Dawn SSML rounds on the rails */
    bool  rocket;                             /* the V2's rocket is on the rail */
    float claw;                               /* the Harvester's claws, 0 lowered .. 1
                                                 raised; below 0 they stand at rest */
    float gear;                               /* Red Alert's landing gear, 0 down .. 1
                                                 stowed (eased as drawn) */
    float hoop;                               /* the Harvester's hoop, 0 at rest over the
                                                 tank .. 1 swung over the cab (eased) */
};

/* THE KICK, the lab's curve (its recoil declaration): back to the full distance over
   `back` seconds, then home on (1 - u)^2 over `ret`; a machine gun's burst repeats it
   `count` times `every` seconds apart, and the furthest-back of them is what shows. The
   offset, in the part's own units, along the bore away from the muzzle. */
static float evhc_kick_curve(float t, float d, float back, float ret)
{
    if (t < 0.0f) return 0.0f;
    if (t < back) return back > 0.0f ? d * t / back : d;
    const float u = ret > 0.0f ? (t - back) / ret : 1.0f;
    if (u >= 1.0f) return 0.0f;
    return d * (1.0f - u) * (1.0f - u);
}
float evhc_recoil(const EvhcUnit* U, const EvhcPart& p, float now);

float evhc_lst_rest(const SimObject& o, const EvhcModel& V, int pi, int face);

/* A V2 ERECTOR RAM AT THE POSE'S LIFT (EVD_V2_RAM the cylinder, EVD_V2_ROD its rod and eye
   riding it): the point its eye is pinned to on the erector (a8..a10) turned with the
   erector about the erector's hinge, the cylinder turned about its own pin (a0..a2, axis
   a3..a5) onto that point, and the rod slid out along the ram by how much farther the point
   now is from the pin. The rod's matrix is its own slide; it rides the cylinder's turn. */
void evhc_ram_follow(const EvhcPart& p, const EvhcPart& er, float lift, bool rod,
                            float* L);
void evhc_v2_ram(const EvhcModel& V, const EvhcPart& p, const EvhcPose& P, float* L);

/* THE HARVESTER'S CLAWS AT PHASE u (0 lowered .. 1 raised; below 0, at rest), degrees.
   The lift runs over the first `share` of the phase (its part's a8), eased, so raising it
   lifts over the first part of the change and lowering it comes down over the last part.
   The lower jaw (its own a8) is shut over the last share of the phase: shutting under the
   claws once they are well up when raising, open before they come down when lowering. One
   phase gives both schedules, and a change turned back part way runs back through the
   same poses. */
static float evhc_ease01(float x)
{
    x = x < 0.0f ? 0.0f : x > 1.0f ? 1.0f : x;
    return x * x * (3.0f - 2.0f * x);
}
static float evhc_claw_lift(const EvhcPart& p, float u)
{
    if (u < 0.0f) return 0.0f;
    const float share = (p.a[8] > 0.0f && p.a[8] <= 1.0f) ? p.a[8] : 1.0f;
    return p.a[6] * evhc_ease01(u / share);
}
static float evhc_claw_jaw(const EvhcPart& p, float u)
{
    if (u < 0.0f) return 0.0f;
    const float share = (p.a[8] > 0.0f && p.a[8] <= 1.0f) ? p.a[8] : 1.0f;
    return p.a[6] * (1.0f - evhc_ease01((u - (1.0f - share)) / share));
}

void evhc_part_local(const EvhcModel& V, const EvhcPart& p, const EvhcPose& P,
                            const EvhcUnit* U, float* L);

/* The wheels/tyres and their children retain the terrain contact pose. Everything
   above them, including the collector and its rams/lights, rides the sprung chassis. */
static bool evhc_contact_part(const EvhcModel& V, int k)
{
    for (; k >= 0; k = V.part[k].parent) {
        const int kind = V.part[k].kind;
        if (kind == EVP_WHEEL || kind == EVP_BELT || kind == EVP_WFLIP) return true;
    }
    return false;
}

void evhc_pose_all(const EvhcModel& V, const EvhcPose& P, const EvhcUnit* U,
                          std::vector<float>& mats);
static const float* evhc_piece_pose(const EvhcModel& V, const std::vector<float>& mats, int piece)
{
    const int pi = piece >= 0 && piece < (int)V.partOf.size() ? V.partOf[piece] : -1;
    if (pi >= 0) return &mats[pi * 12];
    return mats.size() > V.part.size() * 12 ? &mats[V.part.size() * 12] : NULL;
}

void evhc_pose_of(const EvhcModel& V, const SimObject& o, const EvhcUnit* U,
                         EvhcPose& P);

void evhc_uv(const EvhcModel& V, const EvhcPart& p, int texIdx, const EvhcPose& P,
                    int* frame);

/* One piece of a model at a matrix, through draw_mesh with every argument the cartridge
   model would have been given. */
struct EvhcDraw {
    int mi, pass, house, wob;
    float x, z, lift, face;
    void run(int a, int b, const float* Mx) const
    {
        if (b <= a) return;
        draw_mesh(mi, x, z, face, pass, 0, 0.0f, house, 1.0f, lift, false, wob, -1.0f,
                  Mx, (size_t)a, (size_t)b);
    }
};

bool evhc_piece_shows(const EvhcModel& V, int pi, const EvhcPose& P);

/* THE STANDING VEHICLE, asked by draw_object_mesh after the authored model and before the
   cartridge's. True: this system has answered for the object in this pass. The riders on
   a hovercraft's deck are asked the same (their lift is the deck's). */
/* A SUBMARINE'S DIVE. Red Alert's submarine submerges as the engine cloaks it
   (TechnoClass::Cloak: 1 CLOAKING, 2 CLOAKED, 3 UNCLOAKING, its device's stage running to
   MAX_UNCLOAK_STAGE, 38): instead of fading as the 1996 sprite does, the model goes down
   through the sea, awash at a third of the way, at periscope depth at two thirds, fully under
   when cloaked, and comes back up the same way as it uncloaks (to fire, or hit). Cells under
   the sea; 0 for every model without the dive. A fully dived submarine that is not the
   player's is not drawn at all (visible: cloak_alpha); the player's own is drawn under, seen
   faintly through the water drawn over it. */
extern long g_evhcGhosts;                /* dived submarines drawn faint (the dump) */
float evhc_dive(const EvhcModel& V, const SimObject& o);

struct ActorDepthBox {float lo[3],hi[3];bool valid=false;};
struct ActorDepthSource {
    int pack=-1;const PackTri* data=NULL;size_t count=0;
    std::vector<ActorDepthBox> pieces;
};
extern std::map<int,ActorDepthSource> g_actorDepthSources;
extern unsigned long long g_actorDepthOffers,g_actorDepthRejected,g_actorDepthRefused;
bool actor_depth_outside(const EvhcModel& V,int model,const EvhcPose& P,
        const std::vector<float>& mats,const EvhcDraw& D);
struct ActorDepthWitness {
    bool previous;
    explicit ActorDepthWitness(bool rejected):previous(g_actorDepthWitness) {
        g_actorDepthWitness=previous||(rejected&&actor_depth_mode()==2);
    }
    ~ActorDepthWitness(){g_actorDepthWitness=previous;}
};
static void actor_depth_dump(){printf("ACTORUVCULL|offers=%llu|rejected=%llu|verified=%llu|bad=%llu\n",g_actorUvOffers,g_actorUvRejected,g_actorUvVerified,g_meshEarlyCullBad);printf("ACTORDEPTHCULL|mode=%d|offers=%llu|rejected=%llu|verified=%llu|bad=%llu|refused=%llu|sources=%zu|active=%d\n",actor_depth_mode(),g_actorDepthOffers,g_actorDepthRejected,g_actorDepthVerified,g_actorDepthBad,g_actorDepthRefused,g_actorDepthSources.size(),g_actorDepthWitness?1:0);}

/* Preserve the established per-object client-array scope
   across a vehicle's piece walk, as the building renderer already does. Each
   piece still supplies all arrays, and the caller's state is restored once. */
inline bool evhc_array_scope_enabled(){static const bool on=[](){const char* p=getenv("OPENCNC3D_EVHC_ARRAY_SCOPE");
#ifdef __APPLE__
return !p||strcmp(p,"0"); // Paired Mac benefit; Windows retains its faster original path.
#else
return p&&strcmp(p,"0");
#endif
}();return on;}
/* A SHIP'S HULL UNDER THE SEA IS NOT DRAWN. The sea is drawn first, as part of the ground,
   and every model after it, so the part of a hull below the surface (it sits down in the
   water by its draft, alt_lift's ship_ride) would be drawn over the water in full and the
   ship would look laid on top of it. Clip plane 0 cuts the model at the surface for as
   long as its draw lasts, in every pass, the sun's included, so the water shows where the
   hull goes under. Set while the pass's own view is on the modelview stack, so the plane is
   the world's. Not for the hovercraft, which rides on its cushion, nor for a deck rider,
   which stands above the deck, nor for a submarine, whose dive draws it under the sea. */
struct ShipWaterCut {
    bool on;
    ShipWaterCut(const SimObject& o) : on(false) {
        if (!ship_swell_on() || wobble_of(o) != WOBBLE_SHIP || o.ylift > 0.0f) return;
        if (!g_raModule && !strcmp(o.type, "LST")) return;
        if (g_raModule && !strcmp(o.type, "SS")) return;
        const double eq[4] = { 0.0, 1.0, 0.0, -(double)terrain_y(o.wx, o.wz) };
        glClipPlane(GL_CLIP_PLANE0, eq);
        glEnable(GL_CLIP_PLANE0);
        on = true;
    }
    ~ShipWaterCut() { if (on) glDisable(GL_CLIP_PLANE0); }
};

/* A SEE-THROUGH VEHICLE'S MARK IN THE NORMAL TARGET: one level under the vehicle class
   this pass writes (0.34 -> 86/255, 0.35 -> 88/255), which every band that reads the
   class still takes for a vehicle, so its pixels are lit as one. The one reader that
   tells it apart is the light pass's contact march, which steps over it as a blocker:
   its screen door would otherwise put a whole contact shadow wherever a single one of
   its pixels landed on the march, and the faintest steps of the fade darkened the
   ground as much as the solid tank. FX_FS_LIGHT_BODY names the two values again. */
struct EvhcGhostClass {
    GLint prog;
    float was;
    EvhcGhostClass(bool on) : prog(0), was(0.0f)
    {
        if (!on) return;
        glGetIntegerv(GL_CURRENT_PROGRAM, &prog);
        if (!prog) return;
        was = fx_vehicle_active(&g_fx) ? 0.34f : 0.35f;   /* as evhc_draw_normals sets it */
        fx_set1f((GLuint)prog, "uClass", fx_vehicle_active(&g_fx) ? 86.0f / 255.0f
                                                                  : 88.0f / 255.0f);
    }
    ~EvhcGhostClass() { if (prog) fx_set1f((GLuint)prog, "uClass", was); }
};

bool evhc_draw_object(const SimObject& o, int pass);

/* THE PLAYER'S OWN SUBMARINE FULLY UNDER, seen faintly through the sea: the sea drawn over
   it hides it (it writes depth), so it is drawn again once the world is down, its colour
   blended faintly in the sea's blue over the water, whatever the depths. Another house's is not drawn at all
   (visible). Enhanced only, as the models are. Called in the frame's fading micro-pass
   (blend on, depth test on, depth write off), and leaves that state as it found it. */
/* glBlendColor is GL_VERSION_1_2 (ARB_imaging, EXT_blend_color before it): the mingw GL/gl.h
   the Windows build compiles against is frozen at 1.1 and declares neither it nor the
   constant-alpha factors, so it is looked up at run time, once; a driver without it draws
   no faint submarine (the sea hides it, as before) and says so. */
#ifndef GL_CONSTANT_ALPHA
#define GL_CONSTANT_ALPHA 0x8003
#endif
#ifndef GL_ONE_MINUS_CONSTANT_ALPHA
#define GL_ONE_MINUS_CONSTANT_ALPHA 0x8004
#endif
typedef void (APIENTRY *EVHCPFNBLENDCOLOR)(GLfloat, GLfloat, GLfloat, GLfloat);
EVHCPFNBLENDCOLOR evhc_glBlendColor(void);
void evhc_draw_dived_ghosts(void);

/* ================================================================================
 * THE RIGS. The refinery's dock and the MCV's deploy are the cartridge's own clips on a
 * model of their own, drawn at the building's anchor; each carries the cartridge vehicle
 * inside it. Under the rule the remastered vehicle is drawn there instead, each piece
 * moved by the rig part that moves the same thing, and only the rest of the rig (the
 * Construction Yard rising round the MCV) is drawn from the cartridge.
 * ============================================================================== */
int procrig_for(const SimObject& o, float* animT);
int mcvrig_for(const SimObject& o, float* animT);
int draw_facing(const SimObject& o);

bool evhc_dock_draw(const SimObject& o, int pass);

bool evhc_deploy_draw(const SimObject& o, int pass, int rig, float rigT);

/* ================================================================================
 * THE DEATH. The vanish sweep in refresh_objects decides a unit died (a newborn explosion
 * on the cell it left); under the rule, for a type with a model, this system takes the
 * death instead of the old unit shatter: the wreck's pieces start where the intact pieces
 * stood (turned as they were, a turret at its aim), with the unit's own motion.
 *
 * A VEHICLE is thrown apart at once: outward from its centre and up, spinning.
 * AN AIRCRAFT falls whole from where it flew, keeping its forward speed and turning (a
 * helicopter spins down), under the engine's own debris gravity, until any piece touches
 * the ground; there it breaks, the pieces thrown from the impact with the craft's speed,
 * with fire and smoke where it came down and a jolt.
 * Then, as the remastered buildings' wreck: they settle on the terrain, lie a few seconds,
 * sink as they fade, and are gone.
 * ============================================================================== */
struct EvhcDeathIn {
    char  type[16];
    int   kind, id, house, face;
    float ex, ez, vx, vz, lift;
};

static bool evhc_claims_death(const char* type, int kind)
{
    if (!evhc_kind(kind)) return false;
    if (!evhc_rule_now()) return false;
    const int m = evhc_model_of(type);
    return m >= 0 && g_evhc[m].m.nset == 2;
}

/* The world rotation (quaternion w, x, y, z) of a yaw by draw_mesh's facing. */
static void ev_q_yaw(float ang, float* q)
{
    q[0] = cosf(ang * 0.5f); q[1] = 0.0f; q[2] = sinf(ang * 0.5f); q[3] = 0.0f;
}
void ev_q_mul(const float* a, const float* b, float* o);
void ev_q_of(const float* M, float* q);

void evhc_blast(const EvhcModel& V, size_t i, unsigned h1, unsigned h2, float* up,
                       float* out, float* spin);

void evhc_note_death(const EvhcDeathIn& d, int key, int frame);

/* Whether a death of this type is this system's, asked by the sweep before it looks for
   the explosion (an aircraft's is placed off its ground point). */
static bool evhc_claims_type(const char* type)
{
    return evhc_claims_death(type, K_AIRCRAFT) || evhc_claims_death(type, K_UNIT)
        || evhc_claims_death(type, K_VESSEL);
}

/* The debris gravity the engine's own chunks fall with (EFX_CHUNK_YACC over EFX_U, per
   tick squared), in cells a second squared, so a falling craft keeps pace with the
   cartridge's own chunks thrown out beside it. */
static const float EVHC_FALL_G = 2.0f / 256.0f * 225.0f;

void evhc_impact(EvhcWreck& E, const EvhcModel& V, int frame, long long key);

void evhc_body_pose(const EbldBody& B, const EbldPiece& P, bool sinking, float sink,
                           float* Mx, float* p);
void evhc_sink(const EvhcWreck& E, const EvhcModel& V, float now, float* e, float* sink);
static bool evhc_wreck_shown(const EvhcWreck& E)
{
    if (!g_vShowUnits) return false;
    return g_objShroud ? shroud_vis_at(E.wx, E.wz) > 0.0f
                       : !shroud_cell_hidden((int)E.wx, (int)E.wz);
}

/* The wrecks, drawn from the same sites as the remastered buildings' pieces, in the same
   state: one-sided, the broken faces (caps and linings) pushed back in depth so a surface
   they touch always wins (ebld_gl_begin). */
void evhc_draw_flights(int pass);
void evhc_draw_ssml_flights(int pass);
void evhc_draw_wrecks(int pass, bool fading);

void evhc_draw_glow(void);

/* ================================================================================
 * THE NORMAL TARGET. The light pass is given each pixel's normal by whatever drew there
 * (fx_draw_terrain_normals); a pixel nothing drew takes the plane of its own facet, rebuilt
 * from the depth buffer, which is how a remastered vehicle was lit until now: every facet
 * edge of a round hull showed as a band. Here every piece the colour picture drew solid,
 * posed by the same matrices (the facing, the lean, the turret, the wheels and tracks,
 * the rotors, the doors, ramps, ducts and the launcher, the recoil, the dock and deploy
 * rigs, each wreck piece's own body), is drawn again with its corners' smooth normals.
 * The walk is the colour picture's own: the same objects, the same checks, in the
 * opaque and cut-out passes; translucent pieces (the blur discs) and a fading wreck write
 * no depth and so no normal.
 *
 * THE CLASS IS AN AUTHORED HULL'S, 0.35 (model3d_mod.h), not the remastered buildings'
 * 0.38. The light pass treats the two alike (the object band: the normal used for the
 * shadow map's offset, the back-face term, the contact march, the relight and the
 * occlusion's hemisphere, which takes the object weight), but 0.38 is also how the F5
 * panel's STRUCTURES group knows a structure, and a vehicle is not one. A self-lit
 * surface (none of the vehicles has one today) uses 0.22 while vehicle tuning is
 * active. Vehicle normals then use 0.34, apart from authored building normals.
 * At neutral the original 0.35/0.15 classes remain byte-identical.
 *
 * Drawn against the scene's own depth by the program the remastered buildings use
 * (ebld_nrm_prog). Tier 2 only: Enhanced does not exist on the Win98 build.
 * ============================================================================== */
#define EVHC_NORMAL_CLASS 0.35f
extern bool g_evhcNrmOn;                  /* --noevhcnormals clears it */
int  dosmake_strip_for(const SimObject& o);
void evhc_mark_lit_lenses(void);
void evhc_draw_normals(void);

extern const char* EVHC_SPEC_FS;
extern GLuint g_evhcSpecProg;
extern bool g_evhcSpecTried;
GLuint evhc_spec_prog(void);

bool evhc_spec_want(void);

void evhc_draw_spec(void);

/* ================================================================================
 * THE LAMPS. Every headlight, tail light, marker and beacon a vehicle's export names
 * (version 2's light table, lights.json) is a real light under Enhanced: a cone handed to
 * the light pass (FxSpot, fx_post.h), lighting the ground, the units and the buildings in
 * front of it as the remaster lab lights them, and its lens a small glowing disc.
 *
 * WHERE: each lamp rides its piece, so it is posed by that piece's matrix (a turret's
 * searchlight turns with the turret, a lamp on a door with the door), then by the hull's
 * facing, the lean, the model scale and the anchor with an aircraft's lift, exactly as
 * draw_mesh places the piece's corners.
 *
 * WHICH: every lamp of every remastered vehicle the player can see, out while the vehicle
 * is in limbo, below half its strength (the 1995 game's own "damaged" line; the lab puts
 * its lamps out on the damaged model) or wrecked. Rear, marker, navigation and beacon
 * lamps never cast shadows; a headlight may (vlight_shadows).
 *
 * THE BUDGET: FX_MAX_SPOTS slots. The lamps whose cone reaches into the view are ranked by
 * strength and reach over their distance from the middle of the view; the best take the
 * slots, a few kept back for lamps fading out, and a lamp in view that gains or loses a
 * slot fades in or out over EVHC_LAMP_FADE seconds of the engine's clock rather than
 * popping (the engine clock, so two runs of one script are one picture). A lamp coming
 * into view, from past the picture's edge, comes in at the weight its rank gives it.
 *
 * --novehiclelights is the A/B (evhclamps 0|1 in a script); the F5 panel's vlight dials
 * scale it. Classic never reaches it.
 * ============================================================================== */
extern bool  g_evhcLampsOn;                 /* --novehiclelights clears it */
static const float EVHC_LAMP_GAIN = 2.5f;         /* the lab's gain */
static const float EVHC_LAMP_FADE = 0.35f;        /* seconds in or out */
static const int   EVHC_LAMP_SPARE = 8;           /* slots kept for lamps fading out */
struct EvhcLamp {
    long long key;                                /* unit key * 64 + its light */
    int   model, light;
    float p[3], d[3], n[3];                       /* world: the lens, the beam, the lens's facing */
    float col[3], cosI, cosO, range, score, lensR, opacity;
    bool  shadows, view;
    int   obj;                                    /* its vehicle in g_objects */
    float cw[3];                                  /* each channel's cloak share (cloak_light_share) */
    bool  cloaking;                               /* below 1 in any channel */
};
extern std::vector<EvhcLamp> g_evhcLamp;          /* this frame's lamps, posed */
extern std::map<long long, float> g_evhcLampW;    /* each lamp's slot weight, 0..1 */
extern float g_evhcLampClock;
extern int   g_evhcLampLit, g_evhcLampShadowed, g_evhcLampGlows;

void evhc_lamp_world(const SimObject& o, const float* M, const float* v, bool point,
                            float* out);

bool evhc_msam_launch(const EfxFire& fire, float out[3]);

/* ================================================================================
 * RED ALERT'S V2 ROCKET LEAVING THE RAIL. The tick the engine says the rail is empty, the
 * rocket's nose is found where the pose has it (the launch section at its firing lift),
 * OpenCNC3D's cannon flash and the SAM's launch smoke go off there along the rocket's line,
 * and the engine's own V2 projectile, which the engine launches from the lorry's middle on
 * the ground, is drawn from the nose instead and eased onto its own path over its first
 * ticks (evhc_v2_bullet_from, asked by the projectile's card). Nothing here changes when or
 * where the engine fires: the shot is the engine's, its flight the engine's after the ease.
 * ============================================================================== */
struct EvhcLaunch {
    int   key, frame, bullet, face;
    float tip[3], dir[3];
    bool  seen;                                 /* the projectile's own point at first sight */
    float first[3];
};
extern std::vector<EvhcLaunch> g_evhcLaunch;
extern std::map<int, int> g_evhcLaunches;       /* launches per unit key, for the dump */
extern std::vector<std::pair<int, int> > g_evhcV2Fires;   /* this dump's V2 shots: key, bullet */
extern void (*g_evhcFirePrev)(const EfxFire& f);
static const int EVHC_LAUNCH_EASE = 8;          /* ticks the projectile is eased over */

/* The engine's shots, read for the V2's: which bullet each launched (EFX|FIRE), handed on
   to whoever else listens. */
static void evhc_on_fire(const EfxFire& f)
{
    if (g_raModule && f.kind == 28 && !strcmp(f.type, "V2RL") && f.bullet >= 0)
        g_evhcV2Fires.push_back(std::make_pair((int)K_UNIT * 1000000 + f.id, f.bullet));
    if (g_evhcFirePrev) g_evhcFirePrev(f);
}
static void evhc_fire_hook(void)
{
    if (g_efxOnFire == evhc_on_fire) return;
    g_evhcFirePrev = g_efxOnFire;
    g_efxOnFire = evhc_on_fire;
}

static float evhc_v2_lift_of(const EvhcModel& V)
{
    for (size_t k = 0; k < V.part.size(); k++)
        if (V.part[k].kind == EVP_HINGE && V.part[k].driver == EVD_V2_ERECTOR) return V.part[k].a[6];
    return 0.0f;
}
static int evhc_v2_launches_of(int key)
{
    std::map<int, int>::const_iterator it = g_evhcLaunches.find(key);
    return it == g_evhcLaunches.end() ? 0 : it->second;
}

/* THE V2'S ROCKET AT REST, ITS LINE: the rocket part, its nose and the way it points (pack
   frame), and its length (pack units). The axis runs from the middle of its tail's corners
   to the middle of its nose's (the last eighth of its length at each end), so the fins,
   which stand off the line, do not tilt it; the nose is the farthest point along it. */
static int evhc_v2_rocket_part(const EvhcModel& V)
{
    for (size_t k = 0; k < V.part.size(); k++)
        if (V.part[k].kind == EVP_HINGE && V.part[k].driver == EVD_V2_ROCKET) return (int)k;
    return -1;
}
bool evhc_v2_rocket_line(const EvhcModel& V, int rp, float* n0, float* a0, float* len);

/* THE V2'S ROCKET IN FLIGHT, one record per rocket from its launch until a little after
   its projectile has gone: the model it is the rocket of, the house it is painted for, the
   nose and line it left the rail on, and the engine's projectile as each tick has it. */
struct EvhcFlight {
    int   bullet, key, model, house, frame;
    float tip[3], dir0[3];                      /* the nose and line on the rail at launch */
    float n0[3], a0[3], len;                    /* the rocket's nose, line and length at rest */
    bool  seen;
    float first[3];                             /* the projectile's own point at first sight */
    float prev[2], cur[2], alt;                 /* its ground point the last two ticks, height */
    float step;                                 /* the longest step it has made in a tick */
    int   curTick, ended;
    bool  target;
    float tx, tz;                               /* where its fuse goes off */
    bool  drawn;
    float nose[3], dir[3], pitchMax, pitchMin;
    int   drawnN;
};
extern std::vector<EvhcFlight> g_evhcFlight;
extern int g_evhcV2Cards, g_evhcV2StandDown;
static const float EVHC_V2_ARC = 1.6f;           /* the flight's highest bulge, cells */

bool evhc_v2_bullet_from(int bullet, float* c);

void evhc_v2_arc(const EvhcFlight& F, float hx, float hz, float* y, float* slope,
                        float* ux_, float* uz_);

void evhc_v2_flight_pose(const EvhcFlight& F, float alpha, float* nose, float* dir);

bool evhc_v2_trail_y(int bullet, float wx, float wz, float* y);

bool evhc_v2_flight_has(int bullet);

bool evhc_rocket_matrix(const float* a, const float* d, const float* anchor, float* Mx);

/* Dawn's two rail pieces ride their own engine projectiles. Honest John's
   ballistic height is measured above the line from the rail to impact. */
struct EvhcSsmlFlight {
    int model, part, house, type, launchTick, lastLive;
    bool arc;
    float launchNose[3], launchDir[3], offset[3], impactY;
    float previous[3], current[3], direction[3];
};
extern std::map<int, EvhcSsmlFlight> g_evhcSSML;
extern int g_evhcSSMLTick;
static const int SSML_RAIL_BLEND = 4;

/* UNDER N64 the launcher is this same model, whole and still (world_mesh_for), and its
   rockets are the ones on its rails as well: there a small cartridge missile flew off while
   both rounds stayed where they were. */
static bool evhc_ssml_stands_in(void)
{
    return g_evhcOn && !g_fx.enabled && !g_fx.dos_classic && !g_raModule;
}
static bool evhc_ssml_rule_now(void) { return evhc_rule_now() || evhc_ssml_stands_in(); }

int evhc_ssml_still_parts(const EvhcModel& V, int ammo, size_t out[][2], int max);

const EvhcPart* evhc_ssml_part(const EvhcSsmlFlight& flight);

void evhc_ssml_pose(const EvhcSsmlFlight& flight, float alpha, float* nose, float* axis);

void evhc_ssml_tail_fx(const EvhcSsmlFlight& flight, const EvhcPart& part, int id, int frame);

static bool evhc_ssml_replaces_bullet(const EfxBullet& b)
{
    const auto it = g_evhcSSML.find(b.id);
    if (it == g_evhcSSML.end()) return false;
    const EvhcSsmlFlight& f = it->second;
    return b.type == f.type && f.lastLive == g_evhcSSMLTick && evhc_ssml_part(f)
           && evhc_resident(g_evhc[f.model], false);
}

static bool evhc_ssml_replaces_smoke(const EfxAnim& an)
{
    if (!g_efxEnhOn || an.ssmlBullet < 0) return false;
    const auto it = g_evhcSSML.find(an.ssmlBullet);
    return it != g_evhcSSML.end() && evhc_ssml_part(it->second);
}

bool evhc_lamp_in_view(const float* p, const float* d, float range);

void evhc_gather_lamps(void);

/* THE LENS'S GLOW, the lab's: a soft round disc over the lens, facing the way the lens
   faces, added in the lamp's colour; in the colour picture only, after everything
   translucent, depth tested and not written. Every lamp of a vehicle in view glows,
   whether or not its light won a slot. The lab's disc is 1.8 times the lens's radius,
   which is a pixel at the game's closest zoom; here it is EVHC_GLOW_SIZE times that, so a
   lens reads as lit at the distance the game is played from (ours, not the lab's). */
static const float EVHC_GLOW_SIZE = 3.0f;
extern GLuint g_evhcGlowTex;
GLuint evhc_glow_tex(void);
void evhc_draw_lamp_glows(void);

void evhc_lamp_dump(void);

void evhc_reset(void);

int evhc_smooth_corners(const EvhcModel& V);

void evhc_dump(void);
#endif
