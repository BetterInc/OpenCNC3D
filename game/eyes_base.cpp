/* eyes_base.cpp -- start-up notes, sound cues and the light on the ground.
   One part of the game view; eyes_internal.h declares what the parts share. */
#include "eyes_internal.h"

int g_vpOffX = 0, g_vpOffY = 0;

void cnc_screen_viewport(int w, int h)
{
    glViewport(g_vpOffX, g_vpOffY, w, h);
    if (g_vpOffX || g_vpOffY) {
        glScissor(g_vpOffX, g_vpOffY, w, h);
        glEnable(GL_SCISSOR_TEST);
    } else {
        glDisable(GL_SCISSOR_TEST);
    }
}

int g_gunGraphicsBeforeMatch = -1;
int g_netSpeed = NM_DEFAULT_SPEED;
int g_brainStride = 128;
const char* volatile g_bootStage = "not started";

void address_space_note(const char* lead)
{
#ifdef _WIN32
    MEMORYSTATUSEX ms;
    memset(&ms, 0, sizeof ms);
    ms.dwLength = sizeof ms;
    if (!GlobalMemoryStatusEx(&ms)) return;
    /* (K32GetProcessMemoryInfo is kernel32's own export, so no psapi.dll is needed) */
    typedef BOOL (WINAPI *ProcMem)(HANDLE, PROCESS_MEMORY_COUNTERS*, DWORD);
    PROCESS_MEMORY_COUNTERS_EX pm;
    memset(&pm, 0, sizeof pm);
    pm.cb = sizeof pm;
    const HMODULE k32 = GetModuleHandleA("kernel32.dll");
    const ProcMem procMem = k32 ? (ProcMem)(void*)GetProcAddress(k32, "K32GetProcessMemoryInfo") : NULL;
    const bool own = procMem && procMem(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS*)&pm, sizeof pm);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION job;
    memset(&job, 0, sizeof job);
    unsigned long long cap = 0;
    if (QueryInformationJobObject(NULL, JobObjectExtendedLimitInformation, &job, sizeof job, NULL)) {
        if (job.BasicLimitInformation.LimitFlags & JOB_OBJECT_LIMIT_PROCESS_MEMORY)
            cap = (unsigned long long)job.ProcessMemoryLimit;
        if ((job.BasicLimitInformation.LimitFlags & JOB_OBJECT_LIMIT_JOB_MEMORY)
            && (!cap || (unsigned long long)job.JobMemoryLimit < cap))
            cap = (unsigned long long)job.JobMemoryLimit;
    }
    char mine[160];
    mine[0] = 0;
    if (own)
        snprintf(mine, sizeof mine, "; this process %llu MB committed, %llu MB in memory",
                 (unsigned long long)(pm.PrivateUsage >> 20),
                 (unsigned long long)(pm.WorkingSetSize >> 20));
    char limit[96];
    limit[0] = 0;
    if (cap)
        snprintf(limit, sizeof limit, "; limited to %llu MB of commit", cap >> 20);
    /* (the page file's room to grow, as last read; nothing is read again here) */
    char grow[64];
    grow[0] = 0;
    if (lowmem_last_growable())
        snprintf(grow, sizeof grow, "; the page file can grow %llu MB", lowmem_last_growable() >> 20);
    fprintf(stderr, "%s: commit %llu MB free of %llu MB; memory %llu MB free of %llu MB%s%s%s\n",
            lead,
            (unsigned long long)(ms.ullAvailPageFile >> 20),
            (unsigned long long)(ms.ullTotalPageFile >> 20),
            (unsigned long long)(ms.ullAvailPhys >> 20),
            (unsigned long long)(ms.ullTotalPhys >> 20), mine, limit, grow);
#else
    (void)lead;
#endif
}

char g_bootRefusal[512] = "";

void boot_refuse(const char* fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(g_bootRefusal, sizeof g_bootRefusal, fmt, ap);
    va_end(ap);
    fprintf(stderr, "BOOTFAIL|%s\n", g_bootRefusal);
    fflush(stderr);
}

const char* game_boot_refusal(void) { return g_bootRefusal; }

CNC_Init_t         BrainInit;
CNC_Config_t       BrainConfig;
CNC_Start_Custom_t BrainStart;
CNC_Start_RA_Mission_t BrainStartRAMission;
void (*BrainRestoreCarryover)(const CarryoverObjectStruct*);
void (*BrainCaptureCarryover)(void);
void (*BrainSetSeed)(int);
void (*BrainSetComputerDifficulty)(int);
void (*BrainSetAIDifficulties)(const unsigned char*, int);
unsigned int (*BrainAIPolicy)(void);
unsigned int (*BrainAIStateHash)(void);
void (*BrainSetGunGame)(bool, int);
bool (*BrainGunChrono)(uint64, int, int);
int (*BrainGunOffer)(uint64, const char**, const char**);
bool (*BrainGunChoose)(uint64, int, int);
unsigned (*BrainGunHash)();
const char* (*BrainGunStanding)(uint64, int*, unsigned*, bool*);
bool (*BrainGunDodge)(uint64);
int (*BrainGaHeld)(uint64);
bool (*BrainGaUse)(uint64, int, int, int, const int16_t*);
unsigned (*BrainGaFlags)(uint64, int, int);
int (*BrainGaEffects)(uint64, GunEffect*, int);
int (*BrainGaTimers)(uint64, int32_t*, int32_t*);
bool (*BrainGaGrant)(uint64, int);
int (*BrainAIDiagnostics)(char*, int);
CNC_Add_Mod_Path_t BrainAddModPath;
OpenCNC3D_SetCampaignDifficulty_t BrainSetCampaignDifficulty;
CNC_Set_MP_t       BrainSetMP;
CNC_Get_State_t    BrainGetState;
int (*BrainBuildPotential)(uint64, OpenCNC3D_BuildPotentialEntry*, int);
CNC_Advance_t      BrainAdvance;
OpenCNC3D_Dump_t       BrainDump;
int (*BrainDumpBuffer)(char*,int,int);
OpenCNC3D_SetLockstep_t BrainSetLockstep;
OpenCNC3D_DrainEvents_t BrainDrainEvents;
OpenCNC3D_PostEvent_t   BrainPostEvent;
OpenCNC3D_EventABI_t    BrainEventABI;
CNC_Sidebar_t      BrainSidebar;
CNC_SuperWeapon_t  BrainSuperWeapon;
CNC_Structure_t    BrainStructureReq;
CNC_Debug_t        BrainDebug;
OpenCNC3D_SetInvincible_t BrainSetInvincible;
OpenCNC3D_GrantSupers_t BrainGrantSupers;
OpenCNC3D_SetBuildAnywhere_t BrainSetBuildAnywhere;
OpenCNC3D_SetFreeInfantry_t BrainSetFreeInfantry;
OpenCNC3D_SetFunparkSide_t BrainSetFunparkSide;
OpenCNC3D_FunparkState_t BrainFunparkState;
bool g_funparkMode = false;

void funpark_arm(bool ra, bool skirmish, const char* scen)
{
    if (ra || skirmish || !scen || strlen(scen) < 3 || (scen[2] != 'J' && scen[2] != 'j'))
        return;
    const int nod = camp_saved_side() ? 1 : 0;
    if (BrainSetFunparkSide) BrainSetFunparkSide(nod);
    fprintf(stderr, "funpark: %s is a Funpark mission, played as %s\n", scen,
            BrainSetFunparkSide ? (nod ? "Nod" : "GDI") : "GDI (an older brain cannot take a side)");
}

/* After the start: what the engine made of it, read back, so a run with no script (the
   shell's) still says whether the mission came up in Funpark mode and as which side. */
void funpark_report(bool ra, const char* scen)
{
    g_funparkMode = false;
    if (ra || !BrainFunparkState || !scen) return;
    const int st = BrainFunparkState();
    g_funparkMode = (st & 1) != 0;
    if (!(st & 3) && (strlen(scen) < 3 || (scen[2] != 'J' && scen[2] != 'j'))) return;
    fprintf(stderr, "funpark: %s started with jurassic=%d thingies=%d actlike=%s "
                    "buildlevel=%d\n", scen, st & 1, (st >> 1) & 1,
            (st & 4) ? "Nod" : "GDI", (st >> 16) & 0xFF);
}

OpenCNC3D_SetFastShells_t BrainSetFastShells;
OpenCNC3D_SetWallFill_t BrainSetWallFill;
OpenCNC3D_GapRadius_t BrainGapRadius;
OpenCNC3D_WeaponRange_t BrainWeaponRange;
OpenCNC3D_ForceVerdict_t BrainForceVerdict;
OpenCNC3D_PlayerToAI_t BrainPlayerToAI;
OpenCNC3D_PlayerIsAI_t BrainPlayerIsAI;
OpenCNC3D_PlayerBlowup_t BrainPlayerBlowup;
OpenCNC3D_ProximityOk_t BrainProximityOk;
OpenCNC3D_SpringTrigger_t BrainSpringTrigger;
OpenCNC3D_SpawnAnim_t BrainSpawnAnim;
OpenCNC3D_ForceFire_t BrainForceFire;
OpenCNC3D_HurtObject_t BrainHurtObject;
OpenCNC3D_SellUnit_t BrainSellUnit;
OpenCNC3D_StoreOre_t BrainStoreOre;
OpenCNC3D_TriggerInfo_t BrainTriggerInfo;
OpenCNC3D_SetRally_t BrainSetRally;
OpenCNC3D_GetRally_t BrainGetRally;
CNC_Handle_Input_t    BrainInput;
CNC_SaveLoad_t        BrainSaveLoad;
int (*BrainLoadRefusal)(unsigned int* found, unsigned int* expected);
bool g_loadFormatRefused = false;
CNC_Select_Object_t   BrainSelect;
CNC_Select_Object_t   BrainBandSelect;
int (*BrainFireVisDump)(void);
CNC_Clear_Sel_t       BrainClearSel;
bool (*BrainBandDone)(uint64, int);
CNC_Select_Object_t   BrainBandWouldTake;
bool (*BrainBandBegin)(uint64);
CNC_CtrlGroup_t       BrainCtrlGroup;
CNC_Unit_Request_t    BrainUnitReq;
OpenCNC3D_Cell_To_Pixel_t BrainCellToPixel;
OpenCNC3D_Get_View_t      BrainGetView;
OpenCNC3D_Dump_Sel_t      BrainDumpSel;
OpenCNC3D_Sel_Info_t      BrainSelInfo;
OpenCNC3D_Probe_t         BrainProbe;
char g_bootScen[12] = "";
char g_bootPack[24] = "";
int  g_bootBuild = 0;
int (*g_moviePlay)(void* user, const char* name) = NULL;
void* g_movieUser = NULL;
bool g_verbose = false;
int  g_vsyncMode = 1;
bool g_vsyncCLI = false;
int  g_vsyncApplied = -99;
bool g_fxPresetNamed = false;
bool g_fxDisplayPresetLoaded = false;
CncAudio* g_au = NULL;
bool g_raAudio = false;
bool g_raModule = false;
bool g_raMapStale = false;

/* THE NAME OF AN OBJECT ON THE MAP, for the unit card and the placement caption. The same
   as sb_title_for (cnc_sidebar.h) with one exception the engine makes by scenario: in
   Tiberian Dawn's scenario 3 the Technology Center is called "Prison"
   (BuildingTypeClass::Full_Name, bdata.cpp), because it is the building Nod mission 3 is
   about. The renderer cannot ask Full_Name (it returns a text id, and the DLL never sets up
   Text_String), so the rule is repeated here.
   The scenario number is read from the mission name by the same pattern the brain uses when
   it starts a custom instance (Apply_Campaign_Scenario_Name, dllinterface.cpp): SC, G or B,
   two digits from 01 to 15, E or W, and a variant A to C. Any other name runs as scenario 1
   in the engine, so it keeps "Technology Center" here too. A save is always loaded into the
   mission it was written in, so g_bootScen names the mission whose objects are shown. */
