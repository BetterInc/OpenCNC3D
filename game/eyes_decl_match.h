/* eyes_decl_match.h -- types, shared variables and functions of the game view.
   Part of eyes_internal.h, which includes these headers in the order they need. */
#ifndef EYES_DECL_MATCH_H
#define EYES_DECL_MATCH_H

/* ---------------------------------------------------------------------------------- *
 *  THE VISUALS AND INPUT PRESET, REMEMBERED FROM THE PAUSE DIALOG TOO.
 *
 *  Measured before this existed: fx_save had exactly three callers, the F5 panel's SAVE
 *  button, the gfxsave script verb and the main menu's Visuals screen. The IN-MISSION
 *  pause dialog was not among them, so a Swapped Mouse Buttons set from the pause menu was
 *  already lost on quit. This is that write, built exactly like the game controls one
 *  beside it: opt-in by path, compared against a baseline, one memcmp a frame.
 *
 *  IT CARRIES ONE GUARD THE CONTROLS SYNC DOES NOT NEED. fx_panel.h's fxp_set_from_x
 *  writes straight into g_fx on every motion event, so a bare "write whenever g_fx
 *  changed" would rewrite the file once per frame for the length of a slider drag and make
 *  the panel's own SAVE button decoration. While the panel is open this ADOPTS the current
 *  state as its baseline and writes nothing. */
extern char g_visCfgPath[512];
extern FxState g_visOnDisk;
extern bool g_visHaveBaseline;

/* Take what is in memory now to be what is on disc. Called by the two paths that write the
   file for themselves, so the sync does not write the same bytes a second time a frame
   later. A no-op when remembering is off. */
static void opt_visuals_adopt(void)
{
    if (!g_visCfgPath[0]) return;
    g_visOnDisk = g_fx;
    g_visHaveBaseline = true;
}

/* Set while the graphics mode wipe is drawing another mode for one hidden frame to warm
   it up (gmwipe_mod.h). That mode is not the player's choice, so it is never written. */
extern int g_gmwWarming;

void opt_visuals_sync(void);

/* BOTH FILES, ONE CALL, so a caller cannot remember one and forget the other. */
static void opt_settings_sync(void)
{
    opt_controls_sync();
    opt_visuals_sync();
}

/* Open it. The settings survive between openings, so this only resets the page and
   the selection; dopt_open does that and keeps DOPT_Settings alone. */
/* --autoesc and --autoplay leave the mission the way a player now has to: ESC, then
   Abort Mission. Pushing a real ESC and then a real click on the button rectangle the
   dialog itself reports keeps them honest instruments rather than back doors, and it
   means every scripted departure is also a test of the pause dialog.
     0 idle, 1 ESC pushed and waiting for the dialog, 2 the click is on its way. */
extern int g_autoLeave;

void opt_push_abort_click(float mscaleX, float mscaleY, int item, const char* what);

/* ---- THE VISUALS PAGES AND THE POST CHAIN -----------------------------------------
 *
 *  dosopt.c is plain C in its own translation unit and cannot see g_fx, which is a C++
 *  static. So the dialog holds a DOPT_Visuals -- the graphics mode in use, each of the
 *  three modes' own settings, and the global display rows -- and the functions below are
 *  the only place that knows what any of them mean. Same seam the volume sliders already
 *  use.
 *
 *  CLASSIC IS NOT "the chain with everything unticked". It switches the whole chain off,
 *  so with its shipped settings it is byte for byte the picture this project shipped
 *  before any of it existed. Unticking every box under ENHANCED leaves the chain running
 *  and doing nothing, which is nearly the same picture and not the same thing.
 *
 *  SUPERSAMPLING IS A FLOAT WEARING A CHECKBOX. The scale a player switches off has to
 *  come back when they switch it on, so the last non-1.0 value is remembered here rather
 *  than reset to a default that would silently overwrite what they tuned in the F5
 *  panel or loaded from their own preset. */

/* THE RESOLUTION LIST'S SOURCE. What the display said the last time the list was built,
   kept so the apply can resolve the Desktop entry and the readout can say what the list
   was built from. g_resInject is a display a script hands in through `optres inject`, so
   a gate can build the list for a display this machine does not have; while it is set it
   stands in for SDL in every place the list or the desktop's size is read. */
extern FS_ModeInfo g_resInfo;
struct g_resInject_t {
    int on;
    int deskw, deskh, usablew, usableh;
    int n;
    int mw[DOPT_RES_MAX * 2], mh[DOPT_RES_MAX * 2];
};
extern g_resInject_t g_resInject;

/* THE DESKTOP'S SIZE AND ITS USABLE ROOM, from the last list built (or the injected
   display), so the apply and the seed agree on what "the desktop's" means. */
static void res_desktop(int* dw, int* dh, int* uw, int* uh)
{
    *dw = g_resInfo.deskw;
    *dh = g_resInfo.deskh;
    *uw = g_resInfo.usablew;
    *uh = g_resInfo.usableh;
}

void vis_seed_res(DOPT_Visuals* v);

/* THE ADVANCED PAGE'S PER-MODE CHECKBOXES AND THE FxState ROWS THEY ARE. The four drop
   rows and supersampling are not in here: each needs more than a copy (see the two
   functions below). */
static const struct { int elem; int fxr; } VIS_FXR[] = {
    { DOPT_VE_SMOOTH,    FXR_SMOOTH },   { DOPT_VE_NEWHUD,    FXR_NEWHUD },
    { DOPT_VE_BILINEAR,  FXR_BILINEAR }, { DOPT_VE_WATER,     FXR_WATER },
    { DOPT_VE_TREES,     FXR_TREES },    { DOPT_VE_TIB3D,     FXR_TIB3D },
    { DOPT_VE_GAMMA,     FXR_GAMMA },    { DOPT_VE_SHADOWS,   FXR_SHADOWS },
    { DOPT_VE_OCCLUSION, FXR_AO },       { DOPT_VE_LIGHT,     FXR_LIGHT },
    { DOPT_VE_BLOOM,     FXR_BLOOM },    { DOPT_VE_GRADE,     FXR_GRADE },
    { DOPT_VE_CRT,       FXR_CRT },      { DOPT_VE_NEWAUDIO,  FXR_NEWAUDIO },
    { DOPT_VE_GRASS,     FXR_GRASS },    { DOPT_VE_FOLIAGE,   FXR_FOLIAGE },
    { DOPT_VE_ROCKS,     FXR_ROCKS },    { DOPT_VE_SOLDIERS,  FXR_EINF },
    { DOPT_VE_MODELS,    FXR_MODELS },   { DOPT_VE_UVFX,      FXR_UVFX },
    { DOPT_VE_PATCHES,   FXR_PATCHES },  { DOPT_VE_RELIEF,    FXR_RELIEF },
    { DOPT_VE_POINTER,   FXR_POINTER },
};

static int vis_clampi(float v, int lo, int hi)
{
    const int i = (int)(v + 0.5f);
    return i < lo ? lo : (i > hi ? hi : i);
}

void prof_from_rows(DOPT_Profile* p, const float* rows, int mode);

void rows_from_prof(float* r, const DOPT_Profile* p, float ss_was);

/* THE DIALOG, SEEDED FROM THE DIALS. The mode is read off the two switches that decide it
   (fx_mode_of). Each mode's settings come from its own entry in FxState::mode_row, and the
   mode in use then takes the LIVE fields over its entry, because those are its truth: the
   F5 panel writes them directly. Classic is the exception, for the reason mode_row's own
   comment gives. */
bool ra2d_load_terrain(void);   /* dosclassic_mod.h */
static int ra3d_enh_available(void);   /* ra3d_terrain.h */
void vis_from_fx(DOPT_Visuals* v);

/* THE GAMEPLAY PAGE'S OWN SEED AND ITS OWN APPLY, a pair of their own rather than two more
   fields on the visuals block ON PURPOSE. CLASSIC governs the PICTURE; how the game is
   driven stays the player's, and with a separate struct behind a separate callback the
   visuals arm below cannot reach these two even by accident. It used to, and the cost was
   measured: with a customised mouse setting on disc, choosing CLASSIC rewrote
   opencnc3d-fx.cfg with the shipped one. */
static void gp_from_fx(DOPT_Gameplay* g)
{
    g->on[DOPT_G_MOUSE]    = fx_mouse_scheme(&g_fx);
    g->on[DOPT_G_RPUSH]    = g_fx.right_drag_scroll ? 1 : 0;
    g->on[DOPT_G_CASHTICK] = g_fx.cash_tick ? 1 : 0;
    g->on[DOPT_G_WASD]     = g_fx.wasd_scroll ? 1 : 0;
    g->bright   = (int)(g_fx.pic_bright + 0.5f);
    g->contrast = (int)(g_fx.pic_contrast + 0.5f);
    g->colour   = (int)(g_fx.pic_colour + 0.5f);
    g->bars     = (int)(g_fx.hb_mode + 0.5f);
    g->quiet    = g_fx.quiet_queue ? 1 : 0;
    g->large    = g_fx.classic_large ? 1 : 0;
    g->help     = g_fx.hover_help ? 1 : 0;
    g->fps      = dopt_fps_step((int)(g_fx.fps_limit + 0.5f));
}

void opt_apply_gameplay(void* user, const DOPT_Gameplay* g);

/* Defined beside confine_automated, which this is a question to. */
static bool opt_run_is_automated(void);

void opt_apply_display(const DOPT_Visuals* v);

void vis_push_mode(void);

void opt_apply_visuals(void* user, const DOPT_Visuals* v);

void opt_reset_visuals(void* user, DOPT_Visuals* v, int mode);

/* SPACE cycles the graphics mode behind an energy line. Here, after the Visuals screen's
   own seed and apply, which it switches through. */
#include "gmwipe_mod.h"

/* ------------------------------------------------------------------------------------ *
 *  THE JUKEBOX'S HOST SIDE.
 *
 *  sounddlg.cpp fills its list from ThemeClass: every theme where Theme.Is_Allowed(),
 *  with Track_Length and Full_Name. Our equivalent table is audio/sfxtable.c, generated
 *  from theme.cpp's own _themes[] -- the score name comes from CONQUER.ENG through the
 *  TXT_THEME_* number, exactly as ThemeClass::Full_Name resolves it.
 *
 *  IS_ALLOWED, and this is the one judgement here. theme.cpp gates a track on the
 *  scenario number the campaign has reached, so on the console the list grows as you
 *  play. The renderer is not always in a campaign -- Test Map and Special Ops are not --
 *  and a jukebox that hides most of the score because you opened it from a skirmish is a
 *  worse thing than one that offers what is on the disc. So the rule here is the table's
 *  own `normal` flag, which is theme.cpp's Normal field: it excludes exactly the three
 *  that are not music you would choose (the two win/lose stingers and the map loop).
 *  Registered in known-gap notes.
 *
 *  AND ONLY WHAT IS ON THE DISC. The score is an optional download, so a folder may hold
 *  all of it, part of it or none of it, and a row whose track is missing is a button that
 *  does nothing when it is pressed. Each theme is offered only when the audio bank has its
 *  file, in both modules (this used to be asked for Red Alert alone). With nothing
 *  installed, or no audio at all, the list is empty and the page draws its one line
 *  saying so, with Play disabled. JUKEBOX|tracks= goes out each time the list is built,
 *  for the gates.
 * ------------------------------------------------------------------------------------ */
extern std::vector<DOPT_Track> g_jbTracks;

void jb_build_list(void);

int jb_playing_row(void);

void opt_jukebox(void* user, int verb, int arg);

/* ====================================================================================
 *  THE CHEAT SWITCHES
 *
 *  Five toggles that exist to make testing quick: money, instant build, the whole build
 *  list, the shroud, and immunity. Four of them are the ENGINE'S OWN testing interface
 *  and cost nothing but the call. The fifth, fog of war, is ours, because the shroud the
 *  player sees is drawn here from the engine's per-cell visibility rather than by the
 *  engine itself, so switching it off is a decision this side makes.
 *
 *  They are applied EVERY TICK rather than once when the dialog closes, because three of
 *  them are not states the engine holds: topping up money, finishing production and
 *  healing are things that have to keep happening. The two that ARE states, the build
 *  list and the shroud, are sent only when they change, which matters for the build list
 *  because the engine's request TOGGLES it rather than setting it.
 * ==================================================================================== */
extern DOPT_Cheats g_cheats;
extern bool g_cheatsInit;
/* NOTHING IS APPLIED UNTIL THE MENU HAS BEEN OPENED, and that is not a detail.
   Two of the five switches ship ON, because ON is what those two mean in an ordinary
   game for one of them and what a tester wants for the other. But a switch that is on
   before anybody asked for it is not a default, it is a change to the game: applied from
   the first tick of every run, an invincible player silently altered every campaign
   mission and every headless gate, and one gate went red because a fight it measures
   stopped killing anybody.
   So the switches hold their values from the start, and start ACTING the moment the
   player opens the menu. A cheat menu nobody has opened is not cheating. */
extern bool g_cheatsArmed;
/* Set when --noshroud was passed, so the cheat switch never turns the shroud back on
   under a caller who asked for it off. Gates rely on that flag. */
extern bool g_shroudCLIOff;
void cheat_fog_sync(void);
/* What we last told the engine, so a toggle-style request is only sent on a change.
   THESE START AT THE ENGINE'S OWN FRESH STATE, not at "unknown". The build list request
   FLIPS the flag rather than setting it, so a tracker that starts at "never sent" sends
   one on the first tick and unlocks the build list nobody asked to unlock. A house is
   constructed with the flag clear and the shroud starts on, so those are the values. */
extern int g_cheatTechSent;
extern int g_cheatFogSent;
/* Immunity is a state the ENGINE holds, so like the two above it is only sent on a
   change. It is cleared when a scenario is cleared, so this starts at off. */
extern int g_cheatInvulnSent;
/* Build Anywhere's shadow. Same job as the four above: the switch is pushed to the
   brain only when it CHANGES, so a menu left open does not re-send it every tick. */
extern int g_cheatBuildAnySent;
/* Super weapons are re-asserted every tick while on, so this only tracks whether the
   OFF request still needs sending. */
extern int g_cheatSuperSent;

/* Money is topped up to this and never allowed to fall far below it. High enough that
   nothing in the build list is ever unaffordable, low enough to stay well inside the
   engine's own credit arithmetic. */
#define CHEAT_MONEY_FLOOR 30000

static void cheat_defaults_once(void)
{
    if (!g_cheatsInit) {
        dopt_cheats_defaults(&g_cheats);
        g_cheatsInit = true;
    }
}

static void cheat_apply(void* user, const DOPT_Cheats* c)
{
    (void)user;
    if (c) g_cheats = *c;
    g_cheatsInit = true;
}

/* THE FREE INFANTRY RULE, sent to the brain when it changes. On under Experimental Art
   with its own EXPERIMENTAL row, OFF IN A MATCH whatever the panel says: it changes where
   soldiers are, so every peer would have to agree on it before the first tick, and the
   lobby does not carry it yet. A switch flipped mid-mission takes effect at the next leg a
   soldier starts, which is the same thing a new order does. */
extern int g_freeInfSent, g_fastShellSent;
void freeinf_tick(void);

/* The five-cell Dawn network rule is shared by every peer, independent of their
   graphics mode. Offline placement continues to follow the selected style. */
#define WALL_FILL_REACH 5
extern int g_wallFillSent;
static int place_wall_reach(void)
{
    return (BrainSetWallFill && (nm_active() ? !g_raModule : place_modern())) ? WALL_FILL_REACH : 0;
}
void wallfill_tick(void);

void cheat_tick(void);

void cheat_post_advance(void);

/* ==================================================================================== *
 *  THE NETWORK MATCH'S CONTACT WITH THE ENGINE (Phase 3)
 *
 *  One turn per engine tick. Before the advance: drain this machine's pending orders out
 *  of the brain (the clicks since the last tick, already turned into EventClass orders by
 *  the lockstep re-routing), hand them to the scheduler stamped LS_MAX_AHEAD turns ahead,
 *  send the packet; then, once every seat has reported the executing turn, post that
 *  turn's orders from both seats into the brain in seat order and advance. The brain
 *  executes each order on the frame it was stamped for, which is the same frame on every
 *  peer, which is the whole of lockstep.
 * ==================================================================================== */
extern int g_netTurnBegun;   /* this tick's orders are drained and sent */
extern int g_netArmed;       /* this tick's turn has run and the advance may follow */

int net_drain_cb(void* user, void* out, int max, int frame_delay);
static int net_post_cb(void* user, const void* event)
{
    (void)user;
    return BrainPostEvent ? BrainPostEvent(event) : 0;
}

/* One step of the turn: begin it once, wait for it, run it. Returns 1 when the advance may
   follow, 0 when the loop should come back later (or the match is over: ask nm_). */
/* WHEN THE MATCH STOPPED WAITING FOR A PEER, in SDL milliseconds, or 0 while turns are
   flowing. The live loop's stall had no clock at all: a peer that died without a BYE
   left every other player looking at a world that never moved again, silently, for ever.
   brain_advance's own wait gives up after 30 s and says so; the live loop never reached
   that wait, because it polls once per frame and comes back. This is the same 30 s, said
   once at three seconds so the player knows WHO they are waiting for, and ended at
   thirty. */
