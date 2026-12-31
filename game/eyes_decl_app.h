/* eyes_decl_app.h -- types, shared variables and functions of the game view.
   Part of eyes_internal.h, which includes these headers in the order they need. */
#ifndef EYES_DECL_APP_H
#define EYES_DECL_APP_H

int run_script(const char* path, SDL_Window* win, int fbw, int fbh);

/* ================================================================================== *
 *  main
 * ================================================================================== */

/* ================================================================================== *
 *  The one-window entry points (cnc_game.h)
 *
 *  A mission is no longer a program. It starts inside a window the menu already
 *  opened and it ends by handing that window back, intact, for the menu to draw in
 *  again. The four calls below are that seam. main() underneath is now one CALLER
 *  of them, kept so every gate that runs ./cnc_eyes still runs unchanged.
 * ================================================================================== */

extern int s_netMode;
extern const char* s_netAddr;
extern int s_netPort;
extern int s_netPlayers;   /* --players N: humans in the match. The host decides. */
extern int s_camHudOn;     /* --camhud: the camera readout, off unless asked for  */

int ai_level_from_name(const char* value);

extern int g_cliNoSky,g_cliNoContact;

/* THE THREE LONGEST FUNCTIONS OF THIS FILE, IN PIECES: game_parse_args, game_boot and
   game_loop. A function of thousands of lines is what costs the compiler its memory here.
   Each piece is a run of the function's own lines moved out unchanged, at the indentation
   it had, and handed the function's locals by reference under their own names.
   NOT INLINED, or the compiler would put the function back together. */
#ifndef GAME_SPLIT_NOINLINE
#if defined(__GNUC__) || defined(__clang__)
#define GAME_SPLIT_NOINLINE __attribute__((noinline))
#elif defined(_MSC_VER)
#define GAME_SPLIT_NOINLINE __declspec(noinline)
#else
#define GAME_SPLIT_NOINLINE
#endif
#endif

GAME_SPLIT_NOINLINE int game_parse_args_a(const int argc, char** const argv,
        const char*& dylib, const char*& dir, const char*& content, const char*& scen,
        const char*& packarg, int& build, const char*& shot, const char*& script, bool& radar_off,
        bool& picktest, int& reskin, int& skirmish, int& side, int& ai_count, int& credits,
        int& mp_tiberium, int& mp_crates, int& mp_super, int& mp_aitake, int& mp_shortgame,
        int& mp_gun_game, int& rally, int& rally_laps, int& mp_units, int& edit, int& ra3d,
        int& seed, int& shroud_regrow, int& ctf, int& ai_difficulty, int (&ai_levels)[8],
        int (&countries)[8], int (&colours)[8], int (&start_wp)[8], int& i);

GAME_SPLIT_NOINLINE int game_parse_args_b(const int argc, char** const argv,
        const char*& camarg, const char*& cameos, const char*& dospack, const char*& dosinf,
        const char*& dosmake, const char*& efxpack, const char*& efxenhpack,
        const char*& verdictpack, const char*& dostib, const char*& tib3d, const char*& models3d,
        const char*& sky3d, const char*& mottle, int& texset, int& enhanced_player,
        const char*& doscrate, const char*& smudge, const char*& dosdata, const char*& audiowav,
        int& nosound, int& musicvol, int& soundvol, int& musicvol_set, bool& radar_strict,
        bool& radar_force, int& shot_ticks, int& fbw, int& fbh, int& sizeGiven, int& i);

GAME_SPLIT_NOINLINE int game_parse_args_c(const int argc, char** const argv, bool& dumpobj,
        const char*& posetest, int& i);

/* Bring one mission up inside a window that ALREADY EXISTS and a GL context that is
   already current. Everything here either talks to the brain (no GL at all) or
   uploads a texture (all GL, no SDL), which is why the order the old main used --
   brain first, window second -- was never load bearing. Proof: this function boots
   the brain second and every gate still passes.

   Returns 1 on success. On failure it returns 0 having printed why; the shell puts
   the menu back rather than killing the program. */

/* The campaign position, which the SHELL owns (g_camp in app/opencnc3d.cpp) and the renderer
   only carries. Handed down before a save and read back after a load. */
extern unsigned char g_campSave[5];

static int camp_saved_side(void) { return g_campSave[1]; }