int td_scenario_number(void)
{
    const char* n = g_bootScen;
    char up[8];
    int i;
    for (i = 0; i < 7 && n[i]; i++)
        up[i] = (n[i] >= 'a' && n[i] <= 'z') ? (char)(n[i] - 'a' + 'A') : n[i];
    up[i] = 0;
    const bool campaign = i == 7 && n[7] == 0 && up[0] == 'S' && up[1] == 'C'
        && (up[2] == 'G' || up[2] == 'B') && up[3] >= '0' && up[3] <= '9'
        && up[4] >= '0' && up[4] <= '9' && (up[5] == 'E' || up[5] == 'W')
        && up[6] >= 'A' && up[6] <= 'C';
    const int number = campaign ? (up[3] - '0') * 10 + (up[4] - '0') : 0;
    return (number >= 1 && number <= 15) ? number : 1;
}

void lang_apply_audio(void)
{
    if (!g_au) return;
    lang_set_root(cnc_audio_dosdata(g_au));
    const char* d = lang_dir();
    const int n = cnc_audio_set_language(g_au, d);
    printf("LANG|voices|lang=%s|pack=%s|archives=%d\n", g_langCode, d ? d : "-", n);
    /* and one name from its table, the Power Plant's, to show the text follows */
    for (int i = 0; d && !g_raModule && i < DOSNAMES_COUNT; i++)
        if (!strcmp(DOSNAMES[i].asset, "NUKE"))
            printf("LANG|names|NUKE=%s|english=%s\n", lang_txt(DOSNAMES[i].txt) ? lang_txt(DOSNAMES[i].txt) : "-",
                   DOSNAMES[i].title);
    fflush(stdout);
}

void game_set_audio(struct CncAudio* au)
{
    if (au != g_au) { rain_audio_stop(); ambience_free(); }
    g_au = (CncAudio*)au;
    lang_install_hooks(); /* Main-menu text follows the saved choice from first draw. */
    lang_apply_audio();
}

bool g_dumpsound = false;
const char* g_theme = NULL;
long g_sfxAsked = 0, g_sfxPlayed = 0;
long g_voxAsked = 0, g_voxPlayed = 0;
GameOverInfo g_gameOver;
int g_gunWinnerSeat = -1;
GunLaunchPuzzle g_gunLaunch = {};
bool g_gunLocal = false;
bool g_gunOnCourse = false;

const GameOverInfo* game_over_info(void) { return &g_gameOver; }

int g_simTicks = 0;
bool g_verdictSpoken = false;

void verdict_speak(void)
{
    const char* line = g_raAudio ? (g_gameOver.win ? "MISNWON1.AUD" : "MISNLST1.AUD")
                                 : (g_gameOver.win ? "ACCOM1.AUD" : "FAIL1.AUD");
    if (!g_au) return;
    if (g_dumpsound)
        printf("SOUND|verdict|%s|%s\n", line, g_verdictSpoken ? "dropped-duplicate" : "played");
    if (g_verdictSpoken) return;
    g_verdictSpoken = true;
    cnc_audio_reset_speech(g_au);
    cnc_audio_play_named(g_au, line, MIX_BUS_SPEECH, MIX_UNITY, 0, 255);
}

int g_fundsTick = 0;
int g_fundsSaid = -1;
int g_fundsPending = -1;
char g_fundsPendingName[16] = "";

/* Offer the held cue to the speech queue. Once at the click and once per engine tick. */
void funds_cue_try(void)
{
    if (g_fundsPending < 0) return;
    if (!g_au || g_raAudio || g_fundsTick < g_fundsPending) { g_fundsPending = -1; return; }
    if (cnc_audio_on_speech(g_au, FUNDS_CUE_VOX) >= 0) {
        if (g_dumpsound)
            printf("SOUND|eva|%d|NOCASH1|played|by=click|item=%s|waited=%d\n", FUNDS_CUE_VOX,
                   g_fundsPendingName, g_fundsTick - g_fundsPending);
        g_fundsSaid = g_fundsTick;
        g_fundsPending = -1;
        fflush(stdout);
        return;
    }
    if (g_fundsTick - g_fundsPending >= FUNDS_CUE_WAIT) {
        if (g_dumpsound)
            printf("SOUND|eva|%d|NOCASH1|dropped-busy|by=click|item=%s|waited=%d\n",
                   FUNDS_CUE_VOX, g_fundsPendingName, g_fundsTick - g_fundsPending);
        g_fundsPending = -1;
        fflush(stdout);
    }
}

/* SbHooks::NoFunds. The FUNDSCUE line is printed whether or not sound is on, so a run with
   --nosound can still show the decision the sidebar made. */
void ui_no_funds(const char* name, long long money, int owed)
{
    const char* what = funds_quiet() ? "quiet" : (g_fundsPending >= 0 ? "waiting" : "ask");
    printf("FUNDSCUE|%s|item=%s|money=%lld|owed=%d|tick=%d\n", what, name ? name : "-",
           money, owed, g_fundsTick);
    fflush(stdout);
    if (strcmp(what, "ask") != 0) return;
    snprintf(g_fundsPendingName, sizeof g_fundsPendingName, "%s", name ? name : "-");
    g_fundsPending = g_fundsTick;
    funds_cue_try();
}