extern double g_netStallSince;
extern bool   g_netStallSaid;

int net_pre_advance(void);

static unsigned net_fnv(unsigned h, const char* s, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        h ^= (unsigned char)s[i];
        h *= 16777619u;
    }
    return h;
}

/* Hash the dump the renderer just read, leaving out what is local to this machine by
   design: the VIEW| line (this peer's camera), the sel= field (this peer's selection),
   the player= field (which house this peer's context resolves to), the group= field
   (this peer's control groups) and the flashme= field (whether the target blush is this
   peer's to see). Everything else in the dump is simulation state and must agree on
   both peers, and the alarm says so.

   THE GROUP FIELD IS THE ONE THAT WAS MISSED, and it cost three internet matches. A
   control group is FootClass::Group, written by Handle_Team on the machine whose player
   pressed CTRL+digit and on no other: it never crosses the wire because nothing in the
   simulation reads it. The field was added to the OBJ line for the unit card a day after
   this list was written, so from then on one player pressing CTRL+1 put a byte in their
   hash that no other peer had, and the next sync frame ended the match for everybody
   with THE MACHINES STOPPED AGREEING. Reproduced over loopback: a joiner that assigns
   its MCV to group 1 at tick 5 desyncs at frame 15, and a diff of the two peers' whole
   dumps differs in exactly one field. Any field added to the dump that only this machine
   can change belongs in this list, and the join script of the net gates now presses the
   key so the list is checked rather than remembered. */
static bool net_hash_local_field(const char* s)
{
    return !strncmp(s, "|sel=", 5) || !strncmp(s, "|player=", 8) || !strncmp(s, "|group=", 7)
        || !strncmp(s, "|flashme=", 9) || !strncmp(s, "|spied=", 7)
        || !strncmp(s, "|spyprod=", 9) || !strncmp(s, "|spymoney=", 10)
        || !strncmp(s, "|powpip=", 8);
}

/* THE SCENARIO'S OWN BYTES, hashed, and it is a different question from every other check
   in the handshake. The setup the joiner adopts carries the scenario NAME, and two peers
   can agree on that name to the letter while holding different FILES: an edited map, a
   user map copied half way, a different mission set, one side's SCM01EA.INI touched by the
   editor. Nothing in the setup can see it, the handshake succeeds, and the match desyncs
   on the first tick with the alarm truthfully reporting a mismatch and no cause at all.
   Hashing what the SIMULATION reads turns that into a refusal by name before a tick runs.

   WHAT IS IN IT, and why only these two. The .INI is the scenario (houses, objects,
   triggers, teamtypes, waypoints) and the .BIN is the terrain. Those are the brain's
   inputs. The .pack, the cameos and the sidebar art are the RENDERER'S inputs: two peers
   with different art draw different pictures of one identical world, which is a cosmetic
   difference and not a desync, so hashing them here would refuse pairs that would have
   played perfectly. The extension goes into the hash before each file so a missing .BIN
   cannot produce the same number as an empty one.

   RETURNS 0 to mean "could not compute one", which nm_host and nm_join read as "skip the
   check" rather than "disagree": a joiner started with no --scen at all has no scenario to
   hash yet, and refusing it here would be refusing a fact not in evidence. */
static int ra_country_soviet(int country);   /* defined beside arm_skirmish */

/* A MATCH SEED FOR A HOST TO OFFER: never zero (zero is "none agreed") and kept to the
   positive range of the engine's int. From the clock and the process, which is all a seed
   that only has to differ between two matches needs. */
static unsigned net_draw_seed(void)
{
    const Uint64 pc = SDL_GetPerformanceCounter();
    unsigned v = (unsigned)SDL_GetTicks() * 2654435761u ^ (unsigned)pc ^ (unsigned)(pc >> 32)
               ^ (unsigned)(uintptr_t)&pc;
    v &= 0x7FFFFFFFu;
    return v ? v : 1u;
}

/* THIS BUILD'S NAME INTO THE HANDSHAKE, and into the layout word both ends compare. Two
   builds whose engines lay an order out alike can still simulate differently, and the
   match would then break at the first moment a changed rule is used; the host refuses a
   different build by name instead (nm_set_build). Zero stays zero.
   INCLUDED HERE, NOT LEFT TO THE COMMAND LINE: an empty build is "unknown, not compared",
   so a compile that forgot the stamp would switch the build check off without a word.
   The header is generated by tools/version.sh before every build; a compile without it
   fails here instead. */
#include "opencnc3d_build.h"
#ifndef OPENCNC3D_BUILD
#error "opencnc3d_build.h did not define OPENCNC3D_BUILD; run tools/version.sh --header"
#endif
static unsigned net_build_abi(unsigned abi)
{
    nm_set_build(OPENCNC3D_BUILD);
    return nm_abi_with_build(abi);
}

unsigned net_rules_fold(unsigned h, const GameOpts* o);

unsigned net_scen_hash(const GameOpts* o);

void net_arm_lockstep(int seats, int humans, int speed, int evsize,
                             unsigned abi, unsigned scen);

/* THE LOBBY PATH'S HALF OF net_match_prepare: no handshake, because the lobby already did
   it and the match socket is live, but every switch that function throws AFTER its
   handshake. The speed and the roster come from the setup the lobby agreed on, which is
   the same struct the command-line handshake would have exchanged. Returns false only
   when this brain cannot play a match at all. */
/* WHAT THE ROOM AGREED, kept apart from what this machine's own options say.

   A departure has to be handled IDENTICALLY on every peer or the worlds part: if one
   machine blows the house up and another hands it to the computer, the next tick is two
   different tiberium counts and a desync. The takeover switch is therefore read off the
   setup that crossed the wire rather than off each peer's GameOpts -- which on the
   command-line path is that peer's own switches, and the joiner's were never the host's.

   The colours go with it for the same reason and one more: the message naming who left
   is drawn in that seat's colour, and a joiner started from a command line has the
   default permutation in its options rather than the room's. */
extern int g_netAiTakeover;
extern unsigned char g_netSeatColour[NM_MAX_SEATS];
/* HOW MUCH OF THE CHAT RING BELONGS TO THE ROOM RATHER THAN TO THE MATCH. The ring is
   one ring and the lobby filled part of it before START; without this mark the whole
   room's conversation would arrive in the match's pane on the first frame. */
extern int g_netChatTaken;

/* THE VICTORY REVEAL. When a MATCH is decided the map is uncovered for this long before
   the banner drops, so the players see the field they just fought over. Armed once, when
   the verdict arrives, by the live loop; read by the drawer and by the dwell that ends
   the mission, so all three agree on when the announcement actually began.
   A campaign mission never arms it and announces at once, as the cartridge does. */
/* Set when a skirmish or a match is armed; a campaign mission leaves it false and
   announces at once, as the cartridge does. Declared up here because the verdict, the
   options dialog and the end-of-match table all reach it long before the boot code that
   writes it. */
extern bool g_skirmishRunning;
/* This is the running scenario's mode, reset on every mission boot and retained by
   campaign save loads. Never infer a campaign from the last menu/lobby selection. */
static bool ra_infantry_campaign_palette(void)
{
    return !g_skirmishRunning && !nm_active();
}

enum { VERDICT_REVEAL_MS = 4000 };
extern double g_verdictRevealMs;
/* THIS PLAYER HAS RESIGNED and is watching the rest of the match. The options dialog
   reads it to turn SURRENDER into LEAVE MATCH, and the shroud stays off for them. */
extern int g_surrendered;

/* ---- the table a match ends on ----------------------------------------------------
 *
 * The same walk sb_roster_fetch makes, taken once at the end and kept: by the id each row
 * was actually given (g_matchId), through the two engine states that already carry every
 * number, and captured BEFORE game_shutdown pulls the engine down, because the screen
 * that draws it runs afterwards.
 *
 * THE SCORE IS A VISIBLE SUM OF WHAT IS ON THE SCREEN, and that is a rule rather than a
 * detail: a total nobody can reconstruct from the columns beside it is a number the
 * player has to take on trust. Razing is worth more than killing because a structure is
 * the thing that keeps making units, and tiberium is divided down to sit in the same
 * range as the other two rather than swamping them. LOST is shown and deliberately not
 * scored: it is the context for the other three, not a penalty, and subtracting it would
 * let a score go negative and make the bars meaningless. */
extern MatchStats g_matchStats;
/* WHY A NETWORK MATCH ENDED, when it ended by breaking rather than by being won. Set at
   the two places that used to close the application instead, read by the shell to choose
   the score screen over an error exit, and copied into the match table so the debrief can
   print it. Cleared when a mission boots, so it can never describe the previous one. */
extern char g_netFailWhy[96];
/* WHO WENT, WHEN A MATCH WAS WON BECAUSE SOMEBODY LEFT IT. A player who walks out or
   whose machine stops answering is a house blown up on an agreed turn, and the survivor
   then wins an ordinary verdict: without this the debrief of that match reads exactly
   like a match fought to the end. Written at the departure, read by match_stats_capture
   only if the win came soon after it (NET_END_NOTE_TICKS), so a player who dropped out
   early in a long match does not caption its real ending. Cleared with g_netFailWhy. */
extern char g_netEndNote[48];
extern int g_netEndNoteTick;
enum { NET_END_NOTE_TICKS = 15 * 60 };   /* a minute of game time at fifteen ticks */
void net_fail_say(const char* why);

/* WHAT TO CALL THE HOST'S GOING: a goodbye is a choice, silence is a dropped link or a
   frozen machine, and the player sorting out which one happened needs the difference. */
static const char* net_host_gone_why(void)
{
    return nm_seat_left_silent(0) ? "THE HOST STOPPED ANSWERING" : "THE HOST LEFT THE GAME";
}

static int match_score_of(const MatchStatRow* r)
{
    return r->killed * 2 + r->razed * 5 + r->harvested / 10;
}

/* ==== THE MATCH OVER TIME ==========================================================
 *
 * Two records kept while a skirmish or network match runs, both for the debrief.
 *
 * WHAT EACH COMMANDER BUILT, counted every engine tick off the world dump the renderer
 * has just parsed (g_objects): an infantryman, vehicle, aircraft, ship or structure that
 * stands under a commander's house this tick, and did not stand anywhere the tick before,
 * was built (or arrived: a reinforcement, or a survivor walking out of a building, counts
 * too, as the engine itself gives the house a new object). One that stood under another
 * house the tick before changed hands and is not counted. The objects present on the
 * match's first tick are the starting forces and are not counted either. A heap slot is
 * only reused after its object is gone, so the key (kind, slot) is one object's.
 *
 * THE TIMELINE, every `interval` engine ticks: each commander's score, army (infantry,
 * vehicles, aircraft and ships standing), structures standing, credits harvested, money
 * held (credits and stored tiberium or ore) and kills. The army and structures come off
 * the same dump; the rest is the engine's sidebar state for that player, fetched the way
 * the MAP button's roster fetches it (sb_roster_fetch): backwards, so the engine's player
 * context ends on row 0, where it started. When the table is full every second sample is
 * dropped and the interval doubles, so a long match keeps its whole span at a coarser
 * step and the memory never grows.
 *
 * Nothing here is sent anywhere or fed to the engine: every peer of a lockstep match runs
 * the same simulation and so samples every player itself.
 * ---------------------------------------------------------------------------------- */
extern MatchTimeline g_mtl;
extern bool g_mtlOn;            /* rows and houses resolved for this match       */
extern int g_mtlCap;
extern int g_mtlRows;
extern char g_mtlHouse[8][16];          /* each row's house, as the dump names it        */
extern int32_t g_mtlBuiltUnits[8], g_mtlBuiltStructs[8];
extern int32_t g_mtlArmy[8], g_mtlStructs[8], g_mtlArmyPeak[8];
extern int32_t g_mtlCreditsStart[8];
extern bool g_mtlCreditsKnown[8];
extern int g_mtlLastFrame;
extern std::unordered_map<uint32_t, int8_t> g_mtlOwner;   /* object key -> row, last tick */

void match_timeline_reset(void);

void match_house_name(int house, char* out, size_t len);

static int match_row_of_house(const char* house)
{
    for (int r = 0; r < g_mtlRows; r++)
        if (!strcmp(g_mtlHouse[r], house)) return r;
    return -1;
}

static bool match_kind_counts(ObjKind k)
{
    return k == K_INFANTRY || k == K_UNIT || k == K_AIRCRAFT || k == K_VESSEL || k == K_BUILDING;
}

void match_timeline_sample(int at);

/* The engine's two ratings (dllinterface.cpp TD_Calculate_Leadership and
   TD_Calculate_Efficiency, Red Alert's Calculate_Single_Player_Score has the same shape),
   in the engine's own fixed point (common/misc.cpp). */
static unsigned match_card_to_fixed(unsigned base, unsigned cardinal)
{
    return base ? (cardinal << 8) / base : 0xFFFFu;
}
static unsigned match_fixed_to_card(unsigned base, unsigned fixed)
{
    const unsigned tmp = fixed * base + 128u;
    return (tmp & 0xFF000000u) ? 0xFFFFu : tmp >> 8;
}
static int32_t match_leadership(unsigned owned, unsigned lost)
{
    if (owned == 0) owned = 1;
    unsigned l = match_fixed_to_card(100, match_card_to_fixed(lost + owned, owned));
    return (int32_t)(l > 100 ? 100 : l);
}
static int32_t match_efficiency(unsigned harvested, unsigned initial, unsigned available)
{
    unsigned e = match_card_to_fixed(harvested + initial + 1, available + 1);
    if (e == 0) e = 1;
    e = match_fixed_to_card(100, e);
    return (int32_t)(e > 100 ? 100 : e);
}

void match_stats_capture(void);

static bool verdict_banner_due(void)
{
    if (g_verdictRevealMs < 0.0) return true;     /* not a match: announce at once */
    return (double)SDL_GetTicks() - g_verdictRevealMs >= (double)VERDICT_REVEAL_MS;
}

/* The two panes are further down the file; these are their callers above it. The match's
   own news goes to the PLAYER's pane (chat_say), not to the editor's script instrument. */
void feed_add(int tick, unsigned colour, const char* fmt, ...);
void chat_say(int tick, unsigned colour, const char* fmt, ...);

unsigned net_seat_rgb(int seat);

/* ONE ANNOUNCEMENT PER SEAT. The engine posts this message more than once for a single
   defeat, and a feed that says a player has been defeated twice reads like it happened
   twice. Cleared when a mission ends, next to the frame counter. */
extern unsigned g_defeatSaid;
extern bool g_checkLocalDefeat;

void net_adopt_agreed(const NmSetup* s);

bool net_arm_from_lobby(const GameOpts* o);

bool net_match_prepare(const GameOpts* o, GameOpts* eff);

void net_chat_service(void);

bool no_players_left(void);

void end_match_nobody_left(void);

void surrender_request(const GameOpts* o);

void net_handle_surrenders(void);

void net_handle_departures(void);

/* WHERE A FROZEN GAME IS STUCK, WRITTEN TO THE LOG. A game that stops answering while its
   sound plays on has a main thread that is busy or blocked somewhere, and its log ends at
   whatever line was printed last, which does not say where. So a watcher thread reads what
   the main thread already keeps: a count bumped by every engine tick (brain_advance) and
   every frame drawn (draw_frame), and the crash stage (g_bootStage), which says whether the
   engine's tick, the read of its world or the drawing is running. When neither has moved
   for ten seconds during a mission it prints a STUCK| line, again at three, seven and
   fifteen times that while it stays stuck, and one more with how long it stood once the
   game moves again. On Windows each line also names where the main thread is, as
   module+offset (the game, an engine library, the GL driver, SDL), and the return addresses
   near the top of its stack, read while it is suspended for a moment. Nothing is printed
   while the game runs. Only in a player's run, unless OPENCNC3D_STUCK_AFTER_MS names the
   wait in milliseconds (a gate sets it low and stops the main thread with `wait`). */
extern SDL_atomic_t g_stuckBeat;          /* every engine tick and every frame drawn */
extern SDL_atomic_t g_stuckArmed;         /* 1 while a mission runs */
extern SDL_atomic_t g_stuckFrame;         /* the engine's frame at the last beat */
extern int g_stuckAfterMs;           /* -1 not decided yet, 0 off */

static inline void stuck_beat(void)
{
    SDL_AtomicIncRef(&g_stuckBeat);
    SDL_AtomicSet(&g_stuckFrame, g_engineFrame);
}

#ifdef _WIN32
void stuck_where(uintptr_t at, char* out, size_t n);
#endif

int SDLCALL stuck_watch(void*);

/* On at a mission's start, off at its teardown; the watcher is started by the first. Called
   on the main thread, which is the one it watches. The first start decides, from its own
   options, whether this run is a player's (confine_automated). */
bool confine_automated(const GameOpts* o);
void stuck_arm(bool on, const GameOpts* o = NULL);

