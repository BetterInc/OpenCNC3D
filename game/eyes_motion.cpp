/* eyes_motion.cpp -- smoothing of movement, walls that rise and the world dump file.
   One part of the game view; eyes_internal.h declares what the parts share. */
#include "eyes_internal.h"

/* WHICH SIDE AN OBJECT FIGHTS FOR: 0 GDI, 1 Nod, 2 neutral, 3 special, -1 unknown.
   ASK THE ENGINE, DO NOT PARSE THE NAME. Every house in a skirmish is called Multi1 to
   Multi6, and the side it plays as is a separate field: HouseClass::ActLike, which the
   brain exports as act=. Deciding the side by comparing the owner name against "GoodGuy"
   therefore drew the local player's own GDI army in the cartridge's Nod livery, because
   the name test was false for every object on the field.
   The name is still the fallback, so a brain that predates the act= export renders
   exactly as it did before. */
int obj_side(const SimObject& o)
{
    if (o.act >= 0)
        return o.act;
    if (!strcmp(o.house, "GoodGuy")) return 0;
    if (!strcmp(o.house, "BadGuy"))  return 1;
    if (!strcmp(o.house, "Neutral")) return 2;
    return -1;
}

unsigned long long g_liveryObjectRevision=0;
unsigned g_drawFrameSerial = 0;
int g_rlyDraw = 0;
int g_rlyGfxBefore = -1;
int g_rlySpeed = -1;
bool g_feedOn = false;
bool g_feedShow = true;
int g_traceRan = 0;
bool g_ridersDraw = true;
bool g_infantryDraw = true;

/* THE CARTRIDGE'S OWN 16-WAY WALL TABLE, transcribed, replacing one that
   had been derived by eye.

   Found by following the overlay draw dispatcher at RAM 0x801F54D8 into its 3-D arm at
   0x801F57B4, which takes the connectivity value out of the cell word
   (`s0 = (cell[8] >> 9) & 0x3F`, remapped `s0 &= 0xF` for the damaged set) and indexes a
   16-record, 12-byte table at **RAM 0x802100D0**: `{ int variant; int facing; int
   shadow11; }`. Dumped whole:

       mask  variant facing shadow      mask  variant facing shadow
        0      0       0      0          8      0       0      0
        1      0     192      1          9      1     128      2
        2      0       0      0         10      0       0      0
        3      1      64      3         11      2     128      8
        4      0     192      1         12      1     192      5
        5      0     192      1         13      2     192      7
        6      1       0      4         14      2       0      6
        7      2      64      9         15      3       0     10

   Our VARIANT column already agreed with it on all 16, and our WALL_SHADOW11 below agrees
   on all 16 as well -- which is the check that says this is the right table and the right
   field order, rather than three plausible columns.

   The FACING column did not agree, and the disagreement was systematic: every non-zero
   entry of ours was exactly 180 degrees out. Seven masks, not the three the handoff
   recorded -- 1, 3, 4, 5, 7, 12 and 13. It reads as a mistake anyone would make deriving
   rotations by eye, because a straight wall piece looks identical at 64 and 192 and only
   the L and T pieces show it. */
const WallVariant WALL_VARIANT[16] = {
    /* 0  ----    */ { 0,   0 },   /* 1  N       */ { 0, 192 },
    /* 2  E       */ { 0,   0 },   /* 3  N|E     */ { 1,  64 },
    /* 4  S       */ { 0, 192 },   /* 5  N|S     */ { 0, 192 },
    /* 6  E|S     */ { 1,   0 },   /* 7  N|E|S   */ { 2,  64 },
    /* 8  W       */ { 0,   0 },   /* 9  N|W     */ { 1, 128 },
    /* 10 E|W     */ { 0,   0 },   /* 11 N|E|W   */ { 2, 128 },
    /* 12 S|W     */ { 1, 192 },   /* 13 N|S|W   */ { 2, 192 },
    /* 14 E|S|W   */ { 2,   0 },   /* 15 all     */ { 3,   0 },
};

float g_camX, g_camZ;
bool g_dos2dRa = false;
bool g_viewApplied = false;
FILE* g_capture = NULL;
int g_engineFrame = -1;
int g_uitest = 0;
int g_sizeGiven = 0;
int g_undotest = 0;
int g_painttest = 0;
int g_elevtest = 0;
int g_scripttest = 0;
int g_traceTicks = 0;
int g_editModeArg = -1;
int   g_camFreeOn = 0;
float g_camFreeYaw = 0, g_camFreePitch = 45, g_camFreeY = 20;
float g_tickAlpha = 0.0f;
int  g_smoothMove = 0;
bool g_smoothMoveOpt = true;
int g_smoothTaps = 5;
float g_treadNow = 0.0f;
int   g_treadTest = -1;

void tread_advance(int id, float wx, float wz)
{
    if (id < 0) return;
    std::map<int, TreadPhase>::iterator it = g_treadPhase.find(id);
    if (it == g_treadPhase.end()) {
        TreadPhase tp; tp.x = wx; tp.z = wz; tp.phase = 0.0f;
        g_treadPhase[id] = tp;
        return;
    }
    const float dx = wx - it->second.x, dz = wz - it->second.z;
    float d = sqrtf(dx * dx + dz * dz);
    /* A teleport is not a drive: recycled ids and reinforcement drops would otherwise
       spin the track by the width of the map in one tick. One cell is the same
       threshold the movement filter uses to decide a journey has been broken. */
    if (d > SMOOTH_JUMP_CELLS) d = 0.0f;
    it->second.phase += d * 1024.0f / TREAD_PITCH;   /* cells -> model units -> repeats */
    if (it->second.phase > 4096.0f) it->second.phase -= 4096.0f;   /* keep it small */
    it->second.x = wx;
    it->second.z = wz;
}