/* ------------------------------------------------------------------------------------ *
 *  SAVE AND LOAD.
 *
 *  The ENGINE does the game. CNC_Save_Load hands an absolute path to saveload.cpp, which
 *  codes every pointer in the world into a target id, writes the fifteen object heaps, the
 *  map, the score, the base and Save_Misc_Values -- PlayerPtr, the scenario, difficulty,
 *  the FRAME, the win/lose movie names, the selection, the waypoints, the build level --
 *  and DLLExportClass::Save adds the per-player build queues and factory progress on top.
 *  None of that is reimplemented here and none of it should be.
 *
 *  WHAT IS OURS is the handful of things the brain does not know it has: where the camera
 *  is, which .pack the terrain came from, where the campaign has got to, and what music is
 *  playing. Those go in a 128-byte index record beside the payload (game/dossave.c).
 *
 *  DELIBERATELY NOT PERSISTED, because the brain owns them and hands them over on the next
 *  dump anyway: the shroud (CellClass::Should_Save writes it), the sidebar and factory
 *  progress (measured through DLLSave), the selection, the effect particles (transient by
 *  definition), the terrain pad overlay and the dead-footprint map (both derived from the
 *  object list every dump). Volume and Visuals are player preferences rather than game
 *  state and already outlive a mission by design.
 * ------------------------------------------------------------------------------------ */

/* ------------------------------------------------------------------------------------
 *  ENHANCED STATE ACROSS A SAVE
 *
 *  The engine's save covers the engine's world, including its triggers and teams. It
 *  knows nothing about Enhanced rules, because they are not in it -- the evaluator lives
 *  here. So a mission saved and reloaded would come back with every counter at zero and
 *  every once-only rule un-spent, and the ambush you already survived would arrive again.
 *
 *  That is fixed with a sidecar beside the slot's payload rather than by touching the
 *  engine's format: one line per rule and one per counter, written when the slot is
 *  written and read when it is read. A slot with no sidecar loads as it always did --
 *  which is what every save made before today is.
 * ---------------------------------------------------------------------------------- */

const char* enh_sidecar_path(int slot);

void enh_save_state(int slot);

void enh_load_state(int slot);

bool slot_width_refused(int slot);

/* SAVE, LOAD and DELETE from the pause dialog. Shared by the SDL handler and the
   script's `optclick`, because the house rule here is that a green script is evidence
   about the real UI rather than about a parallel test path -- and the first version of
   this WAS a parallel path, which is why the gate saw the click land and nothing happen.

   The slot dialog (dosopt.c, loaddlg.cpp's LoadOptionsClass) names the file number and,
   for a save, the typed description; these three do the file work. A load names a slot
   that may belong to ANOTHER mission: the terrain and the models come from the .pack
   this process booted with, so such a load leaves the mission through GAME_EXIT_LOADSLOT
   and the shell boots the recorded scenario and loads the slot into it (game_boot,
   GameOpts::load_slot1). A slot saved in the running mission loads in place. */
extern int g_pendingLoadSlot;

/* SDL delivers SDL_TEXTINPUT only while text input is on, and this file turns it on
   for exactly the pages that type: the save dialog's description field here. Checked
   after every event the dialog takes, so the page changes inside dosopt.c need no
   hook of their own; never stopped unless this started it, because the chat line and
   the editor's fields run their own. */
extern bool g_optTextInput;
static void opt_sync_textinput(void)
{
    const bool want = g_optOpen && g_optState.page == DOPT_PAGE_SLOTS
                      && g_optState.sl.mode == DOPT_SL_SAVE;
    if (want && !g_optTextInput) { SDL_StartTextInput(); g_optTextInput = true; }
    else if (!want && g_optTextInput) { SDL_StopTextInput(); g_optTextInput = false; }
}

/* The rows the slot dialog lists: every occupied slot of the running game, newest first
   (loaddlg.cpp:690 sorts on the file's date, which is what ds_read_index reads back),
   each as "(GDI) description". The house is the scenario's side: a mission is played as
   the house its code names, and no skirmish is ever saved (game_save_slot refuses). Red
   Alert's sides are the Allies and the Soviets, its SCU missions the Soviet ones. */
/* The dialog's list and the index must be the same size, or the empty row would offer a
   number the index cannot hold, or a full index would still show an empty row. */