void ev_cb(const EventCallbackStruct& e)
{
    switch (e.EventType) {
    case CALLBACK_EVENT_SOUND_EFFECT: {
        if (g_amqHush > 0) {     /* a waypoint reached is no news (amq_issue) */
            printf("QUEUE|hush|%s\n", e.SoundEffect.SoundEffectName);
            return;
        }
        g_sfxAsked++;
        char ra_name[sizeof e.SoundEffect.SoundEffectName + 1];
        memcpy(ra_name, e.SoundEffect.SoundEffectName,
               sizeof e.SoundEffect.SoundEffectName);
        ra_name[sizeof e.SoundEffect.SoundEffectName] = 0;
        const int h = g_raAudio
            ? cnc_audio_on_named_effect(g_au, ra_name,
                                        e.SoundEffect.SoundEffectPriority,
                                        e.SoundEffect.PixelX, e.SoundEffect.PixelY)
            : cnc_audio_on_sound_effect(g_au, e.SoundEffect.SFXIndex,
                                        e.SoundEffect.Variation,
                                        e.SoundEffect.PixelX,
                                        e.SoundEffect.PixelY);
        if (h >= 0) g_sfxPlayed++;
        if (g_dumpsound) {
            int gain = 0, pan = 0, lx = 0, ly = 0, vw = 0, vh = 0;
            cnc_audio_last_effect(g_au, &gain, &pan);
            cnc_audio_listener(g_au, &lx, &ly, &vw, &vh);
            /* THREE OUTCOMES, NOT TWO. "dropped-duplicate" is the per-tick duplicate rule
               working, exactly as the same word means for a dropped EVA line below, and it
               is not a missing sound. SILENT stays reserved for a name the disc does not
               have, which is the only thing the sound gates read this field for. */
            printf("SOUND|sfx|%d|%s|var=%d|px=%d,%d|prio=%d|gain=%d|pan=%d"
                   "|listener=%d,%d|view=%dx%d|%s\n",
                   e.SoundEffect.SFXIndex, e.SoundEffect.SoundEffectName,
                   e.SoundEffect.Variation, e.SoundEffect.PixelX, e.SoundEffect.PixelY,
                   e.SoundEffect.SoundEffectPriority, gain, pan, lx, ly, vw, vh,
                   h == CNC_SFX_DUPLICATE ? "dropped-duplicate"
                                          : (h >= 0 ? "played" : "SILENT"));
        }
        return;
    }
    case CALLBACK_EVENT_STORE_CARRYOVER_OBJECTS: {
        if(g_raModule) {
            g_raCarryover.clear();
            const CarryoverObjectStruct* p=e.StoreCarryoverObjects.CarryoverList;
            for(;p && g_raCarryover.size()<10000;p=p->Next)g_raCarryover.push_back(*p);
            printf("RAANTS|carryover|captured=%zu\n",g_raCarryover.size());
        }
        return;
    }
    case CALLBACK_EVENT_GAME_OVER: {
        /* The engine's own verdict (dllinterface On_Game_Over): the win flag, the
           movie Do_Win/Do_Lose would play, and the whole single-player score
           payload from Calculate_Single_Player_Score. Stored for the shell; the
           game loop announces it the 1995 way and leaves. */
        if (!e.GameOver.Multiplayer) {
            g_gameOver.valid = 1;
            g_gameOver.win = e.GameOver.PlayerWins ? 1 : 0;
            g_gameOver.sabotaged_structure = e.GameOver.SabotagedStructureType;
            snprintf(g_gameOver.movie, sizeof(g_gameOver.movie), "%s",
                     e.GameOver.MovieName ? e.GameOver.MovieName : "");
            snprintf(g_gameOver.movie2, sizeof(g_gameOver.movie2), "%s",
                     e.GameOver.MovieName2 ? e.GameOver.MovieName2 : "");
            snprintf(g_gameOver.movie3, sizeof(g_gameOver.movie3), "%s",
                     e.GameOver.MovieName3 ? e.GameOver.MovieName3 : "");
            snprintf(g_gameOver.movie4, sizeof(g_gameOver.movie4), "%s",
                     e.GameOver.MovieName4 ? e.GameOver.MovieName4 : "");
            snprintf(g_gameOver.after_score_movie, sizeof(g_gameOver.after_score_movie), "%s",
                     e.GameOver.AfterScoreMovieName ? e.GameOver.AfterScoreMovieName : "");
            g_gameOver.score = e.GameOver.Score;
            g_gameOver.leadership = e.GameOver.Leadership;
            g_gameOver.efficiency = e.GameOver.Efficiency;
            g_gameOver.base_points = e.GameOver.CategoryTotal;
            g_gameOver.nod_killed = e.GameOver.NODKilled;
            g_gameOver.gdi_killed = e.GameOver.GDIKilled;
            g_gameOver.civ_killed = e.GameOver.CiviliansKilled;
            g_gameOver.nod_bldg = e.GameOver.NODBuildingsDestroyed;
            g_gameOver.gdi_bldg = e.GameOver.GDIBuildingsDestroyed;
            g_gameOver.civ_bldg = e.GameOver.CiviliansBuildingsDestroyed;
            g_gameOver.credits = e.GameOver.RemainingCredits;
            /* score.cpp:659 -- Score.ElapsedTime / TIMER_MINUTE + 1, where
               conquer.cpp:1684 adds 4 per game frame and TIMER_MINUTE is 3600. */
            g_gameOver.minutes = g_simTicks / 900 + 1;
            printf("GAMEOVER|%s|movie=%s|score=%d|leadership=%d|efficiency=%d|minutes=%d\n",
                   g_gameOver.win ? "WIN" : "LOSE", g_gameOver.movie,
                   g_gameOver.score, g_gameOver.leadership, g_gameOver.efficiency,
                   g_gameOver.minutes);
            printf("GAMEOVER|sabotaged-structure=%d\n", g_gameOver.sabotaged_structure);
            printf("GAMEOVER|movies|first=%s|second=%s|third=%s|fourth=%s|after-score=%s\n",
                   g_gameOver.movie, g_gameOver.movie2, g_gameOver.movie3,
                   g_gameOver.movie4, g_gameOver.after_score_movie);
            fflush(stdout);
            /* Do_Win/Do_Lose: Speak(VOX_ACCOMPLISHED / VOX_FAIL) */
            verdict_speak();
        } else {
            /* A SKIRMISH ENDING. The single player payload above is meaningless here:
               there is no briefing movie, no campaign score and no mission time, and the
               fields carry whatever the union last held. What there is instead is one row
               per house.

               THE ROW IS MINE OR IT IS NOBODY'S, AND TAKING THE FIRST HUMAN ONE HANDED
               EVERY MACHINE THE SAME VERDICT. The rows arrive in roster order, which is
               identical on every peer by construction, so "the first row that is human"
               names ONE house and every machine read that house's win flag as its own.
               A two player match therefore ended with both players told they had won, or
               both told they had lost, which is the one result a match cannot produce.

               Each row carries the house it is about. This machine's own house is id 0
               on every peer -- that is what arm_skirmish gives the local seat, whichever
               seat it sits in -- so the local row is the one carrying zero.

               THE HUMAN TEST STAYS, AND IT IS WHAT MAKES THE ID TEST SAFE. Zero is also
               what the engine leaves in a row it never filled, so an id test alone would
               match every empty row; an unfilled row is neither IsHuman nor WasHuman and
               is already gone by the time the id is read. */
            g_gameOver.valid = 1;
            g_gameOver.win = 0;
            g_gameOver.movie[0] = 0;
            if (g_gunWinnerSeat < 0) {
                g_gunWinnerSeat = gun_game_result_seat(e);
                if (g_gunWinnerSeat >= 0)
                    printf("GAMEOVER|gun-winner|seat=%d|name=%s\n", g_gunWinnerSeat, gun_seat_name(g_gunWinnerSeat));
            }
            if (g_gunWinnerSeat < 0) verdict_begin_reveal();
            for (int i = 0; i < e.GameOver.MultiPlayerTotalPlayers
                            && i < GAME_OVER_MULTIPLAYER_MAX_PLAYERS_TRACKED; i++) {
                const GameOverMultiPlayerStatsStruct& row = e.GameOver.MultiPlayerPlayersData[i];
                if (!row.IsHuman && !row.WasHuman)
                    continue;
                if (row.GlyphXPlayerID != 0)
                    continue;                    /* somebody else's result, not ours */
                g_gameOver.win = row.IsWinner ? 1 : 0;
                g_gameOver.credits = row.ResourcesGathered;
                g_gameOver.score = row.Score;
                g_gameOver.efficiency = row.Efficiency;
                break;
            }
            g_gameOver.minutes = g_simTicks / 900 + 1;
            /* THE SEAT IS ON THE LINE so that two peers' logs can be read against each
               other. A match has one winner: if both ends of a two player game print
               WIN, the row was matched by position instead of by house. */
            printf("GAMEOVER|SKIRMISH|%s|players=%d|minutes=%d|seat=%d\n",
                   g_gameOver.win ? "WIN" : "LOSE",
                   e.GameOver.MultiPlayerTotalPlayers, g_gameOver.minutes,
                   nm_active() ? nm_seat() : 0);
            fflush(stdout);
            /* once, however many of these the engine raises for one ending */
            verdict_speak();
        }
        return;
    }
    case CALLBACK_EVENT_MESSAGE: {
        /* THE ENGINE'S OWN DEFEAT LINE. HouseClass::MPlayer_Defeated builds the text --
           "<name> has been defeated." -- and posts it here, and until now nothing in this
           renderer listened, so a player being knocked out of a match was announced
           nowhere. It reaches the message feed with the rest of the match's news.

           Only the defeat type: DIRECT is chat, which has its own path, and the computer
           taunt is a single player flourish this game does not run. */
        if (e.Message.MessageType == MESSAGE_TYPE_PLAYER_DEFEATED)
            match_defeat_message(e.Message.Message, e.GlyphXPlayerID);
        return;
    }
    case CALLBACK_EVENT_SPEECH: {
        // Only private film sessions suppress the mode/production completion line.
        // Both original games use speech slot 3 for Construction Complete.
        const char* film_audio = getenv("OPENCNC3D_FILM_NO_CONSTRUCTION_VO");
        const char* film_bg = getenv("OPENCNC3D_BACKGROUND");
        const char* film_iso = getenv("OPENCNC3D_FILM_ISOLATE");
        const char* film_private = getenv("OPENCNC3D_FILM_PRIVATE_MISSION");
        if (e.Speech.SpeechIndex == 3 && film_audio && !strcmp(film_audio,"1")
            && film_bg && !strcmp(film_bg,"1") && film_iso && !strcmp(film_iso,"1")
            && film_private && !strcmp(film_private,"1")) {
            printf("FILM_AUDIO|construction_complete|suppressed|game=%s\n",g_raAudio ? "RA" : "TD");
            return;
        }
        /* EVA TALKS TO ONE HOUSE, and until now she talked to the room. In a match every
           player heard every other player's announcements: an opponent finishing a
           barracks said "construction complete" on all eight machines.

           The engine was never at fault. On_Message stamps the event with the house the
           line belongs to, and this case threw that field away. The reason another
           house's line is raised in OUR context at all is that the engine walks every
           seat's sidebar once per tick with PlayerPtr moved to that seat, so the line is
           raised while this machine is briefly looking through somebody else's eyes; it
           is correctly labelled, and nobody read the label.

           Id 0 is this machine's own human, by construction: every peer names its own
           player 0 and every other seat index+1, which is also why this can never travel
           on the wire and never needs to. A campaign mission gets 0 for its only house,
           so single player is untouched. */
        const int mine = (e.GlyphXPlayerID == 0);
        g_voxAsked++;
        char ra_name[sizeof e.Speech.SpeechName + 1];
        memcpy(ra_name, e.Speech.SpeechName, sizeof e.Speech.SpeechName);
        ra_name[sizeof e.Speech.SpeechName] = 0;
        /* The engine's money nag, just after the click already said it: not again. */
        const bool funds = mine && !g_raAudio && e.Speech.SpeechIndex == FUNDS_CUE_VOX;
        if (funds && funds_quiet()) {
            if (g_dumpsound)
                printf("SOUND|eva|%d|%s|quiet-after-click\n", e.Speech.SpeechIndex,
                       e.Speech.SpeechName);
            return;
        }
        const int h = mine ? (g_raAudio ? cnc_audio_on_named_speech(g_au, ra_name)
                                        : cnc_audio_on_speech(g_au, e.Speech.SpeechIndex)) : -1;
        if (h >= 0) g_voxPlayed++;
        if (funds && h >= 0) { g_fundsSaid = g_fundsTick; g_fundsPending = -1; }
        if (g_dumpsound)
            /* "queued" not "SILENT": a refusal here is the 1995 rule working, not a
               missing file. Speak() drops any line already playing or already waiting,
               which is why a base powering up says "new construction options" once
               instead of twenty three times. Genuinely absent files are reported
               separately by the bank's miss log. */
            printf("SOUND|eva|%d|%s|%s\n", e.Speech.SpeechIndex, e.Speech.SpeechName,
                   !mine ? "not-mine" : (h >= 0 ? "played" : "dropped-duplicate"));
        return;
    }
    case CALLBACK_EVENT_SPECIAL_WEAPON_TARGETTING: {
        /* THE ENGINE ASKS FOR THE NEXT CLICK. Red Alert raises this when the Chronosphere
           has found the unit to move, and when a Chrono Tank jumps: the engine is now in
           SPC_CHRONO2 and only a second shot at the destination completes the move. The
           targeting state is the front end's to hold in this DLL, so the sidebar latch is
           armed with the special the event names; cnc_sidebar.h sb_super_engine_arm has
           the whole account. Tiberian Dawn's brain never raises it.

           Only this machine's own house: the event is stamped with the firing house's
           player id, 0 being the local human (the speech case above has the reasoning). */
        char name[sizeof e.SpecialWeaponTargetting.Name + 1];
        memcpy(name, e.SpecialWeaponTargetting.Name, sizeof e.SpecialWeaponTargetting.Name);
        name[sizeof e.SpecialWeaponTargetting.Name] = 0;
        printf("SUPER|targetting|%s|type=%d|id=%d|player=%llu\n", name,
               e.SpecialWeaponTargetting.Type, e.SpecialWeaponTargetting.ID,
               (unsigned long long)e.GlyphXPlayerID);
        fflush(stdout);
        if (g_raModule && e.GlyphXPlayerID == 0)
            sb_super_engine_arm(name, e.SpecialWeaponTargetting.Type,
                                e.SpecialWeaponTargetting.ID);
        return;
    }
    case CALLBACK_EVENT_UPDATE_MAP_CELL:
        if (g_raModule) g_raMapStale = true;    /* a template swapped: see g_raMapStale */
        return;
    default:
        break;
    }

    if (!g_verbose)
        return;
    if (e.EventType == CALLBACK_EVENT_DEBUG_PRINT) {
        const char* s = e.DebugPrint.PrintString;
        if (s && strstr(s, "CNC_Advance_Instance"))
            return;
        fprintf(stderr, "  [dbg] %s\n", s ? s : "(null)");
    }
}

float MODEL_SCALE = 1.0f / 1024.0f;
const char*   g_scenLabel = "SCRIPT";
bool          g_spriteShadowPass = false;
bool          g_spriteShadowOn  = true;
bool          g_meshFlash       = false;
bool          g_flashOn         = true;
bool          g_meshShadowPass  = false;
int           g_meshBakePass    = 0;
bool g_meshBakeCutout = false;
int           g_meshSunDepth    = 0;
float         g_meshSwayT       = -1.0f;
float         g_meshTreeGain    = 1.0f;
bool          g_meshSwayOn      = true;
unsigned char g_meshAlphaScale   = 255;
bool g_meshTransientColor = false;
bool g_meshGeometrySharing = true;
unsigned long long g_actorUvOffers=0,g_actorUvRejected=0,g_actorUvVerified=0;
bool g_actorDepthWitness=false;
unsigned long long g_actorDepthVerified=0,g_actorDepthBad=0;
bool g_meshNeutralStone = false;
unsigned char g_meshTintR = 255, g_meshTintG = 255, g_meshTintB = 255;
bool g_placeGhostPass = false;
float g_meshUVScaleU = 1.0f, g_meshUVScaleV = 1.0f;
float g_meshUVOffU = 0.0f, g_meshUVOffV = 0.0f;
float g_meshFillY = 3.0e38f;
int g_meshNrmOut = 0;
unsigned char g_meshShadowAlpha = 128;
bool          g_meshNoShroud    = false;
float g_faceBias = 128.0f;

/* Per-type EXCEPTIONS to the authored-south rule, as the DirType direction the mesh was
   actually authored pointing. Measured, not assumed, with meshaxis.py (PCA of the pack
   vertices pins the hull's long axis) plus a --faceoff 0 --posetest screenshot to pick
   which end is the nose. Every measured unit mesh lies along north-south EXCEPT the
   gunboat: BOAT's hull axis is east-west (elongation 4.7, unmistakable) with the bow at
   -x, i.e. authored sailing WEST. One entry; add here only with the same evidence. */
const g_meshForward_t g_meshForward[] = {
    { "BOAT", 192 },                  /* bow west; everything else is nose south (128) */
    /* The Nod gun turret's BARREL is authored pointing NORTH, unlike the unit hulls.
       Measured live: a GUN at engine facing 109 (SSE) rendered its
       barrel at ~DirType 237 (NNW) under the authored-south default -- exactly the
       (face - 128) delta applied to a north-authored barrel. With forward = 0 the
       same delta lands the barrel on the engine's facing. GUN is a BUILDING, so this
       entry only feeds turret_delta; draw_facing never sees it. */
    { "GUN",  0 },
};

bool g_nofacefix = false;
int g_turTest = -1;
bool g_legacy = false;
bool g_diamonds = false;
bool g_measure = false;
bool g_orderMarksOn = true;
bool g_objShroud = true;
bool g_sprShadow = true;
bool g_vehShadow = true;
float g_shadowNudge = 24.0f;
float g_shadowScale = 1.0f;

