/* oc3d_internal.h -- what the parts of the program (opencnc3d.cpp and oc3d_*.cpp) share.
 *  Everything is in the namespace oc3d, so no name here can meet one of the renderer's. */
#ifndef OC3D_INTERNAL_H
#define OC3D_INTERNAL_H

#include <cmath>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <exception>   /* the terminate handler below: one log line instead of a silent exit */
#include <string>
#include <vector>
#include <algorithm>
#ifdef _WIN32
/* _dup2 and _fileno, for pointing stdout at the same open file description as stderr
   when the log file is opened at the top of main. */
#include <io.h>
/* _mkdir, for Red Alert's own save folder inside the per-user one */
#include <direct.h>
/* _getpid, for the temporary name a carried-over file is copied under */
#include <process.h>
#if defined(OPENCNC3D_DIAGNOSTIC_APP)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
#endif
/* stat and a directory walk, for userdir_carry_over and settings_carry_over. mingw
   ships both headers, so neither is platform-specific. errno and time for the same
   copies: a name already taken, and a temporary file left behind. */
#include <sys/stat.h>
#include <dirent.h>
#include <errno.h>
#include <time.h>

#include <SDL.h>
#define GL_SILENCE_DEPRECATION 1
#ifdef __APPLE__
#include <OpenGL/gl.h>
#else
#include <GL/gl.h>
#endif
/* CMD+F / ALT+ENTER, and the --fullscreen flag that starts there.
   OUTSIDE the __APPLE__ branch, and that is the whole point: it landed inside it, so
   the Windows build never saw fs_start_fullscreen while the two lines that USE it are
   unconditional, and opencnc3d.cpp failed to compile for Windows with the Mac build green.
   The header itself says both keys are accepted on both platforms; it was only the
   include that was Mac-only. */
#include "fullscreen.h"

#include "cnc_game.h"
/* The build number. Generated from the VERSION file by tools/version.sh before every
   compile, so the number on the menu plate and the number on the release tag cannot
   drift apart. */
#include "opencnc3d_build.h"
/* OUTSIDE the extern "C" block below, deliberately: it pulls in SDL.h, and SDL's
   headers manage their own linkage. Nesting them inside another extern "C" is the
   kind of thing one toolchain forgives and the next one does not. */
#include "../menu/enhanced_menu.h"
#include "../menu/map_import_ui.h"
#include "userdir.h"   /* the per-user folder's name, said once */
#include "log_keep.h"  /* the last session's log kept, and a crash noticed */
extern "C" {
#include "dosmenu_shell.h"
#include "dosops.h"
#include "doslobby.h"
#include "dosmp.h"
#include "../net/netmatch.h"
#include "../net/netbeacon.h"
#include "../menu/mpbrowse.h"
#include "../net/roomcode.h"
#include <dlfcn.h>
#ifndef _WIN32
#include <sys/stat.h>
#include <unistd.h>
#endif
#include "../game/dossave.h"
#include "audioboot.h"
#include "campaign.h"
#include "campaign_progress.h"
#include "remote_play.h"
#include "../video/movieplay.h"
#include "../video/moviesnd.h"
}
#include "module_switches.h"