static_assert(DOPT_SL_SLOTS == DS_SLOTS, "dosopt.h DOPT_SL_SLOTS must equal dossave.h DS_SLOTS");

static bool opt_do_save(void)
{
    const int sl = dopt_slot_pick(&g_optState);
    return game_save_slot(sl, dopt_slot_descr(&g_optState)) != 0;
}

/* ---- WHERE IT DIED --------------------------------------------------------------------
 *
 * A player report of the form "the menu works, the mission briefing movie plays, and then the game
 * closes the moment a mission starts" cannot be worked, because the log simply stops and
 * nothing says which of the dozen things a mission start does was in progress. The reporter
 * cannot be asked to run a debugger and the fault does not reproduce everywhere.
 *
 * Two cheap pieces close that. A one-word STAGE, set as the boot walks its sequence, and a
 * handler on the fatal signals that prints it. Together they turn a vanished window into one
 * line naming the stage, which is the difference between a report that can be worked and one
 * that cannot.
 *
 * The stage matters most across CNC_Init. In the 1995 program that call is startup; here it
 * is part of MISSION START, so a fault inside it lands exactly where this report says the
 * game dies. There is prior art for a Windows-only crash inside that call whose survival
 * depended on which recycled heap bytes it happened to read, which is the shape of a fault
 * that reproduces on one machine and not another. That specific instance is guarded, but the
 * class is not proven empty, and this is how the next report tells us whether it is.
 *
 * The handler does the minimum that is safe from a signal context: writes a fixed string and
 * a number, and on Windows the commit charge and physical memory left (address_space_note,
 * which allocates nothing), flushes, restores the default disposition and re-raises, so the
 * process still dies exactly as it would have and any system crash reporting still sees it.
 *
 * WITHIN A MISSION the stage is narrowed to the engine's tick or the read of its world
 * (perf_trace_brain_advance, perf_trace_refresh_objects); anything else in a running
 * mission, drawing and input among it, reads as plain "mission running". */

void crash_stack_note(void);

void crash_stage_handler(int sig);

/* ======================================================================================
 *  TRACE RUN -- play the mission headless and report which rules actually fired.
 *
 *  WHY. Sixteen triggers in the shipped campaign never fire in any playthrough. Nothing
 *  in the game says so; nothing in the file says so; you find out because the ambush you
 *  wrote never comes. Time triggers poll every 90 ticks, so a rule set for 31 minutes is
 *  27,900 ticks away -- half an hour of staring at a window at 15 Hz, or about a minute
 *  headless.
 *
 *  HOW, WITHOUT TOUCHING THE ENGINE. A volatile trigger REMOVES ITSELF when it springs
 *  (trigger.cpp:905-907). So its absence is the record that it fired, and OpenCNC3D_Trigger_Info
 *  answers "is it still there" for a name. Poll every name each tick and the first tick a
 *  name goes missing is the tick it fired. That covers 928 of the 1,109 triggers in the
 *  campaign exactly.
 *
 *  Semi-persistent triggers (113) also Remove eventually, once every object they are
 *  attached to has sprung them, so they are traced too -- but the tick reported is the
 *  LAST of those springs, not the first, and the report says so.
 *
 *  Fully persistent triggers (68, six per cent) never leave the game. There is no signal,
 *  and the report says NOT TRACEABLE rather than inventing "never fired" -- which would be
 *  the single most misleading thing this tool could print.
 *
 *  Enhanced rules need none of this: the evaluator is ours and already records the tick.
 * ==================================================================================== */

struct TraceRow {
    char name[8];
    int  persist;
    int  event, action;
    int  firedAt;      /* -1 = still present at the end */
};

bool map_import_enemy_side(const GameOpts* o);

GAME_SPLIT_NOINLINE void game_boot_options(const GameOpts* const o);

GAME_SPLIT_NOINLINE void game_boot_art(const GameOpts* const o);

GAME_SPLIT_NOINLINE void game_boot_art_enhanced(const GameOpts* const o,
        std::string& packpath);

GAME_SPLIT_NOINLINE void game_boot_cursor_camera_audio(const GameOpts* const o);

