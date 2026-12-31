/* ====================================================================================
 *  RALLY: THE EYES OF THE RACE MODE
 *
 *  Rally is a kart race on a course map with the game's own vehicles: laps of a
 *  circuit, or one run of a point-to-point course. The brain's Rally module owns the
 *  race: the vehicle physics, crates and items, damage and respawn, the AI drivers and
 *  the finishing order. It reports all of it once per engine tick through the plain-C
 *  contract in rally_abi.h, and this file is the other half of that contract. It
 *
 *    - resolves the brain's Rally exports and arms a match with its laps,
 *    - reads the race state once per engine tick and keeps the previous copy, so every
 *      racer is drawn between the two at the frame's own fraction of the real tick,
 *    - sends the local player's controls (keyboard and mouse) as lockstep events,
 *    - draws the local player's own racer where the controls it has already sent will
 *      put it (rly_predict_frame), so the race answers the keys at once in a network
 *      match whose orders execute several ticks after they are given,
 *    - follows the player's vehicle with the camera,
 *    - draws each racer at the brain's position, height, pitch, roll and heading,
 *    - draws the race's HUD in the game's own pixel style (the lap, the results and the
 *      deciding player's RACE AGAIN or END), the hazards the brain simulates itself, the
 *      start and finish lines, and the crosshair,
 *    - and gives headless scripts their verbs (rallyauto, rallykeys, rallystate...).
 *
 *  Included once by cnc_eyes.cpp, just before draw_frame. The hooks that reach back into
 *  code compiled above this file (the heading, lift and lean every vehicle draw path asks
 *  for) are forward-declared beside SimObject, and every one of them answers at its first
 *  test outside a Rally match, so a game that is not a Rally draws what it always drew.
 * ==================================================================================== */
#ifndef OPENCNC3D_RALLY_MOD_H
#define OPENCNC3D_RALLY_MOD_H

#include "rally_abi.h"

/* ---- the brain's exports -------------------------------------------------------------
   Resolved beside every other brain function. A Rally match with any one of them missing
   refuses to start (rly_arm) rather than half-running. */
struct RlyApi {
    int (*enable)(int, int);
    int (*get_state)(uint64_t, RallyState*);
    int (*get_course)(RallyCoursePoint*, int);
    int (*get_roster)(int32_t*, int);
    int (*pick)(uint64_t, int);
    int (*input)(uint64_t, uint32_t, int32_t, int32_t);
    int (*autopilot)(uint64_t, int);
    uint32_t (*hash)(void);
    int (*configure)(int);              /* ABI 2: the laps of the next race */
    int (*choose)(uint64_t, int);       /* ABI 2: RACE AGAIN or END on the results */
    /* ABI 2: where this machine's racer will be once its sent controls have executed.
       Optional: without it the racer is drawn as executed, which is what ABI 1 did. */
    int (*predict)(uint64_t, const RallyPredictStep*, int, RallyRacer*);
    int (*debug)(int, int, int, int);   /* test hooks; optional, never needed to race */
};
extern RlyApi g_rlyApi;

void rly_resolve(void* hnd);

const char* rly_missing_export(void);

/* The id the eyes passes to CNC_Advance_Instance for this machine's player. */
static const uint64_t RLY_PLAYER = 0;

/* ---- what the eyes knows about the vehicles ---------------------------------------
   Indexed by the engine's UnitType. The name is the game's own. top, turn and grip
   mirror the brain's kart table (cells a second x100, degrees a second, grip x100) and
   strength is the vehicle's engine strength, which is a racer's health; the chooser's
   three bars are worked out from them (rly_bars). Nothing that decides the race reads
   this table. */
struct RlyVehicle { const char* code; const char* name; int top, turn, grip, strength; };
extern const RlyVehicle RLY_VEHICLES[18];
static const int RLY_VEHICLE_COUNT = (int)(sizeof RLY_VEHICLES / sizeof RLY_VEHICLES[0]);

void rly_bars(const RlyVehicle& v, int out[3]);

static const RlyVehicle* rly_vehicle(int unitType)
{
    return (unitType >= 0 && unitType < RLY_VEHICLE_COUNT) ? &RLY_VEHICLES[unitType] : NULL;
}