/* Where the filter says the object is at sub-tick phase `a`.
   Two box means of K samples, offset by one tick, lerped between. A box of length K
   cancels EXACTLY any periodic ripple whose period divides K, and the ripple here is the
   engine's pixel quantisation, whose period is PIXEL_LEPTON_W / gcd(speed, PIXEL_LEPTON_W)
   -- 5 for the common speeds, hence the default. Measured on the gunboat's own real
   pattern (four steps of 44 model units then a stall): 3-tap leaves a spread of 14.7,
   4-tap 11.0, 5-tap 0.000 and dead on the true average of 35.2.

   It is NOT exact for every speed. A unit whose period is 2 keeps a fifth of its wobble
   and one whose period is 10 keeps more; killing those needs a 10-tap and 300 ms of trail,
   which is not worth paying for a ripple already reduced fivefold. Said out loud rather
   than implied by a default.

   Degrades by sample count, so a unit that has just appeared starts at engine truth and
   becomes smooth as its history fills, rather than sliding in from wherever it last was. */
void smooth_at(const SmoothPos& s, float a, float* ox, float* oz)
{
    int k = g_smoothTaps;
    if (k < 1) k = 1;
    if (k > SMOOTH_MAX - 1) k = SMOOTH_MAX - 1;
    const int newest = SMOOTH_MAX - 1;
    if (s.n >= k + 1 && k >= 2) {
        float ax = 0.0f, az = 0.0f, bx = 0.0f, bz = 0.0f;
        for (int i = 0; i < k; i++) {
            ax += s.x[newest - k + i];      az += s.z[newest - k + i];
            bx += s.x[newest - k + i + 1];  bz += s.z[newest - k + i + 1];
        }
        ax /= (float)k; az /= (float)k; bx /= (float)k; bz /= (float)k;
        *ox = ax + (bx - ax) * a;
        *oz = az + (bz - az) * a;
    } else if (s.n >= 2) {
        *ox = s.x[newest - 1] + (s.x[newest] - s.x[newest - 1]) * a;
        *oz = s.z[newest - 1] + (s.z[newest] - s.z[newest - 1]) * a;
    } else {
        *ox = s.x[newest];
        *oz = s.z[newest];
    }
}

/* Render-only headings. Both samples are engine truth; take the shortest arc through
   north, retaining fractional DirType units all the way to the mesh. No prediction or
   turn-rate change. The existing Smooth animations switch owns this too. */
float smooth_heading_of(const SimObject& o, bool secondary)
{
    float rally;   /* a racer's heading is the race's own, between its two ticks */
    if (g_rlyDraw && rly_heading(o, secondary, &rally)) return rally;
    const int raw = secondary ? o.tface : o.face;
    if (raw < 0 || !g_smoothMove || g_smoothTaps == 0 || g_legacy || g_fx.dos_classic)
        return (float)raw;
    std::map<int, SmoothPos>::const_iterator it = g_smoothPos.find(smooth_key(o));
    if (it == g_smoothPos.end() || it->second.n < 2
        || it->second.frame != g_engineFrame
        || strcmp(it->second.type, o.type) || strcmp(it->second.house, o.house))
        return (float)raw;
    const SmoothPos& p = it->second;
    const int current = secondary ? p.tface : p.face;
    const int previous = secondary ? p.prevTface : p.prevFace;
    if (current != raw) return (float)raw;
    return heading_interpolate(previous, current, g_tickAlpha);
}

/* Called once per tick for every building, beside the position recording. */
void stage_record(const SimObject& o)
{
    const int k = smooth_key(o);
    const int st = o.doing;
    std::map<int, StageSmooth>::iterator it = g_stageSmooth.find(k);
    if (it == g_stageSmooth.end() || it->second.frame != g_engineFrame - 1
        || it->second.state != st || o.dostage < it->second.stage) {
        StageSmooth s;
        /* rate 0 means NOT MEASURED YET, and it must not be guessed at 1. Guessing 1 was
           a real defect: at the start of a buildup the counter sits at 0 for several
           ticks, the ramp divided by a rate of 1, the clamp pinned it at stage+1, and the
           building drew a whole section further along than the engine had built. Measured
           as `stage=0 smooth=1.0000`. Until an interval has actually been observed there
           is nothing to interpolate along, so stage_smooth returns the integer. */
        s.stage = o.dostage; s.held = 0; s.rate = 0;
        s.frame = g_engineFrame; s.state = st;
        g_stageSmooth[k] = s;
        return;
    }
    StageSmooth& s = it->second;
    if (o.dostage != s.stage) {
        s.rate  = s.held + 1;          /* what the last step actually cost, now measured */
        if (s.rate < 1) s.rate = 1;
        s.stage = o.dostage;
        s.held  = 0;
    } else {
        s.held++;
    }
    s.frame = g_engineFrame;
    s.state = st;
}

/* The engine's stage for this object, fractional between its steps. */
float stage_smooth(const SimObject& o)
{
    if (!g_smoothMove || o.id < 0)
        return (float)o.dostage;
    std::map<int, StageSmooth>::const_iterator it = g_stageSmooth.find(smooth_key(o));
    if (it == g_stageSmooth.end() || it->second.frame != g_engineFrame
        || it->second.stage != o.dostage || it->second.rate < 1)
        return (float)o.dostage;       /* rate 0 = never measured; see stage_record */
    float t = ((float)it->second.held + g_tickAlpha) / (float)it->second.rate;
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;            /* never predict past the engine */
    return (float)o.dostage + t;
}

/* Only things that actually travel. A building never moves, so smoothing one is at best
   a no-op and at worst a way to make a placed structure slide off its own foundations. */
bool smooth_kind(const SimObject& o)
{
    /* Aircraft joined in v0.6.0 and they need this MORE than anything else does: they
       cross a cell in a couple of engine ticks, so an unsmoothed one does not glide, it
       teleports a cell at a time across the whole map. */
    /* AND NOT A LIMBOED ONE. An object in limbo is off the map by the engine's own
       definition: boarding a transport is one call to ObjectClass::Limbo, which unhooks
       the object from its display layer but never touches Coord, so the coordinate it
       goes on exporting is stale. A reinforcement passenger is worse, because it is only
       ever Attached and never Unlimboed, so it still carries the object constructor's
       0xFFFFFFFF sentinel; LEPTON is unsigned, so that reaches the renderer as cell
       255.996 on both axes, about 190 cells off a 64 cell map.
       A limboed object is in the engine's dump on every tick, so its recorded history
       has no gap in it and the recorder's frame-continuity test below cannot see the
       jump when it finally lands. Feeding a position that does not exist into a
       positional filter is what made a unit stepping off a transport slide in from off
       map over the length of the filter instead of appearing where the engine put it. */
    return (o.kind == K_UNIT || o.kind == K_INFANTRY || o.kind == K_AIRCRAFT || o.kind == K_VESSEL)
           && o.id >= 0 && !o.limbo;
}

