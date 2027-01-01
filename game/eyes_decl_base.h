/* eyes_decl_base.h -- types, shared variables and functions of the game view.
   Part of eyes_internal.h, which includes these headers in the order they need. */
#ifndef EYES_DECL_BASE_H
#define EYES_DECL_BASE_H

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdarg>
#include <cstdint>
#include <unordered_map>
#include <cmath>
#include <dlfcn.h>
#include <unistd.h>
#include <sys/stat.h>
#include <vector>
#include <new>        /* std::bad_alloc, caught where a refused allocation can degrade */
#include <string>
#include <map>
#include <deque>
#include <set>
#include <algorithm>
#include <random>
#include <chrono>     /* the way out's step times (game_exit_step), read after SDL_Quit */
#include <zlib.h>

#include <SDL.h>
#include "pad_input.h"  /* before anything below asks SDL for the pointer */
#include <signal.h>   /* the crash-stage handler below */
#define GL_SILENCE_DEPRECATION 1
#include <OpenGL/gl.h>

/* TIER 2 (desktop) presentation. Five self-contained headers, in dependency order,
   and NOT ONE of them changes a world draw call -- see the header of fx_post.h for
   why that is the whole design. fx_filter.h comes first because every art loader
   below asks it what filter to set. docs/tier1-gap.md carries the Win98 answer. */
/* ------------------------------------------------------------------------------------
 *  THE SCREEN'S VIEWPORT, in one place.
 *
 *  While a playtest runs INSIDE the editor's map viewport, everything the game presents
 *  to the screen has to land in that sub-rectangle -- and glClear is clipped by scissor,
 *  not by viewport, so the clear that starts a frame would wipe the editor's panel
 *  without it. Exactly three sites target the screen: draw_frame's own viewport, the
 *  fx chain's present pass, and the pause dialog's modal loop. All three come through
 *  here; render-target passes inside the fx chain keep their own glViewport, because a
 *  framebuffer is not the screen. */
extern int g_vpOffX, g_vpOffY;      /* GL pixels; zero when not contained */

#include "memledger.h"       /* the memory ledger and its test hooks; the cache's readback count calls it */
#include "gl_state_cache.h"  /* before helpers, so all context mutations are tracked */

void cnc_screen_viewport(int w, int h);

#include "fx_gl.h"
#include "gpu_profile.h"
#include "fx_filter.h"
#include "fx_state.h"
#include "remaster.h"   /* finding the player's own Remastered Collection */
#include "remaster_tex.h" /* and reading its terrain art, at runtime, never shipped */
#include "remaster_inf.h" /* and its infantry sprites, on the same footing */
#include "dosinf_dotable.h" /* the engine's own (Frame, Count, Jump) per action */
#include "hdr_present.h" /* fx_post.h asks it for the headroom */
#include "fx_post.h"
#include "deck_mod.h"
extern int g_gunGraphicsBeforeMatch;
#include "fx_panel.h"
#include "fullscreen.h"

/* The seam the application shell uses: boot / loop / shutdown, repeatable on one
   window and one GL context. main() at the bottom of this file is now just the
   first caller of it. */
#include "cnc_game.h"
/* THE NETWORK MATCH (Phase 3, docs/design-multiplayer.md). net/netmatch.c owns the peer, the
   handshake, the turn scheduler and the desync alarm; this file owns exactly five contacts
   with it: the handshake before the scenario is read (net_match_prepare), the roster it
   arms (arm_skirmish), the turn gate around the advance (net_pre_advance, brain_advance),
   the match's tick rate (game_speed_setting) and the world hash after every tick
   (net_hash_world). Nothing else here knows a match is on. */
#include "../net/netmatch.h"
#include "remote_play.h"
#ifdef _WIN32
#include <process.h>   /* _getpid, for the per-process scratch file in capture_brain_call */
#endif
/* THE MATCH'S SPEED SLIDER INDEX, the host's choice, overwritten by net_arm_lockstep
   with whatever crossed the wire. The initialiser is only ever read in the sliver
   between a match going live and being armed, so it is the room's opening speed rather
   than a number of its own: NM_DEFAULT_SPEED, the same one every other builder of an
   NmSetup starts from. */
extern int g_netSpeed;
void net_hash_world(int frame);     /* defined beside brain_advance */

/* Combat presentation: engine anims (muzzle flashes, impacts, explosions) and bullets,
   parsed from the brain dump's EFX| lines and drawn as billboards. Self-contained. */
#include "effects_mod.h"
void effects_lab_step(int frame);
void effects_lab_read(const char* path);
void effects_lab_draw(int fbw,int fbh,int labelsOnly);
/* Whether the particle effects are the remastered ones this tick: Enhanced on, its
   remastered-effects dial on, and the pack loaded. Asked of g_fx.enabled and not of
   g_fxActive, because efx_step runs on the engine tick in refresh_objects, outside the
   frame's draw, where g_fxActive is always 0. Called before efx_step and before efx_draw,
   so the particles born and the art drawn follow the same answer. */
static void efx_enh_follow(void);   /* defined beside g_raModule, which it reads */
void ra3d_atom_track(void);  /* ra3d_atom_mod.h: Red Alert's atom bombs, on the tick */
void ra3d_efxm_track(void);  /* ra3d_efxm_mod.h: its other effects' forms, on the tick */
#include "dostib_mod.h"
#include "tib3d_mod.h"
#include "foliage_mesh_pack.h"
#include "doscrate_mod.h"
#include "smudge_mod.h"
#include "bibenh_mod.h"
#include "boot_art.h"   /* which art a start loads, and the switches that restore the old loads */
#include "decalenh_mod.h"
#include "verdict_mod.h"

/* Sound. The renderer does not own the engine and does not open a device: it is lent
   one by the shell (game_set_audio) and it does three things with it, all of them in
   this file and all of them marked AUDIO: tell it where the camera is, hand it the
   brain's own sound and speech events, and pump it once a frame. */
extern "C" {
#include "cncaudio.h"
#include "audiotap.h"
#include "audioboot.h"
#include "sfxtable.h"   /* the score table, for the jukebox's track list */
#include "../audio/ra_speech_table.h"
}

/* ---- the brain's public header, included exactly the way the verified loadtest does ---- */
#define TIBERIAN_DAWN 1
#define MEGAMAPS 1
/* THESE TWO ARE NOT A STYLE CHOICE AND THEY WERE WRONG. dllinterface.h declares
   CNCMapDataStruct::ScenarioName as char[_MAX_FNAME + _MAX_EXT] and does not define
   either macro, so whoever includes it picks the struct's layout. The brain picks from
   common/wwstd.h, whose values are guarded exactly like this: off Windows it defines
   them 255 and 8, and on Windows it defines nothing and the CRT's 256/256 stand. This
   host used 256/256 everywhere, so off Windows its ScenarioName was 249 bytes LONGER
   than the brain's and StaticCells -- the ONLY field after it -- sat at 548 here
   against 299 there. Measured on the shipped brain: every one of a 57x59 map's 3363
   exported cell names read as unterminated garbage, and the same probe rebuilt with the
   pair below read 849 non-clear cells and the two P04 cells that map really has.
   Nothing before ScenarioName ever moved, which is why the fields this file already
   read (MapCellX..Theater) were right and the fault stayed invisible until something
   read past it. wreck_mod.h re-checks the agreement at runtime and says so in the log,
   because matching a macro by hand is exactly the kind of thing that silently rots. */
#if defined(_WIN32)
#define _MAX_FNAME 256
#define _MAX_EXT   256
#else
#define _MAX_FNAME 255
#define _MAX_EXT   8
#endif
typedef uint64_t uint64;
#undef __declspec
#define __declspec(x)
#undef __cdecl
#define __cdecl
#include "dllinterface.h"
#include "sidebar_build_potential.h"

/* THE LOADED BRAIN'S CELL STRIDE. Read from its own OpenCNC3D_ABI_Facts at dlopen; 128 for
   any brain that does not export that, which is every classic build. Everything that
   composes or decomposes a raw engine CELL on this side must use it rather than a
   literal -- see the note in cnc_sidebar.h for what the literal cost. */
extern int g_brainStride;

typedef void (*CNC_Event_Callback_Type)(const EventCallbackStruct&);
typedef void (*CNC_Init_t)(const char*, CNC_Event_Callback_Type);
typedef void (*CNC_Config_t)(const CNCRulesDataStruct&);
typedef bool (*CNC_Start_Custom_t)(const char*, const char*, const char*, int, bool);
/* CNC_Save_Load(save, absolute_path, game_type). dllinterface.cpp:1787-1830. The save arm
   is Save_Game(path, "internal"); the load arm insists on the literal "GAME_NORMAL" and
   returns false for anything else, then re-establishes the player context, cancels
   placement and re-renders the engine's own map. */
typedef bool (*CNC_SaveLoad_t)(bool, const char*, const char*);
/* CNC_Set_Multiplayer_Data(scenario, options, num_players, players, max_players).
   It fills the engine's multiplayer globals, and it MUST be called before
   CNC_Start_Custom_Instance: the scenario reader assigns houses out of those globals
   while it parses the INI, so a lobby handed over afterwards is a lobby the game never
   sees. */
typedef bool (*CNC_Set_MP_t)(int, CNCMultiplayerOptionsStruct&, int, CNCPlayerInfoStruct*, int);
typedef bool (*CNC_Get_State_t)(GameStateRequestEnum, uint64, unsigned char*, unsigned int);
typedef bool (*CNC_Advance_t)(uint64);
typedef int  (*OpenCNC3D_Dump_t)(void);

extern const char* volatile g_bootStage;
void crash_stage_install(void);   /* the crash lines, beside the crash-stage handler below */

#include "lowmem.h"   /* the room the process may still commit, and the admission helper */

/* HOW MUCH ROOM THE PROCESS HAS LEFT, one line on stderr, on Windows only. The Windows
   build is a 64-bit process, so its address space (about 128 TB) is not what runs out.
   What does is the commit limit, physical memory plus the page file, which every
   allocation is charged against whether or not it is touched; then physical memory, past
   which the machine pages. Those are the two numbers printed. A std::bad_alloc that ends
   the game, or a fault just after an allocation came back empty, cannot be told from any
   other crash without this line. Nothing here allocates, so it is safe on the way out of
   a crash. (The name is older than the 64-bit build; the callers keep it.)
   The machine's numbers alone mislead when the process runs under a limit of its own (a
   job object with a memory cap): the machine can have gigabytes of commit free while this
   process has none left. So the line also gives what this process has committed and has
   in memory, and the cap when there is one. */
#ifdef _WIN32
#include <psapi.h>
/* WHAT THIS PROCESS MAY STILL COMMIT, read fresh: lowmem.h's room, the smaller of the job
   object's cap minus what this process has committed (GlobalMemoryStatusEx does not see a
   cap: under a 4 GB cap it went on reporting gigabytes free while the process had none) and
   the machine's free commit plus what its page file can still grow by. The argument is
   kept for the callers; the reading is lowmem.h's own. */
static unsigned long long process_commit_room(const MEMORYSTATUSEX& ms)
{
    (void)ms;
    return lowmem_reading(true).room;
}
#endif
void address_space_note(const char* lead);

/* WHY A MISSION START WAS REFUSED, in words a player can act on.
 *
 * A refused start used to be one line on stderr from whichever step refused, and then a
 * return to the menu that looked exactly like the menu had never been left. A player
 * whose engine library was quarantined by an antivirus, or whose package had lost a
 * file, saw "the mission does not start" and nothing else, and the report that reached
 * this project said the same. Every refusal now writes ONE sentence here, prints it as a
 * BOOTFAIL| line for the log and the harness, and the shell shows the same sentence in a
 * box before it puts the menu back. The sentence names the file or the step, never the
 * internal function, because it is the player who reads it. */
extern char g_bootRefusal[512];
void boot_refuse(const char* fmt, ...);

extern CNC_Init_t         BrainInit;
extern CNC_Config_t       BrainConfig;
extern CNC_Start_Custom_t BrainStart;
typedef bool (*CNC_Start_RA_Mission_t)(int, int, int, int, const char*, const char*,
                                       const char*, int, const char*);
typedef void (*CNC_Add_Mod_Path_t)(const char*);
extern CNC_Start_RA_Mission_t BrainStartRAMission;
extern void (*BrainRestoreCarryover)(const CarryoverObjectStruct*);
extern void (*BrainCaptureCarryover)(void);
extern std::vector<CarryoverObjectStruct> g_raCarryover;

/* Red Alert only: the seed the next scenario start uses (OpenCNC3D_Set_Seed). */
extern void (*BrainSetSeed)(int);
/* Red Alert only: the computer players' handicap for a network match. */
extern void (*BrainSetComputerDifficulty)(int);
extern void (*BrainSetAIDifficulties)(const unsigned char*, int);
extern unsigned int (*BrainAIPolicy)(void);
extern unsigned int (*BrainAIStateHash)(void);
#include "gun_game_ability_abi.h"
extern void (*BrainSetGunGame)(bool, int);
extern bool (*BrainGunChrono)(uint64, int, int);
extern int (*BrainGunOffer)(uint64, const char**, const char**);
extern bool (*BrainGunChoose)(uint64, int, int);
extern unsigned (*BrainGunHash)();
extern const char* (*BrainGunStanding)(uint64, int*, unsigned*, bool*);
extern bool (*BrainGunDodge)(uint64);
/* GUN GAME ABILITIES (gun_game_ability_abi.h). Each is NULL on a brain without it, and
   the renderer then leaves that part of the feature off rather than failing. */
extern int (*BrainGaHeld)(uint64);
extern bool (*BrainGaUse)(uint64, int, int, int, const int16_t*);
extern unsigned (*BrainGaFlags)(uint64, int, int);
extern int (*BrainGaEffects)(uint64, GunEffect*, int);
extern int (*BrainGaTimers)(uint64, int32_t*, int32_t*);
extern bool (*BrainGaGrant)(uint64, int);
extern int (*BrainAIDiagnostics)(char*, int);
extern CNC_Add_Mod_Path_t BrainAddModPath;
typedef void (*OpenCNC3D_SetCampaignDifficulty_t)(int);
extern OpenCNC3D_SetCampaignDifficulty_t BrainSetCampaignDifficulty;
extern CNC_Set_MP_t       BrainSetMP;
extern CNC_Get_State_t    BrainGetState;
extern int (*BrainBuildPotential)(uint64, OpenCNC3D_BuildPotentialEntry*, int);
extern CNC_Advance_t      BrainAdvance;
extern OpenCNC3D_Dump_t       BrainDump;
extern int (*BrainDumpBuffer)(char*,int,int);
/* The lockstep exports, project OpenCNC3D. NULL on a brain without them, and a network match
   refuses to start rather than running on a brain that cannot drain an order. */
typedef void (*OpenCNC3D_SetLockstep_t)(bool);
typedef int  (*OpenCNC3D_DrainEvents_t)(void*, int, int);
typedef int  (*OpenCNC3D_PostEvent_t)(const void*);
typedef int  (*OpenCNC3D_EventABI_t)(unsigned int*, int);
extern OpenCNC3D_SetLockstep_t BrainSetLockstep;
extern OpenCNC3D_DrainEvents_t BrainDrainEvents;
extern OpenCNC3D_PostEvent_t   BrainPostEvent;
extern OpenCNC3D_EventABI_t    BrainEventABI;

/* The build interface. Everything the sidebar needs on top of the state getters. */
typedef void (*CNC_Sidebar_t)(SidebarRequestEnum, uint64, int, int, short, short);
typedef void (*CNC_SuperWeapon_t)(SuperWeaponRequestEnum, uint64, int, int, int, int);
extern CNC_Sidebar_t      BrainSidebar;
extern CNC_SuperWeapon_t  BrainSuperWeapon;

/* Repair and Sell. The DOS sidebar's two toggle buttons put the engine into repair or
   sell mode; dllinterface.cpp:3769 CNC_Handle_Structure_Request(request, player, obj). */
typedef void (*CNC_Structure_t)(StructureRequestEnum, uint64, int);
extern CNC_Structure_t    BrainStructureReq;

/* The engine's own testing interface, dllinterface.cpp CNC_Handle_Debug_Request. It has
   two callers here and they are unrelated, so neither one owns the name. Four of the five
   cheat switches are already implemented behind it and need nothing from us but the call:
   resources, forcing production complete, unlocking the build list, and the shroud. The
   object_name argument doubles as the amount for the resources request.

   The other caller is a gate-only script verb reachable from no key and no menu.
   DEBUG_REQUEST_SUPERWEAPON_RECHARGE calls Forced_Charge(true) on all three specials
   (dllinterface.cpp:6824-6828), which is the only way to put a charged Ion Cannon or
   Nuclear Strike in front of a test: no shipped scenario starts with either of them
   ready, so without it the targeting path for those two could only ever be asserted on
   the Air Strike. */
typedef void (*CNC_Debug_t)(DebugRequestEnum, uint64, const char*, int, int, bool, bool);
extern CNC_Debug_t        BrainDebug;

/* Damage immunity for one player. The one cheat the engine's own testing interface does
   not carry, so it is an addition to the brain rather than a call into it: a bitmask of
   immune houses tested inside the engine's own "can this be hurt at all" check, which is
   where a type that is permanently immune is already handled. */
typedef bool (*OpenCNC3D_SetInvincible_t)(uint64, bool);
extern OpenCNC3D_SetInvincible_t BrainSetInvincible;
/* SUPER WEAPONS, for the cheat menu, and it is a separate export for a measured reason:
   CNC_Handle_Debug_Request's DEBUG_REQUEST_SUPERWEAPON_RECHARGE calls Forced_Charge, and
   SuperClass::Forced_Charge opens with "if (IsPresent)" and does nothing otherwise
   (brain/vanilla/tiberiandawn/super.cpp). It RECHARGES a super weapon you already own; it
   cannot GRANT one. Granting needs SuperClass::Enable, which the game only reaches when an
   Advanced Communications Center or a Temple of Nod finishes. */
typedef bool (*OpenCNC3D_GrantSupers_t)(uint64, bool);
extern OpenCNC3D_GrantSupers_t BrainGrantSupers;

/* BUILD ANYWHERE, and it is a separate export for the same kind of reason the two
   above are: the debug interface's nearest relative, DEBUG_REQUEST_UNLOCK_BUILDABLES,
   decides WHAT may be built and has nothing to say about WHERE. Where is the proximity
   check inside DisplayClass, a different rule in a different place, and this switches
   that one rule off for one house. Terrain legality is not part of it, so a river and
   a cliff still refuse a foundation. */
typedef bool (*OpenCNC3D_SetBuildAnywhere_t)(uint64, bool);
extern OpenCNC3D_SetBuildAnywhere_t BrainSetBuildAnywhere;

/* FREE INFANTRY MOVEMENT (OpenCNC3D_FreeInfantry in the brain): infantry walk a straight leg
   across several cells of their path instead of one cell at a time, so they move at any
   angle. A simulation rule, sent by freeinf_tick. Missing from an older brain, in which
   case infantry walk the 1995 way and nothing else changes. */
typedef void (*OpenCNC3D_SetFreeInfantry_t)(bool);
extern OpenCNC3D_SetFreeInfantry_t BrainSetFreeInfantry;
/* THE FUNPARK MISSIONS (SCJ01EA..SCJ05EA). The brain puts itself in Funpark mode for them
   and out of it for everything else (CNC_Start_Custom_Instance); this hands it the side
   the player picked on the side plate, which 1995's Choose_Side set the same way, and the
   probe reads the mode back for the `funpark` script verb. Missing from an older brain,
   in which case the side is GDI and the verb says the brain cannot answer. */
typedef void (*OpenCNC3D_SetFunparkSide_t)(int);
typedef int (*OpenCNC3D_FunparkState_t)(void);
extern OpenCNC3D_SetFunparkSide_t BrainSetFunparkSide;
extern OpenCNC3D_FunparkState_t BrainFunparkState;
static int camp_saved_side(void);
/* Whether the mission now running is in Funpark mode (Special.IsJurassic), read back from
   the brain after every start by funpark_report. HouseClass::Remap_Table (house.cpp) keys
   the Funpark player's light blue on that flag alone, so Classic's sprite remap and the
   3D modes' livery (funpark_livery_seat) both read it from here. */
extern bool g_funparkMode;
void funpark_arm(bool ra, bool skirmish, const char* scen);
void funpark_report(bool ra, const char* scen);
/* FAST TANK SHELLS (OpenCNC3D_FastShells in the brain): a vehicle's tank shell flies at twice
   its 1995 speed. A simulation rule, sent by freeinf_tick with the free infantry rule and
   under the same condition. Missing from an older brain, in which shells fly as in 1995. */
typedef void (*OpenCNC3D_SetFastShells_t)(bool);
extern OpenCNC3D_SetFastShells_t BrainSetFastShells;
/* THE WALL LINE (Tiberian Sun and Red Alert 2): how far a placed wall reaches to join its
   own kind. Optional like every OpenCNC3D_ export; an older brain simply builds one wall per
   piece. See wallfill_tick. */
typedef void (*OpenCNC3D_SetWallFill_t)(int);
extern OpenCNC3D_SetWallFill_t BrainSetWallFill;
/* THE GAP GENERATOR'S JAMMING RADIUS, in cells (Red Alert's Rule.GapShroudRadius, RULES.INI
   [General] GapRadius and any scenario override of it). Read for the owner's range ring
   (draw_gap_rings). Missing from Tiberian Dawn's brain and from an older Red Alert one, which
   then take the 1996 RULES.INI's 10. */
typedef int (*OpenCNC3D_GapRadius_t)(void);
extern OpenCNC3D_GapRadius_t BrainGapRadius;
/* HOW FAR ONE OBJECT'S WEAPON REACHES (OpenCNC3D_Weapon_Range(rtti, id, which, &fire_dx,
   &fire_dy, &muzzle) in both brains): TechnoClass::Weapon_Range in leptons, 0 for no weapon in
   that slot, -1 for no such object, and the firing centre's offset and muzzle distance that
   In_Range measures with. Read for the range outline round the player's selected launchers
   and defences (draw_range_rings). Missing from an older brain, which then draws none. */
typedef int (*OpenCNC3D_WeaponRange_t)(int, int, int, int*, int*, int*);
extern OpenCNC3D_WeaponRange_t BrainWeaponRange;

/* INSTANT WIN / INSTANT LOSE. Flag_To_Win and Flag_To_Lose, which are the engine's own
   ending rather than a fabricated game-over: they raise a flag that HouseClass::AI acts
   on next tick, so the score tally, the movie and the campaign's next step all run in
   their proper order. The verdict therefore lands a tick AFTER the button, not inside
   it, and that is the engine working rather than the cheat failing. */
typedef bool (*OpenCNC3D_ForceVerdict_t)(uint64, bool);
extern OpenCNC3D_ForceVerdict_t BrainForceVerdict;

/* AI TAKEOVER. Hand one house to the computer, which is the other half of what
   happens when somebody walks out of a network match: with the lobby's AI TAKEOVER
   ticked their base carries on being played rather than blowing up. The engine
   already had this code -- it is the arm the Remastered build takes when a
   disconnect is not fatal -- and the export only names the house rather than
   assuming the one this machine is looking through. Every peer calls it on the same
   agreed turn, so the takeover happens on one frame everywhere. */
typedef bool (*OpenCNC3D_PlayerToAI_t)(uint64);
extern OpenCNC3D_PlayerToAI_t BrainPlayerToAI;

/* And the read that makes it checkable: 1 computer, 0 person, -1 nobody. The engine's
   own player info carries an IsAI field it never fills on the way out, so this is the
   only way to ask afterwards whether the takeover took. */
typedef int (*OpenCNC3D_PlayerIsAI_t)(uint64);
extern OpenCNC3D_PlayerIsAI_t BrainPlayerIsAI;

/* AND THE OTHER ENDING. Flag_To_Die rather than Flag_To_Lose, because HouseClass::AI
   reads IsToLose only in a single player game: in a match the losing flag was raised and
   nothing ever looked at it, so a departed player's base simply stood there. This one
   blows the house up and then reports it defeated, which is what the message on the
   other players' screens is. */
typedef bool (*OpenCNC3D_PlayerBlowup_t)(uint64);
extern OpenCNC3D_PlayerBlowup_t BrainPlayerBlowup;

/* Would this building type pass the proximity check on this cell? A pure query, and the
   only way to measure Build Anywhere without first constructing a building: the flag the
   placement cursor reads is filled in per cell only during a live placement. */
typedef bool (*OpenCNC3D_ProximityOk_t)(uint64, const char*, int, int);
extern OpenCNC3D_ProximityOk_t BrainProximityOk;

/* Enhanced scripting. A rich condition is evaluated HERE and its effect is the engine's
   own action body, reached through a carrier trigger whose event is None. See
   OpenCNC3D_Spring_Trigger in the brain for why it is built that way. */
typedef bool (*OpenCNC3D_SpringTrigger_t)(const char*);
extern OpenCNC3D_SpringTrigger_t BrainSpringTrigger;
/* OpenCNC3D_Spawn_Anim(type, x, y): the engine starts one of its own anims at a point, for
   recording an explosion exactly as the engine produces it. Script: efxanim. Optional. */
typedef bool (*OpenCNC3D_SpawnAnim_t)(int, int, int);
extern OpenCNC3D_SpawnAnim_t BrainSpawnAnim;
/* The same kind of test hook for a weapon: one unit fires one weapon now (the effect
   picker films the Mammoth's tusk missiles with it; the engine only uses them when its
   cannon cannot fire). */