static const char* const RLY_ITEM_NAME[RALLY_ITEM_COUNT] = {
    "", "NITRO", "TRIPLE NITRO", "MINE", "ROCKET", "HOMING MISSILE", "ION CANNON",
    "ARMOUR", "CLOAK", "REPAIR"
};

/* ---- the match ------------------------------------------------------------------- */
struct RlySeat { bool known; char name[16]; char tag[16]; float r, g, b; };
struct RlySmoke { float x, y, z; int frame; };
struct RlyPose { float x, z, h, yaw, tur, pitch, roll, vx, vz; };

/* ONE SENT CONTROL: what this machine asked for and the engine frame it executes on.
   stamp is -1 while the order waits in the brain's queue for the network to take it
   (rly_on_drain gives it its frame then); in a skirmish the next tick runs it, so it is
   known at once. */
struct RlyCtl { uint32_t bits; int32_t ax, ay; int stamp; };

/* WHAT THE LAST DRAWN FRAME PREDICTED, kept to measure the correction when the next
   executed tick arrives: the base it started from, the frame it predicted, the steps it
   assumed for every frame in between, and the racer it got. */
struct RlyPredCache {
    bool valid;
    int base, hor;                              /* executed-through + 1, and the last frame */
    int unitId;
    RallyPredictStep steps[RALLY_PREDICT_MAX];  /* frames base .. hor */
    RallyRacer at;                              /* the racer at the end of frame hor */
};

struct RlyMatch {
    bool armed;              /* the brain accepted Enable(1) for this mission */
    bool live;               /* a state has arrived and its phase is not OFF */
    int  frame;              /* engine frame `cur` was read on */
    bool havePrev;
    RallyState prev, cur;
    /* this frame's fraction of the way from prev to cur, from the live loop's clock */
    bool clockSet;
    float clockAlpha;
    float alpha;
    float scriptAlpha;       /* rallyalpha: a scripted frame's fraction, -1 for the newest */
    Uint64 camCounter;       /* when the camera last stepped, to step the spring by time */
    bool camInit;
    float camX, camZ, camVX, camVZ;
    /* the course and roster, read once at race start, and the seats once they are dealt */
    bool infoRead;
    int seatsRead;
    int courseN;
    RallyCoursePoint course[RALLY_MAX_COURSE];
    int rosterN;
    int32_t roster[RALLY_MAX_ROSTER];
    RlySeat seat[RALLY_MAX_RACERS];
    /* the course's own [Rally] lines, read from the mission INI: the finish segment and the
       start grid, which the state does not carry */
    bool haveFinish;
    float finish[4];                  /* x1, z1, x2, z2 in cells */
    int gridN, gridFacing;
    float grid[RALLY_MAX_RACERS][2];  /* cells */
    /* input */
    bool sentAny;
    uint32_t sentBits;
    int32_t sentAx, sentAy;
    int sentFrame;
    uint32_t latched;                 /* fire and item presses not sent yet (rly_send) */
    bool aimValid;
    float aimX, aimZ;                 /* cells, the ground under the crosshair */
    bool scriptAim;
    int32_t scriptAx, scriptAy;       /* fine units, from rallyaim */
    /* ZERO-LAG DRIVING (rly_predict_frame). The controls this machine sent, oldest first,
       and the brain's own frame counter now: the dump's frame, plus the ticks advanced
       since the dump was read (rly_after_advance). */
    std::vector<RlyCtl> ctl;
    int brainFrame;
    int drainedFrame;                 /* brainFrame when the network last took the orders */
    bool predOff;                     /* OPENCNC3D_RALLY_PREDICT=0 or rallypredict off */
    bool predActive;                  /* this frame's local racer is the prediction */
    RlyPose predPose;                 /* what was drawn for it, correction included */
    RlyPose lastDrawn;                /* the local racer as the previous frame drew it */
    bool haveLastDrawn, lastWasPred;
    int lastLocalUnit;
    RlyPredCache cache;
    /* THE CORRECTION BEING BLENDED OUT: drawn = predicted + this, decaying to nothing in
       about 150 ms. Cells for the position, DirType units for the two headings. */
    float offX, offZ, offH, offYaw, offTur;
    Uint64 predCounter;               /* when the correction last decayed */
    float scriptDt;                   /* rallydrive: a scripted frame's length, seconds */
    /* the last frame's numbers, for rallydrive's log */
    int predN, predBase, predHor, predCorrections, predSnaps;
    float predSnapCells;              /* this frame's limit for a blended correction (rly_snap_cells) */
    float predLastErr;
    /* the chooser */
    int hover;
    int asked;                        /* the roster index this machine asked for, -1 none */
    /* the results */
    int raceSeen;                     /* race_number the chooser and results were set up for */
    int chose;                        /* RALLY_CHOICE_* this machine sent, NONE before */
    int resultsHover;                 /* 1 RACE AGAIN, 2 END, 0 neither */
    /* what the mission replaced, handed back at shutdown */
    bool sbSaved, sbBefore;
    bool gfxStuck;
    char fxpSavePath[512];            /* the F5 panel's preset, held back while forced */
    FxState fxForced;                 /* the settings as forced, to tell a player's change */
    bool camSaved;
    int camBefore;                    /* the camera mode the race replaced */
    bool versionBad;                  /* the brain's state is another layout: said once */
    /* art */
    bool iconsMade;
    GLuint iconTex[RALLY_ITEM_COUNT];
    GLuint crossTex, flagTex;
    GLuint cameoTex[RALLY_MAX_ROSTER];
    signed char cameoState[RALLY_MAX_ROSTER];   /* 0 not made, 1 made, -1 no art */
    std::vector<RlySmoke> smoke;
    std::map<std::string, float> halfHeight;
};
extern RlyMatch g_rly;