/* ---- ONE FULL-RESOLUTION SETTING FOR BOTH GAMES: Red Alert's saves keep C&C's file in
   step. When Red Alert writes ITS OWN settings file, remembered by this run, and the hidpi
   row in it is not the value this run took from C&C's file at start or last wrote there,
   the player changed it in Red Alert: that one line of C&C's file is rewritten to match
   and nothing else in it moves, every other byte and the line endings kept. A file without
   the line gets one appended.

   WHEN IT DOES NOTHING:
   - a run that remembers no file (every automated run that does not name --visualscfg),
     a save to any path other than Red Alert's own remembered file (a gfxsave to a scratch
     path, a performance trace, a --visualscfg naming some other file);
   - a save that leaves the row as it was in this run, so a value Tiberian Dawn saved
     meanwhile, from a game running beside this one, is never written back over;
   - C&C's file already giving that value (its row, or the default without one).
   The file is never created here, because a settings file holding one line would be read
   by fx_load as a save from before the Enhanced textures and migrated.

   WHEN IT REFUSES, with a VISCFG|hidpi|failed line, and tries again at the next save: the
   file cannot be read or written (a read-only file is left alone, as fx_save leaves it);
   it is empty or lacks the enh_textures line every save writes, which is how it looks
   while another game is part way through saving it; or it is no longer the bytes that were
   read when the rewrite is about to land. Written through a temporary beside it and moved
   over it, so an interrupted write leaves the old file whole; on Windows rename() refuses
   to replace an existing file, so MoveFileEx does it there. On the other systems a link is
   followed to the file it names, and the file's permissions are kept. Not covered: a save
   by another game landing in the instant between that last check and the move, and hard
   links and extended attributes, which a moved-in file does not carry. */
extern char g_raSharedCfg[512];   /* C&C's file, set when Red Alert starts beside it */
extern char g_raOwnCfg[512];      /* Red Alert's own file, the only save carried over */
extern int  g_raHidpiShared;       /* the value taken from C&C's file, or last written */

static void vis_shared_hidpi_fail(const char* why, int want)
{
    printf("VISCFG|hidpi|failed|%s|%s, so full resolution %d will not reach the next start\n",
           g_raSharedCfg, why, want);
    fflush(stdout);
}

void vis_shared_hidpi_follow(const FxState* s, const char* path);

bool cur_dialog_pointer(const char* who);

/* THE SCORE UNDER A SCREEN OPENED FROM THE TITLE (Settings, Load, a notice). The menu's
   own loop feeds the music ring on every pass (dms_pump_audio, menu/dosmenu_shell.c), and
   these screens run loops of their own on the same window instead, so for as long as one
   was up nothing fed it. The device kept draining the ring, which holds about three
   seconds of score, and the menu theme cut out a few seconds after the screen opened and
   came back only when it closed. Each pass feeds it now, exactly as the menu does.
   One pass is one sleep, and the same number is what a recording run (--audiowav) renders
   per pass, so the two clocks stay together as they do in the menu's own loop. */
#define TITLE_SCREEN_FRAME_MS 10
extern int g_titleScreenAudioMs;   /* ms of mix fed by these loops, for the log line */
static void title_screen_audio(void)
{
    if (!g_au) return;
    audio_frame(g_au, TITLE_SCREEN_FRAME_MS);
    g_titleScreenAudioMs += TITLE_SCREEN_FRAME_MS;
}

/* ---- THE LANGUAGE ROW (Settings, Gameplay tab) and the movies in a language ----------
   The menu asks through EM_LangHooks (menu/enhanced_menu.h); language 0 is English, and
   the rest are this game's packs in the manifest's order (game/lang_mod.h). Choosing one
   puts its voices on the sound engine at once, its names and briefings from the next
   screen that reads them, and remembers it in the controls file. */