/* The colour sliders describe surface reflectance, before the shared sun/sky. */
void fx_terrain_colour_balance(float out[3])
{
    float warmth=0,tint=0,r=1,g=1,b=1;
    if (!strcmp(g_pack.theater,"DESERT")) {
        warmth=g_fx.desert_terrain_warmth;tint=g_fx.desert_terrain_tint;
        r=g_fx.desert_terrain_red;g=g_fx.desert_terrain_green;b=g_fx.desert_terrain_blue;
    }
    else if (!strcmp(g_pack.theater,"SAND")) {
        warmth=g_fx.sand_terrain_warmth;tint=g_fx.sand_terrain_tint;
        r=g_fx.sand_terrain_red;g=g_fx.sand_terrain_green;b=g_fx.sand_terrain_blue;
    }
    else if (!strcmp(g_pack.theater,"SNOW") || !strcmp(g_pack.theater,"WINTER") || !strcmp(g_pack.theater,"RASNOW")) {
        warmth=g_fx.snow_terrain_warmth;tint=g_fx.snow_terrain_tint;
        r=g_fx.snow_terrain_red;g=g_fx.snow_terrain_green;b=g_fx.snow_terrain_blue;
    }
    else if (!strcmp(g_pack.theater,"TEMPERAT") || !strcmp(g_pack.theater,"RATEMP")) {
        warmth=g_fx.grass_terrain_warmth;tint=g_fx.grass_terrain_tint;
        r=g_fx.grass_terrain_red;g=g_fx.grass_terrain_green;b=g_fx.grass_terrain_blue;
    }
    out[0]=r*(1.0f+0.30f*warmth-0.10f*tint);
    out[1]=g*(1.0f+0.20f*tint);
    out[2]=b*(1.0f-0.30f*warmth-0.10f*tint);
}

float fx_terrain_shadow_strength(void)
{
    /* Captures/settings also query this outside a lit frame. Selection depends
       on the loaded theater, not on which render pass is currently active. */
    if (!g_fx.dos_classic) {
        if (!strcmp(g_pack.theater,"DESERT")) return g_fx.desert_shadow_strength;
        if (!strcmp(g_pack.theater,"SNOW") || !strcmp(g_pack.theater,"WINTER") || !strcmp(g_pack.theater,"RASNOW")) return g_fx.snow_shadow_strength;
        if (!strcmp(g_pack.theater,"SAND")) return g_fx.sand_shadow_strength;
    }
    return g_fx.terrain_shadow_strength;
}

bool g_packDebugOk = false;
float g_terrainBase = 0.0f;
float g_terrainHTop = 0.0f, g_terrainHBot = 0.0f;
int g_mapX = 0, g_mapY = 0, g_mapW = 64, g_mapH = 64, g_theater = 0;
int g_playX = 0, g_playY = 0, g_playW = 0, g_playH = 0;
int g_gridW = 64, g_gridH = 64;
unsigned char g_padH[C3D_CORN_MAX * C3D_CORN_MAX];
unsigned char g_padOn[C3D_CORN_MAX * C3D_CORN_MAX];
unsigned g_padEpoch = 1;
unsigned g_groundGen = 1;
unsigned g_foundationGen = 0;
unsigned g_groundSeq = 1, g_groundWholeSeq = 1;
unsigned g_groundRevPad = 0, g_groundRevGen = 0, g_groundRevSurface = 0;
bool g_groundRevLive = false;

/* Has any cell of the box [x0,x1] x [z0,z1] moved since stamp `since`? */
bool ground_rev_moved(unsigned since, int x0, int z0, int x1, int z1)
{
    if (g_groundWholeSeq > since) return true;
    if (x0 < 0) x0 = 0;
    if (z0 < 0) z0 = 0;
    if (x1 >= g_gridW) x1 = g_gridW - 1;
    if (z1 >= g_gridH) z1 = g_gridH - 1;
    for (int z = z0; z <= z1; z++)
        for (int x = x0; x <= x1; x++)
            if (g_groundRev[(size_t)z * g_gridW + x] > since) return true;
    return false;
}

unsigned char g_padFoot[C3D_CORN_MAX * C3D_CORN_MAX];
bool g_flatPads = true;

float terrain_y_cell_base(float wx,float wz,int cx,int cz)
{
    if (g_pack.corner.empty() || ra3d_flat_ground())
        return 0.0f;
    if (wx < 0.0f) wx = 0.0f; else if (wx > (float)g_gridW) wx = (float)g_gridW;
    if (wz < 0.0f) wz = 0.0f; else if (wz > (float)g_gridH) wz = (float)g_gridH;
    cx=std::max(0,std::min(g_gridW-1,cx));
    cz=std::max(0,std::min(g_gridH-1,cz));
    const float fx = wx - (float)cx, fz = wz - (float)cz;
    const float h00 = (float)terrain_cell_corner_byte(cx,cz,cx,     cz);
    const float h10 = (float)terrain_cell_corner_byte(cx,cz,cx + 1, cz);
    const float h01 = (float)terrain_cell_corner_byte(cx,cz,cx,     cz + 1);
    const float h11 = (float)terrain_cell_corner_byte(cx,cz,cx + 1, cz + 1);
    /* PLANAR over the drawn triangle, not bilinear over the cell. draw_terrain
       rasterises two triangles split SW-NE (the console's own split); a bilinear
       patch is a different surface wherever the four corners are not coplanar, by
       up to twist/4 -- measured at 0.121 cell on SCG01EA, 0.262 on SCG02EA. That
       gap is exactly what made things standing on a slope float or sink. The
       diagonal is the line fx + fz == 1. */
    const float h = (fx + fz <= 1.0f)
        ? h00 + (h10 - h00) * fx + (h01 - h00) * fz
        : h11 + (h01 - h11) * (1.0f - fx) + (h10 - h11) * (1.0f - fz);
    return h * (1.0f / 64.0f) - g_terrainBase;
}

bool g_terrainShade = true;
unsigned char g_shadeGrid[C3D_CORN_MAX * C3D_CORN_MAX];
unsigned char g_normGrid[C3D_CORN_MAX * C3D_CORN_MAX][3];
unsigned char g_tintGrid[C3D_CORN_MAX * C3D_CORN_MAX][3];
bool g_tintAny = false;
bool g_cmTint = true;
bool g_shadeReady = false;
unsigned g_shadeGen = 0;

/* The corner's normal, |n| = 127 exactly as the ROM normalises it, or zero where the
   ROM's normalise leaves a zero alone. terrain_shade_calc dots it with the console's
   light; the Enhanced ground normal target draws it. One arithmetic, two readers. */
void terrain_corner_normal(int cx, int cz, float n[3])
{
    n[0] = n[1] = n[2] = 0.0f;
    if (g_pack.corner.empty())
        return;
    if (cx < 0) cx = 0; else if (cx > g_gridW) cx = g_gridW;
    if (cz < 0) cz = 0; else if (cz > g_gridH) cz = g_gridH;
    /* RAW corners, NOT corner_raw: the building pad is deliberately kept out of this
       one function. This grid is the CONSOLE'S OWN baked terrain light, and the CM tint
       is that light multiplied by the cartridge's colour, so feeding it our pad repaints
       the cartridge's art. Measured, not assumed: routing the shade through the pad
       moved 146,968 pixels of a 1600x1000 frame -- a broad darker wash on one side of
       the GDI base and a brighter one on the other, spreading a cell or more onto ground
       the pad never flattened, because a corner's shade is computed from its four
       neighbours and so leaks outward. It also dropped SCG01EA's strongest tint corner
       (55,52) from lit=184 to 160, which takes its R peak from 16 to 14 and is what G26
       caught. Against that, the cells a pad actually levels are the ones underneath the
       building and its bib, so lighting them as the ramp they used to be costs nothing
       anyone can see -- rendered side by side the yard is identical.
       Heights in the console's own units: raw byte * 4, cell pitch 256. */
    const unsigned char* c = &g_pack.corner[0];
    const int cw = g_gridW + 1;                    /* the corner stride */
    const float h0 = (float)c[cz * cw + cx] * 4.0f;
    float nx = 0.0f, ny = 0.0f, nz = 0.0f;
    for (int q = 0; q < 4; q++) {
        /* the four quadrants, each a pair of edge vectors crossed in the builder's
           own order: (N,W), (W,S), (E,N), (S,E) */
        static const int QX[4][2] = { { 0, -1 }, { -1,  0 }, { 1,  0 }, { 0,  1 } };
        static const int QZ[4][2] = { { -1, 0 }, {  0,  1 }, { 0, -1 }, { 1,  0 } };
        const int ax = cx + QX[q][0], az = cz + QZ[q][0];
        const int bx = cx + QX[q][1], bz = cz + QZ[q][1];
        if (ax < 0 || ax > g_gridW || az < 0 || az > g_gridH) continue;
        if (bx < 0 || bx > g_gridW || bz < 0 || bz > g_gridH) continue;
        const float a[3] = { (float)QX[q][0] * 256.0f,
                             (float)c[az * cw + ax] * 4.0f - h0,
                             (float)QZ[q][0] * 256.0f };
        const float b[3] = { (float)QX[q][1] * 256.0f,
                             (float)c[bz * cw + bx] * 4.0f - h0,
                             (float)QZ[q][1] * 256.0f };
        nx += a[1] * b[2] - a[2] * b[1];
        ny += a[2] * b[0] - a[0] * b[2];
        nz += a[0] * b[1] - a[1] * b[0];
    }
    const float ln = sqrtf(nx * nx + ny * ny + nz * nz);
    if (ln != 0.0f) {                    /* the ROM's normalise leaves a zero alone */
        const float s = 127.0f / ln;
        nx *= s; ny *= s; nz *= s;
    }
    n[0] = nx; n[1] = ny; n[2] = nz;
}

float terrain_shade_calc(int cx, int cz)
{
    if (g_pack.corner.empty())
        return 1.0f;
    float n[3];
    terrain_corner_normal(cx, cz, n);
    const float nx = n[0], ny = n[1], nz = n[2];
    const float dot = -64.0f * nx + 64.0f * ny + 64.0f * nz;
    const float llen = 110.851257f;      /* |(-64,64,64)| = 64*sqrt(3) */
    int v = (int)(16.0f + 250.0f * dot / (llen * 127.0f));   /* trunc, as the ROM */
    if (v < 0) v = 0; else if (v > 255) v = 255;
    return (float)v * (1.0f / 255.0f);
}

long g_tintOver48 = 0;

void terrain_tint_calc(int cx, int cz, unsigned lit, unsigned char out[3])
{
    out[0] = out[1] = out[2] = 0;
    if (g_pack.cmtint.empty())
        return;
    if (cx < 0) cx = 0; else if (cx > g_gridW) cx = g_gridW;
    if (cz < 0) cz = 0; else if (cz > g_gridH) cz = g_gridH;
    const unsigned v = g_pack.cmtint[(size_t)cz * (g_gridW + 1) + cx];
    const unsigned c5[3] = { (v >> 11) & 31u, (v >> 6) & 31u, (v >> 1) & 31u };
    for (int i = 0; i < 3; i++) {
        const unsigned t = (unsigned)((float)(lit * c5[i]) * 200.0f * (1.0f / 32768.0f));
        /* COUNTED BEFORE THE CLAMP, and that is the whole point of the counter. cmdump
           used to report how many corners exceed 48 by testing the ALREADY CLAMPED
           value, so the answer was structurally zero and the gate that asserted it
           could not fail. The ceiling is 255 * 31 * 200 / 32768 = 48.24, so a corner
           over it means the map or the index is wrong, and only a pre-clamp count can
           say so. */
        if (t > 48u) g_tintOver48++;
        out[i] = (unsigned char)(t > 48u ? 48u : t);   /* the ROM's own ceiling */
    }
}

/* Build the whole grid once. Called from the pack load; also self-arms on first use
   so a caller that runs before the load still gets the right answer. */