/* What the draw hooks above this file read: one entry per racer placed this frame. */
struct RlyDrawn {
    int id;
    float face, tface;       /* DirType, fractional */
    float height;            /* above the ground, cells: what alt_lift answers for it */
    float lift;              /* along the drawn up axis, cells: the pack path's ylift */
    float rise;              /* added to the anchor's ground height, cells */
    float lx, ly, lz;        /* lift and rise as one world vector, for the authored model */
    float cx, cz;            /* the anchor the draw stands the model on */
    float ax, az;            /* the lean about world X then world Z */
    bool ghost;              /* the player's own cloaked racer, drawn see-through */
};
extern RlyDrawn g_rlyDrawn[RALLY_MAX_RACERS];
extern bool g_rlyPlacing;   /* the lean of the ground itself is being asked */

static bool rly_live(void) { return g_rly.armed && g_rly.live; }
static bool rly_owns_input(void) { return rly_live() && !g_gameOver.valid; }
static int rly_phase(void) { return rly_live() ? g_rly.cur.phase : RALLY_PHASE_OFF; }
static const RallyRacer* rly_local(void)
{
    if (!rly_live()) return NULL;
    const int l = g_rly.cur.local;
    return (l >= 0 && l < g_rly.cur.racer_count && l < RALLY_MAX_RACERS) ? &g_rly.cur.racer[l] : NULL;
}
static int rly_tps(void)
{
    const int t = rly_live() ? g_rly.cur.ticks_per_second : 0;
    return t > 0 ? t : (int)(SPEED_HZ_TABLE[game_speed_setting()] + 0.5);
}

/* ---- the hooks the draw paths above call ------------------------------------------ */
static const RlyDrawn* rly_drawn_of(const SimObject& o)
{
    if (o.kind != K_UNIT) return NULL;
    for (int i = 0; i < g_rlyDraw; i++)
        if (g_rlyDrawn[i].id == o.id) return &g_rlyDrawn[i];
    return NULL;
}
static bool rly_heading(const SimObject& o, bool secondary, float* out)
{
    const RlyDrawn* d = rly_drawn_of(o);
    if (!d) return false;
    *out = secondary ? d->tface : d->face;
    return true;
}
/* alt_lift's answer: the racer's height above the ground, which is what everything that
   anchors to a vehicle (its muzzle flashes, its health bar) wants to know. */