static const LangPack* lang_pack_at(int i)
{
    lang_parse();
    for (size_t k = 0; k < g_langPacks.size(); k++)
        if (g_langPacks[k].game == lang_game() && --i == 0) return &g_langPacks[k];
    return NULL;
}
static int lang_hook_count(void)
{
    int n = 1;
    while (lang_pack_at(n)) n++;
    return n;
}
static const char* lang_hook_name(int i)
{
    const LangPack* p = i > 0 ? lang_pack_at(i) : NULL;
    return p ? p->name.c_str() : "English";
}
static int lang_hook_current(void)
{
    for (int i = 1; lang_pack_at(i); i++)
        if (lang_pack_at(i)->code == g_langCode) return i;
    return 0;
}
static int lang_hook_installed(int i)
{
    const LangPack* p = i > 0 ? lang_pack_at(i) : NULL;
    return i == 0 || (p && lang_installed(p->code.c_str(), p->game.c_str()));
}
static long long lang_hook_missing(int i)
{
    const LangPack* p = i > 0 ? lang_pack_at(i) : NULL;
    return p ? lang_pack_missing(p->code, p->game) : 0;
}
int lang_hook_choose(int i);
static int lang_hook_download(int i)
{
    const LangPack* p = i > 0 ? lang_pack_at(i) : NULL;
    return p && lang_download(p->code.c_str());
}
static int lang_hook_progress(long long* done, long long* total, char* msg, int msglen)
{
    return lang_progress(done, total, msg, msglen);
}
static void lang_hook_cancel(void) { g_langCancel = 1; }
#include "menu_language_text.h"
static const char* lang_hook_translate(const char* text) {return cnc_menu_language_text(g_langCode,text);}
extern const EM_LangHooks g_langHooks;
/* The Settings screen's answers from the game: the language row, and (on the same calls,
   so every place the menu is readied gets both) the Key Bindings page. */
static void lang_install_hooks(void) { em_set_language_hooks(&g_langHooks); em_set_key_hooks(&g_kbHooks); }

/* ================================================================================== *
 *  THE POINTER CAGE -- keeping the mouse inside a fullscreen window on a two-monitor
 *  desktop, and the four locks that keep it away from an automated run
 *
 *  THE FAULT IT ANSWERS. On two displays the pointer crosses onto the neighbouring
 *  screen before the 12-px edge strip has scrolled much. SDL then delivers
 *  SDL_WINDOWEVENT_LEAVE, the handler in the live loop sets the tracked pointer to -1,
 *  and edge_scroll bails on its own first line. A flick of the wrist crosses the band
 *  inside a single motion event. The 1995 game ran 320x200 exclusive fullscreen on one
 *  display and the console had no desktop at all, so there is no earlier behaviour to be
 *  faithful to here: every line of this is authored, and it is OFF by default.
 *
 *  WHY A MOUSE GRAB AND NOT A BARRIER. SDL_SetWindowMouseRect confines the pointer to a
 *  RECTANGLE INSIDE the window, and a fullscreen-desktop window's client area already IS
 *  the whole display, so the rectangle would be the window and the barrier would buy
 *  nothing. SDL_SetWindowGrab is refused for a reason its own documentation states: it
 *  also grabs the KEYBOARD when SDL_HINT_GRAB_KEYBOARD is set, and a game that swallows
 *  the window manager's keys is a game nobody can leave. SDL_SetWindowMouseGrab does the
 *  one wanted thing and nothing else. Its version floor is SDL 2.0.16, which is MEASURED
 *  against both toolchains this file is compiled by rather than assumed: the Mac build
 *  and the pinned mingw cross-build SDK are both on 2.32.x. The Glide tier does not
 *  compile this file.
 *
 *  A TRAPPED PHYSICAL POINTER IS HOSTILE TO WHOEVER IS AT THE KEYBOARD, and the gate
 *  suite opens a REAL VISIBLE WINDOW twice, so the decision is a pure function of eight
 *  facts and four of them are locks rather than preferences:
 *
 *    1. THE PLAYER HAS NOT TURNED IT OFF. On unless --noconfine was given; every run the
 *       suite makes is automated, so lock 2 keeps it open there whatever this says.
 *    2. NOTHING BUT A HAND IS DRIVING THE RUN. confine_automated below names every
 *       automated entry point the two binaries have. THIS IS THE LOCK THAT MATTERS. The
 *       fullscreen key is one keystroke away from any run at all, so gating on being
 *       fullscreen was never going to be enough on its own; under a harness flag that
 *       keystroke now changes nothing.
 *    3. TWO DISPLAYS OR MORE. On a single display a fullscreen window already fills the
 *       screen and the pointer cannot leave it, so the grab could only ever go wrong
 *       there and could never help.
 *    4. GENUINELY FULLSCREEN, WITH BOTH FOCUSES. Windowed play leaves the pointer free,
 *       which is what somebody working on the other screen expects of a window.
 *
 *  THREE WAYS OUT, ALL KEYBOARD, because somebody who cages themselves must not need the
 *  mouse to escape: the platform's window switcher drops SDL_WINDOW_INPUT_FOCUS and the
 *  next frame releases; the fullscreen key drops SDL_WINDOW_FULLSCREEN and does the same;
 *  and ESC opens the pause dialog, which releases as well. Each prints CONFINE|off.
 *
 *  WHAT IS STILL NOT PROVEN, written down rather than implied: that the OS then actually
 *  holds the pointer inside the window. That is a property of a real pointer on a real
 *  multi-display desktop, no headless run can observe it, and --confinetest proves the
 *  DECISION and nothing beyond it.
 * ================================================================================== */

