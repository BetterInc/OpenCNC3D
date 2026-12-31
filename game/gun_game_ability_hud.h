#pragma once

/* GUN GAME ABILITIES, THE RENDERER'S HALF.

   The engine owns every rule and every timer (gun_game_ability_abi.h). This file owns
   what the player sees and does: the ability cameo beside the superweapon cameo, the
   twenty activation mini-games, the drawing of what the abilities do to the world and
   the minimap, and the script verbs that test all of it headless.

   EVERY MINI-GAME IS A RECOGNISER FED WITH ABSTRACT EVENTS (GaEv) ON ITS OWN CLOCK. The
   live mouse and keyboard, the gaauto / gafail script verbs and the gaselftest verb all
   reach the same decision code: nothing below asks SDL for the time or the pointer. A
   world adapter (GaWorld) answers where the player's combatant and the enemies stand on
   screen and how a screen point maps to a cell; the live adapter reads this renderer's
   objects and camera, the self test's is a fixed synthetic map.

   A FAILED, TIMED OUT OR CANCELLED TRY KEEPS THE ABILITY and blocks the next try for
   GA_RETRY_MS. Only a recognised gesture calls OpenCNC3D_Gun_Ability_Use, and a refusal
   from the engine there counts as a failed try too.

   An export the engine does not have turns the feature off rather than failing: with no
   OpenCNC3D_Gun_Ability_Held there is no cameo, with no OpenCNC3D_Gun_Effects nothing
   is drawn. OPENCNC3D_GA_FAKE=1 replaces the engine side with a local stand-in (held
   ability, flags, effects and timers set by the script verbs, or a demonstration set of
   every effect with OPENCNC3D_GA_FAKE_FX=demo) so the drawing can be looked at without a
   match. */

#include <functional>

/* ---- names ------------------------------------------------------------------------ */

extern const char* const GA_NAME[GA_COUNT];

/* Two short lines for the placeholder cameo, eight characters at most each. */
static const char* const GA_SHORT[GA_COUNT] = {
    "", "STEALTH", "CHRONO HOP", "CHRONO SWAP", "IRON CURTAIN", "OVER DRIVE", "VORTEX",
    "MINE FIELD", "HUNTER'S EYE", "DART", "CHAIN SHOCK", "EXTRA LIFE", "SMOKE",
    "DECOYS", "GIANT", "LAST LAUGH", "HOT POTATO", "BOOBY CRATE", "WORM HOLE",
    "DANCE OFF", "MIRROR"};

static const char* const GA_GAME[GA_COUNT] = {
    "", "HOLD STILL", "SLINGSHOT", "LASSO", "CRANK IT DOWN", "REV THE ENGINE", "SPIRAL",
    "PLANT THEM", "TUNE THE RADAR", "GOLF SWING", "CONNECT THE DOTS", "HEARTBEAT",
    "PAINT THE SMOKE", "SHELL GAME", "PUMP IT UP", "CUT THE RIGHT WIRE", "FLICK",
    "GIFT WRAP", "FOLD THE MAP", "ARROW FLICKS", "MIRROR DRAWING"};

static const char* const GA_HINT[GA_COUNT] = {
    "", "KEEP THE MOUSE STILL IN THE RING", "GRAB YOUR UNIT, PULL BACK, LET GO",
    "DRAW A LOOP AROUND AN ENEMY", "HAMMER SPACE", "SHAKE LEFT-RIGHT, CLICK IN THE RED",
    "DRAW AN INWARD SPIRAL, 2 TURNS", "DRAG FIVE MINES NEAR YOUR UNIT",
    "WHEEL TO TUNE, CLICK WHEN CLEAN", "CLICK THE NEEDLE ON THE NOTCH",
    "ONE STROKE THROUGH 1, 2, 3", "CLICK ON EVERY BEEP", "SCRIBBLE SMOKE ON THE MAP",
    "WATCH YOUR CARD, THEN CLICK IT", "HOLD THE BUTTON, PUMP UP 5 TIMES", "",
    "GRAB THE BOMB, FLICK AT AN ENEMY", "BOMB IN, LID ON, BOW ON TOP",
    "RIGHT-DRAG FROM ONE CELL TO ANOTHER", "FLICK THE MOUSE WITH THE ARROWS",
    "DRAW THE MIRROR IMAGE ON THE RIGHT"};