typedef bool (*OpenCNC3D_ForceFire_t)(int, int);
extern OpenCNC3D_ForceFire_t BrainForceFire;
/* OpenCNC3D_Hurt_Object(rtti, id, damage): damage to one unit or aircraft itself, not to the
   occupier of a cell, so a script can bring an aircraft down in flight. Script: hurtunit.
   Optional. */
typedef bool (*OpenCNC3D_HurtObject_t)(int, int, int);
extern OpenCNC3D_HurtObject_t BrainHurtObject;
/* OpenCNC3D_Sell_Unit(player, rtti, id): sells back one of the player's units standing on a
   Repair Bay or Service Depot, the 1995 sell-unit click (queued as the SELL event in a
   lockstep match). The brain re-checks ownership and Can_Demolish. Optional: without it a
   docked unit reads no-sell, as before. */
typedef bool (*OpenCNC3D_SellUnit_t)(uint64, int, int);
extern OpenCNC3D_SellUnit_t BrainSellUnit;
/* OpenCNC3D_Store_Ore(house, amount): ore into a house's store as a harvest unloads it, or
   spent from it (negative), Red Alert's brain only. Script: storeore. Optional. */
typedef int (*OpenCNC3D_StoreOre_t)(const char*, int);
extern OpenCNC3D_StoreOre_t BrainStoreOre;
typedef bool (*OpenCNC3D_TriggerInfo_t)(const char*, int*, int*, int*, int*);
extern OpenCNC3D_TriggerInfo_t BrainTriggerInfo;

/* RALLY POINTS. Set posts the engine's own EventClass::ARCHIVE -- the same event the click
   path posts -- so there is exactly one way a rally point is ever set and a gate exercises
   the real one. Get is a pure query the marker draw needs.
   A rally point is not a new mechanism: ArchiveTarget on a BuildingClass already IS one and
   is wired end to end for the Construction Yard. All that was added brain-side is letting a
   FACTORY answer the click and letting the unit it produces read the same field, and that
   is provably inert in a vanilla run because nothing there ever writes a factory's
   ArchiveTarget. See the long note in BuildingClass::Active_Click_With. */
typedef bool (*OpenCNC3D_SetRally_t)(uint64, int, int, int);
typedef bool (*OpenCNC3D_GetRally_t)(int, int*, int*);
extern OpenCNC3D_SetRally_t BrainSetRally;
extern OpenCNC3D_GetRally_t BrainGetRally;

/* ---- the PLAY interface: selection and orders -------------------------------------
 *
 * The engine takes clicks in pixels of ITS OWN tactical view (24 px per cell, top-left
 * corner at TacticalCoord). Our camera has nothing to do with that space, so the mouse
 * pixel is NEVER handed straight through. The renderer picks a CELL with its own
 * unproject/silhouette code and converts the cell into engine input pixels; that
 * conversion is done inside the brain by OpenCNC3D_Cell_To_Pixel, which round-trips its own
 * answer through DisplayClass::Pixel_To_Coord so it cannot lie about a rejected click.
 *
 * Orders are queued as engine events and land on the NEXT CNC_Advance_Instance, never
 * inside the CNC_Handle_Input call. Nothing here should be believed until the object
 * dump moves.
 */
typedef void (*CNC_Handle_Input_t)(InputRequestEnum, unsigned char, uint64, int, int, int, int);
typedef bool (*CNC_Select_Object_t)(uint64, int, int);
typedef bool (*CNC_Clear_Sel_t)(uint64);
typedef void (*CNC_Unit_Request_t)(UnitRequestEnum, uint64);
typedef bool (*OpenCNC3D_Cell_To_Pixel_t)(int, int, int*, int*);
typedef void (*OpenCNC3D_Get_View_t)(int*);
typedef int  (*OpenCNC3D_Dump_Sel_t)(void);
typedef bool (*OpenCNC3D_Sel_Info_t)(int, int*);
typedef int  (*OpenCNC3D_Probe_t)(int, int);

extern CNC_Handle_Input_t    BrainInput;
extern CNC_SaveLoad_t        BrainSaveLoad;
/* Why the engine refused the last load (OpenCNC3D_Load_Refusal): 1 when the file's save
   version is not this build's, which is a save written by a build with another save
   format. Optional: Red Alert's engine does not export it. */
extern int (*BrainLoadRefusal)(unsigned int* found, unsigned int* expected);
/* Set when game_load_slot was refused for that reason, so whoever called it can say so. */
extern bool g_loadFormatRefused;
#define LOAD_FORMAT_CAPTION "Unable to load mission"
#define LOAD_FORMAT_REFUSAL "This save was made by an earlier version of OpenCNC3D, which saved " \
                            "Tiberian Dawn games in a different format, so this version cannot " \
                            "load it. The save has been kept."

/* Defined beside game_save_slot, used by BOTH the SDL handler and the script's optclick --
   see the note there about why they must be the same code. */
static bool opt_do_save(void);
bool opt_do_load(void);
bool opt_do_delete(void);
static void opt_sync_textinput(void);
extern CNC_Select_Object_t   BrainSelect;
extern CNC_Select_Object_t   BrainBandSelect; /* optional RA Select_These eligibility */
extern int (*BrainFireVisDump)(void);
extern CNC_Clear_Sel_t       BrainClearSel;
/* the end of a band select, the engine's own (DisplayClass::Select_These): of a mix of the
   player's units and others only the player's stay, and a fresh box drops harvesters and
   MCVs unless they are all it caught. Optional: an older engine without it keeps all. */
extern bool (*BrainBandDone)(uint64, int);
/* would a band that cleared the selection first take this object? Asked without selecting
   anything, so a fresh band that catches nothing can leave the selection alone. Optional:
   an older engine without it gets the 1995 rule, where every fresh band clears. */
extern CNC_Select_Object_t   BrainBandWouldTake;
/* the start of a band (OpenCNC3D_Band_Begin): from here to BrainBandDone the brain selects
   in silence and then lets ONE object answer, the one the engine's own band (Select_These)
   would have let speak. Optional: without it, Tiberian Dawn's per-click latch still gives
   one voice, from whichever object was sent first. */
extern bool (*BrainBandBegin)(uint64);
/* CONTROL GROUPS ARE THE ENGINE'S, NOT OURS, and the door was already open.
   FootClass::Group (foot.h:145) is the storage, Handle_Team (conquer.cpp:2987) is the whole
   assign/recall/add algorithm including the rule that assigning to a group first clears that
   group off everything else, and CNC_Handle_ControlGroup_Request is the export. Verified
   present in the shipped brain with nm: _CNC_Handle_ControlGroup_Request is a live T symbol.
   So this is one dlsym and a key handler; there is no parallel group list on our side and no
   brain patch. Optional, like every other symbol this loader can live without. */
typedef void (*CNC_CtrlGroup_t)(int /*ControlGroupRequestEnum*/, uint64, unsigned char);
extern CNC_CtrlGroup_t       BrainCtrlGroup;
extern CNC_Unit_Request_t    BrainUnitReq;
extern OpenCNC3D_Cell_To_Pixel_t BrainCellToPixel;
extern OpenCNC3D_Get_View_t      BrainGetView;
extern OpenCNC3D_Dump_Sel_t      BrainDumpSel;
extern OpenCNC3D_Sel_Info_t      BrainSelInfo;
extern OpenCNC3D_Probe_t         BrainProbe;

/* The sidebar: buildable list, credits/power readout, construction progress and the
   placement cursor. Self-contained, no SDL, GL 1.x immediate mode only -- see the long
   comment at the top of that file for the decoded GAME_STATE_SIDEBAR / GAME_STATE_
   PLACEMENT semantics it is built on. */
#include "lang_mod.h"
#include "gun_game_roster.h"
#include "cnc_sidebar.h"
#include "cursors.h"
/* The cartridge's own soldier shadow texel block, generated and self-asserted by
   tools/romdump/soldier_shadow.py. Do not hand-edit. */
#include "soldier_shadow_tex.h"

/* Shroud (GAME_STATE_SHROUD -> ground quads) and DOS health bars. Engine numbers, not
   guesses: see the header comment in that file for every source citation. */
#include "c3d_ceiling.h"   /* the map ceiling and the file stride, which are not one number */
#include "overlay_arrays.h" /* the shroud, mottle and tiberium ground: immediate mode, or arrays on a dial */
#include "shroud_mod.h"
extern "C" {
#include "dossave.h"   /* the save-slot index; see game/dossave.h */
}
/* THE SAVE WIDTH TAG HAS ONE VALUE. The engine sets it in the first word of a 64-bit
   Windows save and refuses a payload without it; dossave.h restates it so the slot code
   can read a payload's width with no engine header in a C89 file. This is the one
   translation unit that sees both, so this is where a change to either is caught. */
#include "dllinterfaceversion.h"
static_assert(DS_SAVE_WIDTH_MASK == OPENCNC3D_SAVE_WIDTH_MASK,
              "dossave.h and dllinterfaceversion.h disagree on the save width mask");
static_assert(DS_SAVE_WIDTH_WIN64 == OPENCNC3D_SAVE_WIDTH_WIN64,
              "dossave.h and dllinterfaceversion.h disagree on the 64-bit Windows save tag");
/* WHAT MISSION IS RUNNING, kept from the boot options so a save can record it and a load
   can refuse a slot written in a different one. The engine's payload carries the scenario
   number, but not which .pack the renderer needs for the terrain, models and tiberium. */
extern char g_bootScen[12];
extern char g_bootPack[24];
extern int  g_bootBuild;
/* The mission briefing, for the pause dialog's Restate: the text the way the engine
   reads it and the two movie names. Plain C over the MIX reader; see the header. */
#include <stdlib.h>
#include "brief_mod.h"

/* THE MOVIE PLAYER IS THE SHELL'S. The renderer has no VQA decoder and no reason to
   grow one: the shell plays every campaign movie in the same window, so it lends the
   renderer that ability for the one in-mission use, Restate's Video button. The
   standalone renderer never registers one, and with no player Restate's box offers no
   Video button, which is exactly what 1995 does when the movie file is absent. The
   callback returns 0 only when the window was closed during the movie. */
extern int (*g_moviePlay)(void* user, const char* name);
extern void* g_movieUser;

/* The 1995 MS-DOS infantry sprites (dosinfantry.pack). Loader, facing tables and
   anim-slot mapping; the draw itself is dosinf_draw_sprite below, next to
   draw_sprite so the two share the billboard basis and the walk-phase state. */
#include "dosinf_mod.h"
/* The cartridge's own firing, prone and crawling infantry strips (n64infantry.pack),
   which the scenario pack's stand/run/death strips do not include. Drawn by
   draw_sprite when the cartridge infantry art is chosen. */
#include "n64inf_mod.h"
/* The 1995 MS-DOS construction (buildup) animations: dosmake.pack loader. The draw
   pass itself lives below with the other object passes. */
#include "dosmake_mod.h"

extern bool g_verbose;
/* Is there a directory of this name beside us? Used to tell a shipped package from the
   development tree without a build flag; see the dir/content defaults. */
static bool dir_exists(const char* p)
{
    struct stat st;
    return p && *p && stat(p, &st) == 0 && (st.st_mode & S_IFDIR) != 0;
}

/* Present interval: 1 vsync (default), 0 off, -1 adaptive. Diagnostic; see game_boot. */
extern int  g_vsyncMode;
extern bool g_vsyncCLI;   /* --vsync given: it wins over the F5 row */
extern int  g_vsyncApplied; /* the swap interval last asked of the driver */
static int vsync_from_row(void)
{
    const int v = (int)(g_fx.vsync + 0.5f);
    return v == 0 ? 0 : (v == 2 ? -1 : 1);
}

/* Set by `--gfx FILE`, read by game_visuals_default_enhanced: an explicitly named preset
   must not be overwritten by the working folder's remembered opencnc3d-fx.cfg. See both
   sites for the account. `--gfx` with no filename does NOT set it, because that means
   "enhanced with the shipped defaults" and has no file to protect. */
extern bool g_fxPresetNamed;
extern bool g_fxDisplayPresetLoaded;

/* ---------------------------------------------------------------------------------- *
 *  AUDIO, part 1: who owns it.
 *
 *  The sound engine belongs to the PROGRAM, not to a mission. The shell creates it
 *  once (audio/audioboot.h), lends it here with game_set_audio, and takes it away at
 *  the end. A mission that boots and shuts down does not touch it, which is what
 *  makes menu -> mission -> menu -> mission work without the music stopping dead.
 *
 *  NULL is a legal value and means the machine has no sound: every call below then
 *  costs one pointer test. That is deliberate, because the verification gates run in
 *  CI with no sound card and they must not know or care.
 * ---------------------------------------------------------------------------------- */
extern CncAudio* g_au;
extern bool g_raAudio;
/* The Red Alert module is running (set at boot from --module ra3d). Classic's Red Alert
   input rules below apply only then; Tiberian Dawn's Classic keeps its own. */
extern bool g_raModule;
/* RED ALERT'S MAP CHANGES DURING A MISSION. Its bridges are templates, and the engine swaps
   them as they are blown (BR1A to BR1B to BR1C, BRIDGE1 to BRIDGE1H to BRIDGE1D:
   MapClass::Destroy_Bridge_At), reporting every cell it changed with
   CALLBACK_EVENT_UPDATE_MAP_CELL; a load can bring back a different set. The renderer keeps
   its own copy of the map's templates (g_raStaticMap, dosclassic_mod.h), so either marks
   that copy stale and the next read takes the engine's map again (ra2d_fetch_map). */
extern bool g_raMapStale;
/* which game's language packs apply (lang_mod.h): Red Alert's in a Red Alert mission, and
   at its title, where no mission has set g_raModule yet but its own menu kit is loaded */
extern "C" int em_red_alert(void);
static const char* lang_game(void) { return (g_raModule || em_red_alert()) ? "ra" : "td"; }

int td_scenario_number(void);

static const char* object_title(const char* type)
{
    if (!g_raModule && !g_sbRa && type && !strcmp(type, "MISS") && td_scenario_number() == 3) {
        const char* prison = sb_title_for("MISS_PRISON");
        if (prison) return prison;
    }
    return sb_title_for(type);
}

/* Under Red Alert too, since its 3D view draws OpenCNC3D's effects in place of the 1996
   anim cards whenever this is on (ra3d_effects_mod.h); never in its Classic, which draws
   the 1996 anims itself. */
static void efx_enh_follow(void)
{
    g_efxEnhOn = !(g_raModule && g_fx.dos_classic) && g_fx.enabled && g_fx.efx_enh && g_efxHaveEnh;
}

/* Defined with the rain, far below, and wanted here: this file is one translation unit
   and the shell's hand-back of the mixer happens near the top of it. */
static void rain_audio_stop(void);
void ambience_free(void);

/* THE SHELL TAKES THE MIXER AWAY BETWEEN MISSIONS, and anything still holding a voice
   has to let go BEFORE it does, while there is still a mixer to tell. The rain's bed is
   the only looping voice here; a looping voice is never retired by the mixer itself. */
/* The chosen language pack's voices on the sound engine, or English (lang_mod.h). The
   install's root is taken from the folder the engine reads dosdata from. */
static void lang_install_hooks(void);   /* the Settings screen's language row, below */
void lang_apply_audio(void);

/* What the brain asked for while this mission ran. Counted rather than narrated, so a
   headless run can assert on it: "combat asked for 210 sounds and 208 of them were on
   the disc" is a fact; "sound seemed to work" is not. --dumpsound prints every one. */
extern bool g_dumpsound;
/* --theme NAME: which track the mission opens on. NULL means AOI, which is what the
   1995 scenario start queues. Exists so the playlist's own advance can be tested
   against a short track instead of sitting through 168 seconds of Act on Instinct. */
extern const char* g_theme;
extern long g_sfxAsked, g_sfxPlayed;
extern long g_voxAsked, g_voxPlayed;

/* THE SOUND EVENTS.
 *
 * This is the whole coupling between the game logic and the speakers, and it is
 * deliberately small: the brain says "VOC index 41, variation 0, at world pixel
 * 1272,984" (dllinterface.cpp:2145) and the audio engine turns that into a file name,
 * a volume and a pan. Nothing here infers a sound from the state of the world,
 * because audio.cpp Sound_Effect already decides exactly when a gun goes off, and
 * anything guessed from the outside drifts from it the moment the engine changes.
 *
 * e.SoundEffect.SoundEffectName is deliberately NOT used to pick the file. The DLL
 * builds that string by appending the .V0x / .JUV extension itself; we apply the same
 * rule from the engine's own table instead (audio/sfxtable.c, generated from the GPL
 * source), so the INDEX is the contract and the string is only ever a label in a log.
 */
extern GameOverInfo g_gameOver;          /* the engine's verdict; see cnc_game.h  */
extern int g_gunWinnerSeat;
extern std::string g_gunSavePath;
struct GunLaunchPuzzle {
    char keys[6];
    int cell_x, cell_y, next;
    Uint32 wrong_at, complete_at;
    bool active, wrong;
};
extern GunLaunchPuzzle g_gunLaunch;
bool gun_game_reward_click(int x, int y, int fbw, int fbh);
/* Gun Game abilities (gun_game_ability_hud.h), declared here for the early callers. */
void ga_refresh_flags();
static bool ga_open();
static bool ga_takes_keys();
static bool ga_mirrored();
static float ga_mirror_col(float col, int fbw, int fbh);
bool ga_try_open(int fbw, int fbh, Uint32 now);
bool ga_input(int type, float x, float y, int button, int wheel, int key, bool repeat);
void ga_frame(bool sim_over, int fbw, int fbh);
/* A GUN GAME IS ON: a LAN room that agreed to one, or a local skirmish against computer
   players that asked for one (g_gunLocal, settled at game_boot). Never on a course: a
   course is always raced (rly_will_race), and a race that was also a Gun Game seeded the
   track with Gun Game's soldiers and drew both HUDs at once (g_gunOnCourse, settled at
   game_boot from the map, so every peer agrees). */
extern bool g_gunLocal;
extern bool g_gunOnCourse;
static bool gun_game_match();
static int gun_seat_self();
static const char* gun_seat_name(int seat);
int gun_game_result_seat(const EventCallbackStruct& event);

/* Engine ticks advanced since game_boot, counted at every BrainAdvance site (the
   live loop, the scripted loop, --shot, the TAB single-step). The game-over event
   arrives from inside the DLL, where the loop's own tick_count is out of reach, and
   the score screen's TIME field has no other source. Reset in game_boot. */
extern int g_simTicks;

/* "<NAME> HAS BEEN DEFEATED", off the engine's own message rather than a guess made
   here. Defined further down, next to the seat colours it draws with. */
void match_defeat_message(const char* text, unsigned long long pid);

/* A MATCH SHOWS THE MAP BEFORE IT SHOWS THE WORD. Armed here, in the callback, because
   that is the one place every path in this program hears a verdict: the live loop, a
   scripted run and a `shot` all come through ev_cb, and arming it in the loop alone left
   the whole sequence unreachable by any gate. Defined beside the latch it sets. */
void verdict_begin_reveal(void);

/* THE VERDICT IS SPOKEN ONCE. Do_Win and Do_Lose stop whatever EVA is saying and then say
   the one line (scenario.cpp: Stop_Speaking, then Speak(VOX_ACCOMPLISHED / VOX_FAIL)).
   A match's game over does not arrive once: On_Multiplayer_Game_Over raises it for every
   house still standing and again for every human beaten, all inside one engine tick, so
   speaking on each of them started the same line two to eight times on the same sample.
   The copies add, and the sum is clipped into a buzz. Cleared with the verdict itself. */
extern bool g_verdictSpoken;

void verdict_speak(void);

/* "INSUFFICIENT FUNDS" AT THE CLICK, Tiberian Dawn only. The sidebar decides that a click
   was short of money (sb_funds_short in cnc_sidebar.h has why, and why Red Alert is left
   alone); this half says the line. Local speech and nothing else: no engine call, no
   order, so a lockstep match cannot drift on it.

   IT WAITS ITS TURN. The click that starts a build also makes the engine say "Building"
   (dllinterface.cpp, VOX_BUILDING on every START_CONSTRUCTION), and that line takes the
   one-deep speech queue in the same instant. Asked then, the funds line would be dropped
   as the queue drops any second line, so it is held and offered again once per engine
   tick until EVA has room for it: "Building", then "Insufficient funds". A cue that
   cannot get in within FUNDS_CUE_WAIT ticks is given up and said so.

   IT NEVER SPEAKS TWICE WITH THE ENGINE. The engine's own money nag says the same line
   (house.cpp, VOX_NO_CASH under SpeakMoneyDelay). Within FUNDS_CUE_QUIET ticks of a funds
   line from either source, a click says nothing more, and an engine nag is not played
   again; a nag that is accepted while a click cue is still waiting cancels the cue. The
   clock is engine ticks counted here, so a paused game does not run the window down. */
#define FUNDS_CUE_VOX   10    /* sfx_vox[10] NOCASH1, VOX_NO_CASH in Tiberian Dawn's table */
#define FUNDS_CUE_QUIET 150   /* ticks, ten seconds at the normal 15 ticks a second */
#define FUNDS_CUE_WAIT  45    /* ticks a held cue may wait for EVA to finish */
extern int g_fundsTick;           /* engine ticks advanced, counted in brain_advance */
extern int g_fundsSaid;          /* g_fundsTick a funds line last went into the queue */
extern int g_fundsPending;       /* g_fundsTick the held cue was asked for, -1 none */
extern char g_fundsPendingName[16];

static bool funds_quiet(void)
{
    return g_fundsSaid >= 0 && g_fundsTick >= g_fundsSaid
        && g_fundsTick - g_fundsSaid < FUNDS_CUE_QUIET;
}

void funds_cue_try(void);

/* A new mission or a loaded game starts with no cue held and no quiet window: a cue
   asked for in the last moments of the old world must not be said in the new one. */
static void funds_cue_reset(void)
{
    g_fundsSaid = -1;
    g_fundsPending = -1;
    g_fundsPendingName[0] = 0;
}

void ui_no_funds(const char* name, long long money, int owed);

void ev_cb(const EventCallbackStruct& e);

/* Printed wherever a run ends, next to the frame and tick counts: a mission that made
   no sound at all should be as obvious as one that drew no frames. */
static void report_sound(void)
{
    printf("SOUND|end|sfx=%ld/%ld|eva=%ld/%ld\n", g_sfxPlayed, g_sfxAsked, g_voxPlayed,
           g_voxAsked);
    fflush(stdout);
}

/* ================================================================================== *
 *  The baked asset pack
 * ================================================================================== */

/* Cells per N64 model unit. See the header block for the derivation. --mscale overrides it
   so the calibration can be re-swept without a rebuild; --legacy restores the old 1/512. */
extern float MODEL_SCALE;
/* draw_mesh emits flat black while this is set: see the shadow-pass note at the colour
   emit. Used to draw a model as its own ground silhouette. */
/* THE BLUSH, set for the duration of one object's draw when the brain says it is
   flashing. The cartridge's answer is a TLUT swap: its resident selector at RAM
   0x80055D08 loads the all-white 256-entry table at ROM 0x99330, so every CI texel
   decodes to opaque white. The model combiner is RGB = TEXEL0 * SHADE, A = TEXEL0_A, so a
   flashed face draws at its SHADE colour, fully opaque. White TEXEL0 under GL_MODULATE is
   the same thing as no texture at all, which is why this bypasses the bind instead of
   adding a 1x1 white texture -- cheaper, and Glide has nothing to manage either. The
   cartridge's FLAT arm (PRIM * SHADE) has no texture and a TLUT swap cannot reach it, so
   untextured triangles are correctly left alone.

   IT IS NOT A DAMAGE FLASH, whatever known-gap notes item 17 called it. Nothing in this
   engine sets FlashCount on Take_Damage. TechnoClass::Clicked_As_Target sets it to 7 on
   the object a MegaMission is aimed at, and FlasherClass::Process lights IsBlushing on the
   odd values, so the thing blushes on three alternating ticks out of seven when you order
   an attack onto it. */
/* THE SPRITE SHADOW PASS. Set while the sun re-draws the world: the two sprite draws
   then emit a SUN-TURNED UPRIGHT card instead of their camera-facing one, and everything
   else about them -- which strip, which octant, which frame -- is unchanged, which is the
   whole point of doing it with a flag rather than a copy. A shadow cast by a different
   frame from the one on screen is the exact bug this file's own shadow-caster header
   warns about for meshes. */
/* The scenario name for the script path, which has no Opt* to read one from. */
extern const char*   g_scenLabel;
extern bool          g_spriteShadowPass;
extern bool          g_spriteShadowOn;  /* --nospriteshadow for the A/B */
extern bool          g_meshFlash;
extern bool          g_flashOn;   /* --noflash for the A/B */
extern bool          g_meshShadowPass;

/* THE RELIGHT'S PREPASS. Set while the world's meshes are re-drawn into the bake target
   and cleared with it. draw_mesh reads it in two places: it skips a triangle that has no
   texture, and it emits the vertex colour with the texture unbound. */