static bool rly_lift(const SimObject& o, float* out)
{
    const RlyDrawn* d = rly_drawn_of(o);
    if (!d) return false;
    *out = d->height;
    return true;
}
static bool rly_lift_world(const SimObject& o, float* dx, float* dy, float* dz)
{
    const RlyDrawn* d = rly_drawn_of(o);
    if (!d) return false;
    *dx = d->lx; *dy = d->ly; *dz = d->lz;
    return true;
}
static bool rly_defer_opaque(const SimObject& o)
{
    const RlyDrawn* d = rly_drawn_of(o);
    return d && d->ghost;
}

/* ---- arming and the mission's start and end --------------------------------------- */

/* The mission's INI, where the course's [Rally] lines live. */
static bool rly_ini_path(const GameOpts* o, char* path, size_t n)
{
    if (!o || !o->scen || !*o->scen) return false;
    snprintf(path, n, "%s%s%s.INI", o->dir ? o->dir : "",
             (o->dir && *o->dir && o->dir[strlen(o->dir) - 1] != '/') ? "/" : "", o->scen);
    return true;
}

/* The race's own state, for the network's desync alarm (net_hash_world): race-only
   state such as a held item or a racer's speed between cells moves no engine object,
   so the object dump alone would not notice two peers disagreeing about it. */
static bool rly_net_hash(unsigned* out)
{
    if (!g_rly.armed || !g_rlyApi.hash) return false;
    *out = (unsigned)g_rlyApi.hash();
    return true;
}

bool rly_arm(const GameOpts* o, bool skirmish);

void rly_read_ini(const GameOpts* o);

void rly_boot(const GameOpts* o);

void rly_release_art(void);

void rly_shutdown(void);

void rly_read_info(void);

void rly_read_seats(void);

/* ---- what this machine sent, and the frame each executes on ------------------------ */

/* After every engine advance (brain_advance): the brain's frame counter moved by one, and
   the next dump will say so; until it is read, this keeps count. */
static void rly_after_advance(void)
{
    if (g_rly.armed) g_rly.brainFrame++;
}

/* THE NETWORK TOOK THIS MACHINE'S QUEUED ORDERS (net_drain_cb) and stamped every one of
   them frame_delay frames past the brain's frame now: the frame it runs on at every peer.
   A control sent since the last drain is among them. */
static void rly_on_drain(int frame_delay)
{
    if (!g_rly.armed) return;
    const int stamp = g_rly.brainFrame + frame_delay;
    for (size_t i = 0; i < g_rly.ctl.size(); i++)
        if (g_rly.ctl[i].stamp < 0) g_rly.ctl[i].stamp = stamp;
    g_rly.drainedFrame = g_rly.brainFrame;
}

/* How far ahead the network stamps this machine's orders: the room's agreed lookahead in a
   match, none in a skirmish, whose orders run on the next tick. */
static int rly_ahead(void)
{
    return nm_active() ? nm_ahead() : 0;
}

static void rly_trim_controls(int executedThrough);

/* The live loop's clock: how far this frame sits between the last two engine ticks, from
   the period those ticks really have at this match's speed. A scripted frame never sets
   it and is drawn at the newest state. */
static void rly_frame_clock(bool advancing, double a)
{
    if (!g_rly.armed) return;
    if (a < 0.0) a = 0.0;
    if (a > 1.0) a = 1.0;
    g_rly.clockSet = true;
    g_rly.clockAlpha = advancing ? (float)a : 1.0f;
}

/* ---- one racer between two ticks -------------------------------------------------- */

static float rly_angle_mix(int32_t from, int32_t to, float t)
{
    const int32_t d = (int32_t)((uint32_t)(to - from + 32768) & 65535u) - 32768;
    return (float)from + (float)d * t;
}

RlyPose rly_mix_racers(const RallyRacer* p, const RallyRacer& c, float t);

/* A racer as the engine has executed it, between its last two ticks. */
static RlyPose rly_pose_executed(int i)
{
    const RallyRacer& c = g_rly.cur.racer[i];
    const RallyRacer* p = (g_rly.havePrev && i < g_rly.prev.racer_count) ? &g_rly.prev.racer[i] : NULL;
    return rly_mix_racers(p, c, g_rly.alpha);
}

/* Every racer as it is drawn: the local player's own from the prediction (rly_predict_frame),
   every other as executed. */