void terrain_shade_build(void)
{
    g_tintAny = false;
    g_tintOver48 = 0;
    const int cw = g_gridW + 1;
    for (int z = 0; z <= g_gridH; z++)
        for (int x = 0; x <= g_gridW; x++) {
            const unsigned char lit =
                (unsigned char)(terrain_shade_calc(x, z) * 255.0f + 0.5f);
            g_shadeGrid[z * cw + x] = lit;
            {
                float n[3];
                terrain_corner_normal(x, z, n);
                if (n[0] == 0.0f && n[1] == 0.0f && n[2] == 0.0f) n[1] = 127.0f;
                for (int k = 0; k < 3; k++) {
                    int b = (int)((n[k] / 127.0f * 0.5f + 0.5f) * 255.0f + 0.5f);
                    if (b < 0) b = 0; else if (b > 255) b = 255;
                    g_normGrid[z * cw + x][k] = (unsigned char)b;
                }
            }
            /* The tint is a function of the LIGHT as well as of the CM map, so it is
               built here and not separately: the console multiplies the two before it
               ever reaches a vertex. */
            terrain_tint_calc(x, z, lit, g_tintGrid[z * cw + x]);
            if (g_tintGrid[z * cw + x][0] | g_tintGrid[z * cw + x][1]
                | g_tintGrid[z * cw + x][2])
                g_tintAny = true;
        }
    g_shadeReady = true;
    g_shadeGen++;       /* the ground normals' static buffer carries g_normGrid's bytes */
}

float terrain_shade(int cx, int cz)
{
    if (!g_terrainShade || g_pack.corner.empty())
        return 1.0f;
    if (!g_shadeReady)
        terrain_shade_build();
    if (cx < 0) cx = 0; else if (cx > g_gridW) cx = g_gridW;
    if (cz < 0) cz = 0; else if (cz > g_gridH) cz = g_gridH;
    return (float)g_shadeGrid[cz * (g_gridW + 1) + cx] * (1.0f / 255.0f);
}

/* The three tint bytes for a corner, 0..48, in the console's own units.
   --noshade turns the whole vertex colour off, tint included: the tint is scaled by
   the light, so an unlit terrain has no tint by the cartridge's own arithmetic. */
const unsigned char* terrain_tint(int cx, int cz)
{
    static const unsigned char zero[3] = { 0, 0, 0 };
    if (!g_cmTint || !g_terrainShade || g_pack.cmtint.empty() || g_pack.corner.empty())
        return zero;
    if (!g_shadeReady)
        terrain_shade_build();
    if (cx < 0) cx = 0; else if (cx > g_gridW) cx = g_gridW;
    if (cz < 0) cz = 0; else if (cz > g_gridH) cz = g_gridH;
    return g_tintGrid[cz * (g_gridW + 1) + cx];
}

/* The same three bytes for a corner the shroud has darkened. The console does not scale
   a finished tint: it computes the tint FROM the vertex alpha, and that alpha already
   carries the shroud byte, so the smaller light goes through the same truncating
   arithmetic and the answer is not the lit corner's tint times a fraction. `vis` is the
   shroud byte as a fraction; vis == 1 is every corner of an unshrouded map and returns
   the cached grid entry untouched, so nothing outside the shroud moves by a level. */
void terrain_tint_shrouded(int cx, int cz, float vis, unsigned char out[3])
{
    if (vis >= 1.0f) {
        const unsigned char* t = terrain_tint(cx, cz);
        out[0] = t[0]; out[1] = t[1]; out[2] = t[2];
        return;
    }
    if (!g_cmTint || !g_terrainShade || g_pack.cmtint.empty() || g_pack.corner.empty()) {
        out[0] = out[1] = out[2] = 0;
        return;
    }
    if (!g_shadeReady)
        terrain_shade_build();
    int gx = cx, gz = cz;
    if (gx < 0) gx = 0; else if (gx > g_gridW) gx = g_gridW;
    if (gz < 0) gz = 0; else if (gz > g_gridH) gz = g_gridH;
    if (vis < 0.0f) vis = 0.0f;
    const unsigned lit = (unsigned)((float)g_shadeGrid[gz * (g_gridW + 1) + gx] * vis);
    /* g_tintOver48 is a census of the LOAD-TIME grid, reported by cmdump. This call
       happens per frame and with a smaller light, so letting it touch the counter would
       turn a fixed number into a frame count. */
    const long over = g_tintOver48;
    terrain_tint_calc(cx, cz, lit, out);
    g_tintOver48 = over;
}

/* True when the tint layer has anything to draw at all. CMFLAT.IMG is RGB 0
   everywhere and 200/32768 floors most small values to nothing, so "the pack has a
   CM block" and "the tint changes a pixel" are different questions. */
bool terrain_tint_live(void)
{
    if (fx_unified_lighting()) return false;
    if (!g_cmTint || !g_terrainShade || g_pack.cmtint.empty() || g_pack.corner.empty())
        return false;
    if (!g_shadeReady)
        terrain_shade_build();
    return g_tintAny;
}

unsigned char g_cellHoles[C3D_MAP_MAX * C3D_MAP_MAX];
unsigned g_cellHolesGen = 0;

float shroud_ground_y(float wx, float wz)
{
    float h = terrain_y(wx, wz);
    int cx = (int)wx, cz = (int)wz;
    if (cx >= 0 && cx < g_gridW && cz >= 0 && cz < g_gridH && g_cellHoles[cz * g_gridW + cx]
        && !g_pack.corner.empty()) {
        float lo = terrain_cell_corner_y(cx,cz,cx,cz);
        float c;
        c = terrain_cell_corner_y(cx,cz,cx + 1,cz);     if (c < lo) lo = c;
        c = terrain_cell_corner_y(cx,cz,cx + 1,cz + 1); if (c < lo) lo = c;
        c = terrain_cell_corner_y(cx,cz,cx,cz + 1); if (c < lo) lo = c;
        /* The water surface now IS the terrain surface (see draw_water), so the old
           minCorner + 0.03 plate this used to clamp to no longer exists. Clamping to
           the cell's lowest corner is still the right blanket for a holed cell: it is
           what the SEABED is drawn at, and the blanket must cover the deepest thing
           the cell shows. */
        if (h < lo) h = lo;
    }
    return h + 0.06f;
}