namespace oc3d {

enum AppState { APP_MENU, APP_SIDESELECT, APP_BRIEF, APP_GAME, APP_WINLOSE,
                APP_SCORE, APP_MAPSEL, APP_DONE };

#define SPECOP_FUNPARK_LAST 5
#define SPECOP_TESTMAP_SCEN "SCG90EA"
#define RA_SK_COUNTRIES 8
#define RA_SK_COLOURS 8
#define RA_ENHANCED_LEGAL \
    "OpenCNC3D is an unofficial fan project, not affiliated with or endorsed by Electronic Arts.\n" \
    "Command & Conquer: Red Alert is a trademark of Electronic Arts Inc. Created by freschism"
#define LOBBYSEAT_MAP    "SCM01EA"
#define LOBBYSEAT_ROOM   4
#define LOBBYSEAT_COLOUR 5
#define LOBBYSEAT_START  3   /* zero based: the fourth start position */
#define LOBBYSEAT_STEPS  48
#define MP_SCREEN_IDLE 400
#define RSS_MAX_ROUNDS 64
#define RSS_GROWTH_LIMIT_KIB 6000

struct CampaignPlace {
    int  active;
    int  ants;          /* the secret chain: Red Alert's four ant missions, or in
                           Tiberian Dawn the five Funpark (dinosaur) missions */
    int  side;          /* 0 GDI, 1 Nod                        */
    int  scenario;      /* 1..15                               */
    char dir;           /* 'E' / 'W'                           */
    char var;           /* 'A'..'C'                            */
};
struct LentPlayer { SDL_Window* win; CncAudio* au; };

/* ------------------------------------------------------------------------------ *
 *  SPECIAL OPS.
 *
 *  Every scenario that is NOT part of the fifteen-mission GDI run or the thirteen
 *  mission Nod run: the cartridge's own extras (its scenario table at ROM 0x20EB80
 *  lists SCG30EA, SCB21EA and SCB22EB outside the campaign, and the ROM carries
 *  briefing text for SCG30EA and SCB22EB), and the fifteen from the 1996 Covert
 *  Operations disc. The rule is the scenario NUMBER, because that is what separates
 *  them in the cartridge's own directory: campaign missions are 01..15, everything
 *  above 19 is not in the run.
 *
 *  A mission is listed only if BOTH its INI and its pack are installed. A row the
 *  player can select and cannot play is worse than a row that is not there.
 *
 *  The NAME comes from the INI's [Basic] Name=. The Covert Operations INIs carry one;
 *  the cartridge-side INIs do not, and no string table we have found holds their
 *  titles, so those rows show their scenario code. Recorded as a known gap.
 * ------------------------------------------------------------------------------ */
struct SpecOp {
    std::string scen;
    std::string pack;
    std::string name;
    /* The skirmish maps carry three more facts, because the lobby prints them and one
       of them decides how many opponents the map can seat. See skirmish_map_facts. */
    std::string theater;
    int w, h, starts;
    /* THE LIST IS FILED, not flat: by faction first, the way the cartridge's own
       FACTION SELECTION screen sits in front of its SPECIAL OPS, and then by where the
       mission came from. `group` is one of SPECOP_G_*; a row with `header` set is the
       heading a section starts with and carries no scenario at all. */
    int group;
    int header;
    /* A RALLY COURSE (SK_COURSE_*): its INI has a [Rally] section, and Loop=1 there makes
       it a circuit. Read by skirmish_map_facts; it decides which game mode lists the map. */
    int course;
    /* WHERE THE STARTS ARE, for the lobby's preview of a map with no baked picture (a user
       map): the playable rectangle's corner and each start waypoint's cell, read by
       skirmish_map_facts. startCell[k] < 0 is a slot the map leaves empty. */
    int mx, my, version;
    int startCell[8];
    /* THE PACK IS BORROWED: the row plays on another mission's pack of its own theater,
       re-skinned from its own .BIN and .HGT at boot, as a user map does. */
    int borrowed;
    SpecOp() : w(0), h(0), starts(0), group(0), header(0), course(0), mx(0), my(0), version(0),
               borrowed(0)
    { for (int k = 0; k < 8; k++) startCell[k] = -1; }
};

/* WHERE EACH MISSION CAME FROM, which is how the list is filed.
 *
 * Two sources and one bin, and the section order on screen is faction first: GDI's two
 * sections, then Nod's two, then the test scenarios of both sides together at the
 * bottom.
 *
 *   COVERT   the 1996 Covert Operations disc: fourteen of the fifteen it carried
 *            (thirteen have terrain on the cartridge; SCB30EA does not and cannot be
 *            offered), the rows whose INIs ship a [Basic] Name=. Its scenario 21,
 *            SCB21EA, is filed with the cartridge's extras instead (see SPECOP_TITLES).
 *   N64      the cartridge's own extras: the four Special Ops of its roster (three
 *            with a briefing in the ROM's text bank), and the five PlayStation-era Special Ops
 *            the cartridge reuses. Anything found on disk that this table does not
 *            know is filed here too, because the cartridge's asset directory is where
 *            an unknown non-campaign scenario would have come from.
 *   TEST     the ROM's own development table at 0x223B00 (DYNAMIC: SCG73EA, SCG74EA;
 *            STATIC: SCB70EA), SCG32EA which is byte for byte SCG73EA's layout, the two
 *            campaign-flow variants SCG71EB and SCG72EA, and the renderer's own Test
 *            Map SCG90EA, which is always the last row.
 *
 * SCG74EA is filed as a test scenario although its INI names it "Blindsided": it is the
 * Blindsided map with GDI 1's flow bolted on (Action=LANDING, Win=CONSYARD, Brief=GDI1,
 * Percent=0) and the ROM lists it under DYNAMIC beside SCG73EA. The Name= still wins
 * for the row's title; the heading and the code say what it is.
 *
 *   FUNPARK  the five dinosaur missions, SCJ01EA..SCJ05EA, which only the 1995 MS-DOS
 *            disc carries (GENERAL.MIX; tools/heightmap-viewer/export_dos.py installs
 *            them). 1995 reached them only through the "funpark" command-line switch,
 *            then its side plate, then the five in order; here they are a section of
 *            their own after Nod's, and a row starts that chain from its own mission
 *            (see g_funparkStart). */
enum { SPECOP_G_COVERT = 0, SPECOP_G_N64 = 1, SPECOP_G_TEST = 2, SPECOP_G_FUNPARK = 3 };

typedef struct RaSkMap {
    std::string scen;      /* SCM01EA: what the engine is started on                 */
    std::string name;      /* [Basic] Name=, "Coastal Influence (4-6)"                */
    std::string theater;   /* SNOW or TEMPERATE                                       */
    std::string preview;   /* ra3d/previews/SCM01EA.png, or empty                     */
    int x, y, w, h;        /* the playable rectangle, in cells                        */
    int starts;            /* start positions: the most players the map seats         */
    bool user = false;      /* imported map in the module's user_maps folder */
    std::string pic;        /* its importer's picture, <code>.preview.ppm, or empty    */
    /* Start k's cell (y * 128 + x), in the order the engine numbers starts, which is the
       number a seat's start (RaSkSeat::start, GameOpts::start_wp) names. */
    std::vector<int> start_cell;
} RaSkMap;

typedef struct RaSkSeat {
    int country;           /* 0..7, RA_SK_COUNTRY                                     */
    int colour;            /* 0..7, RA_SK_COLOUR; no two seats share one              */
    int team;              /* zero based; seats on one team are allies                */
    int mode;              /* exact lobby seat mode, preserving empty/blocked gaps */
    int level;             /* per-seat behavior: Easy / Normal / Hard / Expert */
    int ai;                /* 1 a computer player; seat 0 is the person at the screen */
    int start;             /* a start position index, or -1 for the engine to deal one */
    char name[12];         /* empty: PLAYER or COMPUTER                               */
} RaSkSeat;

typedef struct RaSkirmish {
    int map;               /* index into g_raSkMaps                                   */
    int players;           /* seats in play, 2..8, seat 0 first                       */
    RaSkSeat seat[8];
    int credits;           /* starting credits                                        */
    int tech;              /* tech level, 1..10                                       */
    int ore;               /* 1 ore and gems grow back                                */
    int crates;            /* 1 bonus crates                                          */
    int bases;             /* 1 everyone starts with an MCV                           */
    int shroud_regrow;     /* 1 the shroud grows back over unwatched ground           */
    int short_game;        /* 1 defences and walls do not keep a player alive         */
    int superweapons;      /* 1 superweapons may be built                             */
    int units;             /* starting units beside the MCV                           */
    int seed;              /* the match's random seed; 0 lets the engine choose       */
    int ctf;               /* 1 capture the flag                                      */
    int ai_difficulty;     /* the computer players: 0 easy, 1 normal, 2 hard          */
} RaSkirmish;

/* Red Alert's [Basic] flags decide whether a win shows the score/map screens
   or continues directly into a second part of the same scenario. In particular,
   Allied 10A has SkipScore=yes and SkipMapSelect=yes and continues as 10B. */
typedef struct RaCampaignFlags {
    int skip_score, skip_map, one_time, end_game;
} RaCampaignFlags;

/* oc3d_options.cpp: the command line and the test hooks */
extern int g_flowTest;
extern int g_matchShot;
extern int g_backToBrowser;
extern int g_flowRounds;
extern int g_movieBound;
extern const char* g_skirmishCfg;
extern const char* g_controlsCfg;
extern int g_harnessTicks;
extern int g_harnessWin;
extern int g_harnessRounds;
extern const char* g_shotDir;
extern int g_harnessFails;
extern int g_hiddenWin;
extern int g_remotePlay;
extern const char* g_visualsShot;
extern const char* g_menuShot;
extern double g_menuBench;
extern const char* g_menuBenchDir;
extern const char* g_introShot;
extern const char* g_loadMenuShot;
extern const char* g_bootFailShot;
extern const char* g_lobbyShot;
extern const char* g_specopsShot;
extern const char* g_harnessScen;
extern int g_harnessLoad;
extern const char* g_harnessUserMap;
extern const char* g_mpShot;
extern int g_mpAddrTest;
extern int g_mpClickTest;
extern int g_mpSortTest;
extern int g_mpSortClick;
extern const char* g_mpPrefsPath;
extern const char* g_mpPrefsRead;
extern int g_mpPing;
extern const char* g_mpPingDirectLog;
extern const char* g_mpPingRelayedLog;
extern const char* g_mpPingShot;
extern int g_mpPublic;
extern int g_mpClickHost;
extern int g_lobbyPlay;
extern int g_mpPlay;
extern int g_mpHost;
extern int g_mpJoin;
extern const char* g_mpMap;
extern int g_mpBots;
extern int g_mpMyHouse;
extern int g_mpMyColour;
extern int g_mpScreenStart;
extern int g_mpWaitMs;
extern const char* g_mpName;
extern const char* g_mpRelay;
extern unsigned short g_mpRelayPort;
extern const char* g_mpRoom;
extern int g_mpFromList;
extern const char* g_mpPass;
extern int g_lobbyHostMs;
extern int g_lobbyJoinMs;
extern const DMS_LobbyStep LOBBY_SCRIPT[59];
extern const DMS_LobbyStep ENHANCED_LOBBY_SCRIPT[37];
extern DMS_LobbyProbe g_lobbyProbe;
extern DMS_LobbyStep g_mpScreenScript[MP_SCREEN_IDLE + 2];
extern int g_visualsFirst;
extern int g_wantClassic;
int mp_lobby_from_match(SK_Lobby* out);
void mpplay_grab(void* user);
int shell_automated(void);
std::vector<DMS_LobbyStep> enhanced_lobby_script_in_mode(int mode);

/* oc3d_campaign.cpp: the campaign */
extern CampaignPlace g_camp;
extern int g_funparkStart;
extern int g_raHarnessSide;
extern int g_raFlowStart;
extern int g_raFlowRealWin;
extern int g_tdFlowStart;
extern char g_tdFlowVar;
extern char g_raScen[12];
extern LentPlayer g_lentPlayer;
int app_match_score(Camp* camp, const MatchStats* ms);
void ra_menu_flags(DMS* menu);
void camp_scen_name(char* out, size_t n);
void camp_ini_movies(const char* dir, const char* scen,
                     char* intro, char* brief, char* action, size_t n);
RaCampaignFlags ra_campaign_flags(const char* dir, const char* scen);
int shell_play_movie(void* user, const char* name);
int camp_movie(SDL_Window* win, CncAudio* au, const char* name);
void ra_expansions_scan(void);
bool ra_ant_scenario(const char* scen);
bool ra_ants_installed(void);
void ra_ants_scan(void);

/* oc3d_maps.cpp: maps and missions */
extern std::vector<SpecOp> g_specops;
extern std::vector<DO_Mission> g_specopsRows;
extern std::vector<SpecOp> g_skirmish;
extern std::vector<SK_Map> g_skirmishMaps;
extern int g_ra3dPreview;
extern const char* g_importMap;
extern const char* g_importUi;
extern const char* g_importShots;
extern int g_importCatalog;
extern const char* g_importTdDir;
extern const char* g_importRaDir;
extern const DMS_MapImportHooks IMPORT_HOOKS;
extern bool g_loadWidthRefused;
extern size_t g_skirmishUserFrom;
extern std::vector<SpecOp> g_usermaps;
extern std::vector<DO_Mission> g_usermapRows;
extern std::vector<DO_Mission> g_raUsermaps;
void specops_scan(const char* dir);
const char* base_dir(const char* fallback);
int import_run(const char* path, DMS_MapImportInfo* out,
               void (*progress)(void*, int, const char*), void* context);
std::vector<std::string> usermap_codes(const char* dir);
const char* ra_brain_path(void);
int load_slot_prepare(GameOpts* opt, int slot);
const char* ini_value(const char* p, const char* key);
bool usermap_is_multi(const char* path);
const char* theater_donor_pack(const char* path);
void usermaps_scan(const char* dir);
void ra_usermaps_scan(void);
const unsigned char* usermap_picture(const std::string& path, short* w, short* h);
void skirmish_scan(const char* dir);
SK_Prev* skirmish_previews(void);

/* oc3d_skirmish.cpp: skirmish and multiplayer matches */
extern const char* const RA_SK_COUNTRY[RA_SK_COUNTRIES];
extern const char* const RA_SK_COLOUR[RA_SK_COLOURS];
extern std::vector<RaSkMap> g_raSkMaps;
extern char g_raSkirmishScen[12];
extern int g_raSkirmishRan;
extern int g_raSkirmishRounds;
void lobby_report_seats(const SK_Lobby* lob);
unsigned mp_brain_abi(const char* dylib);
int mp_map_index(const char* scen);
unsigned mp_scen_hash(const char* dir, const char* scen);
void mp_install_map_hasher(const char* missiondir);
NmSetup* mp_build_setup(NmSetup* out, const SK_Lobby* lob, const MP_State* mp,
                        const char* missiondir, unsigned* scen_out);
void skirmish_apply(GameOpts* opt, const SK_Lobby* lob);
int ra_sk_country_soviet(int country);
int ra_skirmish_maps(const char* module);
void ra_sk_map_starts(SK_Map* r, const RaSkMap& m);
void ra_skirmish_defaults(RaSkirmish* s);
void ra_engine_opts(GameOpts* opt, const char* scen);
int ra_skirmish_apply(GameOpts* opt, const RaSkirmish* s);
void ra_lobby_scan(void);
void lobby_scan(const char* dir);
const char* lobby_mission_dir(const char* dir);
const char* lobby_brain(const char* dylib);
void ra_lobby_defaults(SK_Lobby* lob, const GameOpts* o);
void ra_lobby_apply(GameOpts* opt, const SK_Lobby* lob);

/* oc3d_debrief.cpp: the end of a match */
extern int g_debriefNoWait;
extern DMS* g_debriefMenu;
int debrief_enhanced(void);
int match_debrief(Camp* camp, const MatchStats* ms);

/* oc3d_harness.cpp: measuring */
extern long g_rssAfterRound[RSS_MAX_ROUNDS];
long heap_kib(void);
long phys_kib(void);
long res_kib(void);
void harness_click(int x, int y);
void shot(SDL_Window* win, const char* name);
unsigned long long frame_digest(SDL_Window* win, double* ink);
void gl_probe(SDL_Window* win, const char* when);

/* oc3d_files.cpp: the log and the player's files */
extern LogKeep g_logKeep;
extern int g_logKept;
extern const char* g_crashNoticeShot;
void opencnc3d_terminate_handler(void);
const char* app_log_dir_override(void);
void app_log_opened(void);
int app_crash_notice(SDL_Window* win, const char* dospack);
void carry_mkdir(const char* path);
int userdir_carry_over(const char* pref, char* source, size_t source_size);
int userdir_carry_test(const char* base_arg);
int ra_saves_carry_over(const char* pref, const char* radir);
int settings_carry_over(void);
bool shell_direct_ra_install(int argc, char** argv);
void shell_select_ra(DMS_Config& mcfg, const char*& intro_file);

/* oc3d_selftest_mp.cpp and oc3d_selftest_screens.cpp: each answers the exit code */
int selftest_mp_addr(SDL_Window* win, SDL_GLContext ctx, DMS& menu);
int selftest_mp_sort(SDL_Window* win, SDL_GLContext ctx, DMS& menu);
int selftest_mp_prefs_read(SDL_Window* win, SDL_GLContext ctx, DMS& menu);
int selftest_mp_sort_click(SDL_Window* win, SDL_GLContext ctx, DMS& menu);
int selftest_mp_ping(SDL_Window* win, SDL_GLContext ctx, DMS& menu);
int selftest_mp_click(SDL_Window* win, SDL_GLContext ctx, DMS& menu, GameOpts& opt);
int selftest_mp_shot(DMS& menu, GameOpts& opt);
int selftest_import_ui(SDL_Window* win, DMS& menu, GameOpts& opt);
int selftest_specops_shot(SDL_Window* win, SDL_GLContext ctx, DMS& menu, GameOpts& opt, CncAudio* au);
int selftest_lobby_shot(SDL_Window* win, SDL_GLContext ctx, DMS& menu, GameOpts& opt, CncAudio* au);
int selftest_lobby_seats(SDL_Window* win, SDL_GLContext ctx, DMS& menu, GameOpts& opt, CncAudio* au);
int selftest_match_shot(SDL_Window* win, Camp& camp);

}  // namespace oc3d

#endif