/* THE LOG REACHES THE DISK AT THE POINTS THAT DECIDE A REPORT, and the way out of the
   program is watched like a mission is.

   The log is written unbuffered, so every line reaches the operating system at once. It
   does not reach the disk at once: it waits in the file cache, and a machine that freezes,
   or a virtual machine that is reset by hand, loses whatever was still waiting. Logs from
   a freeze on leaving the game have arrived without the menu lines the player's own
   clicks must have printed, so the last line in such a log is not where the freeze was.
   game_log_commit asks for the file to be written out now (FlushFileBuffers on Windows,
   fsync elsewhere). The shell calls it only where a report turns on the next line: a
   mission ending, its teardown done, a menu choice, and each step of the way out. Never
   per frame. Standard error that is not a file on disk (a console, a pipe) is left alone. */

/* THE WAY OUT, ONE NAMED STEP AT A TIME. Between the sound closing and the clean-exit line
   the teardown used to print nothing, so a stop in the menu's release, the GL context's,
   the window's or SDL's own read the same in the log. Each step is named as it STARTS, with
   the milliseconds since the way out began, and written to disk before the step runs: the
   last APP|exit|step line of a frozen session is the step it froze in.

   ON WINDOWS THE WAY OUT IS ALSO WATCHED (game_exit_watch). If the program has not ended
   EXIT_WATCH_MS after the way out began, a watcher thread writes which step it is in and
   where the main thread is (the same module+offset sample as STUCK|), writes the log to
   disk and ends the process. A clean teardown takes a small fraction of that, so the
   watcher only ever acts on a teardown that has stopped, typically inside a GL driver
   releasing the context or the window; the player then gets the desktop back rather than
   a picture that no longer answers. The clean-exit line is not printed in that case, so
   the next start keeps the log as a crash report, which is the point of it. A stop
   inside the driver's own kernel code cannot be ended from user mode; the log written
   to disk is then what is left to work from. The watcher is a plain Win32 thread and the
   steps are timed with the C++ steady clock, because SDL has been shut down by the last
   steps and its own clock restarts from zero after SDL_Quit. */
extern std::chrono::steady_clock::time_point g_exitT0;
extern bool g_exitT0Set;
extern const char* volatile g_exitStep;
static unsigned exit_ms(void)
{
    if (!g_exitT0Set) return 0;
    return (unsigned)std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - g_exitT0).count();
}

bool brain_advance(uint64 player);

/* THE FOG SWITCH IS OURS, and it acts here rather than in the engine.
   The engine is told as well, just above, because its own map export honours the same
   flag and a campaign mission reads that. But what the PLAYER sees hidden is decided on
   this side: the shroud is drawn from a per-cell snapshot, and g_shroudOn is the master
   switch that snapshot already had for the command line. Turning it off makes every cell
   report clear, which reveals the ground AND every object standing on it, because the
   object passes ask the same question. */
extern int g_cheatFogApplied;   /* what cheat_fog_sync last applied; boot_brain resets it */

void cheat_show(const char* scenario);

void opt_show(const char* scenario);

bool minimap_order(float wx, float wz);

/* Which camera is live, said on screen, because the whole point of the C key is being
   able to see the difference and know which one you are looking at.

   Two independent signals, so it survives a missing cameo pack: a coloured tab (amber =
   the old orthographic guess, blue = the recovered N64 camera) and, when FONT.SHP
   loaded, the actual numbers. The numbers are the live state, not a caption: the pitch
   really does move when the N64 zoom moves. */
/* ------------------------------------------------------------------------------------
 *  THE SCRIPT FEED -- watch the mission's rules fire while you play it.
 *
 *  The trace answers "did it fire" after the fact and headless. This is the other half
 *  of the same question, and the one the project owner actually asked for: play the mission and SEE
 *  the script working, so an ambush that arrives late or a team that never appears is
 *  something you watch happen rather than something you deduce.
 *
 *  It is the same observation the trace uses -- a volatile trigger removes itself when
 *  it springs, so the tick its name stops resolving is the tick it fired -- run live at
 *  one poll per engine frame. Twenty-odd name lookups a frame is nothing, and it means
 *  the feed needs no engine change and cannot affect the simulation.
 *
 *  Only on when you got here from the editor, because that is when you are asking the
 *  question. F7 toggles it.
 * ---------------------------------------------------------------------------------- */

/* ---------------------------------------------------------------------------------- *
 *  THE MATCH PANE: what the players say to each other, and what the match says back.
 *
 *  A different thing from the script feed below it, which is an editor instrument with a
 *  header, a box and a timestamp, and which only appears when you reached the mission
 *  from the editor. This one is the player's, and the match's news belongs in it: who
 *  said what, who left, who was defeated.
 *
 *  TEN ROWS, and the store is ten deep, so "an eleventh hides the first" needs no
 *  arithmetic in the drawer and there is never a backlog nobody can see. It stacks
 *  downwards from under the OPTIONS plate, which is what the top left of this HUD means.
 *
 *  THIRTY SECONDS MEANS 450 ENGINE TICKS, and that is a decision worth stating. Ticks
 *  stop when the world stops, so a line does not expire while the player is reading it
 *  with the game paused; they are identical on every peer, so a line dies on the same
 *  tick everywhere rather than drifting apart with the frame rate; and they are the only
 *  clock a screenshot gate can reproduce. At the standard speed that is thirty seconds
 *  of game time, which is the unit every other number on this screen already uses.
 * ---------------------------------------------------------------------------------- */
enum { CHAT_ROWS = 10, CHAT_LIFE_TICKS = 450 };
struct ChatLine { char text[128]; int tick; unsigned colour; };
extern std::vector<ChatLine> g_chat;

/* Called once per ENGINE TICK, not per frame: the age of a line is measured in the
   world's own clock. Erasing from the front is also what makes "the rest move up" free,
   because the drawer walks the vector from index 0. */
static void chat_expire(int frame)
{
    while (!g_chat.empty() && frame - g_chat.front().tick >= CHAT_LIFE_TICKS)
        g_chat.erase(g_chat.begin());
}

struct FeedLine { char text[96]; int tick; unsigned colour; };
extern std::vector<FeedLine> g_feed;
extern std::vector<char> g_feedGone;  /* per trigger: has it already been reported */
extern int  g_feedTick0;

/* ---- typing a line, and drawing the pane ------------------------------------------- */

extern bool g_chatEntry;
extern char g_chatBuf[NM_CHAT_MAX];

/* What this machine's own player is called, for the echo of a line it just sent. The
   room's table where there is one; the engine's roster otherwise. */
static const char* chat_my_name(void)
{
    if (nm_active()) {
        const char* n = nm_seat_name(nm_seat());
        if (n && n[0]) return n;
    }
    return "YOU";
}

void chat_open(void);

void chat_close(bool send);

void draw_chat_feed(int fbw, int fbh);

void draw_script_feed(int fbw, int fbh);

/* OFF FOR A PLAYER, and that is the whole of BUG-20260904-974A4F.
   A camera readout is a renderer-debugging instrument. It was drawn on every frame of
   every game, in the top left corner, which is exactly where the sidebar puts its OPTIONS
   and DATABASE tabs -- so it sat on top of two controls a player is meant to be able to
   read and click, in a window and in full screen alike. It was already suppressed for the
   editor and for the codex page, which is the same judgement made twice and never made
   for the ordinary case.

   F8 brings it back for whoever is debugging the camera. */
extern int g_camHud;

void draw_cam_hud(int fbw, int fbh);

/* ---------------------------------------------------------------------------------- *
 *  Shroud + health bar glue (module logic lives in shroud_mod.h)
 * ---------------------------------------------------------------------------------- */

/* cell_shown is bool(int,int); the module's callback is int(int,int) for C cleanness. */
static int shroud_shown_cb(int x, int y)
{
    return cell_shown(x, y) ? 1 : 0;
}
int shroud_shown_ring_cb(int x, int y);
/* The two halves of that test for the soft blanket, which keeps its cells between
   frames: the ring, which moves only with the map rectangle and the drawn margin, is
   asked when a cell is worked out, and the camera's box at every draw. */
static int shroud_ring_cb(int x, int y)
{
    return cell_shown(x, y) || cell_shown(x - 1, y) || cell_shown(x + 1, y)
        || cell_shown(x, y - 1) || cell_shown(x, y + 1);
}
static int shroud_in_view_cb(int x, int y)
{
    return cell_in_view(x, y) ? 1 : 0;
}
void shroud_view_rect_cb(int* x0, int* y0, int* x1, int* y1);

/* Frame-time evidence for the blended pass: when g_shroudPerfOn, the dispatch below
   brackets the shroud draw in glFinish() pairs so the GPU cost lands inside the
   measured window instead of hiding in the swap. Off by default because the extra
   glFinish serialises the pipeline; the shroudperf verb switches it on, measures,
   and switches it off again. */
extern int    g_shroudPerfOn;
extern double g_shroudLastMs;

void shroud_dispatch_draw(void);

/* One bar the frame will draw: everything hb_draw_one needs, plus enough identity for
   the hbdump script verb to print measured evidence instead of an impression. */
/* ---------------------------------------------------------------------------------- *
 *  HEALTH BARS -- the CARTRIDGE's, not the 1995 DOS game's.
 *
 *  This used to be a transcription of TechnoClass::Draw_It: a horizontal four-row box in
 *  SCREEN space, above the object's silhouette. That is the DOS original. The console
 *  draws something structurally different, and the requirement asked for the console's:
 *
 *      TWO untextured quads standing VERTICALLY in the world XY plane, 16 leptons wide,
 *      immediately to the WEST of the object, rising out of the terrain.
 *
 *  Decoded end to end. The producer (RAM 0x801D0854) builds a type-9 draw record:
 *      totalLen  = (dimw << 8) / 24 leptons          (divide-by-24 magic at ROM 0x172710)
 *      filledLen = ((int)(ratio/256 * dimw) << 8) / 24              ROM 0x172728
 *      X         = objX - totalLen/2                                ROM 0x172804
 *      yOffset   = (RTTI == AIRCRAFT) ? altitude * 10 : 0           ROM 0x1727B8
 *  and the draw site (ROM 0x4E7E4) emits, at baseY = TerrainHeight(X,Z) + yOffset:
 *      quad 1  (X-16, baseY)         .. (X, baseY + filledLen)   in the condition colour
 *      quad 2  (X-16, baseY+filled)  .. (X, baseY + totalLen)    in BLACK
 *  with G_CC_PRIMITIVE (no shade, no texture), lighting and culling cleared, and render
 *  mode 0x00552038: depth TESTED and depth WRITTEN, opaque. Every vertex shares one z, so
 *  the bar lives in a world plane; because the console camera has zero yaw it always
 *  faces the viewer and is foreshortened only by the pitch. IT DOES NOT BILLBOARD and it
 *  has CONSTANT WORLD SIZE, so it grows on screen as you zoom in. That is the tell in
 *  the project owner's own footage: the bar leans differently at different screen positions.
 *
 *  One deliberate deviation, recorded in the deviations register rather than hidden:
 *    - the per-type depth bias Class->vtbl[+0x1C] added to the record's Z was never
 *      identified, so we use 0.
 * ---------------------------------------------------------------------------------- */

/* UNDER ENHANCED THE BAR IS WIDER AND IN BLOCKS. The cartridge's is three pixels wide on a
   handheld's screen, and how full it is has to be guessed from its length. What it
   measures and where the colours change stay; it stands a little off the object, clear of
   the controller's frame, a small object's is taller, so that its blocks can be told apart,
   and the colours are brighter. N64 and Classic keep the bars of their own games. */
static const float HB_THIN  = 16.0f / 256.0f;       /* the cartridge's 16 leptons */
static const float HB_BOLD  = 60.0f / 256.0f;       /* a building's */
static const float HB_SLIM  = 34.0f / 256.0f;       /* a vehicle's, an aircraft's, a ship's */
static const float HB_MAN   = 27.0f / 256.0f;       /* a soldier's: he is hardly wider himself */
static const float HB_OFF   = 18.0f / 256.0f;
static const float HB_BLOCK = 0.27f;                /* one block and its gap, in cells */

extern int g_hbHovKind, g_hbHovId;      /* what the pointer is over (eyes_ground.cpp) */
extern int g_hbAimKind, g_hbAimId, g_hbAimOff;

static bool hb_bold(void)
{
    return !g_fx.dos_classic && fx_mode_of(&g_fx) == FX_MODE_ENHANCED;
}

static void hb_hover_find(int fbw, int fbh)
{
    g_hbHovId = -1;
    if (!g_cursorOn || !g_cursorOnMap || g_mouseScrC < 0.0f || g_optOpen || g_editOn || g_hbAimOff)
        return;
    if (g_hbAimId >= 0) { g_hbHovKind = g_hbAimKind; g_hbHovId = g_hbAimId; return; }
    const int i = pick_at(g_mouseScrC, g_mouseScrR, fbw, fbh).index;
    if (i < 0 || i >= (int)g_objects.size()) return;
    g_hbHovKind = (int)g_objects[i].kind;
    g_hbHovId   = g_objects[i].id;
}

static bool hb_wanted(const SimObject& o)
{
    const bool hovered = g_hbHovId >= 0 && o.id == g_hbHovId && (int)o.kind == g_hbHovKind;
    return hb_should_show(o.str, o.maxstr, hovered || is_selected(o) ? 1 : 0) != 0;
}

/* The pip row goes with the bar, except that bars on everything must not tell what an
   enemy's harvester or transport carries. */
static bool hb_pips_wanted(const SimObject& o)
{
    if (!hb_wanted(o)) return false;
    return hb_show_mode() != HB_MODE_ALWAYS || is_selected(o) || !strcmp(o.house, g_playerHouse);
}

struct HBar {
    size_t idx;                  /* into g_objects                                   */
    float  x0, x1;               /* world X span, hb_width() wide                    */
    float  z;                    /* the world plane the quads stand in               */
    float  yBot, yFill, yTop;    /* world Y: ground, top of the fill, top of the bar */
};

int strip_dimw_vehicle(const SimObject& o);

/* UNDER ENHANCED A BAR GROWS NO TALLER ON SCREEN THAN AT THE DEFAULT ZOOM. The bar has
   the cartridge's constant world length, the width of its object, so a building's is
   three or four cells tall. The cartridge's camera stops at its default distance and a
   little nearer; Enhanced goes nearer still, and there a building's bar reached most of
   the way to the eye: an Airfield's ran as a long thin line across the screen into its
   corner, leaning out with the perspective. Nearer than the default distance its height
   shrinks with the camera, so on screen it keeps the length it has at the default zoom
   while the building grows. N64 keeps the cartridge's bar to its own nearest zoom, and
   the stand-off beside the object (and the pip row placed by it) is unchanged. */
static float hb_height_scale(void)
{
    if (g_camMode != CAM_N64 || g_fx.dos_classic || fx_mode_of(&g_fx) != FX_MODE_ENHANCED)
        return 1.0f;
    if (g_dist <= 0.0f || g_dist >= N64_DIST_DEF) return 1.0f;
    return g_dist / N64_DIST_DEF;
}

static float hb_width(const SimObject& o)
{
    if (!hb_bold()) return HB_THIN;
    return (o.kind == K_BUILDING ? HB_BOLD : o.kind == K_INFANTRY ? HB_MAN : HB_SLIM) * hb_height_scale();
}

/* How far the bar stands off the object's own left edge. */
static float hb_off(void)
{
    return hb_bold() ? HB_OFF * hb_height_scale() : 0.0f;
}

std::vector<HBar> collect_health_bars(int fbw, int fbh);

void draw_health_bars(int fbw, int fbh);

/* ---- THE PIP ROW ---------------------------------------------------------------------
 *
 *  Harvester tiberium, Orca ammo, silo and refinery storage, transport occupancy: one
 *  strip, one pair of numbers. The requirement asked for the cartridge's own answer rather than the
 *  1995 PIPS.SHP shortcut, and it is decoded end to end in docs/pip-row.md, whose
 *  eighteen load-bearing numbers re-derive from the ROM with no disassembler.
 *
 *  IT IS THE SAME KIND OF OBJECT AS THE HEALTH BAR, not the DOS game's screen-space blit:
 *  two textured quads standing VERTICALLY in the world, immediately WEST of the health
 *  bar, with constant world size. The type-8 2-D command is consumed at RAM 0x8004D760 /
 *  ROM 0x04E360, and the enqueue at 0x8004B638 has exactly one caller in the whole ROM,
 *  inside Draw_Pips (ROM 0x1764A0).
 *
 *  Geometry, all from docs/pip-row.md section 5, in LEPTONS (256 per cell):
 *      L      = (Dimensions().width << 8) / 24        the health bar's own length
 *      X1     = objX - L/2                            the object's left edge
 *      stand-off 16   (*0x80097AEC)   the health bar occupies X1-16 .. X1
 *      pitch     48   (*0x80097AF4)   one pip, on BOTH axes; the pips touch
 *      FULL  quad: x from X1-64 to X1-16, y from base            to base + count*48
 *      EMPTY quad: x from X1-64 to X1-16, y from base + count*48 to base + max*48
 *      base   = TerrainHeight(X1,Z) + (RTTI_AIRCRAFT ? Altitude*10 : 0)
 *  Those two constants are the ROM's INITIALISED values and are runtime-mutable through
 *  a scale toggle at RAM 0x80049644 that doubles or halves a whole group of overlay
 *  constants together; 16 and 48 are what the cartridge boots with, so they are what we
 *  draw. See docs/pip-row.md section 5.1.
 *
 *  THE TWO TILES ARE THE ROM'S OWN, byte for byte (ROM 0x097C98 and 0x097CB8): 4x4
 *  RGBA5551, a grey bevelled border round a 2x2 core. The core is GREEN on the filled
 *  tile and a HOLE on the empty one -- alpha in RGBA5551 is one bit, so the scene shows
 *  through an empty pip rather than it being black. sMax is always 0x800, which is
 *  exactly the tile width, and tMax is count<<11 / (max-count)<<11, so the tile REPEATS
 *  once per pip up the quad. That is why the t coordinate below is a pip count.
 *
 *  DELIBERATE DEVIATION, registered in known-gap notes: the SHOW rule. The cartridge is
 *  selected-or-always-show AND allied; we reuse the health bar's rule so the two strips
 *  can never appear apart, which a pip row hovering beside no health bar would.
 * ------------------------------------------------------------------------------------- */