bool load_pack(const char* path, Pack& p)
{
    mesh_batch_clear();
    mesh_wind_unique_clear();
    g_groundGen++;
    FILE* f = fopen(path, "rb");
    if (!f) {
        fprintf(stderr, "pack: cannot open %s\n", path);
        return false;
    }
    char magic[8];
    uint32_t ver = 0;
    if (fread(magic, 1, 8, f) != 8 || memcmp(magic, "CNC3DPK", 7) != 0
        || magic[7] < '5' || magic[7] > 'G') {
        fprintf(stderr, "pack: bad magic in %s (want CNC3DPKG..5 -- re-run bake5.py)\n",
                path);
        fclose(f);
        return false;
    }
    memcpy(p.magic, magic, 8);
    p.magic[8] = 0;
    const bool pk6 = magic[7] >= '6';   /* per-texture GDI house variants        */
    const bool pk7 = magic[7] >= '7';   /* per-mesh construction section tables  */
    /* PK8 appends two int32 water-texture bank indices at the very END of the file
       (WATER1 then WATER2, the cartridge's own river tiles). Appending is the whole
       design: this loader reads the sections it knows and stops, so a PK8 pack parses
       here even before the water pass consumes the tail. The tail itself is read
       after the last known section, below. */
    const bool pk8 = magic[7] >= '8';
    /* PKA adds the cartridge's SEA FLOOR tile (BOTTOM.IMG) as one more int32 bank
       index, written directly BEFORE the two water indices. The water pair stays
       the file's last eight bytes for ever, so a pre-PKA pack still reads. */
    const bool pk10 = magic[7] >= 'A';
    /* PKB adds per-mesh NODE ANIMATION, written directly after each mesh's PK7
       section table. See the contract note by struct PackClip. A mesh with no
       animation writes a zero frame count, so the cost to the 150-odd meshes that
       have none is four bytes each. */
    const bool pk11 = magic[7] >= 'B';
    /* PKD adds the cartridge's VEHICLE AND AIRCRAFT SHADOWS -- eighteen flat quads,
       one per vehicle/aircraft type, black with the alpha carried by an 8-bit
       intensity texture. They live at the FRONT of the tail (see the tail map below),
       so every older EOF-relative offset is unchanged. The decode, and the account of
       the survey that wrongly concluded these did not exist, are in
       tools/romdump/vehicle_shadows.py. */
    const bool pk13 = magic[7] >= 'D';
    /* PK9 adds the scenario's 65x65 corner HEIGHTMAP (the console's own, hidden as
       <SCEN>.IMG in the ROM; unit = 1/64 world cell) directly BEFORE the water
       tail. The water int32s stay the file's last eight bytes forever. */
    const bool pk9 = magic[7] >= '9';
    /* PKC adds the 65x65 per-corner CM TINT map (CM<SCEN>.IMG, raw RGBA5551, u16
       LITTLE-endian: the baker does the byte swap). It is the FIRST block of the
       tail, i.e. directly BEFORE the PK9 heights.

       THE TAIL, first to last on disk, with the offset each block is read at
       (C = (mapW+1)*(mapH+1) corners; 4225 for every pack before PKF):
           PKC cm tint   C*2 B   at -(C*2 + C + 12)
           PK9 heights   C   B   at -(C + 12)
           PKA seabed      4 B   at -12
           PK8 water       8 B   at -8
       Every one of those is EOF-relative, which is the whole reason a new block
       goes at the front of the tail and never in the middle of it. Inserting the
       PKA seabed index between the heights and the water is exactly what silently
       broke the PK9 read: it kept seeking -(8 + 4225) and so returned the last
       4221 height bytes followed by the four bytes of the seabed index, i.e.
       every corner reported its neighbour four columns to the east and the last
       four corners of the map were the seabed index. Fixed below, and the baker's
       check_pk8_tail now reads both blocks back at these exact offsets so a
       future insertion cannot repeat it quietly. */
    const bool pk12 = magic[7] >= 'C';
    /* PKF is the map-size format: two u32, mapW then mapH, directly after the version.
       They are the FIRST fields of the body rather than a tail block because every
       section after them is shaped by them (the cell list, and the whole PK9/PKC
       corner tail). A pre-PKF pack is defined to be 64x64. */
    const bool pkf = magic[7] >= 'F';
    /* PKG adds ONE int32 directly after the terrain atlas's bank index: the index of the
       same tiles drawn from the DOS game's own theater art, which Enhanced Visuals binds
       instead. -1 there means the theater has no DOS original (SNOW, SAND). A pre-PKG
       pack has no such field and reads -1, so the switch simply has nowhere to go and the
       cartridge's atlas draws, which is exactly what those packs did before.
       Note this is an insertion in the SEQUENTIAL region and not in the tail, so it does
       not repeat the PKA regression: every tail block is found by an EOF-relative fseek
       and bytes added ahead of them do not move them. */
    const bool pkg = magic[7] >= 'G';
    rd(f, ver);
    p.mapW = 64; p.mapH = 64;          /* asserted, not assumed: set before parsing */
    if (pkf) {
        uint32_t mw = 0, mh = 0;
        if (!rd(f, mw) || !rd(f, mh)) { return pack_short(f, path); }
        if (mw < 16 || mw > C3D_MAP_MAX || mh < 16 || mh > C3D_MAP_MAX) {
            fprintf(stderr, "pack: %s PKF map dims %ux%u are outside 16..%d -- the "
                            "pack is corrupt or the baker and this renderer disagree "
                            "about the format\n", path, mw, mh, C3D_MAP_MAX);
            fclose(f);
            return false;
        }
        p.mapW = (int)mw; p.mapH = (int)mh;
    }
    /* THE COMMIT of the world grid, and it is here rather than at the end on purpose:
       the parse below writes into grid-shaped globals (g_cellHoles first), and those
       writes must stride by the dims of the pack being loaded, not the previous one.
       A load that fails past this point aborts the mission boot, so the half-committed
       grid never meets a frame. */
    g_gridW = p.mapW; g_gridH = p.mapH;
    shroud_set_world_grid(p.mapW + 1, p.mapH + 1);
    memset(g_cellHoles, 0, sizeof g_cellHoles);   /* stale strides describe no cell now */
    g_cellHolesGen++;
    if (!pk6)
        fprintf(stderr, "pack: %s is PK5 (no house textures): GDI vehicles will draw "
                        "in the Nod/neutral palette. Re-bake with bake5.py.\n", path);
    if (!pk7)
        fprintf(stderr, "pack: %s predates PK7 (no section tables): construction "
                        "will assemble by scene-graph part, coarser than the "
                        "console. Re-bake with bake5.py.\n", path);
    memset(p.scen, 0, sizeof(p.scen));
    memset(p.theater, 0, sizeof(p.theater));
    if (fread(p.scen, 1, 16, f) != 16 || fread(p.theater, 1, 16, f) != 16) { return pack_short(f, path); }

    uint32_t n = 0;
    if (!rd(f, n)) { return pack_short(f, path); }
    p.tex.resize(n);
    std::vector< std::vector<unsigned char> > texdata(n);
    std::vector< std::vector<unsigned char> > gdidata(n); /* empty = no variant */
    for (uint32_t i = 0; i < n; i++) {
        /* INITIALISED AND CHECKED, because the next statement but four turns these into an
           allocation size. They used to be four uninitialised locals filled by four reads
           whose results were dropped, so a pack that ended here left w and h holding
           whatever was on the stack and handed the product to resize(). That does not
           return an error, it throws, and this program installs no handler for it, so the
           process ends through terminate and abort. On a double-clicked console binary
           that is indistinguishable from the window simply disappearing.

           Every other short read in this function already reports through pack_short. These
           four were the exception. */
        uint32_t w = 0, h = 0, uw = 0, uh = 0;
        if (!rd(f, w) || !rd(f, h) || !rd(f, uw) || !rd(f, uh)) { return pack_short(f, path); }
        p.tex[i].w = (int)w; p.tex[i].h = (int)h;
        p.tex[i].uw = (int)uw; p.tex[i].uh = (int)uh;
        p.tex[i].gl = 0;
        p.tex[i].gl_gdi = 0;
        for (int k = 0; k < 7; k++) p.tex[i].gl_extra[k] = 0;
        texdata[i].resize((size_t)w * h * 4);
        if (fread(&texdata[i][0], 1, texdata[i].size(), f) != texdata[i].size()) { return pack_short(f, path); }
        if (pk6) {
            unsigned char has = 0;
            if (fread(&has, 1, 1, f) != 1) { return pack_short(f, path); }
            if (has) {
                gdidata[i].resize(texdata[i].size());
                if (fread(&gdidata[i][0], 1, gdidata[i].size(), f) != gdidata[i].size()) { return pack_short(f, path); }
            }
        }
    }

    n = 0;
    if (!rd(f, n)) { return pack_short(f, path); }
    p.mesh.resize(n);
    for (uint32_t i = 0; i < n; i++) {
        memset(p.mesh[i].name, 0, sizeof(p.mesh[i].name));
        if (fread(p.mesh[i].name, 1, 16, f) != 16) { return pack_short(f, path); }
        uint32_t nt = 0;
        rd(f, nt);
        p.mesh[i].tris.resize(nt);
        for (uint32_t t = 0; t < nt; t++) {
            PackTri& tr = p.mesh[i].tris[t];
            int32_t ti = -1;
            if (!rd(f, ti)) { return pack_short(f, path); }
            tr.tex = ti;
            if (fread(&tr.mode, 1, 1, f) != 1 || fread(&tr.wrap, 1, 1, f) != 1) { return pack_short(f, path); }
            for (int k = 0; k < 3; k++) {
                float q[5];
                if (fread(q, sizeof(float), 5, f) != 5) { return pack_short(f, path); }
                unsigned char c[4];
                if (fread(c, 1, 4, f) != 4) { return pack_short(f, path); }
                PackVert& v = tr.v[k];
                v.x = q[0]; v.y = q[1]; v.z = q[2]; v.u = q[3]; v.v = q[4];
                v.r = c[0]; v.g = c[1]; v.b = c[2]; v.a = c[3];
            }
        }
        /* The per-pass triangle census and the reach cache, both assigned outright
           rather than accumulated, because a reload may reuse this element. A mode byte
           of 32 or more sets no bit; draw_mesh only trusts the mask for passes 0..31,
           so such a triangle is drawn exactly as the mode test alone would draw it. */
        {
            unsigned mask = 0;
            for (uint32_t t = 0; t < nt; t++)
                if (p.mesh[i].tris[t].mode < 32)
                    mask |= 1u << p.mesh[i].tris[t].mode;
            p.mesh[i].modeMask = mask;
            p.mesh[i].xzReach = -1.0f;
            p.mesh[i].rigidBoundsReady=false;
            p.mesh[i].gpuBodyRadius.clear();
        }
        /* PK5: the part table. Ranges must tile 0..ntris exactly; a malformed
           table would silently mis-rotate geometry, so it is rejected here. */
        uint32_t np = 0;
        rd(f, np);
        p.mesh[i].parts.resize(np);
        int covered = 0;
        for (uint32_t k = 0; k < np; k++) {
            PackPart& pp = p.mesh[i].parts[k];
            uint32_t t0 = 0, tn = 0, role = 0;
            float piv[3];
            if (!rd(f, t0) || !rd(f, tn) || !rd(f, role)) { return pack_short(f, path); }
            if (fread(piv, sizeof(float), 3, f) != 3) { return pack_short(f, path); }
            pp.tri0 = (int)t0; pp.ntris = (int)tn; pp.role = (int)role;
            pp.px = piv[0]; pp.py = piv[1]; pp.pz = piv[2];
            if (pp.tri0 != covered) {
                fprintf(stderr, "pack: %s mesh %s part %u not contiguous\n", path, p.mesh[i].name, k);
                fclose(f);
                return false;
            }
            covered += pp.ntris;
        }
        if (np > 0 && covered != (int)nt) {
            fprintf(stderr, "pack: %s mesh %s parts cover %d of %u tris\n", path, p.mesh[i].name, covered, nt);
            fclose(f);
            return false;
        }

        /* PK7: the construction sections. Ascending tri starts; a malformed table
           would draw garbage prefixes, so it is validated like the part table.
           Older packs: synthesise one section per part so construction still
           steps, just at scene-graph granularity. */
        if (pk7) {
            uint32_t ns = 0;
            rd(f, ns);
            p.mesh[i].sections.resize(ns);
            int prev = -1;
            for (uint32_t k = 0; k < ns; k++) {
                uint32_t s0 = 0;
                rd(f, s0);
                if ((int)s0 <= prev || s0 >= nt) {
                    fprintf(stderr, "pack: %s mesh %s section %u out of order\n",
                            path, p.mesh[i].name, k);
                    fclose(f);
                    return false;
                }
                p.mesh[i].sections[k] = (int)s0;
                prev = (int)s0;
            }
        } else {
            for (uint32_t k = 0; k < np; k++)
                p.mesh[i].sections.push_back(p.mesh[i].parts[k].tri0);
        }

        /* PKB: node animation. Validated hard rather than trusted -- a mesh that claims
           frames it does not carry would read past its own record and silently animate
           with whatever followed it in the file. */
        if (pk11) {
            uint32_t nf = 0, tpf = 0, nclip = 0;
            rd(f, nf); rd(f, tpf); rd(f, nclip);
            if (nf > 4096 || nclip > 64) {
                fprintf(stderr, "pack: %s mesh %s implausible animation header "
                                "(%u frames, %u clips)\n", path, p.mesh[i].name, nf, nclip);
                fclose(f);
                return false;
            }
            p.mesh[i].animFrames = (int)nf;
            p.mesh[i].animTicksPerFrame = (int)tpf;
            p.mesh[i].clips.resize(nclip);
            for (uint32_t k = 0; k < nclip; k++) {
                int32_t t0 = 0, t1 = 0;
                unsigned char lp = 0;
                rd(f, t0); rd(f, t1);
                if (fread(&lp, 1, 1, f) != 1) { return pack_short(f, path); }
                PackClip c; c.t0 = t0; c.t1 = t1; c.loop = lp;
                p.mesh[i].clips[k] = c;
            }
            if (nf > 0) {
                const size_t nm = (size_t)nf * np * 12;
                p.mesh[i].animMat.resize(nm);
                if (nm && fread(&p.mesh[i].animMat[0], sizeof(float), nm, f) != nm)
                    return pack_short(f, path);
                const size_t nv = (size_t)nf * np;
                p.mesh[i].animVis.resize(nv);
                if (nv && fread(&p.mesh[i].animVis[0], 1, nv, f) != nv)
                    return pack_short(f, path);
            }
        }
    }

    n = 0;
    if (!rd(f, n)) { return pack_short(f, path); }
    for (uint32_t i = 0; i < n; i++) {
        char code[9] = {0};
        if (fread(code, 1, 8, f) != 8) { return pack_short(f, path); }
        int32_t mi;
        rd(f, mi);
        unsigned char conf;
        if (fread(&conf, 1, 1, f) != 1) { return pack_short(f, path); }
        PackType pt;
        pt.mesh = mi;
        pt.conf = conf;
        p.type[code] = pt;
    }

    uint32_t tt = 0;
    rd(f, tt);
    p.terrainTex = (int)tt;
    p.terrainTexRemaster = -1;
    p.remasterTried = false;
    p.remasterGeneratedMode = -1;
    p.terrainTexEnh = -1;
    p.enhTried = false;
    p.terrainTexDos = -1;
    if (pkg) {
        int32_t td = -1;
        rd(f, td);
        p.terrainTexDos = (int)td;
    }
    n = 0;
    if (!rd(f, n)) { return pack_short(f, path); }
    p.cell.resize(n);
    for (uint32_t i = 0; i < n; i++) {
        PackCell& c = p.cell[i];
        if (fread(&c.x, 2, 1, f) != 1 || fread(&c.y, 2, 1, f) != 1) { return pack_short(f, path); }
        float q[4];
        if (fread(q, sizeof(float), 4, f) != 4) { return pack_short(f, path); }
        c.u0 = q[0]; c.v0 = q[1]; c.u1 = q[2]; c.v1 = q[3];
        if (fread(&c.holes, 1, 1, f) != 1) { return pack_short(f, path); }
        memset(c.avg, 0, sizeof c.avg);
        if (c.x >= 0 && c.x < p.mapW && c.y >= 0 && c.y < p.mapH)
            g_cellHoles[c.y * p.mapW + c.x] = c.holes;   /* shroud_ground_y's lookup */
    }

    n = 0;
    if (!rd(f, n)) { return pack_short(f, path); }
    p.sprite.resize(n);
    for (uint32_t i = 0; i < n; i++) {
        PackSprite& s = p.sprite[i];
        memset(s.name, 0, sizeof(s.name));
        if (fread(s.name, 1, 16, f) != 16) { return pack_short(f, path); }
        uint32_t q[7];
        if (fread(q, sizeof(uint32_t), 7, f) != 7) { return pack_short(f, path); }
        s.tex = (int)q[0]; s.frames = (int)q[1]; s.facings = (int)q[2];
        s.fw = (int)q[3]; s.fh = (int)q[4]; s.w = (int)q[5]; s.h = (int)q[6];
    }

    n = 0;
    if (!rd(f, n)) { return pack_short(f, path); }
    for (uint32_t i = 0; i < n; i++) {
        char code[9] = {0};
        PackInf pi;
        memset(&pi, 0, sizeof(pi));
        if (fread(code, 1, 8, f) != 8) { return pack_short(f, path); }
        if (fread(pi.set, 1, 4, f) != 4) { return pack_short(f, path); }
        pi.set[4] = 0;
        for (int hs = 0; hs < SPRH_COUNT; hs++)
            for (int a = 0; a < SPR_ANIM_COUNT; a++) {
                int32_t v;
                if (!rd(f, v)) { return pack_short(f, path); }
                pi.strip[hs][a] = (int)v;
            }
        p.inf[code] = pi;
    }

    /* PK8 tail: the two water-texture bank indices, defined as the LAST eight
       bytes of the file (that is the append-only contract), so they are read by
       seeking there rather than by trusting the section cursor. Must happen
       before the fclose below. Validated hard: the baker asserts rather than
       writing -1s. */
    if (pk8) {
        int32_t w1 = -1, w2 = -1;
        clearerr(f);                     /* the section reads above ran to EOF */
        fseek(f, -8, SEEK_END);
        rd(f, w1); rd(f, w2);
        if (w1 < 0 || w2 < 0 || w1 >= (int32_t)p.tex.size() || w2 >= (int32_t)p.tex.size()) {
            fprintf(stderr, "pack: %s PK8 water tail invalid (%d, %d)\n", path, w1, w2);
            fclose(f);
            return false;
        }
        p.waterTex1 = (int)w1;
        p.waterTex2 = (int)w2;
        if (pk10) {
            int32_t sb = -1;
            fseek(f, -12, SEEK_END);
            rd(f, sb);
            if (sb < 0 || sb >= (int32_t)p.tex.size()) {
                fprintf(stderr, "pack: %s PKA seabed index invalid (%d)\n", path, sb);
                fclose(f);
                return false;
            }
            p.seabedTex = (int)sb;
        }
    }
    if (pk9) {
        /* The 4225 corner bytes sit directly before the PKA seabed index and the
           8-byte water tail, i.e. 4237 bytes from EOF -- NOT 4233. This read said
           8 + 65*65 from the day PK9 landed, which was right until PKA inserted the
           seabed int32 between the heights and the water three formats later. The
           four-byte slip made every corner read its neighbour to the east and put
           the seabed index's own bytes into the last four corners of the map. A
           genuine PK9-only pack (v9, no seabed index) still exists as a format, so
           the offset is derived from what is actually behind the heights rather
           than hardcoded. */
        const long behindHeights = 8 + (pk10 ? 4 : 0);   /* water tail (+ PKA seabed) */
        /* One corner byte per (mapW+1)x(mapH+1) grid point: 4225 for every pack up to
           PKE, and the dims' own product from PKF on. Every EOF-relative offset below
           derives from this same figure. */
        const long cornBytes = (long)(p.mapW + 1) * (long)(p.mapH + 1);
        p.corner.resize((size_t)cornBytes);
        clearerr(f);
        fseek(f, -(long)(behindHeights + cornBytes), SEEK_END);
        if (fread(&p.corner[0], 1, p.corner.size(), f) != p.corner.size()) {
            fprintf(stderr, "pack: %s PK9 heightmap truncated\n", path);
            fclose(f);
            return false;
        }
        /* Re-zero the world on the MEDIAN corner height of the PLAYABLE rect (the
           engine's map rect is already known by the time the pack loads). The rect
           matters: outside it the ROM's heightmap is filled with whatever level the
           artist left (GDI 1: the plateau), and a whole-map statistic anchors the
           world on terrain the player never sees. */
        unsigned hmin = 255, hmax = 0;
        unsigned hist[256];
        memset(hist, 0, sizeof hist);
        unsigned n = 0;
        const int rx0 = g_mapX, rx1 = g_mapX + g_mapW;
        const int ry0 = g_mapY, ry1 = g_mapY + g_mapH;
        for (int cy = 0; cy <= p.mapH; cy++)
            for (int cx = 0; cx <= p.mapW; cx++) {
                const unsigned char h = p.corner[cy * (p.mapW + 1) + cx];
                if (h < hmin) hmin = h;
                if (h > hmax) hmax = h;
                if (cx >= rx0 && cx <= rx1 && cy >= ry0 && cy <= ry1) {
                    hist[h]++;
                    n++;
                }
            }
        unsigned med = 0, acc = 0;
        for (unsigned k = 0; k < 256 && acc * 2 < n; k++) {
            acc += hist[k];
            med = k;
        }
        g_terrainBase = (float)med * (1.0f / 64.0f);
        g_terrainHTop = (float)hmax * (1.0f / 64.0f) - g_terrainBase;
        g_terrainHBot = (float)hmin * (1.0f / 64.0f) - g_terrainBase;
        fprintf(stderr, "pack: heightmap %u..%u, ground level %u over the playable "
                        "rect (console corner heights, 1/64 cell per unit; world "
                        "re-zeroed there)\n", hmin, hmax, med);
    }
    if (pk12) {
        /* The 8450-byte CM tint map sits directly in front of the heights, so it is
           the first block of the tail. u16 LITTLE-endian: the baker byte-swapped the
           cartridge's big-endian .IMG so this read is a straight memcpy and stays
           correct on any host. Read with fread into a byte buffer rather than
           straight into the u16 vector so the endianness is stated once, here. */
        const long cornCount = (long)(p.mapW + 1) * (long)(p.mapH + 1);
        const long behind = 8 + 4 + cornCount;       /* water + seabed + heights */
        std::vector<unsigned char> raw((size_t)cornCount * 2);
        clearerr(f);
        fseek(f, -(long)(behind + (long)raw.size()), SEEK_END);
        if (fread(&raw[0], 1, raw.size(), f) != raw.size()) {
            fprintf(stderr, "pack: %s PKC cm tint truncated\n", path);
            fclose(f);
            return false;
        }
        p.cmtint.resize((size_t)cornCount);
        unsigned nonblack = 0, r5max = 0, g5max = 0, b5max = 0;
        for (size_t i = 0; i < p.cmtint.size(); i++) {
            const unsigned short v =
                (unsigned short)(raw[i * 2] | ((unsigned)raw[i * 2 + 1] << 8));
            p.cmtint[i] = v;
            if (v & 0xFFFE) nonblack++;
            const unsigned r5 = (v >> 11) & 31, g5 = (v >> 6) & 31, b5 = (v >> 1) & 31;
            if (r5 > r5max) r5max = r5;
            if (g5 > g5max) g5max = g5;
            if (b5 > b5max) b5max = b5;
        }
        fprintf(stderr, "pack: cm tint %u of %ld corners non-black, raw 5-bit max "
                        "(%u,%u,%u) (CM<scen>.IMG, the layer the console's terrain "
                        "combiner subtracts from the texel)\n",
                nonblack, cornCount, r5max, g5max, b5max);
    }
    if (pk13) {
        /* PKD, the newest block, so it sits in FRONT of everything above -- which is
           the whole reason the tail is ordered newest-first: every older reader's
           offset from EOF is untouched. Layout, per record:
               char name[8] | i32 bank | u8 prim[4] | 4 x {f32 x,y,z,u,v}
           preceded by a u32 count. */
        /* water + seabed + heights + tint, the last two sized by the PKF dims */
        const long cornCount = (long)(p.mapW + 1) * (long)(p.mapH + 1);
        const long behind = 8 + 4 + cornCount + cornCount * 2;
        const long recBytes = 8 + 4 + 4 + 4 * 5 * 4;        /* 96 */
        const long nrec = 18;                               /* asserted by the baker  */
        const long blob = 4 + nrec * recBytes;
        clearerr(f);
        fseek(f, -(long)(behind + blob), SEEK_END);
        uint32_t cnt = 0;
        if (fread(&cnt, 1, 4, f) != 4 || (long)cnt != nrec) {
            fprintf(stderr, "pack: %s PKD shadow count is %u, expected %ld -- "
                            "re-run bake5.py\n", path, cnt, nrec);
            fclose(f);
            return false;
        }
        for (uint32_t i = 0; i < cnt; i++) {
            char nm[9] = {0};
            Pack::VShadow vs;
            int32_t bank = -1;
            unsigned char prim[4] = {0, 0, 0, 0};
            if (fread(nm, 1, 8, f) != 8 || fread(&bank, 1, 4, f) != 4
                || fread(prim, 1, 4, f) != 4) {
                fprintf(stderr, "pack: %s PKD shadows truncated\n", path);
                fclose(f);
                return false;
            }
            vs.tex = (int)bank;
            vs.pr = prim[0]; vs.pg = prim[1]; vs.pb = prim[2]; vs.pa = prim[3];
            bool ok = true;
            for (int k = 0; k < 4; k++) {
                float q[5];
                if (fread(q, 1, sizeof q, f) != sizeof q) { ok = false; break; }
                vs.x[k] = q[0]; vs.y[k] = q[1]; vs.z[k] = q[2];
                vs.u[k] = q[3]; vs.v[k] = q[4];
            }
            if (!ok) {
                fprintf(stderr, "pack: %s PKD shadow vertices truncated\n", path);
                fclose(f);
                return false;
            }
            if (vs.tex < 0 || (size_t)vs.tex >= p.tex.size()) {
                fprintf(stderr, "pack: %s shadow %s has bank index %d, out of %zu -- "
                                "a bad index would draw an unrelated texture as a "
                                "shadow rather than fail\n",
                        path, nm, vs.tex, p.tex.size());
                fclose(f);
                return false;
            }
            p.vshadow[nm] = vs;
        }
        fprintf(stderr, "shadows: %zu vehicle/aircraft ground shadows from the "
                        "cartridge (flat quads, PRIM black, alpha from an 8-bit "
                        "intensity texture; ROM 0x9B3E8)\n", p.vshadow.size());
    }
    fclose(f);

    /* Average each cell's patch of the terrain atlas into one RGB triple for the minimap.
       Done here, before the upload, because texdata is the only place the decoded texels
       exist: after glTexImage2D they are the driver's and reading them back would need
       glGetTexImage, which Glide has no equivalent for. Fully transparent texels are the
       water hole and are excluded from the average; an all-hole cell paints as water. */
    for (int pass = 0; pass < 2; pass++) {
        /* pass 0 = the cartridge's atlas, pass 1 = the DOS one. A theater with no DOS
           atlas runs pass 1 over the cartridge again, which makes dr/dg/db a copy and
           costs one extra averaging sweep at load. */
        const int ti = (pass == 0 || p.terrainTexDos < 0) ? p.terrainTex : p.terrainTexDos;
        if (ti < 0 || ti >= (int)p.tex.size() || texdata[ti].empty())
            continue;
        const PackTex& at = p.tex[ti];
        const unsigned char* px = &texdata[ti][0];
        for (size_t i = 0; i < p.cell.size(); i++) {
            PackCell& c = p.cell[i];
            const int t0 = (int)(c.u0 * (float)at.uw + 0.5f);
            const int t1 = (int)(c.u1 * (float)at.uw + 0.5f);
            const int s0 = (int)(c.v0 * (float)at.uh + 0.5f);
            const int s1 = (int)(c.v1 * (float)at.uh + 0.5f);
            const int xa = t0 < t1 ? t0 : t1, xb = t0 < t1 ? t1 : t0;
            const int ya = s0 < s1 ? s0 : s1, yb = s0 < s1 ? s1 : s0;
            long ar = 0, ag = 0, ab = 0, an = 0;
            const int STEP = 2;
            for (int y = ya; y < yb; y += STEP) {
                if (y < 0 || y >= at.h) continue;
                for (int x = xa; x < xb; x += STEP) {
                    if (x < 0 || x >= at.w) continue;
                    const unsigned char* q = px + ((size_t)y * at.w + x) * 4;
                    if (q[3] < 128) continue;              /* water hole */
                    ar += q[0]; ag += q[1]; ab += q[2]; an++;
                }
            }
            unsigned char rr, gg, bb;
            if (an > 0) {
                rr = (unsigned char)(ar / an);
                gg = (unsigned char)(ag / an);
                bb = (unsigned char)(ab / an);
            } else {
                rr = 28; gg = 51; bb = 74;                 /* matches draw_water */
            }
            c.avg[pass][0] = rr; c.avg[pass][1] = gg; c.avg[pass][2] = bb;
            if (pass == 1) {   /* Remaster and Enhanced start as copies; their builders overwrite them */
                c.avg[2][0] = rr; c.avg[2][1] = gg; c.avg[2][2] = bb;
                c.avg[3][0] = rr; c.avg[3][1] = gg; c.avg[3][2] = bb;
            }
        }
    }

    /* KEEP THE CARTRIDGE ATLAS. The Remaster atlas is built on demand, minutes later,
       and takes its alpha from these texels; texdata is a local that dies with this
       function. Only the one sheet is kept, and only when a Remaster could use it. */
    if (p.terrainTex >= 0 && p.terrainTex < (int)p.tex.size()
        && !texdata[p.terrainTex].empty()) {
        p.terrainCart = texdata[p.terrainTex];
        p.terrainCartW = p.tex[p.terrainTex].w;
        p.terrainCartH = p.tex[p.terrainTex].h;
    }
    /* And the DOS atlas, the Enhanced sheet's fallback for any cell its pack lacks. */
    if (p.terrainTexDos >= 0 && p.terrainTexDos < (int)p.tex.size()
        && !texdata[p.terrainTexDos].empty()) {
        p.terrainDos = texdata[p.terrainTexDos];
        p.terrainDosW = p.tex[p.terrainTexDos].w;
        p.terrainDosH = p.tex[p.terrainTexDos].h;
    }

    /* DOS CellClass::Draw_It stamps every 24x24 template pixel, including painted
       water. The shared atlas carries the N64 water-hole alpha mask; preserve its
       original DOS RGB before fx_bleed_rgba changes transparent texels, and upload
       a separate opaque copy for the flat Classic renderer. */
    if (p.terrainTexDos >= 0 && p.terrainTexDos < (int)p.tex.size()
        && !texdata[p.terrainTexDos].empty()) {
        const PackTex& at = p.tex[p.terrainTexDos];
        std::vector<unsigned char> classic = texdata[p.terrainTexDos];
        for (size_t k = 3; k < classic.size(); k += 4) classic[k] = 255;
        glGenTextures(1, &p.terrainClassicGL);
        glBindTexture(GL_TEXTURE_2D, p.terrainClassicGL);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, at.w, at.h, 0,
                     GL_RGBA, GL_UNSIGNED_BYTE, classic.data());
    }

    /* Combat infantry's two authored house rows share the same pixels/grid except
       their palette band. Preserve those paired decodes while they are already on the
       CPU; a uniform's livery uses the same exact pair contract as pack meshes, and
       civilian/doctor rows that share art never become recolourable. */
    for (const auto& item : p.inf) for (int a = 0; a < SPR_ANIM_COUNT; a++) {
        const int gr = item.second.strip[SPRH_GDI][a], nr = item.second.strip[SPRH_NOD][a];
        if (gr < 0 || nr < 0 || gr == nr || gr >= (int)p.sprite.size() || nr >= (int)p.sprite.size()) continue;
        const PackSprite& g = p.sprite[gr]; const PackSprite& n = p.sprite[nr];
        if (g.tex < 0 || n.tex < 0 || g.tex >= (int)p.tex.size() || n.tex >= (int)p.tex.size()) continue;
        const PackTex& gt = p.tex[g.tex]; const PackTex& nt = p.tex[n.tex];
        if (gt.w != nt.w || gt.h != nt.h || g.frames != n.frames || g.facings != n.facings
            || g.fw != n.fw || g.fh != n.fh || texdata[g.tex].size() != texdata[n.tex].size()) continue;
        bool alpha = true;
        for (size_t q = 3; q < texdata[g.tex].size(); q += 4)
            if (texdata[g.tex][q] != texdata[n.tex][q]) { alpha = false; break; }
        if (!alpha || !gdidata[g.tex].empty()) continue;
        p.tex[g.tex].gdi = texdata[g.tex]; p.tex[g.tex].nod = texdata[n.tex];
        p.tex[g.tex].uniformSource = true;
    }

    /* upload */
    for (size_t i = 0; i < p.tex.size(); i++) {
        /* THE TWO DECODES, KEPT FOR A TEXTURE THAT HAS BOTH, and kept here rather than
           four lines down because the bleed below is not artwork: it writes colour into
           alpha-0 texels so bilinear has something to average, and a bled texel counted
           as a house texel would be recoloured for no visible gain. Only the 84 of 329
           that carry a variant pay for this. */
        if (!texdata[i].empty() && !gdidata[i].empty()) {
            p.tex[i].nod = texdata[i];
            p.tex[i].gdi = gdidata[i];
        }
        /* Bleed the artwork's colour into every transparent texel before it goes up.
           The terrain atlas's alpha-0 regions are WATER HOLES and the model sheets have
           cut-out borders; either one averaged into an edge under bilinear filtering is
           a coloured fringe. No-op for the nearest path. See fx_bleed_rgba. */
        if (!texdata[i].empty())
            fx_bleed_rgba(&texdata[i][0], p.tex[i].w, p.tex[i].h, 4);
        if (!gdidata[i].empty())
            fx_bleed_rgba(&gdidata[i][0], p.tex[i].w, p.tex[i].h, 4);
        glGenTextures(1, &p.tex[i].gl);
        glBindTexture(GL_TEXTURE_2D, p.tex[i].gl);
        /* GL_NEAREST everywhere: the N64 look, and what a Voodoo2 point-sampled
           texture unit gives you anyway. */
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, fx_filter_mode(GL_NEAREST));
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, fx_filter_mode(GL_NEAREST));
        fx_filter_note(p.tex[i].gl, GL_NEAREST);   /* the F5 bilinear toggle reaches it */
        /* Wrap is per-triangle, not per-texture (see set_wrap): the same 32x32 foliage
           sheet is clamped on the tree crowns and repeated elsewhere. Start at repeat. */
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, p.tex[i].w, p.tex[i].h, 0,
                     GL_RGBA, GL_UNSIGNED_BYTE, &texdata[i][0]);
        if (!gdidata[i].empty()) {
            glGenTextures(1, &p.tex[i].gl_gdi);
            glBindTexture(GL_TEXTURE_2D, p.tex[i].gl_gdi);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, fx_filter_mode(GL_NEAREST));
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, fx_filter_mode(GL_NEAREST));
            fx_filter_note(p.tex[i].gl_gdi, GL_NEAREST);   /* the F5 bilinear toggle reaches it */
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, p.tex[i].w, p.tex[i].h, 0,
                         GL_RGBA, GL_UNSIGNED_BYTE, &gdidata[i][0]);
        }
    }

    size_t nvar = 0;
    for (size_t i = 0; i < p.tex.size(); i++)
        if (p.tex[i].gl_gdi)
            nvar++;
    fprintf(stderr, "pack %s: theater=%s tex=%zu (%zu with GDI house variant) mesh=%zu "
                    "types=%zu cells=%zu sprites=%zu infantry-types=%zu\n",
            p.scen, p.theater, p.tex.size(), nvar, p.mesh.size(), p.type.size(),
            p.cell.size(), p.sprite.size(), p.inf.size());
    return true;
}