extern int           g_meshBakePass;
extern bool g_meshBakeCutout;
/* THE SUN MAP'S OPAQUE HALF WANTS POSITIONS AND NOTHING ELSE. Set by the shadow-caster
   draw around the sun pass's opaque object loop only, and cleared straight after it.
   That loop writes depth into a target with every colour write masked, blending off,
   no program bound and the alpha test off, so the texture, the texture coordinates and
   the vertex colour of an opaque triangle cannot reach a single stored byte. draw_mesh
   then skips all three for MODE_OPAQUE and emits each call's triangles as one run.
   It is its own flag rather than a test of g_fxCasterPass, because that variable rests at
   the sun's value outside the caster passes, which would put the lit frame on this path
   and blank its colours. The cutout half keeps the full path: its alpha test reads the
   texture and the vertex alpha. */
extern int           g_meshSunDepth;
/* THE WIND ON THE NEXT draw_mesh, caller-set and cleared like the flags around it: a
   remastered tree (ebld_draw_object) sets its own clock, seconds, phased by its cell, and
   a mesh carrying wind weights (PackMesh::sway) leans and shimmers as the lab's WIND
   plays it (index.html, windApply), number for number: every corner moved downwind
   (east-north-east) by its sway weight times a slow lean of three mixed waves round a
   small bias, a bough dipping a little as it leans, and a card's corners bobbing by
   their flutter weight on two faster waves whose phase runs across the crown. A pure
   function of the clock and the rest position, done here on the CPU in every pass the
   mesh is drawn in, so its shadow, its normals and its picture move together; nothing in
   it needs a shader, so the Win98 build could do the same. Below zero: no wind. */
extern float         g_meshSwayT;
extern float         g_meshTreeGain;
extern bool          g_meshSwayOn;     /* --notreewind, the A/B */
/* A UNIFORM ALPHA on the next draw_mesh, caller-set exactly like g_meshShadowPass.
   255 is today's picture to the byte, so every existing caller is untouched. Its one
   user is a settled shatter piece fading out, and it exists so that fade needs no
   second vertex pipeline -- the rule this file lays down for the cursor shadow. */
extern unsigned char g_meshAlphaScale;
/* Time-varying colour must not promote many copies of unchanged geometry. */
extern bool g_meshTransientColor;
/* A single colour pass can decline pose sharing without changing its vertex walk. */
extern bool g_meshGeometrySharing;
int actor_depth_mode();
extern unsigned long long g_actorUvOffers,g_actorUvRejected,g_actorUvVerified;
extern bool g_actorDepthWitness;
extern unsigned long long g_actorDepthVerified,g_actorDepthBad;
// Neutral Desert stone joins the terrain BRDF after the colour pass.
extern bool g_meshNeutralStone;
/* A UNIFORM TINT on the next draw_mesh, caller-set exactly like g_meshAlphaScale above and
   for the same reason: it needs no second vertex pipeline. (255,255,255) is today's
   picture to the byte, so every existing caller is untouched.
   Its one user is the rally flag, which has to come out in the PLAYER's colour. A plain
   glColor before draw_mesh cannot do that -- draw_mesh emits a glColor4ub PER VERTEX and
   overrides whatever the caller set, which is why the flag first came out white. */
extern unsigned char g_meshTintR, g_meshTintG, g_meshTintB;
/* THE PLACEMENT GHOST IS BEING DRAWN (draw_place_ghost). Set for its two passes and
   cleared after. It makes the ghost an auxiliary pass to the remastered buildings, so a
   building that is not on the map never counts as drawn or posed. */
extern bool g_placeGhostPass;
/* A UV SCALE AND OFFSET on the next draw_mesh, caller-set exactly like the tint above and
   handed back to identity after every use: u' = u * scaleU + offU, and the same for v,
   applied before the texture's used-area scaling. Identity is today's picture to the
   byte, and draw_mesh does not even take the branch then. Its user is the remastered
   buildings (ebld_mod.h): a flipbook frame of a water surface is a scale of 1/grid and a
   whole-cell offset, and a waterfall is a scroll along v. Either is a texture-coordinate
   change and nothing else, so the fixed function pipeline draws it unchanged. */
extern float g_meshUVScaleU, g_meshUVScaleV;
extern float g_meshUVOffU, g_meshUVOffV;
/* A FILL LEVEL on the next draw_mesh, caller-set and handed back like the hooks above:
   every vertex above g_meshFillY (mesh units, before any extra matrix) is drawn AT it,
   which flattens a body modelled full down to a level surface against its container's
   walls, and a vertex's colour darkens with its depth under that level, by up to 45% at
   a tenth of a cell, so the level reads through glass from above. Its user is a
   remastered building's fill (ebld_mod.h: the Silo's Tiberium). Off (the default, FLT_MAX)
   draw_mesh takes neither branch and every picture is unchanged. */
extern float g_meshFillY;
/* THE NORMAL TARGET'S DRAW, caller-set for one pass and handed back like the hooks above:
   while it is on, draw_mesh draws only a mesh that carries a normal per corner
   (PackMesh::nrm, the remastered buildings', ebld_mod.h) and hands each corner's normal
   to GL, turned with the draw's extra matrix and facing, with a vertex alpha of 255 for a
   self-lit triangle (PackMesh::tfl) and 0 for any other, for the normal target's shader
   to write. Off (the default) draw_mesh takes neither branch. Tier 2 only: the target and
   its shader do not exist on the Win98 build. */
extern int g_meshNrmOut;
extern unsigned char g_meshShadowAlpha;
/* THE POINTER IS NOT A THING IN THE WORLD, so it does not take the world's shroud.
   Caller-set for one draw, exactly like g_meshShadowPass above: while it is on, draw_mesh
   skips the per-vertex shroud subtraction and nothing else changes. Its only user is the
   3D cursor (step 8c). the project owner reported the cursor "appearing behind shroud"; it is neither
   occluded nor depth-rejected -- it is drawn, and then dragged down to mid grey by the
   per-vertex ENV term, measured at brightest (131,131,131) over a HIDDEN cell against
   (255,255,255) over a CLEAR one in the same frame.
   DEVIATION, registered in known-gap notes: whether the cartridge tints its own cursor by
   the shroud is NOT settled. The cursor is a type-2 draw command with its own handler
   (RAM 0x8004C890) and its own node draw (RAM 0x8004A690), separate from the type-1 MODEL
   handler at 0x8004C108 every unit and building goes through, and the first forty
   instructions of 0x8004A690 carry no environment-colour argument -- suggestive, not
   conclusive. --noobjshroud is NOT the fix: that switch also takes the darkening off every
   real object, which is decoded console behaviour worth keeping. */
extern bool          g_meshNoShroud;

/* Model yaw, in DirType units (256 = full turn), added to every object's facing before it
   is applied: it absorbs whatever direction the N64 artists called "forward".
   128 = the meshes are authored pointing SOUTH (+z). Measured, not assumed: --posetest A10
   draws the plane at all eight compass facings, and at bias 0 the A-10's nose (unmistakable
   next to its twin tail fins) came out 180 degrees from the facing every time.

   ALL FIVE AIRCRAFT MESHES were put through the same question before they were allowed to
   rotate, because "probably the same as the others" is how a whole air force ends up
   consistently wrong instead of consistently south. Two measurements agree on all five.
   Geometry: take the outermost eighth of each hull at both ends of its long axis. At the
   -z end every one of them is tall and wide (the fin and tailplane); at the +z end every
   one is low and narrow (the nose). Half-span at the +z tip against the -z tip: A10 12
   against 207, C17 97 against 308, ORCA 77 against 178, HELI 86 against 170, TRAN 178
   against 259, and TRAN also carries its cabin floor 57 units higher at the -z end, which
   is the Chinook's loading ramp. Picture: --faceoff 0 --posetest on each type, where the
   eight poses read left to right as one aircraft turning and the centre pose (raw yaw 128)
   points its nose north, away from the camera. So no aircraft needs a g_meshForward row. */
extern float g_faceBias;

struct g_meshForward_t { const char* type; int forward; };
extern const g_meshForward_t g_meshForward[2];

/* The yaw correction draw_facing adds for a unit type: rotate the authored pose so its
   nose lands on DirType 0 = north, then the engine facing turns it from there. */
static int model_face_bias(const char* type)
{
    for (size_t i = 0; i < sizeof(g_meshForward) / sizeof(g_meshForward[0]); i++)
        if (!strcmp(g_meshForward[i].type, type))
            return (256 - g_meshForward[i].forward) & 255;
    return ((int)g_faceBias) & 255;
}

/* Authored forward of a unit type's mesh (the table above, default south). Used by the
   facing audit to state which compass direction the drawn nose ACTUALLY points. */
static int model_forward(const char* type)
{
    for (size_t i = 0; i < sizeof(g_meshForward) / sizeof(g_meshForward[0]); i++)
        if (!strcmp(g_meshForward[i].type, type))
            return g_meshForward[i].forward;
    return 128;
}

/* --nofacefix restores the pre-audit behaviour (global 128 bias for every mesh, sprite
   rows treated as clockwise/east-half) so before/after can be measured with one binary. */
extern bool g_nofacefix;

/* --turtest N (with --posetest): aim every pose's turret N DirType units clockwise off
   the hull, so one still screenshot proves the turret part rotates independently. */
extern int g_turTest;

/* Diagnostics. --legacy reproduces the pre-fix draw (top-left cell centre, 1/512, no
   rotation) so before/after can be measured with the same instrument. */
extern bool g_legacy;
extern bool g_diamonds;
extern bool g_measure;
/* The green/red order marker on the ground is OURS, not the cartridge's: nothing in the
   console draws a diamond where you right-clicked. It stays because the refused/attack/
   move distinction it paints is the only visible proof that the ORDER line's verdict is
   honest, and the gates read it -- but it is a debug instrument, so it is off by default
   and --ordermarks turns it back on. The console's own order acknowledgement is
   unreproduced; see known-gap notes. */
/* ON by default, when the marker stopped being a diamond we drew and
   became the cartridge's own model. It was opt-in while it was ours; there is no reason
   to hide the console's own art behind a flag. --noordermarks turns it off. */
extern bool g_orderMarksOn;
/* The console's per-object shroud darkening. --noobjshroud restores the old
   all-or-nothing look for an A/B. */
extern bool g_objShroud;
/* The cartridge's soldier shadow, all four numbers from the ROM (see the 6a block):
   the quad is offset (+5, -5) leptons -- north-east, the same direction the wall shadows
   are displaced -- with a 40-lepton half-extent, and PRIM alpha 80/255. --nosprshadow
   skips it. */
extern bool g_sprShadow;
/* --novshadow: the A/B for the cartridge's VEHICLE and AIRCRAFT ground shadows.
   These were declared not to exist by a wave-6 survey; they do, and the eighteen
   quads that draw them live in a second node table at ROM 0x9B3E8. See
   tools/romdump/vehicle_shadows.py, which carries the decode and the post-mortem. */
extern bool g_vehShadow;

/* ---- THE GLOBAL SHADOW NUDGE -------------------------------------------------------
   OURS, NOT THE CARTRIDGE'S, and deliberate: the requirement asked for every shadow in the game to
   sit slightly further north-east than the cartridge places it, having
   compared our build against console capture. Do not "fix" this back to zero because the
   ROM says zero -- the ROM's own offsets are still applied underneath it, and this rides
   on top of them.

   +X is map EAST and -Z is map NORTH, the same sense as the cartridge's own infantry
   offset (+5,-5 leptons) and its wall-shadow displacement (+32,-32), so this pushes
   along the diagonal the console already uses rather than inventing a light direction.

   It reaches EVERY shadow through the three places one can be drawn:
     - MODE_SHADOW triangles in draw_mesh  -> structures, walls, trees (baked faces)
     - the PKD quads                       -> vehicles and aircraft
     - the infantry blob                   -> soldiers and deck riders
   Applied in WORLD space, after the model rotation, because a global light direction
   does not turn with the object.

   --shadownudge N sets it in leptons (256 = one cell) so it can be tuned without a
   rebuild; 0 restores the cartridge's own placement exactly, which is the A/B. */
extern float g_shadowNudge;      /* leptons */
/* How finely a vehicle shadow quad is tessellated so it can follow sloped ground. */
#define VSHADOW_GRID 4

/* --shadowscale F: shrink or grow every vehicle/aircraft shadow about its own centre.
   1.0 is the CARTRIDGE'S OWN SIZE and is the default -- this exists because the
   cartridge's quads are not a tight fit to the hulls and the project owner reads some of them as too
   big. Measured, so the next person does not have to: shadow extent over body extent is
   BGGY 1.22x/1.49x, JEEP 1.35x/1.45x, STNK 1.47x, BIKE 1.41x, but also TRAN 0.40x/0.71x,
   C17 0.69x, MSAM 0.65x and HTNK 0.68x. They are authored per model, not derived from
   the mesh, so no single scale makes all eighteen fit -- which is the argument for a
   knob rather than a "fix". The shadow TEXTURE is a hard-edged rounded rectangle with a
   flat interior (a 1-texel transparent border, alpha 64 everywhere inside), so the
   visible shadow really is the quad: there is no soft falloff hiding the difference. */
extern float g_shadowScale;
static inline float shadow_nudge_x() { return  g_shadowNudge / 256.0f; }
static inline float shadow_nudge_z() { return -g_shadowNudge / 256.0f; }
static const float SPRSHADOW_DX   =  5.0f / 256.0f;
static const float SPRSHADOW_DZ   = -5.0f / 256.0f;
static const float SPRSHADOW_HALF = 40.0f / 256.0f;
static const float SPRSHADOW_ALPHA = 80.0f / 255.0f;

/* MODE_XLU is the cartridge's own G_RM_AA_ZB_XLU_SURF: blended, depth TESTED, depth
   NOT written. It arrived late because the baker used to pick a triangle's
   mode from its TEXTURE FORMAT, and a texture format cannot tell a canopy from a solid
   panel. Sixty nine faces over sixteen models were drawing solid as a result: the Jeep's
   and Recon Bike's windscreens, the Apache's canopy, the rocket launcher's, the Weapons
   Factory's open bay, the sandbag and concrete wall shadows, and both power plants'
   coolant pools -- which is the "power plant water is the wrong colour" report. */
enum TriMode { MODE_OPAQUE = 0, MODE_CUTOUT = 1, MODE_SHADOW = 2, MODE_XLU = 3 };
#include "ra_barrel_visual.h"
/* Which lean, if any, the cartridge gives a drawn model. See mesh_wobble(). */
enum { WOBBLE_NONE = 0, WOBBLE_VEHICLE = 1, WOBBLE_SHIP = 2, WOBBLE_SUSPENDED = 3 };

struct PackVert { float x, y, z, u, v; unsigned char r, g, b, a; };
struct PackTri  { int tex; unsigned char mode, wrap; PackVert v[3]; };

/* A part is a contiguous run of a mesh's triangles plus the mount pivot the run
   may rotate about. The triangles already carry the ROM's mount transform (the
   bake applies it); the pivot exists so the renderer can rotate the part FURTHER:
   a TURRET part turns to the engine's turret facing, a ROTOR part spins. Roles
   are derived in bake5.py from engine truth (udata/bdata turret flags) plus the
   part's mount geometry, and documented per model in parts_roles.json. */
enum PartRole { ROLE_STATIC = 0, ROLE_TURRET = 1, ROLE_ROTOR = 2 };
struct PackPart { int tri0, ntris, role; float px, py, pz; };

/* ---- keyframed node animation (PKB) ------------------------------------------------
   The cartridge animates a model by driving its SCENE-GRAPH NODES: each node's pose
   record carries up to three keyframed tracks (translation, rotation, scale) at +0x40,
   +0x44 and +0x48, which is the data `objgraph2.py` never read and therefore never
   reached a pack. Fifteen structure slots and eleven vehicle slots carry LOOPING idle
   clips; the MCV -> Construction Yard deploy is a one-shot rig of its own.

   THE CONTRACT WITH THE BAKER, and why it is shaped this way.
   Our pack stores each node's triangles ALREADY POSED by that node's rest transform
   (bake5.py's bake_mesh_parts does `xform(v, p["M"], p["t"])` per node), and one PackPart
   corresponds to exactly one scene-graph node. So the renderer cannot simply apply the
   animated pose: it would apply the rest transform twice. The baker therefore writes a
   DELTA -- rest-inverse composed with the frame's pose -- and the renderer multiplies the
   already-posed vertex by it. Identity delta = the rest pose = today's picture.

   The baker also owns the INTERPOLATION. It resamples each track onto a fixed frame grid
   so the renderer only ever lerps between two baked poses; whatever the cartridge's
   evaluator does (linear, Hermite with tangents), it is settled at bake time and never
   re-derived here. That keeps the hot path a 3x4 multiply.

   Layout: `animMat` is animFrames * nparts * 12 floats, frame-major, each 12 a row-major
   3x4 [ m00 m01 m02 m03 ; m10 ... ] applied as v' = M * v + t in MESH units.
   `animVis` is animFrames * nparts bytes: 0 means the node is NOT DRAWN on that frame,
   which the console needs because a node before its first keyframe is absent rather than
   sitting at its rest pose (the conyard pad is empty while the MCV is still unfolding). */
struct PackClip { int t0, t1; unsigned char loop; };

/* sections: the cartridge's own construction pieces (PK7). One entry per G_VTX
   vertex batch of the mesh's display list, ascending starting-triangle indices.
   During BSTATE_CONSTRUCTION the renderer draws only the first K sections, which
   is how the console assembles a building piece by piece (the project owner's video of the
   real cart). Empty for PK5/PK6 packs; the draw falls back to the part table. */
struct PackMesh { char name[17]; std::vector<PackTri> tris; std::vector<PackPart> parts;
                  std::vector<int> sections;
                  /* A REMASTERED BUILDING'S OWN NORMALS (ebld_mod.h): nine floats a triangle,
                     a unit normal per corner in the mesh frame, and a flag byte a triangle
                     (1 self-lit). Empty for every cartridge mesh, which carries none. */
                  std::vector<float> nrm;
                  std::vector<unsigned char> tfl;
                  /* A REMASTERED TREE'S WIND WEIGHTS (ebld_mod.h): six bytes a triangle,
                     sway and flutter per corner; empty for every other mesh */
                  std::vector<unsigned char> sway;
                  /* and per corner the flutter's two phases (sin, cos of ph and of 1.7 ph,
                     ph from the rest position), so a draw spends no sine per corner */
                  std::vector<float> swayPh;
                  /* one bit per TriMode the weighted triangles (the first sway.size()/6)
                     are drawn in; -1 until draw_mesh first needs it. A pass outside it
                     (the borrowed shadow plate's) moves nothing in the wind. */
                  mutable int swayModes = -1;
                  /* PKB node animation. animFrames == 0 means this mesh has none, which
                     is the case for the large majority, and costs them nothing. */
                  int animFrames = 0;
                  int animTicksPerFrame = 0;
                  std::vector<PackClip> clips;
                  std::vector<float> animMat;
                  std::vector<unsigned char> animVis;
                  /* One bit per TriMode this mesh has at least one triangle of, so a
                     pass with nothing to draw costs draw_mesh one test. ALL BITS means
                     "not counted, draw as always", which is what a mesh built outside
                     load_pack gets (the green pointer is appended at runtime), so a
                     mesh nobody counted can never be skipped by mistake. */
                  unsigned modeMask = ~0u;
                  /* The farthest any vertex sits from the mesh origin across the
                     ground (XZ), in RAW mesh units: MODEL_SCALE changes at draw time,
                     so it is applied there. -1 until draw_mesh first needs it; load_pack
                     resets it because a reload may reuse the same elements. mutable
                     because it is a cache filled in on a const mesh. */
                  mutable float xzReach = -1.0f;
                  mutable bool rigidBoundsReady=false,rigidBoundsFinite=false;
                  mutable float rigidBoundsLo[3],rigidBoundsHi[3];
                  mutable const PackTri* rigidBoundsData=NULL;
                  mutable size_t rigidBoundsCount=0;
                  mutable unsigned rigidBoundsRevision=0;
                  mutable int gpuHasTread = -1;
                  mutable unsigned gpuSpinRoles = 0;
                  bool gpuDeformed = false;
                  unsigned gpuPoseRevision = 0;
                  /* which triangles the deformation moves, sorted (ebld_wave): a draw
                     whose range holds none of them is not deformed, whatever the rest
                     of the mesh does */
                  std::vector<int> gpuWaveTris;
                  /* Body bounds belong to this mesh allocation and disappear on
                     pack teardown. Keys include both emitted ranges and pivot bits. */
                  mutable std::map<std::array<int,7>,float> gpuBodyRadius; };
/* gl_gdi is the GDI-house variant of the same texture (PK6): the cartridge keeps two
   resident house TLUTs (GDI sand at ROM 0x98F30, Nod/neutral blue-grey at 0x99130,
   selected per draw by a resident function at RAM 0x80055d08) and the pack bakes CI
   textures through both. 0 = the two tables decode this texture identically. */
struct LiveryFactionTexel { uint32_t pixel; unsigned char rgba[4], mask; };
struct PackTex  { int w, h, uw, uh; GLuint gl; GLuint gl_gdi;
                  /* Additional player liveries, indexed by slot minus 2 (slots
                     2..7 are the existing colours; slot 8 is multiplayer light blue). 0 means not built: a texture the two
                     house tables decode identically never needs one, and neither does a
                     colour no seat is wearing. */
                  GLuint gl_extra[7];
                  /* Multiplayer faction variants: the existing approved faction art,
                     paired with its explicit mask; campaign textures remain gl/gl_gdi. */
                  GLuint gl_faction[8] = {};
                  std::vector<LiveryFactionTexel> faction;
                  bool uniformSource = false;
                  /* The two decodes, kept ONLY for a texture that carries a variant, so
                     the extra liveries can be built from their difference once the match
                     has said which colours are in play. 84 of SCB01EA's 329 textures and
                     0.36 MB; empty for the other 245. */
                  std::vector<unsigned char> nod, gdi;
                  /* The player-colour mask of a remastered building's texture (ebld_mod.h),
                     one byte a texel, 255 = house paint. Its skirmish liveries are painted
                     by livery_recolour through it instead of by the texel difference.
                     Empty for every other texture. */
                  std::vector<unsigned char> mask;
                  /* mipmapped (a remastered building's atlas, ebld_mod.h): its liveries are
                     built with a chain too */
                  bool mips = false;
                  /* THE SPECULAR MAP of a remastered vehicle's atlas (evhc_mod.h, the
                     export's <TYPE>.spec beside its .evhc): red how strongly a texel
                     reflects the sun, green how tight the highlight is, alpha the atlas's
                     own. 0 for every texture without one. */
                  GLuint gl_spec = 0;
                  GLuint gl_stone = 0;
                  /* WHERE A RED ALERT BUILDING TEXTURE'S PAINTING DECODES COME FROM:
                     redecodable is set as a texture with a paint mask is uploaded
                     (ebld_mod.h), with its g_ebld model and that model's texture. While
                     memory is short its gdi and mask are let go once its liveries are
                     painted, and decoded again from the file if a colour is first seen
                     later (ebld_decodes_let_go); redecoded marks a decode made that way,
                     until it is let go again. Every other texture keeps its decodes as
                     before (and a texture zeroed by memset is one of them: false is the
                     off state). */
                  bool redecodable = false, redecoded = false;
                  int redecodeModel = 0, redecodeTexture = 0; };
/* mr/mg/mb is the cell's average colour, taken off the tile atlas at load time. The
   minimap paints with it, so the radar shows the theatre's real palette (sand, rock,
   road, tiberium) instead of an invented per-landtype colour table.

   THERE IS ONE TRIPLE PER TEXTURE SET, and there has to be. The ground can draw from the
   cartridge's bank, the DOS one or the Remaster's, so a single average taken off the
   cartridge left the radar painting cartridge colours under DOS ground -- the two
   disagreed by the whole difference between the banks, which on temperate grass is
   bright green against dark olive. radar_paint indexes by fx_texset_get(). A set with no
   atlas of its own (SNOW and SAND have no DOS art, and nobody has a Remaster until they
   choose it) carries a copy of the cartridge's, so the index is always valid. */
struct PackCell { short x, y; float u0, v0, u1, v1; unsigned char holes;
                  /* avg[FX_TEX_*][rgb] -- one per set, because the radar has to agree
                     with whichever one the ground is drawing. */
                  unsigned char avg[4][3]; };
struct PackType { int mesh; int conf; };            /* conf: 0 low, 1 medium, 2 high */
/* A bank slot's VARIANTS on the Enhanced sheet (rt_build_atlas_enh): other paintings of
   the same piece, `has` bit k set for variant k, each at (du, dv) from the first painting
   in the cells' own texture units; the template's size and the slot's icon pick one per
   placement (enh_cell_variant). */
struct EnhVar { unsigned char has, w, h, icon; float du[3], dv[3]; };

/* A sprite strip. `facings` is how many compass facings the `frames` are split into, so
   stages-per-facing = frames / facings and the strip is indexed facing-major exactly as
   idata.cpp does it: shape = facing*stages + stage. facings == 1 means non-directional. */
struct PackSprite { char name[17]; int tex, frames, facings, fw, fh, w, h; };

/* Which sprite strips an INI infantry type draws. The slots are fixed and match
   bake.py's SPRITE_ANIMS order. -1 = the ROM's sprite set has no such strip.

   Two rows, one per side: the N64 gives every combat infantry set two TLUTs, a tan
   uniform and a blue-grey one, and the ROM picks between the matching CAM_* and CAM*2
   cameo sets on the scenario letter G vs B. So row 0 is GDI and row 1 is Nod. For
   civilians and the two doctors both rows are the same strip, because their palette is
   fixed by who they are, not by whose side they are on. */