/* Each try's whole time. Every one of them is finishable in three to four seconds; the
   rest is slack, and the two that first ask for a target have more. */
static const Uint32 GA_LIMIT[GA_COUNT] = {
    0, 4000, 4500, 4500, 4500, 4500, 4500, 5000, 4500, 6000, 4000,
    4000, 4500, 5000, 4500, 5000, 4500, 5000, 4500, 4500, 7000};

/* ---- the engine glue ---------------------------------------------------------------- */

extern bool g_gaFake;            /* OPENCNC3D_GA_FAKE: the local stand-in */
extern bool g_gaFakeDemo;        /* OPENCNC3D_GA_FAKE_FX=demo */
extern int g_gaFakeHeld;
extern std::map<long long, unsigned> g_gaFakeFlags;
extern std::vector<GunEffect> g_gaFakeFx;
extern int32_t g_gaFakeTimers[GA_COUNT];
extern int g_gaFakeTps;
extern unsigned g_gaDumps;          /* object dumps seen, for the live world's cache */

void ga_env_once();

static long long ga_key(int kind, int id) { return ((long long)kind << 32) | (unsigned)id; }

int ga_dll_type(ObjKind k);

int ga_house_number(const char* name);

static void ga_house_name(int house, char* out, size_t n)
{
    if (house >= 4 && house <= 11) snprintf(out, n, "Multi%d", house - 3);
    else if (house == 0) snprintf(out, n, "GoodGuy");
    else if (house == 1) snprintf(out, n, "BadGuy");
    else snprintf(out, n, "?");
}

static int ga_held()
{
    ga_env_once();
    if (g_gaFake) return g_gaFakeHeld;
    if (!BrainGaHeld || !g_sb.GunPlayers) return GA_NONE;
    const int a = BrainGaHeld(0);
    return a > GA_NONE && a < GA_COUNT ? a : GA_NONE;
}

static bool ga_feature_on()
{
    ga_env_once();
    return g_gaFake || (g_sb.GunPlayers && BrainGaHeld && BrainGaUse);
}

static bool ga_own(const SimObject& o)
{
    return g_playerHouse[0] && !strcmp(o.house, g_playerHouse);
}

static const SimObject* ga_own_unit()
{
    for (const SimObject& o : g_objects)
        if ((o.kind == K_INFANTRY || o.kind == K_UNIT || o.kind == K_AIRCRAFT)
            && !o.limbo && o.str > 0 && !(o.gaf & GAF_DECOY) && ga_own(o)) return &o;
    return nullptr;
}

/* Remaining ticks of each effect on the local player, read once per drawn frame. */
extern int32_t g_gaTimers[GA_COUNT];
extern int g_gaTps;
extern unsigned g_gaTimerSerial;

const int32_t* ga_timers();

static bool ga_mirrored()
{
    return (g_sb.GunPlayers || g_gaFake) && ga_timers()[GA_MIRROR] > 0;
}

extern std::vector<GunEffect> g_gaFx;
extern unsigned g_gaFxSerial;

void ga_demo_effects(std::vector<GunEffect>& out);

/* SMOKE, JOINED AS THE ENGINE JOINS IT (Smoke_At). The engine reports one GFX_SMOKE per
   cell of each cloud, cloud after cloud; a cloud's cells share its owner and its remaining
   time, and two clouds that share a cell are one smoke. Each smoked cell maps to one label
   for the smoke it belongs to. */
extern std::map<long long, int> g_gaSmoke;

static long long ga_cell_key(int cx, int cy) { return ((long long)cx << 32) | (unsigned)cy; }

void ga_smoke_rebuild(const std::vector<GunEffect>& fx);

const std::vector<GunEffect>& ga_effects();

/* The smoke a cell stands in, or -1. */
static int ga_smoke_at(int cx, int cy)
{
    const auto it = g_gaSmoke.find(ga_cell_key(cx, cy));
    return it == g_gaSmoke.end() ? -1 : it->second;
}