extern bool   g_pipOn;          /* --nopips turns the row off for an A/B */
extern GLuint g_pipTex[2];  /* [0] empty, [1] full */

/* ROM 0x097C98 (empty) and 0x097CB8 (full), 16 texels each, RGBA5551 big-endian,
   transcribed as the hex the receipt block in docs/pip-row.md asserts. */
static const unsigned short PIP_TILE[2][16] = {
    { 0x5295, 0x318d, 0x318d, 0x18c7,
      0x318d, 0x0000, 0x0000, 0x18c7,
      0x318d, 0x0000, 0x0000, 0x18c7,
      0x18c7, 0x18c7, 0x18c7, 0x0001 },
    { 0x5295, 0x318d, 0x318d, 0x18c7,
      0x318d, 0xd781, 0xa707, 0x18c7,
      0x318d, 0xa707, 0x8e43, 0x18c7,
      0x18c7, 0x18c7, 0x18c7, 0x0001 },
};

void pip_upload_tiles(void);

struct PipRow {
    size_t idx;
    float  x0, x1;          /* world X span: 48 leptons, west of the health bar */
    float  z;
    float  yBot, yFill, yTop;
    int    count, max;
};

std::vector<PipRow> collect_pip_rows(void);

void draw_pip_rows(void);

/* ---- THE REPAIR WRENCH ----------------------------------------------------------------
 *
 * A structure repairing itself used to say nothing at all: its health climbed and the
 * credits fell and the picture never changed. The 1995 game draws SELECT.SHP frame 2
 * centred over the building while IsRepairing is set (building.cpp:685) and blinks it by
 * flipping IsWrenchVisible every fifteen frames (building.cpp:1099-1102).
 *
 * THE ART IS THE CARTRIDGE'S OWN 3D WRENCH, AND THE CORRECTION IS WORTH SPELLING OUT.
 * This comment used to end "the cartridge has no repair wrench anywhere in it, so unlike
 * the health bar and the pip row there is no console geometry to copy and none is
 * claimed." THAT WAS FALSE. The cartridge has one, it is in every pack this project
 * bakes, and it has been on screen under the mouse since the console cursors landed:
 * cursor model code 0x05, pack type CUR05, the model the cursor STATE table's row 6
 * ({5,5,100,0}) names and which MOUSE_REPAIR reaches through c3d_state_for_mouse.
 * MEASURED on the shipped packs, through the binary's own dumps: CUR05 resolves to mesh
 * 35, ONE part, NO node animation track (cursor3ddump), 65 triangles of which 64 are
 * opaque and 1 is the cutout ground marker, in a box of 876 x 168 x 849 mesh units
 * (wrenchdump). It is an extruded flat slab -- a white top face over grey side walls --
 * and at MODEL_SCALE that box is 0.86 x 0.16 x 0.83 CELLS, so it is a little under one
 * cell across: within a fifth of a cell of the 1.00 x 0.88 the DOS sprite it replaces
 * takes. The old note's reasoning ("reusing it here would put a pointer-sized mesh in the
 * world") had the size backwards, and the reason is in the cursor decode: the console
 * draws its cursors at ONE CELL by construction (Cursor Scale 0.25 x 1024 mesh units =
 * 256 leptons = one cell), which is the size a wrench over a building wants.
 *
 * IT TURNS, AND IT TURNS THE WAY THE POINTER DOES. Row 6's byte +2 is 100, a frame count
 * for a model that carries no keyframe track and no flipbook -- the one such row in the
 * whole table. c3d_spin_face in cursor3d_mod.h is what makes that number a yaw, and BOTH
 * draws go through it: the pointer under the mouse and this one over the roof are the
 * same call to the same c3d_draw_one, so there is one animation law and no second copy of
 * it here. One revolution is 25 ENGINE TICKS through 25 distinct facings; no wall-clock
 * figure is quoted, here or there, because the renderer's frame rate has not been
 * measured and the last version of this feature shipped a "1.6 s" that nothing supported.
 *
 * NO BLINK. The 1995 engine shows the wrench for fifteen ticks and hides it for fifteen,
 * so a full revolution can never be seen; measured over 120 engine ticks the DRAWN
 * pattern under that rule was D*9 .*15 D*15 .*15 D*15 .*15 D*15 .*15 D*6. A turning
 * wrench and a blinking one are not compatible, and the turning one was chosen: this
 * collector tests o.repairing ALONE and ignores o.wrench, which is BuildingClass::
 * IsWrenchVisible. THE REST OF THE CONDITION IS UNCHANGED and is still the engine's:
 * IsRepairing is cleared by the engine itself at full strength or when the money runs
 * out, so the wrench stops exactly when the repairing stops and never on a host timer.
 * o.wrench is still exported and still printed by wrenchdump, because the blink bit is
 * how a gate tells "repairing, blinked off this instant" from "not repairing".
 *
 * THE 1995 SPRITE STAYS AS THE FALLBACK, on the same rule the 3D crates keep: a pack
 * baked before CUR05 existed draws SELECT.SHP frame 2 out of doscrate.pack under
 * g_doswrenchHave, exactly as it did, rather than drawing nothing.
 *
 * WHERE IT SITS, and it is the sprite's own anchor so the two cannot disagree: the
 * object's own x and z, and a lift above the terrain under that point that is the LARGER
 * of two rules. The first is half the building's extent (dimw, the same number the health
 * bar takes its length from), which is where the health bar and the pip row sit. The
 * second is the building's own roof, read off its model (mesh_roof_y), plus the slab's
 * base offset and a clearance, so that on a building whose model rises above its
 * footprint rule (the Refinery, the Weapons Factory, the Hand of Nod, the Temple) the
 * slab floats over the roof instead of standing inside the structure with its edge on the
 * roofline. THE THREE OVERLAYS THEREFORE NO LONGER SHARE ONE HEIGHT on a tall building:
 * the bar and the pips keep the footprint rule, the wrench takes the roof rule where it
 * is higher. wrenchdump prints both (top= and base=) so the choice is measurable. The 3D
 * draw takes o.wz rather than the sprite's o.wz + overlay_zoff, because overlay_zoff
 * exists to push a FLAT QUAD standing in the world XY plane clear of the building's mesh
 * in depth, and this model is not that quad: it lies in the ground plane, over the roof,
 * with the depth test off.
 * ------------------------------------------------------------------------------------- */

/* The air between a building's roof and the wrench's underside, in cells: the order of
   magnitude the shadow nudge uses, enough to read as floating rather than resting. */
static const float WRENCH_CLEARANCE = 0.10f;

struct WrenchQuad {
    size_t idx;
    float  x0, x1;          /* world X span, centred on the object     */
    float  y0, y1;          /* world Y span, centred on its extent     */
    float  z;
    /* Height above the terrain under the anchor, in cells -- the 3D model's ylift and
       the sprite quad's own centre, computed ONCE so the two placements cannot drift. */
    float  lift;
    /* The two numbers the lift was chosen from, kept for wrenchdump: the building's
       roof off its own model, and the height of the wrench slab's underside above its
       anchor. Both 0 for a pack with no CUR05, where the sprite fallback draws. */
    float  top, base;
};

/* WHERE EACH WRENCH WENT AND WHICH WAY IT WAS FACING, taken out of draw_mesh rather than
   recomputed beside it: g_meshAnchor* and g_meshFace/g_meshYaw* are written by the draw
   itself. One record per model the last 3D wrench pass emitted, cleared at the top of
   that pass, so a stale frame cannot answer for a live one and a script that dumps before
   its first `shot` gets an empty list. This is the whole reason the animation is
   assertable at all: a gate that recomputed the expected facing would be green over a
   build that had stopped spending it.

   IT CARRIES THE OBJECT'S NAME AND HEAP ID, NOT ITS INDEX. g_objects is rebuilt from the
   brain every tick, so an index kept across a tick names whatever slid into that slot --
   or nothing at all, on a tick where something died. A script is free to `tick` between
   the draw and the dump, so the record has to survive that without reading g_objects at
   all. */
struct WrenchDraw { char type[16]; int id, mesh, face; float yaws, yawc, ax, az, ay; };
extern std::vector<WrenchDraw> g_wrenchDrawn;

std::vector<WrenchQuad> collect_wrenches(void);

/* The clock's answer for the wrench THIS frame, in one place so the draw and the dump
   cannot disagree, and taken from the state table's own row rather than from a literal
   period. -1 means "not animating", which is what `cursor3danim 0` produces and what the
   gate's negative control needs. */
static int wrench_anim_frame(void)
{
    return c3d_anim_frame(C3D_STATE[C3D_WRENCH_STATE][2]);
}

void draw_repair_wrenches(void);

/* ---- THE PRIMARY FACTORY SAYS SO, IN WORDS ------------------------------------------
 *
 * Two barracks and nothing on screen to say which one the next rifleman walks out of. The
 * engine has always known: BuildingClass::IsLeader is the flag Toggle_Primary moves and
 * Fetch_Factory prefers (techno.cpp:4543), and a second click on an already selected
 * factory is the gesture that moves it. Until this it was invisible.
 *
 * IT IS A WORD, NOT THE 1995 SHAPE, and that is a deliberate departure. The DOS game draws
 * PIP_PRIMARY out of the object's own PipShapes at (x - 2, y - 3), from
 * TechnoClass::Draw_Pips (techno.cpp:4486), and that plate reads PRIMARY in capitals. It
 * was declined in favour of the word in mixed case. So the word, its case, its face and
 * its position are OURS and no provenance is claimed for them. Only the SHOW RULE is
 * 1995's, and it is exact: Draw_Pips runs for a selected object only, which is why this
 * collector tests is_selected. NOTHING IS PRIMARY UNTIL THE PLAYER MAKES IT SO, and an earlier
 * draft of this comment said the opposite. The instance flag BuildingClass::IsLeader is
 * set false by the two TechnoClass constructors (techno.cpp:507, :917) and set TRUE in
 * exactly one place in the whole engine: BuildingClass::Toggle_Primary (building.cpp:3664).
 * Grand_Opening never touches it. So a house that has never performed the gesture has NO
 * primary factory at all and Fetch_Factory falls back to the nearest (techno.cpp:4543),
 * a lone factory does NOT wear the word, and since the gesture is itself refused below two
 * factories of a kind (building.cpp:3168-3176), in most campaign missions this word never
 * appears. That is the engine's behaviour and not a fault in the label.
 *
 * THE FONT DECIDES THE DESIGN, AND IT IS 8POINT. Measured over the shipped pack: in
 * 6POINT, 25 of the 26 lowercase codepoints are byte-identical bitmaps to their capitals,
 * and in GRAD6FNT all 26 are. Both faces are all-capitals by construction, so db_print
 * through either would draw PRIMARY and hand back exactly the look that was declined, in a
 * different medium. 8POINT matches 0 of 26: it carries a descender on 'p' that 'P' does
 * not, an x-height on 'r', 'm' and 'a', and a 'y' that drops two rows below the baseline.
 * It is the only face in the pack that can honour the word as written, it has been baked
 * into the pack since the pack was written, and nothing has ever drawn with it.
 *
 * SCREEN SPACE, NOT A WORLD QUAD, and this is the one real design choice. The health bar,
 * the pip row and the repair wrench are quads standing in the world XY plane; they do not
 * billboard and are foreshortened by the camera pitch, which runs 0.78 to 0.92 radians, so
 * cos(pitch) is 0.711 down to 0.606. A word carried on such a quad is stretched between
 * 1.41 and 1.64 times wider than tall. That is invisible on a wrench and disfiguring on a
 * lowercase letter with a descender. A world quad's magnification is also CONTINUOUS, and
 * a bitmap font at a fractional scale under GL_NEAREST is a fault this build has already
 * been corrected for twice; sb_dos_px_half is a whole number of screen pixels per DOS
 * pixel at every window size, which is why it is asked here. Screen space also puts the
 * word BELOW the post-process seam, where the rest of the game's text lives, so it is
 * neither bloomed nor graded.
 *
 * WHAT IT COSTS PER FRAME: nothing but the quads. The string is a compile-time constant,
 * so the plate is rasterised and uploaded ONCE. That is the only way this differs from the
 * three captions in cnc_sidebar.h, which rebuild their surface every frame because their
 * text changes.
 * ------------------------------------------------------------------------------------- */

#define PRIMPL_W 64            /* the page. A POWER OF TWO on purpose, and authored at one
                                  size for both backends: the Win98 software rasteriser
                                  masks rather than clamps, so every texture there must be
                                  power-of-two, and it costs Tier 2 nothing to agree. */
#define PRIMPL_H 16
extern unsigned char g_primPx[PRIMPL_W * PRIMPL_H];
extern unsigned char g_primRGBA[PRIMPL_W * PRIMPL_H * 4];
extern GLuint g_primTex;
extern int    g_primW, g_primH;   /* the ink's own size, in DOS pixels */
extern bool   g_primTried;

bool prim_plate(void);

struct PrimLabel {
    size_t idx;                 /* into g_objects                                    */
    float  x0, y0, x1, y1;      /* screen pixels, y down, begin_overlay's own ortho   */
    float  zoom;                /* DOS pixels to screen pixels, for the dump          */
};

std::vector<PrimLabel> collect_primary_labels(int fbw, int fbh);

void draw_primary_labels(int fbw, int fbh);

/* ---- THE CONTROL GROUP'S NUMBER, on a selected unit (Red Alert) ----------------------
 *
 * Red Alert prints the group a unit was put in with CTRL and a number key: a small digit in
 * the bottom-left corner of the selection box of every selected member, so a group that is
 * recalled or reselected says which key it answers to. TechnoClass::Draw_Pips draws it
 * (redalert/techno.cpp, the arm after the leader marker): frame
 * PIP_NUMBERS + digit of PIPS.SHP, centred two pixels right of the pip origin and one up,
 * four further up when the type has a pip row of its own. Draw_It puts the pip origin five
 * pixels in from the box's left edge and three up from its bottom, and calls Draw_Pips for
 * a selected object only. The digit is Group + 1 with 10 written as 0, which is the
 * keyboard's own order (key 1 is group 0, key 0 is group 9).
 *
 * TIBERIAN DAWN HAS NO SUCH DIGIT. Its Draw_Pips has no group arm and its PIPS.SHP no digit
 * frames, and the cartridge draws none either, so this is Red Alert's alone; grp_atlas
 * refuses a PIPS without the digit frames as well as asking g_raModule.
 *
 * THE ART IS THE 1996 SHAPE, out of the sidebar pack the Red Alert HUD already loads, which
 * carries PIPS.SHP whole. Its ten digit frames are the same in the DOS and the Windows 95
 * bake and in all three theaters, so they are cut into one atlas, once per pack.
 *
 * IN CLASSIC dos2d_selection draws it inside the 1996 box at the 1996 offsets. IN THE 3D
 * MODES the box is the bracket on the ground, so the digit takes the bottom-left corner of
 * that bracket as it lands on screen, at the 1996 offsets, in screen space below the seam
 * and at the zoom the primary-factory label uses, for the reasons that label gives. There
 * the pip row is the cartridge's strip standing beside the object rather than a row along
 * the box's bottom edge, so the digit keeps the lower of its two heights. */
#define GRP_PIP_DIGIT0 8          /* PIP_NUMBERS, digit 0 (redalert/defines.h PipEnum) */
#define GRP_ATLAS_W    512        /* ten 34-pixel frames side by side, a power of two */
#define GRP_ATLAS_H    16
extern unsigned char        g_grpPx[GRP_ATLAS_W * GRP_ATLAS_H];
extern unsigned char        g_grpRGBA[GRP_ATLAS_W * GRP_ATLAS_H * 4];
extern GLuint               g_grpTex;
extern const unsigned char* g_grpFrom;   /* the PIPS pixels the atlas was cut from */
extern int                  g_grpW, g_grpH;   /* one frame, in 1996 pixels */
/* `groupdigits 0` leaves every digit out, Classic and 3D alike: a gate's control leg. */
extern bool                 g_grpOn;

bool grp_atlas(void);