double g_windSec   = 0.0;
int    g_windFrame = -1;
char g_infSheetClip[32] = "";
int g_infSheetRows = 0;

/* WHERE HE SHOULD FACE, in order of what the player would expect: the way he is actually
   moving this tick (any angle, from his own lepton step), else at his target's cell when
   he has one, else the engine's facing. -1000 when there is nothing to go on. */
float m3inf_want_yaw(const SimObject& o, const AnimState& a, float dist)
{
    if (dist > 0.0f && (a.vx != 0.0f || a.vy != 0.0f))
        return atan2f(a.vx, -a.vy) * 180.0f / (float)M_PI;
    if (o.tar >= 0) {
        /* An engine CELL is row * the brain's own stride + column, and the stride is 128
           on this brain, not the 64 a map is wide: decoding it by 64 put every target at
           twice its row, and a soldier aiming east turned to face south. */
        const float tx = (float)(o.tar % g_brainStride) + 0.5f;
        const float tz = (float)(o.tar / g_brainStride) + 0.5f;
        const float vx = tx - o.ex, vz = tz - o.ez;
        if (vx * vx + vz * vz > 1e-4f)
            return atan2f(vx, -vz) * 180.0f / (float)M_PI;
    }
    if (o.face >= 0)
        return (float)o.face * (360.0f / 256.0f);
    return -1000.0f;
}

/* THE ENGINE'S OWN FIDGETS, each to a clip of its own, so the model plays the one the
   engine chose, when it chose it: a GDI man unloaded from a transport throws his arm up
   (DO_GESTURE1, infantry.cpp's unload), a Nod man makes Nod's gesture, and a random idle
   is the one Random_Animate picked. The fidget number is the clip: 0 is "idle2". -1 when
   the Do is not a fidget. DoType values from defines.h. */
int m3inf_engine_fidget(int doing)
{
    switch (doing) {
    case 9:  return 0;   /* DO_IDLE1    -> idle2 */
    case 10: return 1;   /* DO_IDLE2    -> idle3 */
    case 27: return 2;   /* DO_GESTURE1 -> idle4 */
    case 29: return 3;   /* DO_GESTURE2 -> idle5 */
    case 28: return 4;   /* DO_SALUTE1  -> idle6 */
    case 30: return 5;   /* DO_SALUTE2  -> idle7 */
    default: return -1;
    }
}

int m3inf_want_clip(const SimObject& o, const AnimState& a)
{
    if (o.dying) return M3INF_DIE;
    if (m3inf_no_crawl(o)) {
        if (o.doing == 8) return M3INF_SHOOT;   /* DO_FIRE_PRONE: the standing shot */
        if (o.doing == 2 || o.doing == 5 || o.doing == 6 || o.doing == 7) {
            if (a.still <= WALK_COAST_TICKS) return M3INF_RUN;
            return o.tar >= 0 ? M3INF_AIM : M3INF_IDLE;
        }
    }
    switch (o.doing) {
    case 5: return M3INF_LIEDOWN;     /* DO_LIE_DOWN   */
    case 2: return M3INF_PRONE;       /* DO_PRONE      */
    case 6: return M3INF_CRAWL;       /* DO_CRAWL      */
    case 8: return M3INF_FIREPRONE;   /* DO_FIRE_PRONE */
    case 7: return M3INF_GETUP;       /* DO_GET_UP     */
    case 4: return M3INF_SHOOT;       /* DO_FIRE_WEAPON */
    case 40: return M3INF_SHOOT;      /* Red Alert's DO_DOG_MAUL, as its brain exports it:
                                         drawn by the model's "maul" clip where it has one */
    default: break;
    }
    if (a.still <= WALK_COAST_TICKS) return M3INF_RUN;
    if (m3inf_engine_fidget(o.doing) >= 0) return M3INF_FIDGET;   /* idles, gestures, salutes */
    if (o.tar >= 0) return M3INF_AIM;
    return M3INF_IDLE;
}

/* Which death: the engine's own kind of death picks it (22 gun, 23 and 24 explosion,
   25 grenade, 26 fire), and a man who was lying down dies lying down. Variants past what
   a model carries wrap in m3inf_slot_clip. */
int m3inf_death_variant(const SimObject& o, int prevSlot)
{
    if (m3inf_is_down_slot(prevSlot)) return 100 + (o.id & 1);
    switch (o.doing) {
    case 22: return 0;
    case 23: return 1;
    case 24: return 2;
    case 25: return 3;
    case 26: return 4;
    default: return (o.id & 3);
    }
}