/* SMOKE HIDES WHAT STANDS IN IT FROM A VIEWER WHOSE COMBATANT IS OUTSIDE THAT SMOKE
   (Smoked_From). Two units in the same smoke see each other, and so may fight. A smoked
   cell this viewer's labels do not know (more effects than the engine reports at once)
   is taken as hidden. */
static bool ga_smoke_hides(int cx, int cy, bool smoked)
{
    const int s = ga_smoke_at(cx, cy);
    if (s < 0) return smoked;
    const SimObject* me = ga_own_unit();
    return !me || ga_smoke_at((int)floorf(me->ex), (int)floorf(me->ez)) != s;
}

static bool ga_unitlike(const SimObject& o)
{
    return (o.kind == K_INFANTRY || o.kind == K_UNIT || o.kind == K_AIRCRAFT) && !o.limbo && o.str > 0;
}

/* ---- events, points and the world adapter ------------------------------------------- */

enum { GA_EV_MOVE, GA_EV_DOWN, GA_EV_UP, GA_EV_WHEEL, GA_EV_KEY };
struct GaEv { int type; float x, y; int button, wheel, key; Uint32 t; };
struct GaPt { float x, y; Uint32 t; };

/* ex, ez: the engine's own position in cells, which its ranges are measured from (wx, wz
   may be the smoothed drawing position). level: the target's standing, 1 for the first
   rank, 0 when unknown. potato: its player already carries a Hot Potato. */
struct GaTarget { float sx, sy, wx, wz, ex, ez; int house, id, level; bool potato; char type[16]; };

struct GaWorld {
    int fbw, fbh;
    float mx, my;                       /* where the pointer is now */
    bool unit;
    float ux, uy, uwx, uwz;             /* the player's combatant, screen and world */
    float uex, uez;                     /* and its engine position, for the engine's ranges */
    int ucx, ucy;                       /* and its cell */
    char utype[16];
    std::vector<GaTarget> enemies;      /* enemy combatants on screen */
    std::function<bool(float, float, float*, float*)> to_world;    /* screen -> cells */
    std::function<bool(float, float, float*, float*)> to_screen;   /* cells -> screen */
    std::function<bool(int, int)> on_map;
    std::function<int(float, float)> pick_enemy;                     /* index or -1 */
};

static float ga_dist(float ax, float ay, float bx, float by) { return hypotf(ax - bx, ay - by); }

/* THE ENGINE'S DISTANCE, in cells: the larger axis gap plus half the smaller, on whole
   leptons (Distance_Coord). Every range the engine checks an activation against is this
   measure, not a straight line, so a game that promises "in range" measures it the same
   way: a straight line accepts cells the engine refuses about 27 degrees off an axis. */
static float ga_engine_dist(float ax, float az, float bx, float bz)
{
    const int dx = abs((int)lroundf(ax * 256.0f) - (int)lroundf(bx * 256.0f));
    const int dz = abs((int)lroundf(az * 256.0f) - (int)lroundf(bz * 256.0f));
    return (float)(dx > dz ? dx + dz / 2 : dz + dx / 2) / 256.0f;
}

/* The engine's limits, in cells (gun_game_ability.cpp: HopRange, SwapRange and MineRange,
   each plus half a cell). The swap keeps a quarter cell in hand, because the engine checks
   it again when the event runs and either unit may have moved by then. */
static const float GA_HOP_RANGE = 8.5f, GA_SWAP_RANGE = 10.25f, GA_MINE_RANGE = 4.5f;

static float ga_wrap(float a)
{
    while (a > (float)M_PI) a -= 2.0f * (float)M_PI;
    while (a < -(float)M_PI) a += 2.0f * (float)M_PI;
    return a;
}

static float ga_length(const std::vector<GaPt>& p)
{
    float l = 0;
    for (size_t i = 1; i < p.size(); ++i) l += ga_dist(p[i - 1].x, p[i - 1].y, p[i].x, p[i].y);
    return l;
}