static RlyPose rly_pose(int i)
{
    if (g_rly.predActive && i == g_rly.cur.local) return g_rly.predPose;
    return rly_pose_executed(i);
}

/* ---- zero-lag driving ----------------------------------------------------------------
 *
 * WHY THE LOCAL RACER IS PREDICTED. A network match executes every order a fixed number of
 * ticks after it is given (the room's lookahead, three to twelve turns), so the same frame
 * on every peer runs the same orders; that is the whole of lockstep. Drawn as executed, a
 * racer therefore answers its own steering three to twelve ticks late, 170 to 660 ms at
 * the race's tick rate, which no racing game asks of a player. The order wire and the
 * simulation stay exactly as they are. What changes is only where this machine DRAWS its
 * own racer: where the brain's own driving physics (OpenCNC3D_Rally_Predict, pure, drawing
 * no random number) says the controls this machine has already sent will put it, one step
 * per engine tick from the newest executed tick up to the frame the next sent control
 * would run on. A key pressed now is sent now and is part of that, so the race answers on
 * the next drawn frame. Everybody else's racer is drawn as executed.
 *
 * THE PREDICTION LEAVES OUT WHAT OTHER MACHINES DECIDE (a ram, a hit, an item), so now and
 * then an executed tick disagrees with what was drawn. The difference is measured where the
 * two can be compared exactly, at the frame the previous drawing predicted (RlyPredCache),
 * and drawn away over about 150 ms rather than snapped; one larger than the racer could
 * have driven in the ticks it is drawn ahead (rly_snap_cells) is snapped, because sliding a
 * racer across the track is worse than a cut, and a respawn or a rescue is a cut anyway.
 * When the prediction stops (the racer spun out, flipped or died, or the race ended) the
 * racer goes back to the executed state through the same blend. */
static const float RLY_BLEND_SECONDS = 0.05f;   /* time constant: 95% gone after 150 ms */
static const float RLY_SNAP_CELLS = 3.0f;       /* the least a correction may be before it snaps */
static const float RLY_SNAP_DIR = 64.0f;        /* a quarter turn, in DirType units */

/* HOW FAR A CORRECTION MAY BE AND STILL BE BLENDED. The drawn racer runs as many ticks
   ahead of the executed one as the prediction has steps, so whenever the prediction stops
   or guesses wrong (the finish, a spin, a flip, a hit) the two can be that many ticks of
   driving apart: 1.4 cells at the shortest lookahead and nearly 5 at the longest, measured.
   A fixed limit turned every such moment at a long lookahead into a jump back of several
   cells. The limit is that distance at the fastest the racer can go (half as fast again
   as its top speed, for a boost) plus a cell, and never less than RLY_SNAP_CELLS; anything
   beyond it is not driving (a rescue or a respawn is caught as a cut before it gets here)
   and is snapped. */
static float rly_snap_cells(const RallyRacer& me, int steps)
{
    const int32_t sp = me.speed < 0 ? -me.speed : me.speed;
    const float fastest = (float)(sp > me.top_speed ? sp : me.top_speed) * 1.5f / RALLY_FINE_PER_CELL;
    const float reach = (float)(steps + 1) * fastest + 1.0f;
    return reach > RLY_SNAP_CELLS ? reach : RLY_SNAP_CELLS;
}

static float rly_dir_diff(float a, float b)
{
    float d = fmodf(a - b + 128.0f, 256.0f);
    if (d < 0.0f) d += 256.0f;
    return d - 128.0f;
}

/* The engine frame a control sent now would run on: the next drain's stamp in a match (or
   the one after, when this tick's orders have already been drained and the turn is still
   waiting), the next tick in a skirmish. */
static int rly_pending_stamp(void)
{
    if (!nm_active()) return g_rly.brainFrame;
    const int next = g_rly.drainedFrame == g_rly.brainFrame ? g_rly.brainFrame + 1 : g_rly.brainFrame;
    return next + rly_ahead();
}

void rly_step_at(int f, int pending, const RallyRacer& me, RallyPredictStep* out);

/* Forget the controls that can no longer matter: everything older than the newest one
   already executed, which is the control the brain holds now. */
