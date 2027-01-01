/* eyes_decl_input.h -- types, shared variables and functions of the game view.
   Part of eyes_internal.h, which includes these headers in the order they need. */
#ifndef EYES_DECL_INPUT_H
#define EYES_DECL_INPUT_H

bool edge_push_from_outside(SDL_Window* win, int dw, int dh,
                                   float mscaleY, int* outC, int* outR);

bool edge_cover_decide(int rx, int ry, int ww, int wh, int dw, int dh,
                              int* outC, int* outR);

bool edge_push_covered(SDL_Window* win, int dw, int dh, int* outC, int* outR);

bool playtest_edge_push(SDL_Window* win, int vpX, int vpY, int dw, int dh,
                               float mscaleX, float mscaleY, int* outC, int* outR);

/* ================================================================================== *
 *  Round-trip verification of the inverse transform
 *
 *  Two directions, because either one alone can hide a bug:
 *    cell  -> screen -> cell   catches a wrong inverse
 *    pixel -> world  -> pixel  catches a wrong forward, and is the one picking uses
 *
 *  BOTH CAMERAS ARE TESTED, every time. A toggle whose second half quietly puts every
 *  click on the wrong cell would be worse than no toggle, and the only way to know is to
 *  run the same numeric proof against both paths.
 *
 *  One thing is genuinely different under perspective and is handled rather than papered
 *  over: a cell can be BEHIND the camera. With the eye 8.7 cells up and 7.8 cells south
 *  of its target, everything more than ~17.5 cells south of the target at the default
 *  zoom is behind the near plane, and a 64x64 grid always contains some. Those samples
 *  have no screen position to round-trip, so they are counted and skipped, and the count
 *  is printed rather than hidden. The pixel half skips nothing: every pixel of the window
 *  hits the ground in front of the camera, because the horizon is off the top of the
 *  screen at every legal pitch.
 * ================================================================================== */

int unproject_test_mode(int fbw, int fbh, int mode);

static int unproject_test(int fbw, int fbh)
{
    const int a = unproject_test_mode(fbw, fbh, CAM_N64);
    const int b = unproject_test_mode(fbw, fbh, CAM_ORTHO);
    printf("UNPROJ| overall: N64 %s, OLD %s -> %s\n",
           a ? "FAIL" : "PASS", b ? "FAIL" : "PASS", (a || b) ? "FAIL" : "PASS");
    return (a || b) ? 1 : 0;
}

/* ================================================================================== *
 *  Scripted input
 *
 *  Everything a hand at the keyboard could do to the camera and the selection, driven
 *  from a text file so a run is reproducible and reviewable without a human watching.
 *  Every command prints a machine-readable line, so the script IS the test.
 * ================================================================================== */

static void print_cam(const char* tag)
{
    /* The old four fields first and unchanged, so anything already parsing this line
       keeps working; the camera mode and its distance are appended. */
    printf("CAM|%s|x=%.3f|z=%.3f|zoom=%.3f|mode=%s|dist=%.1f|pitch=%.3f\n",
           tag, g_camX, g_camZ, g_zoom, cam_mode_name(), g_dist,
           g_camMode == CAM_N64 ? n64_pitch() * 180.0 / M_PI : (double)PITCH_DEG);
}

void print_pick(float col, float row, const PickInfo& p);

/* ==================================================================================
 *  THE COMMAND KEYS (fx_input.h). One table, g_fx.keybind, says which key gives which
 *  command; the Key Bindings page writes it and the settings file remembers it.
 *
 *  ONE FUNCTION ANSWERS A KEY, kb_key, and both the SDL key handler and the `keypress`
 *  script verb call it, so a gate pressing a key proves the hand's path. It answers in this
 *  order, and the order is the whole of the binding's rules:
 *    1. A Gun Game's own keys (X chronoshift, C and Z dodge, E ability, Q crate) keep their
 *       physical meaning in a match, ahead of any binding, as they did before bindings.
 *    2. Ctrl or Cmd chords belong to the map editor (save, undo, redo, play) and to Ctrl+P,
 *       never to a command.
 *    3. The key's command, if it has one. A command the editor has no use for (the ones
 *       that select or build) is left alone while the editor is open, as before.
 *  Anything else falls through to the fixed keys in the handler's switch.
 * ================================================================================== */