std::vector<GaPt> ga_resample(const std::vector<GaPt>& in, float step);

std::vector<GaPt> ga_resample_n(const std::vector<GaPt>& in, int n);

float ga_turning(const std::vector<GaPt>& p);

bool ga_inside(const std::vector<GaPt>& poly, float x, float y);

bool ga_is_loop(const std::vector<GaPt>& raw, float s, float* cx, float* cy);

bool ga_is_spiral(const std::vector<GaPt>& raw, float s, float* ex, float* ey);

std::vector<GaPt> ga_normalize(std::vector<GaPt> p);

float ga_shape_dist(const std::vector<GaPt>& a, const std::vector<GaPt>& b);

/* ---- one try ------------------------------------------------------------------------ */

enum { GA_RUNNING = 0, GA_DONE = 1, GA_FAILED = -1, GA_CANCELLED = -2 };

struct GaGame {
    int id, phase, result;
    Uint32 t0, now, limit;
    std::mt19937 rng;
    char why[48];
    char flash[40];
    Uint32 flash_t;
    bool flash_bad;
    float mx, my;
    bool ldown, rdown;
    std::vector<GaPt> stroke;
    bool drawing;
    /* what a success hands the engine */
    int house, tid;
    float twx, twz;
    int ncells;
    int16_t cells[2 * GA_MAX_CELLS];
    /* each game's own state: what every field means is said where the game uses it */
    float v, ax, ay, bx, by;
    int count, step, sel, carry, lastdir;
    Uint32 mark, mark2;
    float nx[6], ny[6];
    int perm[6], swaps[8][2], dir[4];
    bool flag;
    std::vector<GaPt> shape, recent;
    char clue[48];
    int colour[3];
};

extern GaGame g_gaTmpl;   /* a default-built game, copied over a fresh one */

struct GaPanel { int s, x, y, w, h; float ax, ay, aw, ah; bool map; };

bool ga_map_phase(const GaGame& g);

static int ga_scale(int fbw, int fbh) { return std::max(1, std::min(fbw / 360, fbh / 270)); }

GaPanel ga_panel(const GaGame& g, int fbw, int fbh);

static void ga_at(const GaPanel& p, float u, float v, float* x, float* y)
{
    *x = p.ax + u * p.aw;
    *y = p.ay + v * p.ah;
}

static void ga_uv(const GaPanel& p, float x, float y, float* u, float* v)
{
    *u = (x - p.ax) / p.aw;
    *v = (y - p.ay) / p.ah;
}

static void ga_flash(GaGame& g, const char* text, bool bad)
{
    snprintf(g.flash, sizeof g.flash, "%s", text);
    g.flash_t = g.now;
    g.flash_bad = bad;
}

static void ga_end(GaGame& g, int result, const char* why)
{
    if (g.result != GA_RUNNING) return;
    g.result = result;
    snprintf(g.why, sizeof g.why, "%s", why ? why : "");
}

static float ga_frand(GaGame& g, float lo, float hi)
{
    return lo + (hi - lo) * (float)(g.rng() % 100000u) / 100000.0f;
}

/* Wires: three of these four, each shown in its own ink. */
static const char* const GA_WIRE_NAME[4] = {"RED", "BLUE", "GREEN", "YELLOW"};
static const float GA_WIRE_RGB[4][3] = {{0.90f, 0.20f, 0.16f}, {0.25f, 0.45f, 0.95f},
                                        {0.25f, 0.80f, 0.30f}, {0.95f, 0.85f, 0.20f}};
static const char* const GA_SIDE_NAME[3] = {"LEFT", "MIDDLE", "RIGHT"};
static const float GA_WIRE_U[3] = {0.25f, 0.5f, 0.75f};

/* Shell game: the timeline. */
static const Uint32 GA_SHELL_SHOW = 800, GA_SHELL_SWAP = 300, GA_SHELL_SWAPS = 5;
static Uint32 ga_shell_ready() { return GA_SHELL_SHOW + 200 + GA_SHELL_SWAP * GA_SHELL_SWAPS; }