void m3inf_tick(AnimState& a, const SimObject& o, float dx, float dy, float dist,
                       bool fresh)
{
    if (fresh || (!(dist > 0.0f) && a.still > WALK_COAST_TICKS)) {
        /* Stopped, his direction of travel is forgotten: the walk he starts next sets it
           from its own first step, wherever that goes. */
        a.vx = a.vy = 0.0f;
    } else if (dist > 0.0f) {
        /* Each step's unit direction, weighted in at 40 per cent: a corner is mostly
           turned in three steps, and a one-lepton wobble moves the heading by a few
           degrees rather than by its own ten. A step that turns him back on himself
           (more than about a right angle) is taken outright instead: smoothed, the
           opposite of a direction is that direction shortened, and he kept facing the
           way he had come while walking away from it. */
        const float ux = dx / dist, uy = dy / dist;
        if ((a.vx == 0.0f && a.vy == 0.0f) || a.vx * ux + a.vy * uy < -0.2f) { a.vx = ux; a.vy = uy; }
        else { a.vx = a.vx * 0.6f + ux * 0.4f; a.vy = a.vy * 0.6f + uy * 0.4f; }
        const float l = sqrtf(a.vx * a.vx + a.vy * a.vy);
        if (l > 1e-6f) { a.vx /= l; a.vy /= l; }
    }
    float want = m3inf_want_yaw(o, a, dist);
    /* NO IDLE SPIN. Standing with nothing to shoot at, the 1995 engine turns a soldier to
       a random compass point now and then (InfantryClass::Random_Animate sets his facing
       outright), which the sprite shows as a snap and a model would show as a man slowly
       pirouetting on the spot. The model keeps the heading he already has; his walk and
       his aim still turn him, and the simulation, the sprite and multiplayer are
       untouched. */
    if (!fresh && !(dist > 0.0f) && o.tar < 0)
        want = a.yaw;
    int clip = m3inf_want_clip(o, a);
    const int now = g_engineFrame;
    if (fresh) {
        a.yaw = a.yawPrev = (want > -999.0f) ? want : 0.0f;
        for (int k = 0; k < M3INF_SLOTS; k++) a.w[k] = a.wPrev[k] = (k == clip) ? 1.0f : 0.0f;
        a.slot = clip;
        a.since = a.hold = a.idleSince = now;
        a.variant = (clip == M3INF_DIE) ? m3inf_death_variant(o, clip) : 0;
        a.fidgets = 0;
        a.lastDoing = o.doing;
        for (int k = 0; k < M3INF_SLOTS; k++) { a.outSince[k] = now; a.outVar[k] = 0; }
        a.ghostSlot = clip; a.ghostSince = now; a.ghostVar = 0;
        a.ghostW = a.ghostWPrev = 0.0f;
        return;
    }
    /* A ONCE-CLIP STILL INSIDE ITS HOLD KEEPS THE FLOOR, but only against a state it
       can finish in without lying about the man: a lie-down finishes before he is shown
       lying or firing from the ground, a get-up or a fidget before he is shown standing
       or aiming. Never against moving (the clip would slide along the ground), and
       never against death. Once dying, he stays dying: the engine never revives one. */
    if (a.slot == M3INF_DIE)
        clip = M3INF_DIE;
    /* A shot the model plays WHOLE (its shoot clip has no loop flag, so it is not timed
       to the engine's fire stages) is held like a get-up: through the aim or idle that
       follows it, but never against moving, lying down or death. */
    const bool holding = a.slot != clip && now < a.hold && clip != M3INF_DIE && (
        (a.slot == M3INF_LIEDOWN && (clip == M3INF_PRONE || clip == M3INF_FIREPRONE)) ||
        ((a.slot == M3INF_GETUP || a.slot == M3INF_FIDGET || a.slot == M3INF_SHOOT)
         && (clip == M3INF_IDLE || clip == M3INF_AIM)) ||
        (a.slot == M3INF_FIREPRONE && clip == M3INF_PRONE));
    if (holding)
        clip = a.slot;
    /* A NEW SHOT restarts a whole-played shoot clip that is already the state: the engine
       re-enters FIRE_WEAPON (FIRE_PRONE) for every round. */
    const bool newShot = (o.doing == 4 || o.doing == 8 || o.doing == 40) && a.lastDoing != o.doing;
    if (newShot && clip == a.slot && (clip == M3INF_SHOOT || clip == M3INF_FIREPRONE)
        && m3inf_slot_once(o, clip, 0)) {
        /* the shot it was playing, held where it was and faded out under the new one */
        a.ghostSlot = a.slot;
        a.ghostSince = a.since;
        a.ghostVar = a.variant;
        a.ghostW = a.ghostWPrev = 1.0f;
        a.since = now;
        a.hold = now + m3inf_slot_ticks(o, clip, 0);
    }
    /* A NEW FIDGET FROM THE ENGINE starts over even when he is already fidgeting: the
       engine's choice replaces the one he was playing. */
    const int engFidget = m3inf_engine_fidget(o.doing);
    const bool restart = clip == M3INF_FIDGET && a.slot == M3INF_FIDGET
                         && engFidget >= 0 && a.lastDoing != o.doing;
    a.lastDoing = o.doing;
    /* THE FIDGET HE PLAYS ON HIS OWN: standing about long enough, with nothing else to do. */
    if (clip == M3INF_IDLE && a.slot == M3INF_IDLE
        && now - a.idleSince >= M3INF_FIDGET_EVERY + (o.id * 37) % 60)
        clip = M3INF_FIDGET;
    if (restart) {
        a.ghostSlot = a.slot;
        a.ghostSince = a.since;
        a.ghostVar = a.variant;
        a.ghostW = a.ghostWPrev = 1.0f;
    }
    if (clip != a.slot || restart) {
        const int prev = a.slot;
        a.outSince[prev] = a.since;
        a.outVar[prev] = a.variant;
        a.slot = clip;
        a.since = now;
        a.variant = 0;
        if (clip == M3INF_DIE) a.variant = m3inf_death_variant(o, prev);
        if (clip == M3INF_FIDGET)
            a.variant = engFidget >= 0 ? engFidget : (o.id + a.fidgets++) % M3INF_OWN_FIDGETS;
        const int len = m3inf_slot_ticks(o, clip, a.variant);
        const bool once = clip == M3INF_LIEDOWN || clip == M3INF_GETUP
                       || clip == M3INF_FIDGET || clip == M3INF_DIE
                       || ((clip == M3INF_SHOOT || clip == M3INF_FIREPRONE)
                           && m3inf_slot_once(o, clip, 0));
        a.hold = once ? now + len : now;
        /* A fidget the model has no clip for is no fidget: stay idle. */
        if (clip == M3INF_FIDGET && len <= 0) { a.slot = M3INF_IDLE; a.hold = now; }
        if (a.slot == M3INF_IDLE) a.idleSince = now;
    }
    a.yawPrev = a.yaw;
    /* A dying or prone man does not spin round to face his target: his body is where
       the fall or the crawl put it. */
    if (want > -999.0f && a.slot != M3INF_DIE) {
        float d = m3inf_wrap180(want - a.yaw);
        const float cap = fmaxf(M3INF_TURN_PER_TICK, fabsf(d) * M3INF_TURN_SHARE);
        if (d > cap) d = cap;
        if (d < -cap) d = -cap;
        a.yaw = a.yaw + d;
        if (a.yaw >= 360.0f) a.yaw -= 360.0f;
        if (a.yaw < 0.0f) a.yaw += 360.0f;
    }
    const float step = 1.0f / M3INF_BLEND_TICKS;
    a.ghostWPrev = a.ghostW;
    a.ghostW = a.ghostW > step ? a.ghostW - step : 0.0f;
    for (int k = 0; k < M3INF_SLOTS; k++) {
        a.wPrev[k] = a.w[k];
        const float t = (k == a.slot) ? 1.0f : 0.0f;
        float d = t - a.w[k];
        if (d > step) d = step;
        if (d < -step) d = -step;
        a.w[k] += d;
    }
}