static const char* kb_cfg_name(int code) { return SDL_GetKeyName((SDL_Keycode)code); }
static int kb_cfg_code(const char* name) { return (int)SDL_GetKeyFromName(name); }
/* Installed before main runs, so every settings file this program reads or writes names
   its keys, whichever entry point reaches fx_load first. */
extern const bool s_kbHooksSet;

const char* kb_reserved(int code, int scancode);
/* The key a command answers to now. Its own, except that with "WASD scrolls map" on, a
   command on W, A, S or D moves to the nearest key that is free: by default attack-move to
   Q, stop to F and rebuild to R. The player's own binding is kept, and is back when the
   switch goes off. */
int kb_effective(int cmd);
/* The command a key gives, or -1. A RESERVED key gives none even when the table names it:
   the page refuses one, but a hand-edited settings file can still say "key.stop Escape",
   and a binding there would shadow the menu key (or a control group) for good. */
static int kb_command_for(int code)
{
    for (int k = 0; k < FXK_COUNT; k++)
        if (g_fx.keybind[k] == code)
            return kb_reserved(code, (int)SDL_GetScancodeFromKey((SDL_Keycode)code)) ? -1 : k;
    if (g_fx.wasd_scroll)
        for (int k = 0; k < FXK_COUNT; k++)
            if (kb_effective(k) == code) return k;
    return -1;
}

int kb_assign(int cmd, int code, int scancode, char* msg, int msglen);

static void kb_reset(void)
{
    for (int k = 0; k < FXK_COUNT; k++) g_fx.keybind[k] = FX_KEYS[k].code;
    g_fx.grab_button = (float)FX_GRAB_MIDDLE;
    printf("KEYS|reset|every command key and the drag button to the defaults\n");
    fflush(stdout);
}

const char* kb_hook_key(int cmd);
static int kb_hook_grab(void) { return fx_grab_button(&g_fx); }
static void kb_hook_set_grab(int b)
{
    if (b < 0 || b >= FX_GRAB_COUNT) return;
    g_fx.grab_button = (float)b;
    printf("KEYS|grab|%s\n", FX_GRAB_NAME[b]);
    fflush(stdout);
}
extern const EM_KeyHooks g_kbHooks;

void ui_next_object(int dir, int fbw, int fbh);

void ui_centre_selection(int fbw, int fbh);

/* SELECT ALL ON SCREEN, the engine's KeySelectView (conquer.cpp:659-662): a band over the
   whole tactical view, the sidebar left out, through the same band select a drag uses. */
static void ui_select_view(int fbw, int fbh)
{
    const int got = ui_band_select(0.0f, 0.0f, sb_tactical_right(fbw, fbh), (float)fbh,
                                   fbw, fbh, false);
    printf("KEYS|selectview|took=%d|selection=%d\n", got, g_selCount);
    fflush(stdout);
}

/* THE CAMERA BOOKMARKS, the engine's KeyBookmark1..4 (conquer.cpp:786-801 into
   Handle_View): with Shift, Ctrl or Alt held the key stores the view, bare it returns to
   it. Kept by the renderer, whose camera is the view; not in a saved game. */
extern bool  g_kbViewSet[4];
extern float g_kbViewX[4], g_kbViewZ[4];
void ui_bookmark(int view, bool store, int fbw, int fbh);

void kb_run(int cmd, Uint16 mod, int fbw, int fbh, bool sim_over);

bool kb_key(SDL_Keycode sym, Uint16 mod, bool repeat, int fbw, int fbh, bool sim_over);

/* A CONTROL GROUP'S NUMBER KEY, for the SDL handler and the `groupkey` script verb alike.
   `act` is the modifier grammar's (ui_group). Under the Modern mouse scheme a second bare
   press of the same number within GROUP_DOUBLE_MS recalls the group AND centres on it,
   which is the Alt+number action; neither engine has a double tap of its own, so Classic
   and left-handed keep the single press. `now` is milliseconds from any clock that only
   goes forward, so a script can give two presses an exact gap. A `repeat` is the
   keyboard's own repeat of a key held down: it recalls as a press always did, but it is
   not a second tap and does not start the clock for one, so holding a number never
   centres the camera. */
static const Uint32 GROUP_DOUBLE_MS = 350;
extern int    g_grpLastSlot;
extern Uint32 g_grpLastMs;
void ui_group_key(int slot, int act, bool doubletap, Uint32 now, int fbw, int fbh,
                         bool repeat = false);