/* Heartbeat: when the beeps fall, evenly, and how early and how late a click still counts.
   The late side is the wider one: a hand that answers the beep it hears is a reaction time
   and the sound's own delay behind the beat, and the trace shows every spike coming. */
static const Uint32 GA_BEAT[3] = {900, 1700, 2500};
static const Uint32 GA_BEAT_EARLY = 200, GA_BEAT_LATE = 380;

/* Dance off: when each arrow shows and for how long it waits. */
static Uint32 ga_arrow_at(int k) { return 500 + 700u * (Uint32)k; }
static const Uint32 GA_ARROW_WINDOW = 650;
static const float GA_DIR_X[4] = {0, 0, -1, 1}, GA_DIR_Y[4] = {-1, 1, 0, 0};   /* up down left right */

/* Gift wrap: where the three pieces wait and where each must go, as area fractions. */
static const float GA_GIFT_ITEM_U = 0.14f, GA_GIFT_ITEM_V[3] = {0.18f, 0.50f, 0.82f};
static const float GA_GIFT_ZONE[3][4] = {{0.56f, 0.52f, 0.86f, 0.96f},    /* bomb: in the box */
                                         {0.52f, 0.32f, 0.90f, 0.52f},    /* lid: on top of it */
                                         {0.60f, 0.04f, 0.82f, 0.32f}};   /* bow: on the lid */
static const char* const GA_GIFT_NAME[3] = {"BOMB", "LID", "BOW"};

static void ga_card_slot(const GaPanel& p, int slot, float* x, float* y)
{
    ga_at(p, 0.2f + 0.3f * slot, 0.5f, x, y);
}

void ga_card_pos(const GaGame& g, const GaPanel& p, int c, Uint32 t, float* x, float* y);

static float ga_golf_needle_at(const GaGame& g, Uint32 t)
{
    const float f = fmodf((float)(std::max(t, g.mark) - g.mark) / 1400.0f, 1.0f);
    return f < 0.5f ? f * 2.0f : 2.0f - f * 2.0f;
}

static float ga_golf_needle(const GaGame& g) { return ga_golf_needle_at(g, g.now); }

/* THE CLICK IS JUDGED AGAINST THE NEEDLE THE PLAYER SAW. A drawn frame reaches the screen a
   frame or two after it was drawn, and the click is read at the next poll after that, so
   the needle is read GA_GOLF_LAG earlier than the click arrived, and the notch counts a
   little wider than it is drawn. */
static const Uint32 GA_GOLF_LAG = 30;
static const float GA_GOLF_TOLERANCE = 0.07f;

void ga_mirror_shape(GaGame& g);

void ga_begin(GaGame& g, int id, const GaWorld& w, Uint32 t, unsigned seed);

static void ga_set_cell(GaGame& g, int i, int cx, int cy)
{
    g.cells[2 * i] = (int16_t)cx;
    g.cells[2 * i + 1] = (int16_t)cy;
}

static bool ga_cell_at(const GaWorld& w, float x, float y, int* cx, int* cy)
{
    float wx, wz;
    if (!w.to_world(x, y, &wx, &wz)) return false;
    *cx = (int)floorf(wx);
    *cy = (int)floorf(wz);
    return w.on_map(*cx, *cy);
}

float ga_hop_landing(const GaWorld& w, float wx, float wz, int* cx, int* cy);

static bool ga_hop_too_short(const GaWorld& w, float len, int cx, int cy)
{
    return len < 1.0f || (cx == (int)floorf(w.uex) && cy == (int)floorf(w.uez));
}

/* A mine is in reach when the engine's measure from the combatant to the cell's centre is
   inside MineRange and a half. */
static bool ga_mine_in_reach(const GaWorld& w, int cx, int cy)
{
    return ga_engine_dist(w.uex, w.uez, cx + 0.5f, cy + 0.5f) <= GA_MINE_RANGE;
}

static void ga_take_target(GaGame& g, const GaTarget& t)
{
    g.house = t.house;
    g.tid = t.id;
    g.twx = t.wx;
    g.twz = t.wz;
}

void ga_tick(GaGame& g, const GaWorld& w, Uint32 t);