/* IS THIS RUN A SCRIPT'S? The display rows ask before they switch the window: an
   automated run keeps its hidden window and only writes the dial. g_scriptOpts is NULL
   on a live run, and confine_automated is the one list that decides. */
static bool opt_run_is_automated(void)
{
    return g_scriptOpts != NULL && confine_automated(g_scriptOpts);
}

/* THE ONE AUTOMATED RUN THAT STILL NEEDS A REAL, FOCUSED WINDOW.
   confine_automated answers "is nothing but a hand driving this?", and THREE things hang
   off that one answer: the pointer cage, the sound, and the window. Two of them are right
   for every entry point on the list. The third is not.

   --edgeplay MEASURES the behaviour of a real window at a real screen edge with the real
   pointer. Hide its window and make the process an accessory and it never takes keyboard
   focus, so the run reports `EDGEPLAY|FAIL|focus` and refuses to measure -- correctly,
   because a measurement of an unfocused window would be a measurement of nothing.

   THIS IS WHAT FOLDING THREE LISTS INTO ONE COST. The audio list knew about
   --edgeplay and the window list did not, and merging them handed --edgeplay the window
   rule along with the sound rule. It was invisible for a day and then stopped a release,
   because G124 is SKIPPED in an ordinary suite run and only runs under
   OPENCNC3D_GATES_INTERACTIVE=1 -- so tools/release.sh was the first thing that could see it.

   The list stays one list. This names the exception to what that list governs: the sound
   and the cage still apply to --edgeplay, the hidden window and the accessory activation
   policy do not. */
static bool confine_needs_real_window(const GameOpts* o)
{
    (void)o;                 /* today the answer is a flag, not an option */
    return g_edgePlay;
}

bool confine_wanted(bool asked, bool automated, int displays, bool fullscreen,
                           bool focus, bool mousefocus, bool editing, bool dialog);

/* APPLY IT, at most one SDL call per change. THE WINDOW'S OWN FLAG IS THE STATE and not a
   bool of ours: a grab that SDL dropped, or that another window took away, is then
   noticed on the next frame and put back, and the release on the way out of a mission
   costs nothing at all when there was never a grab to release. */
static void confine_apply(SDL_Window* win, bool wanted)
{
    const bool now = (SDL_GetWindowFlags(win) & SDL_WINDOW_MOUSE_GRABBED) != 0;
    if (now == wanted) return;
    SDL_SetWindowMouseGrab(win, wanted ? SDL_TRUE : SDL_FALSE);
    fprintf(stderr, "CONFINE|%s\n", wanted ? "on" : "off");
}

/* game_loop IN PIECES. It was one function of 3,600 lines, and a function that size is what
   costs the compiler its memory on this file. Each piece below is a run of its lines moved
   out unchanged, at the indentation it had, and it is handed the loop's own locals by
   reference under their own names. NOT INLINED, or the compiler would put it back together. */

GAME_SPLIT_NOINLINE void game_loop_edgeplay(SDL_Window* const win, bool& running,
        int& frame_count, bool& mdrag, int& mouseC, int& mouseR, bool& edgeArmed, int& dw, int& dh,
        int& winw, int& winh, const float& mscaleX, const float& mscaleY, int& ptContained);

GAME_SPLIT_NOINLINE void game_loop_autoplay(int& frame_count, int& autoplay_step,
        float& ap_unitC, float& ap_unitR, float& ap_destC, float& ap_destR, float& ap_b0C,
        float& ap_b0R, float& ap_b1C, float& ap_b1R, int& ap_unitId, int& ap_destX, int& ap_destY,
        int& dw, int& dh, const float& mscaleX, const float& mscaleY);