/* Load debug.pack from the directory the mission's pack came from, and list the types
   whose mesh it redefines. See g_packDebug. Called once, after the mission's own pack is
   up, so the comparison has something to compare against; silent and harmless when the
   file is not there. */
void load_debug_pack(const char* packpath)
{
    std::string dir(packpath ? packpath : "");
    const size_t cut = dir.find_last_of("/\\");
    dir = (cut == std::string::npos) ? std::string("") : dir.substr(0, cut + 1);
    const std::string path = dir + "debug.pack";
    FILE* probe = fopen(path.c_str(), "rb");
    if (!probe) return;                       /* the normal case: nothing to do */
    fclose(probe);
    if (!load_pack(path.c_str(), g_packDebug)) {
        fprintf(stderr, "debug: %s would not load; the mission's own art stands\n",
                path.c_str());
        return;
    }
    g_packDebugOk = true;
    g_debugMeshOf.clear();
    int same = 0;
    for (std::map<std::string, PackType>::const_iterator it = g_pack.type.begin();
         it != g_pack.type.end(); ++it) {
        std::map<std::string, PackType>::const_iterator jt =
            g_packDebug.type.find(it->first);
        if (jt == g_packDebug.type.end()) continue;
        const int a = it->second.mesh, b = jt->second.mesh;
        if (a < 0 || a >= (int)g_pack.mesh.size()) continue;
        if (b < 0 || b >= (int)g_packDebug.mesh.size()) continue;
        const PackMesh& ma = g_pack.mesh[a];
        const PackMesh& mb = g_packDebug.mesh[b];
        /* Triangle count first because it settles almost every case for free, then the
           triangles themselves: a remodelled mesh that happens to keep its count still
           has to be caught, or the one thing this exists for goes unnoticed. */
        bool differs = ma.tris.size() != mb.tris.size();
        if (!differs && !ma.tris.empty())
            differs = memcmp(&ma.tris[0], &mb.tris[0],
                             ma.tris.size() * sizeof(PackTri)) != 0;
        if (differs) g_debugMeshOf[a] = b;
        else         same++;
    }
    fprintf(stderr, "debug: %s loaded, %d type%s redefined (%d identical). "
                    "F5 group 13 draws them\n",
            path.c_str(), (int)g_debugMeshOf.size(),
            g_debugMeshOf.size() == 1 ? "" : "s", same);
    for (std::map<int, int>::const_iterator it = g_debugMeshOf.begin();
         it != g_debugMeshOf.end(); ++it) {
        for (std::map<std::string, PackType>::const_iterator t = g_pack.type.begin();
             t != g_pack.type.end(); ++t)
            if (t->second.mesh == it->first)
                fprintf(stderr, "debug:   %s  %d -> %d triangles\n", t->first.c_str(),
                        (int)g_pack.mesh[it->first].tris.size(),
                        (int)g_packDebug.mesh[it->second].tris.size());
    }
}