enum SprAnim { SPR_STAND = 0, SPR_RUN = 1, SPR_DETH = 2, SPR_ANIM_COUNT = 3 };
enum SprHouse { SPRH_GDI = 0, SPRH_NOD = 1, SPRH_COUNT = 2 };
struct PackInf { char set[5]; int strip[SPRH_COUNT][SPR_ANIM_COUNT]; };

struct Pack {
    char scen[17], theater[17];
    /* The pack's own magic, kept because the version letter in it is the actionable
       half of "this pack cannot draw that": it says which baker made the file. */
    char magic[9];
    /* PKF: the pack's own cell dimensions (two u32 directly after the version).
       Everything grid-shaped in this file sizes its STORAGE from C3D_MAP_MAX and
       STRIDES by these -- a pre-PKF pack is defined to be 64x64, which is why the
       defaults are here and load_pack re-asserts them before parsing. */
    int mapW = 64, mapH = 64;
    std::vector<PackTex> tex;
    std::vector<PackMesh> mesh;
    std::map<std::string, PackType> type;
    int terrainTex;
    /* PKG: the same terrain atlas drawn from the DOS game's art, or -1 when this theater
       has no DOS original. Same size and same packing as terrainTex by construction --
       every cell carries ONE set of UVs and both atlases have to answer to it. */
    int terrainTexDos;
    GLuint terrainClassicGL = 0; /* opaque original DOS tile colors, including water */
    /* The Remaster's atlas, built at runtime from the player's own installation and never
       shipped. -1 until they choose it (or for ever, if they do not own the game). */
    int terrainTexRemaster;
    int remasterGeneratedMode = -1;
    /* The Enhanced textures' atlas (FX_TEX_ENH), built at runtime from the theater's
       Enhanced pack, -1 until first drawn or when the theater has none; and the DOS
       atlas's pixels it takes its fallback cells from, kept like terrainCart. */
    int terrainTexEnh;
    bool enhTried;
    std::vector<EnhVar> enhVar;      /* by bank slot; empty when the pack has no variants */
    std::vector<unsigned char> terrainDos;
    int terrainDosW, terrainDosH;
    /* The CARTRIDGE atlas's pixels, kept because the Remaster atlas takes its ALPHA from
       them and is built long after load_pack's decode buffers are gone. About 2 MB. */
    std::vector<unsigned char> terrainCart;
    int terrainCartW, terrainCartH;
    /* One build attempt per pack, success or failure, so a machine with no install does
       not re-walk every Steam library on every frame. It lives HERE rather than beside
       the builder because it has to be cleared when a mission loads, and a static down
       there would quietly keep mission two on the DOS art for ever. */
    bool remasterTried;
    std::vector<PackCell> cell;
    std::vector<PackSprite> sprite;
    std::map<std::string, PackInf> inf;
    /* PK8: the cartridge's two 32x32 water tiles (bank indices, -1 pre-PK8).
       The console draws rivers as the PRODUCT of the two, scrolling in opposite
       senses; the draw pass that consumes these lands with the water work. */
    int waterTex1 = -1, waterTex2 = -1;
    /* PKA: the cartridge's BOTTOM.IMG sea floor, drawn under the water. */
    int seabedTex = -1;
    /* PKD: one flat shadow quad per vehicle/aircraft type, keyed by INI name.
       xyz are in CELLS in the model's own frame (so the quad turns with the hull),
       uv are 0..1 texture coordinates -- and NOT always within 0..1: the C17's run
       0..2 and one shadow's are slightly inset, which is why they are carried per
       vertex instead of assumed. */
    struct VShadow {
        int tex;
        unsigned char pr, pg, pb, pa;
        float x[4], y[4], z[4], u[4], v[4];
    };
    std::map<std::string, VShadow> vshadow;
    /* PK9: the console's own 65x65 per-corner heightmap (row major, native units:
       one unit = 1/64 world cell; see gterrain.c RE in tools/romdump). Empty for
       pre-PK9 packs, which then render flat, exactly as before. */
    std::vector<unsigned char> corner;
    /* PKC: the console's own 65x65 per-corner CM TINT map, raw RGBA5551, on the
       SAME grid and the SAME index as the heightmap above. This is the colour the
       cartridge's terrain combiner SUBTRACTS from the texel before it modulates by
       the light (see terrain_tint_calc and draw_terrain). Empty for a pre-PKC pack,
       which then draws the plain modulate exactly as before. */
    std::vector<unsigned short> cmtint;
};

extern Pack g_pack;
static bool fx_desert_terrain(void)
{ return g_fxActive && !g_fx.dos_classic && !strcmp(g_pack.theater,"DESERT"); }
static bool fx_snow_terrain(void)
{ return g_fxActive && !g_fx.dos_classic && (!strcmp(g_pack.theater,"SNOW") || !strcmp(g_pack.theater,"WINTER") || !strcmp(g_pack.theater,"RASNOW")); }

/* THE DEBUG PACK: updated meshes, drawn instead of the mission's when the F5 panel's
   DEBUG row is on.

   The point of it is a turnaround. A model that has been remade lands in a pack through
   the FBX import tool, and without this there is no way to see the new one beside the old
   one except by keeping two copies of the run folder and restarting between them. So a
   second pack named debug.pack, sitting beside the mission's own, is loaded at boot when
   it exists and every type whose mesh DIFFERS between the two is remembered. With the
   dial on those types draw from the debug pack, textures and all; with it off the
   mission's own art draws, and the two can be compared in one session.

   Matched BY TYPE CODE and not by mesh index, because mesh order is a property of the
   pack a model was baked into: the same tank is a different index in two missions, and
   an index match would draw a harvester where the tank should be. Only meshes that
   actually differ are listed, so a debug pack that is a copy of one mission's pack
   overrides nothing in another.

   Costs nothing when the file is absent, which is the normal case and every gate's. */
extern Pack g_packDebug;
extern bool g_packDebugOk;
extern std::map<int, int> g_debugMeshOf;   /* mission mesh index -> debug mesh index */

static bool debug_meshes_on(void)
{
    return g_packDebugOk && g_fx.debug != 0.0f;
}

/* The console's terrain is a HEIGHTFIELD (PK9 corner bytes, unit 1/64 cell).
   g_terrainBase re-zeroes the world on the map's most common corner height --
   the mainland level -- so the camera maths, which pivot about y = 0, keep
   feeling exactly as before: mainland 0, plateaus positive, the sea negative.
   Every ground-standing draw and every pick asks terrain_y instead of assuming
   the plane. Empty corners (pre-PK9 pack) = flat 0, the old behaviour. */
extern float g_terrainBase;
extern float g_terrainHTop, g_terrainHBot;   /* world-y bracket, load */

/* The engine's map rect, known before the pack loads (the MAP line prints first).
   Declared here because the PK9 base level is computed over exactly this rect. */
extern int g_mapX, g_mapY, g_mapW, g_mapH, g_theater;
/* The scenario's own playable rectangle. The one above is a cell wider on each side,
   because GAME_STATE_STATIC_MAP widens it and keeps this one in OriginalMapCell*. A
   building may cover only cells inside this one, so the placement overlay needs it.
   Zero width until a map has been read. */
extern int g_playX, g_playY, g_playW, g_playH;

/* ---- THE 128-MAP SEAM ----------------------------------------------------------
   The world grid is not "64" any more, it is THE LOADED PACK'S dims. Storage stays
   static and is sized once for the ceiling; every INDEX is strided by the real size:
   corner grids use (g_gridW + 1), cell grids use g_gridW, loop bounds likewise. The
   editor half (edit_mod.h) builds against these exact names, so they live here, next
   to the rect they refine, and change in exactly two places: load_pack (the commit)
   and the state reset at the bottom of this file. shroud_mod.h is included ABOVE
   this point, so it cannot read g_gridW; it carries its own corner dims and
   shroud_set_world_grid() is called at the same two places. */
/* C3D_MAP_MAX and C3D_CORN_MAX are in c3d_ceiling.h, included above shroud_mod.h so
   that the shroud can size itself from the SAME ceiling as everything else. It used to
   size from the engine's own map constant, which is a third number again. */
extern int g_gridW, g_gridH;   /* the LOADED pack's cell dims        */
/* THE HOST'S STORAGE MUST BE AT LEAST AS BIG AS ANYTHING AN ENGINE CAN HAND BACK, and
   that is the whole of the requirement. This asserted EQUALITY, on the
   reasoning that "a pack larger than that ceiling could never be walked by the engine" --
   true while there was one engine walking a 128 grid, and false now: the XL engine walks
   1024. Equality would have pinned the renderer to the smaller of the two engines it can
   load. Greater-or-equal keeps the property that actually matters, which is that nothing
   an engine exports can overflow a grid sized here. */
static_assert(C3D_MAP_MAX >= MAP_MAX_CELL_WIDTH && C3D_MAP_MAX >= MAP_MAX_CELL_HEIGHT,
              "C3D_MAP_MAX must be at least the engine's exported grid");

/* THE BUILDING PAD.
   A building is a FLAT model standing at ONE ground height, so on sloping ground its
   uphill edge sinks under the terrain and its downhill edge floats. It showed first on
   the Construction Yard: the test map stands the GDI base on the beach ramp (corner
   heights 125/113/101/90 across its three cells), which buried the whole north-west
   quarter of its concrete apron -- the fan deck then read as a box floating on grass
   with a piece of the building missing.

   The cartridge's own answer is a graded pad, applied by hand: of 211 pre-placed
   buildings across twelve missions, 169 (80%) stand on corners that are all within one
   height unit of each other. The artists levelled the ground under a building. They
   could not do that for the 20 % they missed, and they could not do it at all for what
   the PLAYER builds -- the 1995 engine has no height, so it will place a structure on
   any cell the rules allow, ramp or not.

   So the renderer generalises the artists' own choice: every building levels the corners
   of its own footprint to the HIGHEST ground it stands on. Highest, not mean, because a
   pad that is level with the high side can never bury anything; the low side steps down
   at the pad's edge, which is what a cut-and-fill building platform looks like.

   EXISTING BUILDINGS KEEP THEIR HEIGHT. On 2 November 2026 the design review chose
   stepped foundations instead of a shared platform: joining an uphill Barracks to
   a base must not lift its neighbours. Each footprint therefore keeps its own
   raw maximum. Cell-local corner queries provide separate heights on either side
   of a shared edge; foundation_draw.h closes that edge in every geometry pass.
   The shared corner overlay is only the lower envelope outside those cell planes.

   AN APRON ONLY BORROWS GROUND NOBODY STANDS ON. Footprints override apron cells.
   Aprons raise but never cut the raw ground beyond their owner's footprint, so a
   high cell below a bib cannot lift its building. Both maps are rebuilt from raw
   corners and standing footprints, independent of construction or object order.
   No history or new save payload is required.

   It is an addition, not a substitution: the ROM's heights are untouched, the pad is an
   overlay, and --noflatpads renders without it for the A/B. Registered as ours, not a
   decode.

   WHAT IT DELIBERATELY DOES NOT REACH: terrain_shade_calc, and therefore the CM tint.
   Those two are the cartridge's own baked lighting of the cartridge's own terrain, and
   a pad that fed them would repaint that art well beyond the cells it levels. See the
   note in terrain_shade_calc for the measurement. */
#include "foundation_pads.h"
extern FoundationGrid g_foundations;
extern unsigned char g_padH[C3D_CORN_MAX * C3D_CORN_MAX];
extern unsigned char g_padOn[C3D_CORN_MAX * C3D_CORN_MAX];
/* Moves whenever corner claims or independent cell planes change, and only then. A pad is the one thing that changes
   the ground after a map has loaded, so anything caching a ground height watches this
   rather than rebuilding itself every frame against the chance that something moved. */
extern unsigned g_padEpoch;
/* The other half of that promise: moves whenever the pack's cells or corner heights may
   have been replaced wholesale (a pack loaded, freed or reskinned) and on every frame the
   editor draws the ground, because the editor rewrites both in place with no counter of
   its own. A cache of ground geometry keys on this and g_padEpoch together. */
extern unsigned g_groundGen;
extern unsigned g_foundationGen;
/* WHERE THE GROUND MOVED. g_padEpoch says only that something changed somewhere; a cache
   that wants to redo just the cells a building touched reads this instead. Once a frame,
   after the relief surface is current (ground_rev_sync, terrain_surface.h), every cell
   whose drawn height could have changed is stamped with a new g_groundSeq: the cells
   around each corner whose padded height moved, and around each relief node whose lift
   moved, both found by comparing the values themselves. A change that may have moved
   any cell (a new pack or grid, the editor, a relief lattice of another size) moves
   g_groundWholeSeq instead. A cache that remembers the g_groundSeq it was last brought
   up to date at has exactly the cells stamped since then to redo. */
extern unsigned g_groundSeq, g_groundWholeSeq;
extern std::vector<unsigned> g_groundRev;          /* per cell, g_gridW x g_gridH */
extern unsigned g_groundRevPad, g_groundRevGen, g_groundRevSurface;
extern bool g_groundRevLive;
static bool ground_rev_lift_now(unsigned* surface);   /* terrain_surface.h */
static bool ground_patch_on(void);                     /* OPENCNC3D_GROUND_PATCH, terrain_surface.h */
inline bool ground_patch_verify(void);                 /* OPENCNC3D_GROUND_PATCH_VERIFY */
bool ground_read_buffer(GLenum target, GLuint vbo, size_t bytes, void* out);   /* terrain_cache.h */
/* The stamps describe the ground as it stands now: no pad, pack or relief change has
   happened since the last sync. A cache that finds this false refreshes the old way. */
static bool ground_rev_current(void)
{
    unsigned surface = 0;
    const bool live = ground_rev_lift_now(&surface);
    return g_groundRevPad == g_padEpoch && g_groundRevGen == g_groundGen
        && g_groundRev.size() == (size_t)g_gridW * g_gridH
        && live == g_groundRevLive && (!live || surface == g_groundRevSurface);
}
bool ground_rev_moved(unsigned since, int x0, int z0, int x1, int z1);
extern unsigned char g_padFoot[C3D_CORN_MAX * C3D_CORN_MAX];   /* 1: a footprint owns it */
extern bool g_flatPads;                  /* --noflatpads turns the pad off */

static inline unsigned char corner_raw(int cx, int cz)
{
    const int i = cz * (g_gridW + 1) + cx;
    return g_foundationGen==g_groundGen&&g_padOn[i] ? g_padH[i] : g_pack.corner[i];
}

static inline unsigned char terrain_cell_corner_byte(int x,int z,int cx,int cz)
{
    if(g_foundationGen==g_groundGen&&g_foundations.w==g_gridW&&g_foundations.h==g_gridH&&!g_foundations.kind.empty())
        return g_foundations.cell_corner(g_pack.corner.data(),x,z,cx,cz);
    return corner_raw(cx,cz);
}

/* RED ALERT'S 3D GROUND (ra3d_terrain.h) takes its heights from the mission's own scene,
   ra3d/3d/<SCEN>.pack (theater RASNOW, RATEMP or RAINT): that pack's corners are Red
   Alert's own 128-cell map and its auto heightmap. A mission handed the Tiberian Dawn
   placeholder pack instead draws flat at 0, because the placeholder's heights belong to
   another map. Classic, which never draws a height, keeps whatever it read before. */
static inline bool ra3d_own_ground(void) { return g_raModule && !g_fx.dos_classic; }
static inline bool ra3d_flat_ground(void)
{
    return ra3d_own_ground() && !(g_pack.theater[0] == 'R' && g_pack.theater[1] == 'A');
}

static float water_plane_support_height(float wx,float wz,float fallback);
float terrain_surface_height(float wx,float wz);
static unsigned terrain_surface_generation(void);
float terrain_y_cell_base(float wx,float wz,int cx,int cz);

static float terrain_y_base(float wx,float wz)
{ return terrain_y_cell_base(wx,wz,(int)wx,(int)wz); }

static float terrain_y(float wx,float wz)
{ return water_plane_support_height(wx,wz,terrain_y_base(wx,wz)+terrain_surface_height(wx,wz)); }

static float terrain_y_cell(float wx,float wz,int cx,int cz)
{ return water_plane_support_height(wx,wz,terrain_y_cell_base(wx,wz,cx,cz)+terrain_surface_height(wx,wz)); }

/* One corner, no interpolation: the terrain quads use the exact corner values so
   neighbouring cells share vertices and the plateau steps come out of the DATA. */
static float terrain_corner_y(int cx, int cz)
{
    if (g_pack.corner.empty() || ra3d_flat_ground())
        return 0.0f;
    if (cx < 0) cx = 0; else if (cx > g_gridW) cx = g_gridW;
    if (cz < 0) cz = 0; else if (cz > g_gridH) cz = g_gridH;
    return (float)corner_raw(cx, cz) * (1.0f / 64.0f) - g_terrainBase;
}

/* Ground readers retain their cell-aware interface, but connected foundations
   now use one shared height at every grid corner. */
static float terrain_cell_corner_y(int x,int z,int cx,int cz)
{
    if(g_pack.corner.empty()||ra3d_flat_ground())return 0.0f;
    cx=std::max(0,std::min(g_gridW,cx));cz=std::max(0,std::min(g_gridH,cz));
    return (float)terrain_cell_corner_byte(x,z,cx,cz)*(1.0f/64.0f)-g_terrainBase;
}

/* THE CONSOLE'S OWN TERRAIN SHADE, per heightmap corner.
   Recovered from the cartridge, not invented: the vertex builder (gterrain.c, RAM
   0x801F4984 / ROM 0x196774) computes a normal, dots it against a fixed light and
   stores the result in the F3D vertex's byte +6, and the terrain pass explicitly
   CLEARS G_LIGHTING (G_GEOMETRYMODE 0xD9FDFFFF), so this software term is the whole
   of the console's terrain lighting. Constants read straight out of resident .data:
       ambient  16.0    RAM 0x800979A0
       diffuse 250.0    RAM 0x800979A4
       light   (-64, +64, +64)  RAM 0x800979A8/AC/B0   (up, west, south)
       |N| normalised to exactly 127.0   RAM 0x801C881C
   The normal is the SUM OF UP TO FOUR QUADRANT FACE NORMALS (cross products of the
   +-1 neighbour edges), NOT a central difference -- a central difference gives a
   subtly different answer on ridges, and the whole point of this pass is that it is
   the cartridge's arithmetic rather than a plausible one. Full trail with the
   disassembly in tools/romdump/terrain_light_notes.md.

   Flat ground comes out at exactly 160/255, so the map darkens by about a third
   against the unlit look -- that IS the console's brightness; our theater art is
   the cartridge's own, baked unlit, and this is the term that was missing.

   The light is only HALF of the console's terrain colour. The other half is the CM
   TINT, below. */
extern bool g_terrainShade;      /* --noshade turns the console's light off */
/* Precomputed once per pack, exactly as the console precomputes it into the vertex
   at load: 65x65 bytes, no per-frame square roots. */
extern unsigned char g_shadeGrid[C3D_CORN_MAX * C3D_CORN_MAX];
/* THE SAME NORMAL, KEPT. The console reduces it to the shade byte and
   drops it; the Enhanced light pass wants it back, because its own normal is rebuilt
   from depth and is flat per triangle. Stored as three bytes, n * 0.5 + 0.5, drawn into
   a normal target by fx_draw_terrain_normals with the same Gouraud the shade gets. */
extern unsigned char g_normGrid[C3D_CORN_MAX * C3D_CORN_MAX][3];
/* A cell's corner normal for the Enhanced light. A building's footprint takes the same
   corner normal as the ground around it, not a straight-up one, although its pad has
   levelled it. The pad stays out of the light for the reason it stays out of
   terrain_corner_normal below: the ground beside a footprint is lit as the map's own
   slope, so a footprint lit as a level floor stood out as a hard-edged square, lighter
   or darker than everything around it depending on which way the slope faced the sun.
   Measured on Red Alert's Allied 4 (snow) under a Pillbox: the footprint read about 13
   levels lighter than the snow beside it, and reads as the snow beside it with the
   corner normal. The x,z cell arguments stay so every ground pass asks for a normal
   the same way. */
static const unsigned char* terrain_cell_normal(int,int,int cx,int cz)
{
    return g_normGrid[cz*(g_gridW+1)+cx];
}
/* THE CM TINT, the other half of the console's terrain colour (PKC block).
   Same 65x65 corner grid, three bytes per corner, precomputed with the shade for
   exactly the same reason. Each is the value the cartridge stores into the F3D
   vertex's colour bytes cn[0..2] (gterrain.c colour pass, stores at ROM 0x196764 /
   0x196768 / 0x19675C), and the combiner then SUBTRACTS it from the texel. */
extern unsigned char g_tintGrid[C3D_CORN_MAX * C3D_CORN_MAX][3];
extern bool g_tintAny;          /* false => the plain modulate path is exact */
extern bool g_cmTint;            /* --nocmtint turns the layer off for A/B */
extern bool g_shadeReady;
extern unsigned g_shadeGen;         /* moves each time terrain_shade_build runs */

void terrain_corner_normal(int cx, int cz, float n[3]);

float terrain_shade_calc(int cx, int cz);

/* THE CM TINT, per corner, exactly as the cartridge computes it into the vertex.

   gterrain.c colour pass, RAM 0x801F4794 / ROM 0x196584. It reads the corner's u16
   out of the CM map (ROM 0x1965E0, index (cellY+dy)*65 + (cellX+dx) doubled at ROM
   0x1965D0 -- the SAME index as the heightmap), unpacks RGBA5551 as
       R5 = v >> 11             ROM 0x1965E8
       G5 = (v >> 6)  & 0x1F    ROM 0x196624
       B5 = (v >> 1)  & 0x1F    ROM 0x196634      (bit 0, the 5551 alpha, is never read)
   and scales each channel by the corner's own light and by two resident constants:
       CM_GAIN  = 200.0      RAM 0x800979B4 / ROM 0x00985B4   (loaded ROM 0x196614 et al)
       CM_SHIFT = 1/32768    RAM 0x801C87EC / ROM 0x016A5DC   (0x38000000)

       tint_c = (u32)( (float)(lit * C5) * 200.0f * (1.0f/32768.0f) )

   TRUNCATION, not rounding: the ROM's float-to-unsigned is the IDO 2^31-bias idiom,
   which is a trunc. There is no clamp in the ROM and none is needed -- the ceiling is
   255 * 31 * 200 / 32768 = 48.24, i.e. 48 -- so a value above 48 here means the map
   or the index is wrong, and the assert below says so instead of drawing it.

   `lit` is the vertex ALPHA the console writes at ROM 0x196760, which is
   shade * shroudByte / 255 (ROM 0x1965C0..0x1965E4). TWO CALLERS REACH THIS AND THEY
   DIFFER ONLY IN THAT ALPHA. The load-time grid (terrain_shade_build) passes
   lit == shade, the shroud byte standing at 255, which is what the console computes on
   fully visible terrain. terrain_tint_shrouded passes the same shade scaled by the
   corner's shroud fraction, so a covered corner runs this truncating arithmetic on a
   SMALLER light rather than having a finished tint scaled after the fact. */
/* How many channel values exceeded the ROM's 48 ceiling BEFORE clamping, over the
   whole grid. Reset by terrain_shade_build(); reported by cmdump. */
extern long g_tintOver48;

void terrain_tint_calc(int cx, int cz, unsigned lit, unsigned char out[3]);

void terrain_shade_build(void);

float terrain_shade(int cx, int cz);

const unsigned char* terrain_tint(int cx, int cz);

void terrain_tint_shrouded(int cx, int cz, float vis, unsigned char out[3]);

bool terrain_tint_live(void);

/* Ground height for the SHROUD blanket: like terrain_y, but never below the water
   surface (over a holed cell the visible ground IS the water; a blanket following
   the sea FLOOR would z-fight the surface it is supposed to cover). Water-adjacent
   land corners sit above the water level, so max() stays continuous across the
   shoreline. The 0.06 pad clears the fan-vs-quad tessellation mismatch on steep
   cells. */
extern unsigned char g_cellHoles[C3D_MAP_MAX * C3D_MAP_MAX];   /* filled at pack load */
/* Moves whenever any cell's holes flag may have changed: a pack load or free, an editor
   repaint that turns a cell to or from water, a regrown editor grid. A cache derived from
   the holes compares it instead of rescanning every cell each frame (the water field's
   "this map has no water" answer is one). */
extern unsigned g_cellHolesGen;
float shroud_ground_y(float wx, float wz);

template <typename T> bool rd(FILE* f, T& v) { return fread(&v, sizeof(T), 1, f) == 1; }

/* Every short read in load_pack lands here. It used to be a silent `return false`, which
   made a half-written pack (bake.py still running) look identical to a renderer bug. */
static bool pack_short(FILE* f, const char* path)
{
    long at = ftell(f);
    fprintf(stderr, "pack: %s ends early at byte %ld -- truncated, or bake.py is still "
                    "writing it\n", path, at);
    fclose(f);
    return false;
}

void mesh_batch_clear(void);
void mesh_wind_unique_clear();
bool load_pack(const char* path, Pack& p);

void load_debug_pack(const char* packpath);

/* Undo load_pack. One texture per pack texture went up; one comes back down. The
   vectors and maps are ordinary C++ containers, so clearing them is enough, but they
   have to be cleared rather than left: load_pack RESIZES tex/mesh/cell, so a second
   load into a live Pack would overwrite the GLuints and orphan the first mission's
   textures on the card. */