GAME_SPLIT_NOINLINE void game_loop_scripted_input(int& exit_reason, double& start_ms,
        bool& running, int& frame_count, double& autoesc_ms, bool& autoesc_sent,
        double& autoabort_ms, double& autoleave_dialog_ms, double& gameover_ms, int& gameover_frame,
        const double& camflip_ms, double& next_flip_ms, int& pressKeyFrame,
        int (&pressKeyBefore)[5], const float& mscaleX, const float& mscaleY);

GAME_SPLIT_NOINLINE bool game_loop_event_filter(SDL_Window* const win, int& mouseC,
        int& mouseR, int& dw, int& dh, const float& mscaleX, const float& mscaleY,
        const int& dwFull, const int& dhFull, int& ptOxPts, int& ptOyPts, int& ptContained,
        SDL_Event& e);

GAME_SPLIT_NOINLINE void game_loop_ev_options(SDL_Window* const win, const GameOpts* const o,
        int& exit_reason, bool& running, bool& sim_over, int& mouseC, int& mouseR,
        const float& mscaleX, const float& mscaleY, SDL_Event& e);

GAME_SPLIT_NOINLINE bool game_loop_ev_keydown(const GameOpts* const o, int& exit_reason,
        bool& running, int& tick_count, bool& sim_over, int& dw, int& dh, SDL_Event& e);

GAME_SPLIT_NOINLINE bool game_loop_ev_edit_hit_a(const int& mc, const int& mr, int& earg,
        const int& ehit);

GAME_SPLIT_NOINLINE bool game_loop_ev_edit_hit_b(int& dw, int& dh, int& earg,
        const int& ehit);

GAME_SPLIT_NOINLINE void game_loop_ev_edit_hit_c(int& dw, int& dh, const int& mc,
        const int& mr, int& earg, const int& ehit);

GAME_SPLIT_NOINLINE void game_loop_ev_mousedown(const GameOpts* const o, bool& sim_over,
        bool& lpress, bool& ldouble, int& pressC, int& pressR, int& dw, int& dh,
        const float& mscaleX, const float& mscaleY, SDL_Event& e);

GAME_SPLIT_NOINLINE void game_loop_ev_mouseup(bool& lpress, bool& ldouble, int& pressC,
        int& pressR, int& dw, int& dh, const float& mscaleX, const float& mscaleY, SDL_Event& e);

GAME_SPLIT_NOINLINE void game_loop_ev_mousemotion(bool& mdrag, int& mouseC, int& mouseR,
        bool& lpress, int& pressC, int& pressR, bool& edgeArmed, bool& warpPending, int& dw,
        int& dh, const float& mscaleX, const float& mscaleY, SDL_Event& e);

GAME_SPLIT_NOINLINE bool game_loop_event(SDL_Window* const win, const GameOpts* const o,
        int& exit_reason, bool& running, int& tick_count, bool& sim_over, bool& mdrag, int& mouseC,
        int& mouseR, bool& lpress, bool& ldouble, int& pressC, int& pressR, bool& edgeArmed,
        bool& warpPending, int& dw, int& dh, const float& mscaleX, const float& mscaleY,
        const int& dwFull, const int& dhFull, int& ptOxPts, int& ptOyPts, int& ptContained,
        SDL_Event& e);

GAME_SPLIT_NOINLINE void game_loop_camera_input(SDL_Window* const win, int& tick_count,
        int& mouseC, int& mouseR, bool& edgeArmed, int& dw, int& dh, const float& mscaleX,
        const float& mscaleY, int& ptOxPts, int& ptOyPts, int& ptContained, double& now, float& dt,
        float& camDt, const Uint8*& ks);

GAME_SPLIT_NOINLINE void game_loop_tick(const GameOpts* const o, int& exit_reason,
        const double* const& SPEED_HZ, double& next_tick, bool& running, int& tick_count,
        int& frame_count, double& gameover_ms, int& gameover_frame, bool& sim_over,
        int& real_forcewin_tick, double& now);

GAME_SPLIT_NOINLINE void game_loop_after_draw(bool& running, int& tick_count, int& mouseC,
        int& mouseR, int& dw, int& dh, const int& dwFull, const int& dhFull, int& ptContained,
        double& now, float& dt, float& camDt);

/* OPENCNC3D_KEEP_MAIN, beside NO_MAIN, is one object for both programs: the library with
   this main() still in it. tools/linux/build-linux.sh then weakens the symbol. */

#endif /* EYES_DECL_APP_H */