ObjKind kind_from(const char* s)
{
    if (!strcmp(s, "INFANTRY")) return K_INFANTRY;
    if (!strcmp(s, "UNIT"))     return K_UNIT;
    if (!strcmp(s, "BUILDING")) return K_BUILDING;
    if (!strcmp(s, "TERRAIN"))  return K_TERRAIN;
    if (!strcmp(s, "AIRCRAFT")) return K_AIRCRAFT;
    if (!strcmp(s, "VESSEL"))   return K_VESSEL;
    return K_OTHER;
}

int split_pipes(char* line, char** out, int maxf)
{
    int n = 0;
    char* p = line;
    out[n++] = p;
    while (*p && n < maxf) {
        if (*p == '|') { *p = 0; out[n++] = p + 1; }
        p++;
    }
    return n;
}

/* Same, for a text value. Copies "-" when the key is absent. */
void str_field(char** f, int nf, const char* key, char* out, size_t outn)
{
    const size_t n = strlen(key);
    for (int i = 0; i < nf; i++)
        if (!strncmp(f[i], key, n) && f[i][n] == '=') {
            snprintf(out, outn, "%s", f[i] + n + 1);
            return;
        }
    snprintf(out, outn, "-");
}

FieldCols g_objCols;

/* Once per line, after split_pipes: keep the learned layout if this line has it, learn
   this line's otherwise. */
void field_cols_line(FieldCols& c, char** f, int nf)
{
    c.next = 0;
    c.lines++;
    if (nf == c.nf) {
        int i = 0;
        for (; i < nf; i++)
            if (c.klen[i] ? strncmp(f[i], c.key[i], c.klen[i]) != 0
                          : strchr(f[i], '=') != NULL)
                break;
        if (i == nf) return;
    }
    c.nf = -1;
    c.nask = 0;
    if (nf > FIELD_COLS_MAX) return;
    for (int i = 0; i < nf; i++) {
        const char* eq = strchr(f[i], '=');
        const size_t kl = eq ? (size_t)(eq - f[i]) + 1 : 0;
        if (kl > FIELD_KEY_MAX) return;      /* a key too long to keep: never cached */
        memcpy(c.key[i], f[i], kl);
        c.klen[i] = (unsigned char)kl;
    }
    c.nf = nf;
    c.learned++;
}

/* The column holding `key` on the current line, or -1: field_col's answer, taken from the
   cache when this is the lookup the cache learned at this position in the line. */
int field_cols_find(FieldCols& c, char** f, int nf, const char* key)
{
    if (c.nf != nf) { c.misses++; return field_col(f, nf, key); }
    const int k = c.next++;
    if (k < c.nask && c.ask[k] == key) { c.hits++; return c.col[k]; }
    c.misses++;
    const int i = field_col(f, nf, key);
    if (k == c.nask && k < FIELD_COLS_MAX) { c.ask[k] = key; c.col[k] = i; c.nask++; }
    return i;
}

int  g_fieldCheck = -1;
unsigned long g_fieldCheckLookups, g_fieldCheckBad;

/* field() and str_field() for an OBJ| line, through the column cache. */
int obj_field(char** f, int nf, const char* key, int dflt)
{
    const int i = field_cols_find(g_objCols, f, nf, key);
    const int v = i >= 0 ? atoi(f[i] + strlen(key) + 1) : dflt;
    if (field_checking()) {
        const int ref = field(f, nf, key, dflt);
        g_fieldCheckLookups++;
        if (v != ref) {
            g_fieldCheckBad++;
            fprintf(stderr, "FIELDCHECK|MISMATCH|%s|%s|cached=%d|scan=%d\n",
                    f[2], key, v, ref);
        }
    }
    return v;
}

void obj_str_field(char** f, int nf, const char* key, char* out, size_t outn)
{
    const int i = field_cols_find(g_objCols, f, nf, key);
    snprintf(out, outn, "%s", i >= 0 ? f[i] + strlen(key) + 1 : "-");
    if (field_checking()) {
        char ref[256];
        str_field(f, nf, key, ref, outn < sizeof ref ? outn : sizeof ref);
        g_fieldCheckLookups++;
        if (outn > sizeof ref || strcmp(out, ref) != 0) {
            g_fieldCheckBad++;
            fprintf(stderr, "FIELDCHECK|MISMATCH|%s|%s|cached=%s|scan=%s\n",
                    f[2], key, out, ref);
        }
    }
}

/* The brain's instrumentation talks by printing to stdout. Run one of those calls with
   stdout pointed at a scratch file and hand the file back, rewound, so the caller can
   parse it. This is the one place the renderer plays games with file descriptors. */