extern int g_scriptFails;

/* The options the script runner was handed, so the `remission` verb can boot the next
   mission with them. NULL everywhere except inside game_run_script, which is what makes
   that verb refuse rather than crash on any other path. */
extern const GameOpts* g_scriptOpts;

/* Click at a screen pixel: select what is there, or clear the selection on empty ground.
   Shift adds to the selection, as in the original. */
extern bool g_markClicks;

bool aim_on_screen(const char* verb, const char* label, float c, float r,
                          int fbw, int fbh);

void do_click(float col, float row, int fbw, int fbh, bool add);

int find_object(const char* spec, int nth);

const char* objlab(const char* spec, int nth);

int count_objects(const char* spec);

void script_tick(int nticks);

#include "memledger_gl.h"      /* the ledger's texture count and its line at a mission's end */
#include "memledger_scene.h"   /* the memory ledger's scene readings, for the memledger verb */

/* script_line's verbs are compiled as one function per group of neighbouring verbs,
   because one 7,000-line function cost the compiler minutes and gigabytes. Each group is
   a piece of the same if / else-if chain, in the same order. A group that does not know
   the verb clears script_verb_mine_ and script_line asks the next; a group that knows it
   returns what script_line returns. They take script_line's own locals by reference, and
   must never be inlined back into one function. */
#if defined(__GNUC__) || defined(__clang__)
#define SCRIPT_VERB_NOINLINE __attribute__((noinline))
#elif defined(_MSC_VER)
#define SCRIPT_VERB_NOINLINE __declspec(noinline)
#else
#define SCRIPT_VERB_NOINLINE
#endif
#define SCRIPT_VERB_PARAMS char*& line, SDL_Window*& win, int& fbw, int& fbh, char*& p, char*& nl, \
                           char (&cmd)[32], int& n, char*& arg, bool& script_verb_mine_
#define SCRIPT_VERB_ARGS line, win, fbw, fbh, p, nl, cmd, n, arg, script_verb_mine_
bool script_verbs_00_echo(SCRIPT_VERB_PARAMS);
bool script_verbs_01_zoom(SCRIPT_VERB_PARAMS);
bool script_verbs_02_sbrshade(SCRIPT_VERB_PARAMS);
bool script_verbs_03_terrpaint(SCRIPT_VERB_PARAMS);
bool script_verbs_04_edgecover(SCRIPT_VERB_PARAMS);
bool script_verbs_05_m3lod(SCRIPT_VERB_PARAMS);
bool script_verbs_06_silodump(SCRIPT_VERB_PARAMS);
bool script_verbs_07_rclick(SCRIPT_VERB_PARAMS);
bool script_verbs_08_orderqdump(SCRIPT_VERB_PARAMS);
bool script_verbs_09_remission(SCRIPT_VERB_PARAMS);
bool script_verbs_10_fields(SCRIPT_VERB_PARAMS);
bool script_verbs_11_evhcscreen(SCRIPT_VERB_PARAMS);
bool script_verbs_12_watch(SCRIPT_VERB_PARAMS);
bool script_verbs_13_shroudsoft(SCRIPT_VERB_PARAMS);
bool script_verbs_14_wrenchdump(SCRIPT_VERB_PARAMS);
bool script_verbs_15_spydump(SCRIPT_VERB_PARAMS);
bool script_verbs_16_blowup(SCRIPT_VERB_PARAMS);
bool script_verbs_17_zoom(SCRIPT_VERB_PARAMS);
bool script_verbs_18_shroudcache(SCRIPT_VERB_PARAMS);
bool script_verbs_19_stagepos(SCRIPT_VERB_PARAMS);
bool script_verbs_20_mottledump(SCRIPT_VERB_PARAMS);
bool script_verbs_21_radarcolour(SCRIPT_VERB_PARAMS);
bool script_verbs_22_shot(SCRIPT_VERB_PARAMS);
bool script_verbs_23_ra3dprobe(SCRIPT_VERB_PARAMS);
bool script_verbs_24_optvis(SCRIPT_VERB_PARAMS);
bool script_verbs_25_opttex(SCRIPT_VERB_PARAMS);
bool script_verbs_26_emclick(SCRIPT_VERB_PARAMS);

bool script_line(char* line, SDL_Window* win, int fbw, int fbh);

#endif /* EYES_DECL_INPUT_H */