static void rly_trim_controls(int executedThrough)
{
    int keep = -1;
    for (int i = 0; i < (int)g_rly.ctl.size(); i++)
        if (g_rly.ctl[i].stamp >= 0 && g_rly.ctl[i].stamp <= executedThrough) keep = i;
    if (keep > 0) g_rly.ctl.erase(g_rly.ctl.begin(), g_rly.ctl.begin() + keep);
    if (g_rly.ctl.size() > 256) g_rly.ctl.erase(g_rly.ctl.begin(), g_rly.ctl.end() - 256);
}

static bool rly_predict_n(const RallyPredictStep* steps, int n, const RallyRacer& me, RallyRacer* out)
{
    if (n <= 0) { *out = me; return true; }
    if (n > RALLY_PREDICT_MAX) n = RALLY_PREDICT_MAX;
    return g_rlyApi.predict(RLY_PLAYER, steps, n, out) == 1;
}

void rly_take_correction(float ex, float ez, float eh, float eyaw, float etur);

void rly_predict_frame(float dt);

void rly_cache_after_send(void);

float rly_half_height(const SimObject& o);

/* 3x3 rotations in the draw's own conventions (draw_mesh, m3_matrix): Ry turns by the
   facing angle, Rx and Rz are the lean about world X and world Z. */
static void rly_mul3(const float a[3][3], const float b[3][3], float o[3][3])
{
    for (int r = 0; r < 3; r++)
        for (int c = 0; c < 3; c++)
            o[r][c] = a[r][0] * b[0][c] + a[r][1] * b[1][c] + a[r][2] * b[2][c];
}
static void rly_rx(float t, float m[3][3])
{
    const float c = cosf(t), s = sinf(t);
    const float v[3][3] = { { 1, 0, 0 }, { 0, c, -s }, { 0, s, c } };
    memcpy(m, v, sizeof v);
}
static void rly_ry(float t, float m[3][3])
{
    const float c = cosf(t), s = sinf(t);
    const float v[3][3] = { { c, 0, s }, { 0, 1, 0 }, { -s, 0, c } };
    memcpy(m, v, sizeof v);
}
static void rly_rz(float t, float m[3][3])
{
    const float c = cosf(t), s = sinf(t);
    const float v[3][3] = { { c, -s, 0 }, { s, c, 0 }, { 0, 0, 1 } };
    memcpy(m, v, sizeof v);
}

void rly_place(SimObject& o, const RlyPose& P, RlyDrawn& D);

/* ---- the camera ------------------------------------------------------------------- */

bool rly_camera_target(float* tx, float* tz, int* who);

void rly_camera(bool timed);

void rly_frame_begin(void);

void rly_frame(int fbw, int fbh);

void rly_draw_ghosts(void);

void rly_checker_strip(float x1, float z1, float x2, float z2, float width);

void rly_draw_ground(void);

void rly_box(float x, float y, float z, float hx, float hy, float hz, float yaw,
                    float r, float g, float b);

void rly_ring(float x, float z, float radius, float lift, float r, float g, float b, float a);

void rly_disc(float x, float z, float radius, float lift, float r, float g, float b, float a);

/* A crate the engine is not already drawing as one of its own overlays. */
static bool rly_engine_crate_at(int cx, int cy)
{
    for (size_t i = 0; i < g_crates.size(); i++)
        if (g_crates[i].x == cx && g_crates[i].y == cy) return true;
    return false;
}

void rly_hazard_at(int i, float* x, float* z, float* up, float* yaw);

void rly_draw_world(void);

GLuint rly_upload(const unsigned char* rgba, int w, int h);

GLuint rly_indexed(const unsigned char* px, int w, int h);

void rly_make_icons(void);

void rly_blit(GLuint tex, int w, int h, float x, float y, int scale, float alpha = 1.0f);

bool rly_cameo(int rosterIndex, float x, float y, int scale);

static int rly_roster_of_type(int unitType)
{
    for (int i = 0; i < g_rly.rosterN; i++)
        if (g_rly.roster[i] == unitType) return i;
    return -1;
}

/* ---- the HUD ----------------------------------------------------------------------- */