FILE* capture_brain_call(int (*fn)(void))
{
    if (!fn) return NULL;
    fflush(stdout);
    const int outputDescriptor = fileno(stdout);
    if (outputDescriptor < 0) return NULL;
    int saved = dup(outputDescriptor);
    if (saved < 0) return NULL;
    /* THE SCRATCH FILE THE WHOLE WORLD ARRIVES THROUGH.
       Every object in a mission reaches the renderer by being PRINTED by the brain and read
       back out of this file. If it cannot be opened, refresh_objects returns immediately and
       the mission draws with no units, no buildings and no tiberium.

       ON WINDOWS, ASK FOR A NAMED FILE IN THE PER-USER DIRECTORY FIRST. msvcrt's tmpfile()
       puts its file in the root of the current drive, which is a location whose writability
       depends on where the game was unzipped and how the process was started. It is NOT
       established that this fails in practice: measurements on an ordinary Windows 11 account
       show dumps landing in that tmpfile perfectly well, so this is defence against a hazard
       rather than a fix for an observed failure, and it should not be described as one. The
       per-user directory has no such dependency. tmpfile() remains the fallback, so on macOS
       and on Win98, where there is no per-user directory worth preferring, nothing changes.

       WHAT IS NOT DEFENSIVE is the report below. This used to return NULL quietly and the
       caller returned quietly too, so a missing scratch file produced a mission with an empty
       world and a log that said nothing at all: the two things together make a report
       impossible to work. */
#ifdef _WIN32
    if (!g_capture) {
        char* pref = SDL_GetPrefPath(OPENCNC3D_PREF_ORG, OPENCNC3D_PREF_APP);
        if (pref) {
            char p[1024];
            /* ONE SCRATCH FILE PER PROCESS, found the hard way: two copies
               of the game on one machine, a host and a joiner over loopback, both wrote
               and read THIS file, and each saw a world torn between its own and the
               other's, frames arriving out of order, buildings flipping from 17 to 0 and
               back. The "D" in the mode asks msvcrt to delete it on close; if this CRT
               does not know the letter, the plain mode is used and the file stays. */
            snprintf(p, sizeof p, "%sopencnc3d-dump-%lu.tmp", pref, (unsigned long)_getpid());
            SDL_free(pref);
            g_capture = fopen(p, "w+bD");
            if (!g_capture) g_capture = fopen(p, "w+b");
        }
    }
#endif
    if (!g_capture) g_capture = tmpfile();
    if (!g_capture) {
        static bool told = false;
        if (!told) {
            told = true;
            fprintf(stderr, "FATAL: no scratch file could be opened for the world dump. "
                            "Every mission will render with NO objects.\n");
        }
        close(saved); return NULL;
    }
    rewind(g_capture);
    if (ftruncate(fileno(g_capture), 0) != 0) { /* non-fatal */ }
    if (dup2(fileno(g_capture), outputDescriptor) < 0) {
        close(saved);
        fprintf(stderr, "FATAL: could not redirect stdout for the world dump.\n");
        return NULL;
    }
    /* Give stdout a real buffer for exactly the length of the dump, and take it away
       again straight after.

       Both binaries set stdout UNBUFFERED at startup so the launcher's log survives a
       crash, and that is right for the 46 lines a normal session prints. It is ruinous
       for THIS call on Windows. The brain reports the whole world by printing it through
       this stream; mingw's printf emits that one fputc at a time; and an unbuffered fputc
       under msvcrt is one WriteFile SYSCALL PER CHARACTER, measured at about 2.4 us.

       An 18 KB dump is then 45 ms, fifteen times a second, against a 66.7 ms tick budget:
       that was the GDI 1 mouse stutter. A 79 KB dump on a 62x62 mission is about 200 ms,
       and the catch-up loop below can run five of those in one frame: that was sub-10 fps.
       The simulation itself costs 0.08 ms a tick, measured with brain/host/cnc_host.c, so
       essentially all of it was this.

       It only became visible when the world came back. While Windows drew an empty world
       the dump was about 1 KB and nobody could see it. macOS never crossed the budget
       because its write syscall is far cheaper.

       Buffering here changes nothing observable: the same bytes reach the same tmpfile,
       flushed before the parse, and stdout is unbuffered again before anything else can
       write to it, so the crash-survival property of the log is untouched.
       Measured 20 Aug 2026: 45 ms -> 4 ms a tick small map, 121 ms -> 3 ms big map. */
    {
        static char* dumpbuf;
        if (!dumpbuf) dumpbuf = (char*)malloc(1 << 16);
        if (dumpbuf) setvbuf(stdout, dumpbuf, _IOFBF, 1 << 16);
    }
    fn();
    fflush(stdout);
    setvbuf(stdout, NULL, _IONBF, 0);
    const int restored = dup2(saved, outputDescriptor);
    close(saved);
    if (restored < 0) {
        fprintf(stderr, "FATAL: could not restore stdout after the world dump.\n");
        return NULL;
    }
    rewind(g_capture);
    return g_capture;
}

char g_playerHouse[16] = "";
bool g_gunHadUnit = true;
bool g_wallPrevValid = false;

const WallDustEmitter WALL_DUST[2] = {
    /* place_emerge_dust */
    { 22.0f, 0.9f, 1.5f, 0.24f, 0.70f, 1.0f, 0.45f, 0.45f, 0.03f, 0.08f, 2.0f, 0.04f, 0.0f,
      0.5f, 0.6f, 156, 136, 110 },
    /* place_emerge_grit */
    { 3.0f, 0.5f, 0.8f, 0.12f, 0.08f, 0.7f, 1.0f, 1.0f, 0.0f, 0.25f, 0.3f, 0.0f, 5.0f,
      1.0f, 0.2f, 120, 100, 78 },
};

void wall_dust_one(const WallDustEmitter& em, float x, float z, int side,
                          unsigned h)
{
    const float nx = side == 1 ? 1.0f : side == 3 ? -1.0f : 0.0f;
    const float nz = side == 2 ? 1.0f : side == 0 ? -1.0f : 0.0f;
    const float sp = em.speed * WALL_DUST_SCALE;
    const float j0 = efx_r8(h) * 2.0f - 1.0f, j1 = efx_r8(h >> 8) * 2.0f - 1.0f,
                j2 = efx_r8(h >> 16) * 2.0f - 1.0f;
    const float v[3] = { nx * em.out * sp + j0 * em.jitter,
                         em.velUp + em.up * sp + j1 * em.jitter,
                         nz * em.out * sp + j2 * em.jitter };
    const float life = em.life0 + efx_r8(h >> 24) * (em.life1 - em.life0);
    int lt = (int)(life * 15.0f + 0.5f);
    if (lt < 1) lt = 1;
    float vm = 1.0f, rise = em.rise - em.gravity;
    const float kL = em.drag * life;
    if (em.drag > 0.0f && kL > 1e-4f) {
        const float ex = expf(-kL);
        const float r0 = rise;
        vm = (1.0f - ex) / kL;
        rise = 2.0f * (r0 / em.drag) * (life - (1.0f - ex) / em.drag) / (life * life);
    }
    EfxPart p;
    memset(&p, 0, sizeof p);
    p.x = x; p.z = z; p.y = efx_ground(x, z);
    p.sx = p.x; p.sy = p.y; p.sz = p.z;
    p.vx = v[0] * vm / 15.0f;
    p.vy = v[1] * vm / 15.0f;
    p.vz = v[2] * vm / 15.0f;
    p.ay = rise / 225.0f;
    p.hw = 0.5f * em.size0 * WALL_DUST_SCALE;
    p.grow = 0.5f * (em.size1 - em.size0) * WALL_DUST_SCALE / (float)lt;
    p.life = (short)lt;
    p.sys = 6;                                   /* the smoke system: the SMOKE sheet */
    const unsigned char a = (unsigned char)(em.alpha * 255.0f + 0.5f);
    int ar = (int)((float)a / (em.fade * (float)lt) + 0.5f);
    if (ar < 1) ar = 1;
    if (ar > 255) ar = 255;
    p.arate = (unsigned char)ar;
    p.r = em.r; p.g = em.g; p.b = em.b; p.a = a;
    p.seed = h;
    p.bounce = em.gravity > 0.0f ? 1 : 0;        /* grit skips off the ground */
    efx_push(p);
}