/* Defined beside terrain_remaster_ensure: a Remastered atlas being built ahead of time
   on another thread reads the pack's cartridge atlas, so the pack cannot go first. */
void terrain_remaster_prebuild_stop(void);

void pack_free(Pack& p);

/* Per-triangle texture wrap.

   The RDP stores the S and T wrap mode on the TILE, not on the image, so one texture
   can be sampled clamped by one triangle and repeated by the next. bake.py packs the
   two 2-bit RDP cm fields into PackTri::wrap as cmS | cmT<<2, where bit0 is MIRROR and
   bit1 is CLAMP (clamp wins when both are set). The tree crowns are the case that
   matters: their UV triangle deliberately overhangs the foliage sheet on both sides so
   that the transparent border cuts the silhouette. Repeat instead of clamp wraps the
   opaque middle of the sheet back into the overhang, so the alpha test never fires and
   the crown renders as a hard-edged solid polygon.

   GL_CLAMP_TO_EDGE is GL 1.2 core, not an extension, and is exactly what Glide's
   GR_TEXTURECLAMP_CLAMP does, so this stays portable.

   WIN98/VOODOO2 PORT DEBT, the complete list (audited r030; an earlier note said
   "two places" and undercounted): post-1.1 tokens are used at FOUR paired
   WRAP_S/WRAP_T call sites plus this mapper.
     1. wrap_mode() below: GL_CLAMP_TO_EDGE (1.2) when the RDP cm has CLAMP,
        and GL_MIRRORED_REPEAT (1.4) when it has MIRROR.
     2. cnc_sidebar.h Panel texture upload (GL_CLAMP_TO_EDGE pair).
     3. cnc_sidebar.h DOS-art texture upload (GL_CLAMP_TO_EDGE pair).
     4. cursors.h cursor-frame upload (GL_CLAMP_TO_EDGE pair).
   Port plan: CLAMP_TO_EDGE -> GL_CLAMP (Voodoo2 MiniGL treats GL_CLAMP as
   Glide's edge clamp, so no border bleed is expected there). MIRRORED_REPEAT
   has no 1.1 equivalent: the fallback is baking a pre-mirrored copy of the
   texture at pack time and sampling with GL_REPEAT; a plain GL_REPEAT fallback
   only mis-tiles the few N64 tris whose RDP cm requests mirror. Do not add any
   further post-1.1 tokens. */
#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE 0x812F
#endif
#ifndef GL_MIRRORED_REPEAT
#define GL_MIRRORED_REPEAT 0x8370
#endif

static GLint wrap_mode(unsigned char cm)
{
    if (cm & 2) return GL_CLAMP_TO_EDGE;
    if (cm & 1) return GL_MIRRORED_REPEAT;
    return GL_REPEAT;
}

static void set_wrap(unsigned char wrap)
{
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrap_mode(wrap & 3));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrap_mode((wrap >> 2) & 3));
}

/* ================================================================================== *
 *  Object list from the brain
 * ================================================================================== */

/* K_AIRCRAFT arrived in v0.6.0. Before it, the brain's dump never walked the Aircraft
   heap at all, so no aircraft had ever reached this file and there was nothing to name.
   It sits next to K_UNIT deliberately: an aircraft is a vehicle that happens to be off
   the ground, and every place that treats units as "the mobile things with meshes and a
   facing" wants aircraft too. The ONE thing it does not share is the ground: see
   SimObject::alt. */
/* K_VESSEL is Red Alert's navy (the brain's VESSEL heap); Tiberian Dawn exports none. It
   comes after K_OTHER so every older kind keeps its number in the selection keys. */
enum ObjKind { K_INFANTRY = 0, K_UNIT, K_BUILDING, K_TERRAIN, K_AIRCRAFT, K_OTHER, K_VESSEL };

struct SimObject {
    ObjKind kind;
    char    type[16];
    /* THE BRAIN'S OWN NAME for a type the renderer draws as another. E1TR is the
       minigunner in every rule and in every piece of art but its authored model, so
       `type` reads E1 for every lookup and this keeps E1TR for the one that differs
       (m3inf_find). Empty when the two are the same, which is every other object. */
    char    mtype[16];
    /* -1 = decide from kind/type; a deck rider is forced to its CARRIER's lean so the
       cargo leans with the hull instead of against it. See wobble_of(). */
    int     wobmode;
    char    house[16];
    int     cx, cy;              /* the object's top-left / occupied cell */
    /* THE CELL AN ORDER MUST BE AIMED AT, which for fifteen structure types is NOT cx/cy.
       Coord_Cell(ObjectClass::Target_Coord()): BuildingClass::Target_Coord
       (building.cpp:3439) starts at CenterOffset[Class->Size] and, when that cell is not
       in the type's own Occupy_List, tries S then E then SE in that order and takes the
       first that is. cx/cy is only the top-left cell of the footprint RECTANGLE, and
       bdata.cpp's occupy lists leave that cell EMPTY for ATWR FIX
       HAND OBLI PROC TMPL WEAP and the civilian V01..V04/V20/V24/V25/V37 -- offset 0 is
       simply not in ListHand, List12 and their kin -- so an order aimed there landed on
       bare ground and Best_Object_Action answered MOVE. For everything else the brain
       exports the anchor cell itself, so no kind test is needed on this side.
       Defaults to cx/cy, which is exactly the pre-20-Aug-2026 behaviour, so a brain that
       predates the export degrades rather than aims at cell 0,0. */
    int     tcx, tcy;
    /* TechnoClass::Pip_Count() and Class_Of().Max_Pips(), straight from the brain
       (dllinterface.cpp:8029). maxpips 0 means this type has no storage row at all and
       the strip is SKIPPED rather than drawn empty -- that is what the cartridge does
       (ROM 0x176408) and InfantryTypeClass never overrides Max_Pips, so every rifleman
       would otherwise grow a hollow bar. -1 means a brain older than the export. */
    int     pips, maxpips;
    /* AircraftClass::Altitude, in leptons, straight from the brain. 0 for every other
       heap, so it can be added unconditionally -- which is what the cartridge does: it
       lifts the health bar and the pip row by Altitude*10 for RTTI_AIRCRAFT and by
       nothing for anything else (ROM 0x1727B8 and 0x17645C). */
    int     alt;
    int     roll;                 /* Gun Game roll phase, 1..256 while active */
    /* WHICH SIDE THIS OBJECT FIGHTS FOR, which is not the same question as who owns it.
       house[] is the owning house's INI name, and in a skirmish that is Multi1..Multi6
       rather than GoodGuy or BadGuy, so a side test written against the name answers
       "not GDI" for every object on the field including the local player's own. The
       brain exports HouseClass::ActLike here instead: 0 GDI, 1 Nod, 2 neutral,
       3 special. -1 means terrain, or a brain older than the export, and obj_side()
       falls back to the name in that case. */
    int     act;
    int     str, maxstr;
    /* --- geometry, straight out of the brain (see OpenCNC3D_Print_One in dllinterface.cpp) --- */
    float   wx, wz;              /* where the mesh is actually drawn, in cells */
    float   ex, ez;              /* ground truth: the engine's own footprint centre */
    int     fw, fh;              /* footprint in cells: BuildingTypeClass::Width()/Height() */
    unsigned occ;                /* the box cells it occupies, a bit each row by row (0: all) */
    int     face;                /* PrimaryFacing, 0..255, 0 = north, cw. -1 = not a techno */
    /* TurretClass::SecondaryFacing, same units. -1 only for a non-techno; the brain never
       writes -1 for a unit, which the old comment here claimed. For a unit whose type is
       NOT IsTurretEquipped the engine writes this field exactly once, at Unlimbo, and
       never again -- so on a harvester, an MCV, an APC or a transport it is the spawn
       heading forever and means nothing. Only turret_delta may read it, for a mesh that
       carries a real turret part, and launcher_follows_turret, for the two rocket
       launcher stems that are turret equipped without one. See draw_facing. */
    int     tface;
    int     id;                  /* slot in the object's own heap: stable for its lifetime */
    int     lx, ly;              /* exact position in leptons, 256 per cell */
    char    mission[24];         /* Guard / Move / Hunt / Area Guard / Sticky / ... */
    /* Infantry death presentation. A dying man is NOT deleted at the moment of death:
       the engine assigns a death Do (DO_GUN_DEATH...) and keeps him in the heap until
       its last stage (infantry.cpp Doing_AI). doing/dostage are that Do and its stage;
       dying is the brain's own pre-digested "this Do is a death" flag. */
    int     doing, dostage, dying;
    /* RED ALERT: a techno's ammunition (TechnoClass::Ammo, -1 for no limit), as its brain
       exports it: the V2 Rocket's rocket, 1 on the rail and 0 from the launch until it has
       reloaded. -1 from any other brain. */
    int     ammo;
    /* RED ALERT: the owner's side colour as a row of its disc's PALETTE.CPS (0 gold,
       1 light blue, 2 red, 3 green, 4 orange, 5 grey, 6 blue, 7 brown), as its brain
       exports it; -1 from any other brain and for anything that is not a techno. */
    int     remap;
    /* Building construction presentation. For a BUILDING, doing is its BState and
       dostage its Fetch_Stage(); makecnt is the engine's Anims[CONSTRUCTION].Count
       (the MAKE.SHP frame count as the ENGINE loaded it), -1 for everything else. */
    int     makecnt;
    /* DoorClass::Door_Stage() for a BUILDING, -1 otherwise. Only the war factory uses it:
       Mission_Unload opens the door with Open_Door(2, 11), so Stages == 10 and this runs
       0..9 out and 9..0 back. The cartridge's own war-factory arm is door * (59/9). */
    int     doorstage;
    /* MissionClass::Status for a BUILDING, -1 otherwise. The SAM site's draw arm branches
       on it: 2, 3 and 6 mean the launcher is up and tracking, anything else means it is
       rising or lowering. */
    int     status;
    /* THE FOUR CONDITIONS A HARVESTER'S ARMS ARE GATED ON, straight from the brain, which
       reads them off the engine members the 1995 draw tests at unit.cpp:2126 and the
       cartridge's own vehicle arm tests at RAM 0x800140C0: DriveClass::IsHarvesting,
       PrimaryFacing.Is_Rotating(), NavCom != TARGET_NONE and FootClass::IsDriving.
       navset is NOT nav >= 0: nav is filtered through Target_Legal, which also answers
       false for a target whose object has died, and the engine's test is the raw !NavCom.
       All four default to 0, and harv = 0 closes the gate -- so a brain that predates the
       export holds every vehicle at frame 0, exactly as before they existed. */
    int     harv, rotating, navset, driving;
    /* ObjectTypeClass::Dimensions' WIDTH in DOS pixels, straight from the brain. The
       console's health bar is sized from exactly this: its producer at RAM 0x801D0854
       calls the same virtual and makes the bar (w << 8) / 24 leptons long, i.e. w/24 of
       a cell. Not derivable on our side, because for units it comes from the SHP art at
       runtime. 0 when the brain predates the export, which draw_health_bars treats as
       "no bar" rather than guessing a length. */
    int     dimw;
    /* Limbo presentation. IsInLimbo means the ENGINE has taken this object off the map:
       ObjectClass::Limbo (object.cpp:1141) does Unselect_All_Players, Mark(MARK_UP),
       Map.Remove(this, In_Which_Layer()), Logic.Delete and Hidden(). It does NOT touch
       Coord, so a passenger that was never Unlimbo'd at all (reinforcement cargo, which
       reinf.cpp:232 only Attaches) still carries the 0xFFFFFFFF the ObjectClass
       constructor left there -- cell 127,127 with lx=ly=65535. The 1995 game draws
       nothing for a limboed object and neither may we: see visible(). The dump has
       always carried limbo=; nothing ever read it. */
    int     limbo;
    /* blush is TechnoClass::IsBlushing as the brain drew it this tick; flash is the
       FlasherClass::FlashCount behind it (7 down to 0, blushing on the odd values). Zero
       for anything that is not a techno, and zero for a brain that predates the export --
       so an old brain simply never flashes, which is exactly the old behaviour. */
    int     blush, flash;
    int     flashme;             /* 1: the blush is this player's to see; -1: brain predates it */
    /* CLOAK. cloak is TechnoClass::Cloak as the brain drew it this tick: 0 UNCLOAKED,
       1 CLOAKING, 2 CLOAKED, 3 UNCLOAKING. cstage is the cloaking device's own stage,
       which the engine's visual ladder reads against MAX_UNCLOAK_STAGE == 38 and the
       cartridge clamps to the same 38. Both default to 0, which reads as UNCLOAKED, so
       a brain that predates the export draws exactly what it drew before. */
    int     cloak, cstage;
    /* REPAIR FEEDBACK. repairing is BuildingClass::IsRepairing and wrench is
       IsWrenchVisible, the blink the ENGINE drives at one flip per fifteen engine frames.
       Both are needed: the engine clears IsRepairing by itself at full health or when the
       money runs out and leaves IsWrenchVisible wherever the last flip put it, so the
       blink bit alone says nothing. Zero for anything that is not a building and for a
       brain that predates the export, which reads as "not repairing" -- exactly what this
       renderer drew before the fields existed. */
    int     repairing, wrench, poweroff;
    /* PRIMARY FACTORY. BuildingClass::IsLeader as the brain drew it this tick: the flag
       Toggle_Primary moves and Fetch_Factory prefers, so it names the building the next
       unit of that kind walks out of. At most one building per house per factory kind can
       carry it. Zero for anything that is not a building and for a brain that predates the
       export, which reads as "no factory is primary" -- exactly what this renderer drew
       before the field existed. */
    int     primary;
    /* CAN THE PLAYER SELL THIS UNIT BACK, as the brain's FootClass::Can_Demolish answered
       this tick: a vehicle (or, in Tiberian Dawn, an aircraft) standing on a Repair Bay or a
       Service Depot it is in radio contact with. Ownership is not in it; is_players() is.
       Zero for everything else and for a brain that predates the field, which reads as
       "not sellable", the behaviour before it existed. */
    int     sellu;
    /* Extra height above the terrain, in cells. Non-zero only for a RIDER (a copy of a
       limboed passenger repositioned onto its transport's deck). */
    float   ylift;
    /* THE DECK A PARKED AIRCRAFT IS STANDING ON, in cells above the terrain, and zero for
       everything else. Separate from ylift above rather than folded into it because the
       two are consumed in different places: ylift is added by the billboard and overlay
       anchors, while this one is folded into alt_lift so the hull, the transport door,
       the health bar, the pip row and the shatter all take one height. Adding it to
       ylift would double-count it on the bar and the pips, which add both. */
    float   deck;
    /* THE STEP IT IS PARKED AGAINST, in cells, and zero for everything that is not an
       aircraft standing on open ground. A mesh is drawn from ONE terrain sample taken
       under its own anchor, so on a slope the end that points uphill is drawn under the
       surface; this is how far the whole craft has to rise for none of it to be. It sits
       beside the deck rather than inside it because the two answer different questions,
       and the two can never both be set: a craft with a plate under it is standing on a
       building and the resolver skips it. Resolved once per dump by
       aircraft_stand_resolve and consumed in exactly one place, alt_lift. */
    float   stand;
    /* A DECK RIDER'S LINK TO WHAT IT IS RIDING, so movement smoothing can carry the cargo
       with the hull instead of towing it a tick behind. Set only on the drawable COPY the
       rider build produces; -1 on everything else, and set to -1 explicitly at parse
       time because SimObject is a POD that nothing zeroes. The slot offset is STORED
       rather than re-derived, because o.wx is rewritten every frame from now on. */
    int     rideKey;
    float   rideDX, rideDZ;
    /* WHERE IT HAS BEEN TOLD TO GO, AND WHAT IT HAS BEEN TOLD TO SHOOT. Raw engine
       CELLs, -1 for neither. nav is As_Cell(FootClass::NavCom) and tar is
       As_Cell(TechnoClass::TarCom), both guarded by Target_Legal on the brain's side, so
       -1 genuinely means "no destination" and "no target" rather than cell zero.
       The brain has printed the pair on every OBJ| line since the dump was written and
       nothing on this side had ever read them. The order queue needs both, because
       nav < 0 && tar < 0 is the only honest reading of "this unit has finished what it
       was last told to do". Default -1, which reads as idle. */
    int     nav, tar;
    /* WHICH CONTROL GROUP IT IS IN: FootClass::Group, 0..9 for a member, -1 for none,
       for a building or terrain object, and for a brain that predates the export. The
       unit card counts the groups off this field rather than keeping its own list, so
       a unit that dies or is reassigned leaves the count changed by itself. */
    int     group;
    /* GUN GAME ABILITY FLAGS (GAF_*) as this viewer may know them, asked of the engine
       once per dump by ga_refresh_flags. Zero outside a Gun Game, and zero by default for
       every copy built anywhere else, which is why it alone carries an initialiser. */
    unsigned gaf = 0;
    /* HIDDEN FROM THIS VIEWER by a Gun Game ability: another player's stealthed combatant,
       or a unit in smoke this viewer's combatant is not in. The engine's object dump still
       carries it, so everything that could give it away asks this (ga_refresh_flags). */
    bool gahide = false;
    /* WHAT A SPY SHOWS, from the Red Alert brain (dllinterface.cpp, the OBJ line's spy
       fields), all drawn over a SELECTED building only (spyinfo_mod.h). fake is
       BuildingTypeClass::IsFake; spied is "a spy of this player's house has entered it";
       spyprod the IniName of what a spied factory is building ("" for nothing); spymoney
       the owner's credits over a spied refinery or silo (-1 none); powpip the colour of
       the five power pips over an allied or spied enemy power plant (0 green, 1 gold,
       2 red, -1 none). Defaults read as "nothing to show", which is also what a brain
       without the fields, and Tiberian Dawn's, sends. */
    int  fake = 0, spied = 0, spymoney = -1, powpip = -1;
    char spyprod[16] = "";
};

int obj_side(const SimObject& o);

/* The cartridge carries exactly two house texture sets, so this is a yes/no question and
   everything that is not GDI takes the other one. That is the console's own arrangement:
   Nod and neutral share a table there too. */
static int obj_is_gdi(const SimObject& o)
{
    return obj_side(o) == 0 ? 1 : 0;
}

extern std::vector<SimObject> g_objects;
extern unsigned long long g_liveryObjectRevision;
extern unsigned g_drawFrameSerial;

/* RALLY, the race mode (rally_mod.h, included beside draw_frame). Every vehicle draw path
   compiled above that file asks it for a racer's heading, lift and lean through these
   hooks, and outside a Rally match each one answers at its first test of g_rlyDraw. */
#include "rally_abi.h"             /* the race's contract, for the hooks and the match setup */
extern int g_rlyDraw;          /* racers the race placed this frame */
extern int g_rlyGfxBefore;    /* the graphics mode a Rally match replaced, -1 none */
static bool rly_heading(const SimObject& o, bool secondary, float* out);
static bool rly_lift(const SimObject& o, float* out);
bool rly_tilt(float cx, float cz, float* ax, float* az);
static bool rly_lift_world(const SimObject& o, float* dx, float* dy, float* dz);
bool rly_draw_at(float cx, float cz, float* lift, float* ground);
static bool rly_defer_opaque(const SimObject& o);
void rly_after_refresh(void);
static void rly_after_advance(void);
static void rly_on_drain(int frame_delay);
bool rly_cursor(int fbw, int fbh);
bool rly_draw_pointer(int fbw, int fbh, bool dialogOpen);
bool rly_key(SDL_Keycode sym);
/* Whether a mission is armed as a race, and the race's hash for the desync alarm. */
/* The game speed a Rally was armed at, -1 outside one: every speed and timer of the race
   is worked out from that tick rate, so the match keeps it (game_speed_setting). */
extern int g_rlySpeed;
bool rly_will_race(const GameOpts* o, bool say);
bool rly_scen_is_course(const GameOpts* o);
static bool rly_net_hash(unsigned* out);

/* Enhanced scripting's per-frame service. Defined after edit_mod.h, because it reads the
   editor's world adapters; declared here because refresh_objects calls it. */
void enh_service(int frame);
/* THE ORDER QUEUE'S PER-TICK SERVICE, on the same once-per-engine-frame heartbeat and
   forward-declared here for the same reason: it lives beside the order path far below
   and refresh_objects is what drives it. */
void amq_service(int frame);
/* The live script feed, on the same heartbeat and for the same reason. Its two switches
   live up here because the editor arms them when it hands the mission over to play, and
   the editor is compiled before the feed itself. */
extern bool g_feedOn;      /* armed by playing out of the editor */
extern bool g_feedShow;
void feed_service(int frame);
static void chat_expire(int frame);   /* the player's pane ages on the same tick */
void say_cannot_deploy(void);  /* and a refused deploy is said in it */
void feed_reset(void);

/* THE CARTRIDGE'S PER-BUILDING PARTICLE EMITTERS, on the same once-per-engine-tick
   heartbeat as efx_step and forward-declared here for the same reason feed_service is:
   the tick edge lives in refresh_objects, and the table it reads lives beside the rest
   of the damage record far below. See DMG_EMIT. */
void dmg_emit_step(int frame);
void harvestfx_step(int frame);

/* THE TRACE. Which rules fired, and when. Filled by trace_run and kept across the reboot
   that a trace from inside the editor performs, so the editor can annotate its cards
   with the answer. Declared here because the editor draws from it and runs it, and both
   of those live in files included further down. */
extern std::map<std::string, int> g_traceFired;   /* rule name -> tick, or absent      */
/* Enhanced results live in their own map rather than sharing the native one. Not because
   the names would collide -- they would not, in practice -- but because coming back to
   the editor re-reads the mission, which CLEARS every rule's firedAt. Without this the
   Enhanced cards would read NEVER FIRED after every trace, which is the exact lie the
   badge exists to prevent. */
extern std::map<std::string, int> g_traceEnhFired;
extern int g_traceRan;                        /* ticks of the last trace, 0 = none */
int trace_run(const GameOpts* o, int ticks);

/* One drawable passenger riding a transport's deck, rebuilt from the brain's CARGO|
   lines on every dump. A rider is a COPY of the passenger's SimObject with wx/wz moved
   onto the deck, ylift set to the deck height, and cx/cy/ex/ez borrowed from the
   TRANSPORT so visible()'s shroud and map-rect tests ask about the transport's cell --
   which is the honest question: if you can see the hovercraft you can see its load.

   Riders live here and NEVER in g_objects, so picking, band select, the radar, health
   bars and the selection brackets cannot reach them. A unit in limbo stays unselectable
   by construction rather than by a guard somebody has to remember to add. */
extern std::vector<SimObject> g_riders;

/* The rider gate's own control, exactly as g_wallsDraw is the wall gate's: G21 proves
   the deck pass puts PIXELS on the glass by shooting the identical frame twice and
   diffing. It suppresses only the DRAW -- the deck is still resolved and cargodump
   still reports it. */
extern bool g_ridersDraw;
/* infdraw 0|1: the infantry billboards, drawn or not, in both the sun caster pass and
   the scene. A gate's control leg: a shot with the men and one without, at the same
   tick, differ in exactly the men's pixels, which is how a card's silhouette is
   measured without a colour rule that has to know a flamethrower from his flame. */
extern bool g_infantryDraw;

/* The raw link, parsed before the objects it names are necessarily all in hand (the
   passenger's own OBJ| line may follow the transport's). Resolved after the dump. */
/* tkind is which HEAP the transport's own id indexes. It arrived with aircraft
   transports in v0.6.1 and it is not cosmetic: heap ids are per-heap, so Aircraft 3 and
   Unit 3 are both "3". Without this field an aircraft transport's cargo would be looked
   up in the unit map and could land on a completely unrelated vehicle that happened to
   share the number. Defaults to K_UNIT, which is what every line meant before aircraft
   could carry anything. */
struct CargoLink { int tid; char ttype[16]; int slot; ObjKind kind; int id; ObjKind tkind; };
extern std::vector<CargoLink> g_cargoLinks;

/* Tiberium cells, straight from the engine's cell table (TIB| dump lines): the cell,
   which of the twelve patch types sits there, and OverlayData (the growth stage the
   DOS draw uses as its frame). Refreshed with every object dump. */
struct TibCell { short x, y; unsigned char kind, stage; };
extern std::vector<TibCell> g_tib;
void foliage3d_crush_note(void);   /* foliage3d_mod.h, called once per engine tick */
static void foliage3d_building_placed(float cx, float cz, int fw, int fh);

/* Crate cells (CRATE| dump lines). The same per-cell shape as the tiberium above and for
   the same reason: a crate is a terrain OVERLAY, so it is in none of the heaps the OBJ|
   lines walk. steel picks the sprite -- and in single player a steel crate is Nod's, it
   gives a nuclear missile piece, which is why the two are told apart rather than drawn
   alike. Cleared and refilled every dump, like g_tib. */
struct CrateCell { short x, y; unsigned char steel; };
extern std::vector<CrateCell> g_crates;

/* Field cells (FIELD| dump lines): the civilian haystacks and fields V12..V18 placed as
   OVERLAYS rather than as structures. A cell decoration like the crates above, in none
   of the heaps the OBJ| lines walk. kind is Overlay - OVERLAY_V12, 0..6. Cleared and
   refilled every dump, like g_crates. */