void ga_event(GaGame& g, const GaWorld& w, const GaEv& ev);

/* ---- drawing a game ------------------------------------------------------------------ */

void ga_quad_line(float x0, float y0, float x1, float y1, float width, float r, float g, float b, float a);

static void ga_ring(float cx, float cy, float rad, float width, float r, float g, float b, float a, int seg = 40)
{
    for (int i = 0; i < seg; ++i) {
        const float a0 = 2.0f * (float)M_PI * i / seg, a1 = 2.0f * (float)M_PI * (i + 1) / seg;
        ga_quad_line(cx + cosf(a0) * rad, cy + sinf(a0) * rad, cx + cosf(a1) * rad, cy + sinf(a1) * rad, width, r, g, b, a);
    }
}

void ga_disc(float cx, float cy, float rad, float r, float g, float b, float a, int seg = 28);

static void ga_strip(const std::vector<GaPt>& p, float width, float r, float g, float b, float a)
{
    for (size_t i = 1; i < p.size(); ++i) ga_quad_line(p[i - 1].x, p[i - 1].y, p[i].x, p[i].y, width, r, g, b, a);
}

void ga_ground_ring(const GaWorld& w, float wx, float wz, float radius, float width,
                           float r, float g, float b, float a, float spin = 0, bool dashed = false);

void ga_ground_range(const GaWorld& w, float wx, float wz, float range, float width,
                            float r, float g, float b, float a);

static void ga_text_c(float cx, float y, const char* text, int s, float r, float g, float b)
{
    sb_text(cx - sb_text_w(text, s) * 0.5f, y, text, s, r, g, b);
}

void ga_cell_box(const GaWorld& w, int cx, int cy, float r, float g, float b, float a);

static void ga_well(float x0, float y0, float x1, float y1, int s)
{
    sb_rect(x0, y0, x1, y1, 0.10f, 0.09f, 0.07f, 1);
    sb_frame(x0, y0, x1, y1, 0.42f, 0.36f, 0.27f, 1);
    (void)s;
}

void ga_draw_unit_cameo(const char* type, float x0, float y0, float x1, float y1);

void ga_draw_game(const GaGame& g, const GaWorld& w);

/* ---- the auto player: a correct, or a deliberately wrong, gesture ------------------------
   It plays the game the way a hand would: pointer moves, presses and releases, the wheel
   and the keys, each at its own time, through ga_event. Where a real player reacts to what
   is on screen (the rev needle, the golf needle, the static) it reads the same state the
   panel draws. It never writes a game's result itself. */

struct GaQueue {
    std::vector<GaEv> ev;
    void at(Uint32 t, int type, float x, float y, int button = 0, int wheel = 0, int key = 0)
    {
        ev.push_back({type, x, y, button, wheel, key, t});
    }
    void drag(Uint32 t, float x0, float y0, float x1, float y1, Uint32 dur, int button = 1, int steps = 10)
    {
        at(t, GA_EV_MOVE, x0, y0);
        at(t, GA_EV_DOWN, x0, y0, button);
        for (int i = 1; i <= steps; ++i) {
            const float f = (float)i / steps;
            at(t + dur * i / steps, GA_EV_MOVE, x0 + (x1 - x0) * f, y0 + (y1 - y0) * f);
        }
        at(t + dur, GA_EV_UP, x1, y1, button);
    }
    void stroke(Uint32 t, const std::vector<GaPt>& pts, Uint32 dur, int button = 1)
    {
        if (pts.empty()) return;
        at(t, GA_EV_MOVE, pts[0].x, pts[0].y);
        at(t, GA_EV_DOWN, pts[0].x, pts[0].y, button);
        for (size_t i = 1; i < pts.size(); ++i)
            at(t + (Uint32)(dur * i / pts.size()), GA_EV_MOVE, pts[i].x, pts[i].y);
        at(t + dur, GA_EV_UP, pts.back().x, pts.back().y, button);
    }
    void click(Uint32 t, float x, float y, int button = 1)
    {
        at(t, GA_EV_MOVE, x, y);
        at(t, GA_EV_DOWN, x, y, button);
        at(t + 30, GA_EV_UP, x, y, button);
    }
};