/* This tick's share of a rising piece's dust: rate x the foot's outline / 15 a tick for
   each emitter, for as long as its first course is coming up. */
void wall_dust_tick(int cellx, int celly, int frame)
{
    if (!g_efxPoolLive) return;
    const float side = 1.0f - 2.0f * WALL_DUST_INSET;
    const float outline = 4.0f * side;
    for (int e = 0; e < 2; e++) {
        const WallDustEmitter& em = WALL_DUST[e];
        const float want = em.rate * outline / 15.0f;
        const unsigned hk = efx_hash(0x57414C4Cu, (unsigned)wall_key(cellx, celly),
                                     (unsigned)frame, (unsigned)e);
        int n = (int)want;
        if (efx_r8(hk) < want - (float)n) n++;
        for (int i = 0; i < n; i++) {
            const unsigned h = efx_hash(hk, 0x9E3779B9u, (unsigned)i, (unsigned)e);
            const unsigned hs = efx_hash(h, 0x7F4A7C15u, 0u, 0u);
            const int s4 = (int)(hs & 3u);                 /* which side of the foot */
            const float along = efx_r8(hs >> 8) * side;
            const float lo = (float)cellx + WALL_DUST_INSET, hiX = lo + side;
            const float loz = (float)celly + WALL_DUST_INSET, hiZ = loz + side;
            float x, z;
            switch (s4) {
                case 0:  x = lo + along; z = loz - 0.02f; break;   /* north */
                case 1:  x = hiX + 0.02f; z = loz + along; break;  /* east  */
                case 2:  x = lo + along; z = hiZ + 0.02f; break;   /* south */
                default: x = lo - 0.02f; z = loz + along; break;   /* west  */
            }
            wall_dust_one(em, x, z, s4, h);
        }
    }
}

bool g_handPrevValid = false;

/* How far the gate of the Hand of Nod with heap id `id` is open at engine time `now`, 0
   shut .. 1 open, eased at both ends. The damaged stage's standing gate leaves (ebld_mod.h,
   ebld_stand_xf) ask by id, as they are posed away from the SimObject. */
float hand_door_at(int id, float now)
{
    std::map<int, float>::const_iterator it = g_handDoor.find(id);
    if (it == g_handDoor.end())
        return 0.0f;
    const float dt = now - it->second;
    float u;
    if (dt <= 0.0f)                                         u = 0.0f;
    else if (dt < HAND_DOOR_OPEN)                           u = dt / HAND_DOOR_OPEN;
    else if (dt < HAND_DOOR_OPEN + HAND_DOOR_HOLD)          u = 1.0f;
    else if (dt < HAND_DOOR_OPEN + HAND_DOOR_HOLD + HAND_DOOR_CLOSE)
        u = 1.0f - (dt - HAND_DOOR_OPEN - HAND_DOOR_HOLD) / HAND_DOOR_CLOSE;
    else                                                    u = 0.0f;
    return u * u * (3.0f - 2.0f * u);
}

/* Where soldier `o` is drawn while he comes out of a gate: (wx, wz) moved from the opening
   toward the position the engine gives it, eased. False when he is not coming out of one. */
bool hand_exit_pos(const SimObject& o, float* wx, float* wz)
{
    if (o.kind != K_INFANTRY || o.id < 0 || o.limbo) return false;
    std::map<int, HandExit>::const_iterator it = g_handExit.find(o.id);
    if (it == g_handExit.end()) return false;
    float k = (engine_time() - it->second.t0 - HAND_EXIT_HOLD) / HAND_EXIT_GLIDE;
    if (k >= 1.0f) return false;
    if (k < 0.0f) k = 0.0f;
    const float e = k * k * (3.0f - 2.0f * k);
    *wx = it->second.gx + (*wx - it->second.gx) * e;
    *wz = it->second.gz + (*wz - it->second.gz) * e;
    return true;
}

/* Once per engine tick, after the dump: the soldiers new this tick, and the Hand of Nod
   each one stands at. A soldier arriving while the gate is still open keeps it open; one
   arriving while it closes opens it again from where it is. */