/* The digit Draw_Pips prints for a FootClass::Group of 0..9. */
static int grp_digit(int group) { return group == 9 ? 0 : group + 1; }

void grp_quad(int digit, float x0, float y0, float x1, float y1);

struct GroupDigit {
    size_t idx;                 /* into g_objects                                    */
    int    digit;
    float  x0, y0, x1, y1;      /* the frame, screen pixels, y down                  */
    float  zoom;                /* 1996 pixels to screen pixels, for the dump         */
};

std::vector<GroupDigit> collect_group_digits(int fbw, int fbh);

void draw_group_digits(int fbw, int fbh);

#include "spyinfo_mod.h"   /* what a spy shows over a selected building (Red Alert) */
#include "effects_lab.h"

float object_anim_t(int mi, const SimObject& o);

/* The FACT's grille texture, resolved once from geometry so a re-bake that renumbers
   textures cannot stale it: the two fan faces are the only near-vertical (up-facing)
   textured triangles on the Construction Yard. Returns the pack-local texture index, or
   -1 if this mesh has no such face. */
/* WITHDRAWN 19 Aug 2026, and this is the second wrong answer about these fans.
   
   the project owner, with video: the fans still do not turn, and "another part of the texture of the
   Construction Yard (not where the fans are) has been replaced with a spinning fan
   texture, making it look very wrong". He is right on both counts and the measurement
   is unambiguous. Differencing his own capture frame by frame, the console moves EXACTLY
   the two circular vent discs and nothing else on the building; differencing ours, the
   thing that moves is the barrel-vault ROOF BAND, and the discs never move.

   THE MECHANISM OF THE MISTAKE, which is worth more than the fix. This function found
   the FIRST up-facing textured triangle in the mesh and returned ITS TEXTURE, and the
   draw then spun the UV of EVERY triangle sharing that texture. On FACT the first
   up-facing triangle is index 10, whose texture is the tan roof strip used by 22
   triangles. So it span the roof, in whole, and never touched a fan.

   AND THE PREMISE UNDER IT WAS ALSO WRONG. The commit that added this said the fans were
   "the only near-vertical up-facing textured triangles, one each, sharing texture 47, the
   circular four-blade grille". Walked properly, FACT has 69 triangles over six textures:
   four opaque (a tan crane strip, a red house-colour panel, grey concrete, a small light
   strip) and two SHADOW. There is no four-blade grille texture on this mesh at all. The
   grey disc that looked like one is a shadow blob, mode 2.

   So the fans are not carried by anything in this mesh's own triangles, and no rule over
   them can find the fans. That is why the spin is gone rather than re-aimed: drawing the
   wrong thing is worse than drawing nothing, and the project owner has now had to report this twice.

   WHERE THEY ACTUALLY ARE, as the next session's starting point rather than a guess: the
   cartridge has a THIRD animation channel this project has never read, a time-indexed
   TEXTURE SWAP hanging off node+0x10, with the applier at RAM 0x80080FAC and a load-time
   splitter at RAM 0x80080E28 that builds the head/tail display lists the ROM leaves NULL.
   FACT's node 0x801359F8 is one of the eleven that carry it. A per-frame texture swap on
   the vent face is exactly what a spinning fan is, and it is the same channel items 9, 10
   and 11 need. Registered in known-gap notes. */
static int fan_tex_for(int mi)
{
    (void)mi;
    return -1;
}

int texbook_slots(const char* type, int book);

/* The mesh for book b of this type RIGHT NOW, or -1.

   THE CLOCK IS STILL OURS and the note above still applies, but the RELATIVE rates are the
   cartridge's: every book's time table divides by 160 units, the fans step every 160 and the
   other five every 1600, so they run ten times slower. Anchoring on the fan rate the project owner already
   judged correct -- two engine frames per 160-unit step -- gives every other book its rate
   with no second free parameter. */
extern bool g_texbookOn;
extern bool g_damageArt;      /* --nodamageart is the A/B */   /* --notexbook for the A/B */

int texbook_state_slot(const SimObject& o, int book, int n);

int texbook_mesh_for(const SimObject& o, int book);

bool texbook_overdraws(int baseMesh, int varMesh);

/* ---- THE CARTRIDGE'S DAMAGE ART ----------------------------------------------------
   Every structure the console has a model for also has DAMAGE ART, and the rule that
   picks it is byte for byte the 1995 rule. BuildingClass::Draw3D calls Health_Ratio()
   through vtable slot +0x84 and does sltiu $v0,$v0,0x80 (RAM 0x8003DD34 / ROM 0x03E934,
   word 2C420080), shifting the answer into draw-flag bit 3 with the sll in the jal's
   delay slot (ROM 0x03E93C, 000288C0). The model draw-command handler tests that bit
   with andi $v0,$s5,8 (ROM 0x04D3E0) and APPENDS the overlay display list.

   WHY THIS TOOK THREE ATTEMPTS TO FIND, recorded so nobody re-runs the two sweeps that
   failed. There is no damaged MESH and there is no fourth TLUT -- both of those sweeps
   were CORRECT and both answered a question that was not the one that mattered. The
   damage is a standalone display list referenced by no scene-graph node and reachable
   only through one 24-record table, so a search of the model tree or the palette tables
   is structurally blind to it. docs/damage-textures.md has the full decode.

   STRICT less-than: at ratio 0x80 exactly, nothing draws; at 0x7F it does.
   hb_ratio256 is Cardinal_To_Fixed for every input the brain can produce. The one
   divergence is a NEGATIVE maxstrength, where the engine's unsigned base would give ~0
   and ours gives 0xFFFF -- it cannot arise from the dump, so this is "for every real
   input" rather than "byte for byte". */
static inline bool cart_is_damaged(const SimObject& o)
{
    return hb_ratio256(o.str, o.maxstr) < 0x80u;
}

/* KEYED ON THE TYPE CODE, NOT THE MESH INDEX, and that is not interchangeable: the
   Communications Center has its own mesh but shares the Advanced Comm Center's damage
   list, so a mesh-indexed table gets it wrong. Every other second command in this file
   resolves the same way (door_mesh, procrig_mesh, texbook_mesh_for). */
/* The per-type cache holds MESH INDICES into g_pack, so it cannot outlive the pack it was
   built from: pack_free invalidates every index and the next mission's load_pack renumbers
   them, so a surviving cache draws the WRONG MODEL.
   This note used to say game_shutdown cleared it. It did not --
   dmg_reset had exactly one caller and it was game_load_slot, so the claim was false for
   every mission change that was not a save load. Both paths call it now. */
extern std::map<std::string, int> g_dmgCache;
static void dmg_reset(void) { g_dmgCache.clear(); }

int dmg_mesh_for(const SimObject& o);

/* ---- THE CARTRIDGE'S PER-BUILDING PARTICLE EMITTERS ---------------------------------
   The damage record's +0x00 and +0x08 are not display lists, they are the heads of two
   EMITTER CHAINS, and the half-health test above swaps between them. One arm each,
   measured: RAM 0x8004C7E4 branches on draw-flag bit 3 and takes record +0x00 while the
   building is healthy (lw a1,0x0(s0) at RAM 0x8004C824) and record +0x08 once it is not
   (lw a1,0x8(s0) at RAM 0x8004C818). EXCLUSIVE, never both, which is why the coolant
   STOPS the moment a Power Plant drops under half health instead of running on beneath
   the damage smoke.

   THE WALKER at RAM 0x800567C0 is the whole mechanism and it is four rules long:
     - and v0,s4,v0 / bne at RAM 0x800567F4 on the record's +0x04: the emitter fires only
       on a frame where (counter & mask) == 0, the counter arriving as lw a2,0xC0(s7) at
       RAM 0x8004C838.
     - the template at emitter +0x0C goes to the node allocator, which copies 0x40 bytes
       VERBATIM (addiu $v1,$a1,0x40 at RAM 0x8004E674). ONE node per firing: the allocator
       is called once and there is no loop around it.
     - the node's position is translated by the MODEL'S OWN DRAW POSITION
       (RAM 0x80056814..0x80056840). It is NOT pushed along its velocity first; the recipe
       path's pos = emitter + 3.0 * vel belongs to the action integrator, not to this.
     - each velocity component takes (rand8 - 127) * the record's +0x08 jitter, with its
       own rand call (RAM 0x80056848, 0x80056870, 0x80056898).
   Then lw s1,0x0(s1) and round again. NOTHING IS WRITTEN BACK, so the console keeps no
   per-building emitter state and neither does this: which particle exists is a pure
   function of the building, the table row and the engine tick. The pool's stateless hash
   stands in for the console's rand() exactly as it does in efx_emit, so two runs of one
   input log stay identical particle for particle.

   Every chain feeds particle system 0, Intensity (lui/addiu to RAM 0x800EC1B0 at
   RAM 0x8004C830), which is EFX_SYS[0] GLOW here. So these enter the ordinary sprite pool
   and are integrated, batched, alpha-ramped, shroud-culled and drawn by the same pass as
   every recipe particle: no second draw path, and no extra texture bind. The three art
   dials are deliberately NOT applied -- efx_sprite_scale_for_sys names itself the rule
   for a RECIPE-spawned sprite and these are not recipe-spawned, so 1.0 is what the ROM
   says and stays what the ROM says.

   THE TABLE IS INLINED HERE rather than read from tools/bakery/damage_art.json, for the
   two reasons the forced animation frames in structure_anim_frame are: the renderer never
   loads that file, and every other decoded constant in this neighbourhood is inlined with
   its address beside it. Each row carries its emitter record's own RAM address so a
   re-dump can be checked against it line by line.

   THE OFFSETS ARE WORLD UNITS, 256 TO THE CELL, not the 1024 the mesh geometry uses, and
   that is measured against the baked meshes rather than taken on trust. At 256 the
   Weapons Factory's first vent sits at 1548 model units against a WEAP roof at 1558, the
   Advanced Power Plant's at 800 against a NUK2 roof of 853, and the Power Plant's at 536
   against a NUKE roof of 853. Read as model units instead, those same three land at 25%,
   23% and 16% of their building's height -- half way down a wall, which is not where a
   vent is.

   BOTH ARMS ARE WIRED, and the pool grew a full acceleration vector to carry the second
   one. A sprite used to hold a Y acceleration and nothing else, which is enough for all
   seven healthy rows -- their x and z accelerations are exactly zero -- and not enough for
   the damaged ones: of the 25 damaged nodes, 19 carry a horizontal acceleration and 17 of
   those are the same accel z of -0.1, the lean that tips a plume off the vertical as it
   climbs. An earlier note here attached the 19 to the wrong claim, saying all 25 had a
   horizontal component and that 19 of them were -0.1; both numbers here are re-read off
   the decode.

   WHAT IS STILL OUT, and why, so nobody re-derives it. The 25th damaged chain hangs off
   damage slot 22, which the ROM's model-to-damage jump table reaches from model index 122:
   a green node on a slot that carries no display list and whose StructType nobody has
   identified, so there is no ident for a row to key on. And the GUNBOAT's healthy node
   (accel x -0.056625), the one chain whose owner is not a building at all, which the spawn
   loop's K_BUILDING test walks straight past. Decoded, recorded here, not wired.

   THE FOUR TRAILING FIELDS ARE LAST ON PURPOSE. An aggregate initialiser that runs out of
   initialisers zero-fills what is left, and zero is exactly what the ROM says the healthy
   nodes' sideways velocity and sideways acceleration are -- so the seven rows written
   before the damage smoke existed keep working untouched and cannot drift a column.
   Anywhere else in the struct and every one of them would have to be retyped.

   THE OFFSETS ARE FLOAT, NOT SHORT. The template stores f32 and five damaged rows use it:
   the Advanced Guard Tower's 234.6, the Turret's 44.9, the SAM site's 24.93, the Airstrip's
   -117.5 and the Hand of Nod's 212.55. Reading them as short threw those five away. The
   healthy rows' whole numbers convert on the way in and are unchanged. */
struct DmgEmitter {
    const char*   ident;        /* the engine's own StructType ident                */
    unsigned      ram;          /* the emitter record's RAM address, for a re-dump  */
    unsigned      mask;         /* +0x04: fires when (tick & mask) == 0             */
    float         jitter;       /* +0x08: added to each velocity component          */
    float         dx, dy, dz;   /* template +0x04..+0x0C, world units, 256 per cell */
    float         vy;           /* template +0x14                                   */
    float         ay;           /* template +0x20                                   */
    float         size, grow;   /* template +0x28 half-extent, +0x2C per tick       */
    unsigned char life, arate;  /* template +0x30 ticks, +0x31 alpha ramp slope     */
    unsigned char a, r, g, b;   /* template +0x32..+0x35                            */
    float         vx, vz;       /* template +0x10 / +0x18, omitted by the healthy rows */
    float         ax, az;       /* template +0x1C / +0x24, omitted by the healthy rows */
};

extern const DmgEmitter DMG_EMIT[7];
static const int DMG_EMIT_N = (int)(sizeof DMG_EMIT / sizeof DMG_EMIT[0]);

extern const DmgEmitter DMG_SMOKE[24];
static const int DMG_SMOKE_N = (int)(sizeof DMG_SMOKE / sizeof DMG_SMOKE[0]);

/* --noemitters is the A/B, the way --nodamageart is the overlay's. ON by default: this
   is console behaviour that is currently absent altogether, and its cost is a handful of
   sprites in a pool sized for two thousand. */
extern bool g_dmgEmit;
extern long g_dmgEmitSpawned;
extern int  g_dmgEmitFrame;

/* --nodmgsmoke is the DAMAGED arm's own A/B, and it has to be separate from --noemitters:
   with the master switch off, a picture of one damaged building also loses every healthy
   chain on the map, so the difference between the two pictures stops being a statement
   about the plume in front of the camera and becomes one about the whole scene. The two
   spawn counters are separate for the same reason -- one number that mixed the arms could
   not tell a silent damaged chain from a busy healthy one. */
extern bool g_dmgSmoke;
extern long g_dmgSmokeSpawned;

const char* dmg_emit_off(const SimObject& o);

const char* dmg_smoke_off(const SimObject& o);

void dmg_emit_fire(const SimObject& o, const DmgEmitter& s,
                          unsigned key, int node, int frame);

/* One engine tick of every live building emitter. Called from the deduplicated tick edge
   beside efx_step and never from the draw: the console walks the chain inside the model
   draw because that is where its frame counter and its position are, but a renderer that
   draws one tick more than once -- the shot path, a pause -- would spawn the same bubble
   twice. Self-deduplicating on the frame for the same belt-and-braces reason efx_step is. */
void ra3d_damage_smoke(int frame);   /* ra3d_effects_mod.h, far below */

/* The fixed cartridge buildings, Enhanced only. Here, after everything its one decision
   asks (the build state, the damage rule, the death phase, the shatter pool, the debug
   pack) and before draw_object_mesh, which is the only thing that asks it. */
#include "n64fix_mod.h"
/* The remastered buildings, Enhanced only, right after the fixed cartridge buildings: it
   uploads its textures the way they do, draws through draw_mesh, and is asked by
   draw_object_mesh before either the authored or the fixed cartridge model. */
#include "ebld_mod.h"
void evhc_view_prune();
static void destruction_view_refresh() {shatter_view_prune();shatter_vehicle_view_prune();ebld_view_prune();evhc_view_prune();}

/* The remastered vehicles and aircraft, Enhanced only, beside the buildings: they keep
   their models in the buildings' struct and share its residency, liveries and solver. */
#include "evhc_mod.h"
#include "vehicle_mg_fx.h"
#include "ant3d_mod.h"

/* Requires the Enhanced vehicle/building types above; the picking path uses
   the forward declaration near object_screen_poly. */