int ga_nearest_enemy(const GaWorld& w, float range);

void ga_circle_pts(std::vector<GaPt>& out, float cx, float cy, float r, float turns, float r_end, int n, float phase = 0);

void ga_auto_plan(const GaGame& g, const GaWorld& w, bool good, GaQueue& q);

extern Uint32 g_gaNextReact;

void ga_auto_react(GaGame& g, const GaWorld& w, bool good, GaQueue& q, Uint32 t);

void ga_drive(GaGame& g, const std::function<GaWorld()>& world, bool good, Uint32 stop_ms);

/* ---- the self test's world ------------------------------------------------------------ */

GaWorld ga_world_fake(int fbw, int fbh);

/* Every recogniser, against a correct and a wrong gesture on the synthetic map, each on
   twelve seeds (the random parts: nodes, notch, station, wires, cards, arrows, squiggle).
   A good run must end DONE with a sensible target or cells on every seed; a bad run must
   not end DONE on any. */
static const unsigned GA_SELFTEST_SEEDS = 12;
int ga_selftest();

/* ---- the live adapter ------------------------------------------------------------------ */

static bool ga_combatant(const SimObject& o)
{
    return (o.kind == K_INFANTRY || o.kind == K_UNIT || o.kind == K_AIRCRAFT)
        && !o.limbo && o.str > 0 && !o.dying;
}

static void ga_screen_of(const SimObject& o, int fbw, int fbh, float* x, float* y)
{
    world_to_screen(o.wx, terrain_y(o.wx, o.wz) + alt_lift(o) + 0.25f, o.wz, fbw, fbh, x, y);
}

int ga_house_level(const char* house);

GaWorld ga_world_live(int fbw, int fbh);

/* ---- the live controller --------------------------------------------------------------- */

struct GaHud {
    bool open;
    GaGame g;
    Uint32 blocked_until;
    /* THE LAST ABILITY HANDED TO THE ENGINE, until the engine answers. Use only queues
       it: the engine checks every rule again when the lockstep event runs and may keep it
       then (the target dodged or moved away, nowhere to land, no room). Held is the
       answer. While it is pending the cameo says SENT and the same try is not offered
       again; the success sound waits for the ability to leave Held. sent_frame: the
       engine frame it was sent on, which the wait is counted in, so a peer that holds
       the match back does not run the clock out. */
    bool pending;
    int sent_id, sent_frame;
    char toast[64];
    Uint32 toast_at;
    bool toast_bad;
    int beeps;
    /* the mouse buttons the open game has seen go down: a release it never saw the press
       of (the click on the cameo that opened it) is not the game's */
    unsigned buttons;
    /* the combatant the game was opened for; another one (a death, a respawn) ends it */
    int unit_kind, unit_id;
};
extern GaHud g_ga;

/* How long a sent activation may wait for its event, in seconds of game time. */
static const int GA_SENT_SECONDS = 3;

static bool ga_open() { return g_ga.open; }
static bool ga_takes_keys() { return g_ga.open && g_ga.g.id == GA_IRON_CURTAIN; }

static void ga_sound(const char* name)
{
    if (g_au) cnc_audio_play_named(g_au, name, MIX_BUS_FX, MIX_UNITY, 0, 200);
}

static void ga_toast(const char* text, bool bad, Uint32 now)
{
    snprintf(g_ga.toast, sizeof g_ga.toast, "%s", text);
    g_ga.toast_at = now;
    g_ga.toast_bad = bad;
}

bool ga_use_now(const GaGame& g);

/* The live world, built once per drawn frame and once per object dump rather than for
   every pointer move: ga_frame, the panel and the events of one frame share it. */
extern GaWorld g_gaWorld;
extern unsigned g_gaWorldSerial, g_gaWorldDump;
extern int g_gaWorldW, g_gaWorldH;

const GaWorld& ga_world_frame(int fbw, int fbh);

void ga_settle(Uint32 now);