void hand_door_note_tick(void)
{
    std::set<int> now;
    const float t = engine_time();
    /* (a soldier out of the gate's reach, or gone, leaves the record) */
    for (std::map<int, HandExit>::iterator x = g_handExit.begin(); x != g_handExit.end();)
        if (t - x->second.t0 >= HAND_EXIT_HOLD + HAND_EXIT_GLIDE) g_handExit.erase(x++);
        else ++x;
    for (size_t i = 0; i < g_objects.size(); i++) {
        const SimObject& s = g_objects[i];
        /* NOT A LIMBOED ONE. The engine makes the soldier the moment training starts
           (FactoryClass::Set) and he is in the dump, in limbo at no real cell, for the
           whole of it; he only stands at the door on the tick he leaves limbo. Noted
           while in limbo, he would already be "seen" by then and the gate would never
           open. */
        if (s.kind != K_INFANTRY || s.id < 0 || s.limbo)
            continue;
        now.insert(s.id);
        if (!g_handPrevValid || g_handPrevInf.count(s.id))
            continue;
        for (size_t j = 0; j < g_objects.size(); j++) {
            const SimObject& b = g_objects[j];
            if (b.kind != K_BUILDING || b.id < 0 || strcmp(b.type, "HAND"))
                continue;
            const int fw = b.fw > 0 ? b.fw : 1, fh = b.fh > 0 ? b.fh : 1;
            if (s.cx < b.cx - 1 || s.cx > b.cx + fw || s.cy < b.cy - 1 || s.cy > b.cy + fh)
                continue;
            const float u = hand_door_open(b);
            std::map<int, float>::iterator d = g_handDoor.find(b.id);
            if (d != g_handDoor.end() && t - d->second < HAND_DOOR_OPEN + HAND_DOOR_HOLD
                && t - d->second >= HAND_DOOR_OPEN)
                d->second = t - HAND_DOOR_OPEN;               /* open: held for him too */
            else if (d == g_handDoor.end() || t - d->second >= HAND_DOOR_OPEN)
                g_handDoor[b.id] = t - u * HAND_DOOR_OPEN;     /* shut or closing: opens */
            /* and he is drawn coming out through it: from just behind the gate's middle,
               set back from it toward the footprint's middle */
            float gx, gz;
            if (!g_legacy && ebld_hand_gate(b, &gx, &gz)) {
                const float dx = gx - b.wx, dz = gz - b.wz, L = sqrtf(dx * dx + dz * dz);
                if (L > 1e-3f) {
                    gx -= dx / L * HAND_EXIT_INSET;
                    gz -= dz / L * HAND_EXIT_INSET;
                }
                HandExit x;
                x.t0 = t; x.gx = gx; x.gz = gz;
                g_handExit[s.id] = x;
            }
            break;
        }
    }
    /* (one gone from the map, killed or boarded, leaves it too: his heap slot may be reused) */
    for (std::map<int, HandExit>::iterator x = g_handExit.begin(); x != g_handExit.end();)
        if (!now.count(x->first)) g_handExit.erase(x++);
        else ++x;
    g_handPrevInf.swap(now);
    g_handPrevValid = true;
}

/* Once per engine tick, after the dump: note the cells that became walls this tick. */
void wall_rise_note_tick(void)
{
    std::set<int> now;
    std::vector<int> born;
    for (size_t i = 0; i < g_walls.size(); i++) {
        const WallCell& w = g_walls[i];
        const int k = wall_key(w.x, w.y);
        now.insert(k);
        if (g_wallPrevValid && !g_wallPrevCells.count(k) && g_playerHouse[0]
            && !strcmp(w.owner, g_playerHouse))
            born.push_back((int)i);
    }
    const float t0 = engine_time();
    if (place_modern() && !born.empty() && (int)born.size() <= WALL_RISE_MAX) {
        /* the piece the player put down, if it is one of these: the line runs out from it */
        bool fromPlaced = false;
        for (size_t b = 0; b < born.size(); b++) {
            const WallCell& w = g_walls[born[b]];
            if (w.x == g_sbLastPlaceX && w.y == g_sbLastPlaceY) fromPlaced = true;
        }
        for (size_t b = 0; b < born.size(); b++) {
            const WallCell& w = g_walls[born[b]];
            const int steps = fromPlaced ? abs(w.x - g_sbLastPlaceX) + abs(w.y - g_sbLastPlaceY)
                                         : 0;
            g_wallRise[wall_key(w.x, w.y)] = t0 + WALL_RISE_STEP * (float)steps;
        }
        if (fromPlaced) g_sbLastPlaceX = g_sbLastPlaceY = -1;
    }
    /* the dust of every piece whose first course is coming up this tick: a remastered
       wall's own placement (ebld_place.h) raises it from each course as it rises, the rest
       this first course's cloud */
    if (place_modern())
        for (std::map<int, float>::const_iterator it = g_wallRise.begin();
             it != g_wallRise.end(); ++it) {
            const float t = (float)g_engineFrame - it->second;
            const int x = it->first % 4096, y = it->first / 4096;
            const WallCell* wc = NULL;
            for (size_t i = 0; i < g_walls.size() && !wc; i++)
                if (g_walls[i].x == x && g_walls[i].y == y) wc = &g_walls[i];
            if (wc && eplc_wall_dust(wc->kind, wc->icon, it->first, (float)x + 0.5f,
                                     (float)y + 0.5f, t / 15.0f, g_engineFrame))
                continue;
            if (t >= -0.5f && t < WALL_DUST_TICKS)
                wall_dust_tick(x, y, g_engineFrame);
        }
    /* forget a rise once it is over, or once its cell is no longer a wall: a remastered
       wall's placement plays longer than the first course's dust */
    const float keep = fmaxf(WALL_DUST_TICKS, 15.0f * eplc_wall_seconds()) + 1.0f;
    for (std::map<int, float>::iterator it = g_wallRise.begin(); it != g_wallRise.end();) {
        if (!now.count(it->first) || t0 - it->second > keep)
            g_wallRise.erase(it++);
        else
            ++it;
    }
    g_wallPrevCells.swap(now);
    g_wallPrevValid = true;
}

/* Where a wall cell is in its rise this frame: false while it has not started (draw
   nothing there), else true with *lift the world-unit offset to draw it at (0 when
   standing). */
bool wall_rise_lift(int x, int y, float* lift)
{
    *lift = 0.0f;
    if (g_wallRise.empty() || !place_modern()) return true;
    std::map<int, float>::const_iterator it = g_wallRise.find(wall_key(x, y));
    if (it == g_wallRise.end()) return true;
    const float t = engine_time() - it->second;
    if (t < 0.0f) return false;
    if (t >= WALL_RISE_TIME) return true;
    const float u = 1.0f - t / WALL_RISE_TIME;
    *lift = -WALL_RISE_DEPTH * u * u * u;        /* eases out: quick, then settles */
    return true;
}

int  g_playerCredits = 0;
int g_bldCellNow[C3D_MAP_MAX * C3D_MAP_MAX];
int g_bldCellPrev[C3D_MAP_MAX * C3D_MAP_MAX];
int g_bldDeadKey[C3D_MAP_MAX * C3D_MAP_MAX];
signed char g_bldCellHouseNow[C3D_MAP_MAX * C3D_MAP_MAX];
unsigned char g_bldOccNow[C3D_MAP_MAX * C3D_MAP_MAX];
signed char g_bldDeadHouse[C3D_MAP_MAX * C3D_MAP_MAX];
bool g_deathShed = true;