void pack_free(Pack& p)
{
    terrain_remaster_prebuild_stop();
    if (p.terrainClassicGL) glDeleteTextures(1, &p.terrainClassicGL);
    p.terrainClassicGL = 0;
    g_groundGen++;
    for (size_t i = 0; i < p.tex.size(); i++) {
        if (p.tex[i].gl)
            glDeleteTextures(1, &p.tex[i].gl);
        if (p.tex[i].gl_gdi)
            glDeleteTextures(1, &p.tex[i].gl_gdi);
        for (int k = 0; k < 7; k++)
            if (p.tex[i].gl_extra[k])
                glDeleteTextures(1, &p.tex[i].gl_extra[k]);
        for (int k = 0; k < 8; k++)
            if (p.tex[i].gl_faction[k]) glDeleteTextures(1, &p.tex[i].gl_faction[k]);
        if (p.tex[i].gl_spec)
            glDeleteTextures(1, &p.tex[i].gl_spec);
        if (p.tex[i].gl_stone) glDeleteTextures(1, &p.tex[i].gl_stone);
    }
    p.tex.clear();
    p.mesh.clear();
    p.type.clear();
    p.cell.clear();
    p.sprite.clear();
    p.inf.clear();
    p.terrainTex = -1;
    p.terrainTexDos = -1;
    p.terrainTexRemaster = -1;
    p.remasterTried = false;
    p.remasterGeneratedMode = -1;
    p.terrainTexEnh = -1;
    p.enhTried = false;
    p.terrainCart.clear();
    p.terrainCartW = p.terrainCartH = 0;
    p.terrainDos.clear();
    p.terrainDosW = p.terrainDosH = 0;
    p.waterTex1 = -1;
    p.seabedTex = -1;
    p.waterTex2 = -1;
    p.corner.clear();
    p.cmtint.clear();
    p.mapW = p.mapH = 64;
    g_gridW = g_gridH = 64;            /* no pack loaded = the pre-PKF world again */
    shroud_set_world_grid(65, 65);
    g_terrainBase = 0.0f;
    g_terrainHTop = g_terrainHBot = 0.0f;
    g_shadeReady = false;              /* the next pack rebuilds its own light AND tint */
    memset(g_cellHoles, 0, sizeof g_cellHoles);
    g_cellHolesGen++;
    memset(p.scen, 0, sizeof(p.scen));
    memset(p.theater, 0, sizeof(p.theater));
}