struct FieldCell { short x, y; unsigned char kind; };
extern std::vector<FieldCell> g_fields;

/* Smudge cells (SMUDGE| dump lines): the scorch marks, craters and building aprons.
   Per-CELL state like the tiberium above and the walls below, and for the same reason:
   CellClass carries Smudge and SmudgeData, so they are in none of the heaps
   OpenCNC3D_Dump_Objects walks. `data` is the console's frame number verbatim. */
struct SmudgeCell { short x, y; unsigned char type, data; };
extern std::vector<SmudgeCell> g_smudges;

/* Wall cells, straight from the engine's cell table (WALL| dump lines). Walls are
   terrain OVERLAY in the engine (CellClass::Overlay + OverlayData), not techno
   objects, so they live in none of the heaps OpenCNC3D_Dump_Objects walks and this line
   is the only way they reach the renderer -- exactly the shape of the gap tiberium
   had before TIB| landed.

     WALL|x|y|NAME|kind|icon|dmg

   kind: SBAG=0 CYCL=1 BRIK=2 BARB=3 WOOD=4 (the five wall overlays are contiguous,
   defines.h:929-933). icon is the engine's OWN 4-bit connectivity nibble, computed by
   CellClass::Wall_Update (cell.cpp:1406-1436) over _offsets = {N,E,S,W} with
   `icon |= 1 << i` when the ADJACENT cell carries the SAME overlay:
       bit0 = north, bit1 = east, bit2 = south, bit3 = west.
   dmg is the damage stage, OverlayData >> 4 (Reduce_Wall adds 16 per level,
   cell.cpp:1562). Refreshed with every dump -- the list MUST be cleared each time or
   every wall draws once per dump. */
struct WallCell { short x, y; unsigned char kind, icon, dmg; char owner[16]; };
extern std::vector<WallCell> g_walls;

/* Connectivity -> which of the cartridge's FOUR wall meshes, and how far to turn it.
   The cart authors each wall type as a rotatable four-set (measured off the ROM
   geometry, tools/romdump/wall_models_notes.md):
       base+0  straight, running EAST-WEST
       base+1  L joining EAST and SOUTH
       base+2  T joining WEST, EAST and SOUTH (i.e. missing NORTH)
       base+3  cross
   `face` is in the engine's own DirType units and goes through draw_mesh's facing_rot,
   which turns the model clockwise by face (N->E->S->W for every +64). So the rotation
   just spins the authored arm set onto the arms this cell actually has.

   Isolated cells and single stubs have no mesh of their own on the cartridge, so they
   take the STRAIGHT piece aligned to the one arm they do have -- which is what the DOS
   16-frame art does too. (icon 0/1/2/4/8 are the five such cases; none occurs in any
   shipped mission, so this row of the table is unexercised by real content.) */
struct WallVariant { unsigned char variant, face; };
extern const WallVariant WALL_VARIANT[16];

/* The chain-link and wooden-fence SHADOWS are not a rotatable four-set: the cartridge
   ships ELEVEN unrotated pieces, which is exactly the number of distinct orientations
   (2 straights + 4 Ls + 4 Ts + 1 cross). The order was recovered by undoing the shear
   (the shadow is the fence displaced toward the north-east by its own height) on every
   bounding box, and the CYCL set (165-175) and the WOOD set (192-202) fit the same
   order independently -- the two agreeing piece for piece is the check:
       +0 {W,E}  +1 {N,S}  +2 {W,N}  +3 {N,E}  +4 {E,S}  +5 {S,W}
       +6 {W,E,S}  +7 {N,S,W}  +8 {W,E,N}  +9 {N,S,E}  +10 cross
   Drawn UNROTATED (face -1). */
static const unsigned char WALL_SHADOW11[16] = {
    /*  0 */ 0, /*  1 N */ 1, /*  2 E */ 0, /*  3 N|E */ 3,
    /*  4 S */ 1, /*  5 N|S */ 1, /*  6 E|S */ 4, /*  7 N|E|S */ 9,
    /*  8 W */ 0, /*  9 N|W */ 2, /* 10 E|W */ 0, /* 11 N|E|W */ 8,
    /* 12 S|W */ 5, /* 13 N|S|W */ 7, /* 14 E|S|W */ 6, /* 15 all */ 10
};

/* Forward: the camera lives further down; the dump parser sets it once from the
   scenario's VIEW| start cell. (g_mapX and friends moved up beside the PK9 base.) */
extern float g_camX, g_camZ;
extern bool g_dos2dRa;
extern bool g_viewApplied;   /* the scenario's VIEW| start cell, one-shot */
extern FILE* g_capture;
extern int g_engineFrame;   /* the brain's own Frame counter, from OBJDUMP-END */
extern int g_uitest;         /* --uitest: prove the panel's controls are hittable */
extern int g_sizeGiven;      /* --w/--h were passed, so do not pick a default */
extern int g_undotest;       /* --undotest: prove undo restores the document  */
extern int g_painttest;      /* --painttest: prove terrain paint reaches both */
extern int g_elevtest;       /* --elevtest: the tier model against the cartridge */
extern int g_scripttest;     /* --scripttest: the mission's script round-trips  */
extern int g_traceTicks;     /* --trace N: report which rules fired, and when  */
extern int g_editModeArg;   /* --editmode: open in this mode              */
extern int   g_camFreeOn;
extern float g_camFreeYaw, g_camFreePitch, g_camFreeY;

/* ---------------------------------------------------------------------------------- *
 *  THE SUB-TICK FRACTION, and why every animation in the program used to stair-step.
 *
 *  The brain ticks at 15 Hz and the window presents at the display's rate, 60 Hz on this
 *  machine. Every animation clock in this renderer was an INTEGER expression over
 *  g_engineFrame, so a model's pose advanced four times more slowly than the picture it
 *  was drawn into, and each pose was held for four presented frames. the project owner, 20 Aug 2026:
 *  "animations of vehicles and structures seem to run at a very slow framerate, compared
 *  to the game framerate". That is exactly what it is, and it is arithmetic rather than
 *  a missing feature.
 *
 *  The BLENDING was already built. draw_mesh has resolved every animated mesh to two
 *  baked keyframes and lerped between them with a mix factor since PKB landed. What it
 *  never received was a fractional frame: every driver handed it a whole number, so the
 *  mix was always exactly 0 and the lerp always returned the first of the two poses.
 *  This is the missing quarter of that mechanism, not a new one.
 *
 *  0.0 immediately after a tick, approaching 1.0 just before the next. Written in ONE
 *  place, the interactive loop, immediately before draw_frame.
 *
 *  DETERMINISM. It stays 0 everywhere else, and that is load-bearing rather than tidy:
 *  --shot and --script never run the pacing loop, so a screenshot is taken at exactly
 *  the pose the old integer clock would have produced and every pixel gate keeps
 *  measuring what it measured before. G4 (two --shot runs byte-identical) and G36c (five
 *  runs, one digest) are the two that would object if this ever leaked into that path.
 * ---------------------------------------------------------------------------------- */
extern float g_tickAlpha;

/* ---------------------------------------------------------------------------------- *
 *  MOVEMENT SMOOTHING. Reported: "Vehicles visually moving cell by cell ... the
 *  movement of this needs to be interpolated, so its smooth."
 *
 *  The same disease as the animation staircase, in a different organ. The brain reports
 *  where a unit IS once per 15 Hz tick, refresh_objects assigned that straight to the
 *  drawn position, and the picture is presented at 60 Hz. So a unit sat still for four
 *  frames and jumped. This draws it BETWEEN its last two reported positions instead.
 *
 *  WHAT IT IS NOT. It adds no acceleration and no deceleration, and that was checked
 *  before a line was written rather than assumed: FootClass::Set_Speed (foot.cpp:272) is
 *  two lines with no ramp, and DriveClass::Start_Of_Move sets the throttle once, with
 *  Westwood's own comment on the call reading "// Full speed." A tank is at full speed on
 *  tick one and stops dead. Easing would be OUR invention and a deviation from the DOS
 *  original and the cartridge alike, so it is a separate decision, and the project owner's to take.
 *  Registered in known-gap notes with the evidence, including the deceleration Westwood
 *  wrote in Start_Of_Move and never wired up.
 *
 *  TRUTH IS UNTOUCHED. o.ex/o.ez stays the engine's own footprint centre and is what
 *  picking, ordering, the vanish sweep and the placement diagnostic read.
 *  object_screen_poly was moved onto it FIRST, as its own step, precisely so that this
 *  change could not quietly alter what a click selects: a player clicking a smoothed
 *  silhouette would select by one truth and order by another, and the disagreement would
 *  be worst on a fast unit under fire. o.wx/o.wz now means what its comment always
 *  claimed, which is where the mesh is actually drawn.
 *
 *  DETERMINISM, the same contract as g_tickAlpha above. g_smoothMove is 0 unless the
 *  interactive loop turns it on, so --shot and --script draw at o.ex/o.ez exactly as
 *  before and every pixel gate keeps measuring what it always measured. The `smoothmove`
 *  script verb is how a gate reaches the smoothed states deliberately.
 * ---------------------------------------------------------------------------------- */
extern int  g_smoothMove;        /* off unless the live loop says otherwise */
extern bool g_smoothMoveOpt;  /* --nosmoothmove is the A/B */

/* FOUR tick samples, newest at [3], and the reason it is four rather than two.
   Interpolating between the last TWO reported positions removes the 15 Hz stepping and
   leaves a PULSE, which the project owner reported the moment he saw it: "still has these small pulses
   as they move between cells". That pulse is the engine's, not ours. DriveClass spends
   movement in whole SCREEN PIXELS per tick and banks the remainder in SpeedAccum
   (drive.cpp:638-642, PIXEL_LEPTON_W = 10 leptons), so a unit at MPH_MEDIUM's 18
   leptons/tick alternates 20-lepton and 10-lepton steps for ever. A straight lerp between
   consecutive samples reproduces that alternation exactly, as a visible throb.

   A 3-tap binomial filter, s_i = (p_{i-1} + 2*p_i + p_{i+1}) / 4, cancels an alternating
   error EXACTLY. Worked through on the real pattern: raw steps 10,20,10,20 become a
   constant 15, which is the true average speed. Two smoothed endpoints need three samples
   each and they overlap by two, hence four.

   The cost is latency: the drawn position now sits about 1.5 ticks (100 ms) behind the
   simulation rather than up to 1. Clicks are unaffected -- they resolve against o.ex/o.ez,
   which is untouched -- so this is a visual trail only.

   ONE HONEST SIDE EFFECT, named rather than sold as a feature. A low-pass rounds the
   corners off sharp starts and stops, so a unit now eases very slightly into and out of
   motion over about two ticks. That is a CONSEQUENCE of filtering, not the acceleration
   curve the project owner asked about and has not yet decided on: no easing function was added, and
   the average speed is unchanged. If he wants it gone, the filter is the thing to shorten,
   not a curve to remove. */
#define SMOOTH_MAX 9            /* ring depth: SMOOTH_TAPS + 1, at the largest tap count */
extern int g_smoothTaps;    /* --movesmooth N; 1 disables the filter, 0 disables all */
/* How far an object may move in one tick and still be the same journey. Beyond this the
   history is thrown away and the object is drawn at engine truth; see the recorder. */
static const float SMOOTH_JUMP_CELLS = 1.0f;

#include "heading_smooth.h"
struct SmoothPos {
    float x[SMOOTH_MAX], z[SMOOTH_MAX]; int n; int frame;
    int face, prevFace, tface, prevTface;
    char type[32], house[32];
};
extern std::map<int, SmoothPos> g_smoothPos;

/* RUNNING TRACK. A vehicle whose model carries track faces scrolls them under itself as
   it drives. The pack marks those triangles in the top nibble of the per-triangle wrap
   byte, which the RDP's own clamp/mirror fields never used: 0 is not track, 1 is a strip
   scrolled continuously, and 2..15 step a flipbook of that many frames stacked down the
   image. The scroll is a texture-coordinate offset and nothing else, so it costs the
   fixed-function pipeline nothing and needs no shader.

   The phase is DISTANCE TRAVELLED, not wall clock, so a stationary tank's track is still
   and two vehicles at different speeds do not run in step. It is accumulated in the
   per-tick object parse rather than in the draw, for the same reason the dead-building
   clock is: a draw does not happen on every tick under a script, and a phase that
   advanced per drawn frame would make two --shot runs of the same script disagree. */
struct TreadPhase { float x, z, phase; };
extern std::map<int, TreadPhase> g_treadPhase;
extern float g_treadNow;      /* the object being drawn, in strip repeats */
extern int   g_treadTest;       /* --treadtest N: force phase N/16, for a still */

/* Model units the strip repeats over, matching the importer's own default pitch. One
   map cell is 1024 units, so this is a little under a sixth of a cell per repeat. */
static const float TREAD_PITCH = 160.0f;

void tread_advance(int id, float wx, float wz);

static float tread_phase_of(int id)
{
    if (g_treadTest >= 0) return (float)g_treadTest / 16.0f;
    std::map<int, TreadPhase>::const_iterator it = g_treadPhase.find(id);
    return (it == g_treadPhase.end()) ? 0.0f : it->second.phase;
}

void smooth_at(const SmoothPos& s, float a, float* ox, float* oz);

/* Heap ids are per-KIND, so a unit and a building can share one. */
static int smooth_key(const SimObject& o) { return (int)o.kind * 1000000 + o.id; }

float smooth_heading_of(const SimObject& o, bool secondary);

/* ---------------------------------------------------------------------------------- *
 *  THE ENGINE'S STAGE COUNTER, SMOOTHED. Reported: "do the same interpolation
 *  for Structure animations (When being build, action is happening (like Construction Yard
 *  crane is moving around or the Harvester is emptying itself into the refinery), and Idle
 *  animations)."
 *
 *  Most of that was already done and this is the residue, which known-gap notes named at
 *  the time: the CY crane and every idle loop run off structure_anim_frame and mesh_anim_t,
 *  which took the sub-tick clock in the earlier pass. Measured on a real buildup, the
 *  yard's clip advances a smooth 0.667 frames per tick while its STAGE steps only every
 *  third one. What still stepped is everything driven from `dostage` directly: the
 *  refinery's harvester-unload rig and the MCV deploy rig.
 *
 *  A COUNTER IS NOT A POSITION, so this is not the box filter the movement uses. dostage
 *  holds still for several ticks and then increments, so there is nothing to average: a
 *  lerp between consecutive samples gives two ticks of nothing and then a jump, which is
 *  the stepping it was meant to remove. What works is measuring the RATE -- how many ticks
 *  the counter held last time -- and running a straight ramp across it:
 *
 *      value = stage + min(1, (ticksHeld + alpha) / rate)
 *
 *  At rate 3 that is S, S+1/3, S+2/3, S+1 exactly, continuous across the change because
 *  the ramp has already arrived at S+1 when the counter reports it. The min() is what
 *  stops it running AHEAD of the engine when a rate shortens: it may pause, it may never
 *  predict.
 *
 *  It SNAPS rather than ramps whenever the assumption fails -- the counter went backwards
 *  or wrapped, the building changed BState, the record has a gap. Ramping across a wrap
 *  would play the whole animation backwards at speed.
 * ---------------------------------------------------------------------------------- */
struct StageSmooth { int stage, held, rate, frame, state; };
extern std::map<int, StageSmooth> g_stageSmooth;

void stage_record(const SimObject& o);

float stage_smooth(const SimObject& o);

bool smooth_kind(const SimObject& o);

/* The animation clock, in engine ticks, fractional between them. */
static float engine_time(void)
{
    return (float)g_engineFrame + g_tickAlpha;
}

/* THE WIND'S CLOCK, in seconds of the world's own time at whatever rate the match runs.
   engine_time() / 15 is "simulated seconds" only at 15 ticks a second; Normal runs 18 and
   Fastest 36, and a tree swaying on ticks / 15 whips about 1.2 to 2.4 times its tuned
   rate as the slider goes up. Wind is weather, not the game's clock, so it advances by
   one tick's length at the CURRENT rate on each new engine frame (wind_tick below). It is
   still a pure function of the frames a script played, so two runs agree. */
static float  m3inf_tick_hz(void);
extern double g_windSec;
extern int    g_windFrame;
static void wind_tick(int frameno)
{
    const double hz = (double)m3inf_tick_hz();
    const int d = frameno - g_windFrame;
    if (g_windFrame < 0 || d <= 0 || d > 90) g_windSec = (double)frameno / hz;   /* a load or a jump */
    else g_windSec += (double)d / hz;
    g_windFrame = frameno;
}
static double wind_seconds(void)
{
    return g_windSec + (double)g_tickAlpha / (double)m3inf_tick_hz();
}

/* ---------------------------------------------------------------------------------- *
 *  Infantry animation state
 *
 *  The brain has no animation clock: the dump reports where a man IS, not which leg is
 *  forward. Two decisions, both taken from the engine rather than invented:
 *
 *  WHETHER he is walking: whether his lepton position actually changed since the last
 *  engine tick. Mission alone will not do -- a Hunt or Move unit that is blocked, or
 *  that has arrived, is standing still and must not moonwalk. Position is the fact.
 *
 *  HOW FAST the legs go: the original advances the walk one stage every
 *  MasterDoControls[DO_WALK].Rate == 2 game frames (infantry.cpp), so at the engine's
 *  15 Hz a 6-stage cycle takes 0.8 s. We use the same rate, gated on actually moving.
 *
 *  Keyed on the heap id the dump now prints (Infantry.ID), which is stable for the
 *  object's lifetime, unlike its position in the active list.
 * ---------------------------------------------------------------------------------- */
static const float WALK_TICKS_PER_STAGE = 2.0f;  /* MasterDoControls[DO_WALK].Rate */
static const int   WALK_COAST_TICKS = 2;         /* keep RUN this long after last motion */

struct AnimState {
    int   lx, ly;        /* lepton position at the last engine tick we saw */
    float phase;         /* walk cycle position, in strip stages */
    int   still;         /* engine ticks since it last moved */
    bool  seen;
    /* GROUND COVERED, in cells, and the last tick's share of it. A skinned model's gait
       is advanced by distance rather than by time, so its feet travel exactly as far as
       the man does whatever speed the engine gives him (m3inf_draw). */
    float dist;
    float step;
    /* THE GAIT (m3inf_gait): his speed in cells a tick, smoothed over a few ticks because
       an engine walk is uneven, and how far through his stride he is, in loops. One phase
       for the walk, the trot and the run he is blended from, so their feet land together
       whatever the mix; the previous tick's phase is kept for the frames between. */
    float spd, gph, gphPrev;
    /* THE 3D SOLDIER'S OWN BODY: a heading in degrees (compass, 0 north, clockwise, the
       engine's own sense) that turns at a fixed rate toward where he is going or what he
       is shooting at, and the weights of his idle, run and shoot clips, which move toward
       the one he should be playing over a few ticks. Both are stepped once per engine
       tick (m3inf_tick) and the previous tick's values are kept, so a live frame between
       ticks draws an interpolation and a --shot frame draws the tick itself. */
    float yaw, yawPrev;
    float w[11], wPrev[11];        /* per M3INF_ slot; the first three are the originals */
    /* WHICH STATE HE IS IN AND SINCE WHEN. `slot` is the M3INF_ state his weights move
       toward and `since` the engine frame it became so: a clip that plays once (lying
       down, getting up, a fidget, a death) is timed from there. `hold` keeps a once-clip
       the target until that engine frame even if the engine has moved on, so a fidget or
       a lie-down is seen to its end rather than cut off. `variant` picks between the
       fidgets or the deaths a model carries; `idleSince` times the fidget a man standing
       about plays on his own. All engine frames, so every run draws the same. */
    int   slot, since, hold, variant, idleSince, fidgets;
    /* A STATE BEING LEFT KEEPS PLAYING while it fades out: the engine frame it began and
       the variant it was showing, per slot, so a fidget or a salute cut off part way
       carries on from where it was instead of jumping to its last frame (or to another
       fidget) for the length of the fade. */
    int   outSince[11], outVar[11];
    /* A ONCE-CLIP STARTING OVER ITSELF (a new fidget over a fidget, a shot over a shot):
       the one it was playing, held where it was and faded out over the new one. */
    int   ghostSlot, ghostSince, ghostVar;
    float ghostW, ghostWPrev;
    /* The Do he was in last tick, so a new shot (a fresh FIRE_WEAPON or FIRE_PRONE) can
       restart a shoot clip that plays whole rather than by the engine's stage. */
    int   lastDoing;
    /* His direction of travel, smoothed over his last few steps (unit length, lepton
       axes). One tick's step is quantised to leptons and wobbles by ten degrees or more;
       the engine's paths are straight legs joined at 45 degree corners, and the smoothed
       direction turns each corner as a short arc instead. */
    float vx, vy;
};
extern std::map<int, AnimState> g_anim;   /* infantry heap id -> state */

/* How fast a 3D soldier turns and how fast his clips cross-fade, per engine tick at 15
   ticks a second. A turn takes M3INF_TURN_SHARE of what is left of it each tick, never
   less than M3INF_TURN_PER_TICK: a half turn is done in three ticks (a fifth of a
   second), a big one starts fast and settles, and a small one is done in one. At a
   fixed 36 degrees a tick a man ordered back the way he came walked a third of a second
   with his back to where he was going. Four ticks of fade is a quarter of a second,
   eased in and out where it is drawn (m3inf_ease): a straight ramp started and stopped
   every blend on a hard edge. The engine's own facing moves in 45 degree steps and would
   read as a snap on a model; these are the renderer's, not the engine's, and change
   nothing a soldier does. */
static const float M3INF_TURN_PER_TICK = 45.0f;
static const float M3INF_TURN_SHARE    = 0.55f;
static const float M3INF_BLEND_TICKS   = 4.0f;
static inline float m3inf_ease(float w)
{
    if (w <= 0.0f) return 0.0f;
    if (w >= 1.0f) return 1.0f;
    return w * w * (3.0f - 2.0f * w);
}
/* THE STATES A 3D SOLDIER CAN BE DRAWN IN, each a clip name (m3inf_slot_clip). The first
   three are what every skinned model carries; the rest are drawn only by a model that
   has the clip, and a model without it hands that pose back to the sprite (m3inf_down)
   or, for the two upright extras, to idle. */
enum {
    M3INF_IDLE = 0, M3INF_RUN = 1, M3INF_SHOOT = 2,
    M3INF_AIM, M3INF_FIDGET,
    M3INF_LIEDOWN, M3INF_PRONE, M3INF_CRAWL, M3INF_FIREPRONE, M3INF_GETUP,
    M3INF_DIE,
    M3INF_SLOTS
};
/* A man standing about with nothing to do plays one of his model's fidgets after this
   long, and again this long after it ends; the id staggers a squad so they do not all
   scratch their heads on the same tick. 8 s: often enough to see, rare enough to read
   as a person and not a loop. */
static const int M3INF_FIDGET_EVERY = 120;

/* THE POSE SHEET (script verb infsheet): every soldier on the field replaced by a grid of
   one type, a column per compass point and a row per frame of one clip, each posed in
   that clip alone at that frame and nothing blended. It shows a clip exactly as the
   renderer skins it, in every direction, on one picture: what a model looks like in the
   game, not in the tool that made it. Ids below M3INF_SHEET_ID are the sheet's; the
   engine never hands out a negative one. */
static const int M3INF_SHEET_ID = -1000;
extern char g_infSheetClip[32];
extern int g_infSheetRows;

/* Defined beside the model code: how many engine ticks clip `slot` (with `variant`)
   lasts on this soldier's model, or 0 when the model has no such clip. */
int m3inf_slot_ticks(const SimObject& o, int slot, int variant);
/* Defined beside it: does that clip play once (no loop flag) on this soldier's model? */
static bool m3inf_slot_once(const SimObject& o, int slot, int variant);
/* Defined beside them: the stride, in cells, of the gait blend this soldier's model
   plays at that speed (cells a tick); 0 when it has none. */
static float m3inf_gait_stride(const SimObject& o, float cellsPerTick);
void m3inf_corpse_tick(const SimObject& o, const AnimState& a);
void m3inf_corpse_expire(void);
void infdeath_shot_tick(const SimObject& o, const AnimState& a);   /* infdeath_mod.h */
void infdeath_step(void);
void infdeath_casings_step(void);
void m3inf_draw_corpses(void);

static float m3inf_wrap180(float d)
{
    while (d > 180.0f) d -= 360.0f;
    while (d < -180.0f) d += 360.0f;
    return d;
}

float m3inf_want_yaw(const SimObject& o, const AnimState& a, float dist);

static bool m3inf_is_down_slot(int slot)
{
    return slot >= M3INF_LIEDOWN && slot <= M3INF_FIREPRONE;
}

int m3inf_engine_fidget(int doing);
/* The fidgets a man plays ON HIS OWN, after standing about (M3INF_FIDGET_EVERY), are the
   first two, the engine's two idles: the gestures and salutes stay the engine's to give,
   as they were on the sprite. */
static const int M3INF_OWN_FIDGETS = 2;

/* WHAT THE ENGINE HAS HIM DOING, as a state. Every input is the engine's: the Do it
   assigned (doing, defines.h DoType), its own dying flag, whether his leptons moved, and
   whether he has a target. The prone family and death outrank movement, because a
   crawling man moves and must not be drawn running. */