/* THE HUD'S ZOOM. Every panel of the race is drawn at one whole-number zoom, its art and
   its text alike, and that zoom comes from the window: the race's text is the 1995
   six-point font, which needs about twice its size to be read at a desk, where the
   game's own Enhanced HUD (sb_scale, from its 693-row chrome) is at 1x up to 1385 rows.
   Never below the game's own zoom, and divided like it by the UI Scale setting. Each
   panel then takes the largest zoom up to this one at which it fits (rly_fit). */
static int rly_scale(int fbw, int fbh)
{
    sb_layout(fbw, fbh);
    int s = std::min(fbw / 400, fbh / 300);
    if (g_sbUiDiv > 1) s = (s + g_sbUiDiv / 2) / g_sbUiDiv;
    return std::max(std::max(1, s), sb_scale());
}

/* The largest whole zoom, from s0 down to 1, at which a panel of w1 x h1 (its size at
   1x) fits the window with a small margin. */
static int rly_fit(int s0, int w1, int h1, int fbw, int fbh)
{
    int s = std::max(1, s0);
    while (s > 1 && (w1 * s > fbw - 8 || h1 * s > fbh - 8)) s--;
    return s;
}

/* The race's own panels at the HUD's zoom, unless the place panel and the item slot
   would meet across the top (344 HUD pixels) or the progress strip would have no length
   (172, under a circuit's taller place panel): then the largest zoom at which they do not. */
static int rly_race_scale(int fbw, int fbh)
{
    return rly_fit(rly_scale(fbw, fbh), 344, 172, fbw, fbh);
}

static void rly_panel(float x0, float y0, float x1, float y1, float alpha = 0.92f)
{
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    sb_rect(x0, y0, x1, y1, 0.085f, 0.08f, 0.075f, alpha);
    sb_frame(x0, y0, x1, y1, 0.63f, 0.53f, 0.32f, 1.0f);
}

static void rly_text_c(float cx, float y, const char* s, int scale, float r, float g, float b)
{
    sb_text(cx - sb_text_w(s, (float)scale) * 0.5f, y, s, (float)scale, r, g, b);
}

const char* rly_ordinal(int place);

static void rly_time(int ticks, char* out, size_t n)
{
    const int tps = rly_tps();
    if (ticks < 0) { snprintf(out, n, "--:--.-"); return; }
    const int tenths = (int)((long long)ticks * 10 / tps);
    snprintf(out, n, "%02d:%02d.%d", tenths / 600, (tenths / 10) % 60, tenths % 10);
}

static void rly_bar(float x, float y, int segs, int filled, int scale, float r, float g, float b)
{
    for (int k = 0; k < segs; k++) {
        const float sx = x + k * 5 * scale;
        if (k < filled) sb_rect(sx, y, sx + 4 * scale, y + 5 * scale, r, g, b, 1.0f);
        else sb_rect(sx, y, sx + 4 * scale, y + 5 * scale, 0.22f, 0.20f, 0.17f, 1.0f);
    }
}

/* RACING AGAIN, the vehicle this seat drove last race (RallyRacer.last_vehicle), which the
   chooser preselects and keeps if nothing else is chosen; -1 in a match's first race. */
static int rly_keep_vehicle(void)
{
    const RallyRacer* me = rly_local();
    if (!me || g_rly.cur.race_number <= 1) return -1;
    return (me->last_vehicle >= 0 && me->last_vehicle < g_rly.rosterN) ? me->last_vehicle : -1;
}

/* THE CHOOSER'S GEOMETRY, one function for the draw and the click so they cannot part.
   Four columns and as many rows as the roster needs, up to six (RALLY_MAX_ROSTER). */
struct RlyPickLayout {
    int s, x, y, w, h;
    int gx, gy, cols, rows, cellW, cellH;
    int infoX;
    int seatsY;
};
RlyPickLayout rly_pick_layout(int fbw, int fbh);
static int rly_pick_hit(const RlyPickLayout& L, float c, float r)
{
    if (c < L.gx || r < L.gy) return -1;
    const int col = (int)((c - L.gx) / L.cellW), row = (int)((r - L.gy) / L.cellH);
    if (col < 0 || col >= L.cols || row < 0 || row >= L.rows) return -1;
    const int i = row * L.cols + col;
    return i < g_rly.rosterN ? i : -1;
}