/* A GAME THE PLAYER DID NOT END: the match is over, the ability was replaced, the
   combatant died or was frozen, or a dialog took the screen. It closes with no retry
   pause and no verdict, because nothing was tried. */
static void ga_close_quiet(const char* why)
{
    if (!g_ga.open) return;
    g_ga.open = false;
    printf("GAHUD|close|id=%d|name=%s|why=%s\n", g_ga.g.id, GA_NAME[g_ga.g.id], why);
    fflush(stdout);
}

void ga_poll_sent(Uint32 now);

/* Why a try cannot start or go on right now, or null. The engine refuses any activation
   while the combatant is dead or respawning, and while Dance Off holds it frozen. The
   stand-in (OPENCNC3D_GA_FAKE) has no engine to refuse and is never stopped here. */
static const char* ga_unable()
{
    if (g_gaFake) return nullptr;
    if (!ga_own_unit()) return "no unit";
    if (ga_timers()[GA_DANCE_OFF] > 0) return "frozen";
    return nullptr;
}

static void ga_cancel(Uint32 now)
{
    if (!g_ga.open) return;
    ga_end(g_ga.g, GA_CANCELLED, "CANCELLED");
    ga_settle(now);
}

void ga_auto(int fbw, int fbh, bool good, Uint32 stop_ms);

/* Mirrored controls: a map click lands mirrored about the combatant's screen column. */
static float ga_mirror_col(float col, int fbw, int fbh)
{
    float ux, uy;
    const SimObject* me = ga_own_unit();
    if (!me) return col;
    ga_screen_of(*me, fbw, fbh, &ux, &uy);
    return std::max(0.0f, std::min((float)fbw - 1.0f, 2.0f * ux - col));
}

/* ---- the cameo ---------------------------------------------------------------------- */

struct GaCameo { int w, h; std::vector<unsigned char> rgba; };
extern std::vector<GaCameo> g_gaCameo;
extern bool g_gaCameoTried;
extern GLuint g_gaCameoTex;
extern int g_gaCameoUp;

void ga_cameo_load();

void ga_draw_cameo(int id, float x0, float y0, int s);

/* ---- the effects, in the world --------------------------------------------------------- */

static void ga_world_pt(const GunEffect& e, bool second, float* wx, float* wz)
{
    *wx = (second ? e.x2 : e.x) / 256.0f;
    *wz = (second ? e.y2 : e.y) / 256.0f;
}

void ga_seat_name_of_house(int house, char* out, size_t n);

static void ga_bomb_icon(float x, float y, float fs, float pulse)
{
    ga_disc(x, y, 7.0f * fs, 0.10f, 0.09f, 0.08f, 1);
    ga_ring(x, y, 7.0f * fs, 1.0f * fs, 0.95f, 0.55f, 0.30f, 1);
    ga_quad_line(x + 4 * fs, y - 5 * fs, x + 7 * fs, y - 9 * fs, 2.0f * fs, 0.85f, 0.75f, 0.45f, 1);
    ga_disc(x + 7 * fs, y - 9 * fs, (1.5f + 1.5f * pulse) * fs, 1.0f, 0.7f, 0.2f, 1);
}

extern std::map<int, int> g_gaAnnounceSeen;   /* owner * 64 + ability -> engine frame of use */

std::map<std::string, int> ga_potato_ticks(const std::vector<GunEffect>& fx, std::vector<const GunEffect*>* loose);

GaWorld ga_world_view(int fbw, int fbh);

void ga_draw_world(int fbw, int fbh);

void ga_draw_banners(int fbw, int fbh);

/* The open game's panel. True when one was drawn (the caller puts the cursor on top). */
static bool ga_draw_panel(int fbw, int fbh)
{
    ga_draw_banners(fbw, fbh);
    if (!g_ga.open || g_gameOver.valid) return false;
    ga_draw_game(g_ga.g, ga_world_frame(fbw, fbh));
    return true;
}

/* ---- the minimap -------------------------------------------------------------------- */

/* ---- the script verbs ---------------------------------------------------------------- */

bool ga_script_verb(const char* cmd, const char* arg, int fbw, int fbh, int* fails);