/* THE CIVILIANS HAVE NO CRAWL. Their 1995 types carry no crawling frames (idata.cpp,
   both games: C1 to C10, Chan, Delphi, Moebius and Einstein), so the engine's prone family
   points at the standing frame and DO_CRAWL at the panic run, and a scared civilian who
   "crawls" is moved at twice his speed (InfantryClass::AI: a fraidycat without crawling
   frames runs instead). Drawn with the soldiers' crawl clip he slid along on his belly
   five times faster than the clip was made for. He is drawn as the sprite drew him:
   standing, and running at the speed he really moves. */
static bool m3inf_no_crawl(const SimObject& o)
{
    if (o.type[0] == 'C' && o.type[1] >= '1' && o.type[1] <= '9'
        && (o.type[2] == 0 || (o.type[1] == '1' && o.type[2] == '0' && o.type[3] == 0)))
        return true;
    return !strcmp(o.type, "CHAN") || !strcmp(o.type, "DELPHI") || !strcmp(o.type, "MOEBIUS")
        || !strcmp(o.type, "EINSTEIN");
}

int m3inf_want_clip(const SimObject& o, const AnimState& a);

int m3inf_death_variant(const SimObject& o, int prevSlot);

void m3inf_tick(AnimState& a, const SimObject& o, float dx, float dy, float dist,
                       bool fresh);

/* ---------------------------------------------------------------------------------- *
 *  Vehicle stillness, a diagnostic
 *
 *  The engine reports a separate turret facing (tface) for turreted units. Where the
 *  mesh carries a real turret part that part alone is turned to it (turret_delta), and
 *  the hull keeps PrimaryFacing. This latch used to decide something else: a standing
 *  unit whose mesh has NO turret part was once turned whole to tface, and the latch
 *  said when it was standing. That swap is gone (tface is a frozen spawn value for
 *  every type that is not turret equipped, so it snapped the harvester and the MCV by
 *  up to 45 degrees; see draw_facing), and the one whole-body swap that remains, the
 *  rocket launcher in the 3D looks, deliberately does NOT consult it (see
 *  launcher_follows_turret). What is left is the measurement: the aimwatch verb prints
 *  the counter beside the engine facings and the drawn yaw every tick, so a drawn flip
 *  that FACEWATCH's moved-only filter would hide is caught in the act. Stillness is
 *  decided exactly like the infantry walk gate above: did the lepton position change
 *  between engine ticks.                                                             */
struct UnitAim { int lx, ly, still; bool seen; };
extern std::map<int, UnitAim> g_unitAim;   /* unit heap id -> stillness */
/* Ticks without motion before a unit reads as standing. NOT 1: a DRIVING unit's speed
   accumulator emits isolated zero-progress ticks (measured on the gunboat at cruise:
   one tick in five, AIMWATCH log), and a single such tick must not read as "standing",
   which is how the whole gunboat once snapped to its turret facing for one tick and
   back: the boat spin bug. Four consecutive still ticks never occur while actually
   driving. */
static const int AIM_STILL_TICKS = 4;

static bool unit_is_still(int id)
{
    std::map<int, UnitAim>::const_iterator it = g_unitAim.find(id);
    return it == g_unitAim.end() || it->second.still >= AIM_STILL_TICKS;
}

/* A type the brain knows under its own name that the renderer draws with another's art,
   or NULL. E1TR is the brain's test infantry, a copy of the minigunner that exists to be
   drawn as its own authored model; for every sprite, cameo, name and table it is E1. */
static const char* type_art_alias(const char* t)
{
    if (!strcmp(t, "E1TR")) return "E1";
    return NULL;
}

ObjKind kind_from(const char* s);

int split_pipes(char* line, char** out, int maxf);

static int int_after_eq(const char* f)
{
    const char* eq = strchr(f, '=');
    return eq ? atoi(eq + 1) : 0;
}

/* Look a "key=value" field up by name rather than by column, so the dump can grow more
   fields without breaking this parser. Returns `dflt` when the key is absent, which is
   how an older brain build (no geometry block) degrades gracefully. */
static int field(char** f, int nf, const char* key, int dflt)
{
    const size_t n = strlen(key);
    for (int i = 0; i < nf; i++)
        if (!strncmp(f[i], key, n) && f[i][n] == '=')
            return atoi(f[i] + n + 1);
    return dflt;
}

void str_field(char** f, int nf, const char* key, char* out, size_t outn);

/* THE OBJ| LINE'S COLUMNS, LEARNED ONCE PER LAYOUT AND NOT SEARCHED FOR ON EVERY LINE.
   field() walks a line from its first column. That is fine for a line read now and then,
   and it was the largest part of reading the per-tick object dump: an OBJ| line has about
   fifty columns, the parse asks each one for 39 keys, and that came to over a thousand
   string compares per object on every tick.

   Every OBJ| line is printed from one format string, so consecutive lines share a LAYOUT:
   the same keys in the same columns, with only the values different. This cache keeps the
   layout of the line it learned on (each column's text up to and including its first '=',
   or nothing for a column that has none) and, for each lookup in the order the parse makes
   them, the column field() would have read. A line that matches that layout in its field
   count and in every column reads each key straight out of its column. A line that
   differs anywhere is learned afresh, and a lookup the cache does not recognise scans.

   Which column field() reads depends on nothing but the layout, so the values are the ones
   field() and str_field() give, by construction: a key printed twice (the first column wins
   either way), a key the line does not carry (the default either way), and a brain whose
   line has grown, shrunk or reordered. A cached column is always below the learned field
   count, which is the current line's own, so it can never index past the line.

   Keys must be string literals: a lookup is recognised by its key's address. */
enum { FIELD_COLS_MAX = 64, FIELD_KEY_MAX = 16 };
struct FieldCols {
    int  nf;                                 /* the learned layout's field count, -1: none */
    char key[FIELD_COLS_MAX][FIELD_KEY_MAX]; /* column text up to and including its '=' */
    unsigned char klen[FIELD_COLS_MAX];      /* 0 for a column with no '=' */
    const char* ask[FIELD_COLS_MAX];         /* the key the Nth lookup on a line asked for */
    int  col[FIELD_COLS_MAX];                /* where it sits in the layout, -1 if absent */
    int  nask;                               /* lookups learned for this layout */
    int  next;                               /* ordinal of the next lookup on this line */
    unsigned long lines, learned, hits, misses; /* what OPENCNC3D_FIELDCHECK reports; wraps */
};
extern FieldCols g_objCols;                  /* zeroed: the empty layout, learned */

/* The first column holding `key`, or -1. The same walk field() makes. */
static int field_col(char** f, int nf, const char* key)
{
    const size_t n = strlen(key);
    for (int i = 0; i < nf; i++)
        if (!strncmp(f[i], key, n) && f[i][n] == '=')
            return i;
    return -1;
}

void field_cols_line(FieldCols& c, char** f, int nf);

int field_cols_find(FieldCols& c, char** f, int nf, const char* key);

/* OPENCNC3D_FIELDCHECK=1 is the proof the cache changes nothing: every OBJ| lookup is also
   made with the plain field() or str_field() and the two answers compared, and a
   FIELDCHECK| line at exit counts the lookups, how many the cache answered, and every
   disagreement. Each disagreement is also printed as it happens. Off, it costs a test. */
extern int  g_fieldCheck;               /* -1 until the environment is read */
extern unsigned long g_fieldCheckLookups, g_fieldCheckBad;
static void field_check_report(void)
{
    fprintf(stderr, "FIELDCHECK|lines=%lu|layouts=%lu|lookups=%lu|cached=%lu|scanned=%lu"
                    "|mismatch=%lu\n", g_objCols.lines, g_objCols.learned,
            g_fieldCheckLookups, g_objCols.hits, g_objCols.misses, g_fieldCheckBad);
}
static bool field_checking(void)
{
    if (g_fieldCheck < 0) {
        g_fieldCheck = getenv("OPENCNC3D_FIELDCHECK") ? 1 : 0;
        if (g_fieldCheck) atexit(field_check_report);
    }
    return g_fieldCheck != 0;
}

int obj_field(char** f, int nf, const char* key, int dflt);
void obj_str_field(char** f, int nf, const char* key, char* out, size_t outn);

#include "../app/userdir.h"   /* the per-user folder's name, for the scratch file below */

FILE* capture_brain_call(int (*fn)(void));

/* Which house CNC_Handle_Input and CNC_Select_Object act for: the one the brain marks
   player=1 in its own HOUSE| lines. Read, never assumed, because it depends on the
   scenario and on --build. */
#include "world_snapshot_buffer.h"
extern char g_playerHouse[16];
extern bool g_gunHadUnit;
/* The player's own Gun Game combatant: infantry, vehicle or aircraft, never a decoy
   (gun_game_ability_hud.h). */
static const SimObject* ga_own_unit();

/* A GUN GAME ABILITY'S LOOK ON ONE OBJECT'S DRAW, set for the draw and handed back when
   it ends. Giant doubles MODEL_SCALE, which every mesh path (cartridge, authored model,
   remastered vehicle, soldier) multiplies its vertices by and the mesh cache keys on;
   Iron Curtain tints the draw red through the same per-draw tint the rally flag uses;
   the owner's own stealthed unit is drawn pale, as a ghost. Nothing changes for an
   object with none of those flags. */
struct GunAbilityLook {
    bool on;
    float scale;
    unsigned char r, g, b;
    explicit GunAbilityLook(const SimObject& o) : on(false), scale(1), r(255), g(255), b(255)
    {
        const unsigned f = o.gaf;
        if (!(f & (GAF_GIANT | GAF_IRON | GAF_STEALTH))) return;
        if (o.kind != K_INFANTRY && o.kind != K_UNIT && o.kind != K_AIRCRAFT) return;
        on = true;
        scale = MODEL_SCALE;
        r = g_meshTintR; g = g_meshTintG; b = g_meshTintB;
        if (f & GAF_GIANT) MODEL_SCALE = scale * 2.0f;
        if (f & GAF_IRON) { g_meshTintR = 255; g_meshTintG = 92; g_meshTintB = 80; }
        else if (f & GAF_STEALTH) { g_meshTintR = 150; g_meshTintG = 190; g_meshTintB = 235; }
    }
    ~GunAbilityLook()
    {
        if (!on) return;
        MODEL_SCALE = scale;
        g_meshTintR = r; g_meshTintG = g; g_meshTintB = b;
    }
};

/* THE WALL LINE RISES, ONE PIECE AFTER ANOTHER (Enhanced only).
 *
 * The brain lays a whole wall line on the tick its piece is placed (OpenCNC3D_Wall_Fill), and
 * a line that simply appeared would read as a jump. So the renderer staggers what it SHOWS:
 * each new piece of the player's own rises out of the ground, and the pieces of a line
 * start one after another outward from the piece the player put down, a step apart, as if
 * the wall were being run out along the ground. Presentation only: the cells are walls in
 * the engine from the first tick, and a unit is stopped by a piece still rising.
 *
 * Times are engine time (ticks, with the frame's interpolation), so two runs of one
 * script draw the same frame, and the rise follows the game speed and stops on pause.
 * Classic shows every wall at once, as 1995 did. A batch of more than WALL_RISE_MAX new
 * cells at once (a map or a saved game being read in) does not rise at all. */
#define WALL_RISE_STEP  1.5f    /* ticks between one piece of a line and the next      */
#define WALL_RISE_TIME  3.0f    /* ticks a piece takes to come up out of the ground    */
#define WALL_RISE_DEPTH 0.30f   /* how far under the ground it starts, world units     */
#define WALL_RISE_MAX   16
static float engine_time(void);          /* ticks plus the frame's interpolation; below */
/* a remastered wall's own placement (ebld_place.h, included far below) */
bool eplc_wall_dust(int kind, int icon, int cellKey, float cx, float cz, float t,
                           int frame);
float eplc_wall_seconds(void);
extern std::map<int, float> g_wallRise;    /* cell key -> engine time its rise begins   */
extern std::set<int> g_wallPrevCells;
extern bool g_wallPrevValid;
static int wall_key(int x, int y) { return y * 4096 + x; }

/* THE DUST EACH PIECE RAISES AS IT COMES UP: the placement animation's own, from the
 * remaster lab's placement preset (tools/art/remaster/viewer/place.json, parts.emerge), where
 * a wall is placed cell by cell and each cell's first course streams dust from its foot.
 * Its two emitters, number for number: place_emerge_dust, a soft earth-coloured smoke
 * thrown outward and a little up, and place_emerge_grit, a few small specks thrown higher
 * that fall back. Their fields are the lab's, per cell of the foot's outline and per
 * second, turned into the particle pool's per-tick terms exactly as ebld_emit_one turns a
 * remastered building's emitters (15 ticks a second, the drag folded into a mean speed),
 * and sized as the preset sizes a part's dust: its span over 1.2 cells, never under 0.3.
 * Emitted on the engine's own tick and seeded from the cell and the tick, so two runs of
 * one script raise the same dust. */
struct WallDustEmitter {
    float rate, life0, life1, size0, size1, out, up, speed, velUp, jitter, drag, rise,
          gravity, alpha, fade;
    unsigned char r, g, b;
};
extern const WallDustEmitter WALL_DUST[2];
#define WALL_DUST_INSET 0.12f   /* a piece's foot, as a square this far inside its cell */
#define WALL_DUST_SCALE 0.83f   /* a wall cell's span (one cell) over the preset's 1.2 */
#define WALL_DUST_TICKS 6.0f    /* how long it streams: the lab's footing course, a third of a second */

void wall_dust_one(const WallDustEmitter& em, float x, float z, int side,
                          unsigned h);

void wall_dust_tick(int cellx, int celly, int frame);

/* THE HAND OF NOD'S GATE OPENS FOR EVERY SOLDIER IT TRAINS.
 *
 * The 1995 engine gives the Hand of Nod no door: a trained soldier is simply put down at
 * the building and walks off, and nothing in the engine's state says a door moved. A
 * remastered Hand of Nod whose model carries a door clip (its main gate's two leaves
 * sliding apart) plays that clip when a soldier appears at it: open, hold while he walks
 * out, close. The renderer notices the soldier -- an infantry heap slot that was not in
 * the last tick's dump and now stands within a cell of a Hand of Nod's footprint -- and
 * keeps, per building, the engine time the door started opening. Nothing in the engine
 * changes, and a Hand of Nod without such a clip (the cartridge's model) draws as before.
 * Engine ticks throughout, so two runs of one script agree. */
extern std::map<int, float> g_handDoor;        /* building heap id -> engine time it opened */
extern std::set<int> g_handPrevInf;            /* infantry heap ids in the last tick's dump */
extern bool g_handPrevValid;
static const float HAND_DOOR_OPEN  = 8.0f;     /* ticks to open, 15 a second */
static const float HAND_DOOR_HOLD  = 22.0f;    /* ticks held open while the soldier leaves */
static const float HAND_DOOR_CLOSE = 10.0f;    /* ticks to close */

float hand_door_at(int id, float now);
/* How far the gate of building `o` is open now. */
static float hand_door_open(const SimObject& o)
{
    return hand_door_at(o.id, engine_time());
}

/* A TRAINED SOLDIER COMES OUT THROUGH THE GATE. The engine puts him down at its own exit
 * point, which on the remastered Hand of Nod falls beside the gate's east jamb rather than
 * in the opening, so the renderer draws him from the opening instead: from just inside the
 * gate's middle (ebld_hand_gate, read off the model) for the ticks the gate takes to open,
 * then eased onto wherever the engine has him by then, walking off. Only where he is DRAWN
 * moves (apply_move_smoothing); the engine's position, what he can be ordered from, what
 * shoots at him, is never touched. Engine time throughout, so two runs of one script agree.
 * A Hand of Nod without a remastered door draws him where the engine puts him. */
struct HandExit { float t0, gx, gz; };
extern std::map<int, HandExit> g_handExit;     /* infantry heap id -> where and when he came out */
static const float HAND_EXIT_HOLD   = 6.0f;    /* ticks drawn in the opening while it opens */
static const float HAND_EXIT_GLIDE  = 14.0f;   /* ticks to ease onto the engine's position */
static const float HAND_EXIT_INSET  = 0.12f;   /* cells behind the gate's plane he starts */
static bool ebld_hand_gate(const SimObject& b, float* x, float* z);   /* ebld_mod.h */

bool hand_exit_pos(const SimObject& o, float* wx, float* wz);

void hand_door_note_tick(void);

void wall_rise_note_tick(void);

bool wall_rise_lift(int x, int y, float* lift);

/* Seconds since a wall cell's rise began this frame, -1 for a cell not rising (or not yet
   begun): a remastered wall's placement plays on it (ebld_place.h). */
static float wall_rise_secs(int x, int y)
{
    if (g_wallRise.empty() || !place_modern()) return -1.0f;
    std::map<int, float>::const_iterator it = g_wallRise.find(wall_key(x, y));
    if (it == g_wallRise.end()) return -1.0f;
    const float t = engine_time() - it->second;
    return t < 0.0f ? -1.0f : t / 15.0f;
}

/* ---- the owning house's tiberium store, for the SILO's fill strip -------------------
   Keyed by HouseTypeClass::IniName, the same string SimObject::house carries. */
/* Everything the brain reports per house each frame. Credits, units and buildings were
   dropped on the floor for every house but the player's; Enhanced conditions ask about
   them for any house, and the numbers were already arriving. */
struct HouseStore { int tiberium, capacity, credits, units, buildings; };
extern std::map<std::string, HouseStore> g_houseStore;
extern int  g_playerCredits;

/* ---- footprints of buildings that have just died ---------------------------------
   A building is already OUT of the engine's heap by the time its death explosions come
   through, so "was there a building here?" has to be answered from history, and not
   from one tick of it: the engine spawns a building's death explosions on the same tick
   it marks the building destroyed, while the object is still in the heap, and the rest
   arrive over the following ticks. So every cell a building covers keeps a claim that
   outlives the building by BLD_DEAD_TTL ticks, keyed on that building's own origin.

   The key is per BUILDING, not per cell, so every cell of one structure answers the
   same value and effects_mod can fire ONE structure-rubble anim for the whole thing
   instead of one per occupied cell -- which is what the console does. -1 means open
   ground, where the substitution falls to vehicle rubble instead.
   See g_efxDeadFootprint in effects_mod.h for the ROM evidence. */
/* THE KEY IS A FLAT CELL NUMBER, SO IT HAS TO BE AS WIDE AS ONE. These were `short`,
   which holds a flat key for a 128 wide map (16,383 at most) and stops holding one at
   181 cells square. On a 256 map the flat numbers run to 65,535 against a signed short's
   32,767, so every building whose ORIGIN is in the southern half of the map would stamp a
   NEGATIVE key; the ageing pass below tests `if (now >= 0)`, would read that as open
   ground, would never write the dead-footprint record, and the structure would leave
   vehicle rubble instead of building rubble. A building at exactly cell 65,535 would
   stamp -1, which is this file's own "nothing here" sentinel.

   No crash, no diagnostic, and nothing at 128 to notice it by: the defect only exists on
   a map the host cannot open yet. Widened here rather than later so that it is never the
   thing being debugged on the day the ceiling comes off. int32 covers 1024x1024 with room
   to spare (1,048,575). */
extern int g_bldCellNow[C3D_MAP_MAX * C3D_MAP_MAX];
extern int g_bldCellPrev[C3D_MAP_MAX * C3D_MAP_MAX];
extern int g_bldDeadKey[C3D_MAP_MAX * C3D_MAP_MAX];
/* The HOUSE half of the same map: which house's rubble a dead building leaves.
   1 = GDI, 0 = Nod/neutral, -1 = nothing dead here. Same stamp, same TTL. */
extern signed char g_bldCellHouseNow[C3D_MAP_MAX * C3D_MAP_MAX];
/* Whether a building OCCUPIES the cell, not just covers it with its box: the Iron Curtain's
   top row is in its box and is free ground to the engine. The placement grid asks this. */
extern unsigned char g_bldOccNow[C3D_MAP_MAX * C3D_MAP_MAX];
extern signed char g_bldDeadHouse[C3D_MAP_MAX * C3D_MAP_MAX];
/* VEHICLES leave the heap on the same tick their death anim spawns, and the OBJ dump
   only exports dying=1 for infantry -- so by the time FRAG1's chunks ask "whose
   wreck is this?", the unit is gone from every list. First attempt was stamping each
   vehicle's CELL with its house: wrong, because the attacker is often ON the victim's
   cell by the death tick and overwrites the stamp -- measured on a jeep kill, where
   the buggy's house claimed the jeep's wreck. So instead: the renderer mirrors every
   unit every dump, which means it can see exactly WHICH unit VANISHED between two
   dumps, where it stood, and whose it was. That is the corpse, by identity rather
   than by proximity. A unit entering a transport also "vanishes" -- rare, harmless
   (its chunks never spawn), registered here rather than special-cased. */
struct VanishedUnit { float wx, wz; signed char house; unsigned char ttl; };
extern std::vector<VanishedUnit> g_vanished;

/* A DESTROYED BUILDING'S EIGHT TICKS. BuildingClass::Take_Damage's RESULT_DESTROYED arm
   sets CountDown = 8 (building.cpp:1562) unless the building is being deconstructed, so a
   killed structure sits in the heap for eight ticks after its strength reaches zero. It
   used to be drawn WHOLE for every one of them, still running its idle loop, while the
   fireball and the crater landed around it, and then vanish. */
extern bool g_deathShed;                /* --nodeathshed is the A/B */
/* The shatter pool lives in game/shatter_mod.h, which is included after draw_mesh
   because it calls it. The death is OBSERVED here, in the per-tick parse, so the one
   entry point it needs up here is declared and not defined. */
void shatter_note_death(int id, int mi, int face, int house,
                               float wx, float wz, int fw, int fh, int frame,
                               const char* type,
                               bool isUnit, float invx, float invz, float lift);
void shatter_step(int frame);
/* THE REMASTERED BUILDINGS (ebld_mod.h), included beside the fixed cartridge buildings
   far below. Their death is observed in the same place as the shatter's, their tick runs
   on the same edge, the cartridge's per-building emitters ask whether they are in force,
   and the wall pass asks for a remastered wall piece, so those entry points are declared
   up here. */
bool ebld_claims_death(const SimObject& o);
/* (ra3d_sprites_mod.h: Red Alert's wall, crate and field overlays into g_walls, g_crates
   and g_fields, and its craters and scorch marks with a reused building's death marks held
   back) */
void ra3d_cells_from_map(void);
static void ra3d_marks_filter_tick(int frame);
void ra3d_props_tick(void);   /* (ra3d_props_mod.h) */
void ra3d_ore_cast(void);     /* (ra3d_ore_mod.h) */
void ra3d_ore_draw_normals(void);
static bool ra3d_ore_spec_want(void);
static void ra3d_ore_draw_spec(void);
static float ebld_death_cells(const SimObject& o, float own);
void ebld_step(int frame);
static void ebld_prepare_ra(void);   /* ebld_prepare.h */
void evhc_prepare_tick(void);  /* evhc_mod.h */
void evhc_prepare_frame(void); /* evhc_mod.h */
static void cinematic_audio_preload(void);   /* cinematic_audio.h */
void ebld_anims_filter(int frame);
static void ebld_smudges_filter(int frame);
static bool ebld_active(const SimObject& o);
static bool ebld_arm_stands_down(const SimObject& o, int arm);
bool ebld_wall_draw(int kind, int icon, float cx, float cz, int pass);
/* THE PLACEMENT (ebld_place.h), a remastered structure going up part by part, included
   after the remastered vehicles. Its tick runs just before the remastered buildings', the
   camera adds its rumble, the cartridge's emitters and the placement jolt ask whether it
   holds a building, and the wall pass and the wall line ask for a rising cell. */
void eplc_step(int frame);
bool eplc_holds(const SimObject& o);
static bool eplc_selling(const SimObject& o);
static bool eplc_owns(const SimObject& o);
static bool eplc_owns_jolt(const char* type);
static void eplc_rumble(float* sx, float* sz);
bool eplc_wall_draw(int kind, int icon, float cx, float cz, int pass, float t);
static void ebld_wall_cull_hold(bool on);
static void ebld_wall_cull_release(void);
/* THE REMASTERED VEHICLES AND AIRCRAFT (evhc_mod.h), included right after the remastered
   buildings. A unit's death is observed in the vanish sweep below, their tick runs on the
   same edge as the buildings', and the hovercraft's riders stand on its deck, so those
   entry points are declared up here. */
bool evhc_take_death(const char* type, int kind, int id, int house, int face,
                            float ex, float ez, float vx, float vz, float lift, int key,
                            int frame);
void evhc_step(int frame);
static void ant3d_step(int frame);
namespace ant3d { static bool type(const char* s); }
float evhc_deck_y(const char* type, float cart);
static bool evhc_claims_type(const char* type);
/* a Red Alert unit or aircraft drawn by its remastered model (evhc_mod.h): whether it is,
   and the model's pick volume, facing and lift */
bool evhc_ra_ready(const SimObject& o);
static int  evhc_ra_pick(const SimObject& o, int* face, float* lift);
int  mesh_for(const SimObject& o);      /* both defined far below; the death is */
int  draw_facing(const SimObject& o);   /* observed here and nowhere else       */
float alt_lift(const SimObject& o);     /* an aircraft's height above the ground */
void aircraft_stand_resolve(void);      /* and the step it is parked against     */
enum { CIN_PLACE, CIN_COLLAPSE, CIN_VEHICLE, CIN_DAMAGE, CIN_RUMBLE, CIN_COUNT };
static void cinematic_audio_note(int kind, float x, float z, float mass);
void cinematic_audio_note_as(int kind, float x, float z, float mass, bool splash);
static bool eplc_splashes(const char* type);
void shake_note(float amp);             /* the camera jolt, defined by set_camera */