#include "evhc_pick_frame.h"
template<bool Prepared>
bool evhc_screen_poly_path(const SimObject& o, int fbw, int fbh, bool coarse,
                              ScreenPoly* out)
{
    const int model=evhc_for(o);
    if(model<0 || !evhc_resident(g_evhc[model],false))return false;
    const EvhcModel& V=g_evhc[model];
    const EbldModel& M=V.m;
    const int mi=M.mesh[EBM_INTACT];
    if(mi<0 || mi>=(int)g_pack.mesh.size())return false;
    const PackMesh& mesh=g_pack.mesh[mi];
    const EbldSet& S=M.set[EBS_INTACT];
    const std::vector<int>& ranges=M.rng[EBM_INTACT];
    struct Bounds {
        unsigned gen=~0u;
        const PackTri* data=NULL;
        std::vector<WorldBox> piece;
    };
    static std::map<int,Bounds> saved;
    Bounds& B=saved[model];
    const PackTri* data=mesh.tris.empty()?NULL:&mesh.tris[0];
    if(B.gen!=g_groundGen || B.data!=data || B.piece.size()!=S.piece.size()) {
        B.gen=g_groundGen;B.data=data;B.piece.resize(S.piece.size());
        for(size_t k=0;k<S.piece.size();++k) {
            WorldBox& b=B.piece[k];b.ok=false;
            b.x0=b.y0=b.z0=1e9f;b.x1=b.y1=b.z1=-1e9f;
            for(int t=ranges[k*EBR+EBR_A];t<ranges[k*EBR+EBR_B];++t) {
                if(mesh.tris[t].mode==MODE_SHADOW)continue;
                for(int j=0;j<3;++j) {
                    const PackVert& v=mesh.tris[t].v[j];
                    b.x0=std::min(b.x0,v.x);b.x1=std::max(b.x1,v.x);
                    b.y0=std::min(b.y0,v.y);b.y1=std::max(b.y1,v.y);
                    b.z0=std::min(b.z0,v.z);b.z1=std::max(b.z1,v.z);b.ok=true;
                }
            }
        }
    }
    std::map<int,EvhcUnit>::const_iterator it=g_evhcUnit.find(smooth_key(o));
    const EvhcUnit* U=it!=g_evhcUnit.end() && it->second.model==model ? &it->second : NULL;
    if(o.ylift>0.0f)U=NULL;
    EvhcPose P;evhc_pose_of(V,o,U,P);
    std::vector<float> mats;evhc_pose_all(V,P,U,mats);
    SimObject posed=o;posed.ylift-=evhc_dive(V,o);
    EvhcPickFrame frame;
    if(Prepared){frame=evhc_pick_frame(posed);++g_evhcPickFrameObjects;}
    const auto world_point=[&](const float* M,const float* v,float* out) {
        if(Prepared){evhc_pick_frame_point(frame,M,v,out);++g_evhcPickFramePoints;}
        else evhc_lamp_world(posed,M,v,true,out);
    };
    dop_reset(out);
    for(size_t k=0;k<S.piece.size();++k) {
        const int part=V.partOf[k];
        if(!B.piece[k].ok || !evhc_piece_shows(V,part,P))continue;
        const float* local=part>=0 ? &mats[part*12] : NULL;
        /* Four calls to the renderer's existing point transform give an affine
           frame. Reuse it for all vertices rather than recomputing trigonometry. */
        float world[12],origin[3];
        const float zero[3]={0,0,0};world_point(local,zero,origin);
        for(int axis=0;axis<3;++axis) {
            float basis[3]={0,0,0},p[3];basis[axis]=1024.0f;
            world_point(local,basis,p);
            for(int row=0;row<3;++row)world[row*4+axis]=(p[row]-origin[row])/1024.0f;
        }
        for(int row=0;row<3;++row)world[row*4+3]=origin[row];
        const auto point=[&](float x,float y,float z) {
            const float wx=world[0]*x+world[1]*y+world[2]*z+world[3];
            const float wy=world[4]*x+world[5]*y+world[6]*z+world[7];
            const float wz=world[8]*x+world[9]*y+world[10]*z+world[11];
            dop_add_world(out,wx,wy,wz,fbw,fbh);
        };
        if(coarse) {
            const WorldBox& b=B.piece[k];
            for(int j=0;j<8;++j)point(j&1?b.x1:b.x0,j&2?b.y1:b.y0,j&4?b.z1:b.z0);
        } else {
            for(int t=ranges[k*EBR+EBR_A];t<ranges[k*EBR+EBR_B];++t) {
                if(mesh.tris[t].mode==MODE_SHADOW)continue;
                for(int j=0;j<3;++j) {
                    const PackVert& v=mesh.tris[t].v[j];point(v.x,v.y,v.z);
                }
            }
        }
    }
    dop_finish(out);return true;
}

/* RED ALERT'S AIRFIELD (and Helipad): the height of the remastered building's runway or
   landing plate under the point (x, z), cells, over the ground the building stands on. The
   highest upward facing triangle of its standing model over that point, below
   RA_AFLD_DECK_MAX (the control tower's roof and the wind sock are not where a craft parks),
   turned with the building exactly as draw_mesh turns it. False when the building is not
   drawn by its model (no Enhanced, no file, going up or in pieces), and the craft keeps the
   ground. */
static const float RA_AFLD_DECK_MAX = 0.5f;   /* cells */

/* The placement of the remastered structures, Enhanced only, after the buildings and the
   vehicles whose models it moves (the Construction Yard deploys out of the remastered MCV). */
#include "ebld_place.h"
#include "cinematic_audio.h"
/* The remastered terrain's cell decorations, Enhanced only, after the buildings whose
   models and residency they use: the crates, the field overlays and the P04 wreck. */
#include "ebld_terr.h"
#include "building_physics_capture.h"
/* The Obelisk of Light's beam, in all three modes: after the remastered buildings, whose
   standing model it starts from under Enhanced, and before the Classic scene, which draws
   the 1995 lines out of the same list. */
#include "laser_mod.h"

static int codex_enhanced_m3(const char* code){
    if(!g_fx.enabled)return -1;
    /* Infantry always use the Enhanced set, independent of the sprite-size/experimental
       switches. A rigid authored override is allowed only when it is the live art set. */
    for(size_t i=0;i<g_m3.size();i++)if(g_m3[i].type==code&&g_m3[i].enh)return int(i);
    return m3_find(code);
}

/* ---- the authored art set ----------------------------------------------------------
   Everything an authored model is drawn with comes from the SAME functions the pack
   path uses -- the facing, the turret delta, the lean, the lift, the belt phase, the
   house colour and the shroud. That is the whole point of routing it through here
   rather than giving it a draw loop of its own: the two art sets cannot disagree about
   where a tank is pointing, only about how many triangles it is made of. */
/* A completed FACT can use the experimental model. Construction and selling keep
   the cartridge rig/sections, and damage and collapse keep their existing artwork.
   All passes use this decision, including normals and the baked-light removal. */
static int object_model3d(const SimObject& o)
{
    if (o.kind == K_BUILDING && (building_constructing(o) || o.str <= 0
        || cart_is_damaged(o) || shatter_owns(o)))
        return -1;
    return m3_find(o.type);
}

void draw_object_model3d(int m3, const SimObject& o);

int world_mesh_for(const SimObject& o);

void draw_object_mesh(int mi, const SimObject& o, int pass);

void draw_object_rig(int rig, const SimObject& o, int pass, float rigT);

/* ====================================================================================
 *  TIER 2 PRESENTATION: the two things the post chain needs FROM the renderer.
 *
 *  Everything else in fx_post.h works on the finished colour and depth buffers and
 *  knows nothing about this file. These two do not, and cannot:
 *
 *    fx_draw_shadow_casters  re-draws the world from the sun, so it has to be the
 *                            SAME meshes the tactical view draws. A shadow cast by a
 *                            different mesh from the one on screen is a bug that only
 *                            shows on the one model where the two disagree, which is
 *                            the worst kind to find.
 *    fx_gather_lights        turns the ENGINE's own live anim list into light
 *                            sources, so an explosion lights the ground because the
 *                            engine says there is an explosion there, not because a
 *                            timer in the renderer said so.
 * ==================================================================================== */

void m3_draw_object_normals(bool lightSplit=false);

/* CLASSIFY BUILDINGS, WALLS AND VEHICLES for their independent F5 groups.
   Vehicle fallback is 0.09, below every real-normal band. Like structures, it is
   written only while that group is active and preserves existing ground normals.
   THE CARTRIDGE'S BUILDINGS AND WALLS, MARKED IN THE NORMAL TARGET, for the STRUCTURES
   group of the F5 panel (fx_state.h, 12p). The light pass knows a remastered structure by
   the class its own normals carry (ebld_mod.h), but a building or wall drawn from the
   cartridge's model writes nothing there, and in that target it is indistinguishable from
   a vehicle or a sprite. So every structure is drawn into the target once more, with
   only a class of its own, 0.05, before the remasters' normals go over theirs: what is
   left at 0.05 afterwards is a structure no remaster answered. 0.05 lies under every band
   the light pass reads as a normal, so such a pixel keeps the plane rebuilt from depth,
   exactly as before it was marked. It needs glBlendEquation (GL 1.4, the grass's own
   loader); a driver without it leaves the cartridge's structures unmarked and says so
   once (grass_crush_gl_load).
   DRAWN ONLY WHILE A STRUCTURE DIAL OR OBJECT SHADOW FILL NEEDS ITS CLASS (fx_struct_active),
   so at neutral settings the target holds what it always held.
   WHAT IT DOES NOT MARK: a cartridge building's pieces once the old shatter owns it as it
   dies (shatter_mod.h draws those), and the translucent faces, which write no depth and
   no normal anywhere. A harvester docked in a refinery is drawn as part of the refinery
   and is marked with it. */
#define STR_CART_CLASS 0.05f
#define VH_CART_CLASS  0.09f
extern const char* STR_CLASS_VS;
extern const char* STR_CLASS_FS;
extern GLuint g_strClassProg;
extern bool   g_strClassTried;
/* Buildings drawn into the target in the last frame, for the dump (stdump). */
extern long   g_strClassDraws, g_strClassSkips;
extern long   g_vhClassDraws;
GLuint str_class_prog(void);
void str_draw_class(void);

/* THE CONSOLE'S OWN LIGHTING, DRAWN ON ITS OWN, so the chain can take it back off.
   The same meshes the world pass drew, with their textures unbound, which leaves the
   per-vertex colour and that colour IS the Nintendo 64's baked shade. The light pass
   divides it out to recover each model's texture and lights that instead.

   Meshes and walls only. Not the terrain, which carries four different things drawn on
   top of it and would lose them; not the sprites, which are camera-facing cards with no
   surface to light; not the water, which has a shader of its own. Each of those leaves
   the target's alpha at zero and is passed through untouched, and that is the whole
   safety property of this arrangement rather than an omission. */
/* Cutout foliage needs the same baked-light removal as opaque models, while
   preserving the actual texture silhouette. RGB is vertex shade; alpha is a class,
   never a filtered leaf coverage value or a different material's direct fraction. */
extern GLuint g_lightBakeProgram;
GLuint light_bake_program(void);
void fx_draw_mesh_bake(void);

/* ---- THE GROUND IN GRAPHICS MEMORY, for the two passes that carry no per-frame term ----
   The sun map's depth-only ground and the ground-normal target used to walk the whole
   cell list every frame, work out four corner heights per cell and hand the result to the
   driver from ordinary memory, which copies it to the GPU again on every draw. Neither
   pass has a camera, shroud, light or time term in its vertices: what they draw is a
   function of the pack, the pads and the handful of globals below, so each is built once
   into a vertex buffer and drawn from there until one of them changes.

   GroundKey is that handful, compared whole, so a field it holds that nothing reads only
   costs a rebuild. The editor rewrites cells and heights in place with no counter of its
   own, so while it is open both passes keep their per-frame path and g_groundGen moves
   every frame. Buffer names are the mission's: game_shutdown hands them back. */
struct GroundKey {
    unsigned gen, pad, shade, cells, surface;
    int gridW, gridH, mapX, mapY, mapW, mapH, margin, clip, relief;
    float base, us, vs;
};

void ground_key_now(GroundKey* k, unsigned shade, int relief, float us, float vs);

struct GroundVbo {
    GLuint    vbo;
    int       state;    /* 0 nothing built; 1 the buffer holds `key`; 2 the driver refused `key` */
    GroundKey key;
    GLsizei   verts;
    /* What the store holds, byte for byte, and where its second block starts, for the
       in-place update below (OPENCNC3D_GROUND_VBO_DIFF). */
    std::vector<unsigned char> held;
    size_t    split;
};
extern GroundVbo g_groundDepthVbo, g_groundNrmVbo;

static bool ground_vbo_current(const GroundVbo& b, const GroundKey& k)
{
    return b.state != 0 && memcmp(&b.key, &k, sizeof k) == 0;
}

void ground_vbo_upload(GroundVbo& b, const GroundKey& k, GLsizei verts,
                              const void* a, size_t aBytes, const void* c, size_t cBytes);

void ground_static_free(void);

/* The ground-normal target's flat cells from the static buffer: the same six vertices per
   cell in the same pack order. Only cell_in_view is asked per frame, and consecutive
   admitted cells go down as one draw, so the triangles drawn and their order are exactly
   those of the immediate loop in fx_draw_terrain_normals. False when that loop has to run
   instead.

   THE COLOUR GOES AS THREE FLOATS, each byte times 1/255, and not as the four bytes it
   could be. A byte colour array is converted on the GPU as byte / 255, correctly rounded.
   The immediate glColor3ubv it replaces did not produce that on macOS: its colours matched
   byte times 1/255, which differs in the last bit for some bytes, and a byte buffer moved
   one pixel of the lit frame by one level in four comparison shots of eighteen. Floats
   made the same way matched in all of them, and three components leave alpha at the 1.0
   glColor3ubv gave. */
struct GroundNrmVert { float p[3]; float c[3]; };

void ground_normals_arrays(int cw, int relief, std::vector<GroundNrmVert>& V,
                                  std::vector<int>& xy);

bool ground_normals_static(int cw);

void ra3d_tree_card_classes(void);
void ra3d_ground_normals(void);   /* ra3d_terrain.h */
static void ra3d_reflect_ground(void);   /* ra3d_terrain.h */

void fx_draw_terrain_normals(void);

void draw_terrain_casters(float minRise);

void terrain_depth_arrays(float us, float vs, std::vector<float>& pos, std::vector<float>& uv);

void draw_terrain_depth(bool submit=true);

/* THE CASTER PASS'S OWN VIEW BOX, in ground cells.
 *
 * fx_draw_shadow_casters is called from two places, and NEITHER of them is looking
 * through the player's camera, so cell_in_view is the wrong test in both:
 *
 *   the SUN MAP    draws the world from the light, into an orthographic box fitted to
 *                  the view rectangle. A wood standing behind the player, or off to the
 *                  side, still casts INTO the frame, so anything the sun's box contains
 *                  has to be submitted whether the camera can see it or not. What the
 *                  box does NOT contain contributes nothing: an orthographic projection
 *                  clips it, and a clipped triangle writes no depth.
 *   the REFLECTION draws the world with the camera's own projection and the modelview
 *                  mirrored about the sea, so what it shows is the camera's view of the
 *                  slab BELOW that plane. Same rays, different pair of heights.
 *
 * Both come out as one XZ rectangle, which is all the object loop needs. For the sun
 * that rectangle is the shadow of the box on the ground plane, taken by clipping the
 * box's twelve edges to the height slab the world actually occupies and bounding what
 * survives -- without the slab the answer is the box's full 4.5R reach along a low sun,
 * which on any map worth culling is the whole map.
 *
 * WHAT THE SUN HALF ACTUALLY SAVES ON A SHIPPED MAP: NOTHING, and that is worth stating
 * rather than leaving to be discovered. The sun box's half width is the larger view
 * extent times 0.71 times shadow_span, so at the shipped span of 1.414 the half width
 * IS the view extent and the box is twice the view across. Measured on the heaviest
 * shipped map, a 62x62 play rectangle at 1280x800: the box comes out 150 by 108 cells,
 * two and a half times the map in each direction, and all 55 trees are inside it at
 * every camera and every zoom tried. Lower the span dial to 0.6 and the box shrinks to
 * 66 by 47, which is how this was confirmed to be tracking its input rather than
 * failing open. So the sun branch pays only on a grid larger than the shipped ones, and
 * it is kept because it costs one box a frame and because the reflection branch beside
 * it, which shares this function, culls hard: 55 trees down to 18 zoomed in. The number
 * the log prints beside the counts is there so nobody has to take this paragraph on
 * trust a year from now.
 */
extern bool  g_castCullOn;
extern float g_castX0, g_castX1, g_castZ0, g_castZ1;

void caster_cull_bounds(void);

/* Can a tree whose trunk is in cell (x,y) reach this caster pass's box? The pad is the
   crown's own reach plus the two cells of float slop every box in this file carries. */
static inline bool tree3d_cell_casts(int x, int y)
{
    if (!g_castCullOn) return true;
    return cell_in_box(x, y, g_treeCullPad, g_castX0, g_castX1, g_castZ0, g_castZ1);
}

/* The existing separate terrain-depth target can survive a frame when its full
   projection and source inputs match. No depth merge, new PCF, or changed bias.
   Other shadow modes keep the original path. */
extern unsigned long g_terrainShadowHits,g_terrainShadowMisses;
extern std::string g_terrainShadowKey;
bool terrain_shadow_cached();
void sun_recv_floor(void);

/* A RED ALERT BUILDING OR TREE WHOSE SHADOW CANNOT REACH THE PICTURE, answered before
   ebld_draw_object rather than inside it. The sun's pass walks every building and tree
   the shroud shows, twice (opaque, then cutout), and each one went through the whole
   chain of lookups (its readiness, its placement, its entry, its model, its stage, its
   residency) before the receiver window (fx_post.h) turned it away. This asks the same
   window the same question about the same box (the footprint either way plus 4 cells,
   from under the lowest ground to 12 above the highest) first. Outside it, the chain
   would have reached that test or stopped earlier, drawing nothing either way, so the
   map is the same. Left to the chain: a structure its placement owns (it draws its rig
   before that test), one going up, sold or dead, Red Alert's props and the ore mine
   (claimed before it), and every tree while the scenery's posed boxes replace the
   footprint box (eterr_preparation_cull_enabled). What moves is only when an unseen
   model type is first made resident: the colour pass of the same frame does it.
   OPENCNC3D_SUN_CASTER_PRECULL=0 restores the walk. */