/* What the chooser's seat list said beside each seat the last time it was drawn, for
   rallystate: READY, CHOOSING or OUT. */
extern char g_rlyPickWord[RALLY_MAX_RACERS][12];
extern int g_rlyPickWords;

void rly_draw_pick(int fbw, int fbh);

void rly_draw_countdown(int fbw, int fbh);

void rly_draw_race(int fbw, int fbh);

/* THE RESULTS' GEOMETRY, one function for the draw and the click so they cannot part:
   the table, then a footer for the deciding player's two buttons or the line that says
   who everybody is waiting for. */
struct RlyResultsLayout {
    int s, x, y, w, h, rowH, n;
    bool cameos;
    int order[RALLY_MAX_RACERS];
    int footY;                  /* the footer's top */
    int bx[2], by, bw, bh;      /* RACE AGAIN, END */
};
RlyResultsLayout rly_results_layout(int fbw, int fbh);

/* Which of the two buttons is under (c, r): 1 RACE AGAIN, 2 END, 0 neither. Only the
   deciding player has them, and only until a choice is made. */
static bool rly_is_decider(void)
{
    const RallyState& S = g_rly.cur;
    return rly_live() && S.decider >= 0 && S.decider == S.local;
}
static bool rly_choice_open(void)
{
    return rly_is_decider() && g_rly.cur.phase == RALLY_PHASE_DONE
           && g_rly.cur.choice == RALLY_CHOICE_NONE && g_rly.chose == RALLY_CHOICE_NONE;
}
static int rly_results_hit(const RlyResultsLayout& L, float c, float r)
{
    if (!rly_choice_open()) return 0;
    for (int b = 0; b < 2; b++)
        if (c >= L.bx[b] && c < L.bx[b] + L.bw && r >= L.by && r < L.by + L.bh) return b + 1;
    return 0;
}

bool rly_choose(int choice, const char* how);

static void rly_button(int x, int y, int w, int h, int s, const char* label, bool hot)
{
    sb_rect(x, y, x + w, y + h, hot ? 0.34f : 0.20f, hot ? 0.29f : 0.17f, hot ? 0.18f : 0.12f, 1.0f);
    sb_frame(x, y, x + w, y + h, hot ? 1.0f : 0.63f, hot ? 0.85f : 0.53f, hot ? 0.45f : 0.32f, 1.0f);
    rly_text_c(x + w * 0.5f, y + (h - 11 * s) * 0.5f + s, label, s, hot ? 1.0f : 0.94f,
               hot ? 0.85f : 0.91f, hot ? 0.54f : 0.83f);
}

void rly_draw_results(int fbw, int fbh);

void rly_draw_hud(int fbw, int fbh);

/* ---- the pointer -------------------------------------------------------------------- */
static bool rly_aiming(void)
{
    const int ph = rly_phase();
    return rly_owns_input() && (ph == RALLY_PHASE_COUNTDOWN || ph == RALLY_PHASE_RACE);
}

void rly_send(uint32_t bits, int32_t ax, int32_t ay, bool force);

void rly_aim_fine(int32_t* ax, int32_t* ay);

void rly_input_frame(const Uint8* ks, Uint32 buttons);

/* A key the race takes: every key but the ones that leave or talk (Escape, Return, the
   function keys) and the system's shortcuts, so no hotkey and no order fires under it. */
static bool rly_swallows_key(SDL_Keycode sym)
{
    if (!rly_owns_input()) return false;
    if (SDL_GetModState() & (KMOD_CTRL | KMOD_GUI | KMOD_ALT)) return false;
    if (sym == SDLK_ESCAPE || sym == SDLK_RETURN || sym == SDLK_KP_ENTER) return false;
    if (sym >= SDLK_F1 && sym <= SDLK_F12) return false;
    return true;
}

void rly_mouse_button(bool down, int button, int c, int r, int fbw, int fbh);

const char* rly_phase_name(int phase);

bool rly_field(const char* name, long long* out);

bool rly_script_verb(const char* cmd, const char* arg, int fbw, int fbh,
                            void (*tick)(int), int* fails);

#endif /* OPENCNC3D_RALLY_MOD_H */