/* THE GRASS'S PER-TICK OBSERVER, defined in grass_field.h far below. It records what the
   tick did (the building footprint runs, and one entry per vehicle with its previous
   position and its beam), touches no GL, and is replayed into the crush field by
   grass_crush_sim() in the draw path. The split is the same ruling the tread phase
   already made at :2806-2810: a draw does not happen on every tick under a script, and a
   permanent mark advanced per DRAWN frame makes two --shot runs disagree. */
void grass_crush_note_tick(void);
/* AND THE GROUND'S, defined in treadmark_mod.h beside it. Same heartbeat, same ruling:
   it samples the path each vehicle took this tick and touches no GL, and the drawing is
   a separate half so that a mark is never a function of how many frames were drawn. */
void treadmark_note_tick(void);
static void shake_tap(float amp);              /* the smaller one, same place            */
/* A VEHICLE DEATH'S JOLT, one number for every vehicle. Measured against the building
   scale beside it (0.028 per footprint cell): this is 0.357 of a Guard Tower, 0.179 of
   an ordinary 2x2 and 0.119 of a Construction Yard. On the default 1280x720 window at
   the default zoom and the shipped shake_amount of 2.518, the largest offset it actually
   reaches is 1.48 screen pixels, against a Guard Tower's 4.14 and a Construction Yard's
   12.42. A tap, not a blast.
   FLAT, and deliberately so: the dump gives a unit no mass and every vehicle's footprint
   is 1x1, so a Mammoth-against-bike scale would have to be invented rather than read. */
static const float SHAKE_VEHICLE = 0.010f;
int  mesh_house(const SimObject& o);    /* which livery this object wears; the
                                                  per-tick parse asks, the answer is
                                                  defined with the house colours below */
static const int BUILDING_DEATH_TICKS = 8;
extern std::map<int, int> g_deathFirstFrame;   /* object id -> the tick strength hit 0 */
extern std::map<int, std::pair<float, float> > g_unitPrevPos;   /* heap id -> pos  */
extern std::map<int, signed char> g_unitPrevHouse;

/* LAST TICK'S UNITS AND AIRCRAFT, for the shatter's death test. A separate snapshot from
   the two above on purpose: those two drive WRECK MARKS, are K_UNIT only, and are keyed
   on the bare heap id, and changing any of that would change wreck behaviour as a side
   effect of adding debris.
   KEYED ON smooth_key, NOT ON o.id. Units and Aircraft are separate heaps that share one
   integer id space -- measured on SCB70EA, unit ids 0..36 and aircraft ids 0..3 overlap
   on {0,1,2,3} -- so keying on the id alone would let a live Orca mask a dead tank.
   MEMBERSHIP INCLUDES LIMBOED OBJECTS, and that is load-bearing. A harvester docking at a
   refinery goes limbo=1 and STAYS IN THE DUMP for the whole 599-tick dock, so the sweep
   never fires on it. "Tidying" this by skipping limboed objects would make every
   harvester delivery explode. The limbo FLAG is carried instead and consulted at the
   launch decision, which is a different thing from membership. */
struct UnitSnap {
    float ex, ez;            /* engine truth, not the smoothed draw position */
    float vx, vz;            /* inherited motion, cells per tick */
    int   mi, face, id, cx, cy;
    float lift;
    int   alt;               /* AircraftClass::Altitude, 0 for everything else */
    signed char kind, house;
    unsigned char limbo;
    char  type[16];
};
extern std::map<int, UnitSnap> g_unitPrev;
extern unsigned char g_bldDeadTtl[C3D_MAP_MAX * C3D_MAP_MAX];
extern bool  g_bldCellInit;
#define BLD_DEAD_TTL 6          /* ticks a demolished footprint stays claimable */

static int dead_footprint_at(int cx, int cy)
{
    if (cx < 0 || cx >= g_gridW || cy < 0 || cy >= g_gridH)
        return -1;
    const int i = cy * g_gridW + cx;
    return g_bldDeadTtl[i] ? (int)g_bldDeadKey[i] : -1;
}

int dead_house_at(int cx, int cy);

void bld_footprints_age(void);

bool bib_row_below(int x0, int z0, int fw, int fh);

void terrain_pads_rebuild(void);

/* THE FLOOR A PARKED AIRCRAFT STANDS ON, in cells above the terrain, taken from the
   building's own model rather than written down as a number.

   The deck is the largest HORIZONTAL face the mesh carries that is neither a shadow plate
   nor a translucent surface -- neither of those is a floor. On the only two structures an
   aircraft is ever set down on that face is one unambiguous plate with nothing else it
   could be confused with: the Helipad's is 1.38 square cells of a single texture at mesh
   y 154, and the Repair Bay's is 1.66 square cells at y 5, i.e. effectively the ground,
   which is why a helicopter parked on a repair bay barely moves at all.

   READ HERE RATHER THAN TRANSCRIBED. Writing 154 down would work today and would go
   quietly wrong the first time the model or the bake changed; this way a re-baked pack
   simply answers for itself. The area comparison is twice the true triangle area, which
   is all a maximum needs. */
/* Red Alert's Airfield and Helipad as decks: the remastered model's runway or landing plate
   under a parked craft (defined after ebld_mod.h, whose models it reads; RED ALERT'S
   AIRFIELD below). */
bool ra_airfield_deck(const SimObject& pad, float x, float z, float* deck);

float mesh_deck_y(int mi);

/* THE ROOF OF A BUILDING, in cells above its anchor, read off the model the same way the
   deck is: the HIGHEST horizontal face (opaque or cutout, so neither a shadow plate nor a
   translucent surface) whose doubled footprint area exceeds MESH_ROOF_MIN_AREA2. This is
   what the repair wrench floats over.

   WHY AN AREA THRESHOLD AND NOT THE HIGHEST VERTEX. The highest vertex of most of these
   models is not a roof: the Refinery's is the tip of its two smokestacks (1.35 cells,
   drawn as sliver triangles of zero footprint) while its tallest bulk, the tower with the
   arch, tops out at 1.05; the Comm Center's is a mast, the Temple's a spire, the Guard
   Tower's a mast tip. A wrench lifted to those would hang in the air over a building it
   is meant to sit on. A face with a real footprint is a surface something could stand on.

   THE FALLBACK. A model with no horizontal face that large at all (the Temple, the Hand
   of Nod, the Obelisk, the Advanced Guard Tower: every one of them a sloped or faceted
   body) answers with the 90th percentile of its vertex heights, which is the level a
   tenth of the model rises above: the top of the bulk rather than the tip of the spire.

   IT CAN UNDER-READ, AND THAT COSTS NOTHING. A model with a pitched roof over a flat
   base plate answers with the base plate, because the pitched faces fail the horizontal
   test and the plate does not. The one caller takes the LARGER of this and the building's
   footprint rule, so an answer that is too low simply changes nothing, and the numbers
   printed by wrenchdump say which rule won. The tolerance is mesh_deck_y's, so the two
   readings of "horizontal" cannot disagree. Measured on the shipped pack: Refinery 1.052,
   Weapons Factory 1.104, Barracks 0.067 (base plate; its footprint rule wins), Temple
   1.745 and Hand of Nod 1.727 by the fallback. */
static const float MESH_ROOF_MIN_AREA2 = 50000.0f;   /* 0.048 square cells, doubled */
float mesh_roof_y(int mi);

float mesh_body_base_y(int mi);

/* THE CREDIT TICK. The credits readout is CreditClass::Current, which each brain
   walks toward the real total and exports through CNCSidebarStruct::CreditsCounter.
   TD's draw routine sounds TONE15/TONE16 at VOL_1. Red Alert's credits.cpp:102-107
   instead sounds CASHUP1/CASHDN1 at fixed(1,2), with priority 10 in audio.cpp.
   These are separate disc clips, so the module selects its own pair here.

   THE CADENCE IS ONCE PER ENGINE TICK, from the delta between two polls, which is the
   console's cadence. 1995 sounded from the draw, once per frame, so a catch-up burst
   there made one tone for several steps and here makes one per step; the difference is
   only audible when the frame rate falls below the tick rate.

   VOL_1 is 25 of 255. It goes to the effects bus so the effects slider scales it, where
   1995 handed VOL_1 straight to the sample player past its own slider. The priority is
   the table's, 0, the lowest there is: in a full firefight it is the first thing the
   mixer refuses a voice, and that refusal is reported as its own outcome below rather
   than as a missing clip. */
#define CASH_TICK_GAIN     (25 * MIX_UNITY / 255)
#define RA_CASH_TICK_GAIN  (MIX_UNITY / 2)
#define CASH_TICK_VOC_UP   69   /* VOC_UP,   TONE15, sfx_voc[69] */
#define CASH_TICK_VOC_DOWN 70   /* VOC_DOWN, TONE16, sfx_voc[70] */
extern int g_cashPrev;     /* the counter at the last poll; -1 = no baseline yet */
extern int g_cashLastStep;  /* the last change seen, signed */
extern int g_cashUp, g_cashDown, g_cashNoVoice, g_cashSilent;  /* tallies */
void cash_tick(void);

/* A SHOT FROM THE AIR, DRAWN FROM THE AIRCRAFT. Both engines draw height the 2D way: an
   aircraft's Fire_Coord is moved north by its altitude (Red Alert's TechnoClass::Fire_Coord,
   VerticalOffset + Height; Tiberian Dawn's AircraftClass::Fire_Coord, Altitude pixels), so the
   projectile starts on the screen where the 2D craft is drawn, and it keeps that offset on
   its ground track. In 3D the craft stands over its own ground point at alt_lift, so a
   Longbow's Hellfire started a whole cell north of it and a cell up (Red Alert's High
   projectiles fly at FLIGHT_LEVEL), and an Orca's rocket on the ground a cell north of the
   Orca. Each shot fired by an aircraft is drawn from the craft: at launch the north offset
   is taken off and the projectile stands at the craft's own height, and both are eased out
   by how far it has come toward where it is going (Red Alert's fuse point, else the cell
   the craft was aiming at, else over EFX_AIR_EASE ticks), so it arrives where the engine
   has it, low over the target. Only where it is drawn changes: the engine's point stays in
   ewx, ewz, and when and where it goes off are the engine's. */
struct EfxAirShot {
    int   frame;                 /* the engine tick it was fired on */
    float shift;                 /* cells the engine moved it north for the craft's height */
    float fx, fz;                /* the engine's launch point (Fire_Coord) */
    float lift0, lift1;          /* drawn height at launch (the craft's) and at the target */
    float tx, tz;                /* where it is going, NAN when nothing says */
    bool  seen;                  /* the projectile has been in a dump since */
};
extern std::map<int, EfxAirShot> g_efxAirShots;   /* by projectile id */
extern long g_efxAirShotsMade, g_efxAirDrawn;
static const int EFX_AIR_EASE = 10;
void efx_air_shots(int frameno);

void laser_stamp(int frameno);   /* laser_mod.h: the Obelisk's beams, on the dump's frame */
/* A GUN GAME UNIT HIDDEN FROM THIS VIEWER LEAVES THE GROUND ALONE: no tread marks, no
   pressed grass, no crushed plants, no rocks or bodies shoved aside. Each would trace a
   unit the picture does not show. For the length of one recorder's call every such unit
   reads as in limbo, which each of those recorders already skips; nothing else sees it. */
struct GunHiddenOffGround {
    std::vector<size_t> held;
    GunHiddenOffGround()
    {
        for (size_t i = 0; i < g_objects.size(); ++i)
            if (g_objects[i].gahide && !g_objects[i].limbo) { g_objects[i].limbo = 1; held.push_back(i); }
    }
    ~GunHiddenOffGround()
    {
        for (size_t i : held) g_objects[i].limbo = 0;
    }
};

/* The match's own record over time, for the debrief's graph and its built counts
   (match_timeline_tick, beside match_stats_capture). */
void match_timeline_tick(int frameno);

void refresh_objects(void);

/* ================================================================================== *
 *  Colour
 * ================================================================================== */

/* Which of the cartridge's two house TLUTs this object draws through: 1 = GDI
   (the sand table at ROM 0x98F30), 0 = everyone else (the blue-grey table at
   0x99130, which is also the resident default). The console's own selector takes
   HousesType with HOUSE_GOOD == 0 mapping to the sand table; neutral and civilian
   objects ride the default, exactly as they do on hardware. */
/* Which objects the cartridge leans. Ground vehicles take flag 0x100 (RAM 0x80013C68
   issues 0x180); the gunboat is model id 0x27 and takes the ship arm. Buildings, trees,
   walls, infantry sprites, cursors and bullets take neither. */
/* The animation time, in FRAMES, for a mesh that carries a looping idle clip.

   The console's clock is per MODEL INDEX (RAM 0x8004BB9C indexes only by slot), so every
   construction yard on the map animates in LOCKSTEP. That is deliberate on the cartridge
   and a per-instance phase offset would be wrong, however much more natural it might look.

   Driven off the ENGINE tick, never wallclock, so two --shot runs stay byte-identical. */
/* ---- the cartridge's per-structure animation arms ------------------------------------
 *
 * DECODED 17 Aug 2026, and this replaces nothing -- before it, every one of these
 * buildings stood still because its clip is a ONE-SHOT and a one-shot has to be told
 * where in itself it is.
 *
 * BuildingClass's 3-D draw virtual (RAM 0x8003DB94) reads the StructType out of
 * Class+0xA5, bounds-checks it against 59, and jumps through a table of CODE ARMS at RAM
 * 0x80003D18 -- one arm per structure type, each writing its own animation frame into
 * drawCmd+0x14, which the consumer turns into clip time as t = frame*160 + 1. There is no
 * data table of clip ranges: the classic AnimControlType Anims[6] block survives in the
 * cartridge but is flat, {0,1,0} for all six states of all 64 types. The arms are the
 * animation. Arm-by-arm disassembly in docs/animation-drivers.md.
 *
 * Every arm is a pure function of the StageClass counter at building+0x28, which is what
 * our brain exports as `dostage`; measured here, it advances on IDLE buildings (doing=1),
 * so nothing extra had to be plumbed.
 *
 * THE ONE THING THAT IS OURS, stated plainly and identically to the MCV rig's note: the
 * STAGE DOMAIN. Each arm's constant implies how many stages the console counts (HAND's
 * `stage*10` over a 100-frame clip implies 0..9; AFLD's `stage*2` over 40 implies 0..19).
 * Our brain's domain is `makecnt`, and it does NOT agree -- HAND reports 20, AFLD 14 --
 * because the ROM's own makecnt reads 1 for every type -- an UNPATCHED table, not a
 * design decision: the cartridge ships no MAKE.SHP for One_Time to patch it from
 * (bdata.cpp:3739-3741 against :3849). See docs/animation-drivers.md, resolved 21 Aug
 * 2026 -- while the brain reports real DOS
 * values, a discrepancy nobody has reconciled (known-gap notes). So our stage is
 * normalised onto the console's domain. For the linear arms that reduces to spreading
 * `dostage` across the clip, which is what anyone would have done anyway; the decode's
 * real load-bearing content is the SHAPE of the non-linear arms, and in particular the
 * power plants' FOLD, which nobody would have guessed:
 *
 *     NUKE / NUK2 (RAM 0x8003DF64):  frame = stage < 20 ? stage : 39 - stage
 *
 * i.e. the plant's column runs up the clip and back DOWN it, a ping-pong over 40 stages,
 * not a sawtooth. That is the behaviour this function exists to reproduce. */
/* BStateType, verbatim from the engine's defines.h (BSTATE_NONE is -1). The brain exports
   a BUILDING's BState as `doing`, so these are the values that reach us. */
enum {
    BS_NONE = -1, BS_CONSTRUCTION = 0, BS_IDLE = 1, BS_ACTIVE = 2,
    BS_FULL = 3, BS_AUX1 = 4, BS_AUX2 = 5
};

/* One structure's animation, as the cartridge drives it.

   WHAT CHANGED HERE, 18 Aug 2026, and why. Every arm below used to run off a free-running
   counter over the WHOLE clip, so every structure looped its entire animation forever.
   the project owner played that and reported the two things it gets wrong, both correctly:

     * the Construction Yard's "idle" was the animation that belongs to building something;
     * the War Factory played its door opening and then a second, unrelated motion, over
       and over, back to back.

   Both are the same bug: these clips are not single idle loops. They are several
   animations laid end to end in one clip, and the console picks a SEGMENT and a POSITION
   in it from the engine's own state. Measured and decoded, segment by segment:

   FACT (Construction Yard), 101 baked frames. Per-frame node motion in the pack is a flat
   61.4 units for frames 0..49 -- a constant-rate spin, the crane idling -- and then jumps
   by a factor of twenty at frame 50 and stays there to 100. So the clip is IDLE [0,50)
   followed by a second animation [50,101). That matches the 1995 engine's own split for
   this building exactly in shape: bdata.cpp gives STRUCT_CONST Anims[BSTATE_IDLE] =
   {0,4,3} and Anims[BSTATE_ACTIVE] = {4,20,3} -- an idle range first, an active range
   after it, the active one being the longer. The Construction Yard is in BSTATE_ACTIVE
   precisely while it is building something (building.cpp Mission_Repair INITIAL calls
   Begin_Mode(BSTATE_ACTIVE); RADIO_COMPLETE and RADIO_OVER_OUT put it back to idle). So
   the second segment is the "a building is being placed" animation the project owner recognised, and
   it now plays then and only then.

   WEAP (War Factory) is not stage-driven at all, and this is fully decoded rather than
   measured. Its arm at RAM 0x8003DD68 calls RAM 0x801D3C70 and multiplies the result by
   the constant at 0x80003E04, 6.55556. That callee is DoorClass::Door_Stage() instruction
   for instruction -- it reads the door State out of bits 12..13 of techno+0x48 and
   returns 0 when closed, Control.Fetch_Stage() while opening, Stages-1 when open, and
   Stages-1-Fetch_Stage() while closing, which is door.cpp's Door_Stage() line for line.
   The war factory opens its door with Open_Door(2, 11) (building.cpp Mission_Unload), so
   Stages is 10 and Door_Stage() runs 0..9. And 6.55556 is exactly 59/9, so the cartridge
   maps those ten door stages onto clip frames 0..59 -- which is precisely where the pack's
   own motion profile changes character (frames 0..60 one motion, 61..100 another). The
   door is therefore frames 0..59, played forward as it opens and backward as it closes,
   and held at frame 0 while shut. Frames 60..100 are never reached by the cartridge's own
   arm; whatever they are, the console does not play them, and neither do we. That is the
   whole of the project owner's "opening door and building falling apart, one after the other, in a
   loop": the loop was ours, and the second half was never meant to be seen.

   Everything else keeps the behaviour the project owner has already approved -- one idle loop over the
   whole clip, at the DOS building's own BSTATE_IDLE rate, which is the Barracks flag speed
   he confirmed. It is applied to every arm here by the same rule, which is what "copy the
   flag speed to the others" asks for.

   NOT changed and still ours: the free-running counter (see the note further down), and
   the stage domain. The cartridge's own stage counter cannot be reproduced, because the
   N64 build ships Anims[6] = {Start 0, Count 1, Rate 0} for all six states of all 64
   structure types -- I dumped all 384 triples out of the class array at ROM 0x165FD4 --
   and there is no _anims[] install anywhere in the cartridge. With rate 0 the console's
   own Graphic_Logic (decoded this session at RAM 0x8003E8B4, inlined at the top of
   BuildingClass::AI) never advances the counter, so on real hardware every one of these
   arms reads stage 0 forever and the buildings stand still. The only structures that move
   on the console are the ones whose arm reads something else: the war factory's door, the
   turret's and SAM's facing, the silo's tiberium level, and the SAM site, whose stage the
   mission code writes by hand (Mission_Attack: Set_Rate(2)/Set_Stage(0) rising,
   Set_Stage(48) lowering, thresholds 15 and 63 -- DOS code, verbatim, in the ROM).
   Reproducing that faithfully would mean deleting almost every structure animation in the
   game, so we do not: the arms and their clips are the cartridge's, the segments and the
   triggers are the 1995 engine's, and the counter that walks a segment is ours.
   Registered in known-gap notes. */
/* The War Factory door's clip frame from the engine's door: frames 0..59, 59 / 9 a stage
   (RAM 0x80003E04 = 6.55556; the note above). A brain with no door= export leaves doorstage
   -1: the door is held shut rather than given an invented position. The remastered
   factory's door clip (ebld_mod.h) is played on this same frame. */
static float weap_door_frame(const SimObject& o)
{
    if (o.doorstage < 0)
        return 0.0f;
    const float WEAP_DOOR_PER_STAGE = 59.0f / 9.0f;
    return (float)o.doorstage * WEAP_DOOR_PER_STAGE;
}
float structure_anim_frame(const SimObject& o, int frames);

float mesh_anim_t(const PackMesh& m);

static bool evhc_suspension_vehicle(const SimObject& o);
int wobble_of(const SimObject& o);

/* ================================================================================== *
 *  TEAM COLOURS: ONE LIVERY PER PLAYER, NOT ONE PER SIDE.
 *
 *  The cartridge carries exactly TWO house texture sets and chooses between them with a
 *  resident TLUT selector (RAM 0x80055D08): HOUSE_GOOD takes the sand table at ROM
 *  0x98F30, everybody else the blue-grey one at 0x99130. The pack bakes both decodes, so
 *  a texture the two tables read differently ships as two whole RGBA images -- tex.gl is
 *  the Nod/neutral decode and tex.gl_gdi the GDI one. That is the two-livery machine this
 *  file has always had, and a CAPTURE already rides it for nothing: mesh_house is asked
 *  every frame off the engine's own ActLike, so the tick an owner changes is the tick the
 *  texture changes.
 *
 *  SIX MORE LIVERIES, BUILT FROM WHAT THE PACK ALREADY CARRIES. Measured on SCB01EA.pack:
 *  84 of its 329 textures carry a GDI variant and the two decodes differ on 15563 of
 *  1469252 texels (1.06%), in 46 distinct colour PAIRS. Thirty-two of those pairs, 11823
 *  texels (76.0%), have a GDI side that is one of the sixteen entries of KEY_BAND below;
 *  the other fourteen, 3740 texels (24.0%), are the building ACCENTS, red under the Nod
 *  table and gold under the GDI one -- the same split house.cpp:2255 makes when it hands
 *  Nod buildings RemapRed and everyone else the house's own table.
 *
 *  KEY_BAND is the cartridge's body ramp AND the 1995 DOS gold band, palette entries
 *  176..191, quantised to RGBA5551: the identity is stated in bake_dosinfantry.py and it
 *  was re-measured against the shipped pack, one to one and distinct for all sixteen. So
 *  the eight schemes the engine already hands a multiplayer house in HouseClass::Init_Data
 *  (const.cpp RemapGold / LtBlue / Red / Green / Orange / Blue / Grey / Brown read through
 *  TEMPERAT.PAL) drop straight onto it. Nothing here is an invented colour.
 *
 *  A TINT PASS CANNOT DO THIS, and it was tried on paper before this was written. Fitting
 *  each band as a constant colour times the gold ramp's luminance leaves worst-channel
 *  errors of 33 (LtBlue), 48 (Brown), 49 (Orange), 51 (Red), 68 (Blue) and 107 of 255
 *  (Green), and Green and Orange want multipliers above 255 that no glColor can express.
 *  Palette substitution is the only faithful route.
 * ================================================================================== */

enum { LIVERY_COUNT = 8 };            /* PlayerColorType, defines.h:705-723 */

extern const char* const LIVERY_NAME[LIVERY_COUNT];

/* The cartridge's GDI body ramp, ROM 0x98F30 entries 16..31, transcribed from the decode
   every shipped pack holds rather than from the ROM: these sixteen are the GDI side of
   thirty-two of the pack's forty-six house pairs, they are distinct, and they are what a
   house texel is RECOGNISED by. */
static const unsigned char KEY_BAND[16][3] = {
    {247,214,123},{222,189,107},{197,173, 90},{181,148, 82},
    {140,115, 58},{ 99, 74, 33},{ 58, 41, 16},{ 16,  8,  0},
    {197,173, 99},{173,156, 82},{148,140, 74},{123,115, 66},
    {107, 99, 58},{ 90, 82, 41},{ 74, 66, 33},{ 58, 49, 25}
};

extern const unsigned char LIVERY_BAND[LIVERY_COUNT][16][3];

/* Which PlayerColorType a house wears, keyed by HouseTypeClass::IniName, which is the
   same string SimObject::house carries. EMPTY outside a skirmish, and that is the whole
   safety of this change: a campaign resolves nothing and every consumer below falls
   through to the side test it has always used. */
extern std::map<std::string, int> g_liveryOf;
extern std::map<std::string, unsigned> g_liveryFactionOf;
extern bool g_teamColours;      /* --noteamcolours puts the two-livery look back */

static int livery_of_house(const char* house)
{
    if (!g_teamColours || !house || !house[0]) return -1;
    std::map<std::string, int>::const_iterator it = g_liveryOf.find(house);
    return (it == g_liveryOf.end()) ? -1 : it->second;
}

#endif /* EYES_DECL_BASE_H */