extern unsigned long long g_sunPreTested, g_sunPreCulled;
bool sun_caster_outside(const SimObject& o);

void fx_draw_shadow_casters(void);

void fx_draw_inf_casters(void);

/* ---- Light sources ----------------------------------------------------------------
   THE CLASSIFICATION IS BY THE CARTRIDGE'S OWN ANIM NAMES, the same names
   effects_mod.h keys its recipes off, so a light source and the particles it lights
   are the same event and cannot drift apart. What each class is WORTH -- radius,
   brightness, colour, whether it fades -- is ours, and is on the panel because it is
   a judgement rather than a decode.

   Note MUZZLE_FLASH itself carries an EMPTY cartridge recipe (the console draws no
   cannon flash at all, see effects_mod.h) and the flash this renderer draws is
   authored by us. Lighting from it is therefore ours twice over, which is exactly why
   it is its own toggle: the project owner's bug list item 12 is that vehicle muzzle flashes do not
   read in play, and a light plus a bloom is the most likely answer to that. */
enum { FXLC_NONE = -1, FXLC_BLAST = 0, FXLC_MUZZLE = 1, FXLC_FIRE = 2 };

int fx_light_class(const char* n);

/* A LIGHT OUTLIVES THE THING THAT LIT IT. (Reported: "When it appears alongside
   the muzzleflash, it instantly disappears again... Whenever a realtime light appears due
   to an explosion, muzzleflash etc. it should fade out. Not instantly disappear.")

   The lights are gathered from the engine's LIVE anim list, so when an anim ends its light
   simply stops existing on the next frame. For a blast that was half hidden by the anim's
   own (1-t)^2 ramp; for a muzzle flash it was total, because GUNFIRE reports stages = 1,
   which makes t identically 0, so its ramp never ran at all: full brightness, then nothing.

   So a light now gets its own life. When its anim is gone the track survives and decays
   over light_fade seconds off the brain's own 15 Hz frame -- never a wall clock, so two
   --shot runs stay byte identical. It keeps the position, radius and peak it died with,
   because a muzzle flash that faded while the tank drove away should leave its glow where
   the shot was, not follow the tank.

   Slots are finite (FX_MAX_LIGHTS) and a fading light must never push out a live one, so
   the candidates are ranked by power and the brightest win, ties broken on the anim id so
   the choice is the same on every run. */
struct FxLightTrack {
    int   cls, lastSeen;
    bool muzzleFlash;
    float x, z, y, radius, power;
};
extern std::map<int, FxLightTrack> g_fxLightTrack;

static bool ra3d_anim_companion(const EfxAnim& a);   /* ra3d_effects_mod.h, below */
void fx_gather_lights(void);

void apply_move_smoothing(void);

void terrain_range_refresh(void);

#include "dosclassic_mod.h"
#include "ra3d_props_mod.h"     /* Red Alert's own props as their remastered models, under Enhanced */
#include "ra3d_sprites_mod.h"   /* Red Alert in the 3D modes: its own sprites on the 3D ground */
#include "gun_game_roster_render.h"
#include "ra3d_ore_mod.h"       /* and its ore, gems and ore mine as their models, under Enhanced */
#include "ra3d_effects_mod.h"   /* and OpenCNC3D's effects in place of its anim cards, under Enhanced */
#include "ra3d_efxm_mod.h"      /* and its own effects, particles and 3D forms, under Enhanced */
#include "ra3d_atom_mod.h"      /* and its atom bomb's own blast in 3D, under Enhanced */
/* (the indoor walls' floor swap, which the ground's sheet asks: ra3d_interior_mod.h) */
void ra3d_interior_floor_swap(char name[17], int* icon, int x, int y);
static bool ra3d_interior_swapping(void);
#include "ra3d_terrain.h"   /* Red Alert's ground in the 3D view, under Enhanced */
#include "ra3d_interior_mod.h"   /* and its indoor missions' walls in 3D, under Enhanced */
#include "bounce_mod.h"   /* the light the ground throws back up, under Enhanced */

static float ra3d_detail_texels(void)
{
    return g_ra3d.ok && g_ra3d.set==FX_TEX_ENH && g_ra3d.theater!='I' ? (float)g_ra3d.ts : 0.0f;
}
static bool ra3d_detail_plants(void) { return ra3d_detail_texels()>0 && g_ra3d.theater=='T'; }
static const char* ra3d_detail_rock_theater(void) { return ra2d_theater_letter()=='S'?"WINTER":"TEMPERAT"; }

#include "perf_trace.h"
#include "startup_trace.h"
/* (each names its half of a tick as the crash stage while it runs, and hands the stage
   back: see WHERE IT DIED) */
static bool perf_trace_brain_advance() {
    const char* const stage=g_bootStage;g_bootStage="mission running: the engine's tick";
    bool result;
    if(!perf_trace_enabled())result=brain_advance(0);
    else{const Uint64 t=perf_trace_now();result=brain_advance(0);perf_trace_add_sim(t);}
    g_bootStage=stage;return result;
}
static void perf_trace_refresh_objects() {
    const char* const stage=g_bootStage;g_bootStage="mission running: reading the engine's world";
    if(!perf_trace_enabled())refresh_objects();
    else{const Uint64 t=perf_trace_now();refresh_objects();perf_trace_add_refresh(t);}
    g_bootStage=stage;
}

#include "destruction_trace.h"

/* PER-PASS FRAME PROFILE, opt in (OPENCNC3D_FRAMEPROF=1). A mark closes the section that
   ran since the previous mark; a frame is everything from one fprof_end to the next, so
   the engine tick, the object refresh and the swap are counted with the drawing. Every
   five seconds FRAMEPROF| prints each section's mean CPU milliseconds, and any frame over
   25 ms and over twice that window's mean prints as FRAMESPIKE| with every section of 1 ms
   or more. CPU time only: nothing here waits for the GPU, so a GPU-bound frame shows up
   as a long "swap", which is the right place for it to show. */
extern int    g_fpOn;
extern Uint64 g_fpFrame0, g_fpLast, g_fpWin0;
struct FpSec { const char* name; double ms, sum; };
/* Room for every section a frame marks. A section past the end is not recorded, and its
   time then lands in the next section that is, so the report says so once when it fills. */
#define FPROF_SECTIONS 64
extern FpSec  g_fpSec[FPROF_SECTIONS];
extern int    g_fpN, g_fpFrames;
extern double g_fpWinSum, g_fpWinWorst;
/* A script that reports its own windows (fprofreport) owns them: the five-second report
   stands down from its first call, so a window of scripted frames longer than five
   seconds is not cut in two. */
extern bool   g_fpManual;
static double fprof_now_ms(Uint64 a, Uint64 b)
{
    return (double)(b - a) * 1000.0 / (double)SDL_GetPerformanceFrequency();
}
/* The questions the window's frames asked the driver (gl_state_cache.h counts them):
   their mean and worst per frame. */
extern unsigned long g_fpQueryWin, g_fpQueryWorst;
void fprof_report(Uint64 t);

void fprof_end(void);

/* The window so far, printed now. A scripted benchmark (framebench) closes every frame
   with fprof_end itself, and on a fast machine it is over long before five seconds of
   frames have passed. */
static void fprof_flush(void)
{
    gpu_prof_collect(true);
    if (g_fpOn <= 0 || !g_fpFrames) return;
    fprof_report(SDL_GetPerformanceCounter());
}

void draw_place_ghost(void);

#include "harvester_fx_mod.h"
#include "rally_mod.h"   /* the race mode: its state, controls, camera and HUD */

#include "gun_game_hud.h"
#include "gun_game_ability_hud.h"

extern int g_gunHeldChoice, g_gunHeldToken;
extern Uint32 g_gunHeldSince;
static constexpr Uint32 GUN_CHOICE_HOLD_MS = 1500;

void gun_game_clock(int x, int y, int w, int h, int scale, Uint32 held);

bool gun_game_hud(int fbw, int fbh, int click_x = -1, int click_y = -1);

/* The see-through pass for cloaking vehicles (cloak_ghost) where nothing relights the
   picture afterwards (cloak_screen_now says when): a constant share of the model over what
   is behind it, per vehicle, its solid and cut-out parts, then its translucent parts at
   their own alpha times that share (left out, they took the cartridge Stealth Tank's
   glassy top off the moment it began to cloak). The player's own reads as a dark ghost.

   EACH VEHICLE'S DEPTH GOES DOWN FIRST, colour masked off, and its colour then lands only
   on its nearest surface. Blended with no depth of its own, every face of the model was
   drawn in the order the model lists them, its underside and far side over its top: a
   tank at a share of 1 came out darker than the same tank solid and without its top
   plate, a pop the moment cloaking began. The depth it leaves is why this pass is drawn
   after the soldiers and the effects (draw_frame). It casts no shadow. */
static void cloak_draw_one(const SimObject& o, int mode)
{
    if (g_ra3dSprites) { evhc_draw_object(o, mode); return; }
    const int mi = world_mesh_for(o);
    if (mi >= 0) draw_object_mesh(mi, o, mode);
}
void cloak_draw_ghosts(void);

/* THE 1995 SHIMMER OVER A CLOAKING VEHICLE, UNDER ENHANCED ONLY (fx_cloak_shimmer_apply
   draws it; this marks where). The 1995 engine shimmers a cloaking unit from its first
   stage to its last, and the player's own fully cloaked one for as long as it stays
   cloaked; another house's fully cloaked unit is not drawn at all, and neither is its
   shimmer. Here it comes in over the first half of the stages (the 1995 INDISTINCT and
   DARKEN stages, where the shimmer runs over the unit still drawn) rather than at full
   strength on the first: at full strength over a solid tank it shifts the tank's own
   bright pixels, and the tank jumped by a fifth of itself between two frames. For the
   same reason another house's tank lets it go again over the last quarter (the 1995
   RIPPLE stage, the shimmer alone), where in 1995 it stops on the frame the unit is
   hidden: at full strength to the last stage, the tank's last trace vanished at once.
   N64 keeps the cartridge's plain fade, and Classic draws the 1995 shimmer itself. */
#ifndef GL_CONSTANT_COLOR
#define GL_CONSTANT_COLOR 0x8001
#endif
/* UNDER ENHANCED THE PLAYER'S OWN GHOST ALSO DARKENS THE GROUND UNDER ITS SHAPE, to this
   share of its brightness (the shimmer's pass lays it down, and the shimmer then moves
   it with the ground, as in 1995). Under the light pass the ghost's darkened pixels are
   lit again and averaged over the frames with the ground's, so its outline came out soft
   and over the dark Enhanced grass it was easy to lose. Measured over the tank's own
   pixels, the ghost alone is about 0.4 of the ground's brightness on Tiberian Dawn's
   grass and about 0.6 on Red Alert's snow; the 1995 engine's SHADOWY darkening is 0.41
   (Map.FadingShade, 150/256 of the way to black). At 0.50 this took the grass's ghost to
   black, so it only takes the light ghosts down toward the 1995 figure. */
static const float CLOAK_GHOST_SHADE = 0.75f;
static float cloak_shimmer(const SimObject& o)
{
    if (!cloak_ghost(o) || cloak_rally_ghost(o)) return 0.0f;
    const float d = cloak_depth(o);
    float w = d >= 0.5f ? 1.0f : d / 0.5f;
    if (!cloak_ours(o) && d > 0.75f) w = std::min(w, (1.0f - d) / 0.25f);
    return w;
}
static bool cloak_shimmer_mode(void)
{
    return !g_fx.dos_classic && fx_mode_of(&g_fx) == FX_MODE_ENHANCED;
}
static bool cloak_shimmer_now(void)
{
    return g_fxActive && cloak_shimmer_mode();
}
bool cloak_scene_px(float x, float y, float z, float* px, float* py);
/* The mask: called by the chain with its mask target bound and cleared to white, its own
   depth cleared, the camera loaded; once for the depth (colour off) and once for the
   colour (colour != 0, tested against that depth). Every vehicle is drawn whole (no
   screen door, no darkening: in the colour pass what it writes is thrown away by the
   blend, which multiplies the mask by a constant), its opaque and cut-out parts. The
   player's own ghost also asks for its ground's darkening, in blue. Answers how many it
   drew, the size of one 1995 pixel (a twenty-fourth of a cell at the vehicle) in the
   target's pixels, and the engine's frame for the shimmer's step; with no pointers, only
   whether there is anything to draw. */
extern float g_cloakShimmerPix;   /* the last shimmer's 1995 pixel, for cloakprobe */
int cloak_shimmer_mask(float* pix, int* step, int colour);

void draw_frame(int fbw, int fbh);

/* ================================================================================== *
 *  PNG writer (zlib only)
 * ================================================================================== */

static void put_be32(std::vector<unsigned char>& v, uint32_t x)
{
    v.push_back((unsigned char)(x >> 24));
    v.push_back((unsigned char)(x >> 16));
    v.push_back((unsigned char)(x >> 8));
    v.push_back((unsigned char)x);
}

void png_chunk(std::vector<unsigned char>& out, const char* tag,
                      const unsigned char* data, size_t len);

bool grab_and_write(const char* path, int w, int h);

/* ================================================================================== *
 *  Boot the brain
 * ================================================================================== */

const char* find_brain(const char* explicitPath);

/* The brain is loaded and initialised ONCE per process, and re-armed per mission.

   This is not a shortcut, it is what the DLL's own contract says. CNC_Init runs
   DLL_Startup (command line parsing, timers, the file system search path) and
   DLLExportClass::Init (the player id table), neither of which is idempotent or has
   a matching teardown -- CNC_Shutdown only frees the mod search paths. What IS
   built to be called again is CNC_Start_Custom_Instance: its first real act is
   Clear_Scenario(), then it re-reads the .INI/.BIN, resets the sidebars and the
   player context, and recomputes the start positions (dllinterface.cpp:1350-1440).
   So "start a second mission" means "call Start_Custom_Instance a second time",
   and nothing else. */
/* ====================================================================================
 *  SKIRMISH: hand the engine a lobby before the scenario is read.
 *
 *  The engine has a complete computer opponent already, the Red Alert expert system, and
 *  every arm of it is gated on the game NOT being a normal single player game. So a
 *  skirmish is not an AI we write; it is an instance we start differently. Two calls do
 *  it: this one, which fills the multiplayer globals, and then
 *  CNC_Start_Custom_Instance with its multiplayer flag set.
 *
 *  THE ORDER IS NOT A STYLE CHOICE. Reading the scenario INI is what assigns houses, and
 *  it assigns them out of the globals this call fills. Hand the lobby over afterwards and
 *  the match starts with no players in it.
 *
 *  THE HUMAN MUST BE PLAYER 0 AND CARRY ID 0. Every state fetch in this renderer passes a
 *  player id of 0, and the engine resolves that id by looking it up in the lobby. Give the
 *  human any other id and every single state fetch returns false: no map, no sidebar, no
 *  shroud, a blank screen with no error.
 * ==================================================================================== */
/* RED ALERT'S COUNTRIES, as its engine numbers them (HousesType, redalert/defines.h). A Red
   Alert match seats a country rather than a side: it decides the build list (an Allied
   country builds the Allied tree, the USSR and Ukraine the Soviet one) and the default
   colour, and the side follows from it. */
enum {
    RA_HOUSE_SPAIN = 0, RA_HOUSE_GREECE, RA_HOUSE_USSR, RA_HOUSE_ENGLAND,
    RA_HOUSE_UKRAINE, RA_HOUSE_GERMANY, RA_HOUSE_FRANCE, RA_HOUSE_TURKEY, RA_HOUSE_COUNTRIES
};
static const char* const RA_COUNTRY_NAME[RA_HOUSE_COUNTRIES] = {
    "Spain", "Greece", "USSR", "England", "Ukraine", "Germany", "France", "Turkey" };

/* 1 when the country plays the Soviet side. */
static int ra_country_soviet(int country)
{
    return country == RA_HOUSE_USSR || country == RA_HOUSE_UKRAINE;
}

int ra_country_from_name(const char* name);

bool arm_skirmish(const GameOpts* o);

/* WHAT THE ENGINE ACTUALLY BUILT OUT OF THE TEAMS, read back rather than assumed.
 *
 * The alliance is formed inside GlyphX_Assign_Houses, which runs during the scenario
 * load -- after arm_skirmish and after CNC_Start_Custom_Instance -- so the only honest
 * proof that a team number turned into an alliance is to ask the engine afterwards.
 * Get_Player_Info_State answers with HouseClass::Get_Ally_Flags, a mask over HousesType
 * (HOUSE_MULTI1 is 4, so a skirmish's bits live at 4 and up) and NOT over lobby seats:
 * GlyphX_Assign_Houses hands out the MULTI houses with Random_Pick (:966), so which bit
 * belongs to which seat is not knowable from here. The COUNT is, and it is the whole
 * assertion: one bit means allied with nobody but itself, two means one ally.
 *
 * Only the local player is asked. Set_Player_Context moves PlayerPtr and the renderer
 * reads the world through the same pointer, so walking the other seats to read their
 * flags would leave the view belonging to a computer. */
extern int g_skirmishTeamsOk;   /* see game_skirmish_teams_ok in cnc_game.h */

void skirmish_report_teams(const GameOpts* o);

bool skirmish_open_camera(void);

extern bool g_brainLoaded;
/* Whether the RUNNING match is a skirmish. Not the same question as the option, because
   the option is re-read on every mission start and the campaign runs in the same process. */

/* THE COMPUTER PLAYERS' DIFFICULTY in a Red Alert match, set just before the scenario is
   read. A skirmish takes Red Alert's own skirmish slider rule (the person's handicap moves
   opposite to the computers'); a network match moves only the computers', and sets it on
   every peer even when nothing was chosen, so a peer that played something else before in
   the same process starts the same match as the others. */
static void ra_match_difficulty(const GameOpts* o, bool skirmish)
{
    if (!o || !o->ra3d || !skirmish) return;
    /* Skills never select a combat/economy handicap. Campaign selection is separate. */
    if (BrainSetCampaignDifficulty) BrainSetCampaignDifficulty(1);
    if (BrainSetComputerDifficulty) BrainSetComputerDifficulty(1);
}

bool ra_prepare_carryover(const char* scen,int build,const char* content);

bool boot_brain(const char* dylib, const char* content, const char* dir,
                       const char* scen, int build, const GameOpts* o);

void report_coverage(void);

void report_anim(void);

/* ================================================================================== *
 *  Camera input, shared by the live loop and the script runner
 * ================================================================================== */

/* HOW WIDE THE SCROLL STRIP IS, IN WINDOW POINTS: the unit the hand moves in, not the
   unit the framebuffer counts in. edge_px() is the only thing that turns it into
   drawable pixels and every test in this file goes through it. */
static const int   EDGE_PT    = 12;

/* TWELVE POINTS OF REAL MOUSE TRAVEL ON ANY DISPLAY, which is not what this was.
   The strip used to be twelve DRAWABLE PIXELS, and that is twelve points of travel on a
   plain display and SIX on a 2x one: the same constant meant half the gesture on every
   machine that scales, and the editor's playtest is exactly such a path. It got worse at
   the far end, because at 2x a window point becomes two pixels, so the pointer's column
   is always even, the last column of the framebuffer is odd, and the outermost pixel of
   the strip could not be reached at all. Scaling here rather than widening the constant
   keeps the target the same SIZE UNDER THE HAND wherever it runs, which is the thing the
   player is actually aiming at. */
static int edge_px(void)
{
    const float s = g_uiBacking > 0.0f ? g_uiBacking : 1.0f;
    const int   p = (int)((float)EDGE_PT * s + 0.5f);
    return p < 1 ? 1 : p;
}

/* ---- THE CAMERA GRAB, one of them, shared by two buttons --------------------------
   Holding the MIDDLE button has panned the camera from the start; holding the RIGHT
   button now does the same thing. The pan itself is pan_drag either way. What lives here
   is the small amount of state around it, lifted OUT of the SDL event loop so that a
   script verb can drive the identical machine -- the same move ui_right_press made and
   for the same reason, that a gesture living inline in the handler can only be tested by
   simulating SDL, and the suite's verbs never build an SDL event.

   ONE DRAG AT A TIME, OWNED BY THE BUTTON THAT STARTED IT. cam_drag_begin declines while
   another button is already panning, and cam_drag_end ignores a release from any button
   but the owner. That is the whole answer to holding both buttons: the second one
   contributes nothing and letting it go does not strand the pan the first one started. */
extern bool  g_camDrag;   /* a grab-drag is panning the camera right now */
extern Uint8 g_camDragBtn;       /* which SDL button owns it */
extern float g_camDragC, g_camDragR;   /* the incremental anchor */

void cam_drag_begin(Uint8 btn, float c, float r);

void cam_drag_to(float c, float r, int fbw, int fbh);

static void cam_drag_end(Uint8 btn)
{
    if (g_camDrag && g_camDragBtn == btn) { g_camDrag = false; g_camDragBtn = 0; }
}

/* ---- THE RIGHT BUTTON: A CLICK OR A DRAG, decided by travel -----------------------
   The right button is the busiest one in the game. On the radar it navigates, on the
   build column it holds or cancels production, and on the map it walks the cancel ladder
   in ui_right_press, which leaves a mode or, failing that, drops the selection -- and one
   rung of that ladder, an armed attack-move being dropped, is asserted by a gate. None of
   it may be lost, so a right press only becomes a pan by EARNING it, and the one honest
   test is how far the pointer travelled before the button came up.

   THE PRICE, stated plainly: the click fires on RELEASE instead of on press. There is no
   way to have both. A press that acted immediately would drop the selection every time
   the view was dragged, which is the whole defect this is here to avoid. The delay is the
   length of the click, and nothing else about the click changes: it is delivered at the
   point the button went DOWN, so what happens is byte for byte what happens today.

   NO TIMER, ON PURPOSE. A hold-to-pan rule would swallow the cancel of anyone who presses
   the button deliberately and holds it for a beat before letting go, and that is an
   ordinary hand. Travel is the only thing measured.

   THE THRESHOLD IS IN WINDOW POINTS, converted the way the edge strip is, so it is the
   same distance under the hand on a 2x display as on a plain one. The band on the LEFT
   button has a threshold of its own, lband_px below, which never falls under this one.
   Six points sits in a wide empty gap -- jitter on a click is a point or two, and
   nobody pans on purpose by less than tens of points. It is half
   EDGE_PT deliberately, so the file holds one measure of "a small distance under the
   hand" rather than two unrelated guesses, and it is a named constant so the balance of
   the two failures (a shaky cancel that pans, against a small deliberate pan that
   deselects) can be moved without hunting for a literal. */
static const int RDRAG_PT = 6;

static int rdrag_px(void)
{
    const float s = g_uiBacking > 0.0f ? g_uiBacking : 1.0f;
    const int   p = (int)((float)RDRAG_PT * s + 0.5f);
    return p < 1 ? 1 : p;
}

/* ---- THE LEFT BUTTON: AN ORDER OR A BAND, decided by travel ------------------------
   1995 raises the band only once the pointer is MORE THAN FOUR of the game's own pixels
   from the press, on either axis (DisplayClass::Mouse_Left_Held, the IsTentative arm, the
   same test in both games). Short of that the release is the ordinary click, delivered
   where the button came up. 1995's band replaces the selection whether it catches anything
   or not (Select_These calls Unselect_All first); here a fresh band that catches nothing
   keeps the selection instead (ui_band_select). Only the threshold is carried here.

   THOSE WERE LARGE PIXELS. The DOS screen is 200 lines tall, so four of them is a
   fiftieth of its height. A few DRAWABLE pixels is a small fraction of that on any modern
   window and half of it again on a 2x display, and a click given while the hand is still
   moving travels further than that between press and release: it became a band, the
   band caught nothing, and the selection went with the order. The same share of the
   drawable height keeps the 1995 margin at every window size and backing scale. (Red
   Alert's Windows 95 build ran the same constant on a 400-line screen; the DOS share is
   used for both games, the more forgiving of the two.)

   NEVER LESS THAN THE RIGHT BUTTON'S THRESHOLD, so a very small window cannot bring the
   slop down to the jitter of an ordinary click. */
static const int LBAND_DOS_PX    = 4;      /* Mouse_Left_Held: ABS(x - BandX) > 4 */
static const int LBAND_DOS_LINES = 200;    /* the DOS screen's height */

static int lband_px(int fbh)
{
    const int p     = (int)((float)fbh * LBAND_DOS_PX / LBAND_DOS_LINES + 0.5f);
    const int least = rdrag_px();
    return p < least ? least : p;
}

/* Has a held left press travelled far enough to be a band. The SDL loop asks it on every
   motion and latches the answer; the lgesture script verb asks it once for a straight
   move, whose farthest point on both axes is its end. */
static bool lband_travelled(float c0, float r0, float c1, float r1, int fbh)
{
    const float t = (float)lband_px(fbh);
    return fabsf(c1 - c0) > t || fabsf(r1 - r0) > t;
}

extern bool  g_rbDown;   /* the right button is down and undecided */
extern bool  g_rbMoved;   /* it travelled: this press is a drag, not a click */
extern bool  g_rbNoPan;   /* it went down on HUD chrome, so it can never pan */
extern float g_rbDownC, g_rbDownR;
/* WHERE THE POINTER IS STANDING, which is what a PUSH reads and a grab does not: a grab is
   incremental and answers a delta, a push is positional and answers a distance from the
   middle of the screen. Written by ui_rbtn_move so the script path has the same pointer
   the live loop's own mouseC/mouseR gives. */
extern float g_rbPushC, g_rbPushR;

/* IS THE PUSH SWITCHED ON. One reader, and it does NOT ask g_fx.enabled: the master switch
   governs the PICTURE, and how the game is driven stays the player's. */
static bool rpush_active(void) { return g_fx.right_drag_scroll != 0; }

/* THE ONE "SOMETHING IS ALREADY MOVING THE VIEW" TEST. The edge strip must never add to a
   grab or to a push. g_camDrag used to be the whole of it, because the right button's pan
   set that flag and the suppression came for free; it does not any more. */
static bool cam_pan_busy(void) { return g_camDrag || g_rbPush; }

static void cam_drag_reset(void)
{
    g_camDrag = false; g_camDragBtn = 0;
    g_rbDown = g_rbMoved = g_rbNoPan = false;
    g_rbPush = false;
}

void click_probe(float col, float row, int fbw, int fbh,
                        int* probe, bool* onObject, bool* ours);

/* Is a structure command, a placement or an armed verb holding the pointer? Then a click
   belongs to that mode, in every scheme. */
static bool click_mode_active(void)
{
    return sb_placing() || g_amArmed || sb_super_armed() || g_sbPowerOn || g_sbRepairOn
        || g_sbSellOn || g_gunLaunch.active || ga_open();
}

void ui_right_modern(float mc, float mr, int dw, int dh, bool* lpress, bool* band,
                            SDL_Keymod km);

/* What the right button's press was latched with: Modern's order on the release instead
   of the cancel, and the drag that grabs the map instead of pushing it when the right
   button is the map drag button. Both come in from the SDL handler; a script verb asks
   for them by name. */
extern bool g_rbModern;
extern bool g_rbGrab;

void ui_rbtn_down(float mc, float mr, int fbw, int fbh, bool* lpress, bool* band,
                         bool modern = false, bool grab = false);

void ui_rbtn_move(float mc, float mr, int fbw, int fbh);

/* THE GESTURE IS ABANDONED without doing either thing. Two callers: the editor takes the
   button back (there it is the look camera), and the window loses focus, after which the
   release is delivered to somebody else or not at all -- and a press left latched would
   pan the map on the next bare mouse move with no button held. */
static void ui_rbtn_cancel(void)
{
    if (!g_rbDown) return;
    g_rbDown = g_rbMoved = g_rbNoPan = g_rbPush = g_rbModern = g_rbGrab = false;
    cam_drag_end(SDL_BUTTON_RIGHT);
}

void ui_rbtn_up(int fbw, int fbh, bool* lpress, bool* band, SDL_Keymod km = KMOD_NONE);

void ui_lbtn_release(float pc, float pr, float mc, float mr, int fbw, int fbh,
                            bool band, bool dbl, SDL_Keymod km, bool modern = false);

int edge_scroll(int mx, int my, int fbw, int fbh, float dt);

/* ONE FRAME OF EDGE SCROLL AS THE POINTER SEES IT: the step, then the map clamp, and the
   answer kept for the cursor. The clamp is the frame's own (clamp_camera runs again before
   the draw and changes nothing a second time); it is asked here because whether the view
   could move at all is the barred arrow's whole question. Shared by the live loop and the
   `edgecursor` script verb, so a gate measures the path a player has. */
static void edge_step(int mx, int my, int fbw, int fbh, float dt)
{
    const float x0 = g_camX, z0 = g_camZ;
    g_edgeDir = edge_scroll(mx, my, fbw, fbh, dt);
    clamp_camera(fbw, fbh);
    g_edgeBlocked = g_edgeDir >= 0 && fabsf(g_camX - x0) < 1e-6f && fabsf(g_camZ - z0) < 1e-6f;
}

/* THE CAMERA'S OWN CLOCK. Every scroll gesture spends a speed times the frame time, so
   the evenness of the frame time IS the evenness of the scrolling. The frame loop's own
   clock is SDL_GetTicks, which counts whole milliseconds: at 60 frames a second the
   steps came out as 16 and 17 ms in an uneven rhythm, and at a few hundred frames a
   second (vertical sync off, the default) as 2, 3 and 4, and sometimes 0, so the view
   advanced in visibly uneven steps even when the frames themselves were even. The
   camera now reads the high resolution counter instead, and smooths it: a running
   average over the last few frames, so a single frame that took longer than its
   neighbours spreads its catch-up over the frames that follow instead of jumping the
   view in one. Nothing is lost, only spread: the average lags the real time by a bounded
   amount and gives it back, so a held scroll still covers the distance its speed says.
   The stall ceiling is kept, so a hitch still cannot teleport the camera.

   ONLY THE CAMERA READS THIS. The engine tick, the editor brush and everything else
   keep the millisecond clock they were paced with. Classic still draws its map in whole
   1995 pixels; a smoother clock makes those steps arrive more evenly, nothing more.
   --noscrollsmooth puts the camera back on the millisecond clock, for an A/B. */
extern bool   g_camClockSmooth;
extern double g_camDtAvg;
static float cam_dt_smooth(double raw)
{
    if (raw < 0.0)  raw = 0.0;
    if (raw > 0.10) raw = 0.10;          /* a stall must not teleport the camera */
    if (g_camDtAvg < 0.0) g_camDtAvg = raw;
    else                  g_camDtAvg += (raw - g_camDtAvg) * 0.25;
    return (float)g_camDtAvg;
}

/* THE HELD-EDGE PROBE, for a gate and nothing else. A scroll that LOOKS uneven is a
   property of the live loop as a whole: the frame clock, the camera's clock, the engine
   ticks landing between frames, the map clamp and the draw. The script verbs step the
   camera in isolation and cannot see any of that, so this drives the live loop itself,
   headless, with the pointer held in an edge strip:

     OPENCNC3D_SCROLLPROBE=X,Y,FROM,FRAMES[,MODE]
         from loop frame FROM, hold the pointer at window pixel X,Y for FRAMES frames
         (armed and focused, as a hand that has moved there), then end the run. MODE
         0, 1 or 2 switches to Classic, N64 or Enhanced on the first frame.
     OPENCNC3D_SCROLLPROBE_CLOCK=MS[,MS...]
         a virtual frame clock: each frame takes the next of these times, cycling. The
         loop's clock (and so the engine's ticks) reads it in whole milliseconds, as it
         reads SDL_GetTicks; the camera's clock reads it exact, as it reads the high
         resolution counter. Without it the real clocks run.
     OPENCNC3D_SCROLLPROBE_DUMP=DIR
         every held frame is also written to DIR/fNNNN.png.
     OPENCNC3D_SCROLLPROBE_CAM=X,Z
         the camera is put there (and clamped) just before the hold begins, so a run
         can start where the map leaves room to scroll.

   Each held frame prints one SCROLLPROBE line after the draw: the virtual time, the
   engine tick count, the camera, its look-at height, and two screen positions through
   the renderer's own projection (Classic's whole-pixel floor included): `step`, how far
   the ground point that sat under the view's centre at the end of the previous frame
   moved on the screen between that frame and this one, which is how far the picture
   moved under the eye; and `scr`, where the ground point under the centre when the hold began is
   drawn now. `grid` is the same step for the ground under nine points spread over the
   screen, so a picture that moves evenly at its centre but bobs at its top or bottom is
   seen too. Nothing here runs unless the variable is set. */
struct ScrollProbe {
    bool   on = false, anchored = false;
    int    x = 0, y = 0, from = 0, frames = 0, mode = -1, seen = 0, held = 0;
    double clock[64] = {0};
    int    nclock = 0, iclock = 0;
    double vnow = -1.0, lastDt = 0.0;
    float  ax = 0.0f, ay = 0.0f, az = 0.0f;      /* the ground under the centre at the start */
    float  px = 0.0f, py = 0.0f, pz = 0.0f;      /* ... and at the end of the last frame */
    float  sc = 0.0f, sr = 0.0f;                 /* where that last one was drawn then */
    /* nine ground points under a 3x3 grid of the screen at the end of the last frame,
       where they were drawn then, and whether the grid has been taken yet */
    float  gw[9][3] = {{0}}, gs[9][2] = {{0}};
    bool   grid = false;
    char   dump[480] = {0};
    bool   haveCam = false;
    float  camX = 0.0f, camZ = 0.0f;
};
extern ScrollProbe g_sprobe;
void sprobe_init(void);
double sprobe_now(double real);
static bool sprobe_holding(void)
{
    return g_sprobe.on && g_sprobe.seen >= g_sprobe.from
        && g_sprobe.held < g_sprobe.frames;
}

bool rpush_step(float mc, float mr, int fbw, int fbh, float dt);

bool edge_scroll_allowed(int mx, int my, int fbw, int fbh);

#endif /* EYES_DECL_MATCH_H */
